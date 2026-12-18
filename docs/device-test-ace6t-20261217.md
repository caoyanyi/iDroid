<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# ACE6T 更新与账号诊断：2026-12-17

设备为 PLR110 / OnePlus Ace 6T，ColorOS 17.0.1.200、Android 17 / API 37，4 KiB
主机页。已对 `dev.orchid.runtime` 同签名覆盖更新，保留原有固件、应用数据和引导状态。

## 已安装版本

断开设备前最后安装的是回退图形组件的 `0.9-ace6t-test10` / versionCode 12，显示为
Orchid 诊断版。账号诊断内核对应 `0c522b1`；APK 记录的源码基点为 `88ec29d`，并包含
当时尚未提交的手势实验。手势改动现已移到独立工作区，不进入后续定位测试包。
GPU、音频、guest 守护进程等组件来自上游 `f3c5dd0` 的 beta
APK，整包 SHA-256 与 GitHub release asset 的 digest 一致。固件准备器包含本轮服务
配置保留改动 `1591937`。

- 本地 APK：`build/releases/orchid-runtime-0.9-ace6t-test10.apk`。
- APK SHA-256：`0fbf6b701f88326f84b531958ac4c8530dc330b83929cf4c6e62040a2fa2c130`。
- 上游组件 APK SHA-256：`8a2849792d3169f20ec5cbf5c0138e52092af4c2336b35e3f20137df239bc8c9`。

test8 时已观察到 GPU 显示链持续发送并释放帧，用户能够进入 iOS 的账号登录页面。
test10 覆盖安装和启动成功，已核对设备上的主 Metal 包恢复为原组件的相同字节。
尚无回退后浏览器、权限提示、壁纸均恢复的完整真机结论。

## 优先事项与设备断开后的进度

用户将 Apple 账号、App Store、相机和定位列为首要事项，并授权在设备和 shell
断开后继续离线处理。最后检查 ADB 已无设备；没有安装断开后生成的任何候选版本。

| 项目 | 当前证据与限制 |
| --- | --- |
| Apple 账号 | 仍失败，见下面的受限错误码记录；没有确认有效的修复。 |
| App Store | 尚未验证可正常使用，不能把恢复服务登记解释为可登录、下载或运行应用。 |
| 相机 | 确认 `cameracaptured` 缺少 Metal selector 导致崩溃；源码补丁已导出，组件重建完成，真机复测待完成。 |
| 定位 | Android 精确/粗略定位均已授权，系统定位开启，guest helper 及启用标记存在；新增 provider 回退与乱序过滤，真机效果待验证。 |

离线定位改动为 `a041b97`：同时独立订阅 fused、GPS 和 network，一个 provider
失败时继续其他来源，并按原始单调时间戳丢弃迟到的定位。相同时间戳只接收精度改善。
Java 单元检查及 51 项 Python 主机测试通过；没有记录或伪造设备坐标。

定位候选包使用原匹配 GPU 组件，不包含尚未重建的相机补丁；名称为
`0.9-ace6t-test11-location` / versionCode 13。独立后台构建的命令、状态和日志写在
`build/device-test-20261217/offline/`，用于 shell 断开后保留进度。该包不能称为相机、
账号或应用商店修复版。

该定位包已完成构建，签名、对齐、CRC 和新组件检查通过；15 项 GPU 组件条目与原匹配
APK 逐项一致，证书仍为设备原安装所用的测试证书。APK SHA-256 为
`9754068700f7bf4b611fe3cec0d25a3fd6688467777bab13e87e02d6355707fa`，尚未安装。

另已启动有 90 分钟上限的独立后台任务，跟进源码 `324c983` 的
[云端 APK 构建](https://github.com/caoyanyi/iDroid/actions/runs/50034734108)。它仅在
对应 iOS 构建成功且公开 artifact 的 SHA-256 与 GitHub 元数据一致时，取重建的 Metal
包生成同签名 `0.9-ace6t-test12-camera-location` / versionCode 14 候选，不自动安装。
工作状态为 `offline/camera-job.json`，日志为 `offline/camera-build.log`；路径均相对于
上述忽略目录。无产物、失败或等待超时会记录原因，不视为完成真机修复。

12 月 18 日核对：后台任务已于 12 月 17 日 19:33（北京时间）完成。生成
`build/releases/orchid-runtime-0.9-ace6t-test12-camera-location.apk`，30,513,521 字节，
SHA-256 为 `b7b00e021520e27603ec11121b3de61a5848d93578facb7f4616dc1d9ef4c60c`。
下载的 CI artifact 与 GitHub SHA-256 一致，重新打包后的组件检查通过；native bundle
测试及真机相机验证仍未运行。账号问题的后续结果见
[12 月 18 日排查记录](apple-account-debug-20261218.md)。

## test9 图形回归及回退

用户确认浏览器白屏、权限提示内容不可见、壁纸缺失等明显恶化始于 test9。
该版本给项目自己的 Metal 包添加了测试兼容模块；模块使用 `dynamic_lookup` 链接，
却没有动态库加载声明。隔离 guest 加载探针明确返回
`missing LC_LOAD_DYLIB (must link with at least libSystem.dylib)`，因此整个 Metal
包无法加载。test9 为有缺陷版本，不应再次安装。

随后已同签名覆盖安装 test10，并恢复原匹配的主 Metal 包。修正系统库链接的模块和
完整测试包曾在独立 scratch 的 guest 进程中加载成功，但这仅证明加载成功，没有
证明相机像素转换或其他图形场景正常。最终源码方案不增加该模块或二进制加载依赖。

`62fa2eb` 为 APK 检查增加了 guest Mach-O 加载声明校验，并在本地签名前执行。
实际 test9 APK 会被拒绝；原匹配组件 APK 与 test10 通过。这项检查不验证系统库的
完整解析、签名、shader 或画面结果，不能代替 guest 加载和真机渲染测试。

## 相机崩溃的源码修复候选

后置相机复现日志反复报告：

```text
NSInvalidArgumentException:
-[RgfxRenderCommandEncoder setViewportTransformEnabled:]: unrecognized selector
```

Android Camera2 后置流正常打开，随后 guest 服务崩溃，流关闭并重新打开。观察到的
异常来自 NV12 到 BGRA 的 Core Image 像素转换链，不能据此归咎于 Camera2 HAL。

reims-vgpu 已有对应的 wire serializer、decoder 和 host command；缺少的是 Objective-C
入口。`324c983` 导出的 `bundle-forward-the-viewport-transform-selector.patch` 将 BOOL
参数转发到现有命令，更新 protocol census，并加入 selector 到 wire 的回归测试。
它保留现有 host 对关闭 viewport transform 的拒绝策略，不把所有请求静默当作启用。
复现调用的 BOOL 尚未捕获，故补齐入口也不能保证没有后续拒绝或转换错误。

源码 series 导出及重新比对通过。当前 Linux 主机没有 Xcode / iOS SDK，native bundle
测试未运行；完整图形组件重建交由上述云端构建，实时结果保存在后台任务状态中。
设备已断开，合成图像和实际相机验证均待完成。
不提交相机画面、固件、项目二进制或签名密钥。

## 升级配置

新 fwprep 会更新 launchd 的默认服务清单。为保留设备上此前明确启用的八项认证服务，
新增通用 `fwprep job -keep-services` 及设备文件 `files/fwprep-keep-services` 支持。
默认安装的服务策略不变；显式选中的原固件任务以按需启动方式保留，不恢复 eager
启动属性。服务列表及固件任务定义仅保存在设备和本地忽略目录。

八项服务为 `akd`、`appleaccountd`、`appleidsetupd`、`amsaccountsd`、`appstored`、
`itunesstored`、`adid`、`devicecheckd`。完成 `p1-2-v27` 迁移并重启应用后，再次确认
它们仍在 job cache 内且没有被禁用；原 `setup.xml` 与更新前一致。

从旧版 targetSdk 33 升到 37 后，本地网络权限被 Android 撤销。设备系统拒绝 ADB 的
`pm grant`，用户随后通过应用设置重新允许，已核对为 `granted=true / USER_SET`。
恢复权限后再次登录，错误仍出现；本地网络授权缺失不是本轮失败的唯一解释。

## 账号登录结果：未修复

用户确认同一账号在真实 iPhone 或 Apple 官网可以正常登录。在 Orchid 中，输入密码
并点“继续”后，仍提示“验证失败，发生未知错误”。本轮没有完成登录。

复现期间的受限日志记录了以下错误，未记录账号、密码、令牌或 NSError 消息正文：

| 程序 / 错误域 | 观察到的错误码 |
| --- | --- |
| `akd / AKAnisetteError` | `-8004`、`-8025`，后续还有 `-8001`、`-8007` |
| `akd / NSOSStatusErrorDomain` | `-26275`、`-26276`、`-25300` |
| `akd / NSCocoaErrorDomain` | `3840` |
| `Preferences / NSCocoaErrorDomain` | `4099` |
| `Preferences / AKAuthenticationError` | 包括 `-7018` |

Security 的 `errSecDecode` 表示提供的数据无法解码，`errSecItemNotFound` 表示未找到
条目；这类错误并不单独证明某个数据库损坏或某个具体硬件接口缺失。
参见 [Apple：errSecDecode](https://developer.apple.com/documentation/security/errsecdecode)
和 [Apple：errSecItemNotFound](https://developer.apple.com/documentation/security/errsecitemnotfound)。

进一步检查：

- 只读查询了钥匙串的 schema 和元数据汇总：6 条 metadata key，均具有当前 `IDKW`
  封装标记，空封装和全零前缀均为 0。没有查询账号、标签或条目值，没有复制数据库。
  此结果只覆盖封装头部，不能证明所有条目都可解密。
- test8 在选定进程中增加 AppleKeyStore wrap/unwrap 与 selector 43 失败返回诊断，
  仅输出 selector、已知操作名、受限类型/保护类编号和返回码。隐私回归、IOKit 测试、
  运行时测试、主机测试构建及脚本包装测试通过。
- test8 复现时已观察到 `securityd` 等选定进程的诊断输出，但没有捕获到上述
  AppleKeyStore 分支的失败返回。这不覆盖所有安全接口，也不证明返回数据都正确，
  因而不能据此断言根因是 SEP、某个 ref-key 操作或钥匙串损坏。
- Android 与本机 UTC 时差小于 1 秒；没有检查 guest 内所有取时路径。

当前线索集中在 iDroid 环境中的 Anisette / AuthKit 认证数据处理链，具体失败调用和
根因尚未确定。继续排查需要调用级证据；恢复服务、升级内核和允许本地网络均未使
登录成功。本次更新不能称为登录修复版。

## 留存状态

当前保留八项服务配置和受限诊断参数，继续使用 GPU。登录期间停止截图和自动触控。
旧 APK、升级前配置、构建日志和受限错误码记录位于忽略目录
`build/device-test-20261217/`；签名密钥、设备配置及原始日志不提交 Git。
