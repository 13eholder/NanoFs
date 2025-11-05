#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "common/utils/Result.h"
#include "meta/Layout.h"
#include "storage/StorageEngine.h"

namespace nanofs::meta {

class MetaEngine : folly::NonCopyableNonMovable {
 public:
  MetaEngine() = default;
  virtual ~MetaEngine() = default;

  static std::shared_ptr<MetaEngine> createMetaEngine(std::shared_ptr<storage::StorageEngine> storage);

  virtual Result<Void> init() = 0;

  virtual Result<Inode> lookUp(InodeId parent, std::string_view name) = 0;
  virtual Result<Inode> create(InodeId parent, std::string_view name, uint16_t mode) = 0;
  virtual Result<Inode> mkdir(InodeId parent, std::string_view name, uint16_t mode) = 0;

  virtual Result<Attr> getAttr(InodeId ino) = 0;
  virtual Result<std::vector<Attr>> batchGetAttrs(const std::vector<InodeId> &inos) = 0;

  virtual Result<std::vector<DirEntry>> list(InodeId dirIno) = 0;

  virtual Result<Void> sync(InodeId ino,
                            std::optional<uint64_t> mtime,
                            std::optional<uint64_t> atime,
                            std::optional<uint64_t> size) = 0;

  virtual Result<Void> unlink(InodeId parent, std::string_view name) = 0;
  virtual Result<Void> rmdir(InodeId parent, std::string_view name) = 0;
};

}  // namespace nanofs::meta