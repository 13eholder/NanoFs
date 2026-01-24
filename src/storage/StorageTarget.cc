#include "storage/StorageTarget.h"

#include "common/utils/Result.h"
#include "storage/chunk_engine/Chunk.h"

namespace nanofs::storage {
Result<Void> StorageTarget::init(const Path &path) { return chunkEngine_.init(path); }

Result<ssize_t> StorageTarget::updateChunk(meta::UpdateReq &req) {
  auto chunk = chunkEngine_.updateChunk(req.chunkId, req);
  RETURN_ON_ERROR(chunk);
  return req.buf.size();
}

Result<ssize_t> StorageTarget::readChunk(meta::ChunkId chunkId, uint64_t offset, std::span<char> buf) {
  auto chunk = chunkEngine_.getChunk(chunkId);
  RETURN_ON_ERROR(chunk);
  RETURN_ON_ERROR((*chunk)->pread(offset, buf));
  return buf.size();
}

std::unique_ptr<StorageTarget> StorageTarget::create() { return std::make_unique<StorageTarget>(); }
}  // namespace nanofs::storage