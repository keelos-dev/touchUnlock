#pragma once
#include <windows.h>

#include <string>
#include <vector>

// Pairing over the network: the Mac finds this PC by a UDP broadcast, sends its
// public key, and the user at this PC accepts it in a dialog. See docs/protocol.md.
namespace tu::pairing {

// The code both sides show so the user can tell it is the same key: the first
// 4 bytes of SHA-256(public key) as a big-endian number, mod 1,000,000, written
// "123 456".
std::wstring Code(const std::vector<BYTE>& x963);

// What a paired Mac asks for by UDP: base64 of the first 8 bytes of
// SHA-256(public key).
std::string KeyId(const std::vector<BYTE>& x963);

// This computer's name, UTF-8.
std::string ComputerNameUtf8();

// UTF-8 to UTF-16 with control characters dropped, at most maxChars long.
std::wstring DisplayName(const std::string& utf8, size_t maxChars);

// True while a user is logged on at the console and that session is not locked.
// Pairing is only offered then: a dialog on a locked screen could be accepted
// by anyone standing in front of the PC.
bool ConsoleUnlocked();

// True while a user is logged on at the console and that session is locked: the
// only time an unlock is handed out (not at the boot sign-in screen).
bool ConsoleLocked();

enum class Answer { Accepted, Rejected, TimedOut, Unavailable };

// Asks the user at the console whether to pair with this Mac. Blocks until they
// answer, at most kDialogTimeoutSeconds.
Answer AskUser(const std::wstring& macName, const std::vector<BYTE>& x963);

inline constexpr DWORD kDialogTimeoutSeconds = 60;

}  // namespace tu::pairing
