# Phase 0 on Windows

This is an isolated development build, not a release. The Phase 0 command uses only the official TDLib JSON API. The legacy transport shims fail closed and cannot report a mock send as successful.

## Local checks

Run tools/Build-Phase0.ps1 with the existing MSYS2 UCRT64 compiler and CMake to retrieve and hash-check the official MSYS2 packages, configure the local build, and run tests. It does not update system packages.

With the pinned MSYS2 packages unpacked under build/phase0-deps/ucrt64 and the Ninja build in build/phase0-native, run tools/Start-Phase0.ps1 -Probe. No account, Telegram credentials, or message sending is needed to verify that TDLib returns authorizationStateWaitTdlibParameters. Run CTest for the full local core and the real-library probe.

## Optional account acceptance

Double-click tools/Phase0-Local-Login.cmd, or run tools/Start-Phase0.ps1 -Profile phase0-test in an interactive Windows console. Use your own Telegram developer API ID/hash from https://my.telegram.org and a test account you control. The API hash, phone, received login codes, 2FA and local database passphrase belong only in the local prompts, never in chat, shell arguments or configuration. The workspace stores the session under the active Windows user's local application data using TDLib's database encryption key derived by Argon2id with a per-profile random salt. Local files outside the TDLib database are not asserted to be encrypted. Use a disposable account, not sensitive content.

Verify successful authorization, getMe, listing private chats and reading one chosen test chat. For the send check, select a conversation with a consenting tester, enter harmless text, and explicitly type SEND. Wait for TDLib's send confirmation and independently verify receipt. Restart with the same profile to check persisted authorization; use a different local profile for another test account. Blank input exits without sending. This is a Windows console implementation, not Android/iOS device QA or proof of a release.

Official references: https://core.telegram.org/tdlib/getting-started and https://core.telegram.org/tdlib/docs/td__json__client_8h.html
