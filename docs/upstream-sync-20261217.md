<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# 2026-12-17 源仓库同步

将 `tiann/iDroid` 的 `main`（`f3c5dd0`）合入 fork 的 `main`，纳入自 `6a92751`
以来的 775 个上游提交。合并前先同步 fork 已有的 11 个提交（至 `4420568`）。

采用上游新的显示回执、Unix socket、面板生命周期和手势实现，保留新版多设备支持。
旧 TCP 面板测试与独立网络测试由上游 `PanelOutboxTest` 和 `socktest` 替代；显示
背压测试直接调用当前的 relay，继续检查输出队列满时不会阻塞。

保留自定义 HTTPS 固件源与本地 IPSW 入口，适配所选设备的 URL、大小、并行下载和
取消机制。iPhone 沿用已有来源设置，其他设备分别保存设置。账号诊断仍默认关闭；
诊断环境变量的计数和进程识别已适配新版 exec 流程。

Orchid 打包保留新版多设备资源、相机和共享组件，编译 hidden API 桩但不将其打入
DEX，并包含上游运行库。沿用新版应用私有 socket，不再增加旧 TCP 端口。CI 使用
Android 37 SDK，发行版和 beta 的 artifact 名称区分 Orchid；APK 检查接受匹配组件
自身携带的 GPU 协议版本标记。

## 本机验证

- 使用 Clang 19 和 NDK r29 sysroot 编译、静态链接 Android arm64 内核的全部 47 个源文件。
- `portrefs` 以相同内核对象链接并执行通过。
- 上游主机测试完成构建；常规测试及 `locktest` 执行通过。`workqtest` 的首个 upcall
  检查失败：`kport=0x1003 self=0x1103 tsd=0`。使用独立、未修改的上游 `f3c5dd0`
  和相同本机 GCC 构建后复现同一错误，因此没有在同步提交中修改上游工作队列行为。
- `sh scripts/test-runtime-host.sh`：诊断、上游 socket、relay 背压和面板队列测试通过。
- `python3 -m unittest discover -s tests/host -p 'test_*.py'`：45 项通过。
- 上游 Test 工作流中的 Java 单元测试通过。
- `python3 scripts/check-translations.py` 与 `python3 tests/android/test_translations.py` 通过。
- `tools/fwprep/with-apfs.sh test ./...` 通过。
- 使用 Android 37 SDK 完成应用 Java 编译及固件来源校验；Orchid 诊断模式的暂存、
  原生显示库、relay、资源编译、Java 编译和 DEX 转换通过。

本轮未生成完整 APK、安装到手机或进行固件启动测试。此前 ACE6T 测试及 APK 的
版本、校验值仍是历史结果，不代表本次同步后的运行情况。

合并前工作区的 26 个修改文件已保存在
`.git/idroid-merge-backups/20261217-151014/`，另保留名为
`before origin/main merge 2026-12-17: preserve local work` 的 stash。其内容已由
fork 中的后续提交覆盖或完善，本轮没有将旧版内容重新覆盖到新版实现。
