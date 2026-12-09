#pragma once
#include <winsock2.h>

#include <cstdint>
#include <functional>
#include <string>
#include <thread>

#include "pipe_server.h"

namespace tu {

// TCP server for the Mac client. Protocol (one line each, '\n' terminated):
//   server: "TU1 NONCE <base64 32 bytes>"   or  "ERR <code>"
//   client: "UNLOCK <base64 64-byte raw ECDSA signature>"
//   server: "OK"  or  "ERR <code>"
// Signed message = "touchUnlock-v1:" || nonce (raw bytes), ECDSA P-256 / SHA-256.
//
// While no Mac is paired the greeting is "ERR not-paired" and the client may go on with
//   client: "PAIR <base64 public key> <base64 UTF-8 Mac name>"
//   server: "OK"  or  "ERR <code>"      (after the user answered the dialog)
//
// A UDP socket on the same port answers the Mac app's broadcasts ("TU1 DISCOVER",
// "TU1 FIND <key id>"). See docs/protocol.md.
class NetServer {
public:
    explicit NetServer(PipeServer& pipes) : pipes_(pipes) {}
    NetServer(const NetServer&) = delete;
    NetServer& operator=(const NetServer&) = delete;
    ~NetServer();

    bool Start(uint16_t port);
    void Stop();

    // Called when a Mac has been sent a nonce, i.e. Touch ID is up on it (set before Start).
    void SetOnMacAsking(std::function<void()> callback) { onMacAsking_ = std::move(callback); }

private:
    void AcceptLoop();
    void DiscoveryLoop();
    void HandleClient(SOCKET client, const std::wstring& peer);
    void HandlePairing(SOCKET client, const std::wstring& peer);
    // Returns the reply line for a verified client ("OK" or "ERR <code>").
    std::string Unlock(const std::wstring& peer);

    PipeServer& pipes_;
    std::function<void()> onMacAsking_;
    SOCKET listener_ = INVALID_SOCKET;
    SOCKET discovery_ = INVALID_SOCKET;
    std::thread thread_;
    std::thread discoveryThread_;
};

}  // namespace tu
