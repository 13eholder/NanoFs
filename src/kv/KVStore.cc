#include "kv/KVStore.h"

#include "kv/LevelDBStore.h"

namespace nanofs::kv {

std::unique_ptr<KVStore> KVStore::create() { return LevelDBStore::create(); }
}  // namespace nanofs::kv