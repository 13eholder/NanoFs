#pragma once

#include <cstdint>

#include "storage/chunk_engine/GroupId.h"
namespace nanofs::storage {
/**
 * @note 24 bit chunk size + 8 bit cluster + 24 bit group id  + 8 bit chunk index
 */
class Position {
 public:
  Position()
      : Position(GroupId(), 0) {}
  Position(GroupId groupId, uint8_t chunkIndex)
      : bits_((groupId.bits() & ~(0xffull)) | chunkIndex | (((uint64_t)groupId.cluster()) << 32)) {}
  explicit Position(uint64_t bits)
      : bits_(bits) {}

  auto operator<=>(const Position &rhs) const = default;

  GroupId groupId() const { return GroupId{chunkSize(), group(), cluster()}; }
  uint32_t chunkSize() const { return bits_ >> 40 << 8; }
  uint32_t group() const { return ((uint32_t)bits_) >> 8; }
  uint8_t cluster() const { return (bits_ >> 32) & 0xff; }
  uint8_t chunkIndex() const { return bits_ & 0xff; }
  uint64_t offset() const { return groupId().offset() + chunkIndex() * chunkSize(); }
  uint64_t bits() const { return bits_; }

 private:
  uint64_t bits_{0};
};

}  // namespace nanofs::storage

namespace std {
template <>
struct hash<nanofs::storage::Position> {
  size_t operator()(const nanofs::storage::Position &pos) const noexcept { return std::hash<uint64_t>{}(pos.bits()); }
};

}  // namespace std

FMT_BEGIN_NAMESPACE

template <>
struct formatter<nanofs::storage::Position> : formatter<uint64_t> {
  template <typename FormatContext>
  auto format(const nanofs::storage::Position &pos, FormatContext &ctx) const {
    return fmt::format_to(ctx.out(),
                          "Position:(ChunkSize {}, Group {}, Cluster {}, ChunkIndex {})",
                          pos.chunkSize(),
                          pos.group(),
                          pos.cluster(),
                          pos.chunkIndex());
  }
};

FMT_END_NAMESPACE