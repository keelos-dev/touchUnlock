#include "net_server.h"

#include <ws2tcpip.h>

#include <optional>

#include "config.h"
#include "crypto.h"
#include "log.h"
#include "pairing.h"
#include "protocol.h"

namespace tu {
namespace {

constexpr char kSignPrefix[] = "touchUnlock-v1:";
constexpr size_t kNonceSize = 32;
constexpr size_t kMaxLineBytes = 512;
constexpr DWORD kRecvTimeoutMs = 30000;  // covers the Touch ID prompt on the Mac
constexpr long kLockPollMs = 300;        // how soon a password unlock calls the Mac off
constexpr DWORD kSendTimeoutMs = 5000;
constexpr DWORD kBadSignatureDelayMs = 2000;
constexpr DWORD kPairLineTimeoutMs = 5000;  // the Mac sends PAIR right after the greeting
constexpr size_t kMaxMacNameChars = 64;
constexpr size_t kMaxDatagramBytes = 512;

// The text of one datagram without trailing line ends.
std::string TrimLine(const char* data, int size) {
    std::string text(data, static_cast<size_t>(size));
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
}

std::vector<BYTE> ToBytes(const std::string& text) {
    return std::vector<BYTE>(text.begin(), text.end());
}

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

enum class SignatureWait { Readable, GaveUp, TimedOut };

// Waits for the Mac's UNLOCK line while the console stays locked. If somebody unlocks
// with the password meanwhile, the wait gives up at once so the Mac can close Touch ID
// (docs/protocol.md, "等待签名期间 Windows 放弃").
SignatureWait WaitForSignature(SOCKET s) {
    const ULONGLONG deadline = GetTickCount64() + kRecvTimeoutMs;
    while (GetTickCount64() < deadline) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(s, &readable);
        timeval interval{0, kLockPollMs * 1000};
        if (select(0, &readable, nullptr, nullptr, &interval) != 0) {
            return SignatureWait::Readable;  // a line, a hang-up or an error: recv tells which
        }
        if (!pairing::ConsoleLocked()) {
            return SignatureWait::GaveUp;
        }
    }
    return SignatureWait::TimedOut;
}

std::wstring PeerName(const sockaddr_storage& addr) {
    wchar_t host[NI_MAXHOST] = L"?";
    GetNameInfoW(reinterpret_cast<const sockaddr*>(&addr), sizeof(addr), host, NI_MAXHOST, nullptr,
                 0, NI_NUMERICHOST);
    // The dual-stack socket reports IPv4 peers as "::ffff:a.b.c.d"; show them plainly.
    constexpr wchar_t kMappedPrefix[] = L"::ffff:";
    const std::wstring name = host;
    if (name.rfind(kMappedPrefix, 0) == 0 && name.find(L'.') != std::wstring::npos) {
        return name.substr(wcslen(kMappedPrefix));
    }
    return name;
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

    // Discovery is IPv4 broadcast only. Without it the Mac can still be given the address by hand.
    discovery_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in udp{};
    udp.sin_family = AF_INET;
    udp.sin_addr.s_addr = htonl(INADDR_ANY);
    udp.sin_port = htons(port);
    if (discovery_ == INVALID_SOCKET ||
        bind(discovery_, reinterpret_cast<sockaddr*>(&udp), sizeof(udp)) == SOCKET_ERROR) {
        log::Write(L"net: discovery socket on UDP port " + std::to_wstring(port) +
                   L" failed, error " + std::to_wstring(WSAGetLastError()));
        if (discovery_ != INVALID_SOCKET) {
            closesocket(discovery_);
            discovery_ = INVALID_SOCKET;
        }
    } else {
        discoveryThread_ = std::thread(&NetServer::DiscoveryLoop, this);
    }
    return true;
}

void NetServer::Stop() {
    if (listener_ != INVALID_SOCKET) {
        closesocket(listener_);  // unblocks accept()
        listener_ = INVALID_SOCKET;
    }
    if (discovery_ != INVALID_SOCKET) {
        closesocket(discovery_);  // unblocks recvfrom()
        discovery_ = INVALID_SOCKET;
    }
    if (thread_.joinable()) {
        thread_.join();
    }
    if (discoveryThread_.joinable()) {
        discoveryThread_.join();
    }
}

// Answers the Mac app's broadcasts:
//   "TU1 DISCOVER"       -> "TU1 UNPAIRED <base64 name>"  only while no Mac is paired and
//                           the console is unlocked (a paired PC stays silent)
//   "TU1 FIND <key id>"  -> "TU1 PAIRED <base64 name>"    only to the paired Mac's key id
//                           (so it finds this PC again after its address changed)
void NetServer::DiscoveryLoop() {
    const SOCKET s = discovery_;
    char buffer[kMaxDatagramBytes];
    for (;;) {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        const int n = recvfrom(s, buffer, static_cast<int>(sizeof(buffer)), 0, reinterpret_cast<sockaddr*>(&from),
                               &fromLen);
        if (n == SOCKET_ERROR) {
            const int error = WSAGetLastError();
            if (error == WSAEMSGSIZE || error == WSAECONNRESET) {
                continue;  // an oversized datagram, or an ICMP error for an earlier reply
            }
            return;  // socket closed by Stop()
        }
        const std::string request = TrimLine(buffer, n);
        const auto publicKey = config::LoadPublicKey();
        std::string reply;
        constexpr char kFindPrefix[] = "TU1 FIND ";
        if (request == "TU1 DISCOVER") {
            if (!publicKey && pairing::ConsoleUnlocked()) {
                reply = "TU1 UNPAIRED ";
            }
        } else if (request.rfind(kFindPrefix, 0) == 0) {
            if (publicKey && request.substr(sizeof(kFindPrefix) - 1) == pairing::KeyId(*publicKey)) {
                reply = "TU1 PAIRED ";
            }
        }
        if (reply.empty()) {
            continue;
        }
        reply += crypto::Base64Encode(ToBytes(pairing::ComputerNameUtf8())) + "\n";
        sendto(s, reply.data(), static_cast<int>(reply.size()), 0,
               reinterpret_cast<const sockaddr*>(&from), fromLen);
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
    const auto publicKey = config::LoadPublicKey();
    if (!publicKey) {
        HandlePairing(client, peer);
        return;
    }
    // Only a locked session is unlocked: the lock screen provider is also loaded at the
    // boot sign-in screen (CPUS_LOGON), where nobody is logged on yet.
    const bool locked = pairing::ConsoleLocked();
    if (!locked || !pipes_.HasClients()) {
        log::Write(L"net: " + peer + (locked ? L" rejected, locked but the lock screen provider is not connected"
                                             : L" rejected, console session not locked"));
        SendLine(client, "ERR not-locked");
        return;
    }
    const std::vector<BYTE> nonce = crypto::RandomBytes(kNonceSize);
    if (nonce.size() != kNonceSize || !SendLine(client, "TU1 NONCE " + crypto::Base64Encode(nonce))) {
        return;
    }
    pipes_.SendStatus(kStatusMacAsking);
    if (onMacAsking_) {
        onMacAsking_();
    }

    const SignatureWait wait = WaitForSignature(client);
    if (wait == SignatureWait::GaveUp) {
        log::Write(L"net: " + peer + L" called off, the session was unlocked meanwhile (password?)");
        SendLine(client, "ERR not-locked");  // the Mac closes its Touch ID dialog
        return;
    }
    const auto line = wait == SignatureWait::Readable ? RecvLine(client) : std::nullopt;
    constexpr char kUnlockPrefix[] = "UNLOCK ";
    if (!line || line->rfind(kUnlockPrefix, 0) != 0) {
        log::Write(L"net: " + peer + L" sent no/invalid UNLOCK line (Touch ID cancelled or timed out?)");
        pipes_.SendStatus(kStatusMacCancelled);
        SendLine(client, "ERR bad-request");
        return;
    }
    const auto signature = crypto::Base64Decode(line->substr(sizeof(kUnlockPrefix) - 1));

    std::vector<BYTE> message(kSignPrefix, kSignPrefix + sizeof(kSignPrefix) - 1);
    message.insert(message.end(), nonce.begin(), nonce.end());
    if (!signature || !crypto::VerifySignature(*publicKey, message, *signature)) {
        log::Write(L"net: " + peer + L" bad signature");
        pipes_.SendStatus(kStatusBadSignature);
        Sleep(kBadSignatureDelayMs);
        SendLine(client, "ERR bad-signature");
        return;
    }
    SendLine(client, Unlock(peer));
}

// No Mac is paired: says so, and takes a PAIR request if the client sends one.
void NetServer::HandlePairing(SOCKET client, const std::wstring& peer) {
    if (!SendLine(client, "ERR not-paired")) {
        return;
    }
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&kPairLineTimeoutMs),
               sizeof(kPairLineTimeoutMs));
    const auto line = RecvLine(client);
    if (!line) {
        log::Write(L"net: " + peer + L" rejected, no Mac paired");
        return;
    }
    // "PAIR <base64 public key> <base64 UTF-8 Mac name>"
    constexpr char kPairPrefix[] = "PAIR ";
    const size_t space = line->find(' ', sizeof(kPairPrefix) - 1);
    if (line->rfind(kPairPrefix, 0) != 0 || space == std::string::npos) {
        SendLine(client, "ERR bad-request");
        return;
    }
    const auto key = crypto::Base64Decode(line->substr(sizeof(kPairPrefix) - 1, space - (sizeof(kPairPrefix) - 1)));
    const auto nameBytes = crypto::Base64Decode(line->substr(space + 1));
    if (!key || !crypto::IsValidP256PublicKey(*key) || !nameBytes) {
        SendLine(client, "ERR bad-request");
        return;
    }
    std::wstring macName =
        pairing::DisplayName(std::string(nameBytes->begin(), nameBytes->end()), kMaxMacNameChars);
    if (macName.empty()) {
        macName = L"Mac";
    }
    macName += L" (" + peer + L")";

    log::Write(L"net: " + peer + L" asks to pair, code " + pairing::Code(*key));
    switch (pairing::AskUser(macName, *key)) {
        case pairing::Answer::Accepted:
            break;
        case pairing::Answer::Rejected:
            log::Write(L"net: pairing with " + peer + L" rejected by the user");
            SendLine(client, "ERR pair-rejected");
            return;
        case pairing::Answer::TimedOut:
            log::Write(L"net: pairing with " + peer + L" not answered");
            SendLine(client, "ERR pair-timeout");
            return;
        case pairing::Answer::Unavailable:
            log::Write(L"net: pairing with " + peer + L" refused, console locked or nobody logged on");
            SendLine(client, "ERR pair-unavailable");
            return;
    }
    // (an administrator may have paired another key by hand while the dialog was up)
    if (config::LoadPublicKey() || !config::SavePublicKey(*key)) {
        log::Write(L"net: pairing with " + peer + L" accepted, but the key was not saved");
        SendLine(client, "ERR pair-failed");
        return;
    }
    config::SaveMacName(macName);
    log::Write(L"net: paired with " + peer);
    SendLine(client, "OK");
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
    config::SaveLastUnlock();
    log::Write(L"net: " + peer + L" verified, unlock sent to " + std::to_wstring(delivered) +
               L" provider(s)");
    return "OK";
}

}  // namespace tu
