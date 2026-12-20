# Ignite UI (`libigniteui`)

> **Pure ISO C11 + Clay + Analytical SDF Cross-Platform UI Framework** — Ogre Linux Project

Ignite UI combines immediate-mode simplicity with retained ergonomics (hooks, 144Hz spring physics, drag-and-drop, focus rings, Vimium hints, fuzzy Command Palette, and an in-app Element Inspector) in a tiny, zero-heap-churn C11 framework that runs identically on **native Linux Wayland + Vulkan SDF** (`~290 KiB`, `0 MiB` idle dGPU VRAM) and **freestanding WebAssembly** (`~280 KiB` `.wasm`, WebGPU WGSL primary with automatic WebGL2 GLSL ES 3.00 fallback).

## Key Highlights

- **Write Once, Run Native & Browser (`iui_app_run`):** One 30-line C11 app (`examples/hello_app/main.c`) compiles unchanged to 144Hz Wayland+Vulkan and freestanding `wasm32` (zero Emscripten, zero npm).
- **Pure ISO C11 Core (`libigniteui_core.a`):** Zero OS, POSIX, GPU, font, image, or HTTP headers. Verified under `gcc`, `clang`, `musl-gcc` single-TU unity build, and freestanding `clang --target=wasm32`.
- **Layers 0–3 GPUI-Parity Components:**
  - **Leaf & Containers:** Buttons, Icon Buttons, Wrapping Chip Flow, Artwork, Badges, List Rows, TextField (UTF-8/IME/clipboard), Cards, Safe Scroll Areas, Accordions, Focus-Trapped Modals & Drawers, Progress, Empty States.
  - **Controls & Data:** Sliders (H/V), Tabs, Segmented Controls, Accessible Select Dropdowns, Key-Value Rows, Responsive Tables, Live Telemetry Sparklines.
  - **Layer 3 GPUI-Parity:** Spring Checkboxes & Switches, Radio Groups, Resizable Split Panes (H/V, drag + double-click + keyboard), O(visible) Virtualized Lists (10,000+ rows at 144Hz), Collapsible Virtualized Tree Views, Context Menus & Cascading Submenus, Multiline TextArea (16-deep Undo/Redo + line numbers), Drag-and-Drop with floating ghosts, Breadcrumbs, and Popovers.
- **WCAG 2.2 AA+ Mechanically Enforced:** True CSS `rem` scaling (`10–28 px` / `200%`), linearized IEC luminance contrast (`>= 4.5:1`), logical `Tab` order, double-ring focus indicators, Command Palette (`Ctrl+K`/`:`), Vimium Hints (`f`/`Ctrl+J`), and Built-in Element Inspector (`Ctrl+Shift+I`).
- **Zero-Python Agent-Native DevTools:**
  - `bin/ignite-ui-lint` — `<5 ms` static Design System & Clay invariant linter (`0` allowlist).
  - `bin/ignite-ui-verify` — parallel multi-viewport × font × dark/light runtime WCAG/layout matrix.
  - `bin/ignite-ui-workbench` — `<1 ms` `.so` hot-reload prototype host preserving live app state.
  - `bin/ignite-ui-ctl` — Playwright-style live socket driver (`click-label`, `drag`, `key`, `type`, `inspect`, `audit`, `tree`, `screenshot`), PNG pixel-diff, and filmstrip generator.
  - `bin/ignite-ui-schema` — machine-readable JSON catalog for agents & IDE tooling.

## Quick Start

```bash
make -j all examples wasm   # Build libigniteui, CLI tools, examples & 280 KiB WASM site
make check                  # Run full pure-C11 unit, lint, musl, matrix & interactive suite

# Try the native component gallery or hot-reload workbench:
./bin/ignite-ui-gallery
./bin/ignite-ui-workbench --module build/demo_mod.so

# Serve the static interactive WebAssembly docs & gallery site locally:
python3 -m http.server -d site 8080
```

## Documentation

- [ROADMAP.md](ROADMAP.md) — North star, active phase, completed milestones, and upcoming priorities.
- [ISSUES.md](ISSUES.md) — Active known issues, UX gaps, and polish backlog from live review.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, `rem` scale, WCAG contrast math, and responsive 5-regime contract.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — How to write a new platform or GPU backend (Windows/macOS/SDL/Metal/D3D12/WebGPU).
- [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Self-contained AI craft & accessibility engineering gate.
- [AGENTS.md](AGENTS.md) — Repository invariants and non-negotiable guardrails.
