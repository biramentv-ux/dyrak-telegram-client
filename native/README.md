# native/ — native UI bindings to the shared core

Each platform includes only `../../src/core/core.hpp` and talks to the hybrid
core. It never sees TDLib or raw MTProto.

- android/  Kotlin + Jetpack Compose + JNI binding
- ios/      SwiftUI + Swift bridging to C++ core
- desktop/  C++/Qt (single C++ app, talks to core directly)

Security stance (ADR-0001 §5): native UI never holds the passphrase, never
hands TDLib credentials to a plugin, and never sends without user review.
