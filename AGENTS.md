# Ignite UI (`libigniteui`) — Standalone Cross-Platform C11 UI Framework

> **Docs Map:** Read [docs/architecture-v1.md](docs/architecture-v1.md) for the DOD Retained + Solid-style Signals architecture, [ROADMAP.md](ROADMAP.md) for active milestones, [ISSUES.md](ISSUES.md) for tracked issues, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for semantic tokens & responsive specs, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for platform/GPU backends, and [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) before any UI work. Chronological history lives in `git log`.

**Ignite UI (`v0.1.0`)** is a lean, hardware-first, **OS- & compositor-agnostic** pure ISO C11 Data-Oriented Retained UI Framework with SolidJS-inspired fine-grained reactivity and 4× MSAA linear-light SDF + Post-FX & 2D Vector GPU rendering under **Stonebreak Labs** — shipping static `musl` unity builds (`0` external runtime VMs) and freestanding WebAssembly builds. (`legacy-clay-v0.3.0` git tag preserves the archived pre-rewrite Clay snapshot for legacy Ogreland consumers.)

## Repository Architecture

- **`include/igniteui/` + `src/core/` (`libigniteui_core.a`):** 100% pure ISO C11 (`-std=c11`, zero OS/GPU/font/image/POSIX headers). Contains the growable SoA retained scene graph with 32-bit generational handles, SolidJS-inspired fine-grained signals/memos/effects/scopes (`iui_scope_alloc`, `_Generic` `iui_get`/`iui_set`, `IUI_SHOW`, `IUI_SWITCH`, `IUI_REACTIVE_SLOT`, keyed `IUI_FOR`, `O(visible)` `IUI_VLIST`), owned Flexbox/Flex-Wrap/CSS Grid layout solver, Capture→Target→Bubble event router, UTF-8 gap-buffer text engine (`iui_doc_t`), WCAG 2.2 AA+ theme engine, 35 retained components, causal trace ring buffer (`--trace-json`), and runtime geometric/WCAG auditor (`--audit-json`, `--dump-tree`). Compiles cleanly under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `clang --target=wasm32 -nostdlib`.
- **`include/igniteui/backends/` + `src/backends/`:** Pluggable platform & GPU backends behind `iui_backend_vtable_t`:
  - `wayland/` + `vulkan/`: Native Linux Wayland + Vulkan (`144 Hz`, 4× MSAA `RGBA16F`, OLED 4-phase CIE $L^*$ FreeType/HarfBuzz typography, multi-window `xdg_toplevel` + `xdg_popup`, `0 MiB` idle dGPU VRAM, `0%` idle CPU).
  - `wasm/`: Freestanding `wasm32` (`clang --target=wasm32 -nostdlib` + `wasm-ld`/`rust-lld`) driving WebGPU (WGSL) with automatic WebGL2 (GLSL ES 3.00) fallback.
- **`shaders/`:** Embedded SPIR-V Vulkan shaders plus browser WGSL (`shaders/webgpu/`) and GLSL ES 3.00 (`shaders/webgl2/`) counterparts.
- **`tools/`:** One unified zero-Python, pure-C11 developer & agent CLI **`bin/igni`** (plus static zero-dependency **`bin/musl/igni`** for CI) consolidating all 10 commands: `igni init`, `igni lint`, `igni verify`, `igni audit`, `igni ctl`, `igni workbench` (`inotify` `.so` hot-reload host), `igni doc`, `igni schema`, `igni doctor`, and `igni learn`.
- **`skills/`:** 4 self-contained `v0.1.0` engineering skills (`ignite-ui-craft`, `ignite-ui-testing`, `ignite-ui-components`, `ignite-ui-backends`).

## Non-Negotiable Rules

1. **Zero Host/Compositor Coupling:** Never import compositor internals, distro/shell paths, or HTTP/networking libraries into `ignite-ui`. Use pluggable callbacks (`iui_theme_load_with()`, `iui_backend_vtable_t`).
2. **Pure ISO C11 Core Isolation & Static `musl` Unity Build:** `include/igniteui/core/` and `src/core/` MUST NEVER include OS, Wayland, Vulkan, POSIX, font, or image headers — enforced by `make check`, static `musl-gcc` single-TU unity builds, `igni doctor --check-drift`, and freestanding `clang --target=wasm32 -nostdlib`.
3. **100% Pure `.c` Authoring (Zero Templating / DSL / Codegen):** Never introduce a custom templating syntax, UI DSL, or external code generator outside the C compiler. Restrained ISO C11 macros and designated initializers only.
4. **Mandatory Craft Gate:** Read and follow [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) before designing, editing, or reviewing any component, example, or showcase UI.
5. **Mechanical Enforcement (Zero Python, Zero Allowlist):** Express layout dimensions/breakpoints in `rem`, wire runtime WCAG/layout auditing, and pass `igni lint`, `igni verify`, `igni audit`, `igni doctor --check-drift`, benchmarks, roundtrip pixel-diffs, and live interactive journeys before signing off.
6. **Never `git push` without explicit user approval.**
