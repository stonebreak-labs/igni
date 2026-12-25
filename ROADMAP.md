# Igni (`libigni`) Roadmap

> **North Star:** A lean, hardware-first, **pure ISO C11** SolidJS-inspired Data-Oriented Retained UI Framework under **Stonebreak Labs** — engineered to go toe-to-toe with **GPUI, Qt, React, and SolidJS** in fine-grained reactivity, 144Hz Full Post-FX & Vector GPU craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while compiling cleanly as a static `musl` unity build and freestanding `wasm32` binary with **zero templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## Active Focus: `v0.5.0` — Zero-Boilerplate Craft, Motion, 2D Canvas & First-Shot Agent Intuition

> **Status:** All 30 `v0.5.0` deliverables (`M1`–`M4`) are implemented and verified locally across all 5 toolchains, `make check-drift`, `make bench-tools`, `igni check --stress-text`, and multi-browser `igni verify --wasm` — ready for founder tag/push sign-off.
> **Latest Shipped Release:** **`v0.4.1`** ([GitHub Releases](https://github.com/stonebreak-labs/igni/releases) · [Live Site](https://igni.stonebreak.dev/)) under the MIT License (`linux-x86_64` and `linux-arm64`). Pre-rewrite Clay `v0.3.0` is permanently archived at **`legacy-clay-v0.3.0`**. *(Never `git push` without explicit user approval.)*

### Non-Negotiable `v0.5.0` Guardrails
1. **Pure ISO C11 Core Isolation:** `libigni_core.a` stays 100% freestanding ISO C11 with zero OS/GPU headers and zero external DSLs or codegen.
2. **Hot/Cold SoA Discipline (`0 B` `hot_slab` Growth):** `ig_layout_hot_t` (`64 B`) and `ig_style_hot_t` (`40 B`) remain untouched so 100k-node mounts stay `< 15 ms`; optional properties live in cold pools.
3. **Zero Cost When Unused:** Optional widgets, 2D canvas, arched text, emoji/SVG helpers, and keymaps dead-code-strip to `0 B` in `site/igni_hello.wasm`.
4. **Thin-Host Parity & Zero-Layout Hot Updates:** Layout, gesture physics, spring motion, and painting compile into one shared `ig_render_plan_t` across Vulkan, WebGPU, and WebGL2, keeping paint updates at `0` layout passes and `0%` idle CPU.

### Track 1 — Declarative Layout, Pseudo-States, Shortcuts & Motion (`v0.5.0-M1`)
- [x] **1. Complete Declarative Positioning, Layering & Sticky Scroll Headers:** Exposed `.pos` (relative, absolute, sticky), `.inset`, `.aspect_ratio`, `.pointer_events`, `.role`, and `.heading_level` directly on container/media specs in cold `layout_ext_pool`, resolving pinned scroll headers during render-plan compilation with `0` extra layout passes.
- [x] **2. Declarative Interactive States, GPU Tonal Transitions & Group-Hover Reveal:** Added `.interactive`, `.on_click`, `.ud`, `.tooltip`, `.active_sig`, `.hover_bg_tok`, `.press_bg_tok`, smooth `120 ms` paint-only transitions, and `.show_on_parent_hover` trailing reveals with automatic focusable keyboard activation.
- [x] **3. Unified Scoped Keymap Registry, Context Menus & Double-Click Props:** Added `.on_double_click`, `.menu_items`, `.on_context_menu`, and scope-owned `ig_keymap_t` declaring portable chords once to populate hotkeys, tooltips, menus, and the Command Palette (`0 B` when unused).
- [x] **4. Built-In Enter/Exit Motion & FLIP Layout Transitions:** Wired 144 Hz springs into modal, drawer, popover, toast, and conditional enter/exit, gliding tab/segmented indicators, smooth accordion expansion, and GPU affine FLIP list glides (`0 ms` snap under reduced motion).

### Track 2 — Complete Component, Vector & 2D Canvas Ergonomics (`v0.5.0-M2`)
- [x] **5. Media- & Inline-Ready Sliders:** Added decoupled `.a11y_label`, explicit `.w`, slim media rail variant (`IG_SLIDER_SLIM`) with centered hover-expanding thumb and optional `.buffered_sig`, plus user-only `.on_input` and `.on_commit` callbacks eliminating seek feedback loops.
- [x] **6. Circular & Custom-Vector Icon Buttons, 65 Built-In Icons & Optical Hairlines:** Expanded built-in 24×24 vector icons (`33 → 65`), added circular shape (`IG_BTN_CIRCLE`), `.size_rem`, `.icon_rem`, and custom `.on_paint_vec` callbacks, and defaulted viewBox vector strokes to `IG_STROKE_VIEWBOX` (`~1.05 px` optical floor).
- [x] **7. Rich Multi-Slot List Item & In-Place Rename:** Shipped `IG_LIST_ITEM` (leading slot, ellipsized title/subtitle/meta, hover-reveal trailing actions, selection, context menu) and `IG_INLINE_EDIT` (double-click/`Enter`/`F2` rename with `Esc` revert and focus restore).
- [x] **8. Custom-Row Reorderable Lists & Bounded Drag Preview:** Upgraded `IG_DND_LIST` to 64-bit keyed custom row callbacks with zero-layout GPU-transform neighbor shifting, portal-contained bounded drag preview pills, and `Alt+Up`/`Alt+Down` keyboard reordering.
- [x] **9. Immediate-Inside-Retained 2D Canvas Painter & Pan/Zoom Viewport:** Shipped `IG_CANVAS_2D` with frame-arena `ig_painter_t` drawing (lines, Beziers, arcs, rounded rects, dashed strokes, gradients, clips, text, images, hit regions) and `ig_viewport_2d_t` pan/wheel-zoom/pinch camera (`0` per-frame heap allocs, `0 B` when unused).
- [x] **10. Multi-Texture Custom Shaders:** Added optional secondary `ig_image_t` sampler (`u_image_b`, `1×1` fallback) alongside `u_image` in `IG_SHADER_CANVAS` and `igni shader`, preserving the locked 512-byte `IgShaderUbo` across SPIR-V, WGSL, and GLSL ES 3.00.

### Track 3 — Streaming-Safe Reactivity, Collections, 2D Virtual Grids & Persistence (`v0.5.0-M1`)
- [x] **11. Zero-Ceremony Formatted Signals:** Added stack-first `ig_sig_fmt` and `ig_tsig_fmt` with equality short-circuiting so live numeric readouts skip dirty propagation when unchanged.
- [x] **12. Ergonomic Keyed List Helpers & Multi-Selection Controller:** Added `<igni/short.h>` slice helpers (`IG_FOR_SLICE`, `IG_SLICE_AT`) and opt-in `ig_selection_t` (single, `Ctrl+Click`, `Shift+Click`, `Ctrl+A`, focus-follow) across lists, virtual grids, and data grids.
- [x] **13. Virtualized 2D Responsive Grid (`IG_VGRID`):** Mounts only `O(visible)` cell scopes with responsive auto-fit columns, 144 Hz scrolling (`< 25 µs/frame`), and 2D arrow-key navigation (`0 B` when unused).
- [x] **14. 1-Line Persistent Preference Signals:** Added bidirectional `ig_psig_*` signals backed by `ig_prefs_t` (`$XDG_CONFIG_HOME` on native, `localStorage` on WASM).

### Track 4 — Editorial Typography, Subpixel/OLED Clarity, Multi-Script & Color Emoji (`v0.5.0-M3`)
- [x] **15. Spacing-Locked 4-Phase Typography & Auto Per-Monitor LCD/OLED Subpixel Engine:** Unified vertical-only Y hinting, 4-phase (`0.25 px`) X placement, screen-pixel texel locking (`0.0000 px` layout drift), and DPI/size-calibrated CIE $L^*$ coverage across Vulkan, WGSL, and WebGL2. Defaults to per-monitor auto detection: 3× horizontal linear-light RGB/BGR LCD subpixel AA (`dualSrcBlend`) on standard-DPI opaque stripe LCDs, and `0 LSB` grayscale on OLEDs, HiDPI, rotated/arched text, translucent layer-shell surfaces, and WASM.
- [x] **16. Cross-Axis Typographic Baseline Alignment:** Added `IG_ALIGN_BASELINE` on flex rows using cached font ascent metrics (`0` extra shaping passes) so mixed-scale headers align cleanly.
- [x] **17. Proportional Tabular Numerals, Letter-Spacing & Weight Overrides:** Exposed `.tabular_nums` (OpenType `tnum` / WASM `tabular-nums`), `.letter_spacing_em`, and `.weight` overrides on text nodes.
- [x] **18. Multi-Font Script Fallback, Color Emoji Atlas & Wayland IME:** Added system script fallback chains (CJK, Cyrillic, Arabic, Devanagari), RGBA8 Color Emoji atlas (`COLRv1`/`CBDT`), and native Wayland `zwp_text_input_v3` with live caret-rect anchoring behind `ig_backend_vtable_t`.
- [x] **19. Opt-In Curved / Arched Text Primitive:** Shipped pure-C11 `IG_ARC_TEXT` placing shaped glyphs along a circular arc (`rise_rem`) with rotated bounds, hit-testing, and WCAG contrast auditing (`0 B` when unused).

### Track 5 — Native Desktop Pacing, Auto-Fit Windows & Cross-Backend Input Parity (`v0.5.0-M3`)
- [x] **20. Vblank-Locked Display-Rate Animation & Shader Pacing:** Coalesced external `watch_fd` bursts into signal writes while stepping `on_frame` and `ig_anim_tick` strictly once per `wl_surface.frame` vblank timestamp (`0%` idle CPU).
- [x] **21. Native Content-Fit Layer-Shell & Popup Auto-Sizing:** Added `fit_content_h` and `fit_content_w` in `src/backends/wayland/` deriving snug clamped dimensions from `ig_layout_solve()` before presenting.
- [x] **22. Discrete Mouse-Notch (`axis_value120`) vs. Smooth Touchpad Wheel & Core Gestures:** Exposed `ev->wheel_steps` and direction-reversing `ig_wheel_stepper_t` alongside pure-C11 drag, fling, long-press, and pinch-zoom recognizers (`ig_gesture.h`).
- [x] **23. Unified Key Character, Multi-Click & Pointer-Cancel Parity:** Normalized `IG_KEY_CHAR` + `ev->text`, universal `ev->click_count`, and `IG_EV_POINTER_CANCEL` across Wayland, WASM, and `igni ctl`.
- [x] **24. Opt-In Native Theme-Aware SVG & Fontconfig PUA Loader:** Added `include/igni/backends/ig_asset_load.h` (`0 B` in core) for luminance-adapted SVG rasterization and Fontconfig glyph-coverage probing.

### Track 6 — First-Shot Agent Intuition, Dynamic Motion Gates & Co-Design (`v0.5.0-M4`)
- [x] **25. Live-Tick Remount, Dropped-Click & Frame-Budget Stress Gate in `igni check`:** Added a `1152 ms` live-tick phase pumping timers, `on_frame`, and resizes during hover and in-flight clicks, failing on tick remounts, cancelled clicks, or layout thrash.
- [x] **26. Anti-Off-Road Lint Rules & Feature-Preserving Modular Split Guidance:** Added pure-C11 checks flagging hand-rolled raw-box sliders, unscaled raw-pixel vector strokes, manual 4-callback hover boilerplate, and coarse reactive slots, plus modular sub-header guidance on oversize files.
- [x] **27. Side-by-Side Visual Reference Diff (`--ref`) & Rendered-Pixel Shader/Vector Audit:** Added pure-C11 `[Reference | Current | Diff Heatmap]` contact-sheet diffing plus framebuffer contrast sampling over live shaders/images and blank/clipped vector detection across Dark & Light.
- [x] **28. `<igni/short.h>` Default & 5 Production App Blueprints:** Switched `igni init`, `igni doc`, and skills to `<igni/short.h>` by default and packed 5 runnable blueprints (`ide-inspector`, `media-shader`, `utility-popout`, `data-saas`, `ai-workstation`) into `bin/musl/igni`.
- [x] **29. Detached Live Co-Design Workbench & Internal SDK Drift Guards:** Shipped non-blocking `igni workbench <app> --detach --json` and separated internal SDK drift verification (`make check-drift` / `bin/check_sdk_drift`, including `IgShaderUbo` parity and roadmap/skill hygiene) from consumer `igni doctor [--wasm <site_dir>]`.
- [x] **30. Internal Codebase Modularization & First-Party Dogfood Upgrade:** Split oversized `src/` and `tools/` files into `< 1,000`-line modules, upgraded `examples/notes` and `examples/sysmon` onto `v0.5.0` keyed/reactive idioms, and wired `v0.5.0` showcases across `examples/flagship_site`.

### `v0.5.0` Milestone Execution Table

| Milestone | Status | Deliverables | Hard Exit Proof |
| :--- | :---: | :--- | :--- |
| **`v0.5.0-M1` — Declarative Core, Reactivity & Collections** | `[x]` | Items `1–4`, `11–14` | `0 B` `hot_slab` growth, `< 15 ms` 100k mount, sticky/interactive/keymap/FLIP/`VGRID`/`psig` green across `gcc`, `clang`, `musl`, `wasm32`, and ASan+LSan. |
| **`v0.5.0-M2` — Component, Vector & `CANVAS_2D` Craft** | `[x]` | Items `5–10` | Slim sliders, 65 icons, `LIST_ITEM`, `INLINE_EDIT`, custom-row `DND_LIST`, `CANVAS_2D`, and dual-image shaders verified across Vulkan, WebGPU, and WebGL2 (`0 B` leak in `igni_hello.wasm`). |
| **`v0.5.0-M3` — Typography, Subpixel, Emoji & Desktop Pacing** | `[x]` | Items `15–24` | Spacing-locked 4-phase OLED grayscale + auto Wayland 3× LCD subpixel, baseline/tabular/`ARC_TEXT`, Color Emoji, Wayland IME, vblank pacing, and `fit_content_h` verified. |
| **`v0.5.0-M4` — First-Shot Agent CLI, Motion Gates & Dogfooding** | `[x]` | Items `25–30` | `igni check` live-tick + `--ref` + rendered-pixel audit, anti-off-road lint, 5 blueprints, `--detach` Workbench, `make check-drift` split, and upgraded examples/flagship site. |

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
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG 2.2 AA+ math, and 64-component catalog.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — `ig_backend_vtable_t`, optical parity, and platform porting guide.
- [ISSUES.md](ISSUES.md) — Archived regression history (`ISS-001`–`ISS-003`).
- [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) — Self-contained AI craft & accessibility engineering standard.
- Chronological commit history lives in `git log`.
