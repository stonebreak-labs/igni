#ifndef IGNITE_FLAGSHIP_SITE_DOCS_DATA_H
#define IGNITE_FLAGSHIP_SITE_DOCS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#undef SITE_DOC_COUNT
#define SITE_DOC_COUNT 13u

/* ==================== 13-Chapter Reactive UI & Ignite UI Crash Course ==================== */

static const site_doc_page_t g_site_docs[SITE_DOC_COUNT] = {
    /* 00: quick-start */
    {
        .slug         = "quick-start",
        .section      = "Getting Started",
        .title        = "Quick Start & Your First App",
        .subtitle     = "Go from an empty directory to a live reactive app that runs natively on Linux and in any browser from the same plain C11 file.",
        .badge        = "Ch. 01",
        .lead         = "Every Ignite UI program starts from one simple rule: you describe your screen once inside on_mount(), wire data into reactive signals, and let the engine update only the tiny pieces that change. There is no templating language, no code generator, and no hidden runtime—just standard C11 compiling straight to native machine code or WebAssembly.",
        .body_a       = "By the end of this chapter you will scaffold a project with igni init, read a complete 35-line app line by line, hot-reload edits in milliseconds with igni workbench, and compile that exact same source file to WebAssembly.",
        .heading_b    = "Complete 35-Line Reactive App",
        .body_b       = "Notice that this file never includes Wayland, Vulkan, or browser headers. iui_app_run() wires the right backend for your build target automatically.",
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
        .subtitle     = "How fine-grained reactive UI actually works under the hood—and why skipping tree rebuilds makes interfaces simpler and faster.",
        .badge        = "Ch. 02",
        .lead         = "Most UI bugs and frame drops come from one question: when a single number changes, how much of your program runs again? Understanding the answer unlocks not just Ignite UI, but every modern reactive framework from SolidJS to native GPU toolkits.",
        .body_a       = "Instead of re-running your view functions every frame or diffing a virtual tree to guess what changed, Ignite UI builds your widget tree once and draws direct wires from each piece of data to the exact text, color, or branch that depends on it.",
        .heading_b    = "Tracing a Single Click End to End",
        .body_b       = "Compare the two buttons below: toggling the highlight only repaints one card, while toggling an extra line marks layout dirty on just its parent chain.",
        .code_title   = "mental_model/trace_click.c",
        .code_snippet =
            "typedef struct {\n"
            "    iui_sig_f32_t  opacity;    /* Paint-only: 0 layout passes */\n"
            "    iui_sig_bool_t show_note;  /* Structural: swaps an owned scope */\n"
            "} card_state_t;\n"
            "\n"
            "static void on_dim(iui_ev_t *ev, void *ud) {\n"
            "    card_state_t *s = (card_state_t *)ud;\n"
            "    /* Writes 1 float -> flags IUI_DIRTY_PAINT on 1 node -> skips layout! */\n"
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
        .demo_caption = "Compare toggling a tint/opacity change (0 layout passes) against adding or removing a real row (+1 layout pass).",
    },

    /* 02: architecture */
    {
        .slug         = "architecture",
        .section      = "Core Engine",
        .title        = "Nodes, Handles & Scopes",
        .subtitle     = "Why Ignite UI stores widgets in flat arrays addressed by safe 32-bit handles instead of scattered heap pointers.",
        .badge        = "Ch. 03",
        .lead         = "Traditional C and C++ toolkits allocate every widget separately on the heap and connect them with raw pointers. That turns every frame into pointer chasing and makes use-after-free bugs easy to trigger whenever a dialog closes while a callback is still in flight.",
        .body_a       = "Ignite UI replaces raw widget pointers with two simple ideas: flat contiguous arrays split by execution phase, and 32-bit generational handles owned by reactive scopes.",
        .heading_b    = "Automatic Scope Teardown in Practice",
        .body_b       = "Push a scope before mounting a temporary view, allocate its state with iui_scope_alloc(), and dispose the scope in one call—nodes, signals, effects, timers, and listeners vanish together.",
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
        .demo_caption = "Mount and immediately dispose a 24-node child scope. Watch alive pool counts snap straight back to baseline with zero leaks.",
    },

    /* 03: signals */
    {
        .slug         = "signals",
        .section      = "Core Engine",
        .title        = "Signals, Memos & Effects",
        .subtitle     = "Build a reactive dependency graph in plain C11 that tracks reads automatically and flushes without diamond glitches.",
        .badge        = "Ch. 04",
        .lead         = "A signal is a small reactive box holding one value—a bool, int32, float, string, or color. Whenever a memo or effect reads a signal, Ignite UI quietly records that dependency on an internal observer stack, so you never wire manual subscribe/unsubscribe boilerplate by hand.",
        .body_a       = "When you write a new value, Ignite UI walks only the downstream memos and node bindings that actually read that signal, evaluating them in topological order so derived values never see half-updated state.",
        .heading_b    = "Typed Signals, Derived Memos & Batching",
        .body_b       = "C11 _Generic macros let iui_get() and iui_set() enforce exact types at compile time, while IUI_BATCH coalesces multiple writes into a single flush.",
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
        .lead         = "Because on_mount() only runs once, a plain C if-statement or for-loop only decides what is on screen at startup. To add, remove, or reorder widgets when signals change later, Ignite UI gives you four declarative control-flow primitives—each backed by its own automatic scope.",
        .body_a       = "Pick the lightest tool for the job: IUI_SHOW for booleans, IUI_SWITCH for tabs and routes, keyed IUI_FOR for dynamic lists, and IUI_VLIST when your dataset reaches thousands of rows.",
        .heading_b    = "Combining IUI_SHOW, IUI_SWITCH, IUI_FOR & IUI_VLIST",
        .body_b       = "Every branch and every list row owns its own iui_scope_t. When an item leaves the screen, its timers, signals, and listeners disappear automatically.",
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
        .lead         = "Good layout is constraint solving, not guessing pixel coordinates. Ignite UI ships its own Flexbox, multi-line Flex-Wrap, and CSS Grid solver with built-in rem scaling—so you write one responsive layout and let the engine adapt it across every window width and font size.",
        .body_a       = "Every node caches its last measurement for a given available width, height, and font scale. Editing a leaf inside a 100,000-node tree re-measures only its ancestor chain (" IUI_BENCH_SUBTREE_VISITS_STR " nodes in " IUI_BENCH_SUBTREE_MS_STR ") while clean subtrees return immediately.",
        .heading_b    = "Responsive Grid + Declarative Breakpoint Stacking",
        .body_b       = "Combine auto-fit CSS Grid tracks with .stack_below_bp and .show_from_bp so narrow screens stack naturally without manual resize math.",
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
        .subtitle     = "Semantic color tokens, frosted glass, 2D vectors, custom fragment shaders, and automatic scaling for low-power GPUs.",
        .badge        = "Ch. 07",
        .lead         = "Both native Linux Vulkan and browser WebGPU/WebGL2 draw from the exact same primitive stream. Colors blend in linear light so edges never turn muddy, text uses grayscale 4-phase positioning to avoid colored fringes on OLED displays, and themes switch atomically between frames.",
        .body_a       = "When you want visual depth beyond cards and icons, drop in frosted glass (.backdrop_blur), analytical drop shadows (.elev), pure-C11 2D vector paths, or your own fragment shader via IUI_SHADER_CANVAS.",
        .heading_b    = "Frosted Surface + Custom GPU Shader Canvas",
        .body_b       = "Register one shader with SPIR-V, WGSL, and GLSL ES 3.00 sources, then push custom float uniforms via the canvas params helper with 0 layout passes.",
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
        .subtitle     = "Growable UTF-8 gap-buffer documents, form inputs, copyable code blocks, clipboard integration, and mobile virtual keyboards.",
        .badge        = "Ch. 08",
        .lead         = "Text editing is where toy UI libraries fall apart—fixed 4 KB buffers, broken UTF-8 cursor math, missing undo history, or unreadable selection highlights. Ignite UI builds a real UTF-8 gap-buffer document engine (iui_doc_t) directly into core so single-line inputs and multi-megabyte code editors share the same reliable foundation.",
        .body_a       = "Every document tracks an incremental line index, word/line selection, coalesced undo/redo, IME composition preedit, and system clipboard—plus built-in C11, JSON, and Shell syntax highlighters.",
        .heading_b    = "Forms, Live Editors & Copyable Snippets",
        .body_b       = "Bind IUI_TEXTFIELD directly to a string signal for forms, use IUI_CODE_EDITOR on a shared iui_doc_t for multi-line editing, and use IUI_CODE_BLOCK for read-only copyable snippets.",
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
        .demo_caption = "Type directly in the editor, drag to select text, and test Undo, Redo, and Copy against live iui_doc_t metrics.",
    },

    /* 08: components */
    {
        .slug         = "components",
        .section      = "Building Real Apps",
        .title        = "Components, Events & Overlays",
        .subtitle     = "How events flow through the scene graph, picking from " IUI_BENCH_COMPONENT_COUNT_STR " built-in widgets, and wiring lazy per-window overlays.",
        .badge        = "Ch. 09",
        .lead         = "All " IUI_BENCH_COMPONENT_COUNT_STR " built-in components are just regular mount-once functions built on the same nodes, signals, and scopes you already know. Nothing is privileged or magical—you can attach listeners to any node, inspect how events bubble, and compose custom widgets using the exact same primitives.",
        .body_a       = "Pointer and keyboard events hit-test live screen geometry, travel down from the root during Capture, fire on the Target, and Bubble back up until a handler sets ev->stop_propagation = true.",
        .heading_b    = "Combining Controls, Event Listeners & Lazy Overlays",
        .body_b       = "Fetch per-window toasts, tooltips, menus, and palettes lazily via iui_win_*()—zero setup structs and zero manual cleanup when the window closes.",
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
        .subtitle     = "Keep URLs, native Back/Forward history, keyboard focus, and the Command Palette in sync across Linux and WebAssembly.",
        .badge        = "Ch. 10",
        .lead         = "Multi-screen apps feel broken when the browser Back button leaves the page, mouse side buttons do nothing on desktop, or switching views leaks old background timers. Ignite UI solves routing with one reactive signal, a 64-entry route history stack, and scope-owned views.",
        .body_a       = "Pair IUI_SWITCH on your route signal with iui_ctx_history_push() and iui_win_set_route(). On Linux, Alt+Left/Right and mouse side buttons step cleanly through history; in the browser, the exact same calls synchronize window.location.hash and document.title.",
        .heading_b    = "Synchronized Native & Browser Route History",
        .body_b       = "Push routes during user navigation, bind Back/Forward buttons to the reactive history signals, and index screens into the built-in Ctrl+K Command Palette.",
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
        .demo_caption = "Push sample routes and step Back / Forward—buttons stay reactively synced with iui_history_t.",
    },

    /* 10: wcag */
    {
        .slug         = "wcag",
        .section      = "Quality & Tooling",
        .title        = "Accessibility & Mechanical Auditing",
        .subtitle     = "What Ignite UI's " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in runtime checks catch automatically—and what still needs real human testing.",
        .badge        = "Ch. 11",
        .lead         = "Accessibility fails when teams treat it as a manual checklist right before launch. Ignite UI maintains a persistent accessibility tree on every node and ships " IUI_BENCH_AUDIT_RULE_COUNT_STR " mechanical checks inside core that inspect real computed geometry, text wrapping, focus rings, and linearized contrast on every run.",
        .body_a       = "Just as importantly, we are honest about the boundary: mechanical checks prove contrast, spacing, clipping, overlap, hit targets, and keyboard reachability, while human testing is still essential for wording clarity and screen-reader ergonomics.",
        .heading_b    = "Running the Runtime Auditor in C11",
        .body_b       = "Call iui_audit_window() directly inside unit tests or let igni verify and igni audit --explore run it across viewports, font sizes, and themes automatically.",
        .code_title   = "a11y/contrast_audit.c",
        .code_snippet =
            "/* 1. Compute exact IEC 61966-2-1 contrast ratio between any two colors */\n"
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

    /* 11: backends */
    {
        .slug         = "backends",
        .section      = "Quality & Tooling",
        .title        = "Native Linux & WebAssembly Deployment",
        .subtitle     = "Compile one pure C11 app into a tiny Wayland + Vulkan binary and a zero-bundler static WebAssembly bundle.",
        .badge        = "Ch. 12",
        .lead         = "Core files in include/igniteui/core/ and src/core/ contain zero OS, POSIX, windowing, font, or graphics headers. Everything platform-specific sits behind one small function table (iui_backend_vtable_t), so the exact same C11 source builds cleanly for desktop Linux, static musl CI binaries, and freestanding WebAssembly.",
        .body_a       = "There is no Electron shell, no Emscripten glue layer, and no JavaScript bundler. Native production binaries compile with LTO and dead-code stripping (" IUI_BENCH_HELLO_LINUX_STR " for Hello), and browser builds drop straight onto any static host (" IUI_BENCH_HELLO_WASM_BR_FULL_STR ").",
        .heading_b    = "Multi-Target Production Build Commands",
        .body_b       = "Build stripped native Linux binaries, freestanding WebAssembly bundles, or zero-dependency static musl tools straight from make.",
        .code_title   = "deploy/multi_target.sh",
        .code_snippet =
            "# 1. Production stripped Native Linux binaries (Wayland + Vulkan, LTO + gc-sections)\n"
            "make -j release\n"
            "ls -lh bin/release/\n"
            "\n"
            "# 2. Freestanding WebAssembly (clang --target=wasm32 -nostdlib + wasm-ld)\n"
            "make -j wasm\n"
            "ls -lh site/*.wasm\n"
            "\n"
            "# 3. Deploy static web bundle (just copy index.html, ignite_host.js & *.wasm)\n"
            "# Uses relative URLs so subpaths like /ignite-ui/#/docs/quick-start work anywhere.\n"
            "python3 -m http.server 8080 --directory site  # or push site/ to GitHub Pages",
        .demo_title   = "Build Targets & Measured Footprints",
        .demo_caption = "Live numbers pulled directly from site_benchmarks_data.h across Native Linux, WebAssembly, and static musl.",
    },

    /* 12: igni-cli */
    {
        .slug         = "igni-cli",
        .section      = "Quality & Tooling",
        .title        = "The igni CLI, Workbench & AI Agent Workflow",
        .subtitle     = "One " IUI_BENCH_IGNI_MUSL_STR " compiled C11 tool for scaffolding, linting, visual testing, live .so hot-reload, and inline design reviews.",
        .badge        = "Ch. 13",
        .lead         = "Fast tooling changes how you build UI. Instead of chaining Node, Python, Playwright, ESLint, and Storybook, Ignite UI ships all " IUI_BENCH_TOOL_COUNT_STR " developer tools inside one compiled pure-C11 executable: bin/igni (and its zero-dependency " IUI_BENCH_IGNI_MUSL_STR " static musl twin for CI).",
        .body_a       = "Every subcommand speaks clean JSON, finishes in milliseconds, and shares the exact same live-window protocol—so a human designer clicking in igni workbench and an AI coding agent driving igni ctl can collaborate on the very same window.",
        .heading_b    = "End-to-End Hot-Reload & Inline Review Loop",
        .body_b       = "Run headless Playwright-grade checks in one command, or connect igni ctl to a live hot-reload workbench window to inspect, read pinned review comments, reload, and resolve threads.",
        .code_title   = "tools/agent_workbench_loop.sh",
        .code_snippet =
            "# 1. One-command headless Playwright-grade interaction & audit check\n"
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
            "# 3. Read Figma-style inline review pins dropped by a human, fix code, reload & resolve\n"
            "igni ctl --sock /tmp/app.sock comments --open\n"
            "make flagship-mod && igni ctl --sock /tmp/app.sock reload\n"
            "igni ctl --sock /tmp/app.sock comment-resolve 1 \"Aligned card padding & verified 0 audit issues\"",
        .demo_title   = "Try It Live: igni Workflow & Speed Explorer",
        .demo_caption = "Switch between the four core igni workflows to inspect ready-to-copy commands and live local timings.",
    },
};

static const site_doc_page_t *site_get_doc_page(uint32_t idx) {
    if (idx >= SITE_DOC_COUNT) idx = 0u;
    return &g_site_docs[idx];
}

/* ==================== Rich Step-by-Step Handbook Metadata (Flagship Site Only) ====================
 * Guarded by SITE_NAV_COUNT (defined in site_state.h, omitted by standalone tools/ignite_ui_doc.c)
 * so tools/ compiles with zero -Wunused-const-variable warnings while sharing g_site_docs[].
 */
#ifdef SITE_NAV_COUNT

#define SITE_DOC_MAX_STEPS 5u

typedef struct {
    const char *num;
    const char *title;
    const char *body;
    const char *snippet;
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
        .steps_heading = "Four Steps From Zero to Running Everywhere",
        .step_count    = 4u,
        .steps = {
            {
                .num     = "01",
                .title   = "Scaffold and build in one command",
                .body    = "Run igni init to generate a clean starter folder with one main.c and a plain Makefile—no package manager, no node_modules, and no hidden build script. Running make builds a native Linux binary directly against libigniteui.",
                .snippet = "igni init hello my_app && make -C my_app && ./my_app/my_app",
            },
            {
                .num     = "02",
                .title   = "Mount your layout once inside on_mount()",
                .body    = "Inside on_mount(), allocate your app struct with iui_scope_alloc(), create typed signals (iui_tsig_i32, iui_tsig_f32), and declare widgets inside IUI_MOUNT(). Those widgets stay alive in flat pools; user clicks update only the bound signals.",
                .snippet = "app_t *a = (app_t *)iui_scope_alloc(ctx, sizeof(app_t));",
            },
            {
                .num     = "03",
                .title   = "Turn on millisecond hot-reload with igni workbench",
                .body    = "For rapid visual iteration, build your view as a shared .so module and open it in igni workbench with --watch. Saving a .c file recompiles and reloads the live window in milliseconds while keeping your active route and state.",
                .snippet = "igni workbench --module build/my_app_mod.so --watch src/",
            },
            {
                .num     = "04",
                .title   = "Compile to WebAssembly and verify mechanically",
                .body    = "The exact same main.c compiles to freestanding WebAssembly (WebGPU + WebGL2 fallback) with zero #ifdef __wasm__ in your view code. Before shipping, run igni lint and igni verify to catch layout overflows or contrast drops automatically.",
                .snippet = "igni lint src/main.c && igni verify --bin ./my_app/my_app",
            },
        },
        .gotcha_title = "Never store app state on main()'s stack",
        .gotcha_body  = "On native Linux, iui_app_run() blocks until the window closes so a stack variable in main() looks like it works. In WebAssembly, iui_app_run() registers callbacks and returns immediately to the browser event loop, destroying main()'s stack frame. Always allocate per-window state with iui_scope_alloc() inside on_mount().",
    },

    /* 01: mental-model */
    {
        .chapter_num   = "02",
        .sidebar_label = "02. Mental Model",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "How Reactive UI Actually Works",
        .step_count    = 4u,
        .steps = {
            {
                .num     = "01",
                .title   = "Three ways UI engines handle change",
                .body    = "Immediate-mode engines rebuild every widget every frame (great for game debug overlays, wasteful for idle desktop apps). Virtual DOM frameworks re-run component functions and diff two trees to guess what changed. Fine-grained retained frameworks—like SolidJS and Ignite UI—build the tree once and connect each signal straight to the node that reads it.",
                .snippet = "Immediate: rebuild 100%  |  VDOM: re-run + diff  |  Signals: touch 1 node",
            },
            {
                .num     = "02",
                .title   = "Trace what happens on one button click",
                .body    = "1) The OS delivers a pointer click. 2) Hit-testing finds the button's live rectangle. 3) Your on_click callback calls iui_set(ctx, s->clicks, n + 1). 4) The signal wakes only the memo and text node subscribed to it. 5) The rest of the screen—and your on_mount() function—never runs again.",
                .snippet = "Click -> hit-test -> iui_set() -> 1 memo -> 1 node repaints",
            },
            {
                .num     = "03",
                .title   = "Separate appearance changes from geometry changes",
                .body    = "Changing a color, hover tint, opacity, progress fill, slider thumb, or even switching Dark to Light theme never changes any box's size. Ignite UI marks only IUI_DIRTY_PAINT on those nodes and skips the layout solver entirely (0 layout passes, " IUI_BENCH_PAINT_NS_STR " per update).",
                .snippet = "Paint-only (color/opacity/theme): 0 layout  |  Structural (add row): dirty subtree only",
            },
            {
                .num     = "04",
                .title   = "Sleep at 0% CPU when nothing is moving",
                .body    = "Because there is no 60 FPS polling loop redrawing static screens, an idle Ignite UI window blocks inside the OS event loop at 0% CPU and submits zero GPU frames until the next pointer move, keypress, timer, or async message arrives.",
                .snippet = "Idle window = 0% CPU, 0 GPU frames, instant wake on next input",
            },
        },
        .gotcha_title = "Don't call your mount function again to refresh data",
        .gotcha_body  = "If you are used to React or immediate-mode UI, your instinct will be to call mount_card() inside on_click() to show a new number. Calling mount twice appends a second copy of the card! Instead, put changing values into signals and bind them once during on_mount().",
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
                .num     = "01",
                .title   = "Why raw widget pointers break complex UIs",
                .body    = "In classic object-oriented UI toolkits, every widget is a separate malloc() referenced by raw pointers. Close a tab while an async callback or timer still holds a pointer to a child label, and the next tick corrupts memory or crashes with a segfault.",
                .snippet = "Raw pointer after close -> use-after-free crash",
            },
            {
                .num     = "02",
                .title   = "How 32-bit generational handles stop use-after-free",
                .body    = "Every iui_node_t, iui_sig_t, iui_scope_t, and iui_doc_t is a 32-bit integer: 20 bits index a growable flat array (up to 1M slots) and 12 bits store a generation counter. Freeing a slot bumps its generation, so any stale handle fails an O(1) equality check and safely does nothing.",
                .snippet = "[ 20-bit slot index | 12-bit generation ]  ->  iui_node_is_alive(ctx, h)",
            },
            {
                .num     = "03",
                .title   = "Keep hot data packed in flat phase arrays",
                .body    = "Tree links, hot layout inputs, computed boxes, visual styles, and cold accessibility metadata live in separate contiguous arrays. The layout solver and renderer stream straight through cache lines instead of chasing pointers—mounting 100,000 nodes takes " IUI_BENCH_MOUNT_MS_STR " (" IUI_BENCH_MOUNT_BYTES_NODE_STR "/node).",
                .snippet = "100k nodes: " IUI_BENCH_MOUNT_MS_STR " mount | " IUI_BENCH_MOUNT_RAM_STR " RAM | " IUI_BENCH_TEARDOWN_MS_STR " full teardown",
            },
            {
                .num     = "04",
                .title   = "Let scopes own every resource created inside them",
                .body    = "Every node, signal, memo, effect, timer, event listener, and iui_scope_alloc() block attaches to the active iui_scope_t. When a view unmounts, iui_scope_dispose() cancels listeners first, runs LIFO cleanup callbacks, frees memory, and bumps generations in one deterministic pass.",
                .snippet = "iui_scope_dispose(ctx, sc) -> cancels listeners -> runs on_cleanup -> frees nodes & state",
            },
        },
        .gotcha_title = "Allocate callback state inside the same scope as its widget",
        .gotcha_body  = "Stale node handles safely no-op, but a raw C pointer passed in ud will dangle if the scope that allocated it already disposed while a timer in an outer scope is still running. Allocate state with iui_scope_alloc() inside the exact scope that creates the widget and timer so they always live and die together.",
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
                .num     = "01",
                .title   = "Create compile-time typed signals with iui_tsig_*",
                .body    = "Use iui_tsig_bool, iui_tsig_i32, iui_tsig_f32, iui_tsig_str, or iui_tsig_rgba so C11 _Generic iui_get(ctx, s) and iui_set(ctx, s, val) catch type mistakes at compile time. Pass s.sig whenever a widget spec accepts a generic iui_sig_t handle.",
                .snippet = "iui_sig_i32_t n = iui_tsig_i32(ctx, 1);  iui_set(ctx, n, iui_get(ctx, n) + 1);",
            },
            {
                .num     = "02",
                .title   = "Compute derived values with memos (zero diamond glitches)",
                .body    = "Suppose signal A feeds both B and C, and memo D reads B and C. Naive event systems run D twice—once with the new B and stale C (a diamond glitch). Ignite UI marks the graph in topological order so B and C finish before D evaluates once (" IUI_BENCH_DIAMOND_NS_STR "), and equality checks skip work if the output didn't change.",
                .snippet = "A -> (B, C) -> D evaluates ONCE with consistent inputs (" IUI_BENCH_DIAMOND_NS_STR ")",
            },
            {
                .num     = "03",
                .title   = "Group multi-signal writes with IUI_BATCH",
                .body    = "When a single action updates two or more signals—like changing both a route and a filter—wrap those writes in IUI_BATCH(ctx) { ... }. Downstream memos and effects wait until the closing brace and flush once.",
                .snippet = "IUI_BATCH(ctx) { iui_set(ctx, s->a, 10); iui_set(ctx, s->b, 20); }",
            },
            {
                .num     = "04",
                .title   = "Prefer direct paint-only bindings over full effects",
                .body    = "Wire signals directly onto specs (.bg_sig, .fg_sig, .opacity_sig, .disabled_sig, .tone_sig) or IUI_TEXT_BIND with .fixed_box = true. Those updates repaint the node without touching layout (" IUI_BENCH_PAINT_NS_STR "). If an effect needs to inspect a signal without subscribing to it, wrap that read in IUI_UNTRACK(ctx).",
                .snippet = "IUI_TEXT_BIND(s->fps.sig, &(iui_text_t){ .fixed_box = true }); /* 0 layout */",
            },
        },
        .gotcha_title = "Avoid self-triggering effects and unintentional layout churn",
        .gotcha_body  = "Writing to a signal inside an effect that also reads that same signal creates a feedback loop unless guarded by equality or IUI_UNTRACK(ctx). Also remember: IUI_TEXT_BIND without .fixed_box = true re-measures layout whenever the string changes—add .fixed_box = true on live counters and timers whose box size stays stable.",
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
                .num     = "01",
                .title   = "Toggle optional UI cleanly with IUI_SHOW",
                .body    = "Pass a boolean signal plus a mount_then (and optional mount_else) callback to IUI_SHOW. Nothing mounts when false; when the signal flips true, Ignite UI creates a fresh child scope and mounts the branch. Flipping back false disposes that scope in one step.",
                .snippet = "IUI_SHOW(s->drawer_open.sig, mount_drawer_body, NULL, s);",
            },
            {
                .num     = "02",
                .title   = "Route tabs and pages with IUI_SWITCH & IUI_REACTIVE_SLOT",
                .body    = "Use IUI_SWITCH with IUI_MATCH branches for tabs, wizards, and page routers—the outgoing screen's timers and listeners clean up automatically. When a small section genuinely needs to rebuild whenever a filter signal changes, wrap it in IUI_REACTIVE_SLOT.",
                .snippet = "IUI_SWITCH(app->route_sig) { IUI_MATCH(0, mount_home, app); IUI_MATCH(1, mount_docs, app); }",
            },
            {
                .num     = "03",
                .title   = "Keep row state intact with 64-bit keyed IUI_FOR",
                .body    = "Give IUI_FOR a count callback, a stable uint64_t key callback, and a row mounter. When you insert, delete, or sort items, Ignite UI reuses existing mounted rows by key—moving them in place without recreating widgets or dropping keyboard focus.",
                .snippet = "IUI_FOR(s->rows_sig, get_count, get_stable_id, mount_row, s);",
            },
            {
                .num     = "04",
                .title   = "Virtualize huge datasets with IUI_VLIST",
                .body    = "Mounting 100,000 rows up front wastes memory when only ~25 fit on screen. IUI_VLIST mounts only the visible viewport slice plus a small overscan buffer (" IUI_BENCH_VSCROLL_MOUNTED_STR " live rows, " IUI_BENCH_VSCROLL_US_STR " per scroll frame), scaling cleanly from 500 to 1,000,000 items.",
                .snippet = "100,000 rows -> ~" IUI_BENCH_VSCROLL_MOUNTED_STR " mounted nodes -> " IUI_BENCH_VSCROLL_US_STR " scroll cost",
            },
        },
        .gotcha_title = "Never return the array index as your IUI_FOR key",
        .gotcha_body  = "If key_fn returns idx (0, 1, 2) and you delete the first item, every remaining item shifts index and inherits the wrong row's widgets and focus. Always return a stable 64-bit ID stored on each record (like item->id or an FNV-1a hash from iui_hash_str()).",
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
                .num     = "01",
                .title   = "Express every dimension in rem, percent, or grow",
                .body    = "Users change system font sizes and zoom up to 200%. Sizing containers, gaps, and padding with iui_rem(), iui_pad_rem(), iui_pct(), and iui_grow() keeps proportions balanced at every zoom level. Reserve iui_px() strictly for thin hairlines (<= 6px).",
                .snippet = ".pad = iui_pad_xy_rem(1.0f, 0.75f), .gap = iui_rem(0.6f), .w = iui_pct(100.0f)",
            },
            {
                .num     = "02",
                .title   = "Use Flexbox for strips and CSS Grid for cards",
                .body    = "IUI_ROW and IUI_COL handle toolbars, headers, and vertical flows—add .wrap = true on button rows so actions wrap neatly instead of overflowing narrow windows. For multi-column dashboards and galleries, IUI_GRID supports px, rem, fr, minmax(), and repeat(auto-fit, ...).",
                .snippet = "IUI_GRID(&(iui_grid_t){ .cols = \"repeat(auto-fit, minmax(14rem, 1fr))\" })",
            },
            {
                .num     = "03",
                .title   = "Attach declarative breakpoint rules right on specs",
                .body    = "Ignite UI defines five rem-based regimes: XS (< 24rem), SM (< 34rem), MD (< 48rem), LG (< 64rem), and XL (>= 64rem). Set .stack_below_bp, .show_from_bp, or .show_until_bp directly on boxes, rows, text, or buttons—hidden nodes leave layout, Tab order, and ARIA automatically.",
                .snippet = ".stack_below_bp = IUI_BELOW_BP(IUI_BP_MD), .show_from_bp = IUI_FROM_BP(IUI_BP_SM)",
            },
            {
                .num     = "04",
                .title   = "Scroll safely and cap line length on wide monitors",
                .body    = "IUI_SCROLL enables .auto_gutter by default so pill scrollbars reserve their own lane and never cover text or buttons. On wide monitors, cap readable prose or forms with .max_w = iui_rem(64.0f) centered inside a full-bleed background.",
                .snippet = "IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true }) { ... }",
            },
        },
        .gotcha_title = "Forgetting .wrap = true causes most narrow-screen failures",
        .gotcha_body  = "A 310px mobile or narrow tiled window only has ~19rem of width. Always set .wrap = true on headings, prose, and multi-button rows—or use .overflow = IUI_TEXT_ELLIPSIS on single-line labels (which automatically wires a hover/focus tooltip only when the string actually clips).",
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
                .num     = "01",
                .title   = "Reference semantic tokens, never hardcoded hex colors",
                .body    = "Pick semantic tokens like SURFACE_BASE, SURFACE_CARD, SURFACE_ELEVATED, FG_PRIMARY, and ACCENT (all prefixed with IUI_TOK_). Switching between Stonebreak Dark, Studio Indigo, Stonebreak Light, and Warm Paper updates every node atomically between frames with 0 layout passes and 0.0000% roundtrip drift.",
                .snippet = "iui_theme_apply_preset(ctx, IUI_PRESET_STONEBREAK_LIGHT); /* 0 layout */",
            },
            {
                .num     = "02",
                .title   = "Layer depth with analytical shadows, frosted blur & vectors",
                .body    = "Drop shadows (.elev = IUI_ELEV_1..3) evaluate in a single shader pass using an exact error-function integral rather than blurring textures. Frosted cards (.backdrop_blur) run pooled Kawase blur passes over live pixels behind them, while iui_path_* tessellates sharp 2D curves and 32 built-in icons.",
                .snippet = ".bg_tok = IUI_TOK_SURFACE_CARD, .elev = IUI_ELEV_2, .backdrop_blur = 18.0f",
            },
            {
                .num     = "03",
                .title   = "Run custom fragment shaders with IUI_SHADER_CANVAS",
                .body    = "Register a custom shader with SPIR-V (Vulkan), WGSL (WebGPU), and GLSL ES 3.00 (WebGL2) behind one shared 512-byte uniform block (rect, clip, time, theme colors, plus 96 app floats). Pass .animate_sig to iui_on_frame() so paused shaders drop cleanly to 0% CPU.",
                .snippet = "iui_shader_canvas_set_params(ctx, node, params, 8u); /* paint-only */",
            },
            {
                .num     = "04",
                .title   = "Adapt automatically with Runtime GPU Tiering",
                .body    = "Backends classify hardware as FULL, LOW_POWER, or SOFTWARE (and watch sustained frame times). On software renderers or struggling iGPUs, Ignite UI gracefully scales back heavy blur passes and ambient backdrops to crisp tonal surfaces while keeping text and interaction snappy.",
                .snippet = "iui_gpu_tier_t tier = iui_ctx_gpu_tier(ctx); /* FULL | LOW_POWER | SOFTWARE */",
            },
        },
        .gotcha_title = "Reserve backdrop blur for floating surfaces, never list rows",
        .gotcha_body  = "Multi-pass frosted blur looks great on sidebars, floating cards, modals, and drawers, but stacking dozens of blurred list rows burns GPU fill-rate on integrated graphics. Also never hardcode dark-only or light-only RGB colors on readable text—always use semantic tokens so all four themes stay legible.",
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
                .num     = "01",
                .title   = "Why a gap buffer keeps typing O(1) in huge files",
                .body    = "Inserting a character into a plain C string shifts every byte after the cursor. A gap buffer keeps a small empty gap right at the caret, so typing simply writes into the gap and shrinks it—handling multi-megabyte UTF-8 documents with an incremental line index and zero 4 KB ceiling.",
                .snippet = "[ text before caret | ...empty gap... | text after caret ]",
            },
            {
                .num     = "02",
                .title   = "Wire single-line forms with IUI_TEXTFIELD",
                .body    = "Pass .value_sig to keep a form input bidirectionally synced with a reactive string signal, and attach .on_submit for Enter-key actions. Mouse drag, double-click word selection, triple-click line selection, and coalesced Undo/Redo come built in.",
                .snippet = "IUI_TEXTFIELD(&(iui_textfield_t){ .value_sig = s->name.sig, .a11y_label = \"Name\" });",
            },
            {
                .num     = "03",
                .title   = "Use syntax-highlighted code blocks, shell bars & editors",
                .body    = "Use IUI_CODE_BLOCK for copyable snippets, IUI_SHELL_CMD for compact one-click terminal commands, and IUI_CODE_EDITOR for full line-numbered editing. C11, JSON, and Shell (\"sh\") highlighters ship built in, and you can register custom language tokenizers at runtime.",
                .snippet = "iui_syntax_register_lang(\"sql\", highlight_sql_line, NULL);",
            },
            {
                .num     = "04",
                .title   = "Clipboard, IME & mobile virtual keyboard parity",
                .body    = "On native Linux, clipboard and IME talk straight to Wayland protocols. In WebAssembly, focusing any text input transparently activates an accessible hidden <textarea> proxy so phone virtual keyboards, autocorrect, and CJK IME composition work naturally without extra app code.",
                .snippet = "iui_clipboard_set(ctx, text, len);  /* Works on Wayland & Browser WASM */",
            },
        },
        .gotcha_title = "Subscribe memos to iui_doc_version_sig() for live counters",
        .gotcha_body  = "Typing inside an editor mutates the iui_doc_t buffer and increments its version signal automatically. Read the document's version signal inside any memo showing word, line, or byte counts so your status bar updates reactively—and destroy standalone docs in iui_on_cleanup() when their view closes.",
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
                .num     = "01",
                .title   = "Understand Capture -> Target -> Bubble event routing",
                .body    = "Every pointer or key event hit-tests the live retained tree (respecting z-index, scroll clips, and inverse transforms). Handlers registered with capture = true run top-down; normal listeners run bottom-up from the clicked leaf until a handler sets ev->stop_propagation = true.",
                .snippet = "iui_node_on(ctx, node, IUI_EV_CLICK, false, on_click, ud); /* scope-owned */",
            },
            {
                .num     = "02",
                .title   = "Choose cleanly from " IUI_BENCH_COMPONENT_COUNT_STR " retained components",
                .body    = "Layer 1 covers buttons, badges, checkboxes, switches, radios, sliders, tabs, segmented pills, selects, progress bars/rings, accordions, code blocks, and shell bars. Layer 2 adds split panes, sortable tables, sparklines, collapsible trees, drag-and-drop lists, custom GPU shader canvases, and 100k virtual lists.",
                .snippet = "Browse all " IUI_BENCH_COMPONENT_COUNT_STR " interactive specimens in #/components or `igni doc list`",
            },
            {
                .num     = "03",
                .title   = "Grab per-window overlays lazily on demand",
                .body    = "Stop plumbing overlay pointers through every struct. Call iui_win_toasts(), iui_win_tooltips(), iui_win_palette(), iui_win_menu(), iui_win_hints(), or iui_win_inspector() anywhere you have (ctx, win). Each service initializes once per window and cleans itself up automatically.",
                .snippet = "iui_toast_push(iui_win_toasts(ctx, win), \"Copied\", IUI_TONE_SUCCESS, 1600u);",
            },
            {
                .num     = "04",
                .title   = "Rely on one strict Escape stack & modal focus traps",
                .body    = "Pressing Escape always dismisses the topmost layer in order: Hints/Palette -> Context Menu -> Modal -> Drawer -> Popover. Modals trap Tab inside the dialog and return keyboard focus to the trigger button when closed.",
                .snippet = "Esc order: Hints/Palette -> Context Menu -> Modal -> Drawer -> Popover",
            },
        },
        .gotcha_title = "Never add tooltips that merely repeat visible button text",
        .gotcha_body  = "Desktop tooltips wait behind a 450 ms hover delay and should reveal genuinely new details—like a keyboard shortcut or full truncated path. Always set .a11y_label on every IUI_ICON_BUTTON so keyboard search, screen readers, and igni lint can identify icon-only controls.",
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
                .num     = "01",
                .title   = "Model your active screen as one integer signal",
                .body    = "Store your top-level route in a single integer signal and mount each screen inside IUI_SWITCH. Switching routes automatically disposes the leaving page's scope—clearing its timers, effects, and listeners—before mounting the destination.",
                .snippet = "IUI_SWITCH(app->route_sig) { IUI_MATCH(ROUTE_HOME, mount_home, app); ... }",
            },
            {
                .num     = "02",
                .title   = "Unify native Back/Forward history with browser URL hashes",
                .body    = "Call iui_ctx_history_push() and iui_win_set_route() on navigation. On Linux, Ignite UI tracks up to 64 history entries wired to Alt+Left/Alt+Right and mouse side buttons (BTN_SIDE and BTN_EXTRA); in WebAssembly, it syncs directly with window.location.hash and document.title.",
                .snippet = "iui_ctx_history_push(ctx, \"#/docs/routing\");  iui_win_set_route(ctx, win, hash, title);",
            },
            {
                .num     = "03",
                .title   = "Keep top bars single-row with IUI_NAV_MENU & roving focus",
                .body    = "IUI_NAV_MENU renders clean horizontal links on desktop and automatically collapses into a responsive hamburger drawer on narrow screens. Tabs, segmented controls, and radio groups use roving tabindex so Left/Right moves inside the bar while Tab jumps straight to page content.",
                .snippet = "Tab -> next control group  |  Left/Right -> move inside Tabs or Segmented",
            },
            {
                .num     = "04",
                .title   = "Wire every page into Ctrl+K Command Palette & Ctrl+J Hints",
                .body    = "Register your routes once on iui_win_palette() with iui_palette_add_cmd(). Users can jump to any screen, toggle themes, or run actions with Ctrl+K—or press Ctrl+J to trigger Vimium-style letter jump hints on every clickable element.",
                .snippet = "Ctrl+K: Command Palette  |  Ctrl+J: Jump Hints  |  Alt+Left/Right: History",
            },
        },
        .gotcha_title = "Don't push a new history entry while replaying Back/Forward",
        .gotcha_body  = "When your on_route callback fires because the user pressed Alt+Left or browser Back, guard your navigation helper with a small bool replaying_history flag. Pushing to the history stack during a Back replay wipes out the Forward stack!",
    },

    /* 10: wcag */
    {
        .chapter_num   = "11",
        .sidebar_label = "11. Accessibility",
        .shell_cmd     = "igni audit --bin ./bin/ignite-ui-site --explore --size 1280x760 --json",
        .shell_desc    = "Run automated stateful click/Tab exploration, 15 WCAG checks, and Dark<->Light pixel-diff verification.",
        .steps_heading = "Mechanical Verification & Honest Boundaries",
        .step_count    = 4u,
        .steps = {
            {
                .num     = "01",
                .title   = "Every widget writes to a persistent accessibility tree",
                .body    = "Roles, labels, descriptions, heading levels, numeric ranges, and states (focused, checked, expanded, disabled) live alongside the scene graph. In WebAssembly, an incremental ARIA bridge mirrors that tree to the browser DOM—verified at 0 axe-core violations across the entire flagship site.",
                .snippet = "iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING); iui_a11y_set_heading_level(ctx, h1, 1u);",
            },
            {
                .num     = "02",
                .title   = "What our " IUI_BENCH_AUDIT_RULE_COUNT_STR " built-in runtime rules verify automatically",
                .body    = "iui_audit_window() checks live computed frames for: text contrast (>= 4.5:1), non-text & focus-ring contrast (>= 3:1), minimum 24x24 px hit targets, missing icon labels, horizontal/vertical overflow, clipped or colliding wrapped text, sibling overlap, obscured focus, heading order, and duplicate labels.",
                .snippet = IUI_BENCH_AUDIT_RULE_COUNT_STR " mechanical checks run natively in C11 on every test & CI pass",
            },
            {
                .num     = "03",
                .title   = "What automated checks still cannot prove",
                .body    = "Be honest about tooling limits: no automated audit can verify whether a label actually makes sense to a human, whether Tab order feels intuitive during a multi-step form, or how a native Linux screen reader announces live regions (AT-SPI2 bridge is planned for M16). Always test keyboard-only flows yourself.",
                .snippet = "Automated: math & geometry  |  Human: clarity, flow & screen-reader feel",
            },
            {
                .num     = "04",
                .title   = "Run lint -> verify -> audit --explore before shipping",
                .body    = "Use igni lint (" IUI_BENCH_LINT_MS_STR ") for static design-system hygiene, igni verify (" IUI_BENCH_VERIFY_FAST_S_STR ") across 5 viewport sizes x 3 font sizes x Dark/Light, and igni audit --explore (" IUI_BENCH_AUDIT_EXPLORE_S_STR ") to click buttons, press Tab, open overlays, and verify 0.0000% theme roundtrip drift.",
                .snippet = "igni lint src/*.c && igni verify --bin ./app && igni audit --bin ./app --explore",
            },
        },
        .gotcha_title = "Always test at 200% font zoom, not just default 14px",
        .gotcha_body  = "Layouts that look crisp at 14px frequently wrap onto extra lines or collide with neighboring buttons at 28px. Pass --wcag-200 to igni verify or test fonts 12, 16, and 20 px—and never use fg_muted for readable text; stick to FG_PRIMARY, FG_SECONDARY, and FG_TERTIARY.",
    },

    /* 11: backends */
    {
        .chapter_num   = "12",
        .sidebar_label = "12. Linux & WASM",
        .shell_cmd     = "make -j release wasm && ls -lh bin/release/ site/*.wasm",
        .shell_desc    = "Build stripped Native Linux binaries and freestanding WebAssembly bundles from the same C11 source.",
        .steps_heading = "One C11 Codebase, Three Lean Targets",
        .step_count    = 4u,
        .steps = {
            {
                .num     = "01",
                .title   = "Strict pure-C11 core isolation behind one vtable",
                .body    = "Everything under include/igniteui/core/ and src/core/ compiles with -std=c11 and zero OS, POSIX, Wayland, Vulkan, font, or image headers. Platform backends implement one small iui_backend_vtable_t (windows, monotonic clock, text metrics, clipboard, and submitting render plans).",
                .snippet = "Core engine (" IUI_BENCH_LOC_FRAMEWORK_SHORT " LOC total): 0 OS headers -> gcc, clang, musl, wasm32",
            },
            {
                .num     = "02",
                .title   = "Native Linux: direct Wayland + Vulkan + system fonts",
                .body    = "Native builds talk directly to Wayland (multi-window xdg_toplevel, escaping xdg_popup, fractional HiDPI, cursor shapes) and Vulkan (4x MSAA linear-light shaders, FreeType + HarfBuzz system fonts, 0 MiB idle dGPU VRAM). Production stripped builds weigh " IUI_BENCH_HELLO_LINUX_STR " for a full starter app.",
                .snippet = "Hello Linux release binary: " IUI_BENCH_HELLO_LINUX_STR " (Wayland + Vulkan + SPIR-V included)",
            },
            {
                .num     = "03",
                .title   = "Freestanding WebAssembly: WebGPU, WebGL2 & mobile touch",
                .body    = "Compiled directly with clang --target=wasm32 -nostdlib and wasm-ld—no Emscripten and no bundler. Runs on WebGPU WGSL with automatic WebGL2 fallback, supports single-finger touch momentum scroll and virtual keyboards, and weighs " IUI_BENCH_HELLO_WASM_BR_FULL_STR " (" IUI_BENCH_CORE_WASM_PAIR_STR " core).",
                .snippet = "clang --target=wasm32 -nostdlib -> " IUI_BENCH_HELLO_WASM_BR_FULL_STR " (0 JS deps)",
            },
            {
                .num     = "04",
                .title   = "Ship static web builds anywhere with relative URLs",
                .body    = "Deploying to GitHub Pages, Cloudflare Pages, or S3 is literally copying index.html, ignite_host.js, and your .wasm binary. Relative asset paths ensure subpath deployments like /my-app/#/docs work with zero server configuration.",
                .snippet = "Static deploy = index.html + ignite_host.js + app.wasm (zero build server)",
            },
        },
        .gotcha_title = "Keep OS headers at the app edge, never in shared UI views",
        .gotcha_body  = "If your app reads Linux /proc files or calls browser fetch(), put that I/O behind a tiny platform adapter with #ifdef __wasm__ outside your UI views. Putting <unistd.h> or <vulkan/vulkan.h> directly in shared view files breaks WebAssembly builds and triggers igni lint.",
    },

    /* 12: igni-cli */
    {
        .chapter_num   = "13",
        .sidebar_label = "13. igni CLI & Agents",
        .shell_cmd     = "igni workbench --module build/flagship_site_mod.so --ctl-sock /tmp/app.sock",
        .shell_desc    = "Launch a shared live hot-reload Wayland window controllable by both humans and igni ctl.",
        .steps_heading = "One Fast Binary for Humans & AI Coding Agents",
        .step_count    = 5u,
        .steps = {
            {
                .num     = "01",
                .title   = "All " IUI_BENCH_TOOL_COUNT_STR " developer tools inside one " IUI_BENCH_IGNI_MUSL_STR " binary",
                .body    = "bin/igni (and its zero-dependency static musl CI twin bin/musl/igni) replaces an entire sprawl of scripts: init, lint (" IUI_BENCH_LINT_MS_STR "), verify (" IUI_BENCH_VERIFY_FAST_S_STR "), audit, ctl, workbench, doc (" IUI_BENCH_DOC_MS_STR "), schema (" IUI_BENCH_SCHEMA_MS_STR "), doctor, and learn.",
                .snippet = "igni {init | lint | verify | audit | ctl | workbench | doc | schema | doctor | learn}",
            },
            {
                .num     = "02",
                .title   = "Hot-reload compiled C11 views in milliseconds",
                .body    = "Build your UI as a shared .so module and run igni workbench with --watch. Every edit compiles and swaps the live scene in milliseconds while preserving your active route, theme preset, and state—zero app restart required.",
                .snippet = "igni workbench --module build/app_mod.so --watch src/ --ctl-sock /tmp/app.sock",
            },
            {
                .num     = "03",
                .title   = "Automate real user journeys with igni ctl",
                .body    = "Drive any headless binary or live window like Playwright—without a browser runtime: inspect visible locators, test real hover delays with wait, drag sliders with drag-label, check routes and clipboard, run assert-audit / assert-cursor / assert-pixel-changed, and capture screenshot-node or seamless screenshot-full PNGs.",
                .snippet = "igni ctl run --bin ./bin/app --cmd 'assert-audit; drag-label \"Volume\" 0.2 0.8'",
            },
            {
                .num     = "04",
                .title   = "Review live screens with Figma-style Inline Comments",
                .body    = "Click the comment button inside igni workbench to drop pinned review notes directly onto any live UI element—capturing its exact route, node label, and bounding rect. Agents or teammates list open pins via igni ctl comments --open, reload fixes, and close threads with igni ctl comment-resolve.",
                .snippet = "igni ctl --sock /tmp/app.sock comments --open  ->  comment-resolve <id> \"Fixed\"",
            },
            {
                .num     = "05",
                .title   = "Query docs, schema & Agent Skills from the terminal",
                .body    = "Both humans and AI coding agents can run igni doc show <topic> or igni schema --compact in under 2 ms instead of grepping headers. Four bundled Agent Skills (ignite-ui-craft, ignite-ui-testing, ignite-ui-components, ignite-ui-backends) encode our layout, accessibility, and verification craft directly.",
                .snippet = "igni doc show signals && igni schema --compact && igni doctor --check-drift",
            },
        },
        .gotcha_title = "Static screenshots alone never prove interactive polish",
        .gotcha_body  = "A screen can pass static overflow and contrast checks while still dropping clicks, showing tooltips without a hover delay, or flickering during scroll. Always combine igni verify (responsive matrix) with igni audit --explore and targeted igni ctl run interaction checks before signing off.",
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
