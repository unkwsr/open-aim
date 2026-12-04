# AimVal Rust Rewrite Review

## Recommendation

Adopt Rust partially and do not rewrite core C++ right now. Across all 274 commits on `main` (from `78816258` through `69e783fa`), 59 commits are bug fixes or hardening passes, and only 4 of those are memory-safety or lifetime bugs, with zero use-after-free crashes and zero thread data races. Rust's compiler plus typed `serde` deserialization would have prevented about 8 of the 59 fixes (14 percent), mostly `nlohmann::json` null-value runtime exceptions and one constructor init-order bug. Meanwhile, 51 percent of fixes are domain, math, rendering, or netcode logic bugs that Rust cannot prevent, and the client and server must stay bit-for-bit aligned on 128 Hz movement and weapon simulation. If you want Rust in AimVal, start only at clean boundaries with zero or tiny FFI: first the standalone Node lobby service (`services/lobby`), second the `AIMVALPK` pack reader and viewmodel manifest validator (`engine/assets/src/pack.cpp` and `apps/import/skin_plan.cpp`), and third the UDP packet codecs in `engine/net` once the Duel wire protocol stops churning. Keep `engine/render`, D3D11 output, RmlUi screens, `apps/client/frame_loop.cpp`, `engine/sim`, `apps/server`, and `apps/netbot` in C++.

## Repository Code Map

Line counts reflect the `main` tree at `69e783fa` (calibrated from tracked file sizes and initial commit stats; `game/screens` excludes `.rml` and `.rcss` layout files, and `apps/tests` excludes JSON fixtures).

| Module | Lines | What it does | Depends on | Linked by |
|---|---:|---|---|---|
| `engine/core` | ~430 | Logging, asserts, steady clock, RNG, layered file resolution, JSON loader | STL, nlohmann_json | All native binaries |
| `engine/platform` | ~280 | Win32 windowing, process checks (`valorant_running.hpp`) | Win32, `engine/core` | `client`, `importer`, `tests` |
| `engine/input` | ~263 | Win32 Raw Input mouse and keyboard sampling | Win32, `engine/core` | `client`, `tests` |
| `engine/latency` | ~309 | Frame latency markers and Reflex integration | D3D11, `engine/core` | `client`, `tests` |
| `engine/assets` | ~1,595 | `AIMVALPK` pack read/write (`pack.cpp`, 431 lines), glTF, Basis, image, scene, map visual data | `engine/core`, stb, basisu, nlohmann_json | `client`, `importer`, `tests` |
| `engine/audio` | ~1,269 | Sound bank, skin action cues, ambience, mixer | miniaudio/WASAPI, `engine/core`, `engine/assets` | `client`, `tests` |
| `engine/sim` | ~17,811 | 128 Hz movement, collision, hitscan, weapons, abilities, drills, Studio compiler/exporter | `engine/core`, glm, nlohmann_json | `client`, `server`, `netbot`, `bot`, `tests` |
| `engine/net` | ~5,844 | Authenticated UDP transport (`AV8`/`AV2`), moves, snapshots, events, rewind, rooms, Duel state machine | `engine/core`, `engine/sim`, OpenSSL Crypto, Winsock/POSIX | `client`, `server`, `netbot`, `bot`, `tests` |
| `engine/render` | ~14,441 | D3D11 renderer, static map, cascades, SSAO, viewmodels, VFX, 3P agents, KAY/O face, crosshair, HLSL | D3D11, DXGI, D3DCompile, glm, `engine/assets`, `engine/sim` | `client`, `tests` |
| `engine/ui` | ~736 | RmlUi context and D3D11 render backend | RmlUi, D3D11, `engine/core` | `client`, `tests` |
| `apps/client` | ~14,519 | Main loop (`frame_loop.cpp`, ~2,940 lines), menus, drill/map/online sessions, HUD, kill banner, offscreen capture | All `engine/*`, `game/*`, ImGui, WinHTTP | `aimval.exe` |
| `apps/server` | ~1,331 | Headless 128 Hz game server, console, HTTP/ETag Duel map cache, tick scheduler, status JSON | `engine/core`, `engine/sim`, `engine/net`, OpenSSL | `aimval_server` (Win + Linux ARM64) |
| `apps/netbot` | ~885 | Scripted network client and in-process network simulator (`--simulate`) | `engine/core`, `engine/sim`, `engine/net` | `aimval_netbot`, `tests` |
| `apps/bot` | ~253 | Standalone bot client connecting over UDP | `engine/core`, `engine/sim`, `engine/net` | `aimval_bot` |
| `apps/import` | ~1,334 | Packs upstream assets, viewmodels, agents, and registry skins into `.pack` files | `engine/core`, `engine/assets`, `engine/platform` | `aimval_import.exe` |
| `apps/data_tool` | ~192 | CLI for player backup, export, and restore | `engine/core`, `game/services` | `aimval_data_tool.exe` |
| `apps/installer_common` | ~3,252 | Win32 installer/updater UI, WinHTTP downloads, Ed25519 manifest verify, protocol handler | Win32, WinHTTP, OpenSSL/BCrypt, static CRT | `launcher`, `setup`, `aimval_installer_tests` |
| `apps/launcher` / `apps/setup` | ~22 | Thin entrypoints delegating to `installer_common` | `apps/installer_common` | `aimval_launcher.exe`, `aimval_setup.exe` |
| `apps/tests` | ~21,621 | Doctest unit/integration suites, trace runners, WARP render tests, Node pack checks | All `engine/*`, `game/*`, `apps/*`, doctest | `aimval_tests`, `aimval_drills`, `aimval_installer_tests` |
| `game/screens` | ~6,800 | RmlUi screen controllers (lobby, settings, collection, Creator, Duel setups, i18n) | `engine/ui`, `engine/sim`, `game/services`, RmlUi | `client`, `tests` |
| `game/services` | ~2,568 | Player settings, SQLite backups (`player_data.cpp`), openVaim LevelDB migration, VALORANT import, update notes | `engine/core`, sqlite3, nlohmann_json | `client`, `data_tool`, `tests` |
| `services/lobby` | ~1,048 | Public Node.js HTTP lobby API, party settings, room codes, `AV2` UDP admin bridge to server | Node.js stdlib only (no npm deps) | Standalone Linux systemd unit |

## Git History Bug Analysis

All 274 commits on `main` (from the initial native C++ commit `78816258` through `69e783fa`) were reviewed. Excluding merges, docs-only updates, and net-new features, 59 commits are bug fixes or defensive hardening passes.

| Class | Fix commits | Share | Example hashes | Rust compiler verdict |
|---|---:|---:|---|---|
| Memory safety (lifetime, init order, bounds, raw casts) | 4 | 7% | `49f601b0` (static `shared_ptr` kept D3D11 device alive past shutdown), `de345f65` (`Menus` member init-order bug), `a3875a61` (unchecked `MapPass` enum index cast), `892fe84a` (stale `.pack` bone index out of rig bounds) | Would prevent 3 of 4 (`49f601b0` lifetime ownership, `de345f65` no declaration-order UB, `a3875a61` no unchecked int-to-enum cast). Would not prevent `892fe84a` at compile time because it is external binary data; Rust would panic instead of throwing unless validated. Zero UAFs and zero heap corruptions occurred. |
| Concurrency (cross-process locks, updater state, IPC) | 5 | 8% | `531ff0c2` (resumable updates across content waits), `8224968a` (protect running AimVal files), `8819ef9e` (VALORANT coexistence during extraction), `e0b5c390` (single-instance launcher handoff) | Would prevent 0 of 5. None were in-process thread data races (`Send`/`Sync`). All were OS file-locking, multi-process coexistence, or IPC ordering bugs. |
| Asset or format parsing (JSON nulls, binary offsets, wire limits) | 11 | 19% | `1dbf9a0f` and `7d2505d5` (`nlohmann::json::value()` threw on JSON `null`), `c48d9eef` (bad skin registry types and `../x` path traversal), `57f213a8` (legacy Sigil `.pack` section offsets), `ea6338c1` (snapshot event burst exceeded 1024-byte UDP limit) | Would prevent ~5 of 11 with `serde` (`Option<T>` handles missing vs `null` cleanly and rejects non-string fields at deserialization without ad-hoc `optional_value` wrappers). Would not prevent semantic format drift (`57f213a8`, `7e343193`, `b1ce26b1`). |
| Build or tooling (CMake, presets, paths, packaging, test env) | 9 | 15% | `69e783fa` (hardcoded ffmpeg path), `8305d177` (stray brace after `frame_loop.cpp` merge), `6bf86eef` (WARP/debug render test checks), `32fabd90` (missing RmlUi screens in `publish.mjs`) | Would prevent 0 of 9. Adding Cargo/Corrosion alongside MSVC, vcpkg, CMake presets, and Linux ARM64 Docker adds a new build failure surface. |
| Logic (gameplay, netcode state, math signs, HUD/VFX parity) | 30 | 51% | `93b2ad81` (Duel loadout validation, PvP slot request clearing, wallbang tracers), `02a8c7f2` (`remote_view` `elapsedTicks` timing, bot occlusion), `81786903` (wrong yaw sign in viewmodel springs), `15d2e0ed` (16-bit score width overflow) | Would prevent 0 of 30 (at most 1 to 2 minor exhaustiveness nudges on state enums). These are domain math, visual parity, and protocol-state bugs. |

**Total prevented by Rust:** roughly 8 of 59 fix commits (~14 percent). The C++20 codebase already avoids classic C++ memory bugs by sticking to RAII, `std::vector`, `std::span`, `std::optional`, and `ComPtr`.

## Would AI Coding Agents Work Faster and With Fewer Bugs in Rust?

Based on this repo's commit history, **no for core C++ modules, and modestly yes only for isolated parsers and network services.**

1. **What actually slows agents down here is not C++ memory safety.** Agents already land dozens of parallel worktree commits per day gated by `tools/check.ps1 -Fast` (`ctest --preset dev-fast`) and targeted doctest filters (`-tc=...`). The recurring friction in `git log` is:
   - **Merge conflicts in large C++ files:** `apps/client/frame_loop.cpp` (~2,940 lines), `engine/render/viewmodel/viewmodel.cpp` (~1,900 lines), `apps/client/menus.cpp`, `apps/client/online_session.cpp`, and `docs/HANDOFF.md` show repeated conflict merges (`d546ddb1`, `60bfb411`, `7b167945`, `224226fc`), including a stray brace merge error (`8305d177`). Splitting those C++ files solves this directly without changing languages.
   - **Untyped JSON handling:** `nlohmann::json` caused four separate fixes (`1dbf9a0f`, `7d2505d5`, `c48d9eef`, `32fabd90`) because `.value(k, default)` throws on explicit JSON `null` and `.at()` throws on missing keys.
   - **Protocol churn across languages:** The game UDP protocol moved from `AV2` to `AV8` across 24 hours (`ea6338c1`, `5d7acd42`, `e1b05b60`, `8733381b`), requiring lockstep updates across C++ headers, C++ tests, `services/lobby/lobby.mjs`, `tools/server/smoke-lobby.mjs`, and docs.
2. **A C++/Rust FFI split would make agents slower on hot modules.** Every time an agent adds a field to `Snapshot`, `RoomEvent`, or `DuelState`, a Rust FFI boundary doubles the boilerplate (Rust struct, `extern "C"` or `cxx` bridge, C++ wrapper) and slows incremental builds inside parallel git worktrees (each worktree would pay Cargo target-dir disk/compile overhead unless `CARGO_TARGET_DIR` is shared).
3. **Where Rust helps agents:** In standalone services (`services/lobby`) or leaf binary/JSON validators (`pack.cpp` / manifest validator), `cargo check` plus `serde` structs and exhaustive `match` catch schema drift, null fields, and malformed inputs at compile time with zero FFI drag on the game loop.

## Ranked Candidate Evaluation

| Rank | Module | Lines | Benefit | Cost | FFI surface | Recommendation |
|---:|---|---:|---|---|---|---|
| 1 | `services/lobby` (Node HTTP + UDP admin) | ~1,048 | High (public internet HTTP, concurrent timers, growing state) | Low (standalone Linux binary, zero CMake impact) | None (HTTP + `AV2` UDP) | **Confirm (Candidate 1)** |
| 2 | `engine/assets` pack reader/writer (`pack.cpp`) + `apps/import/skin_plan.cpp` | ~550 | Medium-High (binary `.pack` + JSON registry bugs `892fe84a`, `c48d9eef`, `57f213a8`) | Low-Medium (adds Cargo/Corrosion to CMake) | Very small (~5 functions, 3 flat types) | **Confirm narrowly (Candidate 2)** |
| 3 | `engine/net` packet codecs (`transport`, `moves`, `snapshots`, `events`) | ~1,157 | High (untrusted internet UDP, `ea6338c1` byte budget, HMAC) | Medium (protocol churning `AV2` to `AV8`; FFI maintenance) | Small-Medium (~14 functions, ~12 POD structs) | **Confirm after wire freezes (Candidate 3)** |
| 4 | `apps/import` full CLI + `tools/skins/extract` (C# CUE4Parse) | ~1,334 C++ + C#/JS | Low-Medium (offline local tool; CUE4Parse tracks Riot UE patches) | High (no Rust crate matches CUE4Parse for Valorant paks/usmap) | None if CLI, high rewrite risk | **Reject full rewrite** |
| 5 | `apps/server` (128 Hz game server) | ~1,331 (+ 23k sim/net) | Medium (internet-facing Linux server) | Very High (must match 128 Hz C++ `engine/sim` + `engine/net` bit-for-bit) | Huge (full sim/net) or full 23k-line rewrite | **Reject** |
| 6 | `apps/netbot` (network test harness) | ~885 | Very Low (internal test tool, zero untrusted input) | High (links `engine/net` + `engine/sim` internals) | Large | **Reject** |
| Keep | `engine/render` + D3D11 + `engine/platform` + `engine/input` + `engine/latency` | ~15,300 | Very Low | Extreme (COM/D3D11, HLSL cbuffers, WARP tests, Raw Input) | Massive | **Keep C++** |
| Keep | `engine/ui` + `game/screens` (RmlUi) | ~7,536 | Very Low | Extreme (RmlUi C++ virtual interfaces) | Massive | **Keep C++** |
| Keep | `apps/client/frame_loop.cpp` + `apps/client/*` | ~14,519 | Very Low | Extreme (frame-loop shared state across all subsystems) | Massive | **Keep C++ (split large files)** |
| Keep | `engine/sim` + `engine/audio` | ~19,080 | Low | Very High (128 Hz golden trace parity with openVaim) | Massive | **Keep C++** |

### Candidate Details and Scoring

#### 1. `services/lobby` (Confirm, Rank 1)
- **Benefit:** High. It is the public internet-facing HTTP service (`aimval-lobby` systemd unit behind nginx) handling room creation, party settings, reconnect persistence (`1c8b5463`), and `AV2` UDP admin packets to `aimval_server`. `lobby.mjs` grew from 202 lines to ~950 lines as Duel settings and version gates expanded (`123b1e42`). Existing test coverage is strong (`services/lobby/test/lobby.test.js` and `tools/server/smoke-lobby.mjs`), so a rewrite is 100 percent black-box verifiable.
- **Cost:** Low. ~1,050 lines of dependency-free Node JS port cleanly to ~1,200 lines of Rust using `axum`, `tokio`, `serde`, `serde_json`, `hmac`, and `sha2`. Zero FFI, zero frame-loop state, zero 128 Hz determinism coupling, zero Windows/D3D11 coupling.
- **Build integration:** Zero impact on CMake presets (`dev`, `release`), `dev-fast` ctest, or `tools/release` Windows packaging. Built and deployed independently on Linux via `cargo build --release` and systemd.

#### 2. `engine/assets` pack reader (`pack.cpp`) and `apps/import` manifest validator (Confirm narrowly, Rank 2)
- **Benefit:** Medium-High. `AIMVALPK` files and skin manifests produced several real bugs in the repo history (`892fe84a` stale rig tables, `57f213a8` legacy Sigil offsets, `c48d9eef` bad JSON types and `../x` path traversal, `1dbf9a0f` and `7d2505d5` JSON null crashes). `pack.cpp` is pure file I/O with zero frame-loop state and good doctest coverage (`assets_pack_tests.cpp`, `check_viewmodel_packs.mjs`).
- **Cost:** Low-Medium. `pack.cpp` + `pack.hpp` is 431 lines; `skin_plan.cpp` + `skin_plan.hpp` is ~140 lines. FFI surface behind `av/assets/pack.hpp` is tiny: 4 to 5 functions (`read_pack`, `write_pack`, `validate_viewmodel_manifest`, `free_pack`, `last_error`) and 3 flat C structs (`AvBlob`, `AvPack`, `AvError`). No 128 Hz determinism or D3D11 coupling. Rust crates (`serde`, `serde_json`, `thiserror`) are standard.
- **Build integration:** Links as a static library (`av_assets_rs`) via Corrosion (`corrosion_import_crate`) or a `cargo build` custom target inside `CMakeLists.txt`. See Build Integration below for worktree and `dev-fast` impact.

#### 3. `engine/net` packet encode/decode (`transport`, `moves`, `snapshots`, `events`) (Confirm after wire freezes, Rank 3)
- **Benefit:** High. This is the only C++ code parsing untrusted internet UDP datagrams (`maxDatagram = 1024`). History already shows wire-budget overflow bugs (`ea6338c1`) and constant protocol changes (`AV2` to `AV8`). Existing doctest coverage is thorough (`net_transport.cpp`, `net_moves.cpp`, `net_movement_snapshot.cpp`, `net_rooms.cpp`, `net_duel.cpp`).
- **Cost:** Medium. The four codec files plus headers total ~1,157 lines. FFI surface is bounded (~14 functions: `seal`, `open`, `issue_token`, `verify_token`, `cookie_verify`, `encode_moves`, `decode_moves`, `encode_snapshot`, `decode_snapshot`, `write_events`, `read_events`, plus ~12 `#[repr(C)]` structs: `Header`, `Challenge`, `MoveBatch`, `ShotView`, `Snapshot`, `PlayerState`, `DuelState`, `RoomEvent` tagged union). Packet encoding is pure byte serialization, so it does not touch 128 Hz floating-point physics determinism. Rust crates (`hmac`, `sha2`, `subtle`, `bytes`) replace OpenSSL Crypto in the codec layer. **Timing caveat:** Do not port while `gameUdpVersion` is bumping multiple times per week; wait until the Duel wire format stabilizes.

#### 4. `apps/import` full CLI and `tools/skins/extract` (Reject full rewrite)
- **Evidence:** `apps/import` (~1,334 lines) is a local offline packer that shares `engine/assets` (`gltf.cpp`, `basis.cpp`, `image.cpp`) with the client. Actual Valorant `.pak` and `.uasset` extraction lives in `tools/skins/extract/Program.cs` (C# `CUE4Parse`) and `tools/skins/import-*.cjs` (Node). No Rust crate tracks Riot's custom UE pak/usmap changes as reliably as `CUE4Parse`. Keeping `CUE4Parse` and hardening only the `AIMVALPK` + manifest validation layer (Candidate 2) captures the safety value without taking on UE format maintenance.

#### 5. `apps/server` (Reject)
- **Evidence:** Although `apps/server` (~1,331 lines) is a standalone Linux process, it links `engine/sim` (~17,811 lines) and `engine/net` (~5,844 lines) directly. `engine/net/CMakeLists.txt` compiles `data/rulesets/upstream.json` and `data/rulesets/valorant.json` into both client and server (`723f52d9`), and `AV8` (`8733381b`) exists specifically so client and server never split their 128 Hz movement math. Rewriting `apps/server` in Rust either forces a risky 23,000-line rewrite of `engine/sim` + `engine/net` (jeopardizing openVaim trace parity) or turns Rust into a thin FFI wrapper around C++ game state with zero safety gain and a more complex Linux ARM64 Docker build (`tools/server/Dockerfile.build`, manylinux glibc 2.28).

#### 6. `apps/netbot` (Reject)
- **Evidence:** `apps/netbot` (~885 lines) is a test driver (`aimval_net_simulator`) that embeds `av::net::Rooms`, `av::net::Client`, and `av::sim` in-process to verify lag compensation and peek smoothness (`02a8c7f2`). Zero untrusted input, zero crash history, high coupling to C++ internals.

#### 7. Confirmed Keeps
- **`engine/render`, D3D11 output, `engine/platform`, `engine/input`, `engine/latency`:** Direct Win32/COM/D3D11 calls, HLSL constant buffers, and WARP tests. Rust `windows-rs` adds `unsafe` boilerplate without fixing any bug class seen in this repo (the one lifetime bug, `49f601b0`, was a 10-line `shared_ptr` to `weak_ptr` fix).
- **`engine/ui` and `game/screens` (RmlUi):** RmlUi relies on C++ virtual inheritance and DOM event listeners; bridging it to Rust is pure friction.
- **`apps/client/frame_loop.cpp`:** Holds shared per-frame state across renderer, input, audio, menus, and 128 Hz ticks. Keep in C++, and refactor into smaller C++ translation units to eliminate worktree merge conflicts.
- **`engine/sim`:** Verified against upstream openVaim JSONL golden traces (`traces/*.jsonl`). Keep in C++ to preserve exact floating-point parity.

## Build Integration Impact (CMake, `dev-fast`, and `tools/release`)

- **Standalone Rust (`services/lobby`):** Zero impact on `CMakePresets.json`, `vcpkg.json`, `tools/check.ps1 -Fast`, or `tools/release/publish.mjs`.
- **In-process Rust static libs (Candidates 2 and 3):**
  - Use **Corrosion** (`find_package(Corrosion)` or vendored FetchContent) to build a workspace crate (`rust/Cargo.toml`) as a static library (`crate-type = ["staticlib"]`) linked by `engine/assets` or `engine/net`.
  - **CRT matching on Windows:** `aimval_tests` and `aimval.exe` use MSVC dynamic CRT, while `apps/installer_common` uses static `MultiThreaded` CRT. Keep Rust crates out of `installer_common` so only one Rust target triplet (`x86_64-pc-windows-msvc`) is needed.
  - **`dev-fast` ctest and parallel worktrees:** `tools/worktree-setup.ps1` must either set a shared `CARGO_TARGET_DIR` (or junction `rust/target` like `.tools` and `content`) so each worktree does not rebuild crates from scratch. With a shared target dir and incremental builds, `dev-fast` adds under 2 seconds when Rust files are untouched, and `cargo test` can be registered as a fast CTest target.
  - **`tools/release` packaging:** Because the Rust crate links statically into `aimval.exe`, `aimval_import.exe`, and `aimval_server`, no new DLLs are added to `tools/release/publish.mjs` or `test-install.ps1`.
  - **Linux ARM64 server (`tools/server/Dockerfile.build`):** Only Candidate 3 (`engine/net` codecs) affects `aimval_server`. It requires installing `rustup` (`aarch64-unknown-linux-gnu`) in `Dockerfile.build` and linking statically against glibc 2.28.

## Migration Order (Shippable Alone Behind Existing Tests)

1. **Step 1 (One agent session, zero FFI): Port `services/lobby` HTTP + `AV2` UDP admin service to Rust (`services/lobby-rs/`).**
   - Scope: `axum` HTTP server matching every route in `services/lobby/lobby.mjs` (`/health`, `/rooms`, `/party`, etc.) plus the `AV2` UDP admin client (`tools/server/rooms.mjs` protocol).
   - Verification gate: Run the existing `services/lobby/test/lobby.test.js` and `tools/server/smoke-lobby.mjs` unchanged against the Rust binary. Deploy behind the existing `aimval-lobby` systemd unit only when all tests pass.
   - Rollback: Switch systemd `ExecStart` back to `node main.mjs`.

2. **Step 2 (Small FFI pilot, 1 to 2 agent sessions): Port `AIMVALPK` pack reader/writer and viewmodel manifest validator (`rust/av_pack/`) behind `engine/assets/include/av/assets/pack.hpp`.**
   - Scope: Add `rust/Cargo.toml` and Corrosion wiring in `CMakeLists.txt`, implement `read_pack`, `write_pack`, and typed `serde` manifest + bone/offset validation (replacing the ad-hoc `optional_value` JSON guards and catching `892fe84a` / `c48d9eef` / `57f213a8` in one shared library used by both `aimval_import` and `aimval.exe`).
   - Verification gate: Existing `assets_pack_tests.cpp`, `render_viewmodel_tests.cpp`, `check_viewmodel_packs.mjs`, and `ctest --preset dev-fast` pass without changing any C++ caller outside `engine/assets/src/pack.cpp`.

3. **Step 3 (Only after Duel UDP protocol freezes): Port `engine/net` wire codecs (`transport`, `moves`, `snapshots`, `events`) into `rust/av_net_codec/`.**
   - Scope: Implement `AV8` (or the stabilized final version) HMAC/cookie framing, move batch encoding, delta snapshot encoding, and byte-budgeted event packing (`ea6338c1`) behind a `cbindgen`-generated C header, replacing the internals of `transport.cpp`, `moves.cpp`, `snapshots.cpp`, and `events.cpp`.
   - Verification gate: Existing `net_transport.cpp`, `net_moves.cpp`, `net_movement_snapshot.cpp`, `net_rooms.cpp`, `net_duel.cpp`, and `aimval_net_simulator` pass bit-for-bit, plus `tools/server/build-linux.ps1` and `smoke-linux.sh` pass on ARM64.

## Open Questions for Ryan

1. **Is `services/lobby` worth porting now, or is Node fine while the Duel lobby API is still evolving?** Node currently has zero crash history here and zero build step, so porting it is a reliability and long-term maintenance choice rather than an urgent fix.
2. **Are you comfortable adding `rustup` / Cargo to the AimVal Windows dev shell (`tools/devshell.ps1`) and the ARM64 server Docker image (`tools/server/Dockerfile.build`)?** If you want AimVal to stay a single-toolchain C++20 repo for contributors and CI, skip Candidates 2 and 3 and only consider Candidate 1 (`services/lobby`), which stays outside CMake.
3. **When do you expect the Duel UDP protocol (`AV8`) to stabilize?** Porting `engine/net` codecs before the wire format stops changing will slow down feature work across the FFI boundary.
4. **Do you want `apps/client/frame_loop.cpp` (~2,940 lines) and `engine/render/viewmodel/viewmodel.cpp` (~1,900 lines) split into smaller C++ files first?** Based on git history, splitting those files will eliminate more agent friction and merge bugs than any language rewrite.
