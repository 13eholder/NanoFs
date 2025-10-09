#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <fuse/FuseOps.h>
#include <fuse3/fuse.h>
#include <fuse3/fuse_lowlevel.h>
#include <span>
#include <sys/types.h>
#include <vector>

#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/Status.h"
#include "common/utils/StatusCode.h"
#include "meta/Layout.h"
#include "meta/MetaEngine.h"
#include "storage/StorageEngine.h"

namespace nanofs::fuse {

#define FUSE_LOG_RETURN_ON_ERROR(req, res, err, log_level, log_fmt) \
  do {                                                              \
    if (UNLIKELY(res.hasError())) {                                 \
      fuse_reply_err(req, err);                                     \
      XLOGF(log_level, log_fmt, res.error(), strerror(err));        \
      return;                                                       \
    }                                                               \
  } while (0)

Result<meta::Type> mode2type(uint16_t mode) {
  if (S_ISDIR(mode)) {
    return meta::Type::Dir;
  } else if (S_ISREG(mode)) {
    return meta::Type::File;
  }
  return makeError(StatusCode::kUnknown, fmt::format("unsupported mode: {}", mode));
}

struct InodeCacheEntry {
  meta::Entry e;
  int ref{0};
};

class FuseClient {
 public:
  FuseClient() = default;
  ~FuseClient() = default;

  Result<Void> init() {
    RETURN_ON_ERROR(meta_->init());
    RETURN_ON_ERROR(storage_->init());
    return Void{};
  }

  Result<meta::Entry> lookUp(fuse_ino_t parent, std::string_view name) {
    auto ino = meta_->lookUpIno(parent, name);
    RETURN_ON_ERROR(ino);

    {
      auto wlock = inoCache.wlock();
      if (wlock->contains(*ino)) {
        ++wlock->at(*ino).ref;
        return wlock->at(*ino).e;
      }
    }

    auto entry = meta_->lookUpEntry(*ino, name);
    RETURN_ON_ERROR(entry);
    inoCache.wlock()->emplace(*ino, InodeCacheEntry{entry.value(), 1});
    return entry;
  }

  Result<std::pair<meta::Entry, uint64_t>> create(fuse_ino_t parent,
                                                  std::string_view name,
                                                  uint16_t mode,
                                                  uint32_t flags) {
    auto type = mode2type(mode);
    RETURN_ON_ERROR(type);
    auto entry = meta_->mkNod(parent, name, *type, mode);
    RETURN_ON_ERROR(entry);

    auto handleRes = storage_->openFile(entry->ino, name, mode, flags);
    RETURN_ON_ERROR(handleRes);
    auto handle = std::move(handleRes).value();
    auto fh = handle->handle();

    handles_.withWLock([&](auto &wlock) { wlock[entry->ino].push_back(std::move(handle)); });

    inoCache.wlock()->emplace(entry->ino, InodeCacheEntry{entry.value(), 1});

    return std::make_pair(std::move(entry).value(), fh);
  }

  Result<uint64_t> open(fuse_ino_t ino, uint32_t flags) {
    auto name = inoCache.withWLock([ino](auto &wlock) {
      ++wlock[ino].ref;
      return wlock[ino].e.name;
    });

    auto handleRes = storage_->openFile(ino, name, 0, flags);
    RETURN_ON_ERROR(handleRes);
    auto handle = std::move(handleRes).value();
    auto fh = handle->handle();
    handles_.withWLock([&](auto &wlock) { wlock[ino].push_back(std::move(handle)); });
    return fh;
  }

  ssize_t getXattr(fuse_ino_t ino, std::string_view key, std::span<char> value) {
    return meta_->getXattr(ino, key, value);
  }

  Result<size_t> write(fuse_ino_t ino, uint64_t fh, uint64_t off, std::span<const char> buf) {
    return handles_.withRLock([&](auto &rlock) {
      auto &hs = rlock.at(ino);
      auto iter = std::find_if(hs.begin(), hs.end(), [fh](auto &h) { return (h->handle()) == fh; });
      auto handle = iter->get();
      return handle->write(off, buf);
    });
  }

  Result<meta::Attr> getAttr(fuse_ino_t ino) {
    if (auto rlock = inoCache.rlock(); rlock->contains(ino)) {
      return rlock->at(ino).e.attr;
    }
    assert(ino == 1);
    return meta_->getAttr(ino, meta::kRootName);
  }

  Result<Void> unlink(fuse_ino_t parent, std::string_view name) { return meta_->unlink(parent, name); }

  void forget_one(fuse_ino_t ino, uint64_t n) {
    auto closed = inoCache.withWLock([&](auto &wlock) {
      wlock[ino].ref -= n;
      if (wlock[ino].ref <= 0) {
        wlock.erase(ino);
        XLOGF(DBG, "fuseClient release meta cache {}", ino);
        return true;
      }
      return false;
    });
    // 使用本地存储时内核会对fd引用计数,不需要手动操作
    (void)closed;
  }

  void release(fuse_ino_t ino, uint64_t fh) {
    handles_.withWLock([&](auto &wlock) {
      auto &hs = wlock[ino];
      auto iter = std::find_if(hs.begin(), hs.end(), [fh](auto &h) { return (h->handle()) == fh; });
      if (iter != hs.end()) {
        hs.erase(iter);
      }
      if (hs.empty()) {
        wlock.erase(ino);
      }
    });
  }

 private:
  // posix semantic -> kv semantic
  std::unique_ptr<meta::MetaEngine> meta_ = meta::MetaEngine::createMetaEngine();

  std::unique_ptr<storage::StorageEngine> storage_ = storage::StorageEngine::createStorageEngine();
  // track files
  // ino -> handles, a file may be opened by mutiple clients
  // release时释放
  folly::Synchronized<std::unordered_map<fuse_ino_t, std::vector<storage::FileHandlePtr>>> handles_;
  // open & lookup & link 时增加引用计数
  // forget 时减少引用计数
  // 引用计数为0时移除
  folly::Synchronized<std::unordered_map<fuse_ino_t, InodeCacheEntry>> inoCache;
};

static FuseClient fuseClient;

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
  (void)req;
  (void)parent;
  (void)name;
  XLOGF(INFO, "nanofs_lookup parent: {}, name: {}", parent, name);

  auto entry = fuseClient.lookUp(parent, name);
  FUSE_LOG_RETURN_ON_ERROR(req, entry, ENOENT, DBG, "nanofs_lookup error {}:{}");

  fuse_entry_param e{};
  e.ino = entry->ino;
  e.attr.st_mode = entry->attr.mode;
  e.attr.st_nlink = entry->attr.link;
  e.attr.st_size = entry->attr.size;
  e.attr_timeout = config::fuse::kTimeout;
  e.entry_timeout = config::fuse::kTimeout;
  fuse_reply_entry(req, &e);
}

static void nanofs_forget(fuse_req_t req, fuse_ino_t ino, uint64_t nlookup) {
  XLOGF(INFO, "nanofs_forget ino: {}, nlookup: {}", ino, nlookup);

  fuseClient.forget_one(ino, nlookup);

  fuse_reply_none(req);
}

static void nanofs_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)fi;
  XLOGF(INFO, "getattr ino: {}", ino);

  auto res = fuseClient.getAttr(ino);
  FUSE_LOG_RETURN_ON_ERROR(req, res, ENOENT, DBG, "nanofs_getattr error: {}:{}");
  struct stat st {};
  st.st_mode = res->mode;
  st.st_nlink = res->link;
  st.st_size = res->size;
  fuse_reply_attr(req, &st, config::fuse::kTimeout);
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

  XLOGF(INFO, "nanofs_open ino: {}, fi->fh {}, fi->flags: {}", ino, fi->fh, fi->flags);

  auto res = fuseClient.open(ino, fi->flags);
  FUSE_LOG_RETURN_ON_ERROR(req, res, errno, DBG, "nanofs_open error: {}:{}");

  fi->fh = *res;

  fuse_reply_open(req, fi);
}

static void nanofs_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t offset, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)offset;
  (void)fi;
  XLOGF(INFO, "nanofs_read ino: {}, size: {}, offset: {}", ino, size, offset);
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
  XLOGF(INFO, "nanofs_unlink parent: {}, name: {}", parent, name);
  auto res = fuseClient.unlink(parent, name);
  FUSE_LOG_RETURN_ON_ERROR(req, res, ENOENT, DBG, "nanofs_unlink error: {}:{}");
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
  XLOGF(INFO, "flush ino: {}", ino);
  // No Lock Now, just return
  fuse_reply_err(req, 0);
}

static void nanofs_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  XLOGF(INFO, "release ino: {}, fh: {}", ino, fi->fh);
  fuseClient.release(ino, fi->fh);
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

  std::span<char> value;
  char *buf{nullptr};
  if (UNLIKELY(size != 0)) {
    buf = new char[size];
    value = std::span<char>(buf, size);
  }
  auto res = fuseClient.getXattr(ino, name, value);
  if (LIKELY(res == -1)) {
    fuse_reply_err(req, errno);
  }

  if (LIKELY(size == 0 && res > 0)) {
    fuse_reply_xattr(req, res);
  }

  if (UNLIKELY(size > 0 && res > 0)) {
    fuse_reply_buf(req, buf, res);
  }

  if (UNLIKELY(buf != nullptr)) {
    delete[] buf;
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
  // TODO(ZMY): impl access
  fuse_reply_err(req, 0);
}

static void nanofs_create(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, struct fuse_file_info *fi) {
  XLOGF(INFO,
        "nanofs_create parent: {}, name: {}, mode: {}, mode_access: {:o},flags: {}",
        parent,
        name,
        mode,
        mode & 07777,
        fi->flags);

  auto res = fuseClient.create(parent, name, mode, fi->flags);
  FUSE_LOG_RETURN_ON_ERROR(req, res, StatusCode::toErrno(res.error().code()), DBG, "nanofs_create error: {}:{}");

  auto [entry, fh] = std::move(res).value();
  fuse_entry_param e{};
  e.ino = entry.ino;
  //   e.attr_timeout = 1.0;
  //   e.entry_timeout = 1.0;
  entry.toStat(e.attr);
  fi->fh = fh;
  // TODO: set timeout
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

  XLOGF(INFO, "write_buf ino: {}, off: {}, fh: {}", ino, off, fi->fh);
  size_t count{0};
  auto memOff = bufv->off;
  for (auto i = bufv->idx; i < bufv->count; i++) {
    auto buf = bufv->buf[i];
    // DFS不可能出现FD_SPLICE
    assert(!(buf.flags & FUSE_BUF_IS_FD));
    char *data = (char *)buf.mem + memOff;
    size_t size = buf.size - memOff;
    while (size) {
      auto res = fuseClient.write(ino, fi->fh, off, {data, size});
      if (UNLIKELY(res.hasError())) {
        fuse_reply_err(req, errno);
        return;
      }
      data += res.value();
      off += res.value();
      size -= res.value();
      count += res.value();
    }
    memOff = 0;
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
