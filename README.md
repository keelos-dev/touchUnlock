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

## 注意

- **锁屏组件出问题时**：系统自带的密码登录仍然可用；必要时从另一台机器远程删除注册表项
  `HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Authentication\Credential Providers\{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}` 即可停用。
- 只支持本地账户、只处理锁屏解锁（不处理开机登录）。
- 待实测：锁屏「幕布」（显示时钟的那一层）未拉起时自动解锁是否生效。
