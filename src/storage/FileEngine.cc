#include "storage/FileEngine.h"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <folly/Likely.h>
#include <folly/logging/xlog.h>
#include <unistd.h>

#include "common/utils/Result.h"
#include "storage/StorageEngine.h"

namespace nanofs::storage {

namespace detail {

class PosixFileHandle : public FileHandle {
 public:
  explicit PosixFileHandle(int fd, uint64_t fh)
      : fd_{fd},
        fh_(fh) {}

  ~PosixFileHandle() override { this->close(); }

  uint64_t handle() override { return fh_; }

  Result<Void> close() override {
    if (fd_ != -1) {
      RETURN_ON_ERROR(flush());
      if (UNLIKELY(::close(fd_) != 0)) {
        return makeError(StatusCode::kPosixCloseFailed, "close file failed");
      }
      fd_ = -1;
    }
    return Void{};
  }
  Result<size_t> read(uint64_t offset, std::span<char> buf) override {
    auto res = ::pread(fd_, buf.data(), buf.size(), offset);
    if (UNLIKELY(res == -1)) {
      return makeError(StatusCode::kPosixReadFailed, "read file failed");
    }
    return res;
  }
  Result<size_t> write(uint64_t offset, std::span<const char> buf) override {
    auto res = ::pwrite(fd_, buf.data(), buf.size(), offset);
    if (UNLIKELY(res == -1)) {
      return makeError(StatusCode::kPosixWriteFailed, "write file failed");
    }
    return res;
  }

  Result<Void> flush() override {
    if (UNLIKELY(::fsync(fd_) == -1)) {
      return makeError(StatusCode::kPosixFsyncFailed, "flush file failed");
    }
    return Void{};
  }
  void destroy() override {
    if (LIKELY(fd_ != -1)) {
      this->close();
    }
    delete this;
  }

 private:
  int fd_{-1};
  const uint64_t fh_{0};
};

}  // namespace detail

Result<Void> FileEngine::init() { return Void{}; }
Result<FileHandlePtr> FileEngine::openFile(meta::Ino ino, std::string_view name, uint16_t mode, uint32_t flags) {
  if (flags == 0) {
    flags = O_CREAT | O_TRUNC;
  }

  auto fileName = makeFileName(ino, name);
  auto filePath = kStorePath;
  filePath.append(fileName);
  auto fd = ::open(filePath.c_str(), flags, mode);
  if (UNLIKELY(fd == -1)) {
    XLOGF(DBG, "FileEngine open file failed: {}, error: {}", filePath.c_str(), strerror(errno));
    return makeError(StatusCode::kPosixOpenFailed, "open file failed");
  }

  auto fh = nextFh_.fetch_add(1);
  return FileHandlePtr{new detail::PosixFileHandle(fd, fh)};
}

}  // namespace nanofs::storage