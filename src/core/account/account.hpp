// account/account.hpp — accounts + session isolation.
//
// One Transport per account, each with its own storage dir + session. Real
// isolation between accounts (ADR-0001 §5, like dyrakDGram "one active account,
// switching restarts the process").
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../transport/transport.hpp"

namespace tc {

// A single Telegram account. Owns its transport + storage dir.
struct Account {
    int64_t user_id = 0;                 // server-side user id (from getMe)
    std::string name;                    // display name
    std::string storage_dir;             // per-account sandbox path
    std::unique_ptr<Transport> transport;  // one transport per account
    bool is_active = false;
};

// Active-account selector. Switching the active account is a deliberate action
// that restarts the process (matching dyrakDGram's documented behavior).
class AccountRegistry {
public:
    ~AccountRegistry();

    // Register a new account (creates its storage dir + transport).
    std::unique_ptr<Account> add_account(const std::string& name,
                                         const std::string& storage_dir);

    // Look up an account by user id.
    const Account* get(int64_t user_id) const;

    // Set the active account (returns it, or null if none).
    const Account* activate(int64_t user_id);

    // List all registered accounts.
    std::vector<Account*> all();

private:
    std::vector<std::unique_ptr<Account>> accounts_;
    int64_t active_user_id_ = 0;  // 0 == none
};

}  // namespace tc
