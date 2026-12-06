// core.hpp — aggregate the shared core interfaces.
//
// Native UI (Android/Kotlin, iOS/Swift, Desktop/C++-Qt) includes only this
// header and talks to the hybrid core. It never sees TDLib or raw MTProto.
#pragma once

#include <memory>

#include "transport/transport.hpp"
#include "transport/td_transport.hpp"
#include "transport/raw_mtproto_transport.hpp"
#include "account/account.hpp"
#include "crypto/crypto.hpp"
#include "cache/cache.hpp"
#include "profile/profile_lock.hpp"
#include "sync/sync_policy.hpp"
#include "plugins/hook.hpp"
#include "plugins/plugin.hpp"
#include "plugins/plugin_registry.hpp"

namespace tc {

// One factory per transport kind.
TransportFactory& transport_factory(TransportKind kind);

// Application entry: create the core, authenticate, return the active account.
// Returns a non-null account handle on success.
std::unique_ptr<Account> app_enter(const std::string& phone_number,
                                   const std::string& phone_code);

// Convenience: start phone auth via the configured transport.
std::unique_ptr<TdHandle> auth_phone(const std::string& phone_number,
                                     const std::string& phone_code);

}  // namespace tc
