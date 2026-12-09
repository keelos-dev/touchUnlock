#pragma once
#include <winsock2.h>

#include <cstdint>
#include <string>
#include <thread>

#include "pipe_server.h"

namespace tu {

// TCP server for the Mac client. Protocol (one line each, '\n' terminated):
//   server: "TU1 NONCE <base64 32 bytes>"   or  "ERR <code>"
//   client: "UNLOCK <base64 64-byte raw ECDSA signature>"
//   server: "OK"  or  "ERR <code>"
// Signed message = "touchUnlock-v1:" || nonce (raw bytes), ECDSA P-256 / SHA-256.
// See docs/protocol.md.
class NetServer {
public:
    explicit NetServer(PipeServer& pipes) : pipes_(pipes) {}
    NetServer(const NetServer&) = delete;
    NetServer& operator=(const NetServer&) = delete;
    ~NetServer();

    bool Start(uint16_t port);
    void Stop();

private:
    void AcceptLoop();
    void HandleClient(SOCKET client, const std::wstring& peer);
    // Returns the reply line for a verified client ("OK" or "ERR <code>").
    std::string Unlock(const std::wstring& peer);

    PipeServer& pipes_;
    SOCKET listener_ = INVALID_SOCKET;
    std::thread thread_;
};

}  // namespace tu
