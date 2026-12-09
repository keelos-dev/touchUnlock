#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace tu::config {

// Local account credential used for unlocking.
// The password is kept in LSA private data; everything else in
// HKLM\SOFTWARE\touchUnlock.
struct Credential {
    std::wstring user;
    std::wstring domain;    // computer name (local accounts only)
    std::wstring password;  // wipe with Wipe() after use

    Credential() = default;
    Credential(const Credential&) = delete;
    Credential& operator=(const Credential&) = delete;
    Credential(Credential&&) = default;
    Credential& operator=(Credential&&) = default;
    ~Credential();
};

void Wipe(std::wstring& secret);

// Paired Mac public key: X9.63 uncompressed P-256 point (65 bytes).
bool SavePublicKey(const std::vector<BYTE>& x963);
std::optional<std::vector<BYTE>> LoadPublicKey();

// Removes the paired public key (and its Mac name) only; the stored password stays.
bool ClearPublicKey();

// Name of the paired Mac as shown in the pairing dialog (display only).
bool SaveMacName(const std::wstring& name);
std::optional<std::wstring> LoadMacName();

// When the paired Mac last unlocked this PC (local time "YYYY-MM-DD HH:MM"), for the window.
void SaveLastUnlock();
std::optional<std::wstring> LoadLastUnlock();

// The stored user name, without touching the password.
std::optional<std::wstring> LoadUser();

// Checks a local account password with LogonUser: ERROR_SUCCESS or the Win32 error.
DWORD VerifyLocalLogon(const std::wstring& user, const std::wstring& password);

bool SaveCredential(const std::wstring& user, const std::wstring& password);
std::optional<Credential> LoadCredential();

// Removes the public key, user name and stored password.
bool ClearAll();

}  // namespace tu::config
