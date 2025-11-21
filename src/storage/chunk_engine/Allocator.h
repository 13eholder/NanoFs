#include <gtest/gtest_prod.h>
#include <memory>

#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "storage/chunk_engine/ChunkAllocator.h"
#include "storage/chunk_engine/Clusters.h"

namespace nanofs::storage {

class Chunk;

class Allocator : public std::enable_shared_from_this<Allocator> {
 public:
  Result<Void> init(const Path &path, uint32_t chunkSize);
  /**
   * @note assert(self = std::shared_ptr<Self> | obj | ref); can not call from raw ptr
   */
  Chunk allocate();
  void deallocate(const Chunk &chunk);

  Clusters &clusters() { return clusters_; }

 private:
  //   friend class AllocatorTestFixture;
  FRIEND_TEST(AllocatorTestFixture, TestBasic);

  ChunkAllocator allocator_;
  Clusters clusters_;
};

}  // namespace nanofs::storage