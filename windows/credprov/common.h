#pragma once
#include <windows.h>

#include <string>

namespace tu {

// {7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47} — must match kProviderClsidString in windows/common/protocol.h.
inline constexpr CLSID kProviderClsid = {
    0x7c3b5e2a, 0x9f4d, 0x4c61, {0x8a, 0x2e, 0x3d, 0x5b, 0x1f, 0x0c, 0x9e, 0x47}};

// DLL reference count for DllCanUnloadNow.
void DllAddRef();
void DllRelease();

inline void WipeString(std::wstring& s) {
    if (!s.empty()) {
        SecureZeroMemory(s.data(), s.size() * sizeof(wchar_t));
    }
    s.clear();
}

// Credential received from the service. Password is wiped on destruction.
struct PendingLogon {
    std::wstring user;
    std::wstring domain;
    std::wstring password;

    PendingLogon() = default;
    PendingLogon(const PendingLogon&) = delete;
    PendingLogon& operator=(const PendingLogon&) = delete;
    PendingLogon(PendingLogon&&) = default;
    PendingLogon& operator=(PendingLogon&&) = default;
    ~PendingLogon() { WipeString(password); }
};

}  // namespace tu
