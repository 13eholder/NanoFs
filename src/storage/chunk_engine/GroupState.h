#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>

#include "common/utils/Result.h"

namespace nanofs::storage {

// 掌管256个块的位图
class GroupState {
 public:
  GroupState() = default;

  GroupState(const uint64_t (&bits)[4]) {
    for (int idx = 0; idx < kItemNum; ++idx) {
      bits_[idx] = bits[idx];
      count_ += std::popcount(bits_[idx]);
    }
  }

  static GroupState fullGroupState() {
    static const uint64_t bits[kItemNum] = {kFullBit, kFullBit, kFullBit, kFullBit};
    return GroupState(bits);
  }

  Result<uint8_t> allocate() {
    for (int idx = 0; idx < kItemNum; ++idx) {
      if (bits_[idx] == kFullBit) {
        continue;
      }
      uint8_t index = std::countr_one(bits_[idx]);
      bits_[idx] |= 1ull << index;
      ++count_;
      return index + idx * kItemBits;
    }
    return makeError(StorageClientCode::kNoSpace);
  }
  void deallocate(uint8_t index) {
    bits_[index / kItemBits] &= ~(1ull << index % kItemBits);
    --count_;
  }

  size_t level() const { return count_ / 64; }

  uint32_t count() const { return count_; }

  bool full() const { return count_ == 256; }

  bool empty() const { return count_ == 0; }

 private:
  static constexpr uint64_t kFullBit = ~0ull;
  static constexpr int kItemNum = 4;
  static constexpr uint8_t kItemBits = 64;
  uint32_t count_{};
  uint64_t bits_[4]{};
};

}  // namespace nanofs::storage