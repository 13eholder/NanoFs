#pragma once

#include "common/utils/Define.h"
#include "common/utils/Status.h"
#include "fmt/core.h"
#include "folly/Expected.h"

namespace nanofs {

template <typename T>
using Result = folly::Expected<T, Status>;

using Void = folly::Unit;

template <typename... Args>
NANOFS_NODISCARD inline folly::Unexpected<Status> makeError(Args &&...args) {
  return folly::makeUnexpected(Status(std::forward<Args>(args)...));
}

}  // namespace nanofs

FMT_BEGIN_NAMESPACE

template <>
struct formatter<folly::Unit> : formatter<std::string_view> {
  template <typename FormatContext>
  auto format(const folly::Unit &, FormatContext &ctx) const {
    return format_to(ctx.out(), "Void{{}}");
  }
};

// template <typename T>
// struct formatter<nanofs::Result<T>> : formatter<T> {
//   template <typename FormatContext>
//   auto format(const nanofs::Result<T> &r, FormatContext &ctx) const {
//     if (r.hasError()) return formatter<nanofs::Status>::format(r.error(), ctx);
//     return formatter<T>::format(r.value(), ctx);
//   }
// };

template <typename T>
struct formatter<folly::Expected<T, nanofs::Status>> : formatter<T> {
  template <typename FormatContext>
  auto format(const folly::Expected<T, nanofs::Status> &r, FormatContext &ctx) const {
    if (r.hasError()) return fmt::formatter<nanofs::Status>::format(r.error(), ctx);
    return fmt::formatter<T>::format(r.value(), ctx);
  }
};

template <>
struct formatter<folly::Unexpected<nanofs::Status>> : formatter<nanofs::Status> {
  template <typename FormatContext>
  auto format(const folly::Unexpected<nanofs::Status> &status, FormatContext &ctx) const {
    return formatter<nanofs::Status>::format(status.error(), ctx);
  }
};

FMT_END_NAMESPACE