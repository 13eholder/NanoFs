#pragma once

#include <memory>
#include <string_view>

#include "common/utils/Result.h"
#include "meta/Layout.h"

namespace nanofs::meta {

class MetaEngine : folly::NonCopyableNonMovable {
 public:
  MetaEngine() = default;
  virtual ~MetaEngine() = default;

  static std::unique_ptr<MetaEngine> createMetaEngine();

  virtual Result<Void> init() = 0;

  virtual Result<Entry> lookUp(Ino parent, std::string_view name) = 0;
  // create / mkdir / mknod
  virtual Result<Entry> mkNod(Ino parent, std::string_view name, Type type, uint16_t mode) = 0;
};

}  // namespace nanofs::meta