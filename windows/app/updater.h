#pragma once
#include <windows.h>

#include <optional>
#include <string>

// Updates from the GitHub releases of keelos-dev/touchUnlock. A Windows release
// carries one asset, touchunlock-<version>-windows-x64.exe; GitHub's SHA-256
// digest of it is checked before it runs. (No code signing yet, so the digest is
// the only check: it guards against a damaged download, not a compromised account.)
namespace tu::updater {

struct Release {
    std::wstring version;    // "<major.minor>-<commit>-<UTC time>"
    std::wstring url;        // browser_download_url
    std::wstring assetName;
    std::string sha256;      // lowercase hex
};

// The newest release newer than this program, or nullopt when up to date.
// includePre: GitHub pre-releases count too. False with *error on failure.
bool FindNewer(bool includePre, std::optional<Release>* found, std::wstring* error);

// Downloads and checks the release into InstallDir()\update; *exePath on success.
bool Download(const Release& release, std::wstring* exePath, std::wstring* error);

// Starts the downloaded program to install itself once this process has exited.
bool LaunchInstaller(const std::wstring& exePath, std::wstring* error);

// Deletes what Download left behind (run by the upgraded program).
void CleanUp();

}  // namespace tu::updater
