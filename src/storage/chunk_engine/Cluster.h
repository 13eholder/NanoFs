#pragma once

#include <cstdint>
#include <sys/types.h>

#include "common/utils/Path.h"
#include "common/utils/Result.h"
#include "storage/chunk_engine/FdWrapper.h"

namespace nanofs::storage {

class Position;
class GroupId;

class Cluster {
 public:
  Result<Void> open(const Path &path);
  Result<Void> fallocate(GroupId groupId, bool punchHole);
  Result<Void> pread(Position pos, uint64_t offset, std::span<char> buf);
  Result<Void> pwrite(Position pos, uint64_t offset, std::span<const char> buf);

 private:
  FdWrapper directIO_;
  FdWrapper syncBufIO_;
};

}  // namespace nanofs::storage