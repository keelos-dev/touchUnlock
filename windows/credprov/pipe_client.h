#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <thread>

#include "common.h"

namespace tu {

// Background thread that stays connected to the service pipe and invokes the
// callback (on that thread) for every credential the service pushes.
class PipeClient {
public:
    using Callback = std::function<void(PendingLogon&&)>;
    using StatusCallback = std::function<void(const std::wstring& code)>;  // a kStatus* code

    PipeClient() = default;
    PipeClient(const PipeClient&) = delete;
    PipeClient& operator=(const PipeClient&) = delete;
    ~PipeClient();

    bool Start(Callback callback, StatusCallback onStatus);
    void Stop();

private:
    void Run();
    // Returns false when stop was requested, true when the pipe broke.
    bool ReadMessages(HANDLE pipe);

    Callback callback_;
    StatusCallback onStatus_;
    HANDLE stopEvent_ = nullptr;
    std::thread thread_;
};

}  // namespace tu
