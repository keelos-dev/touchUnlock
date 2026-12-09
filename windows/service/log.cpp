#include "log.h"

#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <mutex>

namespace tu::log {
namespace {

std::mutex g_mutex;
bool g_console = false;
std::wstring g_fileName = L"service.log";

std::wstring LogDirectory() {
    PWSTR programData = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramData, 0, nullptr, &programData))) {
        return L"";
    }
    std::wstring dir = std::wstring(programData) + L"\\touchUnlock";
    CoTaskMemFree(programData);
    CreateDirectoryW(dir.c_str(), nullptr);  // ok if it already exists
    return dir;
}

}  // namespace

void SetFileName(const wchar_t* fileName) {
    std::lock_guard lock(g_mutex);
    g_fileName = fileName;
}

void EnableConsole() {
    std::lock_guard lock(g_mutex);
    g_console = true;
}

void Write(const std::wstring& message) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[32];
    swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u:%02u ", t.wYear, t.wMonth, t.wDay, t.wHour,
               t.wMinute, t.wSecond);
    const std::wstring line = stamp + message + L"\n";

    std::lock_guard lock(g_mutex);
    OutputDebugStringW(line.c_str());
    if (g_console) {
        fwprintf(stdout, L"%s", line.c_str());
        fflush(stdout);
    }

    static const std::wstring dir = LogDirectory();
    if (dir.empty()) {
        return;
    }
    const std::wstring path = dir + L"\\" + g_fileName;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"a, ccs=UTF-8") == 0 && f != nullptr) {
        fwprintf(f, L"%s", line.c_str());
        fclose(f);
    }
}

}  // namespace tu::log
