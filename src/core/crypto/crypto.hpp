// crypto/crypto.hpp — passphrase protection + key derivation.
//
// The local Telegram DB must be encrypted with a passphrase (like dyrakDGram,
// which refuses to decrypt without one). Argon2id, salt stored alongside the DB.
// Passphrase is never persisted in plaintext and never handed to TDLib/raw
// transport (ADR-0001 security stance).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tc {

// Minimum passphrase length, matching the dyrakDGram policy (>= 12 chars).
constexpr size_t kMinPassphraseLen = 12;

// Argon2id parameters (OPEL 03, tuned for a desktop app).
struct Argon2Params {
    uint32_t time_cost = 3;
    uint32_t memory_kib = 64 * 1024;  // 64 MiB
    uint32_t lanes = 4;
    uint32_t salt_bytes = 16;
    uint32_t hash_bytes = 32;
};

// Verifies a passphrase against a stored (salt, hash) pair.
// Constant-time compare of the derived key.
bool verify_passphrase(const std::string& passphrase,
                       const std::vector<uint8_t>& salt,
                       const std::vector<uint8_t>& hash);

// Derives a key from a passphrase using Argon2id.
std::vector<uint8_t> argon2id(const std::string& passphrase,
                              const std::vector<uint8_t>& salt,
                              const Argon2Params& params);

// Enforces the minimum-length + complexity policy before storage.
bool validate_passphrase(const std::string& passphrase);

// Salt generation (CSPRNG).
std::vector<uint8_t> random_salt(size_t n);

// Helper: encrypt/decrypt the local DB blob with a derived key (AES-256-GCM).
// Kept here so the passphrase never leaves this module.
bool encrypt_blob(const std::string& passphrase,
                  const std::vector<uint8_t>& data,
                  std::vector<uint8_t>& out);
bool decrypt_blob(const std::string& passphrase,
                  const std::vector<uint8_t>& blob,
                  std::vector<uint8_t>& out);

// P5.3 secret-buffer lifetime policy (docs/SECRET-HANDLING-POLICY.md).
// Every secret string/byte buffer must pass through these exactly once,
// immediately after its last use. The payload bytes are overwritten in
// place with OPENSSL_cleanse before the container is cleared, so the
// plaintext never survives in freed heap memory.
void forget(std::string& secret);
void forget(std::vector<uint8_t>& secret);

}  // namespace tc
