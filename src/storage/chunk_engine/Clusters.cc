#include "storage/chunk_engine/Clusters.h"

#include <cstddef>

#include "common/utils/Path.h"
#include "storage/chunk_engine/GroupId.h"
#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

Result<Void> Clusters::open(const Path &path, uint32_t chunkSize) {
  path_ = path;
  chunkSize_ = chunkSize;
  for (size_t cluserId = 0; cluserId < clusters_.size(); ++cluserId) {
    auto p = Path{path}.append(fmt::format("{:02X}", cluserId));
    RETURN_ON_ERROR(clusters_[cluserId].open(p));
  }
  return Void{};
}
Result<Void> Clusters::pread(Position pos, uint32_t offset, std::span<char> buf) {
  return clusters_[pos.cluster()].pread(pos, offset, buf);
}
Result<Void> Clusters::pwrite(Position pos, uint32_t offset, std::span<const char> buf) {
  return clusters_[pos.cluster()].pwrite(pos, offset, buf);
}
Result<Void> Clusters::allocate(GroupId groupId) { return clusters_[groupId.cluster()].fallocate(groupId, false); }
Result<Void> Clusters::deallocate(GroupId groupId) { return clusters_[groupId.cluster()].fallocate(groupId, true); }

}  // namespace nanofs::storage