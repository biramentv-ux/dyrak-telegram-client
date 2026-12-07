// plugins/spotify_direct.hpp — Spotify direct-download plugin (SpotyDown).
//
// Decodes Spotify's encrypted audio stream and provides it for download.
// Spotify serves audio as AES-CTR-encrypted chunks from its CDN; the per-track
// key + IV are delivered by the key-delivery (EME) subsystem and a file id /
// manifest is resolved from the API. This module implements the DECODE side
// (AES-CTR chunk decryption, on the fly) and the download pipeline; the actual
// network fetch + key acquisition are injected (fetcher/key-provider callbacks),
// so the whole pipeline is offline-testable with no credentials and no Spotify
// account (tests/spotify_direct_test.cpp).
//
// Capability model (SDK-001): the plugin is Cap_Inspector (read-only metadata)
// plus a download capability that writes to a local save path. It never sends
// to Telegram and holds no Telegram entitlement.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "plugin.hpp"

namespace tc {

// One-shot AES-CTR decrypt (OpenSSL EVP). CTR is symmetric, so the same call
// encrypts or decrypts. key: 16/24/32 bytes; iv: 16 bytes (counter block).
// Returns true on success, filling `out`; false on bad key/iv length or cipher
// failure. Used by tests with known vectors and by StreamDecoder.
bool aes_ctr_decrypt(const std::vector<uint8_t>& key,
                     const std::vector<uint8_t>& iv,
                     const std::vector<uint8_t>& ciphertext,
                     std::vector<uint8_t>& out);

// Stateful sequential chunk decoder. Holds one AES-CTR context and decrypts
// chunks in order (the CTR counter auto-increments across update calls), so a
// streamed file is decrypted chunk-by-chunk with bounded memory. Construct with
// the track key + IV; call decrypt_chunk() per received chunk.
class StreamDecoder {
public:
    StreamDecoder(std::vector<uint8_t> key, std::vector<uint8_t> iv);
    // Decrypts one chunk, appending plaintext to `out`. Returns false if the
    // cipher context could not be created or the update failed (e.g. bad key).
    bool decrypt_chunk(const std::vector<uint8_t>& ciphertext, std::vector<uint8_t>& out);
    bool valid() const noexcept { return ctx_ != nullptr; }
    ~StreamDecoder();

private:
    void* ctx_ = nullptr;  // EVP_CIPHER_CTX* (kept as void* to avoid header leak)
};

// Download progress accounting.
struct DownloadProgress {
    size_t bytes_done = 0;
    size_t bytes_total = 0;  // 0 = unknown length
    double percent() const { return bytes_total ? 100.0 * double(bytes_done) / double(bytes_total) : 0.0; }
};

// Result of a download attempt.
struct DownloadResult {
    bool ok = false;
    std::vector<uint8_t> data;     // decrypted plaintext audio bytes
    DownloadProgress progress;
    std::string error;             // reason when !ok
};

// Injected stream fetcher: given a track id and the byte range/offset to fetch,
// returns the encrypted chunk bytes. Tests supply a mock; the real backend wraps
// an HTTP range GET against Spotify's CDN. Secrets (key/iv) are never in here.
using StreamFetcher = std::function<std::vector<uint8_t>(const std::string& track_id, size_t offset, size_t length)>;

// Injected key provider: given a track id, returns the 16-byte AES key and
// 16-byte IV used to decrypt its stream. Tests supply constants; the real
// backend calls the key-delivery (EME) subsystem. Never logs the key.
using KeyProvider = std::function<void(const std::string& track_id, std::vector<uint8_t>& key, std::vector<uint8_t>& iv)>;

// The SpotyDown plugin. Implements the SDK Plugin contract (manifest, inspect)
// plus a download() pipeline that decodes the stream via injected fetcher/key.
class SpotifyDirectPlugin : public Plugin {
public:
    // Builds the plugin with its manifest (id "spotydown", signed per P12).
    explicit SpotifyDirectPlugin(PluginManifest manifest);

    // Read-only metadata (SDK inspector): "spotydown <version>".
    std::string inspect() const override;

    // Wires the injected backend (fetcher + key provider). Must be set before
    // download(); download() refuses safely when either is missing.
    void set_backend(StreamFetcher fetcher, KeyProvider keys);

    // Downloads + decrypts the track. `chunks` is how many fixed-size chunks to
    // pull (the fetcher is called per chunk). Returns a DownloadResult; on
    // failure (no backend, empty track, fetch error) ok=false with `error`.
    DownloadResult download(const std::string& track_id, size_t chunk_size, size_t chunks);

    const PluginManifest& manifest() const { return manifest_; }

private:
    StreamFetcher fetch_;
    KeyProvider keys_;
};

}  // namespace tc
