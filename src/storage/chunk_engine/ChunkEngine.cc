#include "storage/chunk_engine/ChunkEngine.h"

#include <memory>

#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "kv/KVOptions.h"
#include "storage/chunk_engine/Allocators.h"
#include "storage/chunk_engine/MetaStore.h"

namespace nanofs::storage {

ChunkEngine::~ChunkEngine() = default;

ChunkEngine::ChunkEngine()
    : metaStore_(std::make_unique<MetaStore>()),
      allocators_(std::make_unique<Allocators>()) {}

Result<Void> ChunkEngine::init(const Path &path) {
  auto metaPath = Path{path}.append("meta_store");
  auto storePath = Path{path}.append("chunk_store");
  kv::KVStoreOptions kvOptions;
  kvOptions.type = kv::KVStoreOptions::kRocksDB;
  kvOptions.path = metaPath;
  // TODO(ZMY): set merge
  RETURN_ON_ERROR(metaStore_->init(kvOptions));
  RETURN_ON_ERROR(allocators_->init(storePath));
  return Void{};
}

Result<ChunkPtr> ChunkEngine::getChunk(meta::ChunkId chunkId) {
  // return metaStore_->getChunk(chunkId);
  
}

Result<ChunkPtr> ChunkEngine::updateChunk(meta::ChunkId chunkId, meta::UpdateReq &req) {
  //   return metaStore_->updateChunk(chunkId, req);
}

}  // namespace nanofs::storage
