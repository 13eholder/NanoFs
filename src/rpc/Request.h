#pragma once

#include <cstdint>

#include "rpc/Layout.h"

namespace nanofs::meta {

struct UpdateReq {
  ChunkId chunkId;
  uint64_t offset;
  std::span<const char> buf;
};

}  // namespace nanofs::meta