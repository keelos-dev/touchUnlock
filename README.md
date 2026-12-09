# touchUnlock

用旁边 Mac 的 Touch ID 解锁 Windows（本地账户）。

```
Mac: touchunlock unlock ──TCP 47823──▶ TouchUnlockService (SYSTEM)
     Touch ID 签名 nonce                  验签 → 取出 LSA 中的密码
                                              │ 命名管道（仅 SYSTEM）
                                              ▼
                                     TouchUnlockCredProv.dll（LogonUI 加载）
                                     → 自动提交凭据 → 解锁
```

- 协议：[docs/protocol.md](docs/protocol.md)
- Mac 端需求：[docs/mac-client-spec.md](docs/mac-client-spec.md)

## Windows 端

### 编译

需要 Visual Studio（C++ 桌面开发，自带 CMake 和 Ninja）。在 "x64 Native Tools Command Prompt" 中：

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

产物：`build\TouchUnlockService.exe`、`build\TouchUnlockCredProv.dll`（静态 CRT，无需 VC 运行库）。

> 本机同时装有 VS 18 Community 和 Insiders 时，VS 生成器会挑错 MSBuild，所以用 Ninja。

### 安装（管理员 PowerShell）

```powershell
.\windows\scripts\install.ps1
& "$env:ProgramFiles\touchUnlock\TouchUnlockService.exe" set-credential <本地用户名>
& "$env:ProgramFiles\touchUnlock\TouchUnlockService.exe" pair <Mac keygen 输出的公钥>
& "$env:ProgramFiles\touchUnlock\TouchUnlockService.exe" status
```

`set-credential` 会先用 `LogonUser` 验证密码再保存。改了 Windows 密码后要重新运行。

### 卸载

```powershell
.\windows\scripts\uninstall.ps1
```

### 调试

- 日志：`C:\ProgramData\touchUnlock\service.log`
- 控制台运行：先 `Stop-Service TouchUnlock`，再 `TouchUnlockService.exe run`。

## Mac 端

命令行工具 `touchunlock`，源码在 [mac/](mac/)。需要带 Touch ID 的 Mac（Apple Silicon 或 T2），macOS 12 以上。

### 安装

从 [Releases](https://github.com/keelos-dev/touchUnlock/releases) 下载最新的 `touchunlock-…-macos.dmg`（已签名、公证，Apple Silicon 和 Intel 通用），双击打开，然后在「终端」里运行：

```sh
sudo /Volumes/touchUnlock/touchunlock install    # 装到 /usr/local/bin/touchunlock
```

### 升级

```sh
sudo touchunlock update          # 下载最新版并替换自己
touchunlock update --check       # 只看有没有新版本和改了什么
```

不会自己检查更新，只在运行 `update` 时访问 GitHub。下载的升级包要过三道检查才会替换：SHA-256 和 GitHub 给的一致、签名完整、签名团队和当前程序相同。
加 `--pre` 连测试版（GitHub 的 pre-release）也算。

### 从源码编译

```sh
cd mac
swift build -c release
sudo install -m 755 .build/release/touchunlock /usr/local/bin/touchunlock
```

`swift test` 跑单元测试（用软件密钥和本地假服务端走一遍协议，不需要 Touch ID 和 Windows）。
自己编译的版本没有开发者签名，不能用 `update` 升级。

发布（需要 Developer ID 证书和公证配置）：提交并 push 后运行 `tools/package-macos.sh && tools/publish-macos.sh`。

### 配对

```sh
touchunlock keygen                 # 生成密钥，输出公钥；拿公钥到 Windows 上运行 pair
touchunlock set-host 192.168.1.20  # Windows 的地址，也可以是主机名、IPv6、host:port
```

### 解锁

```sh
touchunlock unlock                 # 或者 touchunlock unlock <host>[:port]
```

Windows 锁着屏时会弹 Touch ID，按一下就解锁。Windows 没锁屏时直接提示，不弹 Touch ID。
成功退出码为 0，失败非 0，原因输出到 stderr。

| 命令 | 作用 |
|---|---|
| `touchunlock keygen [--force]` | 生成密钥；已有密钥时要加 `--force` 才覆盖（之后要在 Windows 上重新 `pair`） |
| `touchunlock pubkey` | 再输出一次公钥 |
| `touchunlock set-host <host>[:port]` | 保存默认 Windows 地址，默认端口 47823 |
| `touchunlock unlock [host[:port]]` | 解锁 |
| `touchunlock update [--check] [--pre]` | 升级 |
| `touchunlock install` | 把自己装到 `/usr/local/bin/touchunlock` |
| `touchunlock version` | 输出版本 |

### 绑定快捷键

「快捷指令」App → 新建快捷指令 → 添加「运行 Shell 脚本」，内容填 `/usr/local/bin/touchunlock unlock` →
在快捷指令详情里设置键盘快捷键（例如 ⌃⌥U）。

### 密钥

- 私钥在 Secure Enclave 里生成，每次签名都要 Touch ID。`~/.touchunlock/key` 存的是只有本机 Secure Enclave 能用的加密数据，拷到别的 Mac 上没用。
- 增删指纹后密钥作废，要重新 `keygen --force` 并在 Windows 上 `pair`。
- 配置目录 `~/.touchunlock`（权限 0700）：`key`、`host`。环境变量 `TOUCHUNLOCK_DIR` 可以换目录。

### 实测情况

- ad-hoc 签名（`swift build` 出来的）和发布用的 Developer ID 签名都能创建和使用 Secure Enclave 密钥：在 Mac mini M4 上验证过。
- 没有 Touch ID 的 Mac 上 `keygen` 会直接报错，不会生成密钥。
- 待在带 Touch ID 的 Mac 上实测：Touch ID 弹窗、从「快捷指令」里运行时弹窗是否正常，以及和 Windows 端的联调。

## 注意

- **锁屏组件出问题时**：系统自带的密码登录仍然可用；必要时从另一台机器远程删除注册表项
  `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}` 即可停用。
- 只支持本地账户、只处理锁屏解锁（不处理开机登录）。
- 待实测：锁屏「幕布」（显示时钟的那一层）未拉起时自动解锁是否生效。

## 许可

[MIT](LICENSE)
