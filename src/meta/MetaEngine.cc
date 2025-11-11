#include "meta/LocalMetaEngine.h"

namespace nanofs::meta {

std::shared_ptr<MetaEngine> MetaEngine::createMetaEngine() { return std::make_shared<LocalMetaEngine>(); }

}  // namespace nanofs::meta