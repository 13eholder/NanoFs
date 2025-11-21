#include "storage/chunk_engine/GroupAllocator.h"

#include "storage/chunk_engine/Clusters.h"
#include "storage/chunk_engine/GroupId.h"

namespace nanofs::storage {

void GroupAllocator::init(uint32_t chunkSize) {
  groupId = GroupId(chunkSize, 0, 0);
  unallocatedGroup_.insert(groupId);
}

GroupId GroupAllocator::allocate(Clusters &clusters) {
  if (!allocatedGroup_.empty()) {
    auto it = allocatedGroup_.begin();
    GroupId groupId = *it;
    allocatedGroup_.erase(it);
    return groupId;
  }
  auto groupId = getUnallocatedGroupId();
  clusters.allocate(groupId);
  return groupId;
}

void GroupAllocator::deallocate(GroupId groupId) { allocatedGroup_.insert(groupId); }

GroupId GroupAllocator::getUnallocatedGroupId() {
  if (!unallocatedGroup_.empty()) {
    auto it = unallocatedGroup_.begin();
    GroupId groupId = *it;
    unallocatedGroup_.erase(it);
    return groupId;
  }
  groupId = groupId.next();
  return groupId;
}

}  // namespace nanofs::storage