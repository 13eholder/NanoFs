#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <folly/Likely.h>
#include <folly/ScopeGuard.h>
#include <folly/Synchronized.h>
#include <folly/logging/xlog.h>
#include <fuse/FuseOps.h>
#include <fuse3/fuse.h>
#include <fuse3/fuse_lowlevel.h>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <sys/types.h>
#include <utility>

#include "common/utils/Clock.h"
#include "common/utils/Config.h"
#include "common/utils/Define.h"
#include "common/utils/Result.h"
#include "common/utils/Status.h"
#include "common/utils/StatusCode.h"
#include "meta/Layout.h"
#include "meta/MetaEngine.h"
#include "storage/FileEngine.h"
#include "storage/StorageEngine.h"

namespace nanofs {
namespace {

NANOFS_UNUSED Result<meta::Type> mode2type(uint16_t mode) {
  if (S_ISDIR(mode)) {
    return meta::Type::Dir;
  } else if (S_ISREG(mode)) {
    return meta::Type::File;
  }
  return makeError(StatusCode::kUnknown, fmt::format("unsupported mode: {}", mode));
}

struct RcInode {
  struct DynamicAttr {
    std::optional<uint64_t> atime;
    std::optional<uint64_t> mtime;
    std::optional<uint64_t> length;
  };

  meta::Inode ino;
  int ref;
  folly::Synchronized<DynamicAttr> dynAttr;

  RcInode(meta::Inode ino, int ref)
      : ino(std::move(ino)),
        ref(ref) {
    auto wGuard = dynAttr.wlock();
    wGuard->length = ino.attr.size;
  }
};

struct FileHandle {
  std::shared_ptr<RcInode> inode;
};

struct FuseClient {
 public:
  FuseClient() = default;
  ~FuseClient() = default;

  Result<Void> init() {
    storageCli = storage::StorageEngine::createStorageEngine();
    metaCli = meta::MetaEngine::createMetaEngine(storageCli);

    RETURN_ON_ERROR(metaCli->init());
    RETURN_ON_ERROR(storageCli->init());

    inodes.lock()->emplace(meta::kRootIno, std::make_shared<RcInode>(meta::Inode{}, 2));
    return Void{};
  }

  // posix semantic -> kv semantic
  std::shared_ptr<meta::MetaEngine> metaCli;

  std::shared_ptr<storage::StorageEngine> storageCli;

  // a file may be opened by mutiple clients, create fh when open, destroy fh when release
  // do not using map to track
  //   folly::Synchronized<std::unordered_map<fuse_ino_t, std::vector<storage::FileHandlePtr>>> handles_;

  // open & lookup & link 时增加引用计数
  // forget 时减少引用计数
  // 引用计数为0时移除
  folly::Synchronized<std::unordered_map<fuse_ino_t, std::shared_ptr<RcInode>>, std::mutex> inodes;
};

FuseClient fuseClient;

void handleError(fuse_req_t req, const Status &err, bool entry = false) {
  if (err.code() == MetaCode::kNotFound) {
    XLOGF(DBG, "handleError ({},{})", err.code(), err.message());
  } else {
    XLOGF(INFO, "handleError ({},{})", err.code(), err.message());
  }

  if (entry && err.code() == MetaCode::kNotFound && config::fuse::kNegativeTimeout) {
    fuse_entry_param e{};
    e.entry_timeout = config::fuse::kNegativeTimeout;
    fuse_reply_entry(req, &e);
    return;
  }
  auto eno = StatusCode::toErrno(err.code());
  fuse_reply_err(req, eno);
}
void initEntry(fuse_entry_param *e) {
  e->entry_timeout = config::fuse::kEntryTimeout;
  e->attr_timeout = config::fuse::kAttrTimeout;
}

void fillStat(struct stat &st, meta::Inode &inode) {
  st.st_dev = st.st_rdev = 0;
  st.st_ino = inode.ino;
  st.st_mode = inode.attr.mode;
  st.st_nlink = inode.attr.link;
  st.st_size = inode.attr.size;
  st.st_atim.tv_sec = inode.attr.atime;
  st.st_mtim.tv_sec = inode.attr.mtime;
  st.st_ctim.tv_sec = inode.attr.ctime;
  st.st_atim.tv_nsec = inode.attr.atimeNsec;
  st.st_mtim.tv_nsec = inode.attr.mtimeNsec;
  st.st_ctim.tv_nsec = inode.attr.ctimeNsec;
  st.st_blksize = 4096;
}

std::shared_ptr<RcInode> inodeOf(meta::InodeId ino) {
  auto guard = fuseClient.inodes.lock();
  if (guard->contains(ino)) {
    return guard->at(ino);
  }
  return nullptr;
}

std::shared_ptr<RcInode> inodeOf(meta::InodeId ino, fuse_file_info *fi) {
  if (fi && fi->fh) {
    return reinterpret_cast<FileHandle *>(fi->fh)->inode;
  }
  return inodeOf(ino);
}

void addEntry(meta::Inode inode, fuse_entry_param *e) {
  if (e) {
    fillStat(e->attr, inode);
    e->ino = e->attr.st_ino;
  }

  auto guard = fuseClient.inodes.lock();
  if (guard->contains(inode.ino)) {
    guard->at(inode.ino)->ref++;
    return;
  }
  guard->emplace(inode.ino, std::make_shared<RcInode>(std::move(inode), 1));
}

bool removeEntry(meta::InodeId ino, int n) {
  auto inode = inodeOf(ino);
  if (!inode) {
    return false;
  }

  auto guard = fuseClient.inodes.lock();
  if (inode->ref >= n) {
    inode->ref -= n;
  } else {
    XLOGF(ERR, "RcInode ref error");
  }
  if (inode->ref == 0) {
    guard->erase(ino);
    return true;
  }
  return false;
}

}  // namespace
}  // namespace nanofs

namespace nanofs::fuse {

Result<Void> InitFs() { return fuseClient.init(); }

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
}

// 根据parent ino 和 file name 返回 stat
static void nanofs_lookup(fuse_req_t req, fuse_ino_t parent, const char *name) {
  XLOGF(DBG, "nanofs_lookup parent: {}, name: {}", parent, name);

  auto res = fuseClient.metaCli->lookUp(parent, name);

  if (res.hasError()) {
    handleError(req, res.error(), true);
    return;
  }

  fuse_entry_param e{};
  initEntry(&e);
  addEntry(res.value(), &e);
  fuse_reply_entry(req, &e);
}

static void nanofs_forget(fuse_req_t req, fuse_ino_t ino, uint64_t nlookup) {
  XLOGF(DBG, "nanofs_forget ino: {}, nlookup: {}", ino, nlookup);
  if (removeEntry(ino, nlookup)) {
  }
  fuse_reply_none(req);
}

static void nanofs_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  XLOGF(DBG, "getattr ino: {}, fi: {}, fh: {}", ino, (uintptr_t)fi, fi ? fi->fh : -1);

  auto res = fuseClient.metaCli->getAttr(ino);
  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }
  meta::Inode inode;
  inode.ino = ino;
  inode.attr = std::move(res).value();

  if (auto inodeCached = inodeOf(ino); inodeCached) {
    auto guard = inodeCached->dynAttr.rlock();
    if (guard->mtime) {
      inode.attr.mtime = *guard->mtime;
    }
    if (guard->atime) {
      inode.attr.atime = *guard->atime;
    }
    if (guard->length) {
      inode.attr.size = *guard->length;
    }
  }

  struct stat st {};
  fillStat(st, inode);
  fuse_reply_attr(req, &st, config::fuse::kAttrTimeout);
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
  // write-back模式下,只写标志打开的文件也会发送读请求;append标志位由内核处理,不需要
  if ((fi->flags & O_ACCMODE) == O_WRONLY) {
    fi->flags &= ~O_ACCMODE;
    fi->flags |= O_RDWR;
  }

  if (fi->flags & O_APPEND) {
    fi->flags &= ~O_APPEND;
  }

  XLOGF(DBG, "nanofs_open ino: {}, fi->fh {}, fi->flags: {}", ino, fi->fh, fi->flags);

  auto inode = inodeOf(ino, fi);
  fi->fh = reinterpret_cast<uintptr_t>(new FileHandle{std::move(inode)});
  fuse_reply_open(req, fi);
}

static void nanofs_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t offset, struct fuse_file_info *fi) {
  (void)fi;
  XLOGF(DBG, "nanofs_read ino: {}, size: {}, offset: {}", ino, size, offset);

  char *buf = new char[size];
  SCOPE_EXIT { delete[] buf; };

  uint64_t index = offset / storage::kBlockSize;
  offset %= storage::kBlockSize;
  meta::ChunkId chunk{ino, index};

  auto res = fuseClient.storageCli->read(chunk, offset, {buf, size});

  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }

  fuse_reply_buf(req, buf, *res);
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
  XLOGF(DBG, "nanofs_unlink parent: {}, name: {}", parent, name);
  if (auto res = fuseClient.metaCli->unlink(parent, name); res.hasError()) {
    handleError(req, res.error());
    return;
  }

  fuse_reply_err(req, 0);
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
  (void)fi;
  XLOGF(DBG, "flush ino: {}", ino);
  // 确保数据落盘并更新元数据
  if (auto res = fuseClient.storageCli->flush(meta::ChunkId{ino, 0}); res.hasError()) {
    handleError(req, res.error());
    return;
  }
  auto inode = inodeOf(ino, fi);
  auto guard = inode->dynAttr.wlock();
  auto mtime = guard->mtime;
  auto atime = guard->atime;
  auto length = guard->length;
  guard.unlock();

  if (auto res = fuseClient.metaCli->sync(ino, mtime, atime, length); res.hasError()) {
    handleError(req, res.error());
    return;
  }

  fuse_reply_err(req, 0);
}

static void nanofs_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  XLOGF(DBG, "release ino: {}, fh: {}", ino, fi->fh);

  delete reinterpret_cast<FileHandle *>(fi->fh);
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

// static void nanofs_setxattr(fuse_req_t req,
//                             fuse_ino_t ino,
//                             const char *name,
//                             const char *value,
//                             size_t size,
//                             int flags) {
//   (void)req;
//   (void)ino;
//   (void)name;
//   (void)value;
//   (void)size;
//   (void)flags;
//   XLOGF(INFO, "setxattr ino: {}, name: {}", ino, name);
// }

// static void nanofs_getxattr(fuse_req_t req, fuse_ino_t ino, const char *name, size_t size) {
//   (void)req;
//   (void)ino;
//   (void)name;
//   (void)size;
//   XLOGF(INFO, "getxattr ino: {}, name: {}, size: {}", ino, name, size);

//   std::span<char> value;
//   char *buf{nullptr};
//   if (UNLIKELY(size != 0)) {
//     buf = new char[size];
//     value = std::span<char>(buf, size);
//   }
//   auto res = fuseClient.getXattr(ino, name, value);
//   if (LIKELY(res == -1)) {
//     fuse_reply_err(req, errno);
//   }

//   if (LIKELY(size == 0 && res > 0)) {
//     fuse_reply_xattr(req, res);
//   }

//   if (UNLIKELY(size > 0 && res > 0)) {
//     fuse_reply_buf(req, buf, res);
//   }

//   if (UNLIKELY(buf != nullptr)) {
//     delete[] buf;
//   }
// }

// static void nanofs_listxattr(fuse_req_t req, fuse_ino_t ino, size_t size) {
//   (void)req;
//   (void)ino;
//   (void)size;
//   XLOGF(INFO, "listxattr ino: {}", ino);
// }

// static void nanofs_removexattr(fuse_req_t req, fuse_ino_t ino, const char *name) {
//   (void)req;
//   (void)ino;
//   (void)name;
//   XLOGF(INFO, "removexattr ino: {}, name: {}", ino, name);
// }

static void nanofs_access(fuse_req_t req, fuse_ino_t ino, int mask) {
  XLOGF(DBG, "access ino: {}, mask: {}", ino, mask);
  // TODO(ZMY): impl access
  fuse_reply_err(req, 0);
}

static void nanofs_create(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, struct fuse_file_info *fi) {
  XLOGF(DBG,
        "nanofs_create parent: {}, name: {}, mode: {}, mode_access: {:o},flags: {}",
        parent,
        name,
        mode,
        mode & 07777,
        fi->flags);

  auto res = fuseClient.metaCli->create(parent, name, mode);
  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }

  fuse_entry_param e{};
  initEntry(&e);
  addEntry(res.value(), &e);

  auto inode = inodeOf(e.ino);
  assert(inode);
  fi->fh = reinterpret_cast<uintptr_t>(new FileHandle{std::move(inode)});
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

// static void nanofs_poll(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct fuse_pollhandle *ph) {
//   (void)req;
//   (void)ino;
//   (void)fi;
//   (void)ph;
//   XLOGF(INFO, "poll ino: {}", ino);
// }

static void nanofs_write_buf(fuse_req_t req,
                             fuse_ino_t ino,
                             struct fuse_bufvec *bufv,
                             off_t off,
                             struct fuse_file_info *fi) {
  XLOGF(DBG, "write_buf ino: {}, off: {}, fh: {}", ino, off, fi->fh);

  size_t count{0};
  auto memOff = bufv->off;
  for (auto i = bufv->idx; i < bufv->count; i++) {
    auto buf = bufv->buf[i];
    // DFS不可能出现FD_SPLICE
    assert(!(buf.flags & FUSE_BUF_IS_FD));
    char *data = (char *)buf.mem + memOff;
    size_t size = buf.size - memOff;
    while (size) {
      uint64_t offset = off / storage::kBlockSize;
      off %= storage::kBlockSize;
      meta::ChunkId chunk{ino, offset};
      auto res = fuseClient.storageCli->write(chunk, off, {data, size});
      data += res.value();
      off += res.value();
      size -= res.value();
      count += res.value();
    }
    memOff = 0;
  }

  {
    auto fh = (FileHandle *)fi->fh;
    auto lengthHint = off + count;
    auto guard = fh->inode->dynAttr.wlock();
    if (lengthHint > fh->inode->ino.attr.size && (!guard->length || lengthHint > *guard->length)) {
      guard->length = lengthHint;
    }
    auto [sec, _] = nowSecAndNano();
    guard->mtime = sec;
  }

  fuse_reply_write(req, count);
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
  XLOGF(INFO, "forget_multi , forgets: ino {}, nlookup {}", forgets->ino, forgets->nlookup);
  fuse_reply_none(req);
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

// static void nanofs_copy_file_range(fuse_req_t req,
//                                    fuse_ino_t ino_in,
//                                    off_t off_in,
//                                    struct fuse_file_info *fi_in,
//                                    fuse_ino_t ino_out,
//                                    off_t off_out,
//                                    struct fuse_file_info *fi_out,
//                                    size_t len,
//                                    int flags) {
//   (void)req;
//   (void)ino_in;
//   (void)off_in;
//   (void)fi_in;
//   (void)ino_out;
//   (void)off_out;
//   (void)fi_out;
//   (void)len;
//   (void)flags;
//   XLOGF(INFO, "copy_file_range ino_in: {}, ino_out: {}", ino_in, ino_out);
// }

NANOFS_UNUSED static void nanofs_lseek(fuse_req_t req,
                                       fuse_ino_t ino,
                                       off_t off,
                                       int whence,
                                       struct fuse_file_info *fi) {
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
    .setxattr = nullptr,
    .getxattr = nullptr,
    .listxattr = nullptr,
    .removexattr = nullptr,
    .access = nanofs_access,
    .create = nanofs_create,
    .getlk = nanofs_getlk,
    .setlk = nanofs_setlk,
    .bmap = nanofs_bmap,
    .ioctl = nanofs_ioctl,
    .poll = nullptr,
    .write_buf = nanofs_write_buf,
    .retrieve_reply = nanofs_retrieve_reply,
    .forget_multi = nanofs_forget_multi,
    .flock = nanofs_flock,
    .fallocate = nanofs_fallocate,
    .readdirplus = nanofs_readdirplus,
    .copy_file_range = nullptr,
    .lseek = nullptr,
};

const fuse_lowlevel_ops &getFuseOps() { return nanofs_ops; }

}  // namespace nanofs::fuse
