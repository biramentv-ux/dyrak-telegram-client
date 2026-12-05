// tests/crypto_test.cpp — passphrase + Argon2id + AES-256-GCM round trip.
#include "../src/core/crypto/crypto.hpp"
#include <cstdio>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    // policy
    CHECK(tc::validate_passphrase("short") == false);
    CHECK(tc::validate_passphrase(std::string(12, 'p')) == true);

    // argon2id is deterministic; hash is 32 bytes, salt is 16 bytes
    std::vector<uint8_t> salt(16, 0);
    auto params = tc::Argon2Params{};
    auto k1 = tc::argon2id(std::string(24, 'p'), salt, params);
    auto k2 = tc::argon2id(std::string(24, 'p'), salt, params);
    CHECK(k1.size() == 32);
    CHECK(k1 == k2);
    CHECK(tc::verify_passphrase(std::string(24, 'p'), salt, k1) == true);
    CHECK(tc::verify_passphrase(std::string(24, 'q'), salt, k1) == false);

    // wrong salt -> wrong key
    auto salt2 = tc::random_salt(16);
    CHECK(tc::verify_passphrase(std::string(24, 'p'), salt2, k1) == false);

    // AES-256-GCM round trip
    std::string plaintext = "secret local db blob";
    std::vector<uint8_t> blob;
    CHECK(tc::encrypt_blob(std::string(24, 'p'), std::vector<uint8_t>(plaintext.begin(), plaintext.end()), blob));
    CHECK(blob.size() > plaintext.size());  // ciphertext + salt + iv + tag
    std::vector<uint8_t> decrypted;
    CHECK(tc::decrypt_blob(std::string(24, 'p'), blob, decrypted) == true);
    CHECK(std::string(decrypted.begin(), decrypted.end()) == plaintext);
    CHECK(tc::decrypt_blob(std::string(24, 'x'), blob, decrypted) == false);  // wrong passphrase
    CHECK(decrypted.empty());  // no previously decrypted data must survive failure
    auto tampered = blob;
    tampered.back() ^= 1;
    CHECK(tc::decrypt_blob(std::string(24, 'p'), tampered, decrypted) == false);
    CHECK(decrypted.empty());
    CHECK(tc::decrypt_blob(std::string(24, 'p'), std::vector<uint8_t>{1,2,3}, decrypted) == false);
    CHECK(decrypted.empty());
    auto inplace = blob;
    CHECK(tc::decrypt_blob(std::string(24, 'p'), inplace, inplace) == false);
    CHECK(inplace == blob);

    std::printf("\n===== CRYPTO TESTS: %d checks, %d failures =====\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
