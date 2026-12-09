#pragma once
#include <windows.h>

#include <thread>

#include "pipe_server.h"

namespace tu {

// The Windows half of "wake" (docs/protocol.md): when the lock screen provider
// sees input on the lock screen it signals kWakeEventName; this broadcasts
// "TU1 WAKE <key id>" on UDP 47824 so the paired Mac brings up Touch ID.
class WakeNotifier {
public:
    explicit WakeNotifier(PipeServer& pipes) : pipes_(pipes) {}
    WakeNotifier(const WakeNotifier&) = delete;
    WakeNotifier& operator=(const WakeNotifier&) = delete;
    ~WakeNotifier();

    bool Start();
    void Stop();

    // A Mac has been sent a nonce (Touch ID is up on it): the wake was answered.
    void NoteMacAsking();

private:
    void Run();
    // Returns true when a wake was broadcast (and an answer is now awaited).
    bool OnWake();

    PipeServer& pipes_;
    HANDLE wakeEvent_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    HANDLE answeredEvent_ = nullptr;
    ULONGLONG lastBroadcast_ = 0;
    std::thread thread_;
};

}  // namespace tu
