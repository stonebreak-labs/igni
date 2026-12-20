#include <igniteui/igniteui.h>

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

typedef struct {
    iui_sig_t a;
    iui_sig_t b;
    iui_sig_t c;
    int32_t   sink;
} bench_diamond_t;

static int32_t bm_b(iui_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    return iui_sig_get_i32(ctx, d->a) * 3;
}

static int32_t bm_c(iui_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    return iui_sig_get_i32(ctx, d->a) + 7;
}

static void bm_eff(iui_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    d->sink = iui_sig_get_i32(ctx, d->b) + iui_sig_get_i32(ctx, d->c);
}

static uint64_t bm_vkey(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx; }
static void bm_vmount(iui_ctx_t *ctx, iui_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)ud;
    iui_node_set_user_id(ctx, row, key);
    iui_node_t t = iui_node_create(ctx, IUI_NODE_TEXT);
    iui_node_set_text(ctx, t, "Telemetry Row");
    iui_node_append(ctx, row, t);
}

int main(void) {
    printf("=== Ignite UI v1.0 M1 Core Benchmark (100,000 Nodes & Fine-Grained Signals) ===\n");

    /* 1. Build 100,000-node balanced scene graph (100 sections x 1,000 leaves) */
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win  = iui_win_create(ctx, "Bench100k", 1920.0f, 1080.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    const uint32_t SECTIONS = 100u;
    const uint32_t PER_SEC  = 1000u;
    iui_node_t sample_leaf  = IUI_NODE_NULL;

    double t0 = now_ms();
    iui_layout_in_t sec_li = iui_layout_in_default();
    sec_li.dir = IUI_DIR_ROW; sec_li.width = iui_px(1920.0f); sec_li.height = iui_px(10.0f);
    iui_layout_in_t leaf_li = iui_layout_in_default();
    leaf_li.width = iui_px(1.5f); leaf_li.height = iui_px(8.0f);

    for (uint32_t s = 0; s < SECTIONS; s++) {
        iui_node_t sec = iui_node_create(ctx, IUI_NODE_BOX);
        iui_node_set_layout(ctx, sec, &sec_li);
        iui_node_append(ctx, root, sec);
        for (uint32_t k = 0; k < PER_SEC; k++) {
            iui_node_t leaf = iui_node_create(ctx, IUI_NODE_BOX);
            iui_node_set_layout(ctx, leaf, &leaf_li);
            iui_node_append(ctx, sec, leaf);
            if (s == 50u && k == 500u) sample_leaf = leaf;
        }
    }
    double t_build = now_ms() - t0;
    printf("1. Mount 100,101 SoA nodes:          %.2f ms (%.0f nodes/ms)\n",
           t_build, (double)iui_node_alive_count(ctx) / (t_build > 0.001 ? t_build : 0.001));

    /* 2. Initial full 100k layout solve */
    double t1 = now_ms();
    iui_layout_solve(ctx, win);
    double t_full = now_ms() - t1;
    iui_layout_stats_t st_full = iui_layout_stats(ctx);
    printf("2. Full 100k layout solve:           %.2f ms (visits=%llu, passes=%llu)\n",
           t_full, (unsigned long long)st_full.layout_node_visits,
           (unsigned long long)st_full.layout_pass_count);

    /* 3. Paint-only signal updates (10,000 updates -> MUST be 0 layout passes & 0 visits!) */
    iui_sig_t color_sig = iui_sig_rgba(ctx, iui_rgba(0.2f, 0.4f, 0.8f, 1.0f));
    iui_bind_bg_color(ctx, sample_leaf, color_sig);
    uint64_t passes_before = iui_layout_stats(ctx).layout_pass_count;

    double t2 = now_ms();
    for (int i = 0; i < 10000; i++) {
        iui_sig_set_rgba(ctx, color_sig, iui_rgba((float)(i & 255) / 255.0f, 0.5f, 0.9f, 1.0f));
        iui_layout_solve(ctx, win);
    }
    double t_paint = now_ms() - t2;
    iui_layout_stats_t st_paint = iui_layout_stats(ctx);
    printf("3. 10,000 paint-only updates (100k): %.2f ms (%.1f ns/update, layout_passes_delta=%llu, visits=%llu)\n",
           t_paint, (t_paint * 1e6) / 10000.0,
           (unsigned long long)(st_paint.layout_pass_count - passes_before),
           (unsigned long long)st_paint.layout_node_visits);
    if (st_paint.layout_pass_count != passes_before || st_paint.layout_node_visits != 0u) {
        fprintf(stderr, "ERROR: paint-only signal update triggered layout work!\n");
        iui_ctx_destroy(ctx);
        return 1;
    }

    /* 4. Incremental dirty-subtree solve (mutate 1 leaf width in 100k tree) */
    iui_layout_in_t mod_li = leaf_li;
    mod_li.width = iui_px(2.0f);
    iui_node_set_layout(ctx, sample_leaf, &mod_li);
    double t3 = now_ms();
    iui_layout_solve(ctx, win);
    double t_inc = now_ms() - t3;
    iui_layout_stats_t st_inc = iui_layout_stats(ctx);
    printf("4. Dirty-subtree solve (1/100k):     %.2f ms (visits=%llu, cache_hits=%llu)\n",
           t_inc, (unsigned long long)st_inc.layout_node_visits,
           (unsigned long long)st_inc.cache_hits);

    /* 5. Diamond fine-grained signal propagation (100,000 updates) */
    bench_diamond_t bd = { 0 };
    bd.a = iui_sig_i32(ctx, 0);
    bd.b = iui_memo_i32(ctx, bm_b, &bd);
    bd.c = iui_memo_i32(ctx, bm_c, &bd);
    iui_effect_create(ctx, bm_eff, &bd);

    double t4 = now_ms();
    for (int32_t i = 1; i <= 100000; i++) {
        iui_sig_set_i32(ctx, bd.a, i);
    }
    double t_sig = now_ms() - t4;
    printf("5. 100,000 diamond signal flushes:   %.2f ms (%.1f ns/flush, final=%d)\n",
           t_sig, (t_sig * 1e6) / 100000.0, bd.sink);

    /* 6. O(k) teardown of 100,000+ nodes */
    double t5 = now_ms();
    iui_node_clear_children(ctx, root);
    double t_free = now_ms() - t5;
    printf("6. O(k) teardown 100,100 nodes:      %.2f ms (remaining alive=%u)\n",
           t_free, iui_node_alive_count(ctx));

    /* 7. 100,000-row virtualized viewport scroll benchmark */
    iui_node_t scroller = iui_node_create(ctx, IUI_NODE_BOX);
    iui_layout_in_t sli = iui_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = iui_px(600.0f); sli.height = iui_px(560.0f);
    iui_node_set_layout(ctx, scroller, &sli);
    iui_node_append(ctx, root, scroller);

    iui_sig_t vcount = iui_sig_i32(ctx, 100000);
    iui_virtual_list_t *vl = iui_virtual_list_create(ctx, scroller, vcount, 2.0f, 3u, bm_vkey, bm_vmount, NULL);
    iui_layout_solve(ctx, win);

    double t6 = now_ms();
    for (int s = 0; s < 500; s++) {
        iui_node_set_scroll(ctx, scroller, 0.0f, (float)(s * 140));
        iui_virtual_list_sync(ctx, vl);
        iui_layout_solve(ctx, win);
    }
    double t_virt = now_ms() - t6;
    printf("7. 100k-row virtual scroll (500x):   %.2f ms (%.2f us/frame, mounted=%u rows)\n",
           t_virt, (t_virt * 1000.0) / 500.0, iui_virtual_list_mounted_count(vl));

    iui_ctx_destroy(ctx);
    return 0;
}
