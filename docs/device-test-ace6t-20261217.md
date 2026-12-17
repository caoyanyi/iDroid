<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# ACE6T 更新与账号诊断：2026-12-17

设备为 PLR110 / OnePlus Ace 6T，ColorOS 17.0.1.200、Android 17 / API 37，4 KiB
主机页。已对 `dev.orchid.runtime` 同签名覆盖更新，保留原有固件、应用数据和引导状态。

## 已安装版本

最终安装 `0.9-ace6t-test8` / versionCode 10，显示为 Orchid 诊断版，源码为 `0c522b1`。
内核以当前源码重新编译；GPU、音频、guest 守护进程等组件来自上游 `f3c5dd0` 的 beta
APK，整包 SHA-256 与 GitHub release asset 的 digest 一致。固件准备器包含本轮服务
配置保留改动 `1591937`。

- 本地 APK：`build/releases/orchid-runtime-0.9-ace6t-test8.apk`。
- APK SHA-256：`1c90ddf9d5e36afdd69a3d4640f43f5ff165dd39799d35e1067deb3ce321c7ac`。
- 上游组件 APK SHA-256：`8a2849792d3169f20ec5cbf5c0138e52092af4c2336b35e3f20137df239bc8c9`。

安装、签名、对齐、CRC 和组件检查通过；GPU 显示链持续发送并释放帧，用户能够进入
iOS 的账号登录页面。未将本轮结果解释为全部应用、网络或图形场景通过。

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
