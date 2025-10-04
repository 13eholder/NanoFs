#pragma once

#include <atomic>
#include <cstdint>
#include <sstream>

#include "common/utils/Config.h"
#include "common/utils/Path.h"
#include "storage/StorageEngine.h"

namespace nanofs::storage {

class FileEngine : public StorageEngine {
 public:
  Result<Void> init() override;
  Result<FileHandlePtr> openFile(meta::Ino ino, std::string_view name, uint16_t mode, uint32_t flags) override;

  //   Result<Void> dumpAllHandles() override { return Void{}; }
  //   Result<Void> loadAllHandles() override { return Void{}; }

 private:
  std::string makeFileName(meta::Ino ino, std::string_view name) { return (std::stringstream{} << ino << name).str(); }

  const Path kStorePath{config::fuse::kFuseStorePath};
  // invalid fh == 0
  std::atomic<uint64_t> nextFh_{1};

  //   std::mutex fileMu_;
  //   std::unordered_map<uint64_t, std::string> fh2name_;
};

}  // namespace nanofs::storage