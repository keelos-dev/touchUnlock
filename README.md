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

一个文件 `TouchUnlock.exe`：配置窗口，同时负责安装、升级和卸载（服务和锁屏组件都在它里面）。Windows 10/11 x64。

### 安装

从 [Releases](https://github.com/keelos-dev/touchUnlock/releases) 下载最新的 `touchunlock-…-windows-x64.exe`，运行它（会要管理员权限），点「安装」。
没有代码签名，第一次运行时 SmartScreen 可能会警告：点「详细信息」→「仍要运行」。

装好后在开始菜单里有 touchUnlock，「应用和功能」里也能卸载。文件在 `C:\Program Files\touchUnlock`。

### 使用

打开 touchUnlock（每次都会要管理员权限：读取保存的密码需要）：

1. **Windows 密码**：填本地账户的用户名和密码，点「验证并保存」。改了 Windows 密码以后要重新保存。
2. **配对**：保持 Windows 登录、不锁屏，在 Mac 上打开 touchUnlock 点「配对」，Windows 上弹出确认框，核对配对码后点「确定」。窗口里的「已配对的 Mac」会自己刷新。
3. **删除配对**：换一台 Mac、或 Mac 上重新生成了密钥时用。保存的密码保留。

### 升级

窗口里的「检查更新」（勾「包括测试版」也看 pre-release），有新版本时点「升级」。
下载的文件要和 GitHub 给出的 SHA-256 一致才会运行；新版本装好后窗口会自己重新打开。
（没有代码签名，所以这只能防下载损坏，防不了 GitHub 账号被盗后发布的假版本。）

### 命令行

服务程序也能在管理员终端里直接用（`C:\Program Files\touchUnlock\TouchUnlockService.exe`）：
`set-credential <用户名>`、`status`、`unpair`、`pair <公钥>`（手动配对）、`clear`（清掉公钥和密码）、`run`（控制台调试运行，先停服务）。

### 编译

需要 Visual Studio（C++ 桌面开发，自带 CMake 和 Ninja）。在 "x64 Native Tools Command Prompt" 中：

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

产物在 `build\bin\`：`TouchUnlock.exe`（内嵌另外两个）、`TouchUnlockService.exe`、`TouchUnlockCredProv.dll`。静态 CRT，不需要 VC 运行库。
只支持 Ninja 这类单配置生成器（TouchUnlock.exe 按固定路径嵌入另外两个文件）。本机同时装有 VS 18 Community 和 Insiders 时，VS 生成器也会挑错 MSBuild。

自己编译的版本号由 git 生成（`windows/common/version.cmake`）：`0.4-<提交>-<提交时间>`，有未提交的改动时是 `0.4-<提交>.dirty-<编译时间>`，所以每次编译都能区分，窗口里会提示「安装本版本」。「检查更新」先比主次版本号，再比时间：0.4 的开发版只会升级到更新的 0.4 及以上的正式版，不会「升级」到 0.3。

### 发布

提交并 push 后：

```powershell
tools\package-windows.ps1     # out\touchunlock-<ver>-<commit>-<time>-windows-x64.exe
tools\publish-windows.ps1     # 单独一个 GitHub release；-Pre 发测试版
```

版本号的主次部分取自 Mac 的 `Version.swift`，两边共用。

### 调试

- 日志：`C:\ProgramData\touchUnlock\service.log`（窗口里「打开日志」）。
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
- **自动弹出 Touch ID**：在锁着屏的 Windows 上按一下键盘，Mac 就自己弹出 Touch ID（Mac 要开着、没锁屏、touchUnlock 在运行；窗口里可以关掉）。Windows 端要 0.4 以上，见 [docs/protocol.md](docs/protocol.md) 的「唤醒」一节。
- 勾上「登录时打开」。

换一台 Mac、或者重新生成了密钥：先在 Windows 管理员终端运行 `TouchUnlockService.exe unpair`，再重新配对。

界面有中文、日文、英文，跟随 Mac 的首选语言；其他语言显示英文。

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
界面文字在源码里用中文写在 `tr("…")` 里，英文和日文在 `mac/Sources/TouchUnlockCore/Translations.swift`；`tools/l10n.py check` 检查有没有漏翻（打包时会跑），`TOUCHUNLOCK_LANG=en|zh|ja` 可以临时换语言。
发布（需要 Developer ID 证书和公证配置）：提交并 push 后运行 `tools/package-macos.sh && tools/publish-macos.sh`。图标由 `swift tools/mkicon.swift` 画出来。

### 实测情况

- 2026-12-09，MacBook Air + Windows（DESKTOP 机，Windows 版 0.3）：查找、网络配对、Touch ID 弹窗、解锁都通过。
- 只在没有 Touch ID 的 Mac mini 上对着假服务端测过、真机待确认：按键唤醒后自动弹出 Touch ID、Windows 放弃后关掉 Touch ID 对话框（这两项的 Windows 一半还没实现）、地址变化后自动重新找到。

## 注意

- **锁屏组件出问题时**：系统自带的密码登录仍然可用；必要时从另一台机器远程删除注册表项
  `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}` 即可停用。
- 只支持本地账户、只处理锁屏解锁（不处理开机登录）。
- 待实测：锁屏「幕布」（显示时钟的那一层）未拉起时自动解锁是否生效。

## 许可

[MIT](LICENSE)
