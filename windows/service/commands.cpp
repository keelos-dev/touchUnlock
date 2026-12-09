#include "commands.h"

#include <windows.h>

#include <cstdio>
#include <string>

#include "config.h"
#include "crypto.h"

namespace tu::commands {
namespace {

constexpr DWORD kMaxPasswordChars = 256;

std::string Narrow(const wchar_t* s) {
    std::string out;
    for (; *s != L'\0'; ++s) {
        if (*s > 0x7F) {
            return "";  // base64 is ASCII only
        }
        out.push_back(static_cast<char>(*s));
    }
    return out;
}

// Reads a line from the console without echo. Empty on failure.
std::wstring ReadPassword(const wchar_t* prompt) {
    fwprintf(stdout, L"%s", prompt);
    fflush(stdout);
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(in, &mode)) {
        return L"";
    }
    SetConsoleMode(in, mode & ~ENABLE_ECHO_INPUT);
    wchar_t buffer[kMaxPasswordChars];
    DWORD read = 0;
    const BOOL ok = ReadConsoleW(in, buffer, kMaxPasswordChars, &read, nullptr);
    SetConsoleMode(in, mode);
    fwprintf(stdout, L"\n");

    std::wstring password;
    if (ok) {
        password.assign(buffer, read);
        while (!password.empty() && (password.back() == L'\r' || password.back() == L'\n')) {
            password.pop_back();
        }
    }
    SecureZeroMemory(buffer, sizeof(buffer));
    return password;
}

bool VerifyLocalLogon(const std::wstring& user, const std::wstring& password) {
    HANDLE token = nullptr;
    if (!LogonUserW(user.c_str(), L".", password.c_str(), LOGON32_LOGON_INTERACTIVE,
                    LOGON32_PROVIDER_DEFAULT, &token)) {
        fwprintf(stderr, L"Password check failed (error %lu). Only local accounts are supported.\n", GetLastError());
        return false;
    }
    CloseHandle(token);
    return true;
}

}  // namespace

int Pair(const wchar_t* base64PublicKey) {
    const auto key = crypto::Base64Decode(Narrow(base64PublicKey));
    if (!key || !crypto::IsValidP256PublicKey(*key)) {
        fwprintf(stderr, L"Invalid public key: expected base64 of a 65-byte P-256 key (X9.63).\n");
        return 1;
    }
    if (!config::SavePublicKey(*key)) {
        fwprintf(stderr, L"Failed to save the public key (run as administrator).\n");
        return 1;
    }
    fwprintf(stdout, L"Mac public key paired.\n");
    return 0;
}

int Unpair() {
    if (!config::ClearPublicKey()) {
        fwprintf(stderr, L"Failed to remove the public key (run as administrator).\n");
        return 1;
    }
    fwprintf(stdout, L"Mac unpaired. This PC answers the Mac app's search again while it is unlocked.\n");
    return 0;
}

int SetCredential(const wchar_t* user) {
    std::wstring password = ReadPassword(L"Windows password: ");
    if (password.empty()) {
        fwprintf(stderr, L"No password entered.\n");
        return 1;
    }
    const bool ok = VerifyLocalLogon(user, password) && config::SaveCredential(user, password);
    config::Wipe(password);
    if (!ok) {
        fwprintf(stderr, L"Save failed (run as administrator; the password must be correct for a local account).\n");
        return 1;
    }
    fwprintf(stdout, L"Credential saved for %s.\n", user);
    return 0;
}

int Status() {
    const bool paired = config::LoadPublicKey().has_value();
    const auto cred = config::LoadCredential();
    fwprintf(stdout, L"Mac public key: %s\n", paired ? L"paired" : L"not paired");
    fwprintf(stdout, L"Credential:     %s\n", cred ? (cred->domain + L"\\" + cred->user).c_str() : L"not set");
    return paired && cred ? 0 : 1;
}

int Clear() {
    if (!config::ClearAll()) {
        fwprintf(stderr, L"Clear failed (run as administrator).\n");
        return 1;
    }
    fwprintf(stdout, L"Public key and credential cleared.\n");
    return 0;
}

}  // namespace tu::commands
