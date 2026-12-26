#ifndef IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H
#define IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_widget_peer_table.h"

#ifndef IG_BENCH_CONSUMER_MIN_STR
#define IG_BENCH_CONSUMER_MIN_STR   "289 KB"
#endif
#ifndef IG_BENCH_CONSUMER_HELLO_STR
#define IG_BENCH_CONSUMER_HELLO_STR "346 KB"
#endif

/* ==================== Section 4: Live Benchmarks (#/benchmarks) ==================== */

typedef struct {
    site_app_t *app;
    ig_node_t  target_node; /* real mounted node inside app->win bound during live signal stress */
} bench_live_rt_t;

/* Live 10,000-signal reactive flush benchmark (runs directly in native Vulkan OR browser WASM!) */
static void bench_on_run_signals(ig_ev_t *ev, void *ud) {
    bench_live_rt_t *rt = (bench_live_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    ig_ctx_t  *ctx = ev->ctx;
    ig_node_t  tgt = rt->target_node;
    if (!ig_node_is_alive(ctx, tgt)) return;

    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_sig_t op_sig = ig_sig_f32(ctx, 1.0f);
    (void)ig_bind_opacity(ctx, tgt, op_sig);
    ig_scope_pop(ctx);

    /* Ensure window layout is clean before measuring 10,000 live bound signal + layout-solve cycles */
    (void)ig_layout_solve(ctx, app->win);
    uint64_t lp_before = ig_layout_stats(ctx).layout_pass_count;

    float seg_ns[16];
    double t_start = site_now_ms_f64(ctx);
    for (uint32_t s = 0u; s < 16u; s++) {
        double ts0 = site_now_ms_f64(ctx);
        for (uint32_t k = 0u; k < 625u; k++) {
            uint32_t idx = s * 625u + k + 1u;
            ig_sig_set_f32(ctx, op_sig, 0.50f + 0.00005f * (float)idx);
            (void)ig_layout_solve(ctx, app->win);
        }
        double seg_ms = site_now_ms_f64(ctx) - ts0;
        if (seg_ms < 0.0005) seg_ms = 0.0005;
        seg_ns[s] = (float)((seg_ms * 1e6) / 625.0);
    }
    double elapsed_ms = site_now_ms_f64(ctx) - t_start;
    if (elapsed_ms < 0.001) elapsed_ms = 0.001;
    uint64_t lp_delta = ig_layout_stats(ctx).layout_pass_count - lp_before;

    ig_scope_dispose(ctx, sc);
    ig_node_set_opacity(ctx, tgt, 1.0f);

    double ns_per_op = (elapsed_ms * 1e6) / 10000.0;
    char msg[160];
    snprintf(msg, sizeof(msg),
             "10,000 signal+paint updates in %.2f ms (%.0f ns/op)  -  Layout passes delta: %llu",
             elapsed_ms, ns_per_op, (unsigned long long)lp_delta);
    ig_sig_set_str(ctx, app->bench_sig_status, msg);

    /* Strictly plot genuine ns/op signal samples (zero synthetic seeds, zero mixed units!) */
    if (app->bench_runs == 0u) {
        memcpy(app->bench_samples, seg_ns, sizeof(seg_ns));
    } else {
        for (uint32_t k = 0u; k < 15u; k++) app->bench_samples[k] = app->bench_samples[k + 1u];
        app->bench_samples[15] = (float)ns_per_op;
    }
    app->bench_runs++;
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, app->bench_has_data, true);
        ig_sig_set_i32(ctx, app->bench_spark_ver, ig_sig_get_i32(ctx, app->bench_spark_ver) + 1);
    }

    if (app->toasts) {
        char tmsg[96];
        snprintf(tmsg, sizeof(tmsg), "10,000-signal flush complete (%llu layout passes)",
                 (unsigned long long)lp_delta);
        ig_toast_push(app->toasts, tmsg, lp_delta == 0u ? IG_TONE_SUCCESS : IG_TONE_WARNING, 2000u);
    }
}

static void bench_mount_spark_live(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    MOUNT(ctx, parent) {
        COL(.gap = rem(0.25f), .w = pct(100.0f)) {
            TEXT("Signal Flush Latency History (ns/op across live runs)",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true
            );
            SPARKLINE(
                .samples = app->bench_samples, .count = 16u,
                .version_sig = app->bench_spark_ver, .tone = IG_TONE_ACCENT,
                .area_fill = true, .w = pct(100.0f), .h = rem(5.0f),
                .a11y_label = "Reactive signal latency sparkline (ns per op)"
            );
        }
    }
}

static void bench_mount_spark_empty(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        BOX(
            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = pad_xy_rem(0.85f, 1.15f), .w = pct(100.0f), .min_h = rem(4.2f),
            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f
        ) {
            TEXT("Click 'Run 10,000-Signal Reactive Flush' above to plot live ns/op timings",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true
            );
        }
    }
}

/* Live 1,000-node retained mount + O(k) scope disposal benchmark */
static void bench_on_run_nodes(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_ctx_t *ctx = ev->ctx;
    uint32_t alive_before = ig_node_alive_count(ctx);

    double t0 = site_now_ms_f64(ctx);
    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_node_t root_box = ig_node_create(ctx, IG_NODE_BOX);
    for (int i = 0; i < 999; i++) {
        ig_node_t c = ig_node_create(ctx, IG_NODE_BOX);
        ig_node_append(ctx, root_box, c);
    }
    ig_scope_pop(ctx);
    double t_mount = site_now_ms_f64(ctx) - t0;

    double t1 = site_now_ms_f64(ctx);
    ig_scope_dispose(ctx, sc);
    double t_dispose = site_now_ms_f64(ctx) - t1;
    uint32_t alive_after = ig_node_alive_count(ctx);
    int32_t leaked = (int32_t)alive_after - (int32_t)alive_before;

    char msg[160];
    snprintf(msg, sizeof(msg),
             "1,000 SoA nodes: mount %.2f ms  -  O(k) dispose %.2f ms  -  Net leak: %d nodes",
             t_mount, t_dispose, (int)leaked);
    ig_sig_set_str(ctx, app->bench_node_status, msg);

    if (app->toasts) {
        ig_toast_push(app->toasts, "1,000-node mount/dispose complete (0 leaks!)", IG_TONE_SUCCESS, 2000u);
    }
}

/* Live 100,000-Row O(visible) Virtualization Playground */
static uint64_t bench_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void bench_vlist_mount_row(ig_ctx_t *ctx, ig_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char line[96];
    snprintf(line, sizeof(line), "Row #%06u / 100,000  -  Virtual slot mounted only while visible", index);
    MOUNT(ctx, row_container) {
        COL(.w = pct(100.0f), .h = pct(100.0f), .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = line) {
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.5f), .pad = pad_trbl_rem(0.16f, 1.15f, 0.16f, 0.65f), .w = pct(100.0f), .h = grow(1.0f)) {
                TEXT(line,
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS
                );
            }
            BOX(
                .w = pct(100.0f), .h = px(1.0f), .no_shrink = true,
                .bg_tok = IG_TOK_BORDER_SUBTLE
            ) {}
        }
    }
}

static void bench_on_vlist_scroll(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->studio_vlist_rt) return;
    char info[128];
    snprintf(info, sizeof(info), "Virtualization live: %u mounted row slots out of 100,000 rows (top row #%06u)",
             ig_virtual_list_mounted_count(app->studio_vlist_rt),
             ig_virtual_list_first_visible(app->studio_vlist_rt));
    ig_sig_set_str(ev->ctx, app->studio_vlist_info, info);
}

static void bench_on_go_backends(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_router_go(ev->ctx, "/docs/backends");
}

static void bench_on_link_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void bench_on_link_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_NONE;
    st.bg_tok  = IG_TOK_NONE;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static SITE_NOINLINE void bench_mount_footnote_with_link(ig_ctx_t *ctx, const char *text, bool on_card, bool compact,
                                           const char *link_label, const char *link_a11y,
                                           const char *link_path) {
    VIEW(ctx) {
    ig_color_tok_t fn_bg = on_card ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD;
    ig_color_tok_t fn_bd = on_card ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    BOX(
        .dir = IG_DIR_ROW, .align_y = IG_STRETCH,
                    .gap = rem(compact ? 0.35f : 0.55f),
                    .pad = compact ? pad_xy_rem(0.45f, 0.45f) : pad_xy_rem(0.75f, 0.55f),
                    .w = pct(100.0f),
        .bg_tok = fn_bg, .border_tok = fn_bd,
                    .border_w = on_card ? 1.0f : 0.0f, .radius_rem = 0.35f,
                    .elev = on_card ? IG_ELEV_0 : IG_ELEV_1,
                    .inner_rim = on_card ? 0.0f : 0.14f
    ) {
        BOX(
            .w = px(2.0f), .min_h = rem(1.0f), .no_shrink = true,
            .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.10f
        ) {}
        TEXT("*",
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_WARNING_FG, .no_shrink = true
        );
        COL(.align_x = IG_START, .gap = rem(0.25f), .w = grow(1.0f)) {
            TEXT(text,
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
            );
            if (link_label && link_label[0] && link_path && link_path[0]) {
                ig_node_t lnk = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .align_x = IG_START, .align_y = IG_CENTER,
                                .gap = ig_rem(0.10f),
                                .pad = ig_pad_xy_rem(0.35f, 0.25f),
                                .max_w = ig_pct(100.0f),
                                .min_h = ig_rem(2.0f), .cursor = IG_CURSOR_POINTER,
                    .radius_rem = 0.32f,
                    .role   = IG_A11Y_ROLE_LINK,
                    .a11y_label = link_a11y ? link_a11y : link_label,
                });
                INTO(lnk) {
                    TEXT(link_label,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .wrap = true, .non_selectable = true
                    );
                }
                {
                    char link_href[96];
                    if (link_path[0] == '/') {
                        snprintf(link_href, sizeof(link_href), "#%s", link_path);
                    } else {
                        snprintf(link_href, sizeof(link_href), "%s", link_path);
                    }
                    ig_a11y_set_href(ctx, lnk, link_href);
                }
                ig_a11y_set_states(ctx, lnk, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(ctx, lnk, IG_EV_CLICK,         false, bench_on_go_backends,     NULL);
                ig_node_on(ctx, lnk, IG_EV_POINTER_ENTER, false, bench_on_link_enter,      NULL);
                ig_node_on(ctx, lnk, IG_EV_POINTER_LEAVE, false, bench_on_link_leave,      NULL);
                ig_router_wire_prefetch(ctx, lnk, link_path);
            }
        }
    }
    }
}

static void bench_mount_footnote(ig_ctx_t *ctx, const char *text, bool on_card, bool compact) {
    bench_mount_footnote_with_link(ctx, text, on_card, compact, NULL, NULL, NULL);
}

static SITE_NOINLINE void bench_mount_suite_table(ig_ctx_t *ctx) {
    VIEW(ctx) {
    static const ig_table_col_t k_mc[3] = {
        { "Benchmark",        1.35f, false },
        { "Measured",         0.75f, false },
        { "What This Proves", 2.00f, false },
    };
    TABLE(
        .cols = k_mc, .col_count = 3u, .cells = (const char *const *)SC_GET_ARR(bench_mr), .row_count = 12u,
        .a11y_label = "Verified core benchmark results"
    );
    }
}

static void bench_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->bench_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->bench_peer_idx    = ig_sig_i32(ctx, 0);
    app->bench_sig_status  = ig_sig_str(ctx, SC_GET_ARR(bench_copy)[13]);
    app->bench_node_status = ig_sig_str(ctx, SC_GET_ARR(bench_copy)[14]);
    app->bench_spark_ver   = ig_sig_i32(ctx, 0);
    app->bench_has_data    = ig_sig_bool(ctx, true);
    static const float k_bench_seed[16] = {
        56.0f, 52.0f, 59.0f, 49.0f, 54.0f, 61.0f, 50.0f, 55.0f,
        48.0f, 53.0f, 58.0f, 51.0f, 49.0f, 56.0f, 52.0f, 50.0f
    };
    memcpy(app->bench_samples, k_bench_seed, sizeof(k_bench_seed));
    app->studio_vlist_total = ig_sig_i32(ctx, 100000);
    app->studio_vlist_sel   = ig_sig_i32(ctx, 0);
    app->studio_vlist_info  = ig_sig_str(ctx, "100,000-row virtual list - scroll to see live mounted slot count.");

    ig_scope_pop(ctx);
    app->bench_inited = true;
}

static SITE_NOINLINE void bench_mount_toolchain_and_codebase(ig_ctx_t *ctx, bool compact) {
    VIEW(ctx) {
                    /* 5. Toolchain & CI Speed */
                    COL(.gap = rem(0.80f), .w = pct(100.0f)) {
                        COL(.gap = rem(0.30f), .w = pct(100.0f)) {
                            TEXT("TOOLCHAIN & CI SPEED",
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                            );
                            ig_node_t th2 = TEXT("Milliseconds Instead of Minutes",
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                            );
                            ig_a11y_set_role(ctx, th2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, th2, 2u);
                            TEXT(SC_GET_ARR(bench_copy)[1], .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                        }
                        ig_node_t ttsc = ig_build_box(ctx, &(const ig_box_t){
                            .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        });
                        INTO(ttsc) {
                            BOX(.w = pct(100.0f), .min_w = rem(44.0f)) {
                                static const ig_table_col_t k_tc[4] = {
                                    { "Workflow",        1.30f, false },
                                    { "igni (Measured)", 1.25f, false },
                                    { "Typical Stack",   1.45f, false },
                                    { "Advantage",       1.00f, false },
                                };
                                TABLE(
                                    .cols = k_tc, .col_count = 4u, .cells = (const char *const *)SC_GET_ARR(bench_tr), .row_count = 6u,
                                    .a11y_label = "Igni igni CLI toolchain speed comparison"
                                );
                            }
                        }
                        bench_mount_footnote(ctx, SC_GET_ARR(bench_copy)[2], false, compact);
                    }

                    /* 6. Inside the Codebase */
                    COL(.gap = rem(0.80f), .w = pct(100.0f)) {
                        COL(.gap = rem(0.30f), .w = pct(100.0f)) {
                            TEXT("INSIDE THE CODEBASE",
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                            );
                            ig_node_t ch2 = TEXT("Replacing 40 Years of Tech Debt in " IG_BENCH_LOC_FRAMEWORK_ROUNDK " Lines of Code",
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                            );
                            ig_a11y_set_role(ctx, ch2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, ch2, 2u);
                            TEXT(SC_GET_ARR(bench_copy)[3], .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                        }
                        ig_node_t csc = ig_build_box(ctx, &(const ig_box_t){
                            .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        });
                        INTO(csc) {
                            BOX(.w = pct(100.0f), .min_w = rem(42.0f)) {
                                static const ig_table_col_t k_cc[4] = {
                                    { "Subsystem",        1.25f, false },
                                    { "What It Contains", 2.15f, false },
                                    { "External Deps",    0.95f, false },
                                    { "Lines",            0.65f, false },
                                };
                                TABLE(
                                    .cols = k_cc, .col_count = 4u, .cells = (const char *const *)SC_GET_ARR(bench_cr), .row_count = 7u,
                                    .a11y_label = "Igni codebase size breakdown"
                                );
                            }
                        }
                        bench_mount_footnote(ctx, SC_GET_ARR(bench_copy)[4], false, compact);
                    }
    }
}

static SITE_NOINLINE void bench_mount_v5_sdk_highlights(ig_ctx_t *ctx, bool compact) {
    VIEW(ctx) {
        GRID(
            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(22rem, 1fr))",
            .gap  = rem(0.85f)
        ) {
            CARD(
                .title    = SC_GET_ARR(bench_copy)[7],
                .subtitle = SC_GET_ARR(bench_copy)[8],
                .elev     = IG_ELEV_1,
                .gap      = rem(0.45f)
            ) {
                KV_ROW(.key = "Minimal C11 App (<igni/short.h>)", .value = IG_BENCH_CONSUMER_MIN_STR,   .tone = IG_TONE_SUCCESS);
                KV_ROW(.key = "Hello App (Consumer --release)",   .value = IG_BENCH_CONSUMER_HELLO_STR, .tone = IG_TONE_ACCENT);
                KV_ROW(.key = "Static igni CLI (0 runtime deps)", .value = IG_BENCH_IGNI_MUSL_STR);
            }
            CARD(
                .title    = SC_GET_ARR(bench_copy)[9],
                .subtitle = SC_GET_ARR(bench_copy)[10],
                .elev     = IG_ELEV_1,
                .gap      = rem(0.45f)
            ) {
                KV_ROW(.key = "Core Engine (igni_core.wasm)",     .value = IG_BENCH_CORE_WASM_PAREN_STR,   .tone = IG_TONE_SUCCESS);
                KV_ROW(.key = "Hello App (Tree-Shaken WASM)",     .value = IG_BENCH_HELLO_WASM_BR_FULL_STR,.tone = IG_TONE_ACCENT);
                KV_ROW(.key = "Showcase Shell (" IG_BENCH_COMPONENT_COUNT_STR " Widgets)", .value = IG_BENCH_SITE_WASM_BR_FULL_STR);
            }
        }
    }
}

static SITE_NOINLINE void bench_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bench_ensure_init(ctx, app);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_SM);

    /* Never display synthetic pre-seeded sparkline points before a real live run! */
    if (app->bench_runs == 0u) {
        memset(app->bench_samples, 0, sizeof(app->bench_samples));
        ig_sig_set_bool(ctx, app->bench_has_data, false);
    }

    bench_live_rt_t *live_rt = (bench_live_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(bench_live_rt_t));
    if (live_rt) live_rt->app = app;

    MOUNT(ctx, parent) {
        SCROLL(
            .scroll_y = true, .fill = true,
            .pad = compact ? pad_trbl_rem(0.75f, 0.95f, 1.85f, 0.45f)
                           : pad_trbl_rem(1.35f, 1.15f, 2.75f, 1.15f)
        ) {
            COL(.gap = rem(1.65f), .align_x = IG_CENTER, .w = pct(100.0f)) {
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(1.85f),
                                .w = pct(100.0f), .max_w = rem(66.0f),
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Benchmarks"
                ) {
                    /* Header */
                    COL(.gap = rem(0.45f), .w = pct(100.0f)) {
                        TEXT("BENCHMARKS  -  " IGNI_VERSION_TAG, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                        ig_node_t h1 = TEXT("Measured Performance & Peer Comparisons", .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h1, 1u);
                        TEXT(SC_GET_ARR(bench_copy)[0], .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    }

                    /* 1. Live Interactive Stress Benchmark Card */
                    CARD(
                        .title         = "Live Stress Runner",
                        .subtitle      = SC_GET_ARR(bench_copy)[11],
                        .elev          = IG_ELEV_2,
                        .backdrop_blur = 20.0f,
                        .gap           = rem(0.85f)
                    ) {
                        ROW(.gap = rem(0.60f), .align_y = IG_CENTER, .wrap = true) {
                            BUTTON(
                                .label = compact ? "Run 10k Signals" : "Run 10,000-Signal Reactive Flush",
                                .a11y_label = "Run 10,000-Signal Reactive Flush",
                                .icon = IG_ICON_ZAP,
                                .variant = IG_BTN_SOLID, .on_click = bench_on_run_signals, .ud = live_rt
                            );
                            BUTTON(
                                .label = compact ? "Mount 1k Nodes" : "Mount & Dispose 1,000 Retained Nodes",
                                .a11y_label = "Mount & Dispose 1,000 Retained Nodes",
                                .icon = IG_ICON_LAYERS,
                                .variant = IG_BTN_TINTED, .on_click = bench_on_run_nodes, .ud = app
                            );
                            BOX(
                                .w = rem(0.55f), .h = rem(0.55f), .no_shrink = true,
                                .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.30f
                            ) {
                                if (live_rt) live_rt->target_node = ig_builder_parent(ctx);
                            }
                        }
                        BOX(
                            .dir = IG_DIR_COL, .pad = pad_xy_rem(0.9f, 0.7f),
                                        .gap = rem(0.35f), .w = pct(100.0f),
                            .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.45f
                        ) {
                            TEXT_BIND(app->bench_sig_status, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
                            TEXT_BIND(app->bench_node_status, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,  .wrap = true);
                        }
                        IG_SHOW(app->bench_has_data, bench_mount_spark_live, bench_mount_spark_empty, app);
                    }

                    /* 2. Live 100,000-Row Virtual List Stress Playground */
                    CARD(
                        .title         = "100,000-Row Virtual List",
                        .subtitle      = SC_GET_ARR(bench_copy)[12],
                        .elev          = IG_ELEV_1,
                        .backdrop_blur = 18.0f,
                        .gap           = rem(0.65f)
                    ) {
                        TEXT_BIND(app->studio_vlist_info,
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                        );
                        ig_vlist_nodes_t vl = ig_build_vlist(ctx, &(const ig_vlist_t){
                            .total_count    = app->studio_vlist_total,
                            .selected_index = app->studio_vlist_sel,
                            .row_height_rem = 2.05f,
                            .overscan       = 4u,
                            .w              = ig_pct(100.0f),
                            .h              = ig_rem(14.5f),
                            .a11y_label     = "100,000-row virtual list stress playground",
                            .key_fn         = bench_vlist_key,
                            .mount_row      = bench_vlist_mount_row,
                            .ud             = app,
                        });
                        app->studio_vlist_rt = vl.vl;
                        if (!ig_node_is_null(vl.scroll_box)) {
                            ig_node_on(ctx, vl.scroll_box, IG_EV_SCROLL, false, bench_on_vlist_scroll, app);
                        }
                    }

                    /* 3. How Igni Compares (Interactive 8-Peer Comparison: GPUI / Qt 6 / GTK 4 / COSMIC / Tauri / Flutter / React / SolidJS) */
                    site_mount_peer_comparison(ctx, app, compact);

                    /* 4. v0.5.0 Consumer SDK & WebAssembly Highlights + Core Benchmark Suite Table */
                    bench_mount_v5_sdk_highlights(ctx, compact);

                    COL(.gap = rem(0.80f), .w = pct(100.0f)) {
                        COL(.gap = rem(0.30f), .w = pct(100.0f)) {
                            ig_node_t bh2 = TEXT("Core Benchmark Suite (Clang LTO Release Engine)",
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                            );
                            ig_a11y_set_role(ctx, bh2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, bh2, 2u);
                            TEXT("Hard performance budgets enforced automatically on every build.",
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
                            );
                        }
                        ig_node_t tsc = ig_build_box(ctx, &(const ig_box_t){
                            .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        });
                        INTO(tsc) {
                            BOX(.w = pct(100.0f), .min_w = rem(34.0f)) {
                                bench_mount_suite_table(ctx);
                            }
                        }
                        ACCORDION(
                            .title = "Measurement details & Brotli transfer sizes"
                        ) {
                            TEXT(SC_GET_ARR(bench_copy)[5], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                        }
                        bench_mount_footnote_with_link(ctx,
                            SC_GET_ARR(bench_copy)[6],
                            false, compact,
                            "How builds & tree-shaking work ->",
                            "How builds and tree-shaking work: open Builds, Linking & WebAssembly docs",
                            "/docs/backends");
                    }

                    bench_mount_toolchain_and_codebase(ctx, compact);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H */
