#pragma once

#include <cstdint>
#include <string_view>

namespace nanofs {
using status_code_t = uint16_t;

// 使用 X Macro定义 status_code 并实现转换函数
#define RAW_STATUS(name, value)                   \
  namespace StatusCode {                          \
  inline constexpr status_code_t k##name = value; \
  }

#define STATUS(ns, name, value)                     \
  namespace ns##Code {                              \
    inline constexpr status_code_t k##name = value; \
  }

#include "common/utils/StatusCodeDetail.h"

#undef RAW_STATUS
#undef STATUS

namespace StatusCode {

std::string_view toString(status_code_t code);
int toErrno(status_code_t code);

}  // namespace StatusCode
}  // namespace nanofs