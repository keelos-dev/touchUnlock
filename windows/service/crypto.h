#pragma once
#include <windows.h>

#include <optional>
#include <string>
#include <vector>

namespace tu::crypto {

// Cryptographically random bytes; empty on failure.
std::vector<BYTE> RandomBytes(size_t count);

std::string Base64Encode(const std::vector<BYTE>& data);
std::optional<std::vector<BYTE>> Base64Decode(const std::string& text);

// SHA-256 of data (32 bytes); empty on failure.
std::vector<BYTE> Sha256(const std::vector<BYTE>& data);

// True if x963 is a valid uncompressed P-256 public key (04 || X || Y).
bool IsValidP256PublicKey(const std::vector<BYTE>& x963);

// Verifies an ECDSA P-256 / SHA-256 signature.
// rawSignature is r || s (64 bytes), as produced by CryptoKit `rawRepresentation`.
bool VerifySignature(const std::vector<BYTE>& x963PublicKey, const std::vector<BYTE>& message,
                     const std::vector<BYTE>& rawSignature);

}  // namespace tu::crypto
