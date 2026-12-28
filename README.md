<div align="center">

# 🔥 Igni

**A pure ISO C11 retained UI library for native Linux (Wayland + Vulkan) and freestanding WebAssembly (WebGPU / WebGL2).**  
SolidJS-style fine-grained signals, scope-owned memory, Flexbox & CSS Grid, and 4× MSAA GPU rendering — in kilobytes, with zero runtime VMs or JS bundlers.

*By [Stonebreak Labs](https://github.com/stonebreak-labs)*

[![ISO C11](https://img.shields.io/badge/ISO_C11-pure_core-00a3d9?style=flat-square)](#architecture-docs)
[![Platforms](https://img.shields.io/badge/Wayland%2BVulkan_%7C_WebGPU_%7C_WebGL2-272a2f?style=flat-square)](BACKEND-GUIDE.md)
[![Version](https://img.shields.io/badge/v0.5.0-191c21?style=flat-square)](ROADMAP.md)
[![License](https://img.shields.io/badge/MIT-2ea043?style=flat-square)](LICENSE)

**[⚡ Live WASM Demo & Studio →](https://igni.stonebreak.dev/)** · **[Quick Start](#quick-start)** · **[Benchmarks](#benchmarks)** · **[AI Agent Skills](#ai-agents)** · **[Docs](#architecture-docs)**

<img src="docs/assets/studio-dark.png" alt="Igni Live C11 Studio showing declarative IG_MOUNT pure ISO C11 code on the left, live native Display and Renderer Settings preview on the right, and a passing WCAG 2.2 AA audit bar underneath" width="100%" />

*Live C11 Studio compiling pure C11 natively via local `.so` (<100 ms) — and identically in the browser via lazy-loaded `cc.wasm` (`88 KB` Brotli, `0 KB` fetched until **Compile & Run**).*

</div>

| ![Igni standalone native desktop Notes app rendered in Stonebreak Dark showing a searchable 5-note sidebar, active file-backed UTF-8 gap-buffer editor, toolbar, and live word count footer](docs/assets/notes-dark.png) | ![Igni Sliders and Progress Meters rendered in Stonebreak Light showing horizontal slider, vertical slider, progress bars, and 4x MSAA vector progress ring synced to one f32 signal](docs/assets/widgets-light.png) |
| :---: | :---: |
| **Standalone Native Desktop Notes (`./bin/igni-notes`)** | **Live Controls in Stonebreak Light (`#/components/sliders`)** |
| File-backed UTF-8 gap-buffer editor, sidebar search & `Ctrl+K` palette | Horizontal/vertical sliders, bars & vector ring synced to one signal |

## 🖥️ Platform Support & `v0.5.0` Status

- **Works today:** Linux desktop (Wayland + Vulkan 1.1+, including `wlr-layer-shell-unstable-v1`, `ext-session-lock-v1`, `wl_output` v4 hotplug, `fit_content_h`/`fit_content_w` auto-sizing popouts, vblank-locked `wl_surface.frame` pacing, `zwp_text_input_v3` IME, and opt-in premultiplied transparent swapchains) and modern browsers (freestanding WebAssembly + WebGPU with automatic WebGL2 fallback).
- **New in `v0.5.0`:**
  - **Declarative Craft, Custom Components, Keymaps, Motion & Collections:** Flattened `BOX` specs (`0` `.layout`/`.style` nesting), first-class custom `COMPONENT`/`CALL_COMPONENT` & slotted `CONTAINER`/`CALL_CONTAINER` builders (`0` `_ig_ctx` leaks via `VIEW(ctx)`, returning `ig_node_t` with explicit `ig_node_*` decorators & `IG_*_CONST` `.rodata` initializers), declarative `.pos` (`IG_POS_STICKY` pinned scroll headers) / `.inset` / `.aspect_ratio` / `.interactive` / `.show_on_parent_hover` / `.menu_items`, scope-owned `ig_keymap_t` command registry, built-in 144 Hz spring & FLIP transitions, stack-first `ig_sig_fmt` / `ig_tsig_fmt`, 1-line persistent `ig_psig_*`, `IG_FOR_SLICE` + `ig_selection_t` multi-selection, and 100k-card 2D `IG_VGRID`.
  - **Component, Vector & 2D Canvas Ergonomics:** `IG_SLIDER_SLIM` + `.buffered_sig` + user-only `.on_input`/`.on_commit`, 70 built-in 24×24 icons (`IG_STROKE_VIEWBOX` optical hairline floor) + `IG_BTN_CIRCLE` + custom `.on_paint_vec`, `IG_LIST_ITEM`, `IG_INLINE_EDIT`, 64-bit keyed custom-row `IG_DND_LIST` (`Alt+Up`/`Alt+Down`), immediate-inside-retained `IG_CANVAS_2D` + `ig_viewport_2d_t` pan/zoom camera, and dual-texture `u_image` + `u_image_b` custom shaders.
  - **Editorial Typography, Auto LCD/OLED Subpixel, Color Emoji, Wayland IME & Desktop Pacing:** Spacing-locked 4-phase vertical-hinted typography with automatic per-monitor Wayland 3× LCD RGB/BGR subpixel (`dualSrcBlend`) & OLED `0 LSB` grayscale (`ig_theme_set_subpixel_policy`), `IG_ALIGN_BASELINE`, OpenType `.tabular_nums`, `.letter_spacing_em`, `.weight`, opt-in `IG_ARC_TEXT` (`ARC_TEXT`), HarfBuzz multi-font script fallback & RGBA8 Color Emoji atlas, Wayland `zwp_text_input_v3` IME caret anchoring, vblank-locked `wl_surface.frame` pacing, `fit_content_h`/`fit_content_w` auto-sizing popouts, discrete `axis_value120` (`ev->wheel_steps` + `ig_gesture.h`), `IG_KEY_CHAR`, `ev->click_count`, `IG_EV_POINTER_CANCEL`, and opt-in `ig_asset_load.h` SVG + Fontconfig PUA loader.
  - **TOON-First 15-Command Agent CLI, Static C11 Analysis & Dynamic Motion Gates:** Compact TOON output by default across all 15 commands (`--json` lossless opt-in), `< 3 ms` batched C11 struct/enum/callback lookup in `igni doc`, real pure-C11 static analysis in `igni index` (`map`, `outline`, `find`, semantic `refs`, direct+callback `callers`/`callees`, reactive `signals`, transitive `includes`), zero-config `#include "..."` multi-TU `igni build`, `<igni/short.h>` default + 5 production blueprints (`igni init --blueprint <ide-inspector|media-shader|utility-popout|data-saas|ai-workstation>`), `on_unmount`/`on_destroy` + `--bare` / `--detach` `igni workbench`, multi-app/popover-scoped command palettes & jump hints, `.so`-native `igni check` (auto-discovered `refs/<app>`, `--backdrop <png>`, always-on `contact_sheet.png`, `1152 ms` live-tick remount/click-cancelled gate, `--ref` 3-column visual diff, rendered-pixel shader/vector contrast audit), `.frosted` translucent overlays, anti-off-road `igni lint`, and `igni doctor --wasm <site_dir>` web-shell diagnostics.
- **Previously in `v0.4.1`:** Core wrapped-text prewrap cache, `O(log N)` hover URL truncation, lazy browser host JS split (`igni_webgpu.js` / `igni_webgl2.js` / `igni_web_os.js`), zero-flash WASM chunks, and Wayland `ext-session-lock-v1` multi-output session lock.
- **Previously in `v0.4.0`:** GPU image pipeline & external surfaces (`IG_IMAGE`, `DMA-BUF`/`VkImage`/`GPUExternalTexture`), native OS plumbing & browser ergonomics, reactive `IG_TABLE` & 100k-row `IG_DATA_GRID`, pure-C11 AI/Agent primitives, unified 15-command `igni` CLI, and Guided Workbench Studio (`#/studio`).
- **Previously in `v0.3.x`:** Wayland `wlr-layer-shell-unstable-v1` + transparent windows, core `Ctrl+F` Find bar (`ig_win_find()`), browser ARIA/clipboard/link ergonomics, single-source GLSL 450 `igni shader`, declarative `IG_ROUTER`, Workbench A/B Review, and multi-route `igni verify --wasm`.
- **Next up (`v0.6.0+ / 1.0`):** Native Windows (Win32 + Vulkan/D3D12), macOS (Cocoa + Metal), and OS screen-reader bridges (AT-SPI2 / UIA / NSAccessibility). See [ROADMAP.md](ROADMAP.md).

## ⚡ What Makes It Different

- **Fine-grained retained signals instead of per-frame rebuilds:** Unlike immediate-mode libraries (Dear ImGui, Raylib) that re-run layout and widget construction every frame, Igni mounts views once into flat Struct-of-Arrays pools. Updating a slider, progress fill, color, or theme mutates only the affected leaf with zero layout passes.
- **Scope-owned memory (`STATE` / `ig_scope_alloc`):** Every window, conditional branch (`SHOW`), and keyed list row (`FOR`) owns a reactive scope. Unmounting a view frees its nodes, signals, memos, event listeners, and scope-allocated state in one sweep via 32-bit generational handles — no per-widget `free()` and no dangling callbacks.
- **One `.c` file to native Linux and freestanding WASM (Thin-Host law):** Write one `main()` with `APP_MAIN(...)` / `ig_app_run()` and zero `#ifdef __wasm__` guards. Both Wayland+Vulkan and browser WebGPU/WebGL2 share one pure-C11 core for touch drag & inertial scroll momentum (`ig_input_touch_*`), physical-pixel fractional-DPI text parity, and universal portal-root containment.
- **Batteries included in plain C11:** Owned Flexbox, Flex-Wrap, CSS Grid, baseline alignment, and sticky headers in `rem`; 66 retained widgets and 70 built-in 24×24 vector icons (spanning controls, forms, virtualized 100k grids, 2D canvas with pan/zoom, curved text, rich inline code chips, declarative routing, custom shaders, AI chat, and declarative `RESOURCE_VIEW`) alongside SolidJS-style keyed `ig_list_store_t` (`FOR_STORE`), `MEMO_*` combinators, direct JSON-to-signal `ig_sig_sync_*`, scope-owned `ACTION` optimistic mutations, `ig_channel_t` wire channels with recorded-trace chaos replay, zero-alloc `ig_json.h` slice parsing, `ig_smooth.h` continuous-time smoothing, growable UTF-8 gap-buffer editing, spacing-locked 4-phase LCD/OLED typography with multi-font fallback & Color Emoji, and built-in WCAG/overflow/portal auditing.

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
make all              # Zero-dep pure-C11 parallel build.c driver (or `make dev` for ~0.6s incremental loop)
./bin/igni-site       # Docs, Component Wiki, Examples & Live C11 Studio
./bin/igni-sysmon     # Native Linux /proc System Monitor (also: ./bin/igni-notes)
```

### Use `libigni` in Your Own C Project

```bash
# 1. Install headers, libigni.a, igni.pc, igni, and bundled skills
make install PREFIX="$HOME/.local"

# 2. Scaffold, build (< 1s -O0), run, and verify a pure-C11 app via `igni`
igni init my-app             # or: igni init my-app --blueprint ide-inspector
igni run my-app              # Native Wayland+Vulkan (or: igni run my-app --wasm)
igni workbench my-app --live # Zero-config < 2 ms .so hot-reload studio (or: --detach / --bare)
igni check my-app --stress-text --screenshots-dir /tmp/chk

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
        BOX(.fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
            .pad = pad_rem(1.5f), .bg_tok = IG_TOK_SURFACE_BASE) {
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
make release          # Stripped native Linux binaries (353 KB Hello, 1.56 MB Site)
make wasm             # Freestanding clang --target=wasm32 -nostdlib (no Emscripten, no npm)
make musl-tools       # Static zero-dependency CLI -> bin/musl/igni (674 KB)
```

<a id="ai-agents"></a>
## 🤖 15-Command Pure-C11 CLI & AI Agent Loop

Start by reading the 5 bundled engineering skills in `skills/`:
- **[igni-craft](skills/igni-craft/SKILL.md)** — Golden 3-command agent loop (`index -> build -> check`), `igni workbench`-first live dev, clean-code hygiene (`--strict-hygiene`), reactive signals, `rem` layout, portal containment, WCAG 2.2 AA+, spacing-locked 4-phase LCD/OLED physical-pixel typography
- **[igni-components](skills/igni-components/SKILL.md)** — all 66 widgets and 70 icons (including keyed `FOR_STORE` list stores, `MEMO_*` combinators, declarative `RESOURCE_VIEW`, scope-owned `ACTION` mutations, `ig_channel_t`, `ig_json.h`, `ig_smooth.h`, curved text, virtualized grids, 2D canvas, auto WASM chunks, live shaders, and AI chat contracts)
- **[igni-shaders](skills/igni-shaders/SKILL.md)** — single-source GLSL 450 shaders (`igni shader`), portable ABI (`SH001..SH011`), `ig_smooth.h` monotonic phase integration, linear-light craft, DRS & GPU tiering
- **[igni-testing](skills/igni-testing/SKILL.md)** — one-command `igni check --stress-text` + Contact-Sheet PNG, `--strict-hygiene`, `verify --dpi`, native `touch-swipe`, `ctl`, Workbench review pins & A/B review, WASM chunk checks
- **[igni-backends](skills/igni-backends/SKILL.md)** — Thin-Host law, `ig_backend_vtable_t`, GPU capability tiering, porting

All 15 indexing, build, live studio, shader compiler, documentation, and verification commands ship inside one unified pure-C11 binary (`bin/igni`, with 14 headless commands in the `674 KB` static zero-dependency `bin/musl/igni` for CI; `workbench` is native Wayland+Vulkan) with compact TOON output by default and lossless `--json` opt-in — zero browser, zero Node, zero Playwright, and zero Python required.

### Golden 3-Command Agent Loop

```bash
# 1. Orient with real pure-C11 static analysis (TOON default; add --json for lossless JSON)
igni index examples/my-app
igni index refs .portal_root examples/my-app       # semantic def/proto/call/callback/field refs
igni index callers on_submit examples/my-app       # direct + callback call graph (also `callees`, `signals`, `includes`)
igni doc ig_box_t ig_button_t                      # batched < 3 ms C11 struct/enum/callback lookup

# 2. Build (< 1 s -O0, auto multi-TU + shaders/*.frag + WASM chunks/*.c) & hot-reload live
igni build examples/my-app --mod
igni build examples/my-app --wasm
igni workbench examples/my-app --live     # or: --detach / --bare for frameless popouts

# 3. Verify in 1 shot + inspect 1 labeled contact_sheet.png (.so-native, auto-discovers refs/<app>)
#    Chains build + lint (--strict-hygiene) + verify (--stress-text) + live-tick stability + audit --explore
igni check examples/my-app --stress-text --screenshots-dir /tmp/chk
```

<details>
<summary>All 15 <code>igni</code> subcommands</summary>

| Command | Purpose |
| :--- | :--- |
| `igni index [outline\|find\|refs\|callers\|callees\|signals\|includes]` | Pure-C11 static analysis: map, file outline, semantic cross-refs, direct+callback call graph, reactive signal dataflow & transitive `#include` graph |
| `igni init <dir> [--blueprint <name>\|--template <name>]` | Scaffold a standalone `<igni/short.h>` app (or 5 production blueprints: `ide-inspector`, `media-shader`, `utility-popout`, `data-saas`, `ai-workstation`) |
| `igni build [path] [--release\|--mod\|--wasm]` | Fast `-O0` native, release, `.so` Workbench module, or auto-chunked freestanding WASM builder |
| `igni run [path] [--release\|--wasm]` | Incrementally build and launch a native app directly or serve `--wasm` on localhost |
| `igni workbench <app> [--live\|--detach]` | Zero-config `< 2 ms` `.so` & live GLSL 450 hot-reload studio with non-blocking `--detach --json`, breakpoints, zoom, Inspector, pins & A/B review |
| `igni check <app> [--stress-text] [--ref <png>]` | One-command gate: `build` + anti-off-road `lint --strict-hygiene` + `verify --stress-text` + `1152 ms` live-tick remount gate + rendered-pixel shader/vector audit + `audit --explore` + `--ref` 3-column diff + single `contact_sheet.png` |
| `igni lint [--strict-hygiene] [--json] <files...>` | Token-aware C11 linter (`rem` sizing, tokens, `.a11y_label`, anti-off-road rules `RAW_BOX_SLIDER`/`VECTOR_RAW_PX_STROKE`/`MANUAL_HOVER_BOILERPLATE`/`COARSE_REACTIVE_SLOT`, file/function size caps, `DYNAMIC_TEXT_UNBOUNDED`, core isolation) |
| `igni verify [--stress-text] --bin <app> [--dpi ...] [--wasm <site_dir>]` | Parallel viewport × fractional DPI × font × theme × hostile dynamic-text matrix + Native-vs-Browser WASM parity |
| `igni audit --bin <app> [--explore] [--screenshots-dir <dir>]` | Headless audit, `0.0000%` Dark↔Light roundtrip, anti-flicker, stateful crawl with opened-overlay capture & semantic defect paths |
| `igni ctl run --bin <app> --cmd '...'` | Zero-browser driver (pointer, native `touch-swipe`, keyboard, screenshots, PNG diffs) |
| `igni doc [list\|api\|show\|search\|skills]` | Offline `< 2 ms` terminal docs for all 66 widgets, 5 blueprints, API symbols, guides, and 5 agent skills |
| `igni doctor [--wasm <site_dir>] [--json]` | Local toolchain diagnostics and app web-shell (`100dvh`, `visualViewport`) & WASM chunk health checks |
| `igni schema [--component\|--tokens\|--cli\|--compact]` | RFC 8259 JSON catalog of all 66 widgets, theme tokens, CLI tools, and audit rules |
| `igni shader <init\|check\|compile>` | Single-source GLSL 450 linter, WGSL/WebGL2/SPIR-V transpiler & DEFLATE header packer |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating skill and test proposals |

</details>

<a id="benchmarks"></a>
## 📊 Performance & Footprint

Measured on **AMD Ryzen 9 8940HX**, Clang `-O3 -flto` release engine, Linux `x86_64` via `make update-benchmarks` (`v0.5.0`, `2026-12-28`).

| Metric | Measured | Notes |
| :--- | :---: | :--- |
| **100,000-Node SoA Mount** | `11.8 ms` | `25.6 MB` live RAM (`268.5 B/node`) |
| **Full 100,000-Node Layout Solve** | `3.0 ms` | Flexbox, Wrap, CSS Grid & intrinsic caches |
| **Paint-Only Signal Update (100k tree)** | `26 ns` | `0` layout passes (`IG_DIRTY_PAINT` only) |
| **Dirty-Subtree Layout (100k tree)** | `0.03 ms` | `3` nodes visited via intrinsic measure cache |
| **100,000-Row Virtualized Scroll** | `3.30 µs/frame` | `O(visible)`, `27` row scopes mounted |
| **Render Plan Compile (243 nodes)** | `7.1 µs` | Cached vectors & layout-time text prewrap |
| **Headless Core WASM** | `69 KB` (`30 KB` Br) | Freestanding `wasm32`, `-nostdlib` + `wasm-opt` |
| **Hello App (WASM)** | `208 KB` (`96 KB` gz) | Freestanding `wasm32` (lazy WebGPU host JS + shaders) |
| **Minimal App / Hello (Native Linux)** | `289 KB` / `353 KB` | Stripped FatLTO `libigni_release.a` + Wayland + Vulkan (`354 KB` consumer `--release`) |
| **Static `igni` CLI (`musl`)** | `674 KB` | All 14 headless static-analysis, build, run, check, dev, shader, audit & test tools (`0` `.so` deps; native `bin/igni` adds `workbench` for 15) |

Native Linux binaries dynamically link system Wayland, Vulkan, FreeType, HarfBuzz, Fontconfig, and xkbcommon; WebAssembly builds are freestanding (no Emscripten or libc runtime; browser host JS + shaders add `48 KB` Brotli on WebGPU or `36 KB` Br JS on WebGL2, with `igni_web_os.js` lazy-loaded on demand).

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
