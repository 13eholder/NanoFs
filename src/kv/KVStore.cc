#include "kv/KVStore.h"

#include "kv/LevelDBStore.h"
#include "kv/RocksDBStore.h"

namespace nanofs::kv {

std::unique_ptr<KVStore> KVStore::create(KVStoreOptions &options) {
  switch (options.type) {
    case KVStoreOptions::kLevelDB:
      return LevelDBStore::create(options);
    case KVStoreOptions::kRocksDB:
      return RocksDBStore::create(options);
  }
  return nullptr;
}
}  // namespace nanofs::kv