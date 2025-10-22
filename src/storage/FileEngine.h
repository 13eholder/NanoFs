#pragma once

#include <cstdint>
#include <unordered_map>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
#include "meta/Layout.h"
#include "storage/StorageEngine.h"

namespace nanofs::storage {
// TODO(ZMY): 多进程并发访问
class FileEngine : public StorageEngine {
 public:
  Result<Void> init() override;
  Result<Void> open(meta::Ino ino, uint32_t flags) override;
  Result<ssize_t> read(meta::Ino ino, uint64_t offset, std::span<char> buf) override;
  Result<ssize_t> write(meta::Ino ino, uint64_t offset, std::span<const char> buf) override;
  Result<Void> flush(meta::Ino ino) override;
  Result<Void> truncate(meta::Ino ino, uint64_t newSize) override;
  Result<Void> close(meta::Ino ino) override;
  Result<Void> remove(meta::Ino ino) override;

 private:
  const Path kStorePath{config::fuse::kFuseStorePath};
  std::unordered_map<meta::Ino, int> openFiles;
};

}  // namespace nanofs::storage