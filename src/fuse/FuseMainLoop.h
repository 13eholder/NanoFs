#pragma once

#include <string>

namespace nanofs::fuse {

int FuseMainLoop(int argc, char *argv[], const std::string &mountPoint);

}  // namespace nanofs::fuse