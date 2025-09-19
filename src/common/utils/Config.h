#pragma once

namespace nanofs::config {
namespace fuse {
constexpr const char *kFuseMountPoint = "/home/zmy/fuse-test/mp";
constexpr const char *kFuseStorePath = "/home/zmy/fuse-test/store";
constexpr int kIdleThreads = 10;
constexpr int kMaxThreads = 256;
constexpr int kMaxReadBytes = 1024 * 1024;
}  // namespace fuse
namespace kv {
constexpr const char *kKvPath = "/home/zmy/fuse-test/store/kv";
}

}  // namespace nanofs::config