// plugins/store.cpp — P13 review-gated store implementation.
#include "plugins/store.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace tc {
namespace {

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch()).count();
}

// Reason strings are capped so a hostile reviewer cannot bloat the audit file.
std::string clamp_reason(std::string r) {
    if (r.size() > 256) r.resize(256);
    return r;
}

}  // namespace

bool PluginStore::submit(PluginManifest manifest) {
    if (manifest.id.empty()) return false;
    // An already-approved plugin is immutable unless explicitly revoked;
    // re-submitting an approved id is refused (the gate stays closed).
    auto it = status_.find(manifest.id);
    if (it != status_.end() && it->second == ReviewStatus::Approved) return false;
    // A pending submission for the same id is a no-op (first submission wins).
    if (it != status_.end() && it->second == ReviewStatus::Pending) return false;
    status_[manifest.id] = ReviewStatus::Pending;
    // Append the audit record for the submission itself (decision later).
    ReviewRecord rec;
    rec.plugin_id = manifest.id;
    rec.version = manifest.version;
    rec.approved = false;  // decision not yet applied
    rec.reviewer = "submission";
    rec.reason = "queued for review";
    rec.decided_at_ms = now_ms();
    records_.push_back(rec);
    return true;
}

ReviewStatus PluginStore::decide(const std::string& plugin_id,
                                 bool approved,
                                 const std::string& reviewer,
                                 const std::string& reason) {
    auto it = status_.find(plugin_id);
    if (it == status_.end()) return ReviewStatus::None;
    // Only pending manifests can be decided. Approved is terminal (until
    // revoked); rejected can be re-opened as pending for a later decision.
    if (it->second == ReviewStatus::Approved) return ReviewStatus::Approved;
    if (it->second == ReviewStatus::Pending) {
        it->second = approved ? ReviewStatus::Approved : ReviewStatus::Rejected;
        ReviewRecord rec;
        rec.plugin_id = plugin_id;
        rec.approved = approved;
        rec.reviewer = reviewer.empty() ? "policy:v1" : reviewer;
        rec.reason = clamp_reason(reason);
        rec.decided_at_ms = now_ms();
        records_.push_back(rec);
        return it->second;
    }
    // Rejected -> re-open as pending so reviewers may change their mind.
    it->second = ReviewStatus::Pending;
    return it->second;
}

ReviewStatus PluginStore::status_of(const std::string& plugin_id) const {
    auto it = status_.find(plugin_id);
    return it == status_.end() ? ReviewStatus::None : it->second;
}

std::vector<std::string> PluginStore::pending_ids() const {
    std::vector<std::string> out;
    for (const auto& kv : status_)
        if (kv.second == ReviewStatus::Pending) out.push_back(kv.first);
    std::sort(out.begin(), out.end());
    return out;
}

bool PluginStore::is_approved(const std::string& plugin_id) const {
    return status_of(plugin_id) == ReviewStatus::Approved;
}

bool PluginStore::save_to_file(const std::string& path) const {
    nlohmann::json j;
    j["schema_version"] = 1;
    j["records"] = nlohmann::json::array();
    for (const auto& r : records_) {
        j["records"].push_back({
            {"plugin_id", r.plugin_id},
            {"version", r.version},
            {"approved", r.approved},
            {"reviewer", r.reviewer},
            {"reason", r.reason},
            {"decided_at_ms", r.decided_at_ms}
        });
    }
    std::ofstream f(path, std::ios::out | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2);
    return static_cast<bool>(f);
}

bool PluginStore::load_from_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) return false;
    // Cap the file size: a hostile 1 GiB "store" must not be parsed.
    f.seekg(0, std::ios::end);
    const auto size = f.tellg();
    if (size <= 0 || size > 1024 * 1024) return false;
    f.seekg(0, std::ios::beg);
    nlohmann::json j;
    try {
        f >> j;
    } catch (...) {
        return false;  // corrupt file refused, never defaulted to approved
    }
    if (!j.contains("schema_version") || !j.contains("records")) return false;
    if (!j["records"].is_array()) return false;
    std::vector<ReviewRecord> recs;
    std::map<std::string, ReviewStatus> stat;
    for (const auto& r : j["records"]) {
        if (!r.is_object()) return false;
        if (!r.contains("plugin_id") || !r["plugin_id"].is_string()) return false;
        ReviewRecord rec;
        rec.plugin_id = r["plugin_id"].get<std::string>();
        rec.version = r.contains("version") && r["version"].is_string()
                          ? r["version"].get<std::string>() : "";
        rec.approved = r.contains("approved") && r["approved"].is_boolean()
                           ? r["approved"].get<bool>() : false;
        rec.reviewer = r.contains("reviewer") && r["reviewer"].is_string()
                           ? r["reviewer"].get<std::string>() : "";
        rec.reason = r.contains("reason") && r["reason"].is_string()
                         ? r["reason"].get<std::string>() : "";
        rec.decided_at_ms = r.contains("decided_at_ms") && r["decided_at_ms"].is_number_integer()
                                ? r["decided_at_ms"].get<int64_t>() : 0;
        recs.push_back(rec);
        // The latest record per id wins for status.
        stat[rec.plugin_id] = rec.approved ? ReviewStatus::Approved : ReviewStatus::Rejected;
    }
    records_.swap(recs);
    status_.swap(stat);
    return true;
}

}  // namespace tc
