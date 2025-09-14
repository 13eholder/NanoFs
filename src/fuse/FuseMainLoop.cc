#include "fuse/FuseMainLoop.h"

#include <cstdlib>
#include <folly/ScopeGuard.h>
#include <functional>
#include <stack>
#include <string>
#include <vector>

#include "common/utils/Config.h"
#include "fmt/core.h"
#include "fuse/FuseOps.h"

namespace nanofs::fuse {

int FuseMainLoop(const std::string &mountPoint) {
  // 获取FuseOpts
  // 创建清理函数并注册到SCOPE_EXIT
  // 初始化FuseArgs并解析参数
  std::stack<std::function<void()>> onExitHooks;
  SCOPE_EXIT {
    while (!onExitHooks.empty()) {
      onExitHooks.top()();
      onExitHooks.pop();
    }
  };
  std::vector<std::string> fuseArgs;
  // 结束时自动umount
  fuseArgs.push_back("-o");
  fuseArgs.push_back("auto_mount");
  // 一次读取的最大值
  fuseArgs.push_back("-o");
  fuseArgs.push_back(fmt::format("max_read={}", 1024 * 1024));
  fuseArgs.push_back(mountPoint);
  // 标识
  fuseArgs.push_back("-o");
  fuseArgs.push_back("subtype=nanofs");
  fuseArgs.push_back("-o");
  fuseArgs.push_back("fsname=nanofs");

  std::vector<char *> argv(fuseArgs.size());
  for (size_t i = 0; i < fuseArgs.size(); i++) {
    argv[i] = const_cast<char *>(fuseArgs[i].c_str());
  }

  fuse_args args = FUSE_ARGS_INIT(int(argv.size()), argv.data());
  fuse_cmdline_opts opts;
  if (fuse_parse_cmdline(&args, &opts)) {
    return 1;
  }

  onExitHooks.push([&]() {
    free(opts.mountpoint);
    fuse_opt_free_args(&args);
  });

  if (opts.show_help) {
    fuse_cmdline_help();
    fuse_lowlevel_help();
  } else if (opts.show_version) {
    fuse_lowlevel_version();
  }

  fuse_loop_config *config = fuse_loop_cfg_create();
  onExitHooks.push([&]() { fuse_loop_cfg_destroy(config); });

  const auto &fuse_ops = getFuseOps();
  fuse_session *se = fuse_session_new(&args, &fuse_ops, sizeof(fuse_ops), nullptr);
  onExitHooks.push([&]() { fuse_session_destroy(se); });

  if (fuse_set_signal_handlers(se)) {
    return 1;
  }
  onExitHooks.push([&]() { fuse_remove_signal_handlers(se); });

  if (fuse_session_mount(se, opts.mountpoint)) {
    return 1;
  }
  onExitHooks.push([&]() { fuse_session_unmount(se); });

  fuse_daemonize(opts.foreground);

  int ret = 1;
  if (opts.singlethread) {
    ret = fuse_session_loop(se);
  } else {
    fuse_loop_cfg_set_clone_fd(config, opts.clone_fd);
    fuse_loop_cfg_set_idle_threads(config, config::fuse::kIdleThreads);
    fuse_loop_cfg_set_max_threads(config, config::fuse::kMaxThreads);
    ret = fuse_session_loop_mt(se, config);
  }

  return ret ? 1 : 0;
}

}  // namespace nanofs::fuse