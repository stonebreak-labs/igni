<div align="center">

# 🔥 Ignite UI

**Native & web UI that compiles in milliseconds and ships in kilobytes — one pure ISO C11 library replacing your UI framework, bundler, Electron, Storybook, and Playwright.**

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![ISO C11](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture-docs)
[![Platforms](https://img.shields.io/badge/Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Version](https://img.shields.io/badge/v0.1.0-191c21?style=flat-square)](ROADMAP.md)
[![License](https://img.shields.io/badge/MIT-2ea043?style=flat-square)](LICENSE)

**[⚡ Try the Live WASM Demo & In-Browser C11 Studio →](https://stonebreak-labs.github.io/ignite-ui/)** · **[Docs](#architecture-docs)** · **[Benchmarks](#benchmarks)** · **[AI Agent Skills](#ai-agents)**

<img src="docs/assets/studio-dark.png" alt="Ignite UI Live C11 Studio compiling pure C11 in milliseconds with live GPU preview and zero-issue WCAG 2.2 AA audit" width="100%" />

**Zero-server live C11 Studio:** edit pure C11 in the browser and compile in a Web Worker via lazy-loaded `cc.wasm` (`88 KB` Brotli, `0 KB` loaded until you hit **Compile & Run**).

</div>

| ![Ignite UI Music Player with 5-disc CD wheel, custom IUI_SHADER_CANVAS GPU spectrum visualizer, and frosted Dual Kawase glass](docs/assets/music-visualizer.png) | ![Ignite UI Component Wiki rendered in Stonebreak Core Light mode showing all 38 widgets](docs/assets/components-light.png) |
| :---: | :---: |
| **Music Player GPU Shader Visualizer** — 5-disc CD wheel, `IUI_SHADER_CANVAS` & frosted crystal glass | **38 Components in Stonebreak Light** — interactive playgrounds, keyboard contracts & live search |

## ⚡ Why Ignite UI

Modern UI stacks force a false choice between shipping a 150 MB browser runtime for Flexbox and reactive state or fighting heavyweight C++ widget trees and fragile test harnesses. Ignite UI replaces the entire stack with plain `.c` files, zero custom DSLs, zero bundlers, and zero Python:

- **Mount once, update only leaves:** Components mount once into flat Struct-of-Arrays memory with 32-bit generational handles (`268.5 B/node`, `16.7 ms` for 100,000 nodes). Updating a slider, color, progress fill, or theme touches only the affected leaf (`64 ns/update`, **`0` layout passes**).
- **One `.c` file → native desktop & WebAssembly:** The same application source compiles with zero `#ifdef __wasm__` guards into a **`328 KB`** native Linux Wayland + Vulkan binary or a **`192 KB` raw (`76 KB` Brotli)** freestanding WebAssembly module (`WebGPU` with automatic `WebGL2` fallback).
- **Hardware GPU craft & OLED-safe typography:** Grayscale subpixel text calibrated in CIE L* eliminates OLED color fringing, backed by 4× MSAA linear-light rendering, frosted crystal glass, analytical shadows, and custom GPU shaders (`IUI_SHADER_CANVAS`).
- **Built-in WCAG verification & zero-server C11 Studio:** The runtime audits all 15 geometric and WCAG 2.2 AA rules (overflow, clipped text, overlapping siblings, contrast, focus rings, hit targets) in milliseconds — verified at **`0` real `axe-core` violations** across 21 browser routes — paired with the live in-browser C11 Studio above.

## 🚀 Quick Start (30 Seconds)

```bash
git clone https://github.com/stonebreak-labs/ignite-ui.git && cd ignite-ui
make -j all examples                         # Builds libigniteui, `igni`, flagship site & desktop apps
./bin/ignite-ui-site                         # Flagship Site, Docs, Component Wiki & Live C11 Studio
./bin/ignite-ui-sysmon                       # Also try ./bin/ignite-ui-notes or: ./bin/igni init hello app
```

### Pure-C11 Reactive App (Identical on Native Linux & WebAssembly)

```c
#include <igniteui/igniteui.h>
typedef struct { iui_sig_i32_t clicks; iui_sig_str_t label; } app_t;

static void fmt_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    iui_str_fmt(out, "Clicked %d times", (int)iui_get(ctx, ((app_t *)ud)->clicks));
}
static void on_click(iui_ev_t *ev, void *ud) {
    app_t *a = (app_t *)ud;
    iui_set(ev->ctx, a->clicks, iui_get(ev->ctx, a->clicks) + 1); /* updates leaf text only — 0 layout passes */
}
static void on_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {   /* runs once; scope owns all nodes & signals */
    (void)ud;
    app_t *a  = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));
    a->clicks = iui_tsig_i32(ctx, 0);
    a->label  = iui_tmemo_str(ctx, fmt_label, a);
    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){ .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.5f) },
                              .style  = { .bg_tok = IUI_TOK_SURFACE_BASE } }) {
            IUI_BUTTON(&(iui_btn_t){ .label_sig = a->label.sig, .a11y_label = "Increment counter",
                                     .variant = IUI_BTN_SOLID, .on_click = on_click, .ud = a });
        }
    }
}
int main(int argc, char **argv) {
    iui_app_desc_t d = { .title = "Ignite UI", .default_w = 480.0f, .default_h = 320.0f, .on_mount = on_mount };
    return iui_app_run(&d, argc, argv);
}
```

```bash
make -j release                        # Stripped native Wayland + Vulkan binaries (328 KB Hello, 932 KB Site)
make -j wasm                           # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm)
make -j musl-tools                     # Static zero-dependency CI binary -> bin/musl/igni (278 KB)
make install PREFIX="$HOME/.local"     # Installs libigniteui.a, headers, igniteui.pc, `igni`, and skills
```

<a id="ai-agents"></a>
## 🤖 Built for AI Coding Agents

Instead of installing 400 MB of Node and Playwright packages or scraping fragile DOM trees, agents get one **`278 KB` static C11 binary (`igni`)** with `--json` output, sub-3 ms offline docs, deterministic visual verification, and Figma-style live review comments.

<img src="docs/assets/workbench-comments.png" alt="Ignite UI Hot-Reload Workbench showing sub-millisecond .so reload and numbered Figma-style review comments over the live Button Playground" width="100%" />

| Command | Role | Live Speed |
| :--- | :--- | :--- |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone pure-C11 app with `Makefile` & checks | Instant |
| `igni doc [list\|show\|search\|skills]` | Offline terminal docs for every widget, guide, and agent skill | `2.4 ms` |
| `igni schema [--component\|--tokens\|--compact]` | Machine-readable RFC 8259 JSON catalog (widgets, themes, audit rules) | `2.4 ms` |
| `igni lint [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, core isolation) | `14 ms` (`59` files) |
| `igni verify [--json] --bin <app> ...` | Parallel viewport × font × theme overflow & WCAG matrix runner | `0.33 s` (`20`) / `~1.1 s` (`864`) |
| `igni audit --bin <app> [--explore] [--json]` | Headless audit + `0.0000%` Dark↔Light roundtrip + anti-flicker + crawl | `7.3 s` (`17` routes) |
| `igni ctl run --bin <app> --cmd '...'` | Playwright-grade driver (`locators`, `drag-label`, `screenshot-full`, `comments`) | Sub-second |
| `igni workbench --module <mod.so> --live` | Sub-millisecond `.so` hot-reload host with Inspector & inline review pins | `~1 ms` reload |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header/doc/skill/schema drift enforcement | `42 ms` |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating `SKILL.md` and test proposals | Instant |

```bash
# 4-command agent verification loop
./bin/igni lint --json src/core/*.c my_app/main.c
./bin/igni verify --json --bin ./my_app/my_app --view "default:" --viewports 310x620,450x540,760x620,1040x700,1280x760 --fonts 12,16,20 --themes dark,light
./bin/igni audit --bin ./my_app/my_app --size 1280x760 --explore --json --screenshots-dir /tmp/audit_pngs
./bin/igni doctor --check-drift --json

# Live human + agent Workbench review socket workflow
./bin/igni ctl --sock /tmp/ignite-workbench.sock comments --open
./bin/igni ctl --sock /tmp/ignite-workbench.sock reload
./bin/igni ctl --sock /tmp/ignite-workbench.sock comment-resolve 1 "Verified contrast & OLED ink weight; 0 audit issues."
```

**4 Bundled Agent Skills (`skills/`):** [ignite-ui-craft](skills/ignite-ui-craft/SKILL.md) (signals, `rem` layout, WCAG, OLED text) · [ignite-ui-components](skills/ignite-ui-components/SKILL.md) (all widgets, shaders, keyboard contracts) · [ignite-ui-testing](skills/ignite-ui-testing/SKILL.md) (`igni` CLI, `ctl`, Workbench review) · [ignite-ui-backends](skills/ignite-ui-backends/SKILL.md) (`iui_backend_vtable_t`, GPU tiering, porting).

<a id="benchmarks"></a>
## 📊 Measured Performance & Footprint

Generated live on Linux x86_64 via `make update-benchmarks` ([site_benchmarks_data.h](examples/flagship_site/site_benchmarks_data.h), `9c599f5`).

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
| **100,000-Node Scope Teardown** | **`3.2 ms`** | `O(k)` handle invalidation, `0` leaks (ASan+LSan) |

### Binary Footprint vs. Desktop & Web Toolkits

| Target / Stack | Footprint | Notes |
| :--- | :---: | :--- |
| **Ignite UI — Headless Core WASM** | **`72 KB` raw (`28 KB` Br)** | Freestanding `wasm32`, no Emscripten, no libc runtime |
| **Ignite UI — Hello App (WASM / Native)** | **`192 KB` (`76 KB` Br) / `328 KB`** | `105 KB` Br web total incl. `ignite_host.js` + shaders (`29 KB`) |
| **Ignite UI — Full Site (WASM / Native)** | **`750 KB` (`264 KB` Br) / `932 KB`** | Docs, Component Wiki, Studio & Examples (`293 KB` Br web total) |
| **Ignite UI — Lazy Studio C11 Compiler** | **`88 KB` Br (`120 KB` w/ headers)** | Runs `cc.wasm` locally in a Web Worker (`0 KB` until Compile) |
| **Ignite UI — Static `igni` CLI (`musl`)** | **`278 KB` static** | All 10 dev, audit, workbench & test tools (`0` `.so` deps) |
| **GPUI (Rust release binary)** | `15–25+ MB` | Static Rust UI framework & dependencies |
| **Qt 6 (Desktop runtime + QML libs)** | `25+ MB` | Shared Qt Core, Gui, Quick & platform plugins |
| **Electron (Chromium app bundle)** | `150+ MB` | Bundled Chromium + V8 + Node.js runtime |

<details>
<summary>Exact Codebase Size Breakdown (~44.2k framework lines + 13.6k CLI)</summary>

| Layer | Exact Lines | Contents |
| :--- | :---: | :--- |
| Public Headers (`include/`) | `3,999` | Pure ISO C11 core & backend ABI headers |
| Core Engine (`src/core/`) | `26,245` | Scene graph, signals, layout, events, `iui_doc_t`, widgets, auditor |
| Native Backend (`src/backends/{wayland,vulkan}/`) | `6,223` | Wayland multi-window/popups, Vulkan 4× MSAA, FreeType/HarfBuzz |
| WebAssembly Backend (`src/backends/wasm/`, `ignite_host.js`) | `5,747` | Freestanding `wasm32`, WebGPU/WebGL2, touch/VK, ARIA bridge |
| GPU Shaders (`shaders/`) | `2,012` | Vulkan GLSL 450, WebGPU WGSL, and WebGL2 GLSL ES 3.00 |
| **Framework Total** | **`44,226`** | Complete cross-platform UI framework (`~44.2k` lines) |
| **Unified `igni` CLI Toolchain (`tools/`)** | **`13,642`** | All 10 compiled pure-C11 developer & verification subcommands |
| **Framework + Toolchain Combined** | **`57,868`** | Zero external runtime VMs, zero Python (`~57.9k` lines) |

</details>

<a id="architecture-docs"></a>
## 🏗️ Architecture & Docs

- **`include/igniteui/core/` & `src/core/`** — 100% pure ISO C11 (`libigniteui_core.a`, zero OS/GPU/POSIX headers), verified under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `wasm32`.
- **`include/igniteui/backends/` & `src/backends/`** — Pluggable platform & GPU backends behind `iui_backend_vtable_t` (Linux Wayland + Vulkan and freestanding WebAssembly WebGPU/WebGL2).
- **`shaders/`** — Linear-light 4× MSAA SDF, vector, Dual Kawase crystal glass, and custom shader pipelines across SPIR-V, WGSL, and GLSL ES 3.00.
- **`tools/`** — Unified pure-C11 `igni` CLI (`bin/igni` and static `bin/musl/igni`) plus `gen_benchmarks` (`make update-benchmarks`).
- **`examples/`, `tests/` & `skills/`** — Dogfooded Flagship Site, Linux System Monitor, Desktop Notes, Hello, pure-C11 verification suites (`make check`), and 4 AI agent skills.

**Documentation:** [Architecture Spec](docs/architecture-v1.md) · [Design System](DESIGN-SYSTEM.md) · [Backend Porting Guide](BACKEND-GUIDE.md) · [Roadmap](ROADMAP.md) · [Engineering Invariants](AGENTS.md)
