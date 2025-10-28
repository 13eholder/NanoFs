#include "storage/FileEngine.h"

#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <unistd.h>

#include "common/utils/Result.h"

namespace nanofs::storage {

Result<Void> FileEngine::init() {
  if (!std::filesystem::exists(kStorePath)) {
    std::filesystem::create_directory(kStorePath);
  }
  auto filePath = Path{kStorePath}.append("chunks");
  allocator_.open(filePath);
  return Void{};
}

Result<ssize_t> FileEngine::read(meta::ChunkId chunk, uint64_t offset, std::span<char> buf) {
  return allocator_.pread(chunk.chunkId, offset, buf);
}

Result<ssize_t> FileEngine::write(meta::ChunkId chunk, uint64_t offset, std::span<const char> buf) {
  if (!chunkMeta_.contains(chunk)) {
    auto chunkId = allocator_.allocateChunk();
    RETURN_ON_ERROR(chunkId);
    chunkMeta_.insert(chunk);
  }
  return allocator_.pwrite(chunk.chunkId, offset, buf);
}

Result<Void> FileEngine::flush(meta::ChunkId chunk) {
  (void)chunk;
  return Void{};
}

}  // namespace nanofs::storage