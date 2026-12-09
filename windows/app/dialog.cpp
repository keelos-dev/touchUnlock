#include "dialog.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winrt/base.h>

#include <functional>
#include <memory>
#include <optional>
#include <thread>

#include "config.h"
#include "installer.h"
#include "pairing.h"
#include "resource.h"
#include "updater.h"
#include "version.h"

namespace tu::ui {
namespace {

constexpr UINT kTaskDoneMessage = WM_APP + 1;
constexpr UINT kCredentialCheckedMessage = WM_APP + 2;  // wParam: Win32 error, lParam: CredentialState
constexpr UINT_PTR kRefreshTimer = 1;
constexpr UINT kRefreshIntervalMs = 2000;
constexpr int kMaxPasswordChars = 256;
constexpr wchar_t kTitle[] = L"touchUnlock";

enum class Task { Install, Uninstall, Check, Download };

enum class CredentialState : LPARAM { None, Checking, Valid, Invalid };

struct TaskResult {
    Task task;
    bool ok = false;
    std::wstring error;
    std::optional<updater::Release> release;  // Check: the newer release, if any
    std::wstring exePath;                     // Download: the checked file
};

struct DialogState {
    bool busy = false;
    std::optional<updater::Release> available;
    std::wstring notice;
};

DialogState* StateOf(HWND dialog) {
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
}

void SetText(HWND dialog, int id, const std::wstring& text) { SetDlgItemTextW(dialog, id, text.c_str()); }

void Enable(HWND dialog, int id, bool enabled) { EnableWindow(GetDlgItem(dialog, id), enabled ? TRUE : FALSE); }

void ShowError(HWND dialog, const std::wstring& message) {
    MessageBoxW(dialog, message.c_str(), kTitle, MB_OK | MB_ICONERROR);
}

std::wstring ComputerName() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = ARRAYSIZE(name);
    return GetComputerNameW(name, &size) ? std::wstring(name, size) : L".";
}

std::wstring CurrentUserName() {
    wchar_t name[257];
    DWORD size = ARRAYSIZE(name);
    return GetUserNameW(name, &size) ? std::wstring(name) : L"";
}

std::wstring LogPath() {
    PWSTR programData = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &programData))) {
        return L"";
    }
    std::wstring path = std::wstring(programData) + L"\\touchUnlock\\service.log";
    CoTaskMemFree(programData);
    return path;
}

// ---- status ----------------------------------------------------------------

std::wstring ServiceText(installer::ServiceState state) {
    switch (state) {
        case installer::ServiceState::Running:
            return L"运行中";
        case installer::ServiceState::Stopped:
            return L"已停止（点「重新安装」会再启动）";
        case installer::ServiceState::Changing:
            return L"正在启动或停止…";
        default:
            return L"未安装";
    }
}

std::wstring MacText(bool* paired) {
    const auto key = config::LoadPublicKey();
    *paired = key.has_value();
    if (!key) {
        return L"未配对：在 Mac 上打开 touchUnlock，点「配对」";
    }
    const std::wstring name = config::LoadMacName().value_or(L"（手动配对）");
    return name + L"\n配对码 " + pairing::Code(*key);
}

void Refresh(HWND dialog) {
    const DialogState* state = StateOf(dialog);
    const installer::ServiceState service = installer::QueryService();
    const std::wstring installed = installer::InstalledVersion();
    const bool isInstalled = !installed.empty() || service != installer::ServiceState::NotInstalled;

    SetText(dialog, IDC_SERVICE, ServiceText(service));
    bool paired = false;
    SetText(dialog, IDC_MAC, MacText(&paired));
    const auto user = config::LoadUser();
    SetText(dialog, IDC_ACCOUNT, user ? ComputerName() + L"\\" + *user : L"未设置：在下面填写并保存");

    std::wstring version = std::wstring(L"本程序 ") + kVersion;
    version += installed.empty() ? L"\n尚未安装" : L"\n已安装 " + installed;
    SetText(dialog, IDC_VERSION, version);
    SetText(dialog, IDC_INSTALL, !isInstalled ? L"安装" : installed == kVersion ? L"重新安装" : L"安装本版本");

    const bool idle = !state->busy;
    Enable(dialog, IDC_UNPAIR, idle && paired);
    Enable(dialog, IDC_SAVE, idle);
    Enable(dialog, IDC_INSTALL, idle);
    Enable(dialog, IDC_UNINSTALL, idle && isInstalled);
    Enable(dialog, IDC_CHECK, idle);
    Enable(dialog, IDC_UPGRADE, idle && state->available.has_value());
}

// ---- stored password -----------------------------------------------------------

void ShowCredentialState(HWND dialog, CredentialState state, DWORD error = ERROR_SUCCESS) {
    std::wstring text;
    switch (state) {
        case CredentialState::None:
            text = L"尚未保存：填写本地账户的密码后点「验证并保存」。";
            break;
        case CredentialState::Checking:
            text = L"正在验证保存的密码…";
            break;
        case CredentialState::Valid:
            text = L"✔ 已保存，密码有效。";
            break;
        case CredentialState::Invalid:
            text = L"✘ 保存的密码已失效（错误 " + std::to_wstring(error) +
                   L"），Windows 密码改过的话请重新输入并保存。";
            break;
    }
    SetText(dialog, IDC_CRED_STATUS, text);
    const bool saved = state == CredentialState::Valid || state == CredentialState::Checking;
    SendDlgItemMessageW(dialog, IDC_PASSWORD, EM_SETCUEBANNER, FALSE,
                        reinterpret_cast<LPARAM>(saved ? L"已保存（不显示）；更换时再输入" : L""));
}

// Checks the stored password once, in the background (LogonUser can take a moment).
// A stale password costs one failed logon here, not one per refresh.
void CheckStoredCredential(HWND dialog) {
    ShowCredentialState(dialog, CredentialState::Checking);
    std::thread([dialog] {
        DWORD error = ERROR_SUCCESS;
        CredentialState state = CredentialState::None;
        if (auto cred = config::LoadCredential()) {
            error = config::VerifyLocalLogon(cred->user, cred->password);
            state = error == ERROR_SUCCESS ? CredentialState::Valid : CredentialState::Invalid;
        }
        PostMessageW(dialog, kCredentialCheckedMessage, error, static_cast<LPARAM>(state));
    }).detach();
}

// ---- background tasks --------------------------------------------------------

// Runs work on a thread with COM/WinRT initialized and posts its result back.
void RunTask(HWND dialog, const std::wstring& status, std::function<TaskResult()> work) {
    StateOf(dialog)->busy = true;
    SetText(dialog, IDC_UPDATE_STATUS, status);
    Refresh(dialog);
    std::thread([dialog, work = std::move(work)] {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        auto* result = new TaskResult(work());
        winrt::uninit_apartment();
        if (!PostMessageW(dialog, kTaskDoneMessage, 0, reinterpret_cast<LPARAM>(result))) {
            delete result;  // the window is gone
        }
    }).detach();
}

void OnTaskDone(HWND dialog, TaskResult* raw) {
    const std::unique_ptr<TaskResult> result(raw);
    DialogState* state = StateOf(dialog);
    state->busy = false;
    switch (result->task) {
        case Task::Install:
            SetText(dialog, IDC_UPDATE_STATUS, result->ok ? L"已安装。" : L"");
            break;
        case Task::Uninstall:
            SetText(dialog, IDC_UPDATE_STATUS, result->ok ? L"已卸载。" : L"");
            break;
        case Task::Check:
            state->available = std::move(result->release);
            SetText(dialog, IDC_UPDATE_STATUS,
                    !result->ok          ? L""
                    : state->available ? L"有新版本：" + state->available->version
                                       : L"已经是最新版本。");
            break;
        case Task::Download: {
            std::wstring error = result->error;
            if (result->ok && updater::LaunchInstaller(result->exePath, &error)) {
                EndDialog(dialog, 0);  // the new version takes over from here
                return;
            }
            result->ok = false;
            result->error = error;
            SetText(dialog, IDC_UPDATE_STATUS, L"");
            break;
        }
    }
    Refresh(dialog);
    if (!result->ok) {
        ShowError(dialog, result->error);
    }
}

// ---- commands ----------------------------------------------------------------

void OnUnpair(HWND dialog) {
    const int answer = MessageBoxW(dialog,
                                   L"删除配对后，这台 Mac 不能再解锁本机。\n"
                                   L"之后可以在 Mac 上重新查找并配对。保存的 Windows 密码保留。\n\n删除配对吗？",
                                   kTitle, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer != IDOK) {
        return;
    }
    if (!config::ClearPublicKey()) {
        ShowError(dialog, L"删除配对失败，请看日志。");
    }
    Refresh(dialog);
}

void OnSaveCredential(HWND dialog) {
    wchar_t user[257] = {};
    GetDlgItemTextW(dialog, IDC_USER, user, ARRAYSIZE(user));
    wchar_t buffer[kMaxPasswordChars] = {};
    GetDlgItemTextW(dialog, IDC_PASSWORD, buffer, ARRAYSIZE(buffer));
    std::wstring password = buffer;
    SecureZeroMemory(buffer, sizeof(buffer));

    if (user[0] == L'\0' || password.empty()) {
        ShowError(dialog, L"请填写用户名和密码。");
        return;
    }
    const DWORD error = config::VerifyLocalLogon(user, password);
    const bool saved = error == ERROR_SUCCESS && config::SaveCredential(user, password);
    config::Wipe(password);
    if (error != ERROR_SUCCESS) {
        ShowError(dialog, L"密码不对，或者不是本地账户（错误 " + std::to_wstring(error) + L"）。");
        return;
    }
    if (!saved) {
        ShowError(dialog, L"保存失败，请看日志。");
        return;
    }
    SetText(dialog, IDC_PASSWORD, L"");
    ShowCredentialState(dialog, CredentialState::Valid);
    Refresh(dialog);
}

void OnInstall(HWND dialog) {
    RunTask(dialog, L"正在安装…", [] {
        TaskResult r{Task::Install};
        r.ok = installer::Install(&r.error);
        return r;
    });
}

void OnUninstall(HWND dialog) {
    const int answer = MessageBoxW(dialog,
                                   L"卸载会删除服务、锁屏组件、配对和保存的密码。\n\n卸载吗？", kTitle,
                                   MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer != IDOK) {
        return;
    }
    RunTask(dialog, L"正在卸载…", [] {
        TaskResult r{Task::Uninstall};
        r.ok = installer::Uninstall(&r.error);
        return r;
    });
}

void OnCheck(HWND dialog) {
    const bool includePre = IsDlgButtonChecked(dialog, IDC_PRE) == BST_CHECKED;
    StateOf(dialog)->available.reset();
    RunTask(dialog, L"正在检查更新…", [includePre] {
        TaskResult r{Task::Check};
        r.ok = updater::FindNewer(includePre, &r.release, &r.error);
        return r;
    });
}

void OnUpgrade(HWND dialog) {
    const auto& available = StateOf(dialog)->available;
    if (!available) {
        return;
    }
    RunTask(dialog, L"正在下载 " + available->version + L"…", [release = *available] {
        TaskResult r{Task::Download};
        r.ok = updater::Download(release, &r.exePath, &r.error);
        return r;
    });
}

void OnOpenLog(HWND dialog) {
    const std::wstring path = LogPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ShowError(dialog, L"还没有日志。");
        return;
    }
    ShellExecuteW(dialog, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

void OnInit(HWND dialog, DialogState* state) {
    SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
    SetText(dialog, IDC_USER, config::LoadUser().value_or(CurrentUserName()));
    SendDlgItemMessageW(dialog, IDC_PASSWORD, EM_LIMITTEXT, kMaxPasswordChars - 1, 0);
    SetText(dialog, IDC_UPDATE_STATUS, state->notice);
    Refresh(dialog);
    CheckStoredCredential(dialog);
    SetTimer(dialog, kRefreshTimer, kRefreshIntervalMs, nullptr);
}

INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_INITDIALOG:
            OnInit(dialog, reinterpret_cast<DialogState*>(lParam));
            return TRUE;
        case WM_TIMER:
            if (wParam == kRefreshTimer && !StateOf(dialog)->busy) {
                Refresh(dialog);  // pairing done on the Mac shows up here
            }
            return TRUE;
        case kCredentialCheckedMessage:
            ShowCredentialState(dialog, static_cast<CredentialState>(lParam), static_cast<DWORD>(wParam));
            return TRUE;
        case kTaskDoneMessage:
            OnTaskDone(dialog, reinterpret_cast<TaskResult*>(lParam));
            return TRUE;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDC_UNPAIR: OnUnpair(dialog); return TRUE;
                case IDC_SAVE: OnSaveCredential(dialog); return TRUE;
                case IDC_INSTALL: OnInstall(dialog); return TRUE;
                case IDC_UNINSTALL: OnUninstall(dialog); return TRUE;
                case IDC_CHECK: OnCheck(dialog); return TRUE;
                case IDC_UPGRADE: OnUpgrade(dialog); return TRUE;
                case IDC_LOG: OnOpenLog(dialog); return TRUE;
                case IDCANCEL:
                    if (StateOf(dialog)->busy) {
                        MessageBeep(MB_ICONWARNING);  // closing would cut an install short
                    } else {
                        EndDialog(dialog, 0);
                    }
                    return TRUE;
                default: return FALSE;
            }
        case WM_DESTROY:
            KillTimer(dialog, kRefreshTimer);
            return FALSE;
        default:
            return FALSE;
    }
}

}  // namespace

void RunMainDialog(HINSTANCE instance, const std::wstring& notice) {
    DialogState state;
    state.notice = notice;
    DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_MAIN), nullptr, DialogProc,
                    reinterpret_cast<LPARAM>(&state));
}

}  // namespace tu::ui
