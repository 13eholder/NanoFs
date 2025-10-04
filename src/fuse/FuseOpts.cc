#include <algorithm>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <fuse/FuseOps.h>
#include <fuse3/fuse.h>
#include <fuse3/fuse_lowlevel.h>
#include <vector>

#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/Status.h"
#include "common/utils/StatusCode.h"
#include "fmt/core.h"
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

class FuseClient {
 public:
  FuseClient() = default;
  ~FuseClient() = default;

  Result<Void> init() {
    RETURN_ON_ERROR(meta_->init());
    RETURN_ON_ERROR(storage_->init());
    return Void{};
  }

  Result<meta::Entry> lookUp(fuse_ino_t parent, std::string_view name) { return meta_->lookUp(parent, name); }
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

    {
      std::lock_guard<std::mutex> guard(handleMu_);
      handles_[entry->ino].push_back(std::move(handle));
      handle2ino_[fh] = entry->ino;
    }

    return std::make_pair(std::move(entry).value(), fh);
  }

  void release(uint64_t fh) {
    std::lock_guard<std::mutex> guard(handleMu_);
    if (!handle2ino_.contains(fh)) {
      return;
    }
    auto ino = handle2ino_[fh];
    auto &hs = handles_[ino];
    auto iter = std::find_if(hs.begin(), hs.end(), [fh](auto &h) { return (h->handle()) == fh; });
    if (iter != hs.end()) {
      hs.erase(iter);
    }
    if (hs.empty()) {
      handles_.erase(ino);
    }
    handle2ino_.erase(fh);
  }

 private:
  // posix semantic -> kv semantic
  std::unique_ptr<meta::MetaEngine> meta_ = meta::MetaEngine::createMetaEngine();

  std::unique_ptr<storage::StorageEngine> storage_ = storage::StorageEngine::createStorageEngine();
  // track files
  std::mutex handleMu_;
  // ino -> handles, a file may be opened by mutiple clients
  std::unordered_map<uint64_t, std::vector<storage::FileHandlePtr>> handles_;
  std::unordered_map<uint64_t, uint64_t> handle2ino_;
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
  // TODO: set timeout
  fuse_reply_entry(req, &e);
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
  XLOGF(INFO, "getattr ino: {}, fi {}", ino, (uint64_t)fi);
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
  XLOGF(INFO, "open ino: {}, fi: {}, fi->fh {}", ino, (uint64_t)fi, fi->fh);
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
  // No Lock Now, just return
  fuse_reply_err(req, 0);
}

static void nanofs_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOGF(INFO, "release ino: {}", ino);
  // TODO(ZMY): use ino
  fuseClient.release(fi->fh);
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
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  (void)fi;
  XLOGF(INFO,
        "create parent: {}, name: {}, mode: {},mode_access: {:o},mode_type: {},flags: {}",
        parent,
        name,
        mode,
        mode & 07777,
        S_ISREG(mode),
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

  XLOGF(INFO, "write_buf ino: {}, off: {}", ino, off);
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
}  // namespace nanofs::fuse

namespace nanofs::fuse {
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
