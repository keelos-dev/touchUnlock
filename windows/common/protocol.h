#pragma once
// Constants shared by TouchUnlockService and TouchUnlockCredProv.

#include <windows.h>

namespace tu {

// Named pipe the service uses to talk to the credential provider.
// DACL allows SYSTEM only (LogonUI.exe runs as SYSTEM).
//
// One pipe message (UTF-16LE) is a kind character, then NUL-terminated fields:
//   kPipeCredential  user L'\0' domain L'\0' password L'\0'
//   kPipeStatus      code L'\0'                 (one of kStatus*, shown on the lock screen)
inline constexpr wchar_t kPipeName[] = L"\\\\.\\pipe\\touchUnlock";
inline constexpr wchar_t kPipeCredential = L'C';
inline constexpr wchar_t kPipeStatus = L'S';

// Status codes, in the order they usually happen.
inline constexpr wchar_t kStatusNotPaired[] = L"not-paired";        // wake: no Mac paired
inline constexpr wchar_t kStatusNoCredential[] = L"no-credential";  // wake: no password saved
inline constexpr wchar_t kStatusNoNetwork[] = L"no-network";        // wake: nothing to broadcast on
inline constexpr wchar_t kStatusWakeSent[] = L"wake-sent";          // TU1 WAKE broadcast
inline constexpr wchar_t kStatusMacSilent[] = L"mac-silent";        // no Mac connected after the wake
inline constexpr wchar_t kStatusMacAsking[] = L"mac-asking";        // nonce sent: Touch ID is up on the Mac
inline constexpr wchar_t kStatusMacCancelled[] = L"mac-cancelled";  // no signature came back
inline constexpr wchar_t kStatusBadSignature[] = L"bad-signature";  // signed with another key

// Upper bound for one pipe message in bytes.
inline constexpr DWORD kPipeMaxMessageBytes = 4096;

// Credential provider CLSID; must match kProviderClsid in windows/credprov/common.h.
inline constexpr wchar_t kProviderClsidString[] = L"{7C3B5E2A-9F4D-4C61-8A2E-3D5B1F0C9E47}";

inline constexpr wchar_t kServiceName[] = L"TouchUnlock";
inline constexpr unsigned short kTcpPort = 47823;  // TCP unlock/pairing, UDP discovery
inline constexpr unsigned short kWakePort = 47824;  // UDP "TU1 WAKE" to the Mac

// Signalled by the provider (in LogonUI) when there is input on the lock screen;
// the service then broadcasts TU1 WAKE. Created by the service, SYSTEM-only DACL.
inline constexpr wchar_t kWakeEventName[] = L"Global\\touchUnlockWake";

}  // namespace tu
