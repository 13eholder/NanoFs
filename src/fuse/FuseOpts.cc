#include <atomic>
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
#include <linux/limits.h>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <utility>
#include <vector>

#include "common/utils/Clock.h"
#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/Status.h"
#include "common/utils/StatusCode.h"
#include "meta/MetaEngine.h"
#include "rpc/Request.h"
#include "storage/StorageTarget.h"

namespace nanofs {
namespace {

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

struct DirHandle {
  uint64_t dirId;
};

struct FuseClient {
 public:
  FuseClient() = default;
  ~FuseClient() = default;

  Result<Void> init() {
    storageCli = storage::StorageTarget::create();
    metaCli = meta::MetaEngine::createMetaEngine();

    RETURN_ON_ERROR(metaCli->init());
    RETURN_ON_ERROR(storageCli->init(config::fuse::kFuseStorePath));

    inodes.lock()->emplace(meta::kRootIno, std::make_shared<RcInode>(meta::Inode{}, 2));
    return Void{};
  }

  // posix semantic -> kv semantic
  std::shared_ptr<meta::MetaEngine> metaCli;

  std::shared_ptr<storage::StorageTarget> storageCli;

  // a file may be opened by mutiple clients, create fh when open, destroy fh when release
  // do not using map to track
  //   folly::Synchronized<std::unordered_map<fuse_ino_t, std::vector<storage::FileHandlePtr>>> handles_;

  // open & lookup & link 时增加引用计数
  // forget 时减少引用计数
  // 引用计数为0时移除
  folly::Synchronized<std::unordered_map<fuse_ino_t, std::shared_ptr<RcInode>>, std::mutex> inodes;

  std::atomic_uint64_t nextDirIno = 1;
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
  XLOGF(DBG, "nanofs_lookup parent: {}, name: {}, tid: {}", parent, name, fuse_req_ctx(req)->pid);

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
  XLOGF(DBG, "nanofs_forget ino: {}, nlookup: {}, tid: {}", ino, nlookup, fuse_req_ctx(req)->pid);
  if (removeEntry(ino, nlookup)) {
  }
  fuse_reply_none(req);
}

static void nanofs_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  XLOGF(DBG, "getattr ino: {}, tid: {}", ino, fuse_req_ctx(req)->pid);

  auto res = fuseClient.metaCli->getAttr(ino);
  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }
  meta::Inode inode;
  inode.ino = ino;
  inode.attr = std::move(res).value();

  if (auto inodeCached = inodeOf(ino, fi); inodeCached) {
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

  struct stat st{};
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
  XLOGF(DBG, "mkdir parent: {}, name: {}, mode: {},tid: {}", parent, name, mode, fuse_req_ctx(req)->pid);

  auto res = fuseClient.metaCli->mkdir(parent, name, mode);
  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }

  fuse_entry_param e{};
  initEntry(&e);
  addEntry(res.value(), &e);
  fuse_reply_entry(req, &e);
}

static void nanofs_rmdir(fuse_req_t req, fuse_ino_t parent, const char *name) {
  XLOGF(DBG, "rmdir parent: {}, name: {}, tid: {}", parent, name, fuse_req_ctx(req)->pid);
  fuseClient.metaCli->rmdir(parent, name);
  fuse_reply_err(req, 0);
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

  auto res = fuseClient.storageCli->readChunk(chunk, offset, {buf, size});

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
  XLOGF(DBG, "write ino: {}, size: {}, offset: {}", ino, size, offset);

  uint64_t index = offset / storage::kBlockSize;
  offset %= storage::kBlockSize;

  meta::UpdateReq updateReq;
  updateReq.chunkId.inodeId = ino;
  updateReq.chunkId.chunkId = index;
  updateReq.offset = offset;
  updateReq.buf = {buf, size};

  auto res = fuseClient.storageCli->updateChunk(updateReq);

  if (res.hasError()) {
    handleError(req, res.error());
    return;
  }

  auto count = (uint64_t)*res;

  {
    auto fh = (FileHandle *)fi->fh;
    auto lengthHint = offset + count;
    auto guard = fh->inode->dynAttr.wlock();
    if (lengthHint > fh->inode->ino.attr.size && (!guard->length || lengthHint > *guard->length)) {
      guard->length = lengthHint;
    }
    auto [sec, _] = nowSecAndNano();
    guard->mtime = sec;
  }

  fuse_reply_write(req, count);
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
  XLOGF(DBG, "opendir ino: {}", ino);

  auto did = fuseClient.nextDirIno.fetch_add(1);
  fi->fh = (uintptr_t)new DirHandle{did};

  fuse_reply_open(req, fi);
}

static void nanofs_releasedir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi) {
  XLOGF(DBG, "releasedir ino: {}", ino);

  delete (DirHandle *)fi->fh;

  fuse_reply_err(req, 0);
}

static void nanofs_statfs(fuse_req_t req, fuse_ino_t ino) {
  XLOGF(DBG, "statfs ino: {}", ino);

  struct ::statvfs buf{};
  buf.f_namemax = NAME_MAX;
  buf.f_bsize = buf.f_frsize = 4 << 10;
  buf.f_blocks = buf.f_bfree = buf.f_bavail = 1 << 20;
  fuse_reply_statfs(req, &buf);
}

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

// static void nanofs_write_buf(fuse_req_t req,
//                              fuse_ino_t ino,
//                              struct fuse_bufvec *bufv,
//                              off_t off,
//                              struct fuse_file_info *fi) {
//   XLOGF(DBG, "write_buf ino: {}, off: {}, fh: {}", ino, off, fi->fh);

//   size_t count{0};
//   auto memOff = bufv->off;
//   for (auto i = bufv->idx; i < bufv->count; i++) {
//     auto buf = bufv->buf[i];
//     // DFS不可能出现FD_SPLICE
//     assert(!(buf.flags & FUSE_BUF_IS_FD));
//     char *data = (char *)buf.mem + memOff;
//     size_t size = buf.size - memOff;
//     while (size) {
//       uint64_t offset = off / storage::kBlockSize;
//       off %= storage::kBlockSize;
//       meta::ChunkId chunk{ino, offset};
//       auto res = fuseClient.storageCli->write(chunk, off, {data, size});
//       data += res.value();
//       off += res.value();
//       size -= res.value();
//       count += res.value();
//     }
//     memOff = 0;
//   }

//   {
//     auto fh = (FileHandle *)fi->fh;
//     auto lengthHint = off + count;
//     auto guard = fh->inode->dynAttr.wlock();
//     if (lengthHint > fh->inode->ino.attr.size && (!guard->length || lengthHint > *guard->length)) {
//       guard->length = lengthHint;
//     }
//     auto [sec, _] = nowSecAndNano();
//     guard->mtime = sec;
//   }

//   fuse_reply_write(req, count);
// }

static void nanofs_readdirplus(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi) {
  (void)fi;
  XLOGF(DBG, "readdirplus ino: {},size: {}, off: {}", ino, size, off);

  auto dentsRes = fuseClient.metaCli->list(ino);
  if (dentsRes.hasError()) {
    handleError(req, dentsRes.error());
    return;
  }
  auto dents = std::move(dentsRes).value();
  std::vector<meta::InodeId> queryInodes;
  auto last = off;
  uint64_t cursize = 0;
  while ((size_t)last < dents.size()) {
#define FUSE_NAME_OFFSET_DIRENTPLUS \
  152  // struct fuse_entry_out entry_out 128 bytes + struct fuse_dirent dirent 24 bytes
#define FUSE_REC_ALIGN(x) (((x) + sizeof(uint64_t) - 1) & ~(sizeof(uint64_t) - 1))
#define FUSE_DIRENT_ALIGN(x) FUSE_REC_ALIGN(x)

    auto entsize = FUSE_DIRENT_ALIGN(FUSE_NAME_OFFSET_DIRENTPLUS + dents[last].name.size());
    if (cursize + entsize < size) {
      cursize += entsize;
      last++;
    } else {
      break;
    }
  }
  queryInodes.reserve(last - off);
  for (auto i = off; i < last; i++) {
    queryInodes.push_back(dents[i].ino);
  }

  auto attrsRes = fuseClient.metaCli->batchGetAttrs(queryInodes);
  if (attrsRes.hasError()) {
    handleError(req, attrsRes.error());
    return;
  }

  auto attrs = std::move(attrsRes).value();
  auto rem = size;
  auto buf = std::make_unique<char[]>(size);
  auto p = buf.get();

  for (auto i = off; i < last; i++) {
    struct fuse_entry_param e{};
    initEntry(&e);
    addEntry(meta::Inode{dents[i].type, dents[i].ino, attrs[i - off]}, &e);

    auto entsize = fuse_add_direntry_plus(req, p, rem, dents[i].name.data(), &e, i + 1);
    if (entsize > rem) {
      removeEntry(queryInodes[i], 1);
      break;
    }
    p += entsize;
    rem -= entsize;
  }

  fuse_reply_buf(req, buf.get(), size - rem);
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
    .readdir = nullptr,
    .releasedir = nanofs_releasedir,
    .fsyncdir = nullptr,
    .statfs = nanofs_statfs,
    .setxattr = nullptr,
    .getxattr = nullptr,
    .listxattr = nullptr,
    .removexattr = nullptr,
    .access = nanofs_access,
    .create = nanofs_create,
    .getlk = nullptr,
    .setlk = nullptr,
    .bmap = nullptr,
    .ioctl = nanofs_ioctl,
    .poll = nullptr,
    .write_buf = nullptr,
    .retrieve_reply = nullptr,
    .forget_multi = nullptr,
    .flock = nullptr,
    .fallocate = nullptr,
    .readdirplus = nanofs_readdirplus,
    .copy_file_range = nullptr,
    .lseek = nullptr,
};

const fuse_lowlevel_ops &getFuseOps() { return nanofs_ops; }

}  // namespace nanofs::fuse
