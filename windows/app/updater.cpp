#include "updater.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <cwchar>
#include <utility>
#include <vector>

#include "crypto.h"
#include "http.h"
#include "installer.h"
#include "log.h"
#include "version.h"

namespace tu::updater {
namespace {

using winrt::Windows::Data::Json::JsonArray;
using winrt::Windows::Data::Json::JsonObject;
using winrt::Windows::Data::Json::JsonValueType;

constexpr wchar_t kReleasesUrl[] =
    L"https://api.github.com/repos/keelos-dev/touchUnlock/releases?per_page=30";
constexpr wchar_t kAssetPrefix[] = L"touchunlock-";
constexpr wchar_t kAssetSuffix[] = L"-windows-x64.exe";
constexpr wchar_t kDigestPrefix[] = L"sha256:";
constexpr size_t kMaxListBytes = 4 * 1024 * 1024;
constexpr size_t kMaxExeBytes = 64 * 1024 * 1024;
constexpr DWORD kListTimeoutMs = 15000;
constexpr DWORD kDownloadTimeoutMs = 60000;
constexpr size_t kStampLength = 16;  // 20261209T061021Z

bool EndsWith(const std::wstring& s, const std::wstring& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// The UTC time part of a version ("" for a dev build, which any release is newer than).
std::wstring Stamp(const std::wstring& version) {
    const size_t dash = version.rfind(L'-');
    if (dash == std::wstring::npos) {
        return L"";
    }
    std::wstring stamp = version.substr(dash + 1);
    if (stamp.size() != kStampLength || stamp[8] != L'T' || stamp.back() != L'Z') {
        return L"";
    }
    return stamp;
}

// "0.4" of "0.4-<commit>-<time>" or "0.4-dev" as (0, 4); (0, 0) when unreadable.
std::pair<int, int> MajorMinor(const std::wstring& version) {
    int major = 0;
    int minor = 0;
    if (swscanf_s(version.c_str(), L"%d.%d", &major, &minor) != 2) {
        return {0, 0};
    }
    return {major, minor};
}

// Newer = a higher major.minor, or the same one built later. A dev build ("0.4-dev",
// no time) is older than any release of its own major.minor and newer than older ones.
bool IsNewer(const std::wstring& candidate, const std::wstring& running) {
    const auto candidateVersion = MajorMinor(candidate);
    const auto runningVersion = MajorMinor(running);
    if (candidateVersion != runningVersion) {
        return candidateVersion > runningVersion;
    }
    return Stamp(candidate) > Stamp(running);
}

std::wstring UpdateDir() { return installer::InstallDir() + L"\\update"; }

std::string ToLowerAscii(std::wstring_view s) {
    std::string out;
    for (const wchar_t c : s) {
        out.push_back(static_cast<char>(c >= L'A' && c <= L'Z' ? c - L'A' + L'a' : c));
    }
    return out;
}

std::string Hex(const std::vector<BYTE>& bytes) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (const BYTE b : bytes) {
        out.push_back(kDigits[b >> 4]);
        out.push_back(kDigits[b & 0xF]);
    }
    return out;
}

// A string member, or "" when it is missing, null or not a string.
std::wstring StringOr(const JsonObject& object, const wchar_t* name) {
    if (!object.HasKey(name)) {
        return L"";
    }
    const auto value = object.GetNamedValue(name);
    return value.ValueType() == JsonValueType::String ? std::wstring(value.GetString()) : L"";
}

bool BoolOr(const JsonObject& object, const wchar_t* name) {
    if (!object.HasKey(name)) {
        return false;
    }
    const auto value = object.GetNamedValue(name);
    return value.ValueType() == JsonValueType::Boolean && value.GetBoolean();
}

// The Windows asset of one release, if it has one with a SHA-256 digest.
std::optional<Release> WindowsAsset(const JsonObject& release) {
    if (!release.HasKey(L"assets") || release.GetNamedValue(L"assets").ValueType() != JsonValueType::Array) {
        return std::nullopt;
    }
    for (const auto& value : release.GetNamedArray(L"assets")) {
        if (value.ValueType() != JsonValueType::Object) {
            continue;
        }
        const JsonObject asset = value.GetObject();
        const std::wstring name = StringOr(asset, L"name");
        if (name.rfind(kAssetPrefix, 0) != 0 || !EndsWith(name, kAssetSuffix)) {
            continue;
        }
        const std::wstring digest = StringOr(asset, L"digest");
        if (digest.rfind(kDigestPrefix, 0) != 0) {
            continue;  // without a digest there is nothing to check the download against
        }
        Release found;
        found.assetName = name;
        found.version = name.substr(wcslen(kAssetPrefix),
                                    name.size() - wcslen(kAssetPrefix) - wcslen(kAssetSuffix));
        found.url = StringOr(asset, L"browser_download_url");
        found.sha256 = ToLowerAscii(std::wstring_view(digest).substr(wcslen(kDigestPrefix)));
        return found;
    }
    return std::nullopt;
}

std::optional<Release> NewestIn(const std::string& json, bool includePre) {
    const JsonArray releases = JsonArray::Parse(winrt::to_hstring(json));
    std::optional<Release> newest;
    for (const auto& value : releases) {
        if (value.ValueType() != JsonValueType::Object) {
            continue;
        }
        const JsonObject release = value.GetObject();
        if (BoolOr(release, L"draft") || (!includePre && BoolOr(release, L"prerelease"))) {
            continue;
        }
        auto asset = WindowsAsset(release);
        if (asset && !Stamp(asset->version).empty() &&
            (!newest || IsNewer(asset->version, newest->version))) {
            newest = std::move(asset);
        }
    }
    return newest;
}

}  // namespace

bool FindNewer(bool includePre, std::optional<Release>* found, std::wstring* error) {
    found->reset();
    const auto body = http::Get(kReleasesUrl, kMaxListBytes, kListTimeoutMs, error);
    if (!body) {
        return false;
    }
    std::optional<Release> newest;
    try {
        newest = NewestIn(*body, includePre);
    } catch (const winrt::hresult_error& e) {
        *error = L"看不懂 GitHub 的回复：" + std::wstring(e.message());
        return false;
    }
    if (newest && IsNewer(newest->version, kVersion)) {
        *found = std::move(newest);
    }
    return true;
}

bool Download(const Release& release, std::wstring* exePath, std::wstring* error) {
    const auto body = http::Get(release.url, kMaxExeBytes, kDownloadTimeoutMs, error);
    if (!body) {
        return false;
    }
    const std::string got = Hex(crypto::Sha256(std::vector<BYTE>(body->begin(), body->end())));
    if (got != release.sha256) {
        *error = L"下载的文件和 GitHub 给出的 SHA-256 不一致，没有安装。";
        log::Write(L"app: update digest mismatch for " + release.assetName);
        return false;
    }
    // Under Program Files: only administrators can change the file between check and run.
    const std::wstring dir = UpdateDir();
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring path = dir + L"\\" + release.assetName;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        *error = L"无法保存下载的文件（错误 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(file, body->data(), static_cast<DWORD>(body->size()), &written, nullptr);
    CloseHandle(file);
    if (!ok || written != body->size()) {
        *error = L"无法保存下载的文件";
        return false;
    }
    log::Write(L"app: downloaded " + release.assetName + L", SHA-256 ok");
    *exePath = path;
    return true;
}

bool LaunchInstaller(const std::wstring& exePath, std::wstring* error) {
    std::wstring commandLine =
        L"\"" + exePath + L"\" --install --wait-pid " + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        nullptr, &si, &pi)) {
        *error = L"无法启动新版本（错误 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void CleanUp() {
    const std::wstring dir = UpdateDir();
    WIN32_FIND_DATAW found;
    HANDLE find = FindFirstFileW((dir + L"\\*.exe").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        DeleteFileW((dir + L"\\" + found.cFileName).c_str());  // fails harmlessly while it runs
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

}  // namespace tu::updater
