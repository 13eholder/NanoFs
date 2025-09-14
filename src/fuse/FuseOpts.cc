#include "fuse/FuseOps.h"

namespace nanofs::fuse {

const fuse_lowlevel_ops nanofs_ops = {};

const fuse_lowlevel_ops &getFuseOps() { return nanofs_ops; }

}  // namespace nanofs::fuse