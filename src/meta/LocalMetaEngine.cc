#include "meta/LocalMetaEngine.h"

#include <cassert>
#include <cstring>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "common/utils/Clock.h"
#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"
#include "kv/KVOptions.h"

namespace nanofs::meta {

Result<Void> LocalMetaEngine::init() {
  kv::KVStoreOptions options;
  options.type = kv::KVStoreOptions::kLevelDB;
  options.path = config::kv::kKvPath;
  if (db_ = kv::KVStore::create(options); !db_) {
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

Result<Inode> LocalMetaEngine::mkdir(InodeId parent, std::string_view name, uint16_t mode) {
  Attr attr = Attr::defaultDirAttr();
  attr.parentIno = parent;
  attr.mode = mode | S_IFDIR;

  auto wb = db_->createBatchOps();
  auto ino = nextIno_.fetch_add(1);

  auto iKey = makeInodeKey(ino);
  auto iValue = Attr::serialize(attr);
  wb->put(iKey, iValue);

  DirEntry dentry{Type::Dir, ino};
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = DirEntry::serialize(dentry);
  wb->put(dKey, dValue);

  wb->commit();
  return Inode{Type::Dir, ino, attr};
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

Result<std::vector<Attr>> LocalMetaEngine::batchGetAttrs(const std::vector<InodeId> &inos) {
  std::vector<Attr> attrs;
  attrs.reserve(32);
  for (auto ino : inos) {
    auto iKey = makeInodeKey(ino);
    auto iValue = db_->get(iKey);
    RETURN_AND_CONVERT_ON_ERROR(iValue, MetaCode::kNotFound);
    attrs.emplace_back(Attr::deserialize(*iValue));
  }
  attrs.shrink_to_fit();
  return attrs;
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

Result<std::vector<DirEntry>> LocalMetaEngine::list(InodeId dirIno) {
  std::vector<DirEntry> dirEntries;
  dirEntries.reserve(16);

  auto iter = db_->createIterator();
  auto startKey = makeDirEntryKey(dirIno, "");

  for (iter->seek(startKey); iter->valid(); iter->next()) {
    auto key = iter->key();
    if (!key.starts_with(startKey)) {
      break;
    }

    auto de = DirEntry::deserialize(iter->value());

    de.name = key.substr(9);
    dirEntries.emplace_back(de);
  }
  dirEntries.shrink_to_fit();
  return dirEntries;
}

Result<Void> LocalMetaEngine::rmdir(InodeId parent, std::string_view name) {
  auto dKey = makeDirEntryKey(parent, name);
  return db_->remove(dKey);
}

}  // namespace nanofs::meta