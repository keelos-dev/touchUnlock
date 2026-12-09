# touchUnlock 网络协议 v1

Mac 客户端 ⇄ `TouchUnlockService`（Windows），TCP，默认端口 **47823**。
文本行协议，ASCII，每行以 `\n` 结尾（服务端容忍 `\r\n`），单行最长 512 字节。
一次连接只处理一次解锁（或一次配对）。

## 流程

```
Mac                                         Windows
 │ ── TCP connect ─────────────────────────▶ │
 │ ◀──────────── "TU1 NONCE <b64>"           │  已锁屏 + 已配对
 │ ◀──────────── "ERR <code>"  (然后断开)    │  否则
 │  (Touch ID 签名，服务端最多等 30 秒)        │
 │ ── "UNLOCK <b64sig>" ───────────────────▶ │
 │ ◀──────────── "OK" | "ERR <code>"         │
```

## 等待签名期间 Windows 放弃（2026-12-09）

Mac 在等 Touch ID 的时候连接一直开着。这期间服务端只要**先说话或者断开**，Mac 就认为这次解锁被放弃了：关掉 Touch ID 对话框，不再发 `UNLOCK`。

- Mac 这一半已实现（0.4 起）：收到 `ERR <code>` 按错误码处理，直接断开则提示「Windows 那边结束了这次解锁」。由唤醒广播触发的解锁遇到 `not-locked`、`bad-request` 时不提示。
- Windows 这一半已实现（0.4 起，`WaitForSignature` in `windows/service/net_server.cpp`）：发出 nonce 后等 `UNLOCK` 行的这段时间里，如果控制台会话不再锁着（用户用密码登录了），**立即回 `ERR not-locked` 并断开**，不要等满 30 秒。做法例如把等待改成每 300 ms 超时一次的接收，间隙里查 `pairing::ConsoleLocked()`。
- 现有服务端 30 秒超时后回 `ERR bad-request` 再断开，Mac 现在也会在那一刻关掉对话框。

## 字段

| 项 | 规格 |
|---|---|
| nonce | 32 字节随机数，标准 base64（含 `=` 填充） |
| 被签名消息 | ASCII `touchUnlock-v1:` 紧接 nonce 原始 32 字节（不是 base64 文本） |
| 签名算法 | ECDSA P-256，SHA-256（CryptoKit `signature(for:)` 默认即是） |
| 签名编码 | **raw r‖s，64 字节**（CryptoKit `rawRepresentation`），标准 base64 |
| 公钥格式 | X9.63 未压缩点 `04‖X‖Y`，65 字节（CryptoKit `x963Representation`），标准 base64 |

## 查找和配对（v1 的补充，2026-12-09）

Mac 自己找到 Windows、把公钥发过去，用户在 Windows 上点「确定」。旧客户端不受影响。

### 查找：UDP 广播，同一个端口 47823

Mac 向每个网卡的 IPv4 广播地址发一个数据报，Windows 服务向来源地址单播应答。每个数据报一行 ASCII。

| Mac 发 | Windows 应答 | 什么时候应答 |
|---|---|---|
| `TU1 DISCOVER` | `TU1 UNPAIRED <b64 电脑名>` | **没有配对**，并且控制台有人登录、没锁屏。已配对的电脑不应答 |
| `TU1 FIND <key id>` | `TU1 PAIRED <b64 电脑名>` | 已配对，并且 key id 和配对的公钥一致（地址变了以后 Mac 靠它重新找到这台电脑） |

- 电脑名是 UTF-8 再标准 base64。
- key id = SHA-256(公钥 65 字节) 的前 8 字节，标准 base64。
- Windows 的地址就是应答数据报的来源地址。

### 配对：TCP，接在 `ERR not-paired` 后面

```
Mac                                         Windows（未配对）
 │ ── TCP connect ─────────────────────────▶ │
 │ ◀──────────── "ERR not-paired"            │  不断开，等 5 秒
 │ ── "PAIR <b64 公钥> <b64 Mac 名>" ───────▶ │
 │                                           │  弹出确认框（最多 60 秒）
 │ ◀──────────── "OK" | "ERR <code>"         │
```

- Mac 名是 UTF-8 再标准 base64；Windows 去掉控制字符、最多显示 64 个字符，后面加上来源 IP。
- 确认框显示 Mac 名和**配对码**，Mac 上显示同一个码：SHA-256(公钥) 前 4 字节按大端读成整数，对 1 000 000 取余，写成 `123 456`。
- 确认框只在控制台有人登录、没锁屏时弹出（锁屏时弹出的话，站在电脑前的任何人都能点「确定」）。默认按钮是「取消」。
- 点「确定」后保存公钥，回 `OK`。从此这台电脑不再应答 `TU1 DISCOVER`。
- 换一台 Mac 或换密钥：在 Windows 管理员终端运行 `TouchUnlockService.exe unpair`。

测试向量：公钥 = `04` 接 `01`…`40`（64 字节）时，配对码是 `751 787`，key id 是 `DtOmq5V/9vU=`。

## 唤醒：锁屏界面有人按键时，Mac 自动弹出 Touch ID（2026-12-09）

目的：用户在锁着屏的 Windows 上按一下键盘，旁边的 Mac 就弹出 Touch ID，不用先在 Mac 上点按钮或按快捷键。
两边都已实现（0.4 起）。Windows 的做法：锁屏组件每 200 ms 查 `GetLastInputInfo`，按下面的规则判断后，
把只有 SYSTEM 能访问的命名事件 `Global\touchUnlockWake` 置位；服务等这个事件、检查条件、发广播
（`windows/credprov/input_watch.cpp`、`windows/service/wake.cpp`）。组件→服务只需要「有输入」这一个信号，所以用事件而不改管道。
实测发现锁屏界面上可能一直有零碎的输入（间隔不到 1 秒），「先空 3 秒」永远满足不了，所以 Windows 的规则是：
每次锁屏后，过了头 1 秒（躲开 Win+L 松键）的**第一次**输入一定触发；之后的输入要先空 3 秒才再触发。

### 数据报

Windows → 局域网广播，UDP 端口 **47824**（Mac 上的 touchUnlock 监听这个端口；和 47823 分开，是因为两个角色可以在同一台机器上调试）：

```
TU1 WAKE <key id>\n
```

key id 是已配对公钥的 key id（见上面「查找」）。向每个网卡的 IPv4 广播地址各发一份；丢包不重要，可以隔 300 ms 再发一次。

### Windows 什么时候发

同时满足：已配对、已保存密码、控制台会话锁着屏（`pairing::ConsoleLocked()`）、锁屏组件已连接，并且**锁屏界面上刚有键盘输入**。

「刚有键盘输入」的检测需要在真机上定，建议：

- 在锁屏组件（LogonUI 进程里）轮询 `GetLastInputInfo`（每 200 ms 左右），发现输入时间戳变了、且距上一次输入已经空了 3 秒以上，就通过管道告诉服务（管道目前是服务→组件单向，需要加一条组件→服务的消息），服务负责发广播。
- 不要装键盘钩子：LogonUI 里的钩子能看到用户输入的密码。`GetLastInputInfo` 只有时间戳。它分不出键盘和鼠标，鼠标动一下也会触发，可以接受。
- 按 Win+L 锁屏的那一下按键不能触发：组件刚连上的头 2 秒不发，或者以锁屏时刻为准。
- 限速：两次广播至少隔 5 秒。

### Mac 收到后做什么

1. key id 和自己的公钥一致、已配对、Mac 自己没锁屏、当前没有正在进行的解锁，才继续；否则忽略。3 秒内的重复请求也忽略。
2. 走正常的解锁流程，连的是**自己保存的地址**（连不上时用 `TU1 FIND` 重新找），不是数据报的来源地址。
3. Windows 回 `ERR not-locked` 或连不上时静默结束，不弹 Touch ID、不报错。

### 安全

数据报没有签名，同一网络里任何机器都能伪造。后果有限：Mac 只会去连自己保存的 Windows，而那台 Windows 没锁屏时不发 nonce，Mac 就不弹 Touch ID；锁着屏时伪造的效果等同于有人按了一下它的键盘。解锁本身仍然要 Touch ID 签名。Mac 上有开关可以关掉自动弹出。

## 错误码

| code | 含义 | 客户端提示建议 |
|---|---|---|
| `not-locked` | Windows 未锁屏（锁屏组件未连接） | Windows 当前没有锁屏 |
| `not-paired` | Windows 端未配对公钥（之后可以发 `PAIR`） | 先配对 |
| `bad-request` | 未收到合法 `UNLOCK` / `PAIR` 行或超时 | 协议错误 / 超时 |
| `bad-signature` | 验签失败（服务端会延迟 2 秒再回复） | 密钥不匹配，需重新配对 |
| `no-credential` | Windows 端未保存密码 | 先在 Windows 运行 `set-credential` |
| `pair-rejected` | 用户在确认框点了「取消」 | 在 Windows 上被拒绝了 |
| `pair-timeout` | 60 秒内没人回答确认框 | 没人点确定 |
| `pair-unavailable` | 控制台没人登录或锁着屏，不能弹确认框 | 先登录并解锁 Windows |
| `pair-failed` | 点了确定但公钥没存上（或期间已被别的密钥配对） | 看 Windows 日志 |

## 安全说明

- 每个连接用新 nonce，签名不可重放。
- 密码只保存在 Windows（LSA private data），永不经过网络。
- 传输不加密：被窃听最多看到 nonce 与一次性签名，无法复用。
- 防火墙规则只放行本地子网（TCP 和 UDP 各一条）。
- 网络配对要有人在已解锁的 Windows 桌面上点「确定」并核对配对码；同一网络里的其他机器可以让确认框弹出来，但不能替用户点。
- 已配对的电脑对 `TU1 DISCOVER` 不应答；对 `TU1 FIND` 只在 key id 一致时应答，key id 由公钥算出，不是秘密，泄露的只是「这台电脑装了 touchUnlock」。
