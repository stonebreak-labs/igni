# Ignite UI (`libigniteui`) — Standalone Cross-Platform C11 UI Framework

> **Docs Map:** Read [ROADMAP.md](ROADMAP.md) for active phase & priorities, [ISSUES.md](ISSUES.md) for open bugs and UX gaps from live review, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for tokens & responsive specs, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for platform/GPU backends, and [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) before any UI work. Chronological history lives in `git log`.

**Ignite UI** is a lean, hardware-first, **OS- & compositor-agnostic** pure-C11 + Clay + analytical SDF Design System and UI framework under the **Ogre Linux Project** — engineered to compete with GPUI, Qt, and React in ergonomics, visual craft, responsiveness, WCAG 2.2 AA+ accessibility, and agent-native verification while shipping tiny native binaries (`0` external runtime VMs) and freestanding WebAssembly builds.

## Repository Architecture

- **`include/igniteui/` + `src/core/` (`libigniteui_core.a`):** 100% pure ISO C11 (`-std=c11`, zero OS/GPU/font/image/POSIX headers). Contains Clay layout, portable draw lists, WCAG 2.2 AA+ themes & contrast math, animation/spring clock, reactive app shell (`iui_app`), focus/keyboard/Vimium-hints/Command-Palette nav, Layers 1–3 components, drag-and-drop, and the runtime layout/a11y auditor (`--audit-json`, `--dump-tree`). Compiles cleanly under `gcc`, `clang`, `musl-gcc`, and freestanding `clang --target=wasm32`.
- **`include/igniteui/backends/` + `src/backends/`:** Pluggable platform & GPU backends:
  - `wayland/` + `vulkan/`: Native Linux Wayland + Vulkan SDF (`144 Hz`, FreeType/HarfBuzz, SVG/PNG icons, mipmapped 4× RGSS artwork LRU, iGPU-friendly `0 MiB` idle dGPU VRAM).
  - `wasm/`: Freestanding `wasm32` (`clang --target=wasm32 -nostdlib` + `wasm-ld`) driving WebGPU (WGSL) with automatic WebGL2 (GLSL ES 3.00) fallback.
- **`shaders/`:** Embedded SPIR-V Vulkan SDF shaders (`ui_sdf.{vert,frag}`, `topo_flow.{vert,frag}`) plus browser WGSL (`webgpu/`) and GLSL ES 3.00 (`webgl2/`) counterparts.
- **`tools/`:** Zero-Python, pure-C11 developer & agent tooling: `ignite-ui-lint`, `ignite-ui-verify`, `ignite-ui-schema`, `ignite-ui-workbench` (`.so` hot-reload host + interactive `Ctrl+Shift+I` element picker), and `ignite-ui-ctl` (live semantic driver + pixel-diff assertions).
- **`skills/ignite-ui-craft/SKILL.md`:** Self-contained Responsive Design 101, WCAG 2.2 AA+, Clay/Vulkan SDF craft skill.

## Non-Negotiable Rules

1. **Zero Host/Compositor Coupling:** Never import compositor internals, distro/shell paths, or HTTP/networking libraries into `ignite-ui`. Use pluggable callbacks (`iui_theme_load_with()`, `iui_image_cache_set_loader()`).
2. **Pure ISO C11 Core Isolation:** `include/igniteui/core/` and `src/core/` MUST NEVER include OS, Wayland, Vulkan, POSIX, font, or image headers — enforced by `make check` and `musl-gcc` + `wasm32` builds.
3. **Mandatory Craft Gate:** Read and follow [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) before designing, editing, or reviewing any component, example, or showcase UI.
4. **Mechanical Enforcement (Zero Python, Zero Allowlist):** Express layout dimensions/breakpoints in `rem` (`iui_rem()`, `iui_breakpoint()`, `iui_grid_layout()`), wire `iui_cli_parse()` + `iui_audit_frame()`, and pass `ignite-ui-lint`, `ignite-ui-verify`, and live interactive journeys before signing off.
5. **Never `git push` without explicit user approval.**
