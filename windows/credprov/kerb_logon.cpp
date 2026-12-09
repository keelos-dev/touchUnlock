// Packing logic follows Microsoft's Windows-classic-samples CredentialProvider helpers.
#include "kerb_logon.h"

#include <ntsecapi.h>
#define SECURITY_WIN32
#include <security.h>
#include <wincred.h>

#include <vector>

namespace tu {
namespace {

// Encrypts the password with CredProtect (as LogonUI expects for unlock).
HRESULT ProtectPassword(const std::wstring& password, std::wstring* protectedOut) {
    if (password.empty()) {
        *protectedOut = L"";
        return S_OK;
    }
    std::vector<wchar_t> input(password.begin(), password.end());
    input.push_back(L'\0');
    DWORD cch = 0;
    CredProtectW(FALSE, input.data(), static_cast<DWORD>(input.size()), nullptr, &cch, nullptr);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || cch == 0) {
        SecureZeroMemory(input.data(), input.size() * sizeof(wchar_t));
        return HRESULT_FROM_WIN32(GetLastError());
    }
    std::vector<wchar_t> output(cch);
    const BOOL ok = CredProtectW(FALSE, input.data(), static_cast<DWORD>(input.size()),
                                 output.data(), &cch, nullptr);
    const DWORD err = GetLastError();
    SecureZeroMemory(input.data(), input.size() * sizeof(wchar_t));
    if (!ok) {
        return HRESULT_FROM_WIN32(err);
    }
    protectedOut->assign(output.data());
    SecureZeroMemory(output.data(), output.size() * sizeof(wchar_t));
    return S_OK;
}

HRESULT LookupNegotiatePackage(ULONG* package) {
    HANDLE lsa = nullptr;
    NTSTATUS status = LsaConnectUntrusted(&lsa);
    if (status != 0) {
        return HRESULT_FROM_NT(status);
    }
    char name[] = NEGOSSP_NAME_A;
    LSA_STRING lsaName;
    lsaName.Buffer = name;
    lsaName.Length = static_cast<USHORT>(strlen(name));
    lsaName.MaximumLength = static_cast<USHORT>(lsaName.Length + 1);
    status = LsaLookupAuthenticationPackage(lsa, &lsaName, package);
    LsaDeregisterLogonProcess(lsa);
    return status == 0 ? S_OK : HRESULT_FROM_NT(status);
}

// Copies s into the packed buffer at *offset and points `dest` at it (relative offset).
void PackString(const std::wstring& s, BYTE* base, size_t* offset, UNICODE_STRING* dest) {
    const USHORT bytes = static_cast<USHORT>(s.size() * sizeof(wchar_t));
    memcpy(base + *offset, s.data(), bytes);
    dest->Length = bytes;
    dest->MaximumLength = bytes;
    dest->Buffer = reinterpret_cast<PWSTR>(*offset);  // offset from buffer start
    *offset += bytes;
}

}  // namespace

HRESULT BuildUnlockSerialization(const PendingLogon& logon, CREDENTIAL_PROVIDER_USAGE_SCENARIO scenario,
                                 CREDENTIAL_PROVIDER_CREDENTIAL_SERIALIZATION* pcpcs) {
    std::wstring password;
    HRESULT hr = ProtectPassword(logon.password, &password);
    if (FAILED(hr)) {
        return hr;
    }
    ULONG package = 0;
    hr = LookupNegotiatePackage(&package);
    if (FAILED(hr)) {
        WipeString(password);
        return hr;
    }

    const size_t stringBytes =
        (logon.domain.size() + logon.user.size() + password.size()) * sizeof(wchar_t);
    const size_t total = sizeof(KERB_INTERACTIVE_UNLOCK_LOGON) + stringBytes;
    if (stringBytes > USHRT_MAX) {
        WipeString(password);
        return E_INVALIDARG;
    }
    auto* buffer = static_cast<BYTE*>(CoTaskMemAlloc(total));
    if (buffer == nullptr) {
        WipeString(password);
        return E_OUTOFMEMORY;
    }
    ZeroMemory(buffer, total);
    auto* unlock = reinterpret_cast<KERB_INTERACTIVE_UNLOCK_LOGON*>(buffer);
    unlock->Logon.MessageType =
        scenario == CPUS_UNLOCK_WORKSTATION ? KerbWorkstationUnlockLogon : KerbInteractiveLogon;
    size_t offset = sizeof(KERB_INTERACTIVE_UNLOCK_LOGON);
    PackString(logon.domain, buffer, &offset, &unlock->Logon.LogonDomainName);
    PackString(logon.user, buffer, &offset, &unlock->Logon.UserName);
    PackString(password, buffer, &offset, &unlock->Logon.Password);
    WipeString(password);

    pcpcs->ulAuthenticationPackage = package;
    pcpcs->clsidCredentialProvider = kProviderClsid;
    pcpcs->rgbSerialization = buffer;
    pcpcs->cbSerialization = static_cast<ULONG>(total);
    return S_OK;
}

}  // namespace tu
