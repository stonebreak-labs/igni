# Ignite UI v1.0 — Architecture & Pure-C11 API Specification

> **North Star:** A lean, hardware-first, **pure ISO C11** Data-Oriented Retained UI Framework engineered to stand toe-to-toe with **GPUI, Qt, React, and SolidJS** — compiling cleanly as a single-TU static `musl` unity build and freestanding `wasm32` binary, with **zero custom templating syntax, zero DSLs, and zero codegen outside the C compiler**.

---

## 1. Locked Architectural Decisions

| Branch | Locked Decision |
| :--- | :--- |
| **Core Engine** | **SolidJS-Inspired Data-Oriented Retained Scene Graph + Fine-Grained Signals** — replaces stock Clay completely with flat contiguous SoA pools, 32-bit generational handles, mount-once setup components, owned reactive scopes (`on_cleanup`), and 3-phase dirty propagation. |
| **Authoring Model** | **100% pure `.c` files only** — clean, restrained ISO C11 macros + designated initializers + generational handles + reactive signal bindings. **Zero templating syntax, zero DSLs, zero codegen outside the C compiler.** |
| **Build Footprint** | Pure ISO C11 (`-std=c11`) core compiling cleanly with `gcc`, `clang`, **static `musl-gcc` single-TU unity build**, and freestanding `clang --target=wasm32 -nostdlib`. |
| **Ogreland Boundary** | **`v0.3.0` git tag** preserves the stable Clay-based snapshot for existing Ogreland consumers (`Multicast`, `Sentry Ward`, `Swampbox`, `ogre-bar`). `v1.0` builds cleanly on `main` with zero legacy Clay compatibility bloat. |
| **Visual & GPU Bar** | **Full Post-FX & Vector Engine** — desktop system fonts (proportional UI sans + monospace code font + 7-step type scale), gamma-correct HiDPI text, analytical SDF drop shadows, linear/radial gradients, 2D vector paths + SVG icons, multi-span rich text, multi-pass Kawase backdrop blur, subtree affine transform layers, 144Hz GPU-driven springs, and atomic idempotent Dark/Light themes. |
| **Platform Scope** | **100% parity across Linux (Wayland + Vulkan) & Freestanding WASM (WebGPU WGSL primary + WebGL2 GLSL ES 3.00 fallback)** behind a clean backend ABI so macOS/Windows/SDL3 plug in cleanly later without touching `src/core/`. |
| **Mandatory Systems** | All four required in `v1.0`: **Real Text/Document Engine**, **Reactive Async & Timer Runtime**, **Multi-Window & Native Popups**, and **Persistent OS Accessibility Tree** (WCAG 2.2 AA+ + AT-SPI2 / ARIA ready). |
| **Website & Docs** | **100% dogfooded in Ignite UI WASM** — landing page, architectural manifesto, searchable multi-page docs wiki, syntax-highlighted copyable C11 snippets, live inline interactive demos, and a flagship mini-IDE / telemetry showcase app rendered inside Ignite UI itself (identical native + browser binary). |

---

## 2. Data-Oriented Memory & Handle Model (Zero Raw Widget Pointers)

Traditional retained C/C++ UI toolkits (Qt `QObject`, GTK `GObject`) suffer from per-widget heap allocations, pointer-chasing, and dangling-pointer bugs. Ignite UI `v1.0` uses **32-bit generational handles** backed by **growable contiguous Struct-of-Arrays (SoA) pools**:

```c
/* 32-bit generational handles: 20-bit slot index (1M capacity) + 12-bit generation */
typedef struct { uint32_t raw; } iui_node_t;
typedef struct { uint32_t raw; } iui_scope_t;
typedef struct { uint32_t raw; } iui_sig_t;
typedef struct { uint32_t raw; } iui_effect_t;
typedef struct { uint32_t raw; } iui_win_t;
typedef struct { uint32_t raw; } iui_doc_t;
```

- **Zero dangling pointers:** Destroying a node or reactive scope frees slots in $O(k)$, increments each slot's generation, and automatically unsubscribes all attached signals, memos, effects, timers, async callbacks, and accessibility records. Stale handle lookups fail safely in $O(1)$.
- **No toy fixed limits:** All pools start compact (e.g. `256` nodes, `128` signals, `64` scopes) and grow geometrically via a pluggable allocator (`malloc`/`realloc` on desktop, bump+freelist pool in freestanding `wasm32`). No silent fixed-slot hash overwrites.
- **Cache-friendly SoA split:** Hot per-frame arrays stay tightly packed and separated by execution phase:
  - **Topology (`iui_tree_t`):** `parent[]`, `first_child[]`, `last_child[]`, `prev_sib[]`, `next_sib[]`, `scope[]`, `generation[]`, `dirty_mask[]`, `window_id[]`.
  - **Layout Input (`iui_layout_in_t`):** display mode (`FLEX`, `GRID`, `NONE`), direction, `flex_wrap`, `gap`, grid tracks (`rem`, `px`, `fr`, `minmax`, `auto-fit`), sizing, padding, margin, scroll flags, anchor/floating placement.
  - **Layout Output (`iui_layout_out_t`):** computed `(x, y, w, h)`, content size, scroll offset, clip rect, cached intrinsic `(avail_w, avail_h) -> (min_w, max_w, out_w, out_h)` measurement.
  - **Visual Style (`iui_style_t`):** background (solid or linear/radial gradient), border (width/color/radius), analytical SDF box shadow `(ox, oy, blur, spread, color)`, opacity, 2D affine transform (`translate`, `scale`, `rotate`, `origin`), `backdrop_blur_px`, cursor, z-index.
  - **Semantic / A11y (`iui_a11y_t`):** role, stable label, value, description, state flags (`focused`, `disabled`, `checked`, `expanded`, `selected`), contrast audit metadata.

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

- **Owned Reactive Scopes (`iui_scope_t` + `iui_on_cleanup`):** Every subtree (`IUI_SHOW` branch, `IUI_FOR` row, modal, window) owns a lightweight scope record in a flat array. Every signal, memo, effect, timer, async subscription, and node created inside that scope registers to it automatically. When a branch hides or unmounts, disposing the scope cleans up everything in $O(k)$ — **zero leaked subscriptions, zero dangling callbacks, zero manual teardown boilerplate**.
- **Signals (`iui_sig_t`) & Automatic Tracking:** Typed reactive atoms (`bool`, `i32`, `f32`, `rgba`, `str`, `ptr`, `theme`) stored in flat pools. Reading a signal inside a memo or effect automatically subscribes via a tiny active-observer stack; `iui_untrack(...)` reads without subscribing; `IUI_BATCH(ctx) { ... }` coalesces multiple writes into a single atomic flush.
- **Glitch-Free Derived Memos (`iui_memo`):** Lazy-cached computed values with equality short-circuiting (if recomputing yields the same value, downstream effects and GPU bindings never fire) and diamond-glitch-free topological flushing.
- **Direct Property Bindings:** Bind a signal or memo straight to a node's text, style, opacity, transform, or progress value. Updating a counter, telemetry sparkline, or 144Hz spring sets **only** `IUI_DIRTY_PAINT` on that exact node — zero parent re-execution, zero layout work!
- **Solid-Style Reactive Control Flow (`IUI_SHOW`, `IUI_SWITCH`/`IUI_MATCH`, `IUI_FOR`):**
  - `IUI_SHOW(cond_sig, mount_then, mount_else, ud)` swaps owned child scopes only when the boolean actually flips.
  - `IUI_SWITCH(key_sig)` / `IUI_MATCH(val, mount_fn, ud)` handles multi-tab / routed views cleanly without recreating surrounding chrome.
  - `IUI_FOR(list_sig, key_fn, mount_row, ud)` reconciles items by stable 64-bit key — mounting each row once in its own scope and moving/disposing only changed keys, paired with an **$O(\text{visible})$ Virtualized Viewport** for 100,000+ rows at 144Hz.
- **Scoped Context (`iui_provide` / `iui_use_context`):** Lets theme, tokens, router, or domain stores flow cleanly down any scope hierarchy with zero globals and zero prop-drilling.
- **Zero-CPU Idle:** When no signals, springs, or animations are active, the event loop sleeps at `0%` CPU / `0%` GPU until the next OS event, timer, or async worker wake.

### 3.2 Owned DOD Layout Engine (Replacing Stock Clay)
- **Flexbox + Flex-Wrap:** True multi-line `flex-wrap` with row/column alignment, `flex-grow`/`flex-shrink`, and intrinsic text wrapping.
- **CSS Grid:** Track definitions (`rem`, `px`, `fr`, `minmax`, `auto-fit`) for responsive dashboards, galleries, and inspector tables without hand-rolled column math.
- **Dirty-Subtree Incremental Solving:** Each node caches its last `(avail_w, avail_h) -> measured(w, h)`. Clean subtrees return in $O(1)$ without re-measuring text or walking children.
- **True CSS `rem` First-Class:** Layout structs accept `iui_rem(1.5f)` directly; changing the root font size (or moving a window across mixed-DPI monitors) updates the root `rem` signal and cleanly re-solves layout in one frame.
- **Exact Live-Geometry Event Routing:** Pointer and keyboard events hit-test the live retained scene graph (respecting z-index, scroll clips, and inverse affine transforms), then run **Capture → Target → Bubble** with `stop_propagation` — completely eliminating 1-frame hit-test lag and popover click-bleed.

---

## 4. Full Post-FX & Vector GPU Pipeline (Vulkan & WebGPU/WebGL2 Parity)

Both native Vulkan and browser WebGPU/WebGL2 share the exact same `std430` GPU primitive stream and offscreen layer graph:

1. **System Typography & Gamma-Correct Text (Resolves `ISS-001` by Construction):**
   - **Dual System Font Stacks:** Automatic desktop discovery of the user's **proportional UI sans-serif** (regular / medium / semibold / bold) + **monospace code font** + **desktop default font size** (via Fontconfig + `gsettings`/XDG portal on Linux; system UI + monospace on browser).
   - **7-Step Typographic Scale:** Derived from `1rem` (`display`, `h1`, `h2`, `h3`, `body`, `small`, `code`), plus runtime zoom (`Ctrl++` / `Ctrl+-` / `Ctrl+0`).
   - **Gamma-Correct Linear Blending:** FreeType2/HarfBuzz physical-pixel glyph coverage blended in linear light (with subtle stem darkening on dark-mode light text) so text stays razor-sharp at both `1x` and fractional HiDPI (`1.25x`, `1.5x`, `2x`).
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

- **Real Text & Document Engine (`iui_doc_t`):** Growable **piece-table / gap-buffer** UTF-8 storage (handles megabytes cleanly, no 4 KB cap), cached line-offset index, HarfBuzz/Canvas shaped run cache, mouse drag + double-click word + triple-click line selection, IME preedit underline, **multi-span rich text styling** (inline bold/italic/code/links/colors), built-in pure-C11 tokenizer/syntax highlighter, clipboard, and coalesced Undo/Redo.
- **Reactive Async & Timer Runtime:** Native event-loop timer wheel + thread-safe SPSC completion queue waking the main loop via `eventfd`/`timerfd` (Linux) or microtask/timer (WASM). Background threads post typed payloads that update reactive signals directly on the UI thread with zero polling.
- **Multi-Window & Native Popups (`iui_win_t`):** One reactive `iui_app_t` context drives any number of windows — secondary `xdg_toplevel` windows and compositor-positioned `xdg_popup` menus/tooltips/selects that escape parent window bounds cleanly (falling back seamlessly to top-level viewport portals in WASM).
- **Persistent OS Accessibility Tree:** Retained semantic node table enforcing WCAG 2.2 AA+ (contrast, focus rings, reading order, hit targets, Vimium hints, Command Palette) and emitting incremental tree updates for Linux AT-SPI2 and browser ARIA mirrors.

---

## 6. Pure-C11 Authoring Ergonomics (Zero Codegen, Zero DSL)

### Example A: Reactive App with Signals, Shadows & Instant Theme Toggle
```c
#include <igniteui/igniteui.h>

typedef struct {
    iui_sig_t count;      /* int32 reactive signal */
    iui_sig_t energy;     /* float reactive signal */
    iui_sig_t label_txt;  /* derived computed string memo */
} app_model_t;

static void on_inc(iui_ev_t *ev, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    iui_sig_set_i32(ev->ctx, m->count, iui_sig_get_i32(ev->ctx, m->count) + 1);
}

static void on_toggle_theme(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx); /* Atomic signal update -> instant paint-only redraw */
}

static void compute_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    iui_str_fmt(out, "Clicks: %d  |  Energy: %d%%",
                iui_sig_get_i32(ctx, m->count),
                (int)(iui_sig_get_f32(ctx, m->energy) * 100.0f));
}

static void mount_ui(iui_ctx_t *ctx, iui_node_t root, void *ud) {
    app_model_t *m = (app_model_t *)ud;
    m->count     = iui_sig_i32(ctx, 1);
    m->energy    = iui_sig_f32(ctx, 0.72f);
    m->label_txt = iui_memo_str(ctx, compute_label, m);

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.5f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "Ignite UI v1.0", .badge = "Pure C11 DOD",
                .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2, .backdrop_blur = 16.0f,
            }) {
                /* Mounts ONCE — only this text node updates when count or energy changes! */
                IUI_TEXT_BIND(m->label_txt, &(iui_text_t){ .role = IUI_TYPE_H2 });

                IUI_SLIDER(&(iui_slider_t){ .label = "Energy", .value = m->energy });

                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Increment", .icon = IUI_ICON_PLUS,
                        .variant = IUI_BTN_SOLID, .on_click = on_inc, .ud = m,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Toggle Theme", .icon = IUI_ICON_SUN_MOON,
                        .variant = IUI_BTN_SURFACE, .on_click = on_toggle_theme,
                    });
                }
            }
        }
    }
}
```

### Example B: Solid-Style Control Flow (`IUI_SHOW`, `IUI_FOR`), Batching & Async Telemetry
```c
/* Background worker thread posts straight into a batched signal flush (zero locks in UI code) */
static void on_metrics_batch(iui_ctx_t *ctx, void *payload, void *ud) {
    metrics_t *snap = (metrics_t *)payload;
    ide_state_t *s = (ide_state_t *)ud;
    IUI_BATCH(ctx) {
        iui_sig_set_f32(ctx, s->fps_sig, snap->fps);      /* Updates only the FPS badge */
        iui_sig_set_f32(ctx, s->cpu_sig, snap->cpu_pct);  /* Updates only the sparkline */
    }
}

/* Inside mount_ui (runs ONCE — never re-executes on state updates!) */
IUI_GRID(&(iui_grid_t){ .cols = "16rem 1fr", .gap = iui_rem(1.0f), .fill = true }) {
    /* Reactive conditional sidebar with automatic scope & cleanup disposal */
    IUI_SHOW(s->sidebar_open, mount_file_tree, NULL, s);

    IUI_COL(&(iui_col_t){ .fill = true, .gap = iui_rem(0.5f) }) {
        /* Keyed tab strip: mounts each tab once, moves/disposes only changed keys */
        IUI_FOR(s->open_tabs, tab_key_fn, mount_tab_pill, s);

        IUI_CODE_EDITOR(&(iui_editor_t){
            .doc = s->active_doc, .lang = IUI_LANG_C11,
            .line_numbers = true,
        });
    }
}
```

---

## 7. Phased Execution Plan & Hard Verification Gates

Every milestone MUST pass `gcc`, `clang`, static `musl-gcc` unity build, freestanding `wasm32`, pure-C11 unit/fuzz/benchmark suites, `ignite-ui-lint`, `ignite-ui-verify`, and live interactive pointer/keyboard journeys (zero Python, zero allowlists, zero shortcuts).

| Milestone | Scope | Hard Acceptance Gate |
| :--- | :--- | :--- |
| **M0 — Snapshot & Spec** *(Done)* | Tag `v0.3.0` for Ogreland; commit `docs/architecture-v1.md` and update `ROADMAP.md` + `AGENTS.md`. | `v0.3.0` annotated tag exists; spec committed cleanly on `main`. |
| **M1 — DOD Retained Core Engine** | Generational SoA scene graph, SolidJS-inspired signal/memo/effect/scope/context/control-flow engine (`IUI_SHOW`/`IUI_SWITCH`/`IUI_FOR`/`IUI_BATCH`), owned Flexbox + Flex-Wrap + Grid dirty-subtree layout solver, Capture→Target→Bubble event router, async/timer runtime, persistent A11y tree, pure-C11 declarative builder API. | 100k-node layout & signal benchmarks + unit tests prove **0 layout work on paint-only signal updates**, diamond-glitch-free memos, zero dangling handles, exact event bubbling, scope auto-cleanup, and `0` warnings under `-Wall -Wextra -Werror` on `gcc`, `clang`, `musl-gcc`, and `wasm32`. |
| **M2 — Full Post-FX & Vector GPU Engine + Native Systems** | System font discovery (proportional sans + monospace + 7-step scale + gamma-correct HiDPI text), atomic idempotent Dark/Light theme engine, SDF drop shadows, linear/radial gradients, 2D vector path + SVG icon engine, multi-pass Kawase backdrop blur, subtree affine transforms, multi-window + `xdg_popup` on Wayland, 100% parity on WebGPU/WebGL2. | Automated Dark↔Light roundtrip pixel-diff = `0.00%` drift; crisp `1x` & `1.25x` HiDPI typography visually verified; multi-window + escaping popup + blur + shadows + vectors live-verified on Wayland & Chromium WebGPU/WebGL2. |
| **M3 — Real Text Engine, Full Component Library & DevTools** | Unlimited gap/piece-table `iui_doc_t` (drag/word/line selection, IME preedit, rich multi-span styling, C11 syntax highlighter, undo/redo, clipboard), complete retained Layers 1–3 components, upgraded pure-C11 `ignite-ui-lint`, `ignite-ui-verify`, `ignite-ui-workbench`, `ignite-ui-ctl`, `ignite-ui-schema`. | Live interactive journeys prove text editing, DnD, split panes, 100k-row virtual list, cascading menus, focus traps, Vimium hints, Command Palette, and Element Inspector with zero flicker, zero dropped clicks, and zero `[ERR]`/`[WRN]` logs. |
| **M4 — 100% Dogfooded Flagship Website, Manifesto & Docs Wiki** | Full landing page, architectural manifesto, searchable multi-page docs wiki (URL hash routing, copyable syntax-highlighted C11 snippets, live inline interactive demos), and flagship mini-IDE / telemetry showcase app — running identically in native Wayland+Vulkan and freestanding WASM. | Live-verified visually and interactively in Chromium (WebGPU + WebGL2) and native Wayland+Vulkan across all 5 responsive viewport regimes, `12/16/20 px` fonts, and Dark/Light themes with `0` WCAG violations. |
