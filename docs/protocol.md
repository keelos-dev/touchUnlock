# touchUnlock 网络协议 v1

Mac 客户端 ⇄ `TouchUnlockService`（Windows），TCP，默认端口 **47823**。
文本行协议，ASCII，每行以 `\n` 结尾（服务端容忍 `\r\n`），单行最长 512 字节。
一次连接只处理一次解锁。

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

## 字段

| 项 | 规格 |
|---|---|
| nonce | 32 字节随机数，标准 base64（含 `=` 填充） |
| 被签名消息 | ASCII `touchUnlock-v1:` 紧接 nonce 原始 32 字节（不是 base64 文本） |
| 签名算法 | ECDSA P-256，SHA-256（CryptoKit `signature(for:)` 默认即是） |
| 签名编码 | **raw r‖s，64 字节**（CryptoKit `rawRepresentation`），标准 base64 |
| 公钥格式 | X9.63 未压缩点 `04‖X‖Y`，65 字节（CryptoKit `x963Representation`），标准 base64 |

## 错误码

| code | 含义 | 客户端提示建议 |
|---|---|---|
| `not-locked` | Windows 未锁屏（锁屏组件未连接） | Windows 当前没有锁屏 |
| `not-paired` | Windows 端未配对公钥 | 先在 Windows 运行 `pair` |
| `bad-request` | 未收到合法 `UNLOCK` 行或超时 | 协议错误 / 超时 |
| `bad-signature` | 验签失败（服务端会延迟 2 秒再回复） | 密钥不匹配，需重新配对 |
| `no-credential` | Windows 端未保存密码 | 先在 Windows 运行 `set-credential` |

## 安全说明

- 每个连接用新 nonce，签名不可重放。
- 密码只保存在 Windows（LSA private data），永不经过网络。
- 传输不加密：被窃听最多看到 nonce 与一次性签名，无法复用。
- 防火墙规则只放行本地子网。
