<div align="center">

# 🔥 Ignite UI

**A pure ISO C11 retained UI library for native Linux (Wayland + Vulkan) and freestanding WebAssembly (WebGPU / WebGL2).**  
SolidJS-style fine-grained signals, scope-owned memory, Flexbox & CSS Grid, and 4× MSAA GPU rendering — in kilobytes, with zero runtime VMs or JS bundlers.

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![ISO C11](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture-docs)
[![Platforms](https://img.shields.io/badge/Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Version](https://img.shields.io/badge/v0.1.2-191c21?style=flat-square)](ROADMAP.md)
[![License](https://img.shields.io/badge/MIT-2ea043?style=flat-square)](LICENSE)

**[⚡ Live WASM Demo & Studio →](https://ignite-ui.dev/)** · **[Quick Start](#quick-start)** · **[Benchmarks](#benchmarks)** · **[AI Agent Skills](#ai-agents)** · **[Docs](#architecture-docs)**

<img src="docs/assets/studio-dark.png" alt="Ignite UI Live C11 Studio showing declarative IUI_MOUNT pure ISO C11 code on the left, live native Display and Renderer Settings preview on the right, and a passing WCAG 2.2 AA audit bar underneath" width="100%" />

*Live C11 Studio compiling pure C11 natively via local `.so` (<100 ms) — and identically in the browser via lazy-loaded `cc.wasm` (`88 KB` Brotli, `0 KB` fetched until **Compile & Run**).*

</div>

| ![Ignite UI standalone native desktop Notes app rendered in Stonebreak Dark showing a searchable 5-note sidebar, active file-backed UTF-8 gap-buffer editor, toolbar, and live word count footer](docs/assets/notes-dark.png) | ![Ignite UI Sliders and Progress Meters rendered in Stonebreak Light showing horizontal slider, vertical slider, progress bars, and 4x MSAA vector progress ring synced to one f32 signal](docs/assets/widgets-light.png) |
| :---: | :---: |
| **Standalone Native Desktop Notes (`./bin/ignite-ui-notes`)** | **Live Controls in Stonebreak Light (`#/components/sliders`)** |
| File-backed UTF-8 gap-buffer editor, sidebar search & `Ctrl+K` palette | Horizontal/vertical sliders, bars & vector ring synced to one signal |

## 🖥️ Platform Support & `v0.1.2` Status

- **Works today:** Linux desktop (Wayland + Vulkan 1.1+) and modern browsers (freestanding WebAssembly + WebGPU with automatic WebGL2 fallback).
- **In progress (`v0.2.0` / `1.0`):** Native Windows (Win32 + Vulkan/D3D12), macOS (Cocoa + Metal), GPU raster image widget (`IUI_IMAGE`), and native OS screen-reader bridges (AT-SPI2 / UIA / NSAccessibility). See [ROADMAP.md](ROADMAP.md).

## ⚡ What Makes It Different

- **Fine-grained retained signals instead of per-frame rebuilds:** Unlike immediate-mode libraries (Dear ImGui, Raylib) that re-run layout and widget construction every frame, Ignite UI mounts views once into flat Struct-of-Arrays pools. Updating a slider, progress fill, color, or theme mutates only the affected leaf with zero layout passes.
- **Scope-owned memory (`iui_scope_alloc`):** Every window, conditional branch (`IUI_SHOW`), and keyed list row (`IUI_FOR`) owns a reactive scope. Unmounting a view frees its nodes, signals, memos, event listeners, and `iui_scope_alloc` state in one sweep via 32-bit generational handles — no per-widget `free()` and no dangling callbacks.
- **One `.c` file to native Linux and freestanding WASM (Thin-Host law):** Write one `main()` with `iui_app_run()` and zero `#ifdef __wasm__` guards. Both Wayland+Vulkan and browser WebGPU/WebGL2 share one pure-C11 core for touch drag & inertial scroll momentum (`iui_input_touch_*`), physical-pixel fractional-DPI text parity, and universal portal-root containment.
- **Batteries included in plain C11:** Owned Flexbox, Flex-Wrap, and CSS Grid layout in `rem`; 40 retained widgets (including `IUI_PROSE` optically scaled inline code chips and proportional `IUI_TEXTAREA`); growable UTF-8 gap-buffer text/code editor; 100k-row virtualized list; OLED-calibrated grayscale typography (HarfBuzz + FreeType); custom GPU fragment shaders (`IUI_SHADER_CANVAS`); and built-in WCAG/overflow/portal auditing.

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
git clone https://github.com/stonebreak-labs/ignite-ui.git && cd ignite-ui
make -j all examples
./bin/ignite-ui-site       # Docs, Component Wiki, Examples & Live C11 Studio
./bin/ignite-ui-sysmon     # Native Linux /proc System Monitor (also: ./bin/ignite-ui-notes)
```

### Use `libigniteui` in Your Own C Project

```bash
# 1. Install headers, libigniteui.a, igniteui.pc, igni, and bundled skills
make install PREFIX="$HOME/.local"

# 2. Scaffold a standalone pure-C11 app (hello, dashboard, or editor)
igni init hello my-app && make -C my-app

# 3. Or compile a single .c file directly via pkg-config
PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig" \
  cc -std=c11 main.c $(pkg-config --static --cflags --libs igniteui) -o app
```

### Minimal Pure-C11 App (Native Linux & WebAssembly)

```c
#include <igniteui/igniteui.h>

typedef struct {
    iui_sig_f32_t level;
} app_t;

static void on_reset(iui_ev_t *ev, void *ud) {
    app_t *a = (app_t *)ud;
    /* Updates slider thumb and progress fill only: 0 layout passes */
    iui_set(ev->ctx, a->level, 0.50f);
}

static void on_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    app_t *a = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));
    a->level = iui_tsig_f32(ctx, 0.65f);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = {
                .fill = true,
                .align_x = IUI_CENTER,
                .align_y = IUI_CENTER,
                .pad = iui_pad_rem(1.5f),
            },
            .style = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_COL(&(iui_col_t){ .w = iui_rem(22.0f), .gap = iui_rem(0.75f) }) {
                IUI_SLIDER(&(iui_slider_t){
                    .label = "Target Level",
                    .value = a->level.sig,
                    .step = 0.05f,
                });
                IUI_PROGRESS_BAR(&(iui_progress_t){
                    .label = "Output",
                    .value = a->level.sig,
                    .tone = IUI_TONE_ACCENT,
                });
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Reset to 50%",
                    .variant = IUI_BTN_SOLID,
                    .on_click = on_reset,
                    .ud = a,
                });
            }
        }
    }
}

int main(int argc, char **argv) {
    iui_app_desc_t desc = {
        .title = "Ignite UI",
        .default_w = 480.0f,
        .default_h = 320.0f,
        .on_mount = on_mount,
    };
    return iui_app_run(&desc, argc, argv);
}
```

Additional repo build targets:

```bash
make -j release       # Stripped native Linux binaries (352 KB Hello, 1.2 MB Site)
make -j wasm          # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm)
make -j musl-tools    # Static zero-dependency CLI -> bin/musl/igni (354 KB)
```

<a id="ai-agents"></a>
## 🤖 Workbench-First Workflow & AI Coding Agents

Start by reading the 4 bundled engineering skills in `skills/`:
- **[ignite-ui-craft](skills/ignite-ui-craft/SKILL.md)** — `igni workbench`-first co-development, reactive signals, `rem` layout, portal containment, WCAG 2.2 AA+, OLED physical-pixel typography
- **[ignite-ui-components](skills/ignite-ui-components/SKILL.md)** — all 40 widgets (`IUI_PROSE`, `IUI_TEXTAREA`, custom shaders, keyboard contracts)
- **[ignite-ui-testing](skills/ignite-ui-testing/SKILL.md)** — zero-browser `igni` CLI loop (`verify --dpi`, native `touch-swipe`, `ctl`, Workbench review pins)
- **[ignite-ui-backends](skills/ignite-ui-backends/SKILL.md)** — Thin-Host law, `iui_backend_vtable_t`, GPU capability tiering, porting

All live studio, documentation, and verification commands ship inside one `354 KB` static C11 binary (`igni`) with machine-readable `--json` output — zero browser, zero Node, zero Playwright, and zero Python required.

### Workbench-First 3-Step Workflow

```bash
# 1. Start in live Workbench (< 2 ms .so hot-reloads, breakpoints, zoom, Inspector, review pins)
igni workbench --module build/flagship_site_mod.so --live
igni ctl --sock /tmp/ignite-workbench.sock comments --open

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
<summary>All 10 <code>igni</code> subcommands</summary>

| Command | Purpose |
| :--- | :--- |
| `igni workbench --module <mod.so> --live` | Sub-2 ms `.so` hot-reload studio with breakpoints, zoom, Dark/Light, Inspector & review pins |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone pure-C11 app with `Makefile` and lint/verify targets |
| `igni doc [list\|show\|search\|skills]` | Offline terminal docs for every widget, guide, and agent skill |
| `igni schema [--component\|--tokens\|--compact]` | RFC 8259 JSON catalog of all 40 widgets, theme tokens, and audit rules |
| `igni lint [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, core isolation) |
| `igni verify [--json] --bin <app> [--dpi ...] [--wasm <site_dir>]` | Parallel viewport × fractional DPI × font × theme matrix + pure-C11 Native-vs-Browser WASM parity gate (geometry, zoom-out DPR, PNG MAE, WebGL2/WebGPU/BiDi) |
| `igni audit --bin <app> [--explore] [--json]` | Headless audit, `0.0000%` Dark↔Light roundtrip, anti-flicker, stateful crawl |
| `igni ctl run --bin <app> --cmd '...'` | Zero-browser driver (pointer, native `touch-swipe`, keyboard, screenshots, PNG diffs) |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header, doc, skill, schema & mobile web-shell drift checks |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating skill and test proposals |

</details>

<a id="benchmarks"></a>
## 📊 Performance & Footprint

Measured on **AMD Ryzen 9 8940HX**, `gcc -O2`, Linux `x86_64` via `make update-benchmarks` (`8b42497`, `2026-12-22`).

| Metric | Measured | Notes |
| :--- | :---: | :--- |
| **100,000-Node SoA Mount** | `11.6 ms` | `25.6 MB` live RAM (`268.5 B/node`) |
| **Paint-Only Signal Update (100k tree)** | `41 ns` | `0` layout passes (`IUI_DIRTY_PAINT` only) |
| **Dirty-Subtree Layout (100k tree)** | `0.03 ms` | `3` nodes visited via intrinsic measure cache |
| **100,000-Row Virtualized Scroll** | `3.26 µs/frame` | `O(visible)`, `27` row scopes mounted |
| **Headless Core WASM** | `78 KB` (`31 KB` Br) | Freestanding `wasm32`, `-nostdlib` |
| **Hello App (WASM)** | `208 KB` (`83 KB` Br) | `115 KB` Br total incl. `ignite_host.js` + shaders |
| **Hello App (Native Linux)** | `352 KB` | Stripped Wayland + Vulkan + embedded SPIR-V |
| **Static `igni` CLI (`musl`)** | `354 KB` | All 10 dev, audit & test tools (`0` `.so` deps) |

Native Linux binaries dynamically link system Wayland, Vulkan, FreeType, HarfBuzz, Fontconfig, and xkbcommon; WebAssembly builds are freestanding (no Emscripten or libc runtime; browser shell + shaders add `32 KB` Brotli).

See [examples/flagship_site/site_benchmarks_data.h](examples/flagship_site/site_benchmarks_data.h) or the live [`#/benchmarks` view](https://ignite-ui.dev/#/benchmarks) for full toolkit comparisons (GPUI, Qt 6, Electron) and exact codebase line counts.

<a id="architecture-docs"></a>
## 🏗️ Architecture & Docs

- **`include/igniteui/core/` & `src/core/`:** Pure ISO C11 (`libigniteui_core.a`, zero OS/GPU/POSIX headers), verified under `gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, and freestanding `wasm32`.
- **`include/igniteui/backends/` & `src/backends/`:** Pluggable platform and GPU backends behind `iui_backend_vtable_t` (Linux Wayland + Vulkan, freestanding WASM WebGPU/WebGL2).
- **`shaders/`:** Linear-light 4× MSAA SDF, 2D vector, Dual Kawase frosted glass, and custom shader pipelines across SPIR-V, WGSL, and GLSL ES 3.00.
- **`tools/`:** Unified pure-C11 `igni` CLI (`bin/igni` and static `bin/musl/igni`) plus `gen_benchmarks` (`make update-benchmarks`).
- **`examples/`, `tests/` & `skills/`:** Dogfooded Flagship Site, Linux System Monitor, Desktop Notes, Hello, pure-C11 test suites (`make check`), and 4 AI agent skills.

**Documentation:** [Architecture Spec](docs/architecture-v1.md) · [Design System](DESIGN-SYSTEM.md) · [Backend Porting Guide](BACKEND-GUIDE.md) · [Roadmap](ROADMAP.md) · [Engineering Invariants](AGENTS.md)

## 📄 License

MIT License. Copyright © 2026 Stonebreak Labs. See [LICENSE](LICENSE).
