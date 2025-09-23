#include <atomic>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <folly/logging/xlog.h>
#include <fuse/FuseOps.h>
#include <fuse3/fuse.h>
#include <fuse3/fuse_lowlevel.h>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"
#include "kv/KVStore.h"

namespace nanofs::fuse {

using nanofs_stat_t = struct stat;

namespace {

struct InodeValue {
  uint64_t ino;
  nanofs_stat_t st;
};

constexpr size_t kInodeHeaderSize = sizeof(InodeValue);
constexpr size_t kInoOffset = 0;
constexpr size_t kStatOffset = kInoOffset + sizeof(uint64_t);

struct InodeSerde {
  static std::string encodeValue(uint64_t inode, nanofs_stat_t *const st) {
    std::string buf(kInodeHeaderSize, 0);
    auto *data = buf.data();
    memcpy(data + kInoOffset, &inode, sizeof(uint64_t));
    memcpy(data + kStatOffset, st, sizeof(nanofs_stat_t));
    return buf;
  }

  static uint64_t decodeValueIno(std::string_view value) { return *(uint64_t *)(value.data() + kInoOffset); }

  static nanofs_stat_t *decodeValueStat(std::string_view value) {
    return (nanofs_stat_t *)(value.data() + kStatOffset);
  }

  static std::string encodeKey(fuse_ino_t parent, std::string_view name) {
    std::string buf(sizeof(parent) + name.size() + 1, 0);
    auto *data = buf.data();
    memcpy(data, &parent, sizeof(parent));
    memcpy(data + sizeof(parent), name.data(), name.size());
    data[sizeof(parent) + name.size()] = '\0';
    return buf;
  }

  static fuse_ino_t decodeKeyParentIno(std::string_view key) { return *(fuse_ino_t *)key.data(); }

  static std::string_view decodeKeyName(std::string_view key) { return key.substr(sizeof(fuse_ino_t)); }
};

struct FileHandle {
  std::string inodeKey;  // parentIno + name
  int fd{-1};
};

class TableFs {
 public:
  TableFs() = default;
  ~TableFs() { Drop(); }

  void Drop() {
    std::filesystem::remove_all(nanofs::config::kv::kKvPath);
    std::filesystem::remove_all(fileDir);
    if (rootDirFd >= 0) {
      close(rootDirFd);
    }
  }

  TableFs(const TableFs &other) = delete;
  TableFs &operator=(const TableFs &other) = delete;
  TableFs(TableFs &&other) = delete;
  TableFs &operator=(TableFs &&other) = delete;

  static constexpr const char *kRootKey = "0home";  // root parent inode id = 0
  static constexpr uint64_t kRootIno = 1;

  Result<Void> init() {
    rootDir = Path{config::fuse::kFuseStorePath};
    fileDir = rootDir / "files";
    XLOGF(INFO, "Tablefs storeDir: {}, fileDir: {}", rootDir.string(), fileDir.string());

    if (kvDb = kv::KVStore::create(); !kvDb) {
      return makeError(StatusCode::kKVStoreOpenFailed, "KVStore open failed");
    }

    if (!std::filesystem::create_directory(fileDir)) {
      return makeError(StatusCode::kPosixMkdirFailed, "mkdir failed");
    }

    if (rootDirFd = open(rootDir.c_str(), O_PATH), fileDirFd = open(fileDir.c_str(), O_PATH);
        rootDirFd < 0 || fileDirFd < 0) {
      return makeError(StatusCode::kKVStoreOpenFailed, "open root dir failed");
    }

    auto root = kvDb->get(kRootKey);
    if (root.hasError()) {
      struct stat st;
      fstat(rootDirFd, &st);
      RETURN_ON_ERROR(kvDb->put(kRootKey, InodeSerde::encodeValue(kRootIno, &st)));
    }

    return Void{};
  }
  /**
   * @param  e: 出参,如果成功就设置
   */
  Result<Void> lookUp(const fuse_ino_t parent, const char *name, fuse_entry_param &e) {
    auto key = InodeSerde::encodeKey(parent, name);
    auto inode = kvDb->get(key);
    if (inode.hasError()) {
      return makeError(StatusCode::kKVStoreGetError, "inode not found");
    }
    e.ino = InodeSerde::decodeValueIno(*inode);
    e.attr = *InodeSerde::decodeValueStat(*inode);
    e.attr_timeout = timeout;
    e.entry_timeout = timeout;
    return Void{};
  }
  /**
   * @param  e: 出参
   * @param  fi: 出参
   */
  Result<Void> create(fuse_ino_t parent,
                      const char *name,
                      mode_t mode,
                      struct fuse_file_info *fi,
                      fuse_entry_param &e) {
    int fd = ::openat(fileDirFd, name, O_CREAT, mode);
    if (fd == -1) {
      return makeError(StatusCode::kPosixOpenFailed, "open file failed");
    }
    auto fileHandle = new FileHandle{InodeSerde::encodeKey(parent, name), fd};
    auto ino = nextIno.fetch_add(1);
    {
      std::unique_lock<std::mutex> l(mu);
      trackedFiles[ino] = fileHandle;
    }
    if (fstat(fd, &e.attr) == -1) {
      return makeError(StatusCode::kPosixStatFailed, "stat file failed");
    }
    if (kvDb->put(fileHandle->inodeKey, InodeSerde::encodeValue(ino, &e.attr)).hasError()) {
      return makeError(StatusCode::kKVStoreSetError, "put inode failed");
    }
    e.ino = ino;
    fi->fh = (uint64_t)fileHandle;
    return Void{};
  }

  Result<size_t> getXattr(fuse_ino_t ino, const char *name, size_t size, char *value) {
    FileHandle *fh{nullptr};
    {
      std::unique_lock<std::mutex> l(mu);
      if (trackedFiles.contains(ino)) {
        fh = trackedFiles[ino];
      }
    }
    if (fh == nullptr) {
      return makeError(StatusCode::kKVStoreGetError, "inode not found");
    }

    auto sz = getxattr(InodeSerde::decodeKeyName(fh->inodeKey).data(), name, value, size);
    if (sz == -1) {
      return makeError(StatusCode::kPosixGetXattrFailed, "getxattr failed");
    }
    return sz;
  }

  void release(fuse_ino_t ino) {
    std::unique_lock<std::mutex> l(mu);
    close(trackedFiles[ino]->fd);
    delete trackedFiles[ino];
    trackedFiles.erase(ino);
  }

 private:
  // fields
  std::unique_ptr<kv::KVStore> kvDb;
  Path rootDir;
  Path fileDir;
  int rootDirFd = -1;
  int fileDirFd = -1;
  double timeout{86400.0};

  std::atomic<uint64_t> nextIno{2};

  std::mutex mu;
  std::unordered_map<uint64_t, FileHandle *> trackedFiles;
};

}  // namespace

static TableFs fs;
Result<Void> InitFs() { return fs.init(); }

static void nanofs_init(void *userdata, struct fuse_conn_info *conn) {
  XLOG(INFO, "nanofs_init");
  (void)userdata;

  if (conn->capable & FUSE_CAP_SPLICE_WRITE) {
    conn->want |= FUSE_CAP_SPLICE_WRITE;
    XLOGF(INFO, "FUSE splice write: ON");
  }
  if (conn->capable & FUSE_CAP_SPLICE_READ) {
    conn->want |= FUSE_CAP_SPLICE_READ;
    XLOGF(INFO, "FUSE splice read: ON");
  }
  if (conn->capable & FUSE_CAP_SPLICE_MOVE) {
    conn->want |= FUSE_CAP_SPLICE_MOVE;
    XLOGF(INFO, "FUSE splice move: ON");
  }

  conn->max_readahead = config::fuse::kMaxReadBytes;
  conn->max_read = config::fuse::kMaxReadBytes;
  conn->max_write = config::fuse::kMaxReadBytes;
  conn->max_background = config::fuse::kMaxThreads;
}

static void nanofs_destroy(void *userdata) {
  XLOG(INFO, "nanofs_destroy");
  (void)userdata;
  fs.Drop();
}

// 根据parent ino 和 file name 返回 stat
static void nanofs_lookup(fuse_req_t req, fuse_ino_t parent, const char *name) {
  XLOGF(INFO, "nanofs_lookup parent: {}, name: {}", parent, name);

  fuse_entry_param e{};
  if (auto res = fs.lookUp(parent, name, e); res.hasError()) {
    XLOGF(DBG, "{}", std::move(res));
    fuse_reply_err(req, ENOENT);
    return;
  }

  fuse_reply_entry(req, &e);

  //   auto key = makeInodeKey(parent, name);
  //   auto inode = fs.kvDb->get(key);
  //   if (inode.hasError()) {
  //     XLOGF(INFO, "lookup inode: {} not found", key);
  //     fuse_reply_err(req, ENOENT);
  //     return;
  //   }

  //   e.ino = InodeSerde::decodeValueIno(*inode);
  //   e.attr = *InodeSerde::decodeValueStat(*inode);
  //   e.attr_timeout = fs.timeout;
  //   e.entry_timeout = fs.timeout;
  //   fuse_reply_entry(req, &e);
}

static void nanofs_forget(fuse_req_t req, fuse_ino_t ino, uint64_t nlookup) {
  (void)req;
  (void)ino;
  (void)nlookup;
  XLOGF(INFO, "nanofs_forget ino: {}, nlookup: {}", ino, nlookup);
}

static void nanofs_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "getattr ino: {}", ino);
}

static void nanofs_setattr(fuse_req_t req, fuse_ino_t ino, struct stat *attr, int to_set, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)attr;
  (void)to_set;
  (void)fi;
  XLOGF(INFO, "setattr ino: {}", ino);
}

static void nanofs_mknod(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, dev_t rdev) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  (void)rdev;
  XLOGF(INFO, "mknod parent: {}, name: {}, mode: {}, rdev: {}", parent, name, mode, rdev);
}

static void nanofs_mkdir(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  XLOGF(INFO, "mkdir parent: {}, name: {}, mode: {}", parent, name, mode);
}

static void nanofs_rmdir(fuse_req_t req, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)parent;
  (void)name;
  XLOGF(INFO, "rmdir parent: {}, name: {}", parent, name);
}

static void nanofs_rename(fuse_req_t req,
                          fuse_ino_t parent,
                          const char *name,
                          fuse_ino_t newparent,
                          const char *newname,
                          unsigned int flags) {
  (void)req;
  (void)parent;
  (void)name;
  (void)newparent;
  (void)newname;
  (void)flags;
  XLOGF(INFO, "rename parent: {}, name: {}, newparent: {}, newname: {}", parent, name, newparent, newname);
}

static void nanofs_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "open ino: {}", ino);
}

static void nanofs_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t offset, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)offset;
  (void)fi;
  XLOGF(INFO, "read ino: {}, size: {}, offset: {}", ino, size, offset);
}

static void nanofs_write(fuse_req_t req,
                         fuse_ino_t ino,
                         const char *buf,
                         size_t size,
                         off_t offset,
                         struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)buf;
  (void)size;
  (void)offset;
  (void)fi;
  XLOGF(INFO, "write ino: {}, size: {}, offset: {}", ino, size, offset);
}

static void nanofs_readlink(fuse_req_t req, fuse_ino_t ino) {
  (void)req;
  (void)ino;
  XLOGF(INFO, "readlink ino: {}", ino);
}

static void nanofs_unlink(fuse_req_t req, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)parent;
  (void)name;
  XLOGF(INFO, "unlink parent: {}, name: {}", parent, name);
}

static void nanofs_symlink(fuse_req_t req, const char *link, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)link;
  (void)parent;
  (void)name;
  XLOGF(INFO, "symlink parent: {}, name: {}, link: {}", parent, name, link);
}

static void nanofs_link(fuse_req_t req, fuse_ino_t ino, fuse_ino_t newparent, const char *newname) {
  (void)req;
  (void)ino;
  (void)newparent;
  (void)newname;
  XLOGF(INFO, "link ino: {}, newparent: {}, newname: {}", ino, newparent, newname);
}

static void nanofs_flush(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "flush ino: {}", ino);

  auto fh = reinterpret_cast<FileHandle *>(fi->fh);
  fuse_reply_err(req, ::fsync(fh->fd));
}

static void nanofs_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "release ino: {}", ino);

  fi->fh = 0;
  fs.release(ino);
  fuse_reply_err(req, 0);
}

static void nanofs_fsync(fuse_req_t req, fuse_ino_t ino, int datasync, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)datasync;
  (void)fi;
  XLOGF(INFO, "fsync ino: {}, datasync: {}", ino, datasync);
}

static void nanofs_opendir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "opendir ino: {}", ino);
}

static void nanofs_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)off;
  (void)fi;
  XLOGF(INFO, "readdir ino: {}, size: {}, off: {}", ino, size, off);
}

static void nanofs_releasedir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "releasedir ino: {}", ino);
}

static void nanofs_fsyncdir(fuse_req_t req, fuse_ino_t ino, int datasync, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)datasync;
  (void)fi;
  XLOGF(INFO, "fsyncdir ino: {}, datasync: {}", ino, datasync);
}

static void nanofs_statfs(fuse_req_t req, fuse_ino_t ino) {
  (void)req;
  (void)ino;
  XLOGF(INFO, "statfs ino: {}", ino);
}

static void nanofs_setxattr(fuse_req_t req,
                            fuse_ino_t ino,
                            const char *name,
                            const char *value,
                            size_t size,
                            int flags) {
  (void)req;
  (void)ino;
  (void)name;
  (void)value;
  (void)size;
  (void)flags;
  XLOGF(INFO, "setxattr ino: {}, name: {}", ino, name);
}

static void nanofs_getxattr(fuse_req_t req, fuse_ino_t ino, const char *name, size_t size) {
  (void)req;
  (void)ino;
  (void)name;
  (void)size;
  XLOGF(INFO, "getxattr ino: {}, name: {}, size: {}", ino, name, size);
  std::string value(size, 0);
  auto res = fs.getXattr(ino, name, size, value.data());
  if (res.hasError()) {
    XLOGF(DBG, "{}:{}", std::move(res), strerror(errno));
    fuse_reply_err(req, errno);
    return;
  }

  auto sz = *res;
  if (sz <= size) {
    fuse_reply_buf(req, value.data(), sz);
  } else {
    fuse_reply_xattr(req, sz);
  }
}

static void nanofs_listxattr(fuse_req_t req, fuse_ino_t ino, size_t size) {
  (void)req;
  (void)ino;
  (void)size;
  XLOGF(INFO, "listxattr ino: {}", ino);
}

static void nanofs_removexattr(fuse_req_t req, fuse_ino_t ino, const char *name) {
  (void)req;
  (void)ino;
  (void)name;
  XLOGF(INFO, "removexattr ino: {}, name: {}", ino, name);
}

static void nanofs_access(fuse_req_t req, fuse_ino_t ino, int mask) {
  (void)req;
  (void)ino;
  (void)mask;
  XLOGF(INFO, "access ino: {}, mask: {}", ino, mask);
}

static void nanofs_create(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, struct fuse_file_info *fi) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  (void)fi;
  XLOGF(INFO, "create parent: {}, name: {}, mode: {}", parent, name, mode);

  fuse_entry_param e{};
  auto res = fs.create(parent, name, mode, fi, e);
  if (res.hasError()) {
    XLOGF(DBG, "{}", std::move(res));
    fuse_reply_err(req, errno);
    return;
  }

  fuse_reply_create(req, &e, fi);
}

static void nanofs_getlk(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct flock *lock) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)lock;
  XLOGF(INFO, "getlk ino: {}", ino);
}

static void nanofs_setlk(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct flock *lock, int sleep) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)lock;
  (void)sleep;
  XLOGF(INFO, "setlk ino: {}", ino);
}

static void nanofs_bmap(fuse_req_t req, fuse_ino_t ino, size_t blocksize, uint64_t idx) {
  (void)req;
  (void)ino;
  (void)blocksize;
  (void)idx;
  XLOGF(INFO, "bmap ino: {}", ino);
}

static void nanofs_ioctl(fuse_req_t req,
                         fuse_ino_t ino,
                         unsigned int cmd,
                         void *arg,
                         struct fuse_file_info *fi,
                         unsigned int flags,
                         const void *in_buf,
                         size_t in_bufsz,
                         size_t out_bufsz) {
  (void)req;
  (void)ino;
  (void)cmd;
  (void)arg;
  (void)fi;
  (void)flags;
  (void)in_buf;
  (void)in_bufsz;
  (void)out_bufsz;
  XLOGF(INFO, "ioctl ino: {}", ino);
}

static void nanofs_poll(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct fuse_pollhandle *ph) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)ph;
  XLOGF(INFO, "poll ino: {}", ino);
}

static void nanofs_write_buf(fuse_req_t req,
                             fuse_ino_t ino,
                             struct fuse_bufvec *bufv,
                             off_t off,
                             struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)bufv;
  (void)off;
  (void)fi;

  XLOGF(INFO, "write_buf ino: {}, off: {}", ino, off);
  auto fh = reinterpret_cast<FileHandle *>(fi->fh);
  size_t size = 0;
  for (auto i = bufv->idx; i < bufv->count; ++i) {
    assert(!(bufv->buf[i].flags & FUSE_BUF_IS_FD));
    ::lseek(fh->fd, off + size, SEEK_SET);
    ::write(fh->fd, bufv->buf[i].mem, bufv->buf[i].size);
    size += bufv->buf[i].size;
  }
  fuse_reply_write(req, size);
}

static void nanofs_retrieve_reply(fuse_req_t req,
                                  void *cookie,
                                  fuse_ino_t ino,
                                  off_t offset,
                                  struct fuse_bufvec *bufv) {
  (void)req;
  (void)cookie;
  (void)ino;
  (void)offset;
  (void)bufv;
  XLOGF(INFO, "retrieve_reply ino: {}", ino);
}

static void nanofs_forget_multi(fuse_req_t req, size_t count, struct fuse_forget_data *forgets) {
  (void)req;
  (void)count;
  (void)forgets;
  XLOGF(INFO, "forget_multi");
}

static void nanofs_flock(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, int op) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)op;
  XLOGF(INFO, "flock ino: {}", ino);
}

static void nanofs_fallocate(fuse_req_t req,
                             fuse_ino_t ino,
                             int mode,
                             off_t offset,
                             off_t length,
                             struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)mode;
  (void)offset;
  (void)length;
  (void)fi;
  XLOGF(INFO, "fallocate ino: {}", ino);
}

static void nanofs_readdirplus(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)off;
  (void)fi;
  XLOGF(INFO, "readdirplus ino: {}", ino);
}

static void nanofs_copy_file_range(fuse_req_t req,
                                   fuse_ino_t ino_in,
                                   off_t off_in,
                                   struct fuse_file_info *fi_in,
                                   fuse_ino_t ino_out,
                                   off_t off_out,
                                   struct fuse_file_info *fi_out,
                                   size_t len,
                                   int flags) {
  (void)req;
  (void)ino_in;
  (void)off_in;
  (void)fi_in;
  (void)ino_out;
  (void)off_out;
  (void)fi_out;
  (void)len;
  (void)flags;
  XLOGF(INFO, "copy_file_range ino_in: {}, ino_out: {}", ino_in, ino_out);
}

static void nanofs_lseek(fuse_req_t req, fuse_ino_t ino, off_t off, int whence, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)off;
  (void)whence;
  (void)fi;
  XLOGF(INFO, "lseek ino: {}", ino);
}

const fuse_lowlevel_ops nanofs_ops = {
    .init = nanofs_init,
    .destroy = nanofs_destroy,
    .lookup = nanofs_lookup,
    .forget = nanofs_forget,
    .getattr = nanofs_getattr,
    .setattr = nanofs_setattr,
    .readlink = nanofs_readlink,
    .mknod = nanofs_mknod,
    .mkdir = nanofs_mkdir,
    .unlink = nanofs_unlink,
    .rmdir = nanofs_rmdir,
    .symlink = nanofs_symlink,
    .rename = nanofs_rename,
    .link = nanofs_link,
    .open = nanofs_open,
    .read = nanofs_read,
    .write = nanofs_write,
    .flush = nanofs_flush,
    .release = nanofs_release,
    .fsync = nanofs_fsync,
    .opendir = nanofs_opendir,
    .readdir = nanofs_readdir,
    .releasedir = nanofs_releasedir,
    .fsyncdir = nanofs_fsyncdir,
    .statfs = nanofs_statfs,
    .setxattr = nanofs_setxattr,
    .getxattr = nanofs_getxattr,
    .listxattr = nanofs_listxattr,
    .removexattr = nanofs_removexattr,
    .access = nanofs_access,
    .create = nanofs_create,
    .getlk = nanofs_getlk,
    .setlk = nanofs_setlk,
    .bmap = nanofs_bmap,
    .ioctl = nanofs_ioctl,
    .poll = nanofs_poll,
    .write_buf = nanofs_write_buf,
    .retrieve_reply = nanofs_retrieve_reply,
    .forget_multi = nanofs_forget_multi,
    .flock = nanofs_flock,
    .fallocate = nanofs_fallocate,
    .readdirplus = nanofs_readdirplus,
    .copy_file_range = nanofs_copy_file_range,
    .lseek = nanofs_lseek,
};

const fuse_lowlevel_ops &getFuseOps() { return nanofs_ops; }

}  // namespace nanofs::fuse