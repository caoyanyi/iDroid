# 一加 Ace 6T USB 测试记录

这是 2026-12-10 的历史测试。2026-12-11 已同步到上游 `6a92751`，采用上游的网络、
电池、WebKit 内存和端口实现；本文记录的故障不代表同步后的源码仍缺少这些实现。
同步后的复测、已验证行为及剩余问题见 [12 月 11 日测试记录](device-test-ace6t-20261211.md)。

设备：PLR110 / OnePlus Ace 6T，Android 17（API 37），ColorOS 17.0.1。
安装版本：发布版 `dev.idroid.panel`，versionName 0.2，versionCode 2。
测试日期：2026-12-10。

## 数据和安装状态

未卸载应用，未清除数据，未重新下载或重新准备固件。已把原内核日志、GPU 日志及
安装包保存在本地 `build/device-test/baseline/`，后续测试日志也在 `build/device-test/`。

发布版的签名私钥不在当前工作区，无法用自签名 APK 覆盖它。因此通过应用 UID 的
`files/dev/ikernel` 运行新内核，继续使用原来的固件和发布版 Android 显示端。
开发内核使用独立 scratch 目录，启动前停止旧系统，避免两个系统同时写 Data 卷。
这不等于已经更新安装了 APK；APK 中的 Java 和原生显示层修复没有在该发布版上生效。

## 实测结果

| 项目 | 结果 | 限制 |
| --- | --- | --- |
| 基础网络 syscall | 通过 | 真实手机上以应用 UID 运行 IPv4 / IPv6、TCP / UDP、connectx、消息与错误码测试；不是浏览器联网测试 |
| Safari 原版启动 | 复现闪退 | MobileSafari 在 `0x19a8c07d8` 触发断言 |
| Safari 首个崩溃修复 | 主界面可打开 | WebContent 仍崩溃，不能认定浏览器可用 |
| Android 物理底边上滑 | 复现回到 Android 桌面 | 发布版 Java 未更新，尚未验证修改后的手势布局 |
| 电池状态 | 桥接缺失 | Android 初次读取 96%、USB 充电，后续读取 98%；iOS 注册表没有电池电源服务 |
| iOS 切换语言黑屏 | 未完成复测 | 设置页滑动仍异常，本轮未完成语言切换；不把源码中的阻塞修复视为已解决该机问题 |

### Safari 的首个崩溃原因

根据缓存的公开符号表，崩溃位于 `WTF::MachSendRight::adopt`，调用链来自
`WebCore::SharedMemoryHandle::createVMShare`。WebKit 会用 `mach_port_get_refs`
核对端口引用；兼容层此前没有对应的 MIG 分派，返回 `MIG_BAD_ID (-303)`，
触发 WebKit 的断言。

现在实现了引用计数查询及 MIG 回复，读取真实的发送、接收、send-once、port-set 和
dead-name 引用计数；同时修复释放接收权时误删剩余 dead-name 引用的问题。
没有通过跳过 WebKit 断言来掩盖错误。

回归测试 `tests/host/portrefs.cpp` 直接测试真实 IPC 表和 MIG 回复，在修改前返回
`-303` 并失败，修改后在手机 shell 与应用 UID 下均通过。调用语义参考
[XNU mach_port_get_refs 文档](https://raw.githubusercontent.com/apple-oss-distributions/xnu/main/osfmk/man/mach_port_get_refs.html)。

### WebContent 的下一处故障

修复后 Safari 主界面出现，WebContent 子进程在 `0x19b2243c4` 触发 Gigacage
分配失败断言。该调用尝试为对齐的 cage 预留 32 GiB 虚拟区间。兼容层的地址区间与
分配器需要进一步核对；这不是已经确认的物理内存不足。本次没有关闭 Gigacage、
跳过断言或修改该层内存布局。

完整联网的 DNS、接口和路由、NECP 等缺失也仍存在；修复 Safari 主进程启动
不能替代这些实现。

### 电池为什么为空

手机可正常报告电量和充电状态。已检查其安装的 `registry.bin`，其中没有
`AppleSmartBattery`、`IOPMPowerSource`、`CurrentCapacity` 和 `MaxCapacity`。
现有 Android 端也没有向 guest 转发电池状态的实现。

应用 UID 直接读取 Android 电池 sysfs 的 capacity 被系统拒绝。后续需要通过
Android 正常的电池状态接口取得数据，再发布 guest 电源属性及变化通知；仅给状态栏
写一个固定百分比无法正确支持电量和充电状态更新。本次只完成诊断，尚未实现该桥接。

## 构建与验证范围

本机使用 Clang 19、NDK 29 的 arm64 Bionic / libc++ 头文件和静态库，完整编译、
链接了当前内核，并在设备执行。没有构建或覆盖安装新的完整 APK，也没有重新构建
发布版的 GPU host。主界面测试使用发布版 GPU host 与已有 Metal bundle。

源码改动和设备测试日志均保留在工作区，未提交或推送。

结束本轮采集前已保存详细日志，并关闭开发内核的详细跟踪后再次启动，避免持续积累
调试输出。手机的 APK 仍是 v0.2；当前运行的是临时开发内核，结束该内核或重启手机后，
发布版 APK 会继续使用自己原有的内核。这种验证方式没有改变安装包的签名。
