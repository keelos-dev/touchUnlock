#include "net_server.h"

#include <ws2tcpip.h>

#include <optional>

#include "config.h"
#include "crypto.h"
#include "log.h"

namespace tu {
namespace {

constexpr char kSignPrefix[] = "touchUnlock-v1:";
constexpr size_t kNonceSize = 32;
constexpr size_t kMaxLineBytes = 512;
constexpr DWORD kRecvTimeoutMs = 30000;  // covers the Touch ID prompt on the Mac
constexpr DWORD kSendTimeoutMs = 5000;
constexpr DWORD kBadSignatureDelayMs = 2000;

bool SendLine(SOCKET s, const std::string& line) {
    const std::string data = line + "\n";
    size_t sent = 0;
    while (sent < data.size()) {
        const int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::optional<std::string> RecvLine(SOCKET s) {
    std::string line;
    char c = 0;
    while (line.size() < kMaxLineBytes) {
        const int n = recv(s, &c, 1, 0);
        if (n <= 0) {
            return std::nullopt;
        }
        if (c == '\n') {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            return line;
        }
        line.push_back(c);
    }
    return std::nullopt;
}

std::wstring PeerName(const sockaddr_storage& addr) {
    wchar_t host[NI_MAXHOST] = L"?";
    GetNameInfoW(reinterpret_cast<const sockaddr*>(&addr), sizeof(addr), host, NI_MAXHOST, nullptr,
                 0, NI_NUMERICHOST);
    return host;
}

}  // namespace

NetServer::~NetServer() { Stop(); }

bool NetServer::Start(uint16_t port) {
    listener_ = socket(AF_INET6, SOCK_STREAM, IPPROTO_TCP);
    if (listener_ == INVALID_SOCKET) {
        log::Write(L"net: socket failed, error " + std::to_wstring(WSAGetLastError()));
        return false;
    }
    DWORD v6only = 0;  // dual stack: accept IPv4 and IPv6
    setsockopt(listener_, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&v6only),
               sizeof(v6only));
    BOOL exclusive = TRUE;
    setsockopt(listener_, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive),
               sizeof(exclusive));

    sockaddr_in6 addr{};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any;
    addr.sin6_port = htons(port);
    if (bind(listener_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(listener_, SOMAXCONN) == SOCKET_ERROR) {
        log::Write(L"net: bind/listen on port " + std::to_wstring(port) + L" failed, error " +
                   std::to_wstring(WSAGetLastError()));
        closesocket(listener_);
        listener_ = INVALID_SOCKET;
        return false;
    }
    log::Write(L"net: listening on port " + std::to_wstring(port));
    thread_ = std::thread(&NetServer::AcceptLoop, this);
    return true;
}

void NetServer::Stop() {
    if (listener_ != INVALID_SOCKET) {
        closesocket(listener_);  // unblocks accept()
        listener_ = INVALID_SOCKET;
    }
    if (thread_.joinable()) {
        thread_.join();
    }
}

void NetServer::AcceptLoop() {
    for (;;) {
        sockaddr_storage addr{};
        int len = sizeof(addr);
        SOCKET client = accept(listener_, reinterpret_cast<sockaddr*>(&addr), &len);
        if (client == INVALID_SOCKET) {
            return;  // listener closed by Stop()
        }
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&kRecvTimeoutMs),
                   sizeof(kRecvTimeoutMs));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&kSendTimeoutMs),
                   sizeof(kSendTimeoutMs));
        // One client at a time keeps this simple; timeouts bound how long one can block.
        HandleClient(client, PeerName(addr));
        closesocket(client);
    }
}

void NetServer::HandleClient(SOCKET client, const std::wstring& peer) {
    if (!pipes_.HasClients()) {
        log::Write(L"net: " + peer + L" rejected, workstation not locked");
        SendLine(client, "ERR not-locked");
        return;
    }
    const auto publicKey = config::LoadPublicKey();
    if (!publicKey) {
        log::Write(L"net: " + peer + L" rejected, no Mac paired");
        SendLine(client, "ERR not-paired");
        return;
    }
    const std::vector<BYTE> nonce = crypto::RandomBytes(kNonceSize);
    if (nonce.size() != kNonceSize || !SendLine(client, "TU1 NONCE " + crypto::Base64Encode(nonce))) {
        return;
    }

    const auto line = RecvLine(client);
    constexpr char kUnlockPrefix[] = "UNLOCK ";
    if (!line || line->rfind(kUnlockPrefix, 0) != 0) {
        log::Write(L"net: " + peer + L" sent no/invalid UNLOCK line");
        SendLine(client, "ERR bad-request");
        return;
    }
    const auto signature = crypto::Base64Decode(line->substr(sizeof(kUnlockPrefix) - 1));

    std::vector<BYTE> message(kSignPrefix, kSignPrefix + sizeof(kSignPrefix) - 1);
    message.insert(message.end(), nonce.begin(), nonce.end());
    if (!signature || !crypto::VerifySignature(*publicKey, message, *signature)) {
        log::Write(L"net: " + peer + L" bad signature");
        Sleep(kBadSignatureDelayMs);
        SendLine(client, "ERR bad-signature");
        return;
    }
    SendLine(client, Unlock(peer));
}

std::string NetServer::Unlock(const std::wstring& peer) {
    auto cred = config::LoadCredential();
    if (!cred) {
        log::Write(L"net: " + peer + L" verified, but no credential stored");
        return "ERR no-credential";
    }
    const int delivered = pipes_.Broadcast(*cred);
    if (delivered == 0) {
        log::Write(L"net: " + peer + L" verified, but no provider connected");
        return "ERR not-locked";
    }
    log::Write(L"net: " + peer + L" verified, unlock sent to " + std::to_wstring(delivered) +
               L" provider(s)");
    return "OK";
}

}  // namespace tu
