#include "crypto.h"

#include <bcrypt.h>
#include <wincrypt.h>

namespace tu::crypto {
namespace {

constexpr size_t kCoordSize = 32;
constexpr size_t kX963Size = 1 + 2 * kCoordSize;
constexpr size_t kRawSignatureSize = 2 * kCoordSize;
constexpr size_t kSha256Size = 32;

// Imports a P-256 public key; returns nullptr on failure. Caller destroys the key.
BCRYPT_KEY_HANDLE ImportPublicKey(const std::vector<BYTE>& x963) {
    if (x963.size() != kX963Size || x963[0] != 0x04) {
        return nullptr;
    }
    std::vector<BYTE> blob(sizeof(BCRYPT_ECCKEY_BLOB) + 2 * kCoordSize);
    auto* header = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
    header->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    header->cbKey = static_cast<ULONG>(kCoordSize);
    memcpy(blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), x963.data() + 1, 2 * kCoordSize);

    BCRYPT_KEY_HANDLE key = nullptr;
    NTSTATUS status = BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, nullptr,
                                          BCRYPT_ECCPUBLIC_BLOB, &key, blob.data(),
                                          static_cast<ULONG>(blob.size()), 0);
    return BCRYPT_SUCCESS(status) ? key : nullptr;
}

}  // namespace

std::vector<BYTE> RandomBytes(size_t count) {
    std::vector<BYTE> data(count);
    NTSTATUS status = BCryptGenRandom(nullptr, data.data(), static_cast<ULONG>(count),
                                      BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    return BCRYPT_SUCCESS(status) ? data : std::vector<BYTE>{};
}

std::string Base64Encode(const std::vector<BYTE>& data) {
    const DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    DWORD size = 0;
    if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()), flags, nullptr, &size)) {
        return "";
    }
    std::string text(size, '\0');
    if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()), flags, text.data(), &size)) {
        return "";
    }
    text.resize(size);  // drops the terminating NUL
    return text;
}

std::optional<std::vector<BYTE>> Base64Decode(const std::string& text) {
    DWORD size = 0;
    const DWORD len = static_cast<DWORD>(text.size());
    if (text.empty() ||
        !CryptStringToBinaryA(text.c_str(), len, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr)) {
        return std::nullopt;
    }
    std::vector<BYTE> data(size);
    if (!CryptStringToBinaryA(text.c_str(), len, CRYPT_STRING_BASE64, data.data(), &size, nullptr,
                              nullptr)) {
        return std::nullopt;
    }
    data.resize(size);
    return data;
}

std::vector<BYTE> Sha256(const std::vector<BYTE>& data) {
    std::vector<BYTE> hash(kSha256Size);
    NTSTATUS status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                                 const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()),
                                 hash.data(), static_cast<ULONG>(hash.size()));
    return BCRYPT_SUCCESS(status) ? hash : std::vector<BYTE>{};
}

bool IsValidP256PublicKey(const std::vector<BYTE>& x963) {
    BCRYPT_KEY_HANDLE key = ImportPublicKey(x963);
    if (key == nullptr) {
        return false;
    }
    BCryptDestroyKey(key);
    return true;
}

bool VerifySignature(const std::vector<BYTE>& x963PublicKey, const std::vector<BYTE>& message,
                     const std::vector<BYTE>& rawSignature) {
    if (rawSignature.size() != kRawSignatureSize) {
        return false;
    }
    std::vector<BYTE> hash = Sha256(message);
    if (hash.empty()) {
        return false;
    }
    BCRYPT_KEY_HANDLE key = ImportPublicKey(x963PublicKey);
    if (key == nullptr) {
        return false;
    }
    NTSTATUS status = BCryptVerifySignature(key, nullptr, hash.data(), static_cast<ULONG>(hash.size()),
                                   const_cast<PUCHAR>(rawSignature.data()),
                                   static_cast<ULONG>(rawSignature.size()), 0);
    BCryptDestroyKey(key);
    return BCRYPT_SUCCESS(status);
}

}  // namespace tu::crypto
