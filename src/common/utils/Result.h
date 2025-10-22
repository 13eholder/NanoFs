#pragma once

#include <folly/Expected.h>
#include <folly/logging/xlog.h>

#include "common/utils/Define.h"
#include "common/utils/Status.h"

#define RETURN_ERROR(result) return nanofs::makeError(std::move(result.error()))

#define RETURN_AND_CONVERT_ON_ERROR(result, code)             \
  do {                                                        \
    if (UNLIKELY(result.hasError())) {                        \
      return nanofs::makeError(result.error().convert(code)); \
    }                                                         \
  } while (0)

#define RETURN_ON_ERROR(result)         \
  do {                                  \
    auto &&_result = (result);          \
    if (UNLIKELY(_result.hasError())) { \
      RETURN_ERROR(_result);            \
    }                                   \
  } while (0)

#define RETURN_AND_LOG_ON_ERROR(result)         \
  do {                                          \
    auto &&_result = (result);                  \
    if (UNLIKELY(_result.hasError())) {         \
      XLOGF(ERR, "error: {}", _result.error()); \
      RETURN_ERROR(_result);                    \
    }                                           \
  } while (0)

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
    return fmt::format_to(ctx.out(), "Void{{}}");
  }
};

template <typename T>
struct formatter<folly::Expected<T, nanofs::Status>> : formatter<T> {
  template <typename FormatContext>
  auto format(const folly::Expected<T, nanofs::Status> &r, FormatContext &ctx) const {
    if (r.hasError()) return fmt::format_to(ctx.out(), "{}", r.error());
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