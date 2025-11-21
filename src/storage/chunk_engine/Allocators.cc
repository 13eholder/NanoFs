#include "storage/chunk_engine/Allocators.h"

#include "storage/chunk_engine/Allocator.h"
#include "storage/chunk_engine/Chunk.h"

namespace nanofs::storage {
Result<Void> Allocators::init(const Path &path) {
  for (int i = 0; i < config::storage::kChunkSizeNum; ++i) {
    auto chunkSize = config::storage::kChunkSizeSmall * (1 << i);
    auto p = Path{path}.append(std::to_string(chunkSize));
    allocators_[i] = std::make_shared<Allocator>();
    RETURN_ON_ERROR(allocators_[i]->init(p, chunkSize));
  }
  return Void();
}

Result<std::shared_ptr<Allocator>> Allocators::selectBySize(uint32_t size) {
  if (size <= config::storage::kChunkSizeSmall) {
    return allocators_[0];
  } else if (size <= config::storage::kChunkSizeUltra) {
    return allocators_[std::countr_zero(std::bit_ceil(size)) - config::storage::kChunkSizeShift];
  } else {
    return makeError(StorageClientCode::kInvalidArg, fmt::format("unsupported size {} ", size));
  }
}

Result<Chunk> Allocators::allocate(uint32_t size) {
  auto allocator = selectBySize(size);
  RETURN_ON_ERROR(allocator);
  return allocator.value()->allocate();
}

}  // namespace nanofs::storage