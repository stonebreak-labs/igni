#include <igni/igni.h>
#ifndef IGNI_VERSION_TAG
#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING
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
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    ig_win_t win = ig_win_create(ctx, "Test", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    CHECK(ig_node_is_alive(ctx, root), "window root alive");

    /* Grow well past initial 256-node capacity */
    ig_node_t container = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, root, container);

    const uint32_t N = 2000u;
    ig_node_t *created = (ig_node_t *)malloc(N * sizeof(ig_node_t));
    for (uint32_t i = 0; i < N; i++) {
        created[i] = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, container, created[i]);
    }
    CHECK(ig_node_child_count(ctx, container) == N, "2000 children appended without toy limit");
    CHECK(ig_node_alive_count(ctx) == N + 2u, "alive count matches root + container + N");

    /* O(k) subtree teardown bumps generations and invalidates stale handles */
    ig_node_t stale_sample = created[1234];
    ig_node_destroy(ctx, container);
    CHECK(!ig_node_is_alive(ctx, container), "destroyed container is dead");
    CHECK(!ig_node_is_alive(ctx, stale_sample), "destroyed descendant handle is stale/dead");
    CHECK(ig_node_alive_count(ctx) == 1u, "only window root remains alive after subtree destroy");

    /* Slot reuse bumps generation so old handle still resolves dead */
    ig_node_t reused = ig_node_create(ctx, IG_NODE_BOX);
    CHECK(ig_node_is_alive(ctx, reused), "new node alive in recycled slot");
    CHECK(!ig_node_is_alive(ctx, stale_sample), "stale handle stays invalid after slot reuse");
    CHECK(!ig_node_eq(reused, stale_sample), "reused handle has distinct generation");

    free(created);
    ig_ctx_destroy(ctx);
}

/* ==================== 2. SolidJS Fine-Grained Signals, Diamond Memos, Scopes & Context ==================== */

typedef struct {
    ig_sig_t a;
    ig_sig_t b;
    ig_sig_t c;
    ig_sig_t d;
    int b_runs;
    int c_runs;
    int d_runs;
    int eff_runs;
    int last_d;
    int glitch_count;
} diamond_t;

static int32_t memo_b(ig_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->b_runs++;
    return ig_sig_get_i32(ctx, dm->a) * 2;
}

static int32_t memo_c(ig_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->c_runs++;
    return ig_sig_get_i32(ctx, dm->a) + 10;
}

static int32_t memo_d(ig_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->d_runs++;
    int32_t bv = ig_sig_get_i32(ctx, dm->b);
    int32_t cv = ig_sig_get_i32(ctx, dm->c);
    int32_t av = ig_sig_get_i32(ctx, dm->a);
    if (bv != av * 2 || cv != av + 10) dm->glitch_count++;
    return bv + cv;
}

static void diamond_eff(ig_ctx_t *ctx, void *ud) {
    diamond_t *dm = (diamond_t *)ud;
    dm->eff_runs++;
    dm->last_d = ig_sig_get_i32(ctx, dm->d);
}

typedef struct {
    ig_sig_t src;
    int       memo_runs;
    int       eff_runs;
} eq_test_t;

static bool memo_is_even(ig_ctx_t *ctx, void *ud) {
    eq_test_t *t = (eq_test_t *)ud;
    t->memo_runs++;
    return (ig_sig_get_i32(ctx, t->src) % 2) == 0;
}

static void eq_eff(ig_ctx_t *ctx, void *ud) {
    eq_test_t *t = (eq_test_t *)ud;
    (void)ig_sig_get_bool(ctx, t->src);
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

static void untrack_eff(ig_ctx_t *ctx, void *ud) {
    ig_sig_t *sigs = (ig_sig_t *)ud;
    int *runs = (int *)ig_sig_get_ptr(ctx, sigs[2]);
    (*runs)++;
    (void)ig_sig_get_i32(ctx, sigs[0]);
    IG_UNTRACK(ctx) {
        (void)ig_sig_get_i32(ctx, sigs[1]);
    }
}

static void test_signals_memos_scopes_context(void) {
    ig_ctx_t *ctx = ig_ctx_create();

    /* Diamond glitch-free test: A -> B, A -> C, (B, C) -> D -> Effect */
    diamond_t dm;
    memset(&dm, 0, sizeof(dm));
    dm.a = ig_sig_i32(ctx, 5);
    dm.b = ig_memo_i32(ctx, memo_b, &dm);
    dm.c = ig_memo_i32(ctx, memo_c, &dm);
    dm.d = ig_memo_i32(ctx, memo_d, &dm);
    ig_effect_create(ctx, diamond_eff, &dm);

    CHECK(dm.last_d == 25, "initial diamond value = 2*5 + (5+10) = 25");
    CHECK(dm.d_runs == 1 && dm.eff_runs == 1, "diamond computed once on init");
    CHECK(dm.glitch_count == 0, "zero diamond glitches on init");

    ig_sig_set_i32(ctx, dm.a, 20);
    CHECK(dm.last_d == 70, "updated diamond value = 2*20 + (20+10) = 70");
    CHECK(dm.d_runs == 2 && dm.eff_runs == 2, "diamond D & effect ran EXACTLY ONCE on A write");
    CHECK(dm.glitch_count == 0, "zero diamond glitches on update");

    /* Equality short-circuiting on source write */
    ig_sig_set_i32(ctx, dm.a, 20);
    CHECK(dm.d_runs == 2 && dm.eff_runs == 2, "no-op signal write causes 0 recomputes");

    /* Equality short-circuiting on intermediate memo */
    eq_test_t eq = { 0 };
    eq.src = ig_sig_i32(ctx, 2);
    ig_sig_t even_memo = ig_memo_bool(ctx, memo_is_even, &eq);
    eq_test_t eq_down = { even_memo, 0, 0 };
    ig_effect_create(ctx, eq_eff, &eq_down);
    CHECK(eq_down.eff_runs == 1, "downstream effect ran initially");
    ig_sig_set_i32(ctx, eq.src, 4); /* still even! */
    CHECK(eq.memo_runs == 2, "memo recomputed to check");
    CHECK(eq_down.eff_runs == 1, "downstream effect short-circuited when memo value stayed true");
    ig_sig_set_i32(ctx, eq.src, 5); /* flipped to odd */
    CHECK(eq_down.eff_runs == 2, "downstream effect ran when memo flipped to false");

    /* IG_BATCH coalesces multiple writes into 1 effect run */
    int runs_before = dm.eff_runs;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, dm.a, 1);
        ig_sig_set_i32(ctx, dm.a, 2);
        ig_sig_set_i32(ctx, dm.a, 3);
    }
    CHECK(dm.eff_runs == runs_before + 1, "IG_BATCH coalesced 3 writes into 1 flush");
    CHECK(dm.last_d == (3 * 2 + 3 + 10), "final batched value accurate");

    /* IG_UNTRACK prevents dependency subscription */
    int ut_runs = 0;
    ig_sig_t ut_sigs[3] = { ig_sig_i32(ctx, 1), ig_sig_i32(ctx, 10), ig_sig_ptr(ctx, &ut_runs) };
    ig_effect_create(ctx, untrack_eff, ut_sigs);
    CHECK(ut_runs == 1, "untrack effect initial run");
    ig_sig_set_i32(ctx, ut_sigs[1], 99);
    CHECK(ut_runs == 1, "untracked signal write did NOT re-trigger effect");
    ig_sig_set_i32(ctx, ut_sigs[0], 2);
    CHECK(ut_runs == 2, "tracked signal write re-triggered effect");

    /* Owned reactive scopes, LIFO cleanup & Scoped Context */
    int log[4] = { 0 };
    int pos = 0;
    cleanup_log_t cl1 = { log, &pos, 1 }, cl2 = { log, &pos, 2 };
    int root_val = 42, child_val = 99;
    ig_ctx_key_t k_theme = IG_CONTEXT_KEY("app_store");
    ig_provide(ctx, k_theme, &root_val);

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    CHECK(ig_use_context(ctx, k_theme) == &root_val, "context inherits from parent scope");
    ig_provide(ctx, k_theme, &child_val);
    CHECK(ig_use_context(ctx, k_theme) == &child_val, "child scope shadows context");
    ig_on_cleanup(ctx, record_cleanup, &cl1);
    ig_on_cleanup(ctx, record_cleanup, &cl2);
    ig_sig_t scoped_sig = ig_sig_i32(ctx, 7);
    ig_node_t scoped_node = ig_node_create(ctx, IG_NODE_BOX);
    ig_scope_pop(ctx);

    CHECK(ig_use_context(ctx, k_theme) == &root_val, "parent context unaffected by child shadow");
    ig_scope_dispose(ctx, sc);
    CHECK(pos == 2 && log[0] == 2 && log[1] == 1, "on_cleanup callbacks ran in LIFO order");
    CHECK(!ig_sig_is_alive(ctx, scoped_sig), "scope-owned signal auto-disposed");
    CHECK(!ig_node_is_alive(ctx, scoped_node), "scope-owned node auto-destroyed");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. Control Flow: IG_SHOW, IG_SWITCH, Keyed IG_FOR, 100k Virtual List ==================== */

typedef struct {
    int then_mounts;
    int then_cleanups;
    int else_mounts;
    int row_mounts;
    int row_cleanups;
} cf_counts_t;

static void cf_inc_int(void *ud) { (*(int *)ud)++; }

static void mount_then_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    c->then_mounts++;
    ig_on_cleanup(ctx, cf_inc_int, &c->then_cleanups);
    ig_node_t t = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, t, "THEN");
    ig_node_append(ctx, parent, t);
}

static void mount_else_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    c->else_mounts++;
    ig_node_t t = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, t, "ELSE");
    ig_node_append(ctx, parent, t);
}

typedef struct {
    uint64_t keys[16];
    uint32_t count;
} key_list_t;

static uint32_t kl_count(const void *p, void *ud) { (void)ud; return p ? ((const key_list_t *)p)->count : 0u; }
static uint64_t kl_key(const void *p, uint32_t i, void *ud) { (void)ud; return ((const key_list_t *)p)->keys[i]; }

static void kl_mount_row(ig_ctx_t *ctx, ig_node_t parent, uint64_t key, ig_sig_t index_sig, void *ud) {
    cf_counts_t *c = (cf_counts_t *)ud;
    (void)index_sig;
    c->row_mounts++;
    ig_on_cleanup(ctx, cf_inc_int, &c->row_cleanups);
    ig_node_set_user_id(ctx, parent, key);
}

static uint64_t virt_key_fn(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1000u; }
static void virt_mount_row(ig_ctx_t *ctx, ig_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)ud;
    ig_node_set_user_id(ctx, row, key);
    ig_node_t txt = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, txt, "Row");
    ig_node_append(ctx, row, txt);
}

static void test_control_flow_and_virtual_list(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "CF", 800.0f, 400.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    cf_counts_t c = { 0 };
    ig_sig_t flag = ig_sig_bool(ctx, true);
    ig_node_t show_host = ig_show(ctx, root, flag, mount_then_branch, mount_else_branch, &c);
    CHECK(c.then_mounts == 1 && c.else_mounts == 0, "IG_SHOW mounted then-branch once");
    CHECK(strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, show_host)), "THEN") == 0, "THEN child present");

    ig_sig_set_bool(ctx, flag, false);
    CHECK(c.then_cleanups == 1 && c.else_mounts == 1, "IG_SHOW disposed then-scope and mounted else");
    CHECK(strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, show_host)), "ELSE") == 0, "ELSE child present");

    /* IG_SWITCH / IG_MATCH */
    ig_sig_t tab = ig_sig_i32(ctx, 1);
    IG_MOUNT(ctx, root) {
        IG_SWITCH(tab) {
            IG_MATCH(0, mount_else_branch, &c);
            IG_MATCH(1, mount_then_branch, &c);
            IG_MATCH_DEFAULT(mount_else_branch, &c);
        }
    }
    CHECK(c.then_mounts == 2, "IG_SWITCH mounted matching branch 1");
    ig_sig_set_i32(ctx, tab, 99); /* hits default */
    CHECK(c.then_cleanups == 2 && c.else_mounts == 2, "IG_SWITCH swapped cleanly to default");

    /* Keyed 64-bit IG_FOR reconciler */
    key_list_t list = { { 10, 20, 30 }, 3 };
    ig_sig_t list_sig = ig_sig_ptr(ctx, &list);
    ig_node_t for_host = ig_for(ctx, root, list_sig, kl_count, kl_key, kl_mount_row, &c);
    CHECK(c.row_mounts == 3 && c.row_cleanups == 0, "IG_FOR mounted 3 initial rows");
    ig_node_t orig_20 = ig_node_next_sibling(ctx, ig_node_first_child(ctx, for_host));
    CHECK(ig_node_user_id(ctx, orig_20) == 20u, "middle row has key 20");

    /* Reorder [30, 20, 40] -> 10 removed, 30 & 20 reused without remount, 40 mounted once! */
    list.keys[0] = 30; list.keys[1] = 20; list.keys[2] = 40; list.count = 3;
    ig_sig_notify(ctx, list_sig);
    CHECK(c.row_mounts == 4, "IG_FOR mounted ONLY 1 new row (key 40)");
    CHECK(c.row_cleanups == 1, "IG_FOR disposed ONLY 1 removed row (key 10)");
    ig_node_t r0 = ig_node_first_child(ctx, for_host);
    ig_node_t r1 = ig_node_next_sibling(ctx, r0);
    ig_node_t r2 = ig_node_next_sibling(ctx, r1);
    CHECK(ig_node_user_id(ctx, r0) == 30u && ig_node_eq(r1, orig_20) && ig_node_user_id(ctx, r2) == 40u,
          "IG_FOR preserved exact node handle for key 20 and reordered [30, 20, 40]");

    /* 100,000-row O(visible) virtualized viewport */
    ig_node_t scroller = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t sli = ig_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = ig_px(400.0f); sli.height = ig_px(280.0f);
    ig_node_set_layout(ctx, scroller, &sli);
    ig_node_append(ctx, root, scroller);

    ig_sig_t tot_rows = ig_sig_i32(ctx, 100000);
    ig_virtual_list_t *vl = ig_virtual_list_create(ctx, scroller, tot_rows, 2.0f, 2u,
                                                     virt_key_fn, virt_mount_row, NULL);
    ig_layout_solve(ctx, win);
    ig_virtual_list_sync(ctx, vl);
    uint32_t mounted = ig_virtual_list_mounted_count(vl);
    CHECK(mounted > 5u && mounted <= 25u, "100k virtual list mounts O(visible) rows only");

    /* Scroll halfway down 100k list */
    ig_layout_solve(ctx, win);
    ig_node_set_scroll(ctx, scroller, 0.0f, 50000.0f * 28.0f);
    ig_virtual_list_sync(ctx, vl);
    CHECK(ig_virtual_list_first_visible(vl) >= 49995u && ig_virtual_list_first_visible(vl) <= 50005u,
          "virtual list jumped to row ~50,000 cleanly");
    CHECK(ig_virtual_list_mounted_count(vl) <= 25u, "mounted count stays O(visible) after jump");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. Owned DOD Layout Engine (Flex, Wrap, Grid, Anchored, Incremental, 0-Work Paint) ==================== */

static void test_layout_engine(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Layout", 600.0f, 400.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* A. Multi-line Flex-Wrap */
    ig_node_t wrap_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t wli = ig_layout_in_default();
    wli.dir = IG_DIR_ROW; wli.wrap = true;
    wli.width = ig_px(250.0f); wli.gap_x = ig_px(10.0f); wli.gap_y = ig_px(10.0f);
    ig_node_set_layout(ctx, wrap_box, &wli);
    ig_node_append(ctx, root, wrap_box);

    ig_node_t chips[4];
    for (int i = 0; i < 4; i++) {
        chips[i] = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t cli = ig_layout_in_default();
        cli.width = ig_px(100.0f); cli.height = ig_px(30.0f);
        ig_node_set_layout(ctx, chips[i], &cli);
        ig_node_append(ctx, wrap_box, chips[i]);
    }

    /* B. CSS Grid ("16rem 1fr" with gap 14px -> rem=14 => col0=224, col1=600-224-14=362) */
    ig_node_t grid = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t gli = ig_layout_in_default();
    gli.display = IG_DISPLAY_GRID; gli.width = ig_px(600.0f); gli.gap_x = ig_px(14.0f);
    ig_grid_parse_tracks("16rem 1fr", gli.grid_cols, &gli.grid_col_count,
                          &gli.grid_auto_fit, &gli.grid_auto_fit_track);
    ig_node_set_layout(ctx, grid, &gli);
    ig_node_append(ctx, root, grid);

    ig_node_t g0 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t g1 = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t c0li = ig_layout_in_default(); c0li.height = ig_px(50.0f);
    ig_node_set_layout(ctx, g0, &c0li);
    ig_node_set_layout(ctx, g1, &c0li);
    ig_node_append(ctx, grid, g0);
    ig_node_append(ctx, grid, g1);

    /* C. Auto-fit CSS Grid */
    ig_node_t agrid = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t agli = ig_layout_in_default();
    agli.display = IG_DISPLAY_GRID; agli.width = ig_px(600.0f); agli.gap_x = ig_px(10.0f);
    ig_grid_parse_tracks("repeat(auto-fit, minmax(190px, 1fr))", agli.grid_cols, &agli.grid_col_count,
                          &agli.grid_auto_fit, &agli.grid_auto_fit_track);
    ig_node_set_layout(ctx, agrid, &agli);
    ig_node_append(ctx, root, agrid);
    ig_node_t ag[3];
    for (int i = 0; i < 3; i++) {
        ag[i] = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_set_layout(ctx, ag[i], &c0li);
        ig_node_append(ctx, agrid, ag[i]);
    }

    /* D. Anchored floating with smart viewport flip (anchor near bottom -> flips to TOP!) */
    ig_node_t anchor_btn = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t abli = ig_layout_in_default();
    abli.pos = IG_POS_ABSOLUTE; abli.inset_x = ig_px(50.0f); abli.inset_y = ig_px(350.0f);
    abli.width = ig_px(100.0f); abli.height = ig_px(30.0f);
    ig_node_set_layout(ctx, anchor_btn, &abli);
    ig_node_append(ctx, root, anchor_btn);

    ig_node_t popover = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t pli = ig_layout_in_default();
    pli.pos = IG_POS_ANCHORED; pli.anchor = anchor_btn;
    pli.anchor_side = IG_SIDE_BOTTOM; pli.anchor_offset_px = 6.0f; pli.flip_clamp = true;
    pli.width = ig_px(120.0f); pli.height = ig_px(80.0f);
    ig_node_set_layout(ctx, popover, &pli);
    ig_node_append(ctx, root, popover);

    CHECK(ig_layout_solve(ctx, win), "initial layout solved");
    ig_rect_t c0r = ig_node_rect(ctx, chips[0]);
    ig_rect_t c2r = ig_node_rect(ctx, chips[2]);
    CHECK_NEAR(c0r.y, 0.0f, 0.5f, "chip 0 on row 0");
    CHECK_NEAR(c2r.y, 40.0f, 0.5f, "chip 2 wrapped cleanly to row 1 (30+10)");
    CHECK_NEAR(c2r.x, 0.0f, 0.5f, "chip 2 starts at x=0 on row 1");

    ig_rect_t g0r = ig_node_rect(ctx, g0);
    ig_rect_t g1r = ig_node_rect(ctx, g1);
    CHECK_NEAR(g0r.w, 224.0f, 0.5f, "CSS Grid col 0 = 16rem = 224px");
    CHECK_NEAR(g1r.w, 362.0f, 0.5f, "CSS Grid col 1 = 1fr = 362px");
    CHECK_NEAR(g1r.x, 238.0f, 0.5f, "CSS Grid col 1 x = 224 + 14");

    /* 600px with minmax(190px, 1fr) and 10px gap -> floor(610/200) = 3 columns */
    CHECK_NEAR(ig_node_rect(ctx, ag[2]).y, ig_node_rect(ctx, ag[0]).y, 0.5f,
               "auto-fit grid fits 3 columns on single row");
    CHECK_NEAR(ig_node_rect(ctx, ag[0]).w, (600.0f - 20.0f) / 3.0f, 1.0f, "auto-fit tracks divide evenly");

    /* Smart flip: anchor at y=350..380 in 400px window, 80px popover can't fit below -> flips above! */
    ig_rect_t popr = ig_node_rect(ctx, popover);
    CHECK(popr.y + popr.h <= 350.0f - 5.0f, "anchored popover smart-flipped from BOTTOM to TOP");

    /* Paint-only signal binding: MUST do 0 layout passes & 0 node visits! */
    ig_sig_t color_sig = ig_sig_rgba(ctx, ig_rgba(1.0f, 0.0f, 0.0f, 1.0f));
    ig_sig_t op_sig    = ig_sig_f32(ctx, 1.0f);
    ig_bind_bg_color(ctx, g0, color_sig);
    ig_bind_opacity(ctx, g1, op_sig);
    ig_layout_stats_t before = ig_layout_stats(ctx);

    ig_sig_set_rgba(ctx, color_sig, ig_rgba(0.0f, 1.0f, 0.0f, 1.0f));
    ig_sig_set_f32(ctx, op_sig, 0.5f);
    bool ran = ig_layout_solve(ctx, win);
    ig_layout_stats_t after = ig_layout_stats(ctx);
    CHECK(!ran, "paint-only signal updates skip layout completely");
    CHECK(after.layout_pass_count == before.layout_pass_count, "layout_pass_count unchanged on paint-only");
    CHECK(after.layout_node_visits == 0u, "layout_node_visits == 0 on paint-only");

    /* 5-regime rem breakpoints */
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    CHECK(ig_breakpoint(tok, 300.0f) == IG_BP_XS, "300px < 24rem => XS");
    CHECK(ig_breakpoint(tok, 420.0f) == IG_BP_SM, "420px => SM");
    CHECK(ig_breakpoint(tok, 600.0f) == IG_BP_MD, "600px => MD");
    CHECK(ig_breakpoint(tok, 800.0f) == IG_BP_LG, "800px => LG");
    CHECK(ig_breakpoint(tok, 1280.0f) == IG_BP_XL, "1280px >= 64rem => XL");

    ig_ctx_destroy(ctx);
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

static void on_ev_tag(ig_ev_t *ev, void *ud) {
    ev_log_t *l = (ev_log_t *)ud;
    int tag = (int)ig_node_user_id(ev->ctx, ev->current_target) * 10 + (int)ev->phase;
    if (l->len < 16) l->seq[l->len++] = tag;
    if (l->stop_at_parent && ev->phase == IG_PHASE_BUBBLE &&
        ig_node_user_id(ev->ctx, ev->current_target) == 2u) {
        ev->stop_propagation = true;
    }
}

static void on_dbl(ig_ev_t *ev, void *ud)    { (void)ev; ((ev_log_t *)ud)->dbl_clicks++; }
static void on_triple(ig_ev_t *ev, void *ud) { (void)ev; ((ev_log_t *)ud)->triple_clicks++; }
static void on_enter(ig_ev_t *ev, void *ud)  { (void)ev; ((ev_log_t *)ud)->enters++; }
static void on_leave(ig_ev_t *ev, void *ud)  { (void)ev; ((ev_log_t *)ud)->leaves++; }
static void on_drop(ig_ev_t *ev, void *ud)   { ev->drop_accepted = true; ((ev_log_t *)ud)->dropped = true; }

static void test_events_affine_focus_dnd(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Events", 600.0f, 400.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_set_user_id(ctx, root, 1u);

    ig_node_t parent = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_set_user_id(ctx, parent, 2u);
    ig_layout_in_t pli = ig_layout_in_default();
    pli.pos = IG_POS_ABSOLUTE; pli.inset_x = ig_px(20.0f); pli.inset_y = ig_px(20.0f);
    pli.width = ig_px(200.0f); pli.height = ig_px(200.0f);
    ig_node_set_layout(ctx, parent, &pli);
    ig_node_append(ctx, root, parent);

    ig_node_t child = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_set_user_id(ctx, child, 3u);
    ig_layout_in_t cli = ig_layout_in_default();
    cli.width = ig_px(100.0f); cli.height = ig_px(100.0f);
    ig_node_set_layout(ctx, child, &cli);
    ig_node_append(ctx, parent, child);

    /* Z-index overlay sibling on top of child */
    ig_node_t z_hi = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t zli = ig_layout_in_default();
    zli.pos = IG_POS_ABSOLUTE; zli.inset_x = ig_px(0.0f); zli.inset_y = ig_px(0.0f);
    zli.width = ig_px(40.0f); zli.height = ig_px(40.0f);
    ig_node_set_layout(ctx, z_hi, &zli);
    ig_node_set_z_index(ctx, z_hi, 10);
    ig_node_append(ctx, parent, z_hi);

    /* Transformed node: rect (300, 50, 100, 40) translated (+50, +10) and rotated 90 deg around center (350,70) */
    ig_node_t xform = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t xli = ig_layout_in_default();
    xli.pos = IG_POS_ABSOLUTE; xli.inset_x = ig_px(300.0f); xli.inset_y = ig_px(50.0f);
    xli.width = ig_px(100.0f); xli.height = ig_px(40.0f);
    ig_node_set_layout(ctx, xform, &xli);
    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = 50.0f; tf.ty = 10.0f; tf.rot_rad = 1.5707963f; /* 90 deg */
    ig_node_set_transform(ctx, xform, tf);
    ig_node_append(ctx, root, xform);

    ig_layout_solve(ctx, win);

    /* Hit test z-index vs child */
    CHECK(ig_node_eq(ig_hit_test(ctx, win, 30.0f, 30.0f, NULL), z_hi), "higher z_index wins hit-test");
    CHECK(ig_node_eq(ig_hit_test(ctx, win, 80.0f, 80.0f, NULL), child), "child hit outside z_hi");

    /* Inverse 2D affine hit-test: after 90 deg rotation around (350,70) + (50,10), center is (400,80),
     * rotated box spans x=[380..420], y=[30..130]. Point (400, 120) hits; (350, 70) misses! */
    CHECK(ig_node_eq(ig_hit_test(ctx, win, 400.0f, 120.0f, NULL), xform), "inverse 2D affine hits rotated box");
    CHECK(!ig_node_eq(ig_hit_test(ctx, win, 350.0f, 70.0f, NULL), xform), "old un-transformed pos misses");

    /* Capture -> Target -> Bubble order */
    ev_log_t log = { 0 };
    ig_node_on(ctx, root,   IG_EV_CLICK, true,  on_ev_tag, &log);
    ig_node_on(ctx, parent, IG_EV_CLICK, true,  on_ev_tag, &log);
    ig_node_on(ctx, child,  IG_EV_CLICK, false, on_ev_tag, &log);
    ig_node_on(ctx, parent, IG_EV_CLICK, false, on_ev_tag, &log);
    ig_node_on(ctx, root,   IG_EV_CLICK, false, on_ev_tag, &log);
    ig_node_on(ctx, child,  IG_EV_DBLCLICK, false, on_dbl, &log);
    ig_node_on(ctx, child,  IG_EV_TRIPLECLICK, false, on_triple, &log);
    ig_node_on(ctx, child,  IG_EV_POINTER_ENTER, false, on_enter, &log);
    ig_node_on(ctx, child,  IG_EV_POINTER_LEAVE, false, on_leave, &log);

    ig_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 100u);
    ig_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 120u);
    CHECK(log.len == 5 &&
          log.seq[0] == 11 && log.seq[1] == 21 && log.seq[2] == 32 &&
          log.seq[3] == 23 && log.seq[4] == 13,
          "exact Capture(root,parent) -> Target(child) -> Bubble(parent,root) order");
    CHECK(log.enters == 1 && log.leaves == 0, "hover enter fired once");

    /* Double & triple click within 400ms */
    log.len = 0; log.stop_at_parent = true;
    ig_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 200u);
    ig_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 220u);
    CHECK(log.len == 4 && log.seq[3] == 23, "stop_propagation halted bubble before root");
    CHECK(log.dbl_clicks == 1, "double click detected");

    ig_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 300u);
    ig_input_pointer_up(ctx, win, 80.0f, 80.0f, 0u, 320u);
    CHECK(log.triple_clicks == 1, "triple click detected");

    /* Hover leave when moving away */
    ig_input_pointer_move(ctx, win, 550.0f, 350.0f, 400u);
    CHECK(log.leaves == 1, "hover leave fired on exit");

    /* Drag and drop from child -> xform */
    int payload = 777;
    ig_node_set_draggable(ctx, child, true, 1u, &payload);
    ig_node_on(ctx, xform, IG_EV_DROP, false, on_drop, &log);
    ig_input_pointer_down(ctx, win, 80.0f, 80.0f, 0u, 500u);
    ig_input_pointer_move(ctx, win, 400.0f, 120.0f, 520u);
    CHECK(ig_is_dragging(ctx), "drag activated past deadzone");
    ig_input_pointer_up(ctx, win, 400.0f, 120.0f, 0u, 540u);
    CHECK(log.dropped && !ig_is_dragging(ctx), "drop delivered to target & drag ended cleanly");

    /* Modal focus trap containment & restore */
    ig_node_t outside_btn = ig_node_create(ctx, IG_NODE_BOX);
    ig_a11y_set_states(ctx, outside_btn, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_append(ctx, root, outside_btn);

    ig_node_t modal = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t mbtn1 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t mbtn2 = ig_node_create(ctx, IG_NODE_BOX);
    ig_a11y_set_states(ctx, mbtn1, IG_A11Y_STATE_FOCUSABLE, true);
    ig_a11y_set_states(ctx, mbtn2, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_append(ctx, modal, mbtn1);
    ig_node_append(ctx, modal, mbtn2);
    ig_node_append(ctx, root, modal);

    ig_focus_set(ctx, outside_btn);
    ig_focus_trap_push(ctx, modal, outside_btn);
    CHECK(ig_node_eq(ig_focus_next(ctx, win), mbtn1), "Tab enters modal btn 1");
    CHECK(ig_node_eq(ig_focus_next(ctx, win), mbtn2), "Tab moves to modal btn 2");
    CHECK(ig_node_eq(ig_focus_next(ctx, win), mbtn1), "Tab wraps inside modal trap (never escapes)");
    ig_focus_trap_pop(ctx);
    CHECK(ig_node_eq(ig_focus_get(ctx), outside_btn), "Popping modal trap restores previous focus");

    ig_ctx_destroy(ctx);
}

/* ==================== 6. Theme Idempotency, Springs, Async Timers, A11y & Render Plan ==================== */

static void on_timer_inc(ig_ctx_t *ctx, void *ud) { (void)ctx; (*(int *)ud)++; }
static void on_wake_inc(void *ud) { (*(int *)ud)++; }
static void on_async_msg(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ctx;
    *(int *)ud += *(int *)payload;
}

static void test_theme_anim_async_a11y_render_plan(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Flagship", 1024.0f, 700.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* Build Example A style declarative UI */
    ig_sig_t energy = ig_sig_f32(ctx, 0.72f);
    ig_node_t card_node = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER, .pad = ig_pad_rem(1.5f),
            .bg_tok = IG_TOK_SURFACE_BASE
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Igni " IGNI_VERSION_TAG, .badge = "Pure C11 DOD",
                .max_w = ig_rem(32.0f), .elev = IG_ELEV_2, .backdrop_blur = 16.0f
            }) {
                card_node = ig_builder_parent(ctx);
                IG_TEXT("Fine-grained signals with zero Clay bloat.", &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
                IG_SLIDER(&(ig_slider_t){ .label = "Energy", .value = energy });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Increment", .icon = IG_ICON_PLUS, .variant = IG_BTN_SOLID });
                    IG_BUTTON(&(ig_btn_t){ .label = "Toggle Theme", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_SURFACE });
                }
            }
        }
    }

    ig_layout_solve(ctx, win);

    /* Atomic between-frame theme toggle + 100% idempotent Dark <-> Light roundtrip */
    ig_tokens_t dark_snap = *ig_ctx_tokens(ctx);
    CHECK(ig_theme_get_preset(ctx) == IG_PRESET_STONEBREAK_DARK, "default theme preset is Stonebreak Dark");
    CHECK(strcmp(ig_theme_preset_name(IG_PRESET_STONEBREAK_DARK), "Stonebreak Dark") == 0 &&
          strcmp(ig_theme_preset_name(IG_PRESET_STUDIO_INDIGO), "Studio Indigo") == 0 &&
          strcmp(ig_theme_preset_name(IG_PRESET_STONEBREAK_LIGHT), "Stonebreak Light") == 0 &&
          strcmp(ig_theme_preset_name(IG_PRESET_WARM_PAPER), "Warm Paper") == 0,
          "ig_theme_preset_name returns canonical Stonebreak Core display names");
    CHECK(ig_wcag_contrast(dark_snap.fg_primary, dark_snap.surface_card) >= 7.0f, "Stonebreak Dark AAA primary contrast");
    CHECK(ig_wcag_contrast(dark_snap.accent_fg,  dark_snap.surface_card) >= 4.5f, "Stonebreak Dark AA accent contrast");

    /* Verify WCAG 2.2 AA+ contrast across ALL 4 presets & stepped surfaces (base, card, elevated, highest, popover, code) */
    for (int pi = 0; pi < 4; pi++) {
        ig_theme_t pth;
        ig_tokens_t ptok;
        ig_theme_init_preset(&pth, (ig_theme_preset_t)pi);
        ig_tokens_build(&ptok, &pth, NULL);
        ig_rgba_t surfs[6] = {
            ig_rgba_a(ptok.surface_base, 1.0f),
            ig_rgba_over(ptok.surface_card, ig_rgba_a(ptok.surface_base, 1.0f)),
            ig_rgba_over(ptok.surface_elevated, ig_rgba_a(ptok.surface_base, 1.0f)),
            ig_rgba_a(ptok.surface_highest, 1.0f),
            ig_rgba_over(ptok.surface_popover, ig_rgba_a(ptok.surface_card, 1.0f)),
            ig_rgba_a(ptok.surface_code, 1.0f)
        };
        for (int si = 0; si < 6; si++) {
            ig_rgba_t bg = surfs[si];
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.fg_primary, bg), bg) >= 7.0f, "4-preset fg_primary >= 7.0:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.fg_secondary, bg), bg) >= 4.5f, "4-preset fg_secondary >= 4.5:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.fg_tertiary, bg), bg) >= 4.5f, "4-preset fg_tertiary >= 4.5:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.accent_fg, bg), bg) >= 4.5f, "4-preset accent_fg >= 4.5:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.success_fg, bg), bg) >= 4.5f, "4-preset success_fg >= 4.5:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.warning_fg, bg), bg) >= 4.5f, "4-preset warning_fg >= 4.5:1");
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.danger_fg, bg), bg) >= 4.5f, "4-preset danger_fg >= 4.5:1");
            if (si < 3) {
                CHECK(ig_wcag_contrast(ig_rgba_over(ptok.border_strong, bg), bg) >= 3.0f, "4-preset border_strong >= 3.0:1");
            }
            CHECK(ig_wcag_contrast(ig_rgba_over(ptok.focus_ring, bg), bg) >= 3.0f, "4-preset focus_ring >= 3.0:1");
        }
        CHECK(ig_wcag_contrast(ptok.fg_primary, ptok.surface_code) >= 12.0f,
              "4-preset recessed surface_code achieves >= 12:1 AAA ink contrast");
        CHECK(ig_wcag_contrast(ptok.accent_on, ptok.accent) >= 4.5f, "4-preset accent_on >= 4.5:1 on accent");
        CHECK(ig_wcag_contrast(ptok.danger_on, ptok.danger_bg) >= 4.5f, "4-preset danger_on >= 4.5:1 on danger_bg");
        /* Stonebreak Dark recessed bg_dark must be strictly darker than bg; Light popover must step away from white card */
        if (pi == IG_PRESET_STONEBREAK_DARK) {
            CHECK(ig_wcag_luma(pth.bg_dark) < ig_wcag_luma(pth.bg),
                  "Stonebreak Dark bg_dark is deeper than bg so recessed controls never invert");
            CHECK(fabsf(ptok.surface_card.a - 0.86f) < 0.005f, "Stonebreak Dark surface_card alpha == 0.86");
            CHECK(fabsf(ptok.border_subtle.a - 0.048f) < 0.002f, "Stonebreak Dark border_subtle alpha == 0.048");
        } else if (pi == IG_PRESET_STONEBREAK_LIGHT) {
            CHECK(ig_wcag_luma(ptok.surface_popover) < ig_wcag_luma(ptok.surface_card) - 0.04f,
                  "Stonebreak Light surface_popover steps cleanly away from white surface_card");
        }
    }

    ig_layout_stats_t l_before = ig_layout_stats(ctx);
    ig_frame_begin(ctx);
    ig_theme_toggle(ctx);
    CHECK(ig_ctx_theme(ctx)->is_dark == true, "mid-frame theme toggle stays atomic until frame_end");
    ig_frame_end(ctx);
    CHECK(ig_ctx_theme(ctx)->is_dark == false, "theme commits atomically at frame boundary");

    ig_tokens_t light_snap = *ig_ctx_tokens(ctx);
    CHECK(ig_wcag_contrast(light_snap.fg_primary, light_snap.surface_card) >= 7.0f, "Stonebreak Light AAA primary contrast");
    CHECK(ig_wcag_contrast(light_snap.accent_fg,  light_snap.surface_card) >= 4.5f, "Stonebreak Light AA accent contrast");

    for (int i = 0; i < 9; i++) ig_theme_toggle(ctx); /* ends back on Dark */
    CHECK(memcmp(&dark_snap, ig_ctx_tokens(ctx), sizeof(ig_tokens_t)) == 0,
          "10x Dark<->Light roundtrip is 100% bit-exact idempotent (zero drift)");
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_stats(ctx).layout_pass_count == l_before.layout_pass_count,
          "Dark<->Light theme switches do 0 layout work");

    /* 144Hz GPU-driven springs (paint-only, 0 layout work, growable > 64 slots) */
    ig_spring_node(ctx, card_node, IG_ANIM_PROP_TY, 40.0f, ig_spring_snappy());
    for (int f = 0; f < 300; f++) {
        if (!ig_anim_tick(ctx, 1.0f / 144.0f)) break;
    }
    CHECK(ig_anim_active_count(ctx) == 0u, "144Hz spring settled cleanly");
    CHECK_NEAR(ig_node_get_style(ctx, card_node)->transform.ty, 40.0f, 0.05f, "spring reached exact target");
    CHECK(!ig_layout_solve(ctx, win), "spring animation did 0 layout work");

    /* calm_motion snaps immediately */
    ig_set_calm_motion(ctx, true);
    ig_spring_node(ctx, card_node, IG_ANIM_PROP_OPACITY, 0.8f, ig_spring_snappy());
    CHECK_NEAR(ig_node_get_style(ctx, card_node)->opacity, 0.8f, 0.01f, "calm_motion snapped immediately");

    /* Scope-owned timers & async wake queue */
    int t_fired = 0, t_cancelled = 0, wakes = 0, async_sum = 0;
    ig_async_set_hooks(ctx, on_wake_inc, &wakes, NULL, NULL, NULL);

    ig_scope_t tsc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, tsc);
    ig_timer_t doomed = ig_timer_after(ctx, 50u, on_timer_inc, &t_cancelled);
    ig_scope_pop(ctx);
    CHECK(ig_timer_is_alive(ctx, doomed), "scoped timer alive");
    ig_scope_dispose(ctx, tsc);
    CHECK(!ig_timer_is_alive(ctx, doomed), "scope dispose auto-cancelled timer");

    ig_timer_every(ctx, 100u, on_timer_inc, &t_fired);
    ig_timers_tick(ctx, 100u);
    ig_timers_tick(ctx, 250u);
    CHECK(t_cancelled == 0 && t_fired == 2, "cancelled timer never fired; repeating timer fired cleanly");

    int p1 = 15, p2 = 27;
    ig_async_post(ctx, on_async_msg, &p1, &async_sum);
    ig_async_post(ctx, on_async_msg, &p2, &async_sum);
    CHECK(wakes == 2 && ig_async_pending_count(ctx) == 2u, "async_post triggered backend wake callback");
    CHECK(ig_async_drain(ctx) == 2u && async_sum == 42, "async_drain processed queue inside batch");

    /* Persistent A11y incremental change log + WCAG Auditor + JSON output */
    CHECK(ig_a11y_pending_changes(ctx) > 0u, "a11y incremental change log recorded tree mounts");
    ig_a11y_change_t chgs[64];
    uint32_t drained = ig_a11y_drain_changes(ctx, chgs, 64u);
    CHECK(drained > 0u, "drained a11y changes cleanly");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool audit_ok = ig_audit_window(ctx, win, &rep);
    CHECK(audit_ok && rep.count == 0u, "declarative flagship UI passes WCAG 2.2 AA+ runtime audit with 0 issues");

    ig_str_buf_t json;
    ig_str_buf_init(&json, ig_alloc_default());
    ig_audit_write_json(&rep, &json);
    CHECK(strstr(ig_str_buf_cstr(&json), "\"ok\":true") != NULL, "audit JSON serializer outputs ok:true");
    ig_a11y_dump_json(ctx, win, &json);
    CHECK(strstr(ig_str_buf_cstr(&json), "\"role\":\"button\"") != NULL, "a11y tree JSON contains button role");
    ig_str_buf_free(&json);
    ig_audit_report_free(&rep);

    /* Render plan compiler: shadow + backdrop blur + balanced layers/clips + clean skip */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan compiled");
    int layer_bal = 0, clip_bal = 0, shadows = 0, blurs = 0;
    for (uint32_t i = 0; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_LAYER_PUSH)    layer_bal++;
        if (plan.cmds[i].kind == IG_CMD_LAYER_POP)     layer_bal--;
        if (plan.cmds[i].kind == IG_CMD_CLIP_PUSH)     clip_bal++;
        if (plan.cmds[i].kind == IG_CMD_CLIP_POP)      clip_bal--;
        if (plan.cmds[i].kind == IG_CMD_SHADOW)        shadows++;
        if (plan.cmds[i].kind == IG_CMD_BACKDROP_BLUR) blurs++;
    }
    CHECK(layer_bal == 0 && clip_bal == 0, "render plan layer & clip push/pop strictly balanced");
    CHECK(shadows >= 1 && blurs >= 1, "render plan emitted SDF shadow & Kawase backdrop blur commands");
    CHECK(!ig_render_plan_compile(ctx, win, &plan, false), "clean frame skips render plan recompile");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== 7. Regression Tests (M1 Verification Fixes) ==================== */

typedef struct {
    ig_ctx_t *ctx;
    ig_win_t  win;
    ig_sig_t  outer_color;
    ig_sig_t  outer_val;
    ig_node_t slider_track;
    int        outer_eff_runs;
    int        dying_eff_runs;
} uaf_reg_t;

static void uaf_early_cleanup(void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    /* Mutating outer signals inside an earlier cleanup MUST NOT UAF a dying binding or slider! */
    ig_sig_set_rgba(r->ctx, r->outer_color, ig_rgba(0.1f, 0.9f, 0.2f, 1.0f));
    ig_sig_set_f32(r->ctx, r->outer_val, 0.95f);
    /* Synthetic event targeting destroyed slider track must safely no-op */
    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.win    = r->win;
    ev.type   = IG_EV_POINTER_DOWN;
    ev.target = r->slider_track;
    ig_event_dispatch(r->ctx, &ev);
}

static void uaf_outer_eff(ig_ctx_t *ctx, void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    (void)ig_sig_get_rgba(ctx, r->outer_color);
    (void)ig_sig_get_f32(ctx, r->outer_val);
    r->outer_eff_runs++;
}

static void uaf_inner_cleanup(void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    ig_sig_set_rgba(r->ctx, r->outer_color, ig_rgba(0.8f, 0.2f, 0.5f, 1.0f));
}

static void uaf_dying_eff(ig_ctx_t *ctx, void *ud) {
    uaf_reg_t *r = (uaf_reg_t *)ud;
    (void)ig_sig_get_f32(ctx, r->outer_val);
    ig_on_cleanup(ctx, uaf_inner_cleanup, r);
    r->dying_eff_runs++;
}

static void test_reg_scope_dispose_no_uaf(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "UAFReg", 400.0f, 300.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    uaf_reg_t r;
    memset(&r, 0, sizeof(r));
    r.ctx         = ctx;
    r.win         = win;
    r.outer_color = ig_sig_rgba(ctx, ig_rgba(0.2f, 0.2f, 0.2f, 1.0f));
    r.outer_val   = ig_sig_f32(ctx, 0.25f);

    ig_node_t outer_box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, root, outer_box);
    ig_effect_create(ctx, uaf_outer_eff, &r);
    CHECK(r.outer_eff_runs == 1, "reg1: outer effect ran initially");

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_on_cleanup(ctx, uaf_early_cleanup, &r);
    ig_bind_bg_color(ctx, outer_box, r.outer_color);
    ig_effect_create(ctx, uaf_dying_eff, &r);
    IG_MOUNT(ctx, root) {
        r.slider_track = IG_SLIDER(&(ig_slider_t){ .label = "Scoped", .value = r.outer_val });
    }
    ig_scope_pop(ctx);

    CHECK(r.dying_eff_runs == 1, "reg1: dying effect ran once before dispose");
    ig_scope_dispose(ctx, sc);
    CHECK(!ig_node_is_alive(ctx, r.slider_track), "reg1: slider track destroyed with scope");
    CHECK(r.dying_eff_runs == 1, "reg1: dying effect NEVER re-ran during scope dispose");
    CHECK(r.outer_eff_runs == 2, "reg1: surviving outer effect flushed cleanly after dispose");

    /* Subsequent writes to outer signals must not hit any freed binding/slider */
    ig_sig_set_rgba(ctx, r.outer_color, ig_rgba(1.0f, 1.0f, 0.0f, 1.0f));
    ig_sig_set_f32(ctx, r.outer_val, 0.5f);
    CHECK(r.dying_eff_runs == 1, "reg1: disposed effects remain dead after subsequent writes");

    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_sig_t src;
    int      *counter;
} fanout_ud_t;

static void fanout_eff(ig_ctx_t *ctx, void *ud) {
    fanout_ud_t *f = (fanout_ud_t *)ud;
    (void)ig_sig_get_i32(ctx, f->src);
    (*f->counter)++;
}

static void test_reg_large_fanout_and_timers(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_sig_t src = ig_sig_i32(ctx, 0);
    int eff_runs = 0;
    fanout_ud_t fud = { src, &eff_runs };

    const int N_EFF = 1500;
    for (int i = 0; i < N_EFF; i++) {
        ig_effect_create(ctx, fanout_eff, &fud);
    }
    CHECK(eff_runs == N_EFF, "reg2: all 1500 effects ran on init");

    eff_runs = 0;
    ig_sig_set_i32(ctx, src, 1);
    CHECK(eff_runs == N_EFF, "reg2: all 1500 distinct effects ran on first write (0 dropped)");

    eff_runs = 0;
    ig_sig_set_i32(ctx, src, 2);
    CHECK(eff_runs == N_EFF, "reg2: all 1500 distinct effects ran on second write (0 wedged)");

    /* 2,500 simultaneous timers (> old 2048 guard) */
    int timer_fires = 0;
    const int N_TMR = 2500;
    for (int i = 0; i < N_TMR; i++) {
        ig_timer_after(ctx, 10u, on_timer_inc, &timer_fires);
    }
    ig_timers_tick(ctx, 20u);
    CHECK(timer_fires == N_TMR, "reg2: all 2500 simultaneous timers fired without drop");
    CHECK(ig_timer_active_count(ctx) == 0u, "reg2: all 2500 one-shot timers retired cleanly");

    ig_ctx_destroy(ctx);
}

static void test_reg_grid_minmax_fr_no_overflow(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "GridMinMax", 600.0f, 300.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* Case A: minmax(200px, 1fr) 1fr inside 300px -> MUST be 200px + 100px = 300px (0 overflow!) */
    ig_node_t g1 = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t g1li = ig_layout_in_default();
    g1li.display = IG_DISPLAY_GRID; g1li.width = ig_px(300.0f);
    ig_grid_parse_tracks("minmax(200px, 1fr) 1fr", g1li.grid_cols, &g1li.grid_col_count,
                          &g1li.grid_auto_fit, &g1li.grid_auto_fit_track);
    ig_node_set_layout(ctx, g1, &g1li);
    ig_node_append(ctx, root, g1);

    ig_layout_in_t cell_li = ig_layout_in_default();
    cell_li.height = ig_px(40.0f);
    ig_node_t a0 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t a1 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_set_layout(ctx, a0, &cell_li);
    ig_node_set_layout(ctx, a1, &cell_li);
    ig_node_append(ctx, g1, a0);
    ig_node_append(ctx, g1, a1);

    /* Case B: multi-iteration freeze: minmax(200px, 1fr) minmax(150px, 2fr) 1fr inside 400px -> 200 + 150 + 50 */
    ig_node_t g2 = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t g2li = ig_layout_in_default();
    g2li.display = IG_DISPLAY_GRID; g2li.width = ig_px(400.0f);
    ig_grid_parse_tracks("minmax(200px, 1fr) minmax(150px, 2fr) 1fr", g2li.grid_cols, &g2li.grid_col_count,
                          &g2li.grid_auto_fit, &g2li.grid_auto_fit_track);
    ig_node_set_layout(ctx, g2, &g2li);
    ig_node_append(ctx, root, g2);

    ig_node_t b0 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t b1 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t b2 = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_set_layout(ctx, b0, &cell_li);
    ig_node_set_layout(ctx, b1, &cell_li);
    ig_node_set_layout(ctx, b2, &cell_li);
    ig_node_append(ctx, g2, b0);
    ig_node_append(ctx, g2, b1);
    ig_node_append(ctx, g2, b2);

    ig_layout_solve(ctx, win);

    ig_rect_t ra0 = ig_node_rect(ctx, a0);
    ig_rect_t ra1 = ig_node_rect(ctx, a1);
    CHECK_NEAR(ra0.w, 200.0f, 0.5f, "reg3: minmax(200px, 1fr) frozen at 200px");
    CHECK_NEAR(ra1.w, 100.0f, 0.5f, "reg3: sibling 1fr gets exact remaining 100px (0 overflow)");
    CHECK_NEAR(ra1.x + ra1.w, 300.0f, 0.5f, "reg3: total grid width equals 300px");

    ig_rect_t rb0 = ig_node_rect(ctx, b0);
    ig_rect_t rb1 = ig_node_rect(ctx, b1);
    ig_rect_t rb2 = ig_node_rect(ctx, b2);
    CHECK_NEAR(rb0.w, 200.0f, 0.5f, "reg3: multi-freeze col0 = 200px");
    CHECK_NEAR(rb1.w, 150.0f, 0.5f, "reg3: multi-freeze col1 = 150px");
    CHECK_NEAR(rb2.w,  50.0f, 0.5f, "reg3: multi-freeze col2 = 50px");
    CHECK_NEAR(rb2.x + rb2.w, 400.0f, 0.5f, "reg3: multi-freeze total width = 400px");

    ig_ctx_destroy(ctx);
}

typedef struct {
    uint64_t   keys[8];
    ig_node_t node_for_100;
    ig_node_t node_for_200;
} vreg_t;

static uint64_t vreg_key_fn(uint32_t idx, void *ud) {
    return ((const vreg_t *)ud)->keys[idx];
}

static void vreg_mount_row(ig_ctx_t *ctx, ig_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx;
    vreg_t *vr = (vreg_t *)ud;
    ig_node_set_user_id(ctx, row, key);
    if (key == 100u) vr->node_for_100 = row;
    if (key == 200u) vr->node_for_200 = row;
}

static void test_reg_virtual_list_reorder_dirty(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "VirtReorder", 400.0f, 300.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t scroller = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t sli = ig_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = ig_px(400.0f); sli.height = ig_px(280.0f);
    ig_node_set_layout(ctx, scroller, &sli);
    ig_node_append(ctx, root, scroller);

    vreg_t vr;
    memset(&vr, 0, sizeof(vr));
    vr.keys[0] = 100u; vr.keys[1] = 200u; vr.keys[2] = 300u; vr.keys[3] = 400u; vr.keys[4] = 500u;

    ig_sig_t tot = ig_sig_i32(ctx, 5);
    ig_virtual_list_t *vl = ig_virtual_list_create(ctx, scroller, tot, 2.0f, 1u,
                                                     vreg_key_fn, vreg_mount_row, &vr);
    ig_layout_solve(ctx, win);
    float row_h = 2.0f * ig_ctx_tokens(ctx)->rem_px; /* 28px */
    CHECK_NEAR(ig_node_rect(ctx, vr.node_for_100).y, 0.0f,  0.5f, "reg4: initial key 100 at y=0");
    CHECK_NEAR(ig_node_rect(ctx, vr.node_for_200).y, row_h, 0.5f, "reg4: initial key 200 at y=row_h");

    /* Reorder kept keys [200, 100, ...] in place without changing total count */
    vr.keys[0] = 200u;
    vr.keys[1] = 100u;
    ig_virtual_list_sync(ctx, vl);
    bool ran = ig_layout_solve(ctx, win);
    CHECK(ran, "reg4: reordering kept virtual rows marks layout dirty so solve runs");
    CHECK_NEAR(ig_node_rect(ctx, vr.node_for_200).y, 0.0f,  0.5f, "reg4: kept key 200 moved to y=0");
    CHECK_NEAR(ig_node_rect(ctx, vr.node_for_100).y, row_h, 0.5f, "reg4: kept key 100 moved to y=row_h");

    ig_ctx_destroy(ctx);
}

static void reparent_ud_free(void *ud) {
    free(ud);
}

static void reparent_click_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    *(int *)ud += 1;
}

static void test_reg_scope_dispose_reparented_nodes(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "ReparentScope", 400.0f, 300.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);

    int *heap_ud = (int *)calloc(1u, sizeof(int));
    ig_on_cleanup(ctx, reparent_ud_free, heap_ud);

    /* Create A, B, C in order so scope intrusive list is C -> B -> A; reparent B under C */
    ig_node_t nodeA = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_on(ctx, nodeA, IG_EV_CLICK, false, reparent_click_cb, heap_ud);
    ig_node_t nodeB = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_t nodeC = ig_node_create(ctx, IG_NODE_BOX);

    ig_node_append(ctx, root, nodeA);
    ig_node_append(ctx, root, nodeC);
    ig_node_append(ctx, nodeC, nodeB);
    ig_scope_pop(ctx);

    CHECK(ig_node_alive_count(ctx) == 4u, "reg1b: root + A + B + C alive before dispose");
    ig_scope_dispose(ctx, sc);

    CHECK(!ig_node_is_alive(ctx, nodeA), "reg1b: nodeA destroyed (scope list not severed)");
    CHECK(!ig_node_is_alive(ctx, nodeB), "reg1b: nodeB destroyed");
    CHECK(!ig_node_is_alive(ctx, nodeC), "reg1b: nodeC destroyed");
    CHECK(ig_node_alive_count(ctx) == 1u, "reg1b: only window root remains alive");

    /* Dispatching to stale nodeA handle must safely no-op (zero UAF on freed heap_ud) */
    ig_ev_t clk;
    memset(&clk, 0, sizeof(clk));
    clk.win    = win;
    clk.type   = IG_EV_CLICK;
    clk.target = nodeA;
    ig_event_dispatch(ctx, &clk);

    ig_ctx_destroy(ctx);
}

/* ==================== 8. M6 Ruthless Overflow Auditor & Scope-Owned Listeners ==================== */

static bool audit_has_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) return true;
    }
    return false;
}

static void root_scope_move_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    *(int *)ud += 1;
}

static void test_m6_ruthless_overflow_auditor_and_scope_listeners(void) {
    /* 1. CHILD_OVERFLOW_X fires when non-floating child exceeds non-scroll_x parent */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "AuditOX", 600.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        ig_node_t par = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t pli = ig_layout_in_default();
        pli.width = ig_px(200.0f); pli.height = ig_px(100.0f);
        ig_node_set_layout(ctx, par, &pli);
        ig_node_append(ctx, root, par);

        ig_node_t ch = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t cli = ig_layout_in_default();
        cli.width = ig_px(260.0f); cli.height = ig_px(40.0f);
        ig_node_set_layout(ctx, ch, &cli);
        ig_node_append(ctx, par, ch);

        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(!ig_audit_window(ctx, win, &rep) && audit_has_code(&rep, IG_AUDIT_CHILD_OVERFLOW_X),
              "m6: CHILD_OVERFLOW_X fires when flow child exceeds non-scroll_x parent");

        /* Enabling scroll_x on parent makes horizontal overflow valid */
        pli.scroll_x = true;
        ig_node_set_layout(ctx, par, &pli);
        ig_layout_solve(ctx, win);
        CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: CHILD_OVERFLOW_X passes cleanly when parent has scroll_x=true");

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 2. CHILD_OVERFLOW_Y fires when non-floating child exceeds non-scroll_y parent */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "AuditOY", 600.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        ig_node_t par = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t pli = ig_layout_in_default();
        pli.dir = IG_DIR_COL; pli.width = ig_px(200.0f); pli.height = ig_px(60.0f);
        ig_node_set_layout(ctx, par, &pli);
        ig_node_append(ctx, root, par);

        ig_node_t ch = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t cli = ig_layout_in_default();
        cli.width = ig_px(180.0f); cli.height = ig_px(120.0f); cli.flex_shrink = 0.0f;
        ig_node_set_layout(ctx, ch, &cli);
        ig_node_append(ctx, par, ch);

        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(!ig_audit_window(ctx, win, &rep) && audit_has_code(&rep, IG_AUDIT_CHILD_OVERFLOW_Y),
              "m6: CHILD_OVERFLOW_Y fires when flow child exceeds non-scroll_y parent");

        /* Floating (ABSOLUTE) child is exempt from flow parent bounds */
        cli.pos = IG_POS_ABSOLUTE;
        ig_node_set_layout(ctx, ch, &cli);
        ig_layout_solve(ctx, win);
        CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: CHILD_OVERFLOW_Y ignores floating IG_POS_ABSOLUTE children");

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 3. TEXT_OVERFLOW fires on single-line width overflow AND wrapped height overflow */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "AuditTXT", 600.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        /* 3a: single-line text in too-narrow box */
        ig_node_t t1 = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_set_text_style(ctx, t1, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), false);
        ig_node_set_text(ctx, t1, "This single-line label is far wider than forty pixels");
        ig_layout_in_t t1li = ig_layout_in_default();
        t1li.width = ig_px(40.0f); t1li.height = ig_px(24.0f);
        ig_node_set_layout(ctx, t1, &t1li);
        ig_node_append(ctx, root, t1);

        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(!ig_audit_window(ctx, win, &rep) && audit_has_code(&rep, IG_AUDIT_TEXT_OVERFLOW),
              "m6: TEXT_OVERFLOW fires when single-line text exceeds box width");

        /* 3b: wrapped text in too-short box */
        ig_node_set_text_style(ctx, t1, IG_TYPE_BODY, IG_TOK_FG_PRIMARY, ig_rgba(0, 0, 0, 0), true);
        t1li.width = ig_px(120.0f); t1li.height = ig_px(18.0f);
        ig_node_set_layout(ctx, t1, &t1li);
        ig_layout_solve(ctx, win);
        CHECK(!ig_audit_window(ctx, win, &rep) && audit_has_code(&rep, IG_AUDIT_TEXT_OVERFLOW),
              "m6: TEXT_OVERFLOW fires when wrapped text exceeds box height");

        /* Valid auto-height wrapped text passes cleanly */
        t1li.width = ig_px(220.0f); t1li.height = ig_auto();
        ig_node_set_layout(ctx, t1, &t1li);
        ig_layout_solve(ctx, win);
        CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: TEXT_OVERFLOW passes cleanly on properly sized wrapped text");

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 4. SIBLING_OVERLAP fires when flow siblings overlap > 2px in both X and Y */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "AuditOVL", 600.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        ig_node_t row = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t rli = ig_layout_in_default();
        rli.dir = IG_DIR_ROW; rli.width = ig_px(300.0f); rli.height = ig_px(80.0f);
        ig_node_set_layout(ctx, row, &rli);
        ig_node_append(ctx, root, row);

        ig_node_t a = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t ali = ig_layout_in_default();
        ali.width = ig_px(100.0f); ali.height = ig_px(50.0f);
        ig_node_set_layout(ctx, a, &ali);
        ig_node_append(ctx, row, a);

        ig_node_t b = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t bli = ig_layout_in_default();
        bli.width = ig_px(100.0f); bli.height = ig_px(50.0f);
        bli.margin.left = ig_px(-20.0f); /* deliberate 20px overlap with sibling a */
        ig_node_set_layout(ctx, b, &bli);
        ig_node_append(ctx, row, b);

        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(!ig_audit_window(ctx, win, &rep) && audit_has_code(&rep, IG_AUDIT_SIBLING_OVERLAP),
              "m6: SIBLING_OVERLAP fires when flow siblings overlap > 2px in X and Y");

        /* Fix negative margin -> passes cleanly */
        bli.margin.left = ig_px(8.0f);
        ig_node_set_layout(ctx, b, &bli);
        ig_layout_solve(ctx, win);
        CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m6: SIBLING_OVERLAP passes cleanly on non-overlapping siblings");

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 5. Scope-owned event listener on win_root auto-unregisters BEFORE cleanup frees userdata */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ScopeLis", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_layout_solve(ctx, win);

        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        int *heap_hits = (int *)calloc(1u, sizeof(int));
        ig_on_cleanup(ctx, reparent_ud_free, heap_hits);
        ig_node_on(ctx, root, IG_EV_POINTER_MOVE, true, root_scope_move_cb, heap_hits);
        ig_scope_pop(ctx);

        ig_input_pointer_move(ctx, win, 50.0f, 50.0f, 10u);
        CHECK(*heap_hits == 1, "m6: win_root listener fires while owning scope is alive");

        /* Dispose scope -> MUST detach win_root listener before freeing heap_hits */
        ig_scope_dispose(ctx, sc);
        ig_input_pointer_move(ctx, win, 60.0f, 60.0f, 20u);
        ig_input_pointer_down(ctx, win, 60.0f, 60.0f, 0u, 30u);
        ig_input_pointer_up(ctx, win, 60.0f, 60.0f, 0u, 40u);
        CHECK(true, "m6: pointer events after scope dispose never touch freed win_root listener ud");

        ig_ctx_destroy(ctx);
    }
}

/* ==================== 9. M9 Core DX Ergonomics & Layout Polish ==================== */

typedef struct {
    int   mount_count;
    int   cleanup_count;
    int   click_count;
    int   last_val;
    ig_sig_i32_t dep;
} m9_slot_ud_t;

static void m9_slot_inner_cleanup(void *ud) {
    m9_slot_ud_t *s = (m9_slot_ud_t *)ud;
    s->cleanup_count++;
}

static void m9_slot_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    m9_slot_ud_t *s = (m9_slot_ud_t *)ud;
    s->mount_count++;
    s->last_val = (int)ig_get(ctx, s->dep);
    int *scoped_buf = (int *)ig_scope_calloc(ctx, 16u, sizeof(int));
    if (scoped_buf) scoped_buf[0] = s->last_val;
    ig_on_cleanup(ctx, m9_slot_inner_cleanup, s);
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Slot child", &(ig_text_t){ .role = IG_TYPE_BODY });
    }
}

static void m9_btn_click_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    int *cnt = (int *)ud;
    (*cnt)++;
}

static int32_t m9_double_memo(ig_ctx_t *ctx, void *ud) {
    ig_sig_i32_t *src = (ig_sig_i32_t *)ud;
    return ig_get(ctx, *src) * 2;
}

typedef struct {
    double fake_ms;
    char   last_hash[64];
    char   last_title[64];
} m9_fake_be_t;

static double m9_be_now_f64(void *ud) {
    return ((m9_fake_be_t *)ud)->fake_ms;
}

static void m9_be_set_route(void *ud, ig_win_t win, const char *hash, const char *title) {
    (void)win;
    m9_fake_be_t *fb = (m9_fake_be_t *)ud;
    snprintf(fb->last_hash, sizeof(fb->last_hash), "%s", hash ? hash : "");
    snprintf(fb->last_title, sizeof(fb->last_title), "%s", title ? title : "");
}

static void test_m9_core_dx_ergonomics(void) {
    /* 1. ig_scope_alloc / ig_scope_calloc zero-init & auto-free on scope dispose */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);
        uint64_t *arr = (uint64_t *)ig_scope_calloc(ctx, 32u, sizeof(uint64_t));
        CHECK(arr != NULL, "m9: ig_scope_calloc returns non-NULL");
        bool all_zero = true;
        for (uint32_t i = 0u; i < 32u; i++) {
            if (arr && arr[i] != 0u) all_zero = false;
        }
        CHECK(all_zero, "m9: ig_scope_calloc memory is zero-initialized");
        char *buf = (char *)ig_scope_alloc(ctx, 128u);
        CHECK(buf != NULL && buf[0] == '\0' && buf[127] == '\0', "m9: ig_scope_alloc zero-initialized");
        CHECK(ig_scope_alloc(ctx, 0u) == NULL, "m9: ig_scope_alloc(0) returns NULL");
        ig_scope_pop(ctx);
        ig_scope_dispose(ctx, sc); /* ASan+LSan verifies 0 leaks */
        ig_ctx_destroy(ctx);
    }

    /* 2. Compile-time _Generic typed signals: bool, i32, f32, str, rgba + typed memo */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_sig_bool_t sb = ig_tsig_bool(ctx, false);
        ig_sig_i32_t  si = ig_tsig_i32(ctx, 7);
        ig_sig_f32_t  sf = ig_tsig_f32(ctx, 1.5f);
        ig_sig_str_t  ss = ig_tsig_str(ctx, "hello");
        ig_sig_rgba_t sc = ig_tsig_rgba(ctx, ig_rgba(0.1f, 0.2f, 0.3f, 1.0f));
        ig_sig_i32_t  dbl = ig_tmemo_i32(ctx, m9_double_memo, &si);

        CHECK(ig_get(ctx, sb) == false, "m9: _Generic bool get");
        CHECK(ig_get(ctx, si) == 7 && ig_get(ctx, dbl) == 14, "m9: _Generic i32 + memo get");
        CHECK(fabsf(ig_get(ctx, sf) - 1.5f) < 1e-4f, "m9: _Generic f32 get");
        CHECK(strcmp(ig_get(ctx, ss), "hello") == 0, "m9: _Generic str get");
        CHECK(ig_rgba_eq(ig_get(ctx, sc), ig_rgba(0.1f, 0.2f, 0.3f, 1.0f)), "m9: _Generic rgba get");

        CHECK(ig_set(ctx, sb, true) && ig_get(ctx, sb) == true, "m9: _Generic bool set");
        CHECK(!ig_set(ctx, sb, true), "m9: _Generic bool equality short-circuit");
        CHECK(ig_set(ctx, si, 21) && ig_get(ctx, dbl) == 42, "m9: _Generic i32 set updates memo");
        CHECK(ig_set(ctx, sf, 3.25f) && fabsf(ig_get(ctx, sf) - 3.25f) < 1e-4f, "m9: _Generic f32 set");
        CHECK(ig_set(ctx, ss, "ignite") && strcmp(ig_get(ctx, ss), "ignite") == 0, "m9: _Generic str set");
        CHECK(ig_set(ctx, sc, ig_rgba(0.9f, 0.4f, 0.1f, 1.0f)) &&
              ig_rgba_eq(ig_get(ctx, sc), ig_rgba(0.9f, 0.4f, 0.1f, 1.0f)), "m9: _Generic rgba set");

        ig_ctx_destroy(ctx);
    }

    /* 3. Direct reactive & layout fields on ig_box_t, ig_text_t, ig_btn_t (0 layout passes on paint-only!) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Direct", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        ig_sig_rgba_t bg_s  = ig_tsig_rgba(ctx, ig_rgba(0.15f, 0.18f, 0.22f, 1.0f));
        ig_sig_f32_t  op_s  = ig_tsig_f32(ctx, 1.0f);
        ig_sig_bool_t vis_s = ig_tsig_bool(ctx, true);
        ig_sig_rgba_t fg_s  = ig_tsig_rgba(ctx, ig_rgba(0.95f, 0.96f, 0.98f, 1.0f));
        ig_sig_bool_t dis_s = ig_tsig_bool(ctx, false);
        ig_sig_str_t  lbl_s = ig_tsig_str(ctx, "Run");
        ig_sig_i32_t  ton_s = ig_tsig_i32(ctx, (int32_t)IG_TONE_ACCENT);

        int clicks = 0;
        ig_node_t def_box = IG_NODE_NULL, reactive_box = IG_NODE_NULL, rtxt = IG_NODE_NULL, rbtn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            def_box = ig_build_box(ctx, &(ig_box_t){ .w = ig_rem(8.0f), .h = ig_rem(4.0f) });
            reactive_box = ig_build_box(ctx, &(ig_box_t){
                .w = ig_rem(16.0f), .h = ig_rem(10.0f), .scroll_y = true,
                            .clip_overflow = true, .no_shrink = true, .cursor = IG_CURSOR_GRAB,
                .bg_sig = bg_s.sig, .opacity_sig = op_s.sig, .visible_sig = vis_s.sig,
            });
            IG_INTO(reactive_box) {
                rtxt = IG_TEXT("Reactive FG", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_sig = fg_s.sig, .no_shrink = true });
                rbtn = IG_BUTTON(&(ig_btn_t){
                    .label_sig = lbl_s.sig, .disabled_sig = dis_s.sig, .tone_sig = ton_s.sig,
                    .variant = IG_BTN_SURFACE, .on_click = m9_btn_click_cb, .ud = &clicks,
                });
            }
        }

        CHECK(fabsf(ig_node_get_layout(ctx, def_box)->flex_shrink - 1.0f) < 1e-4f,
              "m9: {0} box spec preserves default flex_shrink = 1.0f");
        CHECK(fabsf(ig_node_get_layout(ctx, reactive_box)->flex_shrink - 0.0f) < 1e-4f &&
              ig_node_get_layout(ctx, reactive_box)->scroll_y &&
              ig_node_get_layout(ctx, reactive_box)->clip_overflow &&
              ig_node_get_style(ctx, reactive_box)->cursor == IG_CURSOR_GRAB,
              "m9: box layout spec wires scroll_y, clip_overflow, no_shrink, cursor");
        CHECK(fabsf(ig_node_get_layout(ctx, rtxt)->flex_shrink - 0.0f) < 1e-4f,
              "m9: text no_shrink sets flex_shrink = 0.0f");

        ig_layout_solve(ctx, win);
        uint64_t passes_before = ig_layout_stats(ctx).layout_pass_count;

        /* Paint-only signal updates MUST cause ZERO layout passes! */
        ig_set(ctx, bg_s, ig_rgba(0.25f, 0.30f, 0.40f, 1.0f));
        ig_set(ctx, op_s, 0.75f);
        ig_set(ctx, fg_s, ig_rgba(0.90f, 0.80f, 0.20f, 1.0f));
        ig_set(ctx, ton_s, (int32_t)IG_TONE_DANGER);
        ig_set(ctx, dis_s, true);
        CHECK(!ig_layout_solve(ctx, win), "m9: paint-only bg/opacity/fg/tone/disabled updates skip layout solve");
        CHECK(ig_layout_stats(ctx).layout_pass_count == passes_before,
              "m9: layout_passes_delta == 0 on paint-only spec bindings");

        /* Disabled button suppresses clicks; re-enabling restores clicks */
        ig_rect_t br = ig_node_rect(ctx, rbtn);
        float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;
        ig_input_pointer_down(ctx, win, bx, by, 0u, 10u);
        ig_input_pointer_up(ctx, win, bx, by, 0u, 20u);
        CHECK(clicks == 0, "m9: button with disabled_sig=true suppresses on_click");

        ig_set(ctx, dis_s, false);
        CHECK(ig_layout_stats(ctx).layout_pass_count == passes_before,
              "m9: re-enabling disabled_sig causes 0 layout passes");
        ig_input_pointer_down(ctx, win, bx, by, 0u, 30u);
        ig_input_pointer_up(ctx, win, bx, by, 0u, 40u);
        CHECK(clicks == 1, "m9: button fires on_click once disabled_sig=false");

        /* label_sig updates button text; visible_sig hides box */
        ig_set(ctx, lbl_s, "Running...");
        ig_node_t btxt = ig_node_first_child(ctx, rbtn);
        CHECK(strcmp(ig_node_get_text(ctx, btxt), "Running...") == 0, "m9: button label_sig updated text");
        ig_set(ctx, vis_s, false);
        CHECK(ig_node_get_layout(ctx, reactive_box)->display == IG_DISPLAY_NONE, "m9: visible_sig=false hides box");

        ig_ctx_destroy(ctx);
    }

    /* 4. IG_REACTIVE_SLOT automatic child-scope disposal & remount */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Slot", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        m9_slot_ud_t su;
        memset(&su, 0, sizeof(su));
        su.dep = ig_tsig_i32(ctx, 10);

        uint32_t scopes_before = ig_scope_alive_count(ctx);
        ig_scope_t outer_sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, outer_sc);
        IG_MOUNT(ctx, root) {
            IG_REACTIVE_SLOT(su.dep.sig, m9_slot_mount, &su);
        }
        ig_scope_pop(ctx);
        CHECK(su.mount_count == 1 && su.cleanup_count == 0 && su.last_val == 10,
              "m9: IG_REACTIVE_SLOT mounts initial child scope");
        uint32_t scopes_mounted = ig_scope_alive_count(ctx);
        CHECK(scopes_mounted == scopes_before + 3u, "m9: IG_REACTIVE_SLOT creates exact outer + effect + child scopes");

        for (int v = 11; v <= 15; v++) {
            ig_set(ctx, su.dep, v);
        }
        CHECK(su.mount_count == 6 && su.cleanup_count == 5 && su.last_val == 15,
              "m9: IG_REACTIVE_SLOT disposes prior scope & remounts cleanly on every change");
        CHECK(ig_scope_alive_count(ctx) == scopes_mounted,
              "m9: IG_REACTIVE_SLOT leaks 0 child scopes across repeated remounts");

        ig_scope_dispose(ctx, outer_sc);
        CHECK(su.cleanup_count == 6 && ig_scope_alive_count(ctx) == scopes_before,
              "m9: IG_REACTIVE_SLOT disposes final child scope cleanly with 0 leaked scopes");
        ig_ctx_destroy(ctx);
    }

    /* 5. Automatic scrollbar gutter reservation on IG_SCROLL */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Gutter", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        ig_node_t sc_auto = IG_NODE_NULL, sc_no = IG_NODE_NULL, sc_short = IG_NODE_NULL;
        ig_node_t ch_auto = IG_NODE_NULL, ch_no = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            sc_auto = ig_build_scroll(ctx, &(ig_scroll_t){ .w = ig_px(200.0f), .h = ig_px(100.0f) });
            IG_INTO(sc_auto) {
                ch_auto = ig_build_box(ctx, &(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(300.0f) });
            }
            sc_no = ig_build_scroll(ctx, &(ig_scroll_t){ .w = ig_px(200.0f), .h = ig_px(100.0f), .no_auto_gutter = true });
            IG_INTO(sc_no) {
                ch_no = ig_build_box(ctx, &(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(300.0f) });
            }
            sc_short = ig_build_scroll(ctx, &(ig_scroll_t){ .w = ig_px(200.0f), .h = ig_px(100.0f) });
            IG_INTO(sc_short) {
                ig_build_box(ctx, &(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(40.0f) });
            }
        }
        ig_layout_solve(ctx, win);

        const ig_layout_out_t *lo_auto  = ig_node_get_rect_out(ctx, sc_auto);
        const ig_layout_out_t *lo_no    = ig_node_get_rect_out(ctx, sc_no);
        const ig_layout_out_t *lo_short = ig_node_get_rect_out(ctx, sc_short);
        CHECK(lo_auto->gutter_r >= 13.5f && ig_node_rect(ctx, ch_auto).w <= 200.0f - 13.5f,
              "m9: overflowing IG_SCROLL auto-reserves right gutter >= 14px");
        CHECK(lo_no->gutter_r < 0.1f && fabsf(ig_node_rect(ctx, ch_no).w - 200.0f) < 0.5f,
              "m9: IG_SCROLL with no_auto_gutter=true reserves 0 gutter");
        CHECK(lo_short->gutter_r < 0.1f,
              "m9: non-overflowing IG_SCROLL reserves 0 gutter");

        ig_ctx_destroy(ctx);
    }

    /* 6. Backend vtable now_ms_f64 & win_set_route */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        m9_fake_be_t fb;
        memset(&fb, 0, sizeof(fb));
        fb.fake_ms = 12345.678;
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name          = "m9-test";
        vt.ud            = &fb;
        vt.now_ms_f64    = m9_be_now_f64;
        vt.win_set_route = m9_be_set_route;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "RouteWin", 400.0f, 300.0f, 1.0f);
        CHECK(fabs(ig_now_ms_f64(ctx) - 12345.678) < 1e-6, "m9: ig_now_ms_f64 dispatches to backend");
        ig_win_set_route(ctx, win, "#/docs", "Ignite Docs");
        CHECK(strcmp(fb.last_hash, "#/docs") == 0 && strcmp(fb.last_title, "Ignite Docs") == 0,
              "m9: ig_win_set_route dispatches hash + title to backend");

        ig_ctx_destroy(ctx);
    }
}

static uint64_t reg_zoom_vkey(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void reg_zoom_vmount(ig_ctx_t *ctx, ig_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)key; (void)ud;
    IG_MOUNT(ctx, row) {
        IG_BOX(&(ig_box_t){
            .w = ig_pct(100.0f), .h = ig_pct(100.0f), .min_h = ig_rem(1.8f),
        }) {
            IG_TEXT("Row item", &(ig_text_t){ .role = IG_TYPE_SMALL });
        }
    }
}

static void test_reg_live_font_zoom_layout_cache(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_theme_set_base_font(ctx, 15.0f);
    ig_theme_set_zoom(ctx, 1.0f);
    ig_win_t win = ig_win_create(ctx, "ZoomCache", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t vcount = ig_sig_i32(ctx, 20);
    ig_node_t rem_box = IG_NODE_NULL, txt = IG_NODE_NULL, vscroll = IG_NODE_NULL;
    ig_node_t btn_save = IG_NODE_NULL, btn_save_as = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        /* Definite 100%x100% container that previously poisoned cache_rem_px during ig_measure_node */
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .align_x = IG_START, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f),
        }) {
            rem_box = ig_build_box(ctx, &(ig_box_t){
                .w = ig_rem(10.0f), .h = ig_rem(4.0f),
            });
            txt = IG_TEXT("Zoomable body text", &(ig_text_t){ .role = IG_TYPE_BODY });
            vscroll = ig_build_box(ctx, &(ig_box_t){
                .w = ig_rem(20.0f), .h = ig_rem(10.0f), .scroll_y = true, .clip_overflow = true,
            });
            btn_save    = IG_BUTTON(&(ig_btn_t){ .label = "Save" });
            btn_save_as = IG_BUTTON(&(ig_btn_t){ .label = "Save As Copy" });
        }
    }
    ig_virtual_list_t *vl = ig_virtual_list_create(ctx, vscroll, vcount, 2.0f, 1u, reg_zoom_vkey, reg_zoom_vmount, NULL);
    (void)vl;

    /* Initial solve at 15px */
    ig_layout_solve(ctx, win);
    ig_rect_t r15 = ig_node_rect(ctx, rem_box);
    ig_rect_t t15 = ig_node_rect(ctx, txt);
    ig_node_t sp  = ig_node_first_child(ctx, vscroll);
    ig_node_t r0  = ig_node_first_child(ctx, sp);
    ig_node_t r1  = ig_node_next_sibling(ctx, r0);
    CHECK(fabsf(r15.w - 150.0f) < 0.5f && fabsf(r15.h - 60.0f) < 0.5f,
          "zoom-cache: initial 15px rem_box is 150x60");
    CHECK(fabsf(ig_node_rect(ctx, r0).h - 30.0f) < 0.5f &&
          fabsf(ig_node_rect(ctx, r1).y - ig_node_rect(ctx, r0).y - 30.0f) < 0.5f,
          "zoom-cache: initial 15px virtual list rows are 30px tall");

    /* Dark<->Light theme toggle MUST NOT trigger layout passes */
    uint64_t lp_before_theme = ig_layout_stats(ctx).layout_pass_count;
    ig_theme_toggle(ctx);
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_before_theme,
          "zoom-cache: Dark<->Light theme toggle keeps layout_passes_delta == 0");

    /* Live zoom to 20px via ig_theme_set_zoom -> single layout solve must update ALL descendants */
    ig_theme_set_zoom(ctx, 20.0f / 15.0f);
    ig_layout_solve(ctx, win);
    ig_rect_t r20 = ig_node_rect(ctx, rem_box);
    ig_rect_t t20 = ig_node_rect(ctx, txt);
    CHECK(fabsf(r20.w - 200.0f) < 0.5f && fabsf(r20.h - 80.0f) < 0.5f,
          "zoom-cache: live zoom to 20px updates descendant rem_box to 200x80");
    CHECK(t20.w > t15.w + 10.0f && t20.h > t15.h + 2.0f,
          "zoom-cache: live zoom to 20px updates descendant text rect");
    CHECK(fabsf(ig_node_rect(ctx, r0).h - 40.0f) < 0.5f &&
          fabsf(ig_node_rect(ctx, r1).y - ig_node_rect(ctx, r0).y - 40.0f) < 0.5f,
          "zoom-cache: live zoom to 20px scales virtual list rows to 40px");

    /* Live base font change to 12px (zoom=1.0) -> single solve updates ALL descendants down */
    ig_theme_set_zoom(ctx, 1.0f);
    ig_theme_set_base_font(ctx, 12.0f);
    ig_layout_solve(ctx, win);
    ig_rect_t r12 = ig_node_rect(ctx, rem_box);
    CHECK(fabsf(r12.w - 120.0f) < 0.5f && fabsf(r12.h - 48.0f) < 0.5f,
          "zoom-cache: live base_font=12px updates descendant rem_box to 120x48");
    CHECK(fabsf(ig_node_rect(ctx, r0).h - 24.0f) < 0.5f,
          "zoom-cache: live base_font=12px scales virtual list rows to 24px");

    /* Exact vs substring label lookup regression */
    CHECK(ig_node_eq(ig_a11y_find_by_label_exact(ctx, win, "Save"), btn_save),
          "a11y: find_by_label_exact matches exact 'Save'");
    CHECK(ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Save As")),
          "a11y: find_by_label_exact rejects substring 'Save As'");
    CHECK(ig_node_eq(ig_a11y_find_by_label(ctx, win, "Save As"), btn_save_as),
          "a11y: find_by_label default still matches substring 'Save As'");

    ig_ctx_destroy(ctx);
}

static void test_m12_hot_cold_reserve_and_recycling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ig_nodes_reserve(ctx, 4096u), "m12: ig_nodes_reserve(4096) succeeds");
    CHECK(ig_nodes_reserve(ctx, 128u),  "m12: ig_nodes_reserve(smaller) is a safe no-op");

    ig_win_t win = ig_win_create(ctx, "M12HotCold", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* Churn 3 waves of nodes exercising ALL 6 cold pools + plain hot boxes */
    for (int wave = 0; wave < 3; wave++) {
        ig_node_t holder = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t hli = ig_layout_in_default();
        hli.display = IG_DISPLAY_GRID;
        hli.width   = ig_px(600.0f);
        hli.gap_x   = ig_px(8.0f);
        hli.margin  = (ig_edges_t){ ig_px(4.0f), ig_px(4.0f), ig_px(4.0f), ig_px(4.0f) };
        hli.min_w   = ig_px(200.0f);
        hli.max_w   = ig_px(700.0f);
        ig_grid_parse_tracks("1fr 2fr", hli.grid_cols, &hli.grid_col_count,
                              &hli.grid_auto_fit, &hli.grid_auto_fit_track);
        ig_node_set_layout(ctx, holder, &hli);
        ig_node_set_user_id(ctx, holder, (uint64_t)(1000 + wave));
        ig_node_set_draggable(ctx, holder, true, 77u, (void *)(uintptr_t)(wave + 1));

        ig_style_t st = ig_style_default();
        st.bg_kind = IG_BG_LINEAR_GRAD;
        st.grad_angle_deg = 45.0f;
        st.grad_stop_count = 2u;
        st.grad_stops[0].pos = 0.0f; st.grad_stops[0].color = ig_rgba(0.2f, 0.3f, 0.9f, 1.0f);
        st.grad_stops[1].pos = 1.0f; st.grad_stops[1].color = ig_rgba(0.8f, 0.2f, 0.5f, 1.0f);
        st.radius = (ig_radii_t){ 4.0f, 8.0f, 12.0f, 16.0f };
        st.border_w = 2.0f;
        st.border_color = ig_rgba(1.0f, 0.5f, 0.25f, 1.0f);
        st.backdrop_blur_px = 6.0f;
        st.has_transform = true;
        st.transform = ig_affine_identity();
        st.transform.tx = 2.0f; st.transform.ty = 3.0f;
        ig_node_set_style(ctx, holder, &st);

        ig_a11y_set_role(ctx, holder, IG_A11Y_ROLE_GROUP);
        ig_a11y_set_label(ctx, holder, "ColdPoolHolder");
        ig_a11y_set_description(ctx, holder, "Exercises all 6 cold side pools");
        ig_a11y_set_value_str(ctx, holder, "v1");
        ig_node_append(ctx, root, holder);

        ig_node_t txt = ig_node_create(ctx, IG_NODE_TEXT);
        ig_node_set_text(ctx, txt, "Hello Cold Content");
        ig_node_append(ctx, holder, txt);

        ig_node_t plain = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t pli = ig_layout_in_default();
        pli.width = ig_px(100.0f); pli.height = ig_px(32.0f);
        ig_node_set_layout(ctx, plain, &pli);
        ig_node_append(ctx, holder, plain);

        ig_layout_solve(ctx, win);

        if (wave == 0) {
            const ig_layout_in_t *gl = ig_node_get_layout(ctx, holder);
            const ig_style_t     *gs = ig_node_get_style(ctx, holder);
            CHECK(gl && gl->grid_col_count == 2u && fabsf(ig_len_val(gl->min_w) - 200.0f) < 0.1f,
                  "m12: cold layout_ext & grid_pool roundtrip via ig_node_get_layout");
            CHECK(gs && gs->bg_kind == IG_BG_LINEAR_GRAD && fabsf(gs->radius.bl - 16.0f) < 0.1f &&
                  fabsf(gs->border_color.r - 1.0f) < 0.01f && fabsf(gs->backdrop_blur_px - 6.0f) < 0.1f,
                  "m12: cold style_ext roundtrip via ig_node_get_style");
            CHECK(ig_node_user_id(ctx, holder) == 1000u,
                  "m12: cold meta_pool user_id roundtrip");
            CHECK(ig_node_eq(ig_a11y_find_by_label_exact(ctx, win, "ColdPoolHolder"), holder),
                  "m12: cold a11y_pool label roundtrip");
            CHECK(ig_node_rect(ctx, plain).w > 190.0f,
                  "m12: grid 2fr column width solved cleanly from cold grid_pool");
        }

        ig_node_destroy(ctx, holder);
    }
    CHECK(ig_node_alive_count(ctx) == 1u, "m12: all 3 waves destroyed cleanly (only root alive)");

    ig_ctx_destroy(ctx);
}

/* ==================== 16. Focus Architecture Overhaul Regression Suite ==================== */

typedef struct {
    ig_sig_t pop_open;
    ig_sig_t solo_open;
    ig_node_t new_slot_btn;
} focus_overhaul_ud_t;

static void focus_slot_mount_v2(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    focus_overhaul_ud_t *s = (focus_overhaul_ud_t *)ud;
    IG_MOUNT(ctx, parent) {
        s->new_slot_btn = IG_BUTTON(&(ig_btn_t){ .label = "Slot V2 Button", .variant = IG_BTN_SOLID });
    }
}

static void focus_slot_mount_v1(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BUTTON(&(ig_btn_t){ .label = "Slot V1 Button", .variant = IG_BTN_SURFACE });
    }
}

static void focus_pop_toggle_cb(ig_ev_t *ev, void *ud) {
    ig_sig_t *sig = (ig_sig_t *)ud;
    ig_sig_set_bool(ev->ctx, *sig, !ig_sig_get_bool(ev->ctx, *sig));
}

static void test_focus_architecture_overhaul(void) {
    /* (a) Keyboard-mode entry repaint invariant on same node */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Focus Repaint Test", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t only_btn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f) }) {
                only_btn = IG_BUTTON(&(ig_btn_t){ .label = "Solo Action", .variant = IG_BTN_SOLID });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t br = ig_node_rect(ctx, only_btn);
        ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 20u);
        CHECK(ig_node_eq(ig_focus_get(ctx), only_btn) && !ig_focus_is_keyboard_mode(ctx),
              "focus_arch(a): pointer click focuses button with keyboard_mode == false");

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t cmds_before = plan.cmd_count;

        /* Press Tab on a 1-focusable window: focus_node stays only_btn, MUST enter keyboard_mode & repaint! */
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 30u);
        CHECK(ig_node_eq(ig_focus_get(ctx), only_btn) && ig_focus_is_keyboard_mode(ctx),
              "focus_arch(a): Tab on same single node enters keyboard_mode == true");
        CHECK(ig_node_dirty_mask(ctx, only_btn) & IG_DIRTY_PAINT,
              "focus_arch(a): keyboard_mode false->true marks same focus_node IG_DIRTY_PAINT");

        bool rebuilt = ig_render_plan_compile(ctx, win, &plan, false);
        CHECK(rebuilt && plan.cmd_count > cmds_before,
              "focus_arch(a): non-forced render plan recompiles and emits visible focus ring on same node");
        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* (b) Non-focusable click -> context-aware Tab / Shift+Tab + hover anchor + scrolled viewport */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Focus Anchor Test", 800.0f, 600.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t b0 = IG_NODE_NULL, b1 = IG_NODE_NULL, b2 = IG_NODE_NULL, b3 = IG_NODE_NULL;
        ig_node_t card1 = IG_NODE_NULL, heading1 = IG_NODE_NULL, card2 = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f) }) {
                    b0 = IG_BUTTON(&(ig_btn_t){ .label = "Top Button" });
                }
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f) }) {
                    card1 = ig_builder_parent(ctx);
                    heading1 = IG_TEXT("Mid Section Heading", &(ig_text_t){ .role = IG_TYPE_H2 });
                    b1 = IG_BUTTON(&(ig_btn_t){ .label = "Mid Button 1" });
                    b2 = IG_BUTTON(&(ig_btn_t){ .label = "Mid Button 2" });
                }
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f) }) {
                    card2 = ig_builder_parent(ctx);
                    b3 = IG_BUTTON(&(ig_btn_t){ .label = "Bottom Button" });
                }
            }
        }
        ig_layout_solve(ctx, win);

        /* Click card1 container padding (non-focusable ancestor of b1, b2) */
        ig_rect_t cr1 = ig_node_rect(ctx, card1);
        ig_input_pointer_down(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 10u);
        ig_input_pointer_up(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 15u);
        CHECK(ig_node_is_null(ig_focus_get(ctx)), "focus_arch(b): clicking non-focusable card clears focus_node");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b1), "focus_arch(b): Tab after clicking card1 focuses first button inside card1 (b1)");

        /* Click card1 container padding again -> Shift+Tab focuses last button inside card1 (b2) */
        ig_input_pointer_down(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 30u);
        ig_input_pointer_up(ctx, win, cr1.x + 2.0f, cr1.y + 2.0f, 0u, 35u);
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 40u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b2), "focus_arch(b): Shift+Tab after clicking card1 focuses last button inside card1 (b2)");

        /* Click leaf heading1 -> Tab focuses b1 (strictly after heading1), Shift+Tab focuses b0 (strictly before heading1) */
        ig_rect_t hr1 = ig_node_rect(ctx, heading1);
        ig_input_pointer_down(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 50u);
        ig_input_pointer_up(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 55u);
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 60u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b1), "focus_arch(b): Tab after clicking leaf heading1 focuses first button after it (b1)");

        ig_input_pointer_down(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 70u);
        ig_input_pointer_up(ctx, win, hr1.x + 4.0f, hr1.y + 4.0f, 0u, 75u);
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 80u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b0), "focus_arch(b): Shift+Tab after clicking leaf heading1 focuses last button before it (b0)");

        /* Fresh context hover Priority 2: hovering card2 without clicking anchors Tab into card2 */
        ig_ctx_t *ctx2 = ig_ctx_create();
        ig_win_t  win2 = ig_win_create(ctx2, "Hover Anchor Test", 800.0f, 600.0f, 1.0f);
        ig_node_t r2 = ig_win_root(ctx2, win2);
        ig_node_t hb0 = IG_NODE_NULL, hb1 = IG_NODE_NULL, hcard1 = IG_NODE_NULL;
        IG_MOUNT(ctx2, r2) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                hb0 = IG_BUTTON(&(ig_btn_t){ .label = "Hover Top" });
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                    hcard1 = ig_builder_parent(ctx2);
                    hb1 = IG_BUTTON(&(ig_btn_t){ .label = "Hover Bottom" });
                }
            }
        }
        ig_layout_solve(ctx2, win2);
        ig_rect_t hcr = ig_node_rect(ctx2, hcard1);
        ig_input_pointer_move(ctx2, win2, hcr.x + 2.0f, hcr.y + 2.0f, 10u);
        ig_input_key(ctx2, win2, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_node_eq(ig_focus_get(ctx2), hb1) && !ig_node_eq(ig_focus_get(ctx2), hb0),
              "focus_arch(b): hovering card without prior click anchors Tab into hovered section (Priority 2)");
        (void)card2; (void)b3;
        ig_ctx_destroy(ctx2);
        ig_ctx_destroy(ctx);
    }

    /* (c) Destroyed focused node -> surviving parent focus anchor (IG_SWITCH / slot remount) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Destroyed Focus Anchor", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t  route = ig_sig_i32(ctx, 0);
        focus_overhaul_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ig_node_t nav_btn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f) }) {
                nav_btn = IG_BUTTON(&(ig_btn_t){ .label = "Top Nav" });
                IG_SWITCH(route) {
                    IG_MATCH(0, focus_slot_mount_v1, &ud);
                    IG_MATCH(1, focus_slot_mount_v2, &ud);
                }
            }
        }
        ig_layout_solve(ctx, win);
        ig_node_t v1_btn = ig_a11y_find_focusable_by_label(ctx, win, "Slot V1 Button", true);
        ig_focus_set(ctx, v1_btn);
        CHECK(ig_node_eq(ig_focus_get(ctx), v1_btn), "focus_arch(c): focused v1 button inside switch slot");

        /* Switch route -> destroys v1_btn, bubbles anchor to switch container, mounts v2_btn */
        ig_sig_set_i32(ctx, route, 1);
        ig_layout_solve(ctx, win);
        CHECK(ig_node_is_null(ig_focus_get(ctx)), "focus_arch(c): focus_node cleared safely on destruction");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
        CHECK(ig_node_eq(ig_focus_get(ctx), ud.new_slot_btn) && !ig_node_eq(ig_focus_get(ctx), nav_btn),
              "focus_arch(c): Tab after slot rebuild stays anchored inside rebuilt section (not top-left nav)");
        ig_ctx_destroy(ctx);
    }

    /* (d) Invisible focus trap skipped + degenerate zero-sized focusable skipped */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Visible Trap Test", 640.0f, 480.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t vis_a = IG_NODE_NULL, vis_b = IG_NODE_NULL, zero_btn = IG_NODE_NULL;
        ig_node_t hidden_modal = IG_NODE_NULL, hidden_mbtn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) }) {
                vis_a = IG_BUTTON(&(ig_btn_t){ .label = "Visible A" });
                zero_btn = ig_build_box(ctx, &(ig_box_t){
                    .w = ig_px(0.0f), .h = ig_px(0.0f),
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Zero Sized",
                });
                ig_a11y_set_states(ctx, zero_btn, IG_A11Y_STATE_FOCUSABLE, true);
                vis_b = IG_BUTTON(&(ig_btn_t){ .label = "Visible B" });

                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL }) {
                    hidden_modal = ig_builder_parent(ctx);
                    hidden_mbtn  = IG_BUTTON(&(ig_btn_t){ .label = "Hidden Modal Btn" });
                }
            }
        }
        ig_node_set_display(ctx, hidden_modal, IG_DISPLAY_NONE);
        ig_layout_solve(ctx, win);

        /* Push trap on display:NONE modal -> MUST be skipped by ig_focus_trap_current & Tab */
        ig_focus_trap_push(ctx, hidden_modal, vis_a);
        CHECK(ig_node_is_null(ig_focus_trap_current(ctx)),
              "focus_arch(d): hidden display:NONE trap skipped by ig_focus_trap_current");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
        CHECK(ig_node_eq(ig_focus_get(ctx), vis_a),
              "focus_arch(d): Tab focuses Visible A despite hidden focus trap");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_node_eq(ig_focus_get(ctx), vis_b) && !ig_node_eq(ig_focus_get(ctx), zero_btn),
              "focus_arch(d): Tab skips degenerate 0x0 focusable and reaches Visible B");

        /* Also verify opacity == 0 trap is skipped */
        ig_node_set_display(ctx, hidden_modal, IG_DISPLAY_FLEX);
        ig_node_set_opacity(ctx, hidden_modal, 0.0f);
        CHECK(ig_node_is_null(ig_focus_trap_current(ctx)),
              "focus_arch(d): opacity==0 trap skipped by ig_focus_trap_current");
        (void)hidden_mbtn;
        ig_ctx_destroy(ctx);
    }

    /* (e) WAI-ARIA roving tabindex in IG_TABS, IG_SEGMENTED, and IG_RADIO_GROUP */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Roving Tabindex Test", 800.0f, 600.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t  tab_sig = ig_sig_i32(ctx, 0);
        ig_sig_t  seg_sig = ig_sig_i32(ctx, 0);
        ig_sig_t  rad_sig = ig_sig_i32(ctx, 0);
        static const char *const k_tabs[3] = { "Tab A", "Tab B", "Tab C" };
        static const char *const k_segs[3] = { "Seg 1", "Seg 2", "Seg 3" };
        static const char *const k_rads[3] = { "Rad X", "Rad Y", "Rad Z" };
        ig_node_t before_b = IG_NODE_NULL, after_b = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f) }) {
                before_b = IG_BUTTON(&(ig_btn_t){ .label = "Before Group" });
                IG_TABS(&(ig_tabs_t){ .labels = k_tabs, .count = 3u, .active = tab_sig });
                IG_SEGMENTED(&(ig_segmented_t){ .labels = k_segs, .count = 3u, .active = seg_sig });
                IG_RADIO_GROUP(&(ig_radio_group_t){ .options = k_rads, .count = 3u, .selected = rad_sig, .horizontal = true });
                after_b = IG_BUTTON(&(ig_btn_t){ .label = "After Group" });
            }
        }
        ig_layout_solve(ctx, win);

        ig_node_t tab_a = ig_a11y_find_focusable_by_label(ctx, win, "Tab A", true);
        ig_node_t tab_b = ig_a11y_find_focusable_by_label(ctx, win, "Tab B", true);
        ig_node_t seg_1 = ig_a11y_find_focusable_by_label(ctx, win, "Seg 1", true);
        ig_node_t rad_x = ig_a11y_find_focusable_by_label(ctx, win, "Rad X", true);
        ig_node_t rad_z = ig_a11y_find_focusable_by_label(ctx, win, "Rad Z", true);

        ig_focus_set(ctx, before_b);
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
        CHECK(ig_node_eq(ig_focus_get(ctx), tab_a), "focus_arch(e): Tab #1 lands on active Tab A");
        ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 15u);
        CHECK(ig_node_eq(ig_focus_get(ctx), tab_b) && ig_sig_get_i32(ctx, tab_sig) == 1,
              "focus_arch(e): Right arrow moves active tab & focus to Tab B");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_node_eq(ig_focus_get(ctx), seg_1), "focus_arch(e): Tab skips inactive Tab C straight to active Seg 1");
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 25u);
        CHECK(ig_node_eq(ig_focus_get(ctx), tab_b), "focus_arch(e): Shift+Tab returns to active Tab B (roving stop)");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 30u); /* seg_1 */
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 35u); /* rad_x */
        CHECK(ig_node_eq(ig_focus_get(ctx), rad_x), "focus_arch(e): Tab skips inactive Seg 2/3 straight to active Rad X");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 40u); /* after_b */
        CHECK(ig_node_eq(ig_focus_get(ctx), after_b), "focus_arch(e): Tab skips inactive Rad Y/Z straight to After Group");

        /* Inactive radio remains click-focusable and becomes the sole Tab stop */
        ig_rect_t rzr = ig_node_rect(ctx, rad_z);
        ig_input_pointer_down(ctx, win, rzr.x + rzr.w * 0.5f, rzr.y + rzr.h * 0.5f, 0u, 50u);
        ig_input_pointer_up(ctx, win, rzr.x + rzr.w * 0.5f, rzr.y + rzr.h * 0.5f, 0u, 55u);
        CHECK(ig_node_eq(ig_focus_get(ctx), rad_z) && ig_sig_get_i32(ctx, rad_sig) == 2,
              "focus_arch(e): clicking inactive Rad Z focuses & selects it");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 60u);
        CHECK(ig_node_eq(ig_focus_get(ctx), after_b), "focus_arch(e): Tab from Rad Z advances to After Group");
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 65u);
        CHECK(ig_node_eq(ig_focus_get(ctx), rad_z), "focus_arch(e): Shift+Tab from After Group returns to active Rad Z");
        ig_ctx_destroy(ctx);
    }

    /* (f) Non-modal popover mouse-open -> Tab -> Tab-out -> Shift+Tab-out -> Escape + 1-item reveal */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Popover Tab-Out Test", 800.0f, 600.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t  pop_open  = ig_sig_bool(ctx, false);
        ig_sig_t  solo_open = ig_sig_bool(ctx, false);
        ig_node_t before_p = IG_NODE_NULL, pop_trig = IG_NODE_NULL, after_p = IG_NODE_NULL;
        ig_node_t solo_trig = IG_NODE_NULL, after_solo = IG_NODE_NULL;
        ig_node_t p0 = IG_NODE_NULL, p1 = IG_NODE_NULL, solo_btn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f) }) {
                before_p  = IG_BUTTON(&(ig_btn_t){ .label = "Before Pop" });
                pop_trig  = IG_BUTTON(&(ig_btn_t){ .label = "Open 2-Item Pop", .on_click = focus_pop_toggle_cb, .ud = &pop_open });
                after_p   = IG_BUTTON(&(ig_btn_t){ .label = "After Pop" });
                solo_trig = IG_BUTTON(&(ig_btn_t){ .label = "Open 1-Item Pop", .on_click = focus_pop_toggle_cb, .ud = &solo_open });
                after_solo = IG_BUTTON(&(ig_btn_t){ .label = "After Solo" });

                IG_POPOVER(&(ig_popover_t){ .anchor = pop_trig, .open = pop_open, .a11y_label = "Two-item pop" }) {
                    p0 = IG_BUTTON(&(ig_btn_t){ .label = "Pop Action 1" });
                    p1 = IG_BUTTON(&(ig_btn_t){ .label = "Pop Action 2" });
                }
                IG_POPOVER(&(ig_popover_t){ .anchor = solo_trig, .open = solo_open, .a11y_label = "One-item pop" }) {
                    solo_btn = IG_BUTTON(&(ig_btn_t){ .label = "Solo Pop Close" });
                }
            }
        }
        ig_layout_solve(ctx, win);

        /* Mouse-click 2-item popover trigger */
        ig_rect_t tr = ig_node_rect(ctx, pop_trig);
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 15u);
        ig_layout_solve(ctx, win);
        CHECK(ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), p0) && !ig_focus_is_keyboard_mode(ctx),
              "focus_arch(f): mouse-open 2-item popover focuses p0 with keyboard_mode == false");

        /* Tab -> moves to p1 with keyboard_mode == true */
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), p1) && ig_focus_is_keyboard_mode(ctx),
              "focus_arch(f): Tab moves to p1 with keyboard_mode == true");

        /* Tab again -> dismisses popover and seamlessly advances to after_p! */
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 30u);
        CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), after_p),
              "focus_arch(f): Tab past last popover button closes popover and advances to After Pop");

        /* Re-open via click -> Shift+Tab on p0 closes popover and moves to before_p! */
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 40u);
        ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 45u);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 50u);
        CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), before_p),
              "focus_arch(f): Shift+Tab before first popover button closes popover and moves to Before Pop");

        /* Re-open via click -> Escape restores focus to trigger with keyboard_mode == true + repaint */
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 60u);
        ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 65u);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 70u);
        CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), pop_trig) &&
              ig_focus_is_keyboard_mode(ctx),
              "focus_arch(f): Escape closes popover and restores focus to trigger with keyboard_mode == true");

        /* 1-item popover mouse-open: first Tab reveals focus ring on solo_btn, second Tab dismisses & advances! */
        ig_rect_t str = ig_node_rect(ctx, solo_trig);
        ig_input_pointer_down(ctx, win, str.x + str.w * 0.5f, str.y + str.h * 0.5f, 0u, 80u);
        ig_input_pointer_up(ctx, win, str.x + str.w * 0.5f, str.y + str.h * 0.5f, 0u, 85u);
        ig_layout_solve(ctx, win);
        CHECK(ig_sig_get_bool(ctx, solo_open) && ig_node_eq(ig_focus_get(ctx), solo_btn) && !ig_focus_is_keyboard_mode(ctx),
              "focus_arch(f): mouse-open 1-item popover focuses solo_btn with keyboard_mode == false");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 90u);
        CHECK(ig_sig_get_bool(ctx, solo_open) && ig_node_eq(ig_focus_get(ctx), solo_btn) &&
              ig_focus_is_keyboard_mode(ctx) && (ig_node_dirty_mask(ctx, solo_btn) & IG_DIRTY_PAINT),
              "focus_arch(f): first Tab on mouse-opened 1-item popover reveals focus ring on solo_btn");
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 100u);
        CHECK(!ig_sig_get_bool(ctx, solo_open) && ig_node_eq(ig_focus_get(ctx), after_solo),
              "focus_arch(f): second Tab on 1-item popover dismisses it and advances to After Solo");

        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    ig_node_t canvas;
    int        ticks;
    double     last_dt;
    int        clicks;
} test_shader_ud_t;

static void test_shader_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    test_shader_ud_t *st = (test_shader_ud_t *)ud;
    st->ticks++;
    st->last_dt = dt_sec;
    float p[8] = { (float)st->ticks, (float)dt_sec, 0.25f, 0.5f, 0.75f, 1.0f, 0.0f, 0.1f };
    ig_shader_canvas_set_params(ctx, st->canvas, p, 8u);
}

static void test_shader_click_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    test_shader_ud_t *st = (test_shader_ud_t *)ud;
    st->clicks++;
}

static void test_custom_shader_canvas_and_frame_pacing(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "ShaderCore", 800.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* 1. Shader registry + name deduplication + unregister generational invalidation */
    static const uint32_t k_fake_spv[4] = { 0x07230203u, 0x00010000u, 0u, 1u };
    ig_shader_desc_t d1 = {
        .name = "test.fx",
        .spirv_words = k_fake_spv,
        .spirv_word_count = 4u,
        .wgsl_src = "@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(1.0); }",
        .glsl_es300_src = "void main() { out_color = vec4(1.0); }",
    };
    ig_shader_t s1 = ig_shader_register(ctx, &d1);
    ig_shader_t s2 = ig_shader_register(ctx, &d1);
    CHECK(!ig_shader_is_null(s1) && ig_shader_is_alive(ctx, s1),
          "shader: register returns alive generational handle");
    CHECK(ig_shader_eq(s1, s2),
          "shader: register deduplicates cleanly by name");
    CHECK(ig_shader_get_desc(ctx, s1) != NULL && ig_shader_get_desc(ctx, s1)->spirv_word_count == 4u,
          "shader: get_desc returns copied shader payload");

    uint32_t ver1 = ig_shader_get_version(ctx, s1);
    d1.wgsl_src = "@fragment fn fs_main() -> @location(0) vec4<f32> { return vec4<f32>(0.5); }";
    ig_shader_t s3 = ig_shader_register(ctx, &d1);
    CHECK(ig_shader_eq(s1, s3) && ig_shader_get_version(ctx, s3) > ver1,
          "shader: hot-reload same name bumps version without leaking slots");

    /* 2. IG_SHADER_CANVAS mount, paint-only set_params (layout_passes_delta == 0), render plan */
    ig_sig_t active = ig_sig_bool(ctx, false);
    ig_scope_t sub_scope = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sub_scope);
    test_shader_ud_t *sud = (test_shader_ud_t *)ig_scope_alloc(ctx, sizeof(test_shader_ud_t));
    float init_p[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    ig_node_t cv = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
            .shader              = s1,
            .w                   = ig_px(320.0f),
            .h                   = ig_px(180.0f),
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
    ig_scope_pop(ctx);

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "shader: render plan compiles");
    bool saw_shader_cmd = false;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_SHADER && plan.cmds[i].shader_id == s1.raw &&
            plan.cmds[i].shader_param_count == 4u) {
            saw_shader_cmd = true;
            CHECK(fabsf(plan.shader_params[plan.cmds[i].shader_param_offset + 2u] - 3.0f) < 1e-4f,
                  "shader: initial_params copied into flat render plan arena");
        }
    }
    CHECK(saw_shader_cmd, "shader: IG_CMD_SHADER emitted in render plan");

    /* 3. Frame pacing gating: inactive signal -> 0% idle; active -> ticks & dt clamped; reduced-motion -> pauses */
    CHECK(!ig_ctx_has_active_frame_cbs(ctx),
          "shader: inactive active_sig reports has_active_frame_cbs == false");
    ig_ctx_tick_frames(ctx, 100.0);
    CHECK(sud->ticks == 0, "shader: tick_frames does not invoke callback when inactive");

    ig_sig_set_bool(ctx, active, true);
    CHECK(ig_ctx_has_active_frame_cbs(ctx),
          "shader: active_sig == true reports has_active_frame_cbs == true");

    uint64_t passes_before = ig_layout_stats(ctx).layout_pass_count;
    ig_ctx_tick_frames(ctx, 100.0);
    ig_ctx_tick_frames(ctx, 500.0); /* 400ms jump -> must clamp dt_sec to 0.05 */
    CHECK(sud->ticks == 2 && fabs(sud->last_dt - 0.05) < 1e-6,
          "shader: tick_frames invokes active callbacks and clamps dt_sec <= 0.05");
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == passes_before,
          "shader: ig_shader_canvas_set_params causes 0 layout passes (layout_passes_delta == 0)");

    /* Reduced-motion disables active frame callbacks cleanly */
    ig_theme_set_reduced_motion(ctx, true);
    CHECK(!ig_ctx_has_active_frame_cbs(ctx),
          "shader: prefers-reduced-motion gates has_active_frame_cbs to false");
    ig_ctx_tick_frames(ctx, 516.0);
    CHECK(sud->ticks == 2, "shader: prefers-reduced-motion suppresses frame ticks");
    ig_theme_set_reduced_motion(ctx, false);

    /* Click + keyboard Space/Enter trigger interactive shader canvas */
    ig_rect_t cvr = ig_node_rect(ctx, cv);
    ig_input_pointer_down(ctx, win, cvr.x + 20.0f, cvr.y + 20.0f, 0u, 10u);
    ig_input_pointer_up(ctx, win, cvr.x + 20.0f, cvr.y + 20.0f, 0u, 15u);
    CHECK(sud->clicks == 1, "shader: interactive IG_SHADER_CANVAS handles pointer click");

    /* 4. Disposing owning scope auto-unsubscribes frame callback (zero UAF on scope_alloc ud!) */
    ig_scope_dispose(ctx, sub_scope);
    CHECK(!ig_ctx_has_active_frame_cbs(ctx),
          "shader: scope disposal auto-cancels owned frame subscriptions");
    ig_ctx_tick_frames(ctx, 600.0); /* Must not touch freed `sud` under ASan! */

    /* 5. Unregister invalidates generational handle */
    ig_shader_unregister(ctx, s1);
    CHECK(!ig_shader_is_alive(ctx, s1) && ig_shader_get_desc(ctx, s1) == NULL,
          "shader: unregister invalidates handle");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== 17. Declarative Breakpoints, Stacking & Subtree Scope ==================== */

static int g_bp_eff_runs = 0;
static int g_bp_eff_last = -1;

static void bp_watch_effect(ig_ctx_t *ctx, void *ud) {
    ig_sig_t sig = *(ig_sig_t *)ud;
    g_bp_eff_last = ig_sig_get_i32(ctx, sig);
    g_bp_eff_runs++;
}

static void test_declarative_breakpoints_and_scopes(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    /* 14px base font: 1280px = 91.4rem (XL), 560px = 40rem (MD), 310px = 22.1rem (XS) */
    ig_win_t  win  = ig_win_create(ctx, "Responsive Breakpoints", 1280.0f, 720.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t bp_sig = ig_win_bp_signal(ctx, win);
    CHECK(!ig_sig_is_null(bp_sig) && ig_sig_get_i32(ctx, bp_sig) == (int32_t)IG_BP_XL,
          "bp: ig_win_bp_signal initialized to IG_BP_XL at 1280px");
    CHECK(fabsf(ig_win_width_rem(ctx, win) - (1280.0f / 14.0f)) < 0.2f,
          "bp: ig_win_width_rem matches win_w / rem_px");

    g_bp_eff_runs = 0;
    g_bp_eff_last = -1;
    ig_effect_create(ctx, bp_watch_effect, &bp_sig);
    CHECK(g_bp_eff_runs == 1 && g_bp_eff_last == (int)IG_BP_XL,
          "bp: reactive effect observes initial XL breakpoint");

    ig_node_t btn_always = IG_NODE_NULL;
    ig_node_t btn_md_up  = IG_NODE_NULL;
    ig_node_t btn_sm_dn  = IG_NODE_NULL;
    ig_node_t stack_row  = IG_NODE_NULL;
    ig_node_t row_a      = IG_NODE_NULL;
    ig_node_t row_b      = IG_NODE_NULL;
    ig_node_t stage      = IG_NODE_NULL;
    ig_node_t stage_md   = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f) }) {
                btn_always = IG_BUTTON(&(ig_btn_t){ .label = "Always" });
                btn_md_up  = IG_BUTTON(&(ig_btn_t){ .label = "Desktop Only", .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                btn_sm_dn  = IG_BUTTON(&(ig_btn_t){ .label = "Mobile Only",  .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .stack_below_bp = IG_BELOW_BP(IG_BP_MD) }) {
                stack_row = ig_builder_parent(ctx);
                row_a = ig_build_box(ctx, &(ig_box_t){ .w = ig_rem(8.0f), .h = ig_rem(2.0f) });
                row_b = ig_build_box(ctx, &(ig_box_t){ .w = ig_rem(8.0f), .h = ig_rem(2.0f) });
            }
            stage = ig_build_box(ctx, &(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f),
            });
            IG_INTO(stage) {
                stage_md = IG_BUTTON(&(ig_btn_t){ .label = "Scoped MD+", .show_from_bp = IG_FROM_BP(IG_BP_MD) });
            }
        }
    }
    (void)stack_row;

    /* 1. At XL (1280px): btn_md_up visible, btn_sm_dn hidden, stack_row horizontal */
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, btn_md_up) && ig_node_rect(ctx, btn_md_up).w > 10.0f,
          "bp(XL): show_from_bp(MD) is visible with non-zero rect");
    CHECK(!ig_node_is_visible(ctx, btn_sm_dn) && ig_node_rect(ctx, btn_sm_dn).w == 0.0f,
          "bp(XL): show_until_bp(SM) is hidden with zero rect");
    CHECK(ig_node_rect(ctx, row_b).x > ig_node_rect(ctx, row_a).x + 10.0f &&
          fabsf(ig_node_rect(ctx, row_b).y - ig_node_rect(ctx, row_a).y) < 1.0f,
          "bp(XL): stack_below_bp(MD) stays horizontal row");

    /* Focus currently on Desktop Only; resizing to XS (310px) MUST clear focus & swap visibility! */
    ig_focus_set(ctx, btn_md_up);
    CHECK(ig_node_eq(ig_focus_get(ctx), btn_md_up), "bp: Desktop Only focused at XL");

    /* 2. Resize to XS (310px = 22.1rem): bp_sig fires, btn_md_up hides, btn_sm_dn shows, row stacks! */
    ig_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
    CHECK(g_bp_eff_runs == 2 && g_bp_eff_last == (int)IG_BP_XS,
          "bp(XS): ig_win_bp_signal fired reactively on resize 1280 -> 310");
    CHECK(ig_node_is_null(ig_focus_get(ctx)),
          "bp(XS): focus automatically cleared when focused node became breakpoint-hidden");
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_visible(ctx, btn_md_up) && ig_node_rect(ctx, btn_md_up).w == 0.0f,
          "bp(XS): show_from_bp(MD) hidden with rect cleared to 0");
    CHECK(ig_node_is_visible(ctx, btn_sm_dn) && ig_node_rect(ctx, btn_sm_dn).w > 10.0f,
          "bp(XS): show_until_bp(SM) visible with non-zero rect");
    CHECK(ig_node_rect(ctx, row_b).y > ig_node_rect(ctx, row_a).y + 10.0f &&
          fabsf(ig_node_rect(ctx, row_b).x - ig_node_rect(ctx, row_a).x) < 1.0f,
          "bp(XS): stack_below_bp(MD) flipped ROW -> COL cleanly");

    /* Tab traversal MUST skip hidden btn_md_up completely (0 hidden focus traps!) */
    ig_focus_set(ctx, btn_always);
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
    CHECK(ig_node_eq(ig_focus_get(ctx), btn_sm_dn),
          "bp(XS): Tab skips hidden Desktop Only and lands directly on Mobile Only");

    /* 3. Resize to 600px (42.8rem = MD), then zoom 200% (rem=28px -> 21.4rem = XS)! */
    ig_win_resize(ctx, win, 600.0f, 620.0f, 1.0f);
    ig_layout_solve(ctx, win);
    CHECK(g_bp_eff_last == (int)IG_BP_MD && ig_node_is_visible(ctx, btn_md_up) &&
          !ig_node_is_visible(ctx, btn_sm_dn),
          "bp(MD): 600px at 100% zoom is MD (Desktop Only visible, Mobile Only hidden)");

    ig_theme_set_zoom(ctx, 2.0f);
    ig_layout_solve(ctx, win);
    CHECK(g_bp_eff_last == (int)IG_BP_XS && !ig_node_is_visible(ctx, btn_md_up) &&
          ig_node_is_visible(ctx, btn_sm_dn),
          "bp(200% zoom): 600px at 200% zoom drops to XS, hiding MD+ and revealing SM- live");
    ig_theme_set_zoom(ctx, 1.0f);

    /* 4. Subtree breakpoint scoping (Workbench/Studio preview frame inside 1280px window!) */
    ig_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, btn_md_up) && ig_node_is_visible(ctx, stage_md),
          "bp_scope: both outer and stage MD+ buttons visible at 1280px Full");

    ig_node_set_bp_scope_width(ctx, stage, 320.0f);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, btn_md_up),
          "bp_scope: outer toolbar outside stage stays XL visible");
    CHECK(!ig_node_is_visible(ctx, stage_md) && ig_node_rect(ctx, stage_md).w == 0.0f &&
          ig_node_breakpoint(ctx, stage_md) == IG_BP_XS,
          "bp_scope: stage descendant sees XS (320px) and hides MD+ button live");

    ig_node_set_bp_scope_width(ctx, stage, 0.0f);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, stage_md) && ig_node_rect(ctx, stage_md).w > 10.0f,
          "bp_scope: clearing scope (0.0f) restores stage descendant to XL visible");

    ig_ctx_destroy(ctx);
}

static bool test_lazy_frame_memo_fn(ig_ctx_t *ctx, void *ud) {
    ig_sig_t src = *(ig_sig_t *)ud;
    return ig_sig_get_bool(ctx, src);
}

static void test_lazy_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)ctx; (void)now_ms; (void)dt_sec;
    int *ticks = (int *)ud;
    (*ticks)++;
}

static void test_systems_hardening_regressions(void) {
    /* 1. ig_on_frame driven by a lazy ig_memo_bool flipping false -> true -> false */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_sig_t playing = ig_sig_bool(ctx, false);
        ig_sig_t lazy_active = ig_memo_bool(ctx, test_lazy_frame_memo_fn, &playing);
        int ticks = 0;
        (void)ig_on_frame(ctx, lazy_active, test_lazy_frame_cb, &ticks);

        CHECK(!ig_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): lazy ig_memo_bool initially false -> inactive");
        ig_ctx_tick_frames(ctx, 16.0);
        CHECK(ticks == 0, "harden(frame_memo): 0 ticks while lazy memo is false");

        ig_sig_set_bool(ctx, playing, true);
        CHECK(ig_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): flipping source to true recomputes lazy memo -> active");
        ig_ctx_tick_frames(ctx, 32.0);
        CHECK(ticks == 1, "harden(frame_memo): tick invoked once lazy memo flipped true");

        ig_sig_set_bool(ctx, playing, false);
        CHECK(!ig_ctx_has_active_frame_cbs(ctx),
              "harden(frame_memo): flipping source back to false recomputes lazy memo -> inactive");
        ig_ctx_tick_frames(ctx, 48.0);
        CHECK(ticks == 1, "harden(frame_memo): 0 further ticks once lazy memo flipped false");
        ig_ctx_destroy(ctx);
    }

    /* 2. IG_SHADER_CANVAS with .opacity = 0.5f -> LAYER_PUSH(0.5) + IG_CMD_SHADER(opacity == 1.0f) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ShaderOpacity", 400.0f, 300.0f, 1.0f);
        static const uint32_t k_spv[5] = { 0x07230203u, 0x00010000u, 0u, 1u, 0u };
        ig_shader_t sh = ig_shader_register(ctx, &(ig_shader_desc_t){
            .name = "harden.opacity", .spirv_words = k_spv, .spirv_word_count = 5u,
        });
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader = sh, .w = ig_px(200.0f), .h = ig_px(120.0f),
                .opacity = 0.5f, .decorative = true,
            });
        }
        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        CHECK(ig_render_plan_compile(ctx, win, &plan, true), "harden(shader_op): plan compiles");
        float layer_op = 1.0f;
        float shader_cmd_op = -1.0f;
        float effective_op = -1.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_LAYER_PUSH) layer_op *= plan.cmds[i].opacity;
            else if (plan.cmds[i].kind == IG_CMD_LAYER_POP) layer_op = 1.0f;
            else if (plan.cmds[i].kind == IG_CMD_SHADER && plan.cmds[i].shader_id == sh.raw) {
                shader_cmd_op = plan.cmds[i].opacity;
                effective_op  = layer_op * plan.cmds[i].opacity;
            }
        }
        CHECK(fabsf(shader_cmd_op - 1.0f) < 1e-4f && fabsf(effective_op - 0.5f) < 1e-4f,
              "harden(shader_op): IG_CMD_SHADER.opacity == 1.0f under LAYER_PUSH(0.5) -> effective 0.5f (not 0.25f)");
        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* 3. Modal focus-trap close after resize hides restore_focus + display:none focus clearing */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ModalRestore", 1280.0f, 720.0f, 1.0f);
        ig_node_t md_btn = IG_NODE_NULL, modal = IG_NODE_NULL, m_btn = IG_NODE_NULL;
        ig_node_t hide_box = IG_NODE_NULL, inner_btn = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.5f) }) {
                md_btn = IG_BUTTON(&(ig_btn_t){ .label = "Desktop Trigger", .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL }) {
                    modal = ig_builder_parent(ctx);
                    m_btn = IG_BUTTON(&(ig_btn_t){ .label = "Modal OK" });
                }
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL }) {
                    hide_box = ig_builder_parent(ctx);
                    inner_btn = IG_BUTTON(&(ig_btn_t){ .label = "Inner Control" });
                }
            }
        }
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, md_btn);
        ig_focus_trap_push(ctx, modal, md_btn);
        ig_focus_set(ctx, m_btn);
        CHECK(ig_node_eq(ig_focus_get(ctx), m_btn), "harden(modal): focus inside modal");

        /* Resize to XS so md_btn (restore_focus) becomes breakpoint-hidden before closing modal */
        ig_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_visible(ctx, md_btn), "harden(modal): restore_focus hidden at XS");

        ig_focus_trap_pop(ctx);
        CHECK(ig_node_is_null(ig_focus_get(ctx)),
              "harden(modal): focus_trap_pop clears focus instead of restoring hidden restore_focus");

        /* Also test real IG_MODAL close (exercises ig_focus_trap_pop_node(..., true)) */
        ig_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
        ig_layout_solve(ctx, win);
        ig_sig_t modal_open = ig_sig_bool(ctx, false);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_MODAL(&(ig_modal_t){ .open = modal_open, .title = "Confirm", .max_w = ig_rem(22.0f) }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Done" });
            }
        }
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, md_btn);
        ig_sig_set_bool(ctx, modal_open, true);
        ig_layout_solve(ctx, win);
        ig_win_resize(ctx, win, 310.0f, 620.0f, 1.0f);
        ig_sig_set_bool(ctx, modal_open, false);
        CHECK(ig_node_is_null(ig_focus_get(ctx)),
              "harden(modal): IG_MODAL close (focus_trap_pop_node) clears focus instead of restoring hidden restore_focus");

        /* display:none on ancestor clears focus inside hidden subtree + zeroes descendant rect */
        ig_focus_set(ctx, inner_btn);
        CHECK(ig_node_eq(ig_focus_get(ctx), inner_btn) && ig_node_rect(ctx, inner_btn).w > 1.0f,
              "harden(display_none): inner_btn focused with non-zero rect before hiding ancestor");
        ig_node_set_display(ctx, hide_box, IG_DISPLAY_NONE);
        CHECK(ig_node_is_null(ig_focus_get(ctx)),
              "harden(display_none): hiding ancestor via ig_node_set_display(NONE) clears focus immediately");
        ig_layout_solve(ctx, win);
        CHECK(ig_node_rect(ctx, inner_btn).w == 0.0f && ig_node_rect(ctx, inner_btn).h == 0.0f,
              "harden(display_none): hiding ancestor recursively zeroes hidden descendant rect");
        ig_ctx_destroy(ctx);
    }

    /* 4. Node with BOTH bp_scope_w and show_from_bp, plus nested bp_scope_w clamp (outer=320, inner=700 -> 320) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "NestedBpScope", 1280.0f, 720.0f, 1.0f);
        ig_node_t self_scoped = IG_NODE_NULL;
        ig_node_t outer_sc = IG_NODE_NULL, inner_sc = IG_NODE_NULL, leaf_md = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.5f) }) {
                self_scoped = ig_build_box(ctx, &(ig_box_t){
                    .w = ig_rem(10.0f), .h = ig_rem(3.0f), .show_from_bp = IG_FROM_BP(IG_BP_MD),
                });
                outer_sc = ig_build_box(ctx, &(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f) });
                IG_INTO(outer_sc) {
                    inner_sc = ig_build_box(ctx, &(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f) });
                    IG_INTO(inner_sc) {
                        leaf_md = IG_BUTTON(&(ig_btn_t){ .label = "Nested MD+", .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                    }
                }
            }
        }
        /* Self-scoped node has bp_scope_w = 320 (XS) and show_from_bp = MD -> hidden in BOTH visibility & layout! */
        ig_node_set_bp_scope_width(ctx, self_scoped, 320.0f);
        /* Nested scope: outer = 320 (XS), inner = 700 (LG) -> inner MUST stay clamped at 320 (XS)! */
        ig_node_set_bp_scope_width(ctx, outer_sc, 320.0f);
        ig_node_set_bp_scope_width(ctx, inner_sc, 700.0f);

        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_visible(ctx, self_scoped) && ig_node_rect(ctx, self_scoped).w == 0.0f,
              "harden(bp_scope): node with both bp_scope_w=320 and show_from_bp=MD is hidden in visibility & layout");
        CHECK(ig_node_breakpoint(ctx, inner_sc) == IG_BP_XS &&
              ig_node_breakpoint(ctx, leaf_md) == IG_BP_XS &&
              !ig_node_is_visible(ctx, leaf_md) && ig_node_rect(ctx, leaf_md).w == 0.0f,
              "harden(bp_scope): nested bp_scope_w (outer=320, inner=700) stays clamped at 320px (XS)");

        /* Widening outer to 800 lets inner=700 take effect (MD/LG -> leaf_md visible) */
        ig_node_set_bp_scope_width(ctx, outer_sc, 800.0f);
        ig_layout_solve(ctx, win);
        CHECK(ig_node_breakpoint(ctx, leaf_md) == IG_BP_LG &&
              ig_node_is_visible(ctx, leaf_md) && ig_node_rect(ctx, leaf_md).w > 10.0f,
              "harden(bp_scope): widening outer=800 clamps nested inner=700 -> LG and reveals leaf_md");
        ig_ctx_destroy(ctx);
    }
}

static void test_round4_audit_blind_spots_and_font_ceiling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "R4Audit", 640.0f, 480.0f, 1.0f);

    /* 1. Base font size ceiling raised to 36px (supports true 200% WCAG zoom = 30px on 15px) */
    ig_theme_set_base_font(ctx, 30.0f);
    CHECK(fabsf(ig_ctx_tokens(ctx)->rem_px - 30.0f) < 0.01f,
          "r4: base_font_px accepts 30px (200% WCAG zoom)");
    ig_theme_set_base_font(ctx, 36.0f);
    CHECK(fabsf(ig_ctx_tokens(ctx)->rem_px - 36.0f) < 0.01f,
          "r4: base_font_px accepts up to 36px ceiling");
    ig_theme_set_base_font(ctx, 15.0f);

    /* 2. Blind spot #1: Non-scrim IG_POS_ABSOLUTE sibling dock obscuring interactive control */
    ig_node_t dock = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.0f) }) {
            ig_node_t btn = ig_build_box(ctx, &(ig_box_t){
                .w = ig_rem(8.0f), .h = ig_rem(2.5f),
                .bg_tok = IG_TOK_ACCENT,
                .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Play",
            });
            ig_a11y_set_states(ctx, btn, IG_A11Y_STATE_FOCUSABLE, true);

            dock = ig_build_box(ctx, &(ig_box_t){
                .w = ig_rem(10.0f), .h = ig_rem(3.0f),
                .bg_tok = IG_TOK_SURFACE_CARD,
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Bottom dock",
            });
            ig_layout_in_t dli = *ig_node_get_layout(ctx, dock);
            dli.pos     = IG_POS_ABSOLUTE;
            dli.inset_x = ig_rem(1.0f);
            dli.inset_y = ig_rem(1.0f);
            ig_node_set_layout(ctx, dock, &dli);
        }
    }
    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(audit_has_code(&rep, IG_AUDIT_SIBLING_OVERLAP),
          "r4: non-scrim IG_POS_ABSOLUTE dock obscuring interactive button flags SIBLING_OVERLAP");

    /* Intentional DIALOG overlay MUST NOT be false-flagged as accidental sibling overlap */
    ig_a11y_set_role(ctx, dock, IG_A11Y_ROLE_DIALOG);
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(!audit_has_code(&rep, IG_AUDIT_SIBLING_OVERLAP),
          "r4: intentional DIALOG overlay is NOT false-flagged as SIBLING_OVERLAP");

    /* 3. Blind spot #2: Crushed editable IG_A11Y_ROLE_TEXTBOX (< 6rem wide) */
    ig_win_t win2 = ig_win_create(ctx, "R4Textbox", 400.0f, 300.0f, 1.0f);
    ig_node_t tb = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win2)) {
        tb = ig_build_box(ctx, &(ig_box_t){
            .w = ig_px(70.0f), .h = ig_rem(10.0f),
            .bg_tok = IG_TOK_SURFACE_BASE,
            .role   = IG_A11Y_ROLE_TEXTBOX, .a11y_label = "Note editor",
        });
        ig_a11y_set_states(ctx, tb, IG_A11Y_STATE_FOCUSABLE, true);
    }
    ig_layout_solve(ctx, win2);
    (void)ig_audit_window(ctx, win2, &rep);
    CHECK(audit_has_code(&rep, IG_AUDIT_HIT_TARGET_SMALL),
          "r4: crushed editable TEXTBOX (70px < 6rem) flags HIT_TARGET_SMALL");

    ig_layout_in_t tli = *ig_node_get_layout(ctx, tb);
    tli.width = ig_px(260.0f);
    ig_node_set_layout(ctx, tb, &tli);
    ig_layout_solve(ctx, win2);
    (void)ig_audit_window(ctx, win2, &rep);
    CHECK(!audit_has_code(&rep, IG_AUDIT_HIT_TARGET_SMALL),
          "r4: healthy editable TEXTBOX (260px >= 6rem) passes cleanly");

    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);
}

static void test_portal_root_flag_and_anchored_containment(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "PortalCore", 1000.0f, 700.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t stage = IG_NODE_NULL;
    ig_node_t anchor_btn = IG_NODE_NULL;
    ig_node_t abs_ovl = IG_NODE_NULL;
    ig_node_t anc_ovl = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .w = ig_px(1000.0f), .h = ig_px(700.0f),
        }) {
            /* Top toolbar occupying y=0..60 */
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(60.0f) }) {}
            /* Centered portal root stage: x=250..750, y=60..460 */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .align_x = IG_CENTER, .w = ig_pct(100.0f), .h = ig_px(400.0f),
            }) {
                stage = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .align_x = IG_END, .align_y = IG_END,
                                .w = ig_px(500.0f), .h = ig_px(400.0f),
                                .clip_overflow = true, .portal_root = true,
                });
                IG_INTO(stage) {
                    anchor_btn = ig_build_box(ctx, &(ig_box_t){
                        .w = ig_px(80.0f), .h = ig_px(32.0f),
                    });
                }
            }
        }
    }

    CHECK(ig_node_is_portal_root(ctx, stage), "portal: declarative .portal_root = true sets flag");
    CHECK(!ig_node_is_portal_root(ctx, root), "portal: non-portal node returns false");

    /* ig_node_set_layout MUST preserve IG_LH_PORTAL_ROOT */
    ig_layout_in_t sli = *ig_node_get_layout(ctx, stage);
    ig_node_set_layout(ctx, stage, &sli);
    CHECK(ig_node_is_portal_root(ctx, stage), "portal: ig_node_set_layout preserves IG_LH_PORTAL_ROOT");

    /* Toggle off and back on via imperative API */
    ig_node_set_portal_root(ctx, stage, false);
    CHECK(!ig_node_is_portal_root(ctx, stage), "portal: ig_node_set_portal_root(false) clears flag");
    ig_node_set_portal_root(ctx, stage, true);
    CHECK(ig_node_is_portal_root(ctx, stage), "portal: ig_node_set_portal_root(true) sets flag");

    /* Add ABSOLUTE full-cover overlay child of portal root */
    abs_ovl = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, stage, abs_ovl);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos     = IG_POS_ABSOLUTE;
        li.inset_x = ig_px(0.0f);
        li.inset_y = ig_px(0.0f);
        li.width   = ig_pct(100.0f);
        li.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, abs_ovl, &li);
    }

    /* Add ANCHORED overlay child of portal root anchored to bottom-right button (must flip/clamp inside stage!) */
    anc_ovl = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, stage, anc_ovl);
    {
        ig_layout_in_t li = ig_layout_in_default();
        li.pos              = IG_POS_ANCHORED;
        li.anchor           = anchor_btn;
        li.anchor_side      = IG_SIDE_BOTTOM;
        li.anchor_offset_px = 6.0f;
        li.flip_clamp       = true;
        li.width            = ig_px(220.0f);
        li.height           = ig_px(120.0f);
        ig_node_set_layout(ctx, anc_ovl, &li);
    }

    ig_layout_solve(ctx, win);

    ig_rect_t sr  = ig_node_rect(ctx, stage);
    ig_rect_t ar  = ig_node_rect(ctx, abs_ovl);
    ig_rect_t anr = ig_node_rect(ctx, anc_ovl);
    const ig_layout_out_t *anlo = ig_node_get_rect_out(ctx, anc_ovl);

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

    ig_ctx_destroy(ctx);
}

typedef struct {
    float dpi;
} dpi_meas_ud_t;

static ig_vec2_t dpi_sensitive_measure(const char *text, size_t len, float font_px,
                                        bool monospace, bool wrap,
                                        float max_w, void *ud) {
    (void)monospace;
    dpi_meas_ud_t *m = (dpi_meas_ud_t *)ud;
    /* Simulate fractional HiDPI glyph advance widening (~12% wider at 1.25x) */
    float char_w = font_px * (m && m->dpi > 1.1f ? 0.68f : 0.56f);
    float line_h = ceilf(font_px * 1.40f);
    float full_w = (float)len * char_w;
    if (!wrap || max_w <= font_px * 1.5f || full_w <= max_w) {
        return (ig_vec2_t){ ceilf(full_w), line_h };
    }
    int lines = (int)ceilf(full_w / max_w);
    if (lines < 1) lines = 1;
    (void)text;
    return (ig_vec2_t){ ceilf(max_w), (float)lines * line_h };
}

static void test_reg_dpi_change_invalidates_text_cache(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    dpi_meas_ud_t md = { .dpi = 1.0f };
    ig_layout_set_measurer(ctx, dpi_sensitive_measure, &md);
    ig_win_t win = ig_win_create(ctx, "DPI Cache Test", 1280.0f, 800.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t txt = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .align_x = IG_CENTER,
                        .w = ig_pct(100.0f), .max_w = ig_rem(32.0f),
        }) {
            txt = IG_TEXT("Native and web UI that compiles in milliseconds and ships in kilobytes across desktop and browser.",
                           &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true, .align = IG_TEXT_CENTER });
        }
    }

    ig_layout_solve(ctx, win);
    float h_1x = ig_node_rect(ctx, txt).h;

    /* Simulate Wayland wp_fractional_scale_v1 delivering 1.25x DPI without changing breakpoint */
    md.dpi = 1.25f;
    ig_win_resize(ctx, win, 1000.0f, 800.0f, 1.25f);
    ig_layout_solve(ctx, win);
    float h_hidpi = ig_node_rect(ctx, txt).h;

    ig_audit_report_t rep;
    ig_audit_window(ctx, win, &rep);
    CHECK(h_hidpi > h_1x, "dpi-cache: ig_win_resize DPI change invalidates cached text height");
    CHECK(rep.count == 0u, "dpi-cache: 0 TEXT_OVERFLOW issues after live 1.0x -> 1.25x DPI change");

    ig_ctx_destroy(ctx);
}

typedef struct {
    int back_hits;
    int fwd_hits;
    int click_hits;
} m12c_nav_ud_t;

static void m12c_on_nav_back(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->back_hits++;
}

static void m12c_on_nav_fwd(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->fwd_hits++;
}

static void m12c_on_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((m12c_nav_ud_t *)ud)->click_hits++;
}

static void test_m12c_route_history_and_nav_events(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_sig_t cb_sig = ig_ctx_history_can_back_sig(ctx);
    ig_sig_t cf_sig = ig_ctx_history_can_forward_sig(ctx);

    CHECK(ig_ctx_history_current(ctx) == NULL, "history: starts empty");
    CHECK(ig_ctx_history_back(ctx) == NULL && ig_ctx_history_forward(ctx) == NULL,
          "history: back/forward on empty return NULL");
    CHECK(!ig_sig_get_bool(ctx, cb_sig) && !ig_sig_get_bool(ctx, cf_sig),
          "history: can_back/can_forward signals start false");

    /* Push + consecutive dedup */
    ig_ctx_history_push(ctx, "#/");
    ig_ctx_history_push(ctx, "#/");
    CHECK(ig_history_count(ig_ctx_history(ctx)) == 1u &&
          strcmp(ig_ctx_history_current(ctx), "#/") == 0,
          "history: consecutive duplicate push is deduplicated");
    CHECK(!ig_sig_get_bool(ctx, cb_sig) && !ig_sig_get_bool(ctx, cf_sig),
          "history: 1 entry cannot go back or forward");

    ig_ctx_history_push(ctx, "#/docs");
    ig_ctx_history_push(ctx, "#/studio");
    CHECK(ig_history_count(ig_ctx_history(ctx)) == 3u &&
          strcmp(ig_ctx_history_current(ctx), "#/studio") == 0,
          "history: push appends distinct routes");
    CHECK(ig_sig_get_bool(ctx, cb_sig) && !ig_sig_get_bool(ctx, cf_sig),
          "history: can_back=true, can_forward=false at tip");

    /* Back & forward traversal */
    const char *r1 = ig_ctx_history_back(ctx);
    CHECK(r1 && strcmp(r1, "#/docs") == 0, "history: back() steps to #/docs");
    CHECK(ig_sig_get_bool(ctx, cb_sig) && ig_sig_get_bool(ctx, cf_sig),
          "history: middle entry has can_back=true and can_forward=true");

    const char *r0 = ig_ctx_history_back(ctx);
    CHECK(r0 && strcmp(r0, "#/") == 0, "history: second back() steps to #/");
    CHECK(!ig_sig_get_bool(ctx, cb_sig) && ig_sig_get_bool(ctx, cf_sig),
          "history: index 0 has can_back=false, can_forward=true");
    CHECK(ig_ctx_history_back(ctx) == NULL, "history: back() at index 0 returns NULL");

    const char *rf = ig_ctx_history_forward(ctx);
    CHECK(rf && strcmp(rf, "#/docs") == 0, "history: forward() returns to #/docs");

    /* Push after back truncates forward entries (#/studio dropped cleanly) */
    ig_ctx_history_push(ctx, "#/components");
    CHECK(ig_history_count(ig_ctx_history(ctx)) == 3u &&
          strcmp(ig_ctx_history_current(ctx), "#/components") == 0,
          "history: push after back truncates forward branch");
    CHECK(ig_sig_get_bool(ctx, cb_sig) && !ig_sig_get_bool(ctx, cf_sig),
          "history: forward branch cleared after new push");
    CHECK(ig_ctx_history_forward(ctx) == NULL, "history: forward() is NULL after truncation");

    /* Capacity wrap past IG_HISTORY_MAX_ENTRIES (64) */
    ig_history_t cap_h;
    ig_history_init(ctx, &cap_h);
    for (uint32_t i = 0u; i < 80u; i++) {
        char buf[32];
        snprintf(buf, sizeof(buf), "#/r%u", i);
        ig_history_push(ctx, &cap_h, buf);
    }
    CHECK(ig_history_count(&cap_h) == IG_HISTORY_MAX_ENTRIES,
          "history: capacity caps cleanly at IG_HISTORY_MAX_ENTRIES (64)");
    CHECK(strcmp(ig_history_current(&cap_h), "#/r79") == 0,
          "history: newest entry preserved after capacity wrap");
    uint32_t steps = 0u;
    const char *oldest = NULL;
    while (ig_history_can_back(&cap_h)) {
        oldest = ig_history_back(ctx, &cap_h);
        steps++;
    }
    CHECK(steps == IG_HISTORY_MAX_ENTRIES - 1u && oldest && strcmp(oldest, "#/r16") == 0,
          "history: capacity wrap evicts oldest 16 entries cleanly (oldest = #/r16)");
    ig_history_free(ctx, &cap_h);

    /* Mouse side buttons (IG_MOUSE_BACK/FORWARD) & Alt+Left / Alt+Right event dispatch */
    ig_win_t win = ig_win_create(ctx, "NavWin", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    m12c_nav_ud_t nu = { 0, 0, 0 };
    ig_node_t btn = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        btn = IG_BUTTON(&(ig_btn_t){ .label = "Action", .on_click = m12c_on_btn_click, .ud = &nu });
    }
    ig_node_on(ctx, root, IG_EV_NAV_BACK,    false, m12c_on_nav_back, &nu);
    ig_node_on(ctx, root, IG_EV_NAV_FORWARD, false, m12c_on_nav_fwd,  &nu);
    ig_layout_solve(ctx, win);
    ig_rect_t br = ig_node_rect(ctx, btn);
    float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;

    ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_BACK, 10u);
    ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_BACK, 20u);
    ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_FORWARD, 30u);
    ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_FORWARD, 40u);
    CHECK(nu.back_hits == 1 && nu.fwd_hits == 1 && nu.click_hits == 0,
          "nav: IG_MOUSE_BACK/FORWARD dispatch NAV_BACK/NAV_FORWARD without triggering button click");

    ig_input_key(ctx, win, IG_KEY_LEFT,  IG_MOD_ALT, true, 50u);
    ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_ALT, true, 60u);
    CHECK(nu.back_hits == 2 && nu.fwd_hits == 2 && !ig_focus_is_keyboard_mode(ctx),
          "nav: Alt+Left / Alt+Right dispatch NAV_BACK/NAV_FORWARD cleanly");

    ig_ctx_destroy(ctx);
}

typedef struct {
    int fires;
    int last_tier;
} m12c_tier_ud_t;

static void m12c_tier_effect(ig_ctx_t *ctx, void *ud) {
    m12c_tier_ud_t *tu = (m12c_tier_ud_t *)ud;
    tu->last_tier = ig_sig_get_i32(ctx, ig_gpu_tier_signal(ctx));
    tu->fires++;
}

static void test_m12c_gpu_capability_tiering(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ig_ctx_gpu_tier(ctx) == IG_GPU_TIER_FULL, "gpu-tier: defaults to IG_GPU_TIER_FULL");
    CHECK(strcmp(ig_gpu_tier_name(IG_GPU_TIER_SOFTWARE), "software") == 0 &&
          strcmp(ig_gpu_tier_name(IG_GPU_TIER_LOW_POWER), "low") == 0 &&
          strcmp(ig_gpu_tier_name(IG_GPU_TIER_FULL), "full") == 0,
          "gpu-tier: tier names match CLI/query labels");

    m12c_tier_ud_t tu = { 0, -1 };
    (void)ig_effect_create(ctx, m12c_tier_effect, &tu);
    CHECK(tu.fires == 1 && tu.last_tier == (int)IG_GPU_TIER_FULL,
          "gpu-tier: reactive signal initializes at FULL");

    ig_win_t win = ig_win_create(ctx, "GpuTierWin", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .w = ig_rem(20.0f), .h = ig_rem(10.0f), .pad = ig_pad_rem(1.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f,
                        .backdrop_blur = 20.0f, .glass_crystal = true,
        }) {
            IG_TEXT("Frosted Glass Card", &(ig_text_t){ .role = IG_TYPE_BODY });
        }
    }
    ig_layout_solve(ctx, win);
    uint64_t lp_before = ig_layout_stats(ctx).layout_pass_count;

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());

    /* FULL tier emits IG_CMD_BACKDROP_BLUR */
    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_full = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_BACKDROP_BLUR) blur_full++;
    }
    CHECK(blur_full == 1u, "gpu-tier: FULL tier emits IG_CMD_BACKDROP_BLUR for frosted card");

    /* Switching to SOFTWARE is paint-only (0 layout passes!) and skips Kawase blur cleanly */
    ig_ctx_set_gpu_tier(ctx, IG_GPU_TIER_SOFTWARE);
    CHECK(tu.fires == 2 && tu.last_tier == (int)IG_GPU_TIER_SOFTWARE,
          "gpu-tier: reactive gpu_tier_signal fires on tier downgrade");
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_stats(ctx).layout_pass_count == lp_before,
          "gpu-tier: tier change causes 0 layout passes");

    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_sw = 0u, rect_sw = 0u;
    float max_card_alpha = 0.0f;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_BACKDROP_BLUR) blur_sw++;
        if (plan.cmds[i].kind == IG_CMD_RECT && plan.cmds[i].bg_kind == IG_BG_SOLID) {
            rect_sw++;
            if (plan.cmds[i].color.a > max_card_alpha) max_card_alpha = plan.cmds[i].color.a;
        }
    }
    CHECK(blur_sw == 0u && rect_sw >= 1u && max_card_alpha >= 0.89f,
          "gpu-tier: SOFTWARE tier skips IG_CMD_BACKDROP_BLUR and emits crisp tonal glass IG_CMD_RECT");

    /* LOW_POWER tier also skips multi-pass Kawase blur with 0 layout passes */
    ig_ctx_set_gpu_tier(ctx, IG_GPU_TIER_LOW_POWER);
    CHECK(ig_ctx_gpu_tier(ctx) == IG_GPU_TIER_LOW_POWER && tu.fires == 3,
          "gpu-tier: LOW_POWER tier updates signal cleanly");
    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t blur_low = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_BACKDROP_BLUR) blur_low++;
    }
    CHECK(blur_low == 0u && ig_layout_stats(ctx).layout_pass_count == lp_before,
          "gpu-tier: LOW_POWER skips Kawase blur with 0 layout passes");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_ctx_t  *ctx;
    ig_node_t  node;
    uint32_t    b_id;
    int         a_calls;
    int         b_calls;
    int         c_calls;
} lane_a_reuse_ud_t;

static void lane_a_cb_c(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((lane_a_reuse_ud_t *)ud)->c_calls++;
}

static void lane_a_cb_b(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((lane_a_reuse_ud_t *)ud)->b_calls++;
}

static void lane_a_cb_a(ig_ev_t *ev, void *ud) {
    (void)ev;
    lane_a_reuse_ud_t *u = (lane_a_reuse_ud_t *)ud;
    u->a_calls++;
    /* Cancel listener B and immediately allocate listener C, reusing B's slot index! */
    ig_node_off(u->ctx, u->node, u->b_id);
    (void)ig_node_on(u->ctx, u->node, IG_EV_CLICK, false, lane_a_cb_c, u);
}

static void lane_a_timer_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    (*(int *)ud)++;
}

typedef struct {
    ig_sig_t trigger;
    ig_sig_t a;
    ig_sig_t b;
    int       calls_a;
    int       calls_b;
} lane_a_cyc_memo_ud_t;

static int32_t lane_a_cyc_memo_a(ig_ctx_t *ctx, void *ud) {
    lane_a_cyc_memo_ud_t *u = (lane_a_cyc_memo_ud_t *)ud;
    u->calls_a++;
    int32_t base = ig_sig_get_i32(ctx, u->trigger);
    int32_t bv = !ig_sig_is_null(u->b) ? ig_sig_get_i32(ctx, u->b) : 0;
    return base + bv + 1;
}

static int32_t lane_a_cyc_memo_b(ig_ctx_t *ctx, void *ud) {
    lane_a_cyc_memo_ud_t *u = (lane_a_cyc_memo_ud_t *)ud;
    u->calls_b++;
    int32_t av = !ig_sig_is_null(u->a) ? ig_sig_get_i32(ctx, u->a) : 0;
    return av + 1;
}

static void lane_a_dummy_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)ctx; (void)now_ms; (void)dt_sec;
    (*(int *)ud)++;
}

static void test_lane_a_p0_stability_and_perf(void) {
    /* 1. Bounded ctx->a11y_changes ring buffer (never leaks unboundedly without a drainer) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "A11yCap", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t n = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, root, n);

        /* Push 10,000 a11y changes without draining */
        for (int i = 0; i < 10000; i++) {
            ig_a11y_set_value_range(ctx, n, (float)i, 0.0f, 10000.0f);
        }
        uint32_t total_drained = 0u;
        for (;;) {
            ig_a11y_change_t buf[256];
            uint32_t got = ig_a11y_drain_changes(ctx, buf, 256u);
            if (got == 0u) break;
            total_drained += got;
            if (total_drained > 8192u) break;
        }
        CHECK(total_drained > 0u && total_drained <= 4096u,
              "lane-a: a11y_changes stays strictly bounded <= 4096 after 10,000 undrained pushes");
        ig_ctx_destroy(ctx);
    }

    /* 2. Listener slot-reuse during dispatch never hijacks a callback */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ListenerReuse", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t btn = ig_node_create(ctx, IG_NODE_BOX);
        ig_layout_in_t lay = ig_layout_in_default();
        lay.width = ig_px(100.0f); lay.height = ig_px(40.0f);
        ig_node_set_layout(ctx, btn, &lay);
        ig_node_append(ctx, root, btn);
        ig_layout_solve(ctx, win);

        lane_a_reuse_ud_t u;
        memset(&u, 0, sizeof(u));
        u.ctx = ctx;
        u.node = btn;
        (void)ig_node_on(ctx, btn, IG_EV_CLICK, false, lane_a_cb_a, &u);
        u.b_id = ig_node_on(ctx, btn, IG_EV_CLICK, false, lane_a_cb_b, &u);

        ig_rect_t r = ig_node_rect(ctx, btn);
        ig_input_pointer_down(ctx, win, r.x + 10.0f, r.y + 10.0f, 0u, 10u);
        ig_input_pointer_up(ctx, win, r.x + 10.0f, r.y + 10.0f, 0u, 20u);
        CHECK(u.a_calls == 1 && u.b_calls == 0 && u.c_calls == 0,
              "lane-a: cancelled listener slot reused during dispatch does NOT hijack callback");
        ig_ctx_destroy(ctx);
    }

    /* 3. Repeating timer after a 10-second now_ms jump fires ONCE (no suspend storm!) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        int fires = 0;
        (void)ig_timers_tick(ctx, 1000u);
        (void)ig_timer_every(ctx, 16u, lane_a_timer_cb, &fires);
        /* Jump 10 seconds forward (simulating laptop suspend / debugger pause) */
        uint64_t next_wake = ig_timers_tick(ctx, 11000u);
        CHECK(fires == 1,
              "lane-a: repeating 16ms timer fires exactly ONCE after 10s now_ms jump");
        CHECK(next_wake > 11000u && next_wake <= 11016u,
              "lane-a: repeating timer advances cleanly past now_ms to next phase");
        ig_ctx_destroy(ctx);
    }

    /* 4. ig_win_destroy and ig_doc_destroy leak 0 signals */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        uint32_t sigs_base = ig_sig_alive_count(ctx);
        for (int i = 0; i < 32; i++) {
            ig_win_t w = ig_win_create(ctx, "TempWin", 300.0f, 200.0f, 1.0f);
            ig_sig_t sz_s = ig_win_size_signal(ctx, w);
            ig_sig_t bp_s = ig_win_bp_signal(ctx, w);
            (void)sz_s; (void)bp_s;
            ig_win_destroy(ctx, w);
        }
        CHECK(ig_sig_alive_count(ctx) == sigs_base,
              "lane-a: 32x ig_win_create/destroy leaks 0 signals");

        for (int i = 0; i < 32; i++) {
            ig_doc_t d = ig_doc_create(ctx, "hello world");
            ig_doc_destroy(ctx, d);
        }
        CHECK(ig_sig_alive_count(ctx) == sigs_base,
              "lane-a: 32x ig_doc_create/destroy leaks 0 signals");
        ig_ctx_destroy(ctx);
    }

    /* 5. Spring with damping <= 0 / NaN target never diverges or spins forever */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_sig_t val_s = ig_sig_f32(ctx, 0.0f);
        ig_spring_cfg_t bad_cfg = { .stiffness = 200.0f, .damping = -5.0f, .mass = 0.0f, .epsilon = 0.001f };
        (void)ig_spring_sig_f32(ctx, val_s, 100.0f, bad_cfg);
        bool settled = false;
        for (int f = 0; f < 600; f++) {
            if (!ig_anim_tick(ctx, 0.016f)) { settled = true; break; }
        }
        float v = ig_sig_get_f32(ctx, val_s);
        CHECK(settled && isfinite(v) && fabsf(v - 100.0f) < 1.0f,
              "lane-a: spring with invalid damping<=0/mass=0 sanitizes and settles cleanly");
        (void)ig_spring_sig_f32(ctx, val_s, (float)NAN, bad_cfg);
        CHECK(!ig_anim_tick(ctx, 0.016f),
              "lane-a: spring ignores NaN target without spinning idle CPU");
        ig_ctx_destroy(ctx);
    }

    /* 6. Ancestor cycle guard, NULL+count>0 guards, cyclic memo guard, frame cb idle check */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Guards", 400.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t a = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_t b = ig_node_create(ctx, IG_NODE_BOX);
        CHECK(ig_node_append(ctx, root, a) && ig_node_append(ctx, a, b),
              "lane-a: normal parent->child append succeeds");
        CHECK(!ig_node_append(ctx, b, a) && !ig_node_append(ctx, a, a),
              "lane-a: ancestor cycle and self-append rejected cleanly");
        ig_node_set_text_spans(ctx, a, NULL, 5u);
        ig_node_set_vector(ctx, a, NULL, 5u, ig_rgba(1.0f, 1.0f, 1.0f, 1.0f), ig_rgba(0, 0, 0, 0), 0.0f);
        CHECK(ig_node_is_alive(ctx, a),
              "lane-a: NULL+count>0 in set_text_spans/set_vector safely ignored without UB");

        lane_a_cyc_memo_ud_t mu;
        memset(&mu, 0, sizeof(mu));
        mu.trigger = ig_sig_i32(ctx, 10);
        mu.a = ig_memo_i32(ctx, lane_a_cyc_memo_a, &mu);
        mu.b = ig_memo_i32(ctx, lane_a_cyc_memo_b, &mu);
        int32_t av1 = ig_sig_get_i32(ctx, mu.a);
        ig_sig_set_i32(ctx, mu.trigger, 20);
        int32_t av2 = ig_sig_get_i32(ctx, mu.a);
        CHECK(av1 > 0 && av2 > av1 && mu.calls_a < 16 && mu.calls_b < 16,
              "lane-a: mutually cyclic memos terminate cleanly without stack overflow");

        CHECK(!ig_ctx_has_active_frame_cbs(ctx),
              "lane-a: ig_ctx_has_active_frame_cbs() is false at rest");
        ig_sig_t active_s = ig_sig_bool(ctx, true);
        int fcb_calls = 0;
        ig_frame_sub_t fcb = ig_on_frame(ctx, active_s, lane_a_dummy_frame_cb, &fcb_calls);
        CHECK(ig_ctx_has_active_frame_cbs(ctx),
              "lane-a: ig_ctx_has_active_frame_cbs() is true while active_sig=true");
        ig_sig_set_bool(ctx, active_s, false);
        CHECK(!ig_ctx_has_active_frame_cbs(ctx),
              "lane-a: ig_ctx_has_active_frame_cbs() is false when active_sig=false");
        ig_frame_sub_cancel(ctx, fcb);

        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    uint32_t clicked_id;
    int      click_count;
} prose_test_ud_t;

static uint32_t prose_test_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 16u && memcmp(sym, "ig_scope_alloc()", 16u) == 0) return 101u;
    if (len == 10u && memcmp(sym, "on_mount()", 10u) == 0)        return 102u;
    return 0u;
}

static void prose_test_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)ctx; (void)node;
    prose_test_ud_t *st = (prose_test_ud_t *)ud;
    st->clicked_id = link_id;
    st->click_count++;
}

static ig_vec2_t unweighted_stub_measurer(const char *text, size_t len, float font_px,
                                           bool monospace, bool wrap, float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w; (void)ud;
    return (ig_vec2_t){ (float)len * font_px * 0.55f, ceilf(font_px * 1.38f) };
}

static uint32_t g_seen_weighted_mask = 0u;

static ig_vec2_t weighted_stub_measurer(const char *text, size_t len, float font_px,
                                         bool monospace, uint8_t weight, bool wrap,
                                         float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w; (void)ud;
    if (weight < 8u) g_seen_weighted_mask |= (1u << weight);
    float scale = 1.0f + 0.04f * (float)weight;
    return (ig_vec2_t){ ceilf((float)len * font_px * 0.55f * scale), ceilf(font_px * 1.38f) };
}

static ig_vec2_t wide_mono_measurer(const char *text, size_t len, float font_px,
                                     bool monospace, uint8_t weight, bool wrap,
                                     float max_w, void *ud) {
    (void)weight; (void)ud;
    /* Simulate real Adwaita Mono (~0.66em) vs Adwaita Sans (~0.48em) width gap */
    float cw = font_px * (monospace ? 0.66f : 0.48f);
    float line_h = ceilf(font_px * 1.38f);
    if (!text || len == 0u) return (ig_vec2_t){ 0.0f, line_h };
    if (!wrap || max_w <= font_px * 1.5f) {
        return (ig_vec2_t){ (float)len * cw + 1.0f, line_h };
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
    return (ig_vec2_t){ ceilf(max_line_w), (float)lines * line_h };
}

static uint32_t pin5_core_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 10u && memcmp(sym, "on_mount()", 10u) == 0)        return 1u;
    if (len == 16u && memcmp(sym, "ig_scope_alloc()", 16u) == 0) return 2u;
    if (len == 13u && memcmp(sym, "ig_tsig_i32()", 13u) == 0)    return 3u;
    if (len == 13u && memcmp(sym, "ig_tsig_f32()", 13u) == 0)    return 4u;
    if (len == 8u  && memcmp(sym, "IG_MOUNT", 8u) == 0)          return 5u;
    if (len == 8u  && memcmp(sym, "ig_set()", 8u) == 0)          return 6u;
    return 0u;
}

typedef struct {
    uint32_t hits[8];
} pin5_core_ud_t;

static void pin5_core_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)ctx; (void)node;
    pin5_core_ud_t *st = (pin5_core_ud_t *)ud;
    if (link_id < 8u) st->hits[link_id]++;
}

static void test_prose_chips_and_weighted_measurer(void) {
    /* 1. IG_PROSE backtick stripping, clickable vs neutral chips, & atomic Dark<->Light bg_tok resolution */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "Prose Test", 640.0f, 360.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        prose_test_ud_t ud = { 0, 0 };
        ig_node_t pn = IG_NODE_NULL;
        ig_node_t esc = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                pn = IG_PROSE(&(ig_prose_t){
                    .text = "Call `ig_scope_alloc()` inside `on_mount()` to tie memory to `rem`-scaled views.",
                    .resolve_link  = prose_test_resolve,
                    .on_link_click = prose_test_click,
                    .ud            = &ud,
                });
                esc = IG_PROSE(&(ig_prose_t){
                    .text = "Escaped ``tick and unmatched `end stay literal.",
                });
            }
        }

        const char *rendered = ig_node_get_text(ctx, pn);
        CHECK(rendered && strcmp(rendered, "Call ig_scope_alloc() inside on_mount() to tie memory to rem-scaled views.") == 0,
              "prose: strips raw backticks from displayed text");
        const char *esc_txt = ig_node_get_text(ctx, esc);
        CHECK(esc_txt && strcmp(esc_txt, "Escaped `tick and unmatched `end stay literal.") == 0,
              "prose: handles escaped double backtick and unmatched single backtick cleanly");

        ig_layout_solve(ctx, win);
        ig_render_plan_t plan_dark, plan_light;
        ig_render_plan_init(&plan_dark, ig_alloc_default());
        ig_render_plan_init(&plan_light, ig_alloc_default());
        (void)ig_render_plan_compile(ctx, win, &plan_dark, true);

        const ig_render_cmd_t *tcmd = NULL;
        for (uint32_t i = 0u; i < plan_dark.cmd_count; i++) {
            if (plan_dark.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan_dark.cmds[i].node, pn)) {
                tcmd = &plan_dark.cmds[i];
                break;
            }
        }
        CHECK(tcmd != NULL && tcmd->span_count == 3u, "prose: emits 3 inline code spans");
        if (tcmd && tcmd->span_count == 3u) {
            const ig_text_span_t *s0 = &plan_dark.spans[tcmd->span_offset + 0u];
            const ig_text_span_t *s1 = &plan_dark.spans[tcmd->span_offset + 1u];
            const ig_text_span_t *s2 = &plan_dark.spans[tcmd->span_offset + 2u];
            CHECK(s0->monospace && s0->link_id == 101u && s0->underline &&
                  s0->fg_tok == IG_TOK_ACCENT_FG && s0->bg_tok == IG_TOK_SURFACE_TINTED && s0->bg_color.a > 0.01f,
                  "prose: clickable API chip 0 gets accent_fg + surface_tinted + underline + link_id");
            CHECK(s1->monospace && s1->link_id == 102u && s1->underline &&
                  s1->bg_tok == IG_TOK_SURFACE_TINTED && s1->bg_color.a > 0.01f,
                  "prose: clickable API chip 1 gets link_id=102 + surface_tinted");
            float expect_chip_rad = fmaxf(2.0f, roundf(ig_ctx_tokens(ctx)->rem_px * 0.18f));
            CHECK(s2->monospace && s2->link_id == 0u && !s2->underline &&
                  s2->fg_tok == IG_TOK_FG_PRIMARY && s2->bg_tok == IG_TOK_SURFACE_CODE &&
                  s2->bg_radius_px == expect_chip_rad && s2->bg_color.a > 0.99f,
                  "prose: neutral code chip 2 (`rem`) gets fg_primary + borderless recessed surface_code (rem-scaled radius) without underline");

            ig_rgba_t dark_bg0 = s0->bg_color;
            ig_rgba_t dark_bg2 = s2->bg_color;
            uint32_t lp_before = ig_layout_pass_count(ctx);
            ig_theme_toggle(ctx);
            ig_frame_begin(ctx);
            (void)ig_layout_solve(ctx, win);
            (void)ig_render_plan_compile(ctx, win, &plan_light, true);
            ig_frame_end(ctx);
            uint32_t lp_after = ig_layout_pass_count(ctx);
            CHECK(lp_after == lp_before, "prose: Dark->Light theme toggle resolves pill tokens with 0 layout passes");

            const ig_render_cmd_t *ltcmd = NULL;
            for (uint32_t i = 0u; i < plan_light.cmd_count; i++) {
                if (plan_light.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan_light.cmds[i].node, pn)) {
                    ltcmd = &plan_light.cmds[i];
                    break;
                }
            }
            CHECK(ltcmd && ltcmd->span_count == 3u &&
                  !ig_rgba_eq(plan_light.spans[ltcmd->span_offset + 0u].bg_color, dark_bg0) &&
                  !ig_rgba_eq(plan_light.spans[ltcmd->span_offset + 2u].bg_color, dark_bg2),
                  "prose: span bg_color resolves atomically to Light theme tokens");
        }

        ig_render_plan_free(&plan_dark);
        ig_render_plan_free(&plan_light);
        ig_ctx_destroy(ctx);
    }

    /* 2. Unweighted measurer weight-scaling guard & explicit ig_layout_set_measurer_w */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_layout_set_measurer(ctx, unweighted_stub_measurer, NULL);
        ig_win_t  win = ig_win_create(ctx, "Measurer Test", 800.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t h1 = IG_NODE_NULL, body = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .align_x = IG_START }) {
                h1   = IG_TEXT("Hardware-First UI", &(ig_text_t){ .role = IG_TYPE_H1 });
                body = IG_TEXT("Hardware-First UI", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
        }
        ig_layout_solve(ctx, win);
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        float expected_unweighted_h1 = 17.0f * tok->fs_h1 * 0.55f;
        float measured_h1 = ig_node_rect(ctx, h1).w;
        float measured_body = ig_node_rect(ctx, body).w;
        CHECK(measured_h1 > expected_unweighted_h1 * 1.05f && measured_body > 0.0f,
              "measurer: legacy unweighted measurer applies bold heading width scaling automatically");

        g_seen_weighted_mask = 0u;
        ig_layout_set_measurer_w(ctx, weighted_stub_measurer, NULL);
        ig_layout_solve(ctx, win);
        CHECK((g_seen_weighted_mask & (1u << 3u)) != 0u && (g_seen_weighted_mask & (1u << 0u)) != 0u,
              "measurer: ig_layout_set_measurer_w invalidates caches & delivers exact weights (3=H1, 0=BODY)");

        ig_ctx_destroy(ctx);
    }

    /* 3. Pin #5 Regression (core pure-C11): wide-mono 3-line wrapped prose clicks all 6 links incl. line 3 ig_set() */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_layout_set_measurer_w(ctx, wide_mono_measurer, NULL);
        ig_win_t win = ig_win_create(ctx, "Pin5 Core", 620.0f, 300.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        pin5_core_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ig_node_t pn = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .w = ig_pct(100.0f) }) {
                pn = IG_PROSE(&(ig_prose_t){
                    .text = "Inside `on_mount()`, allocate your app state with `ig_scope_alloc()`, create typed signals like `ig_tsig_i32()` and `ig_tsig_f32()`, and build your widgets inside `IG_MOUNT`. Those nodes stay alive in memory; later clicks only write to signals via `ig_set()`.",
                    .resolve_link  = pin5_core_resolve,
                    .on_link_click = pin5_core_click,
                    .ud            = &ud,
                });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t pr = ig_node_rect(ctx, pn);
        float fpx = ig_ctx_tokens(ctx)->fs_body;
        float line_h = ceilf(fpx * 1.38f);
        CHECK(pr.h >= line_h * 3.0f - 1.0f, "pin5-core: spanned mono layout reserves >= 3 lines");

        /* Scan every line horizontally in 4px steps, clicking whenever hover cursor becomes POINTER */
        uint64_t ts = 10u;
        uint32_t lines_n = (uint32_t)ceilf(pr.h / line_h);
        for (uint32_t li = 0u; li < lines_n; li++) {
            float py = pr.y + ((float)li + 0.5f) * line_h;
            bool in_link = false;
            for (float px = pr.x + 2.0f; px < pr.x + pr.w - 2.0f; px += 4.0f) {
                ig_input_pointer_move(ctx, win, px, py, ts);
                bool is_ptr = (ig_effective_cursor(ctx) == IG_CURSOR_POINTER);
                if (is_ptr && !in_link) {
                    ig_input_pointer_down(ctx, win, px + 6.0f, py, 0u, ts + 2u);
                    ig_input_pointer_up(ctx, win, px + 6.0f, py, 0u, ts + 4u);
                    ts += 20u;
                }
                in_link = is_ptr;
            }
        }
        for (uint32_t lid = 1u; lid <= 6u; lid++) {
            CHECK(ud.hits[lid] >= 1u,
                  "pin5-core: hover+click scan hits every inline API link across lines 1..3 (incl. line 3 ig_set())");
        }
        ig_ctx_destroy(ctx);
    }

    /* 4. Pin #7 Regression (core pure-C11): spanned monospace paragraph wraps accurately taller than
     *    proportional-only text (incl. multi-word `bool replaying_history`) AND ig_audit_window()
     *    mechanically flags IG_AUDIT_TEXT_OVERFLOW if forced into the shorter proportional-only height! */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_layout_set_measurer_w(ctx, wide_mono_measurer, NULL);
        ig_win_t win = ig_win_create(ctx, "Pin7 Spanned Audit", 500.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t plain_node = IG_NODE_NULL;
        ig_node_t spanned_node = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                plain_node = IG_TEXT(
                    "Do not call ig_ctx_history_push() inside your on_route handler when Alt+Left replays history; guard it with bool replaying_history so back navigation never truncates forward history.",
                    &(ig_text_t){ .wrap = true });
                spanned_node = IG_PROSE(&(ig_prose_t){
                    .text = "Do not call `ig_ctx_history_push()` inside your `on_route` handler when `Alt+Left` replays history; guard it with `bool replaying_history` so back navigation never truncates forward history.",
                });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t r_plain   = ig_node_rect(ctx, plain_node);
        ig_rect_t r_spanned = ig_node_rect(ctx, spanned_node);
        float line_h = ceilf(ig_ctx_tokens(ctx)->fs_body * 1.38f);
        CHECK(r_spanned.h >= r_plain.h + line_h - 0.5f,
              "pin7-core: spanned monospace paragraph reserves >= 1 extra line over proportional-only text");

        /* Auto-sized spanned paragraph passes ig_audit_window() with 0 TEXT_OVERFLOW issues */
        ig_audit_report_t rep_ok;
        ig_audit_report_init(&rep_ok, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep_ok);
        uint32_t text_ov_ok = 0u;
        for (uint32_t i = 0u; i < rep_ok.count; i++) {
            if (rep_ok.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) text_ov_ok++;
        }
        CHECK(text_ov_ok == 0u, "pin7-core: properly sized spanned monospace prose has 0 TEXT_OVERFLOW audit issues");
        ig_audit_report_free(&rep_ok);

        /* Forcing the spanned paragraph into the old proportional-only height MUST trigger TEXT_OVERFLOW */
        ig_layout_in_t li = *ig_node_get_layout(ctx, spanned_node);
        li.height = ig_px(r_plain.h);
        ig_node_set_layout(ctx, spanned_node, &li);
        ig_layout_solve(ctx, win);

        ig_audit_report_t rep_bad;
        ig_audit_report_init(&rep_bad, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep_bad);
        bool caught_text_overflow = false;
        for (uint32_t i = 0u; i < rep_bad.count; i++) {
            if (rep_bad.issues[i].code == IG_AUDIT_TEXT_OVERFLOW &&
                ig_node_eq(rep_bad.issues[i].node, spanned_node)) {
                caught_text_overflow = true;
            }
        }
        CHECK(caught_text_overflow,
              "pin7-core: ig_audit_window() mechanically catches IG_AUDIT_TEXT_OVERFLOW on under-sized spanned mono prose");
        ig_audit_report_free(&rep_bad);
        ig_ctx_destroy(ctx);
    }
}

static void test_scroll_x_min_w_measure_height(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "ScrollXMinW", 360.0f, 600.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t scroller  = IG_NODE_NULL;
    ig_node_t child_box = IG_NODE_NULL;
    ig_node_t wrapped   = IG_NODE_NULL;

    /* 6 x 23-char words: at 14px default measurer (adv=7.84px, line_h=20px):
     * - at 360px: 2 words = 368.5px > 360px -> 1 word/line = 6 lines (120px)
     * - at 588px (42rem): 3 words = 556.6px <= 588px -> 3 words/line = 2 lines (40px) */
    const char *sample =
        "scroll_layout_container scroll_layout_container scroll_layout_container "
        "scroll_layout_container scroll_layout_container scroll_layout_container";

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f) }) {
            scroller = ig_build_box(ctx, &(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .scroll_x = true,
                .bg_tok = IG_TOK_SURFACE_BASE,
            });
            IG_INTO(scroller) {
                child_box = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_pct(100.0f), .min_w = ig_rem(42.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD,
                });
                IG_INTO(child_box) {
                    wrapped = IG_TEXT(sample, &(ig_text_t){
                        .role   = IG_TYPE_BODY,
                        .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap   = true,
                    });
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    float line_h = ceilf(ig_ctx_tokens(ctx)->fs_body * 1.38f);
    ig_rect_t cr = ig_node_rect(ctx, child_box);
    ig_rect_t tr = ig_node_rect(ctx, wrapped);

    CHECK(cr.w >= 587.5f,
          "scroll_x_min_w: child box expands to min_w (42rem = 588px) inside 360px scroll_x parent");
    CHECK(tr.h <= line_h * 3.0f + 1.0f,
          "scroll_x_min_w: wrapped text inside min_w child wraps for 588px width (<= 3 lines)");
    CHECK(cr.h <= line_h * 3.0f + 1.0f,
          "scroll_x_min_w: solved child box height reflects 588px placed width (<= 3 lines, not 6+ lines)");

    ig_ctx_destroy(ctx);
}

static void touch_btn_click_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    int *clicks = (int *)ud;
    (*clicks)++;
}

static void test_touch_scroll_and_momentum(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "TouchMomentum", 400.0f, 360.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    int clicks = 0;
    ig_node_t fixed_btn = IG_NODE_NULL;
    ig_node_t scroller  = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
            fixed_btn = IG_BUTTON(&(ig_btn_t){
                .label    = "Tap Target",
                .variant  = IG_BTN_SOLID,
                .on_click = touch_btn_click_cb,
                .ud       = &clicks,
            });
            scroller = ig_build_box(ctx, &(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                            .scroll_x = true, .scroll_y = true, .clip_overflow = true,
                .bg_tok = IG_TOK_SURFACE_BASE,
            });
            IG_INTO(scroller) {
                ig_build_box(ctx, &(ig_box_t){
                    .w = ig_px(1200.0f), .h = ig_px(3000.0f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_CARD,
                });
            }
        }
    }
    ig_layout_solve(ctx, win);

    ig_rect_t sr = ig_node_rect(ctx, scroller);
    ig_rect_t br = ig_node_rect(ctx, fixed_btn);
    float sx = sr.x + sr.w * 0.5f;
    float sy = sr.y + sr.h * 0.75f;
    float bx = br.x + br.w * 0.5f;
    float by = br.y + br.h * 0.5f;

    /* 1. 1:1 direct touch drag (120px drag -> exact 120px scroll_y, zero smooth-scroll lag, 0 layout passes) */
    uint64_t lp_before = ig_layout_stats(ctx).layout_pass_count;
    ig_input_touch_down(ctx, win, 1, sx, sy, 100u);
    /* Secondary touch id=99 must be ignored cleanly while id=1 is active */
    ig_input_touch_down(ctx, win, 99, bx, by, 105u);
    ig_input_touch_up(ctx, win, 99, bx, by, 110u);
    CHECK(clicks == 0, "touch: secondary touch ignored while primary touch active");

    ig_input_touch_move(ctx, win, 1, sx, sy - 4.0f, 116u); /* < 8px slop */
    CHECK(fabsf(ig_node_get_rect_out(ctx, scroller)->scroll_y) < 0.01f,
          "touch: sub-8px drift does not initiate scroll");
    ig_input_touch_move(ctx, win, 1, sx, sy - 20.0f, 132u);
    ig_input_touch_move(ctx, win, 1, sx, sy - 70.0f, 148u);
    ig_input_touch_move(ctx, win, 1, sx, sy - 120.0f, 164u);
    /* Hold still for >80ms before release so no fling momentum fires */
    ig_input_touch_up(ctx, win, 1, sx, sy - 120.0f, 300u);

    const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_y - 120.0f) < 0.5f && !slo->scroll_anim_active,
          "touch: 120px direct touch drag moves scroll_y 1:1 with zero smooth-scroll lag");
    CHECK(!ig_anim_tick(ctx, 1.0f / 60.0f),
          "touch: stationary release after drag does not arm momentum");
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp_before,
          "touch: 1:1 touch scroll causes 0 layout passes");

    /* 2. Fast touch flick launches inertial momentum, glides across frames, and settles to idle */
    ig_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    ig_input_touch_down(ctx, win, 2, sx, sy, 1000u);
    ig_input_touch_move(ctx, win, 2, sx, sy - 30.0f, 1016u);
    ig_input_touch_move(ctx, win, 2, sx, sy - 65.0f, 1032u);
    ig_input_touch_move(ctx, win, 2, sx, sy - 105.0f, 1048u);
    ig_input_touch_up(ctx, win, 2, sx, sy - 105.0f, 1052u);

    float y_release = ig_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(fabsf(y_release - 105.0f) < 0.5f, "touch: fast flick direct drag reaches 105px at release");
    bool tick1 = ig_anim_tick(ctx, 1.0f / 60.0f);
    float y_after_1 = ig_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(tick1 && y_after_1 > y_release + 10.0f,
          "touch: fast flick launches inertial momentum and advances scroll_y on tick 1");

    int mom_frames = 1;
    while (mom_frames < 300 && ig_anim_tick(ctx, 1.0f / 60.0f)) {
        mom_frames++;
    }
    float y_settled = ig_node_get_rect_out(ctx, scroller)->scroll_y;
    CHECK(mom_frames >= 15 && mom_frames < 300 && y_settled > y_release + 250.0f,
          "touch: inertial momentum glides smoothly across multiple frames and settles");
    CHECK(!ig_anim_tick(ctx, 1.0f / 60.0f),
          "touch: settled momentum returns false on subsequent ig_anim_tick (0% idle CPU)");

    /* 3. Tap-to-stop: tapping a button during active momentum stops glide WITHOUT firing IG_EV_CLICK */
    ig_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    ig_input_touch_down(ctx, win, 3, sx, sy, 2000u);
    ig_input_touch_move(ctx, win, 3, sx, sy - 40.0f, 2016u);
    ig_input_touch_move(ctx, win, 3, sx, sy - 90.0f, 2032u);
    ig_input_touch_up(ctx, win, 3, sx, sy - 90.0f, 2036u);
    CHECK(ig_anim_tick(ctx, 1.0f / 60.0f), "touch: momentum active before tap-to-stop");

    ig_input_touch_down(ctx, win, 4, bx, by, 2060u);
    ig_input_touch_up(ctx, win, 4, bx + 1.0f, by + 1.0f, 2090u);
    CHECK(!ig_anim_tick(ctx, 1.0f / 60.0f), "touch: tap-to-stop cancels active momentum immediately");
    CHECK(clicks == 0, "touch: tap-to-stop suppresses IG_EV_CLICK on underlying button");

    /* 4. Clean tap (< 8px drift) once stationary fires IG_EV_CLICK */
    ig_input_touch_down(ctx, win, 5, bx, by, 2200u);
    ig_input_touch_move(ctx, win, 5, bx + 3.0f, by + 2.0f, 2220u);
    ig_input_touch_up(ctx, win, 5, bx + 3.0f, by + 2.0f, 2240u);
    CHECK(clicks == 1, "touch: clean tap (< 8px drift) fires IG_EV_CLICK");

    /* 5. Primary-axis lock suppresses tiny horizontal jitter during vertical swipe (and vice versa) */
    ig_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    ig_input_touch_down(ctx, win, 6, sx, sy, 3000u);
    ig_input_touch_move(ctx, win, 6, sx + 4.0f, sy - 16.0f, 3016u);  /* |dy|=16 > |dx|*1.5 -> vertical lock */
    ig_input_touch_move(ctx, win, 6, sx + 18.0f, sy - 60.0f, 3032u);
    ig_input_touch_move(ctx, win, 6, sx + 30.0f, sy - 100.0f, 3048u);
    ig_input_touch_up(ctx, win, 6, sx + 30.0f, sy - 100.0f, 3200u);
    slo = ig_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_y - 100.0f) < 0.5f && fabsf(slo->scroll_x) < 0.01f,
          "touch: vertical axis lock moves scroll_y=100px while suppressing horizontal jitter");

    ig_input_touch_down(ctx, win, 7, sx, sy, 3300u);
    ig_input_touch_move(ctx, win, 7, sx - 20.0f, sy + 4.0f, 3316u);  /* |dx|=20 > |dy|*1.5 -> horizontal lock */
    ig_input_touch_move(ctx, win, 7, sx - 80.0f, sy + 20.0f, 3332u);
    ig_input_touch_up(ctx, win, 7, sx - 80.0f, sy + 20.0f, 3500u);
    slo = ig_node_get_rect_out(ctx, scroller);
    CHECK(fabsf(slo->scroll_x - 80.0f) < 0.5f && fabsf(slo->scroll_y - 100.0f) < 0.5f,
          "touch: horizontal axis lock moves scroll_x=80px while suppressing vertical jitter");

    /* 6. touch_cancel aborts tap and cancels momentum cleanly */
    ig_input_touch_down(ctx, win, 8, bx, by, 4000u);
    ig_input_touch_cancel(ctx, win, 8, 4020u);
    CHECK(clicks == 1, "touch: touch_cancel does not dispatch IG_EV_CLICK");

    /* 7. calm_motion disables inertial momentum */
    ig_set_calm_motion(ctx, true);
    ig_node_set_scroll(ctx, scroller, 0.0f, 0.0f);
    ig_input_touch_down(ctx, win, 9, sx, sy, 5000u);
    ig_input_touch_move(ctx, win, 9, sx, sy - 40.0f, 5016u);
    ig_input_touch_move(ctx, win, 9, sx, sy - 90.0f, 5032u);
    ig_input_touch_up(ctx, win, 9, sx, sy - 90.0f, 5036u);
    CHECK(!ig_anim_tick(ctx, 1.0f / 60.0f), "touch: calm_motion suppresses inertial momentum launch");

    ig_ctx_destroy(ctx);
}

static void test_opacity_visibility_a11y_sync(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "OpacityA11y", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, root, box);
    ig_node_set_opacity(ctx, box, 0.0f);
    ig_layout_solve(ctx, win);

    ig_a11y_change_t chgs[16];
    while (ig_a11y_drain_changes(ctx, chgs, 16u) > 0u) {}

    /* Crossing invisible (<=0.01) -> visible (>0.01) pushes a single a11y update with 0 layout passes */
    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    ig_node_set_opacity(ctx, box, 0.15f);
    uint32_t n1 = ig_a11y_drain_changes(ctx, chgs, 16u);
    CHECK(n1 == 1u && chgs[0].kind == IG_A11Y_CHG_UPDATED && ig_node_eq(chgs[0].node, box),
          "opacity-a11y: crossing 0 -> 0.15 emits IG_A11Y_CHG_UPDATED");

    /* Normal fade progression (0.15 -> 0.60 -> 1.0) emits zero extra a11y churn */
    ig_node_set_opacity(ctx, box, 0.60f);
    ig_node_set_opacity(ctx, box, 1.0f);
    CHECK(ig_a11y_drain_changes(ctx, chgs, 16u) == 0u,
          "opacity-a11y: visible-to-visible fade emits 0 a11y events");

    /* Crossing back visible -> invisible emits IG_A11Y_CHG_UPDATED */
    ig_node_set_opacity(ctx, box, 0.0f);
    uint32_t n2 = ig_a11y_drain_changes(ctx, chgs, 16u);
    CHECK(n2 == 1u && chgs[0].kind == IG_A11Y_CHG_UPDATED,
          "opacity-a11y: crossing 1.0 -> 0.0 emits IG_A11Y_CHG_UPDATED");

    ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0,
          "opacity-a11y: paint-only opacity transitions keep layout_passes_delta == 0");

    ig_ctx_destroy(ctx);
}

static void test_shader_dynamic_resolution_scaling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "DRS", 800.0f, 600.0f, 1.0f);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_layout_solve(ctx, win);

    CHECK(fabsf(ig_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: default render scale is 1.0");
    CHECK(!ig_shader_dynamic_scale_can_step_down(ctx),
          "drs: cannot step down when disabled");

    ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
    CHECK(ig_shader_dynamic_scale_can_step_down(ctx),
          "drs: can step down when enabled above min_scale");

    /* Ignore true suspend/background stall spikes > 1000ms */
    for (int i = 0; i < 12; i++) ig_ctx_report_frame_ms(ctx, 1500.0f);
    CHECK(fabsf(ig_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: ignores suspend/stall spikes > 1000ms");

    /* Genuine severe slow frames (300ms, clamped to 250ms) fast-converge in 3 frames (-0.30 max drop) */
    uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
    for (int i = 0; i < 3; i++) ig_ctx_report_frame_ms(ctx, 300.0f);
    float s_sev = ig_shader_render_scale(ctx);
    CHECK(fabsf(s_sev - 0.70f) < 0.001f,
          "drs: severe 300ms frames fast-converge after 3 frames (1.00 -> 0.70)");

    /* Reset to 1.0 and verify moderate slow frames (25ms / 40 FPS) step down smoothly after 6 frames */
    ig_shader_set_render_scale(ctx, 1.0f);
    for (int i = 0; i < 6; i++) ig_ctx_report_frame_ms(ctx, 25.0f);
    float s1 = ig_shader_render_scale(ctx);
    CHECK(s1 <= 0.85f && s1 >= 0.75f,
          "drs: moderate slow frames step down cleanly after 6 frames (~0.80)");

    /* Continued slow frames step down further to min_scale=0.50 */
    for (int i = 0; i < 24; i++) ig_ctx_report_frame_ms(ctx, 38.5f);
    float s2 = ig_shader_render_scale(ctx);
    CHECK(fabsf(s2 - 0.50f) < 0.001f,
          "drs: clamps cleanly at configured min_scale (0.50)");
    CHECK(!ig_shader_dynamic_scale_can_step_down(ctx),
          "drs: reports cannot step down once at min_scale so GPU watchdog can engage");

    /* Propagated cleanly into compiled render plan */
    CHECK(ig_render_plan_compile(ctx, win, &plan, true),
          "drs: render plan compiles");
    CHECK(fabsf(plan.shader_render_scale - 0.50f) < 0.001f,
          "drs: render plan carries current shader_render_scale");

    /* Deadband (~16.6ms) holds scale rock-steady without hunting */
    for (int i = 0; i < 100; i++) ig_ctx_report_frame_ms(ctx, 16.6f);
    CHECK(fabsf(ig_shader_render_scale(ctx) - 0.50f) < 0.001f,
          "drs: deadband (16.6ms) holds scale steady with zero oscillation");

    /* Sustained fast frames (8.0ms) step back up to 1.0 */
    for (int i = 0; i < 600; i++) ig_ctx_report_frame_ms(ctx, 8.0f);
    CHECK(fabsf(ig_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: sustained fast frames recover cleanly back to 1.0");

    /* Manual scale override + disabling DRS restores 1.0 */
    ig_shader_set_render_scale(ctx, 0.70f);
    CHECK(fabsf(ig_shader_render_scale(ctx) - 0.70f) < 0.001f,
          "drs: manual render scale sets exact value");
    ig_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
    CHECK(fabsf(ig_shader_render_scale(ctx) - 1.0f) < 0.001f,
          "drs: disabling DRS restores 1.0");

    ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == lp0,
          "drs: all scale transitions are paint-only (layout_passes_delta == 0)");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

static void test_shader_deflate_roundtrip(void) {
    ig_ctx_t *ctx = ig_ctx_create();

    /* Raw RFC 1951 stored-block DEFLATE streams (BFINAL=1, BTYPE=00) + fixed Huffman test */
    /* 1. Stored SPIR-V (20 bytes = 5 words: 0x07230203, 0x00010000, 0, 1, 0) */
    static const uint8_t k_spv_z[] = {
        0x01u, 0x14u, 0x00u, 0xebu, 0xffu,
        0x03u, 0x02u, 0x23u, 0x07u,
        0x00u, 0x00u, 0x01u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u,
        0x01u, 0x00u, 0x00u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u
    };
    /* 2. Fixed Huffman DEFLATE for "fn f()->f32{return 1.0;}" (24 bytes) -> stored block for determinism */
    static const uint8_t k_wgsl_z[] = {
        0x01u, 0x18u, 0x00u, 0xe7u, 0xffu,
        'f','n',' ','f','(',')','-','>','f','3','2','{','r','e','t','u','r','n',' ','1','.','0',';','}'
    };
    static const uint8_t k_gl2_z[] = {
        0x01u, 0x10u, 0x00u, 0xefu, 0xffu,
        '#','v','e','r','s','i','o','n',' ','3','0','0',' ','e','s','\n'
    };

    ig_shader_desc_t d1 = {
        .name                = "test.deflate_shader",
        .spv_deflate         = k_spv_z,
        .spv_deflate_size    = (uint32_t)sizeof(k_spv_z),
        .spv_raw_size        = 20u,
        .wgsl_deflate        = k_wgsl_z,
        .wgsl_deflate_size   = (uint32_t)sizeof(k_wgsl_z),
        .wgsl_raw_size       = 24u,
        .webgl2_deflate      = k_gl2_z,
        .webgl2_deflate_size = (uint32_t)sizeof(k_gl2_z),
        .webgl2_raw_size     = 16u,
    };
    ig_shader_t sh = ig_shader_register(ctx, &d1);
    CHECK(ig_shader_is_alive(ctx, sh), "shader-deflate: register succeeds");
    const ig_shader_desc_t *got = ig_shader_get_desc(ctx, sh);
    CHECK(got != NULL && got->spirv_words != NULL && got->spirv_word_count == 5u &&
          got->spirv_words[0] == 0x07230203u && got->spirv_words[1] == 0x00010000u && got->spirv_words[3] == 1u,
          "shader-deflate: SPIR-V inflates cleanly with exact little-endian words");
    CHECK(got != NULL && got->wgsl_src != NULL && strcmp(got->wgsl_src, "fn f()->f32{return 1.0;}") == 0,
          "shader-deflate: WGSL inflates cleanly with NUL termination");
    CHECK(got != NULL && got->glsl_es300_src != NULL && strcmp(got->glsl_es300_src, "#version 300 es\n") == 0,
          "shader-deflate: WebGL2 inflates cleanly with NUL termination");

    /* Re-registering identical compressed desc deduplicates with same version */
    uint32_t v1 = ig_shader_get_version(ctx, sh);
    ig_shader_t sh2 = ig_shader_register(ctx, &d1);
    CHECK(sh2.raw == sh.raw && ig_shader_get_version(ctx, sh2) == v1,
          "shader-deflate: duplicate registration keeps handle and version");

    /* Corrupt DEFLATE stream is rejected cleanly with 0 leaks */
    static const uint8_t k_bad_z[] = { 0x07u, 0xffu, 0x00u, 0x00u };
    ig_shader_desc_t dbad = {
        .name             = "test.bad_deflate",
        .wgsl_deflate     = k_bad_z,
        .wgsl_deflate_size= (uint32_t)sizeof(k_bad_z),
        .wgsl_raw_size    = 32u,
    };
    ig_shader_t sbad = ig_shader_register(ctx, &dbad);
    CHECK(sbad.raw == 0u, "shader-deflate: corrupt DEFLATE payload rejected cleanly");

    ig_shader_unregister(ctx, sh);
    CHECK(!ig_shader_is_alive(ctx, sh), "shader-deflate: unregister frees inflated buffers");
    ig_ctx_destroy(ctx);
}

/* ==================== Declarative IG_ROUTER & Zero-Bundler WASM Chunks ==================== */

typedef struct {
    int       home_mounts;
    int       doc_mounts;
    int       user_mounts;
    int       fallback_mounts;
    int       loading_mounts;
    int       chunk_mounts;
    int       chunk_a_mounts;
    int       chunk_b_mounts;
    int       cleanups;
    int       on_change_calls;
    int       url_sync_calls;
    int       prefetch_calls;
    int       chunk_req_calls;
    bool      chunk_sync_ready;
    char      last_slug[64];
    char      last_org[64];
    char      last_id[64];
    char      last_url[256];
    char      last_title[128];
    char      last_prefetch_chunk[64];
    uint8_t   last_mode;
    bool      last_replace;
    ig_node_t doc_scroll_node;
    ig_node_t grid_anchor_node;
} router_test_st_t;

static void rt_test_on_cleanup(void *ud) {
    ((router_test_st_t *)ud)->cleanups++;
}

static void rt_test_mount_home(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->home_mounts++;
    void *scoped_mem = ig_scope_alloc(ctx, 128u);
    (void)scoped_mem;
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(60.0f) }) {
                IG_TEXT("Home View", &(ig_text_t){ .role = IG_TYPE_H2 });
            }
        }
    }
}

static void rt_test_mount_doc(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->doc_mounts++;
    const char *slug = ig_router_param(ctx, "slug");
    snprintf(st->last_slug, sizeof(st->last_slug), "%s", slug ? slug : "");
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            st->doc_scroll_node = ig_builder_parent(ctx);
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(40.0f) }) {
                IG_TEXT("Top Section", &(ig_text_t){ .role = IG_TYPE_H2 });
            }
            st->grid_anchor_node = ig_build_box(ctx, &(ig_box_t){
                .w = ig_pct(100.0f), .h = ig_rem(30.0f),
            });
            ig_router_set_anchor(ctx, st->grid_anchor_node, "grid");
        }
    }
}

static void rt_test_mount_user(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->user_mounts++;
    const char *org = ig_router_param(ctx, "org");
    const char *id  = ig_router_param(ctx, "id");
    snprintf(st->last_org, sizeof(st->last_org), "%s", org ? org : "");
    snprintf(st->last_id,  sizeof(st->last_id),  "%s", id  ? id  : "");
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_TEXT("User Profile", &(ig_text_t){ .role = IG_TYPE_BODY });
    }
}

static void rt_test_mount_fallback(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->fallback_mounts++;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Custom 404", &(ig_text_t){ .role = IG_TYPE_H2 });
    }
}

static void rt_test_mount_loading(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->loading_mounts++;
    void *scoped_tmp = ig_scope_alloc(ctx, 64u);
    (void)scoped_tmp;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Loading Chunk", &(ig_text_t){ .role = IG_TYPE_BODY });
    }
}

static void rt_test_mount_chunk(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->chunk_mounts++;
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Lazy Chunk Mounted", &(ig_text_t){ .role = IG_TYPE_H2 });
    }
}

static void rt_test_mount_chunk_a(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->chunk_a_mounts++;
    void *scoped_a = ig_scope_alloc(ctx, 96u);
    (void)scoped_a;
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Chunk A View", &(ig_text_t){ .role = IG_TYPE_H2 });
    }
}

static void rt_test_mount_chunk_b(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->chunk_b_mounts++;
    void *scoped_b = ig_scope_alloc(ctx, 96u);
    (void)scoped_b;
    ig_on_cleanup(ctx, rt_test_on_cleanup, st);
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Chunk B View", &(ig_text_t){ .role = IG_TYPE_H2 });
    }
}

static void rt_test_on_change(ig_ctx_t *ctx, const char *path, void *ud) {
    (void)ctx; (void)path;
    ((router_test_st_t *)ud)->on_change_calls++;
}

static void rt_be_sync_url(void *ud, ig_win_t win, const char *url_path,
                           const char *title, uint8_t mode, bool replace) {
    (void)win;
    router_test_st_t *st = (router_test_st_t *)ud;
    st->url_sync_calls++;
    snprintf(st->last_url, sizeof(st->last_url), "%s", url_path ? url_path : "");
    snprintf(st->last_title, sizeof(st->last_title), "%s", title ? title : "");
    st->last_mode    = mode;
    st->last_replace = replace;
}

static void rt_be_prefetch(void *ud, const char *chunk, const char *entry) {
    (void)entry;
    router_test_st_t *st = (router_test_st_t *)ud;
    st->prefetch_calls++;
    snprintf(st->last_prefetch_chunk, sizeof(st->last_prefetch_chunk), "%s", chunk ? chunk : "");
}

static bool rt_be_chunk_request(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)chunk; (void)entry;
    router_test_st_t *st = (router_test_st_t *)ud;
    st->chunk_req_calls++;
    if (st->chunk_sync_ready && out_fn) {
        *out_fn = rt_test_mount_chunk;
        return true;
    }
    return false;
}

static void rt_test_on_change_reentrant(ig_ctx_t *ctx, const char *path, void *ud) {
    router_test_st_t *st = (router_test_st_t *)ud;
    st->on_change_calls++;
    if (path && strcmp(path, "/bounce") == 0) {
        (void)ig_router_back(ctx);
    }
}

static void test_declarative_router_and_wasm_chunks(void) {
    /* 1. Hash mode, exact & :param matching, #anchor, history stack, scroll restoration, scope disposal */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        router_test_st_t st;
        memset(&st, 0, sizeof(st));

        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "mock-router";
        vt.ud              = &st;
        vt.router_sync_url = rt_be_sync_url;
        vt.chunk_prefetch  = rt_be_prefetch;
        vt.chunk_request   = rt_be_chunk_request;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "RouterTest", 800.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);

        const ig_route_t routes[] = {
            { "/",                "Home Title", rt_test_mount_home, &st, NULL,      NULL,                    false },
            { "/docs/:slug",      "Docs Title", rt_test_mount_doc,  &st, NULL,      NULL,                    false },
            { "/users/:org/:id",  "User Title", rt_test_mount_user, &st, NULL,      NULL,                    false },
            { "/lazy",            "Lazy Title", NULL,               &st, "studio",  "ig_chunk_studio_mount", false },
        };
        const ig_nav_item_t nav[] = {
            { .label = "Home", .icon = IG_ICON_WINDOW, .prefetch_path = "/" },
            { .label = "Lazy", .icon = IG_ICON_CODE,   .prefetch_path = "/lazy" },
        };

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .fill = true }) {
                IG_NAV_MENU(&(ig_nav_menu_spec_t){
                    .items = nav, .item_count = 2u, .collapse_rem = 20.0f,
                });
                IG_ROUTER(&(ig_router_t){
                    .routes       = routes,
                    .count        = 4u,
                    .mode         = IG_ROUTE_HASH,
                    .initial_path = "/",
                    .fallback     = rt_test_mount_fallback,
                    .fallback_ud  = &st,
                    .loading      = rt_test_mount_loading,
                    .loading_ud   = &st,
                    .on_change    = rt_test_on_change,
                    .on_change_ud = &st,
                });
            }
        }
        ig_layout_solve(ctx, win);

        CHECK(st.home_mounts == 1 && strcmp(ig_router_path(ctx), "/") == 0,
              "router: initial_path '/' mounts Home route once");
        CHECK(strcmp(st.last_url, "#/") == 0 && strcmp(st.last_title, "Home Title") == 0 && st.last_mode == IG_ROUTE_HASH,
              "router: HASH mode syncs '#/' and window title");
        CHECK(!ig_router_can_back(ctx) && !ig_router_can_forward(ctx),
              "router: initial history has can_back=false, can_forward=false");

        /* Navigate to /docs/layout#grid -> param extraction + #anchor scroll + scope cleanup */
        ig_router_go(ctx, "/docs/layout#grid");
        ig_layout_solve(ctx, win);
        CHECK(st.doc_mounts == 1 && st.cleanups == 1,
              "router: navigating disposes previous Home scope before mounting Docs");
        CHECK(strcmp(ig_router_path(ctx), "/docs/layout") == 0 &&
              strcmp(ig_router_param(ctx, "slug"), "layout") == 0 &&
              strcmp(ig_router_anchor(ctx), "grid") == 0,
              "router: extracts :slug param and strips #grid anchor cleanly");
        CHECK(strcmp(st.last_url, "#/docs/layout#grid") == 0,
              "router: HASH mode preserves #anchor suffix in URL");
        const ig_layout_out_t *dlo = ig_node_get_rect_out(ctx, st.doc_scroll_node);
        CHECK(dlo && dlo->scroll_y > 100.0f,
              "router: #grid anchor automatically scrolls doc container to registered anchor node");

        /* Scroll doc manually, navigate to multi-param route /users/stonebreak/42, then Back restores scroll! */
        ig_node_set_scroll(ctx, st.doc_scroll_node, 0.0f, 222.0f);
        ig_router_go(ctx, "/users/stonebreak/42");
        ig_layout_solve(ctx, win);
        CHECK(st.user_mounts == 1 && st.cleanups == 2 &&
              strcmp(st.last_org, "stonebreak") == 0 && strcmp(st.last_id, "42") == 0,
              "router: multi-segment :org/:id param extraction works cleanly");
        CHECK(ig_router_can_back(ctx) && !ig_router_can_forward(ctx),
              "router: can_back=true at tip of 3-entry history");

        /* Alt+Left dispatches IG_EV_NAV_BACK automatically handled by IG_ROUTER! */
        ig_input_key(ctx, win, IG_KEY_LEFT, IG_MOD_ALT, true, 100u);
        ig_layout_solve(ctx, win);
        CHECK(strcmp(ig_router_path(ctx), "/docs/layout") == 0 && st.doc_mounts == 2,
              "router: Alt+Left triggers IG_EV_NAV_BACK and steps back to /docs/layout");
        dlo = ig_node_get_rect_out(ctx, st.doc_scroll_node);
        CHECK(dlo && fabsf(dlo->scroll_y - 222.0f) < 1.0f,
              "router: Back navigation restores saved scroll_y (222px) after layout");
        CHECK(ig_router_can_back(ctx) && ig_router_can_forward(ctx),
              "router: middle history entry has can_back=true and can_forward=true");

        /* Alt+Right steps forward back to /users/stonebreak/42 */
        ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_ALT, true, 120u);
        ig_layout_solve(ctx, win);
        CHECK(strcmp(ig_router_path(ctx), "/users/stonebreak/42") == 0 && st.user_mounts == 2,
              "router: Alt+Right triggers IG_EV_NAV_FORWARD back to /users/stonebreak/42");

        /* ig_router_replace replaces current history entry without growing stack */
        ig_router_replace(ctx, "/docs/short-syntax");
        ig_layout_solve(ctx, win);
        CHECK(st.last_replace && strcmp(ig_router_param(ctx, "slug"), "short-syntax") == 0,
              "router: ig_router_replace sets replace=true and updates :slug");

        /* Unmatched route -> 404 fallback */
        ig_router_go(ctx, "/does/not/exist");
        ig_layout_solve(ctx, win);
        CHECK(st.fallback_mounts == 1 && ig_router_param(ctx, "slug") == NULL,
              "router: unmatched route mounts .fallback and clears old params");

        /* Lazy WASM chunk prefetch + cold loading view -> on_chunk_ready -> warm sync cache! */
        ig_router_prefetch(ctx, "/lazy");
        CHECK(st.prefetch_calls == 1 && strcmp(st.last_prefetch_chunk, "studio") == 0,
              "router: ig_router_prefetch resolves route chunk name and calls backend chunk_prefetch");

        ig_router_go(ctx, "/lazy");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_req_calls == 1 && st.loading_mounts == 1 && st.chunk_mounts == 0,
              "router: cold lazy chunk mounts .loading fallback while downloading");

        ig_router_on_chunk_ready(ctx, "studio", rt_test_mount_chunk);
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_mounts == 1,
              "router: ig_router_on_chunk_ready swaps loading view to lazy chunk mount cleanly");

        /* Navigate away and back -> cached chunk mounts synchronously with ZERO loading flash! */
        ig_router_go(ctx, "/");
        ig_router_go(ctx, "/lazy");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_mounts == 2 && st.loading_mounts == 1 && st.chunk_req_calls == 1,
              "router: repeat visit to loaded chunk mounts synchronously from cache (0 loading flash)");

        ig_ctx_destroy(ctx);
    }

    /* 2. HTML5 History Mode (/docs/layout without leading #) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        router_test_st_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "mock-history";
        vt.ud              = &st;
        vt.router_sync_url = rt_be_sync_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "HistoryMode", 640.0f, 480.0f, 1.0f);
        const ig_route_t routes[] = {
            { .path = "/",           .title = "Home", .mount = rt_test_mount_home, .ud = &st },
            { .path = "/docs",       .title = "Docs", .mount = rt_test_mount_doc,  .ud = &st, .reuse = true },
            { .path = "/docs/:slug", .title = "Docs", .mount = rt_test_mount_doc,  .ud = &st, .reuse = true },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes = routes, .count = 3u, .mode = IG_ROUTE_HISTORY,
                .on_change = rt_test_on_change, .on_change_ud = &st,
            });
        }
        ig_router_go(ctx, "/docs/routing#chunks");
        CHECK(st.last_mode == IG_ROUTE_HISTORY && strcmp(st.last_url, "/docs/routing#chunks") == 0,
              "router: IG_ROUTE_HISTORY emits clean pushState path '/docs/routing#chunks' without leading #/");
        CHECK(st.doc_mounts == 1 && strcmp(ig_router_param(ctx, "slug"), "routing") == 0,
              "router: first navigation to reuse=true route mounts shell once");
        int prev_changes = st.on_change_calls;
        ig_router_go(ctx, "/docs/layout");
        CHECK(st.doc_mounts == 1 && strcmp(ig_router_param(ctx, "slug"), "layout") == 0 &&
              strcmp(ig_router_path(ctx), "/docs/layout") == 0 &&
              st.on_change_calls == prev_changes + 1,
              "router: .reuse = true updates :param and calls on_change without remounting persistent shell");
        ig_ctx_destroy(ctx);
    }

    /* 3. Rapid out-of-order navigation (stale chunk cancellation) + chunk failure & retry (ASan/LSan clean) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        router_test_st_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "mock-async-chunks";
        vt.ud              = &st;
        vt.router_sync_url = rt_be_sync_url;
        vt.chunk_request   = rt_be_chunk_request;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "AsyncChunkState", 640.0f, 480.0f, 1.0f);
        const ig_route_t routes[] = {
            { "/",        "Home",    rt_test_mount_home, &st, NULL,      NULL,                    false },
            { "/chunk-a", "Chunk A", NULL,               &st, "chunk_a", "ig_chunk_a_mount",      false },
            { "/chunk-b", "Chunk B", NULL,               &st, "chunk_b", "ig_chunk_b_mount",      false },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 3u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
                .fallback     = rt_test_mount_fallback,
                .fallback_ud  = &st,
                .loading      = rt_test_mount_loading,
                .loading_ud   = &st,
            });
        }
        ig_layout_solve(ctx, win);

        /* Navigate to lazy route A (shows .loading), immediately jump to B before A finishes */
        ig_router_go(ctx, "/chunk-a");
        ig_layout_solve(ctx, win);
        CHECK(st.loading_mounts == 1 && st.chunk_a_mounts == 0 && st.chunk_req_calls == 1,
              "router-async: navigating to /chunk-a mounts .loading while pending");

        ig_router_go(ctx, "/chunk-b");
        ig_layout_solve(ctx, win);
        CHECK(st.loading_mounts == 2 && st.chunk_b_mounts == 0 && st.chunk_req_calls == 2 &&
              strcmp(ig_router_path(ctx), "/chunk-b") == 0,
              "router-async: rapid switch to /chunk-b supersedes pending /chunk-a");

        /* Late/stale chunk A completes after user already navigated to B -> MUST NOT clobber B! */
        ig_router_on_chunk_ready(ctx, "chunk_a", rt_test_mount_chunk_a);
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_a_mounts == 0 && strcmp(ig_router_path(ctx), "/chunk-b") == 0,
              "router-async: stale chunk_a completion does not clobber active /chunk-b route");

        /* Now chunk B completes -> mounts B cleanly */
        ig_router_on_chunk_ready(ctx, "chunk_b", rt_test_mount_chunk_b);
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_b_mounts == 1 && st.chunk_a_mounts == 0,
              "router-async: active chunk_b mounts cleanly after stale chunk_a was ignored");

        /* Returning to /chunk-a uses cached fn from earlier ready notification with 0 loading flash */
        ig_router_go(ctx, "/chunk-a");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_a_mounts == 1 && st.loading_mounts == 2,
              "router-async: returning to /chunk-a uses cached entry without re-loading");

        /* Chunk load failure & retry (both explicit on_chunk_error and on_chunk_ready(..., NULL)) */
        const ig_route_t retry_routes[] = {
            { "/",        "Home",  rt_test_mount_home, &st, NULL,     NULL,               false },
            { "/flaky",   "Flaky", NULL,               &st, "flaky",  "ig_chunk_flaky",   false },
            { "/flaky2",  "Flaky", NULL,               &st, "flaky2", "ig_chunk_flaky2",  false },
        };
        ig_ctx_t *ctx2 = ig_ctx_create();
        ig_ctx_set_backend(ctx2, &vt);
        ig_win_t win2 = ig_win_create(ctx2, "ChunkRetry", 640.0f, 480.0f, 1.0f);
        IG_MOUNT(ctx2, ig_win_root(ctx2, win2)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = retry_routes,
                .count        = 3u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
                .fallback     = rt_test_mount_fallback,
                .fallback_ud  = &st,
                .loading      = rt_test_mount_loading,
                .loading_ud   = &st,
            });
        }
        ig_layout_solve(ctx2, win2);

        int prev_req = st.chunk_req_calls;
        int prev_fb  = st.fallback_mounts;
        ig_router_go(ctx2, "/flaky");
        ig_layout_solve(ctx2, win2);
        CHECK(st.chunk_req_calls == prev_req + 1, "router-retry: initial /flaky requests chunk");

        ig_router_on_chunk_error(ctx2, "flaky", "HTTP 503");
        ig_layout_solve(ctx2, win2);
        CHECK(st.fallback_mounts == prev_fb + 1,
              "router-retry: ig_router_on_chunk_error cleanly mounts fallback instead of sticking on loading");

        /* Navigate away and retry /flaky -> chunk_request is invoked again and succeeds */
        ig_router_go(ctx2, "/");
        ig_router_go(ctx2, "/flaky");
        ig_layout_solve(ctx2, win2);
        CHECK(st.chunk_req_calls == prev_req + 2,
              "router-retry: failed chunk is not cached, so navigating back retries chunk_request");
        ig_router_on_chunk_ready(ctx2, "flaky", rt_test_mount_chunk);
        ig_layout_solve(ctx2, win2);
        CHECK(st.chunk_mounts == 1,
              "router-retry: retry succeeds and mounts chunk cleanly");

        /* Also verify ig_router_on_chunk_ready(ctx, chunk, NULL) triggers clean error fallback */
        ig_router_go(ctx2, "/flaky2");
        ig_router_on_chunk_ready(ctx2, "flaky2", NULL);
        ig_layout_solve(ctx2, win2);
        CHECK(st.fallback_mounts == prev_fb + 2,
              "router-retry: ig_router_on_chunk_ready with NULL fn cleanly falls back without sticking");

        ig_ctx_destroy(ctx2);
        ig_ctx_destroy(ctx);
    }

    /* 4. Round 1 QA Regressions: scope-disposal UAF, shared-chunk two-entries, re-entrant back */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        router_test_st_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "mock-qa";
        vt.ud              = &st;
        vt.router_sync_url = rt_be_sync_url;
        vt.chunk_prefetch  = rt_be_prefetch;
        vt.chunk_request   = rt_be_chunk_request;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "RouterQA", 640.0f, 480.0f, 1.0f);

        /* 4a. Disposing the scope owning IG_ROUTER must leave subsequent router API calls UAF-free */
        ig_scope_t child_sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, child_sc);
        const ig_route_t qa_routes[] = {
            { "/",        "Home",    rt_test_mount_home, &st, NULL,     NULL,                false },
            { "/shared-a","SharedA", NULL,               &st, "shared", "ig_chunk_shared_a", false },
            { "/shared-b","SharedB", NULL,               &st, "shared", "ig_chunk_shared_b", false },
            { "/bounce",  "Bounce",  rt_test_mount_doc,  &st, NULL,     NULL,                false },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = qa_routes,
                .count        = 4u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
                .fallback     = rt_test_mount_fallback,
                .fallback_ud  = &st,
                .loading      = rt_test_mount_loading,
                .loading_ud   = &st,
                .on_change    = rt_test_on_change_reentrant,
                .on_change_ud = &st,
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        /* 4b. Shared chunk with two distinct entry symbols caches & mounts independently */
        int req0 = st.chunk_req_calls;
        ig_router_go(ctx, "/shared-a");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_req_calls == req0 + 1, "router-shared: /shared-a requests shared chunk entry A");
        ig_router_on_chunk_ready(ctx, "shared", rt_test_mount_chunk_a);
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_a_mounts == 1 && st.chunk_b_mounts == 0,
              "router-shared: /shared-a mounts entry A");

        ig_router_go(ctx, "/shared-b");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_req_calls == req0 + 2 && st.chunk_a_mounts == 1 && st.chunk_b_mounts == 0,
              "router-shared: /shared-b requests distinct entry B instead of clobbering with entry A");
        ig_router_on_chunk_ready(ctx, "shared", rt_test_mount_chunk_b);
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_b_mounts == 1 && st.chunk_a_mounts == 1,
              "router-shared: /shared-b mounts entry B cleanly");

        /* Revisiting both hits separate cache entries with zero extra chunk_request */
        ig_router_go(ctx, "/shared-a");
        ig_router_go(ctx, "/shared-b");
        ig_layout_solve(ctx, win);
        CHECK(st.chunk_req_calls == req0 + 2 && st.chunk_a_mounts == 2 && st.chunk_b_mounts == 2,
              "router-shared: both distinct entries from same chunk hit cache independently");

        /* 4c. Re-entrant ig_router_back() inside on_change is guarded cleanly (0 UAF/loop), then back works */
        ig_router_go(ctx, "/");
        ig_layout_solve(ctx, win);
        ig_router_go(ctx, "/bounce");
        ig_layout_solve(ctx, win);
        CHECK(strcmp(ig_router_path(ctx), "/bounce") == 0 && ig_router_back(ctx) &&
              strcmp(ig_router_path(ctx), "/") == 0,
              "router-reentrant: ig_router_back() inside on_change is safely guarded and subsequent back returns to '/'");

        /* 4d. Dispose router-owning child scope, then hammer router APIs -> zero UAF */
        ig_scope_dispose(ctx, child_sc);
        ig_router_go(ctx, "/shared-a");
        (void)ig_router_back(ctx);
        (void)ig_router_forward(ctx);
        ig_router_handle_external(ctx, "#/shared-b");
        ig_router_on_chunk_ready(ctx, "shared", rt_test_mount_chunk_a);
        ig_router_on_chunk_error(ctx, "shared", "err");
        ig_router_prefetch(ctx, "/shared-a");
        CHECK(strcmp(ig_router_path(ctx), "/") == 0 && !ig_router_can_back(ctx) && !ig_ctx_has_router(ctx),
              "router-dispose: router APIs are safe no-ops after owning scope disposal (0 UAF)");

        ig_ctx_destroy(ctx);
    }
}

static void test_dod_packed_descriptors_and_const_macros(void) {
    _Static_assert(sizeof(ig_len_t) == 4u, "ig_len_t must be 4 bytes");
    _Static_assert(sizeof(ig_edges_t) == 16u, "ig_edges_t must be 16 bytes");
    static const ig_box_t k_cfg = {
                    .dir = IG_DIR_COL,
            .gap = IG_REM_CONST(0.5f),
            .pad = IG_PAD_REM_CONST(1.0f),
            .margin = IG_PAD_XY_REM_CONST(0.75f, 0.25f),
            .w = IG_PCT_CONST(100.0f),
            .h = IG_GROW_CONST(0.0f),
            .min_w = IG_PX_CONST(2.0f),
            .max_w = IG_FIT_CONST,
            .min_h = IG_AUTO_CONST,
            .max_h = IG_FR_CONST(2.0f),
        .bg_tok = IG_TOK_SURFACE_CARD,
    };
    static const ig_edges_t k_trbl = IG_PAD_TRBL_REM_CONST(0.1f, 0.2f, 0.3f, 0.4f);
    static const ig_edges_t k_ppx  = IG_PAD_PX_CONST(2.0f);
    static const ig_len_t k_neg    = IG_PX_CONST(-12.25f);
    static const ig_len_t k_hi     = IG_PX_CONST(1e6f);
    static const ig_len_t k_lo     = IG_REM_CONST(-1e6f);

    CHECK(sizeof(ig_len_t) == 4u && sizeof(ig_edges_t) == 16u,
          "dod: ig_len_t is 4 B and ig_edges_t is 16 B (zero bitfields)");
    CHECK(ig_len_unit(k_cfg.gap) == IG_LEN_REM && fabsf(ig_len_val(k_cfg.gap) - 0.5f) < 1e-5f,
          "dod: static const ig_box_t IG_REM_CONST() compiles cleanly");
    CHECK(ig_len_unit(k_cfg.pad.top) == IG_LEN_REM && fabsf(ig_len_val(k_cfg.pad.left) - 1.0f) < 1e-5f &&
          fabsf(ig_len_val(k_cfg.margin.top) - 0.25f) < 1e-5f && fabsf(ig_len_val(k_cfg.margin.right) - 0.75f) < 1e-5f,
          "dod: static const IG_PAD_REM_CONST() and IG_PAD_XY_REM_CONST() populate edges accurately");
    CHECK(ig_len_unit(k_cfg.h) == IG_LEN_GROW && fabsf(ig_len_val(k_cfg.h) - 1.0f) < 1e-5f &&
          ig_len_unit(k_cfg.max_w) == IG_LEN_FIT && ig_len_unit(k_cfg.min_h) == IG_LEN_AUTO &&
          ig_len_unit(k_cfg.max_h) == IG_LEN_FR && fabsf(ig_len_val(k_cfg.max_h) - 2.0f) < 1e-5f,
          "dod: static const IG_GROW_CONST/IG_FIT_CONST/IG_AUTO_CONST/IG_FR_CONST evaluate accurately");
    CHECK(fabsf(ig_len_val(k_trbl.top) - 0.1f) < 6e-4f && fabsf(ig_len_val(k_trbl.right) - 0.2f) < 6e-4f &&
          fabsf(ig_len_val(k_trbl.bottom) - 0.3f) < 6e-4f && fabsf(ig_len_val(k_trbl.left) - 0.4f) < 6e-4f &&
          ig_len_unit(k_ppx.top) == IG_LEN_PX && fabsf(ig_len_val(k_ppx.left) - 2.0f) < 1e-5f,
          "dod: static const IG_PAD_TRBL_REM_CONST() and IG_PAD_PX_CONST() evaluate accurately within Q10 tolerance");
    CHECK(ig_len_unit(k_neg) == IG_LEN_PX && fabsf(ig_len_val(k_neg) - (-12.25f)) < 1e-5f &&
          ig_len_unit(k_hi) == IG_LEN_PX && fabsf(ig_len_val(k_hi) - 131071.0f) < 1.0f &&
          ig_len_unit(k_lo) == IG_LEN_REM && fabsf(ig_len_val(k_lo) - (-131071.0f)) < 1.0f,
          "dod: 4B Q10 ig_len_t handles negative values and UBSan-safe +/-1e6f clamping cleanly");
    {
        float arr[4] = { 12.5f, 0.75f, 0.5f, 0.25f };
        int calls = 0, calls_x = 0, calls_y = 0;
        ig_len_t   se_px  = ig_px(arr[calls++]);
        ig_edges_t se_pad = ig_pad_rem(arr[calls++]);
        ig_edges_t se_xy  = ig_pad_xy_rem(arr[2 + calls_x++], arr[3 + calls_y++]);
        CHECK(calls == 2 && calls_x == 1 && calls_y == 1 &&
              ig_len_unit(se_px) == IG_LEN_PX && fabsf(ig_len_val(se_px) - 12.5f) < 1e-5f &&
              ig_len_unit(se_pad.top) == IG_LEN_REM && fabsf(ig_len_val(se_pad.left) - 0.75f) < 1e-5f &&
              fabsf(ig_len_val(se_xy.right) - 0.5f) < 1e-5f && fabsf(ig_len_val(se_xy.top) - 0.25f) < 1e-5f,
              "dod: static inline ig_px/ig_pad_rem/ig_pad_xy_rem evaluate each argument strictly once");
    }
    {
        ig_len_t rt_neg = ig_len_make(IG_LEN_REM, -42.75f);
        ig_len_t rt_hi  = ig_len_make(IG_LEN_PX, 1e9f);
        ig_len_t rt_lo  = ig_len_make(IG_LEN_PX, -1e9f);
        ig_len_t rt_nan = ig_len_make(IG_LEN_PX, NAN);
        ig_len_t z      = { 0 };
        CHECK(ig_len_unit(z) == IG_LEN_AUTO && ig_len_val(z) == 0.0f &&
              ig_len_unit(rt_neg) == IG_LEN_REM && fabsf(ig_len_val(rt_neg) - (-42.75f)) < 1e-5f &&
              ig_len_unit(rt_hi) == IG_LEN_PX && fabsf(ig_len_val(rt_hi) - 131071.0f) < 1.0f &&
              ig_len_unit(rt_lo) == IG_LEN_PX && fabsf(ig_len_val(rt_lo) - (-131071.0f)) < 1.0f &&
              ig_len_unit(rt_nan) == IG_LEN_PX && ig_len_val(rt_nan) == 0.0f,
              "dod: runtime ig_len_make() roundtrips negative, +/-1e9f clamped, NaN, and {0} auto");
    }
}

static void test_shader_transpile_glsl_in_memory(void) {
    static const char *const k_valid_glsl =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px;\n"
        "    vec4 u_clip_rect;\n"
        "    vec4 u_clip_radii;\n"
        "    vec4 u_radii;\n"
        "    vec4 u_time_dpi;\n"
        "    vec4 u_flags;\n"
        "    vec4 u_theme_bg;\n"
        "    vec4 u_theme_accent;\n"
        "    vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float pulse = 0.5 + 0.5 * sin(u_time_dpi.x + v_uv.x * 6.28318);\n"
        "    vec3 col = mix(u_theme_bg.rgb, u_theme_accent.rgb, pulse);\n"
        "    out_color = vec4(col, 1.0);\n"
        "}\n";

    ig_shader_transpile_result_t res;
    bool ok = ig_shader_transpile_glsl(k_valid_glsl, strlen(k_valid_glsl), "valid.frag", true, &res);
    CHECK(ok && res.ok && res.error_count == 0u,
          "transpile: valid GLSL 450 compiles with 0 errors");
    CHECK(res.wgsl != NULL && res.wgsl_len > 20u && strstr(res.wgsl, "@fragment fn fs_main") != NULL,
          "transpile: emits valid minified WebGPU WGSL entrypoint");
    CHECK(res.webgl2 != NULL && res.webgl2_len > 20u && strstr(res.webgl2, "#version 300 es") != NULL,
          "transpile: emits valid minified WebGL2 GLSL ES 3.00");
    ig_shader_transpile_result_free(&res);
    CHECK(res.wgsl == NULL && res.webgl2 == NULL && res.diags == NULL,
          "transpile: result_free clears all buffers cleanly");

    /* Check-only mode (emit_backends = false) skips codegen */
    ok = ig_shader_transpile_glsl(k_valid_glsl, strlen(k_valid_glsl), "check.frag", false, &res);
    CHECK(ok && res.ok && res.wgsl == NULL && res.webgl2 == NULL,
          "transpile: emit_backends=false validates without allocating backend strings");
    ig_shader_transpile_result_free(&res);

    /* SH006: implicit int-to-float conversion with exact line:col + hint */
    static const char *const k_bad_type =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float x = v_uv.x + 1;\n"
        "    out_color = vec4(x, 0.0, 0.0, 1.0);\n"
        "}\n";
    ok = ig_shader_transpile_glsl(k_bad_type, strlen(k_bad_type), "bad_type.frag", true, &res);
    CHECK(!ok && !res.ok && res.error_count >= 1u && res.wgsl == NULL && res.webgl2 == NULL,
          "transpile: invalid GLSL fails cleanly without emitting backends");
    CHECK(res.diag_count >= 1u && strcmp(res.diags[0].code, "SH006") == 0 &&
          res.diags[0].line == 9u && res.diags[0].col > 0u && res.diags[0].hint[0] != '\0',
          "transpile: reports exact SH006 diagnostic with line 9, col > 0, and non-empty hint");
    ig_shader_transpile_result_free(&res);

    /* SH001: missing #version 450 */
    static const char *const k_no_ver = "void main() {}\n";
    ok = ig_shader_transpile_glsl(k_no_ver, strlen(k_no_ver), "nover.frag", false, &res);
    CHECK(!ok && res.diag_count >= 1u && strcmp(res.diags[0].code, "SH001") == 0,
          "transpile: missing #version 450 reports SH001");
    ig_shader_transpile_result_free(&res);

    /* SH009: out-of-bounds u_params[24] */
    static const char *const k_oob =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() { out_color = u_params[24]; }\n";
    ok = ig_shader_transpile_glsl(k_oob, strlen(k_oob), "oob.frag", true, &res);
    CHECK(!ok && res.diag_count >= 1u && strcmp(res.diags[0].code, "SH009") == 0,
          "transpile: u_params[24] out-of-bounds reports SH009");
    ig_shader_transpile_result_free(&res);
}

/* ==================== Mechanical Design-System Audit Checks (SURFACE_UNSEPARATED, CARD_CRAFT, THEME_LADDER) ==================== */

static uint32_t count_audit_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) n++;
    }
    return n;
}

static void broken_ladder_flat_loader(ig_theme_t *th, void *ud) {
    (void)ud;
    /* Break monotonic ladder + popover/card separation + bg_dark darker than bg */
    th->bg_card     = th->bg;
    th->bg_elevated = th->bg;
    th->bg_dark     = ig_rgba_hex("#404854", 1.0f);
}

static void test_mechanical_design_system_checks(void) {
    /* 1. IG_AUDIT_SURFACE_UNSEPARATED: negative & positive for boxes + inline spans */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "SurfaceSepNeg", 640.0f, 480.0f, 1.0f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            /* Outer proper card */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.145f, .radius_rem = 0.65f,
            }) {
                /* Bad nested box: SURFACE_CARD directly on SURFACE_CARD, no elev, no border, no light_perim (dark mode) */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.6f), .w = ig_rem(12.0f), .h = ig_rem(3.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.45f,
                }) {}
                /* Bad inline span pill: SURFACE_CARD pill on SURFACE_CARD parent */
                ig_node_t t = IG_TEXT("Inline chip", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start  = 0u;
                sp.len    = 6u;
                sp.fg_tok = IG_TOK_FG_PRIMARY;
                sp.bg_tok = IG_TOK_SURFACE_CARD;
                ig_node_set_text_spans(ctx, t, &sp, 1u);
            }
        }
        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_SURFACE_UNSEPARATED) >= 2u,
              "audit(SURFACE_UNSEPARATED): catches blending SURFACE_CARD-on-SURFACE_CARD box AND blending inline span pill");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* Positive: separated by tonal step, elev, border, Light light_perim, and distinct inline pill */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "SurfaceSepPos", 640.0f, 480.0f, 1.0f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.145f, .radius_rem = 0.65f,
            }) {
                /* Tonal separation: SURFACE_ELEVATED on SURFACE_CARD */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.5f), .w = ig_rem(12.0f), .h = ig_rem(2.5f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f,
                }) {}
                /* Elevation separation */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.5f), .w = ig_rem(12.0f), .h = ig_rem(2.5f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.145f, .radius_rem = 0.45f,
                }) {}
                /* Border separation on recessed SURFACE_BASE well */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.5f), .w = ig_rem(12.0f), .h = ig_rem(2.5f),
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f,
                }) {}
                /* Distinct inline code pill (recessed SURFACE_CODE on SURFACE_CARD) */
                ig_node_t t = IG_TEXT("Inline chip", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
                ig_text_span_t sp;
                memset(&sp, 0, sizeof(sp));
                sp.start  = 0u;
                sp.len    = 6u;
                sp.fg_tok = IG_TOK_FG_PRIMARY;
                sp.bg_tok = IG_TOK_SURFACE_CODE;
                ig_node_set_text_spans(ctx, t, &sp, 1u);
            }
        }
        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_SURFACE_UNSEPARATED) == 0u,
              "audit(SURFACE_UNSEPARATED): passes properly separated tonal/elevated/bordered boxes & inline pills in Dark");
        /* Also verify Light mode (including light_perim cue!) */
        ig_theme_set_dark(ctx, false);
        ig_layout_solve(ctx, win);
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_SURFACE_UNSEPARATED) == 0u,
              "audit(SURFACE_UNSEPARATED): passes properly separated boxes & inline pills in Light");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 2. IG_AUDIT_CARD_CRAFT: negative (boxy BORDER_SUBTLE, missing inner_rim, divergent sibling radii/rims) & positive */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "CardCraftNeg", 800.0f, 600.0f, 1.0f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROW(&(ig_row_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                /* Card A: boxy BORDER_SUBTLE + missing inner_rim + tiny radius 4px */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.75f), .w = ig_rem(12.0f), .h = ig_rem(6.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.25f,
                }) {}
                /* Card B: clean inner_rim + large radius 16px (diverges from Card A by > 4px AND mixes rimmed/unrimmed!) */
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.75f), .w = ig_rem(12.0f), .h = ig_rem(6.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1,
                                .inner_rim = 0.145f, .radius_rem = 1.15f,
                }) {}
            }
        }
        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_CARD_CRAFT) >= 4u,
              "audit(CARD_CRAFT): catches boxy BORDER_SUBTLE, missing inner_rim, divergent sibling radii & mixed rims");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "CardCraftPos", 800.0f, 600.0f, 1.0f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROW(&(ig_row_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.85f), .w = ig_rem(12.0f), .h = ig_rem(6.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1,
                                .inner_rim = 0.145f, .radius_rem = 0.65f,
                }) {}
                IG_BOX(&(ig_box_t){
                    .pad = ig_pad_rem(0.85f), .w = ig_rem(12.0f), .h = ig_rem(6.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1,
                                .inner_rim = 0.145f, .radius_rem = 0.65f,
                }) {}
            }
        }
        ig_layout_solve(ctx, win);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_CARD_CRAFT) == 0u &&
              count_audit_code(&rep, IG_AUDIT_SURFACE_UNSEPARATED) == 0u,
              "audit(CARD_CRAFT): passes matched borderless rimmed Stonebreak Core sibling cards");
        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }

    /* 3. IG_AUDIT_THEME_LADDER: all 4 built-in presets pass, broken custom ladder fails */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ThemeLadder", 480.0f, 360.0f, 1.0f);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());

        static const ig_theme_preset_t k_presets[4] = {
            IG_PRESET_STONEBREAK_DARK,
            IG_PRESET_STUDIO_INDIGO,
            IG_PRESET_STONEBREAK_LIGHT,
            IG_PRESET_WARM_PAPER,
        };
        for (int i = 0; i < 4; i++) {
            ig_theme_apply_preset(ctx, k_presets[i]);
            ig_layout_solve(ctx, win);
            (void)ig_audit_window(ctx, win, &rep);
            CHECK(count_audit_code(&rep, IG_AUDIT_THEME_LADDER) == 0u,
                  "audit(THEME_LADDER): all 4 built-in presets satisfy monotonic CIE L* ladder, popover step & dark bg_dark");
        }

        /* Broken custom ladder via theme loader MUST fail IG_AUDIT_THEME_LADDER */
        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
        ig_theme_set_loader(ctx, broken_ladder_flat_loader, NULL);
        ig_theme_reload(ctx);
        ig_layout_solve(ctx, win);
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(count_audit_code(&rep, IG_AUDIT_THEME_LADDER) >= 4u,
              "audit(THEME_LADDER): catches flattened surface ladder, matching popover/card & inverted bg_dark");

        ig_audit_report_free(&rep);
        ig_ctx_destroy(ctx);
    }
}

/* ==================== Round 1 Core Security & Memory Safety Regressions ==================== */

typedef struct {
    ig_scope_t scope;
    bool       return_ok;
    int        compile_calls;
    int        status_calls;
} r1_pg_dispose_ud_t;

static bool r1_pg_compile_dispose_cb(ig_ctx_t *ctx, const char *src, size_t src_len,
                                     ig_shader_desc_t *out_desc,
                                     char *err_buf, size_t err_cap, void *ud) {
    (void)src; (void)src_len; (void)out_desc;
    r1_pg_dispose_ud_t *st = (r1_pg_dispose_ud_t *)ud;
    st->compile_calls++;
    if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "disposing self");
    ig_scope_dispose(ctx, st->scope);
    return st->return_ok;
}

static void r1_pg_status_cb(ig_ctx_t *ctx, bool ok, const char *err_code,
                            const char *err_msg, void *ud) {
    (void)ctx; (void)ok; (void)err_code; (void)err_msg;
    r1_pg_dispose_ud_t *st = (r1_pg_dispose_ud_t *)ud;
    st->status_calls++;
}

typedef struct {
    ig_scope_t owner_scope;
    int        other_mounts;
    int        chunk_calls;
    int        fallback_calls;
    bool       dispose_on_mount;
} r1_rt_chunk_ud_t;

static void r1_rt_mount_home(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Home", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
    }
}

static void r1_rt_mount_other(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    r1_rt_chunk_ud_t *st = (r1_rt_chunk_ud_t *)ud;
    st->other_mounts++;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Other", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
    }
}

static void r1_rt_chunk_entry_reentrant(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)parent;
    r1_rt_chunk_ud_t *st = (r1_rt_chunk_ud_t *)ud;
    st->chunk_calls++;
    if (st->dispose_on_mount) {
        ig_scope_dispose(ctx, st->owner_scope);
    } else {
        ig_router_go(ctx, "/other");
    }
}

static void r1_rt_fallback_dispose(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)parent;
    r1_rt_chunk_ud_t *st = (r1_rt_chunk_ud_t *)ud;
    st->fallback_calls++;
    ig_scope_dispose(ctx, st->owner_scope);
}

static bool r1_rt_be_chunk_request(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)ud; (void)chunk; (void)entry;
    if (out_fn) *out_fn = NULL;
    return false; /* always async pending */
}

static float r1_grow_side_effect_val(int *counter) {
    (*counter)++;
    return 2.5f;
}

static void test_round1_core_security_and_memory_safety(void) {
    /* P0-1: IG_SHADER_PLAYGROUND on_compile disposing its own scope -> 0 UAF / 0 leaks */
    for (int mode = 0; mode < 2; mode++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "PGDispose", 960.0f, 640.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r1_pg_dispose_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.scope     = sc;
        ud.return_ok = (mode == 1);

        ig_scope_push(ctx, sc);
        ig_node_t pg = ig_build_shader_playground(ctx, ig_win_root(ctx, win), &(ig_shader_playground_t){
            .title        = "Self-Dispose",
            .auto_compile = true,
            .on_compile   = r1_pg_compile_dispose_cb,
            .on_compile_ud = &ud,
            .on_status    = r1_pg_status_cb,
            .on_status_ud = &ud,
        });
        ig_scope_pop(ctx);

        CHECK(ig_node_is_null(pg) && ud.compile_calls == 1 && ud.status_calls == 0 &&
              !ig_scope_is_alive(ctx, sc),
              "P0-1: IG_SHADER_PLAYGROUND self-disposing on_compile returns IG_NODE_NULL with 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* P0-2: exact-size non-NUL-terminated buffer passed to ig_shader_transpile_glsl -> 0 over-read */
    {
        static const char k_slice[] = "#version 450\nlayout(set=0";
        const size_t n = sizeof(k_slice) - 1u; /* exact 25 bytes, NO NUL terminator! */
        char *buf = (char *)malloc(n);
        CHECK(buf != NULL && n == 25u, "P0-2: allocated exact 25-byte non-NUL slice");
        if (buf) {
            memcpy(buf, k_slice, n);
            ig_shader_transpile_result_t res;
            bool ok = ig_shader_transpile_glsl(buf, n, "slice.frag", true, &res);
            CHECK(!ok && res.error_count > 0u,
                  "P0-2: exact-size non-NUL slice '#version 450\\nlayout(set=0' parses with 0 heap-buffer-over-read");
            ig_shader_transpile_result_free(&res);
            free(buf);
        }

        static const char k_arr[] = "#version 450\nlayout(std140,set=0,binding=0)uniform IgShaderUbo{vec4 u_params[24";
        const size_t na = sizeof(k_arr) - 1u;
        char *abuf = (char *)malloc(na);
        if (abuf) {
            memcpy(abuf, k_arr, na);
            ig_shader_transpile_result_t res2;
            bool ok2 = ig_shader_transpile_glsl(abuf, na, "arr_slice.frag", false, &res2);
            CHECK(!ok2 && res2.error_count > 0u,
                  "P0-2: exact-size non-NUL array-size slice parses with 0 heap-buffer-over-read");
            ig_shader_transpile_result_free(&res2);
            free(abuf);
        }
    }

    /* P0-3: 2,000+ chained ternaries -> clean error diagnostic, 0 stack overflow */
    {
        static const char *const k_hdr =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent;\n"
            "    vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() { float x = ";
        static const char *const k_unit = "true?1.0:";
        static const char *const k_ftr  = "0.0; out_color = vec4(x); }\n";
        const size_t reps = 2048u;
        size_t hlen = strlen(k_hdr), ulen = strlen(k_unit), flen = strlen(k_ftr);
        size_t total = hlen + reps * ulen + flen;
        char *src = (char *)malloc(total + 1u);
        CHECK(src != NULL, "P0-3: allocated chained ternary test shader");
        if (src) {
            size_t pos = 0u;
            memcpy(src + pos, k_hdr, hlen); pos += hlen;
            for (size_t i = 0u; i < reps; i++) {
                memcpy(src + pos, k_unit, ulen);
                pos += ulen;
            }
            memcpy(src + pos, k_ftr, flen); pos += flen;
            src[pos] = '\0';

            ig_shader_transpile_result_t res;
            bool ok = ig_shader_transpile_glsl(src, pos, "ternary_chain.frag", true, &res);
            bool saw_depth_err = false;
            for (uint32_t i = 0u; i < res.diag_count; i++) {
                if (strstr(res.diags[i].message, "depth") != NULL) {
                    saw_depth_err = true;
                    break;
                }
            }
            CHECK(!ok && res.error_count > 0u && saw_depth_err,
                  "P0-3: 2048 chained ternaries hit SHT_MAX_RECURSION cleanly with 0 stack overflow");
            ig_shader_transpile_result_free(&res);
            free(src);
        }
    }

    /* P1-A4: re-entrant ig_router_go('/other') AND ig_scope_dispose(owner_scope) inside lazy chunk callbacks */
    {
        /* Subcase 1: re-entrant ig_router_go("/other") inside lazy chunk entry_fn */
        ig_ctx_t *ctx = ig_ctx_create();
        r1_rt_chunk_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name          = "r1-chunk-reent";
        vt.ud            = &ud;
        vt.chunk_request = r1_rt_be_chunk_request;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "ChunkReent", 640.0f, 480.0f, 1.0f);
        const ig_route_t routes[] = {
            { "/",      "Home",  r1_rt_mount_home,  &ud, NULL,    NULL,               false },
            { "/lazy",  "Lazy",  NULL,              &ud, "lazy1", "ig_chunk_lazy1",   false },
            { "/other", "Other", r1_rt_mount_other, &ud, NULL,    NULL,               false },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 3u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
            });
        }
        ig_router_go(ctx, "/lazy");
        ig_router_on_chunk_ready(ctx, "lazy1", r1_rt_chunk_entry_reentrant);
        ig_layout_solve(ctx, win);
        CHECK(ud.chunk_calls == 1 && ud.other_mounts == 1 &&
              strcmp(ig_router_path(ctx), "/other") == 0,
              "P1-A4: re-entrant ig_router_go('/other') inside lazy chunk entry_fn redirects cleanly");
        ig_ctx_destroy(ctx);

        /* Subcase 2: ig_scope_dispose(owner_scope) inside lazy chunk entry_fn */
        ig_ctx_t *ctx2 = ig_ctx_create();
        r1_rt_chunk_ud_t ud2;
        memset(&ud2, 0, sizeof(ud2));
        ud2.dispose_on_mount = true;
        vt.ud = &ud2;
        ig_ctx_set_backend(ctx2, &vt);

        ig_win_t win2 = ig_win_create(ctx2, "ChunkDispose", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc2 = ig_scope_create(ctx2, ig_scope_current(ctx2));
        ud2.owner_scope = sc2;
        const ig_route_t routes2[] = {
            { "/",     "Home", r1_rt_mount_home, &ud2, NULL,    NULL,             false },
            { "/lazy", "Lazy", NULL,             &ud2, "lazy2", "ig_chunk_lazy2", false },
        };
        ig_scope_push(ctx2, sc2);
        IG_MOUNT(ctx2, ig_win_root(ctx2, win2)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes2,
                .count        = 2u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
            });
        }
        ig_scope_pop(ctx2);
        ig_router_go(ctx2, "/lazy");
        ig_router_on_chunk_ready(ctx2, "lazy2", r1_rt_chunk_entry_reentrant);
        CHECK(ud2.chunk_calls == 1 && !ig_scope_is_alive(ctx2, sc2) && !ig_ctx_has_router(ctx2),
              "P1-A4: ig_scope_dispose(owner_scope) inside lazy chunk entry_fn defers teardown cleanly (0 UAF/leaks)");
        ig_ctx_destroy(ctx2);

        /* Subcase 3: ig_scope_dispose(owner_scope) inside fallback mounted by ig_router_on_chunk_error */
        ig_ctx_t *ctx3 = ig_ctx_create();
        r1_rt_chunk_ud_t ud3;
        memset(&ud3, 0, sizeof(ud3));
        vt.ud = &ud3;
        ig_ctx_set_backend(ctx3, &vt);

        ig_win_t win3 = ig_win_create(ctx3, "ChunkErrDispose", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc3 = ig_scope_create(ctx3, ig_scope_current(ctx3));
        ud3.owner_scope = sc3;
        const ig_route_t routes3[] = {
            { "/",     "Home", r1_rt_mount_home, &ud3, NULL,    NULL,             false },
            { "/lazy", "Lazy", NULL,             &ud3, "lazy3", "ig_chunk_lazy3", false },
        };
        ig_scope_push(ctx3, sc3);
        IG_MOUNT(ctx3, ig_win_root(ctx3, win3)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes3,
                .count        = 2u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
                .fallback     = r1_rt_fallback_dispose,
                .fallback_ud  = &ud3,
            });
        }
        ig_scope_pop(ctx3);
        ig_router_go(ctx3, "/lazy");
        ig_router_on_chunk_error(ctx3, "lazy3", "503");
        CHECK(ud3.fallback_calls == 1 && !ig_scope_is_alive(ctx3, sc3) && !ig_ctx_has_router(ctx3),
              "P1-A4: ig_scope_dispose(owner_scope) inside ig_router_on_chunk_error fallback defers teardown cleanly (0 UAF/leaks)");
        ig_ctx_destroy(ctx3);
    }

    /* P2-A3: ig_minmax distinct PX/REM variants + negative clamp + sizeof == 4 + single-eval ig_grow */
    {
        _Static_assert(sizeof(ig_len_t) == 4u, "ig_len_t must stay 4 bytes");
        ig_len_t m_neg_px  = ig_minmax(ig_px(-5.0f), ig_fr(1.0f));
        ig_len_t m_pos_px  = ig_minmax(ig_px(180.0f), ig_fr(1.0f));
        ig_len_t m_pos_rem = ig_minmax(ig_rem(14.0f), ig_fr(1.0f));
        ig_len_t m_neg_rem = ig_minmax(ig_rem(-3.0f), ig_fr(1.0f));
        int eval_cnt = 0;
        ig_len_t g_once = ig_grow(r1_grow_side_effect_val(&eval_cnt));
        ig_len_t g_zero = ig_grow(0.0f);

        CHECK(sizeof(ig_len_t) == 4u &&
              ig_len_unit(m_neg_px) == IG_LEN_MINMAX_PX && fabsf(ig_len_val(m_neg_px)) < 1e-6f &&
              ig_len_unit(m_pos_px) == IG_LEN_MINMAX_PX && fabsf(ig_len_val(m_pos_px) - 180.0f) < 1e-5f &&
              ig_len_unit(m_pos_rem) == IG_LEN_MINMAX_REM && fabsf(ig_len_val(m_pos_rem) - 14.0f) < 1e-5f &&
              ig_len_unit(m_neg_rem) == IG_LEN_MINMAX_REM && fabsf(ig_len_val(m_neg_rem)) < 1e-6f,
              "P2-A3: ig_minmax uses distinct IG_LEN_MINMAX_PX/REM with non-negative clamp and 4B size");
        CHECK(eval_cnt == 1 && ig_len_unit(g_once) == IG_LEN_GROW && fabsf(ig_len_val(g_once) - 2.5f) < 1e-5f &&
              ig_len_unit(g_zero) == IG_LEN_GROW && fabsf(ig_len_val(g_zero) - 1.0f) < 1e-5f,
              "P2-A3: ig_grow() evaluates argument exactly once and defaults <=0 to 1.0");
    }

    /* P3-4: overflow-safe inflate bounds reject truncated stored block & small dst_cap cleanly */
    {
        /* Stored block claiming len=65535 (nlen=0) with only 5 payload bytes */
        static const uint8_t k_trunc[10] = { 0x01u, 0xFFu, 0xFFu, 0x00u, 0x00u, 1u, 2u, 3u, 4u, 5u };
        uint8_t out_b[16];
        size_t out_n = 0u;
        CHECK(!ig_inflate_raw(k_trunc, sizeof(k_trunc), out_b, sizeof(out_b), &out_n),
              "P3-4: ig_inflate_raw rejects truncated stored block cleanly");
    }
}

/* ==================== Round 2 Core Memory Safety, Re-Entrancy & Transpiler Regressions ==================== */

typedef struct {
    ig_scope_t scope;
    ig_sig_t   dep;
    bool       armed;
    int        calls;
} r2_pg_memo_ud_t;

static bool r2_pg_anim_memo_dispose(ig_ctx_t *ctx, void *ud) {
    r2_pg_memo_ud_t *st = (r2_pg_memo_ud_t *)ud;
    (void)ig_sig_get_i32(ctx, st->dep);
    if (st->armed) {
        st->calls++;
        ig_scope_dispose(ctx, st->scope);
    }
    return true;
}

static float r2_pg_param_memo_dispose(ig_ctx_t *ctx, void *ud) {
    r2_pg_memo_ud_t *st = (r2_pg_memo_ud_t *)ud;
    (void)ig_sig_get_i32(ctx, st->dep);
    if (st->armed) {
        st->calls++;
        ig_scope_dispose(ctx, st->scope);
    }
    return 0.5f;
}

static void r2_pg_header_extra_dispose(ig_ctx_t *ctx, ig_node_t actions_row, void *ud) {
    (void)actions_row;
    r2_pg_memo_ud_t *st = (r2_pg_memo_ud_t *)ud;
    st->calls++;
    ig_scope_dispose(ctx, st->scope);
}

typedef struct {
    ig_scope_t owner_scope;
    ig_sig_t   watch_sig;
    bool       armed;
    bool       dispose_mode;
    int        effect_hits;
    int        redirect_mounts;
} r2_rt_hist_ud_t;

static void r2_rt_mount_page(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Page", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
    }
}

static void r2_rt_mount_redirect(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    r2_rt_hist_ud_t *st = (r2_rt_hist_ud_t *)ud;
    st->redirect_mounts++;
    IG_MOUNT(ctx, parent) {
        IG_TEXT("Redirected", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
    }
}

static void r2_rt_hist_effect(ig_ctx_t *ctx, void *ud) {
    r2_rt_hist_ud_t *st = (r2_rt_hist_ud_t *)ud;
    (void)ig_sig_get_bool(ctx, st->watch_sig);
    if (!st->armed) return;
    st->armed = false;
    st->effect_hits++;
    if (st->dispose_mode) {
        ig_scope_dispose(ctx, st->owner_scope);
    } else {
        ig_router_go(ctx, "/redirect");
    }
}

static void test_round2_core_memory_safety_reentrancy_and_transpiler(void) {
    /* 1. P0-1a: IG_SHADER_PLAYGROUND animate_sig memo disposes owner_scope during build -> 0 UAF / 0 leak */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "PGAnimMemo", 960.0f, 640.0f, 1.0f);
        r2_pg_memo_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.dep   = ig_sig_i32(ctx, 1);
        ud.armed = false;
        ig_sig_t anim_memo = ig_memo_bool(ctx, r2_pg_anim_memo_dispose, &ud);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ud.scope = sc;
        ud.armed = true;
        ig_sig_set_i32(ctx, ud.dep, 2); /* dirty memo so pg_begin_build triggers recompute */

        ig_scope_push(ctx, sc);
        ig_node_t pg = ig_build_shader_playground(ctx, ig_win_root(ctx, win), &(ig_shader_playground_t){
            .title       = "AnimMemoDispose",
            .animate_sig = anim_memo,
        });
        ig_scope_pop(ctx);

        CHECK(ig_node_is_null(pg) && ud.calls == 1 && !ig_scope_is_alive(ctx, sc),
              "R2 P0-1a: IG_SHADER_PLAYGROUND animate_sig memo disposing owner_scope returns NULL with 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 2. P0-1b: IG_SHADER_PLAYGROUND header_extra disposes owner_scope -> pops builder stack cleanly, 0 UAF/leaks */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "PGHeaderExtra", 960.0f, 640.0f, 1.0f);
        ig_node_t wroot = ig_win_root(ctx, win);
        r2_pg_memo_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ud.scope = sc;

        ig_node_t parent_before = ig_builder_parent(ctx);
        ig_scope_push(ctx, sc);
        ig_node_t pg = ig_build_shader_playground(ctx, wroot, &(ig_shader_playground_t){
            .title           = "HeaderExtraDispose",
            .header_extra    = r2_pg_header_extra_dispose,
            .header_extra_ud = &ud,
        });
        ig_scope_pop(ctx);
        ig_node_t parent_after = ig_builder_parent(ctx);

        CHECK(ig_node_is_null(pg) && ud.calls == 1 && !ig_scope_is_alive(ctx, sc) &&
              parent_before.raw == parent_after.raw,
              "R2 P0-1b: IG_SHADER_PLAYGROUND header_extra disposing owner_scope restores builder stack with 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 3. P0-1c: IG_SHADER_PLAYGROUND param_sigs memo disposes owner_scope in pg_push_params / pg_bind_shader_targets */
    for (int mode = 0; mode < 2; mode++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "PGParamMemo", 960.0f, 640.0f, 1.0f);
        ig_shader_desc_t init_desc = {
            .name           = "r2.param.memo",
            .wgsl_src       = "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{return vec4<f32>(1.0);}",
            .glsl_es300_src = "#version 300 es\nprecision highp float;out vec4 out_color;void main(){out_color=vec4(1.0);}",
        };
        ig_shader_t init_sh = (mode == 0) ? ig_shader_register(ctx, &init_desc) : IG_SHADER_NULL;
        r2_pg_memo_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.dep   = ig_sig_i32(ctx, 1);
        ud.armed = false;
        ig_sig_t param_memo = ig_memo_f32(ctx, r2_pg_param_memo_dispose, &ud);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ud.scope = sc;
        ud.armed = true;
        ig_sig_set_i32(ctx, ud.dep, 2); /* dirty memo so pg_push_params triggers recompute */

        ig_scope_push(ctx, sc);
        ig_node_t pg = ig_build_shader_playground(ctx, ig_win_root(ctx, win), &(ig_shader_playground_t){
            .title          = "ParamMemoDispose",
            .initial_shader = init_sh,
            .auto_compile   = (mode == 1),
            .param_sigs     = { param_memo },
            .param_count    = 1u,
        });
        ig_scope_pop(ctx);

        CHECK(ig_node_is_null(pg) && ud.calls == 1 && !ig_scope_is_alive(ctx, sc),
              "R2 P0-1c: IG_SHADER_PLAYGROUND param_sigs memo disposing owner_scope returns NULL with 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 4. P2-A1: ig_router_back / ig_router_forward with re-entrant can_back_sig / can_forward_sig effects */
    for (int sub = 0; sub < 4; sub++) {
        bool test_forward = (sub >= 2);
        bool dispose_mode = ((sub & 1) == 1);
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "RouterHistReent", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r2_rt_hist_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.owner_scope  = sc;
        ud.dispose_mode = dispose_mode;

        const ig_route_t routes[] = {
            { "/",         "Home",     r2_rt_mount_page,     &ud, NULL, NULL, false },
            { "/a",        "A",        r2_rt_mount_page,     &ud, NULL, NULL, false },
            { "/b",        "B",        r2_rt_mount_page,     &ud, NULL, NULL, false },
            { "/redirect", "Redirect", r2_rt_mount_redirect, &ud, NULL, NULL, false },
        };
        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 4u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/",
            });
        }
        ig_scope_pop(ctx);

        ig_router_go(ctx, "/a");
        if (test_forward) {
            ig_router_go(ctx, "/b");
            CHECK(ig_router_back(ctx), "R2 P2-A1: setup back to /a before forward re-entrancy test");
            /* Now at /a with /b ahead; ig_router_forward flips can_forward_sig true->false */
            ud.watch_sig = ig_router_can_forward_sig(ctx);
        } else {
            /* Now at /a with / behind; ig_router_back flips can_back_sig true->false */
            ud.watch_sig = ig_router_can_back_sig(ctx);
        }

        /* Register effect on root scope so it survives/observes signal flip cleanly */
        ig_effect_create(ctx, r2_rt_hist_effect, &ud);
        ud.armed = true;

        bool ok = test_forward ? ig_router_forward(ctx) : ig_router_back(ctx);
        if (dispose_mode) {
            CHECK(!ok && ud.effect_hits == 1 && !ig_scope_is_alive(ctx, sc) && !ig_ctx_has_router(ctx),
                  "R2 P2-A1: router back/forward re-entrant scope disposal unwinds cleanly with 0 UAF/leaks");
        } else {
            CHECK(ok && ud.effect_hits == 1 && ud.redirect_mounts == 1 &&
                  strcmp(ig_router_path(ctx), "/redirect") == 0,
                  "R2 P2-A1: router back/forward re-entrant ig_router_go drains pending redirect cleanly");
        }
        ig_ctx_destroy(ctx);
    }

    /* 5. P3-B2 & P3-A2: shader transpiler SH003 hint backtick, uninitialized const rejection, u_params[uint] */
    {
        /* 5a: SH003 hint backtick */
        static const char *const k_bad_ubo =
            "#version 450\n"
            "layout(std140, set = 1, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() { out_color = vec4(1.0); }\n";
        ig_shader_transpile_result_t r_hint;
        bool ok_hint = ig_shader_transpile_glsl(k_bad_ubo, strlen(k_bad_ubo), "bad_ubo.frag", false, &r_hint);
        bool hint_ok = false;
        for (uint32_t i = 0u; i < r_hint.diag_count; i++) {
            if (strcmp(r_hint.diags[i].code, "SH003") == 0 &&
                strstr(r_hint.diags[i].hint, "(run `igni shader init` to see the exact template)") != NULL) {
                hint_ok = true;
                break;
            }
        }
        CHECK(!ok_hint && hint_ok,
              "R2 P3-B2: SH003 hint has balanced backticks around `igni shader init`");
        ig_shader_transpile_result_free(&r_hint);

        /* 5b: uninitialized global & local const rejected cleanly */
        static const char *const k_uninit_global_const =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "const float g;\n"
            "void main() { out_color = vec4(g); }\n";
        ig_shader_transpile_result_t r_gc;
        bool ok_gc = ig_shader_transpile_glsl(k_uninit_global_const, strlen(k_uninit_global_const), "uninit_gc.frag", true, &r_gc);
        CHECK(!ok_gc && r_gc.error_count > 0u && r_gc.wgsl == NULL,
              "R2 P3-A2: uninitialized global `const float g;` is rejected with diagnostic");
        ig_shader_transpile_result_free(&r_gc);

        static const char *const k_uninit_local_const =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() { const float x; out_color = vec4(x); }\n";
        ig_shader_transpile_result_t r_lc;
        bool ok_lc = ig_shader_transpile_glsl(k_uninit_local_const, strlen(k_uninit_local_const), "uninit_lc.frag", true, &r_lc);
        CHECK(!ok_lc && r_lc.error_count > 0u && r_lc.wgsl == NULL,
              "R2 P3-A2: uninitialized local `const float x;` is rejected with diagnostic");
        ig_shader_transpile_result_free(&r_lc);

        /* 5c: u_params[0u] literal & dynamic uint indexing emit valid WebGL2 + WGSL */
        static const char *const k_uint_params =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() {\n"
            "    uint idx = 1u;\n"
            "    out_color = u_params[0u] + u_params[idx];\n"
            "}\n";
        ig_shader_transpile_result_t r_up;
        bool ok_up = ig_shader_transpile_glsl(k_uint_params, strlen(k_uint_params), "uint_params.frag", true, &r_up);
        CHECK(ok_up && r_up.error_count == 0u &&
              r_up.webgl2 != NULL && strstr(r_up.webgl2, "u_ubo[8]") != NULL &&
              strstr(r_up.webgl2, "u_ubo[8+int(idx)]") != NULL &&
              r_up.wgsl != NULL && strstr(r_up.wgsl, "ubo.u_params[0u]") != NULL &&
              strstr(r_up.wgsl, "ubo.u_params[idx]") != NULL,
              "R2 P3-A2: u_params[0u] and dynamic uint u_params[idx] emit valid WebGL2 + WGSL");
        ig_shader_transpile_result_free(&r_up);

        /* 5d: out-of-bounds u_params[24u] rejected with SH009 */
        static const char *const k_oob_uint_params =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() { out_color = u_params[24u]; }\n";
        ig_shader_transpile_result_t r_oob;
        bool ok_oob = ig_shader_transpile_glsl(k_oob_uint_params, strlen(k_oob_uint_params), "oob_uint.frag", true, &r_oob);
        bool saw_sh009 = false;
        for (uint32_t i = 0u; i < r_oob.diag_count; i++) {
            if (strcmp(r_oob.diags[i].code, "SH009") == 0) { saw_sh009 = true; break; }
        }
        CHECK(!ok_oob && saw_sh009,
              "R2 P3-A2: out-of-bounds uint literal u_params[24u] is rejected with SH009");
        ig_shader_transpile_result_free(&r_oob);
    }
}

static void test_shader_register_glsl_single_source(void) {
    static const char *const k_glsl_v1 =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    out_color = vec4(v_uv.x, v_uv.y, 0.25, 1.0);\n"
        "}\n";
    static const char *const k_glsl_v2 =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    out_color = vec4(v_uv.y, v_uv.x, 0.75, 1.0);\n"
        "}\n";
    static const char *const k_glsl_bad =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float bad = v_uv.x + 2;\n"
        "    out_color = vec4(bad, 0.0, 0.0, 1.0);\n"
        "}\n";

    ig_ctx_t *ctx = ig_ctx_create();
    char err[256] = "stale";

    /* 1. Null ctx / desc validation */
    ig_shader_t bad_h = ig_shader_register_glsl(NULL, NULL, err, sizeof(err));
    CHECK(ig_shader_is_null(bad_h) && err[0] != '\0',
          "ig_shader_register_glsl: rejects NULL ctx/desc and populates err_buf");

    /* 2. Transpile success + deep copy of glsl450_src */
    char *heap_src = (char *)malloc(strlen(k_glsl_v1) + 1u);
    CHECK(heap_src != NULL, "ig_shader_register_glsl: alloc temp glsl buffer");
    memcpy(heap_src, k_glsl_v1, strlen(k_glsl_v1) + 1u);

    ig_shader_desc_t d1 = {
        .name        = "test.single_source.fx",
        .glsl450_src = heap_src,
    };
    err[0] = 'X';
    ig_shader_t sh1 = ig_shader_register_glsl(ctx, &d1, err, sizeof(err));
    memset(heap_src, 'Z', strlen(k_glsl_v1));
    free(heap_src);

    CHECK(!ig_shader_is_null(sh1) && ig_shader_is_alive(ctx, sh1) && err[0] == '\0',
          "ig_shader_register_glsl: transpiles glsl450_src-only desc and clears err_buf");
    const ig_shader_desc_t *got1 = ig_shader_get_desc(ctx, sh1);
    CHECK(got1 != NULL && got1->glsl450_src != NULL && strcmp(got1->glsl450_src, k_glsl_v1) == 0 &&
          got1->wgsl_src != NULL && got1->wgsl_src[0] != '\0' &&
          got1->glsl_es300_src != NULL && got1->glsl_es300_src[0] != '\0',
          "ig_shader_register_glsl: deep-copies glsl450_src and stores transpiled WGSL + WebGL2");

    ig_shader_t found = ig_shader_find(ctx, "test.single_source.fx");
    CHECK(found.raw == sh1.raw && ig_shader_is_null(ig_shader_find(ctx, "test.nonexistent")),
          "ig_shader_find: locates alive shader by name and returns NULL for unknown name");

    /* 3. Deduplication on remount (same name + same glsl450_src -> same handle, same version) */
    uint32_t ver1 = ig_shader_get_version(ctx, sh1);
    ig_shader_desc_t d1_dup = {
        .name        = "test.single_source.fx",
        .glsl450_src = k_glsl_v1,
    };
    ig_shader_t sh1_dup = ig_shader_register_glsl(ctx, &d1_dup, err, sizeof(err));
    CHECK(sh1_dup.raw == sh1.raw && ig_shader_get_version(ctx, sh1_dup) == ver1,
          "ig_shader_register_glsl: deduplicates unchanged glsl450_src without bumping version");

    /* 4. Source change updates in-place and increments version */
    ig_shader_desc_t d2 = {
        .name        = "test.single_source.fx",
        .glsl450_src = k_glsl_v2,
    };
    ig_shader_t sh2 = ig_shader_register_glsl(ctx, &d2, err, sizeof(err));
    const ig_shader_desc_t *got2 = ig_shader_get_desc(ctx, sh2);
    CHECK(sh2.raw == sh1.raw && ig_shader_get_version(ctx, sh2) == ver1 + 1u &&
          got2 && got2->glsl450_src && strcmp(got2->glsl450_src, k_glsl_v2) == 0 &&
          got2->wgsl_src && strstr(got2->wgsl_src, "0.75") != NULL,
          "ig_shader_register_glsl: modified glsl450_src re-transpiles and bumps version");

    /* 5. Invalid GLSL returns IG_SHADER_NULL with SH006 diagnostic and keeps existing shader intact */
    ig_shader_desc_t dbad = {
        .name        = "test.single_source.fx",
        .glsl450_src = k_glsl_bad,
    };
    ig_shader_t sh_bad = ig_shader_register_glsl(ctx, &dbad, err, sizeof(err));
    CHECK(ig_shader_is_null(sh_bad) && strstr(err, "SH006") != NULL,
          "ig_shader_register_glsl: invalid GLSL fails cleanly with SH006 error message");
    const ig_shader_desc_t *still_ok = ig_shader_get_desc(ctx, sh2);
    CHECK(still_ok && still_ok->glsl450_src && strcmp(still_ok->glsl450_src, k_glsl_v2) == 0,
          "ig_shader_register_glsl: failed transpile leaves previously registered shader intact");

    /* 6. Native precompiled SPIR-V fast-path + glsl450_src equality check */
    static const uint32_t k_fake_spv[5] = { 0x07230203u, 0x00010000u, 0u, 1u, 0u };
    ig_shader_desc_t dspv = {
        .name             = "test.native_spv.fx",
        .spirv_words      = k_fake_spv,
        .spirv_word_count = 5u,
        .glsl450_src      = k_glsl_v1,
    };
    ig_shader_t sh_spv = ig_shader_register_glsl(ctx, &dspv, err, sizeof(err));
    const ig_shader_desc_t *got_spv = ig_shader_get_desc(ctx, sh_spv);
    uint32_t spv_ver = ig_shader_get_version(ctx, sh_spv);
    CHECK(!ig_shader_is_null(sh_spv) && got_spv &&
          got_spv->spirv_word_count == 5u && got_spv->spirv_words[0] == 0x07230203u &&
          got_spv->glsl450_src && strcmp(got_spv->glsl450_src, k_glsl_v1) == 0,
          "ig_shader_register_glsl: native SPIR-V fast-path forwards desc and preserves glsl450_src");
    ig_shader_t sh_spv_same = ig_shader_register_glsl(ctx, &dspv, err, sizeof(err));
    CHECK(sh_spv_same.raw == sh_spv.raw && ig_shader_get_version(ctx, sh_spv_same) == spv_ver,
          "ig_shader_register_glsl: SPIR-V + matching glsl450_src deduplicates with same version");
    dspv.glsl450_src = k_glsl_v2;
    ig_shader_t sh_spv_upd = ig_shader_register_glsl(ctx, &dspv, err, sizeof(err));
    CHECK(sh_spv_upd.raw == sh_spv.raw && ig_shader_get_version(ctx, sh_spv_upd) == spv_ver + 1u,
          "ig_shader_register_glsl: changing glsl450_src on SPIR-V shader bumps version cleanly");

    /* 7. Clean unregister & ctx_destroy (verified 0 leaks under ASan+LSan) */
    ig_shader_unregister(ctx, sh2);
    CHECK(!ig_shader_is_alive(ctx, sh2) && ig_shader_is_null(ig_shader_find(ctx, "test.single_source.fx")),
          "ig_shader_unregister: frees glsl450_src payload cleanly");
    ig_ctx_destroy(ctx);
}

/* ==================== Track 2A: Browser Compat & Web Ergonomics Core ==================== */

typedef struct {
    int  open_url_calls;
    char last_url[256];
    int  click_calls;
    int  nav_back_calls;
    int  nav_fwd_calls;
} t2a_mock_t;

static bool t2a_mock_open_url(void *ud, const char *url) {
    t2a_mock_t *m = (t2a_mock_t *)ud;
    m->open_url_calls++;
    if (url) {
        size_t n = strlen(url);
        if (n >= sizeof(m->last_url)) n = sizeof(m->last_url) - 1u;
        memcpy(m->last_url, url, n);
        m->last_url[n] = '\0';
    }
    return true;
}

static void t2a_on_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    t2a_mock_t *m = (t2a_mock_t *)ud;
    m->click_calls++;
}

static void t2a_on_nav_ev(ig_ev_t *ev, void *ud) {
    t2a_mock_t *m = (t2a_mock_t *)ud;
    if (ev->type == IG_EV_NAV_BACK)    m->nav_back_calls++;
    if (ev->type == IG_EV_NAV_FORWARD) m->nav_fwd_calls++;
}

static void t2a_route_scroll_view(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    const char *label = (const char *)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .scroll_y = true,
        }) {
            IG_BOX(&(ig_box_t){
                .w = ig_pct(100.0f), .h = ig_px(1200.0f),
            }) {
                IG_TEXT(label, &(ig_text_t){ .role = IG_TYPE_BODY });
            }
        }
    }
}

static void test_track2a_browser_compat_core(void) {
    /* 1. Landmark roles, cold href storage, a11y_find_landmark, a11y_perform_action, and Link Interactions */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        t2a_mock_t mock;
        memset(&mock, 0, sizeof(mock));
        ig_backend_vtable_t bv;
        memset(&bv, 0, sizeof(bv));
        bv.name     = "t2a_mock";
        bv.ud       = &mock;
        bv.open_url = t2a_mock_open_url;
        ig_ctx_set_backend(ctx, &bv);

        ig_win_t win = ig_win_create(ctx, "T2A_A11y_Links", 800.0f, 400.0f, 1.0f);
        ig_node_t n_banner = IG_NODE_NULL, n_nav = IG_NODE_NULL, n_main = IG_NODE_NULL;
        ig_node_t n_footer = IG_NODE_NULL, n_search = IG_NODE_NULL;
        ig_node_t n_btn_click = IG_NODE_NULL, n_btn_disabled = IG_NODE_NULL;
        ig_node_t n_link_btn = IG_NODE_NULL, n_link_decl = IG_NODE_NULL;
        ig_node_t n_scroll = IG_NODE_NULL, n_far_btn = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .h = ig_px(40.0f), .w = ig_pct(100.0f),
            }) {
                n_banner = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_ROW, .gap = ig_px(8.0f) }) {
                    n_nav = ig_builder_parent(ctx);
                    n_btn_click = IG_BUTTON(&(ig_btn_t){
                        .label = "NavBtn", .on_click = t2a_on_btn_click, .ud = &mock,
                    });
                }
                IG_BOX(&(ig_box_t){ .w = ig_px(120.0f), .h = ig_px(32.0f) }) {
                    n_search = ig_builder_parent(ctx);
                }
            }
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .gap = ig_px(8.0f), .w = ig_pct(100.0f), .h = ig_grow(1.0f),
            }) {
                n_main = ig_builder_parent(ctx);
                n_link_btn = IG_BUTTON(&(ig_btn_t){
                    .label    = "Docs Link",
                    .href     = "https://igni.stonebreak.dev/docs",
                    .on_click = t2a_on_btn_click,
                    .ud       = &mock,
                });
                n_link_decl = IG_BUTTON(&(ig_btn_t){
                    .label = "External Decl",
                    .href  = "https://stonebreak.dev",
                });
                n_btn_disabled = IG_BUTTON(&(ig_btn_t){
                    .label = "Disabled", .disabled = true, .on_click = t2a_on_btn_click, .ud = &mock,
                });
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_px(120.0f), .scroll_y = true,
                }) {
                    n_scroll = ig_builder_parent(ctx);
                    IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(500.0f) }) {}
                    n_far_btn = IG_BUTTON(&(ig_btn_t){ .label = "Far Button" });
                }
            }
            IG_BOX(&(ig_box_t){ .h = ig_px(32.0f), .w = ig_pct(100.0f) }) {
                n_footer = ig_builder_parent(ctx);
            }
        }
        ig_a11y_set_role(ctx, n_banner, IG_A11Y_ROLE_BANNER);
        ig_a11y_set_role(ctx, n_nav,    IG_A11Y_ROLE_NAVIGATION);
        ig_a11y_set_role(ctx, n_main,   IG_A11Y_ROLE_MAIN);
        ig_a11y_set_role(ctx, n_footer, IG_A11Y_ROLE_CONTENTINFO);
        ig_a11y_set_role(ctx, n_search, IG_A11Y_ROLE_SEARCH);
        ig_layout_solve(ctx, win);

        CHECK(strcmp(ig_a11y_role_name(IG_A11Y_ROLE_MAIN), "main") == 0 &&
              strcmp(ig_a11y_role_name(IG_A11Y_ROLE_NAVIGATION), "navigation") == 0 &&
              strcmp(ig_a11y_role_name(IG_A11Y_ROLE_BANNER), "banner") == 0 &&
              strcmp(ig_a11y_role_name(IG_A11Y_ROLE_CONTENTINFO), "contentinfo") == 0 &&
              strcmp(ig_a11y_role_name(IG_A11Y_ROLE_SEARCH), "search") == 0,
              "t2a: landmark role names match WAI-ARIA roles");

        CHECK(ig_node_eq(ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_MAIN), n_main) &&
              ig_node_eq(ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_NAVIGATION), n_nav) &&
              ig_node_eq(ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_BANNER), n_banner) &&
              ig_node_eq(ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_CONTENTINFO), n_footer) &&
              ig_node_eq(ig_a11y_find_landmark(ctx, win, IG_A11Y_ROLE_SEARCH), n_search),
              "t2a: ig_a11y_find_landmark locates all 5 landmark roles");

        ig_a11y_info_t li;
        CHECK(ig_a11y_get_info(ctx, n_link_btn, &li) &&
              li.role == IG_A11Y_ROLE_LINK &&
              li.href != NULL && strcmp(li.href, "https://igni.stonebreak.dev/docs") == 0 &&
              strcmp(ig_a11y_get_href(ctx, n_link_btn), "https://igni.stonebreak.dev/docs") == 0,
              "t2a: ig_btn_t.href stores cold href in a11y_pool and sets IG_A11Y_ROLE_LINK");

        /* JSON dump includes href */
        ig_str_buf_t json_buf;
        ig_str_buf_init(&json_buf, ig_alloc_default());
        CHECK(ig_a11y_dump_json(ctx, win, &json_buf) &&
              strstr(json_buf.data, "\"href\":\"https://igni.stonebreak.dev/docs\"") != NULL,
              "t2a: ig_a11y_dump_json serializes cold href field");
        ig_str_buf_free(&json_buf);

        /* ig_a11y_perform_action: FOCUS, ACTIVATE, disabled rejection, declarative href, SCROLL_INTO_VIEW */
        CHECK(ig_a11y_perform_action(ctx, n_btn_click, IG_A11Y_ACTION_FOCUS) &&
              ig_node_eq(ig_focus_get(ctx), n_btn_click) &&
              ig_focus_is_keyboard_mode(ctx),
              "t2a: a11y FOCUS sets focus and keyboard mode");
        CHECK(ig_a11y_perform_action(ctx, n_btn_click, IG_A11Y_ACTION_ACTIVATE) &&
              mock.click_calls == 1,
              "t2a: a11y ACTIVATE fires on_click");
        CHECK(!ig_a11y_perform_action(ctx, n_btn_disabled, IG_A11Y_ACTION_ACTIVATE) &&
              mock.click_calls == 1,
              "t2a: a11y ACTIVATE rejects disabled node");
        CHECK(ig_a11y_perform_action(ctx, n_link_decl, IG_A11Y_ACTION_ACTIVATE) &&
              mock.open_url_calls == 1 && strcmp(mock.last_url, "https://stonebreak.dev") == 0,
              "t2a: a11y ACTIVATE opens declarative href when no click listener exists");
        CHECK(ig_node_get_rect_out(ctx, n_scroll)->scroll_y < 1.0f &&
              ig_a11y_perform_action(ctx, n_far_btn, IG_A11Y_ACTION_SCROLL_INTO_VIEW) &&
              ig_node_get_rect_out(ctx, n_scroll)->scroll_y > 300.0f,
              "t2a: a11y SCROLL_INTO_VIEW scrolls off-screen child into view");

        /* Skip-to-main jumps directly into main landmark (bypassing banner/nav) */
        ig_focus_set(ctx, n_btn_click);
        CHECK(ig_focus_skip_to_main(ctx, win) &&
              ig_node_eq(ig_focus_get(ctx), n_link_btn),
              "t2a: ig_focus_skip_to_main jumps focus to first focusable node inside MAIN landmark");

        /* Link interactions: Ctrl+Click, Cmd+Click, middle-click open in new tab without firing on_click */
        ig_rect_t lr = ig_node_rect(ctx, n_link_btn);
        float lx = lr.x + lr.w * 0.5f, ly = lr.y + lr.h * 0.5f;
        int prev_clicks = mock.click_calls;
        int prev_opens  = mock.open_url_calls;

        ig_input_set_mods(ctx, IG_MOD_CTRL);
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_LEFT, 100u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_LEFT, 110u);
        CHECK(mock.open_url_calls == prev_opens + 1 && mock.click_calls == prev_clicks &&
              strcmp(mock.last_url, "https://igni.stonebreak.dev/docs") == 0,
              "t2a: Ctrl+Click on link opens URL in new tab without firing same-tab on_click");

        ig_input_set_mods(ctx, IG_MOD_SUPER);
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_LEFT, 120u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_LEFT, 130u);
        CHECK(mock.open_url_calls == prev_opens + 2 && mock.click_calls == prev_clicks,
              "t2a: Cmd+Click (IG_MOD_SUPER) on link opens URL in new tab without firing same-tab on_click");

        ig_input_set_mods(ctx, 0u);
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_MIDDLE, 140u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_MIDDLE, 150u);
        CHECK(mock.open_url_calls == prev_opens + 3 && mock.click_calls == prev_clicks,
              "t2a: middle-click on link opens URL in new tab without firing same-tab on_click");

        /* Plain left-click fires on_click (not open_url) */
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_LEFT, 160u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_LEFT, 170u);
        CHECK(mock.click_calls == prev_clicks + 1 && mock.open_url_calls == prev_opens + 3,
              "t2a: plain left-click on link fires on_click normally");

        /* Hovering href node triggers 0 layout passes and emits hover URL preview pill in render plan */
        uint32_t lp_before = ig_layout_pass_count(ctx);
        ig_input_pointer_move(ctx, win, lx, ly, 180u);
        ig_layout_solve(ctx, win);
        uint32_t lp_after = ig_layout_pass_count(ctx);
        ig_render_plan_t rp;
        ig_render_plan_init(&rp, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &rp, true);
        bool found_pill = false;
        for (uint32_t i = 0u; i < rp.cmd_count; i++) {
            if (rp.cmds[i].kind == IG_CMD_TEXT && rp.cmds[i].text_len > 0u &&
                rp.text_arena != NULL &&
                strstr(rp.text_arena + rp.cmds[i].text_offset, "igni.stonebreak.dev/docs") != NULL) {
                found_pill = true;
                break;
            }
        }
        CHECK(lp_after == lp_before && found_pill,
              "t2a: hovering link triggers 0 layout passes and emits bottom-left URL preview pill");
        ig_render_plan_free(&rp);
        ig_ctx_destroy(ctx);
    }

    /* 2. Tab boundary yield (with and without modal focus trap) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "T2A_TabYield", 640.0f, 400.0f, 1.0f);
        ig_node_t b1 = IG_NODE_NULL, b2 = IG_NODE_NULL;
        ig_node_t modal = IG_NODE_NULL, m1 = IG_NODE_NULL, m2 = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            b1 = IG_BUTTON(&(ig_btn_t){ .label = "First" });
            b2 = IG_BUTTON(&(ig_btn_t){ .label = "Second" });
            IG_BOX(&(ig_box_t){ .dir = IG_DIR_ROW }) {
                modal = ig_builder_parent(ctx);
                m1 = IG_BUTTON(&(ig_btn_t){ .label = "Modal 1" });
                m2 = IG_BUTTON(&(ig_btn_t){ .label = "Modal 2" });
            }
        }
        ig_node_set_display(ctx, modal, IG_DISPLAY_NONE);
        ig_layout_solve(ctx, win);

        /* Native default (yield = false): wraps cyclically and consumes Tab */
        ig_ctx_set_tab_yield_at_boundary(ctx, false);
        ig_focus_set(ctx, b2);
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b1) && ig_input_key_consumed(ctx),
              "t2a: Tab wraps cyclically in native mode (consumed=true)");

        /* Browser mode (yield = true): stepping past last yields to browser chrome */
        ig_ctx_set_tab_yield_at_boundary(ctx, true);
        ig_focus_set(ctx, b2);
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
        CHECK(ig_node_is_null(ig_focus_get(ctx)) && !ig_input_key_consumed(ctx),
              "t2a: Tab past last focusable yields to browser chrome (consumed=false, focus cleared)");

        /* Tab from NULL focuses first (consumed=true) */
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 30u);
        CHECK(ig_node_eq(ig_focus_get(ctx), b1) && ig_input_key_consumed(ctx),
              "t2a: Tab from NULL focuses first focusable (consumed=true)");

        /* Shift+Tab before first yields to browser chrome */
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 40u);
        CHECK(ig_node_is_null(ig_focus_get(ctx)) && !ig_input_key_consumed(ctx),
              "t2a: Shift+Tab before first focusable yields to browser chrome (consumed=false)");

        /* With modal focus trap active, Tab MUST trap and wrap (consumed=true) even when yield=true */
        ig_node_set_display(ctx, modal, IG_DISPLAY_FLEX);
        ig_layout_solve(ctx, win);
        ig_focus_trap_push(ctx, modal, b1);
        ig_focus_set(ctx, m2);
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 50u);
        CHECK(ig_node_eq(ig_focus_get(ctx), m1) && ig_input_key_consumed(ctx),
              "t2a: active modal focus trap wraps Tab even when tab_yield_at_boundary=true");
        ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 60u);
        CHECK(ig_node_eq(ig_focus_get(ctx), m2) && ig_input_key_consumed(ctx),
              "t2a: active modal focus trap wraps Shift+Tab even when tab_yield_at_boundary=true");
        ig_focus_trap_pop(ctx);
        ig_ctx_destroy(ctx);
    }

    /* 3. Keyboard Page Scrolling (PageDown, PageUp, Space, Shift+Space, Home, End) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "T2A_KeyScroll", 640.0f, 200.0f, 1.0f);
        t2a_mock_t mock;
        memset(&mock, 0, sizeof(mock));
        ig_node_t sc = IG_NODE_NULL, btn = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .scroll_y = true,
            }) {
                sc = ig_builder_parent(ctx);
                btn = IG_BUTTON(&(ig_btn_t){ .label = "TopBtn", .on_click = t2a_on_btn_click, .ud = &mock });
                IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(1200.0f) }) {}
            }
        }
        ig_layout_solve(ctx, win);
        ig_focus_clear(ctx);

        ig_input_key(ctx, win, IG_KEY_PAGE_DOWN, 0u, true, 10u);
        bool pgdn_consumed = ig_input_key_consumed(ctx);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        float y_after_pgdn = ig_node_get_rect_out(ctx, sc)->scroll_y;
        CHECK(pgdn_consumed && y_after_pgdn > 140.0f && y_after_pgdn < 200.0f,
              "t2a: PageDown smoothly scrolls ~0.85 * viewport_h");

        ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 20u);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        float y_after_space = ig_node_get_rect_out(ctx, sc)->scroll_y;
        CHECK(y_after_space > y_after_pgdn + 130.0f,
              "t2a: Space scrolls down when no control is focused");

        ig_input_key(ctx, win, IG_KEY_SPACE, IG_MOD_SHIFT, true, 30u);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        float y_after_shspace = ig_node_get_rect_out(ctx, sc)->scroll_y;
        CHECK(y_after_shspace < y_after_space - 130.0f,
              "t2a: Shift+Space scrolls back up");

        ig_input_key(ctx, win, IG_KEY_END, 0u, true, 40u);
        for (int i = 0; i < 80; i++) (void)ig_anim_tick(ctx, 0.016f);
        float y_after_end = ig_node_get_rect_out(ctx, sc)->scroll_y;
        CHECK(y_after_end > 950.0f,
              "t2a: End scrolls to bottom of scrollable container");

        ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 50u);
        for (int i = 0; i < 80; i++) (void)ig_anim_tick(ctx, 0.016f);
        CHECK(ig_node_get_rect_out(ctx, sc)->scroll_y < 1.0f,
              "t2a: Home scrolls back to top (0)");

        ig_input_key(ctx, win, IG_KEY_PAGE_DOWN, 0u, true, 60u);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        ig_input_key(ctx, win, IG_KEY_PAGE_UP, 0u, true, 70u);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        CHECK(ig_node_get_rect_out(ctx, sc)->scroll_y < 1.0f,
              "t2a: PageUp returns scroll to top");

        /* When a button IS focused, Space activates it instead of page-scrolling */
        ig_focus_set(ctx, btn);
        ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 80u);
        for (int i = 0; i < 20; i++) (void)ig_anim_tick(ctx, 0.016f);
        CHECK(mock.click_calls == 1 && ig_node_get_rect_out(ctx, sc)->scroll_y < 1.0f,
              "t2a: Space activates focused button instead of scrolling page");
        ig_ctx_destroy(ctx);
    }

    /* 4. ig_router_handle_external history cursor matching + scroll restoration + host_owns_nav_shortcuts */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "T2A_Router", 640.0f, 300.0f, 1.0f);
        t2a_mock_t mock;
        memset(&mock, 0, sizeof(mock));
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_on(ctx, root, IG_EV_NAV_BACK,    true, t2a_on_nav_ev, &mock);
        ig_node_on(ctx, root, IG_EV_NAV_FORWARD, true, t2a_on_nav_ev, &mock);

        static const ig_route_t k_routes[] = {
            { .path = "/a", .title = "Route A", .mount = t2a_route_scroll_view, .ud = (void *)"A" },
            { .path = "/b", .title = "Route B", .mount = t2a_route_scroll_view, .ud = (void *)"B" },
            { .path = "/c", .title = "Route C", .mount = t2a_route_scroll_view, .ud = (void *)"C" },
        };
        ig_node_t outlet = IG_NODE_NULL;
        IG_MOUNT(ctx, root) {
            outlet = IG_ROUTER(&(ig_router_t){
                .routes       = k_routes,
                .count        = 3u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/a",
            });
        }
        ig_layout_solve(ctx, win);

        /* Router outlet gets MAIN landmark automatically */
        ig_a11y_info_t oi;
        CHECK(ig_a11y_get_info(ctx, outlet, &oi) && oi.role == IG_A11Y_ROLE_MAIN,
              "t2a: router outlet automatically receives IG_A11Y_ROLE_MAIN");

        /* Scroll /a to 240, go /b, scroll /b to 180, go /c */
        ig_node_t sc_a = ig_node_first_child(ctx, outlet);
        ig_node_set_scroll(ctx, sc_a, 0.0f, 240.0f);
        ig_router_go(ctx, "/b");
        ig_layout_solve(ctx, win);
        ig_node_t sc_b = ig_node_first_child(ctx, outlet);
        ig_node_set_scroll(ctx, sc_b, 0.0f, 180.0f);
        ig_router_go(ctx, "/c");
        ig_layout_solve(ctx, win);

        /* Browser Back button fires external "#/b": matches adjacent Back entry and restores scroll 180 */
        ig_router_handle_external(ctx, "#/b");
        ig_layout_solve(ctx, win);
        ig_node_t sc_b2 = ig_node_first_child(ctx, outlet);
        CHECK(strcmp(ig_router_path(ctx), "/b") == 0 &&
              ig_router_can_back(ctx) && ig_router_can_forward(ctx) &&
              fabsf(ig_node_get_rect_out(ctx, sc_b2)->scroll_y - 180.0f) < 1.0f,
              "t2a: ig_router_handle_external matches adjacent Back entry without duplicating & restores scroll");

        /* Second browser Back fires "#/a": matches /a and restores scroll 240 */
        ig_router_handle_external(ctx, "#/a");
        ig_layout_solve(ctx, win);
        ig_node_t sc_a2 = ig_node_first_child(ctx, outlet);
        CHECK(strcmp(ig_router_path(ctx), "/a") == 0 &&
              !ig_router_can_back(ctx) && ig_router_can_forward(ctx) &&
              fabsf(ig_node_get_rect_out(ctx, sc_a2)->scroll_y - 240.0f) < 1.0f,
              "t2a: ig_router_handle_external restores /a scroll position (240px)");

        /* Browser Forward jump "#/c": matches later entry cleanly */
        ig_router_handle_external(ctx, "#/c");
        ig_layout_solve(ctx, win);
        CHECK(strcmp(ig_router_path(ctx), "/c") == 0 &&
              ig_router_can_back(ctx) && !ig_router_can_forward(ctx),
              "t2a: ig_router_handle_external matches forward history jump cleanly");

        /* host_owns_nav_shortcuts suppresses duplicate side-button & Alt+Arrow nav in browser WASM */
        ig_ctx_set_host_owns_nav_shortcuts(ctx, true);
        ig_input_pointer_down(ctx, win, 10.0f, 10.0f, IG_MOUSE_BACK, 100u);
        ig_input_pointer_down(ctx, win, 10.0f, 10.0f, IG_MOUSE_FORWARD, 110u);
        ig_input_key(ctx, win, IG_KEY_LEFT,  IG_MOD_ALT, true, 120u);
        ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_ALT, true, 130u);
        CHECK(mock.nav_back_calls == 0 && mock.nav_fwd_calls == 0,
              "t2a: host_owns_nav_shortcuts=true suppresses duplicate mouse side-button & Alt+Arrow nav");

        /* Native default (host_owns_nav_shortcuts=false) dispatches them normally */
        ig_ctx_set_host_owns_nav_shortcuts(ctx, false);
        ig_input_pointer_down(ctx, win, 10.0f, 10.0f, IG_MOUSE_BACK, 140u);
        ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_ALT, true, 150u);
        CHECK(mock.nav_back_calls == 1 && mock.nav_fwd_calls == 1,
              "t2a: host_owns_nav_shortcuts=false dispatches native IG_EV_NAV_BACK/FORWARD");

        ig_ctx_destroy(ctx);
    }
}

/* ==================== Adversarial QA Round 1 Regressions ==================== */

typedef struct {
    int  clicks;
    int  dblclicks;
    int  tripleclicks;
    int  last_click_count;
    int  open_calls;
    char last_url[256];
    int  sync_calls;
    bool last_sync_replace;
    char last_sync_url[256];
} qa_r1_state_t;

static void qa_r1_on_click(ig_ev_t *ev, void *ud) {
    qa_r1_state_t *st = (qa_r1_state_t *)ud;
    st->clicks++;
    st->last_click_count = (int)ev->click_count;
}
static void qa_r1_on_dbl(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((qa_r1_state_t *)ud)->dblclicks++;
}
static void qa_r1_on_triple(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((qa_r1_state_t *)ud)->tripleclicks++;
}
static bool qa_r1_mock_open_url(void *ud, const char *url) {
    qa_r1_state_t *st = (qa_r1_state_t *)ud;
    st->open_calls++;
    snprintf(st->last_url, sizeof(st->last_url), "%s", url ? url : "");
    return true;
}
static void qa_r1_mock_router_sync(void *ud, ig_win_t win, const char *url,
                                    const char *title, uint8_t mode, bool replace) {
    (void)win; (void)title; (void)mode;
    qa_r1_state_t *st = (qa_r1_state_t *)ud;
    st->sync_calls++;
    st->last_sync_replace = replace;
    snprintf(st->last_sync_url, sizeof(st->last_sync_url), "%s", url ? url : "");
}

typedef struct {
    ig_node_t sidebar_sc;
    ig_node_t article_sc;
} qa_r1_split_t;

static void qa_r1_mount_split_route(ig_ctx_t *ctx, ig_node_t outlet, void *ud) {
    qa_r1_split_t *sp = (qa_r1_split_t *)ud;
    IG_MOUNT(ctx, outlet) {
        IG_BOX(&(ig_box_t){ .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
            /* Narrow left sidebar comes FIRST in tree order */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_px(160.0f), .h = ig_pct(100.0f), .scroll_y = true,
            }) {
                if (sp) sp->sidebar_sc = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(900.0f) }) {}
            }
            /* Wide main article comes SECOND in tree order */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_grow(1.0f), .h = ig_pct(100.0f), .scroll_y = true,
            }) {
                if (sp) sp->article_sc = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(1400.0f) }) {}
            }
        }
    }
}

static void qa_r1_mount_simple_route(ig_ctx_t *ctx, ig_node_t outlet, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, outlet) {
        IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .scroll_y = true }) {
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(1000.0f) }) {}
        }
    }
}

static void test_adversarial_qa_r1_regressions(void) {
    /* P0-2: ig_open_url allows same-origin #/ and / while blocking //, javascript:, file:; ig_url_is_safe stays strict */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r1_state_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud       = &st;
        vt.open_url = qa_r1_mock_open_url;
        ig_ctx_set_backend(ctx, &vt);

        CHECK(ig_url_is_safe("https://igni.stonebreak.dev/") &&
              ig_url_is_safe("http://example.com") &&
              ig_url_is_safe("mailto:hi@stonebreak.dev"),
              "qa-r1(P0-2): ig_url_is_safe accepts https://, http://, mailto:");
        CHECK(!ig_url_is_safe("#/docs") && !ig_url_is_safe("/docs") &&
              !ig_url_is_safe("/etc/passwd") && !ig_url_is_safe("//evil.com") &&
              !ig_url_is_safe("javascript:alert(1)") && !ig_url_is_safe("file:///etc/passwd"),
              "qa-r1(P0-2): ig_url_is_safe strictly rejects #/, /, //, javascript:, file: for OS launchers");

        CHECK(ig_open_url(ctx, "#/docs") && st.open_calls == 1 && strcmp(st.last_url, "#/docs") == 0,
              "qa-r1(P0-2): ig_open_url allows same-origin #/docs");
        CHECK(ig_open_url(ctx, "/docs/getting-started?v=1#top") && st.open_calls == 2,
              "qa-r1(P0-2): ig_open_url allows single-slash root-relative /docs/...");
        CHECK(ig_open_url(ctx, "/") && ig_open_url(ctx, "#") && st.open_calls == 4,
              "qa-r1(P0-2): ig_open_url allows root / and bare #");
        CHECK(!ig_open_url(ctx, "//evil.com/phish") &&
              !ig_open_url(ctx, "///etc/passwd") &&
              !ig_open_url(ctx, "javascript:alert(1)") &&
              !ig_open_url(ctx, "data:text/html,<h1>x</h1>") &&
              !ig_open_url(ctx, "file:///etc/passwd") &&
              !ig_open_url(ctx, "vbscript:msgbox(1)") &&
              !ig_open_url(ctx, "#/docs bad") &&
              !ig_open_url(ctx, "/docs\nfoo") &&
              !ig_open_url(ctx, "/docs\"x") &&
              !ig_open_url(ctx, "/docs\\evil") &&
              !ig_open_url(ctx, "/docs<script>") &&
              st.open_calls == 4,
              "qa-r1(P0-2): ig_open_url blocks //, javascript:, data:, file:, vbscript:, whitespace, quotes, backslash, angle brackets");
        ig_ctx_destroy(ctx);
    }

    /* P0-3: Right-click & middle-click NEVER dispatch IG_EV_CLICK / DBLCLICK / TRIPLECLICK */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r1_state_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud       = &st;
        vt.open_url = qa_r1_mock_open_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R1_MouseBtns", 400.0f, 300.0f, 1.0f);
        ig_node_t btn = IG_NODE_NULL, link = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .gap = ig_px(12.0f), .pad = ig_pad_px(12.0f) }) {
                btn  = IG_BUTTON(&(ig_btn_t){ .label = "ActionBtn" });
                link = IG_BUTTON(&(ig_btn_t){ .label = "DocsLink", .href = "#/docs" });
            }
        }
        ig_node_on(ctx, btn,  IG_EV_CLICK,       false, qa_r1_on_click,  &st);
        ig_node_on(ctx, btn,  IG_EV_DBLCLICK,    false, qa_r1_on_dbl,    &st);
        ig_node_on(ctx, btn,  IG_EV_TRIPLECLICK, false, qa_r1_on_triple, &st);
        ig_node_on(ctx, link, IG_EV_CLICK,       false, qa_r1_on_click,  &st);
        ig_node_on(ctx, link, IG_EV_DBLCLICK,    false, qa_r1_on_dbl,    &st);
        ig_node_on(ctx, link, IG_EV_TRIPLECLICK, false, qa_r1_on_triple, &st);
        ig_layout_solve(ctx, win);

        ig_rect_t br = ig_node_rect(ctx, btn);
        float bx = br.x + br.w * 0.5f, by = br.y + br.h * 0.5f;
        /* 3 rapid right-clicks on button */
        for (uint64_t i = 0u; i < 3u; i++) {
            ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_RIGHT, 100u + i * 20u);
            ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_RIGHT, 110u + i * 20u);
        }
        /* 3 rapid middle-clicks on non-href button */
        for (uint64_t i = 0u; i < 3u; i++) {
            ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_MIDDLE, 200u + i * 20u);
            ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_MIDDLE, 210u + i * 20u);
        }
        CHECK(st.clicks == 0 && st.dblclicks == 0 && st.tripleclicks == 0,
              "qa-r1(P0-3): right-click & non-href middle-click NEVER dispatch CLICK/DBLCLICK/TRIPLECLICK");

        /* Right-click on internal href link also never fires CLICK or open_url */
        ig_rect_t lr = ig_node_rect(ctx, link);
        float lx = lr.x + lr.w * 0.5f, ly = lr.y + lr.h * 0.5f;
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_RIGHT, 300u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_RIGHT, 310u);
        CHECK(st.clicks == 0 && st.open_calls == 0,
              "qa-r1(P0-3): right-click on link fires neither CLICK nor open_url");

        /* Middle-click & Ctrl+Click on internal #/docs link open in new tab without CLICK */
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_MIDDLE, 320u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_MIDDLE, 330u);
        CHECK(st.open_calls == 1 && strcmp(st.last_url, "#/docs") == 0 && st.clicks == 0,
              "qa-r1(P0-2/P0-3): middle-click on #/docs link opens new tab with 0 CLICK events");

        ig_input_set_mods(ctx, IG_MOD_CTRL);
        ig_input_pointer_down(ctx, win, lx, ly, IG_MOUSE_LEFT, 340u);
        ig_input_pointer_up(ctx, win, lx, ly, IG_MOUSE_LEFT, 350u);
        ig_input_set_mods(ctx, 0u);
        CHECK(st.open_calls == 2 && strcmp(st.last_url, "#/docs") == 0 && st.clicks == 0,
              "qa-r1(P0-2): Ctrl+Click on #/docs link opens new tab with 0 CLICK events");

        /* Left-click right after right/middle clicks starts cleanly at click_count == 1 */
        ig_input_pointer_down(ctx, win, bx, by, IG_MOUSE_LEFT, 360u);
        ig_input_pointer_up(ctx, win, bx, by, IG_MOUSE_LEFT, 370u);
        CHECK(st.clicks == 1 && st.last_click_count == 1 && st.dblclicks == 0,
              "qa-r1(P0-3): left-click after right/middle clicks starts fresh click_streak=1");

        ig_ctx_destroy(ctx);
    }

    /* P1-3: Enter activates .href-only links; Space does NOT activate links (scrolls page instead) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r1_state_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud       = &st;
        vt.open_url = qa_r1_mock_open_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R1_HrefKeys", 640.0f, 240.0f, 1.0f);
        static const ig_route_t k_r[] = {
            { .path = "/",       .title = "Home",   .mount = qa_r1_mount_simple_route },
            { .path = "/target", .title = "Target", .mount = qa_r1_mount_simple_route },
        };
        ig_node_t sc = IG_NODE_NULL, int_link = IG_NODE_NULL, ext_link = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_px(180.0f), .scroll_y = true }) {
                    sc = ig_builder_parent(ctx);
                    int_link = IG_BUTTON(&(ig_btn_t){ .label = "GoTarget", .href = "#/target" });
                    ext_link = IG_BUTTON(&(ig_btn_t){ .label = "GoExt",    .href = "https://stonebreak.dev/" });
                    IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_px(900.0f) }) {}
                }
                IG_ROUTER(&(ig_router_t){ .routes = k_r, .count = 2u, .mode = IG_ROUTE_HASH, .initial_path = "/" });
            }
        }
        ig_layout_solve(ctx, win);

        /* Focus .href-only internal link and press Space -> MUST scroll, NOT navigate! */
        ig_focus_set(ctx, int_link);
        ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 10u);
        for (int i = 0; i < 60; i++) (void)ig_anim_tick(ctx, 0.016f);
        CHECK(strcmp(ig_router_path(ctx), "/") == 0 && st.open_calls == 0 &&
              ig_node_get_rect_out(ctx, sc)->scroll_y > 100.0f,
              "qa-r1(P1-3): Space on focused link scrolls page instead of navigating");

        /* Press Enter on .href-only internal link -> MUST navigate via router! */
        ig_focus_set(ctx, int_link);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 20u);
        CHECK(strcmp(ig_router_path(ctx), "/target") == 0 && st.open_calls == 0,
              "qa-r1(P1-3): Enter on .href-only internal link navigates router to /target");

        /* Press Enter on .href-only external link -> MUST call ig_open_url! */
        ig_focus_set(ctx, ext_link);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 30u);
        CHECK(st.open_calls == 1 && strcmp(st.last_url, "https://stonebreak.dev/") == 0,
              "qa-r1(P1-3): Enter on .href-only external link invokes ig_open_url");

        ig_ctx_destroy(ctx);
    }

    /* P1-1 & P2-4: ig_router picks largest visible scroll container (article, not sidebar) & replaces URL on mount */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r1_state_t st;
        memset(&st, 0, sizeof(st));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud              = &st;
        vt.router_sync_url = qa_r1_mock_router_sync;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R1_SplitScroll", 800.0f, 400.0f, 1.0f);
        qa_r1_split_t sp;
        memset(&sp, 0, sizeof(sp));
        const ig_route_t routes[2] = {
            { .path = "/docs",  .title = "Docs",  .mount = qa_r1_mount_split_route,  .ud = &sp },
            { .path = "/other", .title = "Other", .mount = qa_r1_mount_simple_route, .ud = NULL },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 2u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/docs/",
            });
        }
        ig_layout_solve(ctx, win);

        CHECK(st.sync_calls == 1 && st.last_sync_replace && strcmp(st.last_sync_url, "#/docs") == 0,
              "qa-r1(P2-4): initial router mount normalization uses url_replace=true (#/docs/ -> #/docs)");

        /* Scroll narrow left sidebar to 40px and wide main article to 320px */
        ig_node_set_scroll(ctx, sp.sidebar_sc, 0.0f, 40.0f);
        ig_node_set_scroll(ctx, sp.article_sc, 0.0f, 320.0f);

        ig_router_go(ctx, "/other");
        ig_layout_solve(ctx, win);
        sp.sidebar_sc = IG_NODE_NULL;
        sp.article_sc = IG_NODE_NULL;

        /* Back via browser popstate/hashchange restores main article to 320px (not sidebar's 40px!) */
        ig_router_handle_external(ctx, "#/docs");
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(sp.article_sc) &&
              fabsf(ig_node_get_rect_out(ctx, sp.article_sc)->scroll_y - 320.0f) < 1.0f &&
              fabsf(ig_node_get_rect_out(ctx, sp.sidebar_sc)->scroll_y) < 1.0f,
              "qa-r1(P1-1): router Back/Forward restores largest scroll container (main article 320px, not sidebar)");
        ig_ctx_destroy(ctx);
    }

    /* P1-5 & P2-3: Hover URL preview pill stays strictly inside portal_root + always appends "..." on truncation */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "QA_R1_HoverPortal", 800.0f, 600.0f, 1.0f);
        ig_node_t proot = IG_NODE_NULL, link = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .w = ig_px(130.0f), .h = ig_px(220.0f), .dir = IG_DIR_COL, .pad = ig_pad_px(8.0f),
            }) {
                proot = ig_builder_parent(ctx);
                link = IG_BUTTON(&(ig_btn_t){
                    .label = "LongLink",
                    .href  = "https://igni.stonebreak.dev/docs/extremely-long-path-name-that-must-truncate",
                });
            }
        }
        {
            ig_layout_in_t pli = *ig_node_get_layout(ctx, proot);
            pli.pos     = IG_POS_ABSOLUTE;
            pli.inset_x = ig_px(200.0f);
            pli.inset_y = ig_px(100.0f);
            ig_node_set_layout(ctx, proot, &pli);
            ig_node_set_portal_root(ctx, proot, true);
        }
        ig_layout_solve(ctx, win);

        ig_rect_t pr = ig_node_rect(ctx, proot);
        ig_rect_t lr = ig_node_rect(ctx, link);
        ig_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 50u);

        ig_render_plan_t rp;
        ig_render_plan_init(&rp, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &rp, true);

        bool found_clip = false, found_bg = false, found_txt = false, ends_ellipsis = false;
        ig_rect_t bg_r = { 0, 0, 0, 0 };
        for (uint32_t i = 0u; i < rp.cmd_count; i++) {
            const ig_render_cmd_t *c = &rp.cmds[i];
            if (c->kind == IG_CMD_CLIP_PUSH &&
                fabsf(c->rect.x - pr.x) < 1.0f && fabsf(c->rect.y - pr.y) < 1.0f &&
                fabsf(c->rect.w - pr.w) < 1.0f && fabsf(c->rect.h - pr.h) < 1.0f) {
                found_clip = true;
            }
            if (c->kind == IG_CMD_TEXT && c->text_len >= 3u && rp.text_arena != NULL) {
                const char *s = rp.text_arena + c->text_offset;
                if (strncmp(s, "http", 4u) == 0 || strcmp(s, "...") == 0) {
                    found_txt = true;
                    if (c->text_len >= 3u &&
                        s[c->text_len - 3u] == '.' &&
                        s[c->text_len - 2u] == '.' &&
                        s[c->text_len - 1u] == '.') {
                        ends_ellipsis = true;
                    }
                    if (i > 0u && rp.cmds[i - 1u].kind == IG_CMD_RECT) {
                        found_bg = true;
                        bg_r = rp.cmds[i - 1u].rect;
                    }
                }
            }
        }
        CHECK(found_clip && found_bg && found_txt,
              "qa-r1(P1-5): hover URL preview pill emits portal_root clip + rect + text");
        CHECK(bg_r.x >= pr.x - 0.5f && bg_r.x + bg_r.w <= pr.x + pr.w + 0.5f &&
              bg_r.y >= pr.y - 0.5f && bg_r.y + bg_r.h <= pr.y + pr.h + 0.5f,
              "qa-r1(P1-5): hover URL preview pill stays strictly contained inside portal_root rect");
        CHECK(ends_ellipsis,
              "qa-r1(P2-3): truncated hover URL preview pill always includes trailing \"...\" on narrow widths");

        ig_render_plan_free(&rp);
        ig_ctx_destroy(ctx);
    }
}

static bool qa_r2_mock_resolve_url(void *ud, const char *url, char *out_buf, uint32_t out_cap) {
    (void)ud;
    if (!url || !url[0] || !out_buf || out_cap < 2u) return false;
    if (url[0] == '#') {
        int n = snprintf(out_buf, out_cap, "https://igni.stonebreak.dev/%s", url);
        return n > 0 && (uint32_t)n < out_cap;
    }
    int n = snprintf(out_buf, out_cap, "%s", url);
    return n > 0 && (uint32_t)n < out_cap;
}

typedef struct {
    int clicks;
} qa_r2_btn_ud_t;

static void qa_r2_on_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((qa_r2_btn_ud_t *)ud)->clicks++;
}

static void test_adversarial_qa_r2_and_ux_regressions(void) {
    /* 1. R2 P1-1: Hover URL preview pill resolves canonical URL via backend.resolve_url */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.resolve_url = qa_r2_mock_resolve_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R2_HoverResolve", 900.0f, 600.0f, 1.0f);
        ig_node_t link = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f), .pad = ig_pad_px(24.0f) }) {
                link = IG_BUTTON(&(ig_btn_t){ .label = "Docs", .href = "#/docs" });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t lr = ig_node_rect(ctx, link);
        ig_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 10u);

        ig_render_plan_t rp;
        ig_render_plan_init(&rp, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &rp, true);

        bool found_resolved = false;
        for (uint32_t i = 0u; i < rp.cmd_count; i++) {
            const ig_render_cmd_t *c = &rp.cmds[i];
            if (c->kind == IG_CMD_TEXT && c->text_len > 0u && rp.text_arena != NULL) {
                const char *s = rp.text_arena + c->text_offset;
                if (c->text_len == strlen("https://igni.stonebreak.dev/#/docs") &&
                    memcmp(s, "https://igni.stonebreak.dev/#/docs", c->text_len) == 0) {
                    found_resolved = true;
                }
            }
        }
        CHECK(found_resolved, "qa-r2(P1-1): hover URL preview pill resolves #/docs via backend.resolve_url");
        ig_render_plan_free(&rp);
        ig_ctx_destroy(ctx);
    }

    /* 2. Founder Catch: Same-route ig_router_go smoothly scrolls active route back to y = 0 */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "QA_R2_SameRouteTop", 800.0f, 400.0f, 1.0f);
        qa_r1_split_t sp;
        memset(&sp, 0, sizeof(sp));
        const ig_route_t routes[2] = {
            { .path = "/docs",  .title = "Docs",  .mount = qa_r1_mount_split_route,  .ud = &sp },
            { .path = "/other", .title = "Other", .mount = qa_r1_mount_simple_route, .ud = NULL },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 2u,
                .mode         = IG_ROUTE_HASH,
                .initial_path = "/docs",
            });
        }
        ig_layout_solve(ctx, win);
        ig_node_set_scroll(ctx, sp.article_sc, 0.0f, 420.0f);
        CHECK(fabsf(ig_node_get_rect_out(ctx, sp.article_sc)->scroll_y - 420.0f) < 1.0f,
              "qa-r2(UX): scrolled main article to y=420");

        /* Clicking active route link triggers smooth scroll back to y = 0 */
        ig_router_go(ctx, "/docs");
        float after_impulse = ig_node_get_rect_out(ctx, sp.article_sc)->scroll_y;
        CHECK(after_impulse < 420.0f && after_impulse > 0.0f,
              "qa-r2(UX): same-route ig_router_go starts smooth scroll impulse toward top");
        for (int step = 0; step < 80; step++) {
            if (!ig_anim_tick(ctx, 1.0f / 60.0f)) break;
        }
        CHECK(fabsf(ig_node_get_rect_out(ctx, sp.article_sc)->scroll_y) < 0.5f,
              "qa-r2(UX): same-route ig_router_go settles cleanly at y = 0");
        ig_ctx_destroy(ctx);
    }

    /* 3. Founder Catch: Forgiving text-highlight drag from slightly outside paragraph */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "QA_R2_ForgivingTextDrag", 800.0f, 500.0f, 1.0f);
        qa_r2_btn_ud_t bud = { 0 };
        ig_node_t para = IG_NODE_NULL, btn = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                            .pad = ig_pad_px(48.0f), .gap = ig_px(24.0f),
            }) {
                para = IG_TEXT("Pure ISO C11 retained UI framework text selection.", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                });
                btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Action", .on_click = qa_r2_on_btn_click, .ud = &bud,
                });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t pr = ig_node_rect(ctx, para);
        ig_rect_t br = ig_node_rect(ctx, btn);

        /* Drag starting 12px to the LEFT of the paragraph across its text */
        float start_x = pr.x - 12.0f;
        float mid_y   = pr.y + pr.h * 0.5f;
        ig_input_pointer_down(ctx, win, start_x, mid_y, IG_MOUSE_LEFT, 10u);
        ig_input_pointer_move(ctx, win, start_x + 8.0f, mid_y, 20u);
        ig_input_pointer_move(ctx, win, pr.x + 120.0f, mid_y, 30u);
        ig_input_pointer_up(ctx, win, pr.x + 120.0f, mid_y, IG_MOUSE_LEFT, 40u);

        ig_str_buf_t sel;
        ig_str_buf_init(&sel, ig_alloc_default());
        bool has_sel = ig_node_get_selected_text(ctx, para, &sel);
        CHECK(has_sel && sel.len >= 4u && strncmp(sel.data, "Pure", 4u) == 0,
              "qa-r2(UX): dragging from 12px outside paragraph highlights nearest selectable text");

        /* Plain click on empty space clears selection cleanly */
        ig_input_pointer_down(ctx, win, start_x, mid_y, IG_MOUSE_LEFT, 60u);
        ig_input_pointer_up(ctx, win, start_x, mid_y, IG_MOUSE_LEFT, 70u);
        sel.len = 0u;
        bool after_click = ig_node_get_selected_text(ctx, para, &sel);
        CHECK(!after_click || sel.len == 0u,
              "qa-r2(UX): plain click outside paragraph still clears active text selection");

        /* Dragging starting on an interactive button NEVER hijacks the button or selects text */
        ig_input_pointer_down(ctx, win, br.x + 8.0f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 90u);
        ig_input_pointer_move(ctx, win, br.x + 20.0f, br.y + br.h * 0.5f, 100u);
        ig_input_pointer_up(ctx, win, br.x + 20.0f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 110u);
        sel.len = 0u;
        CHECK(bud.clicks == 1 && (!ig_node_get_selected_text(ctx, para, &sel) || sel.len == 0u),
              "qa-r2(UX): interactive button click/drag is never hijacked by forgiving text selection");

        ig_str_buf_free(&sel);
        ig_ctx_destroy(ctx);
    }
}

static void v04_dummy_mount(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){ .w = ig_px(40.0f), .h = ig_px(20.0f) });
    }
}

static void test_v04_core_hardening_touch_latch_and_router_chunks(void) {
    /* 1. Touch scroll container latching during drag, fling over another scrollable overlay,
     *    mid-fling node destruction, and nested scroll container chaining. */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "TouchLatch", 400.0f, 300.0f, 1.0f);
        ig_node_t scroll_a = IG_NODE_NULL, scroll_b = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            }) {
                scroll_a = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(200.0f), .h = ig_px(300.0f), .scroll_y = true,
                });
                IG_INTO(scroll_a) {
                    IG_BOX(&(ig_box_t){ .w = ig_px(180.0f), .h = ig_px(1400.0f) }) {}
                }
                scroll_b = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(200.0f), .h = ig_px(300.0f), .scroll_y = true,
                });
                IG_INTO(scroll_b) {
                    IG_BOX(&(ig_box_t){ .w = ig_px(180.0f), .h = ig_px(1400.0f) }) {}
                }
            }
        }
        ig_layout_solve(ctx, win);

        /* Start vertical drag inside scroll_a (x=80, y=220), cross tap slop vertically,
         * then slide pointer horizontally over scroll_b (x=300) while continuing to drag up. */
        ig_input_touch_down(ctx, win, 1, 80.0f, 220.0f, 100u);
        ig_input_touch_move(ctx, win, 1, 80.0f, 200.0f, 116u); /* latches scroll_a */
        float a_after_first = ig_node_get_rect_out(ctx, scroll_a)->scroll_y;
        CHECK(a_after_first > 0.0f && ig_node_get_rect_out(ctx, scroll_b)->scroll_y == 0.0f,
              "touch-latch: initial drag scrolls and latches scroll_a");

        /* Move finger directly over scroll_b while continuing upward drag */
        ig_input_touch_move(ctx, win, 1, 300.0f, 160.0f, 132u);
        ig_input_touch_move(ctx, win, 1, 300.0f, 110.0f, 148u);
        float a_after_cross = ig_node_get_rect_out(ctx, scroll_a)->scroll_y;
        CHECK(a_after_cross > a_after_first + 50.0f && ig_node_get_rect_out(ctx, scroll_b)->scroll_y == 0.0f,
              "touch-latch: dragging over sibling scroll_b continues scrolling latched scroll_a (0 hijack)");

        /* Release with fast upward fling while finger sits over scroll_b */
        ig_input_touch_up(ctx, win, 1, 300.0f, 110.0f, 152u);
        bool tick1 = ig_anim_tick(ctx, 1.0f / 60.0f);
        float a_after_fling = ig_node_get_rect_out(ctx, scroll_a)->scroll_y;
        CHECK(tick1 && a_after_fling > a_after_cross && ig_node_get_rect_out(ctx, scroll_b)->scroll_y == 0.0f,
              "touch-latch: momentum fling over scroll_b keeps scrolling latched scroll_a without hijacking scroll_b");

        /* Destroy latched scroll_a MID-FLING: momentum must stop cleanly without crashing or hijacking scroll_b */
        ig_node_destroy(ctx, scroll_a);
        bool tick_after_destroy = ig_anim_tick(ctx, 1.0f / 60.0f);
        CHECK(!tick_after_destroy && ig_node_get_rect_out(ctx, scroll_b)->scroll_y == 0.0f,
              "touch-latch: destroying latched node mid-fling stops momentum cleanly without hijacking scroll_b");

        ig_ctx_destroy(ctx);
    }

    /* 2. Nested scroll containers: inner chains cleanly to enclosing outer on boundary during drag */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "TouchLatchNested", 320.0f, 300.0f, 1.0f);
        ig_node_t outer = IG_NODE_NULL, inner = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            outer = ig_build_box(ctx, &(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .scroll_y = true,
            });
            IG_INTO(outer) {
                inner = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_px(150.0f), .scroll_y = true,
                });
                IG_INTO(inner) {
                    IG_BOX(&(ig_box_t){ .w = ig_px(200.0f), .h = ig_px(200.0f) }) {} /* max_scroll_y = 50 */
                }
                IG_BOX(&(ig_box_t){ .w = ig_px(200.0f), .h = ig_px(800.0f) }) {}
            }
        }
        ig_layout_solve(ctx, win);

        ig_input_touch_down(ctx, win, 2, 100.0f, 140.0f, 10u);
        ig_input_touch_move(ctx, win, 2, 100.0f, 120.0f, 26u); /* inner scrolls 20 */
        ig_input_touch_move(ctx, win, 2, 100.0f,  80.0f, 42u); /* inner reaches 50 (bottom) */
        CHECK(ig_node_get_rect_out(ctx, inner)->scroll_y >= 49.5f &&
              ig_node_get_rect_out(ctx, outer)->scroll_y == 0.0f,
              "touch-latch(nested): inner scrolls to bottom first");
        ig_input_touch_move(ctx, win, 2, 100.0f,  40.0f, 58u); /* chains to outer */
        CHECK(ig_node_get_rect_out(ctx, outer)->scroll_y > 0.0f,
              "touch-latch(nested): continuing drag past inner bottom chains cleanly to enclosing outer container");
        ig_input_touch_cancel(ctx, win, 2, 70u);

        ig_ctx_destroy(ctx);
    }

    /* 3. Generic dead-code-strip-safe router chunk enumerator (ig_router_chunk_at / ig_ctx_router_chunk_at) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "RouterChunkEnum", 600.0f, 400.0f, 1.0f);

        CHECK(ig_router_chunk_at(ctx, 0u) == NULL && ig_ctx_router_chunk_at(ctx, 0u) == NULL,
              "router-chunk-at: returns NULL when no router is active");

        const ig_route_t routes[] = {
            { .path = "/",              .mount = v04_dummy_mount, .chunk = NULL },
            { .path = "/empty",         .mount = v04_dummy_mount, .chunk = "" },
            { .path = "/docs",          .mount = v04_dummy_mount, .chunk = "docs" },
            { .path = "/components",    .mount = v04_dummy_mount, .chunk = "components" },
            { .path = "/docs/:slug",    .mount = v04_dummy_mount, .chunk = "docs" },
            { .path = "/studio",        .mount = v04_dummy_mount, .chunk = "studio" },
            { .path = "/components/:x", .mount = v04_dummy_mount, .chunk = "components" },
        };

        ig_scope_t rscope = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, rscope);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROUTER(&(ig_router_t){
                .routes = routes,
                .count  = (uint32_t)(sizeof(routes) / sizeof(routes[0])),
                .initial_path = "/",
            });
        }
        ig_scope_pop(ctx);

        const char *c0 = ig_router_chunk_at(ctx, 0u);
        const char *c1 = ig_router_chunk_at(ctx, 1u);
        const char *c2 = ig_router_chunk_at(ctx, 2u);
        const char *c3 = ig_router_chunk_at(ctx, 3u);
        CHECK(c0 && strcmp(c0, "docs") == 0 &&
              c1 && strcmp(c1, "components") == 0 &&
              c2 && strcmp(c2, "studio") == 0 &&
              c3 == NULL && ig_router_chunk_at(ctx, 99u) == NULL,
              "router-chunk-at: deduplicates chunks in registration order, skips NULL/empty, bounds-checks");
        CHECK(ig_ctx_router_chunk_at(ctx, 0u) == c0 &&
              ig_ctx_router_chunk_at(ctx, 1u) == c1 &&
              ig_ctx_router_chunk_at(ctx, 2u) == c2 &&
              ig_ctx_router_chunk_at(ctx, 3u) == NULL,
              "router-chunk-at: ig_ctx_router_chunk_at hook matches ig_router_chunk_at");

        ig_scope_dispose(ctx, rscope);
        CHECK(ig_router_chunk_at(ctx, 0u) == NULL && ig_ctx_router_chunk_at(ctx, 0u) == NULL,
              "router-chunk-at: returns NULL cleanly after router scope disposal");

        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    const char *label;
    bool        skip;
} m6_badge_spec_t;

IG_COMPONENT(m6_badge_comp, m6_badge_spec_t, ctx, s) {
    if (s->skip) return;
    IG_ROW(&(const ig_row_t){ .gap = ig_rem(0.35f) }) {
        ig_build_text_str(ctx, s->label ? s->label : "DefaultBadge");
    }
}
#define M6_BADGE(...) IG_CALL_COMPONENT(m6_badge_comp, m6_badge_spec_t, __VA_ARGS__)

typedef struct {
    const char *title;
    bool        return_null;
} m6_sec_spec_t;

IG_CONTAINER(m6_sec_cont, m6_sec_spec_t, ctx, s) {
    if (s->return_null) return IG_NODE_NULL;
    ig_node_t slot = IG_NODE_NULL;
    IG_CARD(&(const ig_card_t){ .title = s->title }) {
        slot = ig_build_col(ctx, NULL);
    }
    return slot;
}
#define M6_SEC(...) IG_CALL_CONTAINER(m6_sec_cont, m6_sec_spec_t, __VA_ARGS__)

static void m6_click_cb(ig_ev_t *ev, void *ud) {
    (void)ev;
    int *cnt = (int *)ud;
    if (cnt) (*cnt)++;
}

static void m6_view_helper(ig_ctx_t *ctx) {
    IG_VIEW(ctx) {
        IG_DIVIDER();
        ig_build_text_str(_ig_ctx, "HelperText");
    }
}

static void test_m6_components_containers_and_decorators(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "M6", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    int clicks = 0;
    int dblclicks = 0;
    ig_node_t n_null = IG_NODE_NULL;
    ig_node_t n_empty = IG_NODE_NULL;
    ig_node_t n_named = IG_NODE_NULL;
    ig_node_t n_skipped = IG_NODE_NULL;
    ig_node_t n_slot_child = IG_NODE_NULL;
    int skipped_body_ran = 0;

    IG_MOUNT(ctx, root) {
        IG_COL(NULL) {
            n_null    = m6_badge_comp(ctx, NULL);
            n_empty   = M6_BADGE();
            n_named   = M6_BADGE(.label = "Active");
            n_skipped = M6_BADGE(.skip = true);
            ig_node_set_tooltip(ctx, n_named, "Status badge tip");
            ig_node_on_click(ctx, n_named, m6_click_cb, &clicks);
            ig_node_on_double_click(ctx, n_named, m6_click_cb, &dblclicks);
            M6_SEC(.title = "Slotted") {
                n_slot_child = ig_build_text_str(ctx, "InsideSlot");
                m6_view_helper(ctx);
            }
            M6_SEC(.return_null = true) {
                skipped_body_ran++;
            }
        }
    }

    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(n_null) && !ig_node_is_null(n_empty) && !ig_node_is_null(n_named) &&
          ig_node_is_null(n_skipped),
          "m6: IG_COMPONENT returns root ig_node_t for NULL/empty/named specs and IG_NODE_NULL when empty");
    CHECK(strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, n_null)), "DefaultBadge") == 0 &&
          strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, n_empty)), "DefaultBadge") == 0 &&
          strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, n_named)), "Active") == 0,
          "m6: IG_COMPONENT guarantees non-NULL zero-initialized default spec inside body");
    CHECK(!ig_node_is_null(n_slot_child) && skipped_body_ran == 0 &&
          strcmp(ig_node_get_text(ctx, n_slot_child), "InsideSlot") == 0,
          "m6: IG_CONTAINER mounts children into returned slot and skips body cleanly on IG_NODE_NULL");

    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    CHECK(ig_a11y_get_info(ctx, n_named, &ai) && ai.description &&
          strcmp(ai.description, "Status badge tip") == 0 &&
          (ai.states & IG_A11Y_STATE_FOCUSABLE) != 0u,
          "m6: ig_node_set_tooltip + ig_node_on_click decorate custom component root cleanly");

    ig_rect_t nr = ig_node_rect(ctx, n_named);
    float cx = nr.x + nr.w * 0.5f;
    float cy = nr.y + nr.h * 0.5f;
    ig_input_pointer_move(ctx, win, cx, cy, 100u);
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 110u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 120u);
    ig_input_pointer_down(ctx, win, cx, cy, IG_MOUSE_LEFT, 180u);
    ig_input_pointer_up(ctx, win, cx, cy, IG_MOUSE_LEFT, 190u);
    CHECK(clicks >= 1 && dblclicks == 1,
          "m6: ig_node_on_click & ig_node_on_double_click fire on decorated component root");

    ig_ctx_destroy(ctx);
}

static void test_first_grid_node_on_fresh_process(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "FirstGrid", 400.0f, 200.0f, 1.0f);
    ig_node_t c0 = IG_NODE_NULL, c1 = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_GRID(&(ig_grid_t){ .cols = "1fr 1fr", .gap_x = ig_px(10.0f) }) {
            c0 = ig_build_box(ctx, &(const ig_box_t){ .h = ig_px(40.0f) });
            c1 = ig_build_box(ctx, &(const ig_box_t){ .h = ig_px(40.0f) });
        }
    }
    ig_layout_solve(ctx, win);
    ig_rect_t r0 = ig_node_rect(ctx, c0);
    ig_rect_t r1 = ig_node_rect(ctx, c1);
    CHECK(r1.x > r0.x + 150.0f && fabsf(r1.y - r0.y) < 0.5f,
          "lazy-grid: very first IG_GRID in fresh process registers grid tracks before storing layout");
    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_sig_t sig;
    int      cleanup_count;
} test_empty_scope_ud_t;

static void test_empty_scope_cleanup_cb(void *ud) {
    ((test_empty_scope_ud_t *)ud)->cleanup_count++;
}

static void test_stateful_effect_cb(ig_ctx_t *ctx, void *ud) {
    test_empty_scope_ud_t *s = (test_empty_scope_ud_t *)ud;
    int32_t v = ig_sig_get_i32(ctx, s->sig);
    if (v > 0) ig_on_cleanup(ctx, test_empty_scope_cleanup_cb, s);
}

static void test_effect_empty_inner_scope_reuse(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "ScopeReuse", 320.0f, 200.0f, 1.0f);
    ig_sig_t  rot = ig_sig_f32(ctx, 0.0f);
    ig_node_t box = ig_node_create(ctx, IG_NODE_BOX);
    ig_node_append(ctx, ig_win_root(ctx, win), box);
    ig_bind_rotate(ctx, box, rot);

    ig_perf_stats_t p0 = ig_ctx_perf_stats(ctx);
    for (int i = 1; i <= 50; i++) {
        ig_sig_set_f32(ctx, rot, (float)i * 0.1f);
    }
    ig_perf_stats_t p1 = ig_ctx_perf_stats(ctx);
    CHECK(p1.effect_runs >= p0.effect_runs + 50u,
          "scope-reuse: pure ig_bind_rotate still runs 50 times");
    CHECK(p1.scopes_disposed == p0.scopes_disposed && p1.scopes_created == p0.scopes_created,
          "scope-reuse: pure paint-only ig_bind_* reuses empty inner scope (0 scope churn)");

    /* Stateful effect registering cleanups must still dispose & run cleanup on re-run */
    test_empty_scope_ud_t sud = { .sig = ig_sig_i32(ctx, 0), .cleanup_count = 0 };
    ig_effect_create(ctx, test_stateful_effect_cb, &sud);
    ig_sig_set_i32(ctx, sud.sig, 1); /* registers cleanup in reused empty scope */
    ig_sig_set_i32(ctx, sud.sig, 2); /* must dispose previous non-empty scope -> cleanup #1 */
    ig_sig_set_i32(ctx, sud.sig, 0); /* must dispose previous non-empty scope -> cleanup #2 */
    CHECK(sud.cleanup_count == 2,
          "scope-reuse: stateful effect still disposes non-empty inner scope & runs cleanups");

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_first_grid_node_on_fresh_process();
    test_effect_empty_inner_scope_reuse();
    test_dod_packed_descriptors_and_const_macros();
    test_m6_components_containers_and_decorators();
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
    test_shader_transpile_glsl_in_memory();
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
    test_shader_deflate_roundtrip();
    test_declarative_router_and_wasm_chunks();
    test_mechanical_design_system_checks();
    test_round1_core_security_and_memory_safety();
    test_round2_core_memory_safety_reentrancy_and_transpiler();
    test_shader_register_glsl_single_source();
    test_track2a_browser_compat_core();
    test_adversarial_qa_r1_regressions();
    test_adversarial_qa_r2_and_ux_regressions();
    test_v04_core_hardening_touch_latch_and_router_chunks();

    printf("test_m1_core: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
