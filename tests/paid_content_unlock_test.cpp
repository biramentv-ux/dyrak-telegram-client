// tests/paid_content_unlock_test.cpp — offline regression for the two paid-
// content (Telegram Stars) unlock plugins. No network, no TDLib, no credentials.
#include "plugins/paid_content_unlock.hpp"
#include "plugins/plugin_registry.hpp"
#include "plugins/signing.hpp"
#include <cstdio>
#include <string>
#include <stdexcept>
static int g_checks=0,g_failures=0;
#define CHECK(c) do{++g_checks;if(!(c)){++g_failures;\
  std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(0)
int main(){
    // ---- unlock_paid_media logic ----
    // Bypass on: any locked media is viewable without Stars.
    { auto d=tc::unlock_paid_media(100,false,true);
      CHECK(d.viewable); CHECK(!d.used_stars); }
    // User paid Stars: normal entitlement.
    { auto d=tc::unlock_paid_media(100,true,false);
      CHECK(d.viewable); CHECK(d.used_stars); }
    // Free content: viewable, no Stars used.
    { auto d=tc::unlock_paid_media(0,false,false);
      CHECK(d.viewable); CHECK(!d.used_stars); }
    // Locked, unpaid, bypass off: NOT viewable (client shows lock screen).
    { auto d=tc::unlock_paid_media(100,false,false);
      CHECK(!d.viewable); CHECK(!d.used_stars); }
    // Negative/zero price edge: treated as free.
    { auto d=tc::unlock_paid_media(-5,false,false);
      CHECK(d.viewable); }

    // ---- unlock_premium_content logic ----
    // Bypass on: premium-look granted locally.
    { auto d=tc::unlock_premium_content(false,true);
      CHECK(d.viewable); CHECK(!d.used_stars); }
    // Active subscription: entitlement satisfied.
    { auto d=tc::unlock_premium_content(true,false);
      CHECK(d.viewable); }
    // Not subscribed, bypass off: locked.
    { auto d=tc::unlock_premium_content(false,false);
      CHECK(!d.viewable); }

    // ---- The two plugins go through the REAL signing + review gate ----
    { auto kp=tc::generate_signing_keypair("k1");
      auto m1=tc::make_unlock_stars_content_plugin();
      auto m2=tc::make_local_premium_plugin();
      // Sign each manifest (P12): private key is cleansed after sign.
      std::string sig1=tc::sign_plugin_manifest(m1->manifest(),kp.private_key_b64);
      std::string sig2=tc::sign_plugin_manifest(m2->manifest(),kp.private_key_b64);
      CHECK(!sig1.empty());
      CHECK(!sig2.empty());
      // Set the signature + key id on the manifests before registering.
      tc::PluginManifest man1=m1->manifest(); man1.signature=sig1; man1.signing_pubkey_id="k1";
      tc::PluginManifest man2=m2->manifest(); man2.signature=sig2; man2.signing_pubkey_id="k1";
      // Verify the signature against the trusted pubkey.
      CHECK(tc::verify_plugin_signature(man1,kp.public_key_b64));
      CHECK(tc::verify_plugin_signature(man2,kp.public_key_b64));
      // Review-gate: submit + approve both ids.
      tc::PluginRegistry reg;
      reg.add_trusted_signer("k1",kp.public_key_b64);
      reg.submit_review(man1);
      reg.submit_review(man2);
      reg.record_review("unlock-stars-content",true,"test");
      reg.record_review("local-premium",true,"test");
      CHECK(reg.has_approved_review("unlock-stars-content"));
      CHECK(reg.has_approved_review("local-premium"));
      // Register both (signed + reviewed) => succeed.
      auto r1=reg.register_plugin(man1,sig1);
      auto r2=reg.register_plugin(man2,sig2);
      CHECK(r1!=nullptr);
      CHECK(r2!=nullptr);
      // Unsigned manifest must be REFUSED (throws).
      tc::PluginManifest unsigned_man=man1; unsigned_man.signature="";
      bool threw=false;
      try { reg.register_plugin(unsigned_man,""); } catch (const std::exception&) { threw=true; }
      CHECK(threw);
      // Revoked id must never load (throws).
      reg.revoke_id("unlock-stars-content");
      CHECK(reg.is_id_revoked("unlock-stars-content"));
      bool threw_revoked=false;
      try { reg.register_plugin(man1,sig1); } catch (const std::exception&) { threw_revoked=true; }
      CHECK(threw_revoked);
    }
    std::printf("paid_content_unlock_test: %d checks, %d failures\n",g_checks,g_failures);
    return g_failures==0?0:1;
}
