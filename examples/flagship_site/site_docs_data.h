#ifndef IGNITE_FLAGSHIP_SITE_DOCS_DATA_H
#define IGNITE_FLAGSHIP_SITE_DOCS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#undef SITE_DOC_COUNT
#define SITE_DOC_COUNT          14u
#define SITE_DOC_HANDBOOK_COUNT 13u
#define SITE_DOC_API_IDX        13u

/* ==================== 13-Chapter Reactive UI Handbook + Auto-Generated API Reference ==================== */

static const site_doc_page_t g_site_docs[SITE_DOC_COUNT] = {
    /* 00: quick-start */
    {
        .slug         = "quick-start",
        .section      = "Getting Started",
        .title        = "Quick Start & Your First App",
        .subtitle     = "Go from an empty directory to a reactive C11 app that builds for native Linux and WebAssembly from one source file.",
        .badge        = "Ch. 01",
        .lead         = "Every Ignite UI program follows the same rhythm: build the widget tree once inside `on_mount()`, store changing state in signals, and let the engine update only the nodes that read those signals. There is no templating syntax, no code generator, and no virtual DOM.",
        .body_a       = "Every highlighted identifier in this handbook (like `iui_app_run()` or `iui_scope_alloc()`) opens an inline Quick-Doc popover with its header-extracted signature and parameters.",
        .heading_b    = "A Complete 56-Line Reactive App",
        .body_b       = "This file includes only `<igniteui/igniteui.h>`. Calling `iui_app_run()` links Wayland+Vulkan on Linux or WebGPU/WebGL2 in WebAssembly automatically, and wrapping the card in a padded `IUI_BOX` with `.wrap = true` keeps it clean down to 310px.",
        .code_title   = "main.c",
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
            "    iui_toast_push(iui_win_toasts(ev->ctx, a->win),\n"
            "                   \"Incremented\", IUI_TONE_SUCCESS, 1500u);\n"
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
            "        IUI_BOX(&(iui_box_t){\n"
            "            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,\n"
            "                        .pad = iui_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },\n"
            "            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },\n"
            "        }) {\n"
            "            IUI_CARD(&(iui_card_t){ .title = \"First Reactive App\",\n"
            "                                    .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2 }) {\n"
            "                IUI_TEXT_BIND(a->label.sig, &(iui_text_t){\n"
            "                    .role = IUI_TYPE_H2, .wrap = true, .fixed_box = true,\n"
            "                });\n"
            "                IUI_SLIDER(&(iui_slider_t){ .label = \"Opacity\", .value = a->opacity.sig });\n"
            "                IUI_BUTTON(&(iui_btn_t){ .label = \"Increment\", .variant = IUI_BTN_SOLID,\n"
            "                                         .on_click = on_inc, .ud = a });\n"
            "            }\n"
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
        .demo_title   = "Try It Live: Your First Reactive Card",
        .demo_caption = "Click Increment or drag the slider. Only the bound summary updates while the card stays mounted.",
    },

    /* 01: mental-model */
    {
        .slug         = "mental-model",
        .section      = "Getting Started",
        .title        = "Mental Model: Mount Once, Never Diff",
        .subtitle     = "What runs when a user clicks a button, and why Ignite UI separates paint updates from layout work.",
        .badge        = "Ch. 02",
        .lead         = "In Ignite UI, your mount function runs once when a view opens. Every update after that writes a signal and touches only the exact nodes subscribed to it.",
        .body_a       = "Immediate-mode toolkits rebuild every widget on every frame; Virtual DOM libraries re-run component functions and diff two trees to guess what changed. Fine-grained reactivity skips both by keeping the retained tree alive and wiring data straight to node properties.",
        .heading_b    = "Paint-Only Writes vs. Structural Branches",
        .body_b       = "Notice the two buttons below. Clicking `Dim Card` writes `.opacity_sig` and skips the layout solver completely; clicking `Toggle Note` flips `IUI_SHOW`, which mounts or disposes a child scope and re-measures only its ancestor chain.",
        .code_title   = "mental_model/trace_click.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_f32_t  opacity;    /* Paint-only: 0 layout passes */\n"
            "    iui_sig_bool_t show_note;  /* Structural: swaps an owned scope */\n"
            "} card_state_t;\n"
            "\n"
            "static void on_dim(iui_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    float next = (iui_get(ev->ctx, s->opacity) > 0.7f) ? 0.45f : 1.0f;\n"
            "    iui_set(ev->ctx, s->opacity, next);\n"
            "}\n"
            "\n"
            "static void on_toggle_note(iui_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    iui_set(ev->ctx, s->show_note, !iui_get(ev->ctx, s->show_note));\n"
            "}\n"
            "\n"
            "static void mount_note(iui_ctx_t *ctx, iui_node_t parent, void *ud) {\n"
            "    (void)ud;\n"
            "    IUI_MOUNT(ctx, parent) {\n"
            "        IUI_TEXT(\"Mounted only while show_note is true.\", &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "}\n"
            "\n"
            "static void mount_panel(iui_ctx_t *ctx, iui_node_t root, void *ud) {\n"
            "    (void)ud;\n"
            "    card_state_t *s = (card_state_t *)iui_scope_alloc(ctx, sizeof(card_state_t));\n"
            "    s->opacity   = iui_tsig_f32(ctx, 1.0f);\n"
            "    s->show_note = iui_tsig_bool(ctx, false);\n"
            "    IUI_MOUNT(ctx, root) {\n"
            "        IUI_BOX(&(iui_box_t){\n"
            "            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.6f), .pad = iui_pad_rem(1.0f) },\n"
            "            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .opacity_sig = s->opacity.sig },\n"
            "        }) {\n"
            "            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {\n"
            "                IUI_BUTTON(&(iui_btn_t){ .label = \"Dim Card (0 Layout)\", .on_click = on_dim, .ud = s });\n"
            "                IUI_BUTTON(&(iui_btn_t){ .label = \"Toggle Note\", .variant = IUI_BTN_SURFACE,\n"
            "                                         .on_click = on_toggle_note, .ud = s });\n"
            "            }\n"
            "            IUI_SHOW(s->show_note.sig, mount_note, NULL, s);\n"
            "        }\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Paint-Only vs. Layout Tracer",
        .demo_caption = "Compare toggling a tint change (0 layout passes) against mounting or removing a real row (+1 layout pass).",
    },

    /* 02: architecture */
    {
        .slug         = "architecture",
        .section      = "Core Engine",
        .title        = "Nodes, Handles & Scopes",
        .subtitle     = "Flat Struct-of-Arrays pools, 32-bit generational handles, scope ownership, and zero-global Scoped Context.",
        .badge        = "Ch. 03",
        .lead         = "Classic C and C++ toolkits allocate every widget separately with `malloc()` and link them with raw pointers. Close a panel while a callback or timer still holds a pointer to a child label, and the next tick corrupts memory or crashes.",
        .body_a       = "Ignite UI replaces raw widget pointers with two primitives: flat growable arrays split by execution phase, and 32-bit generational handles owned by reactive scopes (`iui_scope_t`).",
        .heading_b    = "Under the Hood: Manual Scope Teardown & Cleanup",
        .body_b       = "Most views never call `iui_scope_create()` directly because `IUI_SHOW`, `IUI_SWITCH`, and `IUI_MODAL` manage scopes for you. Here is what they do under the hood, including `iui_on_cleanup()` for releasing external resources.",
        .code_title   = "core/generational_scopes.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_i32_t count;\n"
            "    void         *external_buf;\n"
            "} temp_state_t;\n"
            "\n"
            "static void free_external_buf(void *ud) {\n"
            "    temp_state_t *st = (temp_state_t *)ud;\n"
            "    free(st->external_buf);\n"
            "    st->external_buf = NULL;\n"
            "}\n"
            "\n"
            "static void demo_temp_scope(iui_ctx_t *ctx, iui_node_t parent) {\n"
            "    /* What IUI_SHOW and IUI_MODAL do under the hood */\n"
            "    iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));\n"
            "    iui_scope_push(ctx, sc);\n"
            "\n"
            "    temp_state_t *st = (temp_state_t *)iui_scope_alloc(ctx, sizeof(temp_state_t));\n"
            "    st->count        = iui_tsig_i32(ctx, 42);\n"
            "    st->external_buf = malloc(1024u);\n"
            "    iui_on_cleanup(ctx, free_external_buf, st);\n"
            "\n"
            "    iui_node_t box = iui_node_create(ctx, IUI_NODE_BOX);\n"
            "    iui_node_append(ctx, parent, box);\n"
            "    iui_scope_pop(ctx);\n"
            "\n"
            "    /* Cancels listeners, runs free_external_buf(), frees st, destroys box & bumps generation */\n"
            "    iui_scope_dispose(ctx, sc);\n"
            "    bool alive = iui_node_is_alive(ctx, box); /* false: stale handle safely no-ops */\n"
            "    (void)alive;\n"
            "}",
        .demo_title   = "Try It Live: Scope Allocation & Pool Telemetry",
        .demo_caption = "Mount and immediately dispose a 24-node child scope. Watch live pool counts snap back to baseline with zero leaks.",
    },

    /* 03: signals */
    {
        .slug         = "signals",
        .section      = "Core Engine",
        .title        = "Signals, Memos & Effects",
        .subtitle     = "Automatic dependency tracking, diamond-glitch-free memos, typed vs. untyped signals, and atomic batches.",
        .badge        = "Ch. 04",
        .lead         = "A signal holds one changing value: a boolean, integer, float, string, color, or pointer. Whenever a memo or effect reads a signal, Ignite UI records that dependency on an internal observer stack so you never write manual subscribe or unsubscribe calls.",
        .body_a       = "When a value changes, downstream memos evaluate in topological order so derived values never expose half-updated intermediate state, and equal outputs short-circuit before touching the UI.",
        .heading_b    = "A Reactive Cart With Memos & `IUI_BATCH`",
        .body_b       = "Watch how `mount_cart()` wires `iui_tmemo_i32()` and `iui_tmemo_str()` straight to `IUI_TEXT_BIND`, while `apply_bundle()` groups two writes inside `IUI_BATCH` so both memos recompute once.",
        .code_title   = "core/signals_and_memos.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_i32_t price;\n"
            "    iui_sig_i32_t qty;\n"
            "    iui_sig_i32_t subtotal; /* Derived int32 memo */\n"
            "    iui_sig_str_t summary;  /* Derived string memo bound to text */\n"
            "} cart_t;\n"
            "\n"
            "static int32_t calc_subtotal(iui_ctx_t *ctx, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    return iui_get(ctx, c->price) * iui_get(ctx, c->qty);\n"
            "}\n"
            "\n"
            "static void fmt_summary(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    iui_str_fmt(out, \"%d items  |  $%d total\",\n"
            "                (int)iui_get(ctx, c->qty), (int)iui_get(ctx, c->subtotal));\n"
            "}\n"
            "\n"
            "static void apply_bundle(iui_ev_t *ev, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    IUI_BATCH(ev->ctx) {\n"
            "        iui_set(ev->ctx, c->price, 15);\n"
            "        iui_set(ev->ctx, c->qty,   4);\n"
            "    }\n"
            "}\n"
            "\n"
            "static void mount_cart(iui_ctx_t *ctx, iui_node_t root) {\n"
            "    cart_t *c   = (cart_t *)iui_scope_alloc(ctx, sizeof(cart_t));\n"
            "    c->price    = iui_tsig_i32(ctx, 12);\n"
            "    c->qty      = iui_tsig_i32(ctx, 2);\n"
            "    c->subtotal = iui_tmemo_i32(ctx, calc_subtotal, c);\n"
            "    c->summary  = iui_tmemo_str(ctx, fmt_summary, c);\n"
            "    IUI_MOUNT(ctx, root) {\n"
            "        IUI_TEXT_BIND(c->summary.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .fixed_box = true });\n"
            "        IUI_BUTTON(&(iui_btn_t){ .label = \"Apply Bundle\", .on_click = apply_bundle, .ud = c });\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Price x Qty Cart Memo & IUI_BATCH",
        .demo_caption = "Bump Price or Qty individually, then click Apply Bundle to write both inside IUI_BATCH and watch the subtotal memo run once with 0 layout passes.",
    },

    /* 04: control-flow */
    {
        .slug         = "control-flow",
        .section      = "Core Engine",
        .title        = "Conditional Views, Lists & Virtualization",
        .subtitle     = "Swap branches, tabs, 64-bit keyed lists, and 100,000-row virtualized viewports with exact callback signatures.",
        .badge        = "Ch. 05",
        .lead         = "Because `on_mount()` runs once at startup, an ordinary C `if` statement or `for` loop only decides initial structure. To add, swap, or reorder widgets when signals change later, Ignite UI provides five scope-owned structural primitives.",
        .body_a       = "Pick the narrowest tool for the job: `IUI_SHOW` for booleans, `IUI_SWITCH` for tabs and routes, `IUI_REACTIVE_SLOT` for compact remounting slices, keyed `IUI_FOR` for dynamic lists, and `IUI_VLIST` for thousands of rows.",
        .heading_b    = "Exact Callback Signatures for `IUI_FOR` & `IUI_VLIST`",
        .body_b       = "Notice the difference: `IUI_FOR` passes a reactive `index_sig` to each keyed row so moving a row never remounts it, while `IUI_VLIST` passes `(uint32_t index, uint64_t key)` directly for only the visible viewport slice.",
        .code_title   = "core/control_flow.c",
        .code_snippet =
            "/* IUI_FOR callbacks: mutate array in place, then call iui_sig_notify(ctx, list_sig) */\n"
            "static uint32_t task_count(const void *ptr, void *ud) {\n"
            "    (void)ud;\n"
            "    return ((const task_list_t *)ptr)->count;\n"
            "}\n"
            "static uint64_t task_key(const void *ptr, uint32_t idx, void *ud) {\n"
            "    (void)ud;\n"
            "    return ((const task_list_t *)ptr)->items[idx].id; /* Stable 64-bit ID */\n"
            "}\n"
            "static void mount_task_row(iui_ctx_t *ctx, iui_node_t parent,\n"
            "                           uint64_t key, iui_sig_t index_sig, void *ud) {\n"
            "    (void)index_sig;\n"
            "    task_list_t *list = (task_list_t *)ud;\n"
            "    IUI_MOUNT(ctx, parent) {\n"
            "        IUI_TEXT(find_task_label(list, key), &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "}\n"
            "\n"
            "/* IUI_VLIST callbacks: mounts only ~" IUI_BENCH_VSCROLL_MOUNTED_STR " visible rows out of 100k */\n"
            "static uint64_t log_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }\n"
            "static void mount_log_row(iui_ctx_t *ctx, iui_node_t row_box,\n"
            "                          uint32_t idx, uint64_t key, void *ud) {\n"
            "    (void)key; (void)ud;\n"
            "    char line[48];\n"
            "    snprintf(line, sizeof(line), \"Log entry #%u\", (unsigned)idx);\n"
            "    IUI_MOUNT(ctx, row_box) { IUI_TEXT(line, &(iui_text_t){ .monospace = true }); }\n"
            "}\n"
            "\n"
            "/* Inside your view mount function: */\n"
            "IUI_FOR(state->list_sig, task_count, task_key, mount_task_row, &state->tasks);\n"
            "IUI_VLIST(&(iui_vlist_t){\n"
            "    .total_count = state->log_count.sig, .row_height_rem = 2.25f,\n"
            "    .key_fn = log_key, .mount_row = mount_log_row, .ud = state, .h = iui_rem(16.0f),\n"
            "});",
        .demo_title   = "Try It Live: IUI_SHOW & 64-Bit Keyed IUI_FOR",
        .demo_caption = "Toggle the conditional branch, add rows, or rotate keys. Existing keyed rows stay mounted and keep their identity.",
    },

    /* 05: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Graphics",
        .title        = "Layout, Flexbox, Grid & rem",
        .subtitle     = "Constraint-based Flexbox, Flex-Wrap, CSS Grid, bounded scrolling, and rem breakpoints from 310px to ultrawide.",
        .badge        = "Ch. 06",
        .lead         = "Reliable UI layout describes constraints rather than guessing pixel coordinates. Ignite UI includes its own Flexbox, multi-line Flex-Wrap, and CSS Grid solver with first-class `rem` units so one layout scales cleanly from 310px tiles to 200% font zoom.",
        .body_a       = "Every node caches its measurement for `(avail_w, avail_h, rem_px)`. Editing one label inside a 100,000-node tree re-measures only its ancestor chain (" IUI_BENCH_SUBTREE_VISITS_STR " visits in " IUI_BENCH_SUBTREE_MS_STR ") while clean branches return in O(1).",
        .heading_b    = "Responsive Grid, Breakpoint Stacking & Bounded Scroll",
        .body_b       = "Combine `IUI_GRID` with `.stack_below_bp` and `.show_from_bp` for adaptive layouts, and always place `IUI_SCROLL` inside a bounded height (like `.h = iui_rem(14.0f)` or a `.fill = true` parent) so it has a viewport to scroll against.",
        .code_title   = "layout/responsive_grid.c",
        .code_snippet =
            "/* Header row stacks into a column automatically below 34rem (IUI_BP_MD) */\n"
            "IUI_ROW(&(iui_row_t){\n"
            "    .gap = iui_rem(0.75f), .w = iui_pct(100.0f),\n"
            "    .stack_below_bp = IUI_BELOW_BP(IUI_BP_MD),\n"
            "}) {\n"
            "    IUI_TEXT(\"Storage Overview\", &(iui_text_t){ .role = IUI_TYPE_H2, .wrap = true });\n"
            "    IUI_BUTTON(&(iui_btn_t){ .label = \"Export\", .show_from_bp = IUI_FROM_BP(IUI_BP_SM) });\n"
            "}\n"
            "\n"
            "/* Auto-fit CSS Grid: multi-column on desktop, 1-column stack at 310px */\n"
            "IUI_GRID(&(iui_grid_t){\n"
            "    .cols = \"repeat(auto-fit, minmax(14rem, 1fr))\",\n"
            "    .gap  = iui_rem(0.85f),\n"
            "}) {\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel A\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Sizes scale automatically with 1rem.\", &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "    /* Bounded scroll viewport: reserves pill scrollbar gutter automatically */\n"
            "    IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .w = iui_pct(100.0f), .h = iui_rem(12.0f) }) {\n"
            "        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.4f), .w = iui_pct(100.0f) }) {\n"
            "            IUI_TEXT(\"Scrollable list content...\", &(iui_text_t){ .wrap = true });\n"
            "        }\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: CSS Grid Tracks & Gap Playground",
        .demo_caption = "Switch column tracks and spacing live to see the built-in Grid solver reflow cells immediately.",
    },

    /* 06: rendering */
    {
        .slug         = "rendering",
        .section      = "Layout & Graphics",
        .title        = "Themes, Surfaces & Custom GPU Shaders",
        .subtitle     = "Semantic tokens, all 4 theme presets, host palette loaders, frosted glass, vectors, and custom fragment shaders.",
        .badge        = "Ch. 07",
        .lead         = "Native Linux (Vulkan) and WebAssembly (WebGPU/WebGL2) consume the exact same compiled render plan. Blending runs in linear light so anti-aliased edges stay clean, and 4-phase grayscale text matches physical-pixel sizing across OLED panels and fractional DPI scales (`1.25x`, `1.5x`).",
        .body_a       = "Use semantic tokens for automatic Dark and Light parity, add depth with analytical shadows and frosted glass, draw resolution-independent vectors with `iui_path_t`, or attach your own cross-backend fragment shader with `IUI_SHADER_CANVAS`.",
        .heading_b    = "Registering a Custom GPU Fragment Shader",
        .body_b       = "Pair SPIR-V, WGSL, and GLSL ES 3.00 inside `iui_shader_desc_t`, register it once with `iui_shader_register()`, and push up to 96 custom floats per frame into the shared 512-byte `u_ubo` block from your frame callback.",
        .code_title   = "render/optical_and_shader.c",
        .code_snippet =
            "static const iui_shader_desc_t k_viz_shader = {\n"
            "    .name             = \"spectrum_viz\",\n"
            "    .spirv_words      = k_viz_spv_words,\n"
            "    .spirv_word_count = k_viz_spv_count,\n"
            "    .wgsl_src         = k_viz_wgsl_src,\n"
            "    .glsl_es300_src   = k_viz_glsl300_src,\n"
            "};\n"
            "\n"
            "static void on_shader_frame(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {\n"
            "    (void)dt_sec;\n"
            "    viz_t *v = (viz_t *)ud;\n"
            "    /* Writes u_ubo[8..31] (up to 96 floats inside the 512 B std140 UBO, paint-only) */\n"
            "    float params[4] = { (float)(now_ms * 0.001), v->gain, v->peak, 1.0f };\n"
            "    iui_shader_canvas_set_params(ctx, v->canvas_node, params, 4u);\n"
            "}\n"
            "\n"
            "/* Mount a frosted surface and an idle-gated GPU shader canvas */\n"
            "iui_shader_t sh = iui_shader_register(ctx, &k_viz_shader);\n"
            "v->canvas_node = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){\n"
            "    .shader      = sh, .w = iui_pct(100.0f), .h = iui_rem(10.0f),\n"
            "    .radius_rem  = 0.65f, .animate_sig = v->playing.sig,\n"
            "    .on_frame    = on_shader_frame, .on_frame_ud = v,\n"
            "    .a11y_label  = \"Audio spectrum visualizer\",\n"
            "});",
        .demo_title   = "Try It Live: Shadows, Blur & Gradient Explorer",
        .demo_caption = "Adjust shadow elevation, frosted blur radius, and gradient mode live over crisp vectors.",
    },

    /* 07: text-engine */
    {
        .slug         = "text-engine",
        .section      = "Building Real Apps",
        .title        = "Text, Forms & Code Editing",
        .subtitle     = "Growable UTF-8 gap-buffer documents, multi-line text areas, inline prose chips, syntax highlighters, and mobile IME.",
        .badge        = "Ch. 08",
        .lead         = "Single-line fields (`IUI_TEXTFIELD`), multi-line prose inputs (`IUI_TEXTAREA`), and code editors (`IUI_CODE_EDITOR`) share one growable UTF-8 gap-buffer document (`iui_doc_t`) built directly into core. There is no 4 KB text ceiling: documents grow to megabytes with an incremental line index, UTF-8 word and line selection, IME preedit, and grouped undo/redo.",
        .body_a       = "For documentation and mixed copy, `IUI_PROSE` renders backtick spans as optically scaled inline code chips (88% body size with breathing insets so punctuation never crowds pill edges) and audits every chip's pill contrast automatically. Built-in tokenizers cover C11 (`IUI_LANG_C11`), JSON (`IUI_LANG_JSON`), and Shell (`IUI_LANG_SH`).",
        .heading_b    = "Leak-Free Document Lifecycle & Live Version Memo",
        .body_b       = "Notice two critical habits below: register `iui_doc_destroy()` inside `iui_on_cleanup()` so closing the view never leaks the document, and read `iui_doc_version_sig()` with `iui_sig_get_i32()` because it returns an untyped `iui_sig_t`.",
        .code_title   = "text/form_and_editor.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_ctx_t    *ctx;\n"
            "    iui_doc_t     doc;\n"
            "    iui_sig_str_t query;\n"
            "    iui_sig_str_t status;\n"
            "} editor_t;\n"
            "\n"
            "static void cleanup_editor_doc(void *ud) {\n"
            "    editor_t *e = (editor_t *)ud;\n"
            "    iui_doc_destroy(e->ctx, e->doc);\n"
            "}\n"
            "\n"
            "static void fmt_doc_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {\n"
            "    editor_t *e = (editor_t *)ud;\n"
            "    /* Untyped iui_sig_t -> read with iui_sig_get_i32(), NOT iui_get() */\n"
            "    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, e->doc));\n"
            "    iui_str_fmt(out, \"%u lines  |  %u bytes\",\n"
            "                iui_doc_line_count(ctx, e->doc), iui_doc_len(ctx, e->doc));\n"
            "}\n"
            "\n"
            "static void mount_editor(iui_ctx_t *ctx, iui_node_t root) {\n"
            "    editor_t *e = (editor_t *)iui_scope_alloc(ctx, sizeof(editor_t));\n"
            "    e->ctx    = ctx;\n"
            "    e->query  = iui_tsig_str(ctx, \"\");\n"
            "    e->doc    = iui_doc_create(ctx, \"int main(void) { return 0; }\\n\");\n"
            "    e->status = iui_tmemo_str(ctx, fmt_doc_stats, e);\n"
            "    iui_on_cleanup(ctx, cleanup_editor_doc, e);\n"
            "\n"
            "    IUI_MOUNT(ctx, root) {\n"
            "        IUI_TEXT_BIND(e->status.sig, &(iui_text_t){ .role = IUI_TYPE_SMALL });\n"
            "        IUI_CODE_EDITOR(&(iui_editor_t){\n"
            "            .doc = e->doc, .lang = IUI_LANG_C11, .line_numbers = true, .wrap = true,\n"
            "            .w = iui_pct(100.0f), .h = iui_rem(12.0f), .a11y_label = \"Source editor\",\n"
            "        });\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Editable C11 Gap-Buffer Editor",
        .demo_caption = "Type directly in the editor, drag to select text, and test Undo, Redo, and Copy against live document metrics.",
    },

    /* 08: components */
    {
        .slug         = "components",
        .section      = "Building Real Apps",
        .title        = "Components, Events & Overlays",
        .subtitle     = "Event routing, writing reusable custom C11 components, scope-owned timers, and lazy per-window overlays.",
        .badge        = "Ch. 09",
        .lead         = "All " IUI_BENCH_COMPONENT_COUNT_STR " built-in components are ordinary mount-once C functions built on the same nodes, signals, and scopes available in your own code. Browse interactive playgrounds and full prop tables for every widget in the Component Wiki (`#/components`).",
        .body_a       = "Pointer and keyboard events hit-test the live layout, descend during Capture, fire on the Target, and Bubble upward until a handler sets `ev->stop_propagation = true` on `iui_ev_t`.",
        .heading_b    = "Combining Controls, Listeners & Lazy Overlays",
        .body_b       = "Capture the current container with `iui_builder_parent()` to attach scope-owned listeners via `iui_node_on()`, and grab per-window toasts (`iui_win_toasts()`), menus (`iui_win_menu()`), and palettes (`iui_win_palette()`) on demand with zero manual teardown.",
        .code_title   = "components/overlays_and_events.c",
        .code_snippet =
            "/* Attach a scope-owned listener to the active container node */\n"
            "IUI_BOX(&(iui_box_t){\n"
            "    .layout = { .pad = iui_pad_rem(0.75f), .cursor = IUI_CURSOR_POINTER },\n"
            "    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.5f },\n"
            "}) {\n"
            "    iui_node_t card_node = iui_builder_parent(ctx);\n"
            "    iui_node_on(ctx, card_node, IUI_EV_CLICK, false, on_card_click, state);\n"
            "    IUI_TEXT(\"Click anywhere on this card\", &(iui_text_t){ .wrap = true });\n"
            "}\n"
            "\n"
            "/* Standard controls wired directly to typed signals */\n"
            "IUI_TABS(&(iui_tabs_t){ .labels = tabs, .count = 3u, .active = state->tab.sig });\n"
            "IUI_SELECT(&(iui_select_t){ .label = \"Target\", .options = opts, .count = 3u, .selected = state->sel.sig });\n"
            "IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"Smooth Scroll\", .checked = state->smooth.sig });\n"
            "\n"
            "/* Frosted modal with automatic Tab focus trap & Escape dismissal */\n"
            "IUI_MODAL(&(iui_modal_t){ .title = \"Confirm Deploy\", .open = state->modal_open.sig }) {\n"
            "    IUI_TEXT(\"Publish static WebAssembly bundle?\", &(iui_text_t){ .wrap = true });\n"
            "    IUI_BUTTON(&(iui_btn_t){ .label = \"Publish\", .variant = IUI_BTN_SOLID,\n"
            "                             .on_click = on_publish, .ud = state });\n"
            "}\n"
            "\n"
            "/* Lazy per-window toast notification */\n"
            "iui_toast_push(iui_win_toasts(ctx, win), \"Settings saved\", IUI_TONE_SUCCESS, 1800u);",
        .demo_title   = "Try It Live: Built-In Controls & Overlays Sampler",
        .demo_caption = "Switch between Controls, Progress, and Overlays tabs to exercise live widgets and modal, drawer, and popover layers.",
    },

    /* 09: routing */
    {
        .slug         = "routing",
        .section      = "Building Real Apps",
        .title        = "Routing, History & Navigation",
        .subtitle     = "Route signals, browser URL hash sync, native Linux Back/Forward events, and Command Palette indexing.",
        .badge        = "Ch. 10",
        .lead         = "Multi-screen apps stay predictable when the active page is a single integer signal feeding `IUI_SWITCH`. Navigating away disposes the outgoing page's scope before mounting the destination.",
        .body_a       = "Keep browser URLs and desktop history aligned with `iui_ctx_history_push()` and `iui_win_set_route()`. In WebAssembly, browser Back/Forward fires `iui_app_desc_t`'s `on_route`; on desktop Linux, attach listeners for `IUI_EV_NAV_BACK` and `IUI_EV_NAV_FORWARD` on the window root.",
        .heading_b    = "Unified Browser Hash & Linux Back/Forward Routing",
        .body_b       = "Share your static or heap `app_t` through `iui_app_desc_t`'s `.ud` field so `on_mount` and `on_route` see the same state, guard replays with `replaying_history`, and wire toolbar Back/Forward buttons to the reactive history signals.",
        .code_title   = "routing/history_and_palette.c",
        .code_snippet =
            "static void navigate_to(app_t *a, int32_t route_id, const char *hash, const char *title) {\n"
            "    iui_set(a->ctx, a->route, route_id);\n"
            "    if (!a->replaying_history) iui_ctx_history_push(a->ctx, hash);\n"
            "    iui_win_set_route(a->ctx, a->win, hash, title);\n"
            "}\n"
            "\n"
            "/* Browser hashchange callback wired via iui_app_desc_t.on_route (shares desc.ud) */\n"
            "static void on_route(iui_ctx_t *ctx, const char *hash, void *ud) {\n"
            "    (void)ctx;\n"
            "    app_t *a = (app_t *)ud;\n"
            "    a->replaying_history = true;\n"
            "    apply_hash_to_signal(a, hash);\n"
            "    a->replaying_history = false;\n"
            "}\n"
            "\n"
            "#ifndef __wasm__\n"
            "/* Desktop Linux Alt+Left/Right and mouse side buttons fire IUI_EV_NAV_BACK / FORWARD */\n"
            "static void on_nav_back(iui_ev_t *ev, void *ud) {\n"
            "    const char *prev = iui_ctx_history_back(ev->ctx);\n"
            "    if (prev) { on_route(ev->ctx, prev, ud); ev->stop_propagation = true; }\n"
            "}\n"
            "#endif\n"
            "\n"
            "/* In on_mount(): attach Linux nav events & index routes in Ctrl+K Command Palette */\n"
            "/* iui_node_on(ctx, root, IUI_EV_NAV_BACK, false, on_nav_back, app); */\n"
            "iui_palette_t *pal = iui_win_palette(ctx, win);\n"
            "iui_palette_add_cmd(pal, 1u, \"Navigate\", \"Settings\", \"Ctrl+,\", on_palette_cmd, app);",
        .demo_title   = "Try It Live: Reactive Route History Stack",
        .demo_caption = "Push sample routes and step Back or Forward. Buttons stay reactively synced with the history stack.",
    },

    /* 10: wcag */
    {
        .slug         = "wcag",
        .section      = "Quality & Tooling",
        .title        = "Accessibility & Mechanical Auditing",
        .subtitle     = "Persistent accessibility metadata, " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in runtime checks, 200% zoom testing, and the 1.0 WCAG 2.2 AA gate.",
        .badge        = "Ch. 11",
        .lead         = "Accessibility breaks down when teams treat it as a last-minute manual checklist. Ignite UI keeps a persistent accessibility tree alongside every node and ships " IUI_BENCH_AUDIT_RULE_COUNT_STR " runtime checks straight inside core to verify geometry, inline-span contrast, portal containment, focus rings, and keyboard targets.",
        .body_a       = "Every check runs identically in unit tests, zero-browser CI (`igni verify` and `igni audit --explore`), and the browser WASM ARIA bridge (verified at 0 `axe-core` violations across this site).",
        .heading_b    = "Running the Runtime Auditor in C11",
        .body_b       = "Call `iui_audit_window()` directly in C tests, serialize the findings to JSON with `iui_audit_write_json()`, and print or assert against `iui_str_buf_cstr()`.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* 1. Compute exact linearized WCAG 2.2 contrast ratio between two tokens */\n"
            "const iui_tokens_t *tok = iui_ctx_tokens(ctx);\n"
            "float cr = iui_wcag_contrast(tok->fg_primary, tok->surface_card);\n"
            "printf(\"Primary contrast: %.1f:1\\n\", (double)cr);\n"
            "\n"
            "/* 2. Run all " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in geometric, text, focus & contrast checks */\n"
            "iui_audit_report_t rep;\n"
            "iui_audit_report_init(&rep, iui_alloc_default());\n"
            "bool passed = iui_audit_window(ctx, win, &rep); /* true == 0 issues */\n"
            "\n"
            "/* 3. Serialize RFC 8259 JSON for CI pipelines or AI agents */\n"
            "iui_str_buf_t json;\n"
            "iui_str_buf_init(&json, iui_alloc_default());\n"
            "iui_audit_write_json(&rep, &json);\n"
            "if (!passed) puts(iui_str_buf_cstr(&json));\n"
            "\n"
            "iui_str_buf_free(&json);\n"
            "iui_audit_report_free(&rep);",
        .demo_title   = "Try It Live: Linearized Contrast & Keyboard Overlays",
        .demo_caption = "Switch themes in the top bar to watch live contrast ratios update, or trigger built-in keyboard overlays.",
    },

    /* 11: backends */
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Native Linux & WebAssembly",
        .subtitle     = "Compiling your own C11 app to both a small Linux desktop binary and a zero-bundler WebAssembly package.",
        .badge        = "Ch. 12",
        .lead         = "Ignite UI keeps its entire core engine in plain ISO C11 with zero operating-system or graphics headers. Both Linux Wayland+Vulkan and browser WebGPU/WebGL2 follow a strict Thin-Host law behind `iui_backend_vtable_t`: hosts only forward raw OS events and execute pre-computed draw commands, never duplicating interaction physics.",
        .body_a       = "Touch drag slop, rolling-window fling velocity, and inertial scroll momentum live once in pure C11 via `iui_input_touch_*`, so Wayland touchscreens and mobile browsers behave identically. One `main.c` builds into a stripped native Linux executable (" IUI_BENCH_HELLO_LINUX_STR " for Hello) and freestanding WebAssembly (" IUI_BENCH_HELLO_WASM_BR_FULL_STR ") with no Electron or bundler.",
        .heading_b    = "Building & Deploying Your Own App",
        .body_b       = "Install the SDK once with `make install` (or use the `Makefile` created by `igni init`), compile native Linux via `pkg-config`, compile WebAssembly with `make wasm`, and upload the 4 static web files anywhere.",
        .code_title   = "deploy/build_user_app.sh",
        .code_snippet =
            "# 1. Linux native build against the installed Ignite UI SDK\n"
            "# Requires dev headers: wayland-client xkbcommon vulkan freetype2 harfbuzz fontconfig libpng\n"
            "cc -std=c11 -O2 main.c $(pkg-config --static --cflags --libs igniteui) -o my_app\n"
            "\n"
            "# 2. WebAssembly build from a scaffolded project (Clang + wasm-ld, zero Emscripten)\n"
            "make -C my_app wasm\n"
            "\n"
            "# 3. Deploy to any static host (4 required items, all relative paths):\n"
            "#   index.html       (calls mountIgniteUI(canvas, { wasmUrl: \"./my_app.wasm\", shadersUrl: \"./shaders\" }))\n"
            "#   ignite_host.js   (WebGPU + WebGL2 + touch + ARIA host)\n"
            "#   shaders/         (WGSL & GLSL ES 3.00 shaders fetched at startup)\n"
            "#   my_app.wasm      (your compiled freestanding module)",
        .demo_title   = "Targets & Measured Sizes",
        .demo_caption = "Live footprints pulled directly from our build telemetry.",
    },

    /* 12: igni-cli */
    {
        .slug         = "igni-cli",
        .section      = "Quality & Tooling",
        .title        = "The igni CLI, Workbench & Agent Workflow",
        .subtitle     = "Workbench-first live hot-reload, fractional-DPI verification, native touch testing, and agent automation in one " IUI_BENCH_IGNI_MUSL_STR " C binary.",
        .badge        = "Ch. 13",
        .lead         = "Start every UI change inside `igni workbench`: edit pure C11, save, and watch route-preserving `.so` hot-reloads in under 2 ms alongside live Breakpoint (`Full`, `XS`, `SM`, `MD`, `LG`), Zoom (`100%`, `125%`, `150%`), and Dark/Light switches, the Element Inspector (`Ctrl+Shift+I`), and Figma-style inline review pins (`Ctrl+Shift+C`).",
        .body_a       = "All " IUI_BENCH_TOOL_COUNT_STR " tools live inside one zero-dependency C11 executable (`bin/igni`, " IUI_BENCH_IGNI_MUSL_STR " static `musl` for CI) with zero Python, zero Node, and zero headless browser install. Every subcommand emits `--json` so humans in `igni workbench` and coding agents driving `igni ctl` share one live window.",
        .heading_b    = "Workbench-First Live Loop & Pure-C11 Verification",
        .body_b       = "Co-develop live with `igni workbench --live`, pull open review pins via `igni ctl`, then lock the result mechanically with fractional-DPI `igni verify`, Native-vs-Browser `igni verify --wasm`, native `touch-swipe` journeys, and `igni doctor --check-drift`.",
        .code_title   = "tools/agent_workbench_loop.sh",
        .code_snippet =
            "# 1. Start in live Workbench (hot-reload, breakpoints, zoom, Inspector & review pins)\n"
            "make flagship-mod\n"
            "igni workbench --module build/flagship_site_mod.so --live \\\n"
            "  --watch examples/flagship_site --build-cmd \"make flagship-mod\" \\\n"
            "  --ctl-sock /tmp/app.sock &\n"
            "\n"
            "# 2. Read inline review pins dropped in Workbench, reload edits & resolve\n"
            "igni ctl --sock /tmp/app.sock comments --open\n"
            "igni ctl --sock /tmp/app.sock reload\n"
            "igni ctl --sock /tmp/app.sock comment-resolve 1 \"Aligned card padding & verified 0 issues\"\n"
            "\n"
            "# 3. Pure-C11 verification: fractional DPI, Native-vs-Browser WASM parity, touch & drift\n"
            "igni verify --json --bin ./bin/ignite-ui-site --view \"default:\" \\\n"
            "  --viewports 310x620,760x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light\n"
            "igni verify --bin ./bin/ignite-ui-site --wasm ./site --json\n"
            "igni ctl run --bin ./bin/ignite-ui-site --size 390x844 --cmd '\n"
            "  touch-swipe 195 620 195 220 10 16; wait 250; assert-audit\n"
            "'\n"
            "igni doctor --check-drift --json",
        .demo_title   = "Try It Live: igni Workflow & Speed Explorer",
        .demo_caption = "Switch between the four core igni workflows to inspect ready-to-copy commands and live measured timings.",
    },

    /* 13: api — Central Auto-Generated Searchable API Reference (#/docs/api) */
    {
        .slug         = "api",
        .section      = "Reference",
        .title        = "C11 API Reference",
        .subtitle     = "Every public function, macro, enum, and type extracted directly from Ignite UI's core C11 headers.",
        .badge        = "API",
        .lead         = "This reference is generated automatically from `include/igniteui/core/` by `bin/gen_api_docs` and checked against the headers on every build with zero hand-copied signatures.",
        .body_a       = "Filter by symbol name, header file, or subsystem chip below, or query any symbol from your terminal in ~" IUI_BENCH_DOC_MS_STR " with `igni doc show <symbol>`.",
        .heading_b    = "Terminal Lookup",
        .body_b       = "Run `igni doc api` for the full index or `igni doc show iui_scope_alloc` for exact signatures and parameters.",
        .code_title   = "api_lookup.sh",
        .code_snippet =
            "igni doc api\n"
            "igni doc show iui_scope_alloc\n"
            "igni doc show IUI_SHOW\n"
            "igni doc search signal",
        .demo_title   = "Auto-Generated API Catalog",
        .demo_caption = "Filter live by symbol name, header, or category.",
    },
};

static const site_doc_page_t *site_get_doc_page(uint32_t idx) {
    if (idx >= SITE_DOC_COUNT) idx = 0u;
    return &g_site_docs[idx];
}

/* ==================== Rich Editorial Handbook Metadata (Flagship Site Only) ====================
 * Guarded by SITE_NAV_COUNT (defined in site_state.h, omitted by standalone tools/ignite_ui_doc.c)
 * so tools/ compiles with zero -Wunused-const-variable warnings while sharing g_site_docs[].
 */
#ifdef SITE_NAV_COUNT

#define SITE_DOC_MAX_STEPS 5u

typedef struct {
    const char *num;
    const char *title;
    const char *body;
    const char *shell_cmd;  /* optional: ONLY for real runnable terminal commands */
    const char *code_title; /* optional: filename label for inline C11 step snippet */
    const char *code;       /* optional: ONLY for genuine multi-line C11 teaching snippets */
} site_doc_step_t;

typedef struct {
    const char     *chapter_num;
    const char     *sidebar_label;
    const char     *shell_cmd;
    const char     *shell_desc;
    const char     *steps_heading;
    uint32_t        step_count;
    site_doc_step_t steps[SITE_DOC_MAX_STEPS];
    const char     *gotcha_title;
    const char     *gotcha_body;
} site_doc_guide_t;

static const site_doc_guide_t g_site_doc_guides[SITE_DOC_COUNT] = {
    /* 00: quick-start */
    {
        .chapter_num   = "01",
        .sidebar_label = "01. Quick Start",
        .shell_cmd     = "igni init hello my_app && make -C my_app && ./my_app/my_app",
        .shell_desc    = "Scaffold, compile, and launch a standalone pure-C11 app in one command.",
        .steps_heading = "From Empty Folder to Running Everywhere",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Scaffold a standalone C11 project",
                .body  = "Running `igni init hello my_app` writes two plain files: `my_app/main.c` and `my_app/Makefile` (plus `.gitignore`). There is no package manager, no `node_modules`, and no hidden generator script. Running `make -C my_app` compiles `./my_app/my_app` directly.",
            },
            {
                .num        = "02",
                .title      = "Allocate scope-owned state inside `on_mount()`",
                .body       = "Inside `on_mount()`, allocate per-window state with `iui_scope_alloc()`, create typed signals (`iui_tsig_i32()`, `iui_tsig_f32()`), derive display strings with `iui_tmemo_str()`, and mount your widgets once inside `IUI_MOUNT`.",
                .code_title = "mount_state.c",
                .code       =
                    "app_t *a   = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));\n"
                    "a->clicks  = iui_tsig_i32(ctx, 1);\n"
                    "a->opacity = iui_tsig_f32(ctx, 0.72f);\n"
                    "a->label   = iui_tmemo_str(ctx, fmt_label, a);",
            },
            {
                .num       = "03",
                .title     = "Compile the exact same file to WebAssembly",
                .body      = "The generated `my_app/Makefile` includes a `wasm` target backed by Clang and `wasm-ld`. Because `my_app/main.c` never includes OS headers, it produces `my_app/my_app.wasm` with zero `#ifdef __wasm__` blocks.",
                .shell_cmd = "make -C my_app wasm",
            },
            {
                .num       = "04",
                .title     = "Lint and verify across screen sizes & DPI",
                .body      = "Run `igni lint` to check token and accessibility hygiene, then run `igni verify` with `--view` and `--dpi 1.0,1.25,1.5` to sweep viewports, fractional DPI, font scales, and themes mechanically before shipping.",
                .shell_cmd = "igni lint my_app/main.c && igni verify --bin ./my_app/my_app --view \"default:\" --dpi 1.0,1.25,1.5",
            },
        },
        .gotcha_title = "Never store app state on main()'s stack",
        .gotcha_body  = "On Linux, `iui_app_run()` blocks until the window closes, so a stack variable inside `main()` appears to work. In WebAssembly, `iui_app_run()` registers callbacks and returns immediately to the browser event loop, destroying `main()`'s stack frame. Always allocate per-window state with `iui_scope_alloc()` inside `on_mount()`.",
    },

    /* 01: mental-model */
    {
        .chapter_num   = "02",
        .sidebar_label = "02. Mental Model",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Tracing One Update End to End",
        .step_count    = 3u,
        .steps = {
            {
                .num        = "01",
                .title      = "Follow a counter click from 1 to 2",
                .body       = "When the user clicks `Increment`, Ignite UI hit-tests the live scene, runs `on_inc()`, and `iui_set()` writes `2` to `a->clicks`. That write wakes only `fmt_label()` (`iui_tmemo_str()`), which formats `\"Clicks: 2\"` and patches the single `IUI_TEXT_BIND` node. Your `on_mount()` function and sibling controls never run again.",
                .code_title = "click_update.c",
                .code       =
                    "/* Only readers of a->clicks wake up; on_mount() never re-executes */\n"
                    "int32_t next = iui_get(ev->ctx, a->clicks) + 1;\n"
                    "iui_set(ev->ctx, a->clicks, next); /* 1 -> 2 */",
            },
            {
                .num   = "02",
                .title = "Keep paint-only changes out of the layout solver",
                .body  = "Updating colors, `.opacity_sig` (or `iui_bind_opacity()`), hover highlights, progress fills, scroll offsets, or toggling themes (`iui_theme_toggle()`) never changes box sizes. Ignite UI marks only paint dirty (`0` layout passes, " IUI_BENCH_PAINT_NS_STR " per update) and skips layout completely.",
            },
            {
                .num   = "03",
                .title = "Sleep at 0% CPU between events",
                .body  = "Because nothing polls at 60 FPS to redraw a static window, an idle Ignite UI app blocks in the OS event loop at 0% CPU and submits zero GPU frames until the next pointer move, keypress, timer (`iui_timer_every()`), or async wake (`iui_async_post()`).",
            },
        },
        .gotcha_title = "Don't call your mount function again to refresh numbers",
        .gotcha_body  = "If you are coming from React or immediate-mode UI, your first instinct might be to call `mount_panel()` inside a click handler to show a new value. Calling a mount function twice appends a second copy of the panel! Put changing values in signals and bind them once with `IUI_TEXT_BIND` during `on_mount()`.",
    },

    /* 02: architecture */
    {
        .chapter_num   = "03",
        .sidebar_label = "03. Nodes & Scopes",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Safe Memory & Scoped Context Without a GC",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "32-bit generational handles turn stale references into safe no-ops",
                .body  = "Every `iui_node_t`, `iui_sig_t`, `iui_scope_t`, and `iui_doc_t` packs a 20-bit array slot and a 12-bit generation counter. Disposing a slot bumps its generation so `iui_node_is_alive()` returns `false` in O(1) and stale calls safely do nothing.",
            },
            {
                .num   = "02",
                .title = "Flat SoA pools keep hot data tight in cache",
                .body  = "Instead of one bloated widget struct, tree links, layout inputs, computed rectangles (`iui_rect_t`), styles, and accessibility records live in separate growable arrays. Pre-reserving with `iui_nodes_reserve()` mounts 100,000 nodes in " IUI_BENCH_MOUNT_MS_STR " (" IUI_BENCH_MOUNT_BYTES_NODE_STR "/node, " IUI_BENCH_MOUNT_RAM_STR " live).",
            },
            {
                .num   = "03",
                .title = "Scopes own every resource created inside them",
                .body  = "Every node, signal, effect, timer, event listener, and `iui_scope_alloc()` block attaches to the active `iui_scope_t`. Disposing a scope with `iui_scope_dispose()` cancels listeners first, runs `iui_on_cleanup()` hooks in LIFO order, frees scope memory, and bumps every slot generation in O(k).",
            },
            {
                .num        = "04",
                .title      = "Share stores down a subtree with `iui_provide()` & `iui_use_context()`",
                .body       = "Avoid globals and five-level `ud` prop-drilling by registering a pointer on an ancestor scope with `iui_provide()` and an `IUI_CONTEXT_KEY()`. Any descendant mounted inside that scope looks it up in O(depth) with `iui_use_context()`.",
                .code_title = "scoped_context.c",
                .code       =
                    "static iui_ctx_key_t store_key(void) {\n"
                    "    return IUI_CONTEXT_KEY(\"app_store\");\n"
                    "}\n"
                    "\n"
                    "/* In parent on_mount(): */\n"
                    "iui_provide(ctx, store_key(), store);\n"
                    "\n"
                    "/* In any deeply nested child component: */\n"
                    "store_t *s = (store_t *)iui_use_context(ctx, store_key());",
            },
        },
        .gotcha_title = "Allocate callback state in the same scope as its widget",
        .gotcha_body  = "Stale node handles safely no-op, but a raw C struct pointer passed in `ud` will dangle if it lived in a shorter-lived scope than a timer or listener that still references it. Always allocate view state with `iui_scope_alloc()` inside the exact scope that creates its widgets and timers.",
    },

    /* 03: signals */
    {
        .chapter_num   = "04",
        .sidebar_label = "04. Signals & Memos",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Typed Signals, Memos, Effects & Untracking",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Typed (`iui_sig_i32_t`) vs. Untyped (`iui_sig_t`) signals",
                .body       = "Create app signals with `iui_tsig_bool()`, `iui_tsig_i32()`, `iui_tsig_f32()`, `iui_tsig_str()`, or `iui_tsig_rgba()`. They work with `_Generic` `iui_get()` and `iui_set()`, and unwrap via `.sig` for widget specs. Core helpers like `iui_sig_ptr()`, `iui_doc_version_sig()`, `iui_theme_signal()`, and `iui_win_bp_signal()` return raw `iui_sig_t`: read those with explicit `iui_sig_get_i32()`, `iui_sig_get_bool()`, or `iui_sig_get_ptr()` (passing raw `iui_sig_t` to `iui_get()` fails to compile by design).",
                .code_title = "typed_vs_untyped.c",
                .code       =
                    "/* Typed signal: compile-time checked iui_get()/iui_set(), pass .sig to widgets */\n"
                    "iui_sig_i32_t qty = iui_tsig_i32(ctx, 2);\n"
                    "iui_set(ctx, qty, iui_get(ctx, qty) + 1);\n"
                    "\n"
                    "/* Untyped iui_sig_t from core APIs: use explicit iui_sig_get_*() */\n"
                    "int32_t rev = iui_sig_get_i32(ctx, iui_theme_signal(ctx));",
            },
            {
                .num   = "02",
                .title = "Derive values cleanly with diamond-glitch-free memos",
                .body  = "If signal `A` feeds both `B` and `C`, and memo `D` reads both, naive listener lists fire `D` twice with a stale half-updated pair. `iui_tmemo_i32()` and `iui_tmemo_str()` flush in topological order so `D` runs once (" IUI_BENCH_DIAMOND_NS_STR ") and skips downstream work when the output is unchanged.",
            },
            {
                .num   = "03",
                .title = "Coalesce multi-signal writes with `IUI_BATCH`",
                .body  = "Whenever one action updates multiple signals (such as changing both price and quantity), wrap those writes in `IUI_BATCH`. Memos and effects wait until the closing brace and flush once.",
            },
            {
                .num        = "04",
                .title      = "Run custom side effects with `IUI_UNTRACK`",
                .body       = "Prefer direct widget bindings (`.opacity_sig`, `.bg_sig`, `.disabled_sig`, `.tone_sig`, or `IUI_TEXT_BIND` with `.fixed_box = true`). When you need custom imperative sync, create a scope-owned effect with `iui_effect_create()` and wrap non-subscribing reads in `IUI_UNTRACK`.",
                .code_title = "effect_untrack.c",
                .code       =
                    "static void sync_badge(iui_ctx_t *ctx, void *ud) {\n"
                    "    cart_t *c = (cart_t *)ud;\n"
                    "    int32_t total = iui_get(ctx, c->subtotal); /* Subscribes to subtotal */\n"
                    "    IUI_UNTRACK(ctx) {\n"
                    "        /* Reads qty for logging without subscribing this effect to qty */\n"
                    "        int32_t n = iui_get(ctx, c->qty);\n"
                    "        if (total > 100) log_large_order(n, total);\n"
                    "    }\n"
                    "}\n"
                    "/* Inside on_mount(): */\n"
                    "iui_effect_create(ctx, sync_badge, c);",
            },
        },
        .gotcha_title = "Watch for effect loops and unintended text re-layout",
        .gotcha_body  = "Writing to a signal inside an `iui_effect_create()` callback that also reads that same signal can loop unless guarded by equality or `IUI_UNTRACK`. Also note that `IUI_TEXT_BIND` triggers layout whenever text length changes unless you set `.fixed_box = true` on fast-changing counters.",
    },

    /* 04: control-flow */
    {
        .chapter_num   = "05",
        .sidebar_label = "05. Views & Lists",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Choosing the Right Structural Primitive",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Toggle optional subtrees with `IUI_SHOW`",
                .body  = "Pass a boolean signal and a mount callback to `IUI_SHOW`. Nothing allocates while false; when the signal flips true, Ignite UI pushes a child scope and mounts the branch, then disposes it cleanly when the signal flips back.",
            },
            {
                .num        = "02",
                .title      = "Switch tabs with `IUI_SWITCH` or remount slices with `IUI_REACTIVE_SLOT`",
                .body       = "Use `IUI_SWITCH` with `IUI_MATCH` and `IUI_MATCH_DEFAULT` for tabs and routed pages. When a compact panel genuinely needs to rebuild whenever a filter or selection signal changes, wrap just that slice in `IUI_REACTIVE_SLOT`.",
                .code_title = "switch_and_slot.c",
                .code       =
                    "IUI_SWITCH(state->tab.sig) {\n"
                    "    IUI_MATCH(0, mount_overview, state);\n"
                    "    IUI_MATCH(1, mount_metrics,  state);\n"
                    "    IUI_MATCH_DEFAULT(mount_overview, state);\n"
                    "}\n"
                    "\n"
                    "/* Disposes prior child scope & remounts whenever filter_rev changes */\n"
                    "IUI_REACTIVE_SLOT(state->filter_rev.sig, mount_filtered_cards, state);",
            },
            {
                .num        = "03",
                .title      = "Preserve row identity with `iui_sig_ptr()` & 64-bit keyed `IUI_FOR`",
                .body       = "Store your list pointer in `iui_sig_ptr()`. After mutating your C array in place, call `iui_sig_notify()` so `IUI_FOR` moves existing mounted rows by their stable 64-bit key instead of recreating widgets or dropping keyboard focus.",
                .code_title = "notify_for.c",
                .code       =
                    "/* Mutate C array in place, then notify keyed IUI_FOR reconciler */\n"
                    "list->items[list->count++] = (task_t){ .id = next_id++, .label = \"Ship\" };\n"
                    "iui_sig_notify(ctx, state->list_sig);",
            },
            {
                .num   = "04",
                .title = "Virtualize massive datasets with `IUI_VLIST`",
                .body  = "Mounting 100,000 rows up front wastes memory when only ~25 fit on screen. `IUI_VLIST` mounts only the visible viewport plus overscan (~" IUI_BENCH_VSCROLL_MOUNTED_STR " live nodes, " IUI_BENCH_VSCROLL_US_STR " per scroll frame) with full wheel and keyboard navigation.",
            },
        },
        .gotcha_title = "Never return the array index as your `IUI_FOR` key",
        .gotcha_body  = "If your key callback returns `idx` (`0, 1, 2`) and you delete the first item, every remaining item shifts index and inherits the wrong row's widgets and focus. Always return a stable 64-bit ID stored on each record, or hash a unique string with `iui_hash_str()`.",
    },

    /* 05: layout */
    {
        .chapter_num   = "06",
        .sidebar_label = "06. Layout & Grid",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Responsive Layout From 310px to Ultrawide",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Know when to use `.fill`, `iui_grow()`, and `iui_pct()`",
                .body       = "Express spacing and caps in `iui_rem()` and `iui_pad_rem()` (reserve `iui_px()` for `<= 6px` hairlines and focus rings). Pick the right fill unit: `.fill = true` expands a container on both axes, `iui_grow()` claims remaining space along a flex row or column beside siblings, and `iui_pct()` matches the parent's inner axis directly.",
                .code_title = "sizing_units.c",
                .code       =
                    "/* Full-width row inside a column: w = 100% */\n"
                    "IUI_ROW(&(iui_row_t){ .w = iui_pct(100.0f), .gap = iui_rem(0.5f) }) {\n"
                    "    /* Search input takes remaining horizontal space beside the button */\n"
                    "    IUI_TEXTFIELD(&(iui_textfield_t){ .w = iui_grow(1.0f), .a11y_label = \"Search\" });\n"
                    "    IUI_BUTTON(&(iui_btn_t){ .label = \"Go\" });\n"
                    "}",
            },
            {
                .num   = "02",
                .title = "Use Flexbox for toolbars and CSS Grid for multi-column cards",
                .body  = "`IUI_ROW` and `IUI_COL` handle headers, action strips, and vertical stacks (add `.wrap = true` on button rows so narrow screens never overflow). For dashboards and galleries, `IUI_GRID` parses `rem`, `fr`, `minmax()`, and `repeat(auto-fit, ...)` directly.",
            },
            {
                .num   = "03",
                .title = "Attach `rem` breakpoints directly to widget specs",
                .body  = "Ignite UI classifies widths via `iui_breakpoint()` into `IUI_BP_XS` (`<24rem`), `IUI_BP_SM` (`<34rem`), `IUI_BP_MD` (`<48rem`), `IUI_BP_LG` (`<64rem`), and `IUI_BP_XL` (`>=64rem`). Attach `IUI_BELOW_BP`, `IUI_FROM_BP`, or `IUI_UNTIL_BP` on any container or control; hidden nodes leave layout, Tab order, and accessibility automatically.",
            },
            {
                .num   = "04",
                .title = "Bound scroll containers and cap line length on wide monitors",
                .body  = "`IUI_SCROLL` needs a bounded height (an explicit `iui_rem()` height or a `.fill = true` ancestor chain) to compute overflow, and reserves its scrollbar gutter automatically. On wide screens, cap prose width via `.max_w` with `iui_rem()` centered inside a full-bleed base surface.",
            },
        },
        .gotcha_title = "Forgetting `.wrap = true` causes most narrow-screen overflows",
        .gotcha_body  = "A 310px phone or narrow tile is only ~19 `rem` wide. Always set `.wrap = true` on headings, paragraphs, and button rows, or set `.overflow =` `IUI_TEXT_ELLIPSIS` on constrained single-line labels so truncated text automatically gains a hover and focus tooltip.",
    },

    /* 06: rendering */
    {
        .chapter_num   = "07",
        .sidebar_label = "07. Themes & Shaders",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Themes, Surfaces, Shaders & Hardware Scaling",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Use semantic tokens, 4 presets & custom OS palette loaders",
                .body       = "Bind colors to `iui_color_tok_t` tokens like `IUI_TOK_SURFACE_BASE`, `IUI_TOK_SURFACE_CARD`, `IUI_TOK_FG_PRIMARY`, and `IUI_TOK_ACCENT_FG`. Switch between all 4 `iui_theme_preset_t` presets (Stonebreak Dark, Studio Indigo, Stonebreak Light, Warm Paper) with `iui_theme_toggle()` (`0.0000%` roundtrip drift), or import OS colors via `iui_theme_load_with()`.",
                .code_title = "custom_theme_loader.c",
                .code       =
                    "static void load_host_accent(iui_theme_t *th, void *ud) {\n"
                    "    (void)ud;\n"
                    "    th->accent = iui_rgba_hex(\"#00d4ff\", 1.0f);\n"
                    "}\n"
                    "\n"
                    "/* Built-in presets: IUI_PRESET_STONEBREAK_DARK, IUI_PRESET_STUDIO_INDIGO,\n"
                    " *                   IUI_PRESET_STONEBREAK_LIGHT, IUI_PRESET_WARM_PAPER */\n"
                    "iui_theme_t th;\n"
                    "iui_theme_load_with(&th, true, load_host_accent, NULL);\n"
                    "iui_theme_apply_preset(ctx, IUI_PRESET_STONEBREAK_DARK);",
            },
            {
                .num   = "02",
                .title = "Add depth with SDF shadows, frosted glass & 2D vectors",
                .body  = "Shadow tiers (`iui_elev_t`: `IUI_ELEV_1`, `IUI_ELEV_2`, `IUI_ELEV_3`) render analytical Gaussian falloff in a single quad pass. Set `.backdrop_blur` for frosted glass over live content, and use `iui_path_t` or `IUI_ICON` for 4x MSAA resolution-independent vector graphics.",
            },
            {
                .num   = "03",
                .title = "Drive custom GPU fragment shaders at display refresh rate",
                .body  = "`IUI_SHADER_CANVAS` binds a fixed 512-byte `u_ubo` across Vulkan SPIR-V, WebGPU WGSL, and WebGL2 GLSL ES 3.00 (8 standard `vec4`s for rect, clip, time, DPI, and theme + 24 custom `vec4`s). Gate `iui_on_frame()` with `.animate_sig` so paused visualizers drop back to idle.",
            },
            {
                .num   = "04",
                .title = "Scale optical effects cleanly across GPUs",
                .body  = "Backends inspect renderer capabilities and sustained frame times to expose `iui_gpu_tier_t`: `IUI_GPU_TIER_FULL`, `IUI_GPU_TIER_LOW_POWER`, or `IUI_GPU_TIER_SOFTWARE`. On software renderers or constrained iGPUs, heavy blur passes and ambient backdrops automatically simplify to crisp tonal glass.",
            },
        },
        .gotcha_title = "Save frosted backdrop blur for floating chrome, not list rows",
        .gotcha_body  = "Frosted blur belongs on sidebars, popovers, modals, and floating headers. Applying `.backdrop_blur` to dozens of scrolling rows wastes GPU fill-rate on integrated graphics, and hardcoding raw RGB colors on text breaks Dark/Light contrast.",
    },

    /* 07: text-engine */
    {
        .chapter_num   = "08",
        .sidebar_label = "08. Text & Editing",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Gap-Buffer Editing, Forms & Highlighters",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Why a gap buffer keeps typing O(1) in megabyte files",
                .body  = "Inserting a byte into a flat C buffer shifts every character after the cursor. `iui_doc_t` maintains an open gap right at the caret so typing writes in O(1), paired with an incremental line index and coalesced `iui_doc_undo()` / `iui_doc_redo()`.",
            },
            {
                .num        = "02",
                .title      = "Wire forms (`IUI_TEXTFIELD`) & multi-line prose (`IUI_TEXTAREA`)",
                .body       = "Use `IUI_TEXTFIELD` with `.value_sig` and `.on_submit` for single-line forms and search bars, or `IUI_TEXTAREA` for proportional multi-line notes and comments with full selection, undo, and scroll gutters. Read committed UTF-8 text cleanly with `iui_doc_get_text()`.",
                .code_title = "form_submit.c",
                .code       =
                    "static void on_search_submit(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {\n"
                    "    search_t *s = (search_t *)ud;\n"
                    "    iui_str_buf_t buf;\n"
                    "    iui_str_buf_init(&buf, iui_alloc_default());\n"
                    "    if (iui_doc_get_text(ctx, doc, &buf)) run_search(s, iui_str_buf_cstr(&buf));\n"
                    "    iui_str_buf_free(&buf);\n"
                    "}\n"
                    "\n"
                    "IUI_TEXTFIELD(&(iui_textfield_t){\n"
                    "    .value_sig = s->query.sig, .placeholder = \"Filter files...\",\n"
                    "    .a11y_label = \"Search files\", .w = iui_pct(100.0f),\n"
                    "    .on_submit = on_search_submit, .ud = s,\n"
                    "});",
            },
            {
                .num   = "03",
                .title = "Format inline chips (`IUI_PROSE`), soft wrap & highlighters",
                .body  = "Use `IUI_PROSE` for paragraphs with optically scaled inline code chips (pill contrast checked by `iui_audit_window()`), `IUI_CODE_BLOCK` for copyable snippets, `IUI_SHELL_CMD` for terminal commands, and `IUI_CODE_EDITOR` for code editing. Enable `.wrap = true` on `IUI_CODE_EDITOR` to soft-wrap long lines with blank continuation gutters and zero horizontal scroll, or pair `.compact = true` (`IUI_TYPE_CODE_SM`) and `.flush = true` for dense edge-to-edge embedded cards. Set `.lang =` `IUI_LANG_C11`, `IUI_LANG_JSON`, or `IUI_LANG_SH`, or pass `.lang_name` for custom highlighters.",
            },
            {
                .num   = "04",
                .title = "Clipboard, IME & mobile keyboard parity",
                .body  = "`iui_clipboard_set()` works identically on Wayland and in the browser. On touch devices in WebAssembly, focusing any text field activates an accessible keyboard proxy so virtual keyboards, autocorrect, and CJK composition work naturally.",
            },
        },
        .gotcha_title = "Read doc versions with `iui_sig_get_i32()`, and destroy standalone docs",
        .gotcha_body  = "Because `iui_doc_version_sig` returns an untyped `iui_sig_t`, passing it to `iui_get()` triggers a `_Generic` compile error; always use `iui_sig_get_i32()`. Pair `iui_doc_create()` with `iui_on_cleanup()` calling `iui_doc_destroy()` so unmounting never leaks.",
    },

    /* 08: components */
    {
        .chapter_num   = "09",
        .sidebar_label = "09. Components",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Events, Custom Components, Timers & Overlays",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Trace Capture -> Target -> Bubble event routing",
                .body  = "Every pointer or key event hit-tests the live scene graph, honoring z-index, scroll clipping, and transforms. Attach scope-owned listeners with `iui_node_on()` (set `capture = true` for top-down capture or `false` for bottom-up bubbling) and set `ev->stop_propagation = true` on `iui_ev_t` to stop propagation.",
            },
            {
                .num        = "02",
                .title      = "Write reusable custom C11 components",
                .body       = "A custom component is just a C function taking `(iui_ctx_t *ctx, ...)` that mounts inside the active parent (or calls `IUI_MOUNT` on an explicit parent). Capture the current box with `iui_builder_parent()` when wiring custom click or hover listeners; check `#/components` for all " IUI_BENCH_COMPONENT_COUNT_STR " built-in widgets.",
                .code_title = "custom_metric_tile.c",
                .code       =
                    "static void mount_metric_tile(iui_ctx_t *ctx, iui_node_t parent,\n"
                    "                              const char *title, iui_sig_str_t val_sig,\n"
                    "                              iui_ev_fn on_click, void *ud) {\n"
                    "    IUI_MOUNT(ctx, parent) {\n"
                    "        IUI_BOX(&(iui_box_t){\n"
                    "            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.25f),\n"
                    "                        .pad = iui_pad_rem(0.85f), .cursor = IUI_CURSOR_POINTER },\n"
                    "            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },\n"
                    "        }) {\n"
                    "            iui_node_t tile = iui_builder_parent(ctx);\n"
                    "            if (on_click) iui_node_on(ctx, tile, IUI_EV_CLICK, false, on_click, ud);\n"
                    "            IUI_TEXT(title, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });\n"
                    "            IUI_TEXT_BIND(val_sig.sig, &(iui_text_t){ .role = IUI_TYPE_H2, .fixed_box = true });\n"
                    "        }\n"
                    "    }\n"
                    "}",
            },
            {
                .num   = "03",
                .title = "Schedule scope-owned timers & grab per-window overlays lazily",
                .body  = "Schedule repeating or one-shot ticks inside any view with `iui_timer_every()` and `iui_timer_after()` (both auto-cancel on scope disposal; for background threads, see `iui_async_post()` in Ch. 12). Fetch per-window `iui_win_toasts()`, `iui_win_tooltips()`, `iui_win_palette()`, `iui_win_menu()`, `iui_win_hints()`, and `iui_win_inspector()` on demand with zero setup structs.",
            },
            {
                .num   = "04",
                .title = "Rely on one Escape stack, focus traps & portal containment",
                .body  = "Pressing `Escape` closes the topmost floating layer in predictable order: Hints or Command Palette -> Context Menu -> `IUI_MODAL` -> `IUI_DRAWER` -> `IUI_POPOVER`. Modals trap `Tab` and restore focus on close, and every overlay clamps inside its nearest `.portal_root` container.",
            },
        },
        .gotcha_title = "Never add tooltips that just repeat visible button text",
        .gotcha_body  = "Pointer tooltips attached with `iui_tooltip_attach()` wait behind a 450 ms desktop hover delay and should reveal extra context like a shortcut or full truncated path. Always provide `.a11y_label` on every `IUI_ICON_BUTTON` so screen readers and `igni lint` can identify icon-only actions.",
    },

    /* 09: routing */
    {
        .chapter_num   = "10",
        .sidebar_label = "10. Routing & History",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Multi-Screen Navigation Across Desktop & Web",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Model your active screen as one integer signal",
                .body  = "Store your top-level route in an `iui_sig_i32_t` and mount each page inside `IUI_SWITCH`. Pass your static or heap `app_t` via `iui_app_desc_t`'s `.ud` pointer so `on_mount()` and `on_route()` share the exact same struct cleanly.",
            },
            {
                .num        = "02",
                .title      = "Wire `IUI_EV_NAV_BACK` on Linux & `on_route` in WebAssembly",
                .body       = "Call `iui_ctx_history_push()` and `iui_win_set_route()` on every user navigation. In the browser, Back/Forward fires `hashchange` into `on_route`. On Linux, `Alt+Left`/`Alt+Right` and mouse side buttons dispatch `IUI_EV_NAV_BACK` and `IUI_EV_NAV_FORWARD` to the window root; handle them inside `#ifndef __wasm__` and drive toolbar Back/Forward buttons from the `iui_history_t` reactive signals.",
                .code_title = "history_buttons.c",
                .code       =
                    "/* Reactive Back & Forward state from the built-in 64-entry history stack */\n"
                    "iui_sig_t back_sig = iui_ctx_history_can_back_sig(ctx);\n"
                    "iui_sig_t fwd_sig  = iui_ctx_history_can_forward_sig(ctx);\n"
                    "bool can_back = iui_sig_get_bool(ctx, back_sig);\n"
                    "bool can_fwd  = iui_sig_get_bool(ctx, fwd_sig);",
            },
            {
                .num   = "03",
                .title = "Keep top bars single-row with `IUI_NAV_MENU` & roving focus",
                .body  = "`IUI_NAV_MENU` renders horizontal links on desktop and collapses into a hamburger drawer on narrow windows. `IUI_TABS`, `IUI_SEGMENTED`, and `IUI_RADIO_GROUP` use roving focus so arrow keys step within the bar while `Tab` moves on to page content.",
            },
            {
                .num   = "04",
                .title = "Index screens in `Ctrl+K` Command Palette & `Ctrl+J` Jump Hints",
                .body  = "Register routes once with `iui_palette_add_cmd()` on `iui_win_palette()` (its 5th argument is an optional shortcut hint like `\"Ctrl+,\"` or `NULL`, not a URL). Users can jump anywhere with `Ctrl+K` or press `Ctrl+J` for keyboard jump hints.",
            },
        },
        .gotcha_title = "Don't push a new history entry while replaying Back or Forward",
        .gotcha_body  = "When `on_route()` or `IUI_EV_NAV_BACK` runs, guard `navigate_to()` with a `bool replaying_history` flag. Calling `iui_ctx_history_push` while replaying Back wipes out the Forward stack.",
    },

    /* 10: wcag */
    {
        .chapter_num   = "11",
        .sidebar_label = "11. Accessibility",
        .shell_cmd     = "igni audit --bin ./bin/ignite-ui-site --explore --size 1280x760 --json",
        .shell_desc    = "Run automated stateful click/Tab exploration, WCAG 2.2 AA checks, and Dark<->Light pixel roundtrip verification.",
        .steps_heading = "Automatic WCAG 2.2 AA Built Straight Into the Runtime",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Every widget maintains a persistent accessibility tree",
                .body  = "Roles via `iui_a11y_set_role()`, accessible names via `iui_a11y_set_label()`, heading levels, and live states sit right alongside the scene graph. In WebAssembly, an incremental ARIA bridge mirrors that tree to the DOM at `0` `axe-core` violations.",
            },
            {
                .num   = "02",
                .title = IUI_BENCH_AUDIT_RULE_COUNT_STR " mechanical checks run on every live solved frame",
                .body  = "`iui_audit_window()` verifies text and inline-span code chip contrast (`>= 4.5:1` against each pill background via `iui_wcag_contrast()`), control and focus-ring contrast (`>= 3:1`), `>= 24x24 px` hit targets, non-empty icon labels, horizontal and vertical overflow, universal portal-root containment (no modal, drawer, popover, or tooltip can escape its `.portal_root` container), clipped wrapped text, overlapping siblings, obscured focus, heading order, and duplicate labels.",
            },
            {
                .num   = "03",
                .title = "Closing the full 1.0 build-time WCAG 2.2 AA gate",
                .body  = "Our `1.0` target is complete build-time WCAG 2.2 AA without compromise. Queued for `1.0`: landmark roles and skip links, `1.5x` text-spacing override checks, OS High-Contrast mode, Tab-order vs. visual-order checks, native desktop screen-reader bridges (AT-SPI2, UIA, NSAccessibility), and an optional local-AI semantic audit pass (`igni audit --semantic`, queued for `1.0`) for human-judgment criteria.",
            },
            {
                .num        = "04",
                .title      = "Gate releases with `lint` -> `verify --dpi` -> `audit --explore`",
                .body       = "Run `igni lint` (" IUI_BENCH_LINT_MS_STR ") for static hygiene, `igni verify` (" IUI_BENCH_VERIFY_FAST_S_STR ") across viewports, fractional DPI (`1.0`, `1.25`, `1.5`), font scales, and themes, and `igni audit --explore` (" IUI_BENCH_AUDIT_EXPLORE_S_STR ") to exercise clicks, `Tab`, overlays, and `--reduced-motion`.",
                .shell_cmd  = "igni lint my_app/main.c && igni verify --bin ./my_app/my_app --view \"default:\" --dpi 1.0,1.25,1.5 --wcag-200 && igni audit --bin ./my_app/my_app --explore --reduced-motion",
                .code_title = "reduced_motion.c",
                .code       =
                    "/* Query or toggle prefers-reduced-motion in C11 to snap custom springs */\n"
                    "if (iui_theme_reduced_motion(ctx)) snap_panel_immediately(panel);\n"
                    "iui_theme_set_reduced_motion(ctx, true);",
            },
        },
        .gotcha_title = "Test at 200% font zoom and honor reduced motion",
        .gotcha_body  = "Layouts that look tidy at 14px often wrap or collide at 28px. Pass `--wcag-200` to `igni verify`, snap custom motion whenever reduced motion is active (`igni audit --reduced-motion`), and never use muted colors for readable text.",
    },

    /* 11: backends */
    {
        .chapter_num   = "12",
        .sidebar_label = "12. Linux & WASM",
        .shell_cmd     = "make -j release wasm && ls -lh bin/release/ site/*.wasm",
        .shell_desc    = "Compile stripped native Linux apps and standalone WebAssembly modules from one C11 tree.",
        .steps_heading = "One C11 Codebase, Two Native-Speed Targets",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Thin-Host law: raw events in, shared physics & text parity in core",
                .body  = "Core compiles as plain ISO C11 (`-std=c11`) with zero OS, Wayland, Vulkan, or font headers. Both hosts feed raw touch events (`iui_input_touch_*`) into one shared drag-slop and inertial momentum-scroll engine, and measure glyphs at the exact same rounded physical pixel size so wrapping and hit-testing match at `1.0x`, `1.25x`, and `1.5x` DPI.",
            },
            {
                .num   = "02",
                .title = "Native Linux: Wayland + Vulkan via `pkg-config`",
                .body  = "On Linux, Ignite UI talks directly to Wayland (pointer, touchscreens, keyboard, fractional scaling) and Vulkan with system font discovery (" IUI_BENCH_HELLO_LINUX_STR " stripped for Hello). Install system dev packages (`wayland-client`, `xkbcommon`, `vulkan`, `freetype2`, `harfbuzz`, `fontconfig`, `libpng`), run `make install` once, and link user apps with `pkg-config --static --cflags --libs igniteui`.",
            },
            {
                .num   = "03",
                .title = "WebAssembly: Clang to `.wasm` & mobile-safe static web shell",
                .body  = "For the web, `clang --target=wasm32 -nostdlib` + `wasm-ld` compiles your exact same C11 files straight to a freestanding `.wasm` (" IUI_BENCH_HELLO_WASM_BR_FULL_STR " for Hello, " IUI_BENCH_CORE_WASM_PAIR_STR " for core). The thin web shell sizes with dynamic `100dvh`, tracks `visualViewport` for mobile browser chrome and virtual keyboards, locks `overscroll-behavior`, and deploys as 4 static items: `index.html`, `ignite_host.js`, `shaders/`, and your `.wasm` file.",
            },
            {
                .num        = "04",
                .title      = "Keep platform I/O at the edges with `iui_async_post()`",
                .body       = "Put Linux `/proc` readers, sockets, or browser `fetch()` bridges in a small platform adapter file and post results back to the UI thread via `iui_async_post()`. It wakes the sleeping event loop safely and runs your callback inside a signal batch.",
                .code_title = "platform_edge_async.c",
                .code       =
                    "static void on_fetch_done(iui_ctx_t *ctx, void *payload, void *ud) {\n"
                    "    char *json = (char *)payload;\n"
                    "    app_t *app = (app_t *)ud;\n"
                    "    iui_set(ctx, app->status_txt, json);\n"
                    "    free(json);\n"
                    "}\n"
                    "\n"
                    "/* Called from a background pthread (Linux) or JS fetch callback (WASM) */\n"
                    "void deliver_network_result(iui_ctx_t *ctx, app_t *app, char *heap_json) {\n"
                    "    iui_async_post(ctx, on_fetch_done, heap_json, app);\n"
                    "}",
            },
        },
        .gotcha_title = "Never include OS or GPU headers inside shared view files",
        .gotcha_body  = "Dropping `<unistd.h>` or `<vulkan/vulkan.h>` straight into shared view `.c` files breaks freestanding WebAssembly compilation and is flagged immediately by `igni lint`. Keep OS calls in a thin adapter and hand plain C structs to your views.",
    },

    /* 12: igni-cli */
    {
        .chapter_num   = "13",
        .sidebar_label = "13. igni CLI & Agents",
        .shell_cmd     = "igni workbench --module build/flagship_site_mod.so --live",
        .shell_desc    = "Launch the live hot-reload Workbench with Breakpoint, Zoom, Dark/Light, Inspector, and inline review pins.",
        .steps_heading = "Workbench-First Studio & Zero-Browser Pure-C11 Verification",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Co-develop live in `igni workbench` (`< 2 ms` hot-reload)",
                .body       = "Export an `iui_workbench_module_t` entry with `IUI_WORKBENCH_EXPORT`, compile `-shared -fPIC`, and run `igni workbench --live`. Flip `Full`, `XS`, `SM`, `MD`, or `LG` breakpoints, `100%`, `125%`, or `150%` zoom, Dark/Light themes, `Ctrl+Shift+I` Inspector, and `Ctrl+Shift+C` inline review pins while saves hot-swap your `.so` without losing route state.",
                .code_title = "my_view_mod.c",
                .code       =
                    "/* Compile: cc -std=c11 -shared -fPIC my_view_mod.c -o build/my_view_mod.so */\n"
                    "static const iui_workbench_module_t k_mod = {\n"
                    "    .abi_version = IGNITE_UI_WORKBENCH_ABI_VERSION,\n"
                    "    .state_size  = sizeof(my_state_t),\n"
                    "    .title       = \"My Live View\",\n"
                    "    .on_mount    = mount_my_view,\n"
                    "};\n"
                    "\n"
                    "IUI_WORKBENCH_EXPORT const iui_workbench_module_t *iui_workbench_entry(void) {\n"
                    "    return &k_mod;\n"
                    "}",
            },
            {
                .num       = "02",
                .title     = "Sweep viewports & fractional DPI with `igni verify`",
                .body      = "Lock every layout change with parallel zero-browser `igni verify` (" IUI_BENCH_VERIFY_FAST_S_STR " fast sweep). Pass `--dpi 1.0,1.25,1.5` alongside `--viewports`, `--fonts`, and `--themes` to verify physical-pixel text wrapping, portal containment, and inline-span WCAG contrast automatically.",
                .shell_cmd = "igni verify --json --bin ./bin/ignite-ui-site --view \"default:\" --viewports 310x620,760x620,1280x760 --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light",
            },
            {
                .num       = "03",
                .title     = "Test pointer, keyboard & native touch with `igni ctl`",
                .body      = "Drive headless or live windows natively without booting a browser. Check hover delays (`wait`), drag sliders, verify mobile momentum scrolling with `touch-swipe`, inspect cursors and clipboard, run `assert-audit`, and capture full-page screenshots.",
                .shell_cmd = "igni ctl run --bin ./bin/ignite-ui-site --size 390x844 --cmd 'touch-swipe 195 620 195 220 10 16; wait 250; assert-audit'",
            },
            {
                .num       = "04",
                .title     = "Debug scenes with `--dump-tree`, `--trace-json` & Inspector",
                .body      = "Press `Ctrl+Shift+I` (`iui_win_inspector()`) to inspect live boxes, tokens, and handles. From the terminal, pass `--dump-tree` for solved bounds and ARIA roles, or enable `--trace-json` (`iui_trace_write_json()`) to trace every signal write -> dirty flag -> layout pass.",
                .shell_cmd = "./bin/ignite-ui-site --route #/docs/signals --dump-tree --trace-json",
            },
            {
                .num       = "05",
                .title     = "Resolve review pins, query docs & check web-shell drift",
                .body      = "All " IUI_BENCH_TOOL_COUNT_STR " tools ship in one " IUI_BENCH_IGNI_MUSL_STR " static binary (`igni`: `lint` " IUI_BENCH_LINT_MS_STR ", `doc` ~" IUI_BENCH_DOC_MS_STR ", `schema` ~" IUI_BENCH_SCHEMA_MS_STR "). Agents pull Workbench pins with `igni ctl comments --open`, reload fixes, and run `igni doctor --check-drift` to guard headers, docs, skills, and mobile web-shell rules (`100dvh`, `visualViewport`, `overscroll-behavior`).",
                .shell_cmd = "igni doc show iui_scope_alloc && igni doctor --check-drift --json",
            },
        },
        .gotcha_title = "Static screenshots alone never prove interactive polish",
        .gotcha_body  = "A screen can pass static checks while dropping clicks, clipping at `1.25x` DPI, or breaking touch momentum. Pair `igni workbench --live` with `igni verify --dpi`, `igni audit --explore`, and targeted `igni ctl run` pointer and `touch-swipe` journeys before shipping.",
    },

    /* 13: api — Central Auto-Generated Searchable API Reference */
    {
        .chapter_num   = "API",
        .sidebar_label = "API Reference",
        .shell_cmd     = "igni doc show iui_scope_alloc",
        .shell_desc    = "Query any auto-generated C11 API symbol, signature, and parameter list from your terminal in ~" IUI_BENCH_DOC_MS_STR ".",
        .steps_heading = "C11 API Reference",
        .step_count    = 0u,
        .gotcha_title  = NULL,
        .gotcha_body   = NULL,
    },
};

static const site_doc_guide_t *site_get_doc_guide(uint32_t idx) {
    if (idx >= SITE_DOC_COUNT) idx = 0u;
    return &g_site_doc_guides[idx];
}

/* ==================== 5 Real C11 Source Examples for Developer Studio ==================== */

static const site_studio_file_t g_studio_files[SITE_STUDIO_FILE_COUNT] = {
    {
        .id     = 2u,
        .name   = "hello_app.c",
        .path   = "examples/hello_app/main.c",
        .badge  = "C11",
        .source =
            "/* Ignite UI — Unified Native + WASM Hello App (M9 Ergonomics) */\n"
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
            "            IUI_CARD(&(iui_card_t){ .title = \"Ignite UI " IGNITE_UI_VERSION_TAG "\", .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2 }) {\n"
            "                IUI_TEXT_BIND(s->status_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true });\n"
            "                IUI_SLIDER(&(iui_slider_t){ .label = \"Opacity\", .value = s->opacity.sig });\n"
            "                IUI_BUTTON(&(iui_btn_t){ .label = \"Increment\", .variant = IUI_BTN_SOLID, .on_click = on_inc, .ud = s });\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "int main(int argc, char **argv) {\n"
            "    iui_app_desc_t d = { .title = \"Ignite UI " IGNITE_UI_VERSION_TAG " — Hello\", .default_w = 560.0f, .default_h = 460.0f, .on_mount = mount_hello };\n"
            "    return iui_app_run(&d, argc, argv);\n"
            "}\n",
    },
    {
        .id     = 3u,
        .name   = "sysmon.c",
        .path   = "examples/sysmon/main.c",
        .badge  = "Linux",
        .source =
            "/* Ignite UI — Linux System Monitor (/proc/stat, /proc/meminfo, /proc/<pid>) */\n"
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
            "/* Ignite UI — File-Backed Gap-Buffer Notes Editor */\n"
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
            "# Ignite UI — Zero-Python Pure-C11 Multi-Target Build\n"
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

#endif /* SITE_NAV_COUNT */

#endif /* IGNITE_FLAGSHIP_SITE_DOCS_DATA_H */
