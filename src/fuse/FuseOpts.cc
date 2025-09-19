#include <folly/logging/xlog.h>
#include <fuse/FuseOps.h>
#include <fuse3/fuse.h>
#include <fuse3/fuse_lowlevel.h>

#include "common/utils/Config.h"
#include "common/utils/Define.h"
#include "common/utils/Path.h"
#include "common/utils/StatusCode.h"
#include "kv/KVStore.h"

namespace nanofs::fuse {
namespace {

class TableFs {
 public:
  TableFs() = default;

  TableFs(const TableFs &other) = delete;
  TableFs &operator=(const TableFs &other) = delete;
  TableFs(TableFs &&other) = delete;
  TableFs &operator=(TableFs &&other) = delete;

  Result<Void> init() {
    if (kv_ = kv::KVStore::create(); !kv_) {
      return makeError(StatusCode::kKVStoreOpenFailed, "KVStore open failed");
    }
    storeDir_ = Path{config::kv::kKvPath};
    return Void{};
  }

 private:
  std::unique_ptr<kv::KVStore> kv_;
  Path storeDir_;
};

}  // namespace

static TableFs fs NANOFS_UNUSED;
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
}

static void nanofs_lookup(fuse_req_t req, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)parent;
  (void)name;
  XLOG(INFO, "nanofs_lookup parent: {}, name: {}", parent, name);
}

static void nanofs_forget(fuse_req_t req, fuse_ino_t ino, uint64_t nlookup) {
  (void)req;
  (void)ino;
  (void)nlookup;
  XLOG(INFO, "nanofs_forget ino: {}, nlookup: {}", ino, nlookup);
}

static void nanofs_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "getattr ino: {}", ino);
}

static void nanofs_setattr(fuse_req_t req, fuse_ino_t ino, struct stat *attr, int to_set, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)attr;
  (void)to_set;
  (void)fi;
  XLOG(INFO, "setattr ino: {}", ino);
}

static void nanofs_mknod(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, dev_t rdev) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  (void)rdev;
  XLOG(INFO, "mknod parent: {}, name: {}, mode: {}, rdev: {}", parent, name, mode, rdev);
}

static void nanofs_mkdir(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  XLOG(INFO, "mkdir parent: {}, name: {}, mode: {}", parent, name, mode);
}

static void nanofs_rmdir(fuse_req_t req, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)parent;
  (void)name;
  XLOG(INFO, "rmdir parent: {}, name: {}", parent, name);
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
  XLOG(INFO, "rename parent: {}, name: {}, newparent: {}, newname: {}", parent, name, newparent, newname);
}

static void nanofs_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "open ino: {}", ino);
}

static void nanofs_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t offset, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)offset;
  (void)fi;
  XLOG(INFO, "read ino: {}, size: {}, offset: {}", ino, size, offset);
}

static void write(fuse_req_t req,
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
  XLOG(INFO, "write ino: {}, size: {}, offset: {}", ino, size, offset);
}

const fuse_lowlevel_ops nanofs_ops = {
    .init = nanofs_init,
    .destroy = nanofs_destroy,
    .lookup = nanofs_lookup,
    .forget = nanofs_forget,
    .getattr = nanofs_getattr,
    .setattr = nanofs_setattr,
    .readlink = nullptr,  // TODO
    .mknod = nanofs_mknod,
    .mkdir = nanofs_mkdir,
    .unlink = nullptr,  // TODO
    .rmdir = nanofs_rmdir,
    .symlink = nullptr,  // TODO
    .rename = nanofs_rename,
    .link = nullptr,  // TODO
    .open = nanofs_open,
    .read = nanofs_read,
    .write = write,
};

const fuse_lowlevel_ops &getFuseOps() { return nanofs_ops; }

}  // namespace nanofs::fuse