#pragma once

#include <chrono>
#include <cstdint>
#include <utility>

namespace nanofs {

inline std::pair<uint64_t, uint64_t> nowSecAndNano() {
  auto du = std::chrono::system_clock::now().time_since_epoch();
  auto sec = std::chrono::duration_cast<std::chrono::seconds>(du);
  auto nano = std::chrono::duration_cast<std::chrono::nanoseconds>(du % std::chrono::seconds(1));
  return {sec.count(), nano.count()};
}

}  // namespace nanofs