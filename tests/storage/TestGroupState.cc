#include <gtest/gtest.h>

#include "storage/chunk_engine/GroupState.h"

using namespace nanofs::storage;

TEST(GroupState, TestEmpty) {
  GroupState state;
  ASSERT_EQ(state.count(), 0);
  ASSERT_EQ(state.level(), 0);
  ASSERT_EQ(state.full(), false);
}

TEST(GroupState, TestFull) {
  GroupState state = GroupState::fullGroupState();
  ASSERT_EQ(state.count(), 256);
  ASSERT_EQ(state.level(), 4);
  ASSERT_EQ(state.full(), true);
}

TEST(GroupState, TestBasic) {
  GroupState state;

  for (int i = 0; i < 256; ++i) {
    int index = state.allocate().value();
    ASSERT_EQ(index, i);
    ASSERT_EQ(state.count(), i + 1);
    ASSERT_EQ(state.level(), state.count() / 64);
    ASSERT_EQ(state.full(), i == 255);
  }
  ASSERT_EQ(state.allocate().hasError(), true);

  for (int i = 255; i >= 0; --i) {
    state.deallocate(i);
    ASSERT_EQ(state.allocate().value(), i);
    state.deallocate(i);

    ASSERT_EQ(state.level(), i / 64);
    ASSERT_EQ(state.count(), i);
  }
}