#pragma once
#include <string>

namespace tu::log {

// Log file name under %ProgramData%\touchUnlock (default "service.log").
void SetFileName(const wchar_t* fileName);

// Also echo log lines to the console (used by the `run` debug mode).
void EnableConsole();

// Appends a timestamped line to %ProgramData%\touchUnlock\<file name>.
// Never log passwords.
void Write(const std::wstring& message);

}  // namespace tu::log
