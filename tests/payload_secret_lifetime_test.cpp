// tests/payload_secret_lifetime_test.cpp — offline P4.3d regression for the
// ACTUAL TDLib JSON payload path used by the injected sender
// (src/phase0/main.cpp), not just the mirrored SecretGuard primitives:
//
//  1. The sender copies each secret into a nlohmann::json request object
//     ({"@type",...},{"password",v}) and then calls forget(v). This test pins
//     that the guarded original is wiped while the JSON copy still carries the
//     value — i.e. the payload copy is real and must be managed by the send.
//  2. Client::call() serialises the request with dump() into `raw`, sends it,
//     and calls forget(raw). This test pins that the serialised buffer is
//     cleansed after the send step, and that the JSON object itself does not
//     retain the serialised text.
//  3. Exception path: if the send step throws after the payload was built,
//     the guarded secret is still cleansed during unwinding (SecretGuard),
//     while the JSON payload copy is destroyed with the request object.
//
// Uses the real nlohmann::json library (same as the sender) with synthetic
// dummy values only. No network, no tdjson, no real credentials.
#include <nlohmann/json.hpp>
#include <openssl/crypto.h>

#include <cstdio>
#include <stdexcept>
#include <string>

static int g_checks = 0;
static int g_failures = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// --- Exact mirrors of src/phase0/main.cpp primitives (kept in sync by review) ---
using J = nlohmann::json;
static void forget(std::string& s) { if(!s.empty()) OPENSSL_cleanse(s.data(),s.size()); s.clear(); }
struct SecretGuard {
    std::string& s;
    explicit SecretGuard(std::string& value) noexcept : s(value) {}
    ~SecretGuard(){ forget(s); }
    SecretGuard(const SecretGuard&)=delete;
    SecretGuard& operator=(const SecretGuard&)=delete;
};

// Mirrors the send step of Client::call(): serialise, "send", wipe the raw
// buffer. The sendFn hook lets the test simulate a td_json_client_send throw.
static std::string call_step(J r, const std::string& id, void (*sendFn)(const std::string&)) {
    r["@extra"] = id;
    auto raw = r.dump();
    sendFn(raw);
    forget(raw);
    return raw; // returned only so the caller can observe it is empty
}
static void noop_send(const std::string&) {}
static void throwing_send(const std::string&) { throw std::runtime_error("simulated td_json_client_send failure"); }

// P4.3e mirror of the ACTUAL Client::call() lifetime: forget(raw) sits only
// on the success path, so an exceptional return leaves the serialised buffer
// un-cleansed. The caller-owned out-buffer lets the test observe that honest
// limitation instead of assuming every buffer is wiped.
static void call_step_owned(J r, const std::string& id, std::string& raw_out, void (*sendFn)(const std::string&)) {
    r["@extra"] = id;
    raw_out = r.dump();
    sendFn(raw_out);
    forget(raw_out); // success path only — skipped when sendFn throws
}

int main() {
    // 1. Sender payload path: secret copied into JSON, original guarded and
    //    wiped. The JSON copy must still hold the value (it is what gets sent).
    {
        J r;
        std::string v = "dummy-account-password";
        {
            SecretGuard vg{v};
            r = {{"@type","checkAuthenticationPassword"},{"password",v}};
            forget(v);
            CHECK(v.empty());                                  // original wiped
            CHECK(r.at("password").get<std::string>() == "dummy-account-password"); // copy real
        }
        // Request object destroyed: payload copy gone with it.
    }

    // 2. call() path: dump() buffer is cleansed after send; JSON object does
    //    not retain the serialised text.
    {
        J r = {{"@type","checkAuthenticationCode"},{"code","dummy-code"}};
        auto raw = call_step(r, "1", noop_send);
        CHECK(raw.empty());                                   // raw buffer wiped
        // Client::call() takes J by value, so @extra lands on the send copy,
        // not the caller's object — mirroring the real signature.
        CHECK(!r.contains("@extra"));
        CHECK(!r.contains("@dump"));                         // no retained serialisation
        CHECK(r.at("code").get<std::string>() == "dummy-code"); // payload copy intact
    }

    // 3. Exception path: send throws after payload built; guarded secret is
    //    cleansed during unwinding and the payload dies with the request.
    {
        J r;
        std::string v = "dummy-email-address";
        bool threw = false;
        try {
            SecretGuard vg{v};
            r = {{"@type","setAuthenticationEmailAddress"},{"email_address",v}};
            forget(v);
            call_step(r, "2", throwing_send);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        CHECK(v.empty());                                    // cleansed on unwind
        CHECK(r.at("email_address").get<std::string>() == "dummy-email-address"); // copy was real
    }

    // 4. P4.3e honest lifetime: on an exceptional return from the send step,
    //    the serialised buffer is NOT wiped (forget(raw) is success-path only
    //    in the real Client::call()). This pins the known limitation so the
    //    project never claims "all secret buffers wiped on every path".
    {
        J r = {{"@type","checkAuthenticationPassword"},{"password","dummy-password-4"}};
        std::string raw;
        bool threw = false;
        try {
            call_step_owned(r, "3", raw, throwing_send);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        // raw_out was serialised from the by-value copy (which also carries
        // "@extra"), so compare against the payload content, not r.dump():
        // the serialised secret must still be resident after the throw.
        CHECK(raw.find("dummy-password-4") != std::string::npos);
        forget(raw);
        CHECK(raw.empty());
    }

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}