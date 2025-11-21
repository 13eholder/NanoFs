#include <gtest/gtest.h>

#include "common/utils/Config.h"
#include "storage/chunk_engine/GroupId.h"
#include "storage/chunk_engine/Position.h"

using namespace nanofs::storage;
using namespace nanofs::config::storage;

TEST(Position, TestBasic) {
  Position pos;
  ASSERT_EQ(pos.chunkSize(), kChunkSizeSmall);
  ASSERT_EQ(pos.group(), 0);
  ASSERT_EQ(pos.cluster(), 0);
  ASSERT_EQ(pos.chunkIndex(), 0);
  ASSERT_EQ(pos.groupId(), GroupId());
  ASSERT_EQ(pos.offset(), 0);
}

TEST(Position, TestGroupIdAndOffset) {
  GroupId groupId;
  for (int i = 0; i < 256; ++i, groupId = groupId.next()) {
    Position pos(groupId, i);
    ASSERT_EQ(pos.groupId(), groupId);
    ASSERT_EQ(pos.chunkSize(), kChunkSizeSmall);
    ASSERT_EQ(pos.group(), groupId.group());
    ASSERT_EQ(pos.cluster(), groupId.cluster());
    ASSERT_EQ(pos.chunkIndex(), i % 256);
    ASSERT_EQ(pos.offset(), groupId.offset() + pos.chunkIndex() * pos.chunkSize());
  }

  Position pos(groupId, 0);
  ASSERT_EQ(pos.groupId(), groupId);
  ASSERT_EQ(pos.chunkSize(), kChunkSizeSmall);
  ASSERT_EQ(pos.group(), groupId.group());
  ASSERT_EQ(pos.cluster(), groupId.cluster());
  ASSERT_EQ(pos.chunkIndex(), 0);
  ASSERT_EQ(pos.offset(), groupId.offset() + pos.chunkIndex() * pos.chunkSize());

  for (int i = 0; i < 1000; ++i, groupId = groupId.next()) {
    Position pos(groupId, i);
    ASSERT_EQ(pos.groupId(), groupId);
    ASSERT_EQ(pos.chunkSize(), kChunkSizeSmall);
    ASSERT_EQ(pos.group(), groupId.group());
    ASSERT_EQ(pos.cluster(), groupId.cluster());
    ASSERT_EQ(pos.chunkIndex(), i % 256);
    ASSERT_EQ(pos.offset(), groupId.offset() + pos.chunkIndex() * pos.chunkSize());
  }
}

TEST(Position, TestUltraChunkSize) {
  auto chunkSizeUltra = kChunkSizeSmall * (1 << (kChunkSizeNum - 1));
  GroupId groupId(chunkSizeUltra, 0, 0);

  Position pos(groupId, 0);
  ASSERT_EQ(pos.groupId(), groupId);
  ASSERT_EQ(pos.chunkSize(), chunkSizeUltra);
  ASSERT_EQ(pos.group(), groupId.group());
  ASSERT_EQ(pos.cluster(), groupId.cluster());
  ASSERT_EQ(pos.chunkIndex(), 0);
  ASSERT_EQ(pos.offset(), groupId.offset() + pos.chunkIndex() * pos.chunkSize());
}