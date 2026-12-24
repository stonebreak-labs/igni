<div align="center">

# 🔥 Igni

**A pure ISO C11 retained UI library for native Linux (Wayland + Vulkan) and freestanding WebAssembly (WebGPU / WebGL2).**  
SolidJS-style fine-grained signals, scope-owned memory, Flexbox & CSS Grid, and 4× MSAA GPU rendering — in kilobytes, with zero runtime VMs or JS bundlers.

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![ISO C11](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture-docs)
[![Platforms](https://img.shields.io/badge/Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Version](https://img.shields.io/badge/v0.3.1-191c21?style=flat-square)](ROADMAP.md)
[![License](https://img.shields.io/badge/MIT-2ea043?style=flat-square)](LICENSE)

**[⚡ Live WASM Demo & Studio →](https://igni.stonebreak.dev/)** · **[Quick Start](#quick-start)** · **[Benchmarks](#benchmarks)** · **[AI Agent Skills](#ai-agents)** · **[Docs](#architecture-docs)**

<img src="docs/assets/studio-dark.png" alt="Igni Live C11 Studio showing declarative IG_MOUNT pure ISO C11 code on the left, live native Display and Renderer Settings preview on the right, and a passing WCAG 2.2 AA audit bar underneath" width="100%" />

*Live C11 Studio compiling pure C11 natively via local `.so` (<100 ms) — and identically in the browser via lazy-loaded `cc.wasm` (`88 KB` Brotli, `0 KB` fetched until **Compile & Run**).*

</div>

| ![Igni standalone native desktop Notes app rendered in Stonebreak Dark showing a searchable 5-note sidebar, active file-backed UTF-8 gap-buffer editor, toolbar, and live word count footer](docs/assets/notes-dark.png) | ![Igni Sliders and Progress Meters rendered in Stonebreak Light showing horizontal slider, vertical slider, progress bars, and 4x MSAA vector progress ring synced to one f32 signal](docs/assets/widgets-light.png) |
| :---: | :---: |
| **Standalone Native Desktop Notes (`./bin/igni-notes`)** | **Live Controls in Stonebreak Light (`#/components/sliders`)** |
| File-backed UTF-8 gap-buffer editor, sidebar search & `Ctrl+K` palette | Horizontal/vertical sliders, bars & vector ring synced to one signal |

## 🖥️ Platform Support & `v0.3.1` Status

- **Works today:** Linux desktop (Wayland + Vulkan 1.1+, including optional `wlr-layer-shell-unstable-v1`, `wl_output` v4 hotplug, and opt-in premultiplied transparent swapchains) and modern browsers (freestanding WebAssembly + WebGPU with automatic WebGL2 fallback).
- **New in `v0.3.1`:** Optional Wayland `wlr-layer-shell-unstable-v1` multi-monitor desktop shell support + opt-in transparent Vulkan windows (`0 B` added to core/WASM); 12-item Browser Compatibility & native web ergonomics sweep (synchronous native clipboard, incremental interactive ARIA bridge + landmarks, real link `href` / `Ctrl/Cmd+Click` / middle-click / context menus, `Tab` escape + Skip to Main Content, macOS `Cmd` chords, keyboard scrolling, `prefers-color-scheme` sync, persistent crisp zoom, and opt-in dead-code-stripped core `Ctrl+F` Find bar `ig_win_find()`); and Flagship Site reorganization.
- **In `v0.3.0`:** Single-source GLSL 450 `igni shader` (with `--wasm-from-glsl` / `ig_shader_register_glsl`), declarative `IG_ROUTER` + zero-bundler lazy WASM route chunks, live `IG_SHADER_PLAYGROUND` (#42), Workbench A/B Review + `--shader`, multi-route `igni verify --wasm --routes`, exact-pixel browser zoom, and `llms.txt` / ARD SEO.
- **In progress (`v0.4.0` / `1.0`):** Native Windows (Win32 + Vulkan/D3D12), macOS (Cocoa + Metal), GPU raster image widget (`IMAGE`), and native OS screen-reader bridges (AT-SPI2 / UIA / NSAccessibility). See [ROADMAP.md](ROADMAP.md).

## ⚡ What Makes It Different

- **Fine-grained retained signals instead of per-frame rebuilds:** Unlike immediate-mode libraries (Dear ImGui, Raylib) that re-run layout and widget construction every frame, Igni mounts views once into flat Struct-of-Arrays pools. Updating a slider, progress fill, color, or theme mutates only the affected leaf with zero layout passes.
- **Scope-owned memory (`STATE` / `ig_scope_alloc`):** Every window, conditional branch (`SHOW`), and keyed list row (`FOR`) owns a reactive scope. Unmounting a view frees its nodes, signals, memos, event listeners, and scope-allocated state in one sweep via 32-bit generational handles — no per-widget `free()` and no dangling callbacks.
- **One `.c` file to native Linux and freestanding WASM (Thin-Host law):** Write one `main()` with `APP_MAIN(...)` / `ig_app_run()` and zero `#ifdef __wasm__` guards. Both Wayland+Vulkan and browser WebGPU/WebGL2 share one pure-C11 core for touch drag & inertial scroll momentum (`ig_input_touch_*`), physical-pixel fractional-DPI text parity, and universal portal-root containment.
- **Batteries included in plain C11:** Owned Flexbox, Flex-Wrap, and CSS Grid layout in `rem`; 56 retained widgets (including virtualized 100k-row `DATA_GRID`, `COMBOBOX`, `DATE_PICKER`, `COLOR_PICKER`, `MENU_BAR`, `IMAGE`, `CHART`, `PROSE` optically scaled inline code chips, proportional `TEXTAREA`, declarative `ROUTER`, and live `SHADER_PLAYGROUND`); growable UTF-8 gap-buffer text/code editor; 100k-row virtualized list; OLED-calibrated grayscale typography (HarfBuzz + FreeType); custom GPU fragment shaders (`SHADER_CANVAS`); and built-in WCAG/overflow/portal auditing.

<a id="quick-start"></a>
## 🚀 Quick Start

### Prerequisites (Linux)

```bash
# Arch Linux
sudo pacman -S base-devel pkgconf wayland wayland-protocols vulkan-headers vulkan-icd-loader \
  shaderc libxkbcommon freetype2 harfbuzz fontconfig libpng

# Ubuntu / Debian
sudo apt install build-essential pkg-config libwayland-dev wayland-protocols libvulkan-dev \
  glslc libxkbcommon-dev libfreetype-dev libharfbuzz-dev libfontconfig-dev libpng-dev

# Fedora
sudo dnf install gcc make pkgconf-pkg-config wayland-devel wayland-protocols-devel \
  vulkan-headers vulkan-loader-devel glslc libxkbcommon-devel freetype-devel \
  harfbuzz-devel fontconfig-devel libpng-devel
```

*Optional: install `clang` and `lld` (`wasm-ld`) to build WebAssembly targets.*

### Build & Run the Demos

```bash
git clone https://github.com/stonebreak-labs/igni.git && cd igni
make -j all examples
./bin/igni-site       # Docs, Component Wiki, Examples & Live C11 Studio
./bin/igni-sysmon     # Native Linux /proc System Monitor (also: ./bin/igni-notes)
```

### Use `libigni` in Your Own C Project

```bash
# 1. Install headers, libigni.a, igni.pc, igni, and bundled skills
make install PREFIX="$HOME/.local"

# 2. Scaffold a standalone pure-C11 app (hello, dashboard, or editor)
igni init hello my-app && make -C my-app

# 3. Or compile a single .c file directly via pkg-config
PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig" \
  cc -std=c11 main.c $(pkg-config --static --cflags --libs igni) -o app
```

### Minimal Pure-C11 App (Native Linux & WebAssembly)

*Uses `<igni/short.h>` for view code; include `<igni/igni.h>` in shared headers for the prefixed `IG_*` ABI.*

```c
#include <igni/short.h>

typedef struct {
    ig_sig_f32_t level;
} app_t;

static void on_reset(ig_ev_t *ev, void *ud) {
    app_t *a = (app_t *)ud;
    /* Updates slider thumb and progress fill only: 0 layout passes */
    ig_set(ev->ctx, a->level, 0.50f);
}

static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    app_t *a = STATE(ctx, app_t);
    a->level = ig_tsig_f32(ctx, 0.65f);

    MOUNT_WIN(ctx, win) {
        BOX(.layout = {
                .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                .pad = pad_rem(1.5f),
            },
            .style = { .bg_tok = IG_TOK_SURFACE_BASE }) {
            COL(.w = rem(22.0f), .gap = rem(0.75f)) {
                SLIDER(.label = "Target Level", .value = a->level.sig, .step = 0.05f);
                PROGRESS_BAR(.label = "Output", .value = a->level.sig, .tone = IG_TONE_ACCENT);
                DIVIDER();
                BUTTON(.label = "Reset to 50%", .variant = IG_BTN_SOLID,
                       .on_click = on_reset, .ud = a);
            }
        }
    }
}

APP_MAIN(.title = "Igni", .default_w = 480.0f, .default_h = 320.0f, .on_mount = on_mount)
```

Additional repo build targets:

```bash
make -j release       # Stripped native Linux binaries (302 KB Hello, 1.0 MB Site)
make -j wasm          # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm)
make -j musl-tools    # Static zero-dependency CLI -> bin/musl/igni (478 KB)
```

<a id="ai-agents"></a>
## 🤖 Workbench-First Workflow & AI Coding Agents

Start by reading the 5 bundled engineering skills in `skills/`:
- **[igni-craft](skills/igni-craft/SKILL.md)** — `igni workbench`-first co-development, reactive signals, `rem` layout, portal containment, WCAG 2.2 AA+, OLED physical-pixel typography
- **[igni-components](skills/igni-components/SKILL.md)** — all 42 widgets (`PROSE`, `TEXTAREA`, `ROUTER` + lazy WASM chunks, `SHADER_PLAYGROUND`, keyboard contracts)
- **[igni-shaders](skills/igni-shaders/SKILL.md)** — single-source GLSL 450 shaders (`igni shader`), portable ABI (`SH001..SH010`), linear-light craft, DRS & GPU tiering
- **[igni-testing](skills/igni-testing/SKILL.md)** — zero-browser `igni` CLI loop (`verify --dpi`, native `touch-swipe`, `ctl`, Workbench review pins & A/B review, WASM chunk checks)
- **[igni-backends](skills/igni-backends/SKILL.md)** — Thin-Host law, `ig_backend_vtable_t`, GPU capability tiering, porting

All live studio, shader compiler, documentation, and verification commands ship inside one `478 KB` static C11 binary (`igni`) with machine-readable `--json` output — zero browser, zero Node, zero Playwright, and zero Python required.

### Workbench-First 3-Step Workflow

```bash
# 1. Start in live Workbench (< 2 ms .so hot-reloads, breakpoints, zoom, Inspector, review pins)
igni workbench --module build/flagship_site_mod.so --live
igni ctl --sock /tmp/igni-workbench.sock comments --open

# 2. Query exact widget APIs and tokens offline in < 2 ms (no web search needed)
igni doc list && igni doc show button
igni schema --compact

# 3. Lock results with pure-C11 verification (fractional DPI, touch, WCAG, WASM parity, drift)
igni lint --json main.c
igni verify --json --bin ./my-app --view "default:" \
  --viewports 310x620,760x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light
igni verify --bin ./my-app --wasm ./site --json
igni audit --bin ./my-app --size 1280x760 --explore --json
igni doctor --check-drift --json
```

<details>
<summary>All 11 <code>igni</code> subcommands</summary>

| Command | Purpose |
| :--- | :--- |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone pure-C11 app with `Makefile` and lint/verify targets |
| `igni workbench --module <mod.so> --live` | Sub-2 ms `.so` hot-reload studio with breakpoints, zoom, Dark/Light, Inspector, pins & A/B review |
| `igni lint [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, core isolation) |
| `igni verify [--json] --bin <app> [--dpi ...] [--wasm <site_dir>]` | Parallel viewport × fractional DPI × font × theme matrix + pure-C11 Native-vs-Browser WASM parity gate |
| `igni audit --bin <app> [--explore] [--json]` | Headless audit, `0.0000%` Dark↔Light roundtrip, anti-flicker, stateful crawl |
| `igni ctl run --bin <app> --cmd '...'` | Zero-browser driver (pointer, native `touch-swipe`, keyboard, screenshots, PNG diffs) |
| `igni doc [list\|show\|search\|skills]` | Offline terminal docs for every widget, guide, and agent skill |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header, doc, skill, schema, web-shell & WASM chunk drift checks |
| `igni schema [--component\|--tokens\|--compact]` | RFC 8259 JSON catalog of all 42 widgets, theme tokens, and audit rules |
| `igni shader <init\|check\|compile>` | Single-source GLSL 450 linter, WGSL/WebGL2/SPIR-V transpiler & DEFLATE header packer |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating skill and test proposals |

</details>

<a id="benchmarks"></a>
## 📊 Performance & Footprint

Measured on **AMD Ryzen 9 8940HX**, `gcc -O2`, Linux `x86_64` via `make update-benchmarks` (`df92670`, `2026-12-23`).

| Metric | Measured | Notes |
| :--- | :---: | :--- |
| **100,000-Node SoA Mount** | `10.4 ms` | `25.6 MB` live RAM (`268.5 B/node`) |
| **Paint-Only Signal Update (100k tree)** | `43 ns` | `0` layout passes (`IG_DIRTY_PAINT` only) |
| **Dirty-Subtree Layout (100k tree)** | `0.03 ms` | `3` nodes visited via intrinsic measure cache |
| **100,000-Row Virtualized Scroll** | `3.31 µs/frame` | `O(visible)`, `27` row scopes mounted |
| **Headless Core WASM** | `78 KB` (`31 KB` Br) | Freestanding `wasm32`, `-nostdlib` |
| **Hello App (WASM)** | `204 KB` (`82 KB` Br) | `117 KB` Br total incl. `igni_host.js` + shaders |
| **Hello App (Native Linux)** | `302 KB` | Stripped Wayland + Vulkan + embedded SPIR-V |
| **Static `igni` CLI (`musl`)** | `478 KB` | All 13 build, run, dev, shader, audit & test tools (`0` `.so` deps) |

Native Linux binaries dynamically link system Wayland, Vulkan, FreeType, HarfBuzz, Fontconfig, and xkbcommon; WebAssembly builds are freestanding (no Emscripten or libc runtime; browser shell + shaders add `36 KB` Brotli).

See [examples/flagship_site/site_benchmarks_data.h](examples/flagship_site/site_benchmarks_data.h) or the live [`#/benchmarks` view](https://igni.stonebreak.dev/#/benchmarks) for full toolkit comparisons (GPUI, Qt 6, Electron) and exact codebase line counts.

<a id="architecture-docs"></a>
## 🏗️ Architecture & Docs

- **`include/igni/core/` & `src/core/`:** Pure ISO C11 (`libigni_core.a`, zero OS/GPU/POSIX headers), verified under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `wasm32`.
- **`include/igni/backends/` & `src/backends/`:** Pluggable platform and GPU backends behind `ig_backend_vtable_t` (Linux Wayland + Vulkan, freestanding WASM WebGPU/WebGL2).
- **`shaders/`:** Linear-light 4× MSAA SDF, 2D vector, Dual Kawase frosted glass, and custom shader pipelines across SPIR-V, WGSL, and GLSL ES 3.00.
- **`tools/`:** Unified pure-C11 `igni` CLI (`bin/igni` and static `bin/musl/igni`) plus `gen_benchmarks` (`make update-benchmarks`).
- **`examples/`, `tests/` & `skills/`:** Dogfooded Flagship Site, Linux System Monitor, Desktop Notes, Hello, pure-C11 test suites (`make check`), and 5 AI agent skills.

**Documentation:** [Architecture Spec](docs/architecture-v1.md) · [Design System](DESIGN-SYSTEM.md) · [Backend Porting Guide](BACKEND-GUIDE.md) · [Roadmap](ROADMAP.md) · [Engineering Invariants](AGENTS.md)

## 📄 License

MIT License. Copyright © 2026 Stonebreak Labs. See [LICENSE](LICENSE).
