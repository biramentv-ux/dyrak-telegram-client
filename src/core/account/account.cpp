#include "account/account.hpp"

#include <algorithm>
#include <stdexcept>

namespace tc {

AccountRegistry::~AccountRegistry() = default;

Account* AccountRegistry::add_account(const std::string& name,
                                                      const std::string& storage_dir) {
    auto account = std::make_unique<Account>();
    account->name = name;
    account->storage_dir = storage_dir;
    account->transport = TransportFactory(TransportKind::TdLib).create();
    Account* raw = account.get();
    accounts_.push_back(std::move(account));
    return raw;  // lifetime owned by this registry
}

const Account* AccountRegistry::get(int64_t user_id) const {
    if (user_id <= 0) return nullptr;
    for (const auto& a : accounts_)
        if (a->user_id == user_id) return a.get();
    return nullptr;
}

const Account* AccountRegistry::activate(int64_t user_id) {
    const auto* selected=get(user_id);
    if (!selected) return nullptr;
    for (auto& a : accounts_) a->is_active = (a.get() == selected);
    active_user_id_=user_id;
    return selected;
}

std::vector<Account*> AccountRegistry::all() {
    std::vector<Account*> out;
    for (auto& a : accounts_) out.push_back(a.get());
    return out;
}

}  // namespace tc
