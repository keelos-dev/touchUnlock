#pragma once
#include <windows.h>

#include <thread>

namespace tu {

// Watches for input on the lock screen with GetLastInputInfo (a timestamp only:
// no hook, so nothing typed is seen) and signals the service's wake event, which
// makes the paired Mac bring up Touch ID. See "唤醒" in docs/protocol.md.
class InputWatcher {
public:
    InputWatcher() = default;
    InputWatcher(const InputWatcher&) = delete;
    InputWatcher& operator=(const InputWatcher&) = delete;
    ~InputWatcher();

    bool Start();
    void Stop();

private:
    void Run();

    HANDLE stopEvent_ = nullptr;
    std::thread thread_;
};

}  // namespace tu
