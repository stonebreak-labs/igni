<div align="center">

# Ignite UI (`libigniteui`) `v0.1.0`

**Native & web UI that compiles in milliseconds and ships in kilobytes — one pure ISO C11 library replacing your UI framework, bundler, Electron, Storybook, and Playwright.**

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![Standard](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture--repository-map)
[![Version](https://img.shields.io/badge/version-v0.1.0-191c21?style=flat-square)](ROADMAP.md)
[![Platforms](https://img.shields.io/badge/platforms-Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Core WASM](https://img.shields.io/badge/core_WASM-72_KB_(28_KB_Brotli)-00a3d9?style=flat-square)](#measured-performance--footprint)
[![igni CLI](https://img.shields.io/badge/static_igni_CLI-278_KB_(0_deps)-e88c30?style=flat-square)](#built-for-ai-coding-agents)
[![License](https://img.shields.io/badge/license-MIT-2ea043?style=flat-square)](LICENSE)
[![Live Demo](https://img.shields.io/badge/live_demo-GitHub_Pages-00a3d9?style=flat-square)](https://stonebreak-labs.github.io/ignite-ui/)

<br />

<picture>
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/hero-light.png" />
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/hero-dark.png" />
  <img src="docs/assets/hero-dark.png" alt="Ignite UI v0.1.0 Flagship Site running natively in Stonebreak Core" width="100%" />
</picture>

</div>

| Live C11 Studio (`#/studio`, Dark) | Hot-Reload Workbench & Inline Review Comments | Stonebreak Core Light Theme |
| :---: | :---: | :---: |
| ![Ignite Studio Mini-IDE](docs/assets/studio-dark.png) | ![Ignite Workbench with Figma-style inline review comments](docs/assets/workbench-comments.png) | ![Ignite UI Flagship Site in Stonebreak Core Light](docs/assets/hero-light.png) |

---

## Why Ignite UI Exists

Modern UI stacks force a false choice: ship a 150 MB browser runtime for Flexbox and fine-grained reactivity, or wrestle with heavy C++ widget trees, custom preprocessors, and fragile test harnesses. Ignite UI delivers the full workflow in **plain `.c` files** with zero custom DSLs, zero bundlers, and zero Python:

- **Mount once, update leaves:** Every component mounts once into flat Struct-of-Arrays (SoA) memory addressed by 32-bit generational handles (`268.5 B/node`, `16.7 ms` for 100,000 nodes). Updating a color, progress bar, slider, or theme touches only the affected leaf (`64 ns/update`, **`0` layout passes**).
- **One `.c` file → native desktop & WebAssembly:** The exact same application code compiles with zero `#ifdef __wasm__` guards to a **`328 KB`** native Linux Wayland + Vulkan binary and a **`192 KB` raw (`76 KB` Brotli)** freestanding WebAssembly module (`WebGPU` with automatic `WebGL2` fallback).
- **OLED-safe typography & hardware GPU craft:** 4-phase grayscale glyphs tuned with a continuous CIE $L^*$ luminance curve eliminate subpixel color fringing on OLED panels, paired with 4× MSAA linear-light `RGBA16F` rendering, curved top specular rims, frosted Dual Kawase crystal glass, analytical drop shadows, and custom GPU fragment shaders (`IUI_SHADER_CANVAS`).
- **Automatic layout & accessibility verification built in:** The runtime itself audits all **15** geometric and WCAG 2.2 AA rules (overflow, clipped text, overlapping siblings, contrast, focus rings, hit targets) in milliseconds — verified at **`0` real `axe-core` violations** across all 21 browser routes.
- **Complete tooling in one `278 KB` static binary:** Project scaffolding, static linting, parallel viewport/font/theme verification, stateful exploration, Playwright-grade live driving, sub-millisecond `.so` hot-reload, DevTools inspection, and Figma-style visual review comments all ship inside `igni`.

---

## Quick Start (30 Seconds to a Running App)

```bash
git clone https://github.com/stonebreak-labs/ignite-ui.git && cd ignite-ui

# Build the library, unified `igni` CLI, flagship site, and examples
make -j all examples

# Launch the interactive Flagship Site (Home, 13-Chapter Docs Handbook, 38 Components, Live C11 Studio)
./bin/ignite-ui-site

# Or scaffold and run a standalone C11 app
./bin/igni init hello my_app && make -C my_app && ./my_app/my_app
```

### Minimal Pure-C11 App (Identical on Native Linux & WebAssembly)

```c
#include <igniteui/igniteui.h>

typedef struct { iui_sig_i32_t clicks; iui_sig_str_t label; } app_t;

static void fmt_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    iui_str_fmt(out, "Clicked %d times", (int)iui_get(ctx, ((app_t *)ud)->clicks));
}

static void on_click(iui_ev_t *ev, void *ud) {
    app_t *a = (app_t *)ud;
    iui_set(ev->ctx, a->clicks, iui_get(ev->ctx, a->clicks) + 1);
}

static void on_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    app_t *a  = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));
    a->clicks = iui_tsig_i32(ctx, 0);
    a->label  = iui_tmemo_str(ctx, fmt_label, a);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.5f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_BUTTON(&(iui_btn_t){
                .label_sig = a->label.sig, .a11y_label = "Increment counter",
                .variant = IUI_BTN_SOLID, .on_click = on_click, .ud = a,
            });
        }
    }
}

int main(int argc, char **argv) {
    iui_app_desc_t d = { .title = "Ignite UI", .default_w = 480.0f, .default_h = 320.0f, .on_mount = on_mount };
    return iui_app_run(&d, argc, argv);
}
```

### Build Both Native Linux & Browser WebAssembly from the Same Source

```bash
make -j release       # Stripped native Wayland + Vulkan binaries (328 KB Hello, 932 KB Full Site)
make -j wasm          # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm, no glslc)
make -j musl-tools    # Static 278 KB zero-dependency CI binary -> bin/musl/igni
make install PREFIX="$HOME/.local"   # Installs libigniteui.a, headers, igniteui.pc, `igni`, and skills
```

---

## Built for AI Coding Agents

Ignite UI treats AI coding agents as first-class engineers. Instead of parsing flaky DOM trees or installing 400 MB of Node and Playwright packages, an agent gets **one `278 KB` static C11 binary (`igni`)** with structured `--json` output, sub-3 ms offline API lookups, deterministic visual verification, and live human-agent collaboration.

### Unified `igni` CLI — 10 Subcommands, 1 Static Binary (`278 KB`)

| Command | Role | Live Speed |
| :--- | :--- | :--- |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone pure-C11 app with `Makefile` & checks | Instant |
| `igni doc [list\|show\|search\|skills]` | Offline terminal docs for all 38 components, guides, and skills | `2.4 ms` |
| `igni schema [--component\|--tokens\|--compact]` | Machine-readable RFC 8259 JSON catalog (38 widgets, 4 themes, 15 rules) | `2.4 ms` |
| `igni lint [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, core isolation) | `14 ms` (`59` files) |
| `igni verify [--json] --bin <app> ...` | Parallel viewport × font × theme overflow & WCAG matrix runner | `0.33 s` (`20`) / `~1.1 s` (`864`) |
| `igni audit --bin <app> [--explore] [--json]` | Headless audit + `0.0000%` Dark↔Light roundtrip + anti-flicker + stateful crawl | `7.3 s` (`17` routes) |
| `igni ctl run --bin <app> --cmd '...'` | Playwright-grade driver (`locators`, `drag-label`, `wait`, `screenshot-full`, `comments`) | Sub-second |
| `igni workbench --module <mod.so> --live` | Sub-millisecond `.so` hot-reload host with DevTools Inspector & Figma-style review pins | `~1 ms` reload |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header/doc/skill/schema drift enforcement | `42 ms` |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating `SKILL.md` and test proposals | Instant |

### 4-Command Agent Verification Loop

```bash
./bin/igni lint --json src/core/*.c my_app/main.c
./bin/igni verify --json --bin ./my_app/my_app --view "default:" \
  --viewports 310x620,450x540,760x620,1040x700,1280x760 --fonts 12,16,20 --themes dark,light
./bin/igni audit --bin ./my_app/my_app --size 1280x760 --explore --json --screenshots-dir /tmp/audit_pngs
./bin/igni doctor --check-drift --json
```

### Live Human + Agent Review Loop (`igni workbench` + Inline Comments)

A human opens one live hot-reloading window (`./bin/igni workbench --module build/flagship_site_mod.so --watch examples/flagship_site --build-cmd "make flagship-mod" --live`), drops numbered Figma-style review pins directly onto elements, and any coding agent reads, fixes, reloads, and resolves them over the socket:

```bash
./bin/igni ctl --sock /tmp/ignite-workbench.sock comments --open
./bin/igni ctl --sock /tmp/ignite-workbench.sock reload
./bin/igni ctl --sock /tmp/ignite-workbench.sock comment-resolve 1 "Adjusted contrast and padding; verified 0 audit issues."
```

### 4 Bundled Agent Skills (`skills/`)

Ready to drop into Claude Code, Codex, Gemini/Antigravity, OpenCode, Cursor, or Copilot:
- [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Retained C11 signals, `rem` responsive layout, WCAG 2.2 AA+, OLED typography, and verification gates.
- [skills/ignite-ui-components/SKILL.md](skills/ignite-ui-components/SKILL.md) — All 38 retained components, scope safety rules, custom GPU shaders, and keyboard contracts.
- [skills/ignite-ui-testing/SKILL.md](skills/ignite-ui-testing/SKILL.md) — `igni` CLI playbook, Playwright-grade `ctl` recipes, Workbench inline comments, and causal tracing.
- [skills/ignite-ui-backends/SKILL.md](skills/ignite-ui-backends/SKILL.md) — `iui_backend_vtable_t`, `iui_render_plan_t`, GPU tiering, native history, and cross-platform porting.

---

## Measured Performance & Footprint

All numbers below are generated directly from live builds and benchmarks on Linux x86_64 by our pure-C11 generator (`make update-benchmarks` → [examples/flagship_site/site_benchmarks_data.h](examples/flagship_site/site_benchmarks_data.h), `9c599f5`).

### Core Engine Benchmarks (`bench_m1_core`, median of 3, `gcc -O2`)

| Benchmark | Measured | Detail |
| :--- | :---: | :--- |
| **100,000-Node Hot/Cold SoA Mount** | **`16.7 ms`** | `25.6 MB` live RAM (`268.5 B/node`) |
| **100,000-Node Full Layout Solve** | **`5.5 ms`** | Owned Flexbox + Flex-Wrap + CSS Grid |
| **Paint-Only Signal Update (100k tree)** | **`64 ns`** | **`0` layout passes** (`IUI_DIRTY_PAINT` only) |
| **Dirty-Subtree Layout (100k tree)** | **`0.05 ms`** | Only `3` nodes visited via intrinsic cache |
| **Diamond Memo Propagation** | **`110 ns`** | Topological glitch-free flush |
| **100,000-Row Virtualized Scroll** | **`4.45 µs/frame`** | `O(visible)` — only `27` row scopes mounted |
| **Mixed Flex + Grid Layout (5,002 nodes)** | **`0.70 ms`** | W3C iterative `minmax` track freezing |
| **Render Plan Compile (243 nodes)** | **`9.4 µs`** | Flat `std430` GPU batch stream + vector cache |
| **100,000-Node Scope Teardown** | **`3.2 ms`** | $O(k)$ handle invalidation, `0` leaks (ASan+LSan) |

### Binary Footprint vs. Desktop & Web Toolkits

| Target / Stack | Footprint | Notes |
| :--- | :---: | :--- |
| **Ignite UI — Headless Core WASM** | **`72 KB` raw (`28 KB` Brotli)** | Freestanding `wasm32`, no Emscripten, no libc runtime |
| **Ignite UI — Hello App (WebAssembly)** | **`192 KB` raw (`76 KB` Brotli)** | `105 KB` Brotli total incl. `ignite_host.js` + WGSL/GLSL (`29 KB`) |
| **Ignite UI — Hello App (Native Linux)** | **`328 KB`** | Stripped Wayland + Vulkan + embedded SPIR-V (`make release`) |
| **Ignite UI — Full Flagship Site (WASM)** | **`750 KB` raw (`264 KB` Brotli)** | 13-ch Docs, 38-widget Wiki, Studio & Examples (`293 KB` Br total) |
| **Ignite UI — Full Flagship Site (Native)** | **`932 KB`** | Identical C11 source compiled natively (`make release`) |
| **Ignite UI — Lazy Studio C11 Compiler** | **`88 KB` Brotli (`cc.wasm`)** | `120 KB` Br w/ SDK headers; `0 KB` loaded until user compiles |
| **Ignite UI — Static `igni` CLI (`musl`)** | **`278 KB`** | All 10 developer, audit, workbench & test tools, `0` `.so` deps |
| **GPUI (Rust release desktop binary)** | `15–25+ MB` | Static Rust UI framework & dependencies |
| **Qt 6 (Desktop runtime + QML libs)** | `25+ MB` | Shared Qt Core, Gui, Quick, and platform plugins |
| **Electron (Chromium app bundle)** | `150+ MB` | Bundled Chromium + V8 + Node.js runtime |

### Codebase Size (Counted Directly in Pure C11, Excluding Examples & Tests)

| Layer | Exact Lines | Contents |
| :--- | :---: | :--- |
| Public Headers (`include/`) | `3,999` | Pure ISO C11 core & backend ABI headers |
| Core Engine (`src/core/`) | `26,245` | Scene graph, signals, layout, events, `iui_doc_t`, 38 components, auditor |
| Native Backend (`src/backends/{wayland,vulkan}/`) | `6,223` | Wayland multi-window/popups, Vulkan 4× MSAA, FreeType/HarfBuzz |
| WebAssembly Backend (`src/backends/wasm/`, `ignite_host.js`) | `5,747` | Freestanding `wasm32`, WebGPU/WebGL2, touch/VK, ARIA bridge |
| GPU Shaders (`shaders/`) | `2,012` | Vulkan GLSL 450, WebGPU WGSL, and WebGL2 GLSL ES 3.00 |
| **Framework Total** | **`44,226`** | Complete cross-platform UI framework (`~44.2k` lines) |
| **Unified `igni` CLI Toolchain (`tools/`)** | **`13,642`** | All 10 compiled pure-C11 developer & verification subcommands |
| **Framework + Full Toolchain Combined** | **`57,868`** | Zero external runtime VMs, zero Python (`~57.9k` lines) |

---

## Architecture & Repository Map

- **`include/igniteui/core/` & `src/core/`** — 100% pure ISO C11 (`libigniteui_core.a`, zero OS/GPU/POSIX headers). Enforced across `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `wasm32`.
- **`include/igniteui/backends/` & `src/backends/`** — Pluggable platform & GPU backends behind `iui_backend_vtable_t` (Linux Wayland+Vulkan and freestanding WebAssembly WebGPU/WebGL2).
- **`shaders/`** — Linear-light `RGBA16F` 4× MSAA SDF, vector, Dual Kawase crystal glass, and custom shader pipelines across SPIR-V, WGSL, and GLSL ES 3.00.
- **`tools/`** — Unified pure-C11 `igni` CLI (`bin/igni` and static `bin/musl/igni`) plus `gen_benchmarks` (`make update-benchmarks`).
- **`examples/`** — 100% dogfooded Flagship Site (`ignite-ui-site`), Linux System Monitor (`ignite-ui-sysmon`), Desktop Notes (`ignite-ui-notes`), and Hello (`ignite-ui-hello`).
- **`tests/` & `skills/`** — Pure-C11 unit, ASan churn, GPU render, live journey suites (`make check`), and 4 self-contained AI agent skills.

### Documentation Map

- [docs/architecture-v1.md](docs/architecture-v1.md) — DOD Retained Scene Graph, fine-grained signals, and 3-phase GPU pipeline specification.
- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Stonebreak Core palettes, semantic tokens, `rem` breakpoints, 38 components, and 15 WCAG audit rules.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — Implementing `iui_backend_vtable_t`, GPU tiering, native history, and WASM mobile parity.
- [ROADMAP.md](ROADMAP.md) — Completed `v0.1.0` / `M12` milestones and upcoming `v0.2.0` roadmap (GPU images, reactive DataGrid, Router + lazy WASM route chunks, Windows/macOS backends).
- [AGENTS.md](AGENTS.md) — Non-negotiable core isolation and verification invariants.
