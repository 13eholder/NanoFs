#include "common/utils/StatusCode.h"

#include <string_view>

namespace nanofs::StatusCode {
std::string_view toString(status_code_t code) {
  switch (code) {
#define RAW_STATUS(name, ...) \
  case k##name:               \
    return #name;
#define STATUS(ns, name, ...) \
  case ns##Code::k##name:     \
    return #name;
#include "common/utils/StatusCodeDetail.h"

#undef RAW_STATUS
#undef STATUS
  }
  return "UnknownStatusCode";
}
}  // namespace nanofs::StatusCode