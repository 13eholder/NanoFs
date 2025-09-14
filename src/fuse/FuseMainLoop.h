#pragma once

#include <string>

namespace nanofs::fuse {

int FuseMainLoop(const std::string &mountPoint);

}  // namespace nanofs::fuse