#pragma once

#include <array>
#include <cstdint>
#include <gtest/gtest_prod.h>
#include <unordered_map>
#include <unordered_set>

#include "storage/chunk_engine/Clusters.h"
#include "storage/chunk_engine/GroupAllocator.h"
#include "storage/chunk_engine/GroupId.h"
#include "storage/chunk_engine/GroupState.h"
#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

class ChunkAllocator {
 public:
  void init(uint32_t chunkSize);

  Position allocate(Clusters &clusters);
  void deallocate(Position pos);

  void reference(Position pos, bool first);
  void unreference(Position pos);

 private:
  //   friend class AllocatorTestFixture;
  FRIEND_TEST(AllocatorTestFixture, TestBasic);

  std::unordered_set<GroupId> fullGroups_;
  std::unordered_map<GroupId, GroupState> activeGroups_;
  std::array<std::unordered_set<GroupId>, 4> activeGroupLevels_;
  std::unordered_set<GroupId> frozenGroups_;
  std::unordered_map<Position, uint32_t> positionRefCount_;
  GroupAllocator groupAllocator_;
};

}  // namespace nanofs::storage