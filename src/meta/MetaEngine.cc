#include "meta/LocalMetaEngine.h"

namespace nanofs::meta {

std::unique_ptr<MetaEngine> MetaEngine::createMetaEngine() { return std::make_unique<LocalMetaEngine>(); }

}  // namespace nanofs::meta