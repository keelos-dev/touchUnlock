#pragma once
#include <string>

namespace tu::log {

// Also echo log lines to the console (used by the `run` debug mode).
void EnableConsole();

// Appends a timestamped line to %ProgramData%\touchUnlock\service.log.
// Never log passwords.
void Write(const std::wstring& message);

}  // namespace tu::log
