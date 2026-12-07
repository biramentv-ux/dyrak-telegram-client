// tests/deleted_vault_test.cpp — offline regression for the deleted-message vault.
// No network, no TDLib, no credentials.
#include "messages/deleted_vault.hpp"
#include <cstdio>
#include <string>
static int g_checks=0,g_failures=0;
#define CHECK(c) do{++g_checks;if(!(c)){++g_failures;\
  std::printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);}}while(0)
int main(){
    // 1. capture inserts (true); re-capture same (chat,id) is a no-op (false).
    { tc::DeletedVault v;
      CHECK(v.capture({10,1,"hello",0,false}));
      CHECK(!v.capture({10,1,"hello",0,false}));   // dedup
      CHECK(v.size()==1); }
    // 2. chat() returns the entry; restore removes it.
    { tc::DeletedVault v;
      v.capture({10,1,"hello",0,false});
      auto list=v.chat(10);
      CHECK(list.size()==1);
      CHECK(list[0].body=="hello");
      CHECK(v.restore(10,1));
      CHECK(v.empty());
      CHECK(!v.restore(10,1));                      // already gone
      CHECK(!v.restore(99,99)); }                   // not present
    // 3. capacity bound: oldest evicted when over cap.
    { tc::DeletedVault v; v.set_capacity(2);
      v.capture({1,1,"a",0,false});
      v.capture({1,2,"b",0,false});
      v.capture({1,3,"c",0,false});                 // over cap -> evict oldest "a"
      CHECK(v.size()==2);
      auto list=v.chat(1);
      CHECK(list.size()==2);
      CHECK(list[0].body=="b");                      // "a" gone, "b","c" remain
      CHECK(list[1].body=="c"); }
    // 4. encryption-at-rest: sealed body decrypts back to plaintext on read.
    { tc::DeletedVault v; v.set_passphrase("correct-horse-battery");
      CHECK(v.has_passphrase());
      CHECK(v.capture({10,1,"secret body",0,false}));
      auto list=v.chat(10);
      CHECK(list.size()==1);
      CHECK(list[0].body=="secret body");            // round-trips through encrypt/decrypt
      CHECK(list[0].sealed); }                       // stored sealed
    // 5. clear() empties the vault.
    { tc::DeletedVault v;
      v.capture({1,1,"x",0,false}); v.capture({2,2,"y",0,false});
      CHECK(v.size()==2);
      v.clear();
      CHECK(v.empty()); }
    std::printf("deleted_vault_test: %d checks, %d failures\n",g_checks,g_failures);
    return g_failures==0?0:1;
}
