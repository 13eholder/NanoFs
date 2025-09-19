#include "common/utils/Config.h"
#include "fuse/FuseMainLoop.h"

int main(int argc, char *argv[]) {
  return nanofs::fuse::FuseMainLoop(argc, argv, nanofs::config::fuse::kFuseMountPoint);
}