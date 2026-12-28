/*
 * Phase 2A-1 Verification Suite:
 * - Core DX: .icon_sig (0 layout passes), scoped ig_doc_t (0 leaks), ig_memo_fmt_* / ig_fmt_sig
 * - Zero-churn reactive IG_TABLE (.cell_sigs & ig_table_set_cell_sig)
 * - 100k-row virtualized IG_DATA_GRID (O(visible) nodes, scroll perf, drag resize, sort, keyboard nav)
 * - Transport-agnostic ig_resource_t (full state machine, stale cancellation, mid-flight scope dispose)
 * - IG_SKELETON, IG_SPINNER, IG_ALERT, IG_EMPTY_STATE + full ig_audit_window matrix (Dark/Light, 310..1280px, reduced-motion)
 */

#include <igni/igni.h>
#include <igni/short.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            g_pass++; \
        } else { \
            g_fail++; \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

static void click_center(ig_ctx_t *ctx, ig_win_t win, ig_node_t node) {
    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    ig_input_pointer_move(ctx, win, cx, cy, 0u);
    ig_input_pointer_down(ctx, win, cx, cy, 0u, 0u);
    ig_input_pointer_up(ctx, win, cx, cy, 0u, 10u);
}

static uint32_t run_audit_check(const ig_ctx_t *ctx, ig_win_t win, const char *tag) {
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    if (rep.count > 0u) {
        fprintf(stderr, "AUDIT [%s]: %u issue(s)\n", tag, (unsigned)rep.count);
        for (uint32_t i = 0u; i < rep.count; i++) {
            fprintf(stderr, "  - %s (measured=%.2f req=%.2f): %s\n",
                    ig_audit_code_name(rep.issues[i].code),
                    (double)rep.issues[i].measured,
                    (double)rep.issues[i].required,
                    rep.issues[i].detail);
        }
    }
    uint32_t cnt = rep.count;
    ig_audit_report_free(&rep);
    return cnt;
}

/* ==================== 1. Core DX: .icon_sig, Scoped ig_doc_t, Reactive Formatters ==================== */

static void test_core_dx_ergonomics(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    ig_win_t win = ig_win_create(ctx, "DX Test", 960.0f, 640.0f, 1.0f);

    ig_sig_i32_t  ic_sig    = ig_tsig_i32(ctx, (int32_t)IG_ICON_PLAY);
    ig_sig_i32_t  ic_sig2   = ig_tsig_i32(ctx, (int32_t)IG_ICON_NONE);
    ig_sig_i32_t  tone_sig  = ig_tsig_i32(ctx, (int32_t)IG_TONE_ACCENT);
    ig_sig_i32_t  count_sig = ig_tsig_i32(ctx, 7);
    ig_sig_f32_t  cpu_sig   = ig_tsig_f32(ctx, 42.5f);
    ig_sig_bool_t live_sig  = ig_tsig_bool(ctx, true);
    ig_sig_str_t  user_sig  = ig_tsig_str(ctx, "ada");

    ig_sig_str_t fmt_i32  = ig_tmemo_fmt_i32(ctx, count_sig, "Rows: %d");
    ig_sig_str_t fmt_f32  = ig_tmemo_fmt_f32(ctx, cpu_sig, "CPU %.1f%%");
    ig_sig_str_t fmt_bool = ig_tmemo_fmt_bool(ctx, live_sig, "Streaming", "Paused");
    ig_sig_t     fmt_poly = ig_fmt_sig(ctx, user_sig.sig, "User: %s");
    ig_sig_t     fmt_def  = ig_fmt_sig(ctx, count_sig.sig, NULL);

    CHECK(strcmp(ig_get(ctx, fmt_i32), "Rows: 7") == 0, "ig_memo_fmt_i32 initial");
    CHECK(strcmp(ig_get(ctx, fmt_f32), "CPU 42.5%") == 0, "ig_memo_fmt_f32 initial");
    CHECK(strcmp(ig_get(ctx, fmt_bool), "Streaming") == 0, "ig_memo_fmt_bool initial");
    CHECK(strcmp(ig_sig_get_str(ctx, fmt_poly), "User: ada") == 0, "ig_fmt_sig str initial");
    CHECK(strcmp(ig_sig_get_str(ctx, fmt_def), "7") == 0, "ig_fmt_sig default i32");

    ig_node_t btn = IG_NODE_NULL;
    ig_node_t ibtn = IG_NODE_NULL;
    ig_node_t txt_node = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_y = IG_CENTER }) {
                btn = IG_BUTTON(&(ig_btn_t){
                    .label_sig = fmt_bool.sig,
                    .icon_sig  = ic_sig.sig,
                    .tone_sig  = tone_sig.sig,
                    .variant   = IG_BTN_TINTED,
                });
                ibtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon_sig   = ic_sig2.sig,
                    .a11y_label = "Toggle status icon",
                    .variant    = IG_BTN_SURFACE,
                });
            }
            txt_node = IG_TEXT_SIG(fmt_f32.sig, &(ig_text_t){ .role = IG_TYPE_BODY, .fixed_box = true });
            TEXT_SIG(fmt_i32.sig, .role = IG_TYPE_SMALL);
        }
    }

    CHECK(ig_layout_solve(ctx, win), "initial layout runs");
    uint32_t nodes_before  = ig_node_alive_count(ctx);
    uint32_t passes_before = ig_layout_pass_count(ctx);

    /* Mutate .icon_sig on BOTH IG_BUTTON and IG_ICON_BUTTON -> MUST be paint-only (layout_passes_delta == 0!) */
    ig_set(ctx, ic_sig, (int32_t)IG_ICON_PAUSE);
    ig_set(ctx, ic_sig2, (int32_t)IG_ICON_CHECK);
    ig_set(ctx, tone_sig, (int32_t)IG_TONE_SUCCESS);
    bool ran_layout = ig_layout_solve(ctx, win);
    CHECK(!ran_layout, ".icon_sig + .tone_sig update skips layout");
    CHECK(ig_layout_pass_count(ctx) - passes_before == 0u, ".icon_sig layout_passes_delta == 0");
    CHECK(ig_node_alive_count(ctx) == nodes_before, ".icon_sig produces 0 node churn");
    CHECK(!ig_node_is_null(btn) && !ig_node_is_null(ibtn), "buttons alive");

    /* Update formatted memos and verify reactive propagation */
    ig_set(ctx, count_sig, 128);
    ig_set(ctx, cpu_sig, 91.3f);
    ig_set(ctx, live_sig, false);
    ig_set(ctx, user_sig, "linus");
    CHECK(strcmp(ig_get(ctx, fmt_i32), "Rows: 128") == 0, "ig_memo_fmt_i32 updated");
    CHECK(strcmp(ig_get(ctx, fmt_f32), "CPU 91.3%") == 0, "ig_memo_fmt_f32 updated");
    CHECK(strcmp(ig_get(ctx, fmt_bool), "Paused") == 0, "ig_memo_fmt_bool updated");
    CHECK(strcmp(ig_sig_get_str(ctx, fmt_poly), "User: linus") == 0, "ig_fmt_sig str updated");
    CHECK(strcmp(ig_node_get_text(ctx, txt_node), "CPU 91.3%") == 0, "IG_TEXT_SIG bound node updated");

    /* Automatic scope-owned ig_doc_t: auto-freed on scope disposal (0 leaks under ASan+LSan!) */
    ig_scope_t child = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, child);
    ig_doc_t d1 = ig_doc_create_in_scope(ctx, "hello scoped doc");
    ig_doc_t d2 = ig_doc_create_scoped(ctx, "early manual free");
    ig_scope_pop(ctx);

    CHECK(ig_doc_is_alive(ctx, d1), "scoped doc d1 alive");
    CHECK(ig_doc_is_alive(ctx, d2), "scoped doc d2 alive");
    ig_doc_insert(ctx, d1, 16u, "!", 1u, 100u);
    CHECK(ig_doc_len(ctx, d1) == 17u, "scoped doc editable");

    /* Manually destroy d2 early -> scope disposal must remain idempotent with 0 double-free */
    ig_doc_destroy(ctx, d2);
    CHECK(!ig_doc_is_alive(ctx, d2), "d2 destroyed early");

    ig_scope_dispose(ctx, child);
    CHECK(!ig_doc_is_alive(ctx, d1), "d1 automatically destroyed when owning scope disposed");
    CHECK(!ig_doc_is_alive(ctx, d2), "d2 remains dead after scope disposal");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. Zero-Churn Fine-Grained Reactive IG_TABLE ==================== */

static void test_reactive_table_zero_churn(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Reactive Table", 900.0f, 600.0f, 1.0f);

    ig_table_col_t cols[3] = {
        { .title = "Service", .weight = 1.5f, .sortable = true },
        { .title = "CPU",     .weight = 1.0f, .sortable = true },
        { .title = "Mem",     .weight = 1.0f, .sortable = true },
    };
    const char *static_cells[6] = {
        "vulkan-worker", "12.0%", "240 MiB",
        "audio-mixer",   "4.5%",  "82 MiB",
    };
    ig_sig_str_t cpu0 = ig_tsig_str(ctx, "12.0%");
    ig_sig_str_t cpu1 = ig_tsig_str(ctx, "4.5%");
    ig_sig_str_t mem1 = ig_tsig_str(ctx, "82 MiB");

    ig_sig_t cell_sigs[6] = {
        IG_SIG_NULL, cpu0.sig, IG_SIG_NULL,
        IG_SIG_NULL, cpu1.sig, IG_SIG_NULL,
    };

    ig_sig_i32_t sort_col = ig_tsig_i32(ctx, -1);
    ig_sig_bool_t sort_asc = ig_tsig_bool(ctx, true);
    ig_node_t tbl = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.0f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            tbl = IG_TABLE(&(ig_table_t){
                .cols       = cols,
                .col_count  = 3u,
                .cells      = static_cells,
                .cell_sigs  = cell_sigs,
                .row_count  = 2u,
                .sort_col   = sort_col.sig,
                .sort_asc   = sort_asc.sig,
                .a11y_label = "Telemetry table",
            });
        }
    }

    /* Also bind a signal dynamically via ig_table_set_cell_sig */
    CHECK(ig_table_set_cell_sig(ctx, tbl, 1u, 2u, mem1.sig), "ig_table_set_cell_sig succeeded");
    CHECK(ig_layout_solve(ctx, win), "table initial layout solved");

    uint32_t nodes_before  = ig_node_alive_count(ctx);
    uint32_t passes_before = ig_layout_pass_count(ctx);

    /* Burst 50 telemetry updates on signal-bound cells -> 0 node churn & 0 layout passes! */
    for (int i = 0; i < 50; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d.%d%%", 10 + (i % 80), i % 10);
        ig_set(ctx, cpu0, buf);
        snprintf(buf, sizeof(buf), "%d MiB", 80 + i);
        ig_set(ctx, mem1, buf);
        (void)ig_layout_solve(ctx, win);
    }
    CHECK(ig_node_alive_count(ctx) == nodes_before, "reactive IG_TABLE 0 node churn");
    CHECK(ig_layout_pass_count(ctx) - passes_before == 0u, "reactive IG_TABLE paint-only 0 layout passes");

    /* Sort by CPU ascending -> row 1 ("4.5%") moves to visual row 0, row 0 moves to visual row 1 */
    ig_set(ctx, sort_col, 1);
    (void)ig_layout_solve(ctx, win);

    /* Live update after sort MUST still target the exact sorted visual row with 0 node churn */
    uint32_t nodes_post_sort = ig_node_alive_count(ctx);
    ig_set(ctx, cpu1, "5.2%");
    ig_set(ctx, mem1, "96 MiB");
    CHECK(ig_node_alive_count(ctx) == nodes_post_sort, "post-sort reactive update 0 node churn");
    CHECK(run_audit_check(ctx, win, "reactive_table") == 0u, "reactive IG_TABLE 0 audit issues");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. 100k-Row Virtualized IG_DATA_GRID ==================== */

typedef struct {
    int32_t  sort_col;
    bool     sort_asc;
    uint32_t sort_events;
    int32_t  last_selected;
    int32_t  last_activated;
    uint32_t resize_events;
    uint32_t last_resized_col;
    float    last_resized_w;
    uint32_t bind_calls;
    int32_t  live_tick;
    ig_sig_str_t row0_live_sig;
} dg_test_state_t;

static void dg_on_bind_row(ig_ctx_t *ctx, const ig_data_grid_row_t *row,
                           uint32_t row_index, void *ud) {
    dg_test_state_t *st = (dg_test_state_t *)ud;
    st->bind_calls++;

    uint32_t logical_id = st->sort_asc ? row_index : (99999u - row_index);
    char b0[32], b1[48], b2[32], b3[32];
    snprintf(b0, sizeof(b0), "#%06u", logical_id);
    snprintf(b1, sizeof(b1), "worker-%05u", logical_id);
    snprintf(b2, sizeof(b2), "%.1f%%", (double)((logical_id * 7u + (uint32_t)st->live_tick) % 1000u) / 10.0);
    snprintf(b3, sizeof(b3), "%u MiB", 16u + (logical_id % 512u));

    ig_data_grid_cell_set_text(ctx, row, 0u, b0);
    ig_data_grid_cell_set_text(ctx, row, 1u, b1);
    if (row_index == 0u && !ig_sig_is_null(st->row0_live_sig.sig)) {
        ig_data_grid_cell_bind_sig(ctx, row, 2u, st->row0_live_sig.sig);
    } else {
        ig_data_grid_cell_set_text(ctx, row, 2u, b2);
    }
    ig_data_grid_cell_set_text(ctx, row, 3u, b3);
}

static void dg_on_sort(ig_ctx_t *ctx, int32_t col, bool asc, void *ud) {
    (void)ctx;
    dg_test_state_t *st = (dg_test_state_t *)ud;
    st->sort_col = col;
    st->sort_asc = asc;
    st->sort_events++;
}

static void dg_on_select(ig_ctx_t *ctx, int32_t row, void *ud) {
    (void)ctx;
    dg_test_state_t *st = (dg_test_state_t *)ud;
    st->last_selected = row;
}

static void dg_on_activate(ig_ctx_t *ctx, int32_t row, void *ud) {
    (void)ctx;
    dg_test_state_t *st = (dg_test_state_t *)ud;
    st->last_activated = row;
}

static void dg_on_resize(ig_ctx_t *ctx, uint32_t col, float new_w_rem, void *ud) {
    (void)ctx;
    dg_test_state_t *st = (dg_test_state_t *)ud;
    st->resize_events++;
    st->last_resized_col = col;
    st->last_resized_w   = new_w_rem;
}

static void test_datagrid_100k(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "DataGrid 100k", 1280.0f, 760.0f, 1.0f);

    dg_test_state_t st;
    memset(&st, 0, sizeof(st));
    st.sort_col       = -1;
    st.sort_asc       = true;
    st.last_selected  = -1;
    st.last_activated = -1;
    st.row0_live_sig  = ig_tsig_str(ctx, "11.1%");

    ig_sig_i32_t total_sig = ig_tsig_i32(ctx, 100000);
    ig_sig_i32_t ver_sig   = ig_tsig_i32(ctx, 1);

    ig_data_grid_col_t cols[4] = {
        { .title = "ID",     .width_rem = 8.0f,  .min_width_rem = 5.0f, .max_width_rem = 18.0f, .sortable = true,  .resizable = true },
        { .title = "Worker", .flex = 1.5f,       .min_width_rem = 8.0f, .max_width_rem = 32.0f, .sortable = true,  .resizable = true },
        { .title = "CPU",    .width_rem = 7.5f,  .min_width_rem = 5.0f, .max_width_rem = 16.0f, .align = IG_TEXT_RIGHT, .sortable = true, .resizable = true },
        { .title = "Memory", .flex = 1.0f,       .min_width_rem = 6.0f, .max_width_rem = 20.0f, .align = IG_TEXT_RIGHT, .sortable = false, .resizable = false },
    };

    ig_data_grid_nodes_t dg_nodes = { IG_NODE_NULL, IG_NODE_NULL, NULL };

    MOUNT_WIN(ctx, win) {
        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.0f), .gap = rem(0.5f),
            .bg_tok = IG_TOK_SURFACE_BASE) {
            dg_nodes = DATA_GRID(
                .cols           = cols,
                .col_count      = 4u,
                .row_count_sig  = total_sig.sig,
                .data_version   = ver_sig.sig,
                .row_height_rem = 2.25f,
                .overscan       = 3u,
                .h              = rem(22.0f),
                .on_bind_row    = dg_on_bind_row,
                .on_sort        = dg_on_sort,
                .on_select      = dg_on_select,
                .on_activate    = dg_on_activate,
                .on_col_resize  = dg_on_resize,
                .ud             = &st,
                .a11y_label     = "100k telemetry grid",
            );
        }
    }

    CHECK(dg_nodes.grid != NULL, "IG_DATA_GRID created");
    CHECK(ig_layout_solve(ctx, win), "IG_DATA_GRID initial layout solved");

    /* 1. Verify O(visible) mounted rows out of 100,000! */
    uint32_t mounted = ig_data_grid_mounted_count(dg_nodes.grid);
    uint32_t total_nodes = ig_node_alive_count(ctx);
    CHECK(mounted > 5u && mounted <= 32u, "100k DataGrid mounts only O(visible) rows");
    CHECK(total_nodes < 400u, "100k DataGrid total live scene nodes stays tiny (<400 vs 100k rows)");

    /* 2. Scroll across 100,000 rows: verify pool reuse (0 node churn after warm) & accurate visible window */
    ig_data_grid_scroll_to_row(ctx, dg_nodes.grid, 50000u);
    (void)ig_layout_solve(ctx, win);
    uint32_t nodes_at_50k = ig_node_alive_count(ctx);
    uint32_t fv_50k = ig_data_grid_first_visible(dg_nodes.grid);
    uint32_t lv_50k = ig_data_grid_last_visible(dg_nodes.grid);
    CHECK(fv_50k <= 50000u && lv_50k >= 50000u, "scroll_to_row(50000) covers row 50000");

    /* Rapid scroll sweep across the entire 100k dataset */
    for (uint32_t step = 0u; step < 100u; step++) {
        uint32_t target = (step * 997u) % 100000u;
        ig_data_grid_scroll_to_row(ctx, dg_nodes.grid, target);
    }
    ig_data_grid_scroll_to_row(ctx, dg_nodes.grid, 0u);
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_node_alive_count(ctx) <= nodes_at_50k + 40u, "100-jump 100k scroll bounds node pool O(visible)");
    uint32_t stable_nodes = ig_node_alive_count(ctx);

    /* 3. Live data refresh (data_version + signal-backed cell): 0 node churn! */
    uint32_t binds_before = st.bind_calls;
    st.live_tick = 42;
    ig_set(ctx, ver_sig, 2);
    CHECK(st.bind_calls > binds_before, "data_version bump rebinds visible rows");
    CHECK(ig_node_alive_count(ctx) == stable_nodes, "data_version refresh causes 0 node churn");

    /* Signal-backed cell on row 0 updates paint-only with 0 layout passes & 0 node churn! */
    (void)ig_layout_solve(ctx, win);
    uint32_t passes_pre_sig = ig_layout_pass_count(ctx);
    ig_set(ctx, st.row0_live_sig, "88.9%");
    bool ran_cell_layout = ig_layout_solve(ctx, win);
    CHECK(!ran_cell_layout && ig_layout_pass_count(ctx) == passes_pre_sig,
          "DataGrid signal-backed cell updates with 0 layout passes");
    CHECK(ig_node_alive_count(ctx) == stable_nodes, "DataGrid signal-backed cell causes 0 node churn");

    /* 4. Interactive column drag-to-resize (with IG_CURSOR_EW_RESIZE & min/max clamping) */
    ig_node_t rh0 = ig_data_grid_resize_handle(dg_nodes.grid, 0u);
    CHECK(!ig_node_is_null(rh0), "column 0 resize handle exists");
    CHECK(ig_node_get_style(ctx, rh0)->cursor == IG_CURSOR_EW_RESIZE,
          "resize handle has IG_CURSOR_EW_RESIZE cursor");

    float w0_before = ig_data_grid_col_width_rem(dg_nodes.grid, 0u);
    ig_rect_t rhr = ig_node_rect(ctx, rh0);
    float rx = rhr.x + rhr.w * 0.5f;
    float ry = rhr.y + rhr.h * 0.5f;
    uint32_t sorts_before_drag = st.sort_events;

    /* Drag right by +56px (+4rem at 14px rem) */
    ig_input_pointer_move(ctx, win, rx, ry, 0u);
    ig_input_pointer_down(ctx, win, rx, ry, 0u, 0u);
    ig_input_pointer_move(ctx, win, rx + 56.0f, ry, 10u);
    ig_input_pointer_up(ctx, win, rx + 56.0f, ry, 0u, 20u);
    (void)ig_layout_solve(ctx, win);

    float w0_after = ig_data_grid_col_width_rem(dg_nodes.grid, 0u);
    CHECK(w0_after > w0_before + 2.5f, "drag resize widened column 0");
    CHECK(st.resize_events == 1u && st.last_resized_col == 0u, "on_col_resize callback fired");
    CHECK(st.sort_events == sorts_before_drag, "drag resize did not spuriously trigger sort");

    /* Clamp checks: drag way past max (18rem) and way below min (5rem) */
    ig_data_grid_set_col_width_rem(ctx, dg_nodes.grid, 0u, 999.0f);
    CHECK(fabsf(ig_data_grid_col_width_rem(dg_nodes.grid, 0u) - 18.0f) < 0.01f, "col max clamp honored");
    ig_data_grid_set_col_width_rem(ctx, dg_nodes.grid, 0u, 0.5f);
    CHECK(fabsf(ig_data_grid_col_width_rem(dg_nodes.grid, 0u) - 5.0f) < 0.01f, "col min clamp honored");
    ig_data_grid_set_col_width_rem(ctx, dg_nodes.grid, 0u, 8.0f);
    (void)ig_layout_solve(ctx, win);

    /* 5. Clickable column sorting (ascending -> descending -> switch column) + WCAG 1.3.1 a11y sort labels */
    ig_node_t hdr0 = ig_data_grid_header_node(dg_nodes.grid, 0u);
    ig_node_t hdr2 = ig_data_grid_header_node(dg_nodes.grid, 2u);
    click_center(ctx, win, hdr0);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_sort_col_sig(dg_nodes.grid)) == 0, "sort col 0 selected");
    CHECK(ig_sig_get_bool(ctx, ig_data_grid_sort_asc_sig(dg_nodes.grid)) == true, "sort col 0 asc");
    {
        ig_a11y_info_t hinfo;
        CHECK(ig_a11y_get_info(ctx, hdr0, &hinfo) && strstr(hinfo.label, "sorted ascending") != NULL &&
              strcmp(hinfo.value_str, "ascending") == 0,
              "DataGrid sortable header reflects ascending sort state in a11y label & value");
    }
    click_center(ctx, win, hdr0);
    CHECK(ig_sig_get_bool(ctx, ig_data_grid_sort_asc_sig(dg_nodes.grid)) == false, "sort col 0 toggled desc");
    {
        ig_a11y_info_t hinfo;
        CHECK(ig_a11y_get_info(ctx, hdr0, &hinfo) && strstr(hinfo.label, "sorted descending") != NULL &&
              strcmp(hinfo.value_str, "descending") == 0,
              "DataGrid sortable header reflects descending sort state in a11y label & value");
    }
    /* WCAG 2.5.7 keyboard column resize alternative (Alt+Right / Alt+Left) */
    {
        float kw0 = ig_data_grid_col_width_rem(dg_nodes.grid, 0u);
        ig_focus_set(ctx, hdr0);
        ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_ALT, true, 0u);
        CHECK(ig_data_grid_col_width_rem(dg_nodes.grid, 0u) > kw0 + 1.0f,
              "DataGrid Alt+Right keyboard resize widens column (WCAG 2.5.7)");
        ig_data_grid_set_col_width_rem(ctx, dg_nodes.grid, 0u, kw0);
    }
    click_center(ctx, win, hdr2);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_sort_col_sig(dg_nodes.grid)) == 2, "sort switched to col 2");
    CHECK(ig_sig_get_bool(ctx, ig_data_grid_sort_asc_sig(dg_nodes.grid)) == true, "new sort col resets asc");
    CHECK(ig_node_alive_count(ctx) == stable_nodes, "sorting causes 0 node churn");

    /* 6. Full keyboard navigation (Down, PageDown, PageUp, End -> 99999, Home -> 0, Enter) */
    ig_focus_set(ctx, dg_nodes.viewport);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 0, "Down selects row 0");
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 1, "Down selects row 1");
    ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 0, "Up returns to row 0");
    ig_input_key(ctx, win, IG_KEY_PAGE_DOWN, 0u, true, 0u);
    int32_t after_pgdn = ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid));
    CHECK(after_pgdn >= 5, "PageDown advances by visible page");
    ig_input_key(ctx, win, IG_KEY_PAGE_UP, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 0, "PageUp returns to row 0");
    ig_input_key(ctx, win, IG_KEY_END, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 99999, "End jumps to row 99,999");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 0u);
    CHECK(st.last_activated == 99999, "Enter activates selected row 99,999");
    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 0u);
    CHECK(ig_sig_get_i32(ctx, ig_data_grid_selected_sig(dg_nodes.grid)) == 0, "Home jumps back to row 0");

    /* 7. Audit IG_DATA_GRID in Dark & Light at 310px and 1280px */
    const float widths[2] = { 310.0f, 1280.0f };
    for (int t = 0; t < 2; t++) {
        ig_theme_set_dark(ctx, t == 0);
        for (int wi = 0; wi < 2; wi++) {
            ig_win_resize(ctx, win, widths[wi], 620.0f, 1.0f);
            (void)ig_layout_solve(ctx, win);
            char tag[64];
            snprintf(tag, sizeof(tag), "datagrid_%s_%.0f", t == 0 ? "dark" : "light", (double)widths[wi]);
            CHECK(run_audit_check(ctx, win, tag) == 0u, tag);
        }
    }

    ig_ctx_destroy(ctx);
}

/* ==================== 4. Transport-Agnostic ig_resource_t ==================== */

typedef struct {
    uint32_t     fetch_calls;
    ig_res_req_t reqs[8];
    uint32_t     req_count;
    uint32_t     freed_payloads;
} res_test_harness_t;

static void res_mock_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx;
    res_test_harness_t *h = (res_test_harness_t *)ud;
    h->fetch_calls++;
    if (h->req_count < 8u) h->reqs[h->req_count++] = req;
}

static void res_free_str(void *data, void *ud) {
    res_test_harness_t *h = (res_test_harness_t *)ud;
    if (h) h->freed_payloads++;
    free(data);
}

static char *dup_heap_str(const char *s) {
    size_t n = strlen(s) + 1u;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static void test_async_resource_lifecycle(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    res_test_harness_t h;
    memset(&h, 0, sizeof(h));

    /* A. Full state machine: IDLE -> LOADING -> READY -> REFRESHING -> ERROR -> READY */
    ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .fetch     = res_mock_fetch,
        .free_data = res_free_str,
        .free_ud   = &h,
        .ud        = &h,
        .lazy      = true,
    });
    CHECK(res != NULL, "lazy resource created");
    CHECK(ig_resource_state(ctx, res) == IG_RES_IDLE, "lazy resource starts IDLE");
    CHECK(!ig_resource_loading(ctx, res), "IDLE loading == false");
    CHECK(h.fetch_calls == 0u, "lazy resource does not fetch until refetch()");

    /* IDLE -> LOADING */
    ig_resource_refetch(ctx, res);
    CHECK(ig_resource_state(ctx, res) == IG_RES_LOADING, "refetch moves IDLE -> LOADING");
    CHECK(ig_resource_loading(ctx, res), "LOADING loading == true");
    CHECK(h.fetch_calls == 1u, "fetch #1 dispatched");

    /* LOADING -> READY */
    CHECK(ig_resource_resolve(h.reqs[0], dup_heap_str("payload-v1"), res_free_str, &h), "resolve #1 queued");
    CHECK(ig_async_drain(ctx) == 1u, "async drained #1");
    CHECK(ig_resource_state(ctx, res) == IG_RES_READY, "resolve moves LOADING -> READY");
    CHECK(!ig_resource_loading(ctx, res), "READY loading == false");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "payload-v1") == 0, "data == payload-v1");
    CHECK(ig_sig_get_i32(ctx, ig_resource_version_sig(res)) == 1, "version == 1");

    /* READY -> REFRESHING (stale-while-revalidate: payload-v1 STILL readable!) */
    ig_resource_refetch(ctx, res);
    CHECK(ig_resource_state(ctx, res) == IG_RES_REFRESHING, "refetch with data moves READY -> REFRESHING");
    CHECK(ig_resource_loading(ctx, res), "REFRESHING loading == true");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "payload-v1") == 0,
          "stale-while-revalidate preserves prior data");

    /* Stale request cancellation: launch #3 while #2 is in flight, resolve stale #2 first! */
    ig_resource_refetch(ctx, res);
    CHECK(h.req_count == 3u, "fetch #2 and #3 queued");
    CHECK(ig_resource_resolve(h.reqs[1], dup_heap_str("stale-v2"), res_free_str, &h), "stale #2 queued");
    CHECK(ig_async_drain(ctx) == 1u, "stale #2 drained");
    CHECK(ig_resource_state(ctx, res) == IG_RES_REFRESHING, "stale #2 ignored -> still REFRESHING");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "payload-v1") == 0, "stale #2 did not overwrite data");
    CHECK(h.freed_payloads == 1u, "stale #2 payload freed (0 leaks)");

    /* Reject #3 -> REFRESHING -> ERROR */
    CHECK(ig_resource_reject(h.reqs[2], "503 Service Unavailable"), "reject #3 queued");
    CHECK(ig_async_drain(ctx) == 1u, "reject #3 drained");
    CHECK(ig_resource_state(ctx, res) == IG_RES_ERROR, "reject moves to IG_RES_ERROR");
    CHECK(!ig_resource_loading(ctx, res), "ERROR loading == false");
    CHECK(strcmp(ig_resource_error(ctx, res), "503 Service Unavailable") == 0, "error message stored");

    /* Optimistic mutate + cancel */
    ig_resource_mutate(ctx, res, dup_heap_str("optimistic-v4"), res_free_str, &h);
    CHECK(ig_resource_state(ctx, res) == IG_RES_READY, "mutate moves to READY");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res), "optimistic-v4") == 0, "mutated data readable");
    CHECK(h.freed_payloads == 2u, "old payload-v1 freed on mutate");

    /* B. Source-signal reactive refetch + out-of-order completion */
    res_test_harness_t h2;
    memset(&h2, 0, sizeof(h2));
    ig_sig_i32_t page_sig = ig_tsig_i32(ctx, 1);
    ig_resource_t *res2 = ig_resource_create(ctx, &(ig_resource_desc_t){
        .source_sig = page_sig.sig,
        .fetch      = res_mock_fetch,
        .free_data  = res_free_str,
        .free_ud    = &h2,
        .ud         = &h2,
    });
    CHECK(h2.fetch_calls == 1u, "source_sig eager fetch #1");
    ig_set(ctx, page_sig, 2);
    CHECK(h2.fetch_calls == 2u, "source_sig change triggers fetch #2");
    /* Resolve #2 first, then stale #1 -> #2 must win! */
    CHECK(ig_resource_resolve(h2.reqs[1], dup_heap_str("page-2"), res_free_str, &h2), "resolve page-2");
    CHECK(ig_resource_resolve(h2.reqs[0], dup_heap_str("page-1-stale"), res_free_str, &h2), "resolve stale page-1");
    CHECK(ig_async_drain(ctx) == 2u, "drained both");
    CHECK(strcmp((const char *)ig_resource_data(ctx, res2), "page-2") == 0, "fresh page-2 won over stale page-1");
    CHECK(h2.freed_payloads == 1u, "stale page-1 freed");

    /* C. Scope disposal mid-flight -> 0 UAF & 0 leaks under ASan+LSan! */
    res_test_harness_t h3;
    memset(&h3, 0, sizeof(h3));
    ig_scope_t route_scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, route_scope);
    ig_resource_t *res3 = ig_resource_create(ctx, &(ig_resource_desc_t){
        .fetch     = res_mock_fetch,
        .free_data = res_free_str,
        .free_ud   = &h3,
        .ud        = &h3,
    });
    ig_scope_pop(ctx);
    CHECK(res3 != NULL && h3.req_count == 1u, "in-flight request captured");

    /* Dispose route scope BEFORE the worker resolves! */
    ig_scope_dispose(ctx, route_scope);
    CHECK(!ig_scope_is_alive(ctx, route_scope), "route scope disposed");

    /* Worker resolves after scope disposal -> MUST NOT dereference res3, MUST free payload! */
    CHECK(ig_resource_resolve(h3.reqs[0], dup_heap_str("orphan-payload"), res_free_str, &h3),
          "post-dispose resolve safely queued");
    CHECK(ig_async_drain(ctx) == 1u, "post-dispose completion safely drained");
    CHECK(h3.freed_payloads == 1u, "orphan payload freed on post-dispose completion (0 UAF, 0 leaks)");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Loading & Status Widgets + Full Audit Matrix ==================== */

typedef struct {
    uint32_t dismiss_clicks;
    uint32_t retry_clicks;
} status_cb_state_t;

static void on_alert_dismiss(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((status_cb_state_t *)ud)->dismiss_clicks++;
}

static void on_empty_retry(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((status_cb_state_t *)ud)->retry_clicks++;
}

static void test_loading_status_widgets_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Loading & Status", 1280.0f, 760.0f, 1.0f);

    status_cb_state_t cbs = { 0u, 0u };
    ig_sig_bool_t alert_vis = ig_tsig_bool(ctx, true);
    ig_node_t skel_rect = IG_NODE_NULL;
    ig_node_t spinner   = IG_NODE_NULL;
    ig_node_t alert_err = IG_NODE_NULL;
    ig_node_t alert_inf = IG_NODE_NULL;
    ig_node_t empty_box = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        BOX(.dir = IG_DIR_COL, .fill = true, .pad = pad_rem(1.0f), .gap = rem(0.85f),
                        .scroll_y = true, .auto_gutter = true,
            .bg_tok = IG_TOK_SURFACE_BASE) {
            ROW(.gap = rem(0.75f), .align_y = IG_CENTER, .wrap = true) {
                SKELETON(.kind = IG_SKELETON_CIRCLE, .w = rem(2.5f), .a11y_label = "Avatar placeholder");
                spinner = SPINNER(.size_rem = 1.75f, .tone = IG_TONE_ACCENT, .label = "Syncing telemetry...");
            }
            skel_rect = SKELETON(.kind = IG_SKELETON_RECT, .h = rem(3.0f), .a11y_label = "Card placeholder");
            SKELETON(.kind = IG_SKELETON_TEXT, .lines = 3u, .a11y_label = "Article placeholder");

            alert_inf = ALERT(
                .tone        = IG_ALERT_INFO,
                .title       = "Background sync active",
                .description = "Your workspace stays responsive while updates stream in.",
                .dismissible = true,
                .visible_sig = alert_vis.sig,
                .on_dismiss  = on_alert_dismiss,
                .ud          = &cbs,
            );
            ALERT(
                .tone        = IG_ALERT_SUCCESS,
                .title       = "Snapshot saved",
                .description = "All 100,000 rows verified cleanly.",
            );
            ALERT(
                .tone        = IG_ALERT_WARNING,
                .title       = "High latency detected",
                .description = "Upstream node responded in 420 ms.",
            );
            alert_err = ALERT(
                .tone        = IG_ALERT_ERROR,
                .title       = "Connection lost",
                .description = "Unable to reach worker endpoint.",
                .dismissible = true,
            );

            empty_box = EMPTY_STATE(
                .icon         = IG_ICON_SEARCH,
                .title        = "No matching records",
                .description  = "Adjust your filters or retry the query to load fresh entries.",
                .action_label = "Retry Query",
                .action_icon  = IG_ICON_ZAP,
                .on_action    = on_empty_retry,
                .ud           = &cbs,
            );
        }
    }

    CHECK(ig_layout_solve(ctx, win), "status widgets initial layout solved");

    /* Check live-region a11y metadata (WCAG 4.1.3) */
    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, alert_inf, &info) && info.role == IG_A11Y_ROLE_STATUS &&
          info.value_str && strcmp(info.value_str, "polite") == 0,
          "INFO alert exposes polite STATUS live-region role");
    CHECK(ig_a11y_get_info(ctx, alert_err, &info) && info.role == IG_A11Y_ROLE_ALERT &&
          info.value_str && strcmp(info.value_str, "assertive") == 0,
          "ERROR alert exposes assertive ALERT live-region role");
    CHECK(ig_a11y_get_info(ctx, spinner, &info) && info.role == IG_A11Y_ROLE_STATUS &&
          info.label && info.label[0] != '\0',
          "SPINNER exposes accessible STATUS role + label");
    {
        ig_node_t dec_skel = IG_NODE_NULL;
        MOUNT_WIN(ctx, win) {
            dec_skel = SKELETON(.kind = IG_SKELETON_RECT, .h = rem(2.0f), .decorative = true);
        }
        CHECK(ig_a11y_get_info(ctx, dec_skel, &info) && info.role == IG_A11Y_ROLE_NONE &&
              (info.states & IG_A11Y_STATE_HIDDEN) != 0u,
              "SKELETON decorative=true hides placeholder from a11y tree");
        ig_node_destroy(ctx, dec_skel);
        (void)ig_layout_solve(ctx, win);
    }

    /* Frame animation tick: paint-only (0 layout passes!) */
    CHECK(ig_ctx_has_active_frame_cbs(ctx), "skeleton + spinner register frame callbacks");
    uint32_t passes_pre_tick = ig_layout_pass_count(ctx);
    float phase_before = ig_node_get_style(ctx, skel_rect)->grad_angle_deg;
    ig_ctx_tick_frames(ctx, 100.0);
    ig_ctx_tick_frames(ctx, 250.0);
    float phase_after = ig_node_get_style(ctx, skel_rect)->grad_angle_deg;
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_pass_count(ctx) == passes_pre_tick,
          "skeleton shimmer + spinner rotation cause 0 layout passes");
    CHECK(ig_node_get_style(ctx, skel_rect)->bg_kind == IG_BG_SHIMMER &&
          fabsf(phase_after - phase_before) > 0.001f,
          "skeleton shimmer advances GPU IG_BG_SHIMMER phase when motion enabled");

    /* Reduced-motion freeze (WCAG 2.3.3) */
    ig_theme_set_reduced_motion(ctx, true);
    CHECK(!ig_ctx_has_active_frame_cbs(ctx), "reduced-motion disables frame callbacks (0% idle CPU)");
    ig_ctx_tick_frames(ctx, 400.0);
    CHECK(ig_node_get_style(ctx, skel_rect)->bg_kind == IG_BG_SHIMMER &&
          ig_node_get_style(ctx, skel_rect)->grad_angle_deg < 0.0f,
          "skeleton freezes calmly (phase < 0) under reduced-motion");

    /* Full WCAG + layout audit matrix: Dark & Light x 310..1280px x reduced-motion ON/OFF */
    const float vp_w[4] = { 310.0f, 450.0f, 760.0f, 1280.0f };
    const float vp_h[4] = { 620.0f, 540.0f, 620.0f,  760.0f };
    for (int rm = 0; rm < 2; rm++) {
        ig_theme_set_reduced_motion(ctx, rm == 1);
        for (int th = 0; th < 2; th++) {
            ig_theme_set_dark(ctx, th == 0);
            for (int v = 0; v < 4; v++) {
                ig_win_resize(ctx, win, vp_w[v], vp_h[v], 1.0f);
                (void)ig_layout_solve(ctx, win);
                char tag[80];
                snprintf(tag, sizeof(tag), "status_%s_rm%d_%.0fx%.0f",
                         th == 0 ? "dark" : "light", rm, (double)vp_w[v], (double)vp_h[v]);
                CHECK(run_audit_check(ctx, win, tag) == 0u, tag);
            }
        }
    }

    /* Interactive tests: click dismiss button on alert_inf & Retry button on empty_box */
    ig_win_resize(ctx, win, 1280.0f, 760.0f, 1.0f);
    (void)ig_layout_solve(ctx, win);
    ig_node_t dismiss_btn = ig_a11y_find_by_label(ctx, win, "Dismiss Background sync active");
    CHECK(!ig_node_is_null(dismiss_btn), "alert dismiss button discoverable by unique a11y label");
    click_center(ctx, win, dismiss_btn);
    CHECK(cbs.dismiss_clicks == 1u, "alert on_dismiss invoked");
    CHECK(ig_get(ctx, alert_vis) == false, "alert visible_sig set to false on dismiss");

    ig_node_t retry_btn = ig_a11y_find_by_label(ctx, win, "Retry Query");
    CHECK(!ig_node_is_null(retry_btn) && !ig_node_is_null(empty_box), "empty state action button found");
    click_center(ctx, win, retry_btn);
    CHECK(cbs.retry_clicks == 1u, "empty state on_action invoked");

    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_ctx_t  *ctx;
    ig_scope_t sc;
    ig_sig_t   watch_sig;
    bool       armed;
    bool       disposed;
} dg_reent_ud_t;

static void dg_reent_sel_eff(ig_ctx_t *ctx, void *ud) {
    dg_reent_ud_t *r = (dg_reent_ud_t *)ud;
    (void)ig_sig_get_i32(ctx, r->watch_sig);
    if (r && r->armed && !r->disposed && ig_scope_is_alive(ctx, r->sc)) {
        r->disposed = true;
        ig_scope_dispose(ctx, r->sc);
    }
}

static void test_datagrid_and_resource_adversarial(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "AdvDG", 960.0f, 520.0f, 1.0f);

    /* 1. DataGrid 0 rows -> 1 row -> 100k rows -> 0 rows + rapid sort/resize(NaN)/scroll */
    ig_sig_i32_t cnt_sig = ig_tsig_i32(ctx, 0);
    ig_sig_i32_t sel_sig = ig_tsig_i32(ctx, -1);
    static const ig_data_grid_col_t cols[2] = {
        { .title = "ID", .width_rem = 8.0f, .min_width_rem = 4.0f, .max_width_rem = 20.0f, .sortable = true, .resizable = true },
        { .title = "Name", .flex = 1.0f, .min_width_rem = 8.0f, .sortable = true },
    };
    ig_data_grid_nodes_t dgn = { IG_NODE_NULL, IG_NODE_NULL, NULL };
    MOUNT_WIN(ctx, win) {
        dgn = ig_build_data_grid(ctx, &(ig_data_grid_spec_t){
            .cols          = cols,
            .col_count     = 2u,
            .row_count_sig = cnt_sig.sig,
            .selected_row  = sel_sig.sig,
            .fill          = true,
        });
    }
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_data_grid_mounted_count(dgn.grid) == 0u, "DataGrid 0 rows mounts 0 slots");

    ig_set(ctx, cnt_sig, 1);
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_data_grid_mounted_count(dgn.grid) == 1u, "DataGrid 1 row mounts exactly 1 slot (no overscan underflow)");

    ig_set(ctx, cnt_sig, 100000);
    (void)ig_layout_solve(ctx, win);
    for (uint32_t k = 0u; k < 20u; k++) {
        ig_data_grid_scroll_to_row(ctx, dgn.grid, (k * 4999u) % 100000u);
        ig_data_grid_set_col_width_rem(ctx, dgn.grid, 0u, 6.0f + (float)(k % 10u));
    }
    float before_nan = ig_data_grid_col_width_rem(dgn.grid, 0u);
    ig_data_grid_set_col_width_rem(ctx, dgn.grid, 0u, NAN);
    CHECK(fabsf(ig_data_grid_col_width_rem(dgn.grid, 0u) - before_nan) < 0.01f,
          "DataGrid ignores NaN column width");
    ig_set(ctx, cnt_sig, 0);
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_data_grid_mounted_count(dgn.grid) == 0u, "DataGrid returns cleanly to 0 rows from 100k");

    /* 2. DataGrid re-entrant scope disposal during row selection (0 UAF under ASan!) */
    {
        ig_sig_i32_t dsel = ig_tsig_i32(ctx, -1);
        ig_scope_t sc2 = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc2);
        ig_data_grid_nodes_t dgn2 = { IG_NODE_NULL, IG_NODE_NULL, NULL };
        MOUNT_WIN(ctx, win) {
            dgn2 = ig_build_data_grid(ctx, &(ig_data_grid_spec_t){
                .cols = cols, .col_count = 2u, .row_count = 5u, .selected_row = dsel.sig, .h = ig_rem(14.0f),
            });
        }
        ig_scope_pop(ctx);
        (void)ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(ig_data_grid_row_node(dgn2.grid, 0u)), "re-entrant test grid row 0 mounted");
        dg_reent_ud_t rud = { ctx, sc2, dsel.sig, false, false };
        (void)ig_effect_create(ctx, dg_reent_sel_eff, &rud);
        rud.armed = true;
        ig_focus_set(ctx, dgn2.viewport);
        ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 10u);
        CHECK(rud.disposed && !ig_scope_is_alive(ctx, sc2),
              "DataGrid handles re-entrant scope disposal during key selection with 0 UAF");
    }

    /* 3. ig_resource_t mid-flight scope disposal relying ONLY on desc->free_data (free_fn == NULL)
     *    + rapid 8x refetch cancellation race under ASan+LSan! */
    {
        res_test_harness_t h;
        memset(&h, 0, sizeof(h));
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        ig_resource_t *res = ig_resource_create(ctx, &(ig_resource_desc_t){
            .fetch     = res_mock_fetch,
            .free_data = res_free_str,
            .free_ud   = &h,
            .ud        = &h,
        });
        for (int i = 0; i < 7; i++) {
            ig_resource_refetch(ctx, res);
        }
        ig_scope_pop(ctx);
        CHECK(h.req_count == 8u, "captured 8 rapid in-flight requests");

        /* Dispose scope BEFORE any of the 8 requests resolve! */
        ig_scope_dispose(ctx, sc);

        /* Resolve ALL 8 passing free_fn = NULL (relying on desc->free_data snapshot in req!) */
        for (uint32_t i = 0u; i < h.req_count; i++) {
            CHECK(ig_resource_resolve(h.reqs[i], dup_heap_str("leaked-if-unfixed"), NULL, NULL),
                  "resolve with default desc->free_data after scope dispose queued");
        }
        CHECK(ig_async_drain(ctx) == 8u, "drained all 8 post-dispose completions");
        CHECK(h.freed_payloads == 8u,
              "ALL 8 payloads freed via desc->free_data even after scope disposal (0 LSan leaks!)");
    }

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_core_dx_ergonomics();
    test_reactive_table_zero_churn();
    test_datagrid_100k();
    test_async_resource_lifecycle();
    test_loading_status_widgets_audit();
    test_datagrid_and_resource_adversarial();

    printf("test_datagrid_async: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
