#include "meta/LocalMetaEngine.h"

#include <sys/stat.h>

#include "common/utils/Config.h"

namespace nanofs::meta {

Result<Void> LocalMetaEngine::init() {
  if (::stat(config::fuse::kFuseMountPoint, &rootStat_) != 0) {
    return makeError(StatusCode::kPosixStatFailed, "stat failed");
  }

  if (db_ = kv::KVStore::create(); !db_) {
    return makeError(StatusCode::kKVStoreOpenFailed, "KVStore open failed");
  }
  auto batch = db_->createBatchOps();
  Attr rootAttr{.mode = 0, .link = 1 /*TODO:Support . */, .size = 4096};
  DirEntry rootEntry{.type = Type::Dir, .ino = kRootIno};
  batch->put(makeInodeKey(kRootParentIno, kRootName), Attr::serialize(rootAttr));
  batch->put(makeDirEntryKey(kRootParentIno, kRootName), DirEntry::serialize(rootEntry));
  RETURN_ON_ERROR(batch->commit());

  return Void{};
}

Result<Entry> LocalMetaEngine::lookUp(Ino parent, std::string_view name) {
  auto iKey = makeInodeKey(parent, name);
  auto iValue = db_->get(iKey);
  RETURN_ON_ERROR(iValue);

  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = db_->get(dKey);
  RETURN_ON_ERROR(dValue);

  Entry entry{};
  entry.attr = Attr::deserialize(*iValue);
  entry.ino = DirEntry::deserialize(*dValue).ino;
  return entry;
}

Result<Entry> LocalMetaEngine::mkNod(Ino parent, std::string_view name, Type type, uint16_t mode) {
  Attr attr{};
  attr.mode = mode;
  if (type == Type::Dir) {
    attr.link = 1;
    attr.size = 4096;
  } else if (type == Type::File) {
    attr.link = 1;
    attr.size = 0;
  }

  DirEntry dentry{};
  dentry.type = type;
  dentry.ino = nextIno_.fetch_add(1);

  auto wb = db_->createBatchOps();

  auto iKey = makeInodeKey(parent, name);
  auto iValue = Attr::serialize(attr);
  wb->put(iKey, iValue);

  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = DirEntry::serialize(dentry);
  wb->put(dKey, dValue);

  wb->commit();

  Entry entry{};
  entry.attr = attr;
  entry.ino = dentry.ino;
  return entry;
}

}  // namespace nanofs::meta