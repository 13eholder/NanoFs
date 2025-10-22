#include "storage/FileEngine.h"

namespace nanofs::storage {
std::shared_ptr<StorageEngine> StorageEngine::createStorageEngine() { return std::make_shared<FileEngine>(); }
}  // namespace nanofs::storage