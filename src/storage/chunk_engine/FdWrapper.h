#pragma once

#include <unistd.h>
#include <utility>

namespace nanofs::storage {

class FdWrapper {
 public:
  explicit FdWrapper(int fd = -1)
      : fd_{fd} {}

  ~FdWrapper() { close(); }

  FdWrapper(const FdWrapper &) = delete;
  FdWrapper &operator=(const FdWrapper &) = delete;

  FdWrapper(FdWrapper &&other)
      : fd_{other.release()} {}

  FdWrapper &operator=(FdWrapper &&other) {
    close();
    fd_ = other.release();
    return *this;
  }

  operator int() const { return fd_; }
  int fd() const { return fd_; }

  int release() { return std::exchange(fd_, -1); }
  void close() {
    if (fd_ != -1) {
      ::close(fd_);
      fd_ = -1;
    }
  }

 private:
  int fd_;
};

}  // namespace nanofs::storage