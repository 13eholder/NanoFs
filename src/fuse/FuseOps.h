#pragma once

#include "common/utils/Result.h"
#define FUSE_USE_VERSION 312

#include <fuse3/fuse_lowlevel.h>
#include <fuse3/fuse_opt.h>

namespace nanofs::fuse {

Result<Void> InitFs();
const fuse_lowlevel_ops &getFuseOps();

}  // namespace nanofs::fuse