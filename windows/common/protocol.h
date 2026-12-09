#pragma once
// Constants shared by TouchUnlockService and TouchUnlockCredProv.

#include <windows.h>

namespace tu {

// Named pipe the service uses to hand credentials to the credential provider.
// DACL allows SYSTEM only (LogonUI.exe runs as SYSTEM).
//
// Message format (one pipe message, UTF-16LE):
//   user L'\0' domain L'\0' password L'\0'
inline constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\touchUnlock";

// Upper bound for one pipe message in bytes.
inline constexpr DWORD kPipeMaxMessageBytes = 4096;

}  // namespace tu
