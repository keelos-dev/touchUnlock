#include "input_watch.h"

#include <string>

#include "log.h"
#include "protocol.h"

namespace tu {
namespace {

constexpr DWORD kPollMs = 200;
// The key press that locked the PC (Win+L, released within a few hundred ms) must not count.
// Measured: a deliberate key press right after locking comes 1-2 s later, so keep this short.
constexpr DWORD kStartupGraceMs = 1000;
// The first input after the grace period always wakes the Mac (some devices send a steady
// trickle of input, so a quiet spell may never come). After that only input after a quiet
// spell does, so typing or a jittery mouse does not keep bringing Touch ID up.
constexpr DWORD kQuietBeforeMs = 3000;

constexpr DWORD kLogEveryMs = 1000;  // diagnostics: at most one "input seen" line per second

DWORD LastInputTick() {
    LASTINPUTINFO info{sizeof(info)};
    if (!GetLastInputInfo(&info)) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            log::Write(L"credprov: GetLastInputInfo failed, error " + std::to_wstring(GetLastError()));
        }
        return 0;
    }
    return info.dwTime;
}

void SignalService() {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, kWakeEventName);
    if (event == nullptr) {
        log::Write(L"credprov: wake event not available, error " + std::to_wstring(GetLastError()));
        return;
    }
    SetEvent(event);
    CloseHandle(event);
    log::Write(L"credprov: input on the lock screen, asked the service to wake the Mac");
}

}  // namespace

InputWatcher::~InputWatcher() { Stop(); }

bool InputWatcher::Start() {
    if (thread_.joinable()) {
        return true;
    }
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent_ == nullptr) {
        return false;
    }
    thread_ = std::thread(&InputWatcher::Run, this);
    return true;
}

void InputWatcher::Stop() {
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    if (stopEvent_ != nullptr) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
}

void InputWatcher::Run() {
    const DWORD started = GetTickCount();
    DWORD previous = LastInputTick();
    DWORD lastLogged = 0;
    bool woken = false;
    log::Write(L"credprov: input watcher started, last input " + std::to_wstring(started - previous) +
               L" ms ago");
    while (WaitForSingleObject(stopEvent_, kPollMs) == WAIT_TIMEOUT) {
        const DWORD current = LastInputTick();
        if (current == previous) {
            continue;
        }
        // Unsigned tick arithmetic stays correct across the 49-day wrap.
        const DWORD sinceStart = GetTickCount() - started;
        const DWORD gap = current - previous;
        const bool trigger = sinceStart >= kStartupGraceMs && (!woken || gap >= kQuietBeforeMs);
        previous = current;
        if (trigger || GetTickCount() - lastLogged >= kLogEveryMs) {
            lastLogged = GetTickCount();
            log::Write(L"credprov: input seen, " + std::to_wstring(sinceStart) + L" ms after start, " +
                       std::to_wstring(gap) + L" ms after the previous one" +
                       (trigger ? L"" : L" (no wake: within grace, or not after a quiet spell)"));
        }
        if (trigger) {
            woken = true;
            SignalService();
        }
    }
    log::Write(L"credprov: input watcher stopped");
}

}  // namespace tu
