#pragma once

#include <bit>
#include <cassert>
#include <cstdint>
#include <fcntl.h>
#include <filesystem>
#include <folly/Likely.h>
#include <limits>
#include <unordered_set>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"
#include "meta/Layout.h"
#include "storage/StorageEngine.h"
namespace nanofs::storage {

static constexpr int kBlockSize = 4096;  // 4KB

class Bitmap {
  uint64_t bitmap{};
  static constexpr uint64_t kFull = std::numeric_limits<uint64_t>::max();

 public:
  Result<uint64_t> allocate() {
    if (bitmap == kFull) {
      return makeError(StorageClientCode::kNoSpace);
    }
    uint64_t index = std::countr_zero(bitmap);
    bitmap |= 1ULL << index;
    return index;
  }
  void deallocate(uint64_t index) { bitmap &= ~(1 << index); }
};

class Allocator {
 public:
  void open(const Path &path) {
    uint32_t flags = O_RDWR;
    if (!std::filesystem::exists(path)) {
      flags |= O_CREAT;
    }
    fd_ = ::open(path.string().c_str(), flags);
    assert(fd_ != -1);
  }
  Result<uint64_t> allocateChunk() {
    auto chunkId = bitmap_.allocate();
    RETURN_ON_ERROR(chunkId);
    assert(::fallocate(fd_, FALLOC_FL_KEEP_SIZE, *chunkId * kBlockSize, kBlockSize) != -1);
    return chunkId;
  }
  void deallocateChunk(uint64_t index) {
    bitmap_.deallocate(index);
    assert(::fallocate(fd_, FALLOC_FL_KEEP_SIZE | FALLOC_FL_PUNCH_HOLE, index * kBlockSize, kBlockSize) != -1);
  }
  Result<ssize_t> pwrite(uint64_t chunkIndex, uint64_t offset, std::span<const char> buf) {
    auto written = ::pwrite(fd_, buf.data(), buf.size(), chunkIndex * kBlockSize + offset);
    return written;
  }

  Result<ssize_t> pread(uint64_t chunkIndex, uint64_t offset, std::span<char> buf) {
    auto readed = ::pread(fd_, buf.data(), buf.size(), chunkIndex * kBlockSize + offset);
    return readed;
  }

 private:
  int fd_{-1};
  Bitmap bitmap_;
};

// TODO(ZMY): 多进程并发访问
class FileEngine : public StorageEngine {
 public:
  Result<Void> init() override;
  Result<ssize_t> read(meta::ChunkId chunk, uint64_t offset, std::span<char> buf) override;
  Result<ssize_t> write(meta::ChunkId chunk, uint64_t offset, std::span<const char> buf) override;
  Result<Void> flush(meta::ChunkId chunk) override;

 private:
  const Path kStorePath{config::fuse::kFuseStorePath};
  Allocator allocator_;
  std::unordered_set<meta::ChunkId> chunkMeta_;
};

}  // namespace nanofs::storage