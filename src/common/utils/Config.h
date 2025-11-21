#pragma once

#include <cstdint>
namespace nanofs::config {
namespace fuse {
constexpr const char *kFuseMountPoint = "/home/zmy/fuse-test/mp";
constexpr const char *kFuseStorePath = "/home/zmy/fuse-test/store";
constexpr int kIdleThreads = 10;
constexpr int kMaxThreads = 256;
constexpr int kMaxReadBytes = 1024 * 1024;
// constexpr double kTimeout = 2.0;
constexpr double kAttrTimeout = 30.0;
constexpr double kEntryTimeout = 30.0;
constexpr double kNegativeTimeout = 2.0;
constexpr const char *kLoggingLevel = "DBG";
}  // namespace fuse
namespace kv {
constexpr const char *kKvPath = "/home/zmy/fuse-test/store/kv";
}
namespace storage {
constexpr const char *kStatePath = "/tmp/state";
constexpr uint32_t kChunkSizeSmall = 64 * 1024;         // 64KB
constexpr uint32_t kChunkSizeNormal = 512 * 1024;       // 512KB
constexpr uint32_t kChunkSizeLarge = 4 * 1024 * 1024;   // 4MB
constexpr uint32_t kChunkSizeUltra = 64 * 1024 * 1024;  // 64MB
constexpr uint32_t kChunkSizeShift = 16;                // 64KiB is 2^16
constexpr int kChunkSizeNum = 11;                       // 64KB ~ 64MB
constexpr uint64_t kAlignSize = 4096;
}  // namespace storage

}  // namespace nanofs::config