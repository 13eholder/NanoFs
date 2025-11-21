#include <gtest/gtest.h>

#include "common/utils/Config.h"
#include "storage/chunk_engine/GroupId.h"

using namespace nanofs::storage;
using namespace nanofs::config::storage;

TEST(GroupId, TestBasic) {
  // test default
  GroupId groupId;
  ASSERT_EQ(groupId.chunkSize(), kChunkSizeSmall);
  ASSERT_EQ(groupId.group(), 0);
  ASSERT_EQ(groupId.cluster(), 0);
  ASSERT_EQ(groupId.offset(), 0);
  ASSERT_EQ(groupId.size(), 256 * kChunkSizeSmall);

  for (int i = 1; i < 256; ++i) {
    groupId = groupId.next();
    ASSERT_EQ(groupId.chunkSize(), kChunkSizeSmall);
    ASSERT_EQ(groupId.group(), 0);
    ASSERT_EQ(groupId.cluster(), i);
    ASSERT_EQ(groupId.offset(), 0);
    ASSERT_EQ(groupId.size(), 256 * kChunkSizeSmall);
  }

  {
    auto nextGroupId = groupId.next();
    ASSERT_EQ(nextGroupId.chunkSize(), kChunkSizeSmall);
    ASSERT_EQ(nextGroupId.group(), 1);
    ASSERT_EQ(nextGroupId.cluster(), 0);
    ASSERT_EQ(nextGroupId.offset(), 256 * kChunkSizeSmall);
    ASSERT_EQ(nextGroupId.size(), 256 * kChunkSizeSmall);
  }

  for (int i = 0; i < 256; ++i) {
    groupId = groupId.next();
    ASSERT_EQ(groupId.chunkSize(), kChunkSizeSmall);
    ASSERT_EQ(groupId.group(), 1);
    ASSERT_EQ(groupId.cluster(), i);
    ASSERT_EQ(groupId.offset(), groupId.group() * groupId.size());
    ASSERT_EQ(groupId.size(), 256 * kChunkSizeSmall);
  }
}