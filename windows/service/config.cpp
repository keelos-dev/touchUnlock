#include "config.h"

#include <ntsecapi.h>

#include "log.h"

namespace tu::config {
namespace {

constexpr wchar_t kRegKey[] = L"SOFTWARE\\touchUnlock";
constexpr wchar_t kValuePublicKey[] = L"PublicKey";
constexpr wchar_t kValueUser[] = L"User";
constexpr wchar_t kValueMacName[] = L"MacName";
constexpr wchar_t kValueLastUnlock[] = L"LastUnlock";
// "L$" prefix: local-only LSA secret, readable by Administrators/SYSTEM only.
constexpr wchar_t kLsaSecretName[] = L"L$touchUnlock_Password";
constexpr size_t kP256X963Size = 65;

LSA_UNICODE_STRING ToLsaString(const std::wstring& s) {
    LSA_UNICODE_STRING u;
    u.Buffer = const_cast<PWSTR>(s.c_str());
    u.Length = static_cast<USHORT>(s.size() * sizeof(wchar_t));
    u.MaximumLength = static_cast<USHORT>(u.Length + sizeof(wchar_t));
    return u;
}

LSA_HANDLE OpenPolicy(ACCESS_MASK access) {
    LSA_OBJECT_ATTRIBUTES attrs{};
    LSA_HANDLE policy = nullptr;
    NTSTATUS status = LsaOpenPolicy(nullptr, &attrs, access, &policy);
    if (status != 0) {
        log::Write(L"LsaOpenPolicy failed, error " + std::to_wstring(LsaNtStatusToWinError(status)));
        return nullptr;
    }
    return policy;
}

// value == nullptr deletes the secret.
bool StoreSecret(const std::wstring* value) {
    LSA_HANDLE policy = OpenPolicy(POLICY_CREATE_SECRET);
    if (policy == nullptr) {
        return false;
    }
    const std::wstring name = kLsaSecretName;
    LSA_UNICODE_STRING lsaName = ToLsaString(name);
    LSA_UNICODE_STRING lsaValue{};
    if (value != nullptr) {
        lsaValue = ToLsaString(*value);
    }
    NTSTATUS status = LsaStorePrivateData(policy, &lsaName, value != nullptr ? &lsaValue : nullptr);
    LsaClose(policy);
    const ULONG err = LsaNtStatusToWinError(status);
    if (status != 0 && !(value == nullptr && err == ERROR_FILE_NOT_FOUND)) {
        log::Write(L"LsaStorePrivateData failed, error " + std::to_wstring(err));
        return false;
    }
    return true;
}

std::optional<std::wstring> RetrieveSecret() {
    LSA_HANDLE policy = OpenPolicy(POLICY_GET_PRIVATE_INFORMATION);
    if (policy == nullptr) {
        return std::nullopt;
    }
    const std::wstring name = kLsaSecretName;
    LSA_UNICODE_STRING lsaName = ToLsaString(name);
    PLSA_UNICODE_STRING data = nullptr;
    NTSTATUS status = LsaRetrievePrivateData(policy, &lsaName, &data);
    LsaClose(policy);
    if (status != 0 || data == nullptr) {
        log::Write(L"LsaRetrievePrivateData failed, error " +
                   std::to_wstring(LsaNtStatusToWinError(status)));
        return std::nullopt;
    }
    std::wstring value(data->Buffer, data->Length / sizeof(wchar_t));
    SecureZeroMemory(data->Buffer, data->Length);
    LsaFreeMemory(data);
    return value;
}

bool SetRegValue(const wchar_t* name, DWORD type, const void* data, DWORD size) {
    HKEY key = nullptr;
    LSTATUS rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kRegKey, 0, nullptr, 0, KEY_SET_VALUE,
                                 nullptr, &key, nullptr);
    if (rc != ERROR_SUCCESS) {
        log::Write(L"RegCreateKeyEx failed, error " + std::to_wstring(rc));
        return false;
    }
    rc = RegSetValueExW(key, name, 0, type, static_cast<const BYTE*>(data), size);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        log::Write(L"RegSetValueEx failed, error " + std::to_wstring(rc));
        return false;
    }
    return true;
}

std::optional<std::vector<BYTE>> GetRegValue(const wchar_t* name, DWORD flags) {
    DWORD size = 0;
    LSTATUS rc = RegGetValueW(HKEY_LOCAL_MACHINE, kRegKey, name, flags, nullptr, nullptr, &size);
    if (rc != ERROR_SUCCESS || size == 0) {
        return std::nullopt;
    }
    std::vector<BYTE> data(size);
    rc = RegGetValueW(HKEY_LOCAL_MACHINE, kRegKey, name, flags, nullptr, data.data(), &size);
    if (rc != ERROR_SUCCESS) {
        return std::nullopt;
    }
    data.resize(size);
    return data;
}

std::wstring ComputerName() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = ARRAYSIZE(name);
    if (!GetComputerNameW(name, &size)) {
        return L".";
    }
    return std::wstring(name, size);
}

}  // namespace

Credential::~Credential() { Wipe(password); }

void Wipe(std::wstring& secret) {
    if (!secret.empty()) {
        SecureZeroMemory(secret.data(), secret.size() * sizeof(wchar_t));
    }
    secret.clear();
}

bool SavePublicKey(const std::vector<BYTE>& x963) {
    if (x963.size() != kP256X963Size || x963[0] != 0x04) {
        return false;
    }
    return SetRegValue(kValuePublicKey, REG_BINARY, x963.data(), static_cast<DWORD>(x963.size()));
}

std::optional<std::vector<BYTE>> LoadPublicKey() {
    auto data = GetRegValue(kValuePublicKey, RRF_RT_REG_BINARY);
    if (!data || data->size() != kP256X963Size) {
        return std::nullopt;
    }
    return data;
}

bool ClearPublicKey() {
    RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, kRegKey, kValueMacName);  // display only
    RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, kRegKey, kValueLastUnlock);
    const LSTATUS rc = RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, kRegKey, kValuePublicKey);
    return rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
}

bool SaveMacName(const std::wstring& name) {
    const DWORD size = static_cast<DWORD>((name.size() + 1) * sizeof(wchar_t));
    return SetRegValue(kValueMacName, REG_SZ, name.c_str(), size);
}

std::optional<std::wstring> LoadMacName() {
    auto data = GetRegValue(kValueMacName, RRF_RT_REG_SZ);
    if (!data) {
        return std::nullopt;
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(data->data()));
}

void SaveLastUnlock() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t text[32];
    swprintf_s(text, L"%04u-%02u-%02u %02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    SetRegValue(kValueLastUnlock, REG_SZ, text, static_cast<DWORD>((wcslen(text) + 1) * sizeof(wchar_t)));
}

std::optional<std::wstring> LoadLastUnlock() {
    auto data = GetRegValue(kValueLastUnlock, RRF_RT_REG_SZ);
    if (!data) {
        return std::nullopt;
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(data->data()));
}

std::optional<std::wstring> LoadUser() {
    auto data = GetRegValue(kValueUser, RRF_RT_REG_SZ);
    if (!data) {
        return std::nullopt;
    }
    return std::wstring(reinterpret_cast<const wchar_t*>(data->data()));
}

DWORD VerifyLocalLogon(const std::wstring& user, const std::wstring& password) {
    HANDLE token = nullptr;
    if (!LogonUserW(user.c_str(), L".", password.c_str(), LOGON32_LOGON_INTERACTIVE,
                    LOGON32_PROVIDER_DEFAULT, &token)) {
        return GetLastError();
    }
    CloseHandle(token);
    return ERROR_SUCCESS;
}

bool SaveCredential(const std::wstring& user, const std::wstring& password) {
    const DWORD size = static_cast<DWORD>((user.size() + 1) * sizeof(wchar_t));
    if (!SetRegValue(kValueUser, REG_SZ, user.c_str(), size)) {
        return false;
    }
    return StoreSecret(&password);
}

std::optional<Credential> LoadCredential() {
    auto userData = GetRegValue(kValueUser, RRF_RT_REG_SZ);
    if (!userData) {
        return std::nullopt;
    }
    auto password = RetrieveSecret();
    if (!password) {
        return std::nullopt;
    }
    Credential cred;
    cred.user = reinterpret_cast<const wchar_t*>(userData->data());
    cred.domain = ComputerName();
    cred.password = std::move(*password);
    Wipe(*password);
    return cred;
}

bool ClearAll() {
    LSTATUS rc = RegDeleteTreeW(HKEY_LOCAL_MACHINE, kRegKey);
    const bool regOk = rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND;
    if (!regOk) {
        log::Write(L"RegDeleteTree failed, error " + std::to_wstring(rc));
    }
    return StoreSecret(nullptr) && regOk;
}

}  // namespace tu::config
