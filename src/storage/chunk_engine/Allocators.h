#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
#include "common/utils/Result.h"

namespace nanofs::storage {

class Allocator;
class Chunk;

class Allocators {
 public:
  Result<Void> init(const Path &path);

  Result<std::shared_ptr<Allocator>> selectBySize(uint32_t size);
  Result<Chunk> allocate(uint32_t size);

 private:
  std::array<std::shared_ptr<Allocator>, config::storage::kChunkSizeNum> allocators_{};
};

}  // namespace nanofs::storage