/* ig-lint-ok: generated data */
#ifndef IGNI_FLAGSHIP_SITE_DOCS_DATA_H
#define IGNI_FLAGSHIP_SITE_DOCS_DATA_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#undef SITE_DOC_COUNT
#define SITE_DOC_COUNT          21u
#define SITE_DOC_HANDBOOK_COUNT 20u
#define SITE_DOC_API_IDX        20u

/* ==================== 20-Chapter Reactive UI Handbook + Auto-Generated API Reference ==================== */

static const site_doc_page_t g_site_docs[SITE_DOC_COUNT] = {
    /* 00: quick-start */
    {
        .slug         = "quick-start",
        .section      = "Getting Started",
        .title        = "Quick Start & Your First App",
        .subtitle     = "Your first reactive UI program—built from one C11 file for native Linux and WebAssembly.",
        .badge        = "Ch. 01",
        .lead         = "Reactive UI starts from one simple rule: describe your interface once, keep changing data in signals, and let the runtime update only what depends on that data. No templates, no code generator, and no tree diffing.",
        .body_a       = "As you read through this handbook, click any highlighted symbol (like `ig_app_run()` or `ig_scope_alloc()`) to inspect its exact C11 signature and parameters inline.",
        .heading_b    = "A Complete Reactive App in 45 Lines",
        .body_b       = "Notice the shape of the program: `on_mount()` allocates state, creates two signals and a derived label, and builds the UI tree once. `APP_MAIN(...)` connects it to Wayland+Vulkan on Linux or WebGPU/WebGL2 on the web.",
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
        .subtitle     = "Reading a screen straight from code indentation—and splitting growing views cleanly.",
        .badge        = "Ch. 02",
        .lead         = "In imperative UI code, you construct widgets, store them in variables, and wire them together with scattered `add_child()` calls. Declarative UI flips that: nesting `{ ... }` blocks mirrors the exact visual tree on screen, so you can read a layout at a glance.",
        .body_a       = "Instead of inventing a separate template language, Igni builds this directly in C11 with named `.field` initializers—giving you clean defaults, compile-time checks, and regular `clangd` autocomplete.",
        .heading_b    = "Nesting Containers & Splitting Views Into Helpers",
        .body_b       = "Notice how `on_mount()` stays short and readable by extracting the bottom strip into `mount_footer()`. Inside any helper function, opening `VIEW(ctx)` lets you write the same nested blocks without passing extra macros around.",
        .code_title   = "short_syntax/mixer_card.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "typedef struct { ig_sig_f32_t gain; ig_sig_bool_t live; } state_t;\n"
            "\n"
            "static void on_reset(ig_ev_t *ev, void *ud) {\n"
            "    state_t *s = (state_t *)ud;\n"
            "    BATCH(ev->ctx) {\n"
            "        ig_set(ev->ctx, s->gain, 0.50f);\n"
            "        ig_set(ev->ctx, s->live, true);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* Plain C helper: open VIEW(ctx) to compose nested UI blocks */\n"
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
            "        CARD(.title = \"Output Mixer\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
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
        .subtitle     = "How fine-grained reactivity differs from immediate mode and virtual DOM diffing.",
        .badge        = "Ch. 03",
        .lead         = "Every UI toolkit answers one question: when state changes, how do pixels catch up? Immediate-mode UIs redraw everything every frame; virtual DOM frameworks re-run components and diff two trees to guess what changed. Fine-grained reactivity takes a third path: mount the tree once, and connect each piece of state straight to the exact property that displays it.",
        .body_a       = "That distinction also separates cheap visual updates from expensive layout work. Changing an opacity, color, or scroll offset never changes box geometry, so the layout solver doesn't even run.",
        .heading_b    = "Paint-Only Updates vs. Structural Changes",
        .body_b       = "Compare the two buttons below. `Dim Card` updates `.opacity_sig` with zero layout passes; `Toggle Note` flips `SHOW`, mounting or tearing down a child scope and re-measuring only its ancestors.",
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
        .subtitle     = "How generational handles and reactive scopes prevent UI use-after-free bugs without a garbage collector.",
        .badge        = "Ch. 04",
        .lead         = "Dynamic UIs constantly create and destroy views—tabs switch, modals close, rows disappear. In classic C/C++ toolkits, widgets live behind raw pointers, so a lingering timer or callback after a panel closes means corruption or a crash.",
        .body_a       = "Reactive systems solve lifetime with ownership trees. In Igni, every widget, signal, timer, and listener belongs to a reactive scope (`ig_scope_t`) and is addressed by a 32-bit generational handle (`ig_node_t`) into flat, cache-friendly arrays.",
        .heading_b    = "What Scopes Do Under the Hood",
        .body_b       = "In day-to-day code, `SHOW`, `SWITCH`, and `MODAL` manage scopes for you. Here is the exact lifecycle they run—including `ig_on_cleanup()` for releasing your own heap buffers or OS handles.",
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
        .subtitle     = "Building a clean reactive dataflow graph: source state, derived memos, batches, and side effects.",
        .badge        = "Ch. 05",
        .lead         = "Good UI state has one golden rule: store the minimal source of truth, and derive everything else. A signal holds one changing source value; a memo computes a derived value from signals and automatically tracks whichever ones it reads—no manual subscribe or unsubscribe lists.",
        .body_a       = "When a source signal changes, memos update in topological order so observers never see half-updated 'diamond' glitches, and unchanged results stop propagation immediately. Pair that with `BATCH` for atomic multi-field writes, `ig_tsig_fmt()` for formatted status strings, and `ig_psig_*()` for saved user preferences.",
        .heading_b    = "Deriving Display State & Batching Writes",
        .body_b       = "In this cart example, `subtotal` and `summary` stay derived automatically from `price` and `qty`. `apply_bundle()` wraps both writes in `BATCH` so downstream memos run once instead of twice.",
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
        .subtitle     = "How mount-once UIs swap branches, reconcile keyed lists, and virtualize 100,000 items.",
        .badge        = "Ch. 06",
        .lead         = "Because `on_mount()` runs only once, a plain C `if` or `for` only decides what appears at startup. To show, swap, or reorder widgets as data changes later, reactive UIs use structural control flow tied to scopes.",
        .body_a       = "Reach for the smallest primitive that fits: `SHOW` for toggles, `SWITCH` for tabs, keyed `FOR` / `FOR_SLICE` for dynamic lists that keep row identity and focus intact across reorders, and `VLIST` or `VGRID` when datasets grow too large to mount all at once.",
        .heading_b    = "Keyed Lists (`FOR`) vs. Virtualized Viewports (`VLIST`)",
        .body_b       = "Notice how their responsibilities differ: `FOR` keeps every item mounted by stable 64-bit key and hands it a reactive `index_sig`, while `VLIST` mounts only the ~" IG_BENCH_VSCROLL_MOUNTED_STR " rows currently visible on screen.",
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

    /* 06: state-management */
    {
        .slug         = "state-management",
        .section      = "Core Engine",
        .title        = "State Management: Single-Source Stores & Wire Sync",
        .subtitle     = "SolidJS-style single-source signals, keyed list stores, derived memos, and lease-guarded daemon sync with zero mirror adapters.",
        .badge        = "Ch. 07",
        .lead         = "Most state bugs in desktop apps do not come from rendering—they come from keeping two copies of the same truth. When you parse a daemon frame into a plain C struct and then write a giant `sync_signals()` function to mirror 50 fields into signals, two controls inevitably drift out of sync, an optimistic click fights the next daemon tick, or a list change tears down the whole view.",
        .body_a       = "Igni solves this the same way SolidJS does: **signals are the state**, not a mirror of it. Write incoming JSON directly into signals with `ig_sig_sync_*()` inside `BATCH(ctx)`, keep keyed collections in `ig_list_store_t` so `FOR_STORE` updates individual row fields without remounting rows, and derive every icon, active highlight, or tone with 1-line `MEMO_*` combinators.",
        .heading_b    = "One Reactive Truth From Socket to Pixel",
        .body_b       = "Notice what is missing below: there is no `app_sync_signals()` adapter, no parallel `bool is_liked` mirror, and no `REACTIVE_SLOT` around the queue. Daemon frames reconcile directly into signals and `ig_list_store_t`, while an `ig_action_t` lease prevents stale ticks from reverting an in-flight click.",
        .code_title   = "state/single_source_store.c",
        .code_snippet =
            "typedef struct { char id_str[24]; char title[64]; bool offline; } track_t;\n"
            "typedef struct {\n"
            "    ig_sig_str_t     active_id, title;\n"
            "    ig_sig_bool_t    liked;\n"
            "    ig_sig_t         like_icon;\n"
            "    ig_list_store_t *queue;\n"
            "    ig_action_t     *act_like;\n"
            "} player_store_t;\n"
            "\n"
            "/* 1. Wire handler: write JSON straight into signals & keyed store (0 mirror struct) */\n"
            "static void on_daemon_frame(ig_ctx_t *ctx, const char *line, size_t len, void *ud) {\n"
            "    player_store_t *s = (player_store_t *)ud;\n"
            "    ig_jval_t root = ig_json_parse(line, len);\n"
            "    if (!ig_json_is_valid(root)) return;\n"
            "    BATCH(ctx) {\n"
            "        if (ig_sig_sync_str(ctx, s->active_id, root, \"track_id\", NULL))\n"
            "            ig_action_clear_lease(ctx, s->act_like); /* track switched -> release lease */\n"
            "        ig_sig_sync_str(ctx,  s->title, root, \"title\", NULL);\n"
            "        ig_sig_sync_bool(ctx, s->liked, root, \"liked\", s->act_like); /* lease-guarded */\n"
            "        ig_jval_t q = ig_json_get(root, \"queue\");\n"
            "        if (ig_json_is_valid(q))\n"
            "            ig_list_store_reconcile_json(ctx, s->queue, q, parse_track, s);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* 2. Mount once: derive icons & per-row bindings declaratively */\n"
            "s->like_icon = MEMO_SELECT_I32(ctx, s->liked, IG_ICON_HEART_FILL, IG_ICON_HEART);\n"
            "ICON_BUTTON(.icon_sig = s->like_icon, .active_sig = s->liked.sig,\n"
            "            .variant = IG_BTN_GHOST, .flat = true, .action = s->act_like,\n"
            "            .a11y_label = \"Toggle favorite\");\n"
            "FOR_STORE(.store = s->queue, .mount_row = mount_queue_row, .ud = s, .gap = rem(0.35f));",
        .demo_title   = "Try It Live: Keyed List Store, Derived Icons & Zero Row Remounts",
        .demo_caption = "Simulate daemon JSON updates that edit titles and reorder the queue. Watch the row mount count stay pinned at 3 while active highlights and filled icons stay in lockstep.",
    },

    /* 07: layout */
    {
        .slug         = "layout",
        .section      = "Layout & Graphics",
        .title        = "Layout, Flexbox, Grid & rem",
        .subtitle     = "Constraint-based layout that adapts cleanly from 310px phones to ultrawide monitors.",
        .badge        = "Ch. 08",
        .lead         = "Hardcoding pixel coordinates breaks the moment a user resizes a window, switches monitors, or increases font size. Modern UI layout declares constraints instead—and expresses them in `rem` units that scale with typography.",
        .body_a       = "Igni includes Flexbox (`ROW`, `COL`), multi-line wrapping, CSS Grid (`GRID`), and sticky/absolute positioning. Every node caches its last measurement so changing one label inside a 100,000-node screen re-measures only its ancestors (" IG_BENCH_SUBTREE_VISITS_STR " visits in " IG_BENCH_SUBTREE_MS_STR ").",
        .heading_b    = "Adaptive Grids, Breakpoints & Bounded Scroll",
        .body_b       = "Combine responsive `GRID` tracks with breakpoint rules like `.stack_below_bp`, and always give `SCROLL` a bounded height (explicit `rem()` or a `.fill = true` ancestor) so it knows where to clip.",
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
        .subtitle     = "Semantic color tokens, surface depth, linear-light rendering, and portable custom fragment shaders.",
        .badge        = "Ch. 09",
        .lead         = "Hardcoding hex colors into views makes Dark and Light themes fragile and breaks contrast. Instead, bind surfaces and text to semantic tokens so switching themes updates the whole screen cleanly in linear light across Vulkan, WebGPU, and WebGL2.",
        .body_a       = "Use elevation shadows and frosted blur to establish visual hierarchy, not decoration. When you need custom GPU effects—visualizers, gradients, or image filters—write one GLSL 450 fragment shader and mount it in `SHADER_CANVAS` (for imperative 2D vector drawing, see `CANVAS_2D` in Ch. 17).",
        .heading_b    = "Mounting a Single-Source Custom Shader",
        .body_b       = "Compile your `.frag` file once with `igni shader compile`, register it with `ig_shader_register()`, and push animated floats via `ig_shader_canvas_set_params()` without triggering layout.",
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
        .subtitle     = "Gap-buffer editing, readable display typography, inline prose chips, and native/web IME.",
        .badge        = "Ch. 10",
        .lead         = "Text is where most UI toolkits cut corners—fixed byte caps, sluggish multi-line edits, or broken selection. Igni backs `TEXTFIELD`, `TEXTAREA`, and `CODE_EDITOR` with one growable UTF-8 gap buffer (`ig_doc_t`), so keystrokes stay O(1) whether you are typing a search query or editing a megabyte source file.",
        .body_a       = "For display copy, choose `TEXT` for crisp labels and tabular numbers, `PROSE` for paragraphs with inline code chips, and `ARC_TEXT` for curved headings. Multi-script font fallback, Color Emoji, per-monitor LCD/OLED subpixel rendering, and C11/JSON/Shell syntax highlighting all run through the same text pipeline.",
        .heading_b    = "Document Lifetime & Reactive Metrics",
        .body_b       = "Pair `ig_doc_create()` with `ig_on_cleanup()` calling `ig_doc_destroy()` so closing a view frees the buffer cleanly. Reading `ig_doc_version_sig()` inside a memo keeps line counts and dirty flags live without polling.",
        .code_title   = "text/editor_lifecycle.c",
        .code_snippet =
            "typedef struct {\n"
            "    ig_ctx_t    *ctx;\n"
            "    ig_doc_t     doc;\n"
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
            "    /* Untyped ig_sig_t -> read with ig_sig_get_i32(), not ig_get() */\n"
            "    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, e->doc));\n"
            "    ig_str_fmt(out, \"%u lines  |  %u bytes\",\n"
            "               ig_doc_line_count(ctx, e->doc), ig_doc_len(ctx, e->doc));\n"
            "}\n"
            "\n"
            "static void mount_editor(ig_ctx_t *ctx, ig_node_t root) {\n"
            "    editor_t *e = STATE(ctx, editor_t);\n"
            "    e->ctx    = ctx;\n"
            "    e->doc    = ig_doc_create(ctx, \"int main(void) { return 0; }\\n\");\n"
            "    e->status = ig_tmemo_str(ctx, fmt_doc_stats, e);\n"
            "    ig_on_cleanup(ctx, cleanup_editor_doc, e);\n"
            "\n"
            "    MOUNT(ctx, root) {\n"
            "        TEXT_BIND(e->status.sig, .role = IG_TYPE_SMALL, .tabular_nums = true);\n"
            "        CODE_EDITOR(.doc = e->doc, .lang = IG_LANG_C11, .line_numbers = true,\n"
            "                    .wrap = true, .w = pct(100.0f), .h = rem(12.0f),\n"
            "                    .a11y_label = \"Source editor\");\n"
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
        .subtitle     = "Composing built-in controls, declarative interactions, unified shortcuts, and focus-safe overlays.",
        .badge        = "Ch. 11",
        .lead         = "Once your layout and signals are in place, real screens are mostly about interaction: clickable rows, keyboard shortcuts, context menus, and layered dialogs. Igni's " IG_BENCH_COMPONENT_COUNT_STR " built-in controls (see `#/components`) follow the same mount-once, signal-bound pattern you already know.",
        .body_a       = "Rather than hand-coding hover and press state machines, declare behavior directly on containers and register shortcuts once in `ig_win_keymap()` so hotkeys, tooltips, menus, and `Ctrl+K` stay in sync. When you want to build your own reusable widget libraries, continue to Ch. 18 (`#/docs/custom-components`).",
        .heading_b    = "Interactive Rows, Shortcuts & Overlays Together",
        .body_b       = "Here is a typical workspace slice: one command registered in the window keymap, a declarative row with hover-reveal actions, and a focus-trapped `MODAL` that pushes a toast on confirm.",
        .code_title   = "components/controls_and_overlays.c",
        .code_snippet =
            "/* 1. Register shortcuts once -> hotkeys, menus & Ctrl+K palette stay synced */\n"
            "ig_keymap_t *km = ig_win_keymap(ctx, win);\n"
            "ig_keymap_add(km, &(ig_cmd_spec_t){\n"
            "    .id = CMD_DEPLOY, .category = \"Release\", .label = \"Deploy Bundle\",\n"
            "    .chord = \"Ctrl+S\", .icon = IG_ICON_ZAP, .on_exec = on_cmd, .ud = app,\n"
            "});\n"
            "ig_keymap_sync_palette(km);\n"
            "\n"
            "/* 2. Declarative interactive row with zero-shift hover-reveal actions */\n"
            "BOX(.dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = pct(100.0f),\n"
            "    .pad = pad_xy_rem(0.75f, 0.50f), .radius_rem = 0.45f,\n"
            "    .interactive = true, .active_sig = app->row_sel.sig,\n"
            "    .on_click = on_pick, .on_double_click = on_open,\n"
            "    .menu_items = row_menu, .menu_count = 3u, .ud = app) {\n"
            "    TEXT(\"workspace.c\", .overflow = IG_TEXT_ELLIPSIS);\n"
            "    SPACER();\n"
            "    BADGE(.text = \"READY\", .tone = IG_TONE_SUCCESS, .flat = true);\n"
            "    ICON_BUTTON(.icon = IG_ICON_PIN, .a11y_label = \"Pin file\",\n"
            "                .show_on_parent_hover = true, .on_click = on_pin, .ud = app);\n"
            "}\n"
            "\n"
            "/* 3. Focus-trapped modal + lazy per-window toast on confirm */\n"
            "MODAL(.title = \"Confirm Deploy\", .open = app->modal_open.sig) {\n"
            "    TEXT(\"Publish static WebAssembly bundle?\", .wrap = true);\n"
            "    ROW(.gap = rem(0.5f), .align_x = IG_END) {\n"
            "        BUTTON(.label = \"Cancel\",  .variant = IG_BTN_GHOST, .on_click = on_close, .ud = app);\n"
            "        BUTTON(.label = \"Publish\", .variant = IG_BTN_SOLID, .on_click = on_publish, .ud = app);\n"
            "    }\n"
            "}\n"
            "/* Inside on_publish(): ig_toast_push(ig_win_toasts(ctx, win), \"Bundle published\", IG_TONE_SUCCESS); */",
        .demo_title   = "Try It Live: Built-In Controls & Overlays Sampler",
        .demo_caption = "Switch between Controls, Progress, and Overlays tabs to exercise live widgets and modal, drawer, and popover layers.",
    },

    /* 09: routing */
    {
        .slug         = "routing",
        .section      = "Building Real Apps",
        .title        = "Routing, History & WASM Code-Splitting",
        .subtitle     = "Tying screens, history, scroll position, and lazy web bundles to one declarative route table.",
        .badge        = "Ch. 12",
        .lead         = "A router is more than a `SWITCH` statement: navigating between screens should tear down the outgoing scope, update the URL and window title, remember scroll position for Back/Forward, and support deep links.",
        .body_a       = "`ROUTER(...)` handles all of that identically on Linux and WebAssembly. On the web, tagging a route with `.chunk` splits it into an on-demand side `.wasm` module using standard `clang` and `wasm-ld`—no bundler required.",
        .heading_b    = "Declaring Routes, Parameters & Prefetched Chunks",
        .body_b       = "Match dynamic segments like `/docs/:slug` with `ig_router_param()`, and add `.prefetch_path` to nav items so hovering preloads a chunk before the click lands.",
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
        .subtitle     = "Building contrast, keyboard navigation, and geometry checks straight into the UI runtime.",
        .badge        = "Ch. 13",
        .lead         = "Accessibility fails when it is bolted on at the end as a manual checklist. The reliable approach is structural: keep roles, names, and focus state beside every widget, and let the engine audit live solved geometry and contrast automatically.",
        .body_a       = "Igni runs " IG_BENCH_AUDIT_RULE_COUNT_STR " WCAG 2.2 AA and layout checks directly in core—usable in unit tests, headless CI (`igni check` / `igni verify`), and mirrored to the browser's ARIA tree in WebAssembly.",
        .heading_b    = "Running the Auditor From C11 Tests",
        .body_b       = "Invoke `ig_audit_window()` on any mounted window, assert zero violations, or serialize the report with `ig_audit_write_json()` for CI.",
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
        .subtitle     = "Shipping one C11 codebase to Linux and WebAssembly using standard compilers and linker stripping.",
        .badge        = "Ch. 14",
        .lead         = "A single-language UI stack removes layers of glue. Igni compiles directly with `cc`/`clang` + `lld` on Linux and freestanding `clang --target=wasm32 -nostdlib` + `wasm-ld` for the browser—no Emscripten and no JavaScript bundler.",
        .body_a       = "Because every widget and opt-in subsystem lives in its own translation unit, linker dead-code stripping (`--gc-sections` + LTO) removes anything you don't call: Core is " IG_BENCH_CORE_WASM_BR_STR " Brotli, Hello is " IG_BENCH_HELLO_WASM_BR_STR " Brotli (" IG_BENCH_HELLO_LINUX_STR " Linux), and lazy route chunks weigh " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli.",
        .heading_b    = "Everyday Build & Verification Commands",
        .body_b       = "Drive native builds, hot-reload modules, and WebAssembly releases with `igni build` (or link directly via `pkg-config --cflags --libs igni` in an existing Makefile/CMake project).",
        .code_title   = "deploy/build_user_app.sh",
        .code_snippet =
            "# 1. Fast native dev build (" IG_BENCH_BUILD_HELLO_STR ") & stripped release binary\n"
            "igni build my_app && igni run my_app\n"
            "igni build my_app --release\n"
            "\n"
            "# 2. Freestanding WebAssembly (discovers shaders and route chunks automatically)\n"
            "igni build my_app --wasm --release\n"
            "\n"
            "# 3. Build, lint, stress-test text wrapping, and write contact_sheet.png\n"
            "igni check my_app --stress-text",
        .demo_title   = "Targets & Measured Sizes",
        .demo_caption = "Live linker-stripped sizes pulled directly from build telemetry.",
    },

    /* 12: igni-cli */
    {
        .slug         = "igni-cli",
        .section      = "Quality & Tooling",
        .title        = "The igni CLI, Workbench & Agent Workflow",
        .subtitle     = "One " IG_BENCH_IGNI_MUSL_STR " static binary covering scaffolding, code indexing, builds, live hot-reload, and visual verification.",
        .badge        = "Ch. 15",
        .lead         = "Igni packs all " IG_BENCH_TOOL_COUNT_STR " developer tools into one zero-dependency C11 executable (`igni`). One native binary takes you from scaffolding through Linux and WebAssembly releases—no separate indexers, bundlers, dev servers, or browser test runners.",
        .body_a       = "Commands default to compact TOON output (`--json` for scripts), keeping the same workflow clear for both humans and coding agents.",
        .heading_b    = "The Everyday Three-Step Loop",
        .body_b       = "Orient on the codebase and types, iterate live in Workbench, and run one headless check before committing.",
        .code_title   = "tools/everyday_loop.sh",
        .code_snippet =
            "# 1. Scaffold a blueprint, map the codebase, and look up C11 types offline\n"
            "igni init my-studio --blueprint ide-inspector\n"
            "igni index my-studio && igni doc show ig_box_t ig_popover_t\n"
            "\n"
            "# 2. Launch live Workbench with " IG_BENCH_WB_RELOAD_MS_STR " .so hot-reload\n"
            "igni workbench my-studio --live\n"
            "\n"
            "# 3. Build, lint, stress-test wrapping, audit contrast, and save contact_sheet.png\n"
            "igni check my-studio --stress-text",
        .demo_title   = "Try It Live: igni Workflow Explorer",
        .demo_caption = "Pick a stage below to inspect ready-to-copy commands and what each step handles.",
    },

    /* 14: async-data */
    {
        .slug         = "async-data",
        .section      = "Application Patterns",
        .title        = "Async Data, Mutations & Wire Channels",
        .subtitle     = "Preventing race conditions, loading flicker, double-submits, and mock/prod drift in reactive apps.",
        .badge        = "Ch. 16",
        .lead         = "Async code is where clean UIs turn buggy: slow responses arrive out of order, double-clicks fire duplicate writes, and `if (demo_mode)` branches let test builds drift from production. Keeping transport outside the UI core while modeling async state as signals solves all three.",
        .body_a       = "Igni gives you three focused primitives: `ig_resource_t` + `RESOURCE_VIEW` for race-free loading states, `ACTION` for single-flight optimistic mutations with rollback, and `ig_channel_t` so live sockets and recorded chaos replays travel through the exact same parser.",
        .heading_b    = "Wire Channel, Optimistic Action & Resource View",
        .body_b       = "Bind `ACTION` straight to a button's `.action` field, debounce search input with `.debounce_ms`, and let `RESOURCE_VIEW` switch cleanly between loading, empty, error, and ready views.",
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
        .subtitle     = "Opt-in GPU textures, pure-C11 calendar math, and capability-checked OS integration.",
        .badge        = "Ch. 17",
        .lead         = "Desktop and web apps eventually touch platform boundaries: images, dates, file dialogs, notifications, and preferences. Keeping those layers opt-in and capability-checked means minimal apps pay zero bytes, while full apps degrade gracefully across Linux and the browser.",
        .body_a       = "Tie GPU texture lifetimes to scopes with `ig_image_own_in_scope()`, calculate dates cleanly without `<time.h>` quirks via `ig_temporal.h`, and query `ig_os_capabilities()` before calling desktop or web OS hooks.",
        .heading_b    = "GPU Images, Calendar Math & Preferences",
        .body_b       = "Notice how all three stay portable across Wayland and WebAssembly without a single `#ifdef` in view code.",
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
        .subtitle     = "When to step outside retained boxes into immediate 2D drawing, pan/zoom cameras, and paint-only motion.",
        .badge        = "Ch. 18",
        .lead         = "Retained widget trees shine for forms, toolbars, and text—but node graphs, timelines, and plots are much cleaner to draw directly. `CANVAS_2D` lets you embed an immediate-mode 2D painter inside one retained layout box, streaming curves, text, and hit regions with zero per-frame allocations.",
        .body_a       = "Combine it with `ig_viewport_2d_t` for pan and cursor-anchored zoom, paint custom vector icons with `.on_paint_vec`, and animate UI transitions strictly on paint properties (springs, FLIP glides, and continuous-time stream smoothers) so motion never triggers layout.",
        .heading_b    = "A Pan/Zoom 2D Canvas With Hit Regions",
        .body_b       = "Keep camera and selection state in `STATE(ctx, T)`. Panning, zooming, or clicking a handle simply bumps `rev` so `on_paint` redraws straight into the frame arena.",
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

    /* 17: native-ux-craft */
    {
        .slug         = "native-ux-craft",
        .section      = "Application Patterns",
        .title        = "Crafting Tactile Native Interfaces",
        .subtitle     = "Turning functional views into crisp, zero-flicker native apps using declarative motion, SWR caching, and render-loop checks.",
        .badge        = "Ch. 19",
        .lead         = "A fast engine alone does not make an app feel native. Small defects—cards flashing grey on hover, dead loading placeholders, boxy active buttons, or tabs refetching on every click—break tactile confidence faster than slow layout ever could.",
        .body_a       = "Igni models these details as one-field declarative primitives so you never have to hand-roll brittle pointer listeners, ad-hoc caches, or frame-loop boilerplate. The compiler and auditor verify the same invariants automatically on every build.",
        .heading_b    = "Declarative Craft in Practice",
        .body_b       = "Notice how opaque hover stepping, GPU lift and press feedback, keyed SWR caching, GPU shimmer skeletons, flat-ghost toggles, and scope-owned Escape unwinding compose without a single manual animation timer.",
        .code_title   = "craft/tactile_media_view.c",
        .code_snippet =
            "/* 1. Keyed SWR resource: 0 ms cached tab revisits + GPU shimmer on first load */\n"
            "c->res_lib = ig_resource_create(ctx, &(ig_resource_desc_t){\n"
            "    .source_sig = c->sig_tab.sig, .fetch = fetch_tab, .cache_cap = 4u, .ud = c,\n"
            "});\n"
            "RESOURCE_VIEW(.resource = c->res_lib, .mount_ready = mount_cards,\n"
            "              .transition = IG_TRANS_FADE_UP, .ud = c);\n"
            "\n"
            "/* 2. Zero-flicker opaque card: stepped surface hover + GPU micro-motion (0 layout) */\n"
            "BOX(.bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,\n"
            "    .hover_lift_px = 2.0f, .press_scale = 0.985f, .radius_rem = 0.65f,\n"
            "    .interactive = true, .on_click = on_open, .ud = item) {\n"
            "    /* Hover-reveal inline action stops click bubbling cleanly */\n"
            "    BOX(.show_on_parent_hover = true) {\n"
            "        ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true,\n"
            "                    .stop_click_propagation = true, .a11y_label = \"Add to queue\",\n"
            "                    .on_click = on_queue, .ud = item);\n"
            "    }\n"
            "}\n"
            "\n"
            "/* 3. Scope-owned LIFO Escape unwind (runs before outer Popover/Modal closes) */\n"
            "ig_on_escape(ctx, win, on_unwind_drawer_or_view, c);",
        .demo_title   = "Try It Live: Tactile Native Craft Sandbox",
        .demo_caption = "Switch tabs to watch GPU shimmer on first load and 0 ms SWR hits on revisit, hover cards for opaque GPU lift, and test flat-ghost toggles with live layout/cycle counters.",
    },

    /* 18: custom-components */
    {
        .slug         = "custom-components",
        .section      = "Application Patterns",
        .title        = "Authoring Custom Components & C11 Widget Libraries",
        .subtitle     = "Designing small, composable widgets and slotted containers in pure C11.",
        .badge        = "Ch. 20",
        .lead         = "Good UI libraries resist bloated props structs. In Igni, your own components are built from the exact same primitives as the " IG_BENCH_COMPONENT_COUNT_STR " built-ins: mount-once C functions returning ordinary `ig_node_t` handles.",
        .body_a       = "Use `COMPONENT` for leaf widgets and `CONTAINER` when you want callers to nest children inside `{ ... }`. Keep each spec focused on domain data, and let callers layer tooltips, clicks, menus, or accents externally with `ig_node_*` decorators.",
        .heading_b    = "A Slotted Panel & Channel Row Kit",
        .body_b       = "`CHANNEL_GROUP` frames caller children inside an inner slot, `CHANNEL_ROW` keeps a slim 3-field spec, and `mount_telemetry()` attaches tooltips, clicks, and menus directly to the returned row handle.",
        .code_title   = "widgets/telemetry_kit.c",
        .code_snippet =
            "#include <igni/short.h>\n"
            "\n"
            "/* 1. Slotted container: mount chrome, return the inner slot for caller children */\n"
            "typedef struct { const char *title; ig_sig_t badge_sig; } channel_group_t;\n"
            "\n"
            "CONTAINER(build_channel_group, channel_group_t, ctx, s) {\n"
            "    ig_node_t slot = IG_NODE_NULL;\n"
            "    CARD(.title = s->title ? s->title : \"Telemetry\", .elev = IG_ELEV_1) {\n"
            "        if (!ig_sig_is_null(s->badge_sig)) {\n"
            "            BADGE(.label_sig = s->badge_sig, .tone = IG_TONE_ACCENT, .flat = true);\n"
            "        }\n"
            "        slot = ig_build_col(ctx, &(const ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.45f) });\n"
            "    }\n"
            "    return slot;\n"
            "}\n"
            "#define CHANNEL_GROUP(...) CALL_CONTAINER(build_channel_group, channel_group_t, __VA_ARGS__)\n"
            "\n"
            "/* 2. Leaf component: slim spec, safe defaults for CHANNEL_ROW(), returns root ig_node_t */\n"
            "typedef struct { const char *label; ig_sig_t val_sig; ig_sig_t active_sig; } channel_row_t;\n"
            "\n"
            "COMPONENT(build_channel_row, channel_row_t, ctx, s) {\n"
            "    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
            "        .align_y = IG_CENTER, .pad = pad_xy_rem(0.75f, 0.50f),\n"
            "        .bg_tok = IG_TOK_SURFACE_ELEVATED, .active_sig = s->active_sig,\n"
            "        .radius_rem = 0.45f) {\n"
            "        TEXT(s->label ? s->label : \"Channel\", .role = IG_TYPE_SMALL, .wrap = true);\n"
            "        TEXT_BIND(s->val_sig, .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,\n"
            "                  .tabular_nums = true);\n"
            "    }\n"
            "}\n"
            "#define CHANNEL_ROW(...) CALL_COMPONENT(build_channel_row, channel_row_t, __VA_ARGS__)\n"
            "\n"
            "/* 3. Call site: plain C helper uses VIEW(ctx) + external ig_node_* decorators */\n"
            "static void mount_telemetry(ig_ctx_t *ctx, app_t *a) {\n"
            "    VIEW(ctx) {\n"
            "        CHANNEL_GROUP(.title = \"GPU Channels\", .badge_sig = a->mode_txt.sig) {\n"
            "            ig_node_t row = CHANNEL_ROW(.label = \"Frame Pacing\", .val_sig = a->ms_txt.sig,\n"
            "                                        .active_sig = a->solo_gpu.sig);\n"
            "            ig_node_set_tooltip(ctx, row, \"Click to solo; right-click for channel actions\");\n"
            "            ig_node_on_click(ctx, row, on_solo_channel, a);\n"
            "            ig_node_set_menu(ctx, row, k_channel_menu, 3u);\n"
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
        .shell_desc    = "Create a starter C11 app, compile it, and open the window.",
        .steps_heading = "From Empty Folder to Running Everywhere",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Create and run a starter project",
                .body  = "`igni init my_app` writes `my_app/main.c` plus a small standalone `Makefile` escape hatch (or pass `--blueprint <name>` for a fuller layout). Day to day, `igni run my_app` builds and launches directly, and `igni workbench my_app --live` hot-reloads edits in place in " IG_BENCH_WB_RELOAD_MS_STR ".",
            },
            {
                .num        = "02",
                .title      = "Store changing state in signals inside `on_mount()`",
                .body       = "Allocate per-window state with `STATE(ctx, T)`, create typed signals for values that change, derive display text with memos, and mount your widget tree once inside `MOUNT_WIN`.",
                .code_title = "mount_state.c",
                .code       =
                    "app_t *a   = STATE(ctx, app_t);\n"
                    "a->clicks  = ig_tsig_i32(ctx, 1);\n"
                    "a->opacity = ig_tsig_f32(ctx, 0.72f);\n"
                    "a->label   = ig_tmemo_str(ctx, fmt_label, a);",
            },
            {
                .num       = "03",
                .title     = "Build the exact same file for the web",
                .body      = "Because your view code stays free of OS headers, `igni build my_app --wasm` compiles the same `main.c` into a freestanding WebAssembly bundle—no `#ifdef __wasm__` needed.",
                .shell_cmd = "igni build my_app --wasm",
            },
            {
                .num       = "04",
                .title     = "Check layout and contrast in one command",
                .body      = "Run `igni check` after an edit to build, lint, test text wrapping across screen sizes, audit contrast, and save a labeled `contact_sheet.png`.",
                .shell_cmd = "igni check my_app --stress-text",
            },
        },
        .gotcha_title = "Never store app state on `main()`'s stack",
        .gotcha_body  = "On Linux, `ig_app_run()` blocks until the window closes, so a stack struct in `main()` appears to work. In WebAssembly, `ig_app_run()` registers callbacks and returns immediately to the browser event loop—destroying `main()`'s stack frame. Always allocate window state with `STATE(ctx, T)` inside `on_mount()`.",
    },

    /* 01: short-syntax */
    {
        .chapter_num   = "02",
        .sidebar_label = "02. Declarative C11 & short.h",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Writing Clear, Modular Declarative Views",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Let indentation match the visual tree",
                .body  = "Every container (`BOX`, `ROW`, `COL`, `CARD`) opens a `{ ... }` block whose children appear inside it. You only specify the fields that differ from default—so `COL()` or `TEXT(\"Hello\")` needs no boilerplate—and typos fail at compile time.",
            },
            {
                .num        = "02",
                .title      = "Break large views into helper functions with `VIEW(ctx)`",
                .body       = "When a screen grows past ~50 lines, factor cohesive pieces into regular `static void` C functions taking `(ig_ctx_t *ctx, state_t *s)`. Wrap the body in `VIEW(ctx) { ... }` to use the same nested layout blocks cleanly.",
                .code_title = "view_helper.c",
                .code       =
                    "static void mount_toolbar(ig_ctx_t *ctx, state_t *s) {\n"
                    "    VIEW(ctx) {\n"
                    "        ROW(.gap = rem(0.5f), .align_y = IG_CENTER) {\n"
                    "            BUTTON(.label = \"Save\", .variant = IG_BTN_SOLID, .on_click = on_save, .ud = s);\n"
                    "            BUTTON(.label = \"Reset\", .variant = IG_BTN_GHOST, .on_click = on_reset, .ud = s);\n"
                    "        }\n"
                    "    }\n"
                    "}",
            },
            {
                .num        = "03",
                .title      = "Short view syntax vs. prefixed `<igni/igni.h>`",
                .body       = "Igni offers two headers over the exact same builders: short names (`<igni/short.h>`) for `.c` views, and prefixed `IG_*` names (`<igni/igni.h>`) for shared `.h` headers where you never want name collisions.",
                .code_title = "compare_syntax.c",
                .code       =
                    "/* Prefixed (<igni/igni.h>) — safe to include in shared .h headers */\n"
                    "IG_BOX(&(ig_box_t){ .pad = ig_pad_rem(0.75f), .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f }) {\n"
                    "    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f) }) {\n"
                    "        IG_TEXT(\"Status\", &(ig_text_t){ .role = IG_TYPE_SMALL });\n"
                    "        IG_BUTTON(&(ig_btn_t){ .label = \"Run\", .variant = IG_BTN_SOLID });\n"
                    "    }\n"
                    "}\n"
                    "\n"
                    "/* Short syntax (<igni/short.h>) — compiles to the exact same calls */\n"
                    "BOX(.pad = pad_rem(0.75f), .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f) {\n"
                    "    ROW(.gap = rem(0.5f)) {\n"
                    "        TEXT(\"Status\", .role = IG_TYPE_SMALL);\n"
                    "        BUTTON(.label = \"Run\", .variant = IG_BTN_SOLID);\n"
                    "    }\n"
                    "}",
            },
            {
                .num       = "04",
                .title     = "Keep view files focused with `igni lint`",
                .body      = "Run `igni lint --strict-hygiene` to catch common UI mistakes early—like missing icon labels, unbounded dynamic strings, or view functions that have grown too large.",
                .shell_cmd = "igni lint --strict-hygiene main.c",
            },
        },
        .gotcha_title = "Keep `<igni/short.h>` in `.c` views, not shared `.h` headers",
        .gotcha_body  = "Short macro names like `BOX`, `ROW`, and `TEXT` are great inside view implementation files, while public `.h` headers shared across modules should stick to `#include <igni/igni.h>`.",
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
                .title      = "Follow a click from 1 to 2",
                .body       = "Clicking `Increment` runs `on_inc()`, which writes `2` into `a->clicks`. Only `fmt_label()` wakes up, formats `\"Clicks: 2\"`, and updates that single text node—`on_mount()` and sibling controls never run again.",
                .code_title = "click_update.c",
                .code       =
                    "/* Only readers of a->clicks wake up; on_mount() never re-executes */\n"
                    "int32_t next = ig_get(ev->ctx, a->clicks) + 1;\n"
                    "ig_set(ev->ctx, a->clicks, next); /* 1 -> 2 */",
            },
            {
                .num   = "02",
                .title = "Separate visual updates from layout work",
                .body  = "Changing opacity, colors, hover state, progress fill, scroll position, or the active theme cannot change any box size. Igni marks only paint dirty (" IG_BENCH_PAINT_NS_STR " per update) and skips the layout solver completely.",
            },
            {
                .num   = "03",
                .title = "Idle at 0% CPU when nothing changes",
                .body  = "Because nothing loops at 60 FPS to redraw a static screen, an idle app sleeps in the OS event loop at 0% CPU until the next input event, timer, or async message arrives.",
            },
        },
        .gotcha_title = "Don't re-call a mount function to update a value",
        .gotcha_body  = "If you are used to React or immediate-mode UI, it is tempting to call `mount_panel()` again inside a click handler. In a mount-once engine, that appends a second copy of the panel! Put changing values in signals and bind them once when mounting.",
    },

    /* 02: architecture */
    {
        .chapter_num   = "04",
        .sidebar_label = "04. Nodes & Scopes",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Memory Safety & Context Without a GC",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Generational handles turn stale references into safe no-ops",
                .body  = "Every `ig_node_t`, `ig_sig_t`, `ig_scope_t`, and `ig_doc_t` packs a 20-bit slot index and a 12-bit generation counter. Destroying a slot bumps its generation, so stale handles fail `ig_node_is_alive()` in O(1) instead of corrupting memory.",
            },
            {
                .num   = "02",
                .title = "Flat Struct-of-Arrays pools keep hot loops cache-friendly",
                .body  = "Tree links, layout inputs, solved rectangles, styles, and accessibility data live in separate contiguous arrays rather than scattered heap objects—mounting 100,000 nodes takes " IG_BENCH_MOUNT_MS_STR " (" IG_BENCH_MOUNT_BYTES_NODE_STR "/node).",
            },
            {
                .num   = "03",
                .title = "Scopes tie every resource to a view's lifetime",
                .body  = "Nodes, signals, effects, timers, listeners, and `STATE()` allocations belong to the active `ig_scope_t`. Disposing a scope cancels listeners, runs `ig_on_cleanup()` hooks in reverse order, frees memory, and invalidates every handle in O(k).",
            },
            {
                .num        = "04",
                .title      = "Share state down a subtree with `ig_provide()` & `ig_use_context()`",
                .body       = "Avoid globals and multi-layer `ud` forwarding by attaching a pointer to an ancestor scope with `ig_provide()`. Any descendant looks it up with `ig_use_context()`.",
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
        .gotcha_body  = "Node handles are generation-checked, but a raw C pointer passed in `ud` will dangle if it lived in a shorter-lived scope than a listener or timer. Allocate view state with `STATE(ctx, T)` inside the same scope that creates its widgets.",
    },

    /* 03: signals */
    {
        .chapter_num   = "05",
        .sidebar_label = "05. Signals & Memos",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Signals, Memos, Batches & Side Effects",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Typed signals vs. untyped `ig_sig_t`",
                .body       = "Create app state with typed helpers (`ig_tsig_bool()`, `ig_tsig_i32()`, `ig_tsig_f32()`, `ig_tsig_str()`): they check types at compile time with `ig_get()`/`ig_set()`, and unwrap via `.sig` for widgets. Core signals like `ig_theme_signal()` return untyped `ig_sig_t`—read them with `ig_sig_get_i32()` or `ig_sig_get_bool()`.",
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
                .title = "Why topological memos prevent diamond glitches",
                .body  = "If signal `A` feeds both `B` and `C`, and memo `D` reads both, a naive observer list runs `D` twice—once with an inconsistent half-updated pair. Igni flushes memos in topological order (" IG_BENCH_DIAMOND_NS_STR ") and stops early if the output did not change.",
            },
            {
                .num   = "03",
                .title = "Group related writes with `BATCH`",
                .body  = "When one user action updates several signals at once, wrap the writes in `BATCH(ctx) { ... }`. Downstream memos and effects pause until the closing brace and flush once.",
            },
            {
                .num        = "04",
                .title      = "Prefer direct bindings; use `UNTRACK` inside effects",
                .body       = "Most UI updates belong on widget bindings (`.opacity_sig`, `.disabled_sig`, `TEXT_BIND`) rather than imperative effects. When you do write an `ig_effect_create()` callback, wrap reads you don't want to subscribe to in `UNTRACK`.",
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
                .title      = "Formatted status strings & persistent preference signals",
                .body       = "Use `ig_tsig_fmt()` to format directly into a string signal on the stack (skipping updates when unchanged). For user settings that survive restarts, wrap `ig_prefs_t` with `ig_psig_bool()`, `ig_psig_i32()`, `ig_psig_f32()`, or `ig_psig_str()`.",
                .code_title = "fmt_and_psig.c",
                .code       =
                    "/* Format straight into a string signal (no-op if text is unchanged) */\n"
                    "ig_tsig_fmt(ctx, app->status_txt, \"FPS: %d  |  %u items\", fps, count);\n"
                    "\n"
                    "/* Persistent signals backed by XDG config (Linux) or localStorage (WASM) */\n"
                    "ig_prefs_t   *prefs   = ig_prefs_open(ctx, \"com.stonebreak.myapp\");\n"
                    "ig_sig_bool_t compact = ig_psig_bool(ctx, prefs, \"compact_mode\", false);\n"
                    "ig_sig_f32_t  split   = ig_psig_f32(ctx,  prefs, \"sidebar_ratio\", 0.28f);",
            },
        },
        .gotcha_title = "Avoid self-triggering effects and surprise text relayouts",
        .gotcha_body  = "Writing to a signal inside an effect that also reads it can loop unless guarded by equality or `UNTRACK`. On fast-changing counters, set `.fixed_box = true` on `TEXT_BIND` so changing digit widths never trigger layout.",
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
                .title = "Toggle optional branches with `SHOW`",
                .body  = "While its boolean signal is false, `SHOW` allocates nothing. When it flips true, Igni pushes a child scope and mounts the branch; when it flips back, the scope and its state tear down cleanly.",
            },
            {
                .num        = "02",
                .title      = "Switch tabs with `SWITCH` or rebuild slices with `REACTIVE_SLOT`",
                .body       = "Use `SWITCH` for tabs and enum states. When a small section genuinely needs to remount whenever a filter changes, isolate just that slice inside `REACTIVE_SLOT`.",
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
                .title      = "Keep row identity and focus intact with keyed `FOR`",
                .body       = "Store your array pointer in `ig_sig_ptr()`, mutate the array in place, and call `ig_sig_notify()`. Keying rows by a stable 64-bit ID lets Igni reorder existing widgets instead of destroying them and dropping keyboard focus.",
                .code_title = "notify_for.c",
                .code       =
                    "/* Mutate C array in place, then notify keyed FOR reconciler */\n"
                    "list->items[list->count++] = (task_t){ .id = next_id++, .label = \"Ship\" };\n"
                    "ig_sig_notify(ctx, state->list_sig);",
            },
            {
                .num   = "04",
                .title = "Virtualize large collections with `VLIST` & `VGRID`",
                .body  = "Mounting 100,000 rows up front wastes memory when only ~25 fit on screen. `VLIST` and 2D `VGRID` mount only the visible viewport (~" IG_BENCH_VSCROLL_MOUNTED_STR " live nodes, " IG_BENCH_VSCROLL_US_STR " per scroll frame) and recycle scopes as you scroll.",
            },
            {
                .num        = "05",
                .title      = "Plain struct slices (`FOR_SLICE`) & desktop multi-selection",
                .body       = "`FOR_SLICE` reconciles C struct arrays directly by key offset with automatic paint-only FLIP reorder glides. Pair any list or grid with `ig_selection_t` for standard click, `Ctrl+Click`, `Shift+Click`, and `Ctrl+A` selection.",
                .code_title = "for_slice_vgrid_sel.c",
                .code       =
                    "ig_selection_t *sel = ig_selection_create(ctx, IG_SEL_MULTI);\n"
                    "\n"
                    "/* Keyed C struct slice with safe live lookup via SLICE_AT() */\n"
                    "FOR_SLICE(.list_sig = app->ver.sig, .items_fn = get_tracks,\n"
                    "          .elem_stride = sizeof(track_t), .key_offset = offsetof(track_t, id),\n"
                    "          .mount_item = mount_track_row, .ud = app);\n"
                    "\n"
                    "/* Virtualized 2D card grid wired to ig_selection_t */\n"
                    "VGRID(.total_count = app->asset_count.sig, .selection = sel,\n"
                    "      .min_col_rem = 11.5f, .row_height_rem = 9.5f, .gap_rem = 0.75f,\n"
                    "      .mount_cell = mount_asset_card, .ud = app,\n"
                    "      .h = rem(20.0f), .a11y_label = \"Asset catalog\");",
            },
        },
        .gotcha_title = "Never use the array index as your `FOR` key",
        .gotcha_body  = "If your key function returns `idx` (`0, 1, 2`) and you delete item 0, every remaining item shifts index and inherits the wrong row's widgets and focus. Always return a stable 64-bit record ID (or `ig_hash_str()`).",
    },

    /* 06: state-management */
    {
        .chapter_num   = "07",
        .sidebar_label = "07. State & Stores",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Five Rules for Zero-Drift Reactive State",
        .step_count    = 6u,
        .steps = {
            {
                .num   = "01",
                .title = "Signals are the source of truth—never build a mirror struct",
                .body  = "Do not store `bool is_liked` in a plain C struct and copy it into `liked_sig` inside a giant `sync_signals()` function. Allocate signals directly (`SIG_BOOL`, `SIG_STR`, `SIG_I32`, `SIG_F32`) in your app store and read them via `ig_get()`. `igni lint --strict-hygiene` flags mirror adapters (`SYNC_ADAPTER_MONOLITH`) before they ship.",
            },
            {
                .num        = "02",
                .title      = "Derive icons, active rows & visibility with 1-line `MEMO_*` combinators",
                .body       = "Never manually push secondary signals like `like_icon_sig` in five click handlers. Express derived state once at mount time with `MEMO_SELECT_I32`, `MEMO_EQ_SIG_STR`, `MEMO_NOT`, `MEMO_AND`, and `MEMO_OR`—paired with Igni's 70 built-in icons (`IG_ICON_HEART`/`HEART_FILL`, `IG_ICON_PIN`/`PIN_FILL`, `IG_ICON_THUMB_DOWN`/`THUMB_DOWN_FILL`).",
                .code_title = "derived_memos.c",
                .code       =
                    "ig_sig_t like_ico  = MEMO_SELECT_I32(ctx, store->liked, IG_ICON_HEART_FILL, IG_ICON_HEART);\n"
                    "ig_sig_t is_active = MEMO_EQ_SIG_STR(ctx, row_id_sig, store->active_id);\n"
                    "ig_sig_t can_save  = MEMO_AND(ctx, store->connected, MEMO_NOT(ctx, store->busy));",
            },
            {
                .num        = "03",
                .title      = "Store keyed collections in `ig_list_store_t` and mount with `FOR_STORE`",
                .body       = "When a daemon or REST endpoint sends an updated array, pass it to `ig_list_store_reconcile()` or `ig_list_store_reconcile_json()`. Existing keys keep their mounted widgets and focus while `ig_store_row_str()` / `ig_store_row_bool()` / `ig_store_row_i32()` lazily push only the fields that actually changed.",
                .code_title = "keyed_list_store.c",
                .code       =
                    "static void mount_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {\n"
                    "    app_t *a = (app_t *)ud;\n"
                    "    ig_sig_t title = ig_store_row_str(ctx, row, offsetof(track_t, title));\n"
                    "    ig_sig_t is_on = MEMO_EQ_SIG_STR(ctx, ig_store_row_str(ctx, row, offsetof(track_t, id_str)), a->active_id);\n"
                    "    VIEW(ctx) {\n"
                    "        LIST_ITEM(.title_sig = title, .active_sig = is_on, .on_click = on_play_row, .ud = a);\n"
                    "    }\n"
                    "}\n"
                    "FOR_STORE(.store = a->queue, .mount_row = mount_row, .ud = a, .gap = rem(0.25f));",
            },
            {
                .num        = "04",
                .title      = "Write wire JSON straight into signals with `ig_sig_sync_*()` & action leases",
                .body       = "Inside your `ig_channel_t` `on_message` callback, open `BATCH(ctx)` and call `ig_sig_sync_str()`, `ig_sig_sync_bool()`, `ig_sig_sync_i32()`, or `ig_sig_sync_f32()`. Pass an `ig_action_t *` lease so stale daemon ticks cannot clobber an in-flight optimistic toggle; call `ig_action_clear_lease()` on entity switches.",
                .code_title = "wire_sync_lease.c",
                .code       =
                    "BATCH(ctx) {\n"
                    "    if (ig_sig_sync_str(ctx, a->track_id, root, \"track_id\", NULL))\n"
                    "        ig_action_clear_lease(ctx, a->act_like);\n"
                    "    ig_sig_sync_bool(ctx, a->liked, root, \"liked\", a->act_like);\n"
                    "}",
            },
            {
                .num   = "05",
                .title = "Keep async image loads declarative with `IMAGE(0u, .url_sig = ...)`",
                .body  = "Never hand-roll an `art_cache[]` array or call `ig_image_load_url_async()` inside a transient `REACTIVE_SLOT` or tab mount—when the user switches tabs, the scope cancels the load. Bind `.url_sig` directly on `IMAGE()` with `.placeholder_skeleton = true` and optional `.accent_out_sig` to use Igni's built-in 128-slot context texture LRU.",
            },
            {
                .num   = "06",
                .title = "Share stores cleanly with `PROVIDE` / `USE_CTX` and inspect via `igni ctl state`",
                .body  = "Attach your store pointer to the root scope via `PROVIDE(ctx, IG_CONTEXT_KEY(\"store\"), store)` so any child panel reads it with `USE_CTX(...)` without global variables. Run `igni ctl state` to inspect live signals, effects, list stores, pending action leases, and slot remount counts.",
            },
        },
        .gotcha_title = "Never wrap an interactive list or media view in `REACTIVE_SLOT`",
        .gotcha_body  = "`REACTIVE_SLOT` destroys and rebuilds every child widget whenever its trigger signal changes, dropping scroll position, hover state, and in-flight async loads. Use `FOR_STORE` for keyed lists, `VLIST`/`VGRID` for 100k collections, and direct signal bindings for live values.",
    },

    /* 07: layout */
    {
        .chapter_num   = "08",
        .sidebar_label = "08. Layout & Grid",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Responsive Layout From 310px to Ultrawide",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Choose the right unit: `rem()`, `.fill`, `grow()`, and `pct()`",
                .body       = "Size spacing and containers in `rem()` so everything scales with font size (save `px()` for hairlines `<= 6px`). Use `.fill = true` to fill both axes, `grow()` to take remaining flex space beside siblings, and `pct()` to match a parent axis.",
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
                .title = "Flexbox for strips, CSS Grid for dashboards",
                .body  = "Use `ROW` and `COL` for toolbars, headers, and forms (add `.wrap = true` on action rows so narrow viewports never clip). Reach for `GRID` with `minmax()` and `repeat(auto-fit, ...)` for responsive card grids.",
            },
            {
                .num   = "03",
                .title = "Attach `rem` breakpoints right on widgets",
                .body  = "Igni breaks widths into `IG_BP_XS` (`<24rem`) through `IG_BP_XL` (`>=64rem`). Attach `BELOW_BP`, `FROM_BP`, or `UNTIL_BP` directly to any node; hidden branches drop out of layout, Tab order, and accessibility automatically.",
            },
            {
                .num   = "04",
                .title = "Bound scroll viewports and cap prose width",
                .body  = "`SCROLL` needs a bounded height (an explicit `rem()` height or `.fill = true` ancestor chain) so it knows where to scroll, and automatically reserves space for its scrollbar. On wide displays, cap reading columns with `.max_w`.",
            },
            {
                .num        = "05",
                .title      = "Position overlays and sticky section headers declaratively",
                .body       = "Set `.pos` (`IG_POS_ABSOLUTE` or `IG_POS_STICKY`), `.inset`, and `.aspect_ratio` straight on `BOX` or `IMAGE`. Inside `SCROLL`, `IG_POS_STICKY` pins section headers during render-plan compilation with zero extra layout passes.",
                .code_title = "sticky_and_inset.c",
                .code       =
                    "SCROLL(.scroll_y = true, .w = pct(100.0f), .h = rem(18.0f)) {\n"
                    "    /* Pinned section header: 0 extra layout passes while scrolling */\n"
                    "    BOX(.pos = IG_POS_STICKY, .inset = { .top = rem(0.0f) },\n"
                    "        .w = pct(100.0f), .pad = pad_xy_rem(0.75f, 0.4f),\n"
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
        .gotcha_body  = "A 310px phone is only ~19 `rem` wide. Set `.wrap = true` on prose (long URLs and hashes break cleanly instead of overflowing), and pair `.max_lines` or `IG_TEXT_ELLIPSIS` on tight labels to clamp and auto-attach a full-text tooltip.",
    },

    /* 06: rendering */
    {
        .chapter_num   = "09",
        .sidebar_label = "09. Themes & Shaders",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Tokens, Surface Depth & Portable GPU Shaders",
        .step_count    = 6u,
        .steps = {
            {
                .num        = "01",
                .title      = "Bind surfaces and ink to semantic tokens",
                .body       = "Keeping raw RGB values out of views ensures Dark and Light presets always maintain readable contrast. Flip themes atomically with `ig_theme_toggle()`, or inject a host accent via `ig_theme_load_with()`.",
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
                .title = "Use elevation, glass, and crisp vector icons with restraint",
                .body  = "Pair `.elev` (`IG_ELEV_1..3`) with `.backdrop_blur` to separate floating panels from base content. Igni includes 70 built-in 24x24 vector icons (`IG_ICON_*`) and scales vector strokes via `IG_STROKE_VIEWBOX` so icons stay crisp down to 12 px.",
            },
            {
                .num       = "03",
                .title     = "Write one GLSL 450 fragment shader for every backend",
                .body      = "Instead of maintaining separate Vulkan, WebGPU, and WebGL2 shaders, author one `.frag` file. `igni shader init` scaffolds the uniform block, `igni shader check` catches portability errors (`SH001..SH011`), and `igni shader compile` packs SPIR-V, WGSL, and WebGL2 into one header.",
                .shell_cmd = "igni shader init fx.frag && igni shader check fx.frag && igni shader compile fx.frag --out build/shaders/fx.h --prefix fx",
            },
            {
                .num   = "04",
                .title = "Uniforms, dual textures & portability rules",
                .body  = "Every shader shares a 512-byte uniform block (rect, clip, time, DPI, theme colors, and 96 custom floats) and outputs premultiplied linear color. Bind up to two textures via `.image` and `.image_b` for crossfades or LUTs, use explicit floats (`1.0`, not `1`), and keep derivatives like `fwidth` outside divergent branches.",
            },
            {
                .num   = "05",
                .title = "Stay friendly to laptops and integrated GPUs",
                .body  = "Wire `.animate_sig` so paused shaders drop to 0% CPU and zero frame submissions. Check `ig_gpu_tier_t` or enable dynamic resolution scaling so heavy fragment effects step down cleanly while UI text stays at native DPI.",
            },
            {
                .num        = "06",
                .title      = "Live shader editing (`SHADER_PLAYGROUND`) & 2D drawing",
                .body       = "Embed `SHADER_PLAYGROUND` (or `SHADER_PLAYGROUND_EDITOR` inside a drawer) to let users edit and recompile GLSL 450 live with inline `SH001..SH011` diagnostics, or watch any `.frag` file during dev with `igni workbench --shader`. Need imperative 2D lines, curves, and pan/zoom graphs instead of fragment shaders? Continue to `CANVAS_2D` in Ch. 17.",
                .shell_cmd  = "igni workbench --shader shaders/fx.frag",
                .code_title = "shader_drawer_playground.c",
                .code       =
                    "SHADER_PLAYGROUND_EDITOR(\n"
                    "    .shader_name               = \"app.hero\",\n"
                    "    .initial_src               = k_hero_glsl,\n"
                    "    .doc                       = app->hero_doc,\n"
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
        },
        .gotcha_title = "Reserve backdrop blur for floating chrome",
        .gotcha_body  = "Frosted glass works best on sidebars, popovers, and modals. Applying `.backdrop_blur` to dozens of scrolling list rows burns GPU fill-rate on integrated graphics.",
    },

    /* 07: text-engine */
    {
        .chapter_num   = "10",
        .sidebar_label = "10. Text & Editing",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Documents, Forms, Typography & Input Methods",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "How the gap buffer keeps typing fast at any file size",
                .body  = "Inserting a character into a plain C array shifts every byte after the cursor. `ig_doc_t` keeps an open gap right at the caret so keystrokes write in O(1), backed by an incremental line index and coalesced undo/redo history (`ig_doc_undo()` / `ig_doc_redo()`). There is no 4 KB cap—documents grow smoothly to megabytes.",
            },
            {
                .num        = "02",
                .title      = "Pick the right input: `TEXTFIELD`, `TEXTAREA`, or `CODE_EDITOR`",
                .body       = "Use `TEXTFIELD` for single-line forms and filter bars with `.value_sig` and `.on_submit`. Reach for `TEXTAREA` when you want soft-wrapping proportional prose (notes, chat, descriptions), and `CODE_EDITOR` when you want line numbers, virtualized scrolling, and built-in C11, JSON, or Shell highlighting. Read committed UTF-8 cleanly via `ig_doc_get_text()`.",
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
                .title = "Editorial typography: `TEXT`, `PROSE`, and `ARC_TEXT`",
                .body  = "Use `TEXT` for labels and telemetry—add `.tabular_nums = true` so live numbers never jitter, `IG_ALIGN_BASELINE` to align mixed font sizes cleanly, and `.wrap = true` with `.max_lines` for ellipsis truncation with an automatic full-text tooltip. Reach for `PROSE` whenever a paragraph mixes regular copy with inline ``code`` chips, and `ARC_TEXT` for curved display headings.",
            },
            {
                .num   = "04",
                .title = "Clipboard, multi-script fallback, Color Emoji & IME parity",
                .body  = "`ig_clipboard_set()` and `ig_clipboard_get()` behave identically on native Wayland and in the browser. Native Linux pairs HarfBuzz multi-script fallback and an RGBA8 Color Emoji atlas with Wayland `zwp_text_input_v3` IME anchored directly to the focused caret rect, matching WebAssembly's mobile keyboard and CJK composition proxy.",
            },
        },
        .gotcha_title = "Read doc versions with `ig_sig_get_i32()` and destroy standalone docs",
        .gotcha_body  = "`ig_doc_version_sig()` returns an untyped `ig_sig_t`, so passing it to `ig_get()` is a compile error—always read it with `ig_sig_get_i32()`. Pair every `ig_doc_create()` with `ig_on_cleanup()` calling `ig_doc_destroy()` so closing the view never leaks the document.",
    },

    /* 08: components */
    {
        .chapter_num   = "11",
        .sidebar_label = "11. Components",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Controls, Interactions, Shortcuts & Overlays",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Compose built-in controls & pick surface elevation",
                .body       = "Igni's 66 built-ins cover common app patterns out of the box: `LIST_ITEM` packages leading media, auto-ellipsized text, selection, and hover-reveal actions; `INLINE_EDIT` renames on double-click, `Enter`, or `F2`; `SLIDER` supports slim media rails with buffered progress; and `ICON_BUTTON` offers circular or square hit targets with 70 built-in icons. Buttons and badges carry tactile Stonebreak elevation by default—pass `.flat = true` for zero-elevation flat surfaces in dense toolbars and status bars.",
                .code_title = "rich_controls.c",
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
            {
                .num   = "02",
                .title = "Prefer declarative states over manual pointer listeners",
                .body  = "For rows, cards, and toolbar items, skip hand-rolled hover/press state machines. Set `.interactive = true`, `.active_sig`, `.on_click`, `.on_double_click`, and `.menu_items` directly on `BOX`, and mark trailing row actions with `.show_on_parent_hover = true` so they appear on hover or keyboard focus-within with zero layout shift.",
            },
            {
                .num   = "03",
                .title = "Event propagation, scope-owned timers & unified keymaps",
                .body  = "Pointer and keyboard events flow Capture -> Target -> Bubble across the live scene graph (`ig_node_on()` + `ev->stop_propagation = true`). Schedule repeating or one-shot ticks with `ig_timer_every()` and `ig_timer_after()`—both cancel automatically on unmount. For shortcuts, define each command once in `ig_win_keymap()` to drive hotkeys, formatted tooltips, right-click menus, and the `Ctrl+K` Command Palette together.",
            },
            {
                .num   = "04",
                .title = "Lazy per-window overlays, focus traps & portal containment",
                .body  = "Fetch `ig_win_toasts()`, `ig_win_tooltips()`, `ig_win_menu()`, `ig_win_palette()`, `ig_win_hints()`, and `ig_win_inspector()` on demand—unused services stay at 0 B. `MODAL`, `DRAWER`, and `POPOVER` animate at 144 Hz (snapping in 0 ms under `prefers-reduced-motion`), clamp inside their nearest `.portal_root`, trap `Tab` in modals, and dismiss in predictable `Escape` stack order.",
            },
            {
                .num   = "05",
                .title = "Building your own reusable widgets? See Ch. 18",
                .body  = "When you want to factor repeated UI into custom leaf widgets (`COMPONENT`), slotted `{ ... }` wrappers (`CONTAINER`), or standalone pure-C11 widget libraries decorated via `ig_node_*` handles, continue to Ch. 18 (`#/docs/custom-components`).",
            },
        },
        .gotcha_title = "Label every `ICON_BUTTON` & keep tooltips concise",
        .gotcha_body  = "Every `ICON_BUTTON` requires `.a11y_label` (enforced by `igni lint` and `ig_audit_window()`) and automatically provides a delayed hover and focus tooltip. Pass `.tooltip` only when you want extra phrasing or a shortcut hint like `\"Toggle theme (Ctrl+D)\"`.",
    },

    /* 09: routing */
    {
        .chapter_num   = "12",
        .sidebar_label = "12. Routing & Splitting",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Declarative Routing & Lazy Web Chunks",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Match `:param` paths and `#anchor` headings",
                .body  = "Declare patterns like `\"/docs/:slug\"` in `ROUTER(...)` and read the matched value with `ig_router_param(ctx, \"slug\")`. Navigating to `\"/docs/layout#grid\"` strips the anchor and scrolls smoothly to the matching `ig_router_set_anchor()` node.",
            },
            {
                .num        = "02",
                .title      = "Hash or History mode with automatic Back/Forward",
                .body       = "Use `IG_ROUTE_HASH` (`#/docs/layout`) on static hosts, or `IG_ROUTE_HISTORY` (`/docs/layout`) when your server rewrites routes to `index.html`. Keyboard shortcuts (`Alt+Left`/`Alt+Right`), mouse side buttons, browser history, and scroll restoration work automatically.",
                .code_title = "nav_helpers.c",
                .code       =
                    "ig_router_go(ctx, \"/docs/layout#grid\");\n"
                    "ig_router_replace(ctx, \"/docs/routing\");\n"
                    "if (ig_router_can_back(ctx)) ig_router_back(ctx);\n"
                    "const char *slug = ig_router_param(ctx, \"slug\");",
            },
            {
                .num        = "03",
                .title      = "Split large web routes into side `.wasm` chunks",
                .body       = "Add `.chunk = \"docs\"` on a route and place its source under `chunks/`. `igni build --wasm` compiles it as a shared-memory side module and exports only the symbols it imports—native builds ignore `.chunk` and link everything directly.",
                .code_title = "chunk_docs.c",
                .code       =
                    "__attribute__((visibility(\"default\"), export_name(\"ig_chunk_docs_mount\")))\n"
                    "void ig_chunk_docs_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
                    "    docs_mount_section(ctx, parent, ud);\n"
                    "}",
            },
            {
                .num   = "04",
                .title = "Prefetch chunks on hover and focus",
                .body  = "Set `.prefetch_path` on `NAV_MENU` items (or `ig_router_wire_prefetch()` on buttons) so hovering or tabbing downloads and compiles the side module before the user finishes clicking.",
            },
        },
        .gotcha_title = "Keep chunk-only data inside the chunk file",
        .gotcha_body  = "`ROUTER(...)` deep-copies your route array at mount time, so stack arrays are safe. To shrink your initial `.wasm`, keep heavy route prose, shaders, and view code inside `chunk_*.c` instead of the main shell.",
    },

    /* 10: wcag */
    {
        .chapter_num   = "13",
        .sidebar_label = "13. Accessibility",
        .shell_cmd     = "igni check my_app --routes \"/,#/docs/wcag\" --stress-text",
        .shell_desc    = "Build, lint, stress-test wrapping across viewports, audit contrast and focus, and write contact_sheet.png.",
        .steps_heading = "Making Accessibility Structural and Mechanical",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Keep an accessibility tree alongside every node",
                .body  = "Roles, accessible names, heading levels, and live states live next to your scene graph. On WebAssembly, an incremental ARIA bridge mirrors that tree to the browser DOM automatically.",
            },
            {
                .num   = "02",
                .title = "Audit " IG_BENCH_AUDIT_RULE_COUNT_STR " contrast, focus & geometry rules live",
                .body  = "`ig_audit_window()` checks text and inline code-chip contrast (`>= 4.5:1`), control and focus-ring contrast (`>= 3:1`), `>= 24x24 px` hit targets, non-empty icon labels, horizontal/vertical overflow, portal containment, overlapping siblings, heading order, and mipmapped image blur.",
            },
            {
                .num   = "03",
                .title = "Roadmap toward a complete 1.0 WCAG 2.2 AA gate",
                .body  = "Queued for `1.0`: landmark roles and skip links, `1.5x` text-spacing checks, OS High-Contrast mode, Tab-order vs. visual-order audits, native screen-reader bridges (AT-SPI2, UIA, NSAccessibility), and optional semantic audits.",
            },
            {
                .num        = "04",
                .title      = "Verify zoom, reduced motion & text stress in CI",
                .body       = "Run `igni check --stress-text` on every edit (" IG_BENCH_LINT_MS_STR " lint, " IG_BENCH_VERIFY_FAST_S_STR " verify, " IG_BENCH_AUDIT_EXPLORE_S_STR " stateful explore) and add `--wcag-200` to catch layouts that collide at 200% font scale.",
                .shell_cmd  = "igni check my_app --stress-text && igni verify --bin ./my_app/my_app --dpi 1.0,1.25,1.5 --wcag-200",
                .code_title = "reduced_motion.c",
                .code       =
                    "/* Query or toggle prefers-reduced-motion in C11 to snap custom springs */\n"
                    "if (ig_theme_reduced_motion(ctx)) snap_panel_immediately(panel);\n"
                    "ig_theme_set_reduced_motion(ctx, true);",
            },
        },
        .gotcha_title = "Test at 200% font scale and honor reduced motion",
        .gotcha_body  = "Layouts that look clean at 14px often collide at 28px. Run `igni verify --wcag-200`, snap custom springs whenever `ig_theme_reduced_motion()` is true, and never use muted colors for readable body copy.",
    },

    /* 12: backends */
    {
        .chapter_num   = "14",
        .sidebar_label = "14. Linux & WASM",
        .shell_cmd     = "igni build my_app --release && igni build my_app --wasm --release",
        .shell_desc    = "Compile a stripped native Linux binary and a freestanding WebAssembly bundle from one C11 app.",
        .steps_heading = "How Targets Compile & Stay Small",
        .step_count    = 4u,
        .steps = {
            {
                .num   = "01",
                .title = "Standard system toolchains for every target",
                .body  = "`igni build` invokes `cc`/`clang` + `lld` on Linux (" IG_BENCH_HELLO_LINUX_STR " linking system Wayland, Vulkan, FreeType, and HarfBuzz), static `musl` for the " IG_BENCH_IGNI_MUSL_STR " CLI, and freestanding `clang --target=wasm32 -nostdlib` + `wasm-ld` for WebAssembly.",
            },
            {
                .num   = "02",
                .title = "Pay only for the components you call",
                .body  = "Linker dead-code stripping and LTO remove unused widgets and subsystems (`Core` " IG_BENCH_CORE_WASM_BR_STR " -> `Hello` " IG_BENCH_HELLO_WASM_BR_STR " Brotli). `igni build` also discovers custom shaders and lazy route chunks (" IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli) automatically.",
            },
            {
                .num   = "03",
                .title = "Use `igni build` directly, or link via `pkg-config`",
                .body  = "For standalone apps, `igni build`, `igni run`, and `igni workbench` handle everything without hand-writing build rules. Inside an existing Makefile or CMake repo, link cleanly with `pkg-config --cflags --libs igni` (just like the starter `Makefile` from `igni init`).",
            },
            {
                .num        = "04",
                .title      = "Keep platform I/O behind `ig_async_post()`",
                .body       = "Put Linux sockets/files or browser `fetch()` in a thin platform adapter and deliver results back to the UI thread with `ig_async_post()` so view code stays 100% shared.",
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
        .gotcha_title = "Don't statically link graphics libs, and keep OS headers out of views",
        .gotcha_body  = "Use plain `pkg-config --cflags --libs igni` so Wayland/Vulkan drivers load cleanly, and keep `<unistd.h>` out of shared views (`igni lint` flags it) so freestanding `wasm32` builds stay green.",
    },

    /* 12: igni-cli */
    {
        .chapter_num   = "15",
        .sidebar_label = "15. igni CLI & Agents",
        .shell_cmd     = "igni check my-app --stress-text",
        .shell_desc    = "Build, lint, stress-test layout and typography, audit routes and overlays, and save a visual contact sheet in one pass.",
        .steps_heading = "From New Project to Verified Release",
        .step_count    = 7u,
        .steps = {
            {
                .num       = "01",
                .title     = "Start a Project & Look Up C11 Types (`igni init`, `igni doc`)",
                .body      = "Scaffold a `<igni/short.h>` app with `igni init my-app` (complete with a standalone `Makefile` escape hatch) or pick a `--blueprint` (`ide-inspector`, `media-shader`, `utility-popout`, `data-saas`, `ai-workstation`). Pull the source-generated `<igni/short.h>` cheat-sheet with `igni doc short`, or look up any of the " IG_BENCH_API_SYM_COUNT_STR " API symbols, structs, enums, or callbacks offline in " IG_BENCH_DOC_MS_STR " with `igni doc show`.",
                .shell_cmd = "igni init my-app --blueprint ide-inspector && igni doc short",
            },
            {
                .num       = "02",
                .title     = "Static C11 Analysis Without Broad Greps (`igni index`)",
                .body      = "Run `igni index` on a folder for a zero-daemon map of source files, routes, shaders, and UI labels. Drill in with `outline <file>` (structs, functions, header prototypes, widgets), `refs <sym|.field>` (semantic def/proto/call/callback/field_read/field_write cross-references skipping comments), `callers`/`callees <fn>` (direct calls plus Igni callback registrations), `signals [query]` (creates, reads, writes, and reactive binds), and `includes <file>` (transitive `#include` graph).",
                .shell_cmd = "igni index my-app && igni index callers on_submit my-app && igni index signals my-app",
            },
            {
                .num       = "03",
                .title     = "Build Native Linux & WebAssembly (`igni build`, `igni run`)",
                .body      = "Point `igni build` at an app directory or entry file (with optional `-I`, `-l`, and `--strict`). It follows your local `#include \"...\"` graph across include directories to discover companion `.c` files automatically, emits compact TOON compiler diagnostics, compiles `shaders/*.frag`, and splits lazy `chunks/*.c` for WebAssembly—producing native binaries, atomically-renamed `--mod` `.so` libraries, or `--wasm --release` bundles with zero build boilerplate.",
                .shell_cmd = "igni build my-app --strict && igni run my-app --wasm",
            },
            {
                .num        = "04",
                .title      = "Iterate Live with Hot-Reload (`igni workbench`, `igni ctl`)",
                .body       = "Launch `igni workbench my-app --live` (or `--detach` / `--bare`) to preview your UI with " IG_BENCH_WB_RELOAD_MS_STR " `.so` hot-reload, persistent `on_init` state scopes, a live `PERF` cycle-breaker badge, route preservation, and clean unmount hooks. Inspect bounds, test breakpoints, edit GLSL live (`--shader`), or drive the live window in " IG_BENCH_CTL_MS_STR " via `igni ctl --audit-each --cmd \"...; perf; diagnose\"` and `capture-filmstrip`. `ig_ab_register()` compares variants side by side (zero-cost no-op outside Workbench).",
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
                .title     = "Verify Layout, Contrast & Perf Smells (`igni check`, `igni verify`)",
                .body      = "Run `igni check` on a source folder, a compiled binary, or a standalone `.so` plugin (" IG_BENCH_CHECK_S_STR " on hello_app). In one pass it builds, runs strict lint hygiene, exercises controls and overlays, runs runtime perf-smell gates (`INFINITE_EFFECT_LOOP`, `IDLE_WAKEUP_STORM`, `HOVER_THRASH`, `HOVER_FLASH_DEFECT`, `SCROLL_LAYOUT_THRASH`, `TAB_SWITCH_THRASH`), runs optional `--journey <file.ctl>` motion filmstrips, tests hostile text wrapping (`--stress-text`), auto-discovers `refs/<app>` visual regression baselines (`--no-ref` to skip), and saves a multi-viewport `contact_sheet.png`. Add `--backdrop <png>` for frosted surfaces over a real wallpaper, or `igni verify --wasm` for pixel parity against Chromium and Firefox/Zen.",
                .shell_cmd = "igni check my-app --stress-text",
            },
            {
                .num       = "06",
                .title     = "Catch Perf Smells & Toolchain Drift (`igni lint`, `igni doctor`)",
                .body      = "Run `igni lint --strict-hygiene` across any directory (" IG_BENCH_LINT_MS_STR " across " IG_BENCH_LINT_FILES_STR " files) to catch 1/2-hop `SIGNAL_EFFECT_CYCLE` loops, `TICK_OR_FRAME_REMOUNT`, `ALLOC_IN_HOT_CALLBACK`, `OPAQUE_HOVER_ALPHA_MISMATCH`, oversized files or functions, unbounded dynamic text, UI-thread `popen()`/`system()` stalls, hand-rolled raw-box controls, and OS headers leaking into shared views. `igni doctor` checks compilers, Vulkan/Wayland headers, and WebAssembly tools in " IG_BENCH_DOCTOR_MS_STR ".",
                .shell_cmd = "igni lint --strict-hygiene my-app/ && igni doctor",
            },
            {
                .num        = "07",
                .title      = "Turn Recurring Mistakes into Guardrails (`igni learn` & Lean Agent Hooks)",
                .body       = "When `igni check` or `igni lint` catches a recurring failure, pipe its `--json` output into `igni learn ingest` to track patterns locally, then run `igni learn propose` to draft lint rules or regression tests. Keep AI coding agent setups simple: put `igni` directly on `PATH`, point agents at the shipped `skills/igni-*` reference cards, and reserve hooks strictly for high-signal build and crash invariants rather than brittle regex command denylists.",
                .code_title = "hooks/igni_pretool.sh",
                .code       =
                    "#!/usr/bin/env bash\n"
                    "# Keep hooks minimal: enforce structured `igni build` over ad-hoc module build scripts\n"
                    "case \"$TOOL_CMD\" in\n"
                    "  *\"make \"*\"-mod\"*)\n"
                    "    echo \"Use 'igni build <entry.c> --mod -I src -o build/<name>.so' for TOON diagnostics.\" >&2; exit 2 ;;\n"
                    "esac\n"
                    "# Record recurring failures from CI or local runs:\n"
                    "# igni check my-app --json | igni learn ingest - && igni learn propose",
            },
        },
        .gotcha_title = "Tips for Fast Terminal & Agent Loops",
        .gotcha_body  = "Point `igni index` at your active subdirectory rather than a repo root, and stay on fast default dev builds while iterating. Use the single `contact_sheet.png` from `igni check` instead of manual screenshot loops, and keep `--stress-text` and `--strict-hygiene` enabled so wrapping and contrast issues fail early.",
    },

    /* 14: async-data */
    {
        .chapter_num   = "16",
        .sidebar_label = "16. Async Data & Net",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Five Habits for Glitch-Free Async UI",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Never touch scene nodes from worker threads",
                .body       = "Hand `ig_res_req_t` to your background thread or browser `fetch()` callback, and complete it via `ig_resource_resolve()` or `ig_resource_reject()`—Igni marshals the result onto the UI thread safely.",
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
                .num   = "02",
                .title = "Drop out-of-order responses automatically",
                .body  = "Every refetch bumps a 64-bit generation token. If request #1 returns after request #2 starts, `ig_resource_resolve()` frees the stale payload immediately and leaves the UI untouched.",
            },
            {
                .num   = "03",
                .title = "Keep existing data visible while refreshing",
                .body  = "Refreshing a loaded resource enters `IG_RES_REFRESHING` rather than blanking the screen, so you can keep showing current rows alongside a subtle spinner.",
            },
            {
                .num   = "04",
                .title = "Cancel in-flight work automatically on unmount",
                .body  = "Resources, actions, and channels attach to the active `ig_scope_t`. Navigating away cancels in-flight completions cleanly, and `ig_toast_push_keyed()` prevents duplicate daemon alerts across remounts.",
            },
            {
                .num   = "05",
                .title = "Test real wire framing with chaos replay—not `if (demo_mode)`",
                .body  = "Attach either a live socket (`ig_channel_posix_connect_or_replay()`) or a recorded trace with jitter (`ig_channel_attach_replay_mem()`) to `ig_channel_t`, so development and production exercise the exact same parser.",
            },
        },
        .gotcha_title = "Always pass a `free_data` destructor and debounce search inputs",
        .gotcha_body  = "Supply `free_data` so cancelled payloads never leak, and set `.debounce_ms` on search fields so rapid typing coalesces before hitting your backend.",
    },

    /* 15: platform-apis */
    {
        .chapter_num   = "17",
        .sidebar_label = "17. Images, Time & OS",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Opt-In Platform Layers With Zero Unused Cost",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "GPU textures & zero-layout image effects",
                .body       = "Upload RGBA8 pixels once, bind lifetime to the current scope with `ig_image_own_in_scope()`, and animate blur, saturation, or tint via `ig_node_set_image_fx()` without triggering layout.",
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
                .num   = "02",
                .title = "Composite zero-copy external surfaces",
                .body  = "Video players, cameras, and 3D viewports can feed GPU frames straight into the scene graph without CPU copies using `IG_EXT_IMAGE_DMABUF`, `IG_EXT_IMAGE_VK_IMAGE`, or `IG_EXT_IMAGE_WEB_HANDLE`.",
            },
            {
                .num   = "03",
                .title = "Deterministic calendar math without `<time.h>`",
                .body  = "`ig_temporal.h` provides O(1) Gregorian date arithmetic, ISO week numbers, end-of-month clamping (`Jan 31 + 1 month -> Feb 28/29`), and ISO parsing—portable across Linux and freestanding WebAssembly.",
            },
            {
                .num        = "04",
                .title      = "Check `ig_os_capabilities()` before calling OS hooks",
                .body       = "Query capability bits for file dialogs, file drops, window chrome, notifications, tray icons, and preferences so apps use XDG portals on Linux and native browser APIs in WebAssembly cleanly.",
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
        .gotcha_title = "Attach every GPU texture to a scope",
        .gotcha_body  = "Opt-in subsystems live in isolated translation units so minimal apps pay 0 bytes. Whenever you create a GPU image, call `ig_image_own_in_scope()` so leaving a route frees VRAM automatically.",
    },

    /* 16: canvas-motion */
    {
        .chapter_num   = "18",
        .sidebar_label = "18. Canvas & Motion",
        .shell_cmd     = NULL,
        .shell_desc    = NULL,
        .steps_heading = "Immediate 2D Drawing, Vectors & Paint-Only Motion",
        .step_count    = 5u,
        .steps = {
            {
                .num        = "01",
                .title      = "Draw directly inside a retained layout slot (`CANVAS_2D`)",
                .body       = "Mount one `CANVAS_2D` inside any Flex or Grid cell. Its `on_paint` callback streams curves, shapes, text, images, and hit regions straight into the frame render plan with zero heap allocations.",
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
                .title      = "Add pan & cursor-anchored zoom with `ig_viewport_2d_t`",
                .body       = "Attach an `ig_viewport_2d_t` camera to handle drag panning, wheel zoom, and pinch zoom automatically, and call `ig_viewport_fit_rect_ctx()` when toolbar buttons reset or frame the scene.",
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
                .title      = "Author custom 24x24 vector icons",
                .body       = "Pass an `ig_vec_paint_fn` to `.on_paint_vec` on any button. Strokes default to `IG_STROKE_VIEWBOX` with an optical `1.05 px` hairline floor so custom icons stay crisp at small toolbar sizes.",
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
                .title      = "Animate on paint properties: springs & FLIP glides",
                .body       = "`ig_anim.h` drives springs, tonal hovers, and FLIP reorder glides strictly on GPU paint properties—never triggering per-frame layout—and snaps cleanly to 0 ms whenever `ig_theme_reduced_motion()` is active.",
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
                .title      = "Smooth low-rate telemetry & audio streams (`ig_smooth.h`)",
                .body       = "30 Hz telemetry or audio spectrum packets look stepped on 144 Hz displays. Filter them in continuous time with `ig_smooth_bank_t`, `ig_peak_hold_t`, and monotonic `ig_phase_accum_t` so bars and waveforms glide smoothly at any refresh rate.",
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
        .gotcha_title = "Keep `on_paint` pure, zero-allocation, and layout-free",
        .gotcha_body  = "`on_paint` runs after layout is solved. Never allocate heap memory or mutate scene nodes inside it; store state in `STATE(ctx, T)` and bump `.watch_sig` from event handlers to trigger a paint-only redraw.",
    },

    /* 17: native-ux-craft */
    {
        .chapter_num   = "19",
        .sidebar_label = "19. Native UX Craft",
        .shell_cmd     = "igni check my-app --stress-text",
        .shell_desc    = "Run static perf-smell lint plus runtime hover-flash, idle-wakeup, and scroll/tab thrash gates in one command.",
        .steps_heading = "Four Habits That Make Native Apps Feel Effortless",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Step opaque cards cleanly and animate on the GPU",
                .body       = "Never pair an opaque `IG_TOK_SURFACE_CARD` background with translucent `IG_TOK_SURFACE_HOVER`—interpolating alpha from `1.0` down to `0.08` causes a visible grey flash. Pair opaque cards with `.hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER`, add `.hover_lift_px = 1.5f..2.0f` and `.press_scale = 0.985f`, and let premultiplied GPU interpolation run with zero layout passes.",
                .code_title = "craft/opaque_hover_card.c",
                .code       =
                    "BOX(.bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,\n"
                    "    .hover_lift_px = 2.0f, .press_scale = 0.985f, .enter_trans = IG_TRANS_FADE_UP,\n"
                    "    .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,\n"
                    "    .interactive = true, .on_click = on_select, .ud = item) {\n"
                    "    TEXT(item->title, .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS);\n"
                    "}",
            },
            {
                .num        = "02",
                .title      = "Keep async views alive with GPU shimmer and keyed SWR caching",
                .body       = "Static grey boxes feel frozen. `SKELETON` renders a synchronized world-space diagonal `IG_BG_SHIMMER` sweep across Vulkan, WebGPU, and WebGL2 (freezing calmly under reduced motion). Pair it with `ig_resource_desc_t.cache_cap` and `RESOURCE_VIEW(.transition = IG_TRANS_FADE_UP)` so revisiting a tab renders in `0 ms` while background revalidation shows a subtle 2px hairline shimmer bar.",
                .code_title = "craft/swr_resource_tabs.c",
                .code       =
                    "ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){\n"
                    "    .source_sig        = active_tab.sig,\n"
                    "    .fetch             = fetch_section,\n"
                    "    .cache_cap         = 4u,\n"
                    "    .revalidate_on_hit = false,\n"
                    "    .ud                = app,\n"
                    "});\n"
                    "RESOURCE_VIEW(.resource = res, .mount_ready = mount_section,\n"
                    "              .transition = IG_TRANS_FADE_UP, .ud = app);",
            },
            {
                .num        = "03",
                .title      = "Reserve solid buttons for the primary CTA and unwind Escape in LIFO order",
                .body       = "Keep one solid accent button (`IG_BTN_SOLID`) for the main action and style secondary toggles (Like, Pin, Shuffle, More) as flat ghost icons (`IG_BTN_GHOST`, `.flat = true`) that stay transparent and tint their silhouette when active. On wide desktop screens, surface frequent row actions inline with `.show_on_parent_hover = true` and `.stop_click_propagation = true`, and register `ig_on_escape()` so nested drawers and sub-views unwind one layer at a time.",
                .code_title = "craft/hierarchy_and_escape.c",
                .code       =
                    "ICON_BUTTON(.icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT,\n"
                    "            .shape = IG_BTN_CIRCLE, .a11y_label = \"Play\", .action = app->act_play);\n"
                    "ICON_BUTTON(.icon = IG_ICON_STAR, .variant = IG_BTN_GHOST, .flat = true,\n"
                    "            .tone = IG_TONE_SUCCESS, .active_sig = app->pinned.sig,\n"
                    "            .a11y_label = \"Pin offline\", .action = app->act_pin);\n"
                    "ig_on_escape(ctx, win, on_unwind_layer, app);",
            },
            {
                .num        = "04",
                .title      = "Catch render-loop thrash at build time instead of by feel",
                .body       = "Keep 60 Hz continuous visual motion (like a spinning vinyl disc or shader uniform) in `ig_on_frame` mutating transforms directly with `ig_node_set_transform()` instead of writing a signal every frame. Run `igni lint --strict-hygiene` and `igni check` to catch effect cycles, opaque hover alpha mismatches, idle wakeup storms, hover flashes, and scroll/tab layout thrash automatically.",
                .code_title = "craft/direct_frame_transform.c",
                .code       =
                    "static void on_spin_frame(ig_ctx_t *ctx, double now_ms, double dt, void *ud) {\n"
                    "    (void)now_ms; player_t *p = (player_t *)ud;\n"
                    "    if (ig_theme_reduced_motion(ctx) || !ig_node_is_alive(ctx, p->disc)) return;\n"
                    "    p->rot_rad += (float)dt * 0.45f;\n"
                    "    ig_affine2d_t tf = ig_affine_identity(); tf.rot_rad = p->rot_rad;\n"
                    "    ig_node_set_transform(ctx, p->disc, tf); /* 0 signals, 0 layout passes */\n"
                    "}",
            },
        },
        .gotcha_title = "Never write a signal subscribed by the same effect, and never drive 60 Hz visuals through signals",
        .gotcha_body  = "Writing back to a signal your effect reads triggers a cascade up to the cycle breaker (flagged live by Workbench's `PERF` badge and statically by `SIGNAL_EFFECT_CYCLE`). Use monotonic sequence counters or `IG_UNTRACK(ctx)` for one-way side effects, and update continuous 60 Hz transforms directly in `ig_on_frame()`.",
    },

    /* 18: custom-components */
    {
        .chapter_num   = "20",
        .sidebar_label = "20. Custom Components",
        .shell_cmd     = "igni doc show custom-components",
        .shell_desc    = "Read the offline C11 custom component, slotted container, and decorator reference in your terminal.",
        .steps_heading = "Four Habits for Clean C11 Widget Libraries",
        .step_count    = 4u,
        .steps = {
            {
                .num        = "01",
                .title      = "Author leaf widgets with `COMPONENT`",
                .body       = "`COMPONENT(fn, spec_t, ctx, s)` gives your builder two guarantees automatically: `s` always points to a valid zero-initialized `spec_t` (so empty `STAT_PILL()` calls compile cleanly under `-std=c11 -Wpedantic`), and the function returns its newly mounted root `ig_node_t`—or `IG_NODE_NULL` if it returns early.",
                .code_title = "widgets/leaf_component.c",
                .code       =
                    "typedef struct { const char *label; ig_sig_t val_sig; } stat_pill_t;\n"
                    "\n"
                    "COMPONENT(build_stat_pill, stat_pill_t, ctx, s) {\n"
                    "    ROW(.gap = rem(0.40f), .pad = pad_xy_rem(0.60f, 0.35f),\n"
                    "        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f) {\n"
                    "        TEXT(s->label ? s->label : \"Stat\", .role = IG_TYPE_SMALL, .wrap = true);\n"
                    "        BADGE(.label_sig = s->val_sig, .tone = IG_TONE_ACCENT, .flat = true);\n"
                    "    }\n"
                    "}\n"
                    "#define STAT_PILL(...) CALL_COMPONENT(build_stat_pill, stat_pill_t, __VA_ARGS__)",
            },
            {
                .num        = "02",
                .title      = "Wrap caller children with slotted `CONTAINER` builders",
                .body       = "When a widget frames caller-provided children—a collapsible section, toolbar shell, or inspector group—use `CONTAINER(fn, spec_t, ctx, s)`. Mount your outer chrome, create the inner layout node where children belong, and `return slot;`. Returning `IG_NODE_NULL` skips the caller's `{ ... }` block cleanly.",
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
                .title      = "Keep specs slim—compose behavior with `ig_node_*` decorators",
                .body       = "Resist copying `.tooltip`, `.on_click`, `.menu_items`, or `.accent_sig` onto every widget struct. Return `ig_node_t` and let call sites attach tooltips, clicks, right-click menus, hover-reveal, or subtree accents externally—keeping custom structs focused strictly on domain data.",
                .code_title = "widgets/node_decorators.c",
                .code       =
                    "ig_node_t pill = STAT_PILL(.label = \"VRAM\", .val_sig = s->vram_txt.sig);\n"
                    "ig_node_set_tooltip(ctx, pill, \"Click to solo GPU; right-click for actions\");\n"
                    "ig_node_on_click(ctx, pill, on_solo_gpu, s);\n"
                    "ig_node_set_menu(ctx, pill, k_gpu_menu, 3u);",
            },
            {
                .num        = "04",
                .title      = "Scope-owned state & collision-free public `.h` headers",
                .body       = "Allocate private widget state with `STATE(ctx, T)` and release external handles in `ig_on_cleanup()` so unmount is automatic. When publishing a reusable `.h` library header, include `<igni/igni.h>` (never `<igni/short.h>`) and export prefixed `IG_CALL_COMPONENT` / `IG_CALL_CONTAINER` macros; inside `.c` implementation files, pass explicit `ig_ctx_t *ctx` and open `VIEW(ctx)`.",
                .code_title = "include/my_widgets.h",
                .code       =
                    "#include <igni/igni.h> /* 100% prefixed public header ABI */\n"
                    "\n"
                    "typedef struct { const char *title; ig_len_t max_w; } my_panel_t;\n"
                    "ig_node_t my_build_panel(ig_ctx_t *ctx, const my_panel_t *spec);\n"
                    "#define MY_PANEL(...) IG_CALL_CONTAINER(my_build_panel, my_panel_t, __VA_ARGS__)",
            },
        },
        .gotcha_title = "Keep `<igni/short.h>` out of public headers and never pass `_ig_ctx`",
        .gotcha_body  = "Shared `.h` headers should only include `<igni/igni.h>` so short names like `BOX` or `TEXT` never collide with downstream code. In `.c` files, pass explicit `ig_ctx_t *ctx` to helpers and open `VIEW(ctx)` inside the callee instead of leaking `_ig_ctx` into signatures.",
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
