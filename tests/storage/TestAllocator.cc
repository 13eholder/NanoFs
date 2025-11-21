#include <algorithm>
#include <filesystem>
#include <folly/ScopeGuard.h>
#include <gtest/gtest.h>
#include <memory>
#include <random>
#include <thread>
#include <utility>
#include <vector>

#include "fmt/core.h"
#include "storage/chunk_engine/Allocator.h"
#include "storage/chunk_engine/Chunk.h"
#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

namespace fs = std::filesystem;

class AllocatorTestFixture : public ::testing::Test {
 public:
  fs::path tmpDir{"/tmp/nanofs/"};
  std::shared_ptr<Allocator> allocator;

 protected:
  void SetUp() override {
    ASSERT_EQ(fs::create_directory(tmpDir), true);
    fs::permissions(tmpDir, fs::perms::all);
    allocator = std::make_shared<Allocator>();
    auto ok = allocator->init(tmpDir, 64 * 1024);
    ASSERT_EQ(ok.hasValue(), true) << ok.error().message();
  }
  void TearDown() override { fs::remove_all(tmpDir); }
};

TEST_F(AllocatorTestFixture, TestBasic) {
  for (int i = 0; i < 1000; i++) {
    auto chunk = allocator->allocate();
    ASSERT_EQ(chunk.meta().pos, Position{})
        << fmt::format("{}", chunk.meta().pos) << " " << fmt::format("{}", Position{});
  }

  const int N = 1000;
  std::vector<std::shared_ptr<Chunk>> chunks;
  chunks.reserve(N);
  for (int i = 0; i < N; i++) {
    auto chunk = allocator->allocate();
    chunks.push_back(std::make_shared<Chunk>(std::move(chunk)));
  }

  ASSERT_EQ(allocator->allocator_.fullGroups_.size(), N / 256);
  ASSERT_EQ(allocator->allocator_.activeGroups_.size(), 1);

  std::vector<std::thread> threadHandles;
  threadHandles.reserve(8);

  for (int i = 0; i < 8; i++) {
    threadHandles.push_back(std::thread{[&chunks, idx = i]() {
      std::vector<char> buf(4096, idx);
      for (int j = 0; j < N; ++j) {
        if (chunks[j]->meta().pos.chunkIndex() % 8 == idx) {
          chunks[j]->pwrite(0, buf);
        }
      }
    }});
  }

  for (auto &thread : threadHandles) {
    thread.join();
  }

  threadHandles.clear();

  std::mt19937 g(12345);  // 固定种子，每次运行结果相同
  std::shuffle(chunks.begin(), chunks.end(), g);

  for (int i = 0; i < 8; i++) {
    threadHandles.push_back(std::thread{[&chunks, idx = i]() {
      std::vector<char> buf(8, 0), expected(8, idx);
      for (int j = 0; j < N; ++j) {
        if (chunks[j]->meta().pos.chunkIndex() % 8 == idx) {
          chunks[j]->pread(0, buf);
          ASSERT_EQ(buf, expected);
        }
      }
    }});
  }

  for (auto &thread : threadHandles) {
    thread.join();
  }

  chunks.clear();
  ASSERT_EQ(allocator->allocator_.fullGroups_.size(), 0);
  ASSERT_EQ(allocator->allocator_.activeGroups_.size(), 0);

  for (auto &entry : fs::directory_iterator(tmpDir)) {
    ASSERT_LE(entry.file_size(), 256 * 64 * 1024);
  }
}

}  // namespace nanofs::storage
