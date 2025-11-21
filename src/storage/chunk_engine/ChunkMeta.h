#pragma once

#include <cstdint>

#include "storage/chunk_engine/Position.h"

namespace nanofs::storage {

struct ChunkMeta {
  explicit ChunkMeta(Position pos)
      : pos(pos),
        chunksize(pos.chunkSize()) {}

  Position pos;
  uint32_t chunksize{};
  uint32_t checksome{};
  uint64_t version{};
  uint32_t length{};
};

}  // namespace nanofs::storage