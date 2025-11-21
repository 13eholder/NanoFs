#include "storage/chunk_engine/Cluster.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <linux/falloc.h>
#include <sys/types.h>

#include "common/utils/Config.h"
#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"
#include "fmt/core.h"
#include "storage/chunk_engine/FdWrapper.h"
#include "storage/chunk_engine/GroupId.h"
#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

Result<Void> Cluster::open(const Path &path) {
  directIO_ = FdWrapper{::open(path.c_str(), O_RDWR | O_CREAT | O_DIRECT, 0644)};
  if (UNLIKELY(directIO_ == -1)) {
    return makeError(StorageClientCode::kInitFailed,
                     fmt::format("open cluster {} direct failed: {}", path.c_str(), strerror(errno)));
  }

  syncBufIO_ = FdWrapper{::open(path.c_str(), O_RDWR | O_SYNC, 0644)};
  if (UNLIKELY(syncBufIO_ == -1)) {
    return makeError(StorageClientCode::kInitFailed,
                     fmt::format("open cluster {} sync failed: {}", path.c_str(), strerror(errno)));
  }
  return Void{};
}

Result<Void> Cluster::fallocate(GroupId groupId, bool punchHole) {
  int mode = punchHole ? FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE : FALLOC_FL_KEEP_SIZE;
  if (UNLIKELY(::fallocate(directIO_, mode, groupId.offset(), groupId.size()) == -1)) {
    return makeError(StorageClientCode::kFoundBug,
                     fmt::format("fallocate Group {} failed: {}", groupId, strerror(errno)));
  }
  return Void{};
}
Result<Void> Cluster::pread(Position pos, uint64_t offset, std::span<char> buf) {
  int fd = syncBufIO_.fd();
  if (offset % config::storage::kAlignSize == 0 && buf.size() % config::storage::kAlignSize == 0) {
    fd = directIO_.fd();
  }

  while (!buf.empty()) {
    auto bytes_read = ::pread(fd, buf.data(), buf.size(), pos.offset() + offset);
    if (UNLIKELY(bytes_read == -1)) {
      return makeError(StorageClientCode::kFoundBug, fmt::format("pread failed: {}", strerror(errno)));
    }
    offset += bytes_read;
    buf = buf.subspan(bytes_read);
  }
  return Void{};
}

Result<Void> Cluster::pwrite(Position pos, uint64_t offset, std::span<const char> buf) {
  int fd = syncBufIO_.fd();
  if (offset % config::storage::kAlignSize == 0 && buf.size() % config::storage::kAlignSize == 0) {
    fd = directIO_.fd();
  }
  while (!buf.empty()) {
    auto bytes_write = ::pwrite(fd, buf.data(), buf.size(), pos.offset() + offset);
    if (UNLIKELY(bytes_write == -1)) {
      return makeError(StorageClientCode::kFoundBug, fmt::format("pwrite failed: {}", strerror(errno)));
    }
    offset += bytes_write;
    buf = buf.subspan(bytes_write);
  }
  return Void{};
}

}  // namespace nanofs::storage
