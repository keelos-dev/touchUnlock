#include "credential.h"

#include <sddl.h>
#include <shlwapi.h>

#include <vector>

#include "kerb_logon.h"
#include "log.h"
#include "protocol.h"
#include "tile_image.h"

namespace tu {
namespace {

constexpr wchar_t kLabelText[] = L"Touch ID (Mac)";
constexpr wchar_t kStatusText[] = L"按任意键，旁边的 Mac 会弹出 Touch ID";
constexpr wchar_t kUnlockingText[] = L"Touch ID 已验证，正在解锁…";

// What the lock screen says for each status code from the service.
std::wstring StatusTextFor(const std::wstring& code) {
    struct Entry {
        const wchar_t* code;
        const wchar_t* text;
    };
    static constexpr Entry kTexts[] = {
        {kStatusNotPaired, L"还没有和 Mac 配对：解锁后在 touchUnlock 里配对。"},
        {kStatusNoCredential, L"还没有保存 Windows 密码：解锁后在 touchUnlock 里保存。"},
        {kStatusNoNetwork, L"没有可用的网络，无法通知 Mac。可以在「登录选项」里改用密码。"},
        {kStatusWakeSent, L"已通知 Mac，等它弹出 Touch ID…"},
        {kStatusMacSilent, L"Mac 没有回应：可能不在附近、睡眠或锁屏，或 touchUnlock 没在运行。"
                           L"可以在「登录选项」里改用密码。"},
        {kStatusMacAsking, L"Mac 已弹出 Touch ID，请按指纹。"},
        {kStatusMacCancelled, L"Mac 上的 Touch ID 已取消或超时。稍等几秒再按任意键重试。"},
        {kStatusBadSignature, L"Mac 的密钥和配对的不一致：请在 touchUnlock 里重新配对。"},
    };
    for (const Entry& entry : kTexts) {
        if (code == entry.code) {
            return entry.text;
        }
    }
    return kStatusText;
}
constexpr wchar_t kNotReadyText[] = L"尚未收到 Mac 的 Touch ID 解锁请求。";
constexpr wchar_t kFailedText[] =
    L"Touch ID 解锁失败：Windows 密码可能已更改，请在 touchUnlock 里重新保存密码。";
constexpr wchar_t kConfigKey[] = L"SOFTWARE\\touchUnlock";
constexpr wchar_t kConfigUser[] = L"User";

// String SID of the local account the service unlocks (HKLM\SOFTWARE\touchUnlock\User),
// or "" when none is stored.
std::wstring StoredUserSid() {
    wchar_t user[257];
    DWORD size = sizeof(user);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kConfigKey, kConfigUser, RRF_RT_REG_SZ, nullptr, user, &size) !=
        ERROR_SUCCESS) {
        return L"";
    }
    wchar_t computer[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD computerSize = ARRAYSIZE(computer);
    const std::wstring account = GetComputerNameW(computer, &computerSize)
                                     ? std::wstring(computer, computerSize) + L"\\" + user
                                     : std::wstring(user);
    DWORD sidSize = 0;
    DWORD domainSize = 0;
    SID_NAME_USE use;
    LookupAccountNameW(nullptr, account.c_str(), nullptr, &sidSize, nullptr, &domainSize, &use);
    if (sidSize == 0) {
        return L"";
    }
    std::vector<BYTE> sid(sidSize);
    std::vector<wchar_t> domain(domainSize + 1);
    if (!LookupAccountNameW(nullptr, account.c_str(), sid.data(), &sidSize, domain.data(), &domainSize,
                            &use)) {
        return L"";
    }
    PWSTR text = nullptr;
    if (!ConvertSidToStringSidW(sid.data(), &text)) {
        return L"";
    }
    std::wstring result = text;
    LocalFree(text);
    return result;
}

}  // namespace

Credential::Credential(CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario)
    : scenario_(scenario), statusText_(kStatusText) {
    DllAddRef();
}

Credential::~Credential() {
    UnAdvise();
    DllRelease();
}

void Credential::SetStatusText(const std::wstring& text) {
    ICredentialProviderCredentialEvents* events = nullptr;
    {
        std::lock_guard lock(mutex_);
        statusText_ = text;
        events = events_;
        if (events != nullptr) {
            events->AddRef();
        }
    }
    if (events != nullptr) {  // outside the lock: LogonUI may call back into us
        events->SetFieldString(this, kFieldStatus, text.c_str());
        events->Release();
    }
}

void Credential::ShowStatus(const std::wstring& code) {
    log::Write(L"credprov: status " + code);
    SetStatusText(StatusTextFor(code));
}

void Credential::ShowUnlocking() { SetStatusText(kUnlockingText); }

void Credential::SetPending(PendingLogon&& logon) {
    std::lock_guard lock(mutex_);
    pending_ = std::move(logon);
}

bool Credential::HasPending() const {
    std::lock_guard lock(mutex_);
    return pending_.has_value();
}

std::optional<PendingLogon> Credential::TakePending() {
    std::lock_guard lock(mutex_);
    std::optional<PendingLogon> taken = std::move(pending_);
    pending_.reset();
    return taken;
}

IFACEMETHODIMP_(ULONG) Credential::AddRef() { return InterlockedIncrement(&refs_); }

IFACEMETHODIMP_(ULONG) Credential::Release() {
    const LONG refs = InterlockedDecrement(&refs_);
    if (refs == 0) {
        delete this;
    }
    return refs;
}

IFACEMETHODIMP Credential::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ICredentialProviderCredential) ||
        riid == __uuidof(ICredentialProviderCredential2)) {
        *ppv = static_cast<ICredentialProviderCredential2*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

IFACEMETHODIMP Credential::Advise(ICredentialProviderCredentialEvents* pcpce) {
    std::lock_guard lock(mutex_);
    if (events_ != nullptr) {
        events_->Release();
    }
    events_ = pcpce;
    if (events_ != nullptr) {
        events_->AddRef();
    }
    return S_OK;
}

IFACEMETHODIMP Credential::UnAdvise() {
    std::lock_guard lock(mutex_);
    if (events_ != nullptr) {
        events_->Release();
        events_ = nullptr;
    }
    return S_OK;
}

IFACEMETHODIMP Credential::SetSelected(BOOL* pbAutoLogon) {
    *pbAutoLogon = HasPending() ? TRUE : FALSE;
    return S_OK;
}

IFACEMETHODIMP Credential::SetDeselected() { return S_OK; }

IFACEMETHODIMP Credential::GetFieldState(DWORD dwFieldID, CREDENTIAL_PROVIDER_FIELD_STATE* pcpfs,
                                         CREDENTIAL_PROVIDER_FIELD_INTERACTIVE_STATE* pcpfis) {
    if (dwFieldID >= kFieldCount || pcpfs == nullptr || pcpfis == nullptr) {
        return E_INVALIDARG;
    }
    *pcpfs = dwFieldID == kFieldStatus ? CPFS_DISPLAY_IN_SELECTED_TILE : CPFS_DISPLAY_IN_BOTH;
    *pcpfis = CPFIS_NONE;
    return S_OK;
}

IFACEMETHODIMP Credential::GetStringValue(DWORD dwFieldID, PWSTR* ppsz) {
    if (ppsz == nullptr) {
        return E_INVALIDARG;
    }
    switch (dwFieldID) {
    case kFieldLabel:
        return SHStrDupW(kLabelText, ppsz);
    case kFieldStatus: {
        std::lock_guard lock(mutex_);
        return SHStrDupW(statusText_.c_str(), ppsz);
    }
    default:
        *ppsz = nullptr;
        return E_INVALIDARG;
    }
}

IFACEMETHODIMP Credential::GetBitmapValue(DWORD dwFieldID, HBITMAP* phbmp) {
    if (dwFieldID != kFieldLogo || phbmp == nullptr) {
        return E_INVALIDARG;
    }
    *phbmp = CreateTileImage();
    return *phbmp != nullptr ? S_OK : E_FAIL;
}

IFACEMETHODIMP Credential::GetUserSid(PWSTR* sid) {
    *sid = nullptr;
    const std::wstring userSid = StoredUserSid();
    if (userSid.empty()) {
        log::Write(L"credprov: no stored user, the option is not tied to a user tile");
        return S_FALSE;  // shown on its own ("Other user")
    }
    return SHStrDupW(userSid.c_str(), sid);
}
IFACEMETHODIMP Credential::GetCheckboxValue(DWORD, BOOL*, PWSTR*) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::GetSubmitButtonValue(DWORD, DWORD*) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::GetComboBoxValueCount(DWORD, DWORD*, DWORD*) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::GetComboBoxValueAt(DWORD, DWORD, PWSTR*) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::SetStringValue(DWORD, PCWSTR) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::SetCheckboxValue(DWORD, BOOL) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::SetComboBoxSelectedValue(DWORD, DWORD) { return E_NOTIMPL; }
IFACEMETHODIMP Credential::CommandLinkClicked(DWORD) { return E_NOTIMPL; }

IFACEMETHODIMP Credential::GetSerialization(CREDENTIAL_PROVIDER_GET_SERIALIZATION_RESPONSE* pcpgsr,
                                            CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs,
                                            PWSTR* ppszOptionalStatusText,
                                            CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon) {
    *pcpgsr = CPGSR_NO_CREDENTIAL_NOT_FINISHED;
    *ppszOptionalStatusText = nullptr;
    *pcpsiOptionalStatusIcon = CPSI_NONE;
    ZeroMemory(pcpcs, sizeof(*pcpcs));

    std::optional<PendingLogon> logon = TakePending();  // single use
    if (!logon) {
        *pcpsiOptionalStatusIcon = CPSI_WARNING;
        return SHStrDupW(kNotReadyText, ppszOptionalStatusText);
    }
    const HRESULT hr = BuildUnlockSerialization(*logon, scenario_, pcpcs);
    log::Write(L"credprov: GetSerialization, hr " + std::to_wstring(static_cast<long>(hr)));
    if (SUCCEEDED(hr)) {
        *pcpgsr = CPGSR_RETURN_CREDENTIAL_FINISHED;
    }
    return hr;
}

IFACEMETHODIMP Credential::ReportResult(NTSTATUS ntsStatus, NTSTATUS,
                                        PWSTR* ppszOptionalStatusText,
                                        CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon) {
    *ppszOptionalStatusText = nullptr;
    *pcpsiOptionalStatusIcon = CPSI_NONE;
    log::Write(L"credprov: ReportResult, status " + std::to_wstring(static_cast<long>(ntsStatus)));
    if (ntsStatus == 0) {
        return S_OK;
    }
    TakePending();  // drop anything left so we don't retry a bad password
    *pcpsiOptionalStatusIcon = CPSI_ERROR;
    return SHStrDupW(kFailedText, ppszOptionalStatusText);
}

}  // namespace tu
