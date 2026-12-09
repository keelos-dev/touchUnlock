#include "installer.h"

#include <shlobj.h>
#include <shobjidl.h>

#include <vector>

#include "config.h"
#include "log.h"
#include "protocol.h"
#include "resource.h"
#include "version.h"

namespace tu::installer {
namespace {

constexpr wchar_t kServiceExe[] = L"TouchUnlockService.exe";
constexpr wchar_t kProviderDll[] = L"TouchUnlockCredProv.dll";
constexpr wchar_t kAppExe[] = L"TouchUnlock.exe";
constexpr wchar_t kDisplayName[] = L"touchUnlock";
constexpr wchar_t kProviderName[] = L"TouchUnlockCredProv";
constexpr wchar_t kUninstallKey[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\touchUnlock";
constexpr wchar_t kProvidersKey[] =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Authentication\\Credential Providers\\";
constexpr wchar_t kClsidKey[] = L"SOFTWARE\\Classes\\CLSID\\";
constexpr wchar_t kFirewallTcpRule[] = L"touchUnlock";
constexpr wchar_t kFirewallUdpRule[] = L"touchUnlock discovery";
constexpr DWORD kServiceWaitMs = 30000;
constexpr DWORD kServicePollMs = 200;
constexpr DWORD kProcessWaitMs = 15000;

std::wstring Win32Message(const wchar_t* what, DWORD error) {
    return std::wstring(what) + L"（错误 " + std::to_wstring(error) + L"）";
}

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &path))) {
        return L"";
    }
    std::wstring result = path;
    CoTaskMemFree(path);
    return result;
}

std::wstring SelfPath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (n < buffer.size()) {
            return std::wstring(buffer.data(), n);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring ShortcutPath() { return KnownFolder(FOLDERID_CommonPrograms) + L"\\touchUnlock.lnk"; }

// ---- registry --------------------------------------------------------------

bool SetString(HKEY root, const std::wstring& subkey, const wchar_t* name, const std::wstring& value) {
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetKeyValueW(root, subkey.c_str(), name, REG_SZ, value.c_str(), bytes) == ERROR_SUCCESS;
}

bool SetDword(HKEY root, const std::wstring& subkey, const wchar_t* name, DWORD value) {
    return RegSetKeyValueW(root, subkey.c_str(), name, REG_DWORD, &value, sizeof(value)) == ERROR_SUCCESS;
}

void DeleteTree(const std::wstring& subkey) { RegDeleteTreeW(HKEY_LOCAL_MACHINE, subkey.c_str()); }

bool RegisterProvider(const std::wstring& dllPath) {
    const std::wstring clsid = std::wstring(kClsidKey) + kProviderClsidString;
    return SetString(HKEY_LOCAL_MACHINE, clsid, nullptr, kProviderName) &&
           SetString(HKEY_LOCAL_MACHINE, clsid + L"\\InprocServer32", nullptr, dllPath) &&
           SetString(HKEY_LOCAL_MACHINE, clsid + L"\\InprocServer32", L"ThreadingModel", L"Apartment") &&
           SetString(HKEY_LOCAL_MACHINE, std::wstring(kProvidersKey) + kProviderClsidString, nullptr,
                     kProviderName);
}

void UnregisterProvider() {
    // Provider first, so LogonUI stops loading the DLL even if later steps fail.
    DeleteTree(std::wstring(kProvidersKey) + kProviderClsidString);
    DeleteTree(std::wstring(kClsidKey) + kProviderClsidString);
}

bool RegisterUninstallEntry(const std::wstring& appPath) {
    const std::wstring quoted = L"\"" + appPath + L"\"";
    return SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayName", kDisplayName) &&
           SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayVersion", kVersion) &&
           SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"Publisher", L"keelos-dev") &&
           SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"InstallLocation", InstallDir()) &&
           SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayIcon", appPath) &&
           SetString(HKEY_LOCAL_MACHINE, kUninstallKey, L"UninstallString", quoted + L" --uninstall") &&
           SetDword(HKEY_LOCAL_MACHINE, kUninstallKey, L"NoModify", 1) &&
           SetDword(HKEY_LOCAL_MACHINE, kUninstallKey, L"NoRepair", 1);
}

// ---- files -----------------------------------------------------------------

// Writes data to path. An existing file is renamed aside first, so a DLL that
// LogonUI still has loaded can be replaced; the old copy goes at the next reboot.
bool ReplaceFile(const std::wstring& path, const void* data, DWORD size, std::wstring* error) {
    const std::wstring temp = path + L".new";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        *error = Win32Message((L"无法写入 " + temp).c_str(), GetLastError());
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, data, size, &written, nullptr) && written == size;
    const DWORD writeError = GetLastError();
    CloseHandle(file);
    if (!ok) {
        DeleteFileW(temp.c_str());
        *error = Win32Message((L"无法写入 " + temp).c_str(), writeError);
        return false;
    }
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const std::wstring old = path + L".old-" + std::to_wstring(GetTickCount64());
        if (!MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            DeleteFileW(temp.c_str());
            *error = Win32Message((L"无法替换 " + path).c_str(), GetLastError());
            return false;
        }
        if (!DeleteFileW(old.c_str())) {
            MoveFileExW(old.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        *error = Win32Message((L"无法替换 " + path).c_str(), GetLastError());
        return false;
    }
    return true;
}

bool WritePayload(int resourceId, const std::wstring& path, std::wstring* error) {
    HRSRC info = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), MAKEINTRESOURCEW(10) /*RT_RCDATA*/);
    HGLOBAL loaded = info != nullptr ? LoadResource(nullptr, info) : nullptr;
    const void* data = loaded != nullptr ? LockResource(loaded) : nullptr;
    if (data == nullptr) {
        *error = L"程序不完整：找不到内嵌的安装文件";
        return false;
    }
    return ReplaceFile(path, data, SizeofResource(nullptr, info), error);
}

bool CopySelf(const std::wstring& target, std::wstring* error) {
    const std::wstring self = SelfPath();
    if (_wcsicmp(self.c_str(), target.c_str()) == 0) {
        return true;
    }
    HANDLE file = CreateFileW(self.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        *error = Win32Message(L"无法读取本程序", GetLastError());
        return false;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(file, &size);
    std::vector<BYTE> data(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    const BOOL ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != data.size()) {
        *error = L"无法读取本程序";
        return false;
    }
    return ReplaceFile(target, data.data(), read, error);
}

// Deletes now, or at the next reboot when the file is in use (e.g. this program).
void RemoveFile(const std::wstring& path) {
    if (!DeleteFileW(path.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) {
        MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
}

void RemoveDirectoryTree(const std::wstring& dir) {
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW((dir + L"\\*").c_str(), &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName;
            if (name == L"." || name == L"..") {
                continue;
            }
            const std::wstring path = dir + L"\\" + name;
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                RemoveDirectoryTree(path);
            } else {
                RemoveFile(path);
            }
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    if (!RemoveDirectoryW(dir.c_str())) {
        MoveFileExW(dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    }
}

bool CreateShortcut(const std::wstring& target) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) {
        return false;
    }
    link->SetPath(target.c_str());
    link->SetDescription(L"touchUnlock：用 Mac 的 Touch ID 解锁这台电脑");
    IPersistFile* file = nullptr;
    HRESULT hr = link->QueryInterface(IID_PPV_ARGS(&file));
    if (SUCCEEDED(hr)) {
        hr = file->Save(ShortcutPath().c_str(), TRUE);
        file->Release();
    }
    link->Release();
    return SUCCEEDED(hr);
}

// ---- processes -------------------------------------------------------------

// Runs a system tool without a window; returns its exit code (or -1).
DWORD RunHidden(const std::wstring& exe, const std::wstring& args) {
    std::wstring commandLine = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), commandLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &si, &pi)) {
        return static_cast<DWORD>(-1);
    }
    WaitForSingleObject(pi.hProcess, kProcessWaitMs);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

std::wstring Netsh() { return KnownFolder(FOLDERID_System) + L"\\netsh.exe"; }

void DeleteFirewallRules() {
    for (const wchar_t* rule : {kFirewallTcpRule, kFirewallUdpRule}) {
        RunHidden(Netsh(), L"advfirewall firewall delete rule name=\"" + std::wstring(rule) + L"\"");
    }
}

// Recreated on every install so the program path is current. Local subnet only.
void AddFirewallRules(const std::wstring& serviceExe) {
    DeleteFirewallRules();
    const std::wstring common = L" dir=in action=allow localport=" + std::to_wstring(kTcpPort) +
                                L" remoteip=localsubnet program=\"" + serviceExe + L"\"";
    const DWORD tcp = RunHidden(Netsh(), L"advfirewall firewall add rule name=\"" +
                                             std::wstring(kFirewallTcpRule) + L"\" protocol=TCP" + common);
    const DWORD udp = RunHidden(Netsh(), L"advfirewall firewall add rule name=\"" +
                                             std::wstring(kFirewallUdpRule) + L"\" protocol=UDP" + common);
    if (tcp != 0 || udp != 0) {
        log::Write(L"app: netsh firewall rule failed, tcp " + std::to_wstring(tcp) + L", udp " +
                   std::to_wstring(udp));
    }
}

// ---- service ---------------------------------------------------------------

class ScHandle {
public:
    explicit ScHandle(SC_HANDLE h) : h_(h) {}
    ScHandle(const ScHandle&) = delete;
    ScHandle& operator=(const ScHandle&) = delete;
    ~ScHandle() {
        if (h_ != nullptr) {
            CloseServiceHandle(h_);
        }
    }
    SC_HANDLE get() const { return h_; }
    explicit operator bool() const { return h_ != nullptr; }

private:
    SC_HANDLE h_;
};

bool WaitForState(SC_HANDLE service, DWORD wanted) {
    const ULONGLONG deadline = GetTickCount64() + kServiceWaitMs;
    SERVICE_STATUS status{};
    while (QueryServiceStatus(service, &status)) {
        if (status.dwCurrentState == wanted) {
            return true;
        }
        if (GetTickCount64() > deadline) {
            return false;
        }
        Sleep(kServicePollMs);
    }
    return false;
}

bool StopService(SC_HANDLE service, std::wstring* error) {
    SERVICE_STATUS status{};
    if (!QueryServiceStatus(service, &status) || status.dwCurrentState == SERVICE_STOPPED) {
        return true;
    }
    ControlService(service, SERVICE_CONTROL_STOP, &status);
    if (!WaitForState(service, SERVICE_STOPPED)) {
        *error = L"服务停不下来（如果 Windows 上正弹着配对确认框，先关掉它再试）";
        return false;
    }
    return true;
}

bool InstallService(const std::wstring& exe, std::wstring* error) {
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS));
    if (!scm) {
        *error = Win32Message(L"无法打开服务管理器", GetLastError());
        return false;
    }
    const std::wstring binary = L"\"" + exe + L"\"";
    ScHandle service(OpenServiceW(scm.get(), kServiceName, SERVICE_ALL_ACCESS));
    if (service) {
        if (!StopService(service.get(), error)) {
            return false;
        }
        ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE,
                             binary.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        return true;
    }
    ScHandle created(CreateServiceW(scm.get(), kServiceName, kDisplayName, SERVICE_ALL_ACCESS,
                                    SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL,
                                    binary.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr));
    if (!created) {
        *error = Win32Message(L"无法创建服务", GetLastError());
        return false;
    }
    SERVICE_DESCRIPTIONW description{const_cast<LPWSTR>(L"Unlock this PC with Touch ID on a paired Mac")};
    ChangeServiceConfig2W(created.get(), SERVICE_CONFIG_DESCRIPTION, &description);
    return true;
}

bool StartTouchUnlockService(std::wstring* error) {
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    ScHandle service(scm ? OpenServiceW(scm.get(), kServiceName, SERVICE_START | SERVICE_QUERY_STATUS)
                         : nullptr);
    if (!service || (!StartServiceW(service.get(), 0, nullptr) &&
                     GetLastError() != ERROR_SERVICE_ALREADY_RUNNING)) {
        *error = Win32Message(L"服务启动失败", GetLastError());
        return false;
    }
    if (!WaitForState(service.get(), SERVICE_RUNNING)) {
        *error = L"服务没有启动起来，请看日志";
        return false;
    }
    return true;
}

bool RemoveService(std::wstring* error) {
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS));
    ScHandle service(scm ? OpenServiceW(scm.get(), kServiceName, SERVICE_ALL_ACCESS) : nullptr);
    if (!service) {
        return true;  // not installed
    }
    if (!StopService(service.get(), error)) {
        return false;
    }
    if (!DeleteService(service.get()) && GetLastError() != ERROR_SERVICE_MARKED_FOR_DELETE) {
        *error = Win32Message(L"无法删除服务", GetLastError());
        return false;
    }
    return true;
}

}  // namespace

std::wstring InstallDir() { return KnownFolder(FOLDERID_ProgramFiles) + L"\\touchUnlock"; }
std::wstring InstalledAppPath() { return InstallDir() + L"\\" + kAppExe; }

ServiceState QueryService() {
    ScHandle scm(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT));
    ScHandle service(scm ? OpenServiceW(scm.get(), kServiceName, SERVICE_QUERY_STATUS) : nullptr);
    if (!service) {
        return ServiceState::NotInstalled;
    }
    SERVICE_STATUS status{};
    if (!QueryServiceStatus(service.get(), &status)) {
        return ServiceState::NotInstalled;
    }
    switch (status.dwCurrentState) {
        case SERVICE_RUNNING:
            return ServiceState::Running;
        case SERVICE_STOPPED:
            return ServiceState::Stopped;
        default:
            return ServiceState::Changing;
    }
}

std::wstring InstalledVersion() {
    wchar_t buffer[128];
    DWORD size = sizeof(buffer);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kUninstallKey, L"DisplayVersion", RRF_RT_REG_SZ, nullptr,
                     buffer, &size) != ERROR_SUCCESS) {
        return L"";
    }
    return buffer;
}

bool Install(std::wstring* error) {
    const std::wstring dir = InstallDir();
    const std::wstring serviceExe = dir + L"\\" + kServiceExe;
    const std::wstring providerDll = dir + L"\\" + kProviderDll;
    const std::wstring appExe = InstalledAppPath();
    log::Write(std::wstring(L"app: installing version ") + kVersion);

    if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        *error = Win32Message((L"无法创建 " + dir).c_str(), GetLastError());
        return false;
    }
    // The service is stopped (or created) before its exe is replaced.
    if (!InstallService(serviceExe, error) ||
        !WritePayload(IDR_PAYLOAD_SERVICE, serviceExe, error) ||
        !WritePayload(IDR_PAYLOAD_CREDPROV, providerDll, error) || !CopySelf(appExe, error)) {
        return false;
    }
    if (!RegisterProvider(providerDll)) {
        *error = L"无法注册锁屏组件";
        return false;
    }
    AddFirewallRules(serviceExe);
    if (!CreateShortcut(appExe)) {
        log::Write(L"app: Start menu shortcut not created");
    }
    if (!RegisterUninstallEntry(appExe)) {
        log::Write(L"app: Apps & features entry not written");
    }
    if (!StartTouchUnlockService(error)) {
        return false;
    }
    log::Write(std::wstring(L"app: installed version ") + kVersion);
    return true;
}

bool Uninstall(std::wstring* error) {
    log::Write(L"app: uninstalling");
    UnregisterProvider();
    if (!RemoveService(error)) {
        return false;
    }
    DeleteFirewallRules();
    if (!config::ClearAll()) {
        log::Write(L"app: stored key/password not fully removed");
    }
    RemoveFile(ShortcutPath());
    DeleteTree(kUninstallKey);
    RemoveDirectoryTree(InstallDir());
    log::Write(L"app: uninstalled");
    return true;
}

}  // namespace tu::installer
