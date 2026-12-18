<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Apple 账号登录排查：2026-12-18

## 当前结果

Apple 账号登录仍未修复，App Store 登录也没有成功的新结果。ADB 当前没有检测到设备，
所以本轮没有安装新包或完成新的登录复现。手机最后确认安装的是 test10。

昨晚的后台任务已完成，生成了同签名 test12 相机与定位候选包，但没有自动安装；
该包没有新的登录修复。产物与 SHA-256 已重新核对，组件检查通过。其记录见
[12 月 17 日设备测试](device-test-ace6t-20261217.md)。

## 已有证据与新线索

本机上次复现仍有 `AKAnisetteError -8004/-8007/-8025`、
`NSOSStatusErrorDomain -26275/-26276/-25300` 和 `AKAuthenticationError -7018`。
恢复账号服务、升级内核、重新允许 Android 本地网络均没有使登录成功。
test8 没有捕获到已跟踪的 AppleKeyStore wrap/unwrap/ref-key 分支的失败返回。

上游维护者在 [#1454](https://github.com/tiann/iDroid/issues/1454) 明确说明，v0.9
恢复按需账号服务后，登录仍需要 iDroid 缺少的设备身份能力，继续由
[#2377](https://github.com/tiann/iDroid/issues/2377) 跟踪。后者的其他设备测试还观察到
provisioning 200 后出现 -43004/-8004，以及 503 后出现 3840/-8007；报告者也明确说明
相邻记录未必属于同一请求。这些结果支持继续调查 Anisette / 设备身份处理链，不能
直接证明 ACE6T 的具体失败接口。

本地代码检查发现诊断覆盖缺口：`iokit::accepting` 中的 AppleKeyStore 和
AppleSEPManager 可以在未命中特定方法实现时，走通用的成功、全零输出分支。
只收集失败返回会漏掉这种情况，因而先前“没有失败记录”不能解释为接口都已实现。
另外，selector 43 的 inline 输出不足分支此前没有发出对应的受限错误记录。

## 本轮诊断改动

- 为上述通用安全接口占位分支增加 `guest-security-placeholder` 记录。仅在已有的
  `--guest-errors` 选定进程中启用，输出固定服务名、受限 selector、占位类型和时间。
  每个进程的每个服务/selector 只报告一次；0–63 之外的 selector 合并为 `-1`。
- NSError、AppleKeyStore 错误和占位记录增加 `mono-ms`，使用同一主机单调时钟。
  它用于排列跨进程事件，不能仅凭时间相近认定请求之间的因果关系。
- 补齐 selector 43 inline 输出不足的错误记录。诊断不接收或打印额外的请求/响应
  数据，也没有新增安全接口实现。

日志继续不包含账号、密码、令牌、认证头、密钥或设备身份值。全部测试输入为合成数据。

验证结果：受限日志、隐私、分片写入及不可访问内存测试通过；运行时 socket/display
回归、IOKit 集成测试、AKS 测试和 5 项 host wrapper 测试通过。主机测试全量构建和
47 个 Android 内核源文件编译通过。IOKit 集成测试实际调用了占位方法、已实现方法
及短 inline 输出错误分支，检查诊断标记及合成凭据未进入输出。

## 下一次真机检查

先冷启动并记录不输入账号时的错误码及占位接口，再与一次登录复现比较。需要确认
Anisette 错误前具体发生了哪些占位调用、方法拒绝或服务缺失。`imagent` / HSA 服务
也是上游报告的独立线索；启用它后的其他设备仍然登录失败，不能把恢复此服务视为
完整修复。保留当前设备数据、八项显式服务配置和受限日志参数。

本轮诊断构建用于取得上述证据，不能标记为登录修复版。

## 已准备的诊断包

- 文件：`build/releases/orchid-runtime-0.9-ace6t-test13-login-diagnostics.apk`。
- versionCode：15；源码：`a9467ef`，构建时工作区干净。
- SHA-256：`cb4c5c33e5a6e9e9fc360a2876c08e0bbef47eb4fa8e80e442ed91a83a5e4692`。
- APK 内的新内核散列与本轮编译输出一致，包含新增诊断标记。15 项 GPU 条目与
  原匹配组件逐项相同。签名与手机当前安装的测试证书一致；签名、对齐、CRC、组件及
  guest 加载声明检查通过。
- 设备未连接，尚未覆盖安装；本轮没有执行新的账号登录请求。
