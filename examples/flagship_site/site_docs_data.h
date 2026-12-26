/* ig-lint-ok: generated data */
#ifndef IGNI_FLAGSHIP_SITE_DOCS_DATA_H
#define IGNI_FLAGSHIP_SITE_DOCS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#undef SITE_DOC_COUNT
#define SITE_DOC_COUNT          19u
#define SITE_DOC_HANDBOOK_COUNT 18u
#define SITE_DOC_API_IDX        18u

/* ==================== 18-Chapter Reactive UI Handbook + Auto-Generated API Reference ==================== */

static const site_doc_page_t g_site_docs[SITE_DOC_COUNT] = {
    /* 00: quick-start */
    {
        .slug         = "quick-start",
        .section      = "Getting Started",
        .title        = "Quick Start & Your First App",
        .subtitle     = "Go from an empty directory to a reactive C11 app that builds for native Linux and WebAssembly from one source file.",
        .badge        = "Ch. 01",
        .lead         = "Every Igni program follows the same rhythm: build the widget tree once inside `on_mount()`, store changing state in signals, and let the engine update only the nodes that read those signals. There is no templating syntax, no code generator, and no virtual DOM.",
        .body_a       = "Every highlighted identifier in this handbook (like `ig_app_run()` or `ig_scope_alloc()`) opens an inline Quick-Doc popover with its header-extracted signature and parameters.",
        .heading_b    = "A Complete 45-Line Reactive App",
        .body_b       = "This example uses `<igni/short.h>` (covered in Ch. 02) and `APP_MAIN(...)`, which calls `ig_app_run()` to link Wayland+Vulkan on Linux or WebGPU/WebGL2 in WebAssembly automatically.",
        .code_title   = "main.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct {\n"
            "    ig_win_t     win;\n"
            "    ig_sig_i32_t clicks;\n"
            "    ig_sig_f32_t opacity;\n"
            "    ig_sig_str_t label;\n"
            "} app_t;\n"
            "\n"
            "static void fmt_label(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    ig_str_fmt(out, \"Clicks: %d  |  Opacity: %d%%\",\n"
            "                (int)ig_get(ctx, a->clicks),\n"
            "                (int)(ig_get(ctx, a->opacity) * 100.0f));\n"
            "}\n"
            "\n"
            "static void on_inc(ig_ev_t *ev, void *ud) {\n"
            "    app_t *a = (app_t *)ud;\n"
            "    ig_set(ev->ctx, a->clicks, ig_get(ev->ctx, a->clicks) + 1);\n"
            "    ig_toast_push(ig_win_toasts(ev->ctx, a->win),\n"
            "                   \"Incremented\", IG_TONE_SUCCESS, 1500u);\n"
            "}\n"
            "\n"
            "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    app_t *a   = STATE(ctx, app_t);\n"
            "    a->win     = win;\n"
            "    a->clicks  = ig_tsig_i32(ctx, 1);\n"
            "    a->opacity = ig_tsig_f32(ctx, 0.72f);\n"
            "    a->label   = ig_tmemo_str(ctx, fmt_label, a);\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        BOX(.fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,\n"
            "                        .pad = pad_rem(1.0f), .scroll_y = true, .auto_gutter = true,\n"
            "            .bg_tok = IG_TOK_SURFACE_BASE) {\n"
            "            CARD(.title = \"First Reactive App\", .max_w = rem(32.0f), .elev = IG_ELEV_2) {\n"
            "                TEXT_BIND(a->label.sig, .role = IG_TYPE_H2, .wrap = true, .fixed_box = true);\n"
            "                SLIDER(.label = \"Opacity\", .value = a->opacity.sig);\n"
            "                BUTTON(.label = \"Increment\", .variant = IG_BTN_SOLID,\n"
            "                       .on_click = on_inc, .ud = a);\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "APP_MAIN(.title = \"Hello\", .default_w = 560.0f, .default_h = 420.0f, .on_mount = on_mount)",
        .demo_title   = "Try It Live: Your First Reactive Card",
        .demo_caption = "Click Increment or drag the slider. Only the bound summary updates while the card stays mounted.",
    },

    /* 01: short-syntax */
    {
        .slug         = "short-syntax",
        .section      = "Getting Started",
        .title        = "Declarative C11 & <igni/short.h>",
        .subtitle     = "Flattened BOX specs, VIEW(ctx) helpers, IG_*_CONST static initializers, and `<igni/short.h>` vs. `<igni/igni.h>`.",
        .badge        = "Ch. 02",
        .lead         = "Igni builds UI trees with flat ISO C11 compound literals\xE2\x80\x94so the C compiler you already have is the only parser you need, with full `clangd` `.field` autocomplete across all 65 widgets and containers.",
        .body_a       = "Include `<igni/igni.h>` in public headers when you want every symbol prefixed (`IG_*` / `ig_*`). Include `<igni/short.h>` in `.c` view files to drop `&(ig_*_t){ ... }` wrappers and write flattened `BOX(.pad = pad_rem(1.0f), .bg_tok = IG_TOK_SURFACE_CARD)` (zero nested `.layout`/`.style` sub-structs), `ROW()`, `COL()`, `BUTTON()`, `VIEW(ctx)`, `STATE()`, `MOUNT_WIN()`, and `APP_MAIN()` directly.",
        .heading_b    = "Flattened `BOX`, `VIEW(ctx)` & `.rodata` `IG_*_CONST` Initializers",
        .body_b       = "Every macro in `<igni/short.h>` expands straight to its canonical `<igni/igni.h>` builder using standard C11 empty-argument dispatch (passing `NULL` on empty `COL()`/`ROW()`/`BOX()`, zero GNU `##__VA_ARGS__`, zero `-Woverride-init` warnings under `-Wall -Wextra -Werror -Wpedantic`). Wrap modular sub-view helpers in `VIEW(ctx)` (`IG_VIEW(ctx)`) so private `_ig_ctx` never leaks into function signatures, and use `IG_REM_CONST` / `IG_PAD_REM_CONST` brace initializers for file-scope `static const` `.rodata` spec tables under strict `-std=c11 -Wpedantic`.",
        .code_title   = "short_syntax/card.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct { ig_sig_f32_t gain; ig_sig_bool_t live; } state_t;\n"
            "\n"
            "/* File-scope .rodata spec under strict -std=c11 -Wpedantic */\n"
            "static const ig_box_t k_shell_box = {\n"
            "    .dir = IG_DIR_COL, .gap = IG_REM_CONST(0.65f),\n"
            "    .pad = IG_PAD_REM_CONST(1.0f), .w = IG_PCT_CONST(100.0f),\n"
            "    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1,\n"
            "};\n"
            "\n"
            "static void on_reset(ig_ev_t *ev, void *ud) {\n"
            "    state_t *s = (state_t *)ud;\n"
            "    BATCH(ev->ctx) {\n"
            "        ig_set(ev->ctx, s->gain, 0.50f);\n"
            "        ig_set(ev->ctx, s->live, true);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* Modular view helper: VIEW(ctx) binds builder macros with 0 _ig_ctx leaks */\n"
            "static void mount_footer(ig_ctx_t *ctx, state_t *s) {\n"
            "    VIEW(ctx) {\n"
            "        ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN, .wrap = true) {\n"
            "            COL() {\n"
            "                TEXT(\"Direct Hardware Bypass\", .role = IG_TYPE_SMALL);\n"
            "                TOGGLE(.label = \"Live Output\", .checked = s->live.sig);\n"
            "            }\n"
            "            BUTTON(.label = \"Reset 50%\", .variant = IG_BTN_SOLID,\n"
            "                   .on_click = on_reset, .ud = s);\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    state_t *s = STATE(ctx, state_t);\n"
            "    s->gain = ig_tsig_f32(ctx, 0.72f);\n"
            "    s->live = ig_tsig_bool(ctx, true);\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        IG_BOX(&k_shell_box) {\n"
            "            SLIDER(.label = \"Master Gain\", .value = s->gain.sig);\n"
            "            DIVIDER();\n"
            "            mount_footer(ctx, s);\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "APP_MAIN(.title = \"Mixer\", .default_w = 520.0f, .default_h = 340.0f, .on_mount = on_mount)",
        .demo_title   = "Compare Live: <igni/short.h> vs. Canonical <igni/igni.h>",
        .demo_caption = "Switch syntax styles below. Both compile to the exact same canonical IG_* builder calls with 0 runtime overhead.",
    },

    /* 02: mental-model */
    {
        .slug         = "mental-model",
        .section      = "Getting Started",
        .title        = "Mental Model: Mount Once, Never Diff",
        .subtitle     = "What runs when a user clicks a button, and why Igni separates paint updates from layout work.",
        .badge        = "Ch. 03",
        .lead         = "In Igni, your mount function runs once when a view opens. Every update after that writes a signal and touches only the exact nodes subscribed to it.",
        .body_a       = "Immediate-mode toolkits rebuild every widget on every frame; Virtual DOM libraries re-run component functions and diff two trees to guess what changed. Fine-grained reactivity skips both by keeping the retained tree alive and wiring data straight to node properties.",
        .heading_b    = "Paint-Only Writes vs. Structural Branches",
        .body_b       = "Notice the two buttons below. Clicking `Dim Card` writes `.opacity_sig` and skips the layout solver completely; clicking `Toggle Note` flips `SHOW`, which mounts or disposes a child scope and re-measures only its ancestor chain.",
        .code_title   = "mental_model/trace_click.c",
        .code_snippet =
            "typedef struct {\n"
            "    ig_sig_f32_t  opacity;    /* Paint-only: 0 layout passes */\n"
            "    ig_sig_bool_t show_note;  /* Structural: swaps an owned scope */\n"
            "} card_state_t;\n"
            "\n"
            "static void on_dim(ig_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    float next = (ig_get(ev->ctx, s->opacity) > 0.7f) ? 0.45f : 1.0f;\n"
            "    ig_set(ev->ctx, s->opacity, next);\n"
            "}\n"
            "\n"
            "static void on_toggle_note(ig_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    ig_set(ev->ctx, s->show_note, !ig_get(ev->ctx, s->show_note));\n"
            "}\n"
            "\n"
            "static void mount_note(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
            "    (void)ud;\n"
            "    MOUNT(ctx, parent) {\n"
            "        TEXT(\"Mounted only while show_note is true.\", .wrap = true);\n"
            "    }\n"
            "}\n"
            "\n"
            "static void mount_panel(ig_ctx_t *ctx, ig_node_t root, void *ud) {\n"
            "    (void)ud;\n"
            "    card_state_t *s = STATE(ctx, card_state_t);\n"
            "    s->opacity   = ig_tsig_f32(ctx, 1.0f);\n"
            "    s->show_note = ig_tsig_bool(ctx, false);\n"
            "    MOUNT(ctx, root) {\n"
            "        BOX(.dir = IG_DIR_COL, .gap = rem(0.6f), .pad = pad_rem(1.0f),\n"
            "            .bg_tok = IG_TOK_SURFACE_CARD, .opacity_sig = s->opacity.sig) {\n"
            "            ROW(.gap = rem(0.5f), .wrap = true) {\n"
            "                BUTTON(.label = \"Dim Card (0 Layout)\", .on_click = on_dim, .ud = s);\n"
            "                BUTTON(.label = \"Toggle Note\", .variant = IG_BTN_SURFACE,\n"
            "                       .on_click = on_toggle_note, .ud = s);\n"
            "            }\n"
            "            SHOW(s->show_note.sig, mount_note, NULL, s);\n"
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
        .badge        = "Ch. 04",
        .lead         = "Classic C and C++ toolkits allocate every widget separately with `malloc()` and link them with raw pointers. Close a panel while a callback or timer still holds a pointer to a child label, and the next tick corrupts memory or crashes.",
        .body_a       = "Igni replaces raw widget pointers with two primitives: flat growable arrays split by execution phase, and 32-bit generational handles owned by reactive scopes (`ig_scope_t`).",
        .heading_b    = "Under the Hood: Manual Scope Teardown & Cleanup",
        .body_b       = "Most views never call `ig_scope_create()` directly because `SHOW`, `SWITCH`, and `MODAL` manage scopes for you. Here is what they do under the hood, including `ig_on_cleanup()` for releasing external resources.",
        .code_title   = "core/generational_scopes.c",
        .code_snippet =
            "typedef struct {\n"
            "    ig_sig_i32_t count;\n"
            "    void         *external_buf;\n"
            "} temp_state_t;\n"
            "\n"
            "static void free_external_buf(void *ud) {\n"
            "    temp_state_t *st = (temp_state_t *)ud;\n"
            "    free(st->external_buf);\n"
            "    st->external_buf = NULL;\n"
            "}\n"
            "\n"
            "static void demo_temp_scope(ig_ctx_t *ctx, ig_node_t parent) {\n"
            "    /* What SHOW and MODAL do under the hood */\n"
            "    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));\n"
            "    ig_scope_push(ctx, sc);\n"
            "\n"
            "    temp_state_t *st = (temp_state_t *)ig_scope_alloc(ctx, sizeof(temp_state_t));\n"
            "    st->count        = ig_tsig_i32(ctx, 42);\n"
            "    st->external_buf = malloc(1024u);\n"
            "    ig_on_cleanup(ctx, free_external_buf, st);\n"
            "\n"
            "    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);\n"
            "    ig_node_append(ctx, parent, box);\n"
            "    ig_scope_pop(ctx);\n"
            "\n"
            "    /* Cancels listeners, runs free_external_buf(), frees st, destroys box & bumps generation */\n"
            "    ig_scope_dispose(ctx, sc);\n"
            "    bool alive = ig_node_is_alive(ctx, box); /* false: stale handle safely no-ops */\n"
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
        .subtitle     = "Automatic dependency tracking, diamond-glitch-free memos, ig_sig_fmt(), persistent ig_psig_* preferences, and atomic batches.",
        .badge        = "Ch. 05",
        .lead         = "A signal holds one changing value: a boolean, integer, float, string, color, or pointer. Whenever a memo or effect reads a signal, Igni records that dependency on an internal observer stack so you never write manual subscribe or unsubscribe calls.",
        .body_a       = "When a value changes, downstream memos evaluate in topological order so derived values never expose half-updated intermediate state, and equal outputs short-circuit before touching the UI. For live readouts and saved user settings, use `ig_tsig_fmt()` (`ig_sig_fmt()`) and 1-line persistent `ig_psig_*()` signals backed by `ig_prefs_t`.",
        .heading_b    = "A Reactive Cart With Memos & `BATCH`",
        .body_b       = "Watch how `mount_cart()` wires `ig_tmemo_i32()` and `ig_tmemo_str()` straight to `TEXT_BIND`, while `apply_bundle()` groups two writes inside `BATCH` so both memos recompute once.",
        .code_title   = "core/signals_and_memos.c",
        .code_snippet =
            "typedef struct {\n"
            "    ig_sig_i32_t price;\n"
            "    ig_sig_i32_t qty;\n"
            "    ig_sig_i32_t subtotal; /* Derived int32 memo */\n"
            "    ig_sig_str_t summary;  /* Derived string memo bound to text */\n"
            "} cart_t;\n"
            "\n"
            "static int32_t calc_subtotal(ig_ctx_t *ctx, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    return ig_get(ctx, c->price) * ig_get(ctx, c->qty);\n"
            "}\n"
            "\n"
            "static void fmt_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    ig_str_fmt(out, \"%d items  |  $%d total\",\n"
            "                (int)ig_get(ctx, c->qty), (int)ig_get(ctx, c->subtotal));\n"
            "}\n"
            "\n"
            "static void apply_bundle(ig_ev_t *ev, void *ud) {\n"
            "    cart_t *c = (cart_t *)ud;\n"
            "    BATCH(ev->ctx) {\n"
            "        ig_set(ev->ctx, c->price, 15);\n"
            "        ig_set(ev->ctx, c->qty,   4);\n"
            "    }\n"
            "}\n"
            "\n"
            "static void mount_cart(ig_ctx_t *ctx, ig_node_t root) {\n"
            "    cart_t *c   = STATE(ctx, cart_t);\n"
            "    c->price    = ig_tsig_i32(ctx, 12);\n"
            "    c->qty      = ig_tsig_i32(ctx, 2);\n"
            "    c->subtotal = ig_tmemo_i32(ctx, calc_subtotal, c);\n"
            "    c->summary  = ig_tmemo_str(ctx, fmt_summary, c);\n"
            "    MOUNT(ctx, root) {\n"
            "        TEXT_BIND(c->summary.sig, .role = IG_TYPE_H3, .fixed_box = true);\n"
            "        BUTTON(.label = \"Apply Bundle\", .on_click = apply_bundle, .ud = c);\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Price x Qty Cart Memo & BATCH",
        .demo_caption = "Bump Price or Qty individually, then click Apply Bundle to write both inside BATCH and watch the subtotal memo run once with 0 layout passes.",
    },

    /* 04: control-flow */
    {
        .slug         = "control-flow",
        .section      = "Core Engine",
        .title        = "Conditional Views, Lists & Virtualization",
        .subtitle     = "Swap branches, tabs, keyed FOR_SLICE lists with FLIP motion, multi-selection (ig_selection_t), and 100k-item VLIST/VGRID viewports.",
        .badge        = "Ch. 06",
        .lead         = "Because `on_mount()` runs once at startup, an ordinary C `if` statement or `for` loop only decides initial structure. To add, swap, or reorder widgets when signals change later, Igni provides scope-owned structural primitives that preserve sibling identity and animate reorders via GPU FLIP transforms.",
        .body_a       = "Pick the narrowest tool for the job: `SHOW` for booleans, `SWITCH` for tabs and routes, `REACTIVE_SLOT` for compact remounting slices, keyed `FOR` / `FOR_SLICE` for dynamic lists (with zero-layout FLIP reorder glides), `VLIST` for 100k rows, `VGRID` for 2D responsive card grids, and `ig_selection_t` for desktop multi-selection.",
        .heading_b    = "Exact Callback Signatures for `FOR` & `VLIST`",
        .body_b       = "Notice the difference: `FOR` passes a reactive `index_sig` to each keyed row so moving a row never remounts it, while `VLIST` passes `(uint32_t index, uint64_t key)` directly for only the visible viewport slice.",
        .code_title   = "core/control_flow.c",
        .code_snippet =
            "/* FOR callbacks: mutate array in place, then call ig_sig_notify(ctx, list_sig) */\n"
            "static uint32_t task_count(const void *ptr, void *ud) {\n"
            "    (void)ud;\n"
            "    return ((const task_list_t *)ptr)->count;\n"
            "}\n"
            "static uint64_t task_key(const void *ptr, uint32_t idx, void *ud) {\n"
            "    (void)ud;\n"
            "    return ((const task_list_t *)ptr)->items[idx].id; /* Stable 64-bit ID */\n"
            "}\n"
            "static void mount_task_row(ig_ctx_t *ctx, ig_node_t parent,\n"
            "                           uint64_t key, ig_sig_t index_sig, void *ud) {\n"
            "    (void)index_sig;\n"
            "    task_list_t *list = (task_list_t *)ud;\n"
            "    MOUNT(ctx, parent) {\n"
            "        TEXT(find_task_label(list, key), .wrap = true);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* VLIST callbacks: mounts only ~" IG_BENCH_VSCROLL_MOUNTED_STR " visible rows out of 100k */\n"
            "static uint64_t log_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }\n"
            "static void mount_log_row(ig_ctx_t *ctx, ig_node_t row_box,\n"
            "                          uint32_t idx, uint64_t key, void *ud) {\n"
            "    (void)key; (void)ud;\n"
            "    char line[48];\n"
            "    snprintf(line, sizeof(line), \"Log entry #%u\", (unsigned)idx);\n"
            "    MOUNT(ctx, row_box) { TEXT(line, .monospace = true); }\n"
            "}\n"
            "\n"
            "/* Inside your view mount function: */\n"
            "FOR(state->list_sig, task_count, task_key, mount_task_row, &state->tasks);\n"
            "VLIST(.total_count = state->log_count.sig, .row_height_rem = 2.25f,\n"
            "      .key_fn = log_key, .mount_row = mount_log_row, .ud = state, .h = rem(16.0f));",
        .demo_title   = "Try It Live: SHOW & 64-Bit Keyed FOR",
        .demo_caption = "Toggle the conditional branch, add rows, or rotate keys. Existing keyed rows stay mounted and keep their identity.",
    },

    /* 05: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Graphics",
        .title        = "Layout, Flexbox, Grid & rem",
        .subtitle     = "Constraint-based Flexbox, Flex-Wrap, CSS Grid, declarative .pos/.inset & IG_POS_STICKY scroll headers, and rem breakpoints from 310px to ultrawide.",
        .badge        = "Ch. 07",
        .lead         = "Reliable UI layout describes constraints rather than guessing pixel coordinates. Igni includes its own Flexbox, multi-line Flex-Wrap, CSS Grid solver, and declarative `.pos` (`IG_POS_RELATIVE`, `IG_POS_ABSOLUTE`, `IG_POS_STICKY`) + `.inset` + `.aspect_ratio` layout specs with first-class `rem` units.",
        .body_a       = "Every node caches its measurement for `(avail_w, avail_h, rem_px)`. Editing one label inside a 100,000-node tree re-measures only its ancestor chain (" IG_BENCH_SUBTREE_VISITS_STR " visits in " IG_BENCH_SUBTREE_MS_STR ") while clean branches return in O(1), and `IG_POS_STICKY` scroll headers resolve in render-plan compilation with 0 extra layout passes.",
        .heading_b    = "Responsive Grid, Breakpoint Stacking & Bounded Scroll",
        .body_b       = "Combine `GRID` with `.stack_below_bp` and `.show_from_bp` for adaptive layouts, and always place `SCROLL` inside a bounded height (like `.h = rem(14.0f)` or a `.fill = true` parent) so it has a viewport to scroll against.",
        .code_title   = "layout/responsive_grid.c",
        .code_snippet =
            "/* Header row stacks into a column automatically below 34rem (IG_BP_MD) */\n"
            "ROW(.gap = rem(0.75f), .w = pct(100.0f), .stack_below_bp = BELOW_BP(IG_BP_MD)) {\n"
            "    TEXT(\"Storage Overview\", .role = IG_TYPE_H2, .wrap = true);\n"
            "    BUTTON(.label = \"Export\", .show_from_bp = FROM_BP(IG_BP_SM));\n"
            "}\n"
            "\n"
            "/* Auto-fit CSS Grid: multi-column on desktop, 1-column stack at 310px */\n"
            "GRID(.cols = \"repeat(auto-fit, minmax(14rem, 1fr))\", .gap = rem(0.85f)) {\n"
            "    CARD(.title = \"Panel A\", .elev = IG_ELEV_1) {\n"
            "        TEXT(\"Sizes scale automatically with 1rem.\", .wrap = true);\n"
            "    }\n"
            "    /* Bounded scroll viewport: reserves pill scrollbar gutter automatically */\n"
            "    SCROLL(.scroll_y = true, .w = pct(100.0f), .h = rem(12.0f)) {\n"
            "        COL(.gap = rem(0.4f), .w = pct(100.0f)) {\n"
            "            TEXT(\"Scrollable list content...\", .wrap = true);\n"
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
        .subtitle     = "Semantic themes, frosted surfaces, 65 icons + IG_STROKE_VIEWBOX, immediate CANVAS_2D painter, and dual-texture custom GPU shaders.",
        .badge        = "Ch. 08",
        .lead         = "Native Vulkan and browser WebGPU/WebGL2 render the exact same scene plan in linear light. Spacing-locked 4-phase vertical-hinted typography (`ig_theme_set_subpixel_policy`) automatically switches per Wayland monitor between 3x linear-light RGB/BGR LCD subpixel AA (`dualSrcBlend`) and 0-LSB OLED/HiDPI grayscale with zero layout passes.",
        .body_a       = "Bind UI colors to semantic tokens for instant Dark and Light switching, layer depth with analytical shadows and frosted glass, draw crisp viewBox-scaled vectors (`IG_STROKE_VIEWBOX`) or frame-arena 2D graphs with `CANVAS_2D` + `ig_viewport_2d_t`, and embed single-source single/dual-texture (`u_image` + `u_image_b`) shaders with `SHADER_CANVAS` and `SHADER_PLAYGROUND`.",
        .heading_b    = "Registering a Custom Shader",
        .body_b       = "Include the header emitted by `igni shader compile`, register the descriptor once with `ig_shader_register()`, and mount a `SHADER_CANVAS`. Push per-frame floats into `u_params` inside `ig_on_frame()` with zero layout passes.",
        .code_title   = "render/single_source_shader.c",
        .code_snippet =
            "/* 1. Build once from a single .frag file:\n"
            " *    igni shader init shaders/viz.frag\n"
            " *    igni shader check --json shaders/viz.frag\n"
            " *    igni shader compile shaders/viz.frag --out build/shaders/viz.h --prefix viz\n"
            " */\n"
            "#include \"shaders/viz.h\"\n"
            "\n"
            "static void on_shader_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {\n"
            "    (void)dt_sec;\n"
            "    viz_t *v = (viz_t *)ud;\n"
            "    /* Push up to 96 custom floats into u_params[0..23] (paint-only, 0 layout) */\n"
            "    float params[4] = { (float)(now_ms * 0.001), v->gain, v->peak, 1.0f };\n"
            "    ig_shader_canvas_set_params(ctx, v->canvas_node, params, 4u);\n"
            "}\n"
            "\n"
            "/* Register once (inflates DEFLATE payload transparently for active GPU backend) */\n"
            "ig_shader_desc_t desc = ig_shader_desc_viz(\"app.viz\");\n"
            "ig_shader_t sh = ig_shader_register(ctx, &desc);\n"
            "v->canvas_node = SHADER_CANVAS(\n"
            "    .shader      = sh, .w = pct(100.0f), .h = rem(10.0f),\n"
            "    .radius_rem  = 0.65f, .animate_sig = v->playing.sig,\n"
            "    .on_frame    = on_shader_frame, .on_frame_ud = v,\n"
            "    .a11y_label  = \"Audio spectrum visualizer\",\n"
            ");",
        .demo_title   = "Try It Live: Shadows, Blur & Gradient Explorer",
        .demo_caption = "Adjust shadow elevation, frosted blur radius, and gradient mode live over crisp vectors.",
    },

    /* 07: text-engine */
    {
        .slug         = "text-engine",
        .section      = "Building Real Apps",
        .title        = "Text, Forms & Code Editing",
        .subtitle     = "Growable UTF-8 gap-buffer documents, multi-line text areas, inline prose chips, ARC_TEXT, editorial typography, Color Emoji, and Wayland IME.",
        .badge        = "Ch. 09",
        .lead         = "Single-line fields (`TEXTFIELD`), multi-line prose inputs (`TEXTAREA`), and code editors (`CODE_EDITOR`) share one growable UTF-8 gap-buffer document (`ig_doc_t`) built directly into core. There is no 4 KB text ceiling: documents grow to megabytes with an incremental line index, UTF-8 word and line selection, Wayland `zwp_text_input_v3` IME (`ig_win_focused_ime_rect()`, `ig_doc_delete_surrounding()`), and grouped undo/redo.",
        .body_a       = "For editorial typography and mixed copy, `PROSE` renders backtick spans as optically scaled 88% inline code chips, `ARC_TEXT` (`IG_ARC_TEXT`) bends shaped UTF-8 glyphs along circular arcs (`rise_rem`), and `TEXT` supports spacing-locked 4-phase per-monitor LCD/OLED subpixel policy (`ig_theme_set_subpixel_policy`), `IG_ALIGN_BASELINE` rows, OpenType `.tabular_nums`, `.letter_spacing_em`, `.weight` overrides, multi-font script fallback, and an RGBA8 Color Emoji atlas. Built-in tokenizers cover C11 (`IG_LANG_C11`), JSON (`IG_LANG_JSON`), and Shell (`IG_LANG_SH`).",
        .heading_b    = "Leak-Free Document Lifecycle & Live Version Memo",
        .body_b       = "Notice two critical habits below: register `ig_doc_destroy()` inside `ig_on_cleanup()` so closing the view never leaks the document, and read `ig_doc_version_sig()` with `ig_sig_get_i32()` because it returns an untyped `ig_sig_t`.",
        .code_title   = "text/form_and_editor.c",
        .code_snippet =
            "typedef struct {\n"
            "    ig_ctx_t    *ctx;\n"
            "    ig_doc_t     doc;\n"
            "    ig_sig_str_t query;\n"
            "    ig_sig_str_t status;\n"
            "} editor_t;\n"
            "\n"
            "static void cleanup_editor_doc(void *ud) {\n"
            "    editor_t *e = (editor_t *)ud;\n"
            "    ig_doc_destroy(e->ctx, e->doc);\n"
            "}\n"
            "\n"
            "static void fmt_doc_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
            "    editor_t *e = (editor_t *)ud;\n"
            "    /* Untyped ig_sig_t -> read with ig_sig_get_i32(), NOT ig_get() */\n"
            "    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, e->doc));\n"
            "    ig_str_fmt(out, \"%u lines  |  %u bytes\",\n"
            "                ig_doc_line_count(ctx, e->doc), ig_doc_len(ctx, e->doc));\n"
            "}\n"
            "\n"
            "static void mount_editor(ig_ctx_t *ctx, ig_node_t root) {\n"
            "    editor_t *e = STATE(ctx, editor_t);\n"
            "    e->ctx    = ctx;\n"
            "    e->query  = ig_tsig_str(ctx, \"\");\n"
            "    e->doc    = ig_doc_create(ctx, \"int main(void) { return 0; }\\n\");\n"
            "    e->status = ig_tmemo_str(ctx, fmt_doc_stats, e);\n"
            "    ig_on_cleanup(ctx, cleanup_editor_doc, e);\n"
            "\n"
            "    MOUNT(ctx, root) {\n"
            "        TEXT_BIND(e->status.sig, .role = IG_TYPE_SMALL);\n"
            "        CODE_EDITOR(.doc = e->doc, .lang = IG_LANG_C11, .line_numbers = true, .wrap = true,\n"
            "                    .w = pct(100.0f), .h = rem(12.0f), .a11y_label = \"Source editor\");\n"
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
        .subtitle     = "First-class custom COMPONENT & slotted CONTAINER builders, explicit ig_node_* decorators, declarative states, keymaps, and lazy overlays.",
        .badge        = "Ch. 10",
        .lead         = "All " IG_BENCH_COMPONENT_COUNT_STR " built-in components are ordinary mount-once C functions built on the same nodes, signals, and scopes available in your own code. Author peer custom widgets with `COMPONENT` / `CALL_COMPONENT`, slotted wrappers with `CONTAINER` / `CALL_CONTAINER`, and compose cross-cutting behavior via explicit `ig_node_*` decorators. Browse interactive playgrounds and full prop tables for every built-in widget in the Component Wiki (`#/components`).",
        .body_a       = "Every `COMPONENT` receives a guaranteed non-NULL zero-default spec (so `MY_ROW()` and `MY_ROW(.title = \"CPU\")` both work cleanly under `-std=c11 -Wpedantic`) and returns its newly mounted root `ig_node_t`. Every `CONTAINER` returns the inner child `slot` node so callers mount children inside `{ ... }` blocks. Decorate any returned handle with `ig_node_set_tooltip()`, `ig_node_set_menu()`, `ig_node_on_click()`, `ig_node_on_double_click()`, `ig_node_on_right_click()`, `ig_node_set_hover_reveal()`, or `ig_node_set_accent()`, alongside Capture -> Target -> Bubble events, declarative `.interactive` / `.show_on_parent_hover` / `.menu_items`, `ig_keymap_t`, `ig_gesture.h`, and lazy overlays.",
        .heading_b    = "Custom `COMPONENT`, Slotted `CONTAINER` & `ig_node_*` Decorators",
        .body_b       = "Define reusable components and slotted containers with zero `_ig_ctx` leaks, attach tooltips, click handlers, or context menus directly to any returned `ig_node_t`, and grab per-window toasts (`ig_win_toasts()`), menus (`ig_win_menu()`), and modals (`MODAL`) on demand with zero manual teardown.",
        .code_title   = "components/custom_components.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct { const char *title; ig_sig_t value_sig; ig_tone_t tone; } metric_row_t;\n"
            "COMPONENT(build_metric_row, metric_row_t, ctx, s) {\n"
            "    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,\n"
            "        .pad = pad_xy_rem(0.75f, 0.50f), .bg_tok = IG_TOK_SURFACE_ELEVATED,\n"
            "        .radius_rem = 0.45f, .gap = rem(0.50f), .wrap = true) {\n"
            "        TEXT(s->title ? s->title : \"Metric\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
            "        BADGE(.label_sig = s->value_sig, .tone = s->tone);\n"
            "    }\n"
            "}\n"
            "#define METRIC_ROW(...) CALL_COMPONENT(build_metric_row, metric_row_t, __VA_ARGS__)\n"
            "\n"
            "typedef struct { const char *title; const char *badge; } section_panel_t;\n"
            "CONTAINER(build_section_panel, section_panel_t, ctx, s) {\n"
            "    ig_node_t slot = IG_NODE_NULL;\n"
            "    CARD(.title = s->title ? s->title : \"Section\", .badge = s->badge, .elev = IG_ELEV_1) {\n"
            "        slot = ig_build_col(ctx, &(ig_col_t){ .w = pct(100.0f), .gap = rem(0.50f) });\n"
            "    }\n"
            "    return slot;\n"
            "}\n"
            "#define SECTION_PANEL(...) CALL_CONTAINER(build_section_panel, section_panel_t, __VA_ARGS__)\n"
            "\n"
            "/* Caller mounts children inside the slot and decorates the returned ig_node_t */\n"
            "SECTION_PANEL(.title = \"Runtime Telemetry\", .badge = \"Live\") {\n"
            "    ig_node_t row = METRIC_ROW(.title = \"Frame Time\", .value_sig = app->ms.sig, .tone = IG_TONE_SUCCESS);\n"
            "    ig_node_set_tooltip(ctx, row, \"Click to trigger a telemetry toast\");\n"
            "    ig_node_on_click(ctx, row, on_row_click, app);\n"
            "    ig_node_set_menu(ctx, row, items, 2u);\n"
            "}\n"
            "\n"
            "/* Frosted modal with automatic Tab focus trap & Escape dismissal */\n"
            "MODAL(.title = \"Confirm Deploy\", .open = app->modal_open.sig) {\n"
            "    TEXT(\"Publish static WebAssembly bundle?\", .wrap = true);\n"
            "    BUTTON(.label = \"Publish\", .variant = IG_BTN_SOLID, .on_click = on_publish, .ud = app);\n"
            "}",
        .demo_title   = "Try It Live: Built-In Controls & Overlays Sampler",
        .demo_caption = "Switch between Controls, Progress, and Overlays tabs to exercise live widgets and modal, drawer, and popover layers.",
    },

    /* 09: routing */
    {
        .slug         = "routing",
        .section      = "Building Real Apps",
        .title        = "Routing, History & WASM Code-Splitting",
        .subtitle     = "Declarative `ROUTER`, `:param` matching, `#anchor` scrolling, unified desktop/web history, and zero-bundler side `.wasm` route chunks.",
        .badge        = "Ch. 11",
        .lead         = "Multi-screen apps declare their route table once with `ROUTER(...)` (or `IG_ROUTER`). Each navigation disposes the outgoing route's scope before mounting the destination, syncs the window title and browser URL, saves scroll position for Back/Forward, and handles both desktop shortcuts and browser history automatically.",
        .body_a       = "On native Linux, every route links directly into one binary with zero overhead. On WebAssembly, adding `.chunk = \"docs\"` splits that route into a tiny shared-memory side `.wasm` module compiled with `clang -fPIC` and `wasm-ld --shared` — zero Webpack, zero Vite, zero `node_modules`.",
        .heading_b    = "Declarative `ROUTER(...)` With `:param` Matching & Lazy Chunks",
        .body_b       = "Pass an `ig_route_t` array to `ROUTER(...)`, jump anywhere with `ig_router_go()`, read matched parameters with `ig_router_param()`, and set `.prefetch_path` on `NAV_MENU` items so hovering a tab downloads and compiles its `.wasm` chunk before the user finishes clicking.",
        .code_title   = "routing/app_router.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "static void mount_doc(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
            "    (void)ud;\n"
            "    const char *slug = ig_router_param(ctx, \"slug\");\n"
            "    MOUNT(ctx, parent) {\n"
            "        COL(.gap = rem(0.75f), .pad = pad_rem(1.25f)) {\n"
            "            TEXT(slug ? slug : \"intro\", .role = IG_TYPE_H2);\n"
            "            BUTTON(.label = \"Back Home\", .on_click = on_go_home);\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    const ig_nav_item_t nav[] = {\n"
            "        { .label = \"Home\", .prefetch_path = \"/\" },\n"
            "        { .label = \"Docs\", .prefetch_path = \"/docs/layout\" },\n"
            "    };\n"
            "    const ig_route_t routes[] = {\n"
            "        { \"/\",           \"Home\", mount_home, ud, NULL,   NULL },\n"
            "        { \"/docs/:slug\", \"Docs\", mount_doc,  ud, \"docs\", \"ig_chunk_docs_mount\" },\n"
            "    };\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        COL(.fill = true) {\n"
            "            NAV_MENU(.items = nav, .item_count = 2u);\n"
            "            ROUTER(.routes = routes, .count = 2u,\n"
            "                   .mode = IG_ROUTE_HASH, .loading = mount_loading);\n"
            "        }\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Reactive Route History Stack",
        .demo_caption = "Push sample routes and step Back or Forward. Buttons stay reactively synced with the history stack.",
    },

    /* 10: wcag */
    {
        .slug         = "wcag",
        .section      = "Quality & Tooling",
        .title        = "Accessibility & Mechanical Auditing",
        .subtitle     = "Persistent accessibility metadata, " IG_BENCH_AUDIT_RULE_COUNT_STR " built-in runtime checks, 200% zoom testing, and the 1.0 WCAG 2.2 AA gate.",
        .badge        = "Ch. 12",
        .lead         = "Accessibility breaks down when teams treat it as a last-minute manual checklist. Igni keeps a persistent accessibility tree alongside every node and ships " IG_BENCH_AUDIT_RULE_COUNT_STR " runtime checks straight inside core to verify geometry, inline-span contrast, portal containment, focus rings, and keyboard targets.",
        .body_a       = "Every check runs identically in unit tests, zero-browser CI (`igni verify` and `igni audit --explore`), and the browser WASM ARIA bridge (verified at 0 `axe-core` violations across this site).",
        .heading_b    = "Running the Runtime Auditor in C11",
        .body_b       = "Call `ig_audit_window()` directly in C tests, serialize the findings to JSON with `ig_audit_write_json()`, and print or assert against `ig_str_buf_cstr()`.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* 1. Compute exact linearized WCAG 2.2 contrast ratio between two tokens */\n"
            "const ig_tokens_t *tok = ig_ctx_tokens(ctx);\n"
            "float cr = ig_wcag_contrast(tok->fg_primary, tok->surface_card);\n"
            "printf(\"Primary contrast: %.1f:1\\n\", (double)cr);\n"
            "\n"
            "/* 2. Run all " IG_BENCH_AUDIT_RULE_COUNT_STR " built-in geometric, text, focus & contrast checks */\n"
            "ig_audit_report_t rep;\n"
            "ig_audit_report_init(&rep, ig_alloc_default());\n"
            "bool passed = ig_audit_window(ctx, win, &rep); /* true == 0 issues */\n"
            "\n"
            "/* 3. Serialize RFC 8259 JSON for CI pipelines or AI agents */\n"
            "ig_str_buf_t json;\n"
            "ig_str_buf_init(&json, ig_alloc_default());\n"
            "ig_audit_write_json(&rep, &json);\n"
            "if (!passed) puts(ig_str_buf_cstr(&json));\n"
            "\n"
            "ig_str_buf_free(&json);\n"
            "ig_audit_report_free(&rep);",
        .demo_title   = "Try It Live: Linearized Contrast & Keyboard Overlays",
        .demo_caption = "Switch themes in the top bar to watch live contrast ratios update, or trigger built-in keyboard overlays.",
    },

    /* 12: backends */
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Builds, Linking & WebAssembly",
        .subtitle     = "Standard C11 compilers, automatic linker tree-shaking, and zero-bundler WebAssembly.",
        .badge        = "Ch. 13",
        .lead         = "Igni builds with standard system tools: `cc`/`clang` + `lld` (`pkg-config --cflags --libs igni`) on Linux, static `musl` for the " IG_BENCH_IGNI_MUSL_STR " `igni` CLI, and freestanding `clang --target=wasm32 -nostdlib` + `wasm-ld` for WebAssembly — zero Emscripten and zero bundler.",
        .body_a       = "Linker dead-code stripping (`--gc-sections` + LTO) automatically strips unused widgets: Core is " IG_BENCH_CORE_WASM_BR_STR " Brotli, Hello is " IG_BENCH_HELLO_WASM_BR_STR " Brotli (" IG_BENCH_HELLO_LINUX_STR " Linux), and multi-page apps split routes into " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli `.wasm` chunks via `ROUTER`.",
        .heading_b    = "Quick Build & Verify Commands",
        .body_b       = "Use `igni build` for every app target — native Linux, live hot-reload modules, or freestanding WebAssembly with automatic shaders and route chunks — and `igni check` to verify.",
        .code_title   = "deploy/build_user_app.sh",
        .code_snippet =
            "# 1. Fast native dev build (< 1 s) & optimized release binary\n"
            "igni build my_app && igni run my_app\n"
            "igni build my_app --release\n"
            "\n"
            "# 2. Freestanding WebAssembly (discovers route chunks and shaders automatically)\n"
            "igni build my_app --wasm --release   # deploy: index.html, igni_*.js, shaders/, .wasm\n"
            "\n"
            "# 3. Run build, lint, text-stress, and multi-route WCAG checks in one command\n"
            "igni check my_app --stress-text --screenshots-dir /tmp/chk --json",
        .demo_title   = "Targets & Measured Sizes",
        .demo_caption = "Live linker-stripped sizes pulled directly from build telemetry.",
    },

    /* 12: igni-cli */
    {
        .slug         = "igni-cli",
        .section      = "Quality & Tooling",
        .title        = "The igni CLI, Workbench & Agent Workflow",
        .subtitle     = "All " IG_BENCH_TOOL_COUNT_STR " pure-C11 indexing, build, shader, and verification commands in one " IG_BENCH_IGNI_MUSL_STR " static binary.",
        .badge        = "Ch. 14",
        .lead         = "Igni packs all " IG_BENCH_TOOL_COUNT_STR " indexing, build, live studio, shader, and verification commands into one zero-dependency C11 executable (`igni`, " IG_BENCH_IGNI_MUSL_STR " static `musl` binary). Instead of stitching together separate code indexers, JS bundlers, Storybook servers, linters, and headless browser harnesses, humans and AI coding agents run the same sub-second native loop from an empty directory to Linux and freestanding WebAssembly.",
        .body_a       = "Everyday work follows a three-command loop: orient in under 15 ms with `igni index` and offline `igni doc`; build and iterate live in under 2 ms with `igni build` and `igni workbench` (`--live` or non-blocking `--detach`); and verify layout, hostile text wrapping, live-tick click stability, shader contrast, opened overlays, multi-mode binary flags (`--app-arg`, `--size`), and visual reference diffs (`--ref`) in one pass with `igni check`.",
        .heading_b    = "The Everyday Three-Command Loop",
        .body_b       = "Scaffold from a production blueprint, jump straight to exact line spans, edit with instant hot reloads, and let a single verification pass catch regressions before you ship.",
        .code_title   = "tools/everyday_loop.sh",
        .code_snippet =
            "# 1. Scaffold a blueprint and map its files, routes, and labels in < 15 ms\n"
            "igni init my-studio --blueprint ide-inspector\n"
            "igni index my-studio --json\n"
            "\n"
            "# 2. Open a non-blocking live Workbench window (< 2 ms reload, prints JSON pid + socket)\n"
            "igni workbench my-studio --detach --json\n"
            "\n"
            "# 3. Verify build, strict lint, hostile text, live ticks, overlays, and contact sheet\n"
            "igni check my-studio --stress-text --screenshots-dir /tmp/chk --json\n"
            "#    Multi-mode binary or popout size: add repeatable --app-arg <ARG> and --size <WxH>",
        .demo_title   = "Try It Live: igni Workflow Explorer",
        .demo_caption = "Pick a workflow stage below to inspect ready-to-copy commands and live timings.",
    },

    /* 14: async-data */
    {
        .slug         = "async-data",
        .section      = "Application Patterns",
        .title        = "Async Data, Mutations & Wire Channels",
        .subtitle     = "Scope-owned ig_action_t mutations, one-macro IG_RESOURCE_VIEW with input debouncing, and ig_channel_t duplex framing with recorded-trace chaos replay.",
        .badge        = "Ch. 15",
        .lead         = "`libigni_core` keeps zero HTTP or socket headers. Pair `ig_resource_create()` + `RESOURCE_VIEW` for declarative loading states, `ACTION` (`ig_action_t`) for single-flight optimistic mutations with rollback leases, and `ig_channel_t` for correlated NDJSON/SSE RPCs over one production wire boundary.",
        .body_a       = "Every resource discards stale out-of-order completions automatically, debounces rapid search typing via `.debounce_ms`, and resets cleanly on key switches. Never split apps with `if (demo_mode)` branches: attach a live POSIX socket or a recorded trace with deterministic latency/jitter chaos through `ig_channel_attach_replay_mem()` so development, Workbench, and headless tests exercise identical wire code.",
        .heading_b    = "Declarative Async View, Optimistic Action & Single Wire Boundary",
        .body_b       = "Bind `ACTION` directly to buttons or menu items via `.action` (enforcing single-flight idempotency and non-replaying single-owner toasts), render async payloads through `RESOURCE_VIEW`, and deduplicate daemon notifications across transient window remounts with `ig_toast_push_keyed()`.",
        .code_title   = "async/resource_action_channel.c",
        .code_snippet =
            "/* 1. Single production wire channel (live Unix socket or recorded chaos replay) */\n"
            "ig_channel_t *ch = ig_channel_create(ctx, &(ig_channel_desc_t){\n"
            "    .framing = IG_CHAN_NDJSON, .on_event = on_daemon_event, .ud = app,\n"
            "});\n"
            "ig_channel_attach_replay_mem(ch, k_trace, sizeof(k_trace) - 1u, &chaos);\n"
            "ig_channel_connect(ch);\n"
            "\n"
            "/* 2. Single-flight optimistic mutation bound via .action */\n"
            "ig_action_t *save = ACTION(ctx, .policy = IG_ACT_DROP_WHILE_PENDING,\n"
            "                           .optimistic = on_opt, .run = send_rpc, .rollback = on_rb,\n"
            "                           .toast_done = \"Saved\", .ud = app);\n"
            "BUTTON(.label = \"Save\", .variant = IG_BTN_SOLID, .action = save);\n"
            "\n"
            "/* 3. Debounced search input + 1-macro RESOURCE_VIEW */\n"
            "TEXTFIELD(.value_sig = query.sig, .debounce_ms = 200u, .on_change = on_query, .ud = app);\n"
            "RESOURCE_VIEW(.resource = res, .mount_ready = mount_results,\n"
            "              .empty_title = \"No matching items\", .ud = app);",
        .demo_title   = "Try It Live: Async Resource, Optimistic Action & Wire Channel Chaos",
        .demo_caption = "Test stale-request cancellation, single-flight optimistic rollback, debounced ResourceView filtering, and recorded-trace channel chaos.",
    },

    /* 15: platform-apis */
    {
        .slug         = "platform-apis",
        .section      = "Application Patterns",
        .title        = "GPU Images, Temporal & OS Plumbing",
        .subtitle     = "Direct-to-metal GPU textures, pure-C11 Temporal calendar math, and opt-in native OS plumbing.",
        .badge        = "Ch. 16",
        .lead         = "Igni v0.4.0 adds three opt-in pure-C11 subsystems that dead-code-strip to 0 bytes when unused: `ig_image_t` GPU textures, `ig_plain_date_t` Temporal math, and `ig_os_*` / `ig_prefs_*`.",
        .body_a       = "Upload RGBA8 textures or zero-copy `DMA-BUF` / `VkImage` / `ImageBitmap` surfaces, compute Gregorian dates without `<time.h>`, and check `ig_os_capabilities()` before file dialogs, notifications, or tray icons.",
        .heading_b    = "Images, Temporal & Opt-In OS Plumbing Together",
        .body_b       = "Attach texture lifetimes to `ig_image_own_in_scope()`, run duration math with end-of-month clamping, and persist preferences across XDG config files on Linux and `localStorage` in WebAssembly.",
        .code_title   = "platform/v4_platform_apis.c",
        .code_snippet =
            "/* 1. GPU Image with mip-assisted blur backdrop (0 layout on fx updates) */\n"
            "ig_image_t cover = ig_image_create_rgba8(ctx, rgba, w, h,\n"
            "                                         IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);\n"
            "ig_image_own_in_scope(ctx, cover);\n"
            "IMAGE(cover, .w = pct(100.0f), .h = rem(10.0f), .fit = IG_FIT_COVER,\n"
            "      .radius_rem = 0.65f, .blur_px = 20.0f, .saturation = 1.2f);\n"
            "\n"
            "/* 2. Pure ISO C11 Temporal math (end-of-month clamped, zero <time.h>) */\n"
            "ig_plain_date_t today   = ig_temporal_today(ctx);\n"
            "ig_plain_date_t next_mo = ig_date_add_months(today, 1);\n"
            "int64_t         span    = ig_date_days_between(today, next_mo);\n"
            "\n"
            "/* 3. Opt-in OS plumbing (Linux XDG portals / D-Bus / Wayland + WASM fallbacks) */\n"
            "ig_prefs_t *prefs = ig_prefs_open(ctx, \"com.stonebreak.myapp\");\n"
            "ig_prefs_set_bool(prefs, \"dark_mode\", true);\n"
            "if (ig_os_capabilities(ctx) & IG_OS_CAP_FILE_DIALOG) {\n"
            "    ig_os_file_open(ctx, win, &(ig_file_dialog_opts_t){ .title = \"Open\" }, on_picked, app);\n"
            "}",
        .demo_title   = "Try It Live: Temporal Calendar Math & Runtime OS Capabilities",
        .demo_caption = "Step dates across leap years and month-ends using pure-C11 Temporal and inspect active backend OS capabilities.",
    },

    /* 16: canvas-motion */
    {
        .slug         = "canvas-motion",
        .section      = "Application Patterns",
        .title        = "2D Canvas, Custom Vectors & Motion",
        .subtitle     = "Immediate-inside-retained 2D vector drawing, infinite pan/zoom cameras, custom 24x24 vector icons, and zero-layout 144 Hz springs & FLIP glides.",
        .badge        = "Ch. 17",
        .lead         = "Retained scene nodes excel for UI controls, forms, and layouts, while node graphs, timelines, schematics, and custom plots want direct imperative drawing. `CANVAS_2D` bridges both worlds: mount one retained layout node once, then stream lines, Beziers, arcs, gradients, shaped text, and hit regions straight into `ig_render_plan_t` with zero per-frame heap allocations.",
        .body_a       = "Pair `CANVAS_2D` with `ig_viewport_2d_t` for infinite pan and cursor-anchored wheel zoom, author custom 24x24 button icons via `.on_paint_vec` with `IG_STROKE_VIEWBOX` optical hairline scaling, and drive 144 Hz springs and `ig_anim_flip_record()` / `ig_anim_flip_play()` reorder glides strictly on GPU paint properties (`0` layout passes).",
        .heading_b    = "A Complete Pan/Zoom 2D Canvas with Hit Regions",
        .body_b       = "Store `ig_viewport_2d_t` and your selection state inside scope-owned `STATE(ctx, T)`. When the camera pans, zooms, or a hit region is clicked, only `watch_sig` increments and `on_paint` replays directly into the frame arena.",
        .code_title   = "canvas/bezier_canvas.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct {\n"
            "    ig_viewport_2d_t vp;\n"
            "    ig_sig_i32_t     rev;\n"
            "    uint64_t         selected;\n"
            "} canvas_state_t;\n"
            "\n"
            "static void on_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {\n"
            "    canvas_state_t *s = (canvas_state_t *)ud;\n"
            "    const ig_tokens_t *tk = ig_ctx_tokens(ctx);\n"
            "    (void)rect;\n"
            "    ig_paint_save(p);\n"
            "    ig_paint_apply_viewport(p, &s->vp);\n"
            "\n"
            "    ig_vec2_t p0 = { 48.0f, 128.0f }, c1 = { 160.0f, 24.0f };\n"
            "    ig_vec2_t c2 = { 260.0f, 200.0f }, p1 = { 372.0f, 96.0f };\n"
            "    ig_paint_cubic_bezier(p, p0, c1, c2, p1, 2.5f, tk->accent);\n"
            "    ig_paint_circle(p, p0.x, p0.y, 10.0f, tk->surface_card, 2.0f, tk->accent);\n"
            "    ig_paint_hit_circle(p, 1u, p0.x, p0.y, 14.0f, IG_CURSOR_POINTER, \"Start Node\");\n"
            "    ig_paint_text(p, \"Start\", (ig_vec2_t){ p0.x, p0.y + 18.0f },\n"
            "                  IG_ALIGN_CENTER, IG_TYPE_SMALL, IG_FONT_WEIGHT_MEDIUM, tk->fg_primary);\n"
            "    ig_paint_restore(p);\n"
            "}\n"
            "\n"
            "static void on_hit(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {\n"
            "    canvas_state_t *s = (canvas_state_t *)ud;\n"
            "    if (ev->type == IG_EV_CLICK) {\n"
            "        s->selected = hit_id;\n"
            "        ig_set(ctx, s->rev, ig_get(ctx, s->rev) + 1); /* paint-only */\n"
            "    }\n"
            "}\n"
            "\n"
            "/* Inside on_mount(): */\n"
            "canvas_state_t *s = STATE(ctx, canvas_state_t);\n"
            "s->rev = ig_tsig_i32(ctx, 1);\n"
            "ig_viewport_2d_init(&s->vp, 0.35f, 4.0f);\n"
            "ig_viewport_2d_set_change_sig(&s->vp, s->rev.sig);\n"
            "CANVAS_2D(.w = pct(100.0f), .h = rem(16.0f), .bg_tok = IG_TOK_SURFACE_BASE,\n"
            "          .radius_rem = 0.65f, .watch_sig = s->rev.sig, .viewport = &s->vp,\n"
            "          .on_paint = on_paint, .on_hit = on_hit, .ud = s,\n"
            "          .a11y_label = \"Interactive Bezier canvas\");",
        .demo_title   = "Try It Live: Interactive 2D Bezier Canvas & Camera",
        .demo_caption = "Drag to pan, scroll or click Zoom buttons to scale, and click any control node to inspect live coordinates with 0 layout passes.",
    },

    /* 17: custom-components */
    {
        .slug         = "custom-components",
        .section      = "Application Patterns",
        .title        = "Authoring Custom Components & C11 Widget Libraries",
        .subtitle     = "Build reusable leaf widgets, slotted `{ ... }` containers, and zero-boilerplate `ig_node_*` decorators in pure ISO C11.",
        .badge        = "Ch. 18",
        .lead         = "Igni is a public C11 SDK, not a closed widget catalog. User-authored components and third-party widget libraries compose as true peers of Igni's 65 built-in controls—returning 32-bit `ig_node_t` handles, accepting designated initializers or empty `()` calls, and compiling cleanly under `-std=c11 -Wpedantic`.",
        .body_a       = "Instead of bloating every custom struct with duplicate tooltip, click, context-menu, and accent fields, return the root `ig_node_t` from `COMPONENT` (or the inner child slot from `CONTAINER`) and attach cross-cutting behavior at the call site with `ig_node_set_tooltip()`, `ig_node_on_click()`, `ig_node_set_menu()`, and `ig_node_set_accent()`.",
        .heading_b    = "A Reusable C11 Component & Slotted Container Kit",
        .body_b       = "Notice how `CHANNEL_ROW` mounts once, accepts optional fields (`CHANNEL_ROW()` and `CHANNEL_ROW(.label = ...)` both work), and returns its `ig_node_t` handle so callers can attach click handlers, tooltips, or context menus without changing `channel_row_t`.",
        .code_title   = "widgets/telemetry_kit.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "/* 1. Slotted container: mounts outer chrome and returns inner child slot */\n"
            "typedef struct { const char *title; ig_sig_t badge_sig; } section_t;\n"
            "\n"
            "CONTAINER(build_section, section_t, ctx, s) {\n"
            "    ig_node_t slot = IG_NODE_NULL;\n"
            "    CARD(.title = s->title ? s->title : \"Section\", .elev = IG_ELEV_1) {\n"
            "        if (!ig_sig_is_null(s->badge_sig)) {\n"
            "            BADGE(.label_sig = s->badge_sig, .tone = IG_TONE_ACCENT);\n"
            "        }\n"
            "        slot = ig_build_col(ctx, &(const ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.45f) });\n"
            "    }\n"
            "    return slot;\n"
            "}\n"
            "#define SECTION(...) CALL_CONTAINER(build_section, section_t, __VA_ARGS__)\n"
            "\n"
            "/* 2. Leaf component: non-NULL zero-defaulted spec, returns mounted ig_node_t */\n"
            "typedef struct { const char *label; ig_sig_t val_sig; } metric_row_t;\n"
            "\n"
            "COMPONENT(build_metric_row, metric_row_t, ctx, s) {\n"
            "    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
            "        .align_y = IG_CENTER, .pad = pad_xy_rem(0.75f, 0.50f),\n"
            "        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f) {\n"
            "        TEXT(s->label ? s->label : \"Metric\", .role = IG_TYPE_SMALL, .wrap = true);\n"
            "        BADGE(.label_sig = s->val_sig, .tone = IG_TONE_ACCENT);\n"
            "    }\n"
            "}\n"
            "#define METRIC_ROW(...) CALL_COMPONENT(build_metric_row, metric_row_t, __VA_ARGS__)\n"
            "\n"
            "/* 3. Plain C helper using VIEW(ctx) + explicit ig_node_* decorators */\n"
            "static void mount_inspector(ig_ctx_t *ctx, app_t *a) {\n"
            "    VIEW(ctx) {\n"
            "        SECTION(.title = \"GPU Telemetry\", .badge_sig = a->mode_txt.sig) {\n"
            "            ig_node_t row = METRIC_ROW(.label = \"Frame Time\", .val_sig = a->ms_txt.sig);\n"
            "            ig_node_set_tooltip(ctx, row, \"Click to inspect frame pacing\");\n"
            "            ig_node_on_click(ctx, row, on_select_metric, a);\n"
            "        }\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Custom COMPONENT, Slotted CONTAINER & Node Decorators",
        .demo_caption = "Click any custom channel row to solo it, right-click for its attached context menu, or switch subtree accents with 0 layout passes.",
    },

    /* 18: api — Central Auto-Generated Searchable API Reference (#/docs/api) */
    {
        .slug         = "api",
        .section      = "Reference",
        .title        = "C11 API Reference",
        .subtitle     = "Every public function, macro, enum, and type extracted directly from Igni's core C11 headers.",
        .badge        = "API",
        .lead         = "This reference is generated automatically from `include/igni/core/` by `bin/gen_api_docs` and checked against the headers on every build with zero hand-copied signatures.",
        .body_a       = "Filter by symbol name, header file, or subsystem chip below, or query any symbol from your terminal in ~" IG_BENCH_DOC_MS_STR " with `igni doc show <symbol>`.",
        .heading_b    = "Terminal Lookup",
        .body_b       = "Run `igni doc api` for the full index or `igni doc show ig_scope_alloc` for exact signatures and parameters.",
        .code_title   = "api_lookup.sh",
        .code_snippet =
            "igni doc api\n"
            "igni doc show ig_scope_alloc\n"
            "igni doc show IG_SHOW\n"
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
 * Guarded by SITE_NAV_COUNT (defined in site_state.h, omitted by standalone tools/igni_doc.c)
 * so tools/ compiles with zero -Wunused-const-variable warnings while sharing g_site_docs[].
 */
#ifdef SITE_NAV_COUNT

#define SITE_DOC_MAX_STEPS 7u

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
        .shell_cmd     = "igni init my_app && igni run my_app",
        .shell_desc    = "Scaffold, build, and launch a standalone pure-C11 app in one command.",
        .steps_heading = "From Empty Folder to Running Everywhere",
        .step_count    = 5u,
        .steps = {
            {
                .num   = "01",
                .title = "Scaffold and run a standalone C11 project",
                .body  = "Running `igni init my_app` creates a clean `<igni/short.h>` app in `my_app/main.c` with no package manager, no `node_modules`, and no `Makefile` boilerplate (pass `--blueprint <name>` to start from one of 5 full application blueprints). Use `igni build my_app` or `igni run my_app` for sub-second incremental native builds, or `igni workbench my_app --live` (or `--detach` for agents) to hot-reload views in place in under 2 ms.",
            },
            {
                .num        = "02",
                .title      = "Use `<igni/short.h>` in views, `<igni/igni.h>` in headers",
                .body       = "View `.c` files include `<igni/short.h>` for concise declarative builders, while shared `.h` headers include `<igni/igni.h>` for the prefixed `IG_*` ABI (see Ch. 02 for the full comparison).",
                .code_title = "view.c",
                .code       =
                    "#include <igni/short.h>\n"
                    "MOUNT(ctx, root) {\n"
                    "    ROW(.gap = rem(0.5f)) { BUTTON(.label = \"Go\"); }\n"
                    "}",
            },
            {
                .num        = "03",
                .title      = "Allocate scope-owned state inside `on_mount()`",
                .body       = "Inside `on_mount()`, allocate per-window state with `STATE` (`ig_scope_calloc()`), create typed signals (`ig_tsig_i32()`, `ig_tsig_f32()`), derive display strings with `ig_tmemo_str()`, and mount your widgets once inside `MOUNT_WIN`.",
                .code_title = "mount_state.c",
                .code       =
                    "app_t *a   = STATE(ctx, app_t);\n"
                    "a->clicks  = ig_tsig_i32(ctx, 1);\n"
                    "a->opacity = ig_tsig_f32(ctx, 0.72f);\n"
                    "a->label   = ig_tmemo_str(ctx, fmt_label, a);",
            },
            {
                .num       = "04",
                .title     = "Compile the exact same file to WebAssembly",
                .body      = "Run `igni build my_app --wasm` (add `--release` for size optimization, or `igni run my_app --wasm` to serve locally). Because `my_app/main.c` never includes OS headers, it compiles into a freestanding `.wasm` bundle with zero `#ifdef __wasm__` blocks while discovering custom shaders and lazy route chunks automatically.",
                .shell_cmd = "igni build my_app --wasm",
            },
            {
                .num       = "05",
                .title     = "Verify every edit in one command with `igni check`",
                .body      = "Run `igni check` to build your app, enforce lint rules, stress-test layouts against long unbroken strings across screen sizes, and audit every route and overlay — returning structured JSON diagnostics and a single labeled contact sheet.",
                .shell_cmd = "igni check my_app --stress-text --screenshots-dir /tmp/chk --json",
            },
        },
        .gotcha_title = "Never store app state on main()'s stack",
        .gotcha_body  = "On Linux, `ig_app_run()` blocks until the window closes, so a stack variable inside `main()` appears to work. In WebAssembly, `ig_app_run()` registers callbacks and returns immediately to the browser event loop, destroying `main()`'s stack frame. Always allocate per-window state with `ig_scope_alloc()` inside `on_mount()`.",
    },

    /* 01: short-syntax */
    {
        .chapter_num   = "02",
        .sidebar_label = "02. Declarative C11 & short.h",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Two Clean Layers Over One Pure-C11 Engine",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Why flat compound literals instead of a template DSL",
                .body       = "External UI languages (QML, JSX, Slint, XAML) require a separate parser, language server, debugger map, and build step. Igni uses flat ISO C11 designated initializers (`BOX(.pad = pad_rem(1.0f), .bg_tok = IG_TOK_SURFACE_CARD)` — zero nested `.layout` or `.style` sub-structs, matching all 64 other widgets): unset fields zero-initialize deterministically, typos fail at compile time with exact line numbers, and `gdb`/`clangd` `.field` autocomplete work out of the box.",
            },
            {
                .num        = "02",
                .title      = "Canonical `<igni/igni.h>` vs. `<igni/short.h>` side by side",
                .body       = "Both styles compile to the exact same canonical `IG_*` calls with zero runtime cost — choose prefixed `IG_*` in shared headers and `<igni/short.h>` in view `.c` files.",
                .code_title = "compare_syntax.c",
                .code       =
                    "/* Canonical (<igni/igni.h>) — 100% collision-free in headers */\n"
                    "IG_BOX(&(ig_box_t){ .pad = ig_pad_rem(0.75f), .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f }) {\n"
                    "    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f) }) {\n"
                    "        IG_TEXT(\"Status\", &(ig_text_t){ .role = IG_TYPE_SMALL });\n"
                    "        IG_BUTTON(&(ig_btn_t){ .label = \"Run\", .variant = IG_BTN_SOLID });\n"
                    "    }\n"
                    "}\n"
                    "\n"
                    "/* Opt-in (<igni/short.h>) — identical generated machine code */\n"
                    "BOX(.pad = pad_rem(0.75f), .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f) {\n"
                    "    ROW(.gap = rem(0.5f)) {\n"
                    "        TEXT(\"Status\", .role = IG_TYPE_SMALL);\n"
                    "        BUTTON(.label = \"Run\", .variant = IG_BTN_SOLID);\n"
                    "    }\n"
                    "}",
            },
            {
                .num        = "03",
                .title      = "Zero-arg containers, `VIEW(ctx)` helpers & collision-safe lengths",
                .body       = "Empty containers (`COL()`, `ROW()`, `BOX()`) pass `NULL` with zero stack-frame overhead, and plain `TEXT(\"Hello\")` calls the fast 2-register `ig_build_text_str()`. Inside modular sub-view helper functions, wrap declarative macros in `VIEW(ctx)` (`IG_VIEW(ctx)`) so private `_ig_ctx` never leaks into function signatures. Function-like length macros (`rem()`, `px()`, `pct()`, `pad_rem()`) only expand before `(`, so local variables named `rem` or `px` never collide.",
            },
            {
                .num        = "04",
                .title      = "File-scope `.rodata` specs with `IG_*_CONST` under `-Wpedantic`",
                .body       = "Because `ig_rem()` and `ig_pad_rem()` are `static inline` functions, strict `-std=c11 -Wpedantic` forbids them inside file-scope `static const` initializers. Use the constant brace-initializer macros (`IG_REM_CONST`, `IG_PX_CONST`, `IG_PCT_CONST`, `IG_GROW_CONST`, `IG_PAD_REM_CONST`, `IG_PAD_XY_REM_CONST`) to hoist immutable spec structs directly into `.rodata`.",
                .code_title = "static_rodata_spec.c",
                .code       =
                    "static const ig_box_t k_card_spec = {\n"
                    "    .dir = IG_DIR_COL, .gap = IG_REM_CONST(0.5f),\n"
                    "    .pad = IG_PAD_XY_REM_CONST(1.0f, 0.75f), .w = IG_PCT_CONST(100.0f),\n"
                    "    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1,\n"
                    "};",
            },
            {
                .num        = "05",
                .title      = "Identical `igni lint` enforcement on both styles",
                .body       = "`igni lint` tracks `<igni/short.h>` and `IG_SHORT_NAMES` automatically, catching missing `.a11y_label` on `ICON_BUTTON`, unbounded dynamic text, hardcoded `px(16)` layout sizes, and (with strict hygiene enabled) oversized view files over 1,000 lines or `mount_*` functions over 220 lines.",
                .shell_cmd  = "igni lint --strict-hygiene --json main.c",
            },
        },
        .gotcha_title = "Never include <igni/short.h> in a public library header",
        .gotcha_body  = "Because `<igni/short.h>` defines short uppercase macros like `BOX`, `ROW`, `BUTTON`, and `TEXT`, keep it scoped to `.c` implementation files (or private view headers). Public `.h` headers should always `#include <igni/igni.h>` so downstream callers stay 100% collision-free.",
    },

    /* 02: mental-model */
    {
        .chapter_num   = "03",
        .sidebar_label = "03. Mental Model",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Tracing One Update End to End",
        .step_count    = 3u,
        .steps = {
            {
                .num        = "01",
                .title      = "Follow a counter click from 1 to 2",
                .body       = "When the user clicks `Increment`, Igni hit-tests the live scene, runs `on_inc()`, and `ig_set()` writes `2` to `a->clicks`. That write wakes only `fmt_label()` (`ig_tmemo_str()`), which formats `\"Clicks: 2\"` and patches the single `TEXT_BIND` node. Your `on_mount()` function and sibling controls never run again.",
                .code_title = "click_update.c",
                .code       =
                    "/* Only readers of a->clicks wake up; on_mount() never re-executes */\n"
                    "int32_t next = ig_get(ev->ctx, a->clicks) + 1;\n"
                    "ig_set(ev->ctx, a->clicks, next); /* 1 -> 2 */",
            },
            {
                .num   = "02",
                .title = "Keep paint-only changes out of the layout solver",
                .body  = "Updating colors, `.opacity_sig` (or `ig_bind_opacity()`), hover highlights, progress fills, scroll offsets, or toggling themes (`ig_theme_toggle()`) never changes box sizes. Igni marks only paint dirty (`0` layout passes, " IG_BENCH_PAINT_NS_STR " per update) and skips layout completely.",
            },
            {
                .num   = "03",
                .title = "Sleep at 0% CPU between events",
                .body  = "Because nothing polls at 60 FPS to redraw a static window, an idle Igni app blocks in the OS event loop at 0% CPU and submits zero GPU frames until the next pointer move, keypress, timer (`ig_timer_every()`), or async wake (`ig_async_post()`).",
            },
        },
        .gotcha_title = "Don't call your mount function again to refresh numbers",
        .gotcha_body  = "If you are coming from React or immediate-mode UI, your first instinct might be to call `mount_panel()` inside a click handler to show a new value. Calling a mount function twice appends a second copy of the panel! Put changing values in signals and bind them once with `TEXT_BIND` during `on_mount()`.",
    },

    /* 02: architecture */
    {
        .chapter_num   = "04",
        .sidebar_label = "04. Nodes & Scopes",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Safe Memory & Scoped Context Without a GC",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "32-bit generational handles turn stale references into safe no-ops",
                .body  = "Every `ig_node_t`, `ig_sig_t`, `ig_scope_t`, and `ig_doc_t` packs a 20-bit array slot and a 12-bit generation counter. Disposing a slot bumps its generation so `ig_node_is_alive()` returns `false` in O(1) and stale calls safely do nothing.",
            },
            {
                .num   = "02",
                .title = "Flat SoA pools keep hot data tight in cache",
                .body  = "Instead of one bloated widget struct, tree links, layout inputs, computed rectangles (`ig_rect_t`), styles, and accessibility records live in separate growable arrays. Pre-reserving with `ig_nodes_reserve()` mounts 100,000 nodes in " IG_BENCH_MOUNT_MS_STR " (" IG_BENCH_MOUNT_BYTES_NODE_STR "/node, " IG_BENCH_MOUNT_RAM_STR " live).",
            },
            {
                .num   = "03",
                .title = "Scopes own every resource created inside them",
                .body  = "Every node, signal, effect, timer, event listener, and `ig_scope_alloc()` block attaches to the active `ig_scope_t`. Disposing a scope with `ig_scope_dispose()` cancels listeners first, runs `ig_on_cleanup()` hooks in LIFO order, frees scope memory, and bumps every slot generation in O(k).",
            },
            {
                .num        = "04",
                .title      = "Share stores down a subtree with `ig_provide()` & `ig_use_context()`",
                .body       = "Avoid globals and five-level `ud` prop-drilling by registering a pointer on an ancestor scope with `ig_provide()` and an `IG_CONTEXT_KEY()`. Any descendant mounted inside that scope looks it up in O(depth) with `ig_use_context()`.",
                .code_title = "scoped_context.c",
                .code       =
                    "static ig_ctx_key_t store_key(void) {\n"
                    "    return IG_CONTEXT_KEY(\"app_store\");\n"
                    "}\n"
                    "\n"
                    "/* In parent on_mount(): */\n"
                    "ig_provide(ctx, store_key(), store);\n"
                    "\n"
                    "/* In any deeply nested child component: */\n"
                    "store_t *s = (store_t *)ig_use_context(ctx, store_key());",
            },
        },
        .gotcha_title = "Allocate callback state in the same scope as its widget",
        .gotcha_body  = "Stale node handles safely no-op, but a raw C struct pointer passed in `ud` will dangle if it lived in a shorter-lived scope than a timer or listener that still references it. Always allocate view state with `ig_scope_alloc()` inside the exact scope that creates its widgets and timers.",
    },

    /* 03: signals */
    {
        .chapter_num   = "05",
        .sidebar_label = "05. Signals & Memos",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Typed Signals, Memos, Formatting, Persistence & Effects",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Typed (`ig_sig_i32_t`) vs. Untyped (`ig_sig_t`) signals",
                .body       = "Create app signals with `ig_tsig_bool()`, `ig_tsig_i32()`, `ig_tsig_f32()`, `ig_tsig_str()`, or `ig_tsig_rgba()`. They work with `_Generic` `ig_get()` and `ig_set()`, and unwrap via `.sig` for widget specs. Core helpers like `ig_sig_ptr()`, `ig_doc_version_sig()`, `ig_theme_signal()`, and `ig_win_bp_signal()` return raw `ig_sig_t`: read those with explicit `ig_sig_get_i32()`, `ig_sig_get_bool()`, or `ig_sig_get_ptr()` (passing raw `ig_sig_t` to `ig_get()` fails to compile by design).",
                .code_title = "typed_vs_untyped.c",
                .code       =
                    "/* Typed signal: compile-time checked ig_get()/ig_set(), pass .sig to widgets */\n"
                    "ig_sig_i32_t qty = ig_tsig_i32(ctx, 2);\n"
                    "ig_set(ctx, qty, ig_get(ctx, qty) + 1);\n"
                    "\n"
                    "/* Untyped ig_sig_t from core APIs: use explicit ig_sig_get_*() */\n"
                    "int32_t rev = ig_sig_get_i32(ctx, ig_theme_signal(ctx));",
            },
            {
                .num   = "02",
                .title = "Derive values cleanly with diamond-glitch-free memos",
                .body  = "If signal `A` feeds both `B` and `C`, and memo `D` reads both, naive listener lists fire `D` twice with a stale half-updated pair. `ig_tmemo_i32()` and `ig_tmemo_str()` flush in topological order so `D` runs once (" IG_BENCH_DIAMOND_NS_STR ") and skips downstream work when the output is unchanged.",
            },
            {
                .num   = "03",
                .title = "Coalesce multi-signal writes with `BATCH`",
                .body  = "Whenever one action updates multiple signals (such as changing both price and quantity), wrap those writes in `BATCH`. Memos and effects wait until the closing brace and flush once.",
            },
            {
                .num        = "04",
                .title      = "Run custom side effects with `UNTRACK`",
                .body       = "Prefer direct widget bindings (`.opacity_sig`, `.bg_sig`, `.disabled_sig`, `.tone_sig`, or `TEXT_BIND` with `.fixed_box = true`). When you need custom imperative sync, create a scope-owned effect with `ig_effect_create()` and wrap non-subscribing reads in `UNTRACK`.",
                .code_title = "effect_untrack.c",
                .code       =
                    "static void sync_badge(ig_ctx_t *ctx, void *ud) {\n"
                    "    cart_t *c = (cart_t *)ud;\n"
                    "    int32_t total = ig_get(ctx, c->subtotal); /* Subscribes to subtotal */\n"
                    "    UNTRACK(ctx) {\n"
                    "        /* Reads qty for logging without subscribing this effect to qty */\n"
                    "        int32_t n = ig_get(ctx, c->qty);\n"
                    "        if (total > 100) log_large_order(n, total);\n"
                    "    }\n"
                    "}\n"
                    "/* Inside on_mount(): */\n"
                    "ig_effect_create(ctx, sync_badge, c);",
            },
            {
                .num        = "05",
                .title      = "Zero-ceremony `ig_tsig_fmt()` & persistent `ig_psig_*()` signals",
                .body       = "Skip `char buf[64]; snprintf(); ig_set()` boilerplate with `ig_tsig_fmt()` (or `ig_sig_fmt()` for untyped `ig_sig_t`): it formats on the stack (`<= 256 B`) and short-circuits with zero dirty propagation when the string is unchanged. For user settings persisted across restarts (`$XDG_CONFIG_HOME` on Linux, `localStorage` on WASM), create bidirectional `ig_psig_bool()`, `ig_psig_i32()`, `ig_psig_f32()`, or `ig_psig_str()` signals directly over `ig_prefs_t`.",
                .code_title = "fmt_and_psig.c",
                .code       =
                    "/* Stack-first printf straight into a string signal (0 work if unchanged) */\n"
                    "ig_tsig_fmt(ctx, app->status_txt, \"FPS: %d  |  %u items\", fps, count);\n"
                    "\n"
                    "/* 1-line persistent preference signals (auto-loaded, flushed only on change) */\n"
                    "ig_prefs_t   *prefs   = ig_prefs_open(ctx, \"com.stonebreak.myapp\");\n"
                    "ig_sig_bool_t compact = ig_psig_bool(ctx, prefs, \"compact_mode\", false);\n"
                    "ig_sig_f32_t  split   = ig_psig_f32(ctx,  prefs, \"sidebar_ratio\", 0.28f);",
            },
        },
        .gotcha_title = "Watch for effect loops and unintended text re-layout",
        .gotcha_body  = "Writing to a signal inside an `ig_effect_create()` callback that also reads that same signal can loop unless guarded by equality or `UNTRACK`. Also note that `TEXT_BIND` triggers layout whenever text length changes unless you set `.fixed_box = true` on fast-changing counters.",
    },

    /* 04: control-flow */
    {
        .chapter_num   = "06",
        .sidebar_label = "06. Views & Lists",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Choosing the Right Structural Primitive",
        .step_count    = 5u,
        .steps = {
            {
                .num   = "01",
                .title = "Toggle optional subtrees with `SHOW`",
                .body  = "Pass a boolean signal and a mount callback to `SHOW`. Nothing allocates while false; when the signal flips true, Igni pushes a child scope and mounts the branch, then disposes it cleanly when the signal flips back.",
            },
            {
                .num        = "02",
                .title      = "Switch tabs with `SWITCH` or remount slices with `REACTIVE_SLOT`",
                .body       = "Use `SWITCH` with `MATCH` and `MATCH_DEFAULT` for tabs and routed pages. When a compact panel genuinely needs to rebuild whenever a filter or selection signal changes, wrap just that slice in `REACTIVE_SLOT`.",
                .code_title = "switch_and_slot.c",
                .code       =
                    "SWITCH(state->tab.sig) {\n"
                    "    MATCH(0, mount_overview, state);\n"
                    "    MATCH(1, mount_metrics,  state);\n"
                    "    MATCH_DEFAULT(mount_overview, state);\n"
                    "}\n"
                    "\n"
                    "/* Disposes prior child scope & remounts whenever filter_rev changes */\n"
                    "REACTIVE_SLOT(state->filter_rev.sig, mount_filtered_cards, state);",
            },
            {
                .num        = "03",
                .title      = "Preserve row identity with `ig_sig_ptr()` & 64-bit keyed `FOR`",
                .body       = "Store your list pointer in `ig_sig_ptr()`. After mutating your C array in place, call `ig_sig_notify()` so `FOR` moves existing mounted rows by their stable 64-bit key instead of recreating widgets or dropping keyboard focus.",
                .code_title = "notify_for.c",
                .code       =
                    "/* Mutate C array in place, then notify keyed FOR reconciler */\n"
                    "list->items[list->count++] = (task_t){ .id = next_id++, .label = \"Ship\" };\n"
                    "ig_sig_notify(ctx, state->list_sig);",
            },
            {
                .num   = "04",
                .title = "Virtualize massive datasets with `VLIST` & 2D `VGRID`",
                .body  = "Mounting 100,000 rows up front wastes memory when only ~25 fit on screen. `VLIST` mounts only the visible viewport plus overscan (~" IG_BENCH_VSCROLL_MOUNTED_STR " live nodes, " IG_BENCH_VSCROLL_US_STR " per scroll frame), and `VGRID` brings the same `O(visible)` pooled-scope recycling to responsive auto-fit 2D card grids (`min_col_rem`, `row_height_rem`, 2D arrow-key navigation, and `ig_vgrid_scroll_to_index()`).",
            },
            {
                .num        = "05",
                .title      = "Struct slices (`FOR_SLICE`), multi-selection (`ig_selection_t`) & FLIP glides",
                .body       = "Use `FOR_SLICE` to reconcile plain C struct arrays by 64-bit key offset with zero sibling teardown — keyed reorders and inserts glide smoothly via paint-only GPU FLIP transforms (and snap in 0 ms under `prefers-reduced-motion`). Pair `FOR_SLICE`, `VLIST`, `VGRID`, or `DATA_GRID` with a scope-owned `ig_selection_t` for standard desktop click, `Ctrl+Click`, `Shift+Click` range, and `Ctrl+A` selection.",
                .code_title = "for_slice_vgrid_sel.c",
                .code       =
                    "ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);\n"
                    "\n"
                    "/* Keyed C struct slice with safe live lookup via SLICE_AT() */\n"
                    "FOR_SLICE(.list_sig = app->ver.sig, .items_fn = get_tracks,\n"
                    "          .elem_stride = sizeof(track_t), .key_offset = offsetof(track_t, id),\n"
                    "          .mount_item = mount_track_row, .ud = app);\n"
                    "\n"
                    "/* Responsive O(visible) 2D virtualized card grid wired to ig_selection_t */\n"
                    "VGRID(.total_count = app->asset_count.sig, .selection = sel,\n"
                    "      .min_col_rem = 11.5f, .row_height_rem = 9.5f, .gap_rem = 0.75f,\n"
                    "      .mount_cell = mount_asset_card, .ud = app,\n"
                    "      .h = rem(20.0f), .a11y_label = \"Asset catalog\");",
            },
        },
        .gotcha_title = "Never return the array index as your `FOR` key",
        .gotcha_body  = "If your key callback returns `idx` (`0, 1, 2`) and you delete the first item, every remaining item shifts index and inherits the wrong row's widgets and focus. Always return a stable 64-bit ID stored on each record, or hash a unique string with `ig_hash_str()`.",
    },

    /* 05: layout */
    {
        .chapter_num   = "07",
        .sidebar_label = "07. Layout & Grid",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Responsive Layout From 310px to Ultrawide",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Know when to use `.fill`, `grow()`, and `pct()`",
                .body       = "Express spacing and caps in `rem()` and `pad_rem()` (reserve `px()` for `<= 6px` hairlines and focus rings). Pick the right fill unit: `.fill = true` expands a container on both axes, `grow()` claims remaining space along a flex row or column beside siblings, and `pct()` matches the parent's inner axis directly.",
                .code_title = "sizing_units.c",
                .code       =
                    "/* Full-width row inside a column: w = 100% */\n"
                    "ROW(.w = pct(100.0f), .gap = rem(0.5f)) {\n"
                    "    /* Search input takes remaining horizontal space beside the button */\n"
                    "    TEXTFIELD(.w = grow(1.0f), .a11y_label = \"Search\");\n"
                    "    BUTTON(.label = \"Go\");\n"
                    "}",
            },
            {
                .num   = "02",
                .title = "Use Flexbox for toolbars and CSS Grid for multi-column cards",
                .body  = "`ROW` and `COL` handle headers, action strips, and vertical stacks (add `.wrap = true` on button rows so narrow screens never overflow). For dashboards and galleries, `GRID` parses `rem`, `fr`, `minmax()`, and `repeat(auto-fit, ...)` directly.",
            },
            {
                .num   = "03",
                .title = "Attach `rem` breakpoints directly to widget specs",
                .body  = "Igni classifies widths via `ig_breakpoint()` into `IG_BP_XS` (`<24rem`), `IG_BP_SM` (`<34rem`), `IG_BP_MD` (`<48rem`), `IG_BP_LG` (`<64rem`), and `IG_BP_XL` (`>=64rem`). Attach `BELOW_BP`, `FROM_BP`, or `UNTIL_BP` on any container or control; hidden nodes leave layout, Tab order, and accessibility automatically.",
            },
            {
                .num   = "04",
                .title = "Bound scroll containers and cap line length on wide monitors",
                .body  = "`SCROLL` needs a bounded height (an explicit `rem()` height or a `.fill = true` ancestor chain) to compute overflow, and reserves its scrollbar gutter automatically. On wide screens, cap prose width via `.max_w` with `rem()` centered inside a full-bleed base surface.",
            },
            {
                .num        = "05",
                .title      = "Declarative `.pos`, `.inset`, `.aspect_ratio` & `IG_POS_STICKY` headers",
                .body       = "Skip post-mount `ig_node_set_layout()` calls by setting `.pos` (`IG_POS_RELATIVE`, `IG_POS_ABSOLUTE`, or `IG_POS_STICKY`) and `.inset` straight on `BOX`, `ROW`, `COL`, and `IMAGE` (plus `.aspect_ratio` and `.pointer_events` on `BOX`/`IMAGE`, and `.role`/`.heading_level` on containers). Inside `SCROLL`, `IG_POS_STICKY` pins section headers to `.inset.top` during render-plan compilation with 0 extra scroll layout passes.",
                .code_title = "sticky_and_inset.c",
                .code       =
                    "SCROLL(.scroll_y = true, .w = pct(100.0f), .h = rem(18.0f)) {\n"
                    "    /* Pinned section header: 0 extra layout passes while scrolling */\n"
                    "    BOX(.pos = IG_POS_STICKY, .inset = { .top = rem(0.0f) },\n"
                    "                    .w = pct(100.0f), .pad = pad_xy_rem(0.75f, 0.4f),\n"
                    "        .bg_tok = IG_TOK_SURFACE_ELEVATED, .z_index = 2,\n"
                    "        .heading_level = 3) {\n"
                    "        TEXT(\"Pinned Section\", .role = IG_TYPE_SMALL);\n"
                    "    }\n"
                    "    /* Full-bleed decorative backdrop overlay via ABSOLUTE + inset */\n"
                    "    IMAGE(cover, .pos = IG_POS_ABSOLUTE, .inset = pad_rem(0.0f),\n"
                    "          .fit = IG_FIT_COVER, .aspect_ratio = 16.0f / 9.0f,\n"
                    "          .pointer_events = IG_PE_NONE, .decorative = true);\n"
                    "}",
            },
        },
        .gotcha_title = "Bound every dynamic string with `.wrap`, `.max_lines`, or `IG_TEXT_ELLIPSIS`",
        .gotcha_body  = "A 310px phone or narrow tile is only about 19 `rem` wide. When `.wrap = true` is set, core layout breaks long unbroken strings like URLs, hashes, and file paths at character boundaries so layouts never overflow horizontally. Pair `.wrap = true` with `.max_lines` on card previews (or `.overflow = IG_TEXT_ELLIPSIS` on single-line labels) to clamp cleanly and automatically attach a hover and focus tooltip showing the full text whenever it is truncated.",
    },

    /* 06: rendering */
    {
        .chapter_num   = "08",
        .sidebar_label = "08. Themes & Shaders",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Core Concepts",
        .step_count    = 7u,
        .steps = {
            {
                .num        = "01",
                .title      = "Style with semantic tokens and presets",
                .body       = "Avoid raw RGB literals in views so Dark and Light modes always meet WCAG contrast. Bind surfaces and text to semantic tokens, flip themes atomically with `ig_theme_toggle()`, or pull OS colors through `ig_theme_load_with()`.",
                .code_title = "custom_theme_loader.c",
                .code       =
                    "static void load_host_accent(ig_theme_t *th, void *ud) {\n"
                    "    (void)ud;\n"
                    "    th->accent = ig_rgba_hex(\"#00d4ff\", 1.0f);\n"
                    "}\n"
                    "\n"
                    "/* Built-in presets: IG_PRESET_STONEBREAK_DARK, IG_PRESET_STUDIO_INDIGO,\n"
                    " *                   IG_PRESET_STONEBREAK_LIGHT, IG_PRESET_WARM_PAPER */\n"
                    "ig_theme_t th;\n"
                    "ig_theme_load_with(&th, true, load_host_accent, NULL);\n"
                    "ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);",
            },
            {
                .num   = "02",
                .title = "Add depth with shadows, glass, 65 icons & `IG_STROKE_VIEWBOX`",
                .body  = "Set `.elev` (`IG_ELEV_1` to `IG_ELEV_3`) for smooth single-pass drop shadows, and `.backdrop_blur` for frosted floating chrome. Igni ships 65 built-in 24x24 vector icons (`IG_ICON_*`), supports custom 24x24 icon callbacks via `.on_paint_vec`, and defaults viewBox `IG_NODE_VECTOR` paths to `IG_STROKE_VIEWBOX` (scaling strokes cleanly with a `1.05 px` optical floor so icons stay razor-sharp at 12-16 px).",
            },
            {
                .num       = "03",
                .title     = "Compile one shader for every GPU backend",
                .body      = "Write a single GLSL 450 `.frag` file instead of maintaining separate Vulkan, WebGPU, and WebGL2 shaders. Run `igni shader init` to scaffold the standard uniform block, `igni shader check --json` to catch portability issues early, and `igni shader compile` to emit DEFLATE-packed SPIR-V for native alongside plain minified WGSL + WebGL2 for Brotli-optimal WASM wire size (or pass `--deflate-wasm` for raw-disk WASM packing).",
                .shell_cmd = "igni shader init fx.frag && igni shader check --json fx.frag && igni shader compile fx.frag --out build/shaders/fx.h --prefix fx",
            },
            {
                .num   = "04",
                .title = "Keep custom shaders portable (including dual-texture `u_image_b`)",
                .body  = "Start from `igni shader init` to get the shared 512-byte uniform block (rect, clip, time, DPI, theme colors, and 96 custom floats) plus premultiplied linear `out_color`. Bind up to two GPU textures via `.image` / `.image_b` (or paint-only `ig_shader_canvas_set_image()` and `ig_shader_canvas_set_image_b()`) sampled as `u_image` (`binding = 1`) and `u_image_b` (`binding = 2`) for crossfades, displacement maps, and LUTs. Use explicit float literals (`1.0`, not `1`) and keep derivatives like `fwidth` outside non-uniform branches.",
            },
            {
                .num   = "05",
                .title = "Scale effects cleanly on low-power hardware",
                .body  = "Gate `ig_on_frame()` with `.animate_sig` so paused shaders drop to 0% idle CPU. Inspect `ig_gpu_tier_t` or enable dynamic resolution scaling so heavy fragment effects step down cleanly while UI text stays at native DPI.",
            },
            {
                .num        = "06",
                .title      = "Embed live GLSL editing with `SHADER_PLAYGROUND`",
                .body       = "Mount `SHADER_PLAYGROUND` to let users edit and recompile GLSL 450 inside your app with inline `SH001..SH010` diagnostics and `Ctrl+Enter` rebuilds. In the browser, the built-in pure-C11 transpiler compiles GLSL directly to WebGPU WGSL and WebGL2 in memory; on native Vulkan, it invokes `glslc` for SPIR-V. For drawers or modals that patch an existing hero `SHADER_CANVAS`, use `SHADER_PLAYGROUND_EDITOR` (which dead-code-strips `SPLIT_PANE` from WASM) with `.external_canvas`, `.frameless = true`, `.hide_title = true`, `.header_extra`, a caller-owned `.doc`, and unmount shader persistence (shown below) so edits and the compiled shader survive closing the drawer. During local development, you can also watch any `.frag` file on disk with `igni workbench --shader <file.frag>` for instant live reloads.",
                .shell_cmd  = "igni workbench --shader shaders/fx.frag",
                .code_title = "shader_drawer_playground.c",
                .code       =
                    "SHADER_PLAYGROUND_EDITOR(\n"
                    "    .shader_name               = \"app.hero\",      /* auto-suffixed .live for safe Reset */\n"
                    "    .initial_src               = k_hero_glsl,\n"
                    "    .doc                       = app->hero_doc,   /* kept alive across drawer close/reopen */\n"
                    "    .initial_shader            = app->hero_sh,\n"
                    "    .external_canvas           = app->hero_cv,\n"
                    "    .animate_sig               = app->playing.sig,\n"
                    "    .frameless                 = true,\n"
                    "    .hide_title                = true,\n"
                    "    .header_extra              = mount_drawer_actions,\n"
                    "    .header_extra_ud           = app,\n"
                    "    .persist_shader_on_unmount = true,\n"
                    "    .h                         = grow(1.0f),\n"
                    ");",
            },
            {
                .num        = "07",
                .title      = "Immediate-inside-retained `CANVAS_2D` painter & pan/zoom viewport",
                .body       = "When building node graphs, audio timelines, maps, or custom plots, mount one `CANVAS_2D` node instead of hundreds of vector nodes. Inside `.on_paint`, draw lines, dashed curves, cubic Beziers, arcs, gradients, text, GPU images, and immediate hit regions (`ig_paint_hit_rect()`, `ig_paint_hit_circle()`) straight into the render plan with 0 steady-state heap allocations, paired with an optional `ig_viewport_2d_t` camera for cursor-anchored wheel zoom and pan.",
                .code_title = "canvas_2d_graph.c",
                .code       =
                    "static void paint_graph(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t r, void *ud) {\n"
                    "    (void)r;\n"
                    "    graph_t *g = (graph_t *)ud;\n"
                    "    const ig_tokens_t *tok = ig_ctx_tokens(ctx);\n"
                    "    ig_paint_save(p);\n"
                    "    ig_paint_apply_viewport(p, &g->vp);\n"
                    "    ig_paint_cubic_bezier(p, g->a, g->c1, g->c2, g->b, 2.0f, tok->accent);\n"
                    "    ig_paint_circle(p, g->b.x, g->b.y, 12.0f, tok->surface_elevated, 2.0f, tok->accent);\n"
                    "    ig_paint_hit_circle(p, 1u, g->b.x, g->b.y, 14.0f, IG_CURSOR_POINTER, \"Output GPU\");\n"
                    "    ig_paint_restore(p);\n"
                    "}\n"
                    "\n"
                    "/* Mount once; triggers paint-only redraw when watch_sig or viewport changes */\n"
                    "ig_viewport_2d_init(&g->vp, 0.25f, 8.0f);\n"
                    "CANVAS_2D(.w = pct(100.0f), .h = rem(14.0f), .radius_rem = 0.5f,\n"
                    "          .viewport = &g->vp, .watch_sig = g->ver.sig,\n"
                    "          .on_paint = paint_graph, .on_hit = on_node_hit, .ud = g,\n"
                    "          .a11y_label = \"Routing topology canvas\");",
            },
        },
        .gotcha_title = "Reserve backdrop blur for floating chrome",
        .gotcha_body  = "Frosted glass works best on sidebars, popovers, and modals. Applying `.backdrop_blur` to dozens of scrolling list rows wastes GPU fill-rate on integrated graphics.",
    },

    /* 07: text-engine */
    {
        .chapter_num   = "09",
        .sidebar_label = "09. Text & Editing",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Gap-Buffer Editing, Forms & Highlighters",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Why a gap buffer keeps typing O(1) in megabyte files",
                .body  = "Inserting a byte into a flat C buffer shifts every character after the cursor. `ig_doc_t` maintains an open gap right at the caret so typing writes in O(1), paired with an incremental line index and coalesced `ig_doc_undo()` / `ig_doc_redo()`.",
            },
            {
                .num        = "02",
                .title      = "Wire forms (`TEXTFIELD`) & multi-line prose (`TEXTAREA`)",
                .body       = "Use `TEXTFIELD` with `.value_sig` and `.on_submit` for single-line forms and search bars, or `TEXTAREA` for proportional multi-line notes and comments with full selection, undo, and scroll gutters. Read committed UTF-8 text cleanly with `ig_doc_get_text()`.",
                .code_title = "form_submit.c",
                .code       =
                    "static void on_search_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {\n"
                    "    search_t *s = (search_t *)ud;\n"
                    "    ig_str_buf_t buf;\n"
                    "    ig_str_buf_init(&buf, ig_alloc_default());\n"
                    "    if (ig_doc_get_text(ctx, doc, &buf)) run_search(s, ig_str_buf_cstr(&buf));\n"
                    "    ig_str_buf_free(&buf);\n"
                    "}\n"
                    "\n"
                    "TEXTFIELD(.value_sig = s->query.sig, .placeholder = \"Filter files...\",\n"
                    "          .a11y_label = \"Search files\", .w = pct(100.0f),\n"
                    "          .on_submit = on_search_submit, .ud = s);",
            },
            {
                .num   = "03",
                .title = "Format inline chips (`PROSE`), `ARC_TEXT`, baselines & tabular numerals",
                .body  = "Use `PROSE` for paragraphs with 88% inline code chips audited automatically by `ig_audit_window()`, and `ARC_TEXT` (`IG_ARC_TEXT`) for curved/arched headlines with exact rotated bounds. Pair them with `IG_ALIGN_BASELINE` on mixed-scale rows, OpenType `.tabular_nums` for jitter-free counters, `.letter_spacing_em` tracking, `.weight` overrides, and `.wrap = true` + `.max_lines` auto-tooltip clamps.",
            },
            {
                .num   = "04",
                .title = "Wayland `zwp_text_input_v3` IME, multi-script fallback & Color Emoji",
                .body  = "`ig_clipboard_set()` works identically on Wayland and in the browser. Native Linux pairs HarfBuzz multi-font script fallback and an RGBA8 Color Emoji atlas with Wayland `zwp_text_input_v3` IME anchored live to `ig_win_focused_ime_rect()` (plus `ig_doc_delete_surrounding()`), matching WebAssembly's virtual keyboard and CJK composition proxy.",
            },
        },
        .gotcha_title = "Read doc versions with `ig_sig_get_i32()`, and destroy standalone docs",
        .gotcha_body  = "Because `ig_doc_version_sig` returns an untyped `ig_sig_t`, passing it to `ig_get()` triggers a `_Generic` compile error; always use `ig_sig_get_i32()`. Pair `ig_doc_create()` with `ig_on_cleanup()` calling `ig_doc_destroy()` so unmounting never leaks.",
    },

    /* 08: components */
    {
        .chapter_num   = "10",
        .sidebar_label = "10. Components",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Custom Components, Slotted Containers, Decorators & Overlays",
        .step_count    = 7u,
        .steps = {
            {
                .num        = "01",
                .title      = "Define first-class custom components (`COMPONENT` + `CALL_COMPONENT`)",
                .body       = "Author reusable C11 widgets as true peers of built-in controls with `COMPONENT(fn, spec_t, ctx, s)` (or `IG_COMPONENT` in public headers). The macro guarantees a non-NULL zero-defaulted spec (so `METRIC_TILE()` and `METRIC_TILE(.title = \"CPU\")` both work cleanly under `-std=c11 -Wpedantic`) and returns the newly mounted root `ig_node_t` (or `IG_NODE_NULL` if early-returned).",
                .code_title = "custom_metric_tile.c",
                .code       =
                    "typedef struct { const char *title; ig_sig_t val_sig; } metric_tile_t;\n"
                    "COMPONENT(build_metric_tile, metric_tile_t, ctx, s) {\n"
                    "    BOX(.dir = IG_DIR_COL, .gap = rem(0.25f), .pad = pad_rem(0.85f),\n"
                    "        .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.55f, .elev = IG_ELEV_1) {\n"
                    "        TEXT(s->title ? s->title : \"Metric\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
                    "        TEXT_BIND(s->val_sig, .role = IG_TYPE_H2, .fixed_box = true, .overflow = IG_TEXT_ELLIPSIS);\n"
                    "    }\n"
                    "}\n"
                    "#define METRIC_TILE(...) CALL_COMPONENT(build_metric_tile, metric_tile_t, __VA_ARGS__)",
            },
            {
                .num        = "02",
                .title      = "Build slotted containers (`CONTAINER`) & decorate any `ig_node_t`",
                .body       = "Define custom wrappers that accept caller `{ ... }` children using `CONTAINER(fn, spec_t, ctx, s)` + `CALL_CONTAINER` — simply return the inner child `slot` node (returning `IG_NODE_NULL` skips the caller block cleanly). Decorate any custom or built-in `ig_node_t` with `ig_node_set_tooltip()`, `ig_node_set_menu()`, `ig_node_on_click()`, `ig_node_on_double_click()`, `ig_node_on_right_click()`, `ig_node_set_hover_reveal()`, or `ig_node_set_accent()` instead of forwarding boilerplate props.",
                .code_title = "slotted_container_and_decorators.c",
                .code       =
                    "typedef struct { const char *title; } panel_spec_t;\n"
                    "CONTAINER(build_panel, panel_spec_t, ctx, s) {\n"
                    "    ig_node_t slot = IG_NODE_NULL;\n"
                    "    CARD(.title = s->title ? s->title : \"Panel\", .elev = IG_ELEV_1) {\n"
                    "        slot = ig_build_col(ctx, &(ig_col_t){ .w = pct(100.0f), .gap = rem(0.5f) });\n"
                    "    }\n"
                    "    return slot;\n"
                    "}\n"
                    "#define PANEL(...) CALL_CONTAINER(build_panel, panel_spec_t, __VA_ARGS__)\n"
                    "\n"
                    "PANEL(.title = \"System\") {\n"
                    "    ig_node_t tile = METRIC_TILE(.title = \"FPS\", .val_sig = app->fps.sig);\n"
                    "    ig_node_set_tooltip(ctx, tile, \"Click to inspect frametimes\");\n"
                    "    ig_node_on_click(ctx, tile, on_inspect, app);\n"
                    "}",
            },
            {
                .num   = "03",
                .title = "Trace Capture -> Target -> Bubble event routing",
                .body  = "Every pointer or key event hit-tests the live scene graph, honoring z-index, scroll clipping, and transforms. Attach scope-owned listeners with `ig_node_on()` (set `capture = true` for top-down capture or `false` for bottom-up bubbling) and set `ev->stop_propagation = true` on `ig_ev_t` to stop propagation.",
            },
            {
                .num   = "04",
                .title = "Schedule scope-owned timers & grab per-window overlays lazily",
                .body  = "Schedule repeating or one-shot ticks inside any view with `ig_timer_every()` and `ig_timer_after()` (both auto-cancel on scope disposal; for background threads, see `ig_async_post()` in Ch. 15). Fetch per-window `ig_win_toasts()`, `ig_win_tooltips()`, `ig_win_palette()`, `ig_win_menu()`, `ig_win_hints()`, and `ig_win_inspector()` on demand with zero setup structs.",
            },
            {
                .num   = "05",
                .title = "Built-in overlay springs, Escape stack, focus traps & portal containment",
                .body  = "Overlays (`MODAL`, `DRAWER`, `POPOVER`, toasts), gliding `TABS` / `SEGMENTED` indicators, and `ACCORDION` panels animate smoothly at 144 Hz out of the box (snapping in 0 ms under `prefers-reduced-motion`). Pressing `Escape` dismisses layers in order (Hints/Palette -> Context Menu -> `MODAL` -> `DRAWER` -> `POPOVER`), modals trap `Tab`, and every overlay clamps inside its nearest `.portal_root`.",
            },
            {
                .num        = "06",
                .title      = "Declarative `.interactive`, `.show_on_parent_hover` & `ig_keymap_t`",
                .body       = "Replace manual enter/leave/down/up/key handlers with `.interactive = true`, `.on_click`, `.on_double_click`, `.menu_items`, `.active_sig`, and `.show_on_parent_hover = true` (which reveals trailing row buttons on hover or focus-within with 0 layout shift). Register chords once in `ig_win_keymap()` to drive hotkeys, `ig_keymap_format_tooltip()`, right-click `ig_keymap_build_menu()`, and the `Ctrl+K` Command Palette from one source of truth.",
                .code_title = "interactive_and_keymap.c",
                .code       =
                    "ig_keymap_t *km = ig_win_keymap(ctx, win);\n"
                    "ig_keymap_add(km, &(ig_cmd_spec_t){\n"
                    "    .id = CMD_SAVE, .category = \"File\", .label = \"Save\",\n"
                    "    .chord = \"Ctrl+S\", .icon = IG_ICON_CHECK, .on_exec = on_cmd, .ud = app,\n"
                    "});\n"
                    "ig_keymap_sync_palette(km);\n"
                    "\n"
                    "BOX(.dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = pct(100.0f),\n"
                    "    .pad = pad_xy_rem(0.65f, 0.45f), .interactive = true,\n"
                    "    .active_sig = row_sel.sig, .on_click = on_pick, .on_double_click = on_open,\n"
                    "    .menu_items = items, .menu_count = 3u, .ud = app) {\n"
                    "    TEXT(\"workspace.c\", .overflow = IG_TEXT_ELLIPSIS);\n"
                    "    SPACER();\n"
                    "    ICON_BUTTON(.icon = IG_ICON_PIN, .a11y_label = \"Pin file\",\n"
                    "                .show_on_parent_hover = true, .on_click = on_pin, .ud = app);\n"
                    "}",
            },
            {
                .num        = "07",
                .title      = "`LIST_ITEM`, `INLINE_EDIT`, custom-row `DND_LIST`, slim sliders & circle buttons",
                .body       = "Compose queues, sidebars, and media bars with zero boilerplate: `LIST_ITEM` packages leading icon/image, auto-ellipsized title/subtitle, hover-reveal trailing actions, and `ig_selection_t`; `INLINE_EDIT` renames on double-click/`Enter`/`F2` and reverts on `Esc`; `DND_LIST` accepts 64-bit keyed custom `.mount_row` callbacks with `Alt+Up`/`Alt+Down` keyboard reorder; `SLIDER` adds `.variant = IG_SLIDER_SLIM`, `.buffered_sig`, decoupled `.a11y_label`, and user-only `.on_input`/`.on_commit`; and `ICON_BUTTON` adds `.shape = IG_BTN_CIRCLE`, `.size_rem`, `.icon_rem`, and 65 built-in icons.",
                .code_title = "m2_rich_controls.c",
                .code       =
                    "LIST_ITEM(.leading_icon = IG_ICON_RADIO, .title = \"Nocturne\", .subtitle = \"48 kHz FLAC\",\n"
                    "          .meta = \"3:42\", .selection = app->sel, .item_key = 42u,\n"
                    "          .trailing_on_hover = true, .mount_trailing = mount_track_actions, .ud = app);\n"
                    "INLINE_EDIT(.value_sig = app->playlist_name.sig, .a11y_label = \"Rename playlist\",\n"
                    "            .on_commit = on_rename_playlist, .ud = app);\n"
                    "ROW(.w = pct(100.0f), .gap = rem(0.6f), .align_y = IG_CENTER) {\n"
                    "    ICON_BUTTON(.icon = IG_ICON_PLAY, .shape = IG_BTN_CIRCLE, .size_rem = 2.4f,\n"
                    "                .variant = IG_BTN_SOLID, .a11y_label = \"Play\", .on_click = on_play, .ud = app);\n"
                    "    SLIDER(.a11y_label = \"Playback seek\", .variant = IG_SLIDER_SLIM, .w = grow(1.0f),\n"
                    "           .value = app->pos.sig, .buffered_sig = app->buf.sig,\n"
                    "           .on_input = on_scrub, .on_commit = on_seek_commit, .ud = app);\n"
                    "}",
            },
        },
        .gotcha_title = "Label every `ICON_BUTTON` & keep tooltips useful",
        .gotcha_body  = "Every `ICON_BUTTON` requires `.a11y_label` (checked by `igni lint` and `ig_audit_window()`) and automatically shows a delayed hover and focus tooltip. Pass `.tooltip = \"Toggle theme (Ctrl+D)\"` when you want custom wording or a shortcut hint, and on custom `COMPONENT` nodes attach extra context via `ig_node_set_tooltip()` rather than repeating a visible label.",
    },

    /* 09: routing */
    {
        .chapter_num   = "11",
        .sidebar_label = "11. Routing & Splitting",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Declarative Routing & Zero-Bundler WASM Splitting",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Match `:param` paths and `#anchor` section targets",
                .body  = "Declare paths like `\"/docs/:slug\"` inside `ROUTER(...)` and read the matched segment with `ig_router_param(ctx, \"slug\")`. Calling `ig_router_go(ctx, \"/docs/layout#grid\")` matches the route, strips `#grid` cleanly, and scrolls to the node registered with `ig_router_set_anchor(ctx, node, \"grid\")`.",
            },
            {
                .num        = "02",
                .title      = "Choose Hash or History mode with automatic Back/Forward",
                .body       = "Use `IG_ROUTE_HASH` (`#/docs/layout`, the default) for static hosts like GitHub Pages, or `IG_ROUTE_HISTORY` (`/docs/layout`) when your server rewrites paths to `index.html`. `ROUTER` wires `Alt+Left`/`Alt+Right`, Wayland mouse side buttons, browser `popstate`/`hashchange`, and per-entry scroll restoration automatically.",
                .code_title = "nav_helpers.c",
                .code       =
                    "ig_router_go(ctx, \"/docs/layout#grid\");\n"
                    "ig_router_replace(ctx, \"/docs/routing\");\n"
                    "if (ig_router_can_back(ctx)) ig_router_back(ctx);\n"
                    "const char *slug = ig_router_param(ctx, \"slug\");",
            },
            {
                .num        = "03",
                .title      = "Split heavy web routes into side `.wasm` chunks with zero bundler",
                .body       = "Set `.chunk = \"docs\"` on any `ig_route_t` entry and place its source file in your app's `chunks/` directory. Running `igni build <app> --wasm` discovers each chunk automatically, compiles it as a position-independent side module sharing the main linear memory, and inspects its imports to export only the needed symbols — with no Webpack, no Vite, and no hand-maintained export list. Native builds ignore `.chunk` and link everything directly.",
                .code_title = "chunk_docs.c",
                .code       =
                    "__attribute__((visibility(\"default\"), export_name(\"ig_chunk_docs_mount\")))\n"
                    "void ig_chunk_docs_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
                    "    docs_mount_section(ctx, parent, ud);\n"
                    "}",
            },
            {
                .num   = "04",
                .title = "Prefetch chunks on hover & focus for instant clicks",
                .body  = "Set `.prefetch_path` on `NAV_MENU` items or attach `ig_router_wire_prefetch` to any button or link. Hovering or tabbing onto the control calls `ig_router_prefetch()`, which silently fetches and compiles the `.wasm` chunk in the background so clicking instantiates in under 1 ms (and `.loading` covers cold direct URL visits).",
            },
        },
        .gotcha_title = "Deep-copy route tables are automatic, but keep chunk data inside the chunk",
        .gotcha_body  = "`ROUTER(...)` copies your `ig_route_t` array when mounted, so stack arrays inside `on_mount()` are safe. To actually shrink your initial `.wasm`, keep large route prose, shaders, and view code out of the main shell translation unit and only include them in each `chunk_*.c`.",
    },

    /* 10: wcag */
    {
        .chapter_num   = "12",
        .sidebar_label = "12. Accessibility",
        .shell_cmd     = "igni check my-app --routes \"/,#/docs/wcag\" --stress-text --screenshots-dir /tmp/chk --json",
        .shell_desc    = "Build the app, run strict lint rules, stress-test text across screen sizes, audit every route and overlay, and write a single labeled contact sheet.",
        .steps_heading = "Automatic WCAG 2.2 AA Built Straight Into the Runtime",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Every widget maintains a persistent accessibility tree",
                .body  = "Roles via `ig_a11y_set_role()`, accessible names via `ig_a11y_set_label()`, heading levels, and live states sit right alongside the scene graph. In WebAssembly, an incremental ARIA bridge mirrors that tree to the DOM at `0` `axe-core` violations.",
            },
            {
                .num   = "02",
                .title = IG_BENCH_AUDIT_RULE_COUNT_STR " mechanical checks run on every live solved frame",
                .body  = "`ig_audit_window()` verifies text and inline-span code chip contrast (`>= 4.5:1` against each pill background via `ig_wcag_contrast()`), control and focus-ring contrast (`>= 3:1`), `>= 24x24 px` hit targets, non-empty icon labels, horizontal and vertical overflow, universal portal-root containment (no modal, drawer, popover, or tooltip can escape its `.portal_root` container), clipped wrapped text, overlapping siblings, obscured focus, heading order, and duplicate labels.",
            },
            {
                .num   = "03",
                .title = "Closing the full 1.0 build-time WCAG 2.2 AA gate",
                .body  = "Our `1.0` target is complete build-time WCAG 2.2 AA without compromise. Queued for `1.0`: landmark roles and skip links, `1.5x` text-spacing override checks, OS High-Contrast mode, Tab-order vs. visual-order checks, native desktop screen-reader bridges (AT-SPI2, UIA, NSAccessibility), and an optional local-AI semantic audit pass (`igni audit --semantic`, queued for `1.0`) for human-judgment criteria.",
            },
            {
                .num        = "04",
                .title      = "Verify every edit in one command with `igni check`",
                .body       = "Run `igni check` to chain compilation, static hygiene checks (" IG_BENCH_LINT_MS_STR "), viewport and text-stress verification (" IG_BENCH_VERIFY_FAST_S_STR " across screen sizes, long unbroken strings, floating overlays, and fractional DPI), and stateful exploration (" IG_BENCH_AUDIT_EXPLORE_S_STR " covering every route, opened overlay, and reduced motion) — outputting structured JSON and one labeled contact sheet.",
                .shell_cmd  = "igni check my_app --stress-text --screenshots-dir /tmp/chk --json && igni verify --bin ./my_app/my_app --dpi 1.0,1.25,1.5 --wcag-200",
                .code_title = "reduced_motion.c",
                .code       =
                    "/* Query or toggle prefers-reduced-motion in C11 to snap custom springs */\n"
                    "if (ig_theme_reduced_motion(ctx)) snap_panel_immediately(panel);\n"
                    "ig_theme_set_reduced_motion(ctx, true);",
            },
        },
        .gotcha_title = "Test at 200% font zoom and honor reduced motion",
        .gotcha_body  = "Layouts that look tidy at 14px often wrap or collide at 28px. Pass `--wcag-200` to `igni verify`, snap custom motion whenever reduced motion is active (`igni audit --reduced-motion`), and never use muted colors for readable text.",
    },

    /* 12: backends */
    {
        .chapter_num   = "13",
        .sidebar_label = "13. Linux & WASM",
        .shell_cmd     = "igni build my_app --release && igni build my_app --wasm --release",
        .shell_desc    = "Build a stripped, tree-shaken Linux binary and freestanding WebAssembly bundle with no Makefile required.",
        .steps_heading = "How Targets Build & Stay Small",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Three Targets Driven by Standard Compilers",
                .body  = "`igni build` drives standard system toolchains directly: `cc`/`clang` + `lld` linking Wayland, Vulkan, FreeType, and HarfBuzz dynamically on Linux (" IG_BENCH_HELLO_LINUX_STR "), static `musl` for the " IG_BENCH_IGNI_MUSL_STR " `igni` CLI, and freestanding `clang --target=wasm32 -nostdlib` + `wasm-ld` for WebAssembly (`~0.22 s` incremental dev builds).",
            },
            {
                .num   = "02",
                .title = "Pay Only for What You Call + Automatic Chunks & Shaders",
                .body  = "With linker dead-code stripping and LTO, unused widgets cost zero bytes (`Core` " IG_BENCH_CORE_WASM_BR_STR " -> `Hello` " IG_BENCH_HELLO_WASM_BR_STR " Brotli / " IG_BENCH_HELLO_LINUX_STR " Linux). `igni build` compiles custom fragment shaders, discovers lazy WebAssembly route chunks (" IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli each), and exports only the symbols those chunks import.",
            },
            {
                .num   = "03",
                .title = "Use `igni` for Apps, and `make` Only for the SDK",
                .body  = "Use `igni build`, `igni run`, `igni workbench`, and `igni check` for every app target — native builds, live hot-reload modules, WebAssembly bundles, and audits — instead of maintaining custom app Makefiles. Reserve `make` for building the Igni SDK itself (`libigni`, `bin/igni`, and core unit tests), or link via `pkg-config --cflags --libs igni` when embedding Igni inside an existing C or CMake workspace.",
            },
            {
                .num        = "04",
                .title      = "Isolate OS Calls With `ig_async_post()`",
                .body       = "Keep Linux files/sockets or browser `fetch()` in a thin adapter and push results back via `ig_async_post()`. Core touch physics (`ig_input_touch_*`) and typography stay shared across targets.",
                .code_title = "platform_edge_async.c",
                .code       =
                    "static void on_fetch_done(ig_ctx_t *ctx, void *payload, void *ud) {\n"
                    "    char *json = (char *)payload;\n"
                    "    app_t *app = (app_t *)ud;\n"
                    "    ig_set(ctx, app->status_txt, json);\n"
                    "    free(json);\n"
                    "}\n"
                    "\n"
                    "/* Called from a background pthread (Linux) or JS fetch callback (WASM) */\n"
                    "void deliver_network_result(ig_ctx_t *ctx, app_t *app, char *heap_json) {\n"
                    "    ig_async_post(ctx, on_fetch_done, heap_json, app);\n"
                    "}",
            },
        },
        .gotcha_title = "Drop --static and keep OS headers out of views",
        .gotcha_body  = "Use plain `pkg-config --cflags --libs igni` so system graphics libraries link cleanly, and keep `<unistd.h>` out of shared views (`igni lint` flags it) so freestanding `wasm32` builds stay green.",
    },

    /* 12: igni-cli */
    {
        .chapter_num   = "14",
        .sidebar_label = "14. igni CLI & Agents",
        .shell_cmd     = "igni check my-app --stress-text --screenshots-dir /tmp/chk --json",
        .shell_desc    = "Build the app, run strict lint rules, stress-test text, verify live-tick click stability, audit every route and overlay, and write one labeled contact sheet.",
        .steps_heading = IG_BENCH_TOOL_COUNT_STR " Commands & Everyday Engineering Workflow",
        .step_count    = 7u,
        .steps = {
            {
                .num       = "01",
                .title     = "Scaffold from `<igni/short.h>` or 5 Production Blueprints (`igni init`, `igni doc`)",
                .body      = "Start a clean standalone app with `igni init my-app`, which generates concise `<igni/short.h>` code by default (pass `--canonical` for prefixed `<igni/igni.h>`). For realistic multi-pane layouts, pass `--blueprint` (`ide-inspector`, `media-shader`, `utility-popout`, `data-saas`, or `ai-workstation`). Every blueprint's complete source and all " IG_BENCH_API_SYM_COUNT_STR " API docs are embedded inside `igni` and open offline in under 2 ms with `igni doc show blueprint/<name>` and `igni doc api`.",
                .shell_cmd = "igni init my-app --blueprint ide-inspector && igni doc show blueprint/ide-inspector",
            },
            {
                .num       = "02",
                .title     = "Navigate Code by Outline, Route, or Visible UI Label (`igni index`)",
                .body      = "Before editing unfamiliar code, map only the directory you need with `igni index <subdir> --json`, inspect a file's structs, functions, and widget spans with `igni index outline <file.c> --json`, or jump straight to a route, shader, or on-screen button text with `igni index find \"Export\" --json`. Indexing scans straight from disk in under 15 ms with no daemon or stale cache, replacing blind recursive greps.",
                .shell_cmd = "igni index my-app --json && igni index find \"Export\" my-app --json",
            },
            {
                .num       = "03",
                .title     = "Zero-Config Native, Shader & Auto-Chunked WASM Builds (`igni build`, `igni run`, `igni shader`)",
                .body      = "`igni build` compiles fast `-O0` native development builds in under a second and incremental WebAssembly in roughly 0.2 s. It automatically transpiles `shaders/*.frag` into Vulkan SPIR-V, WebGPU WGSL, and WebGL2 headers, and splits `chunks/*.c` into lazy-loaded WASM route modules with import-driven exports. Run `igni run my-app` (or `--wasm` to serve locally) directly, and reserve `make` strictly for building the Igni SDK itself.",
                .shell_cmd = "igni build my-app && igni run my-app --wasm",
            },
            {
                .num        = "04",
                .title      = "Live Co-Design, Review Pins & Side-by-Side A/B (`igni workbench`, `igni ctl`)",
                .body       = "`igni workbench my-app --live` automatically wraps any standard `APP_MAIN` or `ig_app_run` application into a `< 2 ms` hot-reloading `.so` studio\xE2\x80\x94no custom module boilerplate required. AI agents can pass `--detach --json` to spawn a non-blocking window and receive its ready control socket and PID immediately. Register live design variants with `ig_ab_register()` (`Ctrl+Shift+A` / `igni ctl ab`), collaborate through inline review pins (`Ctrl+Shift+C` / `igni ctl comments --open`), or iterate on shaders alone with `igni workbench --shader shaders/fx.frag --live`.",
                .code_title = "my_app/main.c",
                .code       =
                    "/* Register live variants inside on_mount(); zero-cost no-op outside Workbench */\n"
                    "static const char *const k_opts[2] = { \"Original\", \"Compact Header\" };\n"
                    "ig_sig_i32_t variant = ig_ab_register(ctx, &(ig_ab_spec_t){\n"
                    "    .id           = \"header_layout\",\n"
                    "    .title        = \"Header Density\",\n"
                    "    .options      = k_opts,\n"
                    "    .option_count = 2u,\n"
                    "});",
            },
            {
                .num       = "05",
                .title     = "One-Shot Verification, Live-Tick Stability & `--ref` Visual Diffs (`igni check`, `igni verify`)",
                .body      = "`igni check` runs the full verification suite in a single command: strict linting, hostile unbroken strings (`--stress-text`), and a live-tick phase that pumps timers, animations, and resizes during simulated hover and clicks so background updates never tear down a button mid-click. It also samples rendered framebuffer pixels over custom shaders and vectors in Dark and Light themes, captures every route and opened overlay onto one `contact_sheet.png`, and stitches a three-column `[Reference | Current | Diff Heatmap]` sheet when `--ref <png-or-dir>` is passed. Run `igni verify --wasm` before shipping to prove native parity across Chromium WebGPU, WebGL2, and Zen Browser.",
                .shell_cmd = "igni check my-app --stress-text --ref ./refs --screenshots-dir /tmp/chk --json",
            },
            {
                .num       = "06",
                .title     = "Clean-Code Hygiene, Anti-Off-Road Lint & Toolchain Doctor (`igni lint`, `igni doctor`)",
                .body      = "`igni lint --strict-hygiene` keeps source files under 1,000 lines and `mount_*` functions under 220 lines by encouraging modular sub-headers instead of deleting features, requires explicit wrap or ellipsis bounds on dynamic text, and catches hand-rolled raw-box sliders, unscaled vector strokes, manual four-callback hover boilerplate, or whole-page reactive slots with concise fix hints. Run `igni doctor` to verify your local C11, Wayland, Vulkan, and WebAssembly toolchains, and add `--wasm site` to inspect your app's mobile web shell (`100dvh`, `visualViewport`, `overscroll-behavior: none`) and lazy WASM chunk contracts.",
                .shell_cmd = "igni lint --strict-hygiene --json my-app/*.c && igni doctor --wasm site --json",
            },
            {
                .num        = "07",
                .title      = "Failure-to-Guardrail Ledger & Agent `PreToolUse` Hook (`igni learn`)",
                .body       = "Pipe structured JSON findings from `igni lint`, `igni verify`, `igni audit`, or `igni check` into `igni learn ingest` to record recurring failure classes in a local ledger, then run `igni learn propose` to draft skill rules and regression tests from real mistakes. Pair that with a lightweight `PreToolUse` hook so coding agents automatically reach for `igni index`, `igni build`, and `igni check` instead of broad greps, ad-hoc app Makefiles, or throwaway browser scripts.",
                .code_title = "hooks/igni_pretool.sh",
                .code       =
                    "#!/usr/bin/env bash\n"
                    "# PreToolUse hook guiding agents to Igni's index, build, and check commands\n"
                    "case \"$TOOL_CMD\" in\n"
                    "  *\"grep -r\"*|*\"rg \"*|*\"sed -n\"*)\n"
                    "    echo \"Use 'igni index <subdir> --json', 'outline', or 'find' (<15ms) first.\" >&2; exit 2 ;;\n"
                    "  *\"make \"*app*|*\"make wasm-site\"*|*\"ctl run\"*\"screenshot\"*)\n"
                    "    echo \"Use 'igni build <app> [--mod|--wasm]' and 'igni check <app> --stress-text --screenshots-dir /tmp/chk'.\" >&2; exit 2 ;;\n"
                    "  *playwright*|*puppeteer*|*\"node \"*\".mjs\"*)\n"
                    "    echo \"Stay native-first: use 'igni check', 'igni ctl', C11 tests, or 'igni verify --wasm'.\" >&2; exit 2 ;;\n"
                    "esac",
            },
        },
        .gotcha_title = "Common Agent Workflow Pitfalls",
        .gotcha_body  = "Scope `igni index` to a subdirectory or use `find` and `outline` instead of indexing an entire repository root. Use `igni build` rather than `make` for apps, stay on fast default dev builds while iterating, rely on the single contact sheet from `igni check` instead of custom screenshot loops, and keep text-stress checks and strict lint hygiene turned on.",
    },

    /* 14: async-data */
    {
        .chapter_num   = "15",
        .sidebar_label = "15. Async Data & Net",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Five Rules for Glitch-Free Async UI",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Never Mutate Scene Nodes from Worker Threads",
                .body       = "Background threads and async callbacks never touch `ig_ctx_t` directly. Copy `ig_res_req_t` to your worker and finish via `ig_resource_resolve()` or `ig_resource_reject()`.",
                .code_title = "async/native_vs_wasm.c",
                .code       =
                    "/* Native worker thread (libcurl, POSIX sockets, SQLite, IPC): */\n"
                    "void *worker_fn(void *arg) {\n"
                    "    job_t *j = (job_t *)arg;\n"
                    "    char *body = http_get_blocking(j->url);\n"
                    "    if (body) ig_resource_resolve(j->req, body, free_cstr, NULL);\n"
                    "    else      ig_resource_reject(j->req, \"Connection timed out\");\n"
                    "    free(j);\n"
                    "    return NULL;\n"
                    "}\n"
                    "\n"
                    "/* WebAssembly browser fetch() bridge callback: */\n"
                    "void on_wasm_fetch_done(ig_res_req_t req, char *json_copy, const char *err) {\n"
                    "    if (err) ig_resource_reject(req, err);\n"
                    "    else     ig_resource_resolve(req, json_copy, free_cstr, NULL);\n"
                    "}\n"
                    "\n"
                    "/* Mount once in your view scope (auto-cancelled on route unmount): */\n"
                    "ig_resource_t res = ig_resource_create(ctx, &(ig_resource_desc_t){\n"
                    "    .source_sig = query_sig.sig,\n"
                    "    .fetcher    = start_transport_fetch,\n"
                    "    .free_data  = free_cstr,\n"
                    "});",
            },
            {
                .num       = "02",
                .title     = "Automatic Stale-Request Cancellation",
                .body      = "Every `ig_resource_refetch()` or `source_sig` change increments the resource's 64-bit generation token. If request #1 finishes after request #2 starts, `ig_resource_resolve()` sees the mismatched token, runs `free_fn` immediately so nothing leaks, and leaves current UI state untouched.",
            },
            {
                .num       = "03",
                .title     = "Keep Stale Data Visible While Refetching",
                .body      = "Refetching an already-loaded resource transitions from `IG_RES_READY` to `IG_RES_REFRESHING` instead of blanking the screen. Keep displaying `ig_resource_data()` while overlaying a compact `IG_SPINNER` bound to the resource's loading signal.",
            },
            {
                .num       = "04",
                .title     = "Scope-Owned Mid-Flight Teardown & Keyed Toasts",
                .body      = "`ig_resource_create()`, `ig_action_create()`, and `ig_channel_create()` attach to the active `ig_scope_t`. Leaving a route mid-flight cancels in-flight completions cleanly with zero leaks, while `ig_toast_push_keyed()` deduplicates daemon alerts across transient popout remounts.",
            },
            {
                .num       = "05",
                .title     = "Single Production Codepath via `ig_channel_t` Chaos Replay",
                .body      = "Avoid `if (demo_mode)` branches that bypass real framing and latency. Connect native daemons with `ig_channel_posix_connect_or_replay()` or attach recorded traces with `ig_channel_attach_replay_mem()` and `ig_chaos_cfg_t` so real 30 Hz streams and 180-480 ms RPC delays run through one wire boundary.",
            },
        },
        .gotcha_title = "Always supply a free_data destructor and debounce search inputs",
        .gotcha_body  = "Supply `free_data` so superseded or cancelled resource payloads free cleanly under ASan+LSan, and set `.debounce_ms` on search `TEXTFIELD` or `ig_resource_desc_t` so rapid keystrokes coalesce instead of flooding your backend.",
    },

    /* 15: platform-apis */
    {
        .chapter_num   = "16",
        .sidebar_label = "16. Images, Time & OS",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Three Opt-In Subsystems, Zero Unused Cost",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "GPU Images, Fit Modes & Blurred Backdrops",
                .body       = "Create GPU textures via `ig_image_create_rgba8()` (or native PNG/JPEG/WebP loaders), render with `IG_IMAGE` fit modes, and update `blur_px`, `saturation`, and `tint` with 0 layout passes.",
                .code_title = "platform/image_backdrop.c",
                .code       =
                    "/* Upload tight-packed RGBA8 pixels once & attach lifetime to current scope */\n"
                    "ig_image_t art = ig_image_create_rgba8(ctx, rgba, 128u, 128u,\n"
                    "                                       IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP);\n"
                    "ig_image_own_in_scope(ctx, art);\n"
                    "\n"
                    "/* Render with Cover fit + rounded clip + mip-assisted blur backdrop */\n"
                    "ig_node_t bg = IMAGE(art, .w = pct(100.0f), .h = rem(12.0f),\n"
                    "                     .fit = IG_FIT_COVER, .radius_rem = 0.65f, .dimmed = true);\n"
                    "ig_node_set_image_fx(ctx, bg, 24.0f, 1.25f, tint_rgba); /* 0 layout passes */\n"
                    "\n"
                    "/* Swap texture handle later without rebuilding any scene nodes */\n"
                    "ig_node_set_image(ctx, bg, next_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, true);",
            },
            {
                .num       = "02",
                .title     = "Zero-Copy External Surfaces (DMA-BUF / VkImage / Web)",
                .body      = "Video players, camera pipelines, and 3D engines can composite straight into Igni's scene graph without CPU readbacks using external GPU handles: pass `IG_EXT_IMAGE_DMABUF` (Linux DRM fourcc/modifier), `IG_EXT_IMAGE_VK_IMAGE`, or `IG_EXT_IMAGE_WEB_HANDLE` (`ImageBitmap` / `HTMLVideoElement`).",
            },
            {
                .num       = "03",
                .title     = "Pure ISO C11 Temporal Calendar & Time Engine",
                .body      = "`ig_temporal.h` delivers O(1) proleptic Gregorian civil/epoch-day math, ISO 8601 week numbering (`ig_date_iso_week()`), end-of-month clamped duration arithmetic (`Jan 31 + 1 month -> Feb 28/29`), `ig_date_range_t`, ISO parsing/formatting, and `ig_temporal_today()` with zero `<time.h>` or tzdata bloat.",
            },
            {
                .num        = "04",
                .title      = "Capability-Gated OS Plumbing (`ig_os_*` & `ig_prefs_*`)",
                .body       = "Check `ig_os_capabilities(ctx)` for `IG_OS_CAP_FILE_DIALOG`, `IG_OS_CAP_FILE_DROP`, `IG_OS_CAP_WIN_CHROME`, `IG_OS_CAP_NOTIFY`, `IG_OS_CAP_TRAY`, and `IG_OS_CAP_PREFS`. Native Linux routes through XDG Desktop Portal, D-Bus `StatusNotifierItem`, and `xdg_decoration`; WASM degrades cleanly to browser File Picker, `localStorage`, and Notification APIs.",
                .code_title = "platform/os_plumbing.c",
                .code       =
                    "/* External file drag-and-drop (Wayland wl_data_device & HTML5 DataTransfer) */\n"
                    "ig_os_on_file_drop(ctx, drop_zone, on_files_dropped, app);\n"
                    "\n"
                    "/* Frameless CSD chrome + persistent key-value preferences */\n"
                    "ig_win_set_decoration(ctx, win, IG_WIN_DECORATION_CSD);\n"
                    "ig_prefs_t *p = ig_prefs_open(ctx, \"com.stonebreak.studio\");\n"
                    "ig_prefs_set_i32(p, \"zoom_idx\", 1);\n"
                    "ig_prefs_flush(p);",
            },
        },
        .gotcha_title = "Keep opt-in OS & image subsystems out of minimal shells",
        .gotcha_body  = "Because `ig_os.c`, `ig_temporal.c`, `ig_widgets_v4.c`, and `ig_image.c` live in self-contained translation units, minimal apps like `igni_hello.wasm` pay 0 bytes unless they explicitly call those APIs. Always attach textures to the active scope so route switches never leak VRAM.",
    },

    /* 16: canvas-motion */
    {
        .chapter_num   = "17",
        .sidebar_label = "17. Canvas & Motion",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "2D Canvas, Optical Vectors, Stream Smoothing & Motion",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Immediate-Inside-Retained `CANVAS_2D` & `ig_painter_t`",
                .body       = "Mount `CANVAS_2D` once inside any Flexbox or CSS Grid slot. Its `on_paint` callback streams 4x MSAA lines, cubic Beziers, arcs, rounded rects, linear/radial gradients, analytical shadows, shaped text, GPU images, and pointer hit regions (`ig_paint_hit_rect()` / `ig_paint_hit_circle()`) straight into the frame render plan with `0` steady-state heap allocations.",
                .code_title = "canvas/painter_primitives.c",
                .code       =
                    "static void draw_link(ig_painter_t *p, const ig_tokens_t *tk,\n"
                    "                      ig_vec2_t a, ig_vec2_t b, bool active) {\n"
                    "    float dx = (b.x - a.x) * 0.5f;\n"
                    "    ig_vec2_t c1 = { a.x + dx, a.y }, c2 = { b.x - dx, b.y };\n"
                    "    if (active) {\n"
                    "        ig_paint_cubic_bezier_dashed(p, a, c1, c2, b, 2.5f, tk->accent, 8.0f, 5.0f, 0.0f);\n"
                    "    } else {\n"
                    "        ig_paint_cubic_bezier(p, a, c1, c2, b, 1.8f, tk->fg_tertiary);\n"
                    "    }\n"
                    "    ig_paint_hit_circle(p, 101u, b.x, b.y, 12.0f, IG_CURSOR_POINTER, \"Output Port\");\n"
                    "}",
            },
            {
                .num        = "02",
                .title      = "Infinite Pan & Wheel-Zoom Camera (`ig_viewport_2d_t`)",
                .body       = "Initialize an `ig_viewport_2d_t` camera with `ig_viewport_2d_init()`, bind a change signal via `ig_viewport_2d_set_change_sig()`, and call `ig_paint_apply_viewport()` inside `on_paint`. Igni automatically handles drag panning, cursor-anchored wheel zoom, and pinch zoom across Vulkan, WebGPU, and WebGL2—while `ig_viewport_fit_rect_ctx()` and `ig_viewport_zoom_at_ctx()` let toolbar buttons frame or reset bounds.",
                .code_title = "canvas/viewport_camera.c",
                .code       =
                    "ig_viewport_2d_init(&s->vp, 0.25f, 6.0f);\n"
                    "ig_viewport_2d_set_change_sig(&s->vp, s->watch_sig.sig);\n"
                    "\n"
                    "/* Fit world bounds into the live canvas rectangle (0 layout passes) */\n"
                    "ig_rect_t canvas_r = ig_node_rect(ctx, s->canvas);\n"
                    "ig_rect_t world_r  = { 0.0f, 0.0f, 440.0f, 220.0f };\n"
                    "ig_viewport_fit_rect_ctx(ctx, &s->vp, world_r, canvas_r, 20.0f);\n"
                    "\n"
                    "/* Convert coordinates cleanly between world space and local pixels */\n"
                    "ig_vec2_t world_pt = ig_viewport_screen_to_world(&s->vp, local_pt);",
            },
            {
                .num        = "03",
                .title      = "Custom 24x24 Vector Icons & `IG_STROKE_VIEWBOX`",
                .body       = "Beyond Igni's 65 built-in icons, pass a pure-C11 `ig_vec_paint_fn` to `.on_paint_vec` on `ICON_BUTTON` or `BUTTON` (optionally with `.shape = IG_BTN_CIRCLE`). Viewbox vector strokes default to `IG_STROKE_VIEWBOX`, scaling proportionally with an optical `1.05 px` hairline floor so 14-18 px icons stay razor-crisp instead of muddy. Use `IG_STROKE_RAW_PX` only for screen-space plots like sparklines.",
                .code_title = "canvas/custom_vector_icon.c",
                .code       =
                    "static void paint_diamond_icon(ig_path_t *fill, ig_path_t *stroke,\n"
                    "                               float *io_stroke_w, ig_rgba_t fg, void *ud) {\n"
                    "    (void)fill; (void)fg; (void)ud;\n"
                    "    *io_stroke_w = 1.8f; /* scaled cleanly by IG_STROKE_VIEWBOX */\n"
                    "    ig_path_move_to(stroke, 12.0f, 3.0f);\n"
                    "    ig_path_line_to(stroke, 21.0f, 12.0f);\n"
                    "    ig_path_line_to(stroke, 12.0f, 21.0f);\n"
                    "    ig_path_line_to(stroke, 3.0f, 12.0f);\n"
                    "    ig_path_close(stroke);\n"
                    "}\n"
                    "\n"
                    "ICON_BUTTON(.a11y_label = \"Reset diamond node\", .shape = IG_BTN_CIRCLE,\n"
                    "            .size_rem = 2.25f, .on_paint_vec = paint_diamond_icon,\n"
                    "            .variant = IG_BTN_SURFACE, .on_click = on_reset, .ud = s);",
            },
            {
                .num        = "04",
                .title      = "144 Hz Springs, Tonal Transitions & FLIP Reorder Glides",
                .body       = "`ig_anim.h` animates paint-only properties (transform, opacity, background color) at native display rate with `0` per-frame layout solves. Use `ig_spring_node()` for tactile spring motion, `ig_transition_bg_color()` for smooth tonal hovers, and `ig_anim_flip_record()` + `ig_anim_flip_play()` around keyed list reorders—every animation snaps cleanly in `0 ms` whenever `ig_theme_reduced_motion()` is active.",
                .code_title = "canvas/flip_and_springs.c",
                .code       =
                    "/* 1. Zero-layout FLIP glide when reordering children under `list_box` */\n"
                    "ig_anim_flip_record(ctx, list_box);\n"
                    "reorder_items(s);\n"
                    "ig_sig_notify(ctx, s->list_sig);\n"
                    "ig_anim_flip_play(ctx, list_box, 0.16f, IG_EASE_OUT_CUBIC);\n"
                    "\n"
                    "/* 2. Paint-only 144 Hz spring (snaps in 0 ms under prefers-reduced-motion) */\n"
                    "ig_spring_node(ctx, card_node, IG_ANIM_PROP_TY, 0.0f, ig_spring_snappy());",
            },
            {
                .num        = "05",
                .title      = "Frame-Rate-Invariant Stream & Audio Smoothing (`ig_smooth.h`)",
                .body       = "Low-rate 10-60 Hz telemetry or audio spectrum packets look staircase-jittery on 144-360 Hz displays unless filtered in continuous time. Use `ig_smooth_bank_t` for asymmetric attack/release envelopes with inter-packet slewing, `ig_peak_hold_t` for exact O(dt) kinematic peak decay, and `ig_phase_accum_t` to integrate wrapped shader phase monotonically on the CPU so waveforms never jump backward when speed drops.",
                .code_title = "canvas/stream_smoother.c",
                .code       =
                    "ig_smooth_cfg_t cfg = ig_smooth_cfg_default();\n"
                    "cfg.packet_interval_sec = 1.0f / 30.0f;\n"
                    "ig_smooth_bank_init(&s->bank, 24u, &cfg);\n"
                    "ig_phase_accum_init(&s->phase, 0.8f, 1.8f, IG_SMOOTH_TWO_PI);\n"
                    "\n"
                    "/* On each 30 Hz packet: ig_smooth_bank_feed(&s->bank, raw_bands, 24u); */\n"
                    "/* On each vblank frame: */\n"
                    "ig_smooth_bank_step(&s->bank, dt_sec, s->bars);\n"
                    "ig_peak_hold_bank_step(s->peaks, s->bars, 24u, dt_sec, NULL, s->held);\n"
                    "float ph = ig_phase_accum_step(&s->phase, dt_sec, s->bars[0]);",
            },
        },
        .gotcha_title = "Keep on_paint pure, zero-allocation, and layout-free",
        .gotcha_body  = "`on_paint` executes during render-plan compilation after layout is already solved. Never call `malloc()`, mutate scene nodes, or trigger layout inside `on_paint`; store camera/selection state in `STATE(ctx, T)` and bump `.watch_sig` from `on_hit` or button handlers so repaints stay strictly `IG_DIRTY_PAINT` (`0` layout passes).",
    },

    /* 17: custom-components */
    {
        .chapter_num   = "18",
        .sidebar_label = "18. Custom Components",
        .shell_cmd     = "igni doc show custom-components",
        .shell_desc    = "Read the offline C11 custom component, slotted container, and decorator reference in your terminal.",
        .steps_heading = "Four Primitives for Reusable C11 Widget Libraries",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Leaf Widgets with `COMPONENT` & `CALL_COMPONENT`",
                .body       = "`COMPONENT(fn, spec_t, ctx, s)` (`IG_COMPONENT` in `<igni/igni.h>`) wraps your builder function with two guarantees: `s` always points to a valid zero-initialized `spec_t` even when the caller writes `MY_WIDGET()` with zero arguments, and the function automatically returns the newly mounted root `ig_node_t` (`IG_NODE_NULL` if your body returns early before mounting).",
                .code_title = "widgets/leaf_component.c",
                .code       =
                    "typedef struct { const char *label; ig_sig_t val_sig; } stat_pill_t;\n"
                    "\n"
                    "COMPONENT(build_stat_pill, stat_pill_t, ctx, s) {\n"
                    "    ROW(.gap = rem(0.40f), .pad = pad_xy_rem(0.60f, 0.35f),\n"
                    "        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f) {\n"
                    "        TEXT(s->label ? s->label : \"Stat\", .role = IG_TYPE_SMALL, .wrap = true);\n"
                    "        BADGE(.label_sig = s->val_sig, .tone = IG_TONE_ACCENT);\n"
                    "    }\n"
                    "}\n"
                    "#define STAT_PILL(...) CALL_COMPONENT(build_stat_pill, stat_pill_t, __VA_ARGS__)",
            },
            {
                .num        = "02",
                .title      = "Slotted `{ ... }` Wrappers with `CONTAINER` & `CALL_CONTAINER`",
                .body       = "When a custom component needs to wrap caller-supplied children—like a collapsible inspector section, toolbar frame, or titled panel—define it with `CONTAINER(fn, spec_t, ctx, s)` (`IG_CONTAINER`). Mount your outer chrome, create the inner layout node where children belong, and `return slot;`. `CALL_CONTAINER` pushes `slot` for the caller's `{ ... }` block (or skips the block cleanly if you return `IG_NODE_NULL`).",
                .code_title = "widgets/slotted_container.c",
                .code       =
                    "typedef struct { const char *title; bool collapsed; } group_box_t;\n"
                    "\n"
                    "CONTAINER(build_group_box, group_box_t, ctx, s) {\n"
                    "    if (s->collapsed) return IG_NODE_NULL; /* skips caller { ... } block */\n"
                    "    ig_node_t slot = IG_NODE_NULL;\n"
                    "    CARD(.title = s->title ? s->title : \"Group\", .elev = IG_ELEV_1) {\n"
                    "        slot = ig_build_col(ctx, &(const ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.5f) });\n"
                    "    }\n"
                    "    return slot;\n"
                    "}\n"
                    "#define GROUP_BOX(...) CALL_CONTAINER(build_group_box, group_box_t, __VA_ARGS__)",
            },
            {
                .num        = "03",
                .title      = "Decorate Returned `ig_node_t` Handles Instead of Bloating Specs",
                .body       = "You do not need to copy `.tooltip`, `.on_click`, `.menu_items`, or `.accent_sig` onto every custom widget struct. Because every built-in and custom builder returns `ig_node_t`, callers attach cross-cutting interactions directly with `ig_node_set_tooltip()`, `ig_node_on_click()`, `ig_node_on_double_click()`, `ig_node_on_right_click()`, `ig_node_set_menu()`, `ig_node_set_hover_reveal()`, and `ig_node_set_accent()`.",
                .code_title = "widgets/node_decorators.c",
                .code       =
                    "ig_node_t pill = STAT_PILL(.label = \"VRAM\", .val_sig = s->vram_txt.sig);\n"
                    "ig_node_set_tooltip(ctx, pill, \"Click to solo GPU; right-click for actions\");\n"
                    "ig_node_on_click(ctx, pill, on_solo_gpu, s);\n"
                    "ig_node_set_menu(ctx, pill, k_gpu_menu, 3u);",
            },
            {
                .num        = "04",
                .title      = "Shipping Collision-Free Public `.h` Widget Libraries",
                .body       = "In public `.h` headers distributed to other C projects, include `<igni/igni.h>` and expose prefixed `IG_COMPONENT` / `IG_CALL_COMPONENT` / `IG_CONTAINER` / `IG_CALL_CONTAINER` macros (using `IG_REM_CONST` and `IG_PAD_REM_CONST` for file-scope `static const` `.rodata` defaults). In `.c` view files, include `<igni/short.h>` and wrap helper functions in `VIEW(ctx)` so private `_ig_ctx` never leaks across function signatures.",
                .code_title = "include/my_widgets.h",
                .code       =
                    "#include <igni/igni.h> /* 100% prefixed public header ABI */\n"
                    "\n"
                    "typedef struct { const char *title; ig_len_t max_w; } my_panel_t;\n"
                    "ig_node_t my_build_panel(ig_ctx_t *ctx, const my_panel_t *spec);\n"
                    "#define MY_PANEL(...) IG_CALL_CONTAINER(my_build_panel, my_panel_t, __VA_ARGS__)",
            },
        },
        .gotcha_title = "Keep <igni/short.h> out of public library headers and never pass _ig_ctx",
        .gotcha_body  = "Public `.h` headers shared across libraries should only include `<igni/igni.h>` so short names like `BOX` or `TEXT` never collide with downstream code. Inside `.c` files, always pass explicit `ig_ctx_t *ctx` to helper functions and open `VIEW(ctx)` inside the callee rather than leaking `_ig_ctx` into parameter lists.",
    },

    /* 18: api — Central Auto-Generated Searchable API Reference */
    {
        .chapter_num   = "API",
        .sidebar_label = "API Reference",
        .shell_cmd     = "igni doc show ig_scope_alloc",
        .shell_desc    = "Query any auto-generated C11 API symbol, signature, and parameter list from your terminal in ~" IG_BENCH_DOC_MS_STR ".",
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
            "/* Igni — Unified Native + WASM Hello App */\n"
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct {\n"
            "    ig_win_t      win;\n"
            "    ig_sig_i32_t  count;\n"
            "    ig_sig_f32_t  opacity;\n"
            "    ig_sig_str_t  status_txt;\n"
            "} hello_state_t;\n"
            "\n"
            "static void compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
            "    hello_state_t *s = (hello_state_t *)ud;\n"
            "    ig_str_fmt(out, \"Clicks: %d  |  Opacity: %d%%\",\n"
            "                (int)ig_get(ctx, s->count),\n"
            "                (int)(ig_get(ctx, s->opacity) * 100.0f));\n"
            "}\n"
            "\n"
            "static void on_inc(ig_ev_t *ev, void *ud) {\n"
            "    hello_state_t *s = (hello_state_t *)ud;\n"
            "    ig_set(ev->ctx, s->count, ig_get(ev->ctx, s->count) + 1);\n"
            "    ig_toast_push(ig_win_toasts(ev->ctx, s->win), \"Counter incremented\", IG_TONE_SUCCESS, 1500u);\n"
            "}\n"
            "\n"
            "static void mount_hello(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
            "    (void)ud;\n"
            "    hello_state_t *s = STATE(ctx, hello_state_t);\n"
            "    s->win        = win;\n"
            "    s->count      = ig_tsig_i32(ctx, 1);\n"
            "    s->opacity    = ig_tsig_f32(ctx, 0.72f);\n"
            "    s->status_txt = ig_tmemo_str(ctx, compute_status, s);\n"
            "\n"
            "    MOUNT_WIN(ctx, win) {\n"
            "        BOX(.fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER, .pad = pad_rem(1.0f),\n"
            "            .bg_tok = IG_TOK_SURFACE_BASE) {\n"
            "            CARD(.title = \"Igni " IGNI_VERSION_TAG "\", .max_w = rem(32.0f), .elev = IG_ELEV_2) {\n"
            "                TEXT_BIND(s->status_txt.sig, .role = IG_TYPE_H3, .wrap = true);\n"
            "                SLIDER(.label = \"Opacity\", .value = s->opacity.sig);\n"
            "                BUTTON(.label = \"Increment\", .variant = IG_BTN_SOLID, .on_click = on_inc, .ud = s);\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "\n"
            "APP_MAIN(.title = \"Igni " IGNI_VERSION_TAG " — Hello\", .default_w = 560.0f, .default_h = 460.0f, .on_mount = mount_hello)\n",
    },
    {
        .id     = 3u,
        .name   = "sysmon.c",
        .path   = "examples/sysmon/main.c",
        .badge  = "Linux",
        .source =
            "/* Igni — Linux System Monitor (/proc/stat, /proc/meminfo, /proc/<pid>) */\n"
            "#include <igni/short.h>\n"
            "\n"
            "static void on_sample_timer(ig_ctx_t *ctx, void *ud) {\n"
            "    sysmon_t *s = (sysmon_t *)ud;\n"
            "    if (ig_get(ctx, s->paused)) return;\n"
            "    float cpu = read_proc_cpu_pct(s);\n"
            "    float mem = read_proc_mem_pct(s);\n"
            "    push_ring(s->cpu_hist, 32u, cpu);\n"
            "    push_ring(s->mem_hist, 32u, mem);\n"
            "    BATCH(ctx) {\n"
            "        ig_set(ctx, s->cpu_pct, cpu / 100.0f);\n"
            "        ig_set(ctx, s->mem_pct, mem / 100.0f);\n"
            "        ig_set(ctx, s->spark_ver, ig_get(ctx, s->spark_ver) + 1);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* Inside mount_sysmon(): scope-owned 1000ms timer & zero-layout sparkline updates */\n"
            "/* ig_timer_every(ctx, 1000u, on_sample_timer, s); */\n"
            "/* SPARKLINE(.samples = s->cpu_hist, .count = 32u, .version_sig = s->spark_ver.sig); */\n",
    },
    {
        .id     = 4u,
        .name   = "notes.c",
        .path   = "examples/notes/main.c",
        .badge  = "App",
        .source =
            "/* Igni — File-Backed Gap-Buffer Notes Editor */\n"
            "#include <igni/short.h>\n"
            "\n"
            "static void compute_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {\n"
            "    notes_t *n = (notes_t *)ud;\n"
            "    int32_t idx = ig_get(ctx, n->active_idx);\n"
            "    ig_doc_t doc = n->items[idx].body_doc;\n"
            "    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, doc));\n"
            "    ig_str_fmt(out, \"%u words  |  %u lines  |  %u chars\",\n"
            "                count_words(ctx, doc), ig_doc_line_count(ctx, doc), ig_doc_len(ctx, doc));\n"
            "}\n"
            "\n"
            "/* Scope-owned note lifecycle + REACTIVE_SLOT editor switching + --file load/save */\n"
            "/* CODE_EDITOR(.doc = note->body_doc, .line_numbers = true, .fill = true); */\n",
    },
    {
        .id     = 5u,
        .name   = "reactive_signals.c",
        .path   = "examples/reactive_signals.c",
        .badge  = "Signals",
        .source =
            "/* SolidJS-Inspired Glitch-Free Signals, Memos & Causal Tracing in Pure ISO C11 */\n"
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct { ig_sig_i32_t a, b, sum, doubled; } diamond_t;\n"
            "\n"
            "static int32_t compute_sum(ig_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    return ig_get(ctx, d->a) + ig_get(ctx, d->b);\n"
            "}\n"
            "\n"
            "static int32_t compute_doubled(ig_ctx_t *ctx, void *ud) {\n"
            "    diamond_t *d = (diamond_t *)ud;\n"
            "    /* Topological flush guarantees this runs ONCE per BATCH */\n"
            "    return ig_get(ctx, d->sum) * 2;\n"
            "}\n"
            "\n"
            "void update_atomic(ig_ctx_t *ctx, diamond_t *d, int32_t x, int32_t y) {\n"
            "    ig_trace_set_enabled(ctx, true);\n"
            "    BATCH(ctx) {\n"
            "        ig_set(ctx, d->a, x);\n"
            "        ig_set(ctx, d->b, y);\n"
            "    }\n"
            "}\n",
    },
    {
        .id     = 6u,
        .name   = "Makefile",
        .path   = "Makefile",
        .badge  = "Build",
        .source =
            "# Igni — Zero-Python Pure-C11 Multi-Target Build\n"
            "STRICT_C11 := -std=c11 -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes\n"
            "\n"
            "# 1. Build against installed SDK (after `make install`)\n"
            "app: main.c\n"
            "    cc $(STRICT_C11) main.c $$(pkg-config --cflags --libs igni) -o app\n"
            "\n"
            "# 2. Native Linux Wayland + Vulkan app (fast incremental dev build)\n"
            "igni build my-app\n"
            "\n"
            "# 3. Freestanding wasm32 (Zero Emscripten, WebGPU WGSL + WebGL2)\n"
            "igni build my-app --wasm --release --out site/my_app.wasm\n",
    },
};

static inline const site_studio_file_t *site_get_studio_file(uint32_t idx) {
    if (idx >= SITE_STUDIO_FILE_COUNT) idx = 0u;
    return &g_studio_files[idx];
}

#endif /* SITE_NAV_COUNT */

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DATA_H */
