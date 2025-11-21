#include "storage/chunk_engine/Allocator.h"

#include "common/utils/Path.h"
#include "storage/chunk_engine/Chunk.h"

namespace nanofs::storage {

Result<Void> Allocator::init(const Path &path, uint32_t chunkSize) {
  allocator_.init(chunkSize);
  return clusters_.open(path, chunkSize);
}

Chunk Allocator::allocate() {
  auto pos = allocator_.allocate(clusters_);
  return Chunk{ChunkMeta{pos}, shared_from_this()};
}
void Allocator::deallocate(const Chunk &chunk) { allocator_.deallocate(chunk.meta().pos); }

}  // namespace nanofs::storage