#include "common/utils/Config.h"
#include "fuse/FuseMainLoop.h"

int main() { return nanofs::fuse::FuseMainLoop(nanofs::config::fuse::kFuseMountPoint); }