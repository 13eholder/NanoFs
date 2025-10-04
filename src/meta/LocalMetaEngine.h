#pragma once

#include <filesystem>

#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "kv/KVStore.h"
#include "meta/Layout.h"
#include "meta/MetaEngine.h"

namespace nanofs::meta {

class LocalMetaEngine : public MetaEngine {
 public:
  LocalMetaEngine() {
    if (!std::filesystem::exists(nanofs::config::kv::kKvPath)) {
      std::filesystem::create_directory(nanofs::config::kv::kKvPath);
    }
  }

  ~LocalMetaEngine() override { std::filesystem::remove_all(nanofs::config::kv::kKvPath); }

  Result<Void> init() override;
  Result<Entry> lookUp(Ino parent, std::string_view name) override;
  Result<Entry> mkNod(Ino parent, std::string_view name, Type type, uint16_t mode) override;

 private:
  std::unique_ptr<kv::KVStore> db_;
  std::atomic<Ino> nextIno_{2};
  struct stat rootStat_ {};
};

}  // namespace nanofs::meta