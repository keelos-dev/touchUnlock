#include "dialog.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winrt/base.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "config.h"
#include "installer.h"
#include "pairing.h"
#include "resource.h"
#include "style.h"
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
constexpr wchar_t kDot[] = L"●  ";

enum class Task { Install, Uninstall, Check, Download };
enum class CredentialState : LPARAM { None, Checking, Valid, Invalid };
enum class PrimaryAction { None, Install, Upgrade };

struct TaskResult {
    Task task;
    bool ok = false;
    std::wstring error;
    std::optional<updater::Release> release;  // Check: the newer release, if any
    std::wstring exePath;                     // Download: the checked file
};

struct DialogState {
    Style style;
    bool busy = false;
    std::wstring busyText;
    std::wstring versionNote;  // "已是最新" etc., after the version
    std::optional<updater::Release> available;
    CredentialState credential = CredentialState::Checking;
    DWORD credentialError = ERROR_SUCCESS;
    PrimaryAction primary = PrimaryAction::None;
    std::map<int, Tone> tones;  // text colour of static controls
    // Controls under the blue button and their top when it shows; they move up when it does not.
    std::vector<std::pair<HWND, int>> belowPrimary;
    int primaryHeight = 0;  // the space the button takes, in pixels
    int fullWindowHeight = 0;
    bool primaryShown = true;
    HICON icon = nullptr;
    HICON smallIcon = nullptr;
};

DialogState* StateOf(HWND dialog) {
    return reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
}

void SetText(HWND dialog, int id, const std::wstring& text) { SetDlgItemTextW(dialog, id, text.c_str()); }

void SetToned(HWND dialog, int id, const std::wstring& text, Tone tone) {
    StateOf(dialog)->tones[id] = tone;
    SetText(dialog, id, text);
    InvalidateRect(GetDlgItem(dialog, id), nullptr, TRUE);
}

void Enable(HWND dialog, int id, bool enabled) { EnableWindow(GetDlgItem(dialog, id), enabled ? TRUE : FALSE); }

void Show(HWND dialog, int id, bool shown) { ShowWindow(GetDlgItem(dialog, id), shown ? SW_SHOW : SW_HIDE); }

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

// ---- layout ------------------------------------------------------------------

// Shows or hides the blue button; what is under it moves up or down with it.
void ShowPrimary(HWND dialog, bool shown) {
    DialogState* state = StateOf(dialog);
    if (state->primaryShown == shown) {
        return;
    }
    state->primaryShown = shown;
    Show(dialog, IDC_PRIMARY, shown);
    const int shift = shown ? 0 : state->primaryHeight;
    for (const auto& [control, top] : state->belowPrimary) {
        RECT rect;
        GetWindowRect(control, &rect);
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&rect), 1);
        SetWindowPos(control, nullptr, rect.left, top - shift, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    RECT window;
    GetWindowRect(dialog, &window);
    SetWindowPos(dialog, nullptr, 0, 0, window.right - window.left, state->fullWindowHeight - shift,
                 SWP_NOMOVE | SWP_NOZORDER);
    InvalidateRect(dialog, nullptr, TRUE);
}

void RememberLayout(HWND dialog, DialogState* state) {
    RECT primary;
    GetWindowRect(GetDlgItem(dialog, IDC_PRIMARY), &primary);
    MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&primary), 2);
    RECT status;
    GetWindowRect(GetDlgItem(dialog, IDC_STATUS), &status);
    MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&status), 2);
    state->primaryHeight = status.top - primary.top;

    for (HWND child = GetWindow(dialog, GW_CHILD); child != nullptr; child = GetWindow(child, GW_HWNDNEXT)) {
        RECT rect;
        GetWindowRect(child, &rect);
        MapWindowPoints(nullptr, dialog, reinterpret_cast<POINT*>(&rect), 2);
        if (rect.top >= status.top) {
            state->belowPrimary.emplace_back(child, rect.top);
        }
    }
    RECT window;
    GetWindowRect(dialog, &window);
    state->fullWindowHeight = window.bottom - window.top;
}

// ---- status --------------------------------------------------------------------

struct Readiness {
    std::wstring text;
    Tone tone;
};

// The one line that says whether Touch ID unlock works now, and what to do if not.
Readiness Assess(const DialogState& state, installer::ServiceState service, bool installed, bool paired,
                 bool hasUser) {
    if (!installed) {
        return {L"尚未安装。点「安装」后，锁屏时就能用 Mac 的 Touch ID 解锁。", Tone::Warning};
    }
    if (service != installer::ServiceState::Running) {
        return {L"后台服务没有运行。点「重新安装」可以修复。", Tone::Bad};
    }
    if (!paired) {
        return {L"还没有配对：保持这台电脑解锁，在 Mac 上打开 touchUnlock 点「配对」。", Tone::Warning};
    }
    if (!hasUser || state.credential == CredentialState::None) {
        return {L"还没有保存 Windows 密码：在下面填写并保存。", Tone::Warning};
    }
    if (state.credential == CredentialState::Invalid) {
        return {L"保存的 Windows 密码已失效（改过密码？），请在下面重新保存。", Tone::Bad};
    }
    if (state.credential == CredentialState::Checking) {
        return {L"正在检查…", Tone::Secondary};
    }
    return {L"一切就绪：锁屏后按任意键，Mac 会弹出 Touch ID。", Tone::Good};
}

void RefreshHeader(HWND dialog, bool* paired) {
    const auto key = config::LoadPublicKey();
    *paired = key.has_value();
    if (!key) {
        SetText(dialog, IDC_MAC, L"还没有配对的 Mac");
        SetToned(dialog, IDC_MAC_DETAIL, L"在 Mac 上打开 touchUnlock 就能找到这台电脑", Tone::Secondary);
        return;
    }
    std::wstring name = config::LoadMacName().value_or(L"Mac（手动配对）");
    // Names stored before 0.4 carry the IPv4-mapped form of the address.
    for (size_t at; (at = name.find(L"::ffff:")) != std::wstring::npos;) {
        name.erase(at, 7);
    }
    SetText(dialog, IDC_MAC, name);
    // The pairing code only matters while pairing; afterwards, when it was last used is more telling.
    const auto lastUnlock = config::LoadLastUnlock();
    SetToned(dialog, IDC_MAC_DETAIL,
             lastUnlock ? L"上次用 Touch ID 解锁：" + *lastUnlock : L"已配对，还没有用 Touch ID 解锁过",
             Tone::Secondary);
}

void RefreshCredentialLine(HWND dialog, const DialogState& state, const std::optional<std::wstring>& user) {
    const std::wstring account = user ? L"（" + ComputerName() + L"\\" + *user + L"）" : L"";
    switch (state.credential) {
        case CredentialState::Valid:
            SetToned(dialog, IDC_CRED_STATUS, kDot + std::wstring(L"已保存，密码有效") + account, Tone::Good);
            break;
        case CredentialState::Invalid:
            SetToned(dialog, IDC_CRED_STATUS,
                     kDot + std::wstring(L"保存的密码已失效（错误 ") + std::to_wstring(state.credentialError) + L"）",
                     Tone::Bad);
            break;
        case CredentialState::Checking:
            SetToned(dialog, IDC_CRED_STATUS, L"正在验证保存的密码…", Tone::Secondary);
            break;
        default:
            SetToned(dialog, IDC_CRED_STATUS, L"尚未保存。只存在这台电脑上，Touch ID 解锁时由本机代为填入。",
                     Tone::Secondary);
            break;
    }
}

void Refresh(HWND dialog) {
    DialogState* state = StateOf(dialog);
    const installer::ServiceState service = installer::QueryService();
    const std::wstring installedVersion = installer::InstalledVersion();
    const bool installed = !installedVersion.empty() || service != installer::ServiceState::NotInstalled;
    const auto user = config::LoadUser();

    bool paired = false;
    RefreshHeader(dialog, &paired);
    RefreshCredentialLine(dialog, *state, user);

    // The blue button: install first, then upgrade.
    std::wstring primaryText;
    state->primary = PrimaryAction::None;
    if (!installed || service != installer::ServiceState::Running) {
        state->primary = PrimaryAction::Install;
        primaryText = installed ? L"重新安装" : L"安装";
    } else if (installedVersion != kVersion) {
        // Every build has its own version (dev builds: git commit and time), so this
        // also catches a fresh build of the same major.minor.
        state->primary = PrimaryAction::Install;
        primaryText = std::wstring(L"安装本版本（已安装 ") + installedVersion + L"）";
    } else if (state->available) {
        state->primary = PrimaryAction::Upgrade;
        primaryText = L"升级到 " + state->available->version;
    }
    SetText(dialog, IDC_PRIMARY, primaryText);
    ShowPrimary(dialog, state->primary != PrimaryAction::None);

    if (state->busy) {
        SetToned(dialog, IDC_STATUS, state->busyText, Tone::Secondary);
    } else {
        const Readiness readiness = Assess(*state, service, installed, paired, user.has_value());
        SetToned(dialog, IDC_STATUS, kDot + readiness.text, readiness.tone);
    }
    std::wstring version = std::wstring(L"版本 ") + kVersion;
    if (!state->versionNote.empty()) {
        version += L" · " + state->versionNote;
    }
    SetToned(dialog, IDC_VERSION, version, Tone::Secondary);

    const bool idle = !state->busy;
    Show(dialog, IDC_UNPAIR, paired);
    Enable(dialog, IDC_UNPAIR, idle);
    Enable(dialog, IDC_PRIMARY, idle);
    Enable(dialog, IDC_SAVE, idle);
    Enable(dialog, IDC_UNINSTALL, idle && installed);
    Enable(dialog, IDC_CHECK, idle);
}

// ---- stored password -------------------------------------------------------------

void SetPasswordHint(HWND dialog, bool saved) {
    SendDlgItemMessageW(dialog, IDC_PASSWORD, EM_SETCUEBANNER, FALSE,
                        reinterpret_cast<LPARAM>(saved ? L"已保存；更换时再输入" : L""));
}

// Checks the stored password once, in the background (LogonUser can take a moment).
// A stale password costs one failed logon here, not one per refresh.
void CheckStoredCredential(HWND dialog) {
    StateOf(dialog)->credential = CredentialState::Checking;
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

void OnCredentialChecked(HWND dialog, CredentialState credential, DWORD error) {
    DialogState* state = StateOf(dialog);
    state->credential = credential;
    state->credentialError = error;
    SetPasswordHint(dialog, credential == CredentialState::Valid);
    Refresh(dialog);
}

// ---- background tasks --------------------------------------------------------------

// Runs work on a thread with COM/WinRT initialized and posts its result back.
void RunTask(HWND dialog, const std::wstring& status, std::function<TaskResult()> work) {
    DialogState* state = StateOf(dialog);
    state->busy = true;
    state->busyText = status;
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
            state->versionNote = result->ok ? L"已安装" : L"";
            break;
        case Task::Uninstall:
            state->versionNote = result->ok ? L"已卸载" : L"";
            break;
        case Task::Check:
            state->available = std::move(result->release);
            state->versionNote = !result->ok ? L"" : state->available ? L"有新版本" : L"已是最新";
            break;
        case Task::Download: {
            std::wstring error = result->error;
            if (result->ok && updater::LaunchInstaller(result->exePath, &error)) {
                EndDialog(dialog, 0);  // the new version takes over from here
                return;
            }
            result->ok = false;
            result->error = error;
            break;
        }
    }
    Refresh(dialog);
    if (!result->ok) {
        ShowError(dialog, result->error);
    }
}

// ---- commands ----------------------------------------------------------------------

void OnUnpair(HWND dialog) {
    const int answer = MessageBoxW(dialog,
                                   L"删除配对后，这台 Mac 不能再解锁本机。\n"
                                   L"之后可以在 Mac 上重新查找并配对。保存的 Windows 密码保留。\n\n删除配对吗？",
                                   kTitle, MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
    if (answer == IDOK && !config::ClearPublicKey()) {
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
    OnCredentialChecked(dialog, CredentialState::Valid, ERROR_SUCCESS);
}

void OnInstall(HWND dialog) {
    RunTask(dialog, L"正在安装…", [] {
        TaskResult r{Task::Install};
        r.ok = installer::Install(&r.error);
        return r;
    });
}

void OnUninstall(HWND dialog) {
    const int answer = MessageBoxW(dialog, L"卸载会删除服务、锁屏组件、配对和保存的密码。\n\n卸载吗？", kTitle,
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
    StateOf(dialog)->available.reset();
    RunTask(dialog, L"正在检查更新…", [] {
        TaskResult r{Task::Check};
        r.ok = updater::FindNewer(false, &r.release, &r.error);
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

void OnPrimary(HWND dialog) {
    switch (StateOf(dialog)->primary) {
        case PrimaryAction::Install:
            OnInstall(dialog);
            break;
        case PrimaryAction::Upgrade:
            OnUpgrade(dialog);
            break;
        default:
            break;
    }
}

void OnOpenLog(HWND dialog) {
    const std::wstring path = LogPath();
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        ShowError(dialog, L"还没有日志。");
        return;
    }
    ShellExecuteW(dialog, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

// ---- window ------------------------------------------------------------------------

void SetIcons(HWND dialog, DialogState* state) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    RECT box{0, 0, 28, 28};  // the icon control, in dialog units
    MapDialogRect(dialog, &box);
    state->icon = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, box.right, box.right, LR_DEFAULTCOLOR));
    state->smallIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                     GetSystemMetrics(SM_CXSMICON),
                                                     GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    SendDlgItemMessageW(dialog, IDC_APP_ICON, STM_SETICON, reinterpret_cast<WPARAM>(state->icon), 0);
    SendMessageW(dialog, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(state->icon));
    SendMessageW(dialog, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(state->smallIcon));
}

void OnInit(HWND dialog, DialogState* state) {
    SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
    state->style.Init(dialog);
    SendDlgItemMessageW(dialog, IDC_MAC, WM_SETFONT, reinterpret_cast<WPARAM>(state->style.titleFont()), FALSE);
    SetIcons(dialog, state);
    RememberLayout(dialog, state);
    SetText(dialog, IDC_USER, config::LoadUser().value_or(CurrentUserName()));
    SendDlgItemMessageW(dialog, IDC_PASSWORD, EM_LIMITTEXT, kMaxPasswordChars - 1, 0);
    CheckStoredCredential(dialog);
    Refresh(dialog);
    SetTimer(dialog, kRefreshTimer, kRefreshIntervalMs, nullptr);
}

INT_PTR OnColorStatic(HWND dialog, HDC dc, HWND control) {
    DialogState* state = StateOf(dialog);
    const auto tone = state->tones.find(GetDlgCtrlID(control));
    SetTextColor(dc, Style::TextColor(tone != state->tones.end() ? tone->second : Tone::Neutral));
    SetBkMode(dc, TRANSPARENT);
    return reinterpret_cast<INT_PTR>(state->style.background());
}

INT_PTR OnCommand(HWND dialog, WORD id) {
    switch (id) {
        case IDC_UNPAIR: OnUnpair(dialog); return TRUE;
        case IDC_PRIMARY: OnPrimary(dialog); return TRUE;
        case IDC_SAVE: OnSaveCredential(dialog); return TRUE;
        case IDC_UNINSTALL: OnUninstall(dialog); return TRUE;
        case IDC_CHECK: OnCheck(dialog); return TRUE;
        case IDC_LOG: OnOpenLog(dialog); return TRUE;
        case IDCANCEL:  // Esc and the close box
            if (StateOf(dialog)->busy) {
                MessageBeep(MB_ICONWARNING);  // closing would cut an install short
            } else {
                EndDialog(dialog, 0);
            }
            return TRUE;
        default:
            return FALSE;
    }
}

INT_PTR CALLBACK DialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_INITDIALOG:
            OnInit(dialog, reinterpret_cast<DialogState*>(lParam));
            return TRUE;
        case WM_CTLCOLORDLG:
            return reinterpret_cast<INT_PTR>(StateOf(dialog)->style.background());
        case WM_CTLCOLORSTATIC:
            return OnColorStatic(dialog, reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam));
        case WM_DRAWITEM:
            if (wParam == IDC_PRIMARY) {
                StateOf(dialog)->style.DrawPrimaryButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            }
            return FALSE;
        case WM_TIMER:
            if (wParam == kRefreshTimer && !StateOf(dialog)->busy) {
                Refresh(dialog);  // pairing done on the Mac shows up here
            }
            return TRUE;
        case kCredentialCheckedMessage:
            OnCredentialChecked(dialog, static_cast<CredentialState>(lParam), static_cast<DWORD>(wParam));
            return TRUE;
        case kTaskDoneMessage:
            OnTaskDone(dialog, reinterpret_cast<TaskResult*>(lParam));
            return TRUE;
        case WM_COMMAND:
            return OnCommand(dialog, LOWORD(wParam));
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
    state.versionNote = notice;
    DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_MAIN), nullptr, DialogProc, reinterpret_cast<LPARAM>(&state));
    for (HICON icon : {state.icon, state.smallIcon}) {
        if (icon != nullptr) {
            DestroyIcon(icon);
        }
    }
}

}  // namespace tu::ui
