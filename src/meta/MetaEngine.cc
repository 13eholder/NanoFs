#include "meta/LocalMetaEngine.h"

namespace nanofs::meta {

std::shared_ptr<MetaEngine> MetaEngine::createMetaEngine(std::shared_ptr<storage::StorageEngine> storage) {
  return std::make_shared<LocalMetaEngine>(std::move(storage));
}

}  // namespace nanofs::meta