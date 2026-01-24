#include "storage/chunk_engine/MetaStore.h"

#include "common/utils/StatusCode.h"

namespace nanofs::storage {

Result<Void> MetaStore::init(kv::KVStoreOptions &options) {
  if (kvStore_ = kv::KVStore::create(options); !kvStore_) {
    return makeError(StorageClientCode::kInitFailed, "create KVStore failed");
  }
  return Void{};
}

}  // namespace nanofs::storage