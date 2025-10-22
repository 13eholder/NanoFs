#pragma once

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
}

}  // namespace nanofs::config