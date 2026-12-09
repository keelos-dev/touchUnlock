#pragma once
#include <windows.h>
#include <credentialprovider.h>

#include <mutex>

#include "common.h"
#include "credential.h"
#include "input_watch.h"
#include "pipe_client.h"

namespace tu {

// Credential provider for the lock screen (CPUS_LOGON on Windows 10, CPUS_UNLOCK_WORKSTATION before). When the
// service pushes a credential, it raises CredentialsChanged and reports
// auto-logon so LogonUI serializes our tile immediately.
class Provider final : public ICredentialProvider, public ICredentialProviderSetUserArray {
public:
    static HRESULT Create(REFIID riid, void** ppv);

    Provider(const Provider&) = delete;
    Provider& operator=(const Provider&) = delete;

    // IUnknown
    IFACEMETHODIMP_(ULONG) AddRef() override;
    IFACEMETHODIMP_(ULONG) Release() override;
    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override;

    // ICredentialProvider
    IFACEMETHODIMP SetUsageScenario(CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus, DWORD dwFlags) override;
    IFACEMETHODIMP SetSerialization(const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs) override;
    IFACEMETHODIMP Advise(ICredentialProviderEvents* pcpe, UINT_PTR upAdviseContext) override;
    IFACEMETHODIMP UnAdvise() override;
    IFACEMETHODIMP GetFieldDescriptorCount(DWORD* pdwCount) override;
    IFACEMETHODIMP GetFieldDescriptorAt(DWORD dwIndex,
                                        CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR** ppcpfd) override;
    IFACEMETHODIMP GetCredentialCount(DWORD* pdwCount, DWORD* pdwDefault,
                                      BOOL* pbAutoLogonWithDefault) override;
    IFACEMETHODIMP GetCredentialAt(DWORD dwIndex, ICredentialProviderCredential** ppcpc) override;

    // ICredentialProviderSetUserArray (LogonUI asks V2 credentials for their user)
    IFACEMETHODIMP SetUserArray(ICredentialProviderUserArray* users) override;

private:
    Provider();
    ~Provider();
    void OnLogonReceived(PendingLogon&& logon);  // pipe thread

    LONG refs_ = 1;
    Credential* credential_ = nullptr;
    PipeClient pipe_;
    InputWatcher input_;

    std::mutex eventsMutex_;
    ICredentialProviderEvents* events_ = nullptr;
    UINT_PTR adviseContext_ = 0;
};

}  // namespace tu
