# Ignite UI (`libigniteui`) Roadmap

> **North Star:** A lean, hardware-first, pure-ISO-C11 + Clay + analytical SDF UI framework under the **Ogre Linux Project** — engineered to go toe-to-toe with GPUI, Qt, and React in developer ergonomics, 144Hz visual craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while shipping tiny native binaries (`0` external runtime VMs) and freestanding WebAssembly builds.

---

## Current Phase

- **Active Focus:** **Phase 2 — Live Review Polish, Native Font/Theme Reliability & Flagship Docs/Website** *(strictly local on this machine — no GitHub push until ready and approved)*
  - **Phase 1 Foundation (Done Locally):** Standalone repo extraction from `ogreland`, pure ISO C11 core (`gcc`/`clang`/`musl-gcc`/`wasm32`), unified `iui_app` runner, retained hooks + 144Hz springs + Drag-and-Drop, Layer 3 GPUI-parity widgets, `.so` hot-reload Workbench + Playwright-style `ignite-ui-ctl` + `ignite-ui-schema`, freestanding `280 KiB` `wasm32` (WebGPU WGSL + WebGL2 fallback), and full `ogreland` consumer rewire (`40/40` suites green; Multicast & Swampbox live-verified).
  - **Immediate Priorities (Tracked in [ISSUES.md](ISSUES.md) — Do Not Skip):**
    1. **`ISS-001` — Default System Font (Family & Size):** Native apps (`ignite-ui-gallery`, `ignite-ui-workbench`, `ignite-ui-hello`) must automatically honor the user's configured system font family and size out of the box (crisp across `1x` and fractional HiDPI monitors, plus runtime zoom controls) instead of starting tiny in hardcoded monospace.
    2. **`ISS-003` — Live Theme Switching Reliability:** Root-cause and fix runtime lag/hitching, non-idempotent color drift when toggling Dark ↔ Light back and forth, and visual transition glitches across `iui_app` / `iui_theme` / `iui_tokens` — locked down with an automated roundtrip pixel-diff regression test.
    3. **`ISS-002` — Flagship Website, Manifesto & Documentation Wiki:** Rebuild `site/` from disconnected toy demos into a real framework home capable of standing beside GPUI, Qt, and React:
       - Compelling **landing page & architectural manifesto** (why C11 + Clay + analytical SDFs, concrete footprint/performance/accessibility comparisons, zero-VM portability, agent-native testing).
       - **Structured documentation wiki** (Quick Start, Manifesto, Core Architecture, `rem` Responsive Layout, State/Hooks & 144Hz Springs, Optical SDF Styling, Accessibility & Keyboard Nav, Backends & Porting, Workbench & Agent DevTools, and per-widget API reference).
       - **Contextual live interactive examples** embedded directly inside docs alongside explanations and readable C11 snippets.

---

## Completed Phases (High-Level Delta)

| Phase | Status | What Was Built |
| :--- | :--- | :--- |
| **Phase 0 — Ogreland Incubation** | Done | Built Layers 0–2 (`rem` scaling, WCAG 2.2 AA+ luminance math, Focus Manager, Vimium hints, Command Palette, Clay safe containers, `--audit-json`/`--dump-tree`, pure-C11 `ignite-ui-lint` & `ignite-ui-verify`), stress-tested in production across Multicast, Sentry Ward, Swampbox, and `ogre-bar`. |
| **Phase 1A — Standalone Repo Split** | Done | Extracted pure ISO C11 core (`include/igniteui/`, `src/core/`), Wayland+Vulkan backends, embedded SDF shaders, pure-C11 tools, `DESIGN-SYSTEM.md`, and `skills/ignite-ui-craft/SKILL.md` into `/home/ogremagi/Work/ignite-ui` with zero host/compositor coupling. |
| **Phase 1B — Unified `iui_app` & Layer 3 GPUI Parity** | Done | Shipped cross-platform `iui_app_run()`, retained hooks + 144Hz spring physics + drag-and-drop (`iui_state`), and Layer 3 widgets (spring checkboxes/switches, radio groups, H/V split panes, O(visible) 10k virtualized list, collapsible tree, cascading context menus, multiline `iui_textarea` with undo/redo & line numbers, breadcrumbs, popovers). |
| **Phase 1C — Live Agent Workbench & DevTools** | Done | Shipped sub-second `.so` hot-reload host (`bin/ignite-ui-workbench` + `Ctrl+Shift+I` Element Inspector), Playwright-style live driver + PNG pixel-diff + filmstrip (`bin/ignite-ui-ctl`), and machine-readable JSON catalog (`bin/ignite-ui-schema`). |
| **Phase 1D — Freestanding `wasm32` Backend** | Done | Zero-Emscripten `clang --target=wasm32 -nostdlib` backend (`~280 KiB` `.wasm`) with WebGPU (WGSL) primary and automatic WebGL2 (GLSL ES 3.00) fallback, verified in Chromium with live WCAG audit. |
| **Phase 1E — Ogreland Rewire** | Done | Deleted duplicated `ogreland/src/ui/` and rewired Ogreland (`Multicast`, `Sentry Ward`, `Swampbox`, `ogre-bar`) to consume standalone `ignite-ui` cleanly (`40/40` `ogre-test` suites passing). |

---

## Upcoming Roadmap

- **Phase 2 — Live Polish & Flagship Experience *(Active)*:** Resolve `ISS-001` (system font family/size), `ISS-003` (zero-lag idempotent theme switching), and `ISS-002` (flagship landing page, manifesto, organized docs wiki, and contextual interactive WASM demos).
- **Phase 3 — Ecosystem Validation & Packaging:** Power **Steam Island** (first brand-new Ogreland app built directly on standalone `ignite-ui`), extract `swampbox-ui`, and polish `pkg-config` / static & shared install targets.
- **Phase 4 — Cross-Platform Native Backends:** Add native macOS (Metal + Cocoa), Windows (Vulkan/D3D12 + Win32), and/or portable SDL3 backends following [BACKEND-GUIDE.md](BACKEND-GUIDE.md) without touching `src/core/`.
- **Phase 5 — Public Launch Readiness:** Versioned C ABI stability guarantees, benchmark suite vs. GPUI/Qt/Electron/React, and public GitHub + GitHub Pages publication *(only after explicit user approval)*.

---

## Reference Docs

- [ISSUES.md](ISSUES.md) — Active open issues, user-reported bugs, and polish backlog from live review.
- [AGENTS.md](AGENTS.md) — Repository architecture, non-negotiable isolation rules, and verification gates.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG 2.2 AA+ contrast math, and responsive 5-regime contract.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — Porting guide for new OS/GPU backends.
- [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Self-contained AI craft & accessibility engineering standard.
- [README.md](README.md) — Quick start and overview.
- Chronological commit history lives in `git log`.
