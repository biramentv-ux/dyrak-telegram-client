# Coverage snapshot after T14 test additions (uncommitted)

File | Executed | Covered/Lines |
|---|---|---|
| `src/core/account/account.cpp` | 76.92% | 20/26 |
| `src/core/account/session_profile.cpp` | 96.3% | 52/54 |
| `src/core/auth/auth_flow.cpp` | 80.0% | 20/25 |
| `src/core/auth/auth_flow.hpp` | 100.0% | 2/2 |
| `src/core/auth/tdlib_auth_adapter.cpp` | 70.37% | 19/27 |
| `src/core/auth/tdlib_auth_adapter.hpp` | 100.0% | 4/4 |
| `src/core/auth/update_pump.cpp` | 100.0% | 27/27 |
| `src/core/cache/cache.cpp` | 80.0% | 24/30 |
| `src/core/core.cpp` | 100.0% | 8/8 |
| `src/core/crypto/crypto.cpp` | 96.63% | 86/89 |
| `src/core/messages/message_inbox.cpp` | 96.67% | 87/90 |
| `src/core/notifications/notifications.cpp` | 100.0% | 12/12 |
| `src/core/plugins/plugin.cpp` | 100.0% | 16/16 |
| `src/core/plugins/plugin.hpp` | 75.0% | 6/8 |
| `src/core/plugins/plugin_registry.cpp` | 79.09% | 87/110 |
| `src/core/plugins/signing.cpp` | 90.45% | 142/157 |
| `src/core/plugins/store.cpp` | 97.17% | 103/106 |
| `src/core/profile/profile_lock.cpp` | 74.83% | 110/147 |
| `src/core/profile/profile_store.cpp` | 82.81% | 53/64 |
| `src/core/sync/sync_policy.cpp` | 80.0% | 12/15 |
| `src/core/transport/file_transfer.cpp` | 96.55% | 28/29 |
| `src/core/transport/raw_mtproto_transport.cpp` | 85.19% | 23/27 |
| `src/core/transport/td_transport.cpp` | 92.96% | 66/71 |
| `src/core/transport/transport.hpp` | 0.0% | 0/2 |
| `src/core/transport/transport_factory.cpp` | 80.0% | 4/5 |
| `src/core/transport/transport_handle.hpp` | 0.0% | 0/1 |
| **AGGREGATE (weighted)** | **87.76%** | **1011/1152** |

Before T14: 58.30% (docs/coverage-report.md). After: **87.76%** of executable lines in src/core/.
Target >=80%: **MET** (+29.46 pp).

Method: gcc 16.2 gcov 16.2.0, Debug `-O0 --coverage` build in build/coverage/, 20/20 offline CTest targets PASS (5.07 s), raw per-gcno output filtered to src/core/ only.
Excluded: system/template headers (msys64), vendored nlohmann/json (build/phase0-deps), src/phase0/main.cpp (CLI entry, 586 lines, covered indirectly by tc_real_tdlib_probe).

**Last updated:** 2026-12-07 · Task T14 (coverage debt)
