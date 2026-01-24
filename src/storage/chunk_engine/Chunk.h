#include <cstdint>
#include <cstdio>
#include <gtest/gtest_prod.h>
#include <memory>
#include <sys/types.h>

#include "common/utils/Result.h"
#include "storage/chunk_engine/ChunkMeta.h"

namespace nanofs::storage {

class Allocator;
class Allocators;

class Chunk {
 public:
  Chunk(ChunkMeta meta, std::shared_ptr<Allocator> allocator)
      : meta_(meta),
        allocator_(std::move(allocator)) {}
  ~Chunk();

  Chunk(const Chunk &) = delete;
  Chunk &operator=(const Chunk &) = delete;

  Chunk(Chunk &&other)
      : meta_(std::move(other.meta_)),
        allocator_(std::move(other.allocator_)) {
    other.allocator_ = nullptr;
  }
  Chunk &operator=(Chunk &&other) {
    meta_ = std::move(other.meta_);
    allocator_ = std::move(other.allocator_);
    other.allocator_ = nullptr;
    return *this;
  }

  const ChunkMeta &meta() const { return meta_; }
  ChunkMeta &meta() { return meta_; }

  Result<Void> safeWrite(uint32_t offset, std::span<const char> buf);
  Result<Void> copyOnWrite(uint32_t offset, std::span<const char> buf, Allocators &allocators);

  inline static uint32_t kAlignSize = config::storage::kAlignSize;

  Result<Void> pread(uint32_t offset, std::span<char> buf);

 private:
  Result<Void> pwrite(uint32_t offset, std::span<const char> buf);

  inline static thread_local char buffer[1 * 1024 * 1024]{};
  inline static constexpr char zero[1 * 1024 * 1024]{};

 private:
  FRIEND_TEST(AllocatorTestFixture, TestBasic);

  ChunkMeta meta_;
  std::shared_ptr<Allocator> allocator_;
};

}  // namespace nanofs::storage