#include "pipe_server.h"

#include <sddl.h>

#include "log.h"
#include "protocol.h"

namespace tu {
namespace {

// Protected DACL: full access for LocalSystem only.
constexpr wchar_t kPipeSddl[] = L"D:P(A;;GA;;;SY)";
constexpr DWORD kRetryDelayMs = 1000;

bool WriteMessage(HANDLE pipe, const void* data, DWORD size) {
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(pipe, data, size, nullptr, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        ok = GetOverlappedResult(pipe, &ov, &written, TRUE);
    } else if (ok) {
        ok = GetOverlappedResult(pipe, &ov, &written, FALSE);
    }
    CloseHandle(ov.hEvent);
    return ok && written == size;
}

bool IsConnected(HANDLE pipe) {
    DWORD available = 0;
    return PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) != FALSE;
}

}  // namespace

PipeServer::~PipeServer() { Stop(); }

bool PipeServer::Start() {
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kPipeSddl, SDDL_REVISION_1,
                                                              &securityDescriptor_, nullptr)) {
        log::Write(L"pipe: SDDL conversion failed, error " + std::to_wstring(GetLastError()));
        return false;
    }
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent_ == nullptr) {
        return false;
    }
    thread_ = std::thread(&PipeServer::AcceptLoop, this);
    return true;
}

void PipeServer::Stop() {
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    {
        std::lock_guard lock(mutex_);
        for (HANDLE h : clients_) {
            CloseHandle(h);
        }
        clients_.clear();
    }
    if (stopEvent_ != nullptr) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    if (securityDescriptor_ != nullptr) {
        LocalFree(securityDescriptor_);
        securityDescriptor_ = nullptr;
    }
}

HANDLE PipeServer::CreatePipeInstance() {
    SECURITY_ATTRIBUTES sa{sizeof(sa), securityDescriptor_, FALSE};
    return CreateNamedPipeW(kPipeName, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                            PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_WAIT |
                                PIPE_REJECT_REMOTE_CLIENTS,
                            PIPE_UNLIMITED_INSTANCES, kPipeMaxMessageBytes, 0, 0, &sa);
}

// Returns true once a client connected; false on error or stop request.
bool PipeServer::WaitForConnection(HANDLE pipe) {
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
        return false;
    }
    bool connected = false;
    if (ConnectNamedPipe(pipe, &ov)) {
        connected = true;
    } else {
        const DWORD err = GetLastError();
        if (err == ERROR_PIPE_CONNECTED) {
            connected = true;
        } else if (err == ERROR_IO_PENDING) {
            HANDLE waits[] = {stopEvent_, ov.hEvent};
            const DWORD w = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            DWORD unused = 0;
            if (w == WAIT_OBJECT_0 + 1) {
                connected = GetOverlappedResult(pipe, &ov, &unused, FALSE) != FALSE;
            } else {
                CancelIo(pipe);
                GetOverlappedResult(pipe, &ov, &unused, TRUE);
            }
        }
    }
    CloseHandle(ov.hEvent);
    return connected;
}

void PipeServer::AcceptLoop() {
    while (WaitForSingleObject(stopEvent_, 0) != WAIT_OBJECT_0) {
        HANDLE pipe = CreatePipeInstance();
        if (pipe == INVALID_HANDLE_VALUE) {
            log::Write(L"pipe: CreateNamedPipe failed, error " + std::to_wstring(GetLastError()));
            WaitForSingleObject(stopEvent_, kRetryDelayMs);
            continue;
        }
        if (!WaitForConnection(pipe)) {
            CloseHandle(pipe);
            continue;
        }
        log::Write(L"pipe: credential provider connected");
        std::lock_guard lock(mutex_);
        clients_.push_back(pipe);
    }
}

bool PipeServer::HasClients() {
    std::lock_guard lock(mutex_);
    std::vector<HANDLE> alive;
    for (HANDLE h : clients_) {
        if (IsConnected(h)) {
            alive.push_back(h);
        } else {
            CloseHandle(h);
        }
    }
    clients_ = std::move(alive);
    return !clients_.empty();
}

int PipeServer::SendToAll(const std::wstring& message) {
    const DWORD size = static_cast<DWORD>(message.size() * sizeof(wchar_t));
    if (size > kPipeMaxMessageBytes) {
        log::Write(L"pipe: message too large");
        return 0;
    }
    int delivered = 0;
    std::lock_guard lock(mutex_);
    std::vector<HANDLE> alive;
    for (HANDLE h : clients_) {
        if (WriteMessage(h, message.data(), size)) {
            ++delivered;
            alive.push_back(h);
        } else {
            CloseHandle(h);
        }
    }
    clients_ = std::move(alive);
    return delivered;
}

int PipeServer::Broadcast(const config::Credential& cred) {
    std::wstring message = std::wstring(1, kPipeCredential) + cred.user + L'\0' + cred.domain + L'\0' +
                           cred.password + L'\0';
    const int delivered = SendToAll(message);
    config::Wipe(message);
    return delivered;
}

void PipeServer::SendStatus(const wchar_t* code) {
    SendToAll(std::wstring(1, kPipeStatus) + code + L'\0');
}

}  // namespace tu
