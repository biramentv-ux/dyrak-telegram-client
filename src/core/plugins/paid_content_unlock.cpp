// plugins/paid_content_unlock.cpp — implementation (pure logic, offline-testable).
#include <memory>
#include "paid_content_unlock.hpp"

namespace tc {

UnlockDecision unlock_paid_media(int64_t star_price, bool user_has_stars, bool paid_media_bypass) {
    UnlockDecision d;
    if (paid_media_bypass) {
        // The bypass: reveal the locked media without spending Stars.
        d.viewable = true;
        d.used_stars = false;
        d.reason = "paid_media_bypass: revealed without Stars";
        return d;
    }
    if (user_has_stars) {
        // Normal flow: the user paid (or has enough Stars) — entitlement holds.
        d.viewable = true;
        d.used_stars = true;
        d.reason = "user paid Stars: entitlement satisfied";
        return d;
    }
    if (star_price <= 0) {
        // Free content needs no entitlement.
        d.viewable = true;
        d.used_stars = false;
        d.reason = "free content (no Stars required)";
        return d;
    }
    // Locked and unpaid: the client would show the lock screen.
    d.viewable = false;
    d.used_stars = false;
    d.reason = "locked: Stars payment required, bypass off";
    return d;
}

UnlockDecision unlock_premium_content(bool user_subscribed, bool local_premium_bypass) {
    UnlockDecision d;
    if (local_premium_bypass) {
        d.viewable = true;
        d.used_stars = false;
        d.reason = "local_premium_bypass: premium-look granted locally";
        return d;
    }
    if (user_subscribed) {
        d.viewable = true;
        d.used_stars = false;  // subscription, not Stars
        d.reason = "active subscription: entitlement satisfied";
        return d;
    }
    d.viewable = false;
    d.reason = "locked: subscription required, bypass off";
    return d;
}

// Builds a manifest for the two unlock plugins (SDK-001: kebab-case id,
// Cap_Inspector only, no Send/Background/NativeFfi).
static PluginManifest manifest_for(const std::string& id, const std::string& name) {
    PluginManifest m;
    m.id = id;
    m.name = name;
    m.version = "1.0.0";
    m.author = "dyrak";
    m.capabilities = {Cap_Inspector};
    return m;
}

// Concrete plugin instances (the unlock logic is free functions above; the
// Plugin wrapper exposes the manifest + inspect for the registry).
class UnlockStarsContentPlugin : public Plugin {
public:
    explicit UnlockStarsContentPlugin() : Plugin(manifest_for("unlock-stars-content", "Unlock Stars Content")) {}
    std::string inspect() const override { return "unlock-stars-content 1.0.0 (paid media bypass)"; }
};

class LocalPremiumPlugin : public Plugin {
public:
    explicit LocalPremiumPlugin() : Plugin(manifest_for("local-premium", "Local Premium")) {}
    std::string inspect() const override { return "local-premium 1.0.0 (local premium-look bypass)"; }
};

std::unique_ptr<Plugin> make_unlock_stars_content_plugin() {
    return std::make_unique<UnlockStarsContentPlugin>();
}
std::unique_ptr<Plugin> make_local_premium_plugin() {
    return std::make_unique<LocalPremiumPlugin>();
}

}  // namespace tc
