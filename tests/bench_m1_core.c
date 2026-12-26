#include <igni/igni.h>
#ifndef IGNI_VERSION_TAG
#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING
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

/* Counting allocator wrapper to measure exact live RAM footprint per plain IG_NODE_BOX */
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
    ig_sig_t a;
    ig_sig_t b;
    ig_sig_t c;
    int32_t   sink;
} bench_diamond_t;

static int32_t bm_b(ig_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    return ig_sig_get_i32(ctx, d->a) * 3;
}

static int32_t bm_c(ig_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    return ig_sig_get_i32(ctx, d->a) + 7;
}

static void bm_eff(ig_ctx_t *ctx, void *ud) {
    bench_diamond_t *d = (bench_diamond_t *)ud;
    d->sink = ig_sig_get_i32(ctx, d->b) + ig_sig_get_i32(ctx, d->c);
}

static uint64_t bm_vkey(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx; }
static void bm_vmount(ig_ctx_t *ctx, ig_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)idx; (void)ud;
    ig_node_set_user_id(ctx, row, key);
    ig_node_t t = ig_node_create(ctx, IG_NODE_TEXT);
    ig_node_set_text(ctx, t, "Telemetry Row");
    ig_node_append(ctx, row, t);
}

static double mount_100k_tree(ig_ctx_t *ctx, ig_node_t root, bool use_reserve,
                              ig_node_t *out_sample_leaf) {
    const uint32_t SECTIONS = 100u;
    const uint32_t PER_SEC  = 1000u;
    ig_node_t sample_leaf  = IG_NODE_NULL;

    double t0 = now_ms();
    if (use_reserve) {
        (void)ig_nodes_reserve(ctx, SECTIONS * (PER_SEC + 1u) + 8u);
    }
    ig_layout_in_t sec_li = ig_layout_in_default();
    sec_li.dir = IG_DIR_ROW; sec_li.width = ig_px(1920.0f); sec_li.height = ig_px(10.0f);
    ig_layout_in_t leaf_li = ig_layout_in_default();
    leaf_li.width = ig_px(1.5f); leaf_li.height = ig_px(8.0f);

    for (uint32_t s = 0; s < SECTIONS; s++) {
        ig_node_t sec = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_set_layout(ctx, sec, &sec_li);
        ig_node_append(ctx, root, sec);
        for (uint32_t k = 0; k < PER_SEC; k++) {
            ig_node_t leaf = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_set_layout(ctx, leaf, &leaf_li);
            ig_node_append(ctx, sec, leaf);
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

    printf("=== Igni " IGNI_VERSION_TAG " Core Benchmark (100,000 Nodes & Fine-Grained Signals) ===\n");

    /* Brief CPU P-state warmup (~35 ms) so standalone runs from an idle shell measure
     * steady-state core instructions rather than governor C-state wakeup ramp. */
    {
        volatile uint64_t spin = 1u;
        double tw0 = now_ms();
        while (now_ms() - tw0 < 35.0) {
            for (uint32_t k = 0u; k < 65536u; k++) spin = spin * 6364136223846793005ULL + 1ULL;
        }
        (void)spin;
    }

    /* 1a. Dynamic un-reserved 100k-node mount (verifies geometric growth stays fast) */
    double t_dyn = 0.0;
    {
        ig_ctx_t *dctx = ig_ctx_create();
        ig_win_t  dwin = ig_win_create(dctx, "Bench100kDyn", 1920.0f, 1080.0f, 1.0f);
        ig_node_t droot = ig_win_root(dctx, dwin);
        t_dyn = mount_100k_tree(dctx, droot, false, NULL);
        printf("1a. Mount 100,101 nodes (dynamic):   %.2f ms (%.0f nodes/ms)\n",
               t_dyn, (double)ig_node_alive_count(dctx) / (t_dyn > 0.001 ? t_dyn : 0.001));
        ig_layout_solve(dctx, dwin);
        ig_ctx_destroy(dctx);
    }

    /* 1b. Reserved 100,000-node balanced scene graph + exact allocator byte footprint */
    bench_mem_stats_t mem_st;
    memset(&mem_st, 0, sizeof(mem_st));
    ig_alloc_t count_alloc = { bench_realloc, bench_free, &mem_st };
    ig_ctx_t *ctx = ig_ctx_create_with_alloc(count_alloc);
    ig_win_t win  = ig_win_create(ctx, "Bench100k", 1920.0f, 1080.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t sample_leaf = IG_NODE_NULL;
    double t_build = mount_100k_tree(ctx, root, true, &sample_leaf);
    uint32_t alive_n = ig_node_alive_count(ctx);
    double bytes_per_node = alive_n > 0u ? ((double)mem_st.live_bytes / (double)alive_n) : 0.0;
    printf("1b. Mount 100,101 nodes (reserved):  %.2f ms (%.0f nodes/ms, %.1f B/node, %.2f MiB live)\n",
           t_build, (double)alive_n / (t_build > 0.001 ? t_build : 0.001),
           bytes_per_node, (double)mem_st.live_bytes / (1024.0 * 1024.0));

    /* 2. Initial full 100k layout solve */
    double t1 = now_ms();
    ig_layout_solve(ctx, win);
    double t_full = now_ms() - t1;
    ig_layout_stats_t st_full = ig_layout_stats(ctx);
    printf("2. Full 100k layout solve:           %.2f ms (visits=%llu, passes=%llu)\n",
           t_full, (unsigned long long)st_full.layout_node_visits,
           (unsigned long long)st_full.layout_pass_count);

    /* 3. Paint-only signal updates (10,000 updates -> MUST be 0 layout passes & 0 visits!) */
    ig_sig_t color_sig = ig_sig_rgba(ctx, ig_rgba(0.2f, 0.4f, 0.8f, 1.0f));
    ig_bind_bg_color(ctx, sample_leaf, color_sig);
    uint64_t passes_before = ig_layout_stats(ctx).layout_pass_count;

    double t2 = now_ms();
    for (int i = 0; i < 10000; i++) {
        ig_sig_set_rgba(ctx, color_sig, ig_rgba((float)(i & 255) / 255.0f, 0.5f, 0.9f, 1.0f));
        ig_layout_solve(ctx, win);
    }
    double t_paint = now_ms() - t2;
    double paint_ns = (t_paint * 1e6) / 10000.0;
    ig_layout_stats_t st_paint = ig_layout_stats(ctx);
    uint64_t paint_passes_delta = st_paint.layout_pass_count - passes_before;
    printf("3. 10,000 paint-only updates (100k): %.2f ms (%.1f ns/update, layout_passes_delta=%llu, visits=%llu)\n",
           t_paint, paint_ns,
           (unsigned long long)paint_passes_delta,
           (unsigned long long)st_paint.layout_node_visits);
    if (paint_passes_delta != 0u || st_paint.layout_node_visits != 0u) {
        fprintf(stderr, "ERROR: paint-only signal update triggered layout work!\n");
        ig_ctx_destroy(ctx);
        return 1;
    }

    /* 4. Incremental dirty-subtree solve (mutate 1 leaf width in 100k tree) */
    ig_layout_in_t mod_li = ig_layout_in_default();
    mod_li.width = ig_px(2.0f); mod_li.height = ig_px(8.0f);
    ig_node_set_layout(ctx, sample_leaf, &mod_li);
    double t3 = now_ms();
    ig_layout_solve(ctx, win);
    double t_inc = now_ms() - t3;
    ig_layout_stats_t st_inc = ig_layout_stats(ctx);
    printf("4. Dirty-subtree solve (1/100k):     %.2f ms (visits=%llu, cache_hits=%llu)\n",
           t_inc, (unsigned long long)st_inc.layout_node_visits,
           (unsigned long long)st_inc.cache_hits);

    /* 5. Diamond fine-grained signal propagation (100,000 updates) */
    bench_diamond_t bd = { 0 };
    bd.a = ig_sig_i32(ctx, 0);
    bd.b = ig_memo_i32(ctx, bm_b, &bd);
    bd.c = ig_memo_i32(ctx, bm_c, &bd);
    ig_effect_create(ctx, bm_eff, &bd);

    double t4 = now_ms();
    for (int32_t i = 1; i <= 100000; i++) {
        ig_sig_set_i32(ctx, bd.a, i);
    }
    double t_sig = now_ms() - t4;
    printf("5. 100,000 diamond signal flushes:   %.2f ms (%.1f ns/flush, final=%d)\n",
           t_sig, (t_sig * 1e6) / 100000.0, bd.sink);

    /* 6. O(k) teardown of 100,000+ nodes */
    double t5 = now_ms();
    ig_node_clear_children(ctx, root);
    double t_free = now_ms() - t5;
    printf("6. O(k) teardown 100,100 nodes:      %.2f ms (remaining alive=%u)\n",
           t_free, ig_node_alive_count(ctx));

    /* 7. 100,000-row virtualized viewport scroll benchmark */
    ig_node_t scroller = ig_node_create(ctx, IG_NODE_BOX);
    ig_layout_in_t sli = ig_layout_in_default();
    sli.scroll_y = true; sli.clip_overflow = true;
    sli.width = ig_px(600.0f); sli.height = ig_px(560.0f);
    ig_node_set_layout(ctx, scroller, &sli);
    ig_node_append(ctx, root, scroller);

    ig_sig_t vcount = ig_sig_i32(ctx, 100000);
    ig_virtual_list_t *vl = ig_virtual_list_create(ctx, scroller, vcount, 2.0f, 3u, bm_vkey, bm_vmount, NULL);
    ig_layout_solve(ctx, win);

    double t6 = now_ms();
    for (int s = 0; s < 500; s++) {
        ig_node_set_scroll(ctx, scroller, 0.0f, (float)(s * 140));
        ig_virtual_list_sync(ctx, vl);
        ig_layout_solve(ctx, win);
    }
    double t_virt = now_ms() - t6;
    double virt_us = (t_virt * 1000.0) / 500.0;
    printf("7. 100k-row virtual scroll (500x):   %.2f ms (%.2f us/frame, mounted=%u rows)\n",
           t_virt, virt_us, ig_virtual_list_mounted_count(vl));

    ig_ctx_destroy(ctx);

    /* 8. Realistic Mixed Flex + Flex-Wrap + CSS Grid + Text Dashboard Benchmark */
    uint32_t mixed_nodes = 0u;
    double   t_mixed     = 0.0;
    uint64_t mixed_vis   = 0u;
    double   rp_us       = 0.0;
    uint32_t rp_nodes    = 0u;
    uint32_t rp_cmds     = 0u;
    {
        ig_ctx_t *mctx = ig_ctx_create();
        ig_win_t  mwin = ig_win_create(mctx, "MixedFlexGridBench", 1280.0f, 800.0f, 1.0f);
        ig_node_t mroot = ig_win_root(mctx, mwin);

        /* Outer CSS Grid: repeat(auto-fit, minmax(14rem, 1fr)) with 1,000 mixed Flex+Wrap+Text cards (~5,002 nodes) */
        const uint32_t CARDS = 1000u;
        (void)ig_nodes_reserve(mctx, CARDS * 5u + 16u);
        IG_MOUNT(mctx, mroot) {
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
                .gap  = ig_rem(0.75f),
            }) {
                for (uint32_t c = 0u; c < CARDS; c++) {
                    IG_BOX(&(ig_box_t){
                        .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                    .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f),
                        .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f,
                                    .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f,
                    }) {
                        IG_TEXT("Telemetry Node Metric", &(ig_text_t){
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .w = ig_pct(100.0f) }) {
                            IG_TEXT("Flex+Wrap", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            });
                            IG_TEXT("CSS Grid 1fr", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            });
                        }
                    }
                }
            }
        }
        mixed_nodes = ig_node_alive_count(mctx);
        double tm0 = now_ms();
        ig_layout_solve(mctx, mwin);
        t_mixed = now_ms() - tm0;
        mixed_vis = ig_layout_stats(mctx).layout_node_visits;
        printf("8. Mixed Flex+Grid+Text (%u nodes): %.2f ms (visits=%llu)\n",
               mixed_nodes, t_mixed, (unsigned long long)mixed_vis);
        ig_ctx_destroy(mctx);
    }

    /* 9. Render Plan Compile Benchmark (representative ~250-node dashboard scene, warm cache) */
    {
        ig_ctx_t *rctx = ig_ctx_create();
        ig_win_t  rwin = ig_win_create(rctx, "RenderPlanBench", 1280.0f, 760.0f, 1.0f);
        ig_node_t rroot = ig_win_root(rctx, rwin);

        IG_MOUNT(rctx, rroot) {
            IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_rem(1.0f) }) {
                IG_GRID(&(ig_grid_t){
                    .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                    .gap  = ig_rem(0.85f),
                }) {
                    for (uint32_t c = 0u; c < 48u; c++) {
                        IG_BOX(&(ig_box_t){
                            .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                        .pad = ig_pad_rem(0.85f), .w = ig_pct(100.0f),
                            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.6f,
                                        .elev = IG_ELEV_1, .inner_rim = 0.14f,
                        }) {
                            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                  .gap = ig_rem(0.4f), .w = ig_pct(100.0f) }) {
                                IG_TEXT("Card Title", &(ig_text_t){
                                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                });
                                IG_ICON(IG_ICON_ZAP, &(ig_icon_spec_t){
                                    .size_rem = 0.9f, .fg_tok = IG_TOK_ACCENT_FG,
                                });
                            }
                            IG_TEXT("Linear-light SDF + cached vector tessellation + clip culling.", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                            });
                        }
                    }
                }
            }
        }
        ig_layout_solve(rctx, rwin);
        rp_nodes = ig_node_alive_count(rctx);

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        /* Warm up vector tessellation & internal buffers */
        (void)ig_render_plan_compile(rctx, rwin, &plan, true);

        const uint32_t ITERS = 500u;
        double tr0 = now_ms();
        for (uint32_t it = 0u; it < ITERS; it++) {
            (void)ig_render_plan_compile(rctx, rwin, &plan, true);
        }
        double tr_ms = now_ms() - tr0;
        rp_us   = (tr_ms * 1000.0) / (double)ITERS;
        rp_cmds = plan.cmd_count;
        printf("9. Render plan compile (%u nodes):  %.2f us/frame (%u cmds)\n",
               rp_nodes, rp_us, rp_cmds);
        ig_render_plan_free(&plan);
        ig_ctx_destroy(rctx);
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
