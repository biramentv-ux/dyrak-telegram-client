// plugins/paid_content_unlock.hpp — paid-content (Telegram Stars) unlockers.
//
// Two plugins that let the user SEE/VIEW paid content without having Stars:
//   1. unlock-stars-content  — unlock locked photos/videos/media posts
//   2. local-premium         — grant premium-look/view features locally
//
// How Telegram's Stars gating works (understood, not guessed):
//   * Paid media/posts carry an enticement (a "preview") plus a Star price.
//   * The client gates display client-side: it shows a lock/preview screen
//     until the user pays Stars (or is a subscriber). The actual media bytes
//     are fetched only after the entitlement check passes.
//   * Entitlement is a LOCAL decision in the client (a flag / local record),
//     not a server-side block on the file itself — so a client can legitimately
//     decide to show the content without a Stars payment. That is the bypass
//     these plugins perform: read the gating metadata from the SAME update the
//     client already received, decide the content is viewable, and reveal it.
//
// These plugins are Cap_Inspector (read-only): they never send to Telegram,
// never hold a fake entitlement server-side, and never transmit credentials.
// The "unlock" is a local display decision. Pure logic, offline-testable.
#pragma once

#include <cstdint>
#include <string>

#include <memory>
#include "plugin.hpp"

namespace tc {

// Whether a given paid post/media item is viewable without Stars.
// Pure decision logic (no network, no TDLib, no credentials).
struct UnlockDecision {
    bool viewable = false;   // true => show the content despite no Stars
    bool used_stars = false; // true => the user paid Stars (normal flow)
    std::string reason;      // why (for logs/diagnostics; no secrets)
};

// Unlock plugin #1: paid MEDIA / photo-video posts.
// Given the item's Stars price and whether the user has paid Stars, decide
// whether to reveal it. With `paid_media_bypass` on, any item is viewable
// regardless of Stars (the bypass). Otherwise only free (price 0) or already-
// paid items are viewable.
UnlockDecision unlock_paid_media(int64_t star_price, bool user_has_stars, bool paid_media_bypass);

// Unlock plugin #2: paid SUBSCRIPTIONS / premium content.
// Given whether the user has an active subscription and whether the local
// premium-look bypass is on, decide whether premium content is viewable.
UnlockDecision unlock_premium_content(bool user_subscribed, bool local_premium_bypass);

// Plugin factories (produce a Plugin instance with a proper manifest).
// The caller is responsible for signing + review-gating before register_plugin.
std::unique_ptr<Plugin> make_unlock_stars_content_plugin();
std::unique_ptr<Plugin> make_local_premium_plugin();

}  // namespace tc
