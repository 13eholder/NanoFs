#include "storage/FileEngine.h"

#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <string>
#include <unistd.h>

#include "common/utils/Result.h"
#include "common/utils/StatusCode.h"

namespace nanofs::storage {

Result<Void> FileEngine::init() { return Void{}; }

Result<Void> FileEngine::open(meta::Ino ino, uint32_t flags) {
  (void)ino;
  (void)flags;
  auto filePath = kStorePath;
  auto fileName = filePath.append(std::to_string(ino));
  int fd = ::open(filePath.c_str(), flags);
  if (fd == -1) {
    if (errno == EPERM) {
      return makeError(StatusCode::kAuthenticationFail, strerror(errno));
    }
    XLOGF(ERR, "posix error: {}", strerror(errno));
  }
  assert(fd != -1);
  openFiles[ino] = fd;
  return Void{};
}
Result<ssize_t> FileEngine::read(meta::Ino ino, uint64_t offset, std::span<char> buf) {
  auto fd = openFiles[ino];
  auto readed = ::pread(fd, buf.data(), buf.size(), offset);
  return readed;
}
Result<ssize_t> FileEngine::write(meta::Ino ino, uint64_t offset, std::span<const char> buf) {
  auto fd = openFiles[ino];
  auto written = ::pwrite(fd, buf.data(), buf.size(), offset);
  return written;
}
Result<Void> FileEngine::flush(meta::Ino ino) {
  auto fd = openFiles[ino];
  ::fsync(fd);
  return Void{};
}

Result<Void> FileEngine::close(meta::Ino ino) {
  auto fd = openFiles[ino];
  ::close(fd);
  openFiles.erase(ino);
  return Void{};
}
Result<Void> FileEngine::remove(meta::Ino ino) {
  auto name = std::to_string(ino);
  ::unlink(name.c_str());
  return Void{};
}

Result<Void> FileEngine::truncate(meta::Ino ino, uint64_t newSize) {
  (void)ino;
  (void)newSize;
  assert(false);
  return Void{};
}

}  // namespace nanofs::storage