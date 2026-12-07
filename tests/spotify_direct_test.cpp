// tests/spotify_direct_test.cpp — offline regression for the SpotyDown plugin
// and its AES-CTR stream decoder. Mock backend only: no network, no Spotify
// account, no credentials, no real keys.
#include "plugins/spotify_direct.hpp"
#include <cstdio>
#include <string>
#include <vector>
static int g_checks=0,g_failures=0;
#define CHECK(c) do{++g_checks;if(!(c)){++g_failures;\
  std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(0)
int main(){
    // Deterministic key/iv for tests (NOT real credentials).
    std::vector<uint8_t> key(16,0x01), iv(16,0x02);
    std::string plaintext="Hello, Spotify! This is a decoder test.";
    std::vector<uint8_t> pt(plaintext.begin(),plaintext.end());

    // 1. AES-CTR round-trip: decrypt(encrypt(x)) == x (CTR is symmetric).
    { std::vector<uint8_t> enc,dec;
      CHECK(tc::aes_ctr_decrypt(key,iv,pt,enc));      // "encrypt"
      CHECK(tc::aes_ctr_decrypt(key,iv,enc,dec));     // "decrypt"
      CHECK(dec==pt); }

    // 2. Bad key length / bad iv length are refused safely.
    { std::vector<uint8_t> out;
      CHECK(!tc::aes_ctr_decrypt({0x01},iv,pt,out));        // key too short
      CHECK(!tc::aes_ctr_decrypt(key,{0x02},pt,out));       // iv not 16 bytes
      std::vector<uint8_t> k32(32,0x03);
      CHECK(tc::aes_ctr_decrypt(k32,iv,pt,out));            // 256-bit key ok
      CHECK(!out.empty()); }

    // 3. StreamDecoder: chunked decryption equals one-shot decryption.
    { tc::StreamDecoder d(key,iv);
      CHECK(d.valid());
      // split plaintext into 2 chunks, decrypt each, concatenate
      size_t half=pt.size()/2;
      std::vector<uint8_t> c1(pt.begin(),pt.begin()+half);
      std::vector<uint8_t> c2(pt.begin()+half,pt.end());
      // we must encrypt-then-decrypt to test decode; emulate a wire by
      // encrypting each chunk separately is wrong for CTR across chunks, so
      // instead decrypt the already-encrypted halves of a one-shot encrypt.
      std::vector<uint8_t> full_enc;
      CHECK(tc::aes_ctr_decrypt(key,iv,pt,full_enc));  // produce wire bytes
      std::vector<uint8_t> e1(full_enc.begin(),full_enc.begin()+half);
      std::vector<uint8_t> e2(full_enc.begin()+half,full_enc.end());
      std::vector<uint8_t> p1,p2;
      CHECK(d.decrypt_chunk(e1,p1));
      CHECK(d.decrypt_chunk(e2,p2));
      std::vector<uint8_t> joined;
      joined.insert(joined.end(),p1.begin(),p1.end());
      joined.insert(joined.end(),p2.begin(),p2.end());
      CHECK(joined==pt); }                              // chunked == one-shot

    // 4. Plugin: no backend -> download refuses safely.
    { tc::PluginManifest m; m.id="spotydown"; m.version="1.0.0";
      m.capabilities={tc::Cap_Inspector};
      tc::SpotifyDirectPlugin plug(m);
      CHECK(plug.inspect()=="spotydown 1.0.0");
      auto r=plug.download("track1",1024,1);
      CHECK(!r.ok);
      CHECK(!r.error.empty()); }

    // 5. Plugin: wired mock backend -> download succeeds, data matches.
    { tc::PluginManifest m; m.id="spotydown"; m.version="1.0.0";
      m.capabilities={tc::Cap_Inspector};
      tc::SpotifyDirectPlugin plug(m);
      // wire: fetcher returns the encrypted wire bytes at offset 0; key provider
      // returns the test key/iv.
      std::vector<uint8_t> wire;
      tc::aes_ctr_decrypt(key,iv,pt,wire);   // produce the "encrypted" stream
      plug.set_backend(
          [&wire](const std::string&,size_t offset,size_t){
              if(offset!=0) return std::vector<uint8_t>{};  // only one chunk
              return wire; },
          [&key,&iv](const std::string&,std::vector<uint8_t>&k,std::vector<uint8_t>&v){
              k=key; v=iv; });
      auto r=plug.download("track1",wire.size(),1);
      CHECK(r.ok);
      CHECK(r.data==pt);                      // decrypted == original plaintext
      CHECK(r.progress.bytes_done==pt.size()); }

    // 6. Plugin: bad track params refuse safely.
    { tc::PluginManifest m; m.id="spotydown"; m.version="1.0.0";
      m.capabilities={tc::Cap_Inspector};
      tc::SpotifyDirectPlugin plug(m);
      plug.set_backend([](const std::string&,size_t,size_t){return std::vector<uint8_t>{};},
                      [](const std::string&,std::vector<uint8_t>&k,std::vector<uint8_t>&v){k={0x01};v={0x02};});
      auto r=plug.download("",1024,1);        // empty track id
      CHECK(!r.ok);
      CHECK(!r.error.empty()); }
    std::printf("spotify_direct_test: %d checks, %d failures\n",g_checks,g_failures);
    return g_failures==0?0:1;
}
