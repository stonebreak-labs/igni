# Igni v1.0 — Architecture & Pure-C11 API Specification

> **North Star:** A lean, hardware-first, **pure ISO C11** Data-Oriented Retained UI Framework engineered to stand toe-to-toe with **GPUI, Qt, React, and SolidJS** — compiling cleanly as a single-TU static `musl` unity build and freestanding `wasm32` binary, with **zero custom templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## 1. Locked Architectural Decisions

| Branch | Locked Decision |
| :--- | :--- |
| **Core Engine** | **SolidJS-Inspired Data-Oriented Retained Scene Graph + Fine-Grained Signals** — replaces stock Clay completely with flat contiguous SoA pools, 32-bit generational handles, mount-once setup components, owned reactive scopes (`on_cleanup`), and 3-phase dirty propagation. |
| **Authoring Model** | **100% pure `.c` files only** — flat designated-initializer specs (`BOX(.pad = ..., .bg_tok = ...)` with zero `.layout`/`.style` nesting), `VIEW(ctx)` helper scopes, first-class custom `COMPONENT`/`CONTAINER` builders returning `ig_node_t` with explicit `ig_node_*` decorators, `IG_*_CONST` `.rodata` initializers, generational handles, and reactive signal bindings. **Zero templating syntax, zero DSLs, zero codegen outside the C compiler.** |
| **Build Footprint** | Pure ISO C11 (`-std=c11`) core compiling cleanly with `gcc`, `clang`, **static `musl-gcc` single-TU unity build**, and freestanding `clang --target=wasm32 -nostdlib`. |
| **Ogreland Boundary** | **`legacy-clay-v0.3.0` git tag** preserves the archived pre-rewrite Clay-based snapshot for legacy Ogreland consumers (`Multicast`, `Sentry Ward`, `Swampbox`, `ogre-bar`). `v1.0` builds cleanly on `main` with zero legacy Clay compatibility bloat. |
| **Visual & GPU Bar** | **Full Post-FX & Vector Engine** — desktop system fonts (proportional UI sans + monospace code font + 8-step type scale), OLED 4-phase CIE $L^*$ physical-pixel grayscale typography, analytical SDF drop shadows, linear/radial gradients, 2D vector paths + curated icons, GPU images (`IG_IMAGE`), single-source GLSL 450 custom shaders (`IG_SHADER_CANVAS`), multi-span rich text, Dual Kawase frosted crystal glass, subtree affine transform layers, 144Hz GPU-driven springs, and atomic idempotent Dark/Light themes. |
| **Platform Scope** | **100% parity across Linux (Wayland + Vulkan) & Freestanding WASM (WebGPU WGSL primary + WebGL2 GLSL ES 3.00 fallback)** behind a clean backend ABI so macOS/Windows/SDL3 plug in cleanly later without touching `src/core/`. |
| **Mandatory Systems** | All four required in `v1.0`: **Real Text/Document Engine**, **Reactive Async & Timer Runtime**, **Multi-Window & Native Popups**, and **Persistent OS Accessibility Tree** (WCAG 2.2 AA+ + AT-SPI2 / ARIA ready). |
| **Website & Docs** | **100% dogfooded in Igni WASM** — landing page, architectural manifesto, searchable multi-page docs wiki, syntax-highlighted copyable C11 snippets, live inline interactive demos, and a flagship mini-IDE / telemetry showcase app rendered inside Igni itself (identical native + browser binary). |

---

## 2. Data-Oriented Memory & Handle Model (Zero Raw Widget Pointers)

Traditional retained C/C++ UI toolkits (Qt `QObject`, GTK `GObject`) suffer from per-widget heap allocations, pointer-chasing, and dangling-pointer bugs. Igni `v1.0` uses **32-bit generational handles** backed by **growable contiguous Struct-of-Arrays (SoA) pools**:

```c
/* 32-bit generational handles: 20-bit slot index (1M capacity) + 12-bit generation */
typedef struct { uint32_t raw; } ig_node_t;
typedef struct { uint32_t raw; } ig_scope_t;
typedef struct { uint32_t raw; } ig_sig_t;
typedef struct { uint32_t raw; } ig_effect_t;
typedef struct { uint32_t raw; } ig_win_t;
typedef struct { uint32_t raw; } ig_doc_t;
```

- **Zero dangling pointers:** Destroying a node or reactive scope frees slots in $O(k)$, increments each slot's generation, and automatically unsubscribes all attached signals, memos, effects, timers, async callbacks, and accessibility records. Stale handle lookups fail safely in $O(1)$.
- **No toy fixed limits:** All pools start compact (e.g. `256` nodes, `128` signals, `64` scopes) and grow geometrically via a pluggable allocator (`malloc`/`realloc` on desktop, bump+freelist pool in freestanding `wasm32`). No silent fixed-slot hash overwrites.
- **Cache-friendly Hot/Cold SoA split:** Hot per-frame arrays stay tightly packed in a 64-byte-aligned `hot_slab` (`ig_layout_hot_t` 64 B, `ig_style_hot_t` 40 B -> `< 15 ms` 100k-node mounts) while sparse/optional fields allocate lazily in cold SoA pools (`content_pool`, `a11y_pool`, `style_ext_pool`, `layout_ext_pool`, `grid_pool`, `meta_pool`):
  - **Topology (`ig_tree_t`):** `parent[]`, `first_child[]`, `last_child[]`, `prev_sib[]`, `next_sib[]`, `scope[]`, `generation[]`, `dirty_mask[]`, `window_id[]`.
  - **Layout Input (`ig_layout_in_t`):** display mode (`FLEX`, `GRID`, `NONE`), direction, `flex_wrap`, `gap`, grid tracks (`rem`, `px`, `fr`, `minmax`, `auto-fit`), sizing, padding, margin, scroll flags, anchor/floating placement.
  - **Layout Output (`ig_layout_out_t`):** computed `(x, y, w, h)`, content size, scroll offset, clip rect, cached intrinsic `(avail_w, avail_h) -> (min_w, max_w, out_w, out_h)` measurement.
  - **Visual Style (`ig_style_t`):** background (solid or linear/radial gradient), border (width/color/radius), analytical SDF box shadow `(ox, oy, blur, spread, color)`, opacity, 2D affine transform (`translate`, `scale`, `rotate`, `origin`), `backdrop_blur_px`, cursor, z-index.
  - **Semantic / A11y (`ig_a11y_t`):** role, stable label, value, description, state flags (`focused`, `disabled`, `checked`, `expanded`, `selected`), contrast audit metadata.

---

## 3. Three-Phase Reactive & Render Pipeline

```mermaid
flowchart LR
    A["OS Input / Async Wake / Timer"] --> B["Event Router\n(Hit-Test -> Capture -> Target -> Bubble)"]
    B --> C["Solid-Style Signal Graph\n(Topological Glitch-Free Flush)"]
    C -->|"Paint-only dirty\n(color, opacity, spring, caret)"| E["GPU Batch & Layer Compiler\n(0 Layout Work)"]
    C -->|"Layout dirty\n(text, size, children)"| D["Dirty-Subtree Layout Solver\n(Flex + Wrap + Grid + Cached Measure)"]
    D --> E
    E --> F["Vulkan / WebGPU / WebGL2\n(SDF + Vectors + Blur Layers)"]
```

### 3.1 SolidJS-Inspired Fine-Grained Reactive Graph (Mount-Once, Zero Leaks)
SolidJS's core insight — **components are mount-once setup functions, never render loops** — maps naturally onto pure C11 Data-Oriented Design:

- **Owned Reactive Scopes (`ig_scope_t` + `ig_on_cleanup`):** Every subtree (`IG_SHOW` branch, `IG_FOR` row, modal, window) owns a lightweight scope record in a flat array. Every signal, memo, effect, timer, async subscription, and node created inside that scope registers to it automatically. When a branch hides or unmounts, disposing the scope cleans up everything in $O(k)$ — **zero leaked subscriptions, zero dangling callbacks, zero manual teardown boilerplate**.
- **Signals (`ig_sig_t`) & Automatic Tracking:** Typed reactive atoms (`bool`, `i32`, `f32`, `rgba`, `str`, `ptr`, `theme`) stored in flat pools. Reading a signal inside a memo or effect automatically subscribes via a tiny active-observer stack; `ig_untrack(...)` reads without subscribing; `IG_BATCH(ctx) { ... }` coalesces multiple writes into a single atomic flush.
- **Glitch-Free Derived Memos (`ig_memo`):** Lazy-cached computed values with equality short-circuiting (if recomputing yields the same value, downstream effects and GPU bindings never fire) and diamond-glitch-free topological flushing.
- **Direct Property Bindings:** Bind a signal or memo straight to a node's text, style, opacity, transform, or progress value. Updating a counter, telemetry sparkline, or 144Hz spring sets **only** `IG_DIRTY_PAINT` on that exact node — zero parent re-execution, zero layout work!
- **Solid-Style Reactive Control Flow (`IG_SHOW`, `IG_SWITCH`/`IG_MATCH`, `IG_FOR`):**
  - `IG_SHOW(cond_sig, mount_then, mount_else, ud)` swaps owned child scopes only when the boolean actually flips.
  - `IG_SWITCH(key_sig)` / `IG_MATCH(val, mount_fn, ud)` handles multi-tab / routed views cleanly without recreating surrounding chrome.
  - `IG_FOR(list_sig, key_fn, mount_row, ud)` reconciles items by stable 64-bit key — mounting each row once in its own scope and moving/disposing only changed keys, paired with an **$O(\text{visible})$ Virtualized Viewport** for 100,000+ rows at 144Hz.
- **Scoped Context (`ig_provide` / `ig_use_context`):** Lets theme, tokens, router, or domain stores flow cleanly down any scope hierarchy with zero globals and zero prop-drilling.
- **Zero-CPU Idle:** When no signals, springs, or animations are active, the event loop sleeps at `0%` CPU / `0%` GPU until the next OS event, timer, or async worker wake.

### 3.2 Owned DOD Layout Engine (Replacing Stock Clay)
- **Flexbox + Flex-Wrap:** True multi-line `flex-wrap` with row/column alignment, `flex-grow`/`flex-shrink`, and intrinsic text wrapping.
- **CSS Grid:** Track definitions (`rem`, `px`, `fr`, `minmax`, `auto-fit`) for responsive dashboards, galleries, and inspector tables without hand-rolled column math.
- **Dirty-Subtree Incremental Solving:** Each node caches its last `(avail_w, avail_h) -> measured(w, h)`. Clean subtrees return in $O(1)$ without re-measuring text or walking children.
- **True CSS `rem` First-Class:** Layout structs accept `ig_rem(1.5f)` directly; changing the root font size (or moving a window across mixed-DPI monitors) updates the root `rem` signal and cleanly re-solves layout in one frame.
- **Exact Live-Geometry Event Routing:** Pointer and keyboard events hit-test the live retained scene graph (respecting z-index, scroll clips, and inverse affine transforms), then run **Capture → Target → Bubble** with `stop_propagation` — completely eliminating 1-frame hit-test lag and popover click-bleed.

---

## 4. Full Post-FX & Vector GPU Pipeline (Vulkan & WebGPU/WebGL2 Parity)

Both native Vulkan and browser WebGPU/WebGL2 share the exact same `std430` GPU primitive stream and offscreen layer graph:

1. **System Typography & Gamma-Correct Text (Resolves `ISS-001` by Construction):**
   - **Dual System Font Stacks:** Automatic desktop discovery of the user's **proportional UI sans-serif** (regular / medium / semibold / bold) + **monospace code font** + **desktop default font size** (via Fontconfig + `gsettings`/XDG portal on Linux; system UI + monospace on browser).
   - **8-Step Typographic Scale:** Derived from `1rem` (`display`, `h1`, `h2`, `h3`, `body`, `small`, `code`, `code_sm`), plus runtime zoom (`Ctrl++` / `Ctrl+-` / `Ctrl+0`).
   - **OLED 4-Phase CIE $L^*$ Physical-Pixel Parity:** FreeType2/HarfBuzz 4-phase fractional-X grayscale glyph coverage (`phys_px = max(8, round(logical_px * scale))`) blended in linear light `RGBA16F` with the continuous CIE $L^*$ dual-envelope luminance curve (`<= 2 LSB` zero OLED RGB fringing, identical wrapping across Vulkan and WASM at `1x`, `1.25x`, `1.5x`, `2x`).
2. **Instant, 100% Idempotent Theme Engine (Resolves `ISS-003` by Construction):**
   - One single source-of-truth palette registry (curated neutral **Obsidian Dark** & **Alabaster Light** + pluggable host theme callback).
   - Theme switches mutate a root reactive `theme` signal cleanly **between frames** (never mid-frame while old tokens are live), recomputing semantic tokens atomically and flagging a single paint-only redraw — **zero hitch, `0.00%` roundtrip color drift**.
3. **Optical Primitives & Post-FX Passes:**
   - **Analytical SDF Drop Shadows:** Exact single-quad error-function (`erf`) rounded-box shadow (smooth Gaussian falloff, offset, spread, zero multi-pass cost).
   - **Linear & Radial Gradients:** Multi-stop gradients inside any SDF shape with 2D Laplacian blue-noise dithering (zero 8-bit banding).
   - **2D Vector Paths & SVG Icons:** Pure-C11 path builder (lines, quadratic/cubic Beziers, arcs, fills, strokes) tessellated into cached vertex/index buffers for crisp icons, diagrams, and charts at any scale.
   - **Multi-Pass Kawase Backdrop Blur:** Pooled half-res/quarter-res offscreen targets on Vulkan & WebGPU/WebGL2 for genuine frosted-glass cards, popovers, command palettes, and modals over live content.
   - **Subtree Affine Transform Layers:** Any node with `scale`/`rotate`/`translate` or group `opacity` renders cleanly via matrix stack / pooled layer target, enabling 144Hz GPU-driven spring animations with **0 layout work**.

---

## 5. Mandatory Application-Grade Systems

- **Real Text & Document Engine (`ig_doc_t`):** Growable **piece-table / gap-buffer** UTF-8 storage (handles megabytes cleanly, no 4 KB cap), cached line-offset index, HarfBuzz/Canvas shaped run cache, mouse drag + double-click word + triple-click line selection, IME preedit underline, **multi-span rich text styling** (inline bold/italic/code/links/colors), built-in pure-C11 tokenizer/syntax highlighter, clipboard, and coalesced Undo/Redo.
- **Reactive Async, Mutations, Wire Channels & Stream Smoothing:** Native event-loop timer wheel + thread-safe SPSC completion queue waking the main loop via `eventfd`/`timerfd` (Linux) or microtask/timer (WASM). Built on top in zero-OS pure C11 (each stripping to `0 B` when unused): `ig_resource_t` + `IG_RESOURCE_VIEW` (with `.debounce_ms` and key-switch reset), `ig_action_t` (`IG_ACTION` / `ACTION` single-flight optimistic mutations with rollback leases), `ig_channel_t` (duplex NDJSON/SSE/raw framing with recorded-trace and chaos replay), and `ig_smooth.h` (`dt`-invariant asymmetric smoothing, kinematic peak-hold, and monotonic CPU phase integration).
- **Multi-Window & Native Popups (`ig_win_t`):** One reactive `ig_app_t` context drives any number of windows — secondary `xdg_toplevel` windows and compositor-positioned `xdg_popup` menus/tooltips/selects that escape parent window bounds cleanly (falling back seamlessly to top-level viewport portals in WASM).
- **Persistent OS Accessibility Tree:** Retained semantic node table enforcing WCAG 2.2 AA+ (contrast, focus rings, reading order, hit targets, Vimium hints, Command Palette) and emitting incremental tree updates for Linux AT-SPI2 and browser ARIA mirrors.

---

## 6. Pure-C11 Authoring Ergonomics (Zero Codegen, Zero DSL)

### Example A: Reactive App with Signals, Shadows & Instant Theme Toggle
```c
#include <igni/igni.h>

typedef struct {
    ig_sig_t count;      /* int32 reactive signal */
    ig_sig_t energy;     /* float reactive signal */
    ig_sig_t label_txt;  /* derived computed string memo */
} app_model_t;

static void on_inc(ig_ev_t *ev, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    ig_sig_set_i32(ev->ctx, m->count, ig_sig_get_i32(ev->ctx, m->count) + 1);
}

static void on_toggle_theme(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx); /* Atomic signal update -> instant paint-only redraw */
}

static void compute_label(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    ig_str_fmt(out, "Clicks: %d  |  Energy: %d%%",
                ig_sig_get_i32(ctx, m->count),
                (int)(ig_sig_get_f32(ctx, m->energy) * 100.0f));
}

static void mount_ui(ig_ctx_t *ctx, ig_node_t root, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    m->count     = ig_sig_i32(ctx, 1);
    m->energy    = ig_sig_f32(ctx, 0.72f);
    m->label_txt = ig_memo_str(ctx, compute_label, m);

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .align_x = IG_CENTER, .align_y = IG_CENTER, .pad = ig_pad_rem(1.5f),
            .bg_tok  = IG_TOK_SURFACE_BASE,
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Igni v1.0", .badge = "Pure C11 DOD",
                .max_w = ig_rem(32.0f), .elev = IG_ELEV_2, .backdrop_blur = 16.0f,
            }) {
                /* Mounts ONCE — only this text node updates when count or energy changes! */
                IG_TEXT_BIND(m->label_txt, &(ig_text_t){ .role = IG_TYPE_H2 });

                IG_SLIDER(&(ig_slider_t){ .label = "Energy", .value = m->energy });

                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Increment", .icon = IG_ICON_PLUS,
                        .variant = IG_BTN_SOLID, .on_click = on_inc, .ud = m,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Toggle Theme", .icon = IG_ICON_SUN_MOON,
                        .variant = IG_BTN_SURFACE, .on_click = on_toggle_theme,
                    });
                }
            }
        }
    }
}
```

### Example B: Solid-Style Control Flow (`IG_SHOW`, `IG_FOR`), Batching & Async Telemetry
```c
/* Background worker thread posts straight into a batched signal flush (zero locks in UI code) */
static void on_metrics_batch(ig_ctx_t *ctx, void *payload, void *ud) {
    metrics_t *snap = (metrics_t *)payload;
    ide_state_t *s = (ide_state_t *)ud;
    IG_BATCH(ctx) {
        ig_sig_set_f32(ctx, s->fps_sig, snap->fps);      /* Updates only the FPS badge */
        ig_sig_set_f32(ctx, s->cpu_sig, snap->cpu_pct);  /* Updates only the sparkline */
    }
}

/* Inside mount_ui (runs ONCE — never re-executes on state updates!) */
IG_GRID(&(ig_grid_t){ .cols = "16rem 1fr", .gap = ig_rem(1.0f), .fill = true }) {
    /* Reactive conditional sidebar with automatic scope & cleanup disposal */
    IG_SHOW(s->sidebar_open, mount_file_tree, NULL, s);

    IG_COL(&(ig_col_t){ .fill = true, .gap = ig_rem(0.5f) }) {
        /* Keyed tab strip: mounts each tab once, moves/disposes only changed keys */
        IG_FOR(s->open_tabs, tab_count_fn, tab_key_fn, mount_tab_pill, s);

        IG_CODE_EDITOR(&(ig_editor_t){
            .doc = s->active_doc, .lang = IG_LANG_C11,
            .line_numbers = true,
        });
    }
}
```

---

Detached Workbench returns the worker PID. A separate observer publishes the current snapshot on `<socket>.events` and writes terminal evidence (`.status`, `.last.json`, private per-session incidents). Losing the feed alone is not proof of a crash. After a deliberate fix and passing regression, `igni ctl incident-resolve <session> <regression-name>` records the evidence, not a test execution. No automatic restart.

## 7. Phased Execution Plan & Hard Verification Gates

Every milestone MUST pass `gcc`, `clang`, static `musl-gcc` unity build, freestanding `wasm32`, pure-C11 unit/fuzz/benchmark suites (`make check`), internal SDK drift verification (`make check-drift`), and the unified 15-command pure-C11 **`bin/igni`** toolchain (`igni index`, `igni build`, `igni workbench --live`, `igni check --stress-text`, `igni verify --dpi 1.0,1.25,1.5 --wasm`, `igni doctor --wasm site`) — zero Python, zero Node/Playwright, zero allowlists, zero shortcuts. *(Core milestones `M0–M15` and **`v0.5.0`** execution milestones `v0.5.0-M1..M6` are tracked in [ROADMAP.md](../ROADMAP.md).)*

| Foundation Milestone | Scope | Hard Acceptance Gate |
| :--- | :--- | :--- |
| **M0 — Snapshot & Spec** *(Done)* | Tag `legacy-clay-v0.3.0`; commit `docs/architecture-v1.md` and update `ROADMAP.md` + `AGENTS.md`. | `legacy-clay-v0.3.0` tag exists; spec committed cleanly on `main`. |
| **M1 — DOD Retained Core Engine** *(Done)* | Generational Hot/Cold SoA scene graph, SolidJS-inspired signal/memo/effect/scope/context/control-flow engine (`IG_SHOW`/`IG_SWITCH`/`IG_FOR`/`IG_BATCH`), owned Flexbox + Flex-Wrap + Grid dirty-subtree layout solver, Capture→Target→Bubble event router, async/timer runtime, persistent A11y tree, pure-C11 declarative builder API & `<igni/short.h>`. | 100k-node layout & signal benchmarks (`< 15 ms` mount, `< 120 ns` paint-only update with `0` layout passes), diamond-glitch-free memos, zero dangling handles, scope auto-cleanup, and `0` warnings under `-Wall -Wextra -Werror` on `gcc`, `clang`, `musl-gcc`, ASan+UBSan+LSan, and `wasm32`. |
| **M2 — Full Post-FX & Vector GPU Engine + Native Systems** *(Done)* | System font discovery (proportional sans + monospace + 8-step scale + OLED 4-phase CIE $L^*$ physical-pixel text), atomic idempotent 4-preset theme engine, SDF drop shadows, linear/radial gradients, 2D vector paths + icons, GPU images (`IG_IMAGE`), single-source GLSL 450 custom shaders (`IG_SHADER_CANVAS`), Dual Kawase crystal glass, subtree affine transforms, multi-window + `xdg_popup` + `layer-shell` + `ext-session-lock-v1` on Wayland, 100% parity on WebGPU/WebGL2. | Automated Dark↔Light roundtrip pixel-diff = `0.0000%` drift; crisp `1x` & `1.25x` HiDPI physical-pixel parity verified; multi-window + popups + blur + shadows + vectors + custom shaders verified on Wayland & Chromium/Zen WebGPU/WebGL2. |
| **M3 — Real Text Engine, 66-Component Library & Unified `igni` CLI** *(Done)* | Unlimited gap-buffer `ig_doc_t` (drag/word/line selection, IME preedit, rich multi-span code chips, C11/JSON/Shell syntax highlighting, undo/redo, clipboard), 66 retained components (covering layout, forms, virtualized 100k grids, 2D canvas, curved text, declarative `IG_RESOURCE_VIEW`, router with lazy WASM chunks, custom shader playground, and AI/Agent widgets) plus `ig_action_t`, `ig_channel_t`, `ig_smooth.h`, live Wayland `main_device` GPU hot-swap, and the TOON-first 15-command pure-C11 `bin/igni` + static `bin/musl/igni`. | Live interactive journeys prove text editing, DnD, split panes, 100k-row virtual list/grid, cascading menus, focus traps, Vimium hints, Command Palette, Element Inspector, and `igni check --stress-text` with zero flicker, zero dropped clicks, and zero `[ERR]`/`[WRN]` logs. |
| **M4 — 100% Dogfooded Flagship Website, Manifesto & Studio** *(Done)* | Full landing page, 7-chapter architectural manifesto, searchable 17-chapter docs wiki + auto-generated API reference, Component Wiki, Benchmarks, and in-browser `cc.wasm` / native `.so` Live Studio — running identically in native Wayland+Vulkan and zero-bundler lazy-chunked WASM (`https://igni.stonebreak.dev/`). | Verified visually and interactively in Chromium (WebGPU + WebGL2), Zen Browser, and native Wayland+Vulkan across all 5 responsive viewport regimes, `12/16/20 px` fonts, and Dark/Light themes with `0` WCAG / `axe-core` violations. |
