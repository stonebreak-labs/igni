# Igni (`libigni`) Roadmap

> **North Star:** A lean, hardware-first, **pure ISO C11** SolidJS-inspired Data-Oriented Retained UI Framework under **Stonebreak Labs** — engineered to go toe-to-toe with **GPUI, Qt, React, and SolidJS** in fine-grained reactivity, 144Hz Full Post-FX & Vector GPU craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while compiling cleanly as a static `musl` unity build and freestanding `wasm32` binary with **zero templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## Active Focus: Post-`v0.5.0` (`v0.6.0` Toward `1.0`)

> **Latest Shipped Release:** **`v0.5.0`** ([GitHub Release](https://github.com/stonebreak-labs/igni/releases/tag/v0.5.0) · [Live Site](https://igni.stonebreak.dev/)) under the MIT License (`linux-x86_64` and `linux-arm64`, `0`-dep static `musl` CLI, C11 SDK, native demos, and freestanding WebAssembly site). Pre-rewrite Clay `v0.3.0` is permanently archived at **`legacy-clay-v0.3.0`**. *(Never `git push` without explicit user approval.)*
> **Current Priority:** Migrate Stonebreak Site & Ogreland onto `v0.5.0`, then begin `M16`–`M20` toward `1.0`.

### Non-Negotiable Core Guardrails
1. **Pure ISO C11 Core Isolation:** `libigni_core.a` stays 100% freestanding ISO C11 (`0` OS/GPU headers, `0` external DSLs or codegen).
2. **Hot/Cold SoA Discipline (`0 B` `hot_slab` Growth):** `ig_layout_hot_t` (`64 B`) and `ig_style_hot_t` (`40 B`) stay untouched (`< 15 ms` 100k mount); optional props live in cold pools.
3. **Zero Cost When Unused:** Optional widgets, 2D canvas, arched text, async channels/actions, emoji/SVG helpers, and keymaps strip to `0 B` in `site/igni_hello.wasm`.
4. **Thin-Host Parity & Zero-Layout Hot Updates:** Layout, gestures, springs, and painting compile into one `ig_render_plan_t` across Vulkan, WebGPU, and WebGL2 (`0` layout passes on paint updates, `0%` idle CPU).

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
| **`v0.5.0` (`M1`–`M7`)** | `[x]` | Shipped SolidJS-style keyed `ig_list_store_t`/`FOR_STORE`/`MEMO_*`/`ig_sig_sync_*`, portal-aware optimistic `ACTION` leases, `RESOURCE_VIEW`, `ig_channel_t`, `CANVAS_2D`, declarative `IMAGE(.url_sig)` with 128-slot LRU, flattened `BOX`/`COMPONENT`/`CONTAINER`, 66 widgets & 70 icons, auto LCD/OLED 4-phase text + Emoji + Wayland IME + live `VkDevice` hot-swap, pure-C11 parallel `build.c` + multi-arch `ghcr.io/stonebreak-labs/igni-ci`, TOON-first 15-command CLI with static C11 call/signal/perf-smell analysis, and verbatim Ogreland Swampbox UI in WASM (`7450ec5`). |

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
- [ ] **Web Team Production Parity:** Automatic content-hash cache-busting (`?v=<hash>` stamped by `igni build --wasm` onto host JS, `.wasm`, lazy route chunks, and shaders so CDN/browser caches never split-version across deploys); full browser autofill / password-manager & mobile input-type parity; DOM Foreign Element Portal (syncing real HTML iframes/maps/Stripe/video widgets to Igni layout boxes); static HTML prerender shell + streaming startup; clean History API URLs (`/docs`) with scroll restoration, PWA cache busting, and safe-area insets; first-party web host adapters (`fetch`, WebSockets/SSE, IndexedDB/OPFS, Web Workers) and symbolicated crash reporting.

### Deferred Showcase Depth, Zero-Deps CI Container & Ecosystem Migration
- [ ] **Deferred Multicast Hardware Topology DnD Depth:** Full Multicast-authentic drag-and-drop app-to-GPU/CCD routing with floating drag pill, drop-zone highlights, hover ribbon focus, and interactive per-node inspector controls (GPU desktop policy, Auto Memory Saver slider, monitor scale, RAM Top Apps, Core Group pinned apps, App Game Mode / Post-FX / Remember Rule) in `#/examples/topology`.
- [ ] **Lean Zero-Deps CI/CD Container & `igni ci` Tooling:** Ultra-minimal `FROM scratch` OCI container wrapping static `bin/musl/igni` (~1 MB total), reusable GitHub Actions workflows, SARIF/GitHub annotations, footprint gates, PR pixel-diff filmstrips, and one-command release bundling.
- [ ] **Ogreland Migration, Steam Island & Reproducible Peer Benchmarks:** Upgrade Ogreland's `.igni-pinned/` to `v0.5.0`, finish native `ogre-shell` widgets (`Swampbox`, `Elsewhen`, `Calendar`, `Steam Island`, `ogre-bar`) off `legacy-clay-v0.3.0`, and publish a reproducible local benchmark kit vs. GPUI, Qt 6, GTK4, egui, and Electron/React.

---

## Reference Docs

- [AGENTS.md](AGENTS.md) — Consumer-vs-SDK manual, maintainer pipelines, benchmarking, and isolation rules.
- [docs/architecture-v1.md](docs/architecture-v1.md) — DOD Retained Scene Graph, Solid-style signals, GPU pipeline, and verification gates.
- [docs/studio-compiler.md](docs/studio-compiler.md) — In-browser `cc.wasm` Studio compiler, `xcc` linker patch, and `make studio-sdk` pipeline.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG 2.2 AA+ math, and 66-component catalog.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — `ig_backend_vtable_t`, optical parity, and platform porting guide.
- [ISSUES.md](ISSUES.md) — Archived regression history (`ISS-001`–`ISS-003`).
- [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) — Self-contained AI craft & accessibility engineering standard.
- Chronological commit history lives in `git log`.
