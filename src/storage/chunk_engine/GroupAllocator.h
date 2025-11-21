#pragma once

#include <cstdint>
#include <unordered_set>

#include "storage/chunk_engine/GroupId.h"

namespace nanofs::storage {

class Clusters;

class GroupAllocator {
 public:
  void init(uint32_t chunkSize);

  GroupId allocate(Clusters &clusters);

  void deallocate(GroupId groupId);

 private:
  GroupId getUnallocatedGroupId();

  std::unordered_set<GroupId> allocatedGroup_;
  std::unordered_set<GroupId> unallocatedGroup_;
  GroupId groupId;
};

}  // namespace nanofs::storage
