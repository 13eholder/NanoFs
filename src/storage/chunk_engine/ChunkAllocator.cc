#include "storage/chunk_engine/ChunkAllocator.h"

#include <cassert>

#include "storage/chunk_engine/GroupAllocator.h"
#include "storage/chunk_engine/GroupState.h"
#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

void ChunkAllocator::init(uint32_t chunkSize) { groupAllocator_.init(chunkSize); }

Position ChunkAllocator::allocate(Clusters &clusters) {
  if (!activeGroups_.empty()) {
    for (size_t i = 3; i >= 0; --i) {
      if (activeGroupLevels_[i].empty()) {
        continue;
      }
      auto it = activeGroupLevels_[i].begin();
      auto groupId = *it;
      auto state = activeGroups_[groupId];
      auto chunkIndex = state.allocate().value();
      auto level = state.level();

      if (state.full()) {
        activeGroupLevels_[i].erase(it);
        activeGroups_.erase(groupId);
        fullGroups_.insert(groupId);
      } else {
        activeGroups_[groupId] = state;
        if (level != i) {
          assert(level == i + 1);
          activeGroupLevels_[i].erase(it);
          activeGroupLevels_[level].insert(groupId);
        }
      }
      auto pos = Position{groupId, chunkIndex};
      reference(pos, true);
      return pos;
    }
  }

  auto groupId = groupAllocator_.allocate(clusters);
  GroupState state{};
  auto chunkIndex = state.allocate().value();
  activeGroups_[groupId] = state;
  activeGroupLevels_[state.level()].insert(groupId);
  auto pos = Position{groupId, chunkIndex};
  reference(pos, true);
  return pos;
}

void ChunkAllocator::deallocate(Position pos) {
  unreference(pos);

  auto groupId = pos.groupId();
  if (fullGroups_.contains(groupId)) {
    auto state = GroupState::fullGroupState();
    fullGroups_.erase(groupId);

    state.deallocate(pos.chunkIndex());
    activeGroups_[groupId] = state;
    activeGroupLevels_[state.level()].insert(groupId);
    return;
  }

  if (activeGroups_.contains(groupId)) {
    auto state = activeGroups_[groupId];
    auto level = state.level();

    state.deallocate(pos.chunkIndex());
    activeGroups_[groupId] = state;
    if (level != state.level()) {
      activeGroupLevels_[state.level()].insert(groupId);
      activeGroupLevels_[level].erase(groupId);
    }
    if (state.empty()) {
      activeGroups_.erase(groupId);
      activeGroupLevels_[level].erase(groupId);
      groupAllocator_.deallocate(groupId);
    }
  }
}

void ChunkAllocator::reference(Position pos, bool first) {
  if (first) {
    assert(!positionRefCount_.contains(pos));
    positionRefCount_[pos] = 1;
    return;
  }
  assert(positionRefCount_.contains(pos));
  ++positionRefCount_[pos];
}
void ChunkAllocator::unreference(Position pos) {
  assert(positionRefCount_.contains(pos));
  --positionRefCount_[pos];
  if (positionRefCount_[pos] == 0) {
    positionRefCount_.erase(pos);
  }
}

}  // namespace nanofs::storage