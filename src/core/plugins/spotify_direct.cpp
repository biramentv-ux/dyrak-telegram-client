// plugins/spotify_direct.cpp — implementation (AES-CTR via OpenSSL EVP).
#include "spotify_direct.hpp"
#include "../crypto/crypto.hpp"  // tc::forget for key hygiene

#include <openssl/evp.h>

namespace tc {

static const EVP_CIPHER* ctr_cipher_for(size_t key_len) {
    switch (key_len) {
    case 16: return EVP_aes_128_ctr();
    case 24: return EVP_aes_192_ctr();
    case 32: return EVP_aes_256_ctr();
    default: return nullptr;
    }
}

bool aes_ctr_decrypt(const std::vector<uint8_t>& key,
                     const std::vector<uint8_t>& iv,
                     const std::vector<uint8_t>& ciphertext,
                     std::vector<uint8_t>& out) {
    if (iv.size() != 16) return false;  // CTR counter block must be 16 bytes
    const EVP_CIPHER* cipher = ctr_cipher_for(key.size());
    if (!cipher) return false;          // key must be 16/24/32 bytes

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;
    bool ok = false;
    do {
        if (EVP_CipherInit_ex(ctx, cipher, nullptr, nullptr, nullptr, -1) != 1) break;
        // enc=0 => decrypt (CTR is symmetric; enc flag is honoured regardless).
        if (EVP_CipherInit_ex(ctx, nullptr, nullptr, key.data(), iv.data(), 0) != 1) break;
        int outl = 0, finall = 0;
        out.resize(ciphertext.size() + EVP_MAX_BLOCK_LENGTH);
        if (EVP_CipherUpdate(ctx, out.data(), &outl, ciphertext.data(),
                             static_cast<int>(ciphertext.size())) != 1) break;
        if (EVP_CipherFinal_ex(ctx, out.data() + outl, &finall) != 1) break;
        out.resize(outl + finall);
        ok = true;
    } while (false);
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) out.clear();
    return ok;
}

StreamDecoder::StreamDecoder(std::vector<uint8_t> key, std::vector<uint8_t> iv) {
    if (iv.size() != 16) return;
    const EVP_CIPHER* cipher = ctr_cipher_for(key.size());
    if (!cipher) return;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return;
    if (EVP_CipherInit_ex(ctx, cipher, nullptr, nullptr, nullptr, -1) != 1 ||
        EVP_CipherInit_ex(ctx, nullptr, nullptr, key.data(), iv.data(), 0) != 1) {
        EVP_CIPHER_CTX_free(ctx);
        return;
    }
    ctx_ = ctx;
}

bool StreamDecoder::decrypt_chunk(const std::vector<uint8_t>& ciphertext, std::vector<uint8_t>& out) {
    if (!ctx_) return false;
    EVP_CIPHER_CTX* ctx = static_cast<EVP_CIPHER_CTX*>(ctx_);
    int outl = 0;
    out.resize(ciphertext.size() + EVP_MAX_BLOCK_LENGTH);
    if (EVP_CipherUpdate(ctx, out.data(), &outl, ciphertext.data(),
                         static_cast<int>(ciphertext.size())) != 1) {
        out.clear();
        return false;
    }
    out.resize(outl);
    return true;
}

StreamDecoder::~StreamDecoder() {
    if (ctx_) EVP_CIPHER_CTX_free(static_cast<EVP_CIPHER_CTX*>(ctx_));
}

SpotifyDirectPlugin::SpotifyDirectPlugin(PluginManifest manifest) : Plugin(std::move(manifest)) {}

std::string SpotifyDirectPlugin::inspect() const {
    return std::string("spotydown ") + manifest().version;
}

void SpotifyDirectPlugin::set_backend(StreamFetcher fetcher, KeyProvider keys) {
    fetch_ = std::move(fetcher);
    keys_ = std::move(keys);
}

DownloadResult SpotifyDirectPlugin::download(const std::string& track_id, size_t chunk_size, size_t chunks) {
    DownloadResult res;
    if (!fetch_ || !keys_) {
        res.error = "backend not wired (fetcher/key provider missing)";
        return res;
    }
    if (track_id.empty() || chunk_size == 0 || chunks == 0) {
        res.error = "invalid download parameters";
        return res;
    }
    // Acquire the track key + IV from the injected key provider (never logged).
    std::vector<uint8_t> key, iv;
    keys_(track_id, key, iv);
    if (key.empty() || iv.size() != 16) {
        res.error = "key provider returned no key/iv";
        return res;
    }
    StreamDecoder decoder(key, iv);
    if (!decoder.valid()) {
        res.error = "decoder init failed (bad key/iv)";
        forget(key);  // hygiene: wipe key even on failure
        return res;
    }
    // Pull + decrypt chunks in order; stop at the first fetch failure.
    for (size_t i = 0; i < chunks; ++i) {
        auto enc = fetch_(track_id, i * chunk_size, chunk_size);
        if (enc.empty()) {
            res.error = "fetch returned no bytes at chunk " + std::to_string(i);
            forget(key);
            return res;
        }
        std::vector<uint8_t> plain;
        if (!decoder.decrypt_chunk(enc, plain)) {
            res.error = "chunk decrypt failed";
            forget(key);
            return res;
        }
        res.data.insert(res.data.end(), plain.begin(), plain.end());
        res.progress.bytes_done += plain.size();
    }
    res.progress.bytes_total = res.progress.bytes_done;  // known after full pull
    res.ok = true;
    forget(key);  // hygiene: wipe key after use
    return res;
}

}  // namespace tc
