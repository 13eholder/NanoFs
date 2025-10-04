#include "fuse/FuseMainLoop.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <folly/ScopeGuard.h>
#include <folly/logging/Init.h>
#include <folly/logging/LogLevel.h>
#include <folly/logging/LoggerDB.h>
#include <folly/logging/xlog.h>
#include <functional>
#include <fuse3/fuse_opt.h>
#include <stack>
#include <string>

#include "common/utils/Config.h"
#include "fmt/core.h"
#include "fuse/FuseOps.h"

namespace nanofs::fuse {

int FuseMainLoop(int argc, char *argv[], const std::string &mountPoint) {
  folly::initLogging(config::fuse::kLoggingLevel);
  if (auto &&result = InitFs(); result.hasError()) {
    XLOGF(ERR, "InitFs error: {}", result.error());
    return 1;
  }
  // 在ExitHook之前声明,防止stack-after-use
  fuse_args args = FUSE_ARGS_INIT(0, nullptr);
  fuse_cmdline_opts opts;
  fuse_loop_config *config{nullptr};
  fuse_session *se{nullptr};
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

  // 第一个参数一定是程序名
  for (int i = 0; i < argc; i++) {
    fuse_opt_add_arg(&args, argv[i]);
  }
  // 结束时自动umount
  fuse_opt_add_arg(&args, "-o");
  fuse_opt_add_arg(&args, "auto_unmount");
  // 一次读取的最大值
  fuse_opt_add_arg(&args, "-o");
  fuse_opt_add_arg(&args, fmt::format("max_read={}", config::fuse::kMaxReadBytes).c_str());
  // 标识
  fuse_opt_add_arg(&args, "-o");
  fuse_opt_add_arg(&args, "subtype=nanofs");
  fuse_opt_add_arg(&args, "-o");
  fuse_opt_add_arg(&args, "fsname=nanofs");
  fuse_opt_add_arg(&args, mountPoint.c_str());

  if (fuse_parse_cmdline(&args, &opts)) {
    XLOGF(ERR, "fuse_parse_cmdline failed: {}", strerror(errno));
    return 1;
  }
  XLOGF(INFO, "fuse_parse_cmdline mount point: {}", opts.mountpoint);

  onExitHooks.push([&]() {
    free(opts.mountpoint);
    fuse_opt_free_args(&args);
  });

  XLOGF(INFO, "opts.show_help: {}, opts.show_version: {}", opts.show_help, opts.show_version);

  if (opts.show_help) {
    fuse_cmdline_help();
    fuse_lowlevel_help();
  } else if (opts.show_version) {
    fuse_lowlevel_version();
  }

  config = fuse_loop_cfg_create();
  if (!config) {
    XLOG(ERR, "fuse_loop_cfg_create failed");
    return 1;
  }
  onExitHooks.push([&]() { fuse_loop_cfg_destroy(config); });

  const auto &fuse_ops = getFuseOps();

  se = fuse_session_new(&args, &fuse_ops, sizeof(fuse_ops), nullptr);
  if (!se) {
    XLOG(ERR, "fuse_session_new failed");
    return 1;
  }
  onExitHooks.push([&]() { fuse_session_destroy(se); });

  if (fuse_set_signal_handlers(se)) {
    XLOG(ERR, "fuse_set_signal_handlers failed");
    return 1;
  }
  onExitHooks.push([&]() { fuse_remove_signal_handlers(se); });

  if (fuse_session_mount(se, opts.mountpoint)) {
    XLOGF(ERR, "fuse_session_mount failed: {}", strerror(errno));
    return 1;
  }
  onExitHooks.push([&]() { fuse_session_unmount(se); });

  XLOG(INFO, "fuse_daemonize");
  fuse_daemonize(opts.foreground);

  XLOG(INFO, "fuse_session_loop");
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