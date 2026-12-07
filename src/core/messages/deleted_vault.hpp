// messages/deleted_vault.hpp — preserve messages deleted on the server.
//
// Pure logic, no TDLib, no network. When a message is deleted remotely (or the
// user deletes it), the original client loses it. This vault keeps a local,
// capacity-bounded copy so the user can review or restore deleted content.
//
//   * capture()    — store a message that was/will be deleted (dedup by
//                    (chat_id, message_id); re-capture is a no-op).
//   * restore()    — mark a captured message restored and drop it from the
//                    vault (it is back in the chat).
//   * capacity     — when the vault exceeds its cap, the oldest entries are
//                    evicted first (FIFO), so memory stays bounded.
//   * encryption   — bodies are stored encrypted-at-rest via tc::encrypt_blob
//                    when a passphrase is set; plaintext never sits in the
//                    vault container.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tc {

// A message kept in the deleted-vault.
struct VaultEntry {
    int64_t chat_id = 0;
    int64_t message_id = 0;
    std::string body;          // plaintext body (encrypted at rest if sealed)
    int64_t deleted_at_ms = 0;
    bool sealed = false;       // true when body is stored encrypted
};

// Local store of deleted messages. Bounded capacity, dedup, restore, and
// optional encryption-at-rest.
class DeletedVault {
public:
    // Stores a deleted message. Returns true if this call inserted it (first
    // capture), false if (chat_id, message_id) was already present. Enforces
    // the capacity bound by evicting the oldest entries.
    bool capture(const VaultEntry& entry);

    // All entries for one chat, in capture order.
    std::vector<VaultEntry> chat(int64_t chat_id) const;

    // Marks the entry restored and removes it from the vault. Returns true if
    // an entry was found and restored, false if not present.
    bool restore(int64_t chat_id, int64_t message_id);

    // Total stored count; true when empty.
    size_t size() const noexcept { return entries_.size(); }
    bool empty() const noexcept { return entries_.empty(); }

    // Capacity bound. 0 = unbounded. Setting a smaller cap evicts oldest.
    void set_capacity(size_t cap);
    size_t capacity() const noexcept { return capacity_; }

    // Encryption-at-rest: when a passphrase is set, captured bodies are
    // encrypted before storage (sealed=true) and decrypted on read. Empty
    // passphrase = store plaintext (sealed=false).
    void set_passphrase(const std::string& passphrase);
    bool has_passphrase() const noexcept { return !passphrase_.empty(); }

    // Drops every stored entry.
    void clear();

private:
    std::vector<VaultEntry> entries_;
    size_t capacity_ = 0;                 // 0 = unbounded
    std::string passphrase_;              // for encryption-at-rest
};

}  // namespace tc
