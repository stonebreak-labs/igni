# Igni (`libigni`) — Standalone Cross-Platform C11 UI Framework

> **Docs Map:** Read [docs/architecture-v1.md](docs/architecture-v1.md) for the DOD Retained + Solid-style Signals architecture, [ROADMAP.md](ROADMAP.md) for active milestones, [ISSUES.md](ISSUES.md) for tracked issues, [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) for semantic tokens & responsive specs, [BACKEND-GUIDE.md](BACKEND-GUIDE.md) for platform/GPU backends, and [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) before any UI work. Chronological history lives in `git log`.

**Igni** is a lean, hardware-first, **OS- & compositor-agnostic** pure ISO C11 Data-Oriented Retained UI Framework with SolidJS-inspired fine-grained reactivity and 4× MSAA linear-light SDF + Post-FX & 2D Vector GPU rendering under **Stonebreak Labs** — shipping static `musl` unity builds (`0` external runtime VMs) and freestanding WebAssembly builds. (`legacy-clay-v0.3.0` git tag preserves the archived pre-rewrite Clay snapshot for legacy Ogreland consumers.)

## Primary Co-Development Workflow (`igni workbench`-First)

Start all UI design, layout, component, and visual polish work inside the live hot-reloading Workbench studio rather than editing blind:

```bash
./bin/igni workbench --module build/flagship_site_mod.so --live
```

Iterate live with `< 2 ms` route-preserving `.so` hot-reloads, live Breakpoint (`Full`/`XS`/`SM`/`MD`/`LG`), Zoom (`100%`/`125%`/`150%`), and Dark/Light switches, the Element Inspector (`Ctrl+Shift+I`), Figma-style Inline Review Comments (`Ctrl+Shift+C`, `igni ctl comments --open`, `comment-resolve`), and the built-in A/B Review tab (`Ctrl+Shift+A`, `igni ctl ab`, `ab-select`, `ab-pick`). Run `igni lint`, `igni verify` (including `--dpi 1.0,1.25,1.5`), `igni audit`, and `igni doctor --check-drift` as the automated mechanical safety net around the live studio.

## Repository Architecture

- **`include/igni/` + `src/core/` (`libigni_core.a`):** 100% pure ISO C11 (`-std=c11`, zero OS/GPU/font/image/POSIX headers). Contains the growable SoA retained scene graph with 32-bit generational handles, SolidJS-inspired fine-grained signals/memos/effects/scopes (`ig_scope_alloc`, `_Generic` `ig_get`/`ig_set`, `IG_SHOW`, `IG_SWITCH`, `IG_REACTIVE_SLOT`, keyed `IG_FOR`, `O(visible)` `IG_VLIST`), owned Flexbox/Flex-Wrap/CSS Grid layout solver, Capture→Target→Bubble event router with native touch/fling scroll physics, UTF-8 gap-buffer text engine (`ig_doc_t`), WCAG 2.2 AA+ theme engine, 56 retained components (including `IG_DATA_GRID`, `IG_FORM_FIELD`, `IG_COMBOBOX`, `IG_NUMBER_INPUT`, `IG_DATE_PICKER`, `IG_MENU_BAR`, `IG_COLOR_PICKER`, `IG_IMAGE`, `IG_AVATAR`, `IG_CHART`, `IG_SKELETON`, `IG_SPINNER`, `IG_ALERT`, `IG_EMPTY_STATE`, `IG_PROSE`, `IG_TEXTAREA`, `IG_ROUTER`, and `IG_SHADER_PLAYGROUND`), universal portal-root containment (`ig_node_is_portal_root()`), causal trace ring buffer (`--trace-json`), and runtime geometric/WCAG auditor (`--audit-json`, `--dump-tree`). Compiles cleanly under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `clang --target=wasm32 -nostdlib`.
- **`include/igni/backends/` + `src/backends/`:** Thin, pluggable platform & GPU backends behind `ig_backend_vtable_t`:
  - `wayland/` + `vulkan/`: Native Linux Wayland + Vulkan (`144 Hz`, 4× MSAA `RGBA16F`, OLED 4-phase CIE $L^*$ FreeType/HarfBuzz typography, multi-window `xdg_toplevel` + `xdg_popup`, `0 MiB` idle dGPU VRAM, `0%` idle CPU).
  - `wasm/`: Freestanding `wasm32` (`clang --target=wasm32 -nostdlib` + `wasm-ld`/`rust-lld`) driving WebGPU (WGSL) with automatic WebGL2 (GLSL ES 3.00) fallback via a thin `site/igni_host.js` shell (`100dvh`, `visualViewport`, `overscroll-behavior: none`).
- **`shaders/`:** Embedded SPIR-V Vulkan shaders plus browser WGSL (`shaders/webgpu/`) and GLSL ES 3.00 (`shaders/webgl2/`) counterparts.
- **`tools/`:** One unified zero-Python, pure-C11 developer & agent CLI **`bin/igni`** (plus static zero-dependency **`bin/musl/igni`** for CI) consolidating all 13 commands: `igni workbench` (`inotify` `.so` hot-reload host + Shaders Studio), `igni init`, `igni build`, `igni run`, `igni lint`, `igni shader` (single-source GLSL 450 linter, WGSL/WebGL2/SPIR-V transpiler, minifier & DEFLATE header packer), `igni verify`, `igni audit`, `igni ctl`, `igni doc`, `igni schema`, `igni doctor`, and `igni learn`.
- **`skills/`:** 5 self-contained engineering skills (`igni-craft`, `igni-components`, `igni-shaders`, `igni-testing`, `igni-backends`).

## Non-Negotiable Rules

1. **Zero Host/Compositor Coupling:** Never import compositor internals, distro/shell paths, or HTTP/networking libraries into `igni`. Use pluggable callbacks (`ig_theme_load_with()`, `ig_backend_vtable_t`).
2. **Thin-Host / Core-First Law:** Platform hosts (`wayland`, `wasm`, `site/igni_host.js`) ONLY forward raw OS events (`ig_input_pointer_*`, `ig_input_touch_down/move/up/cancel`, `ig_input_wheel`, `ig_input_key`, `ig_input_text`) and execute pre-computed draw commands. Never duplicate interaction physics (touch drag slop, rolling-window fling velocity, inertial momentum, axis locking) or font-size rounding in JavaScript or platform glue — keep it once in pure C11 core and verify natively with `igni` (zero browser, zero Node, zero Python).
3. **Pure ISO C11 Core Isolation & Static `musl` Unity Build:** `include/igni/core/` and `src/core/` MUST NEVER include OS, Wayland, Vulkan, POSIX, font, or image headers — enforced by `make check`, static `musl-gcc` single-TU unity builds, `igni doctor --check-drift`, and freestanding `clang --target=wasm32 -nostdlib`.
4. **100% Pure `.c` Authoring (Zero Templating / DSL / Codegen):** Never introduce a custom templating syntax, UI DSL, or external code generator outside the C compiler. Restrained ISO C11 macros and designated initializers only.
5. **Mandatory Craft Gate:** Read and follow [skills/igni-craft/SKILL.md](skills/igni-craft/SKILL.md) before designing, editing, or reviewing any component, example, or showcase UI.
6. **Mechanical Enforcement (Zero Browser, Zero Python, Zero Allowlist):** Express layout dimensions/breakpoints in `rem`, wire runtime WCAG/layout/portal-containment auditing, and pass `igni lint`, `igni verify --dpi 1.0,1.25,1.5`, `igni audit`, `igni doctor --check-drift`, benchmarks, roundtrip pixel-diffs, and live interactive journeys before signing off.
7. **Never `git push` without explicit user approval.**
