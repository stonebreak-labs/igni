<div align="center">

# 🔥 Igni

**A pure ISO C11 retained UI library for native Linux (Wayland + Vulkan) and freestanding WebAssembly (WebGPU / WebGL2).**  
SolidJS-style fine-grained signals, scope-owned memory, Flexbox & CSS Grid, and 4× MSAA GPU rendering — in kilobytes, with zero runtime VMs or JS bundlers.

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![ISO C11](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture-docs)
[![Platforms](https://img.shields.io/badge/Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Version](https://img.shields.io/badge/v0.4.1-191c21?style=flat-square)](ROADMAP.md)
[![License](https://img.shields.io/badge/MIT-2ea043?style=flat-square)](LICENSE)

**[⚡ Live WASM Demo & Studio →](https://igni.stonebreak.dev/)** · **[Quick Start](#quick-start)** · **[Benchmarks](#benchmarks)** · **[AI Agent Skills](#ai-agents)** · **[Docs](#architecture-docs)**

<img src="docs/assets/studio-dark.png" alt="Igni Live C11 Studio showing declarative IG_MOUNT pure ISO C11 code on the left, live native Display and Renderer Settings preview on the right, and a passing WCAG 2.2 AA audit bar underneath" width="100%" />

*Live C11 Studio compiling pure C11 natively via local `.so` (<100 ms) — and identically in the browser via lazy-loaded `cc.wasm` (`88 KB` Brotli, `0 KB` fetched until **Compile & Run**).*

</div>

| ![Igni standalone native desktop Notes app rendered in Stonebreak Dark showing a searchable 5-note sidebar, active file-backed UTF-8 gap-buffer editor, toolbar, and live word count footer](docs/assets/notes-dark.png) | ![Igni Sliders and Progress Meters rendered in Stonebreak Light showing horizontal slider, vertical slider, progress bars, and 4x MSAA vector progress ring synced to one f32 signal](docs/assets/widgets-light.png) |
| :---: | :---: |
| **Standalone Native Desktop Notes (`./bin/igni-notes`)** | **Live Controls in Stonebreak Light (`#/components/sliders`)** |
| File-backed UTF-8 gap-buffer editor, sidebar search & `Ctrl+K` palette | Horizontal/vertical sliders, bars & vector ring synced to one signal |

## 🖥️ Platform Support & `v0.4.1` Status

- **Works today:** Linux desktop (Wayland + Vulkan 1.1+, including optional `wlr-layer-shell-unstable-v1`, `ext-session-lock-v1`, `wl_output` v4 hotplug, and opt-in premultiplied transparent swapchains) and modern browsers (freestanding WebAssembly + WebGPU with automatic WebGL2 fallback).
- **New in `v0.4.1`:**
  - **Core & Browser Runtime Performance Hardening:** Layout-time wrapped-text prewrap cache skipping per-frame line scanning on scroll frames, `O(log N)` hover URL truncation, touch scroll container latching & queued per-frame touch samples, WASM C-side text width caching, word-level browser `GlyphAtlas` with tight dirty-box uploads, non-blocking custom shader compilation (`KHR_parallel_shader_compile` + `createRenderPipelineAsync`), partial-region WebGL2 MSAA resolve/tile invalidation with a rolling GPU watchdog, and active-touch/scroll-settled ARIA bridge synchronization.
  - **Lazy Browser Host Split & Zero-Flash Mobile Navigation:** Structurally split the browser runtime into `igni_host.js` + lazy-loaded `igni_webgpu.js` / `igni_webgl2.js` / `igni_web_os.js` (zero unused backend or OS glue fetched on initial load), paired with hybrid mobile route preloading (`ig_router_chunk_at`) and synchronous zero-flash WASM chunk instantiation.
  - **Native Linux Wayland & Vulkan Hardening:** Added `ext-session-lock-v1` multi-output session lock surface role with live output hotplug, guarded Vulkan mid-frame glyph atlas wipes, and collapsed startup `gsettings` font/theme probes into a single fork.
- **Previously in `v0.4.0`:** GPU image pipeline & external surfaces (`IG_IMAGE`, `DMA-BUF`/`VkImage`/`GPUExternalTexture`), native OS plumbing & browser ergonomics (file dialogs, drag-and-drop, SSD/CSD chrome, notifications, tray, persistent prefs, cross-paragraph selection, IME, `@media print`, `#/route#anchor`), reactive `IG_TABLE` & 100k-row `IG_DATA_GRID`, 59 retained components including pure-C11 AI/Agent primitives, unified 15-command `igni` CLI (`index`, `build`, `run`, `check --stress-text`), Guided Workbench Studio (`#/studio`), and 8 zero-bundler lazy WASM route chunks.
- **Previously in `v0.3.x`:** Wayland `wlr-layer-shell-unstable-v1` + transparent windows, core `Ctrl+F` Find bar (`ig_win_find()`), browser ARIA/clipboard/link ergonomics, single-source GLSL 450 `igni shader`, declarative `IG_ROUTER`, Workbench A/B Review, and multi-route `igni verify --wasm`.
- **Next up (`v0.5.0` — Active Focus):** Zero-boilerplate declarative pseudo-states/sticky headers/keymap/FLIP motion, media-ready slim sliders, ~64 vector icons + `IG_STROKE_VIEWBOX`, `LIST_ITEM`/`INLINE_EDIT`, custom-row `DND_LIST`, `CANVAS_2D` + pan/zoom, `VGRID` + keyed collection & persistent signals, OLED `1.0×`/`1.25×` text clarity + baseline alignment + `tabular_nums` + Color Emoji + Wayland IME, vblank-locked shader pacing + content-fit popouts, and `igni check` live-tick motion gates + `--ref` visual diffs + `<igni/short.h>` blueprints; followed in `v0.6.0+ / 1.0` by native Windows (Win32 + Vulkan/D3D12), macOS (Cocoa + Metal), and OS screen-reader bridges (AT-SPI2 / UIA / NSAccessibility). See [ROADMAP.md](ROADMAP.md).

## ⚡ What Makes It Different

- **Fine-grained retained signals instead of per-frame rebuilds:** Unlike immediate-mode libraries (Dear ImGui, Raylib) that re-run layout and widget construction every frame, Igni mounts views once into flat Struct-of-Arrays pools. Updating a slider, progress fill, color, or theme mutates only the affected leaf with zero layout passes.
- **Scope-owned memory (`STATE` / `ig_scope_alloc`):** Every window, conditional branch (`SHOW`), and keyed list row (`FOR`) owns a reactive scope. Unmounting a view frees its nodes, signals, memos, event listeners, and scope-allocated state in one sweep via 32-bit generational handles — no per-widget `free()` and no dangling callbacks.
- **One `.c` file to native Linux and freestanding WASM (Thin-Host law):** Write one `main()` with `APP_MAIN(...)` / `ig_app_run()` and zero `#ifdef __wasm__` guards. Both Wayland+Vulkan and browser WebGPU/WebGL2 share one pure-C11 core for touch drag & inertial scroll momentum (`ig_input_touch_*`), physical-pixel fractional-DPI text parity, and universal portal-root containment.
- **Batteries included in plain C11:** Owned Flexbox, Flex-Wrap, CSS Grid, and `IG_POS_STICKY` layout in `rem`; 63 retained widgets and 65 built-in 24×24 vector icons (including `LIST_ITEM`, `INLINE_EDIT`, 2D virtualized `VGRID`, immediate-inside-retained `CANVAS_2D` + pan/zoom, `IG_SLIDER_SLIM`, `IG_BTN_CIRCLE`, custom-row `DND_LIST`, virtualized 100k-row `DATA_GRID`, `COMBOBOX`, `DATE_PICKER`, `COLOR_PICKER`, `MENU_BAR`, `IMAGE`, `CHART`, `PROSE` optically scaled inline code chips, proportional `TEXTAREA`, declarative `ROUTER`, live `SHADER_PLAYGROUND`, and pure-C11 AI/Agent chat & tool-step widgets); growable UTF-8 gap-buffer text/code editor; 100k-row virtualized list; OLED-calibrated grayscale typography (HarfBuzz + FreeType); single/dual-texture custom GPU fragment shaders (`SHADER_CANVAS`); and built-in WCAG/overflow/portal auditing.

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

# 2. Scaffold, build (< 1s -O0), run, and verify a pure-C11 app via `igni`
igni init hello my-app
igni run my-app              # Native Wayland+Vulkan (or: igni run my-app --wasm)
igni workbench my-app --live # Zero-config sub-second .so hot-reload studio
igni check my-app --stress-text --screenshots-dir /tmp/chk --json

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
make -j release       # Stripped native Linux binaries (358 KB Hello, 1.5 MB Site)
make -j wasm          # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm)
make -j musl-tools    # Static zero-dependency CLI -> bin/musl/igni (562 KB)
```

<a id="ai-agents"></a>
## 🤖 15-Command Pure-C11 CLI & AI Agent Loop

Start by reading the 5 bundled engineering skills in `skills/`:
- **[igni-craft](skills/igni-craft/SKILL.md)** — Golden 3-command agent loop (`index -> build -> check`), `igni workbench`-first live dev, clean-code hygiene (`--strict-hygiene`), reactive signals, `rem` layout, portal containment, WCAG 2.2 AA+, OLED physical-pixel typography
- **[igni-components](skills/igni-components/SKILL.md)** — all 63 widgets & 65 icons (`LIST_ITEM`, `INLINE_EDIT`, `VGRID`, `CANVAS_2D`, `IG_SLIDER_SLIM`, `IG_BTN_CIRCLE`, custom-row `DND_LIST`, `FOR_SLICE`, `ig_selection_t`, `ig_keymap_t`, `.max_lines` clamp + auto-tooltip, `PROSE`, `TEXTAREA`, `ROUTER` + auto WASM chunks, `SHADER_PLAYGROUND`, AI/Agent chat primitives, keyboard contracts)
- **[igni-shaders](skills/igni-shaders/SKILL.md)** — single-source GLSL 450 shaders (`igni shader`), portable ABI (`SH001..SH010`), linear-light craft, DRS & GPU tiering
- **[igni-testing](skills/igni-testing/SKILL.md)** — one-command `igni check --stress-text` + Contact-Sheet PNG, `--strict-hygiene`, `verify --dpi`, native `touch-swipe`, `ctl`, Workbench review pins & A/B review, WASM chunk checks
- **[igni-backends](skills/igni-backends/SKILL.md)** — Thin-Host law, `ig_backend_vtable_t`, GPU capability tiering, porting

All 15 indexing, build, live studio, shader compiler, documentation, and verification commands ship inside one unified pure-C11 binary (`bin/igni`, with 14 headless commands in the `562 KB` static zero-dependency `bin/musl/igni` for CI; `workbench` is native Wayland+Vulkan) with machine-readable `--json` output — zero browser, zero Node, zero Playwright, and zero Python required.

### Golden 3-Command Agent Loop

```bash
# 1. Orient in < 15 ms (~700–3k tokens — no blind grep or file pagination)
igni index examples/my-app --json
igni index outline examples/my-app/main.c --json
igni index find "Settings" examples/my-app --json

# 2. Build (< 1 s -O0) & hot-reload live in Workbench (auto shaders/*.frag & WASM chunks/*.c)
igni build examples/my-app --mod
igni build examples/my-app --wasm
igni workbench examples/my-app --live

# 3. Verify in 1 shot + inspect 1 labeled contact_sheet.png
#    Chains build + lint (--strict-hygiene) + verify (--stress-text) + audit --explore (all overlays)
igni check examples/my-app --stress-text --screenshots-dir /tmp/chk --json
```

<details>
<summary>All 15 <code>igni</code> subcommands</summary>

| Command | Purpose |
| :--- | :--- |
| `igni index [outline <file>\|find <q>] [dir] [--json]` | Sub-15 ms pure-C11 codebase map, file outline, route, shader & UI-label lookup |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone pure-C11 app ready for `igni build`, `igni run`, and `igni check` |
| `igni build [path] [--release\|--mod\|--wasm]` | Fast `-O0` native, release, `.so` Workbench module, or auto-chunked freestanding WASM builder |
| `igni run [path] [--release\|--wasm]` | Incrementally build and launch a native app directly or serve `--wasm` on localhost |
| `igni workbench <app> --live` | Zero-config `< 2 ms` `.so` & live GLSL 450 hot-reload studio with breakpoints, zoom, Inspector, pins & A/B review |
| `igni check <app> [--stress-text] [--screenshots-dir <dir>]` | One-command gate: `build` + `lint --strict-hygiene` + `verify --stress-text` + `audit --explore` + single `contact_sheet.png` |
| `igni lint [--strict-hygiene] [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, file/function size caps, `DYNAMIC_TEXT_UNBOUNDED`, core isolation) |
| `igni verify [--stress-text] --bin <app> [--dpi ...] [--wasm <site_dir>]` | Parallel viewport × fractional DPI × font × theme × hostile dynamic-text matrix + Native-vs-Browser WASM parity |
| `igni audit --bin <app> [--explore] [--screenshots-dir <dir>]` | Headless audit, `0.0000%` Dark↔Light roundtrip, anti-flicker, stateful crawl with opened-overlay capture & semantic defect paths |
| `igni ctl run --bin <app> --cmd '...'` | Zero-browser driver (pointer, native `touch-swipe`, keyboard, screenshots, PNG diffs) |
| `igni doc [list\|api\|show\|search\|skills]` | Offline `< 2 ms` terminal docs for all 63 widgets, API symbols, guides, and 5 agent skills |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header, doc, skill, schema, web-shell & WASM chunk drift checks |
| `igni schema [--component\|--tokens\|--cli\|--compact]` | RFC 8259 JSON catalog of all 63 widgets, theme tokens, CLI tools, and audit rules |
| `igni shader <init\|check\|compile>` | Single-source GLSL 450 linter, WGSL/WebGL2/SPIR-V transpiler & DEFLATE header packer |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating skill and test proposals |

</details>

<a id="benchmarks"></a>
## 📊 Performance & Footprint

Measured on **AMD Ryzen 9 8940HX**, `gcc -O2`, Linux `x86_64` via `make update-benchmarks` (`a75d18c`, `2026-12-24`).

| Metric | Measured | Notes |
| :--- | :---: | :--- |
| **100,000-Node SoA Mount** | `12.4 ms` | `25.6 MB` live RAM (`268.5 B/node`) |
| **Paint-Only Signal Update (100k tree)** | `43 ns` | `0` layout passes (`IG_DIRTY_PAINT` only) |
| **Dirty-Subtree Layout (100k tree)** | `0.03 ms` | `3` nodes visited via intrinsic measure cache |
| **100,000-Row Virtualized Scroll** | `3.89 µs/frame` | `O(visible)`, `27` row scopes mounted |
| **Render Plan Compile (243 nodes)** | `7.6 µs` | Cached vectors & layout-time text prewrap |
| **Headless Core WASM** | `72 KB` (`30 KB` Br) | Freestanding `wasm32`, `-nostdlib` |
| **Hello App (WASM)** | `236 KB` (`98 KB` Br) | `143 KB` Br total incl. lazy WebGPU host JS (`38 KB` Br) + shaders |
| **Hello App (Native Linux)** | `358 KB` | Stripped Wayland + Vulkan + embedded SPIR-V |
| **Static `igni` CLI (`musl`)** | `562 KB` | All 14 headless index, build, run, check, dev, shader, audit & test tools (`0` `.so` deps; native `bin/igni` adds `workbench` for 15) |

Native Linux binaries dynamically link system Wayland, Vulkan, FreeType, HarfBuzz, Fontconfig, and xkbcommon; WebAssembly builds are freestanding (no Emscripten or libc runtime; browser host JS + shaders add `45 KB` Brotli on WebGPU or `36 KB` Br JS on WebGL2, with `igni_web_os.js` lazy-loaded on demand).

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
