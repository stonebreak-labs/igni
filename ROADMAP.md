# Ignite UI (`libigniteui`) Roadmap

> **North Star:** A lean, hardware-first, **pure ISO C11** SolidJS-inspired Data-Oriented Retained UI Framework under the **Ogre Linux Project** — engineered to go toe-to-toe with **GPUI, Qt, React, and SolidJS** in fine-grained reactivity, 144Hz Full Post-FX & Vector GPU craft, responsive design, WCAG 2.2 AA+ accessibility, and agent-native verification while compiling cleanly as a static `musl` unity build and freestanding `wasm32` binary with **zero templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## Active Phase: `v1.0` — DOD Retained Scene Graph, Fine-Grained Signals, Full Post-FX & Dogfooded Flagship Experience

> **Architecture Specification:** See [docs/architecture-v1.md](docs/architecture-v1.md) for the complete locked blueprint, SoA memory/handle model, Solid-style signal/scope/control-flow design, Post-FX & Vector GPU pipeline, pure-C11 examples, and hard verification gates.
> **Ogreland Stability Snapshot:** Pre-rewrite `v0.3.0` (Clay-based) is permanently tagged at **`v0.3.0`** for existing Ogreland consumers (`Multicast`, `Sentry Ward`, `Swampbox`, `ogre-bar`). `v1.0` builds cleanly on `main` with zero legacy Clay bloat. *(Strictly local — never `git push` without explicit user approval.)*

### `v1.0` Milestones
1. **M0 — Snapshot & Spec *(Done)*:** Tagged `v0.3.0`; committed [docs/architecture-v1.md](docs/architecture-v1.md).
2. **M1 — DOD Retained Core Engine *(Done — Independently Verified)*:**
   - Growable contiguous SoA scene graph + 32-bit generational handles (`iui_node_t`, `iui_scope_t`, `iui_sig_t`, `iui_effect_t`, `iui_win_t`, `iui_doc_t`), zero legacy Clay dependency, zero OS/POSIX headers.
   - SolidJS-inspired fine-grained reactivity (`iui_scope_t` + LIFO `on_cleanup`, 3-state diamond-glitch-free Signals/Memos/Effects/`IUI_BATCH`/`IUI_UNTRACK`, direct node property bindings, Scoped Context, `IUI_SHOW`, `IUI_SWITCH`/`IUI_MATCH`, 64-bit keyed `IUI_FOR`, O(visible) `iui_virtual_list`).
   - Owned DOD layout engine (**Flexbox + Flex-Wrap + CSS Grid with W3C iterative `minmax` freezing + Absolute/Anchored Flip + Scroll**, dirty-subtree incremental cache, first-class `rem`).
   - Live-geometry **Capture → Target → Bubble** event router (inverse affine transforms, focus traps, DnD), reactive async/timer runtime, persistent OS accessibility tree + WCAG auditor, atomic idempotent theme engine, pure-C11 declarative builder API, and `v1.0` backend ABI + render plan compiler.
   - *Verified:* `134/134` tests pass on `gcc`, `clang`, static `musl-gcc -static`, freestanding `wasm32` (`56 KB`), and ASan+UBSan+LSan (`0` leaks/UB); 100k-node benchmark proves `0` layout passes (`35.5 ns/update`) on paint-only signal updates, `0.08 ms` (`3` visits) dirty-subtree solve, and `2.72 µs/frame` 100k-row virtual scroll.
3. **M2 — Full Post-FX & Vector GPU Engine + Native Systems *(Active — Resolves `ISS-001` & `ISS-003`)*:**
   - Desktop system font discovery (proportional UI sans + monospace code font + 7-step type scale + gamma-correct HiDPI text + runtime zoom).
   - Atomic, instant, 100% idempotent Dark/Light theme signal engine (zero hitch, `0.00%` roundtrip pixel-diff).
   - Analytical SDF drop shadows, linear/radial gradients with blue-noise dither, pure-C11 2D vector path + SVG icon engine, multi-pass Kawase backdrop blur, subtree affine transform layers, and multi-window + compositor-aware `xdg_popup` on Wayland — with 100% parity on freestanding WASM (WebGPU WGSL + WebGL2 fallback).
4. **M3 — Real Text Engine, Complete Component Library & DevTools:**
   - Unlimited dynamic gap/piece-table text engine (`iui_doc_t`: mouse drag/word/line selection, IME preedit, rich multi-span styling, pure-C11 syntax highlighter, undo/redo, clipboard).
   - Full retained Layers 1–3 components (controls, split panes, 100k-row virtualized list & tree, cascading context menus, modals, drawers, popovers, data tables, live charts, Command Palette, Vimium hints, Element Inspector) + upgraded pure-C11 DevTools.
5. **M4 — 100% Dogfooded Flagship Website, Manifesto & Docs Wiki *(Resolves `ISS-002`)*:**
   - Full landing page, architectural manifesto, searchable multi-page docs wiki (URL hash routing, copyable syntax-highlighted C11 snippets, live inline interactive demos), and a real flagship mini-IDE / telemetry workbench — rendered 100% inside Ignite UI itself across both freestanding WASM (WebGPU/WebGL2) and native Wayland+Vulkan.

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
