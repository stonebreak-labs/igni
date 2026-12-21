# Ignite UI (`libigniteui`) Roadmap

> **North Star:** A lean, hardware-first, **pure ISO C11** SolidJS-inspired Data-Oriented Retained UI Framework under **Stonebreak Labs** — engineered to go toe-to-toe with **GPUI, Qt, React, and SolidJS** in fine-grained reactivity, 144Hz Full Post-FX & Vector GPU craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while compiling cleanly as a static `musl` unity build and freestanding `wasm32` binary with **zero templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## Active Phase: `v1.0` Complete (M0–M4 Independently Verified) — Ready for Ogreland Migration & Public Launch Review

> **Architecture Specification:** See [docs/architecture-v1.md](docs/architecture-v1.md) for the complete locked blueprint, SoA memory/handle model, Solid-style signal/scope/control-flow design, Post-FX & Vector GPU pipeline, pure-C11 examples, and hard verification gates.
> **Ogreland Stability Snapshot:** Pre-rewrite `v0.3.0` (Clay-based) is permanently tagged at **`v0.3.0`** for existing Ogreland consumers (`Multicast`, `Sentry Ward`, `Swampbox`, `ogre-bar`). `v1.0` is complete locally on `main` with zero legacy Clay bloat. *(Strictly local — never `git push` without explicit user approval.)*

### `v1.0` Milestones
1. **M0 — Snapshot & Spec *(Done)*:** Tagged `v0.3.0`; committed [docs/architecture-v1.md](docs/architecture-v1.md).
2. **M1 — DOD Retained Core Engine *(Done — Independently Verified)*:**
   - Growable contiguous SoA scene graph + 32-bit generational handles (`iui_node_t`, `iui_scope_t`, `iui_sig_t`, `iui_effect_t`, `iui_win_t`, `iui_doc_t`), zero legacy Clay dependency, zero OS/POSIX headers.
   - SolidJS-inspired fine-grained reactivity (`iui_scope_t` + LIFO `on_cleanup`, 3-state diamond-glitch-free Signals/Memos/Effects/`IUI_BATCH`/`IUI_UNTRACK`, direct node property bindings, Scoped Context, `IUI_SHOW`, `IUI_SWITCH`/`IUI_MATCH`, 64-bit keyed `IUI_FOR`, O(visible) `iui_virtual_list`).
   - Owned DOD layout engine (**Flexbox + Flex-Wrap + CSS Grid with W3C iterative `minmax` freezing + Absolute/Anchored Flip + Scroll**, dirty-subtree incremental cache, first-class `rem`).
   - Live-geometry **Capture → Target → Bubble** event router (inverse affine transforms, focus traps, DnD), reactive async/timer runtime, persistent OS accessibility tree + WCAG auditor, atomic idempotent theme engine, pure-C11 declarative builder API, and `v1.0` backend ABI + render plan compiler.
   - *Verified:* `134/134` tests pass on `gcc`, `clang`, static `musl-gcc -static`, freestanding `wasm32` (`56 KB`), and ASan+UBSan+LSan (`0` leaks/UB); 100k-node benchmark proves `0` layout passes (`35.5 ns/update`) on paint-only signal updates, `0.08 ms` (`3` visits) dirty-subtree solve, and `2.72 µs/frame` 100k-row virtual scroll.
3. **M2 — Full Post-FX & Vector GPU Engine + Native Systems *(Done — Independently Verified; Resolved `ISS-001` & `ISS-003`)*:**
   - Pure-C11 2D vector path engine (adaptive Bezier flattening, ear-clipping fill + AA fringe, round-cap/join AA strokes) + 32 curated built-in vector icons.
   - Desktop system font discovery (`gsettings`/GTK/Fontconfig: proportional `Adwaita Sans` + `Adwaita Mono` + desktop default size + 8-slot variable-font `wght` + HarfBuzz OT shaping + runtime zoom) with gamma-correct linear-light `RGBA16F` glyph blending.
   - Atomic, instant, 100% idempotent Dark/Light theme engine (`0.0000%` roundtrip pixel drift across `0/912,000 px`, `layout_passes_delta = 0`).
   - Full GPU Post-FX & Vector parity across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00: linear/radial gradients + blue-noise dither, analytical single-quad `erf` SDF drop shadows, pooled Dual Kawase frosted backdrop blur, subtree 2D affine transform layers, and native Wayland multi-window (`xdg_toplevel`) + escaping `xdg_popup` (`xdg_positioner`) + `eventfd`/`timerfd` loop (`0 MiB` idle dGPU VRAM).
   - *Verified:* `134/134` M1 + `35/35` M2 tests pass on `gcc` & `clang`; `119 KB` freestanding `site/ignite_m2.wasm`; visual 1:1 parity verified on native Vulkan (`1x` & `1.25x` HiDPI, Dark/Light/Secondary/Popup) and headless Chromium (WebGPU WGSL & WebGL2).
4. **M3 — Real Text Engine, Complete Component Library & DevTools *(Done — Independently Verified)*:**
   - Dynamic growable UTF-8 Gap Buffer text/document engine (`iui_doc_t`: >1 MiB tested, incremental line index, UTF-8 word/line/drag/double/triple-click selection, IME preedit, clipboard, coalesced undo/redo, WCAG-themed pure-C11 syntax highlighter, virtualized 10k-line code editor, plus drag-selectable + copyable static/rich-text & code blocks).
   - Complete retained Layers 1–3 components (`iui_components`: buttons, badges, chip flow, spring checkbox/switch, radios, H/V sliders, tabs, segmented, select, progress bar/ring, accordions, breadcrumbs, split panes, sortable table, normalized-viewBox full-width vector sparkline, 100k virtual list, collapsible tree, DnD reorderable list, frosted modal/drawer/popover, compact cascading context menus, tooltips, toasts, Command Palette `Ctrl+K`, Vimium hints `f`/`Ctrl+J`, Element Inspector `Ctrl+Shift+I`).
   - Live-desktop craft upgrades: inverse-scale rotated-quad AA apron + Euclidean derivative AA + physical-pixel snapping across Vulkan/WGSL/WebGL2, ancestor cursor inheritance (`IUI_CURSOR_INHERIT`) + reliable Wayland `wp_cursor_shape_v1`, multi-line multi-span `\n` rendering, and true `0%` idle CPU `poll()` loop.
   - All pure-C11 DevTools migrated (`ignite-ui-lint`, `ignite-ui-verify`, `ignite-ui-schema`, `ignite-ui-workbench`, `ignite-ui-ctl`) + legacy v0.3.0 Clay leftovers removed cleanly.
   - *Verified:* `12,086/12,086` M3 unit assertions (`gcc`, `clang`, `musl-gcc -static`, ASan+UBSan+LSan `0` leaks/UB), `82/82` live interactive journeys (`0.0000%` theme roundtrip drift, `0` flicker), `30/30` WCAG matrices on `ignite-m3-showcase` & `ignite-ui-hello`, `0` lint findings across `35` files, `238 KB` freestanding `site/ignite_m3.wasm`.
5. **M4 — 100% Dogfooded Flagship Website, Manifesto, Docs Wiki & Optical/Scroll Craft Overhaul *(Done — Independently Verified; Resolved `ISS-002`)*:**
   - 100% dogfooded pure-ISO-C11 flagship application (`examples/flagship_site/` → `bin/ignite-ui-site` native Wayland+Vulkan & `320 KB` freestanding `site/ignite_site.wasm` in `site/index.html`) with bidirectional URL hash routing, `document.title` sync, clipboard copy, landing page with live `layout_passes_delta = 0` proof & 5-framework comparison matrix, architectural manifesto with custom 2D vector diagram, searchable 9-page docs wiki with syntax-highlighted copyable C11 snippets & live inline interactive demos, live stress benchmarks, and full multi-pane Studio Mini-IDE (5-file tree, live C11 code editor, 100k virtualized log stream, sparkline, DnD pipeline, cascading menus, `Ctrl+K`/`Ctrl+J`/`Ctrl+Shift+I`).
   - Live-desktop craft overhaul across Vulkan, WebGPU WGSL, and WebGL2 GLSL ES 3.00: inverted linear-light glyph gamma (`pow 1.42` dark / `pow 0.78` light) + crisp `FT_LOAD_TARGET_NORMAL` hinting, **4× hardware MSAA** (`VK_SAMPLE_COUNT_4_BIT` + resolve) + fine `<= 0.12 px` vector tessellation, anti-aliased rounded-rect clipping (`UiQuad.extra0`) + smooth corners/borders, redesigned neutral **Ignite Carbon** / **Studio Indigo** / **Alabaster Light** / **Warm Paper** theme presets, and zero-layout 144Hz smooth scrolling (`~90 px/notch` mouse wheel, 1:1 touchpad, `Shift+Wheel`, draggable pill scrollbars, 220ms anti-hijack nested latching).
   - Hardened `site/ignite_host.js` for Linux Chromium ANGLE/Vulkan & SwiftShader (deferred software-backed `GlyphAtlas` dirty-row `ImageData` upload + throwaway WebGPU presentation readback probe with unconditional WebGL2 fallback).
   - *Verified:* `make check` 100% green (`0` warnings across `gcc`/`clang`/`musl-gcc`/`wasm32`/`ASan+UBSan+LSan`), `62/62` M4 site + scroll + preset journeys (`0.0000%` theme roundtrip drift, `0` flicker), `150/150` WCAG matrix across all 5 routes × 5 viewports × 3 fonts × Dark/Light, `0` lint findings, and live headless Chromium visual verification (`0` console/JS/GLSL/WGSL errors across SwiftShader + ANGLE/Vulkan reload & multi-tab).
6. **M5 — OLED-Ideal Grayscale Typography & Luminance-Calibrated Optical Rendering *(Done — Independently Verified)*:**
   - Universal `FT_LOAD_TARGET_LIGHT` vertical-only auto-hinting + FreeType native stem darkening (`no-stem-darkening = 0` + tuned `darkening-parameters`) + 4-phase fractional horizontal glyph positioning (`0.00, 0.25, 0.50, 0.75 px`, `16384`-slot cache, integer physical pixel placement).
   - Continuous CIE $L^*$ dual-envelope foreground-luminance coverage calibration (`mix(1 - (1 - cov)^1.95, cov^1.48, Y^(1/3))`) across Vulkan GLSL 450, WebGPU WGSL, and WebGL2 GLSL ES 3.00 — uniform perceived stroke weight across white, `#100f0f`, muted gray, and saturated syntax/accent hues with zero QD-OLED/WOLED RGB fringing (`<= 2 LSB`).
   - *Verified:* `80/80` `test_m2_render` assertions (`0.0000%` roundtrip drift), 4× zoomed `1.0×` & `1.25×` pixel crops visually verified crisp in Dark & Light modes, full `make check` green.
7. **M6 — Ruthless Overflow Auditor & Zero-Overflow Layout Pass *(Done — Independently Verified)*:**
   - Upgraded `iui_a11y_audit` with 4 real geometric/text checks (`CHILD_OVERFLOW_X`, `CHILD_OVERFLOW_Y`, `TEXT_OVERFLOW` including wrapped height & sibling-row collision, and `SIBLING_OVERLAP`), exposing `340/468` initial route/viewport failures and fixing every one at root cause in `iui_layout.c` (CSS Flexbox §9.4 cross re-measurement, `min-width: 0` clamping, auto-height `GROW`), `iui_components.c`, `iui_doc.c`, and all 4 apps.
   - Implemented **scope-owned event listeners** (`scopes.first_listener[]` auto-cancelled before `on_cleanup` in `iui_scope_dispose()`), structurally eliminating the live Studio route-switch `SIGSEGV` across all widgets.
   - Unified exact-weight text measurement (`measure_text_w(..., weight)`) and word-wrap parity across Vulkan, Wayland, and WASM.
   - *Verified:* **576/576 PASS** across all 4 apps & all 13 flagship routes (`468/468` site + `36/36` M3 + `36/36` Hello + `36/36` M2), `145/145` M1, `80/80` M2, `12,087/12,087` M3 (`gcc`/`clang`/`musl-gcc -static`/`ASan+UBSan+LSan` `0` leaks/UAF), `66/66` M4, `0` lint findings, Chromium WASM `0` errors.
8. **M7 — Dedicated Component Wiki & Crystal-Clear Agent-Native Manifesto *(Done — Independently Verified)*:**
   - Dedicated top-level **Component Wiki** (`#/components` + 8 interactive pages covering all **35** retained components across 8 categories including Overlays & Universal Nav), live search filtering, interactive playgrounds, copyable syntax-highlighted pure-C11 snippets, structured API options tables, WCAG/keyboard contracts, `Ctrl+K` Command Palette indexing, and bidirectional URL hash routing.
   - Refined **Agent-Native & AI-Safety-by-Default Manifesto** (`#/manifesto`) & Home pitch centering pure `.c` zero-DSL guardrails, generational handles + scope-owned safety, OLED 4-phase typography, and a live interactive **`iui_audit_window()` Self-Auditor** running natively and in browser WASM.
   - *Verified:* **756/756** ruthless overflow + sibling-overlap + text-overflow + WCAG matrix PASS across all 21 flagship routes × 6 viewports × 3 fonts × Dark/Light, `90/90` M4/M7 journeys, `0` lint findings, `0` Chromium WASM console errors (`409 KB` freestanding `site/ignite_site.wasm`).
9. **M8 — Flagship Craft Polish, Theme Preset Switcher & 21-Route Fuzzing *(Done — Independently Verified)*:**
   - Top-bar live 4-Preset Theme Switcher (`Ignite Carbon`, `Studio Indigo`, `Alabaster Light`, `Warm Paper`) with `0` layout passes and `0.0000%` 4-preset roundtrip pixel-diff, zero-layout tactile hover/press micro-states, slider/scrollbar cursor inheritance, click-dismissed tooltips, height-aware Studio compact stacking (`win_h < 42rem`), clean scrollbar gutters, upgraded RFC 8259 `ignite-ui-schema` (35 components, 4 presets, 10 audit rules), 63-cycle `test_site_churn_asan` (`0` leaks/UAF/UB), and `174/174` live `test_m4_site` journeys (`756/756` matrix, `0` Chromium errors).
10. **M9 — Core C11 DX Ergonomics, Scope Allocations, Unified `iui_app_run` & Desktop Polish *(Done — Independently Verified)*:**
    - `iui_scope_alloc(ctx, size)` / `iui_scope_calloc` auto-freed on scope disposal, direct reactive & layout fields on builder specs (`.bg_sig`, `.fg_sig`, `.opacity_sig`, `.visible_sig`, `.disabled_sig`, `.label_sig`, `.tone_sig`, `.scroll_x`, `.scroll_y`, `.clip_overflow`, `.auto_gutter`, `.no_shrink`, `.flex_shrink`, `.cursor`), `IUI_REACTIVE_SLOT`, and optional `_Generic` compile-time typed signals (`iui_sig_bool_t`/`i32`/`f32`/`str`/`rgba` + `iui_get`/`iui_set`).
    - Unified cross-platform `iui_app_run()` (`hello_app` compiles to both native Wayland+Vulkan and `175 KB` freestanding `wasm32` with `0` `#ifdef __wasm__` and `0` backend headers), lazy per-window services (`iui_win_toasts/tooltips/palette/menu/hints/inspector`), complete macros (`IUI_CODE_BLOCK`, `IUI_SPLIT_PANE`, `IUI_VLIST`), built-in `IUI_TEXT_ELLIPSIS` + automatic truncation tooltip, automatic scrollbar gutter reservation, and pluggable `iui_syntax_register_lang()` + built-in JSON highlighter.
    - *Verified:* `180/180` M1 (`gcc`/`clang`/`musl-gcc -static`/`ASan+UBSan+LSan`), `80/80` M2, `12,112/12,112` M3, `82/82` M3 journeys, `5/5` 63-cycle ASan route churn, `174/174` M4/M8 (`756/756` matrix), `0` warnings, `0` leaks/UAF/UB.
11. **M10 — Agent-Native Pure-C11 CLI Toolchain, Self-Learning `ignite-ui-doc` & Refreshed `v0.1.0` Skills *(Done — Independently Verified)*:**
    - Purged all stale Clay docs & published 4 `v0.1.0` skills (`ignite-ui-craft`, `ignite-ui-testing`, `ignite-ui-components`, `ignite-ui-backends`) + rewritten `DESIGN-SYSTEM.md` & `BACKEND-GUIDE.md` under **Stonebreak Labs**.
    - Shipped all **10 pure-C11 CLIs** (`ignite-ui-doc`, `ignite-ui-doctor --check-drift`, `ignite-ui-init`, `ignite-ui-audit`, `ignite-ui-learn`, token-aware `ignite-ui-lint --json`, batched `ignite-ui-ctl`, queryable `ignite-ui-schema` `0.1.0`, `inotify` `ignite-ui-workbench`, `ignite-ui-verify --json`), causal `--trace-json` ring buffer, and `make install` + `igniteui.pc` SDK packaging.
    - *Verified:* `56/56` M10 tests (scaffolding, compiling, linting & auditing `hello`/`dashboard`/`editor` against installed SDK), `0` doc/schema drift, `0` warnings (`gcc`/`clang`/`musl-gcc`/`wasm32`/`ASan+UBSan+LSan`), `0` stray `Ogre Linux Project` or personal paths.
12. **M11 — Honest `v0.1.0` Anti-Vibe-Code De-Clutter, Real Live Studio & Everyday Human Apps *(Active — Proposal #6)*:**
    - Honest `v0.1.0` versioning everywhere, ~70% badge/hype removal, calm Stripe/Zed-grade copy, real live Token/Layout/Audit Studio (zero fake build counters), plus real everyday desktop apps (`examples/sysmon/` Linux `/proc` monitor & `examples/notes/` real file-backed gap-buffer notes editor).

---

## Completed Phases (v0.x History — Tagged at `v0.3.0`)

| Phase | Status | What Was Built |
| :--- | :--- | :--- |
| **Phase 0 — Ogreland Incubation** | Done | Built Layers 0–2 (`rem` scaling, WCAG 2.2 AA+ luminance math, Focus Manager, Vimium hints, Command Palette, Clay safe containers, `--audit-json`/`--dump-tree`, pure-C11 `ignite-ui-lint` & `ignite-ui-verify`), stress-tested across Multicast, Sentry Ward, Swampbox, and `ogre-bar`. |
| **Phase 1 — Standalone `v0.3.0` Split & Tooling** | Done (`v0.3.0`) | Extracted pure ISO C11 repo, Wayland+Vulkan & freestanding `wasm32` backends, Layer 3 widgets, `.so` hot-reload Workbench, `ignite-ui-ctl`, `ignite-ui-schema`, and rewired Ogreland cleanly (`40/40` `ogre-test` suites green). Live review surfaced structural immediate-mode ceilings + `ISS-001`–`ISS-003`, motivating the `v1.0` DOD Retained + Fine-Grained Signals architecture. |

---

## Upcoming Post-`v1.0` Roadmap

- **Ogreland Migration & Steam Island (`v1.1`):** Power **Steam Island** directly on `ignite-ui v1.0` and migrate existing Ogreland apps off `v0.3.0`.
- **Cross-Platform Native Backends (`v1.2`):** Plug native macOS (Metal + Cocoa), Windows (D3D12/Vulkan + Win32), and/or SDL3 into the `v1.0` backend ABI without touching `src/core/`.
- **Public Launch Readiness (`v1.3`):** Versioned C ABI guarantees, benchmark suite vs. GPUI/Qt/Electron/React/Solid, and public GitHub + GitHub Pages publication *(only after explicit user approval)*.

---

## Reference Docs

- [docs/architecture-v1.md](docs/architecture-v1.md) — Locked `v1.0` DOD Retained Scene Graph, SolidJS-inspired signals, Full Post-FX GPU pipeline, pure-C11 API examples, and M0–M4 acceptance gates.
- [ISSUES.md](ISSUES.md) — Live-review backlog (`ISS-001` system fonts, `ISS-002` flagship site/docs, `ISS-003` theme switching) targeted for full resolution in `v1.0`.
- [AGENTS.md](AGENTS.md) — Repository architecture, non-negotiable isolation rules, and verification gates.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG 2.2 AA+ contrast math, and responsive 5-regime contract.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — Backend authoring guide.
- [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Self-contained AI craft & accessibility engineering standard.
- Chronological commit history lives in `git log`.
