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
  XLOG(INFO, "write ino: {}, size: {}, offset: {}", ino, size, offset);
}

static void nanofs_readlink(fuse_req_t req, fuse_ino_t ino) {
  (void)req;
  (void)ino;
  XLOG(INFO, "readlink ino: {}", ino);
}

static void nanofs_unlink(fuse_req_t req, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)parent;
  (void)name;
  XLOG(INFO, "unlink parent: {}, name: {}", parent, name);
}

static void nanofs_symlink(fuse_req_t req, const char *link, fuse_ino_t parent, const char *name) {
  (void)req;
  (void)link;
  (void)parent;
  (void)name;
  XLOG(INFO, "symlink parent: {}, name: {}, link: {}", parent, name, link);
}

static void nanofs_link(fuse_req_t req, fuse_ino_t ino, fuse_ino_t newparent, const char *newname) {
  (void)req;
  (void)ino;
  (void)newparent;
  (void)newname;
  XLOG(INFO, "link ino: {}, newparent: {}, newname: {}", ino, newparent, newname);
}

static void nanofs_flush(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "flush ino: {}", ino);
}

static void nanofs_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "release ino: {}", ino);
}

static void nanofs_fsync(fuse_req_t req, fuse_ino_t ino, int datasync, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)datasync;
  (void)fi;
  XLOG(INFO, "fsync ino: {}, datasync: {}", ino, datasync);
}

static void nanofs_opendir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "opendir ino: {}", ino);
}

static void nanofs_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)off;
  (void)fi;
  XLOG(INFO, "readdir ino: {}, size: {}, off: {}", ino, size, off);
}

static void nanofs_releasedir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)fi;
  XLOG(INFO, "releasedir ino: {}", ino);
}

static void nanofs_fsyncdir(fuse_req_t req, fuse_ino_t ino, int datasync, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)datasync;
  (void)fi;
  XLOG(INFO, "fsyncdir ino: {}, datasync: {}", ino, datasync);
}

static void nanofs_statfs(fuse_req_t req, fuse_ino_t ino) {
  (void)req;
  (void)ino;
  XLOG(INFO, "statfs ino: {}", ino);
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
  XLOG(INFO, "setxattr ino: {}, name: {}", ino, name);
}

static void nanofs_getxattr(fuse_req_t req, fuse_ino_t ino, const char *name, size_t size) {
  (void)req;
  (void)ino;
  (void)name;
  (void)size;
  XLOG(INFO, "getxattr ino: {}, name: {}", ino, name);
}

static void nanofs_listxattr(fuse_req_t req, fuse_ino_t ino, size_t size) {
  (void)req;
  (void)ino;
  (void)size;
  XLOG(INFO, "listxattr ino: {}", ino);
}

static void nanofs_removexattr(fuse_req_t req, fuse_ino_t ino, const char *name) {
  (void)req;
  (void)ino;
  (void)name;
  XLOG(INFO, "removexattr ino: {}, name: {}", ino, name);
}

static void nanofs_access(fuse_req_t req, fuse_ino_t ino, int mask) {
  (void)req;
  (void)ino;
  (void)mask;
  XLOG(INFO, "access ino: {}, mask: {}", ino, mask);
}

static void nanofs_create(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, struct fuse_file_info *fi) {
  (void)req;
  (void)parent;
  (void)name;
  (void)mode;
  (void)fi;
  XLOG(INFO, "create parent: {}, name: {}, mode: {}", parent, name, mode);
}

static void nanofs_getlk(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct flock *lock) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)lock;
  XLOG(INFO, "getlk ino: {}", ino);
}

static void nanofs_setlk(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct flock *lock, int sleep) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)lock;
  (void)sleep;
  XLOG(INFO, "setlk ino: {}", ino);
}

static void nanofs_bmap(fuse_req_t req, fuse_ino_t ino, size_t blocksize, uint64_t idx) {
  (void)req;
  (void)ino;
  (void)blocksize;
  (void)idx;
  XLOG(INFO, "bmap ino: {}", ino);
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
  XLOG(INFO, "ioctl ino: {}", ino);
}

static void nanofs_poll(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, struct fuse_pollhandle *ph) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)ph;
  XLOG(INFO, "poll ino: {}", ino);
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
  XLOG(INFO, "write_buf ino: {}", ino);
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
  XLOG(INFO, "retrieve_reply ino: {}", ino);
}

static void nanofs_forget_multi(fuse_req_t req, size_t count, struct fuse_forget_data *forgets) {
  (void)req;
  (void)count;
  (void)forgets;
  XLOG(INFO, "forget_multi");
}

static void nanofs_flock(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi, int op) {
  (void)req;
  (void)ino;
  (void)fi;
  (void)op;
  XLOG(INFO, "flock ino: {}", ino);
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
  XLOG(INFO, "fallocate ino: {}", ino);
}

static void nanofs_readdirplus(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)size;
  (void)off;
  (void)fi;
  XLOG(INFO, "readdirplus ino: {}", ino);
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
  XLOG(INFO, "copy_file_range ino_in: {}, ino_out: {}", ino_in, ino_out);
}

static void nanofs_lseek(fuse_req_t req, fuse_ino_t ino, off_t off, int whence, struct fuse_file_info *fi) {
  (void)req;
  (void)ino;
  (void)off;
  (void)whence;
  (void)fi;
  XLOG(INFO, "lseek ino: {}", ino);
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