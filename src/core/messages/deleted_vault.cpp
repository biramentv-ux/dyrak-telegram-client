// messages/deleted_vault.cpp — implementation (pure logic, offline-testable).
#include "deleted_vault.hpp"
#include "../crypto/crypto.hpp"

namespace tc {

bool DeletedVault::capture(const VaultEntry& entry) {
    // Dedup by (chat_id, message_id): a re-capture is a no-op.
    for (const auto& e : entries_) {
        if (e.chat_id == entry.chat_id && e.message_id == entry.message_id)
            return false;
    }
    VaultEntry stored = entry;
    // Encryption-at-rest: seal the body when a passphrase is set.
    if (!passphrase_.empty()) {
        std::vector<uint8_t> data(entry.body.begin(), entry.body.end());
        std::vector<uint8_t> blob;
        if (encrypt_blob(passphrase_, data, blob)) {
            stored.body.assign(reinterpret_cast<const char*>(blob.data()), blob.size());
            stored.sealed = true;
        }
    }
    entries_.push_back(std::move(stored));
    // Enforce capacity bound: evict oldest (front) until within cap.
    if (capacity_ > 0) {
        while (entries_.size() > capacity_)
            entries_.erase(entries_.begin());
    }
    return true;
}

std::vector<VaultEntry> DeletedVault::chat(int64_t chat_id) const {
    std::vector<VaultEntry> out;
    for (const auto& e : entries_) {
        if (e.chat_id != chat_id) continue;
        VaultEntry copy = e;
        // Decrypt sealed bodies for the returned copy (plaintext never stored).
        if (copy.sealed && !passphrase_.empty()) {
            std::vector<uint8_t> blob(copy.body.begin(), copy.body.end());
            std::vector<uint8_t> plain;
            if (decrypt_blob(passphrase_, blob, plain))
                copy.body.assign(reinterpret_cast<const char*>(plain.data()), plain.size());
            else
                copy.body.clear();  // decrypt failed: safe empty, never wrong text
        }
        out.push_back(std::move(copy));
    }
    return out;
}

bool DeletedVault::restore(int64_t chat_id, int64_t message_id) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->chat_id == chat_id && it->message_id == message_id) {
            entries_.erase(it);
            return true;
}
    }
    return false;
}

void DeletedVault::set_capacity(size_t cap) {
    capacity_ = cap;
    if (capacity_ > 0) {
        while (entries_.size() > capacity_)
            entries_.erase(entries_.begin());  // evict oldest
    }
}

void DeletedVault::set_passphrase(const std::string& passphrase) {
    passphrase_ = passphrase;
}

void DeletedVault::clear() {
    entries_.clear();
}

}  // namespace tc
