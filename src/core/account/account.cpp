#include "account/account.hpp"

#include <algorithm>
#include <stdexcept>

namespace tc {

AccountRegistry::~AccountRegistry() = default;

std::unique_ptr<Account> AccountRegistry::add_account(const std::string& name,
                                                      const std::string& storage_dir) {
    auto account = std::make_unique<Account>();
    account->name = name;
    account->storage_dir = storage_dir;
    account->transport = TransportFactory(TransportKind::TdLib).create();
    Account* raw = account.get();
    accounts_.push_back(std::move(account));
    active_user_id_ = 0;  // switching the active account restarts the process
    return std::unique_ptr<Account>(raw);
}

const Account* AccountRegistry::get(int64_t user_id) const {
    for (const auto& a : accounts_)
        if (a->user_id == user_id) return a.get();
    return nullptr;
}

const Account* AccountRegistry::activate(int64_t user_id) {
    for (auto& a : accounts_)
        if (a->user_id == user_id) { a->is_active = true; active_user_id_ = user_id; return a.get(); }
    return nullptr;
}

std::vector<Account*> AccountRegistry::all() {
    std::vector<Account*> out;
    for (auto& a : accounts_) out.push_back(a.get());
    return out;
}

}  // namespace tc
