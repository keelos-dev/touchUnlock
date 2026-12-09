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

// Removes the paired public key only (the stored password stays).
bool ClearPublicKey();

bool SaveCredential(const std::wstring& user, const std::wstring& password);
std::optional<Credential> LoadCredential();

// Removes the public key, user name and stored password.
bool ClearAll();

}  // namespace tu::config
