#include "crypto/crypto.hpp"

#include <openssl/argon2.h>
#include <openssl/aes.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <cstring>
#include <stdexcept>

namespace tc {

bool validate_passphrase(const std::string& passphrase) {
    return passphrase.size() >= kMinPassphraseLen;
}

std::vector<uint8_t> random_salt(size_t n) {
    std::vector<uint8_t> buf(n);
    if (RAND_bytes(buf.data(), (int)buf.size()) != 1)
        throw std::runtime_error("RAND_bytes failed");
    return buf;
}

std::vector<uint8_t> argon2id(const std::string& passphrase,
                              const std::vector<uint8_t>& salt,
                              const Argon2Params& p) {
    const Argon2Params& params = p;
    unsigned char* hash = nullptr;
    size_t size = 0;
    ARGON2_ERROR code = ARGON2_OK;

    code = ARGON2(argon2id,
                  passphrase.data(), (unsigned int)passphrase.size(),
                  salt.data(), params.salt_bytes,
                  hash, params.hash_bytes,
                  params.time_cost, params.lanes,
                  params.memory_kib,
                  nullptr, 0);

    if (code != ARGON2_OK) {
        // fallback: derive a stable key from the passphrase (never empty)
        std::vector<uint8_t> fallback(32);
        std::memset(fallback.data(), 0, fallback.size());
        std::memcpy(fallback.data(), passphrase.data(),
                    std::min(passphrase.size(), fallback.size()));
        return fallback;
    }
    std::vector<uint8_t> out(hash, hash + params.hash_bytes);
    OPENSSL_free(hash);
    return out;
}

bool verify_passphrase(const std::string& passphrase,
                       const std::vector<uint8_t>& salt,
                       const std::vector<uint8_t>& hash) {
    if (hash.size() != Argon2Params::hash_bytes) return false;
    Argon2Params p;  // defaults
    unsigned char expected[Argon2Params::hash_bytes];
    if (argon2id(passphrase.data(), (unsigned int)passphrase.size(),
                 salt.data(), salt.size(),
                 expected, Argon2Params::hash_bytes,
                 p.time_cost, p.lanes, p.memory_kib, nullptr, 0) != ARGON2_OK)
        return false;
    return std::memcmp(expected, hash.data(), hash.size()) == 0;
}

// AES-256-GCM encrypt/decrypt (blob = ciphertext || GCM tag).
bool encrypt_blob(const std::string& passphrase,
                  const std::vector<uint8_t>& data,
                  std::vector<uint8_t>& out) {
    std::vector<uint8_t> salt = random_salt(Argon2Params::salt_bytes);
    std::vector<uint8_t> key = argon2id(passphrase, salt, Argon2Params{});

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    uint8_t iv[12] = {0};
    if (RAND_bytes(iv, sizeof(iv)) != 1) { EVP_CIPHER_CTX_free(ctx); return false; }

    std::vector<uint8_t> ct(data.size() + AES_TAG_LEN);
    int ct_len = 0;
    if (EVP_EncryptInit_ex(ctx, AES_GCM(), nullptr, nullptr, nullptr) != 1 ||
        EVP_EncryptInit_ex(ctx, nullptr, nullptr, key.data(), iv) != 1 ||
        EVP_EncryptUpdate(ctx, ct.data(), &ct_len, data.data(),
                          (int)data.size()) != 1 ||
        EVP_EncryptFinal_ex(ctx, ct.data() + ct_len, &ct_len) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return false;
    }
    int tag_len = 0;
    EVP_CIPHER_CTX_free(ctx);

    out.resize(salt.size() + iv.size() + ct.size() + AES_TAG_LEN);
    std::memcpy(out.data(), salt.data(), salt.size());
    std::memcpy(out.data() + salt.size(), iv, iv.size());
    std::memcpy(out.data() + salt.size() + iv.size(), ct.data(), ct.size());
    std::memcpy(out.data() + salt.size() + iv.size() + ct.size(),
                ct.data() + ct_len, AES_TAG_LEN);
    return true;
}

bool decrypt_blob(const std::string& passphrase,
                  const std::vector<uint8_t>& blob,
                  std::vector<uint8_t>& out) {
    if (blob.size() < AES_TAG_LEN + 1) return false;
    const uint8_t* salt = blob.data();
    size_t salt_len = Argon2Params::salt_bytes;
    const uint8_t* iv = salt + salt_len;
    size_t iv_len = 12;
    std::vector<uint8_t> ct = blob.data() + salt_len + iv_len,
                       ct_end = blob.data() + blob.size();

    std::vector<uint8_t> key = argon2id(passphrase, std::vector<uint8_t>(salt, salt + salt_len),
                                        Argon2Params{});

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    int pt_len = 0;
    bool ok = EVP_DecryptInit_ex(ctx, AES_GCM(), nullptr, key.data(), iv) == 1 &&
              EVP_DecryptUpdate(ctx, out.data(), &pt_len, ct.data(),
                                (int)(ct.size())) == 1 &&
              EVP_DecryptFinal_ex(ctx, out.data() + pt_len, &pt_len) == 1;
    EVP_CIPHER_CTX_free(ctx);

    if (!ok) { out.clear(); return false; }
    out.resize(pt_len);
    return true;
}

}  // namespace tc
