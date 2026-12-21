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
        .subtitle     = "One plain C11 source file compiling to native Linux (Wayland + Vulkan) and browser WebAssembly.",
        .badge        = "Quick Start",
        .lead         = "Ignite UI v0.1.0 mounts each screen once instead of rebuilding your widget tree every frame. Allocate state inside the active scope with iui_scope_alloc(), declare typed reactive signals with iui_tsig_* and iui_get()/iui_set(), and start the app through iui_app_run().",
        .body_a       = "Every application builds cleanly with gcc, clang, static musl-gcc, and freestanding WebAssembly — with no templating syntax, no code generator, and no Python in any build or test.",
        .heading_b    = "Mount Once, Update Only What Changed",
        .body_b       = "Inside on_mount(), widgets register once into flat node pools. Clicking Increment or dragging a slider writes straight to the bound text or style record while the rest of the window stays untouched.",
        .code_title   = "examples/hello_app/main.c",
        .code_snippet =
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "typedef struct {\n"
            "    iui_win_t     win;\n"
            "    iui_sig_i32_t clicks;\n"
            "    iui_sig_f32_t opacity;\n"
            "    iui_sig_str_t label;\n"
            "} app_t;\n"
            "\n"
            "static void fmt_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    iui_str_fmt(out, \"Clicks: %d  |  Opacity: %d%%\",\n"
            "                (int)iui_get(ctx, a->clicks),\n"
            "                (int)(iui_get(ctx, a->opacity) * 100.0f));\n"
            "}\n"
            "\n"
            "static void on_inc(iui_ev_t *ev, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    iui_set(ev->ctx, a->clicks, iui_get(ev->ctx, a->clicks) + 1);\n"
            "    iui_toast_push(iui_win_toasts(ev->ctx, a->win), \"Incremented\", IUI_TONE_SUCCESS, 1500u);\n"
            "}\n"
            "\n"
            "static void on_mount(iui_ctx_t *ctx, iui_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    app_t *a   = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));\n"
            "    a->win     = win;\n"
            "    a->clicks  = iui_tsig_i32(ctx, 1);\n"
            "    a->opacity = iui_tsig_f32(ctx, 0.72f);\n"
            "    a->label   = iui_tmemo_str(ctx, fmt_label, a);\n"
            "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
            "        IUI_CARD(&(iui_card_t){ .title = \"Ignite UI v0.1.0\", .elev = IUI_ELEV_2 }) {\n"
            "            IUI_TEXT_BIND(a->label.sig, &(iui_text_t){ .role = IUI_TYPE_H2 });\n"
            "            IUI_SLIDER(&(iui_slider_t){ .label = \"Opacity\", .value = a->opacity.sig });\n"
            "            IUI_BUTTON(&(iui_btn_t){ .label = \"Increment\", .variant = IUI_BTN_SOLID,\n"
            "                                     .on_click = on_inc, .ud = a });\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "int main(int argc, char **argv) {\n"
            "    iui_app_desc_t d = {\n"
            "        .title = \"Hello\", .default_w = 560.0f, .default_h = 420.0f,\n"
            "        .on_mount = on_mount,\n"
            "    };\n"
            "    return iui_app_run(&d, argc, argv);\n"
            "}",
        .demo_title   = "Interactive Demo: First Reactive Card",
        .demo_caption = "Click Increment or drag Opacity — only the bound memo updates while the card stays mounted.",
    },
    /* 1: architecture */
    {
        .slug         = "architecture",
        .section      = "Core Engine",
        .title        = "Memory Layout & Generational Handles",
        .subtitle     = "Flat node arrays, safe 32-bit generational handles, and automatic scope cleanup.",
        .badge        = "Memory",
        .lead         = "Instead of allocating every widget as a separate heap object linked by raw pointers, Ignite UI keeps nodes, signals, scopes, and documents in growable flat arrays addressed by 32-bit generational handles (20-bit slot index plus 12-bit generation).",
        .body_a       = "Splitting hot arrays by phase — tree links, layout inputs, computed boxes, visual styles, and accessibility records — lets layout and rendering stream linearly through memory without chasing pointers.",
        .heading_b    = "Automatic Scope Cleanup With Zero Dangling Callbacks",
        .body_b       = "Every node, signal, memo, effect, timer, event listener, and iui_scope_alloc() block belongs to an iui_scope_t. Disposing a scope frees all attached resources in one pass, removes listeners before cleanup callbacks run, and bumps slot generations so stale handles safely return false.",
        .code_title   = "core/generational_scopes.c",
        .code_snippet =
            "/* Isolated child reactive scope with scope-owned state */\n"
            "iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));\n"
            "iui_scope_push(ctx, sc);\n"
            "\n"
            "view_state_t *st    = (view_state_t *)iui_scope_alloc(ctx, sizeof(view_state_t));\n"
            "st->count           = iui_tsig_i32(ctx, 42);\n"
            "iui_node_t temp_box = iui_node_create(ctx, IUI_NODE_BOX);\n"
            "iui_node_append(ctx, parent, temp_box);\n"
            "iui_scope_pop(ctx);\n"
            "\n"
            "/* O(k) teardown: frees st, temp_box, signals, listeners & bumps generation */\n"
            "iui_scope_dispose(ctx, sc);\n"
            "bool alive = iui_node_is_alive(ctx, temp_box); /* false — zero UAF */",
        .demo_title   = "Interactive Demo: Live SoA Pool Telemetry",
        .demo_caption = "Mount and dispose a 24-node child scope live and verify pool counts return to exact baseline.",
    },
    /* 2: reactivity */
    {
        .slug         = "reactivity",
        .section      = "Core Engine",
        .title        = "Solid-Style Signals, Memos & Control Flow",
        .subtitle     = "Diamond-glitch-free topological flushing, _Generic typed signals, IUI_SHOW, IUI_REACTIVE_SLOT & keyed IUI_FOR.",
        .badge        = "Signals",
        .lead         = "Inspired by SolidJS and written in pure ISO C11, Ignite UI tracks signal reads automatically inside memos and effects using a compact observer stack. Equality short-circuiting skips redundant downstream work, and 3-state topological marking prevents diamond glitches.",
        .body_a       = "Direct property bindings (.bg_sig, .fg_sig, .opacity_sig, .label_sig, .tone_sig, or iui_bind_*) mark only IUI_DIRTY_PAINT on the leaf node. Layout never runs on paint-only mutations — measured at 35.5 ns per update on a 100,000-node tree.",
        .heading_b    = "Declarative Reactive Control Flow",
        .body_b       = "IUI_SHOW swaps child scopes only when a boolean flips. IUI_SWITCH/IUI_MATCH drives routed views cleanly. IUI_REACTIVE_SLOT remounts a compact scoped subtree when its dependency signal changes, IUI_FOR reconciles lists by 64-bit keys, and IUI_BATCH coalesces multi-signal writes.",
        .code_title   = "core/reactive_control_flow.c",
        .code_snippet =
            "/* Atomic multi-signal batch using C11 _Generic typed signals */\n"
            "IUI_BATCH(ctx) {\n"
            "    iui_set(ctx, state->clicks, iui_get(ctx, state->clicks) + 1);\n"
            "    iui_set(ctx, state->gain, 0.85f);\n"
            "}\n"
            "\n"
            "/* Conditional subtree & reactive slot with automatic scope disposal */\n"
            "IUI_SHOW(state->show_details.sig, mount_details, NULL, state);\n"
            "IUI_REACTIVE_SLOT(state->filter.sig, mount_filtered_rows, state);\n"
            "\n"
            "/* 64-bit keyed list reconciliation (mounts each key once) */\n"
            "IUI_FOR(state->items_sig, list_count, list_key, mount_item, state);",
        .demo_title   = "Interactive Demo: IUI_SHOW, Keyed IUI_FOR & IUI_BATCH",
        .demo_caption = "Toggle the conditional branch, mutate keyed rows, or fire a paint-only pulse (0 layout passes).",
    },
    /* 3: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Styling",
        .title        = "Flexbox, Flex-Wrap, CSS Grid & rem Scaling",
        .subtitle     = "Built-in Flexbox, Flex-Wrap, and CSS Grid with dirty-subtree caching, automatic scrollbar gutters, and rem zoom.",
        .badge        = "Layout",
        .lead         = "Ignite UI ships its own zero-dependency layout engine supporting Flexbox, multi-line Flex-Wrap, CSS Grid (px, rem, %, fr, minmax, repeat(auto-fit, ...)), anchored popovers that flip inside screen edges, and scroll containers that reserve space for scrollbars automatically.",
        .body_a       = "Every node caches its last measurement for a given width, height, and font scale. Changing one leaf inside a 100,000-node tree re-measures only its ancestor chain (3 nodes in 0.08 ms) while clean subtrees return immediately.",
        .heading_b    = "First-Class rem Units & Declarative Responsive Breakpoints",
        .body_b       = "Express sizes in iui_rem() and attach .show_from_bp = IUI_FROM_BP(bp), .show_until_bp = IUI_UNTIL_BP(bp), or .stack_below_bp = IUI_BELOW_BP(bp) directly on containers and controls. Subscribe to iui_win_bp_signal(ctx, win) or scope preview containers cleanly — hidden elements leave layout, focus, and ARIA automatically.",
        .code_title   = "layout/responsive_grid.c",
        .code_snippet =
            "IUI_GRID(&(iui_grid_t){\n"
            "    .cols = \"repeat(auto-fit, minmax(14rem, 1fr))\",\n"
            "    .gap  = iui_rem(0.85f),\n"
            "    .fill = true,\n"
            "}) {\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel A\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Tracks freeze per W3C minmax rules.\", &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel B\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Collapses to 1 column cleanly on 310px viewports.\", &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "}",
        .demo_title   = "Interactive Demo: CSS Grid & Gap Playground",
        .demo_caption = "Switch grid column tracks and spacing live — solved directly by Ignite UI's owned DOD Grid engine.",
    },
    /* 4: rendering */
    {
        .slug         = "rendering",
        .section      = "Layout & Styling",
        .title        = "GPU Surfaces, Shadows, Blur & 2D Vectors",
        .subtitle     = "One shared linear-light GPU command stream driving Vulkan on Linux and WebGPU / WebGL2 in the browser.",
        .badge        = "GPU Pipeline",
        .lead         = "Native Vulkan and browser WebGPU/WebGL2 consume the exact same primitive stream compiled by iui_render_plan_compile(). Colors blend in linear light with dithering to avoid gradient banding, and pure grayscale OLED-safe text avoids colored subpixel fringes.",
        .body_a       = "Drop shadows are evaluated analytically in a single shader pass rather than blurring shadow textures. Frosted glass cards run a pooled multi-pass blur over live background pixels behind the card.",
        .heading_b    = "2D Vector Paths & Built-In Icons",
        .body_b       = "iui_vector.c flattens quadratic and cubic Bezier curves adaptively, triangulates closed shapes for fills, and expands round-capped strokes directly in C11. 32 resolution-independent icons come built in.",
        .code_title   = "render/optical_card.c",
        .code_snippet =
            "/* Frosted surface with analytical erf shadow & Dual Kawase blur */\n"
            "IUI_BOX(&(iui_box_t){\n"
            "    .layout = { .pad = iui_pad_rem(1.1f), .gap = iui_rem(0.4f) },\n"
            "    .style  = {\n"
            "        .bg_tok        = IUI_TOK_SURFACE_CARD,\n"
            "        .border_tok    = IUI_TOK_BORDER_STRONG,\n"
            "        .border_w      = 1.0f,\n"
            "        .radius_rem    = 0.75f,\n"
            "        .elev          = IUI_ELEV_3,\n"
            "        .backdrop_blur = 18.0f,\n"
            "    },\n"
            "}) {\n"
            "    IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){ .size_rem = 1.25f });\n"
            "    IUI_TEXT(\"Linear RGBA16F Frosted Surface\", &(iui_text_t){ .role = IUI_TYPE_H3 });\n"
            "}",
        .demo_title   = "Interactive Demo: Optical Post-FX Explorer",
        .demo_caption = "Adjust shadow elevation, Kawase backdrop blur radius, and gradient mode live (0 layout passes).",
    },
    /* 5: text-engine */
    {
        .slug         = "text-engine",
        .section      = "Application Systems",
        .title        = "Gap-Buffer Text Engine & Syntax Highlighting",
        .subtitle     = "Growable UTF-8 documents, O(log L) line index, Undo/Redo, IME preedit, IUI_CODE_BLOCK & pluggable languages.",
        .badge        = "iui_doc_t",
        .lead         = "Ignite UI v0.1.0 includes an application-grade text engine backed by a dynamically growable UTF-8 gap buffer tested beyond 1 MiB. There are no fixed 4 KB string ceilings anywhere in TextField or Code Editor.",
        .body_a       = "Every document maintains an incremental line-offset index, UTF-8 codepoint movement, mouse drag / double-click word / triple-click line selection, coalesced undo/redo history, IME preedit underlines, and native/browser clipboard integration.",
        .heading_b    = "Syntax Highlighting, Shell Bars & Pluggable Languages",
        .body_b       = "Built-in C11, JSON, and Shell (\"sh\" / \"bash\") highlighters emit WCAG AA+ calibrated multi-span runs, and iui_syntax_register_lang() registers custom tokenizers at runtime. Use IUI_CODE_BLOCK for multi-line snippets, IUI_SHELL_CMD for compact one-click copy terminal bars, and .overflow = IUI_TEXT_ELLIPSIS for auto-tooltip truncation.",
        .code_title   = "text/code_editor.c",
        .code_snippet =
            "iui_doc_t doc = iui_doc_create(ctx,\n"
            "    \"#include <igniteui/igniteui.h>\\n\"\n"
            "    \"int main(void) { return 0; }\\n\");\n"
            "\n"
            "IUI_CODE_EDITOR(&(iui_editor_t){\n"
            "    .doc = doc, .lang = IUI_LANG_C11, .line_numbers = true,\n"
            "    .h = iui_rem(14.0f), .a11y_label = \"C11 live editor\",\n"
            "});\n"
            "\n"
            "IUI_CODE_BLOCK(&(iui_code_block_t){\n"
            "    .title = \"config.json\", .lang_name = \"json\",\n"
            "    .code = \"{\\\"version\\\": \\\"0.1.0\\\"}\", .copy_button = true, .show_copy_toast = true,\n"
            "});",
        .demo_title   = "Interactive Demo: Editable C11 Gap-Buffer Editor",
        .demo_caption = "Type directly in the editor, select text, or test Undo / Redo / Copy against iui_doc_t.",
    },
    /* 6: components */
    {
        .slug         = "components",
        .section      = "Application Systems",
        .title        = "Retained Layers 1-3 Component Reference",
        .subtitle     = "38 retained controls, shell terminal bars, virtual lists, split panes, trees, DnD, modals, drawers, custom GPU shaders, and lazy window services.",
        .badge        = "38 Widgets",
        .lead         = "Every component in iui_components.h (under include/igniteui/core/) is built atop the retained SoA scene graph and fine-grained signals. Components mount once, clean up via iui_on_cleanup, and enforce WCAG hit-target minimums (>= 24x24 px) automatically.",
        .body_a       = "Layer 1 covers buttons, icon buttons, badges, chip flows, spring checkboxes/switches, radios, H/V sliders, tabs, segmented controls, selects, progress bars/rings, accordions, breadcrumbs, code blocks, and shell command bars. Layer 2 adds resizable split panes, sortable tables, vector sparklines, 100k virtual lists, collapsible trees, and DnD lists.",
        .heading_b    = "Layer 3 Overlays & Lazy Window Services",
        .body_b       = "Frosted modals with focus traps, side drawers, anchored flip-clamped popovers, cascading context menus, tooltips, and toasts follow a strict Escape stack. Obtain built-in overlays on demand via iui_win_toasts(), iui_win_palette(), iui_win_hints(), and iui_win_inspector().",
        .code_title   = "components/controls_sampler.c",
        .code_snippet =
            "IUI_TABS(&(iui_tabs_t){ .labels = tabs, .count = 3u, .active = active_tab.sig });\n"
            "IUI_SELECT(&(iui_select_t){ .label = \"Target\", .options = opts, .count = 3u, .selected = sel.sig });\n"
            "IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"144Hz Springs\", .checked = sw.sig });\n"
            "IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = \"Load\", .value = prog.sig });\n"
            "\n"
            "/* Lazy per-window toast stack — zero manual teardown */\n"
            "iui_toast_push(iui_win_toasts(ctx, win), \"Saved\", IUI_TONE_SUCCESS, 1800u);",
        .demo_title   = "Interactive Demo: Layers 1-3 Component Sampler",
        .demo_caption = "Exercise tabs, select dropdown, switch, progress ring, accordion, and frosted modal/drawer/popover.",
    },
    /* 7: accessibility */
    {
        .slug         = "accessibility",
        .section      = "Craft & Quality",
        .title        = "Accessibility, Keyboard Nav & Live Auditor",
        .subtitle     = "Automatic WCAG contrast checks, keyboard focus management, Command Palette, Vimium Hints, and Element Inspector.",
        .badge        = "Accessibility",
        .lead         = "Accessibility in Ignite UI is checked at runtime, not left to memory. Every interactive control records its role, state, label, and reading order in a persistent accessibility tree audited by iui_audit_window().",
        .body_a       = "Theme tokens compute contrast in linear light (iui_wcag_contrast, iui_wcag_on_color) so readable text stays at or above 4.5:1 across all four built-in color palettes.",
        .heading_b    = "Full Keyboard Operation Out of the Box",
        .body_b       = "Every window gets logical Tab focus rings (shown when navigating by keyboard), a Ctrl+K Command Palette, Ctrl+J Vimium-style link hints, and a Ctrl+Shift+I Element Inspector built straight into core.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* Exact IEC 61966-2-1 WCAG contrast check in pure C11 */\n"
            "const iui_tokens_t *tok = iui_ctx_tokens(ctx);\n"
            "float cr = iui_wcag_contrast(tok->fg_primary, tok->surface_card);\n"
            "\n"
            "/* Runtime geometric overflow + WCAG 2.2 AA+ auditor (--audit-json) */\n"
            "iui_audit_report_t rep;\n"
            "iui_audit_report_init(&rep, iui_alloc_default());\n"
            "bool passed = iui_audit_window(ctx, win, &rep); /* 0 issues == pass */\n"
            "iui_audit_report_free(&rep);",
        .demo_title   = "Interactive Demo: Live WCAG 2.2 AA+ Contrast & Overlays",
        .demo_caption = "Switch themes in the top bar to watch live linearized contrast ratios update, or open built-in overlays.",
    },
    /* 8: backends-devtools */
    {
        .slug         = "backends-devtools",
        .section      = "Craft & Quality",
        .title        = "Backends, Live Automation & Hot-Reload Workbench",
        .subtitle     = "Pluggable backends for Linux and WebAssembly, Playwright-grade live control, and shared hot-reload windows.",
        .badge        = "CLI Toolchain",
        .lead         = "Core library files in include/igniteui/core/ and src/core/ contain zero OS, graphics, font, or image headers. Platform backends plug into iui_backend_vtable_t so native Linux (Wayland + Vulkan) and browser WebAssembly share 100% of app logic, layout, and rendering.",
        .body_a       = "Every developer tool ships inside one compiled C11 binary (`bin/igni`, plus a 278 KB static musl build `bin/musl/igni` for CI) with JSON output and zero Python. Use `igni ctl run` to drive any app headlessly in one command: query visible `locators` with rects and cursors, test hover delays with `wait`, drag sliders via `drag-label`, check clipboard and routes, run assertions (`assert-visible`, `assert-cursor`, `assert-tooltip-hidden`, `assert-pixel-changed`), and capture cropped (`screenshot-node`) or full scrolled pages (`screenshot-full`).",
        .heading_b    = "Shared Live Hot-Reload Workbench for Humans & Agents",
        .body_b       = "Run `igni workbench --module build/flagship_site_mod.so --ctl-sock /tmp/ignite-live.sock` to open one live Wayland window that hot-reloads compiled `.so` views in ~1 ms while keeping your active route and widget state. Both a human at the keyboard and an automated agent over `igni ctl` can inspect, navigate, edit, and send `reload` to that exact same live window.",
        .code_title   = "tools/live_automation_loop.sh",
        .code_snippet =
            "# 1. One-command headless Playwright-grade check with full-page capture\n"
            "igni ctl run --bin ./bin/ignite-ui-site --size 1280x760 --cmd '\n"
            "  assert-audit; assert-cursor \"Themes\" pointer;\n"
            "  wait 100; assert-tooltip-hidden; wait 400; assert-tooltip-visible \"palettes\";\n"
            "  drag-label \"Corner Radius\" 0.2 0.85; screenshot-full /tmp/site_full.png\n"
            "'\n"
            "\n"
            "# 2. Shared live hot-reload window (human + agent on one socket)\n"
            "make flagship-mod\n"
            "igni workbench --module build/flagship_site_mod.so --ctl-sock /tmp/live.sock &\n"
            "igni ctl --sock /tmp/live.sock route \"#/studio\"\n"
            "igni ctl --sock /tmp/live.sock reload && igni ctl --sock /tmp/live.sock assert-audit",
        .demo_title   = "Platform & Target Reference",
        .demo_caption = "Compare native Linux Wayland + Vulkan, browser WebAssembly, and static musl builds.",
    },
};

static const site_doc_page_t *site_get_doc_page(uint32_t idx) {
    if (idx >= SITE_DOC_COUNT) idx = 0u;
    return &g_site_docs[idx];
}

/* ==================== 5 Real v0.1.0 C11 Source Examples for Developer Studio ==================== */

static const site_studio_file_t g_studio_files[SITE_STUDIO_FILE_COUNT] = {
    {
        .id     = 2u,
        .name   = "hello_app.c",
        .path   = "examples/hello_app/main.c",
        .badge  = "C11",
        .source =
            "/* Ignite UI v0.1.0 — Unified Native + WASM Hello App (M9 Ergonomics) */\n"
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "typedef struct {\n"
            "    iui_win_t      win;\n"
            "    iui_sig_i32_t  count;\n"
            "    iui_sig_f32_t  opacity;\n"
            "    iui_sig_str_t  status_txt;\n"
            "} hello_state_t;\n"
            "\n"
            "static void compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    hello_state_t *s = (hello_state_t *)ud;\n"
            "    iui_str_fmt(out, \"Clicks: %d  |  Opacity: %d%%\",\n"
            "                (int)iui_get(ctx, s->count),\n"
            "                (int)(iui_get(ctx, s->opacity) * 100.0f));\n"
            "}\n"
            "\n"
            "static void on_inc(iui_ev_t *ev, void *ud) {\n"
            "    hello_state_t *s = (hello_state_t *)ud;\n"
            "    iui_set(ev->ctx, s->count, iui_get(ev->ctx, s->count) + 1);\n"
            "    iui_toast_push(iui_win_toasts(ev->ctx, s->win), \"Counter incremented\", IUI_TONE_SUCCESS, 1500u);\n"
            "}\n"
            "\n"
            "static void mount_hello(iui_ctx_t *ctx, iui_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    hello_state_t *s = (hello_state_t *)iui_scope_alloc(ctx, sizeof(hello_state_t));\n"
            "    s->win        = win;\n"
            "    s->count      = iui_tsig_i32(ctx, 1);\n"
            "    s->opacity    = iui_tsig_f32(ctx, 0.72f);\n"
            "    s->status_txt = iui_tmemo_str(ctx, compute_status, s);\n"
            "\n"
            "    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {\n"
            "        IUI_BOX(&(iui_box_t){\n"
            "            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.0f) },\n"
            "            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },\n"
            "        }) {\n"
            "            IUI_CARD(&(iui_card_t){ .title = \"Ignite UI v0.1.0\", .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2 }) {\n"
            "                IUI_TEXT_BIND(s->status_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true });\n"
            "                IUI_SLIDER(&(iui_slider_t){ .label = \"Opacity\", .value = s->opacity.sig });\n"
            "                IUI_BUTTON(&(iui_btn_t){ .label = \"Increment\", .variant = IUI_BTN_SOLID, .on_click = on_inc, .ud = s });\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "int main(int argc, char **argv) {\n"
            "    iui_app_desc_t d = { .title = \"Ignite UI v0.1.0 — Hello\", .default_w = 560.0f, .default_h = 460.0f, .on_mount = mount_hello };\n"
            "    return iui_app_run(&d, argc, argv);\n"
            "}\n",
    },
    {
        .id     = 3u,
        .name   = "sysmon.c",
        .path   = "examples/sysmon/main.c",
        .badge  = "Linux",
        .source =
            "/* Ignite UI v0.1.0 — Linux System Monitor (/proc/stat, /proc/meminfo, /proc/<pid>) */\n"
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "static void on_sample_timer(iui_ctx_t *ctx, void *ud) {\n"
            "    sysmon_t *s = (sysmon_t *)ud;\n"
            "    if (iui_get(ctx, s->paused)) return;\n"
            "    float cpu = read_proc_cpu_pct(s);\n"
            "    float mem = read_proc_mem_pct(s);\n"
            "    push_ring(s->cpu_hist, 32u, cpu);\n"
            "    push_ring(s->mem_hist, 32u, mem);\n"
            "    IUI_BATCH(ctx) {\n"
            "        iui_set(ctx, s->cpu_pct, cpu / 100.0f);\n"
            "        iui_set(ctx, s->mem_pct, mem / 100.0f);\n"
            "        iui_set(ctx, s->spark_ver, iui_get(ctx, s->spark_ver) + 1);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* Inside mount_sysmon(): scope-owned 1000ms timer & zero-layout sparkline updates */\n"
            "/* iui_timer_every(ctx, 1000u, on_sample_timer, s); */\n"
            "/* IUI_SPARKLINE(&(iui_sparkline_t){ .samples = s->cpu_hist, .count = 32u, .version_sig = s->spark_ver.sig }); */\n",
    },
    {
        .id     = 4u,
        .name   = "notes.c",
        .path   = "examples/notes/main.c",
        .badge  = "App",
        .source =
            "/* Ignite UI v0.1.0 — File-Backed Gap-Buffer Notes Editor */\n"
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "static void compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    notes_t *n = (notes_t *)ud;\n"
            "    int32_t idx = iui_get(ctx, n->active_idx);\n"
            "    iui_doc_t doc = n->items[idx].body_doc;\n"
            "    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, doc));\n"
            "    iui_str_fmt(out, \"%u words  |  %u lines  |  %u chars\",\n"
            "                count_words(ctx, doc), iui_doc_line_count(ctx, doc), iui_doc_len(ctx, doc));\n"
            "}\n"
            "\n"
            "/* Scope-owned note lifecycle + IUI_REACTIVE_SLOT editor switching + --file load/save */\n"
            "/* IUI_CODE_EDITOR(&(iui_editor_t){ .doc = note->body_doc, .line_numbers = true, .fill = true }); */\n",
    },
    {
        .id     = 5u,
        .name   = "reactive_signals.c",
        .path   = "examples/reactive_signals.c",
        .badge  = "Signals",
        .source =
            "/* SolidJS-Inspired Glitch-Free Signals, Memos & Causal Tracing in Pure ISO C11 */\n"
            "#include <igniteui/igniteui.h>\n"
            "\n"
            "typedef struct { iui_sig_i32_t a, b, sum, doubled; } diamond_t;\n"
            "\n"
            "static int32_t compute_sum(iui_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    return iui_get(ctx, d->a) + iui_get(ctx, d->b);\n"
            "}\n"
            "\n"
            "static int32_t compute_doubled(iui_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    /* Topological flush guarantees this runs ONCE per IUI_BATCH */\n"
            "    return iui_get(ctx, d->sum) * 2;\n"
            "}\n"
            "\n"
            "void update_atomic(iui_ctx_t *ctx, diamond_t *d, int32_t x, int32_t y) {\n"
            "    iui_trace_set_enabled(ctx, true);\n"
            "    IUI_BATCH(ctx) {\n"
            "        iui_set(ctx, d->a, x);\n"
            "        iui_set(ctx, d->b, y);\n"
            "    }\n"
            "}\n",
    },
    {
        .id     = 6u,
        .name   = "Makefile",
        .path   = "Makefile",
        .badge  = "Build",
        .source =
            "# Ignite UI v0.1.0 — Zero-Python Pure-C11 Multi-Target Build\n"
            "STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes\n"
            "\n"
            "# 1. Build against installed SDK (after `make install`)\n"
            "app: main.c\n"
            "    cc $(STRICT_C11) main.c $$(pkg-config --cflags --libs igniteui) -o app\n"
            "\n"
            "# 2. Native Linux Wayland + Vulkan examples\n"
            "make -j all examples\n"
            "\n"
            "# 3. Freestanding wasm32 (Zero Emscripten, WebGPU WGSL + WebGL2)\n"
            "make wasm-site\n",
    },
};

static const site_studio_file_t *site_get_studio_file(uint32_t idx) {
    if (idx >= SITE_STUDIO_FILE_COUNT) idx = 0u;
    return &g_studio_files[idx];
}

#endif /* IGNITE_FLAGSHIP_SITE_DOCS_DATA_H */
