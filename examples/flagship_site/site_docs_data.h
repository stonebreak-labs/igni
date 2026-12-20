#ifndef IGNITE_FLAGSHIP_SITE_DOCS_DATA_H
#define IGNITE_FLAGSHIP_SITE_DOCS_DATA_H

#include "site_state.h"

/* ==================== 9 Authoritative Documentation Wiki Pages ==================== */

static const site_doc_page_t g_site_docs[SITE_DOC_COUNT] = {
    /* 0: quick-start */
    {
        .slug         = "quick-start",
        .section      = "Getting Started",
        .title        = "Quick Start & First Reactive App",
        .subtitle     = "Mount once in pure ISO C11. Ship native Wayland+Vulkan and 61 KB freestanding WASM from one source file.",
        .badge        = "5 min guide",
        .lead         = "Ignite UI v1.0 flips traditional C UI development on its head: you write a mount-once setup function using restrained ISO C11 macros and designated initializers, bind typed reactive signals directly to retained scene nodes, and let the GPU render everything at 144Hz with zero runtime VM.",
        .body_a       = "Every Ignite UI application compiles cleanly with gcc, clang, static musl-gcc, and freestanding clang --target=wasm32 -nostdlib. There is no custom templating syntax, no external DSL preprocessor, and no hidden garbage collector.",
        .heading_b    = "Mount-Once Setup, Zero Render Loops",
        .body_b       = "Inside mount_ui(), widgets register once into contiguous Struct-of-Arrays pools. When a button increments a counter or a slider drags, only the bound leaf text or GPU transform updates — the parent tree never re-executes and layout stays completely untouched on paint-only mutations.",
        .code_title   = "examples/hello_reactive.c",
        .code_snippet =
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "typedef struct { iui_sig_t clicks, energy, label; } app_t;\n"
            "\n"
            "static void fmt_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    iui_str_fmt(out, \"Clicks: %d  -  Energy: %d%%\",\n"
            "                iui_sig_get_i32(ctx, a->clicks),\n"
            "                (int)(iui_sig_get_f32(ctx, a->energy) * 100.0f));\n"
            "}\n"
            "\n"
            "static void on_inc(iui_ev_t *ev, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    iui_sig_set_i32(ev->ctx, a->clicks, iui_sig_get_i32(ev->ctx, a->clicks) + 1);\n"
            "}\n"
            "\n"
            "static void mount_ui(iui_ctx_t *ctx, iui_win_t win, app_t *a) {\n"
            "    a->clicks = iui_sig_i32(ctx, 1);\n"
            "    a->energy = iui_sig_f32(ctx, 0.72f);\n"
            "    a->label  = iui_memo_str(ctx, fmt_label, a);\n"
            "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
            "        IUI_CARD(&(iui_card_t){ .title = \"Hello Ignite\", .elev = IUI_ELEV_2 }) {\n"
            "            IUI_TEXT_BIND(a->label, &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
            "            IUI_SLIDER(&(iui_slider_t){ .label = \"Energy\", .value = a->energy });\n"
            "            IUI_BUTTON(&(iui_btn_t){ .label = \"Increment\", .variant = IUI_BTN_SOLID,\n"
            "                                     .on_click = on_inc, .ud = a });\n"
            "        }\n"
            "    }\n"
            "}",
        .demo_title   = "Live Demo: First Reactive Card",
        .demo_caption = "Click Increment or drag Energy — only the derived memo text updates while the card stays mounted.",
    },
    /* 1: architecture */
    {
        .slug         = "architecture",
        .section      = "Core Engine",
        .title        = "DOD Memory & Generational Handles",
        .subtitle     = "Zero raw widget pointers, zero pointer-chasing, zero dangling callbacks, geometric SoA growth.",
        .badge        = "SoA Pools",
        .lead         = "Classic retained C/C++ toolkits allocate every widget as a separate heap object linked by raw pointers. Ignite UI replaces object graphs with growable contiguous Struct-of-Arrays (SoA) pools addressed by 32-bit generational handles: 20-bit slot index (1M capacity) packed with a 12-bit generation counter.",
        .body_a       = "Hot per-frame arrays stay tightly separated by execution phase: topology, layout inputs, cached layout outputs, visual styles, and persistent accessibility metadata. Layout traversals stream linearly through cache lines instead of thrashing L1/L2 on polymorphic vtable pointers.",
        .heading_b    = "Automatic Scope Ownership & Zero Leaks",
        .body_b       = "Every node, signal, memo, effect, and cleanup hook belongs to an owned iui_scope_t. Disposing a scope frees all attached slots in O(k), bumps their generations so stale handles fail safely in O(1), and guarantees zero leaked subscriptions under ASan + LSan.",
        .code_title   = "core/generational_scopes.c",
        .code_snippet =
            "/* Create an isolated child reactive scope */\n"
            "iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));\n"
            "iui_scope_push(ctx, sc);\n"
            "\n"
            "iui_sig_t  temp_sig  = iui_sig_i32(ctx, 42);\n"
            "iui_node_t temp_node = iui_node_create(ctx, IUI_NODE_BOX);\n"
            "iui_node_append(ctx, parent, temp_node);\n"
            "iui_scope_pop(ctx);\n"
            "\n"
            "/* O(k) teardown: frees node + signal + bumps generation */\n"
            "iui_scope_dispose(ctx, sc);\n"
            "/* Stale handles safely return false — zero use-after-free! */\n"
            "bool alive = iui_node_is_alive(ctx, temp_node); /* false */",
        .demo_title   = "Live Demo: Real SoA Pool Telemetry Inspector",
        .demo_caption = "Mount and dispose a 24-node child scope live and watch live pool counts return to exact baseline.",
    },
    /* 2: reactivity */
    {
        .slug         = "reactivity",
        .section      = "Core Engine",
        .title        = "Solid-Style Signals, Memos & Control Flow",
        .subtitle     = "Diamond-glitch-free topological flushing, IUI_SHOW, keyed IUI_FOR, and atomic IUI_BATCH.",
        .badge        = "35 ns Flush",
        .lead         = "Inspired by SolidJS and adapted cleanly to ISO C11, Ignite UI tracks signal reads automatically inside memos and effects using a lightweight active-observer stack. Equality short-circuiting prevents redundant downstream work, and 3-state topological marking eliminates diamond glitches.",
        .body_a       = "Direct property bindings (iui_bind_opacity, iui_bind_bg_color, iui_bind_rotate, iui_bind_scale) mark ONLY IUI_DIRTY_PAINT on the exact leaf node. Layout never runs when a signal mutates visual state — verified at 35.5 ns per update on a 100,000-node scene.",
        .heading_b    = "Declarative Reactive Control Flow",
        .body_b       = "IUI_SHOW swaps child scopes only when a boolean flips. IUI_SWITCH/IUI_MATCH drives routed views like this website without remounting surrounding chrome. IUI_FOR reconciles lists by stable 64-bit keys, and IUI_BATCH coalesces multi-signal writes into a single atomic flush.",
        .code_title   = "core/reactive_control_flow.c",
        .code_snippet =
            "/* Atomic multi-signal batch — downstream memos flush ONCE */\n"
            "IUI_BATCH(ctx) {\n"
            "    iui_sig_set_i32(ctx, state->clicks, prev + 1);\n"
            "    iui_sig_set_f32(ctx, state->gain, 0.85f);\n"
            "}\n"
            "\n"
            "/* Conditional subtree with automatic scope cleanup */\n"
            "IUI_SHOW(state->show_details, mount_details, NULL, state);\n"
            "\n"
            "/* 64-bit keyed list reconciliation (mounts each key once) */\n"
            "IUI_FOR(state->items_sig, list_count, list_key, mount_item, state);",
        .demo_title   = "Live Demo: IUI_SHOW + Keyed IUI_FOR + IUI_BATCH",
        .demo_caption = "Toggle the conditional branch, add/shuffle keyed rows, or fire a paint-only pulse (0 layout passes!).",
    },
    /* 3: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Styling",
        .title        = "Flexbox, Flex-Wrap, CSS Grid & rem Scaling",
        .subtitle     = "Owned DOD layout solver with dirty-subtree caching, W3C minmax track freezing, and WCAG 200% zoom.",
        .badge        = "Owned Solver",
        .lead         = "Ignite UI v1.0 ships its own zero-dependency DOD layout engine supporting Flexbox, multi-line Flex-Wrap, CSS Grid (px, rem, %, fr, minmax, repeat(auto-fit, ...)), absolute/anchored flip-clamped overlays, and scroll containers with dedicated scrollbar gutters.",
        .body_a       = "Every node caches its last (avail_w, avail_h, rem_px) measurement. When a single leaf changes inside a 100,000-node tree, dirty-subtree propagation visits only the affected ancestor chain (3 nodes in 0.08 ms) while clean subtrees return in O(1).",
        .heading_b    = "First-Class CSS rem & 5 Viewport Regimes",
        .body_b       = "All layout dimensions are expressed in iui_rem() and responsive switches use iui_breakpoint(tok, avail_w) (XS < 24rem up to XL >= 64rem). Changing base font size from 12px to 20px or zooming to 150% re-solves cleanly in one frame with zero horizontal overflow.",
        .code_title   = "layout/responsive_grid.c",
        .code_snippet =
            "IUI_GRID(&(iui_grid_t){\n"
            "    .cols = \"repeat(auto-fit, minmax(14rem, 1fr))\",\n"
            "    .gap  = iui_rem(0.85f),\n"
            "    .fill = true,\n"
            "}) {\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel A\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Tracks freeze per W3C minmax rules.\", NULL);\n"
            "    }\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel B\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Automatically collapses cleanly on 310px viewports.\", NULL);\n"
            "    }\n"
            "}",
        .demo_title   = "Live Demo: Interactive CSS Grid & Gap Playground",
        .demo_caption = "Switch grid column tracks and spacing live — solved directly by Ignite UI's owned DOD Grid engine.",
    },
    /* 4: rendering */
    {
        .slug         = "rendering",
        .section      = "Layout & Styling",
        .title        = "Optical SDF, Shadows, Kawase Blur & 2D Vectors",
        .subtitle     = "Linear-light RGBA16F compositing across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00.",
        .badge        = "Full Post-FX",
        .lead         = "Both native Linux Vulkan and browser WebGPU/WebGL2 consume the exact same 256-byte std430 primitive stream compiled by iui_render_plan_compile(). Every pixel blends in linear light with blue-noise dithering so gradients never band.",
        .body_a       = "Drop shadows are evaluated analytically in a single quad using the Gaussian error function (erf) — crisp at any elevation without multi-pass blur overhead. Frosted glass surfaces trigger a pooled multi-pass Dual Kawase downsample/upsample pyramid over live behind-glass pixels.",
        .heading_b    = "Pure-C11 2D Vector Tessellation & Built-in Icons",
        .body_b       = "iui_vector.c flattens quadratic/cubic Beziers adaptively, triangulates concave fills via ear-clipping with AA fringe expansion, and strokes round caps/joins natively in core C11. 32 crisp vector icons ship built-in with zero external SVG runtime.",
        .code_title   = "render/optical_card.c",
        .code_snippet =
            "/* Frosted glass card over a multi-stop linear gradient */\n"
            "IUI_BOX(&(iui_box_t){\n"
            "    .layout = { .pad = iui_pad_rem(1.1f), .gap = iui_rem(0.4f) },\n"
            "    .style  = {\n"
            "        .bg_tok        = IUI_TOK_SURFACE_CARD,\n"
            "        .border_tok    = IUI_TOK_BORDER_STRONG,\n"
            "        .border_w      = 1.0f,\n"
            "        .radius_rem    = 0.75f,\n"
            "        .elev          = IUI_ELEV_3,   /* analytical erf shadow */\n"
            "        .backdrop_blur = 18.0f,        /* Dual Kawase frosted blur */\n"
            "    },\n"
            "}) {\n"
            "    IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){ .size_rem = 1.25f });\n"
            "    IUI_TEXT(\"Linear RGBA16F Frosted Surface\", &(iui_text_t){ .role = IUI_TYPE_H3 });\n"
            "}",
        .demo_title   = "Live Demo: Interactive Optical Post-FX Explorer",
        .demo_caption = "Adjust shadow elevation, Kawase backdrop blur radius, and gradient mode in real time (0 layout passes!).",
    },
    /* 5: text-engine */
    {
        .slug         = "text-engine",
        .section      = "Application Systems",
        .title        = "Gap-Buffer Text Engine & Syntax Highlighting",
        .subtitle     = "Unlimited UTF-8 documents, O(log L) line index, coalesced Undo/Redo, IME preedit, and WCAG C11 tokens.",
        .badge        = "iui_doc_t",
        .lead         = "Ignite UI v1.0 includes a genuine application-grade text engine backed by a dynamically growable UTF-8 gap buffer tested beyond 1 MiB. There are zero fixed 4 KB string ceilings anywhere in TextField or Code Editor.",
        .body_a       = "Every document maintains an incremental line-offset index, UTF-8 codepoint movement, mouse drag / double-click word / triple-click line selection, coalesced undo/redo history, IME preedit composition underlines, and clipboard integration on both Wayland and browser WASM.",
        .heading_b    = "Built-In Pure-C11 Syntax Highlighter",
        .body_b       = "iui_syntax_highlight_line() tokenizes C11 keywords, types, preprocessor directives, comments, numbers, and string literals into WCAG 2.2 AA+ verified multi-span runs that adapt automatically to Obsidian Dark and Alabaster Light themes.",
        .code_title   = "text/code_editor.c",
        .code_snippet =
            "iui_doc_t doc = iui_doc_create(ctx,\n"
            "    \"#include <igniteui/igniteui.h>\\n\"\n"
            "    \"int main(void) { return 0; }\\n\");\n"
            "\n"
            "IUI_CODE_EDITOR(&(iui_editor_t){\n"
            "    .doc          = doc,\n"
            "    .lang         = IUI_LANG_C11,\n"
            "    .line_numbers = true,\n"
            "    .h            = iui_rem(14.0f),\n"
            "    .a11y_label   = \"C11 live editor\",\n"
            "});",
        .demo_title   = "Live Demo: Editable C11 Gap-Buffer Code Editor",
        .demo_caption = "Type directly in the editor below, select text, or click Undo / Redo / Copy to test iui_doc_t live.",
    },
    /* 6: components */
    {
        .slug         = "components",
        .section      = "Application Systems",
        .title        = "Retained Layers 1-3 Component Reference",
        .subtitle     = "28+ production controls, virtual lists, split panes, trees, DnD, modals, drawers, and cascading menus.",
        .badge        = "28+ Widgets",
        .lead         = "Every component in iui_components.h (under include/igniteui/core/) is built purely on top of the retained SoA scene graph and fine-grained signals. Components mount once, clean up automatically via iui_on_cleanup, and enforce WCAG hit-target minimums (>= 24x24 px) out of the box.",
        .body_a       = "Layer 1 covers buttons, icon buttons, badges, chip flows, spring checkboxes/switches, radios, H/V sliders, tabs, segmented controls, selects, progress bars/rings, accordions, and breadcrumbs. Layer 2 adds resizable split panes, sortable tables, normalized-viewBox vector sparklines, 100k virtual lists, collapsible trees, and drag-and-drop lists.",
        .heading_b    = "Layer 3 Overlays & Escape Hierarchy",
        .body_b       = "Frosted modals with automatic focus traps, side drawers, anchored flip-clamped popovers, cascading context menus, viewport-clamped tooltips, and toast notifications coordinate through a strict Escape dismissal stack.",
        .code_title   = "components/controls_sampler.c",
        .code_snippet =
            "IUI_TABS(&(iui_tabs_t){ .labels = tabs, .count = 3u, .active = active_tab });\n"
            "IUI_SELECT(&(iui_select_t){ .label = \"Target\", .options = opts, .count = 3u, .selected = sel });\n"
            "IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"144Hz Springs\", .checked = sw_sig });\n"
            "IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = \"Build\", .value = prog_sig });\n"
            "\n"
            "IUI_MODAL(&(iui_modal_t){ .title = \"Frosted Dialog\", .open = modal_open }) {\n"
            "    IUI_TEXT(\"Focus is trapped cleanly inside until dismissed.\", NULL);\n"
            "}",
        .demo_title   = "Live Demo: Interactive Layers 1-3 Component Sampler",
        .demo_caption = "Interact with tabs, select dropdown, switch, progress ring, accordion, and frosted modal/drawer/popover.",
    },
    /* 7: accessibility */
    {
        .slug         = "accessibility",
        .section      = "Craft & Quality",
        .title        = "WCAG 2.2 AA+, Keyboard Nav & Inspector",
        .subtitle     = "Linearized IEC 61966-2-1 contrast math, persistent A11y tree, Command Palette, Vimium Hints & Inspector.",
        .badge        = "WCAG 2.2 AA+",
        .lead         = "Accessibility in Ignite UI is an enforced invariant, not an afterthought. Every interactive widget registers semantic roles, states, labels, and reading order into a persistent accessibility tree that emits incremental diffs to Linux AT-SPI2 and browser ARIA mirrors.",
        .body_a       = "Theme tokens are derived through exact linearized IEC 61966-2-1 luminance math (iui_wcag_contrast, iui_wcag_on_color, iui_wcag_adapt_fg) guaranteeing >= 4.5:1 normal text and >= 3.0:1 large text contrast across Obsidian Dark and Alabaster Light.",
        .heading_b    = "Universal Keyboard Ergonomics",
        .body_b       = "Every app gets logical Tab/Shift+Tab focus rings (visible only in keyboard mode), Ctrl+K Fuzzy Command Palette, Ctrl+J / f Vimium hint overlays, and Ctrl+Shift+I interactive Element Inspector built straight into core C11.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* Exact IEC 61966-2-1 WCAG contrast check in pure C11 */\n"
            "const iui_tokens_t *tok = iui_ctx_tokens(ctx);\n"
            "float cr = iui_wcag_contrast(tok->fg_primary, tok->surface_card);\n"
            "\n"
            "/* Runtime WCAG 2.2 AA+ layout & contrast auditor (--audit-json) */\n"
            "iui_audit_report_t rep;\n"
            "iui_audit_report_init(&rep, iui_alloc_default());\n"
            "bool passed = iui_audit_window(ctx, win, &rep); /* 0 issues == pass */\n"
            "iui_audit_report_free(&rep);",
        .demo_title   = "Live Demo: Real-Time WCAG 2.2 AA+ Contrast & Overlays",
        .demo_caption = "Toggle Dark/Light theme in the top bar to watch live linearized contrast ratios update, or open built-in overlays.",
    },
    /* 8: backends-devtools */
    {
        .slug         = "backends-devtools",
        .section      = "Craft & Quality",
        .title        = "Backends, Freestanding WASM & Pure-C11 DevTools",
        .subtitle     = "Clean vtable ABI for Wayland+Vulkan & WASM WebGPU/WebGL2, plus zero-Python lint/verify/workbench/ctl.",
        .badge        = "Zero Python",
        .lead         = "include/igniteui/core/ and src/core/ contain zero OS, POSIX, Wayland, Vulkan, font, or image headers. Platform backends plug into iui_backend_vtable_t cleanly so Linux Wayland+Vulkan and freestanding wasm32 share 100% of application logic, layout, reactivity, and visual craft.",
        .body_a       = "On Linux, Ignite UI discovers system fonts via gsettings/Fontconfig (Adwaita Sans + Adwaita Mono + variable-font weights + HarfBuzz shaping), renders on iGPU with 0 MiB idle dGPU VRAM, sleeps at 0% idle CPU via poll/timerfd, and supports multi-window xdg_toplevel + escaping xdg_popup.",
        .heading_b    = "Zero-Python Verification Toolchain",
        .body_b       = "Five pure-C11 developer tools enforce quality mechanically: ignite-ui-lint (static core-isolation & rem linter), ignite-ui-verify (parallel 30-case viewport x font x theme WCAG matrix), ignite-ui-workbench (.so hot-reload host), ignite-ui-ctl (live Unix socket semantic driver + pixel-diff), and ignite-ui-schema.",
        .code_title   = "tools/verify_pipeline.sh",
        .code_snippet =
            "# 1. Static core-isolation & rem design-system lint (0 findings)\n"
            "./bin/ignite-ui-lint include/igniteui/core/*.h src/core/*.c examples/flagship_site/*.h\n"
            "\n"
            "# 2. Parallel 30-case WCAG 2.2 AA+ matrix (5 viewports x 3 fonts x Dark/Light)\n"
            "./bin/ignite-ui-verify --bin ./bin/ignite-ui-site \\\n"
            "  --viewports 310x620,450x540,760x620,1040x700,1280x760 \\\n"
            "  --fonts 12,16,20 --themes dark,light\n"
            "\n"
            "# 3. Freestanding wasm32 build (zero Emscripten, WebGPU + WebGL2)\n"
            "make wasm",
        .demo_title   = "Live Reference: Platform & Toolchain Matrix",
        .demo_caption = "Compare Native Wayland+Vulkan, Freestanding WASM, and Static musl targets — click any row to inspect.",
    },
};

static const site_doc_page_t *site_get_doc_page(uint32_t idx) {
    if (idx >= SITE_DOC_COUNT) idx = 0u;
    return &g_site_docs[idx];
}

/* ==================== 5 Real Ignite UI Source Files for Studio Mini-IDE ==================== */

static const site_studio_file_t g_studio_files[SITE_STUDIO_FILE_COUNT] = {
    {
        .id     = 3u,
        .name   = "main.c",
        .path   = "examples/studio/main.c",
        .badge  = "C11",
        .source =
            "/* Ignite UI v1.0 — Dual-Target Native + Freestanding WASM Entry */\n"
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "typedef struct {\n"
            "    iui_sig_t fps_sig;\n"
            "    iui_sig_t theme_label;\n"
            "    iui_doc_t editor_doc;\n"
            "} studio_ctx_t;\n"
            "\n"
            "static void on_build_click(iui_ev_t *ev, void *ud) {\n"
            "    studio_ctx_t *s = (studio_ctx_t *)ud;\n"
            "    /* Paint-only signal update: 0 layout passes! */\n"
            "    iui_sig_set_f32(ev->ctx, s->fps_sig, 144.0f);\n"
            "}\n"
            "\n"
            "static void studio_mount(iui_ctx_t *ctx, iui_win_t win, studio_ctx_t *s) {\n"
            "    s->fps_sig = iui_sig_f32(ctx, 144.0f);\n"
            "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
            "        IUI_CARD(&(iui_card_t){ .title = \"Ignite Studio\", .elev = IUI_ELEV_2 }) {\n"
            "            IUI_BUTTON(&(iui_btn_t){\n"
            "                .label = \"Run Pipeline\", .icon = IUI_ICON_PLAY,\n"
            "                .variant = IUI_BTN_SOLID, .on_click = on_build_click, .ud = s,\n"
            "            });\n"
            "        }\n"
            "    }\n"
            "}\n",
    },
    {
        .id     = 4u,
        .name   = "signals.c",
        .path   = "src/core/signals_demo.c",
        .badge  = "DOD",
        .source =
            "/* SolidJS-Inspired Fine-Grained Reactivity in Pure ISO C11 */\n"
            "#include <igniteui/core/iui_signal.h>\n"
            "\n"
            "typedef struct { iui_sig_t a, b, sum, double_sum; } diamond_t;\n"
            "\n"
            "static int32_t compute_sum(iui_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    return iui_sig_get_i32(ctx, d->a) + iui_sig_get_i32(ctx, d->b);\n"
            "}\n"
            "\n"
            "static int32_t compute_double(iui_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    /* Diamond-glitch-free: evaluates exactly ONCE per batch! */\n"
            "    return iui_sig_get_i32(ctx, d->sum) * 2;\n"
            "}\n"
            "\n"
            "void update_atomic(iui_ctx_t *ctx, diamond_t *d, int32_t x, int32_t y) {\n"
            "    IUI_BATCH(ctx) {\n"
            "        iui_sig_set_i32(ctx, d->a, x);\n"
            "        iui_sig_set_i32(ctx, d->b, y);\n"
            "    }\n"
            "}\n",
    },
    {
        .id     = 6u,
        .name   = "grid_layout.c",
        .path   = "src/core/grid_demo.c",
        .badge  = "Grid",
        .source =
            "/* Owned DOD Layout Engine: Flexbox + Flex-Wrap + CSS Grid */\n"
            "#include <igniteui/core/iui_builder.h>\n"
            "\n"
            "void mount_dashboard(iui_ctx_t *ctx, iui_node_t root) {\n"
            "    IUI_MOUNT(ctx, root) {\n"
            "        IUI_GRID(&(iui_grid_t){\n"
            "            .cols = \"repeat(auto-fit, minmax(16rem, 1fr))\",\n"
            "            .gap  = iui_rem(0.85f),\n"
            "            .fill = true,\n"
            "        }) {\n"
            "            IUI_CARD(&(iui_card_t){ .title = \"CPU Latency\", .badge = \"0.08 ms\" }) {\n"
            "                IUI_TEXT(\"Dirty-subtree solver skips clean nodes in O(1).\", NULL);\n"
            "            }\n"
            "            IUI_CARD(&(iui_card_t){ .title = \"Virtual Scroll\", .badge = \"100k rows\" }) {\n"
            "                IUI_TEXT(\"O(visible) viewport mounts only ~16 rows at 144Hz.\", NULL);\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n",
    },
    {
        .id     = 7u,
        .name   = "post_fx.c",
        .path   = "src/backends/post_fx_demo.c",
        .badge  = "GPU",
        .source =
            "/* Full Post-FX & 2D Vector GPU Pipeline (Vulkan / WebGPU / WebGL2) */\n"
            "#include <igniteui/core/iui_vector.h>\n"
            "\n"
            "void build_vector_emblem(iui_ctx_t *ctx, iui_node_t node) {\n"
            "    const iui_tokens_t *tok = iui_ctx_tokens(ctx);\n"
            "    iui_path_t p;\n"
            "    iui_path_init(&p, iui_alloc_default());\n"
            "    iui_path_move_to(&p, 12.0f, 2.0f);\n"
            "    iui_path_cubic_to(&p, 18.0f, 6.5f, 21.0f, 12.0f, 12.0f, 22.0f);\n"
            "    iui_path_cubic_to(&p,  3.0f, 12.0f, 6.0f, 6.5f, 12.0f, 2.0f);\n"
            "    iui_path_close(&p);\n"
            "    iui_node_set_vector(ctx, node, p.cmds, p.count,\n"
            "                        iui_rgba_a(tok->accent, 0.30f),\n"
            "                        tok->accent_fg, 2.0f);\n"
            "    iui_node_set_vector_viewbox(ctx, node, 24.0f, 24.0f);\n"
            "    iui_path_free(&p);\n"
            "}\n",
    },
    {
        .id     = 8u,
        .name   = "Makefile",
        .path   = "Makefile",
        .badge  = "make",
        .source =
            "# Ignite UI v1.0 — Zero-Python Pure-C11 Multi-Target Build\n"
            "STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes\n"
            "\n"
            "# 1. Native Linux Wayland + Vulkan (144Hz, 0 MiB idle dGPU VRAM)\n"
            "bin/ignite-ui-site: examples/flagship_site/main.c libigniteui_native.a\n"
            "    $(CC) $(NATIVE_CFLAGS) $< $(NATIVE_LIB) $(CORE_LIB) -o $@ $(WL_LIBS)\n"
            "\n"
            "# 2. Freestanding wasm32 (Zero Emscripten, WebGPU WGSL + WebGL2)\n"
            "site/ignite_site.wasm: examples/flagship_site/main.c\n"
            "    clang --target=wasm32 -Os -nostdlib -c $< -o build/wasm_site.o\n"
            "    rust-lld -flavor wasm --no-entry --gc-sections --strip-all ... -o $@\n",
    },
};

static const site_studio_file_t *site_get_studio_file(uint32_t idx) {
    if (idx >= SITE_STUDIO_FILE_COUNT) idx = 0u;
    return &g_studio_files[idx];
}

#endif /* IGNITE_FLAGSHIP_SITE_DOCS_DATA_H */
