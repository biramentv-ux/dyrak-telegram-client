#include "core.hpp"

namespace tc {

// Single global factory, selected at startup (build flag / env).
namespace {
    TransportFactory& factory() {
        static TransportFactory f(TransportKind::TdLib);  // default: official, low-risk
        return f;
    }
}

TransportFactory& transport_factory(TransportKind kind) {
    // A real impl would read a config/env here; returned factory is process-global.
    return factory();
}

std::unique_ptr<TdHandle> auth_phone(const std::string& phone_number,
                                     const std::string& phone_code) {
    return transport_factory(TransportKind::TdLib).create()->start_phone_auth(phone_number, phone_code);
}

std::unique_ptr<Account> app_enter(const std::string& phone_number,
                                   const std::string& phone_code) {
    // 1. create account + transport
    // 2. start phone auth (MVP-001 §3.2)
    // 3. getMe -> user_id; validate
    // 4. return active account
    auto account = std::make_unique<Account>();
    Account* raw = account.get();
    raw->transport = TransportFactory(TransportKind::TdLib).create();
    auto handle = auth_phone(phone_number, phone_code);
    (void)handle;  // full getMe + validation in the native binding layer
    return std::unique_ptr<Account>(raw);
}

}  // namespace tc
