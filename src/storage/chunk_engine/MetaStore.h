#pragma once

#include <memory>

#include "common/utils/Result.h"
#include "kv/KVOptions.h"
#include "kv/KVStore.h"

namespace nanofs::storage {

class MetaStore {
 public:
  MetaStore() = default;
  ~MetaStore() = default;

  Result<Void> init(kv::KVStoreOptions &options);

 private:
  std::unique_ptr<kv::KVStore> kvStore_;
};

}  // namespace nanofs::storage