# Ignite UI (`libigniteui`) v1.0

> **Pure ISO C11 Data-Oriented Retained UI Framework** — SolidJS-Inspired Fine-Grained Signals, Owned Flexbox & CSS Grid, 4× MSAA Linear-Light Post-FX GPU Engine — Ogre Linux Project

Ignite UI `v1.0` delivers GPUI/Qt/SolidJS-class architecture in a lean, hardware-first **pure ISO C11** library (`-std=c11`, zero runtime VM, zero templating DSL, zero codegen outside the C compiler, zero Python in builds or tests). A single pure-`.c` application compiles unchanged to **native Linux Wayland + Vulkan (`144 Hz`, `0 MiB` idle dGPU VRAM, `0%` idle CPU)** and **freestanding WebAssembly (`clang --target=wasm32 -nostdlib` + `rust-lld`, WebGPU WGSL with automatic WebGL2 GLSL ES 3.00 fallback)**.

## Verified Performance & Footprint

| Metric | Measured Result |
| :--- | :--- |
| **Freestanding Core WASM (`igniteui_core.wasm`)** | `64 KB` (zero Emscripten, zero npm) |
| **100% Dogfooded Flagship Website + Component Wiki + Docs + Studio IDE (`ignite_site.wasm`)** | `409 KB` freestanding WASM |
| **Paint-Only Reactive Signal Update (100,000-node tree)** | `35.5 ns/update` · **`0` layout passes** |
| **Dirty-Subtree Incremental Layout (100,000-node tree)** | `0.08 ms` · `3` nodes visited |
| **100,000-Row Virtualized Scroll** | `2.72 µs/frame` · `O(visible)` slots · **`0` layout passes** |
| **Dark ↔ Light Theme Roundtrip Drift** | **`0.0000%`** (`0` drifted pixels) · `0` layout passes |
| **Ruthless Overflow + WCAG 2.2 AA+ Matrix (`ignite-ui-verify`)** | **`756/756`** across all 21 flagship routes × 6 viewports × 3 fonts × Dark/Light |

## Core Architecture

- **100% Pure ISO C11 Core (`include/igniteui/core/` + `src/core/`):** Zero OS, POSIX, Wayland, Vulkan, font, image, or networking headers. Enforced across `gcc`, `clang`, static `musl-gcc -static` single-TU unity builds, ASan+UBSan+LSan, and freestanding `wasm32`.
- **Growable SoA Retained Scene Graph:** Contiguous Struct-of-Arrays pools indexed by 32-bit generational handles (`20`-bit slot + `12`-bit generation) with deterministic `O(k)` reactive scope teardown (`iui_scope_t` + LIFO `iui_on_cleanup`).
- **SolidJS-Style Fine-Grained Reactivity:** 3-state diamond-glitch-free Signals, Memos, Effects, `IUI_BATCH`, `IUI_UNTRACK`, direct node property bindings (`IUI_TEXT_BIND`, `iui_bind_*`), Scoped Context, `IUI_SHOW`, `IUI_SWITCH`/`IUI_MATCH`, 64-bit keyed `IUI_FOR`, and `O(visible)` `iui_virtual_list`.
- **Owned DOD Layout & Zero-Layout Smooth Scrolling:** Flexbox, Flex-Wrap, W3C iterative `minmax()` CSS Grid, Absolute/Anchored Flip clamping, first-class CSS `rem` scaling (`10–28 px` / `200%`), smooth 144Hz wheel damping with `layout_passes_delta == 0`, interactive pill scrollbars, and 220ms anti-scroll-hijack latching.
- **4× MSAA Linear-Light Optical SDF + Post-FX & 2D Vectors:** Hardware 4× MSAA `RGBA16F` linear compositing with physically calibrated FreeType/HarfBuzz glyph gamma, single-quad analytical `erf` drop shadows, pooled Dual Kawase frosted backdrop blur, anti-aliased rounded clipping, blue-noise dithering, and pure-C11 2D vector paths + 32 built-in icons across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00.
- **Real Text Engine & Layers 1–3 Components:** Growable UTF-8 Gap Buffer (`iui_doc_t`), coalesced undo/redo, WCAG-themed C11 syntax highlighting, virtualized code editor, drag-selectable copyable rich text/code blocks, split panes, virtualized 100k lists & trees, DnD reorderable lists, cascading context menus, frosted modals/drawers/popovers, Command Palette (`Ctrl+K`), Vimium Hints (`Ctrl+J`/`f`), and Element Inspector (`Ctrl+Shift+I`).
- **Flagship Theme Presets:** Neutral Carbon Dark (`Ignite Carbon`), `Studio Indigo`, `Alabaster Light`, and `Warm Paper` — all mechanically verified for WCAG 2.2 AA+ contrast.
- **Zero-Python Pure-C11 DevTools (`tools/`):** `ignite-ui-lint`, `ignite-ui-verify`, `ignite-ui-schema`, `ignite-ui-workbench` (`.so` hot-reload host), and `ignite-ui-ctl` (live semantic socket driver & PNG pixel-diff).

## Quick Start

```bash
# Build core, native Wayland+Vulkan backend, DevTools, examples & freestanding WASM binaries
make -j all examples wasm

# Run the complete verification gate (gcc, clang, musl-gcc, ASan/UBSan/LSan, WASM,
# unit suites, benchmarks, live interactive journeys, 756/756 overflow+WCAG matrices & lint)
make check

# Launch the 100% dogfooded Flagship Website, Manifesto, Docs Wiki & Studio Mini-IDE natively:
./bin/ignite-ui-site

# Launch directly into a specific route or theme:
./bin/ignite-ui-site --route '#/docs/reactivity'
./bin/ignite-ui-site --route '#/studio' --light

# Try the M3 component showcase or live .so hot-reload workbench:
./bin/ignite-m3-showcase
./bin/ignite-ui-workbench --module build/demo_mod.so

# Serve the freestanding WebAssembly flagship site locally (Node, zero Python):
npx --yes http-server site -p 8080 -c-1
```

## Documentation

- [docs/architecture-v1.md](docs/architecture-v1.md) — Locked `v1.0` DOD Retained Scene Graph, Solid-style Signals, Post-FX GPU pipeline, and verification gates.
- [ROADMAP.md](ROADMAP.md) — North star, completed `v1.0` milestones (`M0`–`M4`), and post-`v1.0` roadmap.
- [ISSUES.md](ISSUES.md) — Live-review backlog and verified resolutions (`ISS-001`–`ISS-003`).
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG contrast math, and responsive 5-regime contract.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — Authoring new platform or GPU backends (macOS Metal, Win32/D3D12, SDL3).
- [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Self-contained UI craft & WCAG 2.2 AA+ engineering standard.
- [AGENTS.md](AGENTS.md) — Repository invariants and non-negotiable isolation guardrails.
