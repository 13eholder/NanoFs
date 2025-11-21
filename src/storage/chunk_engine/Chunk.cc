// clang-format off
#include "storage/chunk_engine/Allocators.h"
#include "storage/chunk_engine/Allocator.h"
// clang-format on
#include "storage/chunk_engine/Chunk.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <utility>

#include "common/utils/Result.h"

namespace nanofs::storage {

namespace {

bool isAlignedLen(uint32_t len) { return len % Chunk::kAlignSize == 0; }
bool isAlignedBuffer(std::span<const char> buf) {
  return reinterpret_cast<uint64_t>(buf.data()) % Chunk::kAlignSize == 0 && buf.size() % Chunk::kAlignSize == 0;
}
uint32_t alignedToChunk(uint32_t len) { return (len + Chunk::kAlignSize - 1) & ~(Chunk::kAlignSize - 1); }
}  // namespace

Result<Void> Chunk::safeWrite(uint32_t offset, std::span<const char> buf) {
  // 对齐的写入
  if (isAlignedLen(meta_.length) && isAlignedLen(offset) && (buf.empty() || isAlignedBuffer(buf))) {
    // 检测是否需要填充
    if (offset > meta_.length) {
      auto len = offset - meta_.length;
      const auto gap = std::span(zero).subspan(0, len);
      RETURN_ON_ERROR(this->pwrite(meta_.length, gap));
      meta_.length = offset;
    }
    if (!buf.empty()) {
      RETURN_ON_ERROR(this->pwrite(offset, buf));
      meta_.length += buf.size();
    }
    // 手动对齐
  } else if (offset + buf.size() > meta_.length) {  // 手动对齐
    auto start = meta_.length & ~(Chunk::kAlignSize - 1);
    // 最后对齐的位置
    if (start != meta_.length) {
      RETURN_ON_ERROR(this->pread(start, std::span(buffer).subspan(start, Chunk::kAlignSize)));
    }
    // 填充空隙
    if (meta_.length < offset) {
      auto vec = std::span(buffer).subspan(meta_.length, offset - meta_.length);
      std::fill(vec.begin(), vec.end(), 0);
    }
    // 拷贝
    {
      auto vec = std::span(buffer).subspan(offset, buf.size());
      std::copy(buf.begin(), buf.end(), vec.begin());
    }
    // 对齐写入
    auto newLength = alignedToChunk(offset + buf.size());
    RETURN_ON_ERROR(this->pwrite(start, std::span(buffer).subspan(start, newLength - start)));
    meta_.length = newLength;
  } else {
    assert(buf.empty());
  }
  return Void{};
}

Result<Void> Chunk::copyOnWrite(uint32_t offset, std::span<const char> buf, Allocators &allocators) {
  // 分配一个新chunk
  auto newLength = std::max(meta_.length, static_cast<uint32_t>(offset + buf.size()));
  auto newChunkRes = allocators.allocate(newLength);
  RETURN_ON_ERROR(newChunkRes);
  auto newChunk = std::move(newChunkRes).value();
  bool skipRead = offset == 0 && isAlignedBuffer(buf);
  if (skipRead) {
    RETURN_ON_ERROR(newChunk.pwrite(offset, buf));
  } else {
    RETURN_ON_ERROR(this->pread(0, std::span(buffer).subspan(0, alignedToChunk(meta_.length))));
    if (offset > meta_.length) {
      auto gap = std::span(buffer).subspan(0, offset - meta_.length);
      std::fill(gap.begin(), gap.end(), 0);
    }
    {
      auto vec = std::span(buffer).subspan(offset, buf.size());
      std::copy(buf.begin(), buf.end(), vec.begin());
    }
    RETURN_ON_ERROR(newChunk.pwrite(0, std::span(buffer).subspan(0, alignedToChunk(newLength))));
  }
  newChunk.meta().length = newLength;
  return Void{};
}

Result<Void> Chunk::pwrite(uint32_t offset, std::span<const char> buf) {
  return allocator_->clusters().pwrite(meta_.pos, offset, buf);
}
Result<Void> Chunk::pread(uint32_t offset, std::span<char> buf) {
  return allocator_->clusters().pread(meta_.pos, offset, buf);
}

Chunk::~Chunk() {
  if (allocator_) {
    allocator_->deallocate(*this);
  }
}

}  // namespace nanofs::storage