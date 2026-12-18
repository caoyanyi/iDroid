# Orchid 测试版 APK

2026-12-18：已准备同签名 `0.9-ace6t-test13-login-diagnostics` / versionCode 15，
增加安全接口占位调用和时间戳诊断。设备未连接，尚未安装；苹果账号登录仍未修复。
检查结果和下一步见 [账号排查记录](apple-account-debug-20261218.md)。

2026-12-17 真机更新：test9 引入图形加载回归，已同签名回退为
`0.9-ace6t-test10` / versionCode 12，原有固件和数据保留。账号登录仍失败，相机与定位
的源码候选尚待真机验证。离线定位包保留原图形组件，不包含未重建的相机补丁；
实际结果见 [本轮设备记录](device-test-ace6t-20261217.md)。

2026-12-17 同步阶段：已合并源仓库至 `f3c5dd0` 并适配新版打包，当时尚未生成新的完整 APK；
同步内容和本机检查见 [本次同步记录](upstream-sync-20261217.md)。下述 APK 信息为历史记录。

2026-12-11：源码已同步上游 `6a92751`，并重新编译内核和固件准备器。图形组件、
音频及 guest 守护进程取自同一提交的官方 CI 构建，包含新的 DNS 桥接。

已真机验证的普通构建：`0.3-ace6t-test5`，versionCode 7，包名 `dev.orchid.runtime`。
输出在 `build/releases/orchid-runtime-0.3-ace6t-test5.apk`，同目录有 SHA-256 和构建信息。
APK SHA-256：`47329df0ee566cdaf3a455fd5c56b9d37395ed5b3257fb5f7bbe305509b5eaaa`。

与此前 Orchid 测试版使用同一包名、同一签名，直接覆盖安装即可。保留下载的
成员文件、断点、安装完成的 iOS 和设置。更新前先暂停下载或准备过程；不要先卸载、
清除数据。发布版 `dev.idroid.panel` 是另一个应用，数据不会自动迁移到 Orchid。
测试签名保存在 `build/orchid-debug.keystore`，后续构建应继续使用并妥善保留它。

## 固件来源

引导的固件步骤提供三种选择，初始默认 Apple 官方：

- **Apple 官方（默认）**：使用项目支持的 Apple IPSW 直链。
- **自定义下载直链**：填写对应固件的 HTTPS 直链，再检测下载源。
- **导入 IPSW 文件**：将完整的
  `iPhone14,7_27.2.1_24B156_Restore.ipsw` 放到手机 Download 目录，选择该文件。
  支持从已经暂停的在线下载切换到本地导入，不要求删除已有断点。

检测只读取 ZIP 元数据及头部，不下载系统镜像。下载源必须支持正确的 HTTP Range，
文件大小、所需成员和校验信息须与该固件匹配。HTTPS 重定向保留，拒绝降级到 HTTP。
安装准备阶段仍可能联网获取少量 Apple 密钥数据，切换 IPSW 下载源不改变这一点。

在线下载只保存所需成员，不保存完整 IPSW。Orchid 的成员位于应用私有目录
`/data/user/0/dev.orchid.runtime/files/firmware/`，系统位于其旁的 `root/`。
普通文件选择器不会显示这个私有目录；它用于选择用户自己下载的完整 IPSW。

## 这版包含什么

包含当前工作区的内核、Java 手势/显示生命周期修复、原生显示层，以及下载源选择。
上下边缘为 Android 保留手势空间，iOS 的控制中心和 Home 手势从应用内画面边缘开始。
固件准备器包含本地 IPSW 和 Unix socket 描述符导入支持；更新时原地刷新 IOKit
注册表并安装 DNS 守护进程，不要求重新下载固件。

图形组件来源为 GitHub artifact `16475017354`（`iDroid-6a92751`）；其 ZIP 的 SHA-256
与 GitHub API 的 digest 一致：
`6a631721c3e1fa9a7479679b3a3d93b140cb4204316de0a04febe331663ea91f`。
打包脚本拒绝缺少 DNS 的旧组件包，除非显式提供 `--dns`。

Java 编译、D8、APK 签名、包完整性检查、fwprep Go 测试和主机回归检查通过。
在 ACE6T 上已覆盖安装并保留原来的系统；电池桥接、部分设置导航、语言切换恢复、
应用内控制中心及 Home 手势已验证。Safari 能显示并滚动网页，但也出现离线提示和
加载失败，不能视为网络问题全部解决。

Apple 账号登录和 App Store 安装尚不可用；临时恢复认证服务的诊断不属于本 APK 的
默认功能。桌面空白小组件、壁纸发白和低对比度仍存在。CPU 渲染对照也有壁纸失败，
因此正式测试仍使用 GPU。详见 [本轮真机测试记录](device-test-ace6t-20261211.md)；
[12 月 10 日记录](device-test-ace6t.md)保留为历史诊断。

## 登录诊断构建

打包时可额外使用 `--account-diagnostics`，在启动时为指定的认证进程启用仅错误域
与错误码收集；默认和普通 CI 构建均不启用。它需要包含 `--guest-errors` 支持的当前
内核，详见 [开发调试说明](development.md#scoped-guest-error-diagnostics)。该选项不代表
登录功能已修复，不记录错误消息正文，也不修改认证或证书验证。
该构建显示为“Orchid 诊断版”。关闭诊断可使用未加此选项的同签名普通构建覆盖更新，
保留数据；设备上启用的认证服务配置与此日志选项相互独立。

已准备 `0.3-ace6t-test6` / versionCode 8，开启上述诊断模式，文件为
`build/releases/orchid-runtime-0.3-ace6t-test6.apk`。完整打包、签名、对齐与组件检查通过，
证书与本地 test5 一致，可用作覆盖更新。SHA-256：
`07133d9a6d8ce660bedbac78f511cb42ea813f45e63c4a3e5a7fca0fed226a3a`。
此包使用优化内核，源码对应 `143aae8`；准备完成时 USB 已断开，尚未更新到手机，
不能把它称为登录修复版。

## GitHub Actions 构建

APK 工作流直接检查成品中的内核、显示层、准备器、GPU、Turnip 配套库、音频、
安装器、DNS 和许可证，并校验 ZIP 的 CRC。没有 Git tag 时的版本回退提示不会再
被当成缺少组件。回归检查可运行：

```sh
python3 -m unittest discover -s tests/host -p 'test_apk_components.py' -v
python3 scripts/check-apk.py /path/to/app.apk
```

打包失败时，工作流将打包日志保存为 `apk-build-diagnostics` artifact，保留 7 天；
仅上传指定日志文件，不包含签名文件或整个构建目录。

在 fork 中，工作流使用同一提交刚构建的组件重新打包为 Orchid，保留独立的包名、
图标和启动画面。分支构建的版本名为 `ci-提交短哈希`，versionCode 使用提交总数；
打 tag 时版本名取 tag 去掉开头的 `v`。本地打包可用 `--version-name`、
`--version-code` 和 `--keystore` 显式指定，避免覆盖以前的构建产物。

要用 CI 产物覆盖手机上现有的 Orchid，仓库 Actions secret `ANDROID_KEYSTORE` 必须
是同一个签名文件的 Base64 编码；本地测试使用 `build/orchid-debug.keystore`。
当前脚本使用密码 `android`，签名器自动选择唯一的密钥条目，兼容本地的 `orchid`
别名和 CI 的 `debug` 别名。签名文件只放在 GitHub secret 或本地忽略目录，不提交到 Git。

没有该 secret 的非 tag 构建仍可生成临时签名测试包，但每次签名不同，不能作为
现有 Orchid 的覆盖更新；保留手机上的应用与镜像。tag 发布仍要求配置签名 secret。
