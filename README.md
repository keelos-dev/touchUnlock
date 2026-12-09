# touchUnlock

用旁边 Mac 的 Touch ID 解锁 Windows（本地账户）。

```
Mac: touchUnlock.app   ──TCP 47823──▶ TouchUnlockService (SYSTEM)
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
& "$env:ProgramFiles\touchUnlock\TouchUnlockService.exe" status
```

然后在 Mac 上打开 touchUnlock 配对（见下面）。其他命令：`unpair` 忘掉已配对的 Mac（保留密码），`pair <公钥>` 手动配对，`clear` 清掉公钥和密码。
从旧版本升级时重新运行一次 `install.ps1`：它会加上查找用的 UDP 防火墙规则。

`set-credential` 会先用 `LogonUser` 验证密码再保存。改了 Windows 密码后要重新运行。

### 卸载

```powershell
.\windows\scripts\uninstall.ps1
```

### 调试

- 日志：`C:\ProgramData\touchUnlock\service.log`
- 控制台运行：先 `Stop-Service TouchUnlock`，再 `TouchUnlockService.exe run`。

## Mac 端

touchUnlock.app，源码在 [mac/](mac/)。需要带 Touch ID 的 Mac（Apple Silicon 或 T2），macOS 13 以上。

### 安装

从 [Releases](https://github.com/keelos-dev/touchUnlock/releases) 下载最新的 `touchunlock-…-macos.dmg`（已签名、公证，Apple Silicon 和 Intel 通用），打开后把 touchUnlock 拖进「应用程序」，从那里打开。

### 使用

1. 先在 Windows 上装好并运行过 `set-credential`（见上面），保持登录、不要锁屏。
2. 打开 touchUnlock。它会列出同一网络里**还没有配对**的 Windows，点「配对」。
3. Windows 上弹出确认框，核对两边显示的 6 位配对码一样，点「确定」。配对只需要做一次。
4. 以后 Windows 锁着屏时点 **用 Touch ID 解锁**，按一下指纹。Windows 没锁屏时直接提示，不弹 Touch ID。

这台 Mac 没有 Touch ID、还没录指纹、或者 Touch ID 被锁住时，窗口顶上会说明原因；没录指纹时有按钮直接打开系统设置的 Touch ID 页。

密钥在第一次配对时自动生成。已经配对的 Windows 不会再出现在列表里；Windows 的地址变了，Mac 会自己重新找到它。
找不到时展开「手动填地址」：可以直接填地址配对，也可以用老办法，拷贝配对命令到 Windows 管理员终端运行。

关掉窗口后程序留在菜单栏（开锁图标），菜单里也能解锁。还可以：

- 在任何地方按 **⌃⌥U** 解锁（窗口里可以关掉）。
- 勾上「登录时打开」。

换一台 Mac、或者重新生成了密钥：先在 Windows 管理员终端运行 `TouchUnlockService.exe unpair`，再重新配对。

### 升级

窗口里的「检查更新…」（菜单栏图标的菜单里也有）。不会自己检查，只在点的时候访问 GitHub。
下载的升级包要过三道检查才会替换：SHA-256 和 GitHub 给的一致、签名完整、签名团队和当前程序相同。

### 命令行

同一个程序带参数运行就是命令行工具，可以用在脚本和「快捷指令」里：

```sh
/Applications/touchUnlock.app/Contents/MacOS/touchunlock unlock
```

| 命令 | 作用 |
|---|---|
| `scan` | 列出同一网络里还没有配对的 Windows |
| `pair <host>[:port]` | 把公钥发给 Windows（没有密钥就先生成），在 Windows 上点「确定」 |
| `keygen [--force]` | 生成密钥；已有密钥时要加 `--force` 才覆盖（之后 Windows 上要 `unpair` 再重新配对） |
| `pubkey` | 输出公钥 |
| `set-host <host>[:port]` | 保存默认 Windows 地址，默认端口 47823 |
| `unlock [host[:port]]` | 解锁；成功退出码为 0，失败非 0，原因输出到 stderr |
| `update [--check] [--pre]` | 升级；`--check` 只检查，`--pre` 连测试版（GitHub 的 pre-release）也算 |
| `version` | 输出版本 |

### 密钥

- 私钥在 Secure Enclave 里生成，每次签名都要 Touch ID。`~/.touchunlock/key` 存的是只有本机 Secure Enclave 能用的加密数据，拷到别的 Mac 上没用。
- 增删指纹后密钥作废，要重新生成并在 Windows 上重新配对。
- 配置目录 `~/.touchunlock`（权限 0700）：`key`、`host`、`name`。环境变量 `TOUCHUNLOCK_DIR` 可以换目录。

### 从源码编译

```sh
cd mac
swift build -c release      # .build/release/touchunlock，不带参数运行就是窗口
swift test                  # 用软件密钥和本地假服务端走一遍协议，不需要 Touch ID 和 Windows
```

自己编译的版本没有开发者签名，不能自己升级。
发布（需要 Developer ID 证书和公证配置）：提交并 push 后运行 `tools/package-macos.sh && tools/publish-macos.sh`。图标由 `swift tools/mkicon.swift` 画出来。

### 实测情况

- 在没有 Touch ID 的 Mac mini M4 上测过：界面、查找和配对、全局快捷键、协议（都对着本地假服务端）、升级。Secure Enclave 密钥在 ad-hoc 签名和 Developer ID 签名下都能创建和使用。
- 待在带 Touch ID 的 Mac 上实测：Touch ID 弹窗，以及和 Windows 端的联调。
- Windows 端的查找和网络配对（确认框）是在 Mac 上写的，还没有在 Windows 上编译和运行过。

## 注意

- **锁屏组件出问题时**：系统自带的密码登录仍然可用；必要时从另一台机器远程删除注册表项
  `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}` 即可停用。
- 只支持本地账户、只处理锁屏解锁（不处理开机登录）。
- 待实测：锁屏「幕布」（显示时钟的那一层）未拉起时自动解锁是否生效。

## 许可

[MIT](LICENSE)
