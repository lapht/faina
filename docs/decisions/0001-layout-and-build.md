# 0001 Layout and build system

**Decision.** One CMake project. `core/` is a C++17 static library with no libnx or UI
dependency; `cli/` (PC) and `app/` (Switch, devkitPro toolchain) link it. Third-party
code is fetched by `FetchContent` from release tarballs pinned by version **and SHA-256**
(`cmake/Dependencies.cmake`). CMake presets: `dev`, `release`, `asan`, `fuzz` (`mbedtls2` was removed by 0014).

**Why.** devkitPro ships CMake support (`Switch.cmake`, `nx_create_nro`), so the same
build files serve PC and console. Pinned hashes make builds reproducible and protect
against tampered downloads.
