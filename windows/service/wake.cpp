#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include "wake.h"

#include <sddl.h>

#include <string>
#include <vector>

#include "config.h"
#include "log.h"
#include "pairing.h"
#include "protocol.h"

namespace tu {
namespace {

// Protected DACL: SYSTEM only (the provider runs in LogonUI as SYSTEM).
constexpr wchar_t kEventSddl[] = L"D:P(A;;GA;;;SY)";
constexpr DWORD kRepeatDelayMs = 300;       // a lost datagram does not matter: send twice
constexpr ULONGLONG kMinIntervalMs = 5000;  // at most one wake per 5 s
// A Mac that is there connects within a second or two; after this the lock screen says it is not.
constexpr DWORD kAnswerTimeoutMs = 10000;

// Subnet-directed IPv4 broadcast address of every interface that is up.
std::vector<sockaddr_in> BroadcastAddresses() {
    ULONG size = 16 * 1024;
    std::vector<BYTE> buffer(size);
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_INET, flags, nullptr,
                                    reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(size);
        rc = GetAdaptersAddresses(AF_INET, flags, nullptr,
                                  reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    std::vector<sockaddr_in> result;
    if (rc != NO_ERROR) {
        return result;
    }
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); adapter != nullptr;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }
        for (auto* unicast = adapter->FirstUnicastAddress; unicast != nullptr; unicast = unicast->Next) {
            const auto* address = reinterpret_cast<const sockaddr_in*>(unicast->Address.lpSockaddr);
            const UINT8 prefix = unicast->OnLinkPrefixLength;
            if (address->sin_family != AF_INET || prefix == 0 || prefix >= 32) {
                continue;
            }
            const ULONG hostMask = 0xFFFFFFFFUL >> prefix;
            sockaddr_in broadcast{};
            broadcast.sin_family = AF_INET;
            broadcast.sin_port = htons(kWakePort);
            broadcast.sin_addr.s_addr = htonl(ntohl(address->sin_addr.s_addr) | hostMask);
            result.push_back(broadcast);
        }
    }
    return result;
}

std::wstring ToText(const sockaddr_in& address) {
    wchar_t text[INET_ADDRSTRLEN] = L"?";
    InetNtopW(AF_INET, &address.sin_addr, text, INET_ADDRSTRLEN);
    return text;
}

// Sends one datagram to every address; returns how many sends succeeded.
int SendToAll(SOCKET s, const std::string& datagram, const std::vector<sockaddr_in>& addresses) {
    int sent = 0;
    for (const sockaddr_in& address : addresses) {
        if (sendto(s, datagram.data(), static_cast<int>(datagram.size()), 0,
                   reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != SOCKET_ERROR) {
            ++sent;
        }
    }
    return sent;
}

}  // namespace

WakeNotifier::~WakeNotifier() { Stop(); }

bool WakeNotifier::Start() {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(kEventSddl, SDDL_REVISION_1, &descriptor,
                                                              nullptr)) {
        return false;
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), descriptor, FALSE};
    wakeEvent_ = CreateEventW(&sa, FALSE, FALSE, kWakeEventName);  // auto-reset
    const DWORD createError = GetLastError();
    LocalFree(descriptor);
    if (wakeEvent_ == nullptr) {
        log::Write(L"wake: CreateEvent failed, error " + std::to_wstring(createError));
        return false;
    }
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    answeredEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);  // auto-reset
    if (stopEvent_ == nullptr || answeredEvent_ == nullptr) {
        return false;
    }
    thread_ = std::thread(&WakeNotifier::Run, this);
    return true;
}

void WakeNotifier::Stop() {
    if (stopEvent_ != nullptr) {
        SetEvent(stopEvent_);
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    for (HANDLE* h : {&wakeEvent_, &stopEvent_, &answeredEvent_}) {
        if (*h != nullptr) {
            CloseHandle(*h);
            *h = nullptr;
        }
    }
}

void WakeNotifier::NoteMacAsking() {
    if (answeredEvent_ != nullptr) {
        SetEvent(answeredEvent_);
    }
}

void WakeNotifier::Run() {
    HANDLE waits[] = {stopEvent_, wakeEvent_, answeredEvent_};
    DWORD timeout = INFINITE;  // kAnswerTimeoutMs while a wake waits for the Mac
    for (;;) {
        const DWORD w = WaitForMultipleObjects(3, waits, FALSE, timeout);
        if (w == WAIT_OBJECT_0 + 1) {
            if (OnWake()) {
                timeout = kAnswerTimeoutMs;  // OnWake reset answeredEvent_ before broadcasting
            }
        } else if (w == WAIT_OBJECT_0 + 2) {
            timeout = INFINITE;  // the Mac answered
        } else if (w == WAIT_TIMEOUT) {
            log::Write(L"wake: no Mac answered within " + std::to_wstring(kAnswerTimeoutMs / 1000) + L" s");
            pipes_.SendStatus(kStatusMacSilent);
            timeout = INFINITE;
        } else {
            return;  // stop, or a wait failure
        }
    }
}

bool WakeNotifier::OnWake() {
    const ULONGLONG now = GetTickCount64();
    if (lastBroadcast_ != 0 && now - lastBroadcast_ < kMinIntervalMs) {
        return false;
    }
    if (!pairing::ConsoleLocked() || !pipes_.HasClients()) {
        log::Write(L"wake: input ignored, the console is not locked");
        return false;
    }
    const auto publicKey = config::LoadPublicKey();
    if (!publicKey) {
        log::Write(L"wake: no Mac paired");
        pipes_.SendStatus(kStatusNotPaired);
        return false;
    }
    if (!config::LoadUser()) {
        log::Write(L"wake: no Windows password saved");
        pipes_.SendStatus(kStatusNoCredential);
        return false;
    }
    const std::vector<sockaddr_in> addresses = BroadcastAddresses();
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET || addresses.empty()) {
        log::Write(L"wake: no IPv4 network to broadcast on");
        pipes_.SendStatus(kStatusNoNetwork);
        if (s != INVALID_SOCKET) {
            closesocket(s);
        }
        return false;
    }
    BOOL allow = TRUE;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&allow), sizeof(allow));
    const std::string datagram = "TU1 WAKE " + pairing::KeyId(*publicKey) + "\n";
    // Before the first datagram: the Mac may answer within milliseconds, and its
    // "Touch ID is up" must neither be overwritten by "wake sent" nor be reset.
    ResetEvent(answeredEvent_);
    pipes_.SendStatus(kStatusWakeSent);
    const int sent = SendToAll(s, datagram, addresses);
    if (WaitForSingleObject(stopEvent_, kRepeatDelayMs) != WAIT_OBJECT_0) {
        SendToAll(s, datagram, addresses);
    }
    closesocket(s);
    lastBroadcast_ = now;

    std::wstring targets;
    for (const sockaddr_in& address : addresses) {
        targets += (targets.empty() ? L"" : L", ") + ToText(address);
    }
    log::Write(L"wake: broadcast to " + targets + L" (" + std::to_wstring(sent) + L" sent)");
    return true;
}

}  // namespace tu
