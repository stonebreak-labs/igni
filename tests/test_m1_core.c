#include <igniteui/igniteui.h>
#ifndef IGNITE_UI_VERSION_TAG
#define IGNITE_UI_VERSION_TAG "v" IGNITE_UI_VERSION_STRING
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

#define CHECK_NEAR(a, b, eps, msg) CHECK(fabsf((a) - (b)) <= (eps), (msg))

/* ==================== 1. Generational SoA Scene Graph ==================== */

static void test_scene_generational_soa(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    iui_win_t win = iui_win_create(ctx, "Test", 800.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    CHECK(iui_node_is_alive(ctx, root), "window root alive");

    /* Grow well past initial 256-node capacity */
    iui_node_t container = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, root, container);

    const uint32_t N = 2000u;
    iui_node_t *created = (iui_node_t *)malloc(N * sizeof(iui_node_t));
    for (uint32_t i = 0; i < N; i++) {
        created[i] = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_append(ctx, container, created[i]);
    }
    CHECK(iui_node_child_count(ctx, container) == N, "2000 children appended without toy limit");
    CHECK(iui_node_alive_count(ctx) == N + 2u, "alive count matches root + container + N");

    /* O(k) subtree teardown bumps generations and invalidates stale handles */
    iui_node_t stale_sample = created[1234];
    iui_node_destroy(ctx, container);
    CHECK(!iui_node_is_alive(ctx, container), "destroyed container is dead");
    CHECK(!iui_node_is_alive(ctx, stale_sample), "destroyed descendant handle is stale/dead");
    CHECK(iui_node_alive_count(ctx) == 1u, "only window root remains alive after subtree destroy");

    /* Slot reuse bumps generation so old handle still resolves dead */
    iui_node_t reused = iui_node_create(ctx, IUI_NODE_BOX);
    CHECK(iui_node_is_alive(ctx, reused), "new node alive in recycled slot");
    CHECK(!iui_node_is_alive(ctx, stale_sample), "stale handle stays invalid after slot reuse");
    CHECK(!iui_node_eq(reused, stale_sample), "reused handle has distinct generation");

    free(created);
    iui_ctx_destroy(ctx);
}

/* ==================== 2. SolidJS Fine-Grained Signals, Diamond Memos, Scopes & Context ==================== */

typedef struct {
    iui_sig_t a;
    iui_sig_t b;
    iui_sig_t c;
    iui_sig_t d;
    int b_runs;
    int c_runs;
    int d_runs;
    int eff_runs;
    int last_d;
    int glitch_count;
} diamond_t;

static int32_t memo_b(iui_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->b_runs++;
    return iui_sig_get_i32(ctx, dm->a) * 2;
}

static int32_t memo_c(iui_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->c_runs++;
    return iui_sig_get_i32(ctx, dm->a) + 10;
}

static int32_t memo_d(iui_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->d_runs++;
    int32_t bv = iui_sig_get_i32(ctx, dm->b);
    int32_t cv = iui_sig_get_i32(ctx, dm->c);
    int32_t av = iui_sig_get_i32(ctx, dm->a);
    if (bv != av * 2 || cv != av + 10) dm->glitch_count++;
    return bv + cv;
}

static void diamond_eff(iui_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->eff_runs++;
    dm->last_d = iui_sig_get_i32(ctx, dm->d);
}

typedef struct {
    iui_sig_t src;
    int       memo_runs;
    int       eff_runs;
} eq_test_t;

static bool memo_is_even(iui_ctx_t *ctx, void *ud) {
    eq_test_t *t = (eq_test_t *)ud;
    t->memo_runs++;
    return (iui_sig_get_i32(ctx, t->src) % 2) == 0;
}

static void eq_eff(iui_ctx_t *ctx, void *ud) {
    eq_test_t *t = (eq_test_t *)ud;
    (void)iui_sig_get_bool(ctx, t->src);
    t->eff_runs++;
}

typedef struct {
    int *log;
    int *pos;
    int  id;
} cleanup_log_t;

static void record_cleanup(void *ud) {
    cleanup_log_t *cl = (cleanup_log_t *)ud;
    cl->log[(*cl->pos)++] = cl->id;
}

static void untrack_eff(iui_ctx_t *ctx, void *ud) {
    iui_sig_t *sigs = (iui_sig_t *)ud;
    int *runs = (int *)iui_sig_get_ptr(ctx, sigs[2]);
    (*runs)++;
    (void)iui_sig_get_i32(ctx, sigs[0]);
    IUI_UNTRACK(ctx) {
        (void)iui_sig_get_i32(ctx, sigs[1]);
    }
}

static void test_signals_memos_scopes_context(void) {
    iui_ctx_t *ctx = iui_ctx_create();

    /* Diamond glitch-free test: A -> B, A -> C, (B, C) -> D -> Effect */
    diamond_t dm;
    memset(&dm, 0, sizeof(dm));
    dm.a = iui_sig_i32(ctx, 5);
    dm.b = iui_memo_i32(ctx, memo_b, &dm);
    dm.c = iui_memo_i32(ctx, memo_c, &dm);
    dm.d = iui_memo_i32(ctx, memo_d, &dm);
    iui_effect_create(ctx, diamond_eff, &dm);

    CHECK(dm.last_d == 25, "initial diamond value = 2*5 + (5+10) = 25");
    CHECK(dm.d_runs == 1 && dm.eff_runs == 1, "diamond computed once on init");
    CHECK(dm.glitch_count == 0, "zero diamond glitches on init");

    iui_sig_set_i32(ctx, dm.a, 20);
    CHECK(dm.last_d == 70, "updated diamond value = 2*20 + (20+10) = 70");
    CHECK(dm.d_runs == 2 && dm.eff_runs == 2, "diamond D & effect ran EXACTLY ONCE on A write");
    CHECK(dm.glitch_count == 0, "zero diamond glitches on update");

    /* Equality short-circuiting on source write */
    iui_sig_set_i32(ctx, dm.a, 20);
    CHECK(dm.d_runs == 2 && dm.eff_runs == 2, "no-op signal write causes 0 recomputes");

    /* Equality short-circuiting on intermediate memo */
    eq_test_t eq = { 0 };
    eq.src = iui_sig_i32(ctx, 2);
    iui_sig_t even_memo = iui_memo_bool(ctx, memo_is_even, &eq);
    eq_test_t eq_down = { even_memo, 0, 0 };
    iui_effect_create(ctx, eq_eff, &eq_down);
    CHECK(eq_down.eff_runs == 1, "downstream effect ran initially");
    iui_sig_set_i32(ctx, eq.src, 4); /* still even! */
    CHECK(eq.memo_runs == 2, "memo recomputed to check");
    CHECK(eq_down.eff_runs == 1, "downstream effect short-circuited when memo value stayed true");
    iui_sig_set_i32(ctx, eq.src, 5); /* flipped to odd */
    CHECK(eq_down.eff_runs == 2, "downstream effect ran when memo flipped to false");

    /* IUI_BATCH coalesces multiple writes into 1 effect run */
    int runs_before = dm.eff_runs;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, dm.a, 1);
        iui_sig_set_i32(ctx, dm.a, 2);
        iui_sig_set_i32(ctx, dm.a, 3);
    }
    CHECK(dm.eff_runs == runs_before + 1, "IUI_BATCH coalesced 3 writes into 1 flush");
    CHECK(dm.last_d == (3 * 2 + 3 + 10), "final batched value accurate");

    /* IUI_UNTRACK prevents dependency subscription */
    int ut_runs = 0;
    iui_sig_t ut_sigs[3] = { iui_sig_i32(ctx, 1), iui_sig_i32(ctx, 10), iui_sig_ptr(ctx, &ut_runs) };
    iui_effect_create(ctx, untrack_eff, ut_sigs);
    CHECK(ut_runs == 1, "untrack effect initial run");
    iui_sig_set_i32(ctx, ut_sigs[1], 99);
    CHECK(ut_runs == 1, "untracked signal write did NOT re-trigger effect");
    iui_sig_set_i32(ctx, ut_sigs[0], 2);
    CHECK(ut_runs == 2, "tracked signal write re-triggered effect");

    /* Owned reactive scopes, LIFO cleanup & Scoped Context */
    int log[4] = { 0 };
    int pos = 0;
    cleanup_log_t cl1 = { log, &pos, 1 }, cl2 = { log, &pos, 2 };
    int root_val = 42, child_val = 99;
    iui_ctx_key_t k_theme = IUI_CONTEXT_KEY("app_store");
    iui_provide(ctx, k_theme, &root_val);

    iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, sc);
    CHECK(iui_use_context(ctx, k_theme) == &root_val, "context inherits from parent scope");
    iui_provide(ctx, k_theme, &child_val);
    CHECK(iui_use_context(ctx, k_theme) == &child_val, "child scope shadows context");
    iui_on_cleanup(ctx, record_cleanup, &cl1);
    iui_on_cleanup(ctx, record_cleanup, &cl2);
    iui_sig_t scoped_sig = iui_sig_i32(ctx, 7);
    iui_node_t scoped_node = iui_node_create(ctx, IUI_NODE_BOX);
    iui_scope_pop(ctx);

    CHECK(iui_use_context(ctx, k_theme) == &root_val, "parent context unaffected by child shadow");
    iui_scope_dispose(ctx, sc);
    CHECK(pos == 2 && log[0] == 2 && log[1] == 1, "on_cleanup callbacks ran in LIFO order");
    CHECK(!iui_sig_is_alive(ctx, scoped_sig), "scope-owned signal auto-disposed");
    CHECK(!iui_node_is_alive(ctx, scoped_node), "scope-owned node auto-destroyed");

    iui_ctx_destroy(ctx);
}

/* ==================== 3. Control Flow: IUI_SHOW, IUI_SWITCH, Keyed IUI_FOR, 100k Virtual List ==================== */

typedef struct {
    int then_mounts;
    int then_cleanups;
    int else_mounts;
    int row_mounts;
    int row_cleanups;
} cf_counts_t;

static void cf_inc_int(void *ud) { (*(int *)ud)++; }

static void mount_then_branch(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    c->then_mounts++;
    iui_on_cleanup(ctx, cf_inc_int, &c->then_cleanups);
    iui_node_t t = iui_node_create(ctx, IUI_NODE_TEXT);
    iui_node_set_text(ctx, t, "THEN");
    iui_node_append(ctx, parent, t);
}

static void mount_else_branch(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    c->else_mounts++;
    iui_node_t t = iui_node_create(ctx, IUI_NODE_TEXT);
    iui_node_set_text(ctx, t, "ELSE");
    iui_node_append(ctx, parent, t);
}

typedef struct {
    uint64_t keys[16];
    uint32_t count;
} key_list_t;

static uint32_t kl_count(const void *p, void *ud) { (void)ud; return p ? ((const key_list_t *)p)->count : 0u; }
static uint64_t kl_key(const void *p, uint32_t i, void *ud) { (void)ud; return ((const key_list_t *)p)->keys[i]; }

static void kl_mount_row(iui_ctx_t *ctx, iui_node_t parent, uint64_t key, iui_sig_t index_sig, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    (void)index_sig;
    c->row_mounts++;
    iui_on_cleanup(ctx, cf_inc_int, &c->row_cleanups);
    iui_node_set_user_id(ctx, parent, key);
}

static uint64_t virt_key_fn(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1000u; }
static void virt_mount_row(iui_ctx_t *ctx, iui_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)ud;
    iui_node_set_user_id(ctx, row, key);
    iui_node_t txt = iui_node_create(ctx, IUI_NODE_TEXT);
    iui_node_set_text(ctx, txt, "Row");
    iui_node_append(ctx, row, txt);
}

static void test_control_flow_and_virtual_list(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "CF", 800.0f, 400.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    cf_counts_t c = { 0 };
    iui_sig_t flag = iui_sig_bool(ctx, true);
    iui_node_t show_host = iui_show(ctx, root, flag, mount_then_branch, mount_else_branch, &c);
    CHECK(c.then_mounts == 1 && c.else_mounts == 0, "IUI_SHOW mounted then-branch once");
    CHECK(strcmp(iui_node_get_text(ctx, iui_node_first_child(ctx, show_host)), "THEN") == 0, "THEN child present");

    iui_sig_set_bool(ctx, flag, false);
    CHECK(c.then_cleanups == 1 && c.else_mounts == 1, "IUI_SHOW disposed then-scope and mounted else");
    CHECK(strcmp(iui_node_get_text(ctx, iui_node_first_child(ctx, show_host)), "ELSE") == 0, "ELSE child present");

    /* IUI_SWITCH / IUI_MATCH */
    iui_sig_t tab = iui_sig_i32(ctx, 1);
    IUI_MOUNT(ctx, root) {
        IUI_SWITCH(tab) {
            IUI_MATCH(0, mount_else_branch, &c);
            IUI_MATCH(1, mount_then_branch, &c);
            IUI_MATCH_DEFAULT(mount_else_branch, &c);
        }
    }
    CHECK(c.then_mounts == 2, "IUI_SWITCH mounted matching branch 1");
    iui_sig_set_i32(ctx, tab, 99); /* hits default */
    CHECK(c.then_cleanups == 2 && c.else_mounts == 2, "IUI_SWITCH swapped cleanly to default");

    /* Keyed 64-bit IUI_FOR reconciler */
    key_list_t list = { { 10, 20, 30 }, 3 };
    iui_sig_t list_sig = iui_sig_ptr(ctx, &list);
    iui_node_t for_host = iui_for(ctx, root, list_sig, kl_count, kl_key, kl_mount_row, &c);
    CHECK(c.row_mounts == 3 && c.row_cleanups == 0, "IUI_FOR mounted 3 initial rows");
    iui_node_t orig_20 = iui_node_next_sibling(ctx, iui_node_first_child(ctx, for_host));
    CHECK(iui_node_user_id(ctx, orig_20) == 20u, "middle row has key 20");

    /* Reorder [30, 20, 40] -> 10 removed, 30 & 20 reused without remount, 40 mounted once! */
    list.keys[0] = 30; list.keys[1] = 20; list.keys[2] = 40; list.count = 3;
    iui_sig_notify(ctx, list_sig);
    CHECK(c.row_mounts == 4, "IUI_FOR mounted ONLY 1 new row (key 40)");
    CHECK(c.row_cleanups == 1, "IUI_FOR disposed ONLY 1 removed row (key 10)");
    iui_node_t r0 = iui_node_first_child(ctx, for_host);
    iui_node_t r1 = iui_node_next_sibling(ctx, r0);
    iui_node_t r2 = iui_node_next_sibling(ctx, r1);
    CHECK(iui_node_user_id(ctx, r0) == 30u && iui_node_eq(r1, orig_20) && iui_node_user_id(ctx, r2) == 40u,
          "IUI_FOR preserved exact node handle for key 20 and reordered [30, 20, 40]");

    /* 100,000-row O(visible) virtualized viewport */
    iui_node_t scroller = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t sli = iui_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = iui_px(400.0f); sli.height = iui_px(280.0f);
    iui_node_set_layout(ctx, scroller, &sli);
    iui_node_append(ctx, root, scroller);

    iui_sig_t tot_rows = iui_sig_i32(ctx, 100000);
    iui_virtual_list_t *vl = iui_virtual_list_create(ctx, scroller, tot_rows, 2.0f, 2u,
                                                     virt_key_fn, virt_mount_row, NULL);
    iui_layout_solve(ctx, win);
    iui_virtual_list_sync(ctx, vl);
    uint32_t mounted = iui_virtual_list_mounted_count(vl);
    CHECK(mounted > 5u && mounted <= 25u, "100k virtual list mounts O(visible) rows only");

    /* Scroll halfway down 100k list */
    iui_layout_solve(ctx, win);
    iui_node_set_scroll(ctx, scroller, 0.0f, 50000.0f * 28.0f);
    iui_virtual_list_sync(ctx, vl);
    CHECK(iui_virtual_list_first_visible(vl) >= 49995u && iui_virtual_list_first_visible(vl) <= 50005u,
          "virtual list jumped to row ~50,000 cleanly");
    CHECK(iui_virtual_list_mounted_count(vl) <= 25u, "mounted count stays O(visible) after jump");

    iui_ctx_destroy(ctx);
}

/* ==================== 4. Owned DOD Layout Engine (Flex, Wrap, Grid, Anchored, Incremental, 0-Work Paint) ==================== */

static void test_layout_engine(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Layout", 600.0f, 400.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* A. Multi-line Flex-Wrap */
    iui_node_t wrap_box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t wli = iui_layout_in_default();
    wli.dir = IUI_DIR_ROW; wli.wrap = true;
    wli.width = iui_px(250.0f); wli.gap_x = iui_px(10.0f); wli.gap_y = iui_px(10.0f);
    iui_node_set_layout(ctx, wrap_box, &wli);
    iui_node_append(ctx, root, wrap_box);

    iui_node_t chips[4];
    for (int i = 0; i < 4; i++) {
        chips[i] = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t cli = iui_layout_in_default();
        cli.width = iui_px(100.0f); cli.height = iui_px(30.0f);
        iui_node_set_layout(ctx, chips[i], &cli);
        iui_node_append(ctx, wrap_box, chips[i]);
    }

    /* B. CSS Grid ("16rem 1fr" with gap 14px -> rem=14 => col0=224, col1=600-224-14=362) */
    iui_node_t grid = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t gli = iui_layout_in_default();
    gli.display = IUI_DISPLAY_GRID; gli.width = iui_px(600.0f); gli.gap_x = iui_px(14.0f);
    iui_grid_parse_tracks("16rem 1fr", gli.grid_cols, &gli.grid_col_count,
                          &gli.grid_auto_fit, &gli.grid_auto_fit_track);
    iui_node_set_layout(ctx, grid, &gli);
    iui_node_append(ctx, root, grid);

    iui_node_t g0 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t g1 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t c0li = iui_layout_in_default(); c0li.height = iui_px(50.0f);
    iui_node_set_layout(ctx, g0, &c0li);
    iui_node_set_layout(ctx, g1, &c0li);
    iui_node_append(ctx, grid, g0);
    iui_node_append(ctx, grid, g1);

    /* C. Auto-fit CSS Grid */
    iui_node_t agrid = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t agli = iui_layout_in_default();
    agli.display = IUI_DISPLAY_GRID; agli.width = iui_px(600.0f); agli.gap_x = iui_px(10.0f);
    iui_grid_parse_tracks("repeat(auto-fit, minmax(190px, 1fr))", agli.grid_cols, &agli.grid_col_count,
                          &agli.grid_auto_fit, &agli.grid_auto_fit_track);
    iui_node_set_layout(ctx, agrid, &agli);
    iui_node_append(ctx, root, agrid);
    iui_node_t ag[3];
    for (int i = 0; i < 3; i++) {
        ag[i] = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_set_layout(ctx, ag[i], &c0li);
        iui_node_append(ctx, agrid, ag[i]);
    }

    /* D. Anchored floating with smart viewport flip (anchor near bottom -> flips to TOP!) */
    iui_node_t anchor_btn = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t abli = iui_layout_in_default();
    abli.pos = IUI_POS_ABSOLUTE; abli.inset_x = iui_px(50.0f); abli.inset_y = iui_px(350.0f);
    abli.width = iui_px(100.0f); abli.height = iui_px(30.0f);
    iui_node_set_layout(ctx, anchor_btn, &abli);
    iui_node_append(ctx, root, anchor_btn);

    iui_node_t popover = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t pli = iui_layout_in_default();
    pli.pos = IUI_POS_ANCHORED; pli.anchor = anchor_btn;
    pli.anchor_side = IUI_SIDE_BOTTOM; pli.anchor_offset_px = 6.0f; pli.flip_clamp = true;
    pli.width = iui_px(120.0f); pli.height = iui_px(80.0f);
    iui_node_set_layout(ctx, popover, &pli);
    iui_node_append(ctx, root, popover);

    CHECK(iui_layout_solve(ctx, win), "initial layout solved");
    iui_rect_t c0r = iui_node_rect(ctx, chips[0]);
    iui_rect_t c2r = iui_node_rect(ctx, chips[2]);
    CHECK_NEAR(c0r.y, 0.0f, 0.5f, "chip 0 on row 0");
    CHECK_NEAR(c2r.y, 40.0f, 0.5f, "chip 2 wrapped cleanly to row 1 (30+10)");
    CHECK_NEAR(c2r.x, 0.0f, 0.5f, "chip 2 starts at x=0 on row 1");

    iui_rect_t g0r = iui_node_rect(ctx, g0);
    iui_rect_t g1r = iui_node_rect(ctx, g1);
    CHECK_NEAR(g0r.w, 224.0f, 0.5f, "CSS Grid col 0 = 16rem = 224px");
    CHECK_NEAR(g1r.w, 362.0f, 0.5f, "CSS Grid col 1 = 1fr = 362px");
    CHECK_NEAR(g1r.x, 238.0f, 0.5f, "CSS Grid col 1 x = 224 + 14");

    /* 600px with minmax(190px, 1fr) and 10px gap -> floor(610/200) = 3 columns */
    CHECK_NEAR(iui_node_rect(ctx, ag[2]).y, iui_node_rect(ctx, ag[0]).y, 0.5f,
               "auto-fit grid fits 3 columns on single row");
    CHECK_NEAR(iui_node_rect(ctx, ag[0]).w, (600.0f - 20.0f) / 3.0f, 1.0f, "auto-fit tracks divide evenly");

    /* Smart flip: anchor at y=350..380 in 400px window, 80px popover can't fit below -> flips above! */
    iui_rect_t popr = iui_node_rect(ctx, popover);
    CHECK(popr.y + popr.h <= 350.0f - 5.0f, "anchored popover smart-flipped from BOTTOM to TOP");

    /* Paint-only signal binding: MUST do 0 layout passes & 0 node visits! */
    iui_sig_t color_sig = iui_sig_rgba(ctx, iui_rgba(1.0f, 0.0f, 0.0f, 1.0f));
    iui_sig_t op_sig    = iui_sig_f32(ctx, 1.0f);
    iui_bind_bg_color(ctx, g0, color_sig);
    iui_bind_opacity(ctx, g1, op_sig);
    iui_layout_stats_t before = iui_layout_stats(ctx);

    iui_sig_set_rgba(ctx, color_sig, iui_rgba(0.0f, 1.0f, 0.0f, 1.0f));
    iui_sig_set_f32(ctx, op_sig, 0.5f);
    bool ran = iui_layout_solve(ctx, win);
    iui_layout_stats_t after = iui_layout_stats(ctx);
    CHECK(!ran, "paint-only signal updates skip layout completely");
    CHECK(after.layout_pass_count == before.layout_pass_count, "layout_pass_count unchanged on paint-only");
    CHECK(after.layout_node_visits == 0u, "layout_node_visits == 0 on paint-only");

    /* 5-regime rem breakpoints */
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    CHECK(iui_breakpoint(tok, 300.0f) == IUI_BP_XS, "300px < 24rem => XS");
    CHECK(iui_breakpoint(tok, 420.0f) == IUI_BP_SM, "420px => SM");
    CHECK(iui_breakpoint(tok, 600.0f) == IUI_BP_MD, "600px => MD");
    CHECK(iui_breakpoint(tok, 800.0f) == IUI_BP_LG, "800px => LG");
    CHECK(iui_breakpoint(tok, 1280.0f) == IUI_BP_XL, "1280px >= 64rem => XL");

    iui_ctx_destroy(ctx);
}

/* ==================== 5. Event Router, Inverse 2D Affine Hit-Test, Focus Traps & DnD ==================== */

typedef struct {
    int seq[16];
    int len;
    bool stop_at_parent;
    int dbl_clicks;
    int triple_clicks;
    int enters;
    int leaves;
    bool dropped;
} ev_log_t;

static void on_ev_tag(iui_ev_t *ev, void *ud) {
    ev_log_t *l = (ev_log_t *)ud;
    int tag = (int)iui_node_user_id(ev->ctx, ev->current_target) * 10 + (int)ev->phase;
    if (l->len < 16) l->seq[l->len++] = tag;
    if (l->stop_at_parent && ev->phase == IUI_PHASE_BUBBLE &&
        iui_node_user_id(ev->ctx, ev->current_target) == 2u) {
        ev->stop_propagation = true;
    }
}

static void on_dbl(iui_ev_t *ev, void *ud)    { (void)ev; ((ev_log_t *)ud)->dbl_clicks++; }
static void on_triple(iui_ev_t *ev, void *ud) { (void)ev; ((ev_log_t *)ud)->triple_clicks++; }
static void on_enter(iui_ev_t *ev, void *ud)  { (void)ev; ((ev_log_t *)ud)->enters++; }
static void on_leave(iui_ev_t *ev, void *ud)  { (void)ev; ((ev_log_t *)ud)->leaves++; }
static void on_drop(iui_ev_t *ev, void *ud)   { ev->drop_accepted = true; ((ev_log_t *)ud)->dropped = true; }

static void test_events_affine_focus_dnd(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Events", 600.0f, 400.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    iui_node_set_user_id(ctx, root, 1u);

    iui_node_t parent = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_set_user_id(ctx, parent, 2u);
    iui_layout_in_t pli = iui_layout_in_default();
    pli.pos = IUI_POS_ABSOLUTE; pli.inset_x = iui_px(20.0f); pli.inset_y = iui_px(20.0f);
    pli.width = iui_px(200.0f); pli.height = iui_px(200.0f);
    iui_node_set_layout(ctx, parent, &pli);
    iui_node_append(ctx, root, parent);

    iui_node_t child = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_set_user_id(ctx, child, 3u);
    iui_layout_in_t cli = iui_layout_in_default();
    cli.width = iui_px(100.0f); cli.height = iui_px(100.0f);
    iui_node_set_layout(ctx, child, &cli);
    iui_node_append(ctx, parent, child);

    /* Z-index overlay sibling on top of child */
    iui_node_t z_hi = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t zli = iui_layout_in_default();
    zli.pos = IUI_POS_ABSOLUTE; zli.inset_x = iui_px(0.0f); zli.inset_y = iui_px(0.0f);
    zli.width = iui_px(40.0f); zli.height = iui_px(40.0f);
    iui_node_set_layout(ctx, z_hi, &zli);
    iui_node_set_z_index(ctx, z_hi, 10);
    iui_node_append(ctx, parent, z_hi);

    /* Transformed node: rect (300, 50, 100, 40) translated (+50, +10) and rotated 90 deg around center (350,70) */
    iui_node_t xform = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t xli = iui_layout_in_default();
    xli.pos = IUI_POS_ABSOLUTE; xli.inset_x = iui_px(300.0f); xli.inset_y = iui_px(50.0f);
    xli.width = iui_px(100.0f); xli.height = iui_px(40.0f);
    iui_node_set_layout(ctx, xform, &xli);
    iui_affine2d_t tf = iui_affine_identity();
    tf.tx = 50.0f; tf.ty = 10.0f; tf.rot_rad = 1.5707963f; /* 90 deg */
    iui_node_set_transform(ctx, xform, tf);
    iui_node_append(ctx, root, xform);

    iui_layout_solve(ctx, win);

    /* Hit test z-index vs child */
    CHECK(iui_node_eq(iui_hit_test(ctx, win, 30.0f, 30.0f, NULL), z_hi), "higher z_index wins hit-test");
    CHECK(iui_node_eq(iui_hit_test(ctx, win, 80.0f, 80.0f, NULL), child), "child hit outside z_hi");

    /* Inverse 2D affine hit-test: after 90 deg rotation around (350,70) + (50,10), center is (400,80),
     * rotated box spans x=[380..420], y=[30..130]. Point (400, 120) hits; (350, 70) misses! */
    CHECK(iui_node_eq(iui_hit_test(ctx, win, 400.0f, 120.0f, NULL), xform), "inverse 2D affine hits rotated box");
    CHECK(!iui_node_eq(iui_hit_test(ctx, win, 350.0f, 70.0f, NULL), xform), "old un-transformed pos misses");

    /* Capture -> Target -> Bubble order */
    ev_log_t log = { 0 };
    iui_node_on(ctx, root,   IUI_EV_CLICK, true,  on_ev_tag, &log);
    iui_node_on(ctx, parent, IUI_EV_CLICK, true,  on_ev_tag, &log);
    iui_node_on(ctx, child,  IUI_EV_CLICK, false, on_ev_tag, &log);
    iui_node_on(ctx, parent, IUI_EV_CLICK, false, on_ev_tag, &log);
    iui_node_on(ctx, root,   IUI_EV_CLICK, false, on_ev_tag, &log);
    iui_node_on(ctx, child,  IUI_EV_DBLCLICK, false, on_dbl, &log);
    iui_node_on(ctx, child,  IUI_EV_TRIPLECLICK, false, on_triple, &log);
    iui_node_on(ctx, child,  IUI_EV_POINTER_ENTER, false, on_enter, &log);
    iui_node_on(ctx, child,  IUI_EV_POINTER_LEAVE, false, on_leave, &log);

    iui_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 100u);
    iui_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 120u);
    CHECK(log.len == 5 &&
          log.seq[0] == 11 && log.seq[1] == 21 && log.seq[2] == 32 &&
          log.seq[3] == 23 && log.seq[4] == 13,
          "exact Capture(root,parent) -> Target(child) -> Bubble(parent,root) order");
    CHECK(log.enters == 1 && log.leaves == 0, "hover enter fired once");

    /* Double & triple click within 400ms */
    log.len = 0; log.stop_at_parent = true;
    iui_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 200u);
    iui_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 220u);
    CHECK(log.len == 4 && log.seq[3] == 23, "stop_propagation halted bubble before root");
    CHECK(log.dbl_clicks == 1, "double click detected");

    iui_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 300u);
    iui_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 320u);
    CHECK(log.triple_clicks == 1, "triple click detected");

    /* Hover leave when moving away */
    iui_input_pointer_move(ctx, win, 550.0f, 350.0f, 400u);
    CHECK(log.leaves == 1, "hover leave fired on exit");

    /* Drag and drop from child -> xform */
    int payload = 777;
    iui_node_set_draggable(ctx, child, true, 1u, &payload);
    iui_node_on(ctx, xform, IUI_EV_DROP, false, on_drop, &log);
    iui_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 500u);
    iui_input_pointer_move(ctx, win, 400.0f, 120.0f, 520u);
    CHECK(iui_is_dragging(ctx), "drag activated past deadzone");
    iui_input_pointer_up(ctx, win, 400.0f, 120.0f, 0u, 540u);
    CHECK(log.dropped && !iui_is_dragging(ctx), "drop delivered to target & drag ended cleanly");

    /* Modal focus trap containment & restore */
    iui_node_t outside_btn = iui_node_create(ctx, IUI_NODE_BOX);
    iui_a11y_set_states(ctx, outside_btn, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_append(ctx, root, outside_btn);

    iui_node_t modal = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t mbtn1 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t mbtn2 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_a11y_set_states(ctx, mbtn1, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_a11y_set_states(ctx, mbtn2, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_append(ctx, modal, mbtn1);
    iui_node_append(ctx, modal, mbtn2);
    iui_node_append(ctx, root, modal);

    iui_focus_set(ctx, outside_btn);
    iui_focus_trap_push(ctx, modal, outside_btn);
    CHECK(iui_node_eq(iui_focus_next(ctx, win), mbtn1), "Tab enters modal btn 1");
    CHECK(iui_node_eq(iui_focus_next(ctx, win), mbtn2), "Tab moves to modal btn 2");
    CHECK(iui_node_eq(iui_focus_next(ctx, win), mbtn1), "Tab wraps inside modal trap (never escapes)");
    iui_focus_trap_pop(ctx);
    CHECK(iui_node_eq(iui_focus_get(ctx), outside_btn), "Popping modal trap restores previous focus");

    iui_ctx_destroy(ctx);
}

/* ==================== 6. Theme Idempotency, Springs, Async Timers, A11y & Render Plan ==================== */

static void on_timer_inc(iui_ctx_t *ctx, void *ud) { (void)ctx; (*(int *)ud)++; }
static void on_wake_inc(void *ud) { (*(int *)ud)++; }
static void on_async_msg(iui_ctx_t *ctx, void *payload, void *ud) {
    (void)ctx;
    *(int *)ud += *(int *)payload;
}

static void test_theme_anim_async_a11y_render_plan(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Flagship", 1024.0f, 700.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* Build Example A style declarative UI */
    iui_sig_t energy = iui_sig_f32(ctx, 0.72f);
    iui_node_t card_node = IUI_NODE_NULL;
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.5f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE }
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "Ignite UI " IGNITE_UI_VERSION_TAG, .badge = "Pure C11 DOD",
                .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2, .backdrop_blur = 16.0f
            }) {
                card_node = iui_builder_parent(ctx);
                IUI_TEXT("Fine-grained signals with zero Clay bloat.", &(iui_text_t){ .role = IUI_TYPE_BODY, .wrap = true });
                IUI_SLIDER(&(iui_slider_t){ .label = "Energy", .value = energy });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Increment", .icon = IUI_ICON_PLUS, .variant = IUI_BTN_SOLID });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Toggle Theme", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_SURFACE });
                }
            }
        }
    }

    iui_layout_solve(ctx, win);

    /* Atomic between-frame theme toggle + 100% idempotent Dark <-> Light roundtrip */
    iui_tokens_t dark_snap = *iui_ctx_tokens(ctx);
    CHECK(iui_theme_get_preset(ctx) == IUI_PRESET_STONEBREAK_DARK, "default theme preset is Stonebreak Dark");
    CHECK(strcmp(iui_theme_preset_name(IUI_PRESET_STONEBREAK_DARK), "Stonebreak Dark") == 0 &&
          strcmp(iui_theme_preset_name(IUI_PRESET_STUDIO_INDIGO), "Studio Indigo") == 0 &&
          strcmp(iui_theme_preset_name(IUI_PRESET_STONEBREAK_LIGHT), "Stonebreak Light") == 0 &&
          strcmp(iui_theme_preset_name(IUI_PRESET_WARM_PAPER), "Warm Paper") == 0,
          "iui_theme_preset_name returns canonical Stonebreak Core display names");
    CHECK(iui_wcag_contrast(dark_snap.fg_primary, dark_snap.surface_card) >= 7.0f, "Stonebreak Dark AAA primary contrast");
    CHECK(iui_wcag_contrast(dark_snap.accent_fg,  dark_snap.surface_card) >= 4.5f, "Stonebreak Dark AA accent contrast");

    /* Verify WCAG 2.2 AA+ contrast across ALL 4 presets & stepped surfaces (base, card, elevated) */
    for (int pi = 0; pi < 4; pi++) {
        iui_theme_t pth;
        iui_tokens_t ptok;
        iui_theme_init_preset(&pth, (iui_theme_preset_t)pi);
        iui_tokens_build(&ptok, &pth, NULL);
        iui_rgba_t surfs[3] = {
            iui_rgba_a(ptok.surface_base, 1.0f),
            iui_rgba_over(ptok.surface_card, iui_rgba_a(ptok.surface_base, 1.0f)),
            iui_rgba_over(ptok.surface_elevated, iui_rgba_a(ptok.surface_base, 1.0f))
        };
        for (int si = 0; si < 3; si++) {
            iui_rgba_t bg = surfs[si];
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.fg_primary, bg), bg) >= 7.0f, "4-preset fg_primary >= 7.0:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.fg_secondary, bg), bg) >= 4.5f, "4-preset fg_secondary >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.fg_tertiary, bg), bg) >= 4.5f, "4-preset fg_tertiary >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.accent_fg, bg), bg) >= 4.5f, "4-preset accent_fg >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.success_fg, bg), bg) >= 4.5f, "4-preset success_fg >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.warning_fg, bg), bg) >= 4.5f, "4-preset warning_fg >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.danger_fg, bg), bg) >= 4.5f, "4-preset danger_fg >= 4.5:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.border_strong, bg), bg) >= 3.0f, "4-preset border_strong >= 3.0:1");
            CHECK(iui_wcag_contrast(iui_rgba_over(ptok.focus_ring, bg), bg) >= 3.0f, "4-preset focus_ring >= 3.0:1");
        }
        CHECK(iui_wcag_contrast(ptok.accent_on, ptok.accent) >= 4.5f, "4-preset accent_on >= 4.5:1 on accent");
        CHECK(iui_wcag_contrast(ptok.danger_on, ptok.danger_bg) >= 4.5f, "4-preset danger_on >= 4.5:1 on danger_bg");
    }

    iui_layout_stats_t l_before = iui_layout_stats(ctx);
    iui_frame_begin(ctx);
    iui_theme_toggle(ctx);
    CHECK(iui_ctx_theme(ctx)->is_dark == true, "mid-frame theme toggle stays atomic until frame_end");
    iui_frame_end(ctx);
    CHECK(iui_ctx_theme(ctx)->is_dark == false, "theme commits atomically at frame boundary");

    iui_tokens_t light_snap = *iui_ctx_tokens(ctx);
    CHECK(iui_wcag_contrast(light_snap.fg_primary, light_snap.surface_card) >= 7.0f, "Stonebreak Light AAA primary contrast");
    CHECK(iui_wcag_contrast(light_snap.accent_fg,  light_snap.surface_card) >= 4.5f, "Stonebreak Light AA accent contrast");

    for (int i = 0; i < 9; i++) iui_theme_toggle(ctx); /* ends back on Dark */
    CHECK(memcmp(&dark_snap, iui_ctx_tokens(ctx), sizeof(iui_tokens_t)) == 0,
          "10x Dark<->Light roundtrip is 100% bit-exact idempotent (zero drift)");
    CHECK(!iui_layout_solve(ctx, win) && iui_layout_stats(ctx).layout_pass_count == l_before.layout_pass_count,
          "Dark<->Light theme switches do 0 layout work");

    /* 144Hz GPU-driven springs (paint-only, 0 layout work, growable > 64 slots) */
    iui_spring_node(ctx, card_node, IUI_ANIM_PROP_TY, 40.0f, iui_spring_snappy());
    for (int f = 0; f < 300; f++) {
        if (!iui_anim_tick(ctx, 1.0f / 144.0f)) break;
    }
    CHECK(iui_anim_active_count(ctx) == 0u, "144Hz spring settled cleanly");
    CHECK_NEAR(iui_node_get_style(ctx, card_node)->transform.ty, 40.0f, 0.05f, "spring reached exact target");
    CHECK(!iui_layout_solve(ctx, win), "spring animation did 0 layout work");

    /* calm_motion snaps immediately */
    iui_set_calm_motion(ctx, true);
    iui_spring_node(ctx, card_node, IUI_ANIM_PROP_OPACITY, 0.8f, iui_spring_snappy());
    CHECK_NEAR(iui_node_get_style(ctx, card_node)->opacity, 0.8f, 0.01f, "calm_motion snapped immediately");

    /* Scope-owned timers & async wake queue */
    int t_fired = 0, t_cancelled = 0, wakes = 0, async_sum = 0;
    iui_async_set_hooks(ctx, on_wake_inc, &wakes, NULL, NULL, NULL);

    iui_scope_t tsc = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, tsc);
    iui_timer_t doomed = iui_timer_after(ctx, 50u, on_timer_inc, &t_cancelled);
    iui_scope_pop(ctx);
    CHECK(iui_timer_is_alive(ctx, doomed), "scoped timer alive");
    iui_scope_dispose(ctx, tsc);
    CHECK(!iui_timer_is_alive(ctx, doomed), "scope dispose auto-cancelled timer");

    iui_timer_every(ctx, 100u, on_timer_inc, &t_fired);
    iui_timers_tick(ctx, 100u);
    iui_timers_tick(ctx, 250u);
    CHECK(t_cancelled == 0 && t_fired == 2, "cancelled timer never fired; repeating timer fired cleanly");

    int p1 = 15, p2 = 27;
    iui_async_post(ctx, on_async_msg, &p1, &async_sum);
    iui_async_post(ctx, on_async_msg, &p2, &async_sum);
    CHECK(wakes == 2 && iui_async_pending_count(ctx) == 2u, "async_post triggered backend wake callback");
    CHECK(iui_async_drain(ctx) == 2u && async_sum == 42, "async_drain processed queue inside batch");

    /* Persistent A11y incremental change log + WCAG Auditor + JSON output */
    CHECK(iui_a11y_pending_changes(ctx) > 0u, "a11y incremental change log recorded tree mounts");
    iui_a11y_change_t chgs[64];
    uint32_t drained = iui_a11y_drain_changes(ctx, chgs, 64u);
    CHECK(drained > 0u, "drained a11y changes cleanly");

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    bool audit_ok = iui_audit_window(ctx, win, &rep);
    CHECK(audit_ok && rep.count == 0u, "declarative flagship UI passes WCAG 2.2 AA+ runtime audit with 0 issues");

    iui_str_buf_t json;
    iui_str_buf_init(&json, iui_alloc_default());
    iui_audit_write_json(&rep, &json);
    CHECK(strstr(iui_str_buf_cstr(&json), "\"ok\":true") != NULL, "audit JSON serializer outputs ok:true");
    iui_a11y_dump_json(ctx, win, &json);
    CHECK(strstr(iui_str_buf_cstr(&json), "\"role\":\"button\"") != NULL, "a11y tree JSON contains button role");
    iui_str_buf_free(&json);
    iui_audit_report_free(&rep);

    /* Render plan compiler: shadow + backdrop blur + balanced layers/clips + clean skip */
    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());
    CHECK(iui_render_plan_compile(ctx, win, &plan, true), "render plan compiled");
    int layer_bal = 0, clip_bal = 0, shadows = 0, blurs = 0;
    for (uint32_t i = 0; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_LAYER_PUSH)    layer_bal++;
        if (plan.cmds[i].kind == IUI_CMD_LAYER_POP)     layer_bal--;
        if (plan.cmds[i].kind == IUI_CMD_CLIP_PUSH)     clip_bal++;
        if (plan.cmds[i].kind == IUI_CMD_CLIP_POP)      clip_bal--;
        if (plan.cmds[i].kind == IUI_CMD_SHADOW)        shadows++;
        if (plan.cmds[i].kind == IUI_CMD_BACKDROP_BLUR) blurs++;
    }
    CHECK(layer_bal == 0 && clip_bal == 0, "render plan layer & clip push/pop strictly balanced");
    CHECK(shadows >= 1 && blurs >= 1, "render plan emitted SDF shadow & Kawase backdrop blur commands");
    CHECK(!iui_render_plan_compile(ctx, win, &plan, false), "clean frame skips render plan recompile");

    iui_render_plan_free(&plan);
    iui_ctx_destroy(ctx);
}

/* ==================== 7. Regression Tests (M1 Verification Fixes) ==================== */

typedef struct {
    iui_ctx_t *ctx;
    iui_win_t  win;
    iui_sig_t  outer_color;
    iui_sig_t  outer_val;
    iui_node_t slider_track;
    int        outer_eff_runs;
    int        dying_eff_runs;
} uaf_reg_t;

static void uaf_early_cleanup(void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    /* Mutating outer signals inside an earlier cleanup MUST NOT UAF a dying binding or slider! */
    iui_sig_set_rgba(r->ctx, r->outer_color, iui_rgba(0.1f, 0.9f, 0.2f, 1.0f));
    iui_sig_set_f32(r->ctx, r->outer_val, 0.95f);
    /* Synthetic event targeting destroyed slider track must safely no-op */
    iui_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win    = r->win;
    ev.type   = IUI_EV_POINTER_DOWN;
    ev.target = r->slider_track;
    iui_event_dispatch(r->ctx, &ev);
}

static void uaf_outer_eff(iui_ctx_t *ctx, void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    (void)iui_sig_get_rgba(ctx, r->outer_color);
    (void)iui_sig_get_f32(ctx, r->outer_val);
    r->outer_eff_runs++;
}

static void uaf_inner_cleanup(void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    iui_sig_set_rgba(r->ctx, r->outer_color, iui_rgba(0.8f, 0.2f, 0.5f, 1.0f));
}

static void uaf_dying_eff(iui_ctx_t *ctx, void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    (void)iui_sig_get_f32(ctx, r->outer_val);
    iui_on_cleanup(ctx, uaf_inner_cleanup, r);
    r->dying_eff_runs++;
}

static void test_reg_scope_dispose_no_uaf(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "UAFReg", 400.0f, 300.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    uaf_reg_t r;
    memset(&r, 0, sizeof(r));
    r.ctx         = ctx;
    r.win         = win;
    r.outer_color = iui_sig_rgba(ctx, iui_rgba(0.2f, 0.2f, 0.2f, 1.0f));
    r.outer_val   = iui_sig_f32(ctx, 0.25f);

    iui_node_t outer_box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, root, outer_box);
    iui_effect_create(ctx, uaf_outer_eff, &r);
    CHECK(r.outer_eff_runs == 1, "reg1: outer effect ran initially");

    iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, sc);
    iui_on_cleanup(ctx, uaf_early_cleanup, &r);
    iui_bind_bg_color(ctx, outer_box, r.outer_color);
    iui_effect_create(ctx, uaf_dying_eff, &r);
    IUI_MOUNT(ctx, root) {
        r.slider_track = IUI_SLIDER(&(iui_slider_t){ .label = "Scoped", .value = r.outer_val });
    }
    iui_scope_pop(ctx);

    CHECK(r.dying_eff_runs == 1, "reg1: dying effect ran once before dispose");
    iui_scope_dispose(ctx, sc);
    CHECK(!iui_node_is_alive(ctx, r.slider_track), "reg1: slider track destroyed with scope");
    CHECK(r.dying_eff_runs == 1, "reg1: dying effect NEVER re-ran during scope dispose");
    CHECK(r.outer_eff_runs == 2, "reg1: surviving outer effect flushed cleanly after dispose");

    /* Subsequent writes to outer signals must not hit any freed binding/slider */
    iui_sig_set_rgba(ctx, r.outer_color, iui_rgba(1.0f, 1.0f, 0.0f, 1.0f));
    iui_sig_set_f32(ctx, r.outer_val, 0.5f);
    CHECK(r.dying_eff_runs == 1, "reg1: disposed effects remain dead after subsequent writes");

    iui_ctx_destroy(ctx);
}

typedef struct {
    iui_sig_t src;
    int      *counter;
} fanout_ud_t;

static void fanout_eff(iui_ctx_t *ctx, void *ud) {
    fanout_ud_t *f = (fanout_ud_t *)ud;
    (void)iui_sig_get_i32(ctx, f->src);
    (*f->counter)++;
}

static void test_reg_large_fanout_and_timers(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_sig_t src = iui_sig_i32(ctx, 0);
    int eff_runs = 0;
    fanout_ud_t fud = { src, &eff_runs };

    const int N_EFF = 1500;
    for (int i = 0; i < N_EFF; i++) {
        iui_effect_create(ctx, fanout_eff, &fud);
    }
    CHECK(eff_runs == N_EFF, "reg2: all 1500 effects ran on init");

    eff_runs = 0;
    iui_sig_set_i32(ctx, src, 1);
    CHECK(eff_runs == N_EFF, "reg2: all 1500 distinct effects ran on first write (0 dropped)");

    eff_runs = 0;
    iui_sig_set_i32(ctx, src, 2);
    CHECK(eff_runs == N_EFF, "reg2: all 1500 distinct effects ran on second write (0 wedged)");

    /* 2,500 simultaneous timers (> old 2048 guard) */
    int timer_fires = 0;
    const int N_TMR = 2500;
    for (int i = 0; i < N_TMR; i++) {
        iui_timer_after(ctx, 10u, on_timer_inc, &timer_fires);
    }
    iui_timers_tick(ctx, 20u);
    CHECK(timer_fires == N_TMR, "reg2: all 2500 simultaneous timers fired without drop");
    CHECK(iui_timer_active_count(ctx) == 0u, "reg2: all 2500 one-shot timers retired cleanly");

    iui_ctx_destroy(ctx);
}

static void test_reg_grid_minmax_fr_no_overflow(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "GridMinMax", 600.0f, 300.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* Case A: minmax(200px, 1fr) 1fr inside 300px -> MUST be 200px + 100px = 300px (0 overflow!) */
    iui_node_t g1 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t g1li = iui_layout_in_default();
    g1li.display = IUI_DISPLAY_GRID; g1li.width = iui_px(300.0f);
    iui_grid_parse_tracks("minmax(200px, 1fr) 1fr", g1li.grid_cols, &g1li.grid_col_count,
                          &g1li.grid_auto_fit, &g1li.grid_auto_fit_track);
    iui_node_set_layout(ctx, g1, &g1li);
    iui_node_append(ctx, root, g1);

    iui_layout_in_t cell_li = iui_layout_in_default();
    cell_li.height = iui_px(40.0f);
    iui_node_t a0 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t a1 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_set_layout(ctx, a0, &cell_li);
    iui_node_set_layout(ctx, a1, &cell_li);
    iui_node_append(ctx, g1, a0);
    iui_node_append(ctx, g1, a1);

    /* Case B: multi-iteration freeze: minmax(200px, 1fr) minmax(150px, 2fr) 1fr inside 400px -> 200 + 150 + 50 */
    iui_node_t g2 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t g2li = iui_layout_in_default();
    g2li.display = IUI_DISPLAY_GRID; g2li.width = iui_px(400.0f);
    iui_grid_parse_tracks("minmax(200px, 1fr) minmax(150px, 2fr) 1fr", g2li.grid_cols, &g2li.grid_col_count,
                          &g2li.grid_auto_fit, &g2li.grid_auto_fit_track);
    iui_node_set_layout(ctx, g2, &g2li);
    iui_node_append(ctx, root, g2);

    iui_node_t b0 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t b1 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t b2 = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_set_layout(ctx, b0, &cell_li);
    iui_node_set_layout(ctx, b1, &cell_li);
    iui_node_set_layout(ctx, b2, &cell_li);
    iui_node_append(ctx, g2, b0);
    iui_node_append(ctx, g2, b1);
    iui_node_append(ctx, g2, b2);

    iui_layout_solve(ctx, win);

    iui_rect_t ra0 = iui_node_rect(ctx, a0);
    iui_rect_t ra1 = iui_node_rect(ctx, a1);
    CHECK_NEAR(ra0.w, 200.0f, 0.5f, "reg3: minmax(200px, 1fr) frozen at 200px");
    CHECK_NEAR(ra1.w, 100.0f, 0.5f, "reg3: sibling 1fr gets exact remaining 100px (0 overflow)");
    CHECK_NEAR(ra1.x + ra1.w, 300.0f, 0.5f, "reg3: total grid width equals 300px");

    iui_rect_t rb0 = iui_node_rect(ctx, b0);
    iui_rect_t rb1 = iui_node_rect(ctx, b1);
    iui_rect_t rb2 = iui_node_rect(ctx, b2);
    CHECK_NEAR(rb0.w, 200.0f, 0.5f, "reg3: multi-freeze col0 = 200px");
    CHECK_NEAR(rb1.w, 150.0f, 0.5f, "reg3: multi-freeze col1 = 150px");
    CHECK_NEAR(rb2.w,  50.0f, 0.5f, "reg3: multi-freeze col2 = 50px");
    CHECK_NEAR(rb2.x + rb2.w, 400.0f, 0.5f, "reg3: multi-freeze total width = 400px");

    iui_ctx_destroy(ctx);
}

typedef struct {
    uint64_t   keys[8];
    iui_node_t node_for_100;
    iui_node_t node_for_200;
} vreg_t;

static uint64_t vreg_key_fn(uint32_t idx, void *ud) {
    return ((const vreg_t *)ud)->keys[idx];
}

static void vreg_mount_row(iui_ctx_t *ctx, iui_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx;
    vreg_t *vr = (vreg_t *)ud;
    iui_node_set_user_id(ctx, row, key);
    if (key == 100u) vr->node_for_100 = row;
    if (key == 200u) vr->node_for_200 = row;
}

static void test_reg_virtual_list_reorder_dirty(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "VirtReorder", 400.0f, 300.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t scroller = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t sli = iui_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = iui_px(400.0f); sli.height = iui_px(280.0f);
    iui_node_set_layout(ctx, scroller, &sli);
    iui_node_append(ctx, root, scroller);

    vreg_t vr;
    memset(&vr, 0, sizeof(vr));
    vr.keys[0] = 100u; vr.keys[1] = 200u; vr.keys[2] = 300u; vr.keys[3] = 400u; vr.keys[4] = 500u;

    iui_sig_t tot = iui_sig_i32(ctx, 5);
    iui_virtual_list_t *vl = iui_virtual_list_create(ctx, scroller, tot, 2.0f, 1u,
                                                     vreg_key_fn, vreg_mount_row, &vr);
    iui_layout_solve(ctx, win);
    float row_h = 2.0f * iui_ctx_tokens(ctx)->rem_px; /* 28px */
    CHECK_NEAR(iui_node_rect(ctx, vr.node_for_100).y, 0.0f,  0.5f, "reg4: initial key 100 at y=0");
    CHECK_NEAR(iui_node_rect(ctx, vr.node_for_200).y, row_h, 0.5f, "reg4: initial key 200 at y=row_h");

    /* Reorder kept keys [200, 100, ...] in place without changing total count */
    vr.keys[0] = 200u;
    vr.keys[1] = 100u;
    iui_virtual_list_sync(ctx, vl);
    bool ran = iui_layout_solve(ctx, win);
    CHECK(ran, "reg4: reordering kept virtual rows marks layout dirty so solve runs");
    CHECK_NEAR(iui_node_rect(ctx, vr.node_for_200).y, 0.0f,  0.5f, "reg4: kept key 200 moved to y=0");
    CHECK_NEAR(iui_node_rect(ctx, vr.node_for_100).y, row_h, 0.5f, "reg4: kept key 100 moved to y=row_h");

    iui_ctx_destroy(ctx);
}

static void reparent_ud_free(void *ud) {
    free(ud);
}

static void reparent_click_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    *(int *)ud += 1;
}

static void test_reg_scope_dispose_reparented_nodes(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "ReparentScope", 400.0f, 300.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, sc);

    int *heap_ud = (int *)calloc(1u, sizeof(int));
    iui_on_cleanup(ctx, reparent_ud_free, heap_ud);

    /* Create A, B, C in order so scope intrusive list is C -> B -> A; reparent B under C */
    iui_node_t nodeA = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_on(ctx, nodeA, IUI_EV_CLICK, false, reparent_click_cb, heap_ud);
    iui_node_t nodeB = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_t nodeC = iui_node_create(ctx, IUI_NODE_BOX);

    iui_node_append(ctx, root, nodeA);
    iui_node_append(ctx, root, nodeC);
    iui_node_append(ctx, nodeC, nodeB);
    iui_scope_pop(ctx);

    CHECK(iui_node_alive_count(ctx) == 4u, "reg1b: root + A + B + C alive before dispose");
    iui_scope_dispose(ctx, sc);

    CHECK(!iui_node_is_alive(ctx, nodeA), "reg1b: nodeA destroyed (scope list not severed)");
    CHECK(!iui_node_is_alive(ctx, nodeB), "reg1b: nodeB destroyed");
    CHECK(!iui_node_is_alive(ctx, nodeC), "reg1b: nodeC destroyed");
    CHECK(iui_node_alive_count(ctx) == 1u, "reg1b: only window root remains alive");

    /* Dispatching to stale nodeA handle must safely no-op (zero UAF on freed heap_ud) */
    iui_ev_t clk;
    memset(&clk, 0, sizeof(clk));
    clk.win    = win;
    clk.type   = IUI_EV_CLICK;
    clk.target = nodeA;
    iui_event_dispatch(ctx, &clk);

    iui_ctx_destroy(ctx);
}

/* ==================== 8. M6 Ruthless Overflow Auditor & Scope-Owned Listeners ==================== */

static bool audit_has_code(const iui_audit_report_t *rep, iui_audit_code_t code) {
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) return true;
    }
    return false;
}

static void root_scope_move_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    *(int *)ud += 1;
}

static void test_m6_ruthless_overflow_auditor_and_scope_listeners(void) {
    /* 1. CHILD_OVERFLOW_X fires when non-floating child exceeds non-scroll_x parent */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "AuditOX", 600.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        iui_node_t par = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t pli = iui_layout_in_default();
        pli.width = iui_px(200.0f); pli.height = iui_px(100.0f);
        iui_node_set_layout(ctx, par, &pli);
        iui_node_append(ctx, root, par);

        iui_node_t ch = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t cli = iui_layout_in_default();
        cli.width = iui_px(260.0f); cli.height = iui_px(40.0f);
        iui_node_set_layout(ctx, ch, &cli);
        iui_node_append(ctx, par, ch);

        iui_layout_solve(ctx, win);
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        CHECK(!iui_audit_window(ctx, win, &rep) && audit_has_code(&rep, IUI_AUDIT_CHILD_OVERFLOW_X),
              "m6: CHILD_OVERFLOW_X fires when flow child exceeds non-scroll_x parent");

        /* Enabling scroll_x on parent makes horizontal overflow valid */
        pli.scroll_x = true;
        iui_node_set_layout(ctx, par, &pli);
        iui_layout_solve(ctx, win);
        CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: CHILD_OVERFLOW_X passes cleanly when parent has scroll_x=true");

        iui_audit_report_free(&rep);
        iui_ctx_destroy(ctx);
    }

    /* 2. CHILD_OVERFLOW_Y fires when non-floating child exceeds non-scroll_y parent */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "AuditOY", 600.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        iui_node_t par = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t pli = iui_layout_in_default();
        pli.dir = IUI_DIR_COL; pli.width = iui_px(200.0f); pli.height = iui_px(60.0f);
        iui_node_set_layout(ctx, par, &pli);
        iui_node_append(ctx, root, par);

        iui_node_t ch = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t cli = iui_layout_in_default();
        cli.width = iui_px(180.0f); cli.height = iui_px(120.0f); cli.flex_shrink = 0.0f;
        iui_node_set_layout(ctx, ch, &cli);
        iui_node_append(ctx, par, ch);

        iui_layout_solve(ctx, win);
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        CHECK(!iui_audit_window(ctx, win, &rep) && audit_has_code(&rep, IUI_AUDIT_CHILD_OVERFLOW_Y),
              "m6: CHILD_OVERFLOW_Y fires when flow child exceeds non-scroll_y parent");

        /* Floating (ABSOLUTE) child is exempt from flow parent bounds */
        cli.pos = IUI_POS_ABSOLUTE;
        iui_node_set_layout(ctx, ch, &cli);
        iui_layout_solve(ctx, win);
        CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: CHILD_OVERFLOW_Y ignores floating IUI_POS_ABSOLUTE children");

        iui_audit_report_free(&rep);
        iui_ctx_destroy(ctx);
    }

    /* 3. TEXT_OVERFLOW fires on single-line width overflow AND wrapped height overflow */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "AuditTXT", 600.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        /* 3a: single-line text in too-narrow box */
        iui_node_t t1 = iui_node_create(ctx, IUI_NODE_TEXT);
        iui_node_set_text_style(ctx, t1, IUI_TYPE_BODY, IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), false);
        iui_node_set_text(ctx, t1, "This single-line label is far wider than forty pixels");
        iui_layout_in_t t1li = iui_layout_in_default();
        t1li.width = iui_px(40.0f); t1li.height = iui_px(24.0f);
        iui_node_set_layout(ctx, t1, &t1li);
        iui_node_append(ctx, root, t1);

        iui_layout_solve(ctx, win);
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        CHECK(!iui_audit_window(ctx, win, &rep) && audit_has_code(&rep, IUI_AUDIT_TEXT_OVERFLOW),
              "m6: TEXT_OVERFLOW fires when single-line text exceeds box width");

        /* 3b: wrapped text in too-short box */
        iui_node_set_text_style(ctx, t1, IUI_TYPE_BODY, IUI_TOK_FG_PRIMARY, iui_rgba(0, 0, 0, 0), true);
        t1li.width = iui_px(120.0f); t1li.height = iui_px(18.0f);
        iui_node_set_layout(ctx, t1, &t1li);
        iui_layout_solve(ctx, win);
        CHECK(!iui_audit_window(ctx, win, &rep) && audit_has_code(&rep, IUI_AUDIT_TEXT_OVERFLOW),
              "m6: TEXT_OVERFLOW fires when wrapped text exceeds box height");

        /* Valid auto-height wrapped text passes cleanly */
        t1li.width = iui_px(220.0f); t1li.height = iui_auto();
        iui_node_set_layout(ctx, t1, &t1li);
        iui_layout_solve(ctx, win);
        CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: TEXT_OVERFLOW passes cleanly on properly sized wrapped text");

        iui_audit_report_free(&rep);
        iui_ctx_destroy(ctx);
    }

    /* 4. SIBLING_OVERLAP fires when flow siblings overlap > 2px in both X and Y */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "AuditOVL", 600.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        iui_node_t row = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t rli = iui_layout_in_default();
        rli.dir = IUI_DIR_ROW; rli.width = iui_px(300.0f); rli.height = iui_px(80.0f);
        iui_node_set_layout(ctx, row, &rli);
        iui_node_append(ctx, root, row);

        iui_node_t a = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t ali = iui_layout_in_default();
        ali.width = iui_px(100.0f); ali.height = iui_px(50.0f);
        iui_node_set_layout(ctx, a, &ali);
        iui_node_append(ctx, row, a);

        iui_node_t b = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t bli = iui_layout_in_default();
        bli.width = iui_px(100.0f); bli.height = iui_px(50.0f);
        bli.margin.left = iui_px(-20.0f); /* deliberate 20px overlap with sibling a */
        iui_node_set_layout(ctx, b, &bli);
        iui_node_append(ctx, row, b);

        iui_layout_solve(ctx, win);
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        CHECK(!iui_audit_window(ctx, win, &rep) && audit_has_code(&rep, IUI_AUDIT_SIBLING_OVERLAP),
              "m6: SIBLING_OVERLAP fires when flow siblings overlap > 2px in X and Y");

        /* Fix negative margin -> passes cleanly */
        bli.margin.left = iui_px(8.0f);
        iui_node_set_layout(ctx, b, &bli);
        iui_layout_solve(ctx, win);
        CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: SIBLING_OVERLAP passes cleanly on non-overlapping siblings");

        iui_audit_report_free(&rep);
        iui_ctx_destroy(ctx);
    }

    /* 5. Scope-owned event listener on win_root auto-unregisters BEFORE cleanup frees userdata */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "ScopeLis", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_layout_solve(ctx, win);

        iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
        iui_scope_push(ctx, sc);
        int *heap_hits = (int *)calloc(1u, sizeof(int));
        iui_on_cleanup(ctx, reparent_ud_free, heap_hits);
        iui_node_on(ctx, root, IUI_EV_POINTER_MOVE, true, root_scope_move_cb, heap_hits);
        iui_scope_pop(ctx);

        iui_input_pointer_move(ctx, win, 50.0f, 50.0f, 10u);
        CHECK(*heap_hits == 1, "m6: win_root listener fires while owning scope is alive");

        /* Dispose scope -> MUST detach win_root listener before freeing heap_hits */
        iui_scope_dispose(ctx, sc);
        iui_input_pointer_move(ctx, win, 60.0f, 60.0f, 20u);
        iui_input_pointer_down(ctx, win, 60.0f, 60.0f, 0u, 30u);
        iui_input_pointer_up(ctx, win, 60.0f, 60.0f, 0u, 40u);
        CHECK(true, "m6: pointer events after scope dispose never touch freed win_root listener ud");

        iui_ctx_destroy(ctx);
    }
}

/* ==================== 9. M9 Core DX Ergonomics & Layout Polish ==================== */

typedef struct {
    int   mount_count;
    int   cleanup_count;
    int   click_count;
    int   last_val;
    iui_sig_i32_t dep;
} m9_slot_ud_t;

static void m9_slot_inner_cleanup(void *ud) {
    m9_slot_ud_t *s = (m9_slot_ud_t *)ud;
    s->cleanup_count++;
}

static void m9_slot_mount(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    m9_slot_ud_t *s = (m9_slot_ud_t *)ud;
    s->mount_count++;
    s->last_val = (int)iui_get(ctx, s->dep);
    int *scoped_buf = (int *)iui_scope_calloc(ctx, 16u, sizeof(int));
    if (scoped_buf) scoped_buf[0] = s->last_val;
    iui_on_cleanup(ctx, m9_slot_inner_cleanup, s);
    IUI_MOUNT(ctx, parent) {
        IUI_TEXT("Slot child", &(iui_text_t){ .role = IUI_TYPE_BODY });
    }
}

static void m9_btn_click_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    int *cnt = (int *)ud;
    (*cnt)++;
}

static int32_t m9_double_memo(iui_ctx_t *ctx, void *ud) {
    iui_sig_i32_t *src = (iui_sig_i32_t *)ud;
    return iui_get(ctx, *src) * 2;
}

typedef struct {
    double fake_ms;
    char   last_hash[64];
    char   last_title[64];
} m9_fake_be_t;

static double m9_be_now_f64(void *ud) {
    return ((m9_fake_be_t *)ud)->fake_ms;
}

static void m9_be_set_route(void *ud, iui_win_t win, const char *hash, const char *title) {
    (void)win;
    m9_fake_be_t *fb = (m9_fake_be_t *)ud;
    snprintf(fb->last_hash, sizeof(fb->last_hash), "%s", hash ? hash : "");
    snprintf(fb->last_title, sizeof(fb->last_title), "%s", title ? title : "");
}

static void test_m9_core_dx_ergonomics(void) {
    /* 1. iui_scope_alloc / iui_scope_calloc zero-init & auto-free on scope dispose */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
        iui_scope_push(ctx, sc);
        uint64_t *arr = (uint64_t *)iui_scope_calloc(ctx, 32u, sizeof(uint64_t));
        CHECK(arr != NULL, "m9: iui_scope_calloc returns non-NULL");
        bool all_zero = true;
        for (uint32_t i = 0u; i < 32u; i++) {
            if (arr && arr[i] != 0u) all_zero = false;
        }
        CHECK(all_zero, "m9: iui_scope_calloc memory is zero-initialized");
        char *buf = (char *)iui_scope_alloc(ctx, 128u);
        CHECK(buf != NULL && buf[0] == '\0' && buf[127] == '\0', "m9: iui_scope_alloc zero-initialized");
        CHECK(iui_scope_alloc(ctx, 0u) == NULL, "m9: iui_scope_alloc(0) returns NULL");
        iui_scope_pop(ctx);
        iui_scope_dispose(ctx, sc); /* ASan+LSan verifies 0 leaks */
        iui_ctx_destroy(ctx);
    }

    /* 2. Compile-time _Generic typed signals: bool, i32, f32, str, rgba + typed memo */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_sig_bool_t sb = iui_tsig_bool(ctx, false);
        iui_sig_i32_t  si = iui_tsig_i32(ctx, 7);
        iui_sig_f32_t  sf = iui_tsig_f32(ctx, 1.5f);
        iui_sig_str_t  ss = iui_tsig_str(ctx, "hello");
        iui_sig_rgba_t sc = iui_tsig_rgba(ctx, iui_rgba(0.1f, 0.2f, 0.3f, 1.0f));
        iui_sig_i32_t  dbl = iui_tmemo_i32(ctx, m9_double_memo, &si);

        CHECK(iui_get(ctx, sb) == false, "m9: _Generic bool get");
        CHECK(iui_get(ctx, si) == 7 && iui_get(ctx, dbl) == 14, "m9: _Generic i32 + memo get");
        CHECK(fabsf(iui_get(ctx, sf) - 1.5f) < 1e-4f, "m9: _Generic f32 get");
        CHECK(strcmp(iui_get(ctx, ss), "hello") == 0, "m9: _Generic str get");
        CHECK(iui_rgba_eq(iui_get(ctx, sc), iui_rgba(0.1f, 0.2f, 0.3f, 1.0f)), "m9: _Generic rgba get");

        CHECK(iui_set(ctx, sb, true) && iui_get(ctx, sb) == true, "m9: _Generic bool set");
        CHECK(!iui_set(ctx, sb, true), "m9: _Generic bool equality short-circuit");
        CHECK(iui_set(ctx, si, 21) && iui_get(ctx, dbl) == 42, "m9: _Generic i32 set updates memo");
        CHECK(iui_set(ctx, sf, 3.25f) && fabsf(iui_get(ctx, sf) - 3.25f) < 1e-4f, "m9: _Generic f32 set");
        CHECK(iui_set(ctx, ss, "ignite") && strcmp(iui_get(ctx, ss), "ignite") == 0, "m9: _Generic str set");
        CHECK(iui_set(ctx, sc, iui_rgba(0.9f, 0.4f, 0.1f, 1.0f)) &&
              iui_rgba_eq(iui_get(ctx, sc), iui_rgba(0.9f, 0.4f, 0.1f, 1.0f)), "m9: _Generic rgba set");

        iui_ctx_destroy(ctx);
    }

    /* 3. Direct reactive & layout fields on iui_box_t, iui_text_t, iui_btn_t (0 layout passes on paint-only!) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Direct", 640.0f, 480.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        iui_sig_rgba_t bg_s  = iui_tsig_rgba(ctx, iui_rgba(0.15f, 0.18f, 0.22f, 1.0f));
        iui_sig_f32_t  op_s  = iui_tsig_f32(ctx, 1.0f);
        iui_sig_bool_t vis_s = iui_tsig_bool(ctx, true);
        iui_sig_rgba_t fg_s  = iui_tsig_rgba(ctx, iui_rgba(0.95f, 0.96f, 0.98f, 1.0f));
        iui_sig_bool_t dis_s = iui_tsig_bool(ctx, false);
        iui_sig_str_t  lbl_s = iui_tsig_str(ctx, "Run");
        iui_sig_i32_t  ton_s = iui_tsig_i32(ctx, (int32_t)IUI_TONE_ACCENT);

        int clicks = 0;
        iui_node_t def_box = IUI_NODE_NULL, reactive_box = IUI_NODE_NULL, rtxt = IUI_NODE_NULL, rbtn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            def_box = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_rem(8.0f), .h = iui_rem(4.0f) } });
            reactive_box = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(16.0f), .h = iui_rem(10.0f), .scroll_y = true,
                            .clip_overflow = true, .no_shrink = true, .cursor = IUI_CURSOR_GRAB },
                .style  = { .bg_sig = bg_s.sig, .opacity_sig = op_s.sig, .visible_sig = vis_s.sig },
            });
            IUI_INTO(reactive_box) {
                rtxt = IUI_TEXT("Reactive FG", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_sig = fg_s.sig, .no_shrink = true });
                rbtn = IUI_BUTTON(&(iui_btn_t){
                    .label_sig = lbl_s.sig, .disabled_sig = dis_s.sig, .tone_sig = ton_s.sig,
                    .variant = IUI_BTN_SURFACE, .on_click = m9_btn_click_cb, .ud = &clicks,
                });
            }
        }

        CHECK(fabsf(iui_node_get_layout(ctx, def_box)->flex_shrink - 1.0f) < 1e-4f,
              "m9: {0} box spec preserves default flex_shrink = 1.0f");
        CHECK(fabsf(iui_node_get_layout(ctx, reactive_box)->flex_shrink - 0.0f) < 1e-4f &&
              iui_node_get_layout(ctx, reactive_box)->scroll_y &&
              iui_node_get_layout(ctx, reactive_box)->clip_overflow &&
              iui_node_get_style(ctx, reactive_box)->cursor == IUI_CURSOR_GRAB,
              "m9: box layout spec wires scroll_y, clip_overflow, no_shrink, cursor");
        CHECK(fabsf(iui_node_get_layout(ctx, rtxt)->flex_shrink - 0.0f) < 1e-4f,
              "m9: text no_shrink sets flex_shrink = 0.0f");

        iui_layout_solve(ctx, win);
        uint64_t passes_before = iui_layout_stats(ctx).layout_pass_count;

        /* Paint-only signal updates MUST cause ZERO layout passes! */
        iui_set(ctx, bg_s, iui_rgba(0.25f, 0.30f, 0.40f, 1.0f));
        iui_set(ctx, op_s, 0.75f);
        iui_set(ctx, fg_s, iui_rgba(0.90f, 0.80f, 0.20f, 1.0f));
        iui_set(ctx, ton_s, (int32_t)IUI_TONE_DANGER);
        iui_set(ctx, dis_s, true);
        CHECK(!iui_layout_solve(ctx, win), "m9: paint-only bg/opacity/fg/tone/disabled updates skip layout solve");
        CHECK(iui_layout_stats(ctx).layout_pass_count == passes_before,
              "m9: layout_passes_delta == 0 on paint-only spec bindings");

        /* Disabled button suppresses clicks; re-enabling restores clicks */
        iui_rect_t br = iui_node_rect(ctx, rbtn);
        float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;
        iui_input_pointer_down(ctx, win, bx, by, 0u, 10u);
        iui_input_pointer_up(ctx, win, bx, by, 0u, 20u);
        CHECK(clicks == 0, "m9: button with disabled_sig=true suppresses on_click");

        iui_set(ctx, dis_s, false);
        CHECK(iui_layout_stats(ctx).layout_pass_count == passes_before,
              "m9: re-enabling disabled_sig causes 0 layout passes");
        iui_input_pointer_down(ctx, win, bx, by, 0u, 30u);
        iui_input_pointer_up(ctx, win, bx, by, 0u, 40u);
        CHECK(clicks == 1, "m9: button fires on_click once disabled_sig=false");

        /* label_sig updates button text; visible_sig hides box */
        iui_set(ctx, lbl_s, "Running...");
        iui_node_t btxt = iui_node_first_child(ctx, rbtn);
        CHECK(strcmp(iui_node_get_text(ctx, btxt), "Running...") == 0, "m9: button label_sig updated text");
        iui_set(ctx, vis_s, false);
        CHECK(iui_node_get_layout(ctx, reactive_box)->display == IUI_DISPLAY_NONE, "m9: visible_sig=false hides box");

        iui_ctx_destroy(ctx);
    }

    /* 4. IUI_REACTIVE_SLOT automatic child-scope disposal & remount */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Slot", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        m9_slot_ud_t su;
        memset(&su, 0, sizeof(su));
        su.dep = iui_tsig_i32(ctx, 10);

        uint32_t scopes_before = iui_scope_alive_count(ctx);
        iui_scope_t outer_sc = iui_scope_create(ctx, iui_scope_current(ctx));
        iui_scope_push(ctx, outer_sc);
        IUI_MOUNT(ctx, root) {
            IUI_REACTIVE_SLOT(su.dep.sig, m9_slot_mount, &su);
        }
        iui_scope_pop(ctx);
        CHECK(su.mount_count == 1 && su.cleanup_count == 0 && su.last_val == 10,
              "m9: IUI_REACTIVE_SLOT mounts initial child scope");
        uint32_t scopes_mounted = iui_scope_alive_count(ctx);
        CHECK(scopes_mounted == scopes_before + 3u, "m9: IUI_REACTIVE_SLOT creates exact outer + effect + child scopes");

        for (int v = 11; v <= 15; v++) {
            iui_set(ctx, su.dep, v);
        }
        CHECK(su.mount_count == 6 && su.cleanup_count == 5 && su.last_val == 15,
              "m9: IUI_REACTIVE_SLOT disposes prior scope & remounts cleanly on every change");
        CHECK(iui_scope_alive_count(ctx) == scopes_mounted,
              "m9: IUI_REACTIVE_SLOT leaks 0 child scopes across repeated remounts");

        iui_scope_dispose(ctx, outer_sc);
        CHECK(su.cleanup_count == 6 && iui_scope_alive_count(ctx) == scopes_before,
              "m9: IUI_REACTIVE_SLOT disposes final child scope cleanly with 0 leaked scopes");
        iui_ctx_destroy(ctx);
    }

    /* 5. Automatic scrollbar gutter reservation on IUI_SCROLL */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Gutter", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);

        iui_node_t sc_auto = IUI_NODE_NULL, sc_no = IUI_NODE_NULL, sc_short = IUI_NODE_NULL;
        iui_node_t ch_auto = IUI_NODE_NULL, ch_no = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            sc_auto = iui_build_scroll(ctx, &(iui_scroll_t){ .w = iui_px(200.0f), .h = iui_px(100.0f) });
            IUI_INTO(sc_auto) {
                ch_auto = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_px(300.0f) } });
            }
            sc_no = iui_build_scroll(ctx, &(iui_scroll_t){ .w = iui_px(200.0f), .h = iui_px(100.0f), .no_auto_gutter = true });
            IUI_INTO(sc_no) {
                ch_no = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_px(300.0f) } });
            }
            sc_short = iui_build_scroll(ctx, &(iui_scroll_t){ .w = iui_px(200.0f), .h = iui_px(100.0f) });
            IUI_INTO(sc_short) {
                iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_px(40.0f) } });
            }
        }
        iui_layout_solve(ctx, win);

        const iui_layout_out_t *lo_auto  = iui_node_get_rect_out(ctx, sc_auto);
        const iui_layout_out_t *lo_no    = iui_node_get_rect_out(ctx, sc_no);
        const iui_layout_out_t *lo_short = iui_node_get_rect_out(ctx, sc_short);
        CHECK(lo_auto->gutter_r >= 13.5f && iui_node_rect(ctx, ch_auto).w <= 200.0f - 13.5f,
              "m9: overflowing IUI_SCROLL auto-reserves right gutter >= 14px");
        CHECK(lo_no->gutter_r < 0.1f && fabsf(iui_node_rect(ctx, ch_no).w - 200.0f) < 0.5f,
              "m9: IUI_SCROLL with no_auto_gutter=true reserves 0 gutter");
        CHECK(lo_short->gutter_r < 0.1f,
              "m9: non-overflowing IUI_SCROLL reserves 0 gutter");

        iui_ctx_destroy(ctx);
    }

    /* 6. Backend vtable now_ms_f64 & win_set_route */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        m9_fake_be_t fb;
        memset(&fb, 0, sizeof(fb));
        fb.fake_ms = 12345.678;
        iui_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name          = "m9-test";
        vt.ud            = &fb;
        vt.now_ms_f64    = m9_be_now_f64;
        vt.win_set_route = m9_be_set_route;
        iui_ctx_set_backend(ctx, &vt);

        iui_win_t win = iui_win_create(ctx, "RouteWin", 400.0f, 300.0f, 1.0f);
        CHECK(fabs(iui_now_ms_f64(ctx) - 12345.678) < 1e-6, "m9: iui_now_ms_f64 dispatches to backend");
        iui_win_set_route(ctx, win, "#/docs", "Ignite Docs");
        CHECK(strcmp(fb.last_hash, "#/docs") == 0 && strcmp(fb.last_title, "Ignite Docs") == 0,
              "m9: iui_win_set_route dispatches hash + title to backend");

        iui_ctx_destroy(ctx);
    }
}

static uint64_t reg_zoom_vkey(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void reg_zoom_vmount(iui_ctx_t *ctx, iui_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)key; (void)ud;
    IUI_MOUNT(ctx, row) {
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f), .min_h = iui_rem(1.8f) },
        }) {
            IUI_TEXT("Row item", &(iui_text_t){ .role = IUI_TYPE_SMALL });
        }
    }
}

static void test_reg_live_font_zoom_layout_cache(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_theme_set_base_font(ctx, 15.0f);
    iui_theme_set_zoom(ctx, 1.0f);
    iui_win_t win = iui_win_create(ctx, "ZoomCache", 800.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t vcount = iui_sig_i32(ctx, 20);
    iui_node_t rem_box = IUI_NODE_NULL, txt = IUI_NODE_NULL, vscroll = IUI_NODE_NULL;
    iui_node_t btn_save = IUI_NODE_NULL, btn_save_as = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        /* Definite 100%x100% container that previously poisoned cache_rem_px during iui_measure_node */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_START, .w = iui_pct(100.0f), .h = iui_pct(100.0f),
                        .pad = iui_pad_rem(1.0f), .gap = iui_rem(1.0f) },
        }) {
            rem_box = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(10.0f), .h = iui_rem(4.0f) },
            });
            txt = IUI_TEXT("Zoomable body text", &(iui_text_t){ .role = IUI_TYPE_BODY });
            vscroll = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(20.0f), .h = iui_rem(10.0f), .scroll_y = true, .clip_overflow = true },
            });
            btn_save    = IUI_BUTTON(&(iui_btn_t){ .label = "Save" });
            btn_save_as = IUI_BUTTON(&(iui_btn_t){ .label = "Save As Copy" });
        }
    }
    iui_virtual_list_t *vl = iui_virtual_list_create(ctx, vscroll, vcount, 2.0f, 1u, reg_zoom_vkey, reg_zoom_vmount, NULL);
    (void)vl;

    /* Initial solve at 15px */
    iui_layout_solve(ctx, win);
    iui_rect_t r15 = iui_node_rect(ctx, rem_box);
    iui_rect_t t15 = iui_node_rect(ctx, txt);
    iui_node_t sp  = iui_node_first_child(ctx, vscroll);
    iui_node_t r0  = iui_node_first_child(ctx, sp);
    iui_node_t r1  = iui_node_next_sibling(ctx, r0);
    CHECK(fabsf(r15.w - 150.0f) < 0.5f && fabsf(r15.h - 60.0f) < 0.5f,
          "zoom-cache: initial 15px rem_box is 150x60");
    CHECK(fabsf(iui_node_rect(ctx, r0).h - 30.0f) < 0.5f &&
          fabsf(iui_node_rect(ctx, r1).y - iui_node_rect(ctx, r0).y - 30.0f) < 0.5f,
          "zoom-cache: initial 15px virtual list rows are 30px tall");

    /* Dark<->Light theme toggle MUST NOT trigger layout passes */
    uint64_t lp_before_theme = iui_layout_stats(ctx).layout_pass_count;
    iui_theme_toggle(ctx);
    iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp_before_theme,
          "zoom-cache: Dark<->Light theme toggle keeps layout_passes_delta == 0");

    /* Live zoom to 20px via iui_theme_set_zoom -> single layout solve must update ALL descendants */
    iui_theme_set_zoom(ctx, 20.0f / 15.0f);
    iui_layout_solve(ctx, win);
    iui_rect_t r20 = iui_node_rect(ctx, rem_box);
    iui_rect_t t20 = iui_node_rect(ctx, txt);
    CHECK(fabsf(r20.w - 200.0f) < 0.5f && fabsf(r20.h - 80.0f) < 0.5f,
          "zoom-cache: live zoom to 20px updates descendant rem_box to 200x80");
    CHECK(t20.w > t15.w + 10.0f && t20.h > t15.h + 2.0f,
          "zoom-cache: live zoom to 20px updates descendant text rect");
    CHECK(fabsf(iui_node_rect(ctx, r0).h - 40.0f) < 0.5f &&
          fabsf(iui_node_rect(ctx, r1).y - iui_node_rect(ctx, r0).y - 40.0f) < 0.5f,
          "zoom-cache: live zoom to 20px scales virtual list rows to 40px");

    /* Live base font change to 12px (zoom=1.0) -> single solve updates ALL descendants down */
    iui_theme_set_zoom(ctx, 1.0f);
    iui_theme_set_base_font(ctx, 12.0f);
    iui_layout_solve(ctx, win);
    iui_rect_t r12 = iui_node_rect(ctx, rem_box);
    CHECK(fabsf(r12.w - 120.0f) < 0.5f && fabsf(r12.h - 48.0f) < 0.5f,
          "zoom-cache: live base_font=12px updates descendant rem_box to 120x48");
    CHECK(fabsf(iui_node_rect(ctx, r0).h - 24.0f) < 0.5f,
          "zoom-cache: live base_font=12px scales virtual list rows to 24px");

    /* Exact vs substring label lookup regression */
    CHECK(iui_node_eq(iui_a11y_find_by_label_exact(ctx, win, "Save"), btn_save),
          "a11y: find_by_label_exact matches exact 'Save'");
    CHECK(iui_node_is_null(iui_a11y_find_by_label_exact(ctx, win, "Save As")),
          "a11y: find_by_label_exact rejects substring 'Save As'");
    CHECK(iui_node_eq(iui_a11y_find_by_label(ctx, win, "Save As"), btn_save_as),
          "a11y: find_by_label default still matches substring 'Save As'");

    iui_ctx_destroy(ctx);
}

static void test_m12_hot_cold_reserve_and_recycling(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    CHECK(iui_nodes_reserve(ctx, 4096u), "m12: iui_nodes_reserve(4096) succeeds");
    CHECK(iui_nodes_reserve(ctx, 128u),  "m12: iui_nodes_reserve(smaller) is a safe no-op");

    iui_win_t win = iui_win_create(ctx, "M12HotCold", 800.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* Churn 3 waves of nodes exercising ALL 6 cold pools + plain hot boxes */
    for (int wave = 0; wave < 3; wave++) {
        iui_node_t holder = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t hli = iui_layout_in_default();
        hli.display = IUI_DISPLAY_GRID;
        hli.width   = iui_px(600.0f);
        hli.gap_x   = iui_px(8.0f);
        hli.margin  = (iui_edges_t){ iui_px(4.0f), iui_px(4.0f), iui_px(4.0f), iui_px(4.0f) };
        hli.min_w   = iui_px(200.0f);
        hli.max_w   = iui_px(700.0f);
        iui_grid_parse_tracks("1fr 2fr", hli.grid_cols, &hli.grid_col_count,
                              &hli.grid_auto_fit, &hli.grid_auto_fit_track);
        iui_node_set_layout(ctx, holder, &hli);
        iui_node_set_user_id(ctx, holder, (uint64_t)(1000 + wave));
        iui_node_set_draggable(ctx, holder, true, 77u, (void *)(uintptr_t)(wave + 1));

        iui_style_t st = iui_style_default();
        st.bg_kind = IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg = 45.0f;
        st.grad_stop_count = 2u;
        st.grad_stops[0].pos = 0.0f; st.grad_stops[0].color = iui_rgba(0.2f, 0.3f, 0.9f, 1.0f);
        st.grad_stops[1].pos = 1.0f; st.grad_stops[1].color = iui_rgba(0.8f, 0.2f, 0.5f, 1.0f);
        st.radius = (iui_radii_t){ 4.0f, 8.0f, 12.0f, 16.0f };
        st.border_w = 2.0f;
        st.border_color = iui_rgba(1.0f, 0.5f, 0.25f, 1.0f);
        st.backdrop_blur_px = 6.0f;
        st.has_transform = true;
        st.transform = iui_affine_identity();
        st.transform.tx = 2.0f; st.transform.ty = 3.0f;
        iui_node_set_style(ctx, holder, &st);

        iui_a11y_set_role(ctx, holder, IUI_A11Y_ROLE_GROUP);
        iui_a11y_set_label(ctx, holder, "ColdPoolHolder");
        iui_a11y_set_description(ctx, holder, "Exercises all 6 cold side pools");
        iui_a11y_set_value_str(ctx, holder, "v1");
        iui_node_append(ctx, root, holder);

        iui_node_t txt = iui_node_create(ctx, IUI_NODE_TEXT);
        iui_node_set_text(ctx, txt, "Hello Cold Content");
        iui_node_append(ctx, holder, txt);

        iui_node_t plain = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t pli = iui_layout_in_default();
        pli.width = iui_px(100.0f); pli.height = iui_px(32.0f);
        iui_node_set_layout(ctx, plain, &pli);
        iui_node_append(ctx, holder, plain);

        iui_layout_solve(ctx, win);

        if (wave == 0) {
            const iui_layout_in_t *gl = iui_node_get_layout(ctx, holder);
            const iui_style_t     *gs = iui_node_get_style(ctx, holder);
            CHECK(gl && gl->grid_col_count == 2u && fabsf(gl->min_w.val - 200.0f) < 0.1f,
                  "m12: cold layout_ext & grid_pool roundtrip via iui_node_get_layout");
            CHECK(gs && gs->bg_kind == IUI_BG_LINEAR_GRAD && fabsf(gs->radius.bl - 16.0f) < 0.1f &&
                  fabsf(gs->border_color.r - 1.0f) < 0.01f && fabsf(gs->backdrop_blur_px - 6.0f) < 0.1f,
                  "m12: cold style_ext roundtrip via iui_node_get_style");
            CHECK(iui_node_user_id(ctx, holder) == 1000u,
                  "m12: cold meta_pool user_id roundtrip");
            CHECK(iui_node_eq(iui_a11y_find_by_label_exact(ctx, win, "ColdPoolHolder"), holder),
                  "m12: cold a11y_pool label roundtrip");
            CHECK(iui_node_rect(ctx, plain).w > 190.0f,
                  "m12: grid 2fr column width solved cleanly from cold grid_pool");
        }

        iui_node_destroy(ctx, holder);
    }
    CHECK(iui_node_alive_count(ctx) == 1u, "m12: all 3 waves destroyed cleanly (only root alive)");

    iui_ctx_destroy(ctx);
}

/* ==================== 16. Focus Architecture Overhaul Regression Suite ==================== */

typedef struct {
    iui_sig_t pop_open;
    iui_sig_t solo_open;
    iui_node_t new_slot_btn;
} focus_overhaul_ud_t;

static void focus_slot_mount_v2(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    focus_overhaul_ud_t *s = (focus_overhaul_ud_t *)ud;
    IUI_MOUNT(ctx, parent) {
        s->new_slot_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Slot V2 Button", .variant = IUI_BTN_SOLID });
    }
}

static void focus_slot_mount_v1(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    (void)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_BUTTON(&(iui_btn_t){ .label = "Slot V1 Button", .variant = IUI_BTN_SURFACE });
    }
}

static void focus_pop_toggle_cb(iui_ev_t *ev, void *ud) {
    iui_sig_t *sig = (iui_sig_t *)ud;
    iui_sig_set_bool(ev->ctx, *sig, !iui_sig_get_bool(ev->ctx, *sig));
}

static void test_focus_architecture_overhaul(void) {
    /* (a) Keyboard-mode entry repaint invariant on same node */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Focus Repaint Test", 640.0f, 480.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t only_btn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f) }) {
                only_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Solo Action", .variant = IUI_BTN_SOLID });
            }
        }
        iui_layout_solve(ctx, win);
        iui_rect_t br = iui_node_rect(ctx, only_btn);
        iui_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 10u);
        iui_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 20u);
        CHECK(iui_node_eq(iui_focus_get(ctx), only_btn) && !iui_focus_is_keyboard_mode(ctx),
              "focus_arch(a): pointer click focuses button with keyboard_mode == false");

        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        iui_render_plan_compile(ctx, win, &plan, true);
        uint32_t cmds_before = plan.cmd_count;

        /* Press Tab on a 1-focusable window: focus_node stays only_btn, MUST enter keyboard_mode & repaint! */
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 30u);
        CHECK(iui_node_eq(iui_focus_get(ctx), only_btn) && iui_focus_is_keyboard_mode(ctx),
              "focus_arch(a): Tab on same single node enters keyboard_mode == true");
        CHECK(iui_node_dirty_mask(ctx, only_btn) & IUI_DIRTY_PAINT,
              "focus_arch(a): keyboard_mode false->true marks same focus_node IUI_DIRTY_PAINT");

        bool rebuilt = iui_render_plan_compile(ctx, win, &plan, false);
        CHECK(rebuilt && plan.cmd_count > cmds_before,
              "focus_arch(a): non-forced render plan recompiles and emits visible focus ring on same node");
        iui_render_plan_free(&plan);
        iui_ctx_destroy(ctx);
    }

    /* (b) Non-focusable click -> context-aware Tab / Shift+Tab + hover anchor + scrolled viewport */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Focus Anchor Test", 800.0f, 600.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t b0 = IUI_NODE_NULL, b1 = IUI_NODE_NULL, b2 = IUI_NODE_NULL, b3 = IUI_NODE_NULL;
        iui_node_t card1 = IUI_NODE_NULL, heading1 = IUI_NODE_NULL, card2 = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(1.0f), .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .w = iui_pct(100.0f) } }) {
                    b0 = IUI_BUTTON(&(iui_btn_t){ .label = "Top Button" });
                }
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.5f), .w = iui_pct(100.0f) } }) {
                    card1 = iui_builder_parent(ctx);
                    heading1 = IUI_TEXT("Mid Section Heading", &(iui_text_t){ .role = IUI_TYPE_H2 });
                    b1 = IUI_BUTTON(&(iui_btn_t){ .label = "Mid Button 1" });
                    b2 = IUI_BUTTON(&(iui_btn_t){ .label = "Mid Button 2" });
                }
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .w = iui_pct(100.0f) } }) {
                    card2 = iui_builder_parent(ctx);
                    b3 = IUI_BUTTON(&(iui_btn_t){ .label = "Bottom Button" });
                }
            }
        }
        iui_layout_solve(ctx, win);

        /* Click card1 container padding (non-focusable ancestor of b1, b2) */
        iui_rect_t cr1 = iui_node_rect(ctx, card1);
        iui_input_pointer_down(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 10u);
        iui_input_pointer_up(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 15u);
        CHECK(iui_node_is_null(iui_focus_get(ctx)), "focus_arch(b): clicking non-focusable card clears focus_node");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
        CHECK(iui_node_eq(iui_focus_get(ctx), b1), "focus_arch(b): Tab after clicking card1 focuses first button inside card1 (b1)");

        /* Click card1 container padding again -> Shift+Tab focuses last button inside card1 (b2) */
        iui_input_pointer_down(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 30u);
        iui_input_pointer_up(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 35u);
        iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 40u);
        CHECK(iui_node_eq(iui_focus_get(ctx), b2), "focus_arch(b): Shift+Tab after clicking card1 focuses last button inside card1 (b2)");

        /* Click leaf heading1 -> Tab focuses b1 (strictly after heading1), Shift+Tab focuses b0 (strictly before heading1) */
        iui_rect_t hr1 = iui_node_rect(ctx, heading1);
        iui_input_pointer_down(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 50u);
        iui_input_pointer_up(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 55u);
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 60u);
        CHECK(iui_node_eq(iui_focus_get(ctx), b1), "focus_arch(b): Tab after clicking leaf heading1 focuses first button after it (b1)");

        iui_input_pointer_down(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 70u);
        iui_input_pointer_up(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 75u);
        iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 80u);
        CHECK(iui_node_eq(iui_focus_get(ctx), b0), "focus_arch(b): Shift+Tab after clicking leaf heading1 focuses last button before it (b0)");

        /* Fresh context hover Priority 2: hovering card2 without clicking anchors Tab into card2 */
        iui_ctx_t *ctx2 = iui_ctx_create();
        iui_win_t  win2 = iui_win_create(ctx2, "Hover Anchor Test", 800.0f, 600.0f, 1.0f);
        iui_node_t r2 = iui_win_root(ctx2, win2);
        iui_node_t hb0 = IUI_NODE_NULL, hb1 = IUI_NODE_NULL, hcard1 = IUI_NODE_NULL;
        IUI_MOUNT(ctx2, r2) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(1.0f), .w = iui_pct(100.0f) }) {
                hb0 = IUI_BUTTON(&(iui_btn_t){ .label = "Hover Top" });
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(1.0f), .w = iui_pct(100.0f) } }) {
                    hcard1 = iui_builder_parent(ctx2);
                    hb1 = IUI_BUTTON(&(iui_btn_t){ .label = "Hover Bottom" });
                }
            }
        }
        iui_layout_solve(ctx2, win2);
        iui_rect_t hcr = iui_node_rect(ctx2, hcard1);
        iui_input_pointer_move(ctx2, win2, hcr.x + 2.0f, hcr.y + 2.0f, 10u);
        iui_input_key(ctx2, win2, IUI_KEY_TAB, 0u, true, 20u);
        CHECK(iui_node_eq(iui_focus_get(ctx2), hb1) && !iui_node_eq(iui_focus_get(ctx2), hb0),
              "focus_arch(b): hovering card without prior click anchors Tab into hovered section (Priority 2)");
        (void)card2; (void)b3;
        iui_ctx_destroy(ctx2);
        iui_ctx_destroy(ctx);
    }

    /* (c) Destroyed focused node -> surviving parent focus anchor (IUI_SWITCH / slot remount) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Destroyed Focus Anchor", 640.0f, 480.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_sig_t  route = iui_sig_i32(ctx, 0);
        focus_overhaul_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        iui_node_t nav_btn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) }) {
                nav_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Top Nav" });
                IUI_SWITCH(route) {
                    IUI_MATCH(0, focus_slot_mount_v1, &ud);
                    IUI_MATCH(1, focus_slot_mount_v2, &ud);
                }
            }
        }
        iui_layout_solve(ctx, win);
        iui_node_t v1_btn = iui_a11y_find_focusable_by_label(ctx, win, "Slot V1 Button", true);
        iui_focus_set(ctx, v1_btn);
        CHECK(iui_node_eq(iui_focus_get(ctx), v1_btn), "focus_arch(c): focused v1 button inside switch slot");

        /* Switch route -> destroys v1_btn, bubbles anchor to switch container, mounts v2_btn */
        iui_sig_set_i32(ctx, route, 1);
        iui_layout_solve(ctx, win);
        CHECK(iui_node_is_null(iui_focus_get(ctx)), "focus_arch(c): focus_node cleared safely on destruction");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 10u);
        CHECK(iui_node_eq(iui_focus_get(ctx), ud.new_slot_btn) && !iui_node_eq(iui_focus_get(ctx), nav_btn),
              "focus_arch(c): Tab after slot rebuild stays anchored inside rebuilt section (not top-left nav)");
        iui_ctx_destroy(ctx);
    }

    /* (d) Invisible focus trap skipped + degenerate zero-sized focusable skipped */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Visible Trap Test", 640.0f, 480.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t vis_a = IUI_NODE_NULL, vis_b = IUI_NODE_NULL, zero_btn = IUI_NODE_NULL;
        iui_node_t hidden_modal = IUI_NODE_NULL, hidden_mbtn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.5f) }) {
                vis_a = IUI_BUTTON(&(iui_btn_t){ .label = "Visible A" });
                zero_btn = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_px(0.0f), .h = iui_px(0.0f) },
                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Zero Sized",
                });
                iui_a11y_set_states(ctx, zero_btn, IUI_A11Y_STATE_FOCUSABLE, true);
                vis_b = IUI_BUTTON(&(iui_btn_t){ .label = "Visible B" });

                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL } }) {
                    hidden_modal = iui_builder_parent(ctx);
                    hidden_mbtn  = IUI_BUTTON(&(iui_btn_t){ .label = "Hidden Modal Btn" });
                }
            }
        }
        iui_node_set_display(ctx, hidden_modal, IUI_DISPLAY_NONE);
        iui_layout_solve(ctx, win);

        /* Push trap on display:NONE modal -> MUST be skipped by iui_focus_trap_current & Tab */
        iui_focus_trap_push(ctx, hidden_modal, vis_a);
        CHECK(iui_node_is_null(iui_focus_trap_current(ctx)),
              "focus_arch(d): hidden display:NONE trap skipped by iui_focus_trap_current");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 10u);
        CHECK(iui_node_eq(iui_focus_get(ctx), vis_a),
              "focus_arch(d): Tab focuses Visible A despite hidden focus trap");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
        CHECK(iui_node_eq(iui_focus_get(ctx), vis_b) && !iui_node_eq(iui_focus_get(ctx), zero_btn),
              "focus_arch(d): Tab skips degenerate 0x0 focusable and reaches Visible B");

        /* Also verify opacity == 0 trap is skipped */
        iui_node_set_display(ctx, hidden_modal, IUI_DISPLAY_FLEX);
        iui_node_set_opacity(ctx, hidden_modal, 0.0f);
        CHECK(iui_node_is_null(iui_focus_trap_current(ctx)),
              "focus_arch(d): opacity==0 trap skipped by iui_focus_trap_current");
        (void)hidden_mbtn;
        iui_ctx_destroy(ctx);
    }

    /* (e) WAI-ARIA roving tabindex in IUI_TABS, IUI_SEGMENTED, and IUI_RADIO_GROUP */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Roving Tabindex Test", 800.0f, 600.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_sig_t  tab_sig = iui_sig_i32(ctx, 0);
        iui_sig_t  seg_sig = iui_sig_i32(ctx, 0);
        iui_sig_t  rad_sig = iui_sig_i32(ctx, 0);
        static const char *const k_tabs[3] = { "Tab A", "Tab B", "Tab C" };
        static const char *const k_segs[3] = { "Seg 1", "Seg 2", "Seg 3" };
        static const char *const k_rads[3] = { "Rad X", "Rad Y", "Rad Z" };
        iui_node_t before_b = IUI_NODE_NULL, after_b = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) }) {
                before_b = IUI_BUTTON(&(iui_btn_t){ .label = "Before Group" });
                IUI_TABS(&(iui_tabs_t){ .labels = k_tabs, .count = 3u, .active = tab_sig });
                IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_segs, .count = 3u, .active = seg_sig });
                IUI_RADIO_GROUP(&(iui_radio_group_t){ .options = k_rads, .count = 3u, .selected = rad_sig, .horizontal = true });
                after_b = IUI_BUTTON(&(iui_btn_t){ .label = "After Group" });
            }
        }
        iui_layout_solve(ctx, win);

        iui_node_t tab_a = iui_a11y_find_focusable_by_label(ctx, win, "Tab A", true);
        iui_node_t tab_b = iui_a11y_find_focusable_by_label(ctx, win, "Tab B", true);
        iui_node_t seg_1 = iui_a11y_find_focusable_by_label(ctx, win, "Seg 1", true);
        iui_node_t rad_x = iui_a11y_find_focusable_by_label(ctx, win, "Rad X", true);
        iui_node_t rad_z = iui_a11y_find_focusable_by_label(ctx, win, "Rad Z", true);

        iui_focus_set(ctx, before_b);
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 10u);
        CHECK(iui_node_eq(iui_focus_get(ctx), tab_a), "focus_arch(e): Tab #1 lands on active Tab A");
        iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 15u);
        CHECK(iui_node_eq(iui_focus_get(ctx), tab_b) && iui_sig_get_i32(ctx, tab_sig) == 1,
              "focus_arch(e): Right arrow moves active tab & focus to Tab B");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
        CHECK(iui_node_eq(iui_focus_get(ctx), seg_1), "focus_arch(e): Tab skips inactive Tab C straight to active Seg 1");
        iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 25u);
        CHECK(iui_node_eq(iui_focus_get(ctx), tab_b), "focus_arch(e): Shift+Tab returns to active Tab B (roving stop)");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 30u); /* seg_1 */
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 35u); /* rad_x */
        CHECK(iui_node_eq(iui_focus_get(ctx), rad_x), "focus_arch(e): Tab skips inactive Seg 2/3 straight to active Rad X");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 40u); /* after_b */
        CHECK(iui_node_eq(iui_focus_get(ctx), after_b), "focus_arch(e): Tab skips inactive Rad Y/Z straight to After Group");

        /* Inactive radio remains click-focusable and becomes the sole Tab stop */
        iui_rect_t rzr = iui_node_rect(ctx, rad_z);
        iui_input_pointer_down(ctx, win, rzr.x + rzr.w * 0.5f, rzr.y + rzr.h * 0.5f, 0u, 50u);
        iui_input_pointer_up(ctx, win, rzr.x + rzr.w * 0.5f, rzr.y + rzr.h * 0.5f, 0u, 55u);
        CHECK(iui_node_eq(iui_focus_get(ctx), rad_z) && iui_sig_get_i32(ctx, rad_sig) == 2,
              "focus_arch(e): clicking inactive Rad Z focuses & selects it");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 60u);
        CHECK(iui_node_eq(iui_focus_get(ctx), after_b), "focus_arch(e): Tab from Rad Z advances to After Group");
        iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 65u);
        CHECK(iui_node_eq(iui_focus_get(ctx), rad_z), "focus_arch(e): Shift+Tab from After Group returns to active Rad Z");
        iui_ctx_destroy(ctx);
    }

    /* (f) Non-modal popover mouse-open -> Tab -> Tab-out -> Shift+Tab-out -> Escape + 1-item reveal */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Popover Tab-Out Test", 800.0f, 600.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_sig_t  pop_open  = iui_sig_bool(ctx, false);
        iui_sig_t  solo_open = iui_sig_bool(ctx, false);
        iui_node_t before_p = IUI_NODE_NULL, pop_trig = IUI_NODE_NULL, after_p = IUI_NODE_NULL;
        iui_node_t solo_trig = IUI_NODE_NULL, after_solo = IUI_NODE_NULL;
        iui_node_t p0 = IUI_NODE_NULL, p1 = IUI_NODE_NULL, solo_btn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) }) {
                before_p  = IUI_BUTTON(&(iui_btn_t){ .label = "Before Pop" });
                pop_trig  = IUI_BUTTON(&(iui_btn_t){ .label = "Open 2-Item Pop", .on_click = focus_pop_toggle_cb, .ud = &pop_open });
                after_p   = IUI_BUTTON(&(iui_btn_t){ .label = "After Pop" });
                solo_trig = IUI_BUTTON(&(iui_btn_t){ .label = "Open 1-Item Pop", .on_click = focus_pop_toggle_cb, .ud = &solo_open });
                after_solo = IUI_BUTTON(&(iui_btn_t){ .label = "After Solo" });

                IUI_POPOVER(&(iui_popover_t){ .anchor = pop_trig, .open = pop_open, .a11y_label = "Two-item pop" }) {
                    p0 = IUI_BUTTON(&(iui_btn_t){ .label = "Pop Action 1" });
                    p1 = IUI_BUTTON(&(iui_btn_t){ .label = "Pop Action 2" });
                }
                IUI_POPOVER(&(iui_popover_t){ .anchor = solo_trig, .open = solo_open, .a11y_label = "One-item pop" }) {
                    solo_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Solo Pop Close" });
                }
            }
        }
        iui_layout_solve(ctx, win);

        /* Mouse-click 2-item popover trigger */
        iui_rect_t tr = iui_node_rect(ctx, pop_trig);
        iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 10u);
        iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 15u);
        iui_layout_solve(ctx, win);
        CHECK(iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), p0) && !iui_focus_is_keyboard_mode(ctx),
              "focus_arch(f): mouse-open 2-item popover focuses p0 with keyboard_mode == false");

        /* Tab -> moves to p1 with keyboard_mode == true */
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
        CHECK(iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), p1) && iui_focus_is_keyboard_mode(ctx),
              "focus_arch(f): Tab moves to p1 with keyboard_mode == true");

        /* Tab again -> dismisses popover and seamlessly advances to after_p! */
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 30u);
        CHECK(!iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), after_p),
              "focus_arch(f): Tab past last popover button closes popover and advances to After Pop");

        /* Re-open via click -> Shift+Tab on p0 closes popover and moves to before_p! */
        iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 40u);
        iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 45u);
        iui_layout_solve(ctx, win);
        iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 50u);
        CHECK(!iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), before_p),
              "focus_arch(f): Shift+Tab before first popover button closes popover and moves to Before Pop");

        /* Re-open via click -> Escape restores focus to trigger with keyboard_mode == true + repaint */
        iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 60u);
        iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 65u);
        iui_layout_solve(ctx, win);
        iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 70u);
        CHECK(!iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), pop_trig) &&
              iui_focus_is_keyboard_mode(ctx),
              "focus_arch(f): Escape closes popover and restores focus to trigger with keyboard_mode == true");

        /* 1-item popover mouse-open: first Tab reveals focus ring on solo_btn, second Tab dismisses & advances! */
        iui_rect_t str = iui_node_rect(ctx, solo_trig);
        iui_input_pointer_down(ctx, win, str.x + str.w * 0.5f, str.y + str.h * 0.5f, 0u, 80u);
        iui_input_pointer_up(ctx, win, str.x + str.w * 0.5f, str.y + str.h * 0.5f, 0u, 85u);
        iui_layout_solve(ctx, win);
        CHECK(iui_sig_get_bool(ctx, solo_open) && iui_node_eq(iui_focus_get(ctx), solo_btn) && !iui_focus_is_keyboard_mode(ctx),
              "focus_arch(f): mouse-open 1-item popover focuses solo_btn with keyboard_mode == false");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 90u);
        CHECK(iui_sig_get_bool(ctx, solo_open) && iui_node_eq(iui_focus_get(ctx), solo_btn) &&
              iui_focus_is_keyboard_mode(ctx) && (iui_node_dirty_mask(ctx, solo_btn) & IUI_DIRTY_PAINT),
              "focus_arch(f): first Tab on mouse-opened 1-item popover reveals focus ring on solo_btn");
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 100u);
        CHECK(!iui_sig_get_bool(ctx, solo_open) && iui_node_eq(iui_focus_get(ctx), after_solo),
              "focus_arch(f): second Tab on 1-item popover dismisses it and advances to After Solo");

        iui_ctx_destroy(ctx);
    }
}

typedef struct {
    iui_node_t canvas;
    int        ticks;
    double     last_dt;
    int        clicks;
} test_shader_ud_t;

static void test_shader_frame_cb(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    test_shader_ud_t *st = (test_shader_ud_t *)ud;
    st->ticks++;
    st->last_dt = dt_sec;
    float p[8] = { (float)st->ticks, (float)dt_sec, 0.25f, 0.5f, 0.75f, 1.0f, 0.0f, 0.1f };
    iui_shader_canvas_set_params(ctx, st->canvas, p, 8u);
}

static void test_shader_click_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    test_shader_ud_t *st = (test_shader_ud_t *)ud;
    st->clicks++;
}

static void test_custom_shader_canvas_and_frame_pacing(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "ShaderCore", 800.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* 1. Shader registry + name deduplication + unregister generational invalidation */
    static const uint32_t k_fake_spv[4] = { 0x07230203u, 0x00010000u, 0u, 1u };
    iui_shader_desc_t d1 = {
        .name = "test.fx",
        .spirv_words = k_fake_spv,
        .spirv_word_count = 4u,
        .wgsl_src = "@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(1.0); }",
        .glsl_es300_src = "void main() { out_color = vec4(1.0); }",
    };
    iui_shader_t s1 = iui_shader_register(ctx, &d1);
    iui_shader_t s2 = iui_shader_register(ctx, &d1);
    CHECK(!iui_shader_is_null(s1) && iui_shader_is_alive(ctx, s1),
          "shader: register returns alive generational handle");
    CHECK(iui_shader_eq(s1, s2),
          "shader: register deduplicates cleanly by name");
    CHECK(iui_shader_get_desc(ctx, s1) != NULL && iui_shader_get_desc(ctx, s1)->spirv_word_count == 4u,
          "shader: get_desc returns copied shader payload");

    uint32_t ver1 = iui_shader_get_version(ctx, s1);
    d1.wgsl_src = "@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(0.5); }";
    iui_shader_t s3 = iui_shader_register(ctx, &d1);
    CHECK(iui_shader_eq(s1, s3) && iui_shader_get_version(ctx, s3) > ver1,
          "shader: hot-reload same name bumps version without leaking slots");

    /* 2. IUI_SHADER_CANVAS mount, paint-only set_params (layout_passes_delta == 0), render plan */
    iui_sig_t active = iui_sig_bool(ctx, false);
    iui_scope_t sub_scope = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, sub_scope);
    test_shader_ud_t *sud = (test_shader_ud_t *)iui_scope_alloc(ctx, sizeof(test_shader_ud_t));
    float init_p[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    iui_node_t cv = IUI_NODE_NULL;
    IUI_MOUNT(ctx, root) {
        cv = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
            .shader              = s1,
            .w                   = iui_px(320.0f),
            .h                   = iui_px(180.0f),
            .radius              = 12.0f,
            .animate_sig         = active,
            .on_frame            = test_shader_frame_cb,
            .on_frame_ud         = sud,
            .initial_params      = init_p,
            .initial_param_count = 4u,
            .a11y_label          = "Visualizer Stage",
            .on_click            = test_shader_click_cb,
            .on_click_ud         = sud,
        });
    }
    sud->canvas = cv;
    iui_scope_pop(ctx);

    iui_layout_solve(ctx, win);
    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());
    CHECK(iui_render_plan_compile(ctx, win, &plan, true), "shader: render plan compiles");
    bool saw_shader_cmd = false;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_SHADER && plan.cmds[i].shader_id == s1.raw &&
            plan.cmds[i].shader_param_count == 4u) {
            saw_shader_cmd = true;
            CHECK(fabsf(plan.shader_params[plan.cmds[i].shader_param_offset + 2u] - 3.0f) < 1e-4f,
                  "shader: initial_params copied into flat render plan arena");
        }
    }
    CHECK(saw_shader_cmd, "shader: IUI_CMD_SHADER emitted in render plan");

    /* 3. Frame pacing gating: inactive signal -> 0% idle; active -> ticks & dt clamped; reduced-motion -> pauses */
    CHECK(!iui_ctx_has_active_frame_cbs(ctx),
          "shader: inactive active_sig reports has_active_frame_cbs == false");
    iui_ctx_tick_frames(ctx, 100.0);
    CHECK(sud->ticks == 0, "shader: tick_frames does not invoke callback when inactive");

    iui_sig_set_bool(ctx, active, true);
    CHECK(iui_ctx_has_active_frame_cbs(ctx),
          "shader: active_sig == true reports has_active_frame_cbs == true");

    uint64_t passes_before = iui_layout_stats(ctx).layout_pass_count;
    iui_ctx_tick_frames(ctx, 100.0);
    iui_ctx_tick_frames(ctx, 500.0); /* 400ms jump -> must clamp dt_sec to 0.05 */
    CHECK(sud->ticks == 2 && fabs(sud->last_dt - 0.05) < 1e-6,
          "shader: tick_frames invokes active callbacks and clamps dt_sec <= 0.05");
    iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == passes_before,
          "shader: iui_shader_canvas_set_params causes 0 layout passes (layout_passes_delta == 0)");

    /* Reduced-motion disables active frame callbacks cleanly */
    iui_theme_set_reduced_motion(ctx, true);
    CHECK(!iui_ctx_has_active_frame_cbs(ctx),
          "shader: prefers-reduced-motion gates has_active_frame_cbs to false");
    iui_ctx_tick_frames(ctx, 516.0);
    CHECK(sud->ticks == 2, "shader: prefers-reduced-motion suppresses frame ticks");
    iui_theme_set_reduced_motion(ctx, false);

    /* Click + keyboard Space/Enter trigger interactive shader canvas */
    iui_rect_t cvr = iui_node_rect(ctx, cv);
    iui_input_pointer_down(ctx, win, cvr.x + 20.0f, cvr.y + 20.0f, 0u, 10u);
    iui_input_pointer_up(ctx, win, cvr.x + 20.0f, cvr.y + 20.0f, 0u, 15u);
    CHECK(sud->clicks == 1, "shader: interactive IUI_SHADER_CANVAS handles pointer click");

    /* 4. Disposing owning scope auto-unsubscribes frame callback (zero UAF on scope_alloc ud!) */
    iui_scope_dispose(ctx, sub_scope);
    CHECK(!iui_ctx_has_active_frame_cbs(ctx),
          "shader: scope disposal auto-cancels owned frame subscriptions");
    iui_ctx_tick_frames(ctx, 600.0); /* Must not touch freed `sud` under ASan! */

    /* 5. Unregister invalidates generational handle */
    iui_shader_unregister(ctx, s1);
    CHECK(!iui_shader_is_alive(ctx, s1) && iui_shader_get_desc(ctx, s1) == NULL,
          "shader: unregister invalidates handle");

    iui_render_plan_free(&plan);
    iui_ctx_destroy(ctx);
}

/* ==================== 17. Declarative Breakpoints, Stacking & Subtree Scope ==================== */

static int g_bp_eff_runs = 0;
static int g_bp_eff_last = -1;

static void bp_watch_effect(iui_ctx_t *ctx, void *ud) {
    iui_sig_t sig = *(iui_sig_t *)ud;
    g_bp_eff_last = iui_sig_get_i32(ctx, sig);
    g_bp_eff_runs++;
}

static void test_declarative_breakpoints_and_scopes(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    /* 14px base font: 1280px = 91.4rem (XL), 560px = 40rem (MD), 310px = 22.1rem (XS) */
    iui_win_t  win  = iui_win_create(ctx, "Responsive Breakpoints", 1280.0f, 720.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t bp_sig = iui_win_bp_signal(ctx, win);
    CHECK(!iui_sig_is_null(bp_sig) && iui_sig_get_i32(ctx, bp_sig) == (int32_t)IUI_BP_XL,
          "bp: iui_win_bp_signal initialized to IUI_BP_XL at 1280px");
    CHECK(fabsf(iui_win_width_rem(ctx, win) - (1280.0f / 14.0f)) < 0.2f,
          "bp: iui_win_width_rem matches win_w / rem_px");

    g_bp_eff_runs = 0;
    g_bp_eff_last = -1;
    iui_effect_create(ctx, bp_watch_effect, &bp_sig);
    CHECK(g_bp_eff_runs == 1 && g_bp_eff_last == (int)IUI_BP_XL,
          "bp: reactive effect observes initial XL breakpoint");

    iui_node_t btn_always = IUI_NODE_NULL;
    iui_node_t btn_md_up  = IUI_NODE_NULL;
    iui_node_t btn_sm_dn  = IUI_NODE_NULL;
    iui_node_t stack_row  = IUI_NODE_NULL;
    iui_node_t row_a      = IUI_NODE_NULL;
    iui_node_t row_b      = IUI_NODE_NULL;
    iui_node_t stage      = IUI_NODE_NULL;
    iui_node_t stage_md   = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f) }) {
                btn_always = IUI_BUTTON(&(iui_btn_t){ .label = "Always" });
                btn_md_up  = IUI_BUTTON(&(iui_btn_t){ .label = "Desktop Only", .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                btn_sm_dn  = IUI_BUTTON(&(iui_btn_t){ .label = "Mobile Only",  .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .stack_below_bp = IUI_BELOW_BP(IUI_BP_MD) }) {
                stack_row = iui_builder_parent(ctx);
                row_a = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_rem(8.0f), .h = iui_rem(2.0f) } });
                row_b = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_rem(8.0f), .h = iui_rem(2.0f) } });
            }
            stage = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
            });
            IUI_INTO(stage) {
                stage_md = IUI_BUTTON(&(iui_btn_t){ .label = "Scoped MD+", .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
            }
        }
    }
    (void)stack_row;

    /* 1. At XL (1280px): btn_md_up visible, btn_sm_dn hidden, stack_row horizontal */
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, btn_md_up) && iui_node_rect(ctx, btn_md_up).w > 10.0f,
          "bp(XL): show_from_bp(MD) is visible with non-zero rect");
    CHECK(!iui_node_is_visible(ctx, btn_sm_dn) && iui_node_rect(ctx, btn_sm_dn).w == 0.0f,
          "bp(XL): show_until_bp(SM) is hidden with zero rect");
    CHECK(iui_node_rect(ctx, row_b).x > iui_node_rect(ctx, row_a).x + 10.0f &&
          fabsf(iui_node_rect(ctx, row_b).y - iui_node_rect(ctx, row_a).y) < 1.0f,
          "bp(XL): stack_below_bp(MD) stays horizontal row");

    /* Focus currently on Desktop Only; resizing to XS (310px) MUST clear focus & swap visibility! */
    iui_focus_set(ctx, btn_md_up);
    CHECK(iui_node_eq(iui_focus_get(ctx), btn_md_up), "bp: Desktop Only focused at XL");

    /* 2. Resize to XS (310px = 22.1rem): bp_sig fires, btn_md_up hides, btn_sm_dn shows, row stacks! */
    iui_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
    CHECK(g_bp_eff_runs == 2 && g_bp_eff_last == (int)IUI_BP_XS,
          "bp(XS): iui_win_bp_signal fired reactively on resize 1280 -> 310");
    CHECK(iui_node_is_null(iui_focus_get(ctx)),
          "bp(XS): focus automatically cleared when focused node became breakpoint-hidden");
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_visible(ctx, btn_md_up) && iui_node_rect(ctx, btn_md_up).w == 0.0f,
          "bp(XS): show_from_bp(MD) hidden with rect cleared to 0");
    CHECK(iui_node_is_visible(ctx, btn_sm_dn) && iui_node_rect(ctx, btn_sm_dn).w > 10.0f,
          "bp(XS): show_until_bp(SM) visible with non-zero rect");
    CHECK(iui_node_rect(ctx, row_b).y > iui_node_rect(ctx, row_a).y + 10.0f &&
          fabsf(iui_node_rect(ctx, row_b).x - iui_node_rect(ctx, row_a).x) < 1.0f,
          "bp(XS): stack_below_bp(MD) flipped ROW -> COL cleanly");

    /* Tab traversal MUST skip hidden btn_md_up completely (0 hidden focus traps!) */
    iui_focus_set(ctx, btn_always);
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 10u);
    CHECK(iui_node_eq(iui_focus_get(ctx), btn_sm_dn),
          "bp(XS): Tab skips hidden Desktop Only and lands directly on Mobile Only");

    /* 3. Resize to 600px (42.8rem = MD), then zoom 200% (rem=28px -> 21.4rem = XS)! */
    iui_win_resize(ctx, win, 600.0f, 620.0f, 1.0f);
    iui_layout_solve(ctx, win);
    CHECK(g_bp_eff_last == (int)IUI_BP_MD && iui_node_is_visible(ctx, btn_md_up) &&
          !iui_node_is_visible(ctx, btn_sm_dn),
          "bp(MD): 600px at 100% zoom is MD (Desktop Only visible, Mobile Only hidden)");

    iui_theme_set_zoom(ctx, 2.0f);
    iui_layout_solve(ctx, win);
    CHECK(g_bp_eff_last == (int)IUI_BP_XS && !iui_node_is_visible(ctx, btn_md_up) &&
          iui_node_is_visible(ctx, btn_sm_dn),
          "bp(200% zoom): 600px at 200% zoom drops to XS, hiding MD+ and revealing SM- live");
    iui_theme_set_zoom(ctx, 1.0f);

    /* 4. Subtree breakpoint scoping (Workbench/Studio preview frame inside 1280px window!) */
    iui_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, btn_md_up) && iui_node_is_visible(ctx, stage_md),
          "bp_scope: both outer and stage MD+ buttons visible at 1280px Full");

    iui_node_set_bp_scope_width(ctx, stage, 320.0f);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, btn_md_up),
          "bp_scope: outer toolbar outside stage stays XL visible");
    CHECK(!iui_node_is_visible(ctx, stage_md) && iui_node_rect(ctx, stage_md).w == 0.0f &&
          iui_node_breakpoint(ctx, stage_md) == IUI_BP_XS,
          "bp_scope: stage descendant sees XS (320px) and hides MD+ button live");

    iui_node_set_bp_scope_width(ctx, stage, 0.0f);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, stage_md) && iui_node_rect(ctx, stage_md).w > 10.0f,
          "bp_scope: clearing scope (0.0f) restores stage descendant to XL visible");

    iui_ctx_destroy(ctx);
}

static bool test_lazy_frame_memo_fn(iui_ctx_t *ctx, void *ud) {
    iui_sig_t src = *(iui_sig_t *)ud;
    return iui_sig_get_bool(ctx, src);
}

static void test_lazy_frame_cb(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)ctx; (void)now_ms; (void)dt_sec;
    int *ticks = (int *)ud;
    (*ticks)++;
}

static void test_systems_hardening_regressions(void) {
    /* 1. iui_on_frame driven by a lazy iui_memo_bool flipping false -> true -> false */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_sig_t playing = iui_sig_bool(ctx, false);
        iui_sig_t lazy_active = iui_memo_bool(ctx, test_lazy_frame_memo_fn, &playing);
        int ticks = 0;
        (void)iui_on_frame(ctx, lazy_active, test_lazy_frame_cb, &ticks);

        CHECK(!iui_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): lazy iui_memo_bool initially false -> inactive");
        iui_ctx_tick_frames(ctx, 16.0);
        CHECK(ticks == 0, "harden(frame_memo): 0 ticks while lazy memo is false");

        iui_sig_set_bool(ctx, playing, true);
        CHECK(iui_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): flipping source to true recomputes lazy memo -> active");
        iui_ctx_tick_frames(ctx, 32.0);
        CHECK(ticks == 1, "harden(frame_memo): tick invoked once lazy memo flipped true");

        iui_sig_set_bool(ctx, playing, false);
        CHECK(!iui_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): flipping source back to false recomputes lazy memo -> inactive");
        iui_ctx_tick_frames(ctx, 48.0);
        CHECK(ticks == 1, "harden(frame_memo): 0 further ticks once lazy memo flipped false");
        iui_ctx_destroy(ctx);
    }

    /* 2. IUI_SHADER_CANVAS with .opacity = 0.5f -> LAYER_PUSH(0.5) + IUI_CMD_SHADER(opacity == 1.0f) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "ShaderOpacity", 400.0f, 300.0f, 1.0f);
        static const uint32_t k_spv[5] = { 0x07230203u, 0x00010000u, 0u, 1u, 0u };
        iui_shader_t sh = iui_shader_register(ctx, &(iui_shader_desc_t){
            .name = "harden.opacity", .spirv_words = k_spv, .spirv_word_count = 5u,
        });
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
                .shader = sh, .w = iui_px(200.0f), .h = iui_px(120.0f),
                .opacity = 0.5f, .decorative = true,
            });
        }
        iui_layout_solve(ctx, win);
        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        CHECK(iui_render_plan_compile(ctx, win, &plan, true), "harden(shader_op): plan compiles");
        float layer_op = 1.0f;
        float shader_cmd_op = -1.0f;
        float effective_op = -1.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IUI_CMD_LAYER_PUSH) layer_op *= plan.cmds[i].opacity;
            else if (plan.cmds[i].kind == IUI_CMD_LAYER_POP) layer_op = 1.0f;
            else if (plan.cmds[i].kind == IUI_CMD_SHADER && plan.cmds[i].shader_id == sh.raw) {
                shader_cmd_op = plan.cmds[i].opacity;
                effective_op  = layer_op * plan.cmds[i].opacity;
            }
        }
        CHECK(fabsf(shader_cmd_op - 1.0f) < 1e-4f && fabsf(effective_op - 0.5f) < 1e-4f,
              "harden(shader_op): IUI_CMD_SHADER.opacity == 1.0f under LAYER_PUSH(0.5) -> effective 0.5f (not 0.25f)");
        iui_render_plan_free(&plan);
        iui_ctx_destroy(ctx);
    }

    /* 3. Modal focus-trap close after resize hides restore_focus + display:none focus clearing */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "ModalRestore", 1280.0f, 720.0f, 1.0f);
        iui_node_t md_btn = IUI_NODE_NULL, modal = IUI_NODE_NULL, m_btn = IUI_NODE_NULL;
        iui_node_t hide_box = IUI_NODE_NULL, inner_btn = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.5f) }) {
                md_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Desktop Trigger", .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL } }) {
                    modal = iui_builder_parent(ctx);
                    m_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Modal OK" });
                }
                IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL } }) {
                    hide_box = iui_builder_parent(ctx);
                    inner_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Inner Control" });
                }
            }
        }
        iui_layout_solve(ctx, win);
        iui_focus_set(ctx, md_btn);
        iui_focus_trap_push(ctx, modal, md_btn);
        iui_focus_set(ctx, m_btn);
        CHECK(iui_node_eq(iui_focus_get(ctx), m_btn), "harden(modal): focus inside modal");

        /* Resize to XS so md_btn (restore_focus) becomes breakpoint-hidden before closing modal */
        iui_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
        iui_layout_solve(ctx, win);
        CHECK(!iui_node_is_visible(ctx, md_btn), "harden(modal): restore_focus hidden at XS");

        iui_focus_trap_pop(ctx);
        CHECK(iui_node_is_null(iui_focus_get(ctx)),
              "harden(modal): focus_trap_pop clears focus instead of restoring hidden restore_focus");

        /* Also test real IUI_MODAL close (exercises iui_focus_trap_pop_node(..., true)) */
        iui_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
        iui_layout_solve(ctx, win);
        iui_sig_t modal_open = iui_sig_bool(ctx, false);
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_MODAL(&(iui_modal_t){ .open = modal_open, .title = "Confirm", .max_w = iui_rem(22.0f) }) {
                IUI_BUTTON(&(iui_btn_t){ .label = "Done" });
            }
        }
        iui_layout_solve(ctx, win);
        iui_focus_set(ctx, md_btn);
        iui_sig_set_bool(ctx, modal_open, true);
        iui_layout_solve(ctx, win);
        iui_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
        iui_sig_set_bool(ctx, modal_open, false);
        CHECK(iui_node_is_null(iui_focus_get(ctx)),
              "harden(modal): IUI_MODAL close (focus_trap_pop_node) clears focus instead of restoring hidden restore_focus");

        /* display:none on ancestor clears focus inside hidden subtree + zeroes descendant rect */
        iui_focus_set(ctx, inner_btn);
        CHECK(iui_node_eq(iui_focus_get(ctx), inner_btn) && iui_node_rect(ctx, inner_btn).w > 1.0f,
              "harden(display_none): inner_btn focused with non-zero rect before hiding ancestor");
        iui_node_set_display(ctx, hide_box, IUI_DISPLAY_NONE);
        CHECK(iui_node_is_null(iui_focus_get(ctx)),
              "harden(display_none): hiding ancestor via iui_node_set_display(NONE) clears focus immediately");
        iui_layout_solve(ctx, win);
        CHECK(iui_node_rect(ctx, inner_btn).w == 0.0f && iui_node_rect(ctx, inner_btn).h == 0.0f,
              "harden(display_none): hiding ancestor recursively zeroes hidden descendant rect");
        iui_ctx_destroy(ctx);
    }

    /* 4. Node with BOTH bp_scope_w and show_from_bp, plus nested bp_scope_w clamp (outer=320, inner=700 -> 320) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "NestedBpScope", 1280.0f, 720.0f, 1.0f);
        iui_node_t self_scoped = IUI_NODE_NULL;
        iui_node_t outer_sc = IUI_NODE_NULL, inner_sc = IUI_NODE_NULL, leaf_md = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f), .gap = iui_rem(0.5f) }) {
                self_scoped = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_rem(10.0f), .h = iui_rem(3.0f), .show_from_bp = IUI_FROM_BP(IUI_BP_MD) },
                });
                outer_sc = iui_build_box(ctx, &(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) } });
                IUI_INTO(outer_sc) {
                    inner_sc = iui_build_box(ctx, &(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) } });
                    IUI_INTO(inner_sc) {
                        leaf_md = IUI_BUTTON(&(iui_btn_t){ .label = "Nested MD+", .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                    }
                }
            }
        }
        /* Self-scoped node has bp_scope_w = 320 (XS) and show_from_bp = MD -> hidden in BOTH visibility & layout! */
        iui_node_set_bp_scope_width(ctx, self_scoped, 320.0f);
        /* Nested scope: outer = 320 (XS), inner = 700 (LG) -> inner MUST stay clamped at 320 (XS)! */
        iui_node_set_bp_scope_width(ctx, outer_sc, 320.0f);
        iui_node_set_bp_scope_width(ctx, inner_sc, 700.0f);

        iui_layout_solve(ctx, win);
        CHECK(!iui_node_is_visible(ctx, self_scoped) && iui_node_rect(ctx, self_scoped).w == 0.0f,
              "harden(bp_scope): node with both bp_scope_w=320 and show_from_bp=MD is hidden in visibility & layout");
        CHECK(iui_node_breakpoint(ctx, inner_sc) == IUI_BP_XS &&
              iui_node_breakpoint(ctx, leaf_md) == IUI_BP_XS &&
              !iui_node_is_visible(ctx, leaf_md) && iui_node_rect(ctx, leaf_md).w == 0.0f,
              "harden(bp_scope): nested bp_scope_w (outer=320, inner=700) stays clamped at 320px (XS)");

        /* Widening outer to 800 lets inner=700 take effect (MD/LG -> leaf_md visible) */
        iui_node_set_bp_scope_width(ctx, outer_sc, 800.0f);
        iui_layout_solve(ctx, win);
        CHECK(iui_node_breakpoint(ctx, leaf_md) == IUI_BP_LG &&
              iui_node_is_visible(ctx, leaf_md) && iui_node_rect(ctx, leaf_md).w > 10.0f,
              "harden(bp_scope): widening outer=800 clamps nested inner=700 -> LG and reveals leaf_md");
        iui_ctx_destroy(ctx);
    }
}

static void test_round4_audit_blind_spots_and_font_ceiling(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "R4Audit", 640.0f, 480.0f, 1.0f);

    /* 1. Base font size ceiling raised to 36px (supports true 200% WCAG zoom = 30px on 15px) */
    iui_theme_set_base_font(ctx, 30.0f);
    CHECK(fabsf(iui_ctx_tokens(ctx)->rem_px - 30.0f) < 0.01f,
          "r4: base_font_px accepts 30px (200% WCAG zoom)");
    iui_theme_set_base_font(ctx, 36.0f);
    CHECK(fabsf(iui_ctx_tokens(ctx)->rem_px - 36.0f) < 0.01f,
          "r4: base_font_px accepts up to 36px ceiling");
    iui_theme_set_base_font(ctx, 15.0f);

    /* 2. Blind spot #1: Non-scrim IUI_POS_ABSOLUTE sibling dock obscuring interactive control */
    iui_node_t dock = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(1.0f) } }) {
            iui_node_t btn = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(8.0f), .h = iui_rem(2.5f) },
                .style  = { .bg_tok = IUI_TOK_ACCENT },
                .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Play",
            });
            iui_a11y_set_states(ctx, btn, IUI_A11Y_STATE_FOCUSABLE, true);

            dock = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(10.0f), .h = iui_rem(3.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Bottom dock",
            });
            iui_layout_in_t dli = *iui_node_get_layout(ctx, dock);
            dli.pos     = IUI_POS_ABSOLUTE;
            dli.inset_x = iui_rem(1.0f);
            dli.inset_y = iui_rem(1.0f);
            iui_node_set_layout(ctx, dock, &dli);
        }
    }
    iui_layout_solve(ctx, win);

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(audit_has_code(&rep, IUI_AUDIT_SIBLING_OVERLAP),
          "r4: non-scrim IUI_POS_ABSOLUTE dock obscuring interactive button flags SIBLING_OVERLAP");

    /* Intentional DIALOG overlay MUST NOT be false-flagged as accidental sibling overlap */
    iui_a11y_set_role(ctx, dock, IUI_A11Y_ROLE_DIALOG);
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(!audit_has_code(&rep, IUI_AUDIT_SIBLING_OVERLAP),
          "r4: intentional DIALOG overlay is NOT false-flagged as SIBLING_OVERLAP");

    /* 3. Blind spot #2: Crushed editable IUI_A11Y_ROLE_TEXTBOX (< 6rem wide) */
    iui_win_t win2 = iui_win_create(ctx, "R4Textbox", 400.0f, 300.0f, 1.0f);
    iui_node_t tb = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, win2)) {
        tb = iui_build_box(ctx, &(iui_box_t){
            .layout = { .w = iui_px(70.0f), .h = iui_rem(10.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_TEXTBOX, .a11y_label = "Note editor",
        });
        iui_a11y_set_states(ctx, tb, IUI_A11Y_STATE_FOCUSABLE, true);
    }
    iui_layout_solve(ctx, win2);
    (void)iui_audit_window(ctx, win2, &rep);
    CHECK(audit_has_code(&rep, IUI_AUDIT_HIT_TARGET_SMALL),
          "r4: crushed editable TEXTBOX (70px < 6rem) flags HIT_TARGET_SMALL");

    iui_layout_in_t tli = *iui_node_get_layout(ctx, tb);
    tli.width = iui_px(260.0f);
    iui_node_set_layout(ctx, tb, &tli);
    iui_layout_solve(ctx, win2);
    (void)iui_audit_window(ctx, win2, &rep);
    CHECK(!audit_has_code(&rep, IUI_AUDIT_HIT_TARGET_SMALL),
          "r4: healthy editable TEXTBOX (260px >= 6rem) passes cleanly");

    iui_audit_report_free(&rep);
    iui_ctx_destroy(ctx);
}

static void test_portal_root_flag_and_anchored_containment(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "PortalCore", 1000.0f, 700.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t stage = IUI_NODE_NULL;
    iui_node_t anchor_btn = IUI_NODE_NULL;
    iui_node_t abs_ovl = IUI_NODE_NULL;
    iui_node_t anc_ovl = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_px(1000.0f), .h = iui_px(700.0f) },
        }) {
            /* Top toolbar occupying y=0..60 */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_px(60.0f) } }) {}
            /* Centered portal root stage: x=250..750, y=60..460 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .w = iui_pct(100.0f), .h = iui_px(400.0f) },
            }) {
                stage = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .align_x = IUI_END, .align_y = IUI_END,
                                .w = iui_px(500.0f), .h = iui_px(400.0f),
                                .clip_overflow = true, .portal_root = true },
                });
                IUI_INTO(stage) {
                    anchor_btn = iui_build_box(ctx, &(iui_box_t){
                        .layout = { .w = iui_px(80.0f), .h = iui_px(32.0f) },
                    });
                }
            }
        }
    }

    CHECK(iui_node_is_portal_root(ctx, stage), "portal: declarative .portal_root = true sets flag");
    CHECK(!iui_node_is_portal_root(ctx, root), "portal: non-portal node returns false");

    /* iui_node_set_layout MUST preserve IUI_LH_PORTAL_ROOT */
    iui_layout_in_t sli = *iui_node_get_layout(ctx, stage);
    iui_node_set_layout(ctx, stage, &sli);
    CHECK(iui_node_is_portal_root(ctx, stage), "portal: iui_node_set_layout preserves IUI_LH_PORTAL_ROOT");

    /* Toggle off and back on via imperative API */
    iui_node_set_portal_root(ctx, stage, false);
    CHECK(!iui_node_is_portal_root(ctx, stage), "portal: iui_node_set_portal_root(false) clears flag");
    iui_node_set_portal_root(ctx, stage, true);
    CHECK(iui_node_is_portal_root(ctx, stage), "portal: iui_node_set_portal_root(true) sets flag");

    /* Add ABSOLUTE full-cover overlay child of portal root */
    abs_ovl = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, stage, abs_ovl);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.pos     = IUI_POS_ABSOLUTE;
        li.inset_x = iui_px(0.0f);
        li.inset_y = iui_px(0.0f);
        li.width   = iui_pct(100.0f);
        li.height  = iui_pct(100.0f);
        iui_node_set_layout(ctx, abs_ovl, &li);
    }

    /* Add ANCHORED overlay child of portal root anchored to bottom-right button (must flip/clamp inside stage!) */
    anc_ovl = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, stage, anc_ovl);
    {
        iui_layout_in_t li = iui_layout_in_default();
        li.pos              = IUI_POS_ANCHORED;
        li.anchor           = anchor_btn;
        li.anchor_side      = IUI_SIDE_BOTTOM;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.width            = iui_px(220.0f);
        li.height           = iui_px(120.0f);
        iui_node_set_layout(ctx, anc_ovl, &li);
    }

    iui_layout_solve(ctx, win);

    iui_rect_t sr  = iui_node_rect(ctx, stage);
    iui_rect_t ar  = iui_node_rect(ctx, abs_ovl);
    iui_rect_t anr = iui_node_rect(ctx, anc_ovl);
    const iui_layout_out_t *anlo = iui_node_get_rect_out(ctx, anc_ovl);

    CHECK_NEAR(sr.x, 250.0f, 1.0f, "portal: stage centered at x=250");
    CHECK_NEAR(sr.y, 60.0f,  1.0f, "portal: stage starts below toolbar at y=60");
    CHECK_NEAR(ar.x, sr.x,   0.5f, "portal: absolute overlay x matches portal root");
    CHECK_NEAR(ar.y, sr.y,   0.5f, "portal: absolute overlay y matches portal root");
    CHECK_NEAR(ar.w, sr.w,   0.5f, "portal: absolute overlay w matches portal root");
    CHECK_NEAR(ar.h, sr.h,   0.5f, "portal: absolute overlay h matches portal root");

    CHECK(anr.x >= sr.x - 0.5f && (anr.x + anr.w) <= (sr.x + sr.w) + 0.5f,
          "portal: anchored overlay X strictly clamped inside portal root bounds");
    CHECK(anr.y >= sr.y - 0.5f && (anr.y + anr.h) <= (sr.y + sr.h) + 0.5f,
          "portal: anchored overlay Y flipped & clamped strictly inside portal root bounds");
    CHECK(anlo && anlo->clip_rect.x >= sr.x - 0.5f && anlo->clip_rect.y >= sr.y - 0.5f &&
          (anlo->clip_rect.x + anlo->clip_rect.w) <= (sr.x + sr.w) + 0.5f &&
          (anlo->clip_rect.y + anlo->clip_rect.h) <= (sr.y + sr.h) + 0.5f,
          "portal: anchored overlay clip_rect constrained to portal root");

    iui_ctx_destroy(ctx);
}

typedef struct {
    float dpi;
} dpi_meas_ud_t;

static iui_vec2_t dpi_sensitive_measure(const char *text, size_t len, float font_px,
                                        bool monospace, bool wrap,
                                        float max_w, void *ud) {
    (void)monospace;
    dpi_meas_ud_t *m = (dpi_meas_ud_t *)ud;
    /* Simulate fractional HiDPI glyph advance widening (~12% wider at 1.25x) */
    float char_w = font_px * (m && m->dpi > 1.1f ? 0.68f : 0.56f);
    float line_h = ceilf(font_px * 1.40f);
    float full_w = (float)len * char_w;
    if (!wrap || max_w <= font_px * 1.5f || full_w <= max_w) {
        return (iui_vec2_t){ ceilf(full_w), line_h };
    }
    int lines = (int)ceilf(full_w / max_w);
    if (lines < 1) lines = 1;
    (void)text;
    return (iui_vec2_t){ ceilf(max_w), (float)lines * line_h };
}

static void test_reg_dpi_change_invalidates_text_cache(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    dpi_meas_ud_t md = { .dpi = 1.0f };
    iui_layout_set_measurer(ctx, dpi_sensitive_measure, &md);
    iui_win_t win = iui_win_create(ctx, "DPI Cache Test", 1280.0f, 800.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    iui_node_t txt = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                        .w = iui_pct(100.0f), .max_w = iui_rem(32.0f) },
        }) {
            txt = IUI_TEXT("Native and web UI that compiles in milliseconds and ships in kilobytes across desktop and browser.",
                           &(iui_text_t){ .role = IUI_TYPE_BODY, .wrap = true, .align = IUI_TEXT_CENTER });
        }
    }

    iui_layout_solve(ctx, win);
    float h_1x = iui_node_rect(ctx, txt).h;

    /* Simulate Wayland wp_fractional_scale_v1 delivering 1.25x DPI without changing breakpoint */
    md.dpi = 1.25f;
    iui_win_resize(ctx, win, 1000.0f, 800.0f, 1.25f);
    iui_layout_solve(ctx, win);
    float h_hidpi = iui_node_rect(ctx, txt).h;

    iui_audit_report_t rep;
    iui_audit_window(ctx, win, &rep);
    CHECK(h_hidpi > h_1x, "dpi-cache: iui_win_resize DPI change invalidates cached text height");
    CHECK(rep.count == 0u, "dpi-cache: 0 TEXT_OVERFLOW issues after live 1.0x -> 1.25x DPI change");

    iui_ctx_destroy(ctx);
}

typedef struct {
    int back_hits;
    int fwd_hits;
    int click_hits;
} m12c_nav_ud_t;

static void m12c_on_nav_back(iui_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->back_hits++;
}

static void m12c_on_nav_fwd(iui_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->fwd_hits++;
}

static void m12c_on_btn_click(iui_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->click_hits++;
}

static void test_m12c_route_history_and_nav_events(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_sig_t cb_sig = iui_ctx_history_can_back_sig(ctx);
    iui_sig_t cf_sig = iui_ctx_history_can_forward_sig(ctx);

    CHECK(iui_ctx_history_current(ctx) == NULL, "history: starts empty");
    CHECK(iui_ctx_history_back(ctx) == NULL && iui_ctx_history_forward(ctx) == NULL,
          "history: back/forward on empty return NULL");
    CHECK(!iui_sig_get_bool(ctx, cb_sig) && !iui_sig_get_bool(ctx, cf_sig),
          "history: can_back/can_forward signals start false");

    /* Push + consecutive dedup */
    iui_ctx_history_push(ctx, "#/");
    iui_ctx_history_push(ctx, "#/");
    CHECK(iui_history_count(iui_ctx_history(ctx)) == 1u &&
          strcmp(iui_ctx_history_current(ctx), "#/") == 0,
          "history: consecutive duplicate push is deduplicated");
    CHECK(!iui_sig_get_bool(ctx, cb_sig) && !iui_sig_get_bool(ctx, cf_sig),
          "history: 1 entry cannot go back or forward");

    iui_ctx_history_push(ctx, "#/docs");
    iui_ctx_history_push(ctx, "#/studio");
    CHECK(iui_history_count(iui_ctx_history(ctx)) == 3u &&
          strcmp(iui_ctx_history_current(ctx), "#/studio") == 0,
          "history: push appends distinct routes");
    CHECK(iui_sig_get_bool(ctx, cb_sig) && !iui_sig_get_bool(ctx, cf_sig),
          "history: can_back=true, can_forward=false at tip");

    /* Back & forward traversal */
    const char *r1 = iui_ctx_history_back(ctx);
    CHECK(r1 && strcmp(r1, "#/docs") == 0, "history: back() steps to #/docs");
    CHECK(iui_sig_get_bool(ctx, cb_sig) && iui_sig_get_bool(ctx, cf_sig),
          "history: middle entry has can_back=true and can_forward=true");

    const char *r0 = iui_ctx_history_back(ctx);
    CHECK(r0 && strcmp(r0, "#/") == 0, "history: second back() steps to #/");
    CHECK(!iui_sig_get_bool(ctx, cb_sig) && iui_sig_get_bool(ctx, cf_sig),
          "history: index 0 has can_back=false, can_forward=true");
    CHECK(iui_ctx_history_back(ctx) == NULL, "history: back() at index 0 returns NULL");

    const char *rf = iui_ctx_history_forward(ctx);
    CHECK(rf && strcmp(rf, "#/docs") == 0, "history: forward() returns to #/docs");

    /* Push after back truncates forward entries (#/studio dropped cleanly) */
    iui_ctx_history_push(ctx, "#/components");
    CHECK(iui_history_count(iui_ctx_history(ctx)) == 3u &&
          strcmp(iui_ctx_history_current(ctx), "#/components") == 0,
          "history: push after back truncates forward branch");
    CHECK(iui_sig_get_bool(ctx, cb_sig) && !iui_sig_get_bool(ctx, cf_sig),
          "history: forward branch cleared after new push");
    CHECK(iui_ctx_history_forward(ctx) == NULL, "history: forward() is NULL after truncation");

    /* Capacity wrap past IUI_HISTORY_MAX_ENTRIES (64) */
    iui_history_t cap_h;
    iui_history_init(ctx, &cap_h);
    for (uint32_t i = 0u; i < 80u; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "#/r%u", i);
        iui_history_push(ctx, &cap_h, buf);
    }
    CHECK(iui_history_count(&cap_h) == IUI_HISTORY_MAX_ENTRIES,
          "history: capacity caps cleanly at IUI_HISTORY_MAX_ENTRIES (64)");
    CHECK(strcmp(iui_history_current(&cap_h), "#/r79") == 0,
          "history: newest entry preserved after capacity wrap");
    uint32_t steps = 0u;
    const char *oldest = NULL;
    while (iui_history_can_back(&cap_h)) {
        oldest = iui_history_back(ctx, &cap_h);
        steps++;
    }
    CHECK(steps == IUI_HISTORY_MAX_ENTRIES - 1u && oldest && strcmp(oldest, "#/r16") == 0,
          "history: capacity wrap evicts oldest 16 entries cleanly (oldest = #/r16)");
    iui_history_free(ctx, &cap_h);

    /* Mouse side buttons (IUI_MOUSE_BACK/FORWARD) & Alt+Left / Alt+Right event dispatch */
    iui_win_t win = iui_win_create(ctx, "NavWin", 640.0f, 480.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    m12c_nav_ud_t nu = { 0, 0, 0 };
    iui_node_t btn = IUI_NODE_NULL;
    IUI_MOUNT(ctx, root) {
        btn = IUI_BUTTON(&(iui_btn_t){ .label = "Action", .on_click = m12c_on_btn_click, .ud = &nu });
    }
    iui_node_on(ctx, root, IUI_EV_NAV_BACK,    false, m12c_on_nav_back, &nu);
    iui_node_on(ctx, root, IUI_EV_NAV_FORWARD, false, m12c_on_nav_fwd,  &nu);
    iui_layout_solve(ctx, win);
    iui_rect_t br = iui_node_rect(ctx, btn);
    float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;

    iui_input_pointer_down(ctx, win, bx, by, IUI_MOUSE_BACK, 10u);
    iui_input_pointer_up(ctx, win, bx, by, IUI_MOUSE_BACK, 20u);
    iui_input_pointer_down(ctx, win, bx, by, IUI_MOUSE_FORWARD, 30u);
    iui_input_pointer_up(ctx, win, bx, by, IUI_MOUSE_FORWARD, 40u);
    CHECK(nu.back_hits == 1 && nu.fwd_hits == 1 && nu.click_hits == 0,
          "nav: IUI_MOUSE_BACK/FORWARD dispatch NAV_BACK/NAV_FORWARD without triggering button click");

    iui_input_key(ctx, win, IUI_KEY_LEFT,  IUI_MOD_ALT, true, 50u);
    iui_input_key(ctx, win, IUI_KEY_RIGHT, IUI_MOD_ALT, true, 60u);
    CHECK(nu.back_hits == 2 && nu.fwd_hits == 2 && !iui_focus_is_keyboard_mode(ctx),
          "nav: Alt+Left / Alt+Right dispatch NAV_BACK/NAV_FORWARD cleanly");

    iui_ctx_destroy(ctx);
}

typedef struct {
    int fires;
    int last_tier;
} m12c_tier_ud_t;

static void m12c_tier_effect(iui_ctx_t *ctx, void *ud) {
    m12c_tier_ud_t *tu = (m12c_tier_ud_t *)ud;
    tu->last_tier = iui_sig_get_i32(ctx, iui_gpu_tier_signal(ctx));
    tu->fires++;
}

static void test_m12c_gpu_capability_tiering(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    CHECK(iui_ctx_gpu_tier(ctx) == IUI_GPU_TIER_FULL, "gpu-tier: defaults to IUI_GPU_TIER_FULL");
    CHECK(strcmp(iui_gpu_tier_name(IUI_GPU_TIER_SOFTWARE), "software") == 0 &&
          strcmp(iui_gpu_tier_name(IUI_GPU_TIER_LOW_POWER), "low") == 0 &&
          strcmp(iui_gpu_tier_name(IUI_GPU_TIER_FULL), "full") == 0,
          "gpu-tier: tier names match CLI/query labels");

    m12c_tier_ud_t tu = { 0, -1 };
    (void)iui_effect_create(ctx, m12c_tier_effect, &tu);
    CHECK(tu.fires == 1 && tu.last_tier == (int)IUI_GPU_TIER_FULL,
          "gpu-tier: reactive signal initializes at FULL");

    iui_win_t win = iui_win_create(ctx, "GpuTierWin", 640.0f, 480.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_rem(20.0f), .h = iui_rem(10.0f), .pad = iui_pad_rem(1.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.5f,
                        .backdrop_blur = 20.0f, .glass_crystal = true },
        }) {
            IUI_TEXT("Frosted Glass Card", &(iui_text_t){ .role = IUI_TYPE_BODY });
        }
    }
    iui_layout_solve(ctx, win);
    uint64_t lp_before = iui_layout_stats(ctx).layout_pass_count;

    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());

    /* FULL tier emits IUI_CMD_BACKDROP_BLUR */
    iui_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_full = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_BACKDROP_BLUR) blur_full++;
    }
    CHECK(blur_full == 1u, "gpu-tier: FULL tier emits IUI_CMD_BACKDROP_BLUR for frosted card");

    /* Switching to SOFTWARE is paint-only (0 layout passes!) and skips Kawase blur cleanly */
    iui_ctx_set_gpu_tier(ctx, IUI_GPU_TIER_SOFTWARE);
    CHECK(tu.fires == 2 && tu.last_tier == (int)IUI_GPU_TIER_SOFTWARE,
          "gpu-tier: reactive gpu_tier_signal fires on tier downgrade");
    CHECK(!iui_layout_solve(ctx, win) && iui_layout_stats(ctx).layout_pass_count == lp_before,
          "gpu-tier: tier change causes 0 layout passes");

    iui_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_sw = 0u, rect_sw = 0u;
    float max_card_alpha = 0.0f;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_BACKDROP_BLUR) blur_sw++;
        if (plan.cmds[i].kind == IUI_CMD_RECT && plan.cmds[i].bg_kind == IUI_BG_SOLID) {
            rect_sw++;
            if (plan.cmds[i].color.a > max_card_alpha) max_card_alpha = plan.cmds[i].color.a;
        }
    }
    CHECK(blur_sw == 0u && rect_sw >= 1u && max_card_alpha >= 0.89f,
          "gpu-tier: SOFTWARE tier skips IUI_CMD_BACKDROP_BLUR and emits crisp tonal glass IUI_CMD_RECT");

    /* LOW_POWER tier also skips multi-pass Kawase blur with 0 layout passes */
    iui_ctx_set_gpu_tier(ctx, IUI_GPU_TIER_LOW_POWER);
    CHECK(iui_ctx_gpu_tier(ctx) == IUI_GPU_TIER_LOW_POWER && tu.fires == 3,
          "gpu-tier: LOW_POWER tier updates signal cleanly");
    iui_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_low = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_BACKDROP_BLUR) blur_low++;
    }
    CHECK(blur_low == 0u && iui_layout_stats(ctx).layout_pass_count == lp_before,
          "gpu-tier: LOW_POWER skips Kawase blur with 0 layout passes");

    iui_render_plan_free(&plan);
    iui_ctx_destroy(ctx);
}

typedef struct {
    iui_ctx_t  *ctx;
    iui_node_t  node;
    uint32_t    b_id;
    int         a_calls;
    int         b_calls;
    int         c_calls;
} lane_a_reuse_ud_t;

static void lane_a_cb_c(iui_ev_t *ev, void *ud) {
    (void)ev;
    ((lane_a_reuse_ud_t *)ud)->c_calls++;
}

static void lane_a_cb_b(iui_ev_t *ev, void *ud) {
    (void)ev;
    ((lane_a_reuse_ud_t *)ud)->b_calls++;
}

static void lane_a_cb_a(iui_ev_t *ev, void *ud) {
    (void)ev;
    lane_a_reuse_ud_t *u = (lane_a_reuse_ud_t *)ud;
    u->a_calls++;
    /* Cancel listener B and immediately allocate listener C, reusing B's slot index! */
    iui_node_off(u->ctx, u->node, u->b_id);
    (void)iui_node_on(u->ctx, u->node, IUI_EV_CLICK, false, lane_a_cb_c, u);
}

static void lane_a_timer_cb(iui_ctx_t *ctx, void *ud) {
    (void)ctx;
    (*(int *)ud)++;
}

typedef struct {
    iui_sig_t trigger;
    iui_sig_t a;
    iui_sig_t b;
    int       calls_a;
    int       calls_b;
} lane_a_cyc_memo_ud_t;

static int32_t lane_a_cyc_memo_a(iui_ctx_t *ctx, void *ud) {
    lane_a_cyc_memo_ud_t *u = (lane_a_cyc_memo_ud_t *)ud;
    u->calls_a++;
    int32_t base = iui_sig_get_i32(ctx, u->trigger);
    int32_t bv = !iui_sig_is_null(u->b) ? iui_sig_get_i32(ctx, u->b) : 0;
    return base + bv + 1;
}

static int32_t lane_a_cyc_memo_b(iui_ctx_t *ctx, void *ud) {
    lane_a_cyc_memo_ud_t *u = (lane_a_cyc_memo_ud_t *)ud;
    u->calls_b++;
    int32_t av = !iui_sig_is_null(u->a) ? iui_sig_get_i32(ctx, u->a) : 0;
    return av + 1;
}

static void lane_a_dummy_frame_cb(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)ctx; (void)now_ms; (void)dt_sec;
    (*(int *)ud)++;
}

static void test_lane_a_p0_stability_and_perf(void) {
    /* 1. Bounded ctx->a11y_changes ring buffer (never leaks unboundedly without a drainer) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "A11yCap", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t n = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_append(ctx, root, n);

        /* Push 10,000 a11y changes without draining */
        for (int i = 0; i < 10000; i++) {
            iui_a11y_set_value_range(ctx, n, (float)i, 0.0f, 10000.0f);
        }
        uint32_t total_drained = 0u;
        for (;;) {
            iui_a11y_change_t buf[256];
            uint32_t got = iui_a11y_drain_changes(ctx, buf, 256u);
            if (got == 0u) break;
            total_drained += got;
            if (total_drained > 8192u) break;
        }
        CHECK(total_drained > 0u && total_drained <= 4096u,
              "lane-a: a11y_changes stays strictly bounded <= 4096 after 10,000 undrained pushes");
        iui_ctx_destroy(ctx);
    }

    /* 2. Listener slot-reuse during dispatch never hijacks a callback */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "ListenerReuse", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t btn = iui_node_create(ctx, IUI_NODE_BOX);
        iui_layout_in_t lay = iui_layout_in_default();
        lay.width = iui_px(100.0f); lay.height = iui_px(40.0f);
        iui_node_set_layout(ctx, btn, &lay);
        iui_node_append(ctx, root, btn);
        iui_layout_solve(ctx, win);

        lane_a_reuse_ud_t u;
        memset(&u, 0, sizeof(u));
        u.ctx = ctx;
        u.node = btn;
        (void)iui_node_on(ctx, btn, IUI_EV_CLICK, false, lane_a_cb_a, &u);
        u.b_id = iui_node_on(ctx, btn, IUI_EV_CLICK, false, lane_a_cb_b, &u);

        iui_rect_t r = iui_node_rect(ctx, btn);
        iui_input_pointer_down(ctx, win, r.x + 10.0f, r.y + 10.0f, 0u, 10u);
        iui_input_pointer_up(ctx, win, r.x + 10.0f, r.y + 10.0f, 0u, 20u);
        CHECK(u.a_calls == 1 && u.b_calls == 0 && u.c_calls == 0,
              "lane-a: cancelled listener slot reused during dispatch does NOT hijack callback");
        iui_ctx_destroy(ctx);
    }

    /* 3. Repeating timer after a 10-second now_ms jump fires ONCE (no suspend storm!) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        int fires = 0;
        (void)iui_timers_tick(ctx, 1000u);
        (void)iui_timer_every(ctx, 16u, lane_a_timer_cb, &fires);
        /* Jump 10 seconds forward (simulating laptop suspend / debugger pause) */
        uint64_t next_wake = iui_timers_tick(ctx, 11000u);
        CHECK(fires == 1,
              "lane-a: repeating 16ms timer fires exactly ONCE after 10s now_ms jump");
        CHECK(next_wake > 11000u && next_wake <= 11016u,
              "lane-a: repeating timer advances cleanly past now_ms to next phase");
        iui_ctx_destroy(ctx);
    }

    /* 4. iui_win_destroy and iui_doc_destroy leak 0 signals */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        uint32_t sigs_base = iui_sig_alive_count(ctx);
        for (int i = 0; i < 32; i++) {
            iui_win_t w = iui_win_create(ctx, "TempWin", 300.0f, 200.0f, 1.0f);
            iui_sig_t sz_s = iui_win_size_signal(ctx, w);
            iui_sig_t bp_s = iui_win_bp_signal(ctx, w);
            (void)sz_s; (void)bp_s;
            iui_win_destroy(ctx, w);
        }
        CHECK(iui_sig_alive_count(ctx) == sigs_base,
              "lane-a: 32x iui_win_create/destroy leaks 0 signals");

        for (int i = 0; i < 32; i++) {
            iui_doc_t d = iui_doc_create(ctx, "hello world");
            iui_doc_destroy(ctx, d);
        }
        CHECK(iui_sig_alive_count(ctx) == sigs_base,
              "lane-a: 32x iui_doc_create/destroy leaks 0 signals");
        iui_ctx_destroy(ctx);
    }

    /* 5. Spring with damping <= 0 / NaN target never diverges or spins forever */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_sig_t val_s = iui_sig_f32(ctx, 0.0f);
        iui_spring_cfg_t bad_cfg = { .stiffness = 200.0f, .damping = -5.0f, .mass = 0.0f, .epsilon = 0.001f };
        (void)iui_spring_sig_f32(ctx, val_s, 100.0f, bad_cfg);
        bool settled = false;
        for (int f = 0; f < 600; f++) {
            if (!iui_anim_tick(ctx, 0.016f)) { settled = true; break; }
        }
        float v = iui_sig_get_f32(ctx, val_s);
        CHECK(settled && isfinite(v) && fabsf(v - 100.0f) < 1.0f,
              "lane-a: spring with invalid damping<=0/mass=0 sanitizes and settles cleanly");
        (void)iui_spring_sig_f32(ctx, val_s, (float)NAN, bad_cfg);
        CHECK(!iui_anim_tick(ctx, 0.016f),
              "lane-a: spring ignores NaN target without spinning idle CPU");
        iui_ctx_destroy(ctx);
    }

    /* 6. Ancestor cycle guard, NULL+count>0 guards, cyclic memo guard, frame cb idle check */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Guards", 400.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t a = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_t b = iui_node_create(ctx, IUI_NODE_BOX);
        CHECK(iui_node_append(ctx, root, a) && iui_node_append(ctx, a, b),
              "lane-a: normal parent->child append succeeds");
        CHECK(!iui_node_append(ctx, b, a) && !iui_node_append(ctx, a, a),
              "lane-a: ancestor cycle and self-append rejected cleanly");
        iui_node_set_text_spans(ctx, a, NULL, 5u);
        iui_node_set_vector(ctx, a, NULL, 5u, iui_rgba(1.0f, 1.0f, 1.0f, 1.0f), iui_rgba(0, 0, 0, 0), 0.0f);
        CHECK(iui_node_is_alive(ctx, a),
              "lane-a: NULL+count>0 in set_text_spans/set_vector safely ignored without UB");

        lane_a_cyc_memo_ud_t mu;
        memset(&mu, 0, sizeof(mu));
        mu.trigger = iui_sig_i32(ctx, 10);
        mu.a = iui_memo_i32(ctx, lane_a_cyc_memo_a, &mu);
        mu.b = iui_memo_i32(ctx, lane_a_cyc_memo_b, &mu);
        int32_t av1 = iui_sig_get_i32(ctx, mu.a);
        iui_sig_set_i32(ctx, mu.trigger, 20);
        int32_t av2 = iui_sig_get_i32(ctx, mu.a);
        CHECK(av1 > 0 && av2 > av1 && mu.calls_a < 16 && mu.calls_b < 16,
              "lane-a: mutually cyclic memos terminate cleanly without stack overflow");

        CHECK(!iui_ctx_has_active_frame_cbs(ctx),
              "lane-a: iui_ctx_has_active_frame_cbs() is false at rest");
        iui_sig_t active_s = iui_sig_bool(ctx, true);
        int fcb_calls = 0;
        iui_frame_sub_t fcb = iui_on_frame(ctx, active_s, lane_a_dummy_frame_cb, &fcb_calls);
        CHECK(iui_ctx_has_active_frame_cbs(ctx),
              "lane-a: iui_ctx_has_active_frame_cbs() is true while active_sig=true");
        iui_sig_set_bool(ctx, active_s, false);
        CHECK(!iui_ctx_has_active_frame_cbs(ctx),
              "lane-a: iui_ctx_has_active_frame_cbs() is false when active_sig=false");
        iui_frame_sub_cancel(ctx, fcb);

        iui_ctx_destroy(ctx);
    }
}

typedef struct {
    uint32_t clicked_id;
    int      click_count;
} prose_test_ud_t;

static uint32_t prose_test_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 17u && memcmp(sym, "iui_scope_alloc()", 17u) == 0) return 101u;
    if (len == 10u && memcmp(sym, "on_mount()", 10u) == 0)        return 102u;
    return 0u;
}

static void prose_test_click(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    (void)ctx; (void)node;
    prose_test_ud_t *st = (prose_test_ud_t *)ud;
    st->clicked_id = link_id;
    st->click_count++;
}

static iui_vec2_t unweighted_stub_measurer(const char *text, size_t len, float font_px,
                                           bool monospace, bool wrap, float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w; (void)ud;
    return (iui_vec2_t){ (float)len * font_px * 0.55f, ceilf(font_px * 1.38f) };
}

static uint32_t g_seen_weighted_mask = 0u;

static iui_vec2_t weighted_stub_measurer(const char *text, size_t len, float font_px,
                                         bool monospace, uint8_t weight, bool wrap,
                                         float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w; (void)ud;
    if (weight < 8u) g_seen_weighted_mask |= (1u << weight);
    float scale = 1.0f + 0.04f * (float)weight;
    return (iui_vec2_t){ ceilf((float)len * font_px * 0.55f * scale), ceilf(font_px * 1.38f) };
}

static iui_vec2_t wide_mono_measurer(const char *text, size_t len, float font_px,
                                     bool monospace, uint8_t weight, bool wrap,
                                     float max_w, void *ud) {
    (void)weight; (void)ud;
    /* Simulate real Adwaita Mono (~0.66em) vs Adwaita Sans (~0.48em) width gap */
    float cw = font_px * (monospace ? 0.66f : 0.48f);
    float line_h = ceilf(font_px * 1.38f);
    if (!text || len == 0u) return (iui_vec2_t){ 0.0f, line_h };
    if (!wrap || max_w <= font_px * 1.5f) {
        return (iui_vec2_t){ (float)len * cw + 1.0f, line_h };
    }
    float max_line_w = 0.0f;
    float cur_w = 0.0f;
    uint32_t lines = 1u;
    size_t i = 0u, pend_sp = 0u;
    while (i < len) {
        if (text[i] == '\n') {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f; pend_sp = 0u; lines++; i++;
            continue;
        }
        if (text[i] == ' ') {
            if (cur_w > 0.0f) pend_sp++;
            i++;
            continue;
        }
        size_t ws = i;
        while (i < len && text[i] != ' ' && text[i] != '\n') i++;
        float ww = (float)(i - ws) * cw;
        float need = cur_w + (float)pend_sp * cw + ww;
        if (cur_w > 0.0f && need > max_w + 0.5f) {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = ww;
            lines++;
        } else {
            cur_w = need;
        }
        pend_sp = 0u;
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    return (iui_vec2_t){ ceilf(max_line_w), (float)lines * line_h };
}

static uint32_t pin5_core_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 10u && memcmp(sym, "on_mount()", 10u) == 0)        return 1u;
    if (len == 17u && memcmp(sym, "iui_scope_alloc()", 17u) == 0) return 2u;
    if (len == 14u && memcmp(sym, "iui_tsig_i32()", 14u) == 0)    return 3u;
    if (len == 14u && memcmp(sym, "iui_tsig_f32()", 14u) == 0)    return 4u;
    if (len == 9u  && memcmp(sym, "IUI_MOUNT", 9u) == 0)          return 5u;
    if (len == 9u  && memcmp(sym, "iui_set()", 9u) == 0)          return 6u;
    return 0u;
}

typedef struct {
    uint32_t hits[8];
} pin5_core_ud_t;

static void pin5_core_click(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    (void)ctx; (void)node;
    pin5_core_ud_t *st = (pin5_core_ud_t *)ud;
    if (link_id < 8u) st->hits[link_id]++;
}

static void test_prose_chips_and_weighted_measurer(void) {
    /* 1. IUI_PROSE backtick stripping, clickable vs neutral chips, & atomic Dark<->Light bg_tok resolution */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "Prose Test", 640.0f, 360.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        prose_test_ud_t ud = { 0, 0 };
        iui_node_t pn = IUI_NODE_NULL;
        iui_node_t esc = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
                pn = IUI_PROSE(&(iui_prose_t){
                    .text = "Call `iui_scope_alloc()` inside `on_mount()` to tie memory to `rem`-scaled views.",
                    .resolve_link  = prose_test_resolve,
                    .on_link_click = prose_test_click,
                    .ud            = &ud,
                });
                esc = IUI_PROSE(&(iui_prose_t){
                    .text = "Escaped ``tick and unmatched `end stay literal.",
                });
            }
        }

        const char *rendered = iui_node_get_text(ctx, pn);
        CHECK(rendered && strcmp(rendered, "Call iui_scope_alloc() inside on_mount() to tie memory to rem-scaled views.") == 0,
              "prose: strips raw backticks from displayed text");
        const char *esc_txt = iui_node_get_text(ctx, esc);
        CHECK(esc_txt && strcmp(esc_txt, "Escaped `tick and unmatched `end stay literal.") == 0,
              "prose: handles escaped double backtick and unmatched single backtick cleanly");

        iui_layout_solve(ctx, win);
        iui_render_plan_t plan_dark, plan_light;
        iui_render_plan_init(&plan_dark, iui_alloc_default());
        iui_render_plan_init(&plan_light, iui_alloc_default());
        (void)iui_render_plan_compile(ctx, win, &plan_dark, true);

        const iui_render_cmd_t *tcmd = NULL;
        for (uint32_t i = 0u; i < plan_dark.cmd_count; i++) {
            if (plan_dark.cmds[i].kind == IUI_CMD_TEXT && iui_node_eq(plan_dark.cmds[i].node, pn)) {
                tcmd = &plan_dark.cmds[i];
                break;
            }
        }
        CHECK(tcmd != NULL && tcmd->span_count == 3u, "prose: emits 3 inline code spans");
        if (tcmd && tcmd->span_count == 3u) {
            const iui_text_span_t *s0 = &plan_dark.spans[tcmd->span_offset + 0u];
            const iui_text_span_t *s1 = &plan_dark.spans[tcmd->span_offset + 1u];
            const iui_text_span_t *s2 = &plan_dark.spans[tcmd->span_offset + 2u];
            CHECK(s0->monospace && s0->link_id == 101u && s0->underline &&
                  s0->fg_tok == IUI_TOK_ACCENT_FG && s0->bg_tok == IUI_TOK_SURFACE_TINTED && s0->bg_color.a > 0.01f,
                  "prose: clickable API chip 0 gets accent_fg + surface_tinted + underline + link_id");
            CHECK(s1->monospace && s1->link_id == 102u && s1->underline &&
                  s1->bg_tok == IUI_TOK_SURFACE_TINTED && s1->bg_color.a > 0.01f,
                  "prose: clickable API chip 1 gets link_id=102 + surface_tinted");
            CHECK(s2->monospace && s2->link_id == 0u && !s2->underline &&
                  s2->fg_tok == IUI_TOK_FG_PRIMARY && s2->bg_tok == IUI_TOK_SURFACE_ELEVATED && s2->bg_color.a > 0.01f,
                  "prose: neutral code chip 2 (`rem`) gets fg_primary + surface_elevated without underline");

            iui_rgba_t dark_bg0 = s0->bg_color;
            iui_rgba_t dark_bg2 = s2->bg_color;
            uint32_t lp_before = iui_layout_pass_count(ctx);
            iui_theme_toggle(ctx);
            iui_frame_begin(ctx);
            (void)iui_layout_solve(ctx, win);
            (void)iui_render_plan_compile(ctx, win, &plan_light, true);
            iui_frame_end(ctx);
            uint32_t lp_after = iui_layout_pass_count(ctx);
            CHECK(lp_after == lp_before, "prose: Dark->Light theme toggle resolves pill tokens with 0 layout passes");

            const iui_render_cmd_t *ltcmd = NULL;
            for (uint32_t i = 0u; i < plan_light.cmd_count; i++) {
                if (plan_light.cmds[i].kind == IUI_CMD_TEXT && iui_node_eq(plan_light.cmds[i].node, pn)) {
                    ltcmd = &plan_light.cmds[i];
                    break;
                }
            }
            CHECK(ltcmd && ltcmd->span_count == 3u &&
                  !iui_rgba_eq(plan_light.spans[ltcmd->span_offset + 0u].bg_color, dark_bg0) &&
                  !iui_rgba_eq(plan_light.spans[ltcmd->span_offset + 2u].bg_color, dark_bg2),
                  "prose: span bg_color resolves atomically to Light theme tokens");
        }

        iui_render_plan_free(&plan_dark);
        iui_render_plan_free(&plan_light);
        iui_ctx_destroy(ctx);
    }

    /* 2. Unweighted measurer weight-scaling guard & explicit iui_layout_set_measurer_w */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_layout_set_measurer(ctx, unweighted_stub_measurer, NULL);
        iui_win_t  win = iui_win_create(ctx, "Measurer Test", 800.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t h1 = IUI_NODE_NULL, body = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .align_x = IUI_START }) {
                h1   = IUI_TEXT("Hardware-First UI", &(iui_text_t){ .role = IUI_TYPE_H1 });
                body = IUI_TEXT("Hardware-First UI", &(iui_text_t){ .role = IUI_TYPE_BODY });
            }
        }
        iui_layout_solve(ctx, win);
        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        float expected_unweighted_h1 = 17.0f * tok->fs_h1 * 0.55f;
        float measured_h1 = iui_node_rect(ctx, h1).w;
        float measured_body = iui_node_rect(ctx, body).w;
        CHECK(measured_h1 > expected_unweighted_h1 * 1.05f && measured_body > 0.0f,
              "measurer: legacy unweighted measurer applies bold heading width scaling automatically");

        g_seen_weighted_mask = 0u;
        iui_layout_set_measurer_w(ctx, weighted_stub_measurer, NULL);
        iui_layout_solve(ctx, win);
        CHECK((g_seen_weighted_mask & (1u << 3u)) != 0u && (g_seen_weighted_mask & (1u << 0u)) != 0u,
              "measurer: iui_layout_set_measurer_w invalidates caches & delivers exact weights (3=H1, 0=BODY)");

        iui_ctx_destroy(ctx);
    }

    /* 3. Pin #5 Regression (core pure-C11): wide-mono 3-line wrapped prose clicks all 6 links incl. line 3 iui_set() */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_layout_set_measurer_w(ctx, wide_mono_measurer, NULL);
        iui_win_t win = iui_win_create(ctx, "Pin5 Core", 620.0f, 300.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        pin5_core_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        iui_node_t pn = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .w = iui_pct(100.0f) }) {
                pn = IUI_PROSE(&(iui_prose_t){
                    .text = "Inside `on_mount()`, allocate your app state with `iui_scope_alloc()`, create typed signals like `iui_tsig_i32()` and `iui_tsig_f32()`, and build your widgets inside `IUI_MOUNT`. Those nodes stay alive in memory; later clicks only write to signals via `iui_set()`.",
                    .resolve_link  = pin5_core_resolve,
                    .on_link_click = pin5_core_click,
                    .ud            = &ud,
                });
            }
        }
        iui_layout_solve(ctx, win);
        iui_rect_t pr = iui_node_rect(ctx, pn);
        float fpx = iui_ctx_tokens(ctx)->fs_body;
        float line_h = ceilf(fpx * 1.38f);
        CHECK(pr.h >= line_h * 3.0f - 1.0f, "pin5-core: spanned mono layout reserves >= 3 lines");

        /* Scan every line horizontally in 4px steps, clicking whenever hover cursor becomes POINTER */
        uint64_t ts = 10u;
        uint32_t lines_n = (uint32_t)ceilf(pr.h / line_h);
        for (uint32_t li = 0u; li < lines_n; li++) {
            float py = pr.y + ((float)li + 0.5f) * line_h;
            bool in_link = false;
            for (float px = pr.x + 2.0f; px < pr.x + pr.w - 2.0f; px += 4.0f) {
                iui_input_pointer_move(ctx, win, px, py, ts);
                bool is_ptr = (iui_effective_cursor(ctx) == IUI_CURSOR_POINTER);
                if (is_ptr && !in_link) {
                    iui_input_pointer_down(ctx, win, px + 6.0f, py, 0u, ts + 2u);
                    iui_input_pointer_up(ctx, win, px + 6.0f, py, 0u, ts + 4u);
                    ts += 20u;
                }
                in_link = is_ptr;
            }
        }
        for (uint32_t lid = 1u; lid <= 6u; lid++) {
            CHECK(ud.hits[lid] >= 1u,
                  "pin5-core: hover+click scan hits every inline API link across lines 1..3 (incl. line 3 iui_set())");
        }
        iui_ctx_destroy(ctx);
    }

    /* 4. Pin #7 Regression (core pure-C11): spanned monospace paragraph wraps accurately taller than
     *    proportional-only text (incl. multi-word `bool replaying_history`) AND iui_audit_window()
     *    mechanically flags IUI_AUDIT_TEXT_OVERFLOW if forced into the shorter proportional-only height! */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_layout_set_measurer_w(ctx, wide_mono_measurer, NULL);
        iui_win_t win = iui_win_create(ctx, "Pin7 Spanned Audit", 500.0f, 400.0f, 1.0f);
        iui_node_t root = iui_win_root(ctx, win);
        iui_node_t plain_node = IUI_NODE_NULL;
        iui_node_t spanned_node = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
                plain_node = IUI_TEXT(
                    "Do not call iui_ctx_history_push() inside your on_route handler when Alt+Left replays history; guard it with bool replaying_history so back navigation never truncates forward history.",
                    &(iui_text_t){ .wrap = true });
                spanned_node = IUI_PROSE(&(iui_prose_t){
                    .text = "Do not call `iui_ctx_history_push()` inside your `on_route` handler when `Alt+Left` replays history; guard it with `bool replaying_history` so back navigation never truncates forward history.",
                });
            }
        }
        iui_layout_solve(ctx, win);
        iui_rect_t r_plain   = iui_node_rect(ctx, plain_node);
        iui_rect_t r_spanned = iui_node_rect(ctx, spanned_node);
        float line_h = ceilf(iui_ctx_tokens(ctx)->fs_body * 1.38f);
        CHECK(r_spanned.h >= r_plain.h + line_h - 0.5f,
              "pin7-core: spanned monospace paragraph reserves >= 1 extra line over proportional-only text");

        /* Auto-sized spanned paragraph passes iui_audit_window() with 0 TEXT_OVERFLOW issues */
        iui_audit_report_t rep_ok;
        iui_audit_report_init(&rep_ok, iui_alloc_default());
        (void)iui_audit_window(ctx, win, &rep_ok);
        uint32_t text_ov_ok = 0u;
        for (uint32_t i = 0u; i < rep_ok.count; i++) {
            if (rep_ok.issues[i].code == IUI_AUDIT_TEXT_OVERFLOW) text_ov_ok++;
        }
        CHECK(text_ov_ok == 0u, "pin7-core: properly sized spanned monospace prose has 0 TEXT_OVERFLOW audit issues");
        iui_audit_report_free(&rep_ok);

        /* Forcing the spanned paragraph into the old proportional-only height MUST trigger TEXT_OVERFLOW */
        iui_layout_in_t li = *iui_node_get_layout(ctx, spanned_node);
        li.height = iui_px(r_plain.h);
        iui_node_set_layout(ctx, spanned_node, &li);
        iui_layout_solve(ctx, win);

        iui_audit_report_t rep_bad;
        iui_audit_report_init(&rep_bad, iui_alloc_default());
        (void)iui_audit_window(ctx, win, &rep_bad);
        bool caught_text_overflow = false;
        for (uint32_t i = 0u; i < rep_bad.count; i++) {
            if (rep_bad.issues[i].code == IUI_AUDIT_TEXT_OVERFLOW &&
                iui_node_eq(rep_bad.issues[i].node, spanned_node)) {
                caught_text_overflow = true;
            }
        }
        CHECK(caught_text_overflow,
              "pin7-core: iui_audit_window() mechanically catches IUI_AUDIT_TEXT_OVERFLOW on under-sized spanned mono prose");
        iui_audit_report_free(&rep_bad);
        iui_ctx_destroy(ctx);
    }
}

static void test_scroll_x_min_w_measure_height(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "ScrollXMinW", 360.0f, 600.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t scroller  = IUI_NODE_NULL;
    iui_node_t child_box = IUI_NODE_NULL;
    iui_node_t wrapped   = IUI_NODE_NULL;

    /* 6 x 23-char words: at 14px default measurer (adv=7.84px, line_h=20px):
     * - at 360px: 2 words = 368.5px > 360px -> 1 word/line = 6 lines (120px)
     * - at 588px (42rem): 3 words = 556.6px <= 588px -> 3 words/line = 2 lines (40px) */
    const char *sample =
        "scroll_layout_container scroll_layout_container scroll_layout_container "
        "scroll_layout_container scroll_layout_container scroll_layout_container";

    IUI_MOUNT(ctx, root) {
        IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f) }) {
            scroller = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .scroll_x = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            });
            IUI_INTO(scroller) {
                child_box = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .min_w = iui_rem(42.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                });
                IUI_INTO(child_box) {
                    wrapped = IUI_TEXT(sample, &(iui_text_t){
                        .role   = IUI_TYPE_BODY,
                        .fg_tok = IUI_TOK_FG_PRIMARY,
                        .wrap   = true,
                    });
                }
            }
        }
    }

    iui_layout_solve(ctx, win);
    float line_h = ceilf(iui_ctx_tokens(ctx)->fs_body * 1.38f);
    iui_rect_t cr = iui_node_rect(ctx, child_box);
    iui_rect_t tr = iui_node_rect(ctx, wrapped);

    CHECK(cr.w >= 587.5f,
          "scroll_x_min_w: child box expands to min_w (42rem = 588px) inside 360px scroll_x parent");
    CHECK(tr.h <= line_h * 3.0f + 1.0f,
          "scroll_x_min_w: wrapped text inside min_w child wraps for 588px width (<= 3 lines)");
    CHECK(cr.h <= line_h * 3.0f + 1.0f,
          "scroll_x_min_w: solved child box height reflects 588px placed width (<= 3 lines, not 6+ lines)");

    iui_ctx_destroy(ctx);
}

static void touch_btn_click_cb(iui_ev_t *ev, void *ud) {
    (void)ev;
    int *clicks = (int *)ud;
    (*clicks)++;
}

static void test_touch_scroll_and_momentum(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "TouchMomentum", 400.0f, 360.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    int clicks = 0;
    iui_node_t fixed_btn = IUI_NODE_NULL;
    iui_node_t scroller  = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f), .h = iui_pct(100.0f) }) {
            fixed_btn = IUI_BUTTON(&(iui_btn_t){
                .label    = "Tap Target",
                .variant  = IUI_BTN_SOLID,
                .on_click = touch_btn_click_cb,
                .ud       = &clicks,
            });
            scroller = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                            .scroll_x = true, .scroll_y = true, .clip_overflow = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            });
            IUI_INTO(scroller) {
                iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_px(1200.0f), .h = iui_px(3000.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                });
            }
        }
    }
    iui_layout_solve(ctx, win);

    iui_rect_t sr = iui_node_rect(ctx, scroller);
    iui_rect_t br = iui_node_rect(ctx, fixed_btn);
    float sx = sr.x + sr.w * 0.5f;
    float sy = sr.y + sr.h * 0.75f;
    float bx = br.x + br.w * 0.5f;
    float by = br.y + br.h * 0.5f;

    /* 1. 1:1 direct touch drag (120px drag -> exact 120px scroll_y, zero smooth-scroll lag, 0 layout passes) */
    uint64_t lp_before = iui_layout_stats(ctx).layout_pass_count;
    iui_input_touch_down(ctx, win, 1, sx, sy, 100u);
    /* Secondary touch id=99 must be ignored cleanly while id=1 is active */
    iui_input_touch_down(ctx, win, 99, bx, by, 105u);
    iui_input_touch_up(ctx, win, 99, bx, by, 110u);
    CHECK(clicks == 0, "touch: secondary touch ignored while primary touch active");

    iui_input_touch_move(ctx, win, 1, sx, sy - 4.0f, 116u); /* < 8px slop */
    CHECK(fabsf(iui_node_get_rect_out(ctx, scroller)->scroll_y) < 0.01f,
          "touch: sub-8px drift does not initiate scroll");
    iui_input_touch_move(ctx, win, 1, sx, sy - 20.0f, 132u);
    iui_input_touch_move(ctx, win, 1, sx, sy - 70.0f, 148u);
    iui_input_touch_move(ctx, win, 1, sx, sy - 120.0f, 164u);
    /* Hold still for >80ms before release so no fling momentum fires */
    iui_input_touch_up(ctx, win, 1, sx, sy - 120.0f, 300u);

    const iui_layout_out_t *slo = iui_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_y - 120.0f) < 0.5f && !slo->scroll_anim_active,
          "touch: 120px direct touch drag moves scroll_y 1:1 with zero smooth-scroll lag");
    CHECK(!iui_anim_tick(ctx, 1.0f / 60.0f),
          "touch: stationary release after drag does not arm momentum");
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp_before,
          "touch: 1:1 touch scroll causes 0 layout passes");

    /* 2. Fast touch flick launches inertial momentum, glides across frames, and settles to idle */
    iui_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    iui_input_touch_down(ctx, win, 2, sx, sy, 1000u);
    iui_input_touch_move(ctx, win, 2, sx, sy - 30.0f, 1016u);
    iui_input_touch_move(ctx, win, 2, sx, sy - 65.0f, 1032u);
    iui_input_touch_move(ctx, win, 2, sx, sy - 105.0f, 1048u);
    iui_input_touch_up(ctx, win, 2, sx, sy - 105.0f, 1052u);

    float y_release = iui_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(fabsf(y_release - 105.0f) < 0.5f, "touch: fast flick direct drag reaches 105px at release");
    bool tick1 = iui_anim_tick(ctx, 1.0f / 60.0f);
    float y_after_1 = iui_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(tick1 && y_after_1 > y_release + 10.0f,
          "touch: fast flick launches inertial momentum and advances scroll_y on tick 1");

    int mom_frames = 1;
    while (mom_frames < 300 && iui_anim_tick(ctx, 1.0f / 60.0f)) {
        mom_frames++;
    }
    float y_settled = iui_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(mom_frames >= 15 && mom_frames < 300 && y_settled > y_release + 250.0f,
          "touch: inertial momentum glides smoothly across multiple frames and settles");
    CHECK(!iui_anim_tick(ctx, 1.0f / 60.0f),
          "touch: settled momentum returns false on subsequent iui_anim_tick (0% idle CPU)");

    /* 3. Tap-to-stop: tapping a button during active momentum stops glide WITHOUT firing IUI_EV_CLICK */
    iui_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    iui_input_touch_down(ctx, win, 3, sx, sy, 2000u);
    iui_input_touch_move(ctx, win, 3, sx, sy - 40.0f, 2016u);
    iui_input_touch_move(ctx, win, 3, sx, sy - 90.0f, 2032u);
    iui_input_touch_up(ctx, win, 3, sx, sy - 90.0f, 2036u);
    CHECK(iui_anim_tick(ctx, 1.0f / 60.0f), "touch: momentum active before tap-to-stop");

    iui_input_touch_down(ctx, win, 4, bx, by, 2060u);
    iui_input_touch_up(ctx, win, 4, bx + 1.0f, by + 1.0f, 2090u);
    CHECK(!iui_anim_tick(ctx, 1.0f / 60.0f), "touch: tap-to-stop cancels active momentum immediately");
    CHECK(clicks == 0, "touch: tap-to-stop suppresses IUI_EV_CLICK on underlying button");

    /* 4. Clean tap (< 8px drift) once stationary fires IUI_EV_CLICK */
    iui_input_touch_down(ctx, win, 5, bx, by, 2200u);
    iui_input_touch_move(ctx, win, 5, bx + 3.0f, by + 2.0f, 2220u);
    iui_input_touch_up(ctx, win, 5, bx + 3.0f, by + 2.0f, 2240u);
    CHECK(clicks == 1, "touch: clean tap (< 8px drift) fires IUI_EV_CLICK");

    /* 5. Primary-axis lock suppresses tiny horizontal jitter during vertical swipe (and vice versa) */
    iui_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    iui_input_touch_down(ctx, win, 6, sx, sy, 3000u);
    iui_input_touch_move(ctx, win, 6, sx + 4.0f, sy - 16.0f, 3016u);  /* |dy|=16 > |dx|*1.5 -> vertical lock */
    iui_input_touch_move(ctx, win, 6, sx + 18.0f, sy - 60.0f, 3032u);
    iui_input_touch_move(ctx, win, 6, sx + 30.0f, sy - 100.0f, 3048u);
    iui_input_touch_up(ctx, win, 6, sx + 30.0f, sy - 100.0f, 3200u);
    slo = iui_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_y - 100.0f) < 0.5f && fabsf(slo->scroll_x) < 0.01f,
          "touch: vertical axis lock moves scroll_y=100px while suppressing horizontal jitter");

    iui_input_touch_down(ctx, win, 7, sx, sy, 3300u);
    iui_input_touch_move(ctx, win, 7, sx - 20.0f, sy + 4.0f, 3316u);  /* |dx|=20 > |dy|*1.5 -> horizontal lock */
    iui_input_touch_move(ctx, win, 7, sx - 80.0f, sy + 20.0f, 3332u);
    iui_input_touch_up(ctx, win, 7, sx - 80.0f, sy + 20.0f, 3500u);
    slo = iui_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_x - 80.0f) < 0.5f && fabsf(slo->scroll_y - 100.0f) < 0.5f,
          "touch: horizontal axis lock moves scroll_x=80px while suppressing vertical jitter");

    /* 6. touch_cancel aborts tap and cancels momentum cleanly */
    iui_input_touch_down(ctx, win, 8, bx, by, 4000u);
    iui_input_touch_cancel(ctx, win, 8, 4020u);
    CHECK(clicks == 1, "touch: touch_cancel does not dispatch IUI_EV_CLICK");

    /* 7. calm_motion disables inertial momentum */
    iui_set_calm_motion(ctx, true);
    iui_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    iui_input_touch_down(ctx, win, 9, sx, sy, 5000u);
    iui_input_touch_move(ctx, win, 9, sx, sy - 40.0f, 5016u);
    iui_input_touch_move(ctx, win, 9, sx, sy - 90.0f, 5032u);
    iui_input_touch_up(ctx, win, 9, sx, sy - 90.0f, 5036u);
    CHECK(!iui_anim_tick(ctx, 1.0f / 60.0f), "touch: calm_motion suppresses inertial momentum launch");

    iui_ctx_destroy(ctx);
}

static void test_opacity_visibility_a11y_sync(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win  = iui_win_create(ctx, "OpacityA11y", 640.0f, 480.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t box = iui_node_create(ctx, IUI_NODE_BOX);
    iui_node_append(ctx, root, box);
    iui_node_set_opacity(ctx, box, 0.0f);
    iui_layout_solve(ctx, win);

    iui_a11y_change_t chgs[16];
    while (iui_a11y_drain_changes(ctx, chgs, 16u) > 0u) {}

    /* Crossing invisible (<=0.01) -> visible (>0.01) pushes a single a11y update with 0 layout passes */
    uint64_t lp0 = iui_layout_stats(ctx).layout_pass_count;
    iui_node_set_opacity(ctx, box, 0.15f);
    uint32_t n1 = iui_a11y_drain_changes(ctx, chgs, 16u);
    CHECK(n1 == 1u && chgs[0].kind == IUI_A11Y_CHG_UPDATED && iui_node_eq(chgs[0].node, box),
          "opacity-a11y: crossing 0 -> 0.15 emits IUI_A11Y_CHG_UPDATED");

    /* Normal fade progression (0.15 -> 0.60 -> 1.0) emits zero extra a11y churn */
    iui_node_set_opacity(ctx, box, 0.60f);
    iui_node_set_opacity(ctx, box, 1.0f);
    CHECK(iui_a11y_drain_changes(ctx, chgs, 16u) == 0u,
          "opacity-a11y: visible-to-visible fade emits 0 a11y events");

    /* Crossing back visible -> invisible emits IUI_A11Y_CHG_UPDATED */
    iui_node_set_opacity(ctx, box, 0.0f);
    uint32_t n2 = iui_a11y_drain_changes(ctx, chgs, 16u);
    CHECK(n2 == 1u && chgs[0].kind == IUI_A11Y_CHG_UPDATED,
          "opacity-a11y: crossing 1.0 -> 0.0 emits IUI_A11Y_CHG_UPDATED");

    iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp0,
          "opacity-a11y: paint-only opacity transitions keep layout_passes_delta == 0");

    iui_ctx_destroy(ctx);
}

static void test_shader_dynamic_resolution_scaling(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win  = iui_win_create(ctx, "DRS", 800.0f, 600.0f, 1.0f);
    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());
    iui_layout_solve(ctx, win);

    CHECK(fabsf(iui_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: default render scale is 1.0");
    CHECK(!iui_shader_dynamic_scale_can_step_down(ctx),
          "drs: cannot step down when disabled");

    iui_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
    CHECK(iui_shader_dynamic_scale_can_step_down(ctx),
          "drs: can step down when enabled above min_scale");

    /* Ignore true suspend/background stall spikes > 1000ms */
    for (int i = 0; i < 12; i++) iui_ctx_report_frame_ms(ctx, 1500.0f);
    CHECK(fabsf(iui_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: ignores suspend/stall spikes > 1000ms");

    /* Genuine severe slow frames (300ms, clamped to 250ms) fast-converge in 3 frames (-0.30 max drop) */
    uint64_t lp0 = iui_layout_stats(ctx).layout_pass_count;
    for (int i = 0; i < 3; i++) iui_ctx_report_frame_ms(ctx, 300.0f);
    float s_sev = iui_shader_render_scale(ctx);
    CHECK(fabsf(s_sev - 0.70f) < 0.001f,
          "drs: severe 300ms frames fast-converge after 3 frames (1.00 -> 0.70)");

    /* Reset to 1.0 and verify moderate slow frames (25ms / 40 FPS) step down smoothly after 6 frames */
    iui_shader_set_render_scale(ctx, 1.0f);
    for (int i = 0; i < 6; i++) iui_ctx_report_frame_ms(ctx, 25.0f);
    float s1 = iui_shader_render_scale(ctx);
    CHECK(s1 <= 0.85f && s1 >= 0.75f,
          "drs: moderate slow frames step down cleanly after 6 frames (~0.80)");

    /* Continued slow frames step down further to min_scale=0.50 */
    for (int i = 0; i < 24; i++) iui_ctx_report_frame_ms(ctx, 38.5f);
    float s2 = iui_shader_render_scale(ctx);
    CHECK(fabsf(s2 - 0.50f) < 0.001f,
          "drs: clamps cleanly at configured min_scale (0.50)");
    CHECK(!iui_shader_dynamic_scale_can_step_down(ctx),
          "drs: reports cannot step down once at min_scale so GPU watchdog can engage");

    /* Propagated cleanly into compiled render plan */
    CHECK(iui_render_plan_compile(ctx, win, &plan, true),
          "drs: render plan compiles");
    CHECK(fabsf(plan.shader_render_scale - 0.50f) < 0.001f,
          "drs: render plan carries current shader_render_scale");

    /* Deadband (~16.6ms) holds scale rock-steady without hunting */
    for (int i = 0; i < 100; i++) iui_ctx_report_frame_ms(ctx, 16.6f);
    CHECK(fabsf(iui_shader_render_scale(ctx) - 0.50f) < 0.001f,
          "drs: deadband (16.6ms) holds scale steady with zero oscillation");

    /* Sustained fast frames (8.0ms) step back up to 1.0 */
    for (int i = 0; i < 600; i++) iui_ctx_report_frame_ms(ctx, 8.0f);
    CHECK(fabsf(iui_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: sustained fast frames recover cleanly back to 1.0");

    /* Manual scale override + disabling DRS restores 1.0 */
    iui_shader_set_render_scale(ctx, 0.70f);
    CHECK(fabsf(iui_shader_render_scale(ctx) - 0.70f) < 0.001f,
          "drs: manual render scale sets exact value");
    iui_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
    CHECK(fabsf(iui_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: disabling DRS restores 1.0");

    iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == lp0,
          "drs: all scale transitions are paint-only (layout_passes_delta == 0)");

    iui_render_plan_free(&plan);
    iui_ctx_destroy(ctx);
}

int main(void) {
    test_scene_generational_soa();
    test_signals_memos_scopes_context();
    test_control_flow_and_virtual_list();
    test_layout_engine();
    test_events_affine_focus_dnd();
    test_theme_anim_async_a11y_render_plan();
    test_reg_scope_dispose_no_uaf();
    test_reg_scope_dispose_reparented_nodes();
    test_reg_large_fanout_and_timers();
    test_reg_grid_minmax_fr_no_overflow();
    test_reg_virtual_list_reorder_dirty();
    test_m6_ruthless_overflow_auditor_and_scope_listeners();
    test_m9_core_dx_ergonomics();
    test_reg_live_font_zoom_layout_cache();
    test_m12_hot_cold_reserve_and_recycling();
    test_focus_architecture_overhaul();
    test_custom_shader_canvas_and_frame_pacing();
    test_declarative_breakpoints_and_scopes();
    test_systems_hardening_regressions();
    test_round4_audit_blind_spots_and_font_ceiling();
    test_portal_root_flag_and_anchored_containment();
    test_reg_dpi_change_invalidates_text_cache();
    test_m12c_route_history_and_nav_events();
    test_m12c_gpu_capability_tiering();
    test_lane_a_p0_stability_and_perf();
    test_prose_chips_and_weighted_measurer();
    test_scroll_x_min_w_measure_height();
    test_touch_scroll_and_momentum();
    test_opacity_visibility_a11y_sync();
    test_shader_dynamic_resolution_scaling();

    printf("test_m1_core: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
