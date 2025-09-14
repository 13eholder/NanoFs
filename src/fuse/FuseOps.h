#pragma once

#define FUSE_USE_VERSION 312

#include <fuse3/fuse_lowlevel.h>
#include <fuse3/fuse_opt.h>

namespace nanofs::fuse {

const fuse_lowlevel_ops &getFuseOps();

}