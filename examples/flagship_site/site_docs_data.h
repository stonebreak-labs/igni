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
        .subtitle     = "Go from an empty folder to a live reactive app that runs on Linux and in any browser from the same plain C file.",
        .badge        = "Ch. 01",
        .lead         = "Every Ignite UI app follows one habit: you build your layout once inside `on_mount()`, put changing values into reactive signals, and let the engine update only the exact pieces that change. There is no templating language, no extra compiler pass, and no hidden runtime—just plain C11.",
        .body_a       = "Start by scaffolding a starter folder with `igni init`, read a complete 35-line app top to bottom, turn on fast hot-reload with `igni workbench`, and build the exact same file for the web.",
        .heading_b    = "A Complete 35-Line Reactive App",
        .body_b       = "Notice that this file never includes Linux or browser headers. Calling `iui_app_run()` connects the right backend automatically when you compile, and every `iui_*` or `IUI_*` symbol in this handbook is clickable for quick documentation.",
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
            "        IUI_CARD(&(iui_card_t){ .title = \"First Reactive App\", .elev = IUI_ELEV_2 }) {\n"
            "            IUI_TEXT_BIND(a->label.sig, &(iui_text_t){ .role = IUI_TYPE_H2, .fixed_box = true });\n"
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
        .demo_title   = "Try It Live: Your First Reactive Card",
        .demo_caption = "Click Increment or drag the slider. Only the formatted summary updates while the card stays mounted.",
    },

    /* 01: mental-model */
    {
        .slug         = "mental-model",
        .section      = "Getting Started",
        .title        = "Mental Model: Mount Once, Never Diff",
        .subtitle     = "How fine-grained reactivity works under the hood—and why skipping tree rebuilds makes interfaces simpler and faster.",
        .badge        = "Ch. 02",
        .lead         = "Most UI slowdowns and state bugs come down to one question: when a single number changes, how much of your program runs again? Once that clicks, both Ignite UI and modern reactive frameworks like SolidJS feel obvious.",
        .body_a       = "Instead of re-running your view functions every frame or diffing a temporary tree to guess what changed, Ignite UI mounts your widgets once and wires each piece of state straight to the exact text, color, or branch that reads it.",
        .heading_b    = "Tracing a Single Click End to End",
        .body_b       = "Notice the split between a paint-only write (`opacity`) and a structural toggle (`IUI_SHOW`). Changing opacity skips layout completely; adding a child node re-measures only its ancestor chain.",
        .code_title   = "mental_model/trace_click.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_f32_t  opacity;    /* Paint-only: 0 layout passes */\n"
            "    iui_sig_bool_t show_note;  /* Structural: swaps an owned scope */\n"
            "} card_state_t;\n"
            "\n"
            "static void on_dim(iui_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    /* Writes 1 float -> repaints 1 node -> skips layout completely! */\n"
            "    float next = (iui_get(ev->ctx, s->opacity) > 0.7f) ? 0.45f : 1.0f;\n"
            "    iui_set(ev->ctx, s->opacity, next);\n"
            "}\n"
            "\n"
            "static void mount_note(iui_ctx_t *ctx, iui_node_t parent, void *ud) {\n"
            "    (void)ud;\n"
            "    IUI_MOUNT(ctx, parent) {\n"
            "        IUI_TEXT(\"Mounted only when needed.\", &(iui_text_t){ .wrap = true });\n"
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
            "            IUI_BUTTON(&(iui_btn_t){ .label = \"Dim Card (0 Layout)\", .on_click = on_dim, .ud = s });\n"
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
        .subtitle     = "Why Ignite UI stores widgets in flat arrays addressed by safe 32-bit handles instead of scattered heap pointers.",
        .badge        = "Ch. 03",
        .lead         = "Classic C and C++ toolkits allocate every widget separately with `malloc()` and link them with raw pointers. Close a panel while a callback or timer still holds a pointer to a child label, and the next tick corrupts memory or crashes.",
        .body_a       = "Ignite UI avoids that entire class of bugs with two simple building blocks: flat growable arrays separated by work phase, and 32-bit generational handles owned by reactive scopes.",
        .heading_b    = "Automatic Scope Teardown in Practice",
        .body_b       = "Push an `iui_scope_t` before mounting a temporary view, allocate its state with `iui_scope_alloc()`, and call `iui_scope_dispose()` once when the view closes—nodes, signals, effects, timers, and listeners vanish together.",
        .code_title   = "core/generational_scopes.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_i32_t count;\n"
            "} temp_state_t;\n"
            "\n"
            "/* Create an isolated child scope under the active parent scope */\n"
            "iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));\n"
            "iui_scope_push(ctx, sc);\n"
            "\n"
            "temp_state_t *st = (temp_state_t *)iui_scope_alloc(ctx, sizeof(temp_state_t));\n"
            "st->count        = iui_tsig_i32(ctx, 42);\n"
            "iui_node_t box   = iui_node_create(ctx, IUI_NODE_BOX);\n"
            "iui_node_append(ctx, parent, box);\n"
            "iui_scope_pop(ctx);\n"
            "\n"
            "/* One call frees st, destroys box & signals, cancels listeners, and bumps generation */\n"
            "iui_scope_dispose(ctx, sc);\n"
            "bool alive = iui_node_is_alive(ctx, box); /* false — stale handle safely no-ops */",
        .demo_title   = "Try It Live: Scope Allocation & Pool Telemetry",
        .demo_caption = "Mount and immediately dispose a 24-node child scope. Watch live pool counts snap back to baseline with zero leaks.",
    },

    /* 03: signals */
    {
        .slug         = "signals",
        .section      = "Core Engine",
        .title        = "Signals, Memos & Effects",
        .subtitle     = "Build a reactive dependency graph in plain C11 that tracks reads automatically and flushes without half-updated states.",
        .badge        = "Ch. 04",
        .lead         = "A signal is a small box holding one changing value—a boolean, integer, float, string, or color. Whenever a memo or effect reads a signal, Ignite UI quietly records that link on an internal stack so you never write manual subscribe or unsubscribe plumbing.",
        .body_a       = "When you update a value, the engine walks only the downstream memos and node bindings that actually read it, evaluating them in dependency order so derived text never flashes stale intermediate numbers.",
        .heading_b    = "Typed Signals, Derived Memos & Batching",
        .body_b       = "C11 `_Generic` macros let `iui_get()` and `iui_set()` check types at compile time, while `IUI_BATCH` groups multiple writes into one clean flush.",
        .code_title   = "core/signals_and_memos.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_i32_t price;\n"
            "    iui_sig_i32_t qty;\n"
            "    iui_sig_i32_t subtotal; /* Derived memo: runs once per batch */\n"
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
            "static void apply_bundle(iui_ctx_t *ctx, cart_t *c) {\n"
            "    /* Both signals commit together: calc_subtotal & fmt_summary run ONCE */\n"
            "    IUI_BATCH(ctx) {\n"
            "        iui_set(ctx, c->price, 15);\n"
            "        iui_set(ctx, c->qty,   4);\n"
            "    }\n"
            "}",
        .demo_title   = "Try It Live: Zero-Layout Signal Pulse & Batching",
        .demo_caption = "Fire paint-only signal pulses and verify that layout passes delta stays at 0 while the bound readout updates immediately.",
    },

    /* 04: control-flow */
    {
        .slug         = "control-flow",
        .section      = "Core Engine",
        .title        = "Conditional Views, Lists & Virtualization",
        .subtitle     = "Swap branches, tabs, keyed lists, and 100,000-row viewports cleanly without losing row state or leaking listeners.",
        .badge        = "Ch. 05",
        .lead         = "Because `on_mount()` only runs once, a regular C `if` statement or `for` loop only decides what appears at startup. To add, remove, or reorder widgets when state changes later, Ignite UI gives you four declarative primitives—each backed by its own scope.",
        .body_a       = "Pick the simplest tool for the job: `IUI_SHOW` for booleans, `IUI_SWITCH` for tabs and screens, keyed `IUI_FOR` for dynamic lists, and `IUI_VLIST` when a list grows into thousands of rows.",
        .heading_b    = "Combining IUI_SHOW, IUI_SWITCH, IUI_FOR & IUI_VLIST",
        .body_b       = "Every branch and every row owns its own `iui_scope_t`. When an item leaves the screen, its timers, signals, and listeners disappear automatically.",
        .code_title   = "core/control_flow.c",
        .code_snippet =
            "/* 1. Conditional branch: swaps scope only when bool flips */\n"
            "IUI_SHOW(state->show_details.sig, mount_details, NULL, state);\n"
            "\n"
            "/* 2. Multi-branch view switcher (ideal for tabs & routes) */\n"
            "IUI_SWITCH(state->active_tab.sig) {\n"
            "    IUI_MATCH(0, mount_overview_tab, state);\n"
            "    IUI_MATCH(1, mount_metrics_tab,  state);\n"
            "    IUI_MATCH_DEFAULT(mount_overview_tab, state);\n"
            "}\n"
            "\n"
            "/* 3. Keyed list: each stable 64-bit ID mounts ONCE and moves on reorder */\n"
            "IUI_FOR(state->items_sig, list_count, list_key, mount_item_row, state);\n"
            "\n"
            "/* 4. Virtualized list: mounts only visible rows (~" IUI_BENCH_VSCROLL_MOUNTED_STR " nodes for 100k items) */\n"
            "IUI_VLIST(&(iui_vlist_t){\n"
            "    .total_count    = state->row_count.sig,\n"
            "    .row_height_rem = 2.25f,\n"
            "    .key_fn         = row_key,\n"
            "    .mount_row      = mount_virtual_row,\n"
            "    .ud             = state,\n"
            "    .h              = iui_rem(16.0f),\n"
            "});",
        .demo_title   = "Try It Live: IUI_SHOW & 64-Bit Keyed IUI_FOR",
        .demo_caption = "Toggle the conditional branch, add rows, or rotate keys—existing keyed rows stay mounted and keep their identity.",
    },

    /* 05: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Graphics",
        .title        = "Layout, Flexbox, Grid & rem",
        .subtitle     = "Build responsive screens that adapt cleanly from 310px phones to ultrawide monitors and scale up to 200% font zoom.",
        .badge        = "Ch. 06",
        .lead         = "Reliable layout is about describing constraints, not guessing pixel coordinates. Ignite UI includes its own Flexbox, multi-line Flex-Wrap, and CSS Grid solver with built-in `rem` scaling—so one layout adapts cleanly across every window width and font size.",
        .body_a       = "Every node caches its measurement for a given width, height, and font scale. Editing one label inside a 100,000-node tree re-measures only its ancestor chain (" IUI_BENCH_SUBTREE_VISITS_STR " visits in " IUI_BENCH_SUBTREE_MS_STR ") while clean branches return immediately.",
        .heading_b    = "Responsive Grid & Breakpoint Stacking",
        .body_b       = "Pair `auto-fit` CSS Grid tracks with `.stack_below_bp` and `.show_from_bp` so narrow windows stack into clean columns without manual resize callbacks.",
        .code_title   = "layout/responsive_grid.c",
        .code_snippet =
            "/* Row that stacks into a column automatically below 34rem (IUI_BP_MD) */\n"
            "IUI_ROW(&(iui_row_t){\n"
            "    .gap = iui_rem(0.75f), .w = iui_pct(100.0f),\n"
            "    .stack_below_bp = IUI_BELOW_BP(IUI_BP_MD),\n"
            "}) {\n"
            "    IUI_TEXT(\"Storage Overview\", &(iui_text_t){ .role = IUI_TYPE_H2, .wrap = true });\n"
            "    IUI_BUTTON(&(iui_btn_t){ .label = \"Export\", .show_from_bp = IUI_FROM_BP(IUI_BP_SM) });\n"
            "}\n"
            "\n"
            "/* Auto-fit CSS Grid: multi-column on desktop, clean 1-column stack at 310px */\n"
            "IUI_GRID(&(iui_grid_t){\n"
            "    .cols = \"repeat(auto-fit, minmax(14rem, 1fr))\",\n"
            "    .gap  = iui_rem(0.85f),\n"
            "    .fill = true,\n"
            "}) {\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel A\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"Sizes scale automatically with 1rem.\", &(iui_text_t){ .wrap = true });\n"
            "    }\n"
            "    IUI_CARD(&(iui_card_t){ .title = \"Panel B\", .elev = IUI_ELEV_1 }) {\n"
            "        IUI_TEXT(\"IUI_SCROLL reserves scrollbar gutters automatically.\", &(iui_text_t){ .wrap = true });\n"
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
        .subtitle     = "Semantic color tokens, frosted glass, crisp 2D vectors, custom fragment shaders, and automatic scaling for low-power GPUs.",
        .badge        = "Ch. 07",
        .lead         = "Native Linux and WebAssembly draw from the exact same command stream. Blending happens in linear light so edges stay clean instead of muddy, grayscale text positioning avoids color fringes on OLED monitors, and themes switch cleanly between frames.",
        .body_a       = "When you want richer depth than flat cards, turn on frosted glass (`.backdrop_blur`), soft drop shadows (`.elev`), pure-C 2D vector paths (`iui_path_t`), or your own GPU shader with `IUI_SHADER_CANVAS`.",
        .heading_b    = "Frosted Surface & Custom GPU Shader Canvas",
        .body_b       = "Register a shader once with `iui_shader_register()`, mount an `IUI_SHADER_CANVAS`, and push float uniforms each frame with `0` layout passes.",
        .code_title   = "render/optical_and_shader.c",
        .code_snippet =
            "/* 1. Frosted surface using semantic tokens (switches Dark <-> Light cleanly) */\n"
            "IUI_BOX(&(iui_box_t){\n"
            "    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(1.1f), .gap = iui_rem(0.4f) },\n"
            "    .style  = {\n"
            "        .bg_tok        = IUI_TOK_SURFACE_CARD,\n"
            "        .radius_rem    = 0.75f,\n"
            "        .elev          = IUI_ELEV_3,\n"
            "        .backdrop_blur = 18.0f,\n"
            "    },\n"
            "}) {\n"
            "    IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){ .size_rem = 1.25f, .fg_tok = IUI_TOK_ACCENT_FG });\n"
            "    IUI_TEXT(\"Linear-Light Frosted Surface\", &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true });\n"
            "}\n"
            "\n"
            "/* 2. Custom GPU fragment shader gated by an active bool signal (0% idle CPU when paused) */\n"
            "iui_shader_t sh = iui_shader_register(ctx, &my_shader_desc);\n"
            "IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){\n"
            "    .shader      = sh,\n"
            "    .w           = iui_pct(100.0f),\n"
            "    .h           = iui_rem(10.0f),\n"
            "    .radius_rem  = 0.65f,\n"
            "    .animate_sig = state->playing.sig,\n"
            "    .on_frame    = on_shader_frame,\n"
            "    .on_frame_ud = state,\n"
            "    .a11y_label  = \"Audio spectrum visualizer\",\n"
            "});",
        .demo_title   = "Try It Live: Shadows, Blur & Gradient Explorer",
        .demo_caption = "Adjust shadow elevation, frosted blur radius, and gradient mode live over crisp vectors (0 layout passes).",
    },

    /* 07: text-engine */
    {
        .slug         = "text-engine",
        .section      = "Building Real Apps",
        .title        = "Text, Forms & Code Editing",
        .subtitle     = "Growable UTF-8 documents, form inputs, copyable code blocks, clipboard integration, and mobile virtual keyboards.",
        .badge        = "Ch. 08",
        .lead         = "Text editing is where small UI libraries usually crack—fixed 4 KB buffers, broken UTF-8 cursor movement, missing undo history, or clunky selection. Ignite UI ships a real growable UTF-8 gap-buffer document (`iui_doc_t`) directly in core so single-line inputs and full code editors share the same engine.",
        .body_a       = "Every document tracks line offsets incrementally, supports word and line selection, groups rapid typing into clean undo/redo steps, speaks native IME composition, and ships with built-in C11, JSON, and Shell syntax highlighters.",
        .heading_b    = "Forms, Live Editors & Copyable Snippets",
        .body_b       = "Bind `IUI_TEXTFIELD` to a string signal for forms, point `IUI_CODE_EDITOR` at a shared `iui_doc_t` for multi-line editing, and drop in `IUI_CODE_BLOCK` for read-only copyable snippets.",
        .code_title   = "text/form_and_editor.c",
        .code_snippet =
            "/* Single-line form input synced to a reactive string signal */\n"
            "IUI_TEXTFIELD(&(iui_textfield_t){\n"
            "    .value_sig   = state->query.sig,\n"
            "    .placeholder = \"Filter files...\",\n"
            "    .a11y_label  = \"Search files\",\n"
            "    .w           = iui_pct(100.0f),\n"
            "});\n"
            "\n"
            "/* Multi-line gap-buffer editor with C11 syntax highlighting & undo/redo */\n"
            "iui_doc_t doc = iui_doc_create(ctx, \"#include <igniteui/igniteui.h>\\nint main(void) { return 0; }\\n\");\n"
            "IUI_CODE_EDITOR(&(iui_editor_t){\n"
            "    .doc = doc, .lang = IUI_LANG_C11, .line_numbers = true,\n"
            "    .w = iui_pct(100.0f), .h = iui_rem(12.0f), .a11y_label = \"Source editor\",\n"
            "});\n"
            "\n"
            "/* Read-only copyable block with built-in JSON highlighting & toast feedback */\n"
            "IUI_CODE_BLOCK(&(iui_code_block_t){\n"
            "    .title = \"config.json\", .lang_name = \"json\",\n"
            "    .code = \"{\\\"version\\\": \\\"0.1.0\\\"}\", .copy_button = true, .show_copy_toast = true,\n"
            "});",
        .demo_title   = "Try It Live: Editable C11 Gap-Buffer Editor",
        .demo_caption = "Type directly in the editor, drag to select text, and test Undo, Redo, and Copy against live document metrics.",
    },

    /* 08: components */
    {
        .slug         = "components",
        .section      = "Building Real Apps",
        .title        = "Components, Events & Overlays",
        .subtitle     = "How events flow through the scene graph, picking from " IUI_BENCH_COMPONENT_COUNT_STR " built-in widgets, and using lazy per-window overlays.",
        .badge        = "Ch. 09",
        .lead         = "All " IUI_BENCH_COMPONENT_COUNT_STR " built-in components are ordinary mount-once C functions built on the same nodes, signals, and scopes you use in your own code. Nothing is special-cased—you can attach listeners to any container and compose custom widgets with the exact same tools.",
        .body_a       = "Pointer and keyboard events hit-test the live layout, travel top-down during Capture, fire on the Target, and Bubble back up until a handler sets `ev->stop_propagation = true`.",
        .heading_b    = "Combining Controls, Listeners & Lazy Overlays",
        .body_b       = "Fetch per-window toasts (`iui_win_toasts()`), tooltips (`iui_win_tooltips()`), menus (`iui_win_menu()`), and palettes (`iui_win_palette()`) on demand—zero setup structs and zero manual cleanup when the window closes.",
        .code_title   = "components/overlays_and_events.c",
        .code_snippet =
            "/* Standard controls wired directly to typed signals */\n"
            "IUI_TABS(&(iui_tabs_t){ .labels = tabs, .count = 3u, .active = state->tab.sig });\n"
            "IUI_SELECT(&(iui_select_t){ .label = \"Target\", .options = opts, .count = 3u, .selected = state->sel.sig });\n"
            "IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"Smooth Scroll\", .checked = state->smooth.sig });\n"
            "\n"
            "/* Attach a scope-owned listener to any custom box (auto-removed on scope dispose) */\n"
            "iui_node_on(ctx, card_node, IUI_EV_CLICK, false, on_card_click, state);\n"
            "\n"
            "/* Frosted modal with automatic Tab focus trap & Escape dismissal */\n"
            "IUI_MODAL(&(iui_modal_t){ .title = \"Confirm Deploy\", .open = state->modal_open.sig }) {\n"
            "    IUI_TEXT(\"Publish static WebAssembly bundle?\", &(iui_text_t){ .wrap = true });\n"
            "    IUI_BUTTON(&(iui_btn_t){ .label = \"Publish\", .variant = IUI_BTN_SOLID, .on_click = on_publish, .ud = state });\n"
            "}\n"
            "\n"
            "/* Lazy per-window toast notification */\n"
            "iui_toast_push(iui_win_toasts(ctx, win), \"Settings saved\", IUI_TONE_SUCCESS, 1800u);",
        .demo_title   = "Try It Live: Built-In Controls & Overlays Sampler",
        .demo_caption = "Exercise tabs, select dropdown, checkbox, switch, progress indicators, accordion, and frosted modal, drawer, and popover.",
    },

    /* 09: routing */
    {
        .slug         = "routing",
        .section      = "Building Real Apps",
        .title        = "Routing, History & Navigation",
        .subtitle     = "Keep URLs, native Back/Forward history, keyboard focus, and the Command Palette in sync across Linux and the browser.",
        .badge        = "Ch. 10",
        .lead         = "Multi-screen apps feel fragile when the browser Back button kicks you off the site, mouse side buttons do nothing on desktop, or leaving a page leaks old timers. Ignite UI keeps routing simple: one integer signal, a 64-entry history stack, and scope-owned pages.",
        .body_a       = "Pair `IUI_SWITCH` on your route signal with `iui_ctx_history_push()` and `iui_win_set_route()`. On desktop Linux, `Alt+Left`/`Alt+Right` and mouse side buttons step smoothly through history; in the browser, the exact same calls keep the URL hash and tab title synchronized.",
        .heading_b    = "Synchronized Native & Browser Route History",
        .body_b       = "Push routes during user navigation, bind Back and Forward controls to the history stack, and register screens in `iui_win_palette()` so users can jump anywhere with `Ctrl+K`.",
        .code_title   = "routing/history_and_palette.c",
        .code_snippet =
            "static void navigate_to(app_t *a, int32_t route_id, const char *hash, const char *title) {\n"
            "    iui_set(a->ctx, a->route, route_id);\n"
            "    if (!a->replaying_history) {\n"
            "        iui_ctx_history_push(a->ctx, hash);\n"
            "    }\n"
            "    iui_win_set_route(a->ctx, a->win, hash, title);\n"
            "}\n"
            "\n"
            "/* Called automatically on Alt+Left/Right, mouse Back/Forward, or browser hashchange */\n"
            "static void on_route_change(iui_ctx_t *ctx, const char *hash, void *ud) {\n"
            "    (void)ctx;\n"
            "    app_t *a = (app_t *)ud;\n"
            "    a->replaying_history = true;\n"
            "    apply_hash_to_signal(a, hash);\n"
            "    a->replaying_history = false;\n"
            "}\n"
            "\n"
            "/* Register any route in the built-in Ctrl+K Command Palette */\n"
            "iui_palette_t *pal = iui_win_palette(ctx, win);\n"
            "iui_palette_add_cmd(pal, 1u, \"Navigate\", \"Settings\", \"#/settings\", on_palette_cmd, app);",
        .demo_title   = "Try It Live: Reactive Route History Stack",
        .demo_caption = "Push sample routes and step Back / Forward—buttons stay reactively synced with the history stack.",
    },

    /* 10: wcag */
    {
        .slug         = "wcag",
        .section      = "Quality & Tooling",
        .title        = "Accessibility & Mechanical Auditing",
        .subtitle     = "What Ignite UI's " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in runtime checks catch automatically—and what still needs real human testing.",
        .badge        = "Ch. 11",
        .lead         = "Accessibility breaks down when teams treat it as a last-minute manual checklist. Ignite UI keeps a persistent accessibility tree on every node and builds " IUI_BENCH_AUDIT_RULE_COUNT_STR " runtime checks straight into core to inspect computed geometry, text wrapping, focus rings, and color contrast.",
        .body_a       = "We are also blunt about what automation cannot prove: math catches clipping, overlap, tiny buttons, and low contrast, while a human still needs to verify that labels make sense and keyboard navigation feels natural.",
        .heading_b    = "Running the Runtime Auditor in C11",
        .body_b       = "Call `iui_audit_window()` directly inside unit tests, or let `igni verify` and `igni audit --explore` sweep your app across screen sizes, font scales, and themes automatically.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* 1. Compute exact WCAG 2.2 contrast ratio between any two colors */\n"
            "const iui_tokens_t *tok = iui_ctx_tokens(ctx);\n"
            "float cr = iui_wcag_contrast(tok->fg_primary, tok->surface_card);\n"
            "\n"
            "/* 2. Run all " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in geometric, text, focus & contrast checks */\n"
            "iui_audit_report_t rep;\n"
            "iui_audit_report_init(&rep, iui_alloc_default());\n"
            "bool passed = iui_audit_window(ctx, win, &rep); /* 0 issues == pass */\n"
            "\n"
            "/* 3. Serialize structured JSON for CI or AI agents (--audit-json) */\n"
            "iui_str_buf_t json;\n"
            "iui_str_buf_init(&json, iui_alloc_default());\n"
            "iui_audit_write_json(&rep, &json);\n"
            "iui_str_buf_free(&json);\n"
            "iui_audit_report_free(&rep);",
        .demo_title   = "Try It Live: Linearized Contrast & Keyboard Overlays",
        .demo_caption = "Switch themes in the top bar to watch live contrast ratios update, or trigger built-in keyboard overlays.",
    },

    /* 11: backends — REWRITTEN FROM SCRATCH IN CLEAR HUMAN ENGINEERING ENGLISH */
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Native Linux & WebAssembly",
        .subtitle     = "How one plain C file compiles into both a small Linux desktop app and a tiny zero-bundler web app.",
        .badge        = "Ch. 12",
        .lead         = "Most cross-platform UI toolkits ask you to pick your poison: ship a 100 MB bundled browser just to get a desktop window, or rewrite your entire interface twice. Ignite UI takes a simpler route—keep the entire UI engine in plain C11 with zero operating-system headers, and swap only a thin platform adapter at link time.",
        .body_a       = "Because your views only talk to Ignite UI's core API, the exact same `main.c` compiles into a fast native Linux executable (" IUI_BENCH_HELLO_LINUX_STR " for Hello) and a standalone WebAssembly bundle (" IUI_BENCH_HELLO_WASM_BR_FULL_STR ") with no Electron, no Emscripten, and no JavaScript bundler.",
        .heading_b    = "Building Both Targets From One Source Tree",
        .body_b       = "Run `make release` for stripped native Linux binaries or `make wasm` for static web bundles. Deploying to the web is just uploading three static files.",
        .code_title   = "deploy/multi_target.sh",
        .code_snippet =
            "# 1. Build small, stripped native Linux apps\n"
            "make -j release\n"
            "ls -lh bin/release/\n"
            "\n"
            "# 2. Compile the exact same C11 apps straight to WebAssembly\n"
            "make -j wasm\n"
            "ls -lh site/*.wasm\n"
            "\n"
            "# 3. Host the static web folder anywhere (zero build server or bundler)\n"
            "# Copy site/index.html, site/ignite_host.js, and your *.wasm file.\n"
            "# Relative paths work cleanly on subpaths like /ignite-ui/#/docs/backends.",
        .demo_title   = "Targets & Measured Sizes",
        .demo_caption = "Live footprints pulled directly from our build telemetry—no hand-edited numbers.",
    },

    /* 12: igni-cli */
    {
        .slug         = "igni-cli",
        .section      = "Quality & Tooling",
        .title        = "The igni CLI, Workbench & Agent Workflow",
        .subtitle     = "One " IUI_BENCH_IGNI_MUSL_STR " compiled C tool for scaffolding, linting, visual testing, millisecond hot-reload, and inline design reviews.",
        .badge        = "Ch. 13",
        .lead         = "Fast tooling changes how you iterate. Instead of stitching together Node, Python, Playwright, ESLint, and Storybook, Ignite UI packs all " IUI_BENCH_TOOL_COUNT_STR " developer commands into one native executable: `bin/igni` (plus a zero-dependency " IUI_BENCH_IGNI_MUSL_STR " static CI build).",
        .body_a       = "Every subcommand emits clean JSON with `--json`, runs in milliseconds, and shares one live-window socket protocol—so a human reviewing a screen in `igni workbench` and an AI coding agent driving `igni ctl` work on the very same window.",
        .heading_b    = "End-to-End Hot-Reload & Inline Review Loop",
        .body_b       = "Script headless user journeys in one command, or attach `igni ctl` to a live hot-reload workbench window to read pinned review notes, reload edits, and resolve threads.",
        .code_title   = "tools/agent_workbench_loop.sh",
        .code_snippet =
            "# 1. One-command headless interaction, hover-delay & audit verification\n"
            "igni ctl run --bin ./bin/ignite-ui-site --size 1280x760 --cmd '\n"
            "  assert-audit; assert-cursor \"Themes\" pointer;\n"
            "  wait 100; assert-tooltip-hidden; wait 400; assert-tooltip-visible \"palettes\";\n"
            "  screenshot-full /tmp/site_full.png\n"
            "'\n"
            "\n"
            "# 2. Shared live hot-reload window (human at keyboard + agent over Unix socket)\n"
            "make flagship-mod\n"
            "igni workbench --module build/flagship_site_mod.so --watch examples/flagship_site --ctl-sock /tmp/app.sock &\n"
            "\n"
            "# 3. Read inline review pins dropped in Workbench, fix code, reload & resolve\n"
            "igni ctl --sock /tmp/app.sock comments --open\n"
            "make flagship-mod && igni ctl --sock /tmp/app.sock reload\n"
            "igni ctl --sock /tmp/app.sock comment-resolve 1 \"Aligned card padding & verified 0 audit issues\"",
        .demo_title   = "Try It Live: igni Workflow & Speed Explorer",
        .demo_caption = "Switch between the four core igni workflows to inspect ready-to-copy commands and live measured timings.",
    },

    /* 13: api — Central Auto-Generated Searchable API Reference (#/docs/api) */
    {
        .slug         = "api",
        .section      = "Reference",
        .title        = "C11 API Reference",
        .subtitle     = "Every public function, macro, and type extracted directly from Ignite UI's core C11 headers.",
        .badge        = "API",
        .lead         = "This reference is generated automatically from `include/igniteui/core/` by `bin/gen_api_docs` and verified against the headers on every build—zero hand-copied signatures and zero doc drift.",
        .body_a       = "Search by symbol name, header file, or keyword, or narrow the list by subsystem chip below. You can also query any symbol from your terminal in under 2 ms with `igni doc show <symbol>`.",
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
    const char *shell_cmd; /* optional: ONLY for real runnable terminal commands */
    const char *code;      /* optional: ONLY for genuine multi-line C11 teaching snippets */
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
        .shell_cmd     = "igni init hello my_app && make -C my_app",
        .shell_desc    = "Scaffold and compile a standalone pure-C11 app against the installed SDK.",
        .steps_heading = "From Empty Folder to Running Everywhere",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Scaffold and build in one command",
                .body  = "Run `igni init` to create a clean starter folder with one `main.c` and a short `Makefile`—no package manager, no `node_modules`, and no hidden build scripts. Running `make` compiles straight to a native Linux binary.",
            },
            {
                .num   = "02",
                .title = "Mount your screen once inside on_mount()",
                .body  = "Inside `on_mount()`, allocate your app state with `iui_scope_alloc()`, create typed signals like `iui_tsig_i32()` and `iui_tsig_f32()`, and build your widgets inside `IUI_MOUNT`. Those nodes stay alive in memory; later clicks only write to signals via `iui_set()`.",
            },
            {
                .num       = "03",
                .title     = "Iterate live with millisecond hot-reload",
                .body      = "Build your view as a shared `.so` module and open it in `igni workbench` with `--watch`. Every time you save a `.c` file, the window recompiles and swaps the live view in milliseconds while keeping your current route and theme.",
                .shell_cmd = "igni workbench --module build/my_app_mod.so --watch src/",
            },
            {
                .num       = "04",
                .title     = "Build for WebAssembly and verify mechanically",
                .body      = "That exact same `main.c` compiles to WebAssembly with zero `#ifdef __wasm__` in your view code. Before shipping, run `igni lint` and `igni verify` to check responsive layouts and contrast across screen sizes automatically.",
                .shell_cmd = "igni lint src/main.c && igni verify --bin ./my_app/my_app",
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
        .steps_heading = "How Fine-Grained Reactivity Works",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Three ways UI frameworks handle change",
                .body  = "Immediate-mode libraries rebuild every widget every frame—handy for game debug overlays, wasteful when a desktop window is sitting still. Virtual DOM frameworks re-run component functions and diff two trees to figure out what moved. Fine-grained frameworks like SolidJS and Ignite UI build the tree once and wire each signal straight to the exact node that depends on it.",
            },
            {
                .num   = "02",
                .title = "Follow one button click from mouse to pixels",
                .body  = "When you click a button, Ignite UI hit-tests the live layout, invokes your `on_click` callback, and your callback calls `iui_set()`. That write wakes only the derived memos (`iui_tmemo_str()`) and bound widgets subscribed to that signal. The rest of your interface—and your `on_mount()` function—never runs again.",
            },
            {
                .num   = "03",
                .title = "Separate visual updates from layout updates",
                .body  = "Changing a color, opacity (`iui_bind_opacity()`), hover state, progress bar, or switching Dark and Light themes (`iui_theme_toggle()`) never changes any box's size. Ignite UI skips the layout solver completely—`0` layout passes and " IUI_BENCH_PAINT_NS_STR " per update. Only structural edits like `IUI_SHOW` or growing text touch layout.",
            },
            {
                .num   = "04",
                .title = "Sleep at 0% CPU when nothing is moving",
                .body  = "Because nothing polls at 60 FPS to redraw a static window, an idle Ignite UI app sleeps inside the OS event loop at `0%` CPU and submits zero GPU frames until the next pointer move, keypress, timer (`iui_timer_every()`), or async message (`iui_async_post()`) wakes it.",
            },
        },
        .gotcha_title = "Don't call your mount function again to refresh numbers",
        .gotcha_body  = "If you are coming from React or immediate-mode UI, your first instinct might be to call `mount_card()` inside a click handler to show a new value. Calling a mount function twice appends a second copy of the card! Put changing values in signals and bind them once with `IUI_TEXT_BIND` during `on_mount()`.",
    },

    /* 02: architecture */
    {
        .chapter_num   = "03",
        .sidebar_label = "03. Nodes & Scopes",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Safe Memory Without a Garbage Collector",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Why raw widget pointers cause crashes in real apps",
                .body  = "When every widget is a separate `malloc()` linked by raw C pointers, closing a panel while a timer or network callback still holds a pointer to a child label turns into a use-after-free bug or a random segfault.",
            },
            {
                .num   = "02",
                .title = "32-bit generational handles turn stale references into safe no-ops",
                .body  = "Every `iui_node_t`, `iui_sig_t`, `iui_scope_t`, and `iui_doc_t` is a 32-bit handle packing a 20-bit array slot and a 12-bit generation counter. Disposing a slot bumps its generation, so `iui_node_is_alive()` fails in O(1) and any stale call safely does nothing.",
            },
            {
                .num   = "03",
                .title = "Flat arrays keep hot data tight in CPU cache",
                .body  = "Instead of one bloated widget struct, tree links, layout inputs, computed rectangles (`iui_rect_t`), styles, and accessibility labels live in separate growable arrays. Pre-reserving with `iui_nodes_reserve()` mounts 100,000 nodes in " IUI_BENCH_MOUNT_MS_STR " (" IUI_BENCH_MOUNT_BYTES_NODE_STR "/node, " IUI_BENCH_MOUNT_RAM_STR " live).",
            },
            {
                .num   = "04",
                .title = "Reactive scopes own every resource created inside them",
                .body  = "Every node, signal, effect, timer, event listener, and `iui_scope_alloc()` block attaches automatically to the active `iui_scope_t`. When a screen or dialog unmounts, one call to `iui_scope_dispose()` cancels listeners first, runs `iui_on_cleanup()` hooks in reverse order, frees state, and bumps every slot generation.",
            },
        },
        .gotcha_title = "Allocate callback state in the same scope as its widget",
        .gotcha_body  = "Stale node handles safely no-op, but a raw C struct pointer passed in `ud` will dangle if it lived in a shorter-lived scope than a timer that still references it. Always allocate view state with `iui_scope_alloc()` inside the exact scope that creates its widgets and timers so they always live and die together.",
    },

    /* 03: signals */
    {
        .chapter_num   = "04",
        .sidebar_label = "04. Signals & Memos",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Building a Glitch-Free Reactive Graph",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Prefer compile-time typed signals",
                .body  = "Create signals with `iui_tsig_bool()`, `iui_tsig_i32()`, `iui_tsig_f32()`, `iui_tsig_str()`, or `iui_tsig_rgba()`. That lets `iui_get()` and `iui_set()` catch mismatched types at compile time while still passing `.sig` cleanly into any widget struct.",
            },
            {
                .num   = "02",
                .title = "Derive computed values with memos—zero diamond glitches",
                .body  = "If signal `A` feeds both `B` and `C`, and memo `D` reads both, naive listener lists fire `D` twice—once with the new `B` and old `C`. Ignite UI evaluates memos (`iui_tmemo_i32()`, `iui_tmemo_str()`) in topological order so `D` runs once with consistent inputs (" IUI_BENCH_DIAMOND_NS_STR ") and skips downstream work if the output didn't change.",
            },
            {
                .num   = "03",
                .title = "Coalesce multi-signal updates with IUI_BATCH",
                .body  = "Whenever one user action updates two or more signals—like changing both a price and a quantity—wrap those writes inside `IUI_BATCH`. Memos and effects wait until the closing brace and flush once.",
            },
            {
                .num   = "04",
                .title = "Bind properties directly instead of writing manual effects",
                .body  = "Pass signals directly on widget specs (`.opacity_sig`, `.bg_sig`, `.disabled_sig`, `.tone_sig`) or use `IUI_TEXT_BIND` with `.fixed_box = true` for paint-only updates (" IUI_BENCH_PAINT_NS_STR "). Reach for `iui_effect_create()` only when syncing custom side effects, and wrap non-subscribing reads in `IUI_UNTRACK`.",
            },
        },
        .gotcha_title = "Watch for feedback loops and unintended text re-layout",
        .gotcha_body  = "Writing to a signal inside an `iui_effect_create()` callback that also reads that same signal can loop unless guarded by equality or `IUI_UNTRACK`. Also note that `IUI_TEXT_BIND` re-measures layout whenever text changes unless you set `.fixed_box = true` on fast-changing counters or timers.",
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
                .title = "Toggle optional UI cleanly with IUI_SHOW",
                .body  = "Pass a boolean signal and a mount callback to `IUI_SHOW`. Nothing is created while false; when the signal flips true, Ignite UI pushes a fresh child scope and mounts the branch. Flipping back false disposes that scope in one clean pass.",
            },
            {
                .num   = "02",
                .title = "Route tabs and pages with IUI_SWITCH & IUI_REACTIVE_SLOT",
                .body  = "Use `IUI_SWITCH` with `IUI_MATCH` and `IUI_MATCH_DEFAULT` for tabs, wizards, and top-level pages—outgoing screens automatically cancel their own timers and listeners. When a small section genuinely needs to rebuild whenever a filter signal changes, wrap just that slice in `IUI_REACTIVE_SLOT`.",
            },
            {
                .num   = "03",
                .title = "Preserve row identity with 64-bit keyed IUI_FOR",
                .body  = "Give `IUI_FOR` a count function, a stable 64-bit key function, and a row mounter. When you insert, delete, or reorder items (and notify via `iui_sig_notify()`), Ignite UI moves existing mounted rows in place instead of recreating widgets or dropping keyboard focus.",
            },
            {
                .num   = "04",
                .title = "Virtualize large datasets with IUI_VLIST",
                .body  = "Mounting 100,000 rows up front wastes memory when only ~25 fit in view. `IUI_VLIST` mounts only the visible viewport slice plus a small overscan buffer (~" IUI_BENCH_VSCROLL_MOUNTED_STR " live nodes, " IUI_BENCH_VSCROLL_US_STR " per scroll frame), scaling cleanly to massive logs and tables.",
            },
        },
        .gotcha_title = "Never return the array index as your IUI_FOR key",
        .gotcha_body  = "If your key callback returns `idx` (`0, 1, 2`) and you delete the first item, every remaining item shifts index and inherits the wrong row's widgets and focus. Always return a stable 64-bit ID stored on each record—or hash a unique string with `iui_hash_str()`.",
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
                .num   = "01",
                .title = "Size everything in rem, percent, or grow",
                .body  = "People run different desktop font sizes and zoom up to 200%. Expressing sizes, gaps, and padding with `iui_rem()`, `iui_pad_rem()`, `iui_pct()`, and `iui_grow()` keeps every screen balanced at any zoom level (`iui_theme_set_zoom()`). Reserve `iui_px()` strictly for thin hairlines and focus rings (`<= 6px`).",
            },
            {
                .num   = "02",
                .title = "Use Flexbox for toolbars and CSS Grid for multi-column cards",
                .body  = "`IUI_ROW` and `IUI_COL` handle headers, action bars, and vertical flows—add `.wrap = true` on button strips so controls wrap cleanly instead of overflowing narrow screens. For multi-column dashboards and galleries, `IUI_GRID` supports `rem`, `fr`, `minmax()`, and `repeat(auto-fit, ...)`.",
            },
            {
                .num   = "03",
                .title = "Declare responsive rules right on widget specs",
                .body  = "Ignite UI divides widths into five `rem` breakpoints (`iui_bp_t`): `XS` (`<24rem`), `SM` (`<34rem`), `MD` (`<48rem`), `LG` (`<64rem`), and `XL` (`>=64rem`). Attach `IUI_BELOW_BP`, `IUI_FROM_BP`, or `IUI_UNTIL_BP` directly to rows, buttons, or labels—hidden nodes leave layout, Tab order, and accessibility automatically.",
            },
            {
                .num   = "04",
                .title = "Scroll cleanly and cap line length on wide screens",
                .body  = "`IUI_SCROLL` reserves its own scrollbar gutter by default so pill scrollbars never overlap text or buttons. On wide monitors, cap readable prose or forms with `.max_w = iui_rem(64.0f)` centered inside a full-bleed background.",
            },
        },
        .gotcha_title = "Forgetting .wrap = true causes most narrow-screen overflows",
        .gotcha_body  = "A 310px mobile screen or narrow tiled window is only ~19 `rem` wide. Always set `.wrap = true` on headings, paragraphs, and multi-button rows—or set `.overflow = IUI_TEXT_ELLIPSIS` on single-line labels, which automatically attaches a hover/focus tooltip only when the string actually truncates.",
    },

    /* 06: rendering */
    {
        .chapter_num   = "07",
        .sidebar_label = "07. Themes & Shaders",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Optical Craft & Hardware Scaling",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Use semantic color tokens instead of hardcoded hex colors",
                .body  = "Bind surfaces and text to semantic `iui_color_tok_t` tokens like `IUI_TOK_SURFACE_BASE`, `IUI_TOK_SURFACE_CARD`, `IUI_TOK_FG_PRIMARY`, and `IUI_TOK_ACCENT_FG`. Switching between the four built-in themes with `iui_theme_apply_preset()` or `iui_theme_toggle()` repaints every node atomically with `0` layout passes and `0.0000%` roundtrip drift.",
            },
            {
                .num   = "02",
                .title = "Add depth with soft shadows, frosted glass & crisp vectors",
                .body  = "Drop shadows (`iui_elev_t` tiers `IUI_ELEV_1`..`IUI_ELEV_3`) compute smooth Gaussian falloff in a single GPU pass. Frosted cards (`.backdrop_blur`) blur live content behind floating surfaces, and `iui_path_t` plus `IUI_ICON` render sharp resolution-independent vector graphics.",
            },
            {
                .num   = "03",
                .title = "Drop in custom GPU fragment shaders with IUI_SHADER_CANVAS",
                .body  = "Register a cross-backend shader once via `iui_shader_register()` and mount `IUI_SHADER_CANVAS`. Push up to 96 custom floats per frame with zero layout work, and gate display-rate callbacks via `iui_on_frame()` with `.animate_sig` so paused animations drop straight back to `0%` CPU.",
            },
            {
                .num   = "04",
                .title = "Scale gracefully on low-power or software GPUs",
                .body  = "Each backend inspects hardware capability and sustained frame times to expose `iui_ctx_gpu_tier()` (`FULL`, `LOW_POWER`, or `SOFTWARE`). On software renderers or slow integrated graphics, heavy blur passes and ambient backdrops automatically simplify to crisp tonal surfaces so interaction stays fast.",
            },
        },
        .gotcha_title = "Save frosted backdrop blur for floating chrome, not list rows",
        .gotcha_body  = "Frosted blur shines on sidebars, popovers, modals, and floating headers, but applying `.backdrop_blur` to dozens of scrolling list rows wastes GPU fill-rate on integrated graphics. And never hardcode raw RGB colors on readable text—always use semantic tokens so both Dark and Light themes stay legible.",
    },

    /* 07: text-engine */
    {
        .chapter_num   = "08",
        .sidebar_label = "08. Text & Editing",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "How Gap-Buffer Text Editing Works",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Why a gap buffer keeps typing fast even in megabyte files",
                .body  = "Inserting a character into a plain C array shifts every byte after the cursor. An `iui_doc_t` gap buffer keeps a small empty gap right at the caret, so typing writes straight into the gap in O(1)—backed by an incremental line index with zero fixed 4 KB ceiling.",
            },
            {
                .num   = "02",
                .title = "Wire single-line forms with IUI_TEXTFIELD",
                .body  = "Pass `.value_sig` to `IUI_TEXTFIELD` to keep any input bidirectionally synced with a reactive string signal, and attach `.on_submit` for Enter-key actions. Drag selection, double-click word selection, triple-click line selection, and coalesced Undo/Redo (`iui_doc_undo()`, `iui_doc_redo()`) work out of the box.",
            },
            {
                .num   = "03",
                .title = "Highlight code blocks, shell bars & multi-line editors",
                .body  = "Use `IUI_CODE_BLOCK` for copyable snippets, `IUI_SHELL_CMD` for one-click terminal commands, and `IUI_CODE_EDITOR` for full line-numbered editing. C11, JSON, and Shell (`\"sh\"`) highlighters are built in, and `iui_syntax_register_lang()` lets you plug in custom languages at runtime.",
            },
            {
                .num   = "04",
                .title = "Clipboard, IME & mobile keyboard parity",
                .body  = "Calling `iui_clipboard_set()` works identically on native Linux and in the browser. On phones and tablets in WebAssembly, tapping any text field transparently activates an accessible keyboard proxy so touch keyboards, autocorrect, and CJK composition work naturally.",
            },
        },
        .gotcha_title = "Read iui_doc_version_sig() inside live status-bar memos",
        .gotcha_body  = "Typing inside an editor mutates the `iui_doc_t` buffer and bumps `iui_doc_version_sig()` automatically. Read that signal inside any memo showing word, line, or byte counts so your status bar stays live—and free standalone docs with `iui_doc_destroy()` inside `iui_on_cleanup()` when their view unmounts.",
    },

    /* 08: components */
    {
        .chapter_num   = "09",
        .sidebar_label = "09. Components",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Events, Widgets & Predictable Overlays",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Trace Capture -> Target -> Bubble event routing",
                .body  = "Every pointer or key event hit-tests the live scene graph, honoring z-index, scroll clipping, and transforms. Attach scope-owned listeners to any node with `iui_node_on()`—capture listeners run top-down, normal listeners bubble bottom-up until a handler sets `ev->stop_propagation = true` on the `iui_ev_t`.",
            },
            {
                .num   = "02",
                .title = "Pick cleanly from " IUI_BENCH_COMPONENT_COUNT_STR " retained widgets",
                .body  = "Core controls include `IUI_BUTTON`, `IUI_ICON_BUTTON`, `IUI_BADGE`, `IUI_CHECKBOX`, `IUI_TOGGLE_SWITCH`, `IUI_RADIO_GROUP`, `IUI_SLIDER`, `IUI_TABS`, `IUI_SEGMENTED`, `IUI_SELECT`, `IUI_PROGRESS_BAR`, `IUI_PROGRESS_RING`, and `IUI_ACCORDION`. Data views add `IUI_SPLIT_PANE`, `IUI_TABLE`, `IUI_SPARKLINE`, `IUI_TREE`, `IUI_DND_LIST`, and `IUI_VLIST`.",
            },
            {
                .num   = "03",
                .title = "Grab per-window overlays lazily on demand",
                .body  = "Stop threading overlay manager pointers through every struct. Call `iui_win_toasts()`, `iui_win_tooltips()`, `iui_win_palette()`, `iui_win_menu()`, `iui_win_hints()`, or `iui_win_inspector()` anywhere you have `(ctx, win)`—then fire notifications like `iui_toast_push()` with zero boilerplate.",
            },
            {
                .num   = "04",
                .title = "Rely on one strict Escape stack & modal focus traps",
                .body  = "Pressing `Escape` always closes the topmost floating layer in predictable order: Hints or Command Palette -> Context Menu -> `IUI_MODAL` -> `IUI_DRAWER` -> `IUI_POPOVER`. Modals trap `Tab` inside the dialog and return focus to the trigger button when dismissed.",
            },
        },
        .gotcha_title = "Never add tooltips that just repeat visible button text",
        .gotcha_body  = "Pointer tooltips attached with `iui_tooltip_attach()` wait behind a 450 ms desktop hover delay and should reveal genuinely helpful extra context, like a shortcut or full truncated path. Always provide `.a11y_label` on every `IUI_ICON_BUTTON` so screen readers, keyboard search, and `igni lint` can identify icon-only actions.",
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
                .body  = "Store your top-level route in one integer signal and mount each page inside `IUI_SWITCH`. Navigating away automatically disposes the leaving view's `iui_scope_t`—cancelling its timers, effects, and listeners—before mounting the destination screen.",
            },
            {
                .num   = "02",
                .title = "Unify native Back/Forward history with browser URL hashes",
                .body  = "Call `iui_ctx_history_push()` and `iui_win_set_route()` whenever the user navigates. On Linux, Ignite UI maintains a 64-entry `iui_history_t` stack wired to `Alt+Left`, `Alt+Right`, and mouse side buttons (`iui_ctx_history_back()`, `iui_ctx_history_forward()`); in the browser, those same calls synchronize the URL hash and tab title.",
            },
            {
                .num   = "03",
                .title = "Keep top bars single-row with IUI_NAV_MENU & roving focus",
                .body  = "`IUI_NAV_MENU` renders clean horizontal links on desktop and collapses smoothly into a hamburger drawer on narrow windows. `IUI_TABS`, `IUI_SEGMENTED`, and `IUI_RADIO_GROUP` use roving focus so `Left`/`Right` steps inside the bar while `Tab` moves straight on to page content.",
            },
            {
                .num   = "04",
                .title = "Index screens in Ctrl+K Command Palette & Ctrl+J Jump Hints",
                .body  = "Register routes once via `iui_palette_add_cmd()` on `iui_win_palette()`. Power users can jump straight to any screen or theme preset with `Ctrl+K`, or press `Ctrl+J` for Vimium-style letter jump hints across every clickable control.",
            },
        },
        .gotcha_title = "Don't push a new history entry while replaying Back or Forward",
        .gotcha_body  = "When your `on_route` callback fires because the user pressed `Alt+Left` or browser Back, guard your navigation helper with a small `bool replaying_history` flag. Calling `iui_ctx_history_push()` while replaying Back wipes out the Forward stack!",
    },

    /* 10: wcag */
    {
        .chapter_num   = "11",
        .sidebar_label = "11. Accessibility",
        .shell_cmd     = "igni audit --bin ./bin/ignite-ui-site --explore --size 1280x760 --json",
        .shell_desc    = "Run automated stateful click/Tab exploration, WCAG 2.2 AA checks, and bit-exact Dark<->Light pixel verification.",
        .steps_heading = "Automatic WCAG 2.2 AA Built Straight Into the Runtime",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Every widget maintains a persistent accessibility tree",
                .body  = "Roles (`iui_a11y_set_role()`), accessible names (`iui_a11y_set_label()`), heading levels (`iui_a11y_set_heading_level()`), and live states sit right alongside the scene graph. In WebAssembly, an incremental ARIA bridge mirrors that tree to the browser DOM—verified at `0` `axe-core` violations across this site.",
            },
            {
                .num   = "02",
                .title = "Built-in contrast, geometry, and focus verification",
                .body  = "`iui_audit_window()` inspects every live solved frame for text contrast (`>= 4.5:1` via `iui_wcag_contrast()`), control and focus-ring contrast (`>= 3:1`), minimum `24x24 px` hit targets, missing icon labels, horizontal and vertical overflow, clipped wrapped text, overlapping siblings, obscured focus, heading order, and duplicate labels.",
            },
            {
                .num   = "03",
                .title = "Closing the full 1.0 build-time WCAG 2.2 AA gate",
                .body  = "Our `1.0` target is complete build-time WCAG 2.2 AA without compromise: adding page landmarks and skip links, `1.5x` text-spacing override checks, OS High-Contrast mode, Tab-order vs. visual-order checks, native desktop screen-reader bridges (AT-SPI2, UIA, NSAccessibility), and an optional local-AI semantic audit pass (`igni audit --semantic`) for human-judgment criteria.",
            },
            {
                .num       = "04",
                .title     = "Gate releases with lint -> verify -> audit --explore",
                .body      = "Run `igni lint` (" IUI_BENCH_LINT_MS_STR ") for static design-system hygiene, `igni verify` (" IUI_BENCH_VERIFY_FAST_S_STR ") across viewports, font sizes, and themes, and `igni audit --explore` (" IUI_BENCH_AUDIT_EXPLORE_S_STR ") to click controls, press `Tab`, open overlays, and verify `0.0000%` theme roundtrip drift.",
                .shell_cmd = "igni lint src/*.c && igni verify --bin ./app && igni audit --bin ./app --explore",
            },
        },
        .gotcha_title = "Always test at 200% font zoom, not just default 14px",
        .gotcha_body  = "Layouts that look tidy at `14px` often wrap onto extra lines or collide with neighboring buttons at `28px`. Pass `--wcag-200` to `igni verify`, honor reduced-motion preferences (`--reduced-motion`), and never use muted colors for readable text.",
    },

    /* 11: backends — REWRITTEN FROM SCRATCH FOR CRYSTAL-CLEAR HUMAN ENGINEERING CLARITY */
    {
        .chapter_num   = "12",
        .sidebar_label = "12. Linux & WASM",
        .shell_cmd     = "make -j release wasm && ls -lh bin/release/ site/*.wasm",
        .shell_desc    = "Compile stripped native Linux apps and standalone WebAssembly bundles from the same C11 source.",
        .steps_heading = "One C11 Codebase, Two Native Speed Targets",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Keep your UI code completely separate from OS headers",
                .body  = "Everything in Ignite UI's core library compiles as plain ISO C11 with zero operating-system, windowing, or graphics headers. One compact adapter table (`iui_backend_vtable_t`) handles opening windows, measuring text, reading the clipboard, and submitting compiled draw plans—so your app code never cares which platform is underneath.",
            },
            {
                .num   = "02",
                .title = "Native Linux: real desktop windows without a bundled browser",
                .body  = "When you compile for Linux, Ignite UI talks directly to Wayland and Vulkan. Your app opens a real desktop window, automatically picks up your system's fonts and display scaling, respects fractional HiDPI monitors, and idles without holding onto discrete GPU memory. A full stripped starter app comes in at " IUI_BENCH_HELLO_LINUX_STR ".",
            },
            {
                .num   = "03",
                .title = "WebAssembly: compiled straight by Clang with zero bundler",
                .body  = "When you compile for the web, `clang` builds your exact same C files straight into a standalone `.wasm` module—no Emscripten toolchain and no JavaScript bundler. In the browser, the tiny host script renders on WebGPU when available and falls back to WebGL2 automatically, with touch momentum scrolling and mobile keyboards wired up for free (" IUI_BENCH_HELLO_WASM_BR_FULL_STR " for Hello, " IUI_BENCH_CORE_WASM_PAIR_STR " for core).",
            },
            {
                .num   = "04",
                .title = "Deploy web builds as three plain static files",
                .body  = "Publishing to GitHub Pages, Cloudflare Pages, or any static bucket means uploading just `index.html`, `ignite_host.js`, and your `.wasm` file. Because all asset URLs are relative, hosting under a subpath like `/my-app/#/docs` works with zero server configuration.",
            },
        },
        .gotcha_title = "Keep platform I/O at the edges, never inside shared UI views",
        .gotcha_body  = "If your app reads Linux `/proc` files on desktop or calls browser `fetch()` on the web, put that I/O in a small adapter file and post results back with `iui_async_post()`. Putting `<unistd.h>` or `<vulkan/vulkan.h>` straight into shared view files breaks WebAssembly compilation and gets flagged immediately by `igni lint`.",
    },

    /* 12: igni-cli */
    {
        .chapter_num   = "13",
        .sidebar_label = "13. igni CLI & Agents",
        .shell_cmd     = "igni workbench --module build/flagship_site_mod.so --ctl-sock /tmp/app.sock",
        .shell_desc    = "Launch a shared live hot-reload window controllable by both humans and igni ctl.",
        .steps_heading = "One Fast Binary for Humans & AI Coding Agents",
        .step_count    = 5u,
        .steps = {
            {
                .num   = "01",
                .title = "All " IUI_BENCH_TOOL_COUNT_STR " developer tools inside one " IUI_BENCH_IGNI_MUSL_STR " binary",
                .body  = "`bin/igni` (and its zero-dependency static `musl` twin for CI) replaces a whole shelf of slow scripts: `init`, `lint` (" IUI_BENCH_LINT_MS_STR "), `verify` (" IUI_BENCH_VERIFY_FAST_S_STR "), `audit`, `ctl`, `workbench`, `doc` (" IUI_BENCH_DOC_MS_STR "), `schema` (" IUI_BENCH_SCHEMA_MS_STR "), `doctor`, and `learn`.",
            },
            {
                .num       = "02",
                .title     = "Hot-reload compiled C11 views in milliseconds",
                .body      = "Export an `iui_workbench_module_t` from your view and run `igni workbench --watch`. Saving a `.c` file recompiles and reloads the live scene in milliseconds while keeping your active route, theme preset, and state intact.",
                .shell_cmd = "igni workbench --module build/app_mod.so --watch src/ --ctl-sock /tmp/app.sock",
            },
            {
                .num       = "03",
                .title     = "Test real human interactions with igni ctl",
                .body      = "Drive any headless binary or live window like Playwright—without booting a browser. Inspect visible locators, verify real hover delays with `wait`, drag sliders, check cursors and clipboard, run `assert-audit`, and capture node or full-page screenshots.",
                .shell_cmd = "igni ctl run --bin ./bin/app --cmd 'assert-audit; drag-label \"Volume\" 0.2 0.8'",
            },
            {
                .num   = "04",
                .title = "Review live screens with inline pinned comments",
                .body  = "Drop Figma-style review pins directly onto any element inside `igni workbench`—capturing its exact route, node label, and bounding rectangle. Teammates or coding agents list open pins with `igni ctl comments --open`, hot-reload fixes, and close threads with `comment-resolve`.",
            },
            {
                .num       = "05",
                .title     = "Query API docs, schema & craft skills from the terminal",
                .body      = "Both humans and AI agents can run `igni doc show iui_scope_alloc`, `igni doc api`, or `igni schema --compact` in under 2 ms instead of grepping headers. Run `igni doctor --check-drift` in CI to catch any stale doc or header drift automatically, and inspect causal updates with `iui_trace_set_enabled()`.",
                .shell_cmd = "igni doc show iui_scope_alloc && igni doctor --check-drift",
            },
        },
        .gotcha_title = "Static screenshots alone never prove interactive polish",
        .gotcha_body  = "A screen can pass static overflow and contrast checks while still dropping clicks, popping tooltips too early, or flickering during scroll. Combine `igni verify` (responsive matrix) with `igni audit --explore` and targeted `igni ctl run` interaction checks before shipping.",
    },

    /* 13: api — Central Auto-Generated Searchable API Reference */
    {
        .chapter_num   = "API",
        .sidebar_label = "API Reference",
        .shell_cmd     = "igni doc show iui_scope_alloc",
        .shell_desc    = "Query any auto-generated C11 API symbol, signature, and parameter list from your terminal in <2 ms.",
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

#endif /* SITE_NAV_COUNT */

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
