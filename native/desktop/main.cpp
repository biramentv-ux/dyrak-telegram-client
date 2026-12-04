// native/desktop/main.cpp — C++/Qt native binding to the shared core.
// Talks ONLY to core.hpp. No TDLib/raw MTProto visible.
#include "../../src/core/core.hpp"

#include <iostream>

int main(int argc, char** argv) {
    if (argc < 4) {
        std::cerr << "usage: telegram-client <phone> <code> <storage_dir>\n";
        return 2;
    }
    // app_enter does phone auth + getMe + validation (MVP-001 Phase 0).
    auto account = tc::app_enter(argv[1], argv[2]);
    if (!account) {
        std::cerr << "authentication failed\n";
        return 1;
    }
    std::cout << "account entered: " << account->name << "\n";
    return 0;
}
