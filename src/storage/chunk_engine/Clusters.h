#pragma once

#include <array>
#include <cstdint>

#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "storage/chunk_engine/Cluster.h"

namespace nanofs::storage {

class Clusters {
 public:
  Result<Void> open(const Path &path, uint32_t chunkSize);
  Result<Void> pread(Position pos, uint32_t offset, std::span<char> buf);
  Result<Void> pwrite(Position pos, uint32_t offset, std::span<const char> buf);
  Result<Void> allocate(GroupId groupId);
  Result<Void> deallocate(GroupId groupId);

 private:
  Path path_;
  uint32_t chunkSize_;
  std::array<Cluster, 256> clusters_;
};

}  // namespace nanofs::storage