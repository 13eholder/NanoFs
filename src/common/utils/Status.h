#pragma once

#include <any>
#include <cstdint>
#include <fmt/format.h>
#include <utility>

#include "common/utils/Define.h"
#include "common/utils/StatusCode.h"
#include "folly/Portability.h"

#if !FOLLY_X64 && !FOLLY_AARCH64
#error "The platform must be 64bit!"
#endif

static_assert(std::endian::native == std::endian::little);

namespace nanofs {
// 包含错误码,错误消息和负载
// 高16位为错误码,低48位为指针
class NANOFS_NODISCARD Status {
 public:
  explicit Status(status_code_t code)
      : data_(construct(code, nullptr)) {}

  Status(status_code_t code, std::string_view msg) {
    auto rep = std::make_unique<StatusRep>();
    rep->msg = msg;
    data_ = construct(code, std::move(rep));
  }
  // 显示指明const char* 转换到 std::string_view,不然会出错
  Status(status_code_t code, const char *msg)
      : Status(code, std::string_view(msg)) {}

  Status(status_code_t code, std::string &&msg) {
    auto rep = std::make_unique<StatusRep>();
    rep->msg = std::move(msg);
    data_ = construct(code, std::move(rep));
  }

  Status(Status &&other) = default;
  Status &operator=(Status &&other) = default;

  Status(const Status &other) { *this = other; }
  Status &operator=(const Status &other) {
    if (std::addressof(other) != this) {
      data_ = construct(other.code(), other.rep() ? std::make_unique<StatusRep>(*other.rep()) : nullptr);
    }
    return *this;
  }

  Status convert(status_code_t code) const {
    Status status = Status(StatusCode::kOK);
    status.data_ = construct(code, rep() ? std::make_unique<StatusRep>(*rep()) : nullptr);
    return status;
  }

  status_code_t code() const { return static_cast<status_code_t>(uintptr_t(data_.get()) >> kPtrBits); }
  std::string_view message() const { return rep() ? std::string_view{rep()->msg} : std::string_view{}; }

  bool isOK() const { return code() == StatusCode::kOK; }
  explicit operator bool() const { return isOK(); }

  std::string describe() const {
    return rep() ? fmt::format("{}({}) {}", StatusCode::toString(code()), code(), rep()->msg)
                 : fmt::format("{}({})", StatusCode::toString(code()), code());
  }
  std::ostream &operator<<(std::ostream &os) const { return os << describe(); }

 private:
  static constexpr size_t kPtrBits = 48;
  static constexpr size_t kPtrMask = ((1ul << kPtrBits) - 1);

  struct StatusRep {
    std::string msg;
    std::any payload;
  };
  struct StatusRepDeleter {
    void operator()(StatusRep *rep) { delete extractPtr(rep); }
  };
  using StatusPtr = std::unique_ptr<StatusRep, StatusRepDeleter>;

  static StatusPtr construct(status_code_t code, std::unique_ptr<StatusRep> data) {
    return StatusPtr(reinterpret_cast<StatusRep *>(uintptr_t(data.release()) | (uintptr_t(code) << kPtrBits)));
  }
  static StatusRep *extractPtr(StatusRep *rep) { return reinterpret_cast<StatusRep *>(uintptr_t(rep) & kPtrMask); }

  StatusRep *rep() { return extractPtr(data_.get()); }
  const StatusRep *rep() const { return extractPtr(data_.get()); }

  StatusPtr data_;
};

}  // namespace nanofs

FMT_BEGIN_NAMESPACE

template <>
struct formatter<nanofs::Status> : formatter<nanofs::status_code_t> {
  template <typename FormatContext>
  auto format(const nanofs::Status &s, FormatContext &ctx) const {
    auto msg = s.message();
    if (msg.empty()) {
      return fmt::format_to(ctx.out(), "{}({})", nanofs::StatusCode::toString(s.code()), s.code());
    }
    return fmt::format_to(ctx.out(), "{}({}): {}", nanofs::StatusCode::toString(s.code()), s.code(), msg);
  }
};

FMT_END_NAMESPACE