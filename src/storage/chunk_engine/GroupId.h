#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include "common/utils/Config.h"
#include "fmt/core.h"

namespace nanofs::storage {
/**
 * @note 32 bits chunk size + 24 bits group id + 8 bits cluster
 */
class GroupId {
 public:
  GroupId()
      : GroupId(config::storage::kChunkSizeSmall, 0, 0) {}

  GroupId(uint32_t chunkSize, uint32_t groupId, uint8_t cluster)
      : bits_(((uint64_t)chunkSize << 32) | (groupId << 8) | cluster) {}
  explicit GroupId(uint64_t bits)
      : bits_(bits) {}

  auto operator<=>(const GroupId &rhs) const = default;

  uint32_t chunkSize() const { return bits_ >> 32; }
  uint32_t group() const { return ((uint32_t)bits_) >> 8; }
  uint8_t cluster() const { return bits_; }

  uint64_t offset() const { return size() * group(); }
  uint64_t size() const { return 256 * chunkSize(); }
  uint64_t bits() const { return bits_; }

  GroupId next() const { return GroupId{bits_ + 1}; }

 private:
  uint64_t bits_{0};
};

}  // namespace nanofs::storage

namespace std {
template <>
struct hash<nanofs::storage::GroupId> {
  size_t operator()(const nanofs::storage::GroupId &groupId) const noexcept {
    return std::hash<uint64_t>{}(groupId.bits());
  }
};
}  // namespace std

FMT_BEGIN_NAMESPACE

template <>
struct formatter<nanofs::storage::GroupId> : formatter<uint64_t> {
  template <typename FormatContext>
  auto format(const nanofs::storage::GroupId &groupId, FormatContext &ctx) const {
    return fmt::format_to(ctx.out(),
                          "GroupId:(ChunkSize {}, Group {}, Cluster {})",
                          groupId.chunkSize(),
                          groupId.group(),
                          groupId.cluster());
  }
};

FMT_END_NAMESPACE