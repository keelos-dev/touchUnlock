#pragma once
#include <windows.h>

#include <string>

// Installs touchUnlock from the payload embedded in this executable:
//   %ProgramFiles%\touchUnlock\{TouchUnlock.exe, TouchUnlockService.exe, TouchUnlockCredProv.dll}
// plus the credential provider registration, the service, two firewall rules
// (local subnet only), a Start menu shortcut and an "Apps & features" entry.
namespace tu::installer {

enum class ServiceState { NotInstalled, Stopped, Running, Changing };

ServiceState QueryService();

std::wstring InstallDir();
std::wstring InstalledAppPath();  // InstallDir() + TouchUnlock.exe

// The version recorded at install time; empty when not installed.
std::wstring InstalledVersion();

// Both return false with a user-facing message in *error.
bool Install(std::wstring* error);
bool Uninstall(std::wstring* error);

}  // namespace tu::installer
