#include "crypto/crypto.hpp"

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <stdexcept>

namespace tc {
namespace {
constexpr size_t salt_len = 16, iv_len = 12, tag_len = 16;
struct Key {
    std::vector<uint8_t> bytes;
    ~Key() { if (!bytes.empty()) OPENSSL_cleanse(bytes.data(), bytes.size()); }
};
using Cipher = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;
}

bool validate_passphrase(const std::string& passphrase) {
    return passphrase.size() >= kMinPassphraseLen && passphrase.size() <= 4096;
}

std::vector<uint8_t> random_salt(size_t n) {
    if (n == 0 || n > 1024) throw std::invalid_argument("Invalid random byte count");
    std::vector<uint8_t> out(n);
    if (RAND_bytes(out.data(), static_cast<int>(n)) != 1)
        throw std::runtime_error("Randomness unavailable");
    return out;
}

std::vector<uint8_t> argon2id(const std::string& passphrase,
                             const std::vector<uint8_t>& salt, const Argon2Params& p) {
    if (!validate_passphrase(passphrase) || salt.size() != p.salt_bytes ||
        salt.size() < 16 || salt.size() > 64 || p.hash_bytes != 32 ||
        p.lanes < 1 || p.lanes > 8 || p.time_cost < 1 || p.time_cost > 10 ||
        p.memory_kib < 8 * p.lanes || p.memory_kib > 256 * 1024)
        throw std::invalid_argument("Invalid Argon2id settings");
    std::unique_ptr<EVP_KDF, decltype(&EVP_KDF_free)> kdf(EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr), EVP_KDF_free);
    if (!kdf) throw std::runtime_error("Argon2id unavailable");
    std::unique_ptr<EVP_KDF_CTX, decltype(&EVP_KDF_CTX_free)> ctx(EVP_KDF_CTX_new(kdf.get()), EVP_KDF_CTX_free);
    if (!ctx) throw std::runtime_error("Cannot initialize Argon2id");
    uint32_t iter=p.time_cost, mem=p.memory_kib, lanes=p.lanes, threads=1;
    OSSL_PARAM args[] = {
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_PASSWORD, const_cast<char*>(passphrase.data()), passphrase.size()),
        OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, const_cast<uint8_t*>(salt.data()), salt.size()),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER, &iter),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST,&mem),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES,&lanes),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_THREADS,&threads),
        OSSL_PARAM_construct_end()
    };
    Key key{std::vector<uint8_t>(p.hash_bytes)};
    if (EVP_KDF_derive(ctx.get(),key.bytes.data(),key.bytes.size(),args) != 1)
        throw std::runtime_error("Argon2id derivation failed");
    return std::move(key.bytes);
}

bool verify_passphrase(const std::string& p, const std::vector<uint8_t>& salt, const std::vector<uint8_t>& hash) {
    if(hash.size() != Argon2Params{}.hash_bytes) return false;
    try {
        Key key{argon2id(p,salt,{})};
        return CRYPTO_memcmp(key.bytes.data(),hash.data(),hash.size()) == 0;
    } catch (const std::exception&) { return false; }
}

bool encrypt_blob(const std::string& passphrase, const std::vector<uint8_t>& data, std::vector<uint8_t>& out) {
    constexpr auto overhead = salt_len + iv_len + tag_len;
    if(data.size() > static_cast<size_t>(std::numeric_limits<int>::max()) - overhead) return false;
    try {
        auto salt=random_salt(salt_len), iv=random_salt(iv_len);
        Key key{argon2id(passphrase,salt,{})};
        Cipher ctx(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
        std::vector<uint8_t> dst(overhead+data.size());
        std::copy(salt.begin(),salt.end(),dst.begin());
        std::copy(iv.begin(),iv.end(),dst.begin()+salt_len);
        auto* ct=dst.data()+salt_len+iv_len;
        int n=0, tail=0;
        if(!ctx || EVP_EncryptInit_ex(ctx.get(),EVP_aes_256_gcm(),nullptr,key.bytes.data(),iv.data()) != 1 ||
           (!data.empty() && EVP_EncryptUpdate(ctx.get(),ct,&n,data.data(),static_cast<int>(data.size())) != 1) ||
           EVP_EncryptFinal_ex(ctx.get(),ct+n,&tail) != 1 ||
           static_cast<size_t>(n+tail)!=data.size() ||
           EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_GET_TAG,tag_len,ct+data.size()) != 1) return false;
        out.swap(dst);
        return true;
    } catch(const std::exception&) { return false; }
}

bool decrypt_blob(const std::string& passphrase, const std::vector<uint8_t>& blob, std::vector<uint8_t>& out) {
    // Never leave previously decrypted plaintext in the output on auth failure.
    // In-place decryption is not supported: reject it without mutating input.
    if (&blob == &out) return false;
    if (!out.empty()) OPENSSL_cleanse(out.data(), out.size());
    out.clear();
    constexpr auto overhead=salt_len+iv_len+tag_len;
    if(blob.size()<overhead || blob.size()-overhead>static_cast<size_t>(std::numeric_limits<int>::max())) return false;
    try {
        const auto size=blob.size()-overhead;
        std::vector<uint8_t> salt(blob.begin(),blob.begin()+salt_len);
        auto* iv=blob.data()+salt_len;
        auto* ct=iv+iv_len;
        std::array<uint8_t,tag_len> tag{};
        std::copy(ct+size, ct+size+tag_len, tag.begin());
        Key key{argon2id(passphrase,salt,{})};
        Key pt{std::vector<uint8_t>(size+tag_len)};
        Cipher ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
        int n=0,tail=0;
        if(!ctx || EVP_DecryptInit_ex(ctx.get(),EVP_aes_256_gcm(),nullptr,key.bytes.data(),iv) != 1 ||
           (size && EVP_DecryptUpdate(ctx.get(),pt.bytes.data(),&n,ct,static_cast<int>(size)) != 1) ||
           EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_SET_TAG,tag_len,tag.data()) != 1 ||
           EVP_DecryptFinal_ex(ctx.get(),pt.bytes.data()+n,&tail) != 1) return false;
        pt.bytes.resize(static_cast<size_t>(n+tail)); out.swap(pt.bytes);
        return true;
    } catch(const std::exception&) { return false; }
}

void forget(std::string& secret) {
    if(!secret.empty()) OPENSSL_cleanse(secret.data(),secret.size());
    secret.clear();
}

void forget(std::vector<uint8_t>& secret) {
    if(!secret.empty()) OPENSSL_cleanse(secret.data(),secret.size());
    secret.clear();
}
}
