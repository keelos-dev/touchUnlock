#include "pairing.h"

#include <wtsapi32.h>

#include <cwchar>

#include "crypto.h"
#include "log.h"

namespace tu::pairing {
namespace {

constexpr DWORD kNoSession = 0xFFFFFFFF;

// The console session when a user is logged on there and its lock state is
// wantedFlags (WTS_SESSIONSTATE_UNLOCK or WTS_SESSIONSTATE_LOCK), else kNoSession.
DWORD ConsoleSessionIn(LONG wantedFlags) {
    const DWORD session = WTSGetActiveConsoleSessionId();
    if (session == kNoSession) {
        return kNoSession;
    }
    LPWSTR buffer = nullptr;
    DWORD bytes = 0;
    if (!WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, session, WTSSessionInfoEx, &buffer,
                                     &bytes)) {
        return kNoSession;
    }
    bool matches = false;
    if (bytes >= sizeof(WTSINFOEXW)) {
        const auto* info = reinterpret_cast<const WTSINFOEXW*>(buffer);
        if (info->Level == 1) {
            const WTSINFOEX_LEVEL1_W& level1 = info->Data.WTSInfoExLevel1;
            // A locked console session may report WTSActive or WTSConnected.
            const bool attached = level1.SessionState == WTSActive || level1.SessionState == WTSConnected;
            matches = attached && level1.SessionFlags == wantedFlags && level1.UserName[0] != L'\0';
        }
    }
    WTSFreeMemory(buffer);
    return matches ? session : kNoSession;
}

DWORD UnlockedConsoleSession() { return ConsoleSessionIn(WTS_SESSIONSTATE_UNLOCK); }

}  // namespace

std::wstring Code(const std::vector<BYTE>& x963) {
    const std::vector<BYTE> hash = crypto::Sha256(x963);
    if (hash.size() < 4) {
        return L"";
    }
    const unsigned long value =
        ((static_cast<unsigned long>(hash[0]) << 24) | (static_cast<unsigned long>(hash[1]) << 16) |
         (static_cast<unsigned long>(hash[2]) << 8) | static_cast<unsigned long>(hash[3])) %
        1000000UL;
    wchar_t text[16];
    swprintf_s(text, L"%03lu %03lu", value / 1000, value % 1000);
    return text;
}

std::string KeyId(const std::vector<BYTE>& x963) {
    const std::vector<BYTE> hash = crypto::Sha256(x963);
    if (hash.size() < 8) {
        return "";
    }
    return crypto::Base64Encode(std::vector<BYTE>(hash.begin(), hash.begin() + 8));
}

std::string ComputerNameUtf8() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    if (!GetComputerNameW(name, &size)) {
        return "Windows";
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, name, static_cast<int>(size), nullptr, 0,
                                          nullptr, nullptr);
    if (bytes <= 0) {
        return "Windows";
    }
    std::string utf8(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, name, static_cast<int>(size), utf8.data(), bytes, nullptr,
                        nullptr);
    return utf8;
}

std::wstring DisplayName(const std::string& utf8, size_t maxChars) {
    if (utf8.empty()) {
        return L"";
    }
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(),
                                          static_cast<int>(utf8.size()), nullptr, 0);
    if (chars <= 0) {
        return L"";
    }
    std::wstring wide(static_cast<size_t>(chars), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()),
                        wide.data(), chars);
    std::wstring name;
    for (const wchar_t c : wide) {
        if (c >= 0x20 && c != 0x7F && name.size() < maxChars) {
            name.push_back(c);
        }
    }
    return name;
}

bool ConsoleUnlocked() { return UnlockedConsoleSession() != kNoSession; }

bool ConsoleLocked() { return ConsoleSessionIn(WTS_SESSIONSTATE_LOCK) != kNoSession; }

Answer AskUser(const std::wstring& macName, const std::vector<BYTE>& x963) {
    const DWORD session = UnlockedConsoleSession();
    if (session == kNoSession) {
        return Answer::Unavailable;
    }
    std::wstring title = L"touchUnlock";
    const std::wstring code = Code(x963);
    std::wstring message =
        L"允许这台 Mac 用 Touch ID 解锁这台电脑吗？\n"
        L"Allow this Mac to unlock this PC with Touch ID?\n\n"
        L"Mac:  " + macName + L"\n"
        L"配对码 / Code:  " + code + L"\n\n"
        L"配对码要和 Mac 上显示的一样。不是你自己发起的就点「取消」。\n"
        L"The code must match the one shown on the Mac. Cancel if you did not start this.";
    DWORD response = 0;
    // Cancel is the default button: Enter pressed by accident does not pair.
    const DWORD style = MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2 | MB_SETFOREGROUND | MB_TOPMOST;
    if (!WTSSendMessageW(WTS_CURRENT_SERVER_HANDLE, session, title.data(),
                         static_cast<DWORD>(title.size() * sizeof(wchar_t)), message.data(),
                         static_cast<DWORD>(message.size() * sizeof(wchar_t)), style,
                         kDialogTimeoutSeconds, &response, TRUE)) {
        log::Write(L"pairing: WTSSendMessage failed, error " + std::to_wstring(GetLastError()));
        return Answer::Unavailable;
    }
    if (response == IDOK) {
        // Locked or logged off while the dialog was up: not an answer from the user's desktop.
        return ConsoleUnlocked() ? Answer::Accepted : Answer::Unavailable;
    }
    return response == IDTIMEOUT ? Answer::TimedOut : Answer::Rejected;
}

}  // namespace tu::pairing
