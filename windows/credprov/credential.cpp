#include "credential.h"

#include <shlwapi.h>

#include "kerb_logon.h"
#include "log.h"

namespace tu {
namespace {

constexpr wchar_t kLabelText[] = L"Touch ID (Mac)";
constexpr wchar_t kStatusText[] = L"在 Mac 上按 Touch ID 解锁";
constexpr wchar_t kNotReadyText[] = L"尚未收到 Mac 的 Touch ID 解锁请求。";
constexpr wchar_t kFailedText[] =
    L"Touch ID 解锁失败：Windows 密码可能已更改，请重新运行 TouchUnlockService set-credential。";

}  // namespace

Credential::Credential(CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario) : scenario_(scenario) { DllAddRef(); }
Credential::~Credential() { DllRelease(); }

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
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ICredentialProviderCredential)) {
        *ppv = static_cast<ICredentialProviderCredential*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

IFACEMETHODIMP Credential::Advise(ICredentialProviderCredentialEvents*) { return S_OK; }
IFACEMETHODIMP Credential::UnAdvise() { return S_OK; }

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
    *pcpfs = CPFS_DISPLAY_IN_BOTH;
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
    case kFieldStatus:
        return SHStrDupW(kStatusText, ppsz);
    default:
        *ppsz = nullptr;
        return E_INVALIDARG;
    }
}

IFACEMETHODIMP Credential::GetBitmapValue(DWORD, HBITMAP*) { return E_NOTIMPL; }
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
