# Ignite UI (`libigniteui`) `v0.1.0`

**Native & web UI that compiles in milliseconds and ships in kilobytes.** — Stonebreak Labs

What if one tiny C11 library replaced your UI framework, bundler, Electron, Storybook, and Playwright—and actually felt faster to build with? Ignite UI ships reactive components, Flexbox & CSS Grid, a cohesive design system, hot-reload, live UI automation, and automatic WCAG 2.2 AA compliance in pure ISO C11—compiling the exact same `.c` file to **native Linux (`313 KB` Hello, Wayland + Vulkan)** and **browser WebAssembly** (`WebGPU` with automatic `WebGL2` fallback), with zero templating languages, zero code generators, and zero Python in any build or test.

> **Measured today (`v0.1.0`):** `313 KB` native Linux Hello · `0.20 ms` CPU frame prep · `0` real `axe-core` violations across 21 browser routes · `0` stateful explorer defects across all apps · `~123 KB` gzipped zero-server in-browser C11 Studio (`cc.wasm` Web Worker).

## Quick Look

```c
#include <igniteui/igniteui.h>

typedef struct {
    iui_sig_i32_t clicks;
    iui_sig_str_t btn_label;
} app_t;

static void fmt_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    app_t *a = (app_t *)ud;
    iui_str_fmt(out, "Clicked %d times", (int)iui_get(ctx, a->clicks));
}

static void on_click(iui_ev_t *ev, void *ud) {
    app_t *a = (app_t *)ud;
    iui_set(ev->ctx, a->clicks, iui_get(ev->ctx, a->clicks) + 1);
}

static void on_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    app_t *a     = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));
    a->clicks    = iui_tsig_i32(ctx, 0);
    a->btn_label = iui_tmemo_str(ctx, fmt_label, a);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.5f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_BUTTON(&(iui_btn_t){
                .label_sig = a->btn_label.sig, .a11y_label = "Increment counter",
                .variant = IUI_BTN_SOLID, .on_click = on_click, .ud = a,
            });
        }
    }
}

int main(int argc, char **argv) {
    iui_app_desc_t d = { .title = "Ignite UI v0.1.0", .default_w = 480.0f, .default_h = 320.0f, .on_mount = on_mount };
    return iui_app_run(&d, argc, argv);
}
```

## Why Ignite UI Exists

Building a small, fast desktop UI today usually forces an uncomfortable trade-off: ship an entire browser engine for Flexbox and clean reactivity, or wrestle with C++ widget hierarchies, custom preprocessors, and dangling callback lifetimes.

Ignite UI takes a simpler approach:
- **Mount once, update leaves:** Every node, signal, and scope lives in a flat array addressed by a 32-bit generational handle. Changing a color, opacity, scroll offset, or label updates only the affected leaf without rebuilding the screen or re-running layout.
- **Plain `.c` files only:** Standard C11 designated initializers and a few small macros — checked by `gcc`, `clang`, static `musl-gcc`, ASan/UBSan, and freestanding `clang --target=wasm32 -nostdlib`.
- **Crisp text on OLED displays:** Pure grayscale rendering avoids the colored fringes subpixel text leaves on OLED monitors while matching stroke weight evenly across dark and light themes.
- **Built-in layout and contrast verification:** The runtime itself checks for overflow, clipped text, overlapping siblings, small hit targets, and low contrast in under a millisecond — useful for both human reviewers and automated coding agents.

## Honest `v0.1.0` Status

- **Works today (`v0.1.0`):**
  - Pure ISO C11 core (`libigniteui_core.a`) with zero OS, graphics, or POSIX headers.
  - Fine-grained signals, glitch-free memos, scope-owned allocations and event listeners, `IUI_SHOW`, `IUI_SWITCH`, `IUI_REACTIVE_SLOT`, keyed `IUI_FOR`, and `O(visible)` virtualized lists.
  - Built-in Flexbox, Flex-Wrap, CSS Grid (`px`, `rem`, `%`, `fr`, `minmax`, `auto-fit`), and smooth zero-layout scrolling.
  - Native Linux Wayland + Vulkan backend (hardware MSAA, frosted backdrop blur, analytical drop shadows, 2D vectors + 32 icons, multi-window + escaping popups, `0%` idle CPU) and freestanding WebAssembly (`WebGPU` + `WebGL2`).
  - 35 retained components, a growable UTF-8 gap-buffer text editor with C11 and JSON syntax highlighting, 4 built-in WCAG-checked color palettes, and 10 compiled pure-C11 command-line tools.
- **Planned next:**
  - Native macOS (Metal + Cocoa), Windows (D3D12/Vulkan + Win32), and/or SDL3 backends behind `iui_backend_vtable_t`.
  - Richer image/media decoders and full OS screen-reader bridges (AT-SPI2 / ARIA).
  - Stabilized post-`0.x` C ABI guarantees once downstream desktop apps ship on `v0.1.0`.

## Measured Footprint & Performance

| Metric | Measured (`v0.1.0`) |
| :--- | :--- |
| **Native Linux Hello (`make release`)** | **`313 KB`** stripped static-core Wayland + Vulkan binary |
| **Core Freestanding WASM (`build/igniteui_core.wasm`)** | **`76 KB`** (`<= 90 KB` CI budget, no Emscripten, no npm) |
| **Zero-Server In-Browser C11 Studio (`cc.wasm` Worker)** | **`~123 KB`** gzipped, lazy-loaded on demand (`0 KB` on initial `#/` load) |
| **CPU Frame Prep (Render Compile + HarfBuzz Cache)** | **`0.20 ms`** (`8.1 µs` render compile · `23.9 µs` text shaping) |
| **100,000-Node Hot/Cold SoA Mount** | **`10.9–14.4 ms`** mount (`268.5 B/node`, `25.63 MiB` live) |
| **Paint-Only Signal Update (100,000-node tree)** | **`35.5 ns/update`** · **`0` layout passes** |
| **Dirty-Subtree Incremental Layout (100,000-node tree)** | **`0.08 ms`** · `3` nodes visited |
| **100,000-Row Virtualized Scroll** | **`2.72 µs/frame`** · `O(visible)` slots |
| **Dark ↔ Light & 4-Preset Theme Roundtrip Drift** | **`0.0000%`** (`0` drifted pixels) · `0` layout passes |
| **Browser `axe-core` WAI-ARIA Bridge (21 Routes)** | **`0` violations** across all 21 routes in Headless Chromium |
| **Stateful Explorer (`igni audit --explore`)** | **`0` defects** across all 4 production apps & 14 explored routes |
| **Overflow + WCAG Verification Matrices** | **`864/864`** site · `36/36` sysmon · `36/36` notes · `36/36` M2 · `30/30` M3 · `30/30` hello |

## Included Applications

```bash
# Build core, native backend, unified `igni` CLI, examples, and freestanding WASM
make -j all examples wasm

# 1. Interactive Flagship Website, Component Wiki, Docs & Developer Studio
./bin/ignite-ui-site
./bin/ignite-ui-site --route '#/studio'

# 2. Linux System Monitor (live /proc/stat, /proc/meminfo, /proc/loadavg, /proc/<pid> table)
./bin/ignite-ui-sysmon

# 3. Desktop Notes & Scratchpad (growable gap-buffer docs, search, undo/redo, --file load/save)
./bin/ignite-ui-notes
./bin/ignite-ui-notes --file scratch.txt

# 4. Minimal Hello App & Hot-Reload Workbench
./bin/ignite-ui-hello
./bin/igni workbench --module build/demo_mod.so
```

## Unified Pure-C11 CLI (`igni`)

All 10 developer, verification, and agent-native commands ship inside **one single pure-C11 binary (`bin/igni`)**, plus a **278 KB static `musl` binary (`bin/musl/igni`)** with zero `.so` dependencies for CI (`make musl-tools`):

| Command | Purpose |
| :--- | :--- |
| `igni init <hello\|dashboard\|editor> <dir>` | Scaffold a standalone C11 project with `Makefile` and verification targets |
| `igni workbench --module <mod.so>` | Fast `inotify` `.so` hot-reload host with live `--ctl-sock` collaboration (`reload`, `workbench-status`) |
| `igni lint [--json] <files...>` | Static linter checking `rem` sizing, semantic tokens, accessible labels, and core isolation |
| `igni verify [--json] --bin <app> ...` | Parallel overflow, sibling-overlap, text-clipping, and contrast matrix runner |
| `igni audit --bin <app> [--explore] [--json]` | Headless audit + `0.0000%` Dark↔Light roundtrip + anti-flicker + stateful WCAG explorer |
| `igni ctl run --bin <app> ...` | Playwright-grade live & headless driver (`locators`, `drag-label`, `wait`, `screenshot-full`, assertions, PNG diffs) |
| `igni doc [list\|show\|search\|skills]` | Offline terminal docs, 38 component APIs, and engineering guides (`< 2 ms`) |
| `igni doctor [--check-drift] [--json]` | Toolchain diagnostics and header/doc/skill/schema drift check |
| `igni schema [--compact\|--json]` | Machine-readable JSON catalog of all 38 components, 4 palettes, and 15 audit rules |
| `igni learn <ingest\|propose>` | Failure-to-guardrail JSONL ledger generating `SKILL.md` and regression test proposals |

## Live Hot-Reload & Agent Automation Loop

Drive any Ignite UI binary headlessly in one command — with semantic locator discovery, deterministic hover-delay stepping, slider drags, assertions, and stitched full-page PNG capture — or attach `igni ctl` to a live hot-reloading Workbench window:

```bash
# 1. One-command headless verification & full-page visual capture
./bin/igni ctl run --bin ./bin/ignite-ui-site --size 1280x760 --cmd '
  assert-audit; assert-cursor "Themes" pointer;
  wait 100; assert-tooltip-hidden; wait 400; assert-tooltip-visible "palettes";
  drag-label "Corner Radius" 0.2 0.85; screenshot-full /tmp/site_full.png
'

# 2. Shared live hot-reload window (human + agent collaborating on one socket)
make flagship-mod
./bin/igni workbench --module build/flagship_site_mod.so \
  --watch examples/flagship_site/site_view_home.h --build-cmd "make flagship-mod" \
  --ctl-sock /tmp/ignite-live.sock --size 1440x900

# Connect from another terminal or coding agent
./bin/igni ctl --sock /tmp/ignite-live.sock locators interactive
./bin/igni ctl --sock /tmp/ignite-live.sock route "#/studio"
./bin/igni ctl --sock /tmp/ignite-live.sock reload
```

## Installing & Building External Apps (`pkg-config`)

```bash
# Install libigniteui.a, headers, igniteui.pc, unified `igni` CLI, and skills
make install PREFIX=/usr/local

# Or stage into a local prefix for testing
make install PREFIX="$HOME/.local"
export PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig:$PKG_CONFIG_PATH"
export PATH="$HOME/.local/bin:$PATH"

# Scaffold and build a standalone app against the installed SDK
igni init dashboard my_app
make -C my_app
igni lint --json my_app/main.c
igni audit --bin ./my_app/my_app --size 1280x760 --json
```

Run the complete multi-compiler test suite (`gcc`, `clang`, static `musl-gcc`, ASan+UBSan+LSan, freestanding `wasm32`, unit tests, benchmarks, live interactive journeys, drift checks, and matrices):

```bash
make check
```

## Documentation & Skills

- [DESIGN-SYSTEM.md](DESIGN-SYSTEM.md) — Semantic tokens, CSS `rem` scale, WCAG contrast math, and responsive breakpoints.
- [BACKEND-GUIDE.md](BACKEND-GUIDE.md) — Writing platform and GPU backends against `iui_backend_vtable_t`.
- [docs/architecture-v1.md](docs/architecture-v1.md) — Core memory model, fine-grained signals, and GPU pipeline specification.
- [ROADMAP.md](ROADMAP.md) — Active milestones and roadmap.
- [AGENTS.md](AGENTS.md) — Repository invariants and core-isolation rules.
- **Agent Skills (`skills/`):**
  - [skills/ignite-ui-craft/SKILL.md](skills/ignite-ui-craft/SKILL.md) — Retained C11 craft, responsive `rem`, visual affordances, and verification loop.
  - [skills/ignite-ui-components/SKILL.md](skills/ignite-ui-components/SKILL.md) — All 35 retained components and lazy window services.
  - [skills/ignite-ui-testing/SKILL.md](skills/ignite-ui-testing/SKILL.md) — Zero-Python CLI testing, `--audit-json`, `--trace-json`, and live journeys.
  - [skills/ignite-ui-backends/SKILL.md](skills/ignite-ui-backends/SKILL.md) — Wayland+Vulkan and freestanding WebAssembly backend guide.
