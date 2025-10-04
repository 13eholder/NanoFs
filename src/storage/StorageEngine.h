#pragma once

#include <cstdint>
#include <folly/Utility.h>
#include <memory>
#include <span>

#include "common/utils/Result.h"
#include "meta/Layout.h"

namespace nanofs::storage {

// 一个FileHandle对应一个进程对于一个文件的句柄,因此会出现多线程并发访问
class FileHandle {
 public:
  virtual ~FileHandle() = default;

  virtual uint64_t handle() = 0;
  //   virtual void ref(uint64_t n) = 0;
  //   virtual void unref(uint64_t n) = 0;

  virtual Result<Void> close() = 0;
  virtual Result<Void> read(uint64_t offset, std::span<char> buf) = 0;
  virtual Result<Void> write(uint64_t offset, std::span<const char> buf) = 0;
  virtual Result<Void> flush() = 0;
  virtual void destroy() = 0;

  struct Deleter {
    void operator()(FileHandle *handle) { handle->destroy(); }
  };
};

using FileHandlePtr = std::unique_ptr<FileHandle, FileHandle::Deleter>;

class StorageEngine : public folly::NonCopyableNonMovable {
 public:
  virtual ~StorageEngine() = default;
  virtual Result<Void> init() = 0;

  static std::unique_ptr<StorageEngine> createStorageEngine();

  virtual Result<FileHandlePtr> openFile(meta::Ino ino, std::string_view name, uint16_t mode, uint32_t flags = 0) = 0;

  //   virtual Result<Void> dumpAllHandles() = 0;
  //   virtual Result<Void> loadAllHandles() = 0;
};

}  // namespace nanofs::storage