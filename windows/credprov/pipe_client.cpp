#include "pipe_client.h"

#include <optional>
#include <vector>

#include "log.h"
#include "protocol.h"

namespace tu {
namespace {

constexpr DWORD kReconnectDelayMs = 1000;
constexpr size_t kFieldCount = 3;  // user, domain, password

// Parses "user\0domain\0password\0" (UTF-16). Wipes nothing; caller owns buffer.
std::optional<PendingLogon> ParseMessage(const wchar_t* data, size_t chars) {
    std::wstring fields[kFieldCount];
    size_t field = 0;
    size_t start = 0;
    for (size_t i = 0; i < chars && field < kFieldCount; ++i) {
        if (data[i] == L'\0') {
            fields[field++].assign(data + start, i - start);
            start = i + 1;
        }
    }
    if (field != kFieldCount || fields[0].empty()) {
        WipeString(fields[2]);
        return std::nullopt;
    }
    PendingLogon logon;
    logon.user = std::move(fields[0]);
    logon.domain = std::move(fields[1]);
    logon.password = std::move(fields[2]);
    WipeString(fields[2]);
    return logon;
}

// Only accept a pipe served from session 0 (services), so a process in a user
// session cannot squat the pipe name and feed us credentials.
bool IsServerTrusted(HANDLE pipe) {
    ULONG sessionId = 0;
    return GetNamedPipeServerSessionId(pipe, &sessionId) && sessionId == 0;
}

}  // namespace

PipeClient::~PipeClient() { Stop(); }

bool PipeClient::Start(Callback callback, StatusCallback onStatus) {
    if (thread_.joinable()) {
        return true;
    }
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (stopEvent_ == nullptr) {
        return false;
    }
    callback_ = std::move(callback);
    onStatus_ = std::move(onStatus);
    thread_ = std::thread(&PipeClient::Run, this);
    return true;
}

void PipeClient::Stop() {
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

void PipeClient::Run() {
    log::Write(L"credprov: pipe thread started");
    DWORD lastError = ERROR_SUCCESS;  // log a failure once, not every retry
    for (;;) {
        HANDLE pipe = CreateFileW(kPipeName, GENERIC_READ | FILE_WRITE_ATTRIBUTES, 0, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (pipe == INVALID_HANDLE_VALUE && GetLastError() != lastError) {
            lastError = GetLastError();
            log::Write(L"credprov: cannot open the service pipe, error " + std::to_wstring(lastError));
        }
        if (pipe != INVALID_HANDLE_VALUE) {
            lastError = ERROR_SUCCESS;
            DWORD mode = PIPE_READMODE_MESSAGE;
            const bool trusted = IsServerTrusted(pipe);
            const bool usable = trusted && SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr);
            log::Write(trusted ? (usable ? L"credprov: connected to the service"
                                         : L"credprov: SetNamedPipeHandleState failed, error " +
                                               std::to_wstring(GetLastError()))
                               : L"credprov: pipe server is not in session 0, ignored");
            const bool keepRunning = !usable || ReadMessages(pipe);
            CloseHandle(pipe);
            if (!keepRunning) {
                return;
            }
        }
        if (WaitForSingleObject(stopEvent_, kReconnectDelayMs) == WAIT_OBJECT_0) {
            return;
        }
    }
}

bool PipeClient::ReadMessages(HANDLE pipe) {
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
        return true;
    }
    std::vector<BYTE> buffer(kPipeMaxMessageBytes);
    bool keepRunning = true;
    for (;;) {
        ResetEvent(ov.hEvent);
        DWORD bytes = 0;
        BOOL ok = ReadFile(pipe, buffer.data(), static_cast<DWORD>(buffer.size()), nullptr, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            HANDLE waits[] = {stopEvent_, ov.hEvent};
            if (WaitForMultipleObjects(2, waits, FALSE, INFINITE) == WAIT_OBJECT_0) {
                CancelIo(pipe);
                GetOverlappedResult(pipe, &ov, &bytes, TRUE);
                keepRunning = false;
                break;
            }
            ok = TRUE;
        }
        if (!ok || !GetOverlappedResult(pipe, &ov, &bytes, FALSE)) {
            break;  // pipe broken (service restarted) or message too large
        }
        // First character: the kind of message (protocol.h), then its fields.
        const auto* chars = reinterpret_cast<const wchar_t*>(buffer.data());
        const size_t count = bytes / sizeof(wchar_t);
        if (count >= 2 && chars[0] == kPipeCredential) {
            auto logon = ParseMessage(chars + 1, count - 1);
            SecureZeroMemory(buffer.data(), buffer.size());
            if (logon) {
                callback_(std::move(*logon));
            }
        } else if (count >= 2 && chars[0] == kPipeStatus) {
            const std::wstring code(chars + 1, wcsnlen(chars + 1, count - 1));
            onStatus_(code);
        }
    }
    SecureZeroMemory(buffer.data(), buffer.size());
    CloseHandle(ov.hEvent);
    return keepRunning;
}

}  // namespace tu
