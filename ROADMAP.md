# Igni (`libigni`) Roadmap

> **North Star:** A lean, hardware-first, **pure ISO C11** SolidJS-inspired Data-Oriented Retained UI Framework under **Stonebreak Labs** — engineered to go toe-to-toe with **GPUI, Qt, React, and SolidJS** in fine-grained reactivity, 144Hz Full Post-FX & Vector GPU craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while compiling cleanly as a static `musl` unity build and freestanding `wasm32` binary with **zero templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## Active Focus: `v0.5.0` — Zero-Boilerplate Craft, Motion, 2D Canvas & First-Shot Agent Intuition

> **Status:** `v0.5.0-M1..M6` (`Items 1–42`) are **code-complete and 5-toolchain + browser-WASM verified** ahead of clean-slate Swampbox dogfooding and founder tag/push sign-off.
> **Latest Shipped Release:** **`v0.4.1`** ([GitHub Releases](https://github.com/stonebreak-labs/igni/releases) · [Live Site](https://igni.stonebreak.dev/)) under the MIT License (`linux-x86_64` and `linux-arm64`). Pre-rewrite Clay `v0.3.0` is permanently archived at **`legacy-clay-v0.3.0`**. *(Never `git push` without explicit user approval.)*

### Non-Negotiable `v0.5.0` Guardrails
1. **Pure ISO C11 Core Isolation:** `libigni_core.a` stays 100% freestanding ISO C11 (`0` OS/GPU headers, `0` external DSLs or codegen).
2. **Hot/Cold SoA Discipline (`0 B` `hot_slab` Growth):** `ig_layout_hot_t` (`64 B`) and `ig_style_hot_t` (`40 B`) stay untouched (`< 15 ms` 100k mount); optional props live in cold pools.
3. **Zero Cost When Unused:** Optional widgets, 2D canvas, arched text, async channels/actions, emoji/SVG helpers, and keymaps strip to `0 B` in `site/igni_hello.wasm`.
4. **Thin-Host Parity & Zero-Layout Hot Updates:** Layout, gestures, springs, and painting compile into one `ig_render_plan_t` across Vulkan, WebGPU, and WebGL2 (`0` layout passes on paint updates, `0%` idle CPU).

### Tracks 1–6 — Completed `v0.5.0` Core, Craft, Typography, Pacing & CLI (`M1`–`M4`, Items `1–30`)
- [x] **1–4 (Track 1 — Layout, States, Keymaps & Motion):** Cold-pool `.pos` (relative/absolute/sticky), `.inset`, `.aspect_ratio`, `.pointer_events`, `.heading_level`; declarative `.interactive`, `120 ms` tonal transitions, `.show_on_parent_hover`; `.on_double_click`, `.menu_items`, scoped `ig_keymap_t`; 144 Hz enter/exit springs & GPU FLIP list glides.
- [x] **5–10 (Track 2 — Component, Vector & `CANVAS_2D` Craft):** Translucent slim media slider (`IG_SLIDER_SLIM`, `.buffered_sig`, `.on_input`/`.on_commit`); 65 icons, `IG_BTN_CIRCLE`, `.on_paint_vec`, `IG_STROKE_VIEWBOX`; `IG_LIST_ITEM` & `IG_INLINE_EDIT`; 64-bit custom-row `IG_DND_LIST`; `IG_CANVAS_2D` (`ig_painter_t` + `ig_viewport_2d_t`); dual-sampler `u_image_b` shaders & cold-pool scoped subtree accent (`.accent_sig`, `ig_node_set_accent`).
- [x] **11–14 (Track 3 — Reactivity, Collections & Persistence):** Stack-first `ig_sig_fmt` / `ig_tsig_fmt`; `IG_FOR_SLICE` + `ig_selection_t` multi-select; `O(visible)` 2D `IG_VGRID`; 1-line persistent `ig_psig_*` signals.
- [x] **15–19 (Track 4 — Editorial Typography, Subpixel, Multi-Script & Emoji):** Spacing-locked 4-phase CIE $L^*$ text with auto Wayland 3× LCD RGB/BGR subpixel (`dualSrcBlend`) vs. `0 LSB` OLED/HiDPI/WASM grayscale; `IG_ALIGN_BASELINE`; `.tabular_nums`, `.letter_spacing_em`, `.weight`; multi-script fallback, RGBA8 Color Emoji, Wayland `zwp_text_input_v3` IME; curved `IG_ARC_TEXT`.
- [x] **20–24 (Track 5 — Desktop Pacing, Auto-Fit & Input Parity):** Wayland `linux-dmabuf-v1` `main_device` startup GPU routing, 360 Hz sub-us vblank pacing (`0%` idle CPU), triple-buffered Vulkan; `fit_content_h`/`fit_content_w` layer-shell & popup sizing; `axis_value120` wheel steps + `ig_gesture.h`; unified `IG_KEY_CHAR`/`click_count`/`POINTER_CANCEL`; opt-in `ig_asset_load.h` SVG/PUA loader.
- [x] **25–30 (Track 6 — First-Shot Agent CLI, Motion Gates & Modularization):** `1152 ms` live-tick remount/click-cancelled gate in `igni check`; anti-off-road lint rules; `--ref` 3-column visual diff + paint-order-aware pixel contrast audit; `<igni/short.h>` default + 5 blueprints; detached `igni workbench --detach` + internal `make check-drift` split; `< 1,000`-line SDK modularization & Flagship Site dogfooding.

### Track 7 — Robust Async, Networking, Live GPU Hot-Swap & Anti-Slop Verification (`v0.5.0-M5`)
- [x] **31. First-Class Async Actions & Optimistic Mutations (`ig_action_t`):** Scope-owned mutation primitive (`ig_action.h`, `<igni/short.h>` `ACTION`, `0 B` when unused) with `.action` binding on buttons, icon buttons, and menu items — enforcing single-flight idempotency (`drop` vs. `supersede`), automatic inline busy state, `.optimistic` + `.rollback` with a monotonic mutation lease (preventing stale broadcasts from snapping toggles backward), and single-owner non-replaying action toasts.
- [x] **32. Declarative Async Resource Views & Built-In Input Debouncing (`IG_RESOURCE_VIEW` + `.debounce_ms`):** Extend `ig_resource_t` and `IG_TEXTFIELD` with `.debounce_ms`, key-switch reset (`loading` skeleton on new key vs. non-destructive `refreshing` on same key), and 1-macro `IG_RESOURCE_VIEW` (`RESOURCE_VIEW`) wiring Stonebreak skeletons, spinners, empty states, and retryable error alerts in 5 lines.
- [x] **33. Transport-Agnostic Wire Channel & Recorded-Trace / Chaos Replay (`ig_channel_t`):** Pure-C11 duplex RPC and stream framing (`ig_channel.h`, `0` OS headers in core, `0 B` when unused) with request-ID correlation, timeouts, reconnect backoff, thin native POSIX FD (`watch_fd`) and browser WASM (`fetch`/`WebSocket`) adapters, and deterministic `ig_channel_replay` trace + network-chaos injection (`150–600 ms` latency, jitter, bursts, `30 Hz` streams) eliminating `if (demo_mode)` dual codepaths.
- [x] **34. Frame-Rate-Invariant Stream & Audio Smoother (`ig_smooth.h`):** Pure-C11 continuous-time asymmetric attack/release (`1 - expf(-dt / tau)`), inter-packet slewing (`30 Hz → 360 Hz` without staircases), exact `O(dt)` kinematic peak-hold gravity, and wrap-safe monotonic phase integration (`0 B` when unused).
- [x] **35. Core Menu Trigger-Toggle, Anchor Survival & Context-Level Toast Deduplication:** Track `open_anchor` in `ig_context_menu_open_at_node` so re-clicking an open trigger closes cleanly without press-close/click-reopen flicker, snapshot anchor bounds if a parent row updates while open, and deduplicate keyed/identical toasts across transient window remounts (`ig_toast_push_keyed`).
- [x] **36. Live Mid-Session Wayland `main_device` GPU Hot-Swapping:** Keep `zwp_linux_dmabuf_feedback_v1` open across the Wayland session, maintain a compact CPU RGBA8 shadow table for live `ig_image_t` handles, and seamlessly recreate `VkDevice`, pipelines, glyph atlas, textures, and swapchains on mid-session `main_device` changes with zero lost UI state.
- [x] **37. Deep Call-Graph & Anti-Demo-Bypass Rules in `igni lint` & `igni shader check`:** Walk 2+ helper call hops and flag widget loops inside `IG_REACTIVE_SLOT`, flag dual-codepath `demo_mode` branches bypassing `ig_channel_t`, flag un-debounced `on_change` RPC spam, and flag raw `u_time_dpi.x * <uniform>` shader phase jumps (`SH011`).
- [x] **38. Built-In Async Chaos, Menu-Toggle, Reopen, Shader-Jitter & Input-Overflow Gate in `igni check`:** Exercise trigger re-click toggling, rapid double-click idempotency + single-toast assertions, `350 ms` latency + `30 Hz` stream updates while menus are open, root unmount/remount toast-replay checks, 8-frame `30 Hz` step shader temporal-jitter bounds, and deterministic horizontal/vertical placeholder & fixed-input overflow checks across all input and picker components inside `igni check`, synced across all 4 product surfaces.

### Track 8 — Compiler, Linker & SDK-First Lean Builder Overhaul (`v0.5.0-M6`)
- [x] **39. Release Toolchain, WASM Bulk-Memory/SIMD & `libigni_release.a`:** Drop `-ffreestanding -fno-builtin` scalar byte loops on WASM in favor of native `memory.copy`/`memory.fill` + `-msimd128` (`~3×` faster render-plan compile), remove `-mllvm -enable-machine-outliner` on Clang `-Oz -flto -fuse-ld=lld --icf=safe` (`~2×` faster hot layout/paint loops while staying strictly within pre-Slice-2/3 release byte caps, plus opt-in `make release-pgo`), ship dedicated FatLTO `libigni_release.a` (`-59%` consumer `igni build --release` size under Clang & GCC), and reclaim `bin/musl/igni` headroom (`64 KB` ELF page-aligned on `arm64`, x86_64-only `noseparate-code`).
- [x] **40. Bit-Exact SPIR-V Delta Dedup & Native Dead-Code Isolation:** Deduplicate `ui_sdf_nodual.frag.spv` against `ui_sdf.frag.spv` via piecewise SSA-ID word delta in `pack_spv --delta` (`12,166 B -> 503 B` DEFLATE `.rodata`, `-11.4 KB` across every native binary with 100% bit-exact `glslc` SPIR-V & Vulkan `dualSrcBlend` validation compliance, removing `REL_OUTLINE_LDFLAG` from `igni-notes`), decouple right-click default context-menu hooks lazily via `ig_cmenu_register_` (stripping `cmenu_*` to `0 B` in minimal apps while preserving all `ig_win_menu`/`.menu_items`/`.selectable`/`.href`/`PROSE`/`CODE_BLOCK`/editor menus) alongside lazy `ext-session-lock-v1` protocol isolation, and enforce `NATIVE_HELLO_OPT_IN_LEAK` symbol tripwires in `make check-drift`.
- [x] **41. SDK-First Flattened `BOX`, Zero-Bitfield Struct Packing & First-Class Custom Components:** Flatten `ig_box_t` (`BOX(.pad = ..., .bg_tok = ...)` matching the other 64 flat widgets while keeping intuitive props inline for `clangd` autocomplete), pack `4 B` Q10 `ig_len_t` (`0` bitfields, `#/studio` `cc.wasm` parity) and `1 B` enum typedefs, emit `NULL` on empty container calls, 2-register `TEXT("...")`, `.rodata` `const` spec hoisting, and `-std=c11 -Wpedantic`-clean `IG_COMPONENT` / `COMPONENT` & slotted container builders (`0` `_ig_ctx` leaks, returning `ig_node_t` alongside explicit `ig_node_*` C decorators).
- [x] **42. Codebase View Migration, 4-Surface Sync & Tightened Footprint Caps:** Migrate `src/workbench/`, `examples/*`, and `igni init` blueprints to flattened `BOX` & custom components, update `igni lint`/`igni index`/API docs/`make studio-sdk`/Handbook/5 skills, refresh `make update-benchmarks`, and lock tightened binary caps across CI and `make check-drift`.

### `v0.5.0` Milestone Execution Table

| Milestone | Status | Deliverables | Hard Exit Proof |
| :--- | :---: | :--- | :--- |
| **`v0.5.0-M1` — Declarative Core, Reactivity & Collections** | `[x]` | Items `1–4`, `11–14` | `0 B` `hot_slab` growth, `< 15 ms` 100k mount, sticky/interactive/keymap/FLIP/`VGRID`/`psig` green across `gcc`, `clang`, `musl`, `wasm32`, and ASan+LSan. |
| **`v0.5.0-M2` — Component, Vector & `CANVAS_2D` Craft** | `[x]` | Items `5–10` | Slim sliders, 65 icons, `LIST_ITEM`, `INLINE_EDIT`, custom-row `DND_LIST`, `CANVAS_2D`, dual-image shaders, and scoped accent verified (`0 B` leak in `igni_hello.wasm`). |
| **`v0.5.0-M3` — Typography, Subpixel, Emoji & Desktop Pacing** | `[x]` | Items `15–24` | Spacing-locked 4-phase OLED grayscale + auto Wayland 3× LCD subpixel, baseline/tabular/`ARC_TEXT`, Color Emoji, Wayland IME, 360 Hz pacing, and `fit_content_h` verified. |
| **`v0.5.0-M4` — First-Shot Agent CLI, Motion Gates & Dogfooding** | `[x]` | Items `25–30` | `igni check` live-tick + `--ref` + rendered-pixel audit, anti-off-road lint, 5 blueprints, `--detach` Workbench, `make check-drift` split, and upgraded examples/flagship site. |
| **`v0.5.0-M5` — Robust Async, Live GPU Hot-Swap & Anti-Slop Gate** | `[x]` | Items `31–38` | `ig_action_t`, `IG_RESOURCE_VIEW`, `ig_channel_t` + replay/chaos, `ig_smooth.h`, menu toggle/toast fixes, live Wayland `VkDevice` hot-swap, deep lint + `igni check` chaos gate green across all 5 toolchains (`0 B` leak in `igni_hello.wasm`). |
| **`v0.5.0-M6` — Compiler, Linker & SDK-First Lean Builder Overhaul** | `[x]` | Items `39–42` | Consumer `igni build --release` `289 KB` minimal / `346 KB` Hello (`344 KB` SDK `igni-hello`, `1,418 KB` `igni-site`, `605 KB` static `musl` CLI), `503 B` SPIR-V delta, WASM `~3×` render-plan speed + `wasm-opt` (`67 KB` / `29 KB` Br core, `201 KB` / `87 KB` Br Hello, `497 KB` / `194 KB` Br Site + 9 chunks `<= 238 KB`), `9.8 ms` mount / `2.9 ms` 100k layout / `37 ns` paint, `0` opt-in symbol leaks, flattened `BOX` + slim `48 B` `ROW`/`COL` + `28 B` `TEXT` + `-Wpedantic` `COMPONENT`/`CONTAINER` SDK synced across all 4 surfaces & 5 toolchains. |

---

## Shipped Releases & Milestones (High-Level Delta)

*Detailed chronological changelogs live in `git log` and [GitHub Releases](https://github.com/stonebreak-labs/igni/releases).*

| Release / Phase | Status | Key Shipped Capabilities |
| :--- | :---: | :--- |
| **Phase 0–1 (`legacy-clay-v0.3.0`)** | `[x]` | Incubated Layers 0–2 (`rem` scaling, WCAG math, Focus/Hints/Palette, Clay safe containers, pure-C11 lint/verify) in Ogreland, then extracted standalone repo; archived at `legacy-clay-v0.3.0` prior to DOD Retained rewrite. |
| **`v0.1.0` (`M0`–`M12c`)** | `[x]` | Pure ISO C11 DOD Retained scene graph + Solid-style signals, owned Flexbox/Wrap/Grid layout, Hot/Cold SoA (`< 15 ms` 100k mount), 4× MSAA linear `RGBA16F` Vulkan/WebGPU/WebGL2 + OLED 4-phase CIE $L^*$ text + Dual Kawase crystal glass + `IG_SHADER_CANVAS`, gap-buffer `ig_doc_t`, Stonebreak Core art direction, unified static `musl` `bin/igni`, runtime GPU tiering, in-browser `cc.wasm` Studio, Flagship Site (`igni.stonebreak.dev`), `sysmon`, `notes`, and `x86_64`/`arm64` GitHub Release CI. |
| **`v0.1.1`** | `[x]` | Moved touch drag/momentum physics into core C11 (`ig_input_touch_*`), locked `100dvh`/`visualViewport` Mobile Web Shell, enforced shared physical-pixel text rounding across Vulkan & WASM, refined `IG_PROSE` inline code chips & universal portal-root containment. |
| **`v0.1.2`** | `[x]` | Added shader Dynamic Resolution Scaling (DRS), pure-C11 `igni verify --wasm` (loopback HTTP + CDP/BiDi + in-RAM PNG MAE, zero Node/Python), DEFLATE offline doc blob packing, and live programmatic `tools/gen_benchmarks.c` telemetry. |
| **`v0.2.0`** | `[x]` | Completed Igni rebrand (`libigni`, `IG_*`/`ig_*`, `igni.stonebreak.dev`), shipped opt-in struct-free `<igni/short.h>`, auto-generated C11 API docs (`tools/gen_api_docs.c`) with clickable Quick-Doc chips, and 15-chapter Docs Handbook. |
| **`v0.3.0`** | `[x]` | Shipped single-source GLSL 450 `igni shader` (SPIR-V/WGSL/WebGL2 transpiler & linter), declarative `IG_ROUTER` with zero-bundler lazy WASM route chunks, `IG_SHADER_PLAYGROUND`, Workbench A/B Review & `--shader` studio, multi-route WASM parity, and `llms.txt`/ARD discovery. |
| **`v0.3.1`** | `[x]` | Added Wayland `wlr-layer-shell-unstable-v1` + `wl_output` v4 hotplug + transparent Vulkan swapchains, browser compat #1–#12 (synchronous clipboard, incremental `AriaBridge`, `.href` links, `prefers-color-scheme`), opt-in core `Ctrl+F` Find bar (`ig_win_find`), and Flagship Site nav/Home reorg. |
| **`v0.4.0` (`M13`–`M15`)** | `[x]` | Shipped GPU image pipeline (`IG_IMAGE`, `DMA-BUF`/`VkImage`/`GPUExternalTexture`), native OS portals/chrome/notifications/tray/prefs, reactive `IG_TABLE` & 100k-row `IG_DATA_GRID`, `ig_resource_t` async & form/picker/chart/AI-Agent widgets (59 total), 15-command `igni` (`index`, `build`, `run`, `check` Contact-Sheet PNG), Workbench Shaders tab, and Guided Studio demos. |
| **`v0.4.1`** | `[x]` | Added layout-time wrapped-text prewrap caching, `O(log N)` hover URL truncation, latched touch scroll, lazy browser host JS split (`igni_webgpu`/`igni_webgl2`/`igni_web_os.js`), non-blocking async browser shader compilation, zero-flash WASM chunks, and Wayland `ext-session-lock-v1` multi-output lock. |

---

## Post-`v0.5.0` Roadmap (`v0.6.0+` Toward `1.0` — Grounded in Stonebreak Labs Philosophy)

> **Guiding Principle ([Stonebreak Labs](https://github.com/stonebreak-labs)):** *"Handmade shouldn't take years, modern shouldn't be bloated, strict shouldn't be slow, and AI shouldn't be slop."*
>
> **Protecting the Moat (Hard Budgets on Every Milestone):**
> - **Zero cost for unused features:** New subsystems (i18n/BiDi, observability/replay, FSMs, extra widgets, dev hooks) must dead-code-strip cleanly (`0 B` in `site/igni_hello.wasm`), never bloat hot SoA slabs, and keep route-only widgets inside lazy WASM chunks.
> - **Non-negotiable CI budgets:** Enforce hard caps on `igni_core.wasm`, `Hello` (native & WASM), static `bin/musl/igni`, 100k-node timings, CLI latency, `< 10 s` fast-check loops, `0%` idle CPU, and `0 MiB` idle dGPU VRAM.
> - **Delete & trim as a habit:** Pair every feature expansion with simplification and footprint audits so `1.0` stays as lean and fast as `v0.3.0`.

### `M16` — Full WCAG 2.2 AA `1.0` Gate, Native OS Screen-Reader Bridges & Direct Cross-Platform Backends
- [x] **Rendered-Pixel Contrast Audit Over Custom Shaders** *(Shipped in `v0.5.0`)*: Samples live framebuffer pixels around text and chips over `IG_SHADER_CANVAS`/`IG_IMAGE` backdrops in `igni check`.
- [ ] **Complete Mechanical WCAG 2.2 AA Build-Time Gate (`22+` Pure-C11 Rules):**
  - Landmarks & bypass blocks (`2.4.1` / `1.3.1`), automated `igni verify` text-spacing override pass (`1.4.12` + OS High-Contrast / Forced-Colors), mechanical reading-order vs. `Tab`-order & drag-alternative audits (`2.4.3` / `2.5.7`), and `polite`/`assertive` live regions (`4.1.3`).
- [ ] **Native OS Screen-Reader Bridges (`4.1.2` / `4.1.3`):** Optional Linux AT-SPI2 (D-Bus) bridge draining `ig_a11y_drain_changes()`, plus Windows UIA and macOS NSAccessibility hooks.
- [ ] **Optional Local-AI Semantic WCAG Audit (`igni audit --semantic`):** Opt-in local vision/LLM pass (`llama.cpp` / Ollama OpenAI-compatible endpoint, zero cloud or core bloat) auditing alt-text accuracy, color-only meaning, and plain-language errors.
- [ ] **Direct Native Cross-Platform Backends (Zero Middleware Bloat):** Direct Windows (Win32 + Vulkan/D3D12) and macOS (Cocoa + Metal) behind `ig_backend_vtable_t`, extending `igni shader` with Metal MSL and Windows HLSL targets.

### `M17` — Global Internationalization (i18n), BiDi/RTL, CJK, Color Emoji & Native IME
- [x] **Multi-Font Script Fallback, RGBA8 Color Emoji Atlas & Wayland `zwp_text_input_v3` IME** *(Shipped in `v0.5.0`)*.
- [ ] **BiDi/RTL & Unicode Line-Breaking:** UAX #9 BiDi reordering & mixed-script caret/selection (Arabic, Hebrew) and UAX #14 CJK/Unicode line-breaking.
- [ ] **Logical Layout & Automatic RTL Mirroring:** Logical `start`/`end` padding, alignment, and flex/grid mirroring driven by a reactive `dir` signal, verified via `igni verify --dir ltr,rtl`.
- [ ] **Centralized Copy Dictionary & `igni` Translation CLI:** Pure-C11 message catalog separating prose from layout/telemetry code, paired with an `igni` command auditing missing/unused/hardcoded strings, plural/format parity, CLDR pluralization, and multi-locale overflow (`0` multi-megabyte ICU dep in core).

### `M18` — Deep Hardening, Live Signal/Frame Profiler & Language Ecosystem
- [ ] **Continuous Fuzzing & Property Testing:** LibFuzzer/AFL++ harnesses for the layout solver, `ig_doc_t` gap buffer, vector tessellator, and render-plan compiler (`0` crashes/UB/hangs).
- [ ] **Live Performance & Signal Profiler (`Ctrl+Shift+I`):** Inspector frame-time waterfall, dirty-node paint/layout heatmaps, and reactive dependency tracing (*"why did this node repaint?"*).
- [ ] **Zero-Overhead Language Bindings & Turnkey Packaging:** Thin ABI-native bindings for Zig, Rust, C++, and Odin plus CMake `find_package`, Meson subproject, and AUR/Homebrew packaging.

### `M19` — Deterministic Observability, Session Replay, Time-Travel & Reactive State Machines
- [ ] **Zero-Overhead Telemetry, Replay & Reactive FSMs:** Structured frame/causal/pool telemetry, deterministic input/checkpoint session replay & time-travel debugging turning live bugs into regression tests, and a pure-C11 reactive FSM primitive wired into signals, scopes, and `igni audit --explore`.
- [ ] **Head-to-Head Observability Benchmark:** Prove built-in observability, replay, and FSM tooling beats heavy external stacks (Sentry, Datadog RUM, Grafana Faro) on overhead, determinism, and AI debuggability.

### `M20` — Pre-1.0 Platform Parity (Desktop & Web)
- [x] **Interruptible Spring/FLIP Transitions & Public 2D Canvas Escape Hatch** *(Shipped in `v0.5.0`)*.
- [ ] **Desktop Reliability & Polish:** GPU device-lost / sleep-wake recovery without losing app state; MIME-typed rich clipboard (images/HTML/custom), cross-window tear-off DnD, Linux primary selection, stylus/tablet pressure; wide-gamut Display P3 / HDR and live per-monitor mixed-DPI handoffs; locked `1.0` ABI stability contract (with explicit scope boundary for mobile native & SVG/PDF export).
- [ ] **Web Team Production Parity:** Full browser autofill / password-manager & mobile input-type parity; DOM Foreign Element Portal (syncing real HTML iframes/maps/Stripe/video widgets to Igni layout boxes); static HTML prerender shell + streaming startup; clean History API URLs (`/docs`) with scroll restoration, PWA cache busting, and safe-area insets; first-party web host adapters (`fetch`, WebSockets/SSE, IndexedDB/OPFS, Web Workers) and symbolicated crash reporting.

### Deferred Showcase Depth, Zero-Deps CI Container & Ecosystem Migration
- [ ] **Deferred Multicast Hardware Topology DnD Depth:** Full Multicast-authentic drag-and-drop app-to-GPU/CCD routing with floating drag pill, drop-zone highlights, hover ribbon focus, and interactive per-node inspector controls (GPU desktop policy, Auto Memory Saver slider, monitor scale, RAM Top Apps, Core Group pinned apps, App Game Mode / Post-FX / Remember Rule) in `#/examples/topology`.
- [ ] **Lean Zero-Deps CI/CD Container & `igni ci` Tooling:** Ultra-minimal `FROM scratch` OCI container wrapping static `bin/musl/igni` (~1 MB total), reusable GitHub Actions workflows, SARIF/GitHub annotations, footprint gates, PR pixel-diff filmstrips, and one-command release bundling.
- [ ] **Ogreland Migration, Steam Island & Reproducible Peer Benchmarks:** Upgrade Ogreland's `.igni-pinned/` to `v0.5.0`, finish native `ogre-shell` widgets (`Swampbox`, `Elsewhen`, `Calendar`, `Steam Island`, `ogre-bar`) off `legacy-clay-v0.3.0`, and publish a reproducible local benchmark kit vs. GPUI, Qt 6, GTK4, egui, and Electron/React.

---

## Reference Docs

- [AGENTS.md](AGENTS.md) — Consumer-vs-SDK manual, maintainer pipelines, benchmarking, and isolation rules.
- [docs/architecture-v1.md](docs/architecture-v1.md) — DOD Retained Scene Graph, Solid-style signals, GPU pipeline, and verification gates.
- [docs/studio-compiler.md](docs/studio-compiler.md) — In-browser `cc.wasm` Studio compiler, `xcc` linker patch, and `make studio-sdk` pipeline.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG 2.2 AA+ math, and 65-component catalog.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — `ig_backend_vtable_t`, optical parity, and platform porting guide.
- [ISSUES.md](ISSUES.md) — Archived regression history (`ISS-001`–`ISS-003`).
- [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) — Self-contained AI craft & accessibility engineering standard.
- Chronological commit history lives in `git log`.
