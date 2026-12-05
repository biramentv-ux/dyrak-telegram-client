#include "core.hpp"

namespace tc {

TransportFactory& transport_factory(TransportKind kind) {
    static TransportFactory td(TransportKind::TdLib);
    static TransportFactory raw(TransportKind::RawMtProto);
    return kind == TransportKind::TdLib ? td : raw;
}

std::unique_ptr<TdHandle> auth_phone(const std::string&, const std::string&) {
    return nullptr; // old synchronous API is not the Phase 0 state machine
}

std::unique_ptr<Account> app_enter(const std::string&, const std::string&) {
    return nullptr; // never present a fabricated authenticated account
}
}
