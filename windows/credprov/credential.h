#pragma once
#include <windows.h>
#include <credentialprovider.h>

#include <mutex>
#include <optional>
#include <string>

#include "common.h"

namespace tu {

enum FieldId : DWORD {
    kFieldLogo = 0,  // icon in "Sign-in options"
    kFieldLabel,
    kFieldStatus,
    kFieldCount,
};

// The single "Touch ID" sign-in option. Holds the credential pushed by the service
// until LogonUI asks for it via GetSerialization. As a V2 credential it belongs to
// the stored user's tile instead of showing up as a user of its own.
class Credential final : public ICredentialProviderCredential2 {
public:
    explicit Credential(CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario);
    Credential(const Credential&) = delete;
    Credential& operator=(const Credential&) = delete;

    // Thread-safe; called from the pipe thread.
    void SetPending(PendingLogon&& logon);
    bool HasPending() const;

    // The hint under the option on the lock screen; thread-safe.
    void ShowStatus(const std::wstring& code);  // a kStatus* code from the service
    void ShowUnlocking();

    // IUnknown
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override;

    // ICredentialProviderCredential
    IFACEMETHODIMP Advise(ICredentialProviderCredentialEvents* pcpce) override;
    IFACEMETHODIMP UnAdvise() override;
    IFACEMETHODIMP SetSelected(BOOL* pbAutoLogon) override;
    IFACEMETHODIMP SetDeselected() override;
    IFACEMETHODIMP GetFieldState(DWORD dwFieldID, CREDENTIAL_PROVIDER_FIELD_STATE* pcpfs,
                                 CREDENTIAL_PROVIDER_FIELD_INTERACTIVE_STATE* pcpfis) override;
    IFACEMETHODIMP GetStringValue(DWORD dwFieldID, PWSTR* ppsz) override;
    IFACEMETHODIMP GetBitmapValue(DWORD dwFieldID, HBITMAP* phbmp) override;
    IFACEMETHODIMP GetCheckboxValue(DWORD dwFieldID, BOOL* pbChecked, PWSTR* ppszLabel) override;
    IFACEMETHODIMP GetSubmitButtonValue(DWORD dwFieldID, DWORD* pdwAdjacentTo) override;
    IFACEMETHODIMP GetComboBoxValueCount(DWORD dwFieldID, DWORD* pcItems,
                                         DWORD* pdwSelectedItem) override;
    IFACEMETHODIMP GetComboBoxValueAt(DWORD dwFieldID, DWORD dwItem, PWSTR* ppszItem) override;
    IFACEMETHODIMP SetStringValue(DWORD dwFieldID, PCWSTR psz) override;
    IFACEMETHODIMP SetCheckboxValue(DWORD dwFieldID, BOOL bChecked) override;
    IFACEMETHODIMP SetComboBoxSelectedValue(DWORD dwFieldID, DWORD dwSelectedItem) override;
    IFACEMETHODIMP CommandLinkClicked(DWORD dwFieldID) override;
    IFACEMETHODIMP GetSerialization(CREDENTIAL_PROVIDER_GET_SERIALIZATION_RESPONSE* pcpgsr,
                                    CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs,
                                    PWSTR* ppszOptionalStatusText,
                                    CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon) override;
    IFACEMETHODIMP ReportResult(NTSTATUS ntsStatus, NTSTATUS ntsSubstatus,
                                PWSTR* ppszOptionalStatusText,
                                CREDENTIAL_PROVIDER_STATUS_ICON* pcpsiOptionalStatusIcon) override;

    // ICredentialProviderCredential2
    IFACEMETHODIMP GetUserSid(PWSTR* sid) override;

private:
    ~Credential();
    std::optional<PendingLogon> TakePending();
    void SetStatusText(const std::wstring& text);

    LONG refs_ = 1;
    const CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario_;
    mutable std::mutex mutex_;
    std::optional<PendingLogon> pending_;
    std::wstring statusText_;
    ICredentialProviderCredentialEvents* events_ = nullptr;  // between Advise and UnAdvise
};

}  // namespace tu
