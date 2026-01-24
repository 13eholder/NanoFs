#pragma once

#include <cstdint>
#include <memory>
#include <sys/types.h>

#include "common/utils/Result.h"
#include "rpc/Layout.h"
#include "storage/chunk_engine/ChunkEngine.h"

namespace nanofs::storage {

static constexpr uint64_t kBlockSize = 4096;

class StorageTarget {
 public:
  StorageTarget() = default;
  ~StorageTarget() = default;

  Result<Void> init(const Path &path);

  Result<ssize_t> updateChunk(meta::UpdateReq &req);
  Result<ssize_t> readChunk(meta::ChunkId chunkId, uint64_t offset, std::span<char> buf);
  Result<Void> flush(meta::ChunkId chunkId) {
    (void)chunkId;
    return Void{};
  }

  static std::unique_ptr<StorageTarget> create();

 private:
  ChunkEngine chunkEngine_;
};

}  // namespace nanofs::storage