#include "meta/LocalMetaEngine.h"

#include <cassert>
#include <cstring>
#include <folly/Likely.h>
#include <string_view>
#include <sys/stat.h>

#include "common/utils/Clock.h"
#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"
#include "meta/Layout.h"

namespace nanofs::meta {

Result<Void> LocalMetaEngine::init() {
  if (db_ = kv::KVStore::create(); !db_) {
    return makeError(StatusCode::kKVStoreOpenFailed, "KVStore open failed");
  }
  struct stat st;
  if (::stat(config::fuse::kFuseMountPoint, &st) == -1) {
    return makeError(StatusCode::kPosixStatFailed, "Stat MountPoint failed");
  }

  auto batch = db_->createBatchOps();
  //   auto rootAttr = Attr::withParentIno(Type::Dir, kRootParentIno);
  auto rootAttr = Attr::defaultDirAttr();
  rootAttr.parentIno = kRootParentIno;

  DirEntry rootEntry{Type::Dir, kRootIno};
  batch->put(makeInodeKey(kRootIno), Attr::serialize(rootAttr));
  batch->put(makeDirEntryKey(kRootParentIno, kRootName), DirEntry::serialize(rootEntry));
  RETURN_ON_ERROR(batch->commit());

  return Void{};
}

Result<Inode> LocalMetaEngine::lookUp(InodeId parent, std::string_view name) {
  // dentry -> inode
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = db_->get(dKey);
  RETURN_AND_CONVERT_ON_ERROR(dValue, MetaCode::kNotFound);

  auto de = DirEntry::deserialize(*dValue);

  auto iKey = makeInodeKey(de.ino);
  auto iValue = db_->get(iKey);
  RETURN_AND_CONVERT_ON_ERROR(iValue, MetaCode::kNotFound);

  return Inode{de.type, de.ino, Attr::deserialize(*iValue)};
}

Result<Inode> LocalMetaEngine::create(InodeId parent, std::string_view name, uint16_t mode) {
  Attr attr = Attr::defaultFileAttr();
  attr.parentIno = parent;
  attr.mode = mode;

  auto wb = db_->createBatchOps();
  auto ino = nextIno_.fetch_add(1);

  auto iKey = makeInodeKey(ino);
  auto iValue = Attr::serialize(attr);
  wb->put(iKey, iValue);

  DirEntry dentry{Type::File, ino};
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = DirEntry::serialize(dentry);
  wb->put(dKey, dValue);

  wb->commit();
  return Inode{Type::File, ino, attr};
}

Result<Void> LocalMetaEngine::unlink(InodeId parent, std::string_view name) {
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = db_->get(dKey);
  RETURN_AND_CONVERT_ON_ERROR(dValue, MetaCode::kNotFound);
  auto de = DirEntry::deserialize(*dValue);

  auto iKey = makeInodeKey(de.ino);
  auto iValue = db_->get(iKey);
  RETURN_AND_CONVERT_ON_ERROR(iValue, MetaCode::kNotFound);
  auto attr = Attr::deserialize(*iValue);

  attr.link -= 1;
  if (attr.link == 0) {
    auto wb = db_->createBatchOps();
    wb->remove(iKey);
    wb->remove(dKey);
    wb->commit();
    // storage_->remove(de.ino);
    return Void{};
  }

  auto [cSec, cNSec] = nowSecAndNano();
  attr.ctime = cSec;
  attr.ctimeNsec = cNSec;
  db_->put(iKey, Attr::serialize(attr));
  return Void{};
}

Result<Attr> LocalMetaEngine::getAttr(InodeId ino) {
  auto iKey = makeInodeKey(ino);
  auto iValue = db_->get(iKey);
  RETURN_AND_CONVERT_ON_ERROR(iValue, MetaCode::kNotFound);
  return Attr::deserialize(*iValue);
}

Result<Void> LocalMetaEngine::sync(InodeId ino,
                                   std::optional<uint64_t> mtime,
                                   std::optional<uint64_t> atime,
                                   std::optional<uint64_t> size) {
  auto iKey = makeInodeKey(ino);
  auto iValue = db_->get(iKey);
  RETURN_AND_CONVERT_ON_ERROR(iValue, MetaCode::kNotFound);

  auto attr = Attr::deserialize(*iValue);
  if (mtime) {
    attr.mtime = *mtime;
  }
  if (atime) {
    attr.atime = *atime;
  }
  if (size) {
    attr.size = *size;
  }

  return db_->put(iKey, Attr::serialize(attr));
}

}  // namespace nanofs::meta