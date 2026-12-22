#include <igniteui/igniteui.h>
#ifndef IGNITE_UI_VERSION_TAG
#define IGNITE_UI_VERSION_TAG "v" IGNITE_UI_VERSION_STRING
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

/* Counting allocator wrapper to measure exact live RAM footprint per plain IUI_NODE_BOX */
typedef struct {
    size_t live_bytes;
    size_t peak_bytes;
    size_t alloc_calls;
} bench_mem_stats_t;

typedef struct {
    size_t size;
    size_t _pad; /* preserve 16-byte alignment */
} bench_alloc_hdr_t;

static void *bench_realloc(void *ptr, size_t new_size, void *ud) {
    bench_mem_stats_t *st = (bench_mem_stats_t *)ud;
    if (new_size == 0u) {
        if (ptr) {
            bench_alloc_hdr_t *h = ((bench_alloc_hdr_t *)ptr) - 1;
            if (st->live_bytes >= h->size) st->live_bytes -= h->size;
            free(h);
        }
        return NULL;
    }
    size_t old_size = 0u;
    bench_alloc_hdr_t *old_h = NULL;
    if (ptr) {
        old_h = ((bench_alloc_hdr_t *)ptr) - 1;
        old_size = old_h->size;
    }
    bench_alloc_hdr_t *nh = (bench_alloc_hdr_t *)realloc(old_h, sizeof(bench_alloc_hdr_t) + new_size);
    if (!nh) return NULL;
    nh->size = new_size;
    st->alloc_calls++;
    if (new_size >= old_size) st->live_bytes += (new_size - old_size);
    else if (st->live_bytes >= (old_size - new_size)) st->live_bytes -= (old_size - new_size);
    if (st->live_bytes > st->peak_bytes) st->peak_bytes = st->live_bytes;
    return (void *)(nh + 1);
}

static void bench_free(void *ptr, void *ud) {
    bench_mem_stats_t *st = (bench_mem_stats_t *)ud;
    if (!ptr) return;
    bench_alloc_hdr_t *h = ((bench_alloc_hdr_t *)ptr) - 1;
    if (st->live_bytes >= h->size) st->live_bytes -= h->size;
    free(h);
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

static double mount_100k_tree(iui_ctx_t *ctx, iui_node_t root, bool use_reserve,
                              iui_node_t *out_sample_leaf) {
    const uint32_t SECTIONS = 100u;
    const uint32_t PER_SEC  = 1000u;
    iui_node_t sample_leaf  = IUI_NODE_NULL;

    double t0 = now_ms();
    if (use_reserve) {
        (void)iui_nodes_reserve(ctx, SECTIONS * (PER_SEC + 1u) + 8u);
    }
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
    double elapsed = now_ms() - t0;
    if (out_sample_leaf) *out_sample_leaf = sample_leaf;
    return elapsed;
}

int main(int argc, char **argv) {
    bool check_budgets = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--check-budgets") == 0) check_budgets = true;
    }

    printf("=== Ignite UI " IGNITE_UI_VERSION_TAG " Core Benchmark (100,000 Nodes & Fine-Grained Signals) ===\n");

    /* 1a. Dynamic un-reserved 100k-node mount (verifies geometric growth stays fast) */
    double t_dyn = 0.0;
    {
        iui_ctx_t *dctx = iui_ctx_create();
        iui_win_t  dwin = iui_win_create(dctx, "Bench100kDyn", 1920.0f, 1080.0f, 1.0f);
        iui_node_t droot = iui_win_root(dctx, dwin);
        t_dyn = mount_100k_tree(dctx, droot, false, NULL);
        printf("1a. Mount 100,101 nodes (dynamic):   %.2f ms (%.0f nodes/ms)\n",
               t_dyn, (double)iui_node_alive_count(dctx) / (t_dyn > 0.001 ? t_dyn : 0.001));
        iui_ctx_destroy(dctx);
    }

    /* 1b. Reserved 100,000-node balanced scene graph + exact allocator byte footprint */
    bench_mem_stats_t mem_st;
    memset(&mem_st, 0, sizeof(mem_st));
    iui_alloc_t count_alloc = { bench_realloc, bench_free, &mem_st };
    iui_ctx_t *ctx = iui_ctx_create_with_alloc(count_alloc);
    iui_win_t win  = iui_win_create(ctx, "Bench100k", 1920.0f, 1080.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t sample_leaf = IUI_NODE_NULL;
    double t_build = mount_100k_tree(ctx, root, true, &sample_leaf);
    uint32_t alive_n = iui_node_alive_count(ctx);
    double bytes_per_node = alive_n > 0u ? ((double)mem_st.live_bytes / (double)alive_n) : 0.0;
    printf("1b. Mount 100,101 nodes (reserved):  %.2f ms (%.0f nodes/ms, %.1f B/node, %.2f MiB live)\n",
           t_build, (double)alive_n / (t_build > 0.001 ? t_build : 0.001),
           bytes_per_node, (double)mem_st.live_bytes / (1024.0 * 1024.0));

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
    double paint_ns = (t_paint * 1e6) / 10000.0;
    iui_layout_stats_t st_paint = iui_layout_stats(ctx);
    uint64_t paint_passes_delta = st_paint.layout_pass_count - passes_before;
    printf("3. 10,000 paint-only updates (100k): %.2f ms (%.1f ns/update, layout_passes_delta=%llu, visits=%llu)\n",
           t_paint, paint_ns,
           (unsigned long long)paint_passes_delta,
           (unsigned long long)st_paint.layout_node_visits);
    if (paint_passes_delta != 0u || st_paint.layout_node_visits != 0u) {
        fprintf(stderr, "ERROR: paint-only signal update triggered layout work!\n");
        iui_ctx_destroy(ctx);
        return 1;
    }

    /* 4. Incremental dirty-subtree solve (mutate 1 leaf width in 100k tree) */
    iui_layout_in_t mod_li = iui_layout_in_default();
    mod_li.width = iui_px(2.0f); mod_li.height = iui_px(8.0f);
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
    double virt_us = (t_virt * 1000.0) / 500.0;
    printf("7. 100k-row virtual scroll (500x):   %.2f ms (%.2f us/frame, mounted=%u rows)\n",
           t_virt, virt_us, iui_virtual_list_mounted_count(vl));

    iui_ctx_destroy(ctx);

    /* 8. Realistic Mixed Flex + Flex-Wrap + CSS Grid + Text Dashboard Benchmark */
    uint32_t mixed_nodes = 0u;
    double   t_mixed     = 0.0;
    uint64_t mixed_vis   = 0u;
    double   rp_us       = 0.0;
    uint32_t rp_nodes    = 0u;
    uint32_t rp_cmds     = 0u;
    {
        iui_ctx_t *mctx = iui_ctx_create();
        iui_win_t  mwin = iui_win_create(mctx, "MixedFlexGridBench", 1280.0f, 800.0f, 1.0f);
        iui_node_t mroot = iui_win_root(mctx, mwin);

        /* Outer CSS Grid: repeat(auto-fit, minmax(14rem, 1fr)) with 1,000 mixed Flex+Wrap+Text cards (~5,002 nodes) */
        const uint32_t CARDS = 1000u;
        (void)iui_nodes_reserve(mctx, CARDS * 5u + 16u);
        IUI_MOUNT(mctx, mroot) {
            IUI_GRID(&(iui_grid_t){
                .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
                .gap  = iui_rem(0.75f),
            }) {
                for (uint32_t c = 0u; c < CARDS; c++) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.35f),
                                    .pad = iui_pad_rem(0.75f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.5f,
                                    .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                    }) {
                        IUI_TEXT("Telemetry Node Metric", &(iui_text_t){
                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true, .w = iui_pct(100.0f) }) {
                            IUI_TEXT("Flex+Wrap", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                            });
                            IUI_TEXT("CSS Grid 1fr", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                            });
                        }
                    }
                }
            }
        }
        mixed_nodes = iui_node_alive_count(mctx);
        double tm0 = now_ms();
        iui_layout_solve(mctx, mwin);
        t_mixed = now_ms() - tm0;
        mixed_vis = iui_layout_stats(mctx).layout_node_visits;
        printf("8. Mixed Flex+Grid+Text (%u nodes): %.2f ms (visits=%llu)\n",
               mixed_nodes, t_mixed, (unsigned long long)mixed_vis);
        iui_ctx_destroy(mctx);
    }

    /* 9. Render Plan Compile Benchmark (representative ~250-node dashboard scene, warm cache) */
    {
        iui_ctx_t *rctx = iui_ctx_create();
        iui_win_t  rwin = iui_win_create(rctx, "RenderPlanBench", 1280.0f, 760.0f, 1.0f);
        iui_node_t rroot = iui_win_root(rctx, rwin);

        IUI_MOUNT(rctx, rroot) {
            IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_rem(1.0f) }) {
                IUI_GRID(&(iui_grid_t){
                    .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                    .gap  = iui_rem(0.85f),
                }) {
                    for (uint32_t c = 0u; c < 48u; c++) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.35f),
                                        .pad = iui_pad_rem(0.85f), .w = iui_pct(100.0f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.6f,
                                        .elev = IUI_ELEV_1, .inner_rim = 0.14f },
                        }) {
                            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                  .gap = iui_rem(0.4f), .w = iui_pct(100.0f) }) {
                                IUI_TEXT("Card Title", &(iui_text_t){
                                    .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY,
                                });
                                IUI_ICON(IUI_ICON_ZAP, &(iui_icon_spec_t){
                                    .size_rem = 0.9f, .fg_tok = IUI_TOK_ACCENT_FG,
                                });
                            }
                            IUI_TEXT("Linear-light SDF + cached vector tessellation + clip culling.", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                            });
                        }
                    }
                }
            }
        }
        iui_layout_solve(rctx, rwin);
        rp_nodes = iui_node_alive_count(rctx);

        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        /* Warm up vector tessellation & internal buffers */
        (void)iui_render_plan_compile(rctx, rwin, &plan, true);

        const uint32_t ITERS = 500u;
        double tr0 = now_ms();
        for (uint32_t it = 0u; it < ITERS; it++) {
            (void)iui_render_plan_compile(rctx, rwin, &plan, true);
        }
        double tr_ms = now_ms() - tr0;
        rp_us   = (tr_ms * 1000.0) / (double)ITERS;
        rp_cmds = plan.cmd_count;
        printf("9. Render plan compile (%u nodes):  %.2f us/frame (%u cmds)\n",
               rp_nodes, rp_us, rp_cmds);
        iui_render_plan_free(&plan);
        iui_ctx_destroy(rctx);
    }

    if (check_budgets) {
        int fails = 0;
        if (t_build >= 25.0) {
            fprintf(stderr, "BUDGET FAIL: 100k reserved mount %.2f ms >= 25.00 ms\n", t_build);
            fails++;
        }
        if (paint_passes_delta != 0u || st_paint.layout_node_visits != 0u || paint_ns >= 120.0) {
            fprintf(stderr, "BUDGET FAIL: paint-only update %.1f ns (passes=%llu, visits=%llu)\n",
                    paint_ns, (unsigned long long)paint_passes_delta,
                    (unsigned long long)st_paint.layout_node_visits);
            fails++;
        }
        if (st_inc.layout_node_visits > 8u || t_inc >= 2.0) {
            fprintf(stderr, "BUDGET FAIL: dirty-subtree solve %.2f ms (visits=%llu > 8)\n",
                    t_inc, (unsigned long long)st_inc.layout_node_visits);
            fails++;
        }
        if (virt_us >= 25.0) {
            fprintf(stderr, "BUDGET FAIL: 100k virtual scroll %.2f us/frame >= 25.00 us/frame\n", virt_us);
            fails++;
        }
        if (fails > 0) {
            fprintf(stderr, "TigerStyle Budgets: FAILED (%d violations)\n", fails);
            return 1;
        }
        printf("TigerStyle Budgets: PASS (mount=%.2fms<25ms, paint=%.1fns<120ns & 0 layout, "
               "subtree=%.2fms/%lluv<=8v, vscroll=%.2fus<25us)\n",
               t_build, paint_ns, t_inc, (unsigned long long)st_inc.layout_node_visits, virt_us);
    }

    return 0;
}
