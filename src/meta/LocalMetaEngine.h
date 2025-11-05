#pragma once

#include <filesystem>
#include <folly/Synchronized.h>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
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
  Result<Inode> lookUp(InodeId parent, std::string_view name) override;

  Result<Inode> create(InodeId parent, std::string_view name, uint16_t mode) override;
  Result<Inode> mkdir(InodeId parent, std::string_view name, uint16_t mode) override;

  Result<Void> unlink(InodeId parent, std::string_view name) override;
  Result<Void> rmdir(InodeId parent, std::string_view name) override;

  Result<Attr> getAttr(InodeId ino) override;
  Result<std::vector<Attr>> batchGetAttrs(const std::vector<InodeId> &inos) override;

  Result<std::vector<DirEntry>> list(InodeId dirIno) override;

  Result<Void> sync(InodeId ino,
                    std::optional<uint64_t> mtime,
                    std::optional<uint64_t> atime,
                    std::optional<uint64_t> size) override;

 private:
  const Path kStorePath{config::fuse::kFuseStorePath};
  std::unique_ptr<kv::KVStore> db_;
  std::atomic<InodeId> nextIno_{2};
  std::shared_ptr<storage::StorageEngine> storage_;
};

}  // namespace nanofs::meta