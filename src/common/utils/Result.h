#pragma once

#include "common/utils/Status.h"
#include "folly/Expected.h"

namespace nanofs {

template <typename T>
using Result = folly::Expected<T, Status>;

}