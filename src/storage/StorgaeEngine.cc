#include "storage/FileEngine.h"

namespace nanofs::storage {
std::unique_ptr<StorageEngine> StorageEngine::createStorageEngine() { return std::make_unique<FileEngine>(); }
}  // namespace nanofs::storage