// TouchUnlock.exe: configuration, install, upgrade and uninstall of touchUnlock.
//
//   TouchUnlock.exe                              the window
//   TouchUnlock.exe --install [--wait-pid N]     install from this exe (used by the upgrade)
//   TouchUnlock.exe --updated [--wait-pid N]     the window, after an upgrade
//   TouchUnlock.exe --uninstall                  "Apps & features" uninstall
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "dialog.h"
#include "installer.h"
#include "updater.h"
#include "version.h"

namespace {

constexpr wchar_t kTitle[] = L"touchUnlock";
constexpr DWORD kParentExitWaitMs = 15000;

struct Options {
    bool install = false;
    bool updated = false;
    bool uninstall = false;
    DWORD waitPid = 0;
};

Options ParseOptions() {
    Options options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) {
        return options;
    }
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--install") {
            options.install = true;
        } else if (arg == L"--updated") {
            options.updated = true;
        } else if (arg == L"--uninstall") {
            options.uninstall = true;
        } else if (arg == L"--wait-pid" && i + 1 < argc) {
            options.waitPid = wcstoul(argv[++i], nullptr, 10);
        }
    }
    LocalFree(argv);
    return options;
}

// The previous program must be gone before its files are replaced or deleted.
void WaitForProcess(DWORD pid) {
    if (pid == 0) {
        return;
    }
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (process != nullptr) {
        WaitForSingleObject(process, kParentExitWaitMs);
        CloseHandle(process);
    }
}

bool Launch(const std::wstring& exe, const std::wstring& args) {
    std::wstring commandLine = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                        &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Second half of an upgrade: this is the new version, run from the update folder.
int InstallAndHandOver(const Options& options) {
    WaitForProcess(options.waitPid);
    std::wstring error;
    if (!tu::installer::Install(&error)) {
        MessageBoxW(nullptr, (L"安装失败：" + error).c_str(), kTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    const std::wstring installed = tu::installer::InstalledAppPath();
    if (!Launch(installed, L"--updated --wait-pid " + std::to_wstring(GetCurrentProcessId()))) {
        MessageBoxW(nullptr, (std::wstring(L"已安装 ") + tu::kVersion).c_str(), kTitle,
                    MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

int Uninstall() {
    if (MessageBoxW(nullptr, L"卸载会删除服务、锁屏组件、配对和保存的密码。\n\n卸载 touchUnlock 吗？", kTitle,
                    MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) {
        return 1;
    }
    std::wstring error;
    if (!tu::installer::Uninstall(&error)) {
        MessageBoxW(nullptr, (L"卸载失败：" + error).c_str(), kTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    MessageBoxW(nullptr, L"已卸载。", kTitle, MB_OK | MB_ICONINFORMATION);
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);  // Start menu shortcut (IShellLink)

    const Options options = ParseOptions();
    int rc = 0;
    if (options.install) {
        rc = InstallAndHandOver(options);
    } else if (options.uninstall) {
        rc = Uninstall();
    } else {
        std::wstring notice;
        if (options.updated) {
            WaitForProcess(options.waitPid);
            tu::updater::CleanUp();
            notice = std::wstring(L"已升级到 ") + tu::kVersion;
        }
        tu::ui::RunMainDialog(instance, notice);
    }
    CoUninitialize();
    return rc;
}
