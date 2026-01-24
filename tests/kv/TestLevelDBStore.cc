#include <filesystem>
#include <gtest/gtest.h>

#include "common/utils/Config.h"
#include "kv/KVOptions.h"
#include "kv/KVStore.h"

class LevelDBTestFixture : public ::testing::Test {
 protected:
  void SetUp() override {
    options.type = nanofs::kv::KVStoreOptions::kLevelDB;
    options.path = nanofs::config::kv::kKvPath;
    kv = nanofs::kv::KVStore::create(options);
  }
  void TearDown() override { std::filesystem::remove_all(nanofs::config::kv::kKvPath); }
  nanofs::kv::KVStoreOptions options;
  std::unique_ptr<nanofs::kv::KVStore> kv;
};

TEST_F(LevelDBTestFixture, TestBasic) {
  ASSERT_EQ(kv->put("aaa", "123").hasValue(), true);
  ASSERT_EQ(kv->put("aab", "456").hasValue(), true);
  ASSERT_EQ(kv->put("aac", "789").hasValue(), true);

  ASSERT_EQ(kv->get("aaa").value(), "123");
  ASSERT_EQ(kv->get("aab").value(), "456");
  ASSERT_EQ(kv->get("aac").value(), "789");

  ASSERT_EQ(kv->remove("aaa").hasValue(), true);
  ASSERT_EQ(kv->remove("aab").hasValue(), true);
  ASSERT_EQ(kv->remove("aac").hasValue(), true);

  ASSERT_EQ(kv->get("aaa").hasError(), true);
  ASSERT_EQ(kv->get("aab").hasError(), true);
  ASSERT_EQ(kv->get("aac").hasError(), true);
}

TEST_F(LevelDBTestFixture, TestIterator) {
  kv->put("aaa", "123");
  kv->put("aab", "456");
  kv->put("aac", "789");
  auto it = kv->createIterator();

  for (it->seekToFirst(); it->valid(); it->next()) {
    ASSERT_EQ(kv->get(it->key()).value(), it->value());
  }
}

TEST_F(LevelDBTestFixture, TestBatch) {
  auto batch = kv->createBatchOps();
  batch->put("aaa", "123");
  batch->put("aab", "456");
  batch->put("aac", "789");
  ASSERT_EQ(batch->commit().hasValue(), true);

  ASSERT_EQ(kv->get("aaa").value(), "123");
  ASSERT_EQ(kv->get("aab").value(), "456");
  ASSERT_EQ(kv->get("aac").value(), "789");

  batch->clear();

  batch->remove("aaa");
  batch->remove("aab");
  batch->remove("aac");
  ASSERT_EQ(batch->commit().hasValue(), true);

  ASSERT_EQ(kv->get("aaa").hasError(), true);
  ASSERT_EQ(kv->get("aab").hasError(), true);
  ASSERT_EQ(kv->get("aac").hasError(), true);
}