# Mac 客户端需求（touchunlock）

> 2026-12-09：已实现，并且超出了本文的范围：做成了带窗口和菜单栏图标的 touchUnlock.app（macOS 13 起），
> 全局快捷键 ⌃⌥U 取代了第 5 节的「快捷指令」绑定；本文的命令行仍然可用，是同一个程序带参数运行。以 README 为准。

目标：在 MacBook Air 上按一下 Touch ID，旁边已锁屏的 Windows PC 自动解锁。
Windows 端（服务 + 锁屏组件）已在本仓库 `windows/` 实现；本文是 Mac 端要做的东西。
通信协议见 [protocol.md](protocol.md)，**以 protocol.md 为准**。

## 1. 形态

- Swift 命令行工具 `touchunlock`，放在 `mac/`，Swift Package（`swift build -c release` 可编译）。
- 最低 macOS 12，Apple Silicon 与 Intel(T2) 都应可用。
- 只依赖系统框架：CryptoKit、LocalAuthentication、Foundation（网络可用 Network.framework 或 BSD socket）。
- 菜单栏 App 不在本期范围；快捷键通过「快捷指令」App 绑定（见第 5 节）。

## 2. 密钥

- 用 `SecureEnclave.P256.Signing.PrivateKey` 生成，访问控制：
  `kSecAttrAccessibleWhenUnlockedThisDeviceOnly` + `[.privateKeyUsage, .biometryCurrentSet]`
  → 每次签名都必须 Touch ID；指纹增删后密钥作废（需重新 keygen + pair）。
- 私钥不进钥匙串（避免对 entitlement / 签名的要求）：把 `dataRepresentation`（只有本机 Secure Enclave 能用的加密 blob）
  存到 `~/.touchunlock/key`，目录权限 0700、文件 0600。
- 签名时用 `PrivateKey(dataRepresentation:authenticationContext:)` 载入，`LAContext.localizedReason`
  设为例如 `解锁 Windows (<host>)`，让系统 Touch ID 弹窗显示原因。
- **需在真机验证**：未签名 / ad-hoc 签名的 CLI 能否创建并使用 Secure Enclave 密钥并弹出 Touch ID。若不行，需对二进制做开发者签名，记录结论。
  - 结论（2026-12-09，Mac mini M4）：ad-hoc 签名的 CLI 可以创建、重新载入并使用 Secure Enclave 密钥；这台机器没有 Touch ID，带 `.biometryCurrentSet` 的密钥和 Touch ID 弹窗还没测。

## 3. 命令

| 命令 | 行为 |
|---|---|
| `touchunlock keygen [--force]` | 生成密钥并保存；已存在时不加 `--force` 拒绝覆盖。输出公钥 base64（X9.63, 65 字节）和下一步提示：在 Windows 管理员终端运行 `TouchUnlockService.exe pair <公钥>` |
| `touchunlock pubkey` | 重新输出已保存密钥的公钥 base64 |
| `touchunlock set-host <host>[:port]` | 保存默认 Windows 地址到 `~/.touchunlock/host`（默认端口 47823） |
| `touchunlock unlock [host[:port]]` | 执行解锁（第 4 节）；省略参数时用 `set-host` 保存的地址 |

- 成功退出码 0，失败非 0；错误信息输出到 stderr，用中文、可直接看懂（参照 protocol.md 错误码表的提示）。
- 支持 IPv4 / IPv6 / 主机名（含 `.local` Bonjour 名）。

## 4. unlock 流程

1. TCP 连接 `host:port`，连接超时 5 秒。
2. 读一行（超时 10 秒）：
   - `ERR <code>` → 按错误码给出提示，退出（**不弹 Touch ID**，例如 Windows 没锁屏时）。
   - `TU1 NONCE <b64>` → base64 解码必须恰好 32 字节，否则报协议错误。
3. 载入私钥并签名：消息 = `Data("touchUnlock-v1:".utf8) + nonce原始字节`，取 `signature.rawRepresentation`（64 字节）。
   - 用户取消 Touch ID → 直接断开连接并提示「已取消」，退出码非 0。
   - 服务端最多等 30 秒，Touch ID 应在此时间内完成。
4. 发送 `UNLOCK <base64签名>\n`。
5. 读一行（超时 10 秒）：`OK` → 输出「已解锁」；`ERR <code>` → 提示并以非 0 退出。

## 5. 快捷键绑定（文档即可，不用写代码）

README 里写明：「快捷指令」App → 新建快捷指令 → 添加「运行 Shell 脚本」：
`/usr/local/bin/touchunlock unlock` → 在快捷指令详情里设置键盘快捷键（例如 ⌃⌥U）。
确认从快捷指令里运行时 Touch ID 弹窗能正常出现。

## 6. 验收

用 Windows 端联调（Windows 端调试可用管理员终端运行 `TouchUnlockService.exe run`，日志在 `C:\ProgramData\touchUnlock\service.log`）：

1. `keygen` → Windows `pair` → `status` 显示已配对。
2. Windows 未锁屏时 `unlock` → 不弹 Touch ID，提示 `not-locked`。
3. Windows 锁屏 → `unlock` → Touch ID → Windows 解锁，Mac 输出「已解锁」。
4. Touch ID 点取消 → Mac 提示已取消，Windows 保持锁屏。
5. `keygen --force` 换新密钥但不重新 pair → `unlock` 得到 `bad-signature`。
6. 主机写错 / Windows 服务停止 → 5 秒内给出连接失败提示。

## 7. 不做

- 不保存、不传输 Windows 密码。
- 不做自动发现、多台 Windows、菜单栏 UI（以后再说）。
