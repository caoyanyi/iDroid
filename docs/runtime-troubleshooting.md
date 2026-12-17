# 运行问题分析与复测

2026-12-17：已同步源仓库至 `f3c5dd0`。当前回归脚本使用上游 `socktest`、
`PanelOutboxTest` 和实际 relay；下文保留早期诊断背景，最新变化见
[本次同步记录](upstream-sync-20261217.md)。

2026-12-11 同步说明：上游已新增网络/DNS、电池桥接、Gigacage/JIT 和图形修复。
下文描述昨日的分析和测试。当前内核采用上游实现，保留本地下载源选择、界面及
显示恢复改动；同步后的真机结果见 [12 月 11 日测试记录](device-test-ace6t-20261211.md)。

报告设备：一加 ACE6T，ColorOS 17.0.1 / Android 17（用户提供）。现象包括
iOS 无网络、页面卡住、在 iOS 设置中切换语言后黑屏，以及返回、上滑手势被
Android 接管。前期完成源码检查后，已通过 USB 连接这台手机做对照测试；
历史实测结果见 [12 月 10 日测试记录](device-test-ace6t.md)，当前结果以上面的新记录为准。

## 源码确认的问题与修改

### 网络

旧版 `kernel/bsd_fs.cpp` 的 `socket` 只处理 PF_SYSTEM 的占位描述符，普通
IPv4 / IPv6 返回 `EAFNOSUPPORT`；`connect` 也拒绝普通地址。`getsockopt`
统一返回零，不能报告连接失败。AndroidManifest 已声明 INTERNET 权限。

12 月 10 日曾新增本地 `kernel/bsd_net.cpp`。12 月 11 日同步后采用上游实现，
不再保留该本地实现；以下为当时的修改范围：

- 桥接 IPv4 / IPv6 TCP、UDP，转换 Darwin 地址结构、收发标志和常用 socket 选项。
- 实现 bind、listen、accept、地址查询、shutdown、sendto / recvfrom、sendmsg / recvmsg
  以及普通 connect / connectx（含 nocancel 变体）。
- 将非阻塞连接的 SO_ERROR 转成 Darwin 错误码，未知选项返回错误。
- 保留原有 PF_SYSTEM 占位行为。

这只是基础 socket 通路。DNS 配置、接口和路由发现、NECP 网络策略、多路径连接及
辅助消息仍不完整，因此不能以回环测试通过推断 Safari 或其他应用已经能够上网。
本次没有伪造 Wi-Fi 已连接，也没有硬编码公共 DNS。

### 卡住、黑屏

- 原生显示层在持有全局锁时以阻塞方式发送回执。若 GPU / relay 一端不再消费，
  UI 线程及接收线程可能等在同一把锁上。现在使用非阻塞发送；拥塞时关闭该次连接，
  由现有重连流程清理未释放的图像并重新发送句柄。relay 转发同样不无限等待。
- `PanelView` 原先在接收线程持有画面锁时等待 Surface 绘制，而 Surface 的销毁在
  UI 线程上进行。现在将绘制合并投递到主线程，避免这种锁与 Surface 生命周期的交叉等待。
- 触摸输出队列原先没有上限，写失败也不会主动唤醒阻塞读取的线程。现在限制积压量，
  发生积压或写错误即关闭连接，服务端据此取消旧触点，再重新连接。
- 启动线程完成后，只允许仍在前台的那次 Activity 启动观察器和更新状态，避免退出或
  快速切回时重新启动过期观察器；提前进入设置引导的 Activity 也可安全停止。

这些是可以从源码确认的阻塞与恢复缺陷，覆盖了界面进程重启时可能遇到的路径。
但没有证据确认本次语言切换黑屏究竟由哪一个触发；SpringBoard、backboardd 崩溃、
GPU 上下文清理或 Android 终止子进程等情况，仍需日志区分。

### 手势

- Android 返回键、没有进度回调的返回操作，以及右边缘返回手势，转成 iOS 左边缘返回滑动。
- 左边缘中部保留系统允许范围内的触摸排除区，其他位置由预测返回回调转发。
- 根据系统报告的 mandatory gesture inset，将 iOS 面板底部上移并增加 12 dp 起手余量。
  iOS Home 上滑应从画面中的 Home 指示条开始。

Android 不允许普通应用排除底部 Home / 快速切换手势；从手机物理底边上滑仍属于
Android。这个限制及推荐的 inset 处理方式见
[Android 手势导航官方说明](https://developer.android.com/develop/ui/views/touch-and-input/gestures/gesturenav)。

## 本地验证

在 arm64 Linux 上运行 `sh scripts/test-runtime-host.sh`（需要 C / C++ 编译器及 JDK）：

- 通过真实 Darwin syscall 分派与本机 socket 通信：IPv4 / IPv6 TCP、UDP，connectx 及初始数据拒绝，
  地址截断，PEEK / WAITALL / DONTWAIT，分散收发，报文截断、超时选项和拒绝连接错误码。
- 将显示回执队列填满，确认不会阻塞，并且关闭连接以触发恢复。
- 模拟画面服务退出、重连、输入端停止消费与停止线程，确认恢复流程和积压上限。
  同一个输入积压测试在修改前的 PanelLink 上失败。

Android Java 源码另外使用 API 36 的 android.jar 编译检查（资源 ID 使用临时生成的
声明，不替代 aapt 打包）。修改过的原生代码也用 NDK 29 的 Bionic / Android 头文件，
通过 arm64 Android 目标的 Clang 19 语法检查。完整 APK 构建与真机行为不能由这些
测试替代；需要按 README 使用项目所需的 Android / iOS 构建环境。

随后已完成内核的 Android arm64 编译、静态链接及手机执行验证；新增的
`mach_port_get_refs` 回归测试在修复前失败，修复后分别以 adb shell 和应用 UID 通过。
常规 NDK / CMake 构建环境中可在 `scripts/build.sh` 后运行
`ANDROID_SERIAL=手机序列号 sh scripts/test-portrefs.sh`。

## 真机复测与保留证据

### 安装修改版

当前修改需要重新构建内核和 APK，安装时保留原来的应用数据。在已有完整构建环境、
已构建 GPU / 音频等组件的电脑上，在项目根目录运行：

```sh
adb devices -l
export ANDROID_SERIAL=你的手机序列号
sh scripts/build.sh
sh scripts/build-apk.sh
adb install -r build/apk/idroid.apk
```

仅更新 Java 代码不足以带入网络修改；网络实现编译进 APK 内的 libikernel.so。
这些命令不重新下载固件。首次进入修改版前，先保存原版本的故障日志。

### 无网络与 Safari 闪退分别测试

上游现在提供出站 socket、DNS 桥接及部分网络路径信息；网络状态变化和完整 Wi-Fi
设备行为仍有局限。Android 的 Wi-Fi 已连接，或 iOS 设置里打开 Wi-Fi，都不等于
所有 iOS 应用已能联网。基础 socket 测试通过也不代表浏览器全流程通过。

先在 Android 自带浏览器确认同一 Wi-Fi 能访问网页，再做以下两次独立复现，
每次只打开 Safari 一次，记录启动后多久退出、是否已经输入网址：

| 复现 | 操作 | 需要区分的问题 |
| --- | --- | --- |
| Safari 启动 | 保持其他设置不变，启动 Safari，暂不输入网址 | 应用能否启动；若直接退出，需要崩溃日志 |
| iOS Wi-Fi 开关 | 在 iOS 内切换 Wi-Fi 后，再启动 Safari | 开关是否触发新的错误；开关本身不作为联网成功的依据 |

每次复现后立即导出日志，并分别命名为 safari-start 和 safari-wifi。联网失败的界面与
进程崩溃应分开记录；没有网络本身不能证明 Safari 闪退的具体原因。日志归档中应优先查看
MobileSafari 及 com.apple.WebKit.* 相关记录，确认退出的是 Safari 主进程还是 WebKit 辅助进程。

### 黑屏与手势

1. 构建并安装修改后的应用，保留现有固件与 Data 卷，无需为本次修改重新下载固件。
2. 连续进入 iOS 设置子页面，从左、右边缘返回，并测试 Android 返回键；取消一次
   返回滑动，检查页面是否跟随复原、后续触摸是否仍有效。
3. 从 iOS 画面中的 Home 指示条向上滑动；再从物理底边滑动，后者应仍进入 Android。
4. 在 iOS 内切换语言，记录黑屏持续时间；若未恢复，先导出日志，再停止和重新打开应用。
5. 重复切到 Android 桌面再返回 iDroid，观察静止页面与动画页面是否都恢复。

### 保存日志

长按应用图标 → Settings → Share logs 可以保存日志；每次重新启动 iOS 都会覆盖
ikernel.log，因此应先导出。使用 adb 也可以先保存原始日志：

```sh
adb shell run-as dev.idroid.panel cat files/ikernel.log > ikernel.log
adb shell run-as dev.idroid.panel cat files/gpu-host.log > gpu-host.log
adb logcat -d -v threadtime > android-logcat.txt
```

没有启用 GPU 的构建可能没有 gpu-host.log。需要更详细的 guest 跟踪时，在
`files/ikernel.args` 中按“一行一个参数”设置，再复现一次：

```text
--log
load,missing,frames
```

重点查看切换语言前后的退出、崩溃、反复启动记录，panel / display link 断开情况，
GPU 等待与上下文释放记录，以及 Android 是否终止了子进程。这个跟踪范围不能代替
具体进程的调用栈，后续可按日志中的异常进程缩小跟踪。
