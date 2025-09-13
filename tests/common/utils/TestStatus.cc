#include <gtest/gtest.h>

#include "common/utils/Status.h"

TEST(Status, TestCtor) {
  auto ok = nanofs::Status(0);
  ASSERT_EQ(ok.code(), 0);
  ASSERT_EQ(ok.message(), "");
  ASSERT_TRUE(ok.isOK());

  auto status = nanofs::Status(1, "test");
  ASSERT_EQ(status.code(), 1);
  ASSERT_EQ(status.message(), "test");
  ASSERT_FALSE(status.isOK());
}

TEST(Status, TestCopy) {
  auto s1 = nanofs::Status(1, "test");
  ASSERT_EQ(s1.code(), 1);
  ASSERT_EQ(s1.message(), "test");

  auto s2 = s1;
  ASSERT_EQ(s1.code(), 1);
  ASSERT_EQ(s1.message(), "test");
  ASSERT_EQ(s2.code(), 1);
  ASSERT_EQ(s2.message(), "test");

  auto ps2 = &s2;
  auto s3 = *ps2;
  ASSERT_EQ(s2.code(), 1);
  ASSERT_EQ(s2.message(), "test");
  ASSERT_EQ(s3.code(), 1);
  ASSERT_EQ(s3.message(), "test");

  auto s4 = nanofs::Status(0);
  s4 = s3;
  ASSERT_EQ(s3.code(), 1);
  ASSERT_EQ(s3.message(), "test");
  ASSERT_EQ(s4.code(), 1);
  ASSERT_EQ(s4.message(), "test");
}

TEST(Status, TestMove) {
  auto s1 = nanofs::Status(1, "test");
  auto s2 = std::move(s1);
  ASSERT_EQ(s1.code(), 0);
  ASSERT_EQ(s1.message(), "");
  ASSERT_EQ(s2.code(), 1);
  ASSERT_EQ(s2.message(), "test");

  auto ps2 = &s2;
  s2 = std::move(*ps2);
  ASSERT_EQ(s1.code(), 0);
  ASSERT_EQ(s1.message(), "");
  ASSERT_EQ(s2.code(), 1);
  ASSERT_EQ(s2.message(), "test");
}