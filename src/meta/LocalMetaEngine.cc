#include "meta/LocalMetaEngine.h"

#include <cerrno>
#include <cstring>
#include <folly/Likely.h>
#include <string>
#include <string_view>
#include <sys/stat.h>

#include "common/utils/Result.h"
#include "meta/Layout.h"

namespace nanofs::meta {

Result<Void> LocalMetaEngine::init() {
  if (db_ = kv::KVStore::create(); !db_) {
    return makeError(StatusCode::kKVStoreOpenFailed, "KVStore open failed");
  }
  auto batch = db_->createBatchOps();
  Attr rootAttr{.mode = S_IFDIR | 0755, .link = 1 /*TODO:Support . */, .size = 4096, .parentIno = kRootParentIno};
  DirEntry rootEntry{.type = Type::Dir, .ino = kRootIno};
  batch->put(makeInodeKey(kRootIno, kRootName), Attr::serialize(rootAttr));
  batch->put(makeDirEntryKey(kRootParentIno, kRootName), DirEntry::serialize(rootEntry));
  RETURN_ON_ERROR(batch->commit());

  return Void{};
}

Result<Entry> LocalMetaEngine::lookUp(Ino parent, std::string_view name) {
  // dentry -> inode
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = db_->get(dKey);
  RETURN_ON_ERROR(dValue);

  auto ino = DirEntry::deserialize(*dValue).ino;

  auto iKey = makeInodeKey(ino, name);
  auto iValue = db_->get(iKey);
  RETURN_ON_ERROR(iValue);

  Entry entry{};
  entry.ino = ino;
  entry.attr = Attr::deserialize(*iValue);
  entry.name = name;
  return entry;
}

Result<Ino> LocalMetaEngine::lookUpIno(Ino parent, std::string_view name) {
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = db_->get(dKey);
  RETURN_ON_ERROR(dValue);

  return DirEntry::deserialize(*dValue).ino;
}

Result<Entry> LocalMetaEngine::lookUpEntry(Ino ino, std::string_view name) {
  auto iKey = makeInodeKey(ino, name);
  auto iValue = db_->get(iKey);
  RETURN_ON_ERROR(iValue);

  Entry entry{};
  entry.ino = ino;
  entry.attr = Attr::deserialize(*iValue);
  entry.name = name;
  return entry;
}

Result<Entry> LocalMetaEngine::mkNod(Ino parent, std::string_view name, Type type, uint16_t mode) {
  Attr attr{};
  attr.mode = mode;
  attr.parentIno = parent;
  if (type == Type::Dir) {
    attr.link = 1;
    attr.size = 4096;
  } else if (type == Type::File) {
    attr.link = 1;
    attr.size = 0;
  }

  auto wb = db_->createBatchOps();
  auto ino = nextIno_.fetch_add(1);

  auto iKey = makeInodeKey(ino, name);
  auto iValue = Attr::serialize(attr);
  wb->put(iKey, iValue);

  DirEntry dentry{type, ino};
  auto dKey = makeDirEntryKey(parent, name);
  auto dValue = DirEntry::serialize(dentry);
  wb->put(dKey, dValue);

  wb->commit();
  return Entry{ino, attr, std::string{name}};
}

Result<Void> LocalMetaEngine::unlink(Ino parent, std::string_view name) {
  //   auto iKey = makeInodeKey(parent, name);
  //   auto iValue = db_->get(iKey);
  //   RETURN_ON_ERROR(iValue);
  //   auto attr = Attr::deserialize(*iValue);
  //   if (attr.link == 1) {
  //     db_->remove(iKey);
  //     return Void{};
  //   }
  //   attr.link -= 1;
  //   db_->put(iKey, Attr::serialize(attr));

  //   return Void{};

  // 延迟删除
  (void)parent;
  (void)name;
  return Void{};
}

ssize_t LocalMetaEngine::getXattr(Ino ino, std::string_view key, std::span<char> value) {
  auto xKey = makeXattrKey(ino, key);
  auto xValue = db_->get(xKey);
  if (LIKELY(xValue.hasError())) {
    errno = ENODATA;
    return -1;
  }
  if (UNLIKELY(value.size() != 0)) {
    memcpy(value.data(), xValue->data(), xValue->size());
  }
  return xValue->size();
}

Result<Attr> LocalMetaEngine::getAttr(Ino ino, std::string_view name) {
  auto iKey = makeInodeKey(ino, name);
  auto iValue = db_->get(iKey);
  RETURN_ON_ERROR(iValue);
  return Attr::deserialize(*iValue);
}

}  // namespace nanofs::meta