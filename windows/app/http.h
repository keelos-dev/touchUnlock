#pragma once
#include <windows.h>

#include <optional>
#include <string>

namespace tu::http {

// HTTPS GET (redirects followed, https only). Returns the body, or nullopt with
// a user-facing message in *error.
std::optional<std::string> Get(const std::wstring& url, size_t maxBytes, DWORD timeoutMs,
                               std::wstring* error);

}  // namespace tu::http
