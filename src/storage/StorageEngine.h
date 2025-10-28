#pragma once

#include <cstdint>
#include <folly/Utility.h>
#include <memory>
#include <span>
#include <sys/types.h>
#include <unistd.h>

#include "common/utils/Result.h"
#include "meta/Layout.h"

namespace nanofs::storage {

class StorageEngine : public folly::NonCopyableNonMovable {
 public:
  virtual ~StorageEngine() = default;
  virtual Result<Void> init() = 0;

  static std::shared_ptr<StorageEngine> createStorageEngine();

  virtual Result<ssize_t> read(meta::ChunkId ino, uint64_t offset, std::span<char> buf) = 0;
  virtual Result<ssize_t> write(meta::ChunkId ino, uint64_t offset, std::span<const char> buf) = 0;
  virtual Result<Void> flush(meta::ChunkId ino) = 0;
};

}  // namespace nanofs::storage