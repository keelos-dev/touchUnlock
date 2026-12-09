#pragma once
#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "config.h"

namespace tu {

// Accepts connections from TouchUnlockCredProv instances (SYSTEM only) and
// pushes credentials to them on demand. A connected provider means LogonUI
// is up, i.e. the workstation is locked.
class PipeServer {
public:
    PipeServer() = default;
    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;
    ~PipeServer();

    bool Start();
    void Stop();

    // Drops disconnected providers and reports whether any remain.
    bool HasClients();

    // Sends the credential to every connected provider; returns how many got it.
    int Broadcast(const config::Credential& cred);

    // Tells the providers what is going on, for the lock screen (a kStatus* code).
    void SendStatus(const wchar_t* code);

private:
    int SendToAll(const std::wstring& message);
    void AcceptLoop();
    HANDLE CreatePipeInstance();
    bool WaitForConnection(HANDLE pipe);

    std::mutex mutex_;
    std::vector<HANDLE> clients_;
    HANDLE stopEvent_ = nullptr;
    PSECURITY_DESCRIPTOR securityDescriptor_ = nullptr;
    std::thread thread_;
};

}  // namespace tu
