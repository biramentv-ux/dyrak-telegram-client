// plugins/store.hpp — P13 review-gated plugin store.
//
// Policy (SDK-001 / P13 acceptance criteria):
//   - A plugin MUST pass review before it can be registered or activated.
//   - Review records are immutable audit entries: id, decision, timestamp,
//     reviewer reason. The store is append-only (no silent deletions).
//   - The store can be loaded from and saved to a local JSON file (offline;
//     no network, no credentials). Corrupt/unreadable files are refused, not
//     defaulted to "approved".
//   - Review is checked FIRST in register_plugin, before any signature work,
//     so an unreviewed manifest never even reaches the crypto path.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "../plugins/plugin.hpp"

namespace tc {

// Review gate state for a single plugin id.
enum class ReviewStatus {
    None,        // never submitted
    Pending,     // submitted, awaiting decision
    Approved,    // explicitly approved — may register/activate
    Rejected     // explicitly rejected — may not register until resubmitted
};

// One immutable review decision in the audit trail.
struct ReviewRecord {
    std::string plugin_id;    // the manifest id reviewed
    std::string version;      // manifest version at review time
    bool approved = false;    // explicit decision
    std::string reviewer;     // who/what decided (e.g. "human", "policy:v1")
    std::string reason;       // free-form rationale (<= 256 chars)
    int64_t decided_at_ms = 0;  // unix ms, for ordering
};

// Append-only review store. All lookups are O(log n) via an internal map;
// the audit trail itself is a stable vector of records.
class PluginStore {
public:
    // Queue a manifest for review. If an approval already exists for this
    // id, re-submitting is refused (an approved plugin is immutable unless
    // explicitly revoked). Returns false when the submission was refused.
    bool submit(PluginManifest manifest);

    // Apply an explicit decision to a pending submission. Only pending
    // manifests can be decided; approving a rejected id re-opens it as
    // pending (reviewers may change their mind before final approval).
    // Returns the new ReviewStatus, or ReviewStatus::None if unknown id.
    ReviewStatus decide(const std::string& plugin_id, bool approved,
                        const std::string& reviewer = "policy:v1",
                        const std::string& reason = "");

    // Current status for an id.
    ReviewStatus status_of(const std::string& plugin_id) const;

    // The full audit trail (immutable, append-only, in decision order).
    const std::vector<ReviewRecord>& records() const { return records_; }

    // Ids that are queued but not yet decided.
    std::vector<std::string> pending_ids() const;

    // Has an approved review record for this id?
    bool is_approved(const std::string& plugin_id) const;

    // Persistence (offline; local file only, no network):
    // save writes JSON; load parses it. A corrupt file is refused (false),
    // never defaulted to approved. The file is capped at 1 MiB.
    bool save_to_file(const std::string& path) const;
    bool load_from_file(const std::string& path);

    size_t size() const { return records_.size(); }

private:
    std::vector<ReviewRecord> records_;
    std::map<std::string, ReviewStatus> status_;
};

}  // namespace tc
