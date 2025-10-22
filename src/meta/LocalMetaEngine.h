#pragma once

#include <filesystem>
#include <folly/Synchronized.h>

#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "kv/KVStore.h"
#include "meta/Layout.h"
#include "meta/MetaEngine.h"

namespace nanofs::meta {

class LocalMetaEngine : public MetaEngine {
 public:
  LocalMetaEngine(std::shared_ptr<storage::StorageEngine> storage)
      : storage_(std::move(storage)) {
    if (!std::filesystem::exists(nanofs::config::kv::kKvPath)) {
      std::filesystem::create_directory(nanofs::config::kv::kKvPath);
    }
  }

  ~LocalMetaEngine() override { std::filesystem::remove_all(nanofs::config::kv::kKvPath); }

  Result<Void> init() override;
  Result<Inode> lookUp(Ino parent, std::string_view name) override;

  Result<Inode> create(Ino parent, std::string_view name, uint16_t mode) override;

  Result<Void> unlink(Ino parent, std::string_view name) override;

  Result<Attr> getAttr(Ino ino) override;

  Result<Void> sync(Ino ino,
                    std::optional<uint64_t> mtime,
                    std::optional<uint64_t> atime,
                    std::optional<uint64_t> size) override;

 private:
  std::unique_ptr<kv::KVStore> db_;
  std::atomic<Ino> nextIno_{2};
  std::shared_ptr<storage::StorageEngine> storage_;
};

}  // namespace nanofs::meta