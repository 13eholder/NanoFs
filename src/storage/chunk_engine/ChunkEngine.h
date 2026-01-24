#pragma once

#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "rpc/Layout.h"
#include "rpc/Request.h"

namespace nanofs::storage {

class MetaStore;
class Allocators;
class Chunk;

using ChunkPtr = std::shared_ptr<Chunk>;

class ChunkEngine {
 public:
  ChunkEngine();
  ~ChunkEngine();

  Result<Void> init(const Path &path);
  Result<ChunkPtr> getChunk(meta::ChunkId chunkId);
  Result<ChunkPtr> updateChunk(meta::ChunkId, meta::UpdateReq &req);

 private:
  std::unique_ptr<MetaStore> metaStore_;
  std::unique_ptr<Allocators> allocators_;
};

}  // namespace nanofs::storage