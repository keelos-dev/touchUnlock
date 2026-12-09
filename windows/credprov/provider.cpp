#include "provider.h"

#include <shlguid.h>
#include <shlwapi.h>

#include <new>
#include <string>

#include "log.h"

namespace tu {
namespace {

struct FieldDescriptor {
    FieldId id;
    CREDENTIAL_PROVIDER_FIELD_TYPE type;
    const wchar_t* label;
    const GUID* guid;  // CPFG_* role, or nullptr
};

// The logo and label roles (ShlGuid.h, defined in guids.cpp) make this an entry in "Sign-in options".
const FieldDescriptor kFields[kFieldCount] = {
    {kFieldLogo, CPFT_TILE_IMAGE, L"Touch ID", &CPFG_CREDENTIAL_PROVIDER_LOGO},
    {kFieldLabel, CPFT_LARGE_TEXT, L"Touch ID (Mac)", &CPFG_CREDENTIAL_PROVIDER_LABEL},
    {kFieldStatus, CPFT_SMALL_TEXT, L"Status", nullptr},
};

}  // namespace

HRESULT Provider::Create(REFIID riid, void** ppv) {
    auto* provider = new (std::nothrow) Provider();
    if (provider == nullptr) {
        return E_OUTOFMEMORY;
    }
    const HRESULT hr = provider->QueryInterface(riid, ppv);
    provider->Release();
    return hr;
}

Provider::Provider() { DllAddRef(); }

Provider::~Provider() {
    log::Write(L"credprov: provider released");
    input_.Stop();
    pipe_.Stop();  // no more callbacks after this
    UnAdvise();
    if (credential_ != nullptr) {
        credential_->Release();
    }
    DllRelease();
}

IFACEMETHODIMP_(ULONG) Provider::AddRef() { return InterlockedIncrement(&refs_); }

IFACEMETHODIMP_(ULONG) Provider::Release() {
    const LONG refs = InterlockedDecrement(&refs_);
    if (refs == 0) {
        delete this;
    }
    return refs;
}

IFACEMETHODIMP Provider::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_POINTER;
    }
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ICredentialProvider)) {
        *ppv = static_cast<ICredentialProvider*>(this);
        AddRef();
        return S_OK;
    }
    if (riid == __uuidof(ICredentialProviderSetUserArray)) {
        *ppv = static_cast<ICredentialProviderSetUserArray*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

IFACEMETHODIMP Provider::SetUsageScenario(CREDENTIAL_PROVIDER_USAGE_SCENARIO cpus, DWORD) {
    // Windows 10 shows the lock screen as CPUS_LOGON; older Windows as CPUS_UNLOCK_WORKSTATION.
    // The service only hands out the credential while the console session is locked, so
    // CPUS_LOGON at boot (nobody signed in) never gets one.
    const bool used = cpus == CPUS_LOGON || cpus == CPUS_UNLOCK_WORKSTATION;
    log::Write(L"credprov: SetUsageScenario " + std::to_wstring(static_cast<int>(cpus)) +
               (used ? L"" : L" (not used)"));
    if (!used) {
        return E_NOTIMPL;  // CredUI, change password etc.
    }
    if (credential_ == nullptr) {
        credential_ = new (std::nothrow) Credential(cpus);
        if (credential_ == nullptr) {
            return E_OUTOFMEMORY;
        }
    }
    const bool started = pipe_.Start([this](PendingLogon&& logon) { OnLogonReceived(std::move(logon)); },
                                     [this](const std::wstring& code) { credential_->ShowStatus(code); });
    if (!input_.Start()) {
        log::Write(L"credprov: input watcher not started; the Mac will not be woken");
    }
    return started ? S_OK : E_FAIL;
}

IFACEMETHODIMP Provider::SetSerialization(const CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION*) {
    return E_NOTIMPL;
}

IFACEMETHODIMP Provider::Advise(ICredentialProviderEvents* pcpe, UINT_PTR upAdviseContext) {
    std::lock_guard lock(eventsMutex_);
    if (events_ != nullptr) {
        events_->Release();
    }
    events_ = pcpe;
    if (events_ != nullptr) {
        events_->AddRef();
    }
    adviseContext_ = upAdviseContext;
    return S_OK;
}

IFACEMETHODIMP Provider::UnAdvise() {
    std::lock_guard lock(eventsMutex_);
    if (events_ != nullptr) {
        events_->Release();
        events_ = nullptr;
    }
    adviseContext_ = 0;
    return S_OK;
}

IFACEMETHODIMP Provider::GetFieldDescriptorCount(DWORD* pdwCount) {
    *pdwCount = kFieldCount;
    return S_OK;
}

IFACEMETHODIMP Provider::GetFieldDescriptorAt(DWORD dwIndex,
                                              CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR** ppcpfd) {
    if (dwIndex >= kFieldCount || ppcpfd == nullptr) {
        return E_INVALIDARG;
    }
    auto* fd = static_cast<CREDENTIAL_PROVIDER_FIELD_DESCRIPTOR*>(CoTaskMemAlloc(sizeof(**ppcpfd)));
    if (fd == nullptr) {
        return E_OUTOFMEMORY;
    }
    ZeroMemory(fd, sizeof(*fd));
    fd->dwFieldID = kFields[dwIndex].id;
    fd->cpft = kFields[dwIndex].type;
    if (kFields[dwIndex].guid != nullptr) {
        fd->guidFieldType = *kFields[dwIndex].guid;
    }
    const HRESULT hr = SHStrDupW(kFields[dwIndex].label, &fd->pszLabel);
    if (FAILED(hr)) {
        CoTaskMemFree(fd);
        return hr;
    }
    *ppcpfd = fd;
    return S_OK;
}

IFACEMETHODIMP Provider::GetCredentialCount(DWORD* pdwCount, DWORD* pdwDefault,
                                            BOOL* pbAutoLogonWithDefault) {
    const bool ready = credential_ != nullptr && credential_->HasPending();
    if (ready) {
        log::Write(L"credprov: GetCredentialCount, auto-logon with the Touch ID credential");
    }
    *pdwCount = credential_ != nullptr ? 1 : 0;
    *pdwDefault = ready ? 0 : CREDENTIAL_PROVIDER_NO_DEFAULT;
    *pbAutoLogonWithDefault = ready ? TRUE : FALSE;
    return S_OK;
}

IFACEMETHODIMP Provider::GetCredentialAt(DWORD dwIndex, ICredentialProviderCredential** ppcpc) {
    if (dwIndex != 0 || ppcpc == nullptr || credential_ == nullptr) {
        return E_INVALIDARG;
    }
    return credential_->QueryInterface(__uuidof(ICredentialProviderCredential),
                                       reinterpret_cast<void**>(ppcpc));
}

IFACEMETHODIMP Provider::SetUserArray(ICredentialProviderUserArray*) {
    return S_OK;  // the credential names its user itself (GetUserSid)
}

void Provider::OnLogonReceived(PendingLogon&& logon) {
    log::Write(L"credprov: credential received for " + logon.domain + L"\\" + logon.user);
    credential_->ShowUnlocking();
    credential_->SetPending(std::move(logon));

    ICredentialProviderEvents* events = nullptr;
    UINT_PTR context = 0;
    {
        std::lock_guard lock(eventsMutex_);
        events = events_;
        context = adviseContext_;
        if (events != nullptr) {
            events->AddRef();
        }
    }
    if (events == nullptr) {
        log::Write(L"credprov: no Advise yet, credential kept for GetCredentialCount");
    }
    if (events != nullptr) {
        events->CredentialsChanged(context);  // LogonUI re-queries GetCredentialCount
        events->Release();
    }
}

}  // namespace tu
