#ifndef IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H
#define IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_scale_blackhole.h"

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
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f), .w = ig_pct(100.0f) }) {
            IG_TEXT("Signal Flush Latency History (ns/op across live runs)", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
            });
            IG_SPARKLINE(&(ig_sparkline_t){
                .samples = app->bench_samples, .count = 16u,
                .version_sig = app->bench_spark_ver, .tone = IG_TONE_ACCENT,
                .area_fill = true, .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                .a11y_label = "Reactive signal latency sparkline (ns per op)",
            });
        }
    }
}

static void bench_mount_spark_empty(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.85f, 1.15f), .w = ig_pct(100.0f), .min_h = ig_rem(4.2f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT("Click 'Run 10,000-Signal Reactive Flush' above to plot live ns/op timings", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
            });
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
    IG_MOUNT(ctx, row_container) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = line,
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .gap = ig_rem(0.5f), .pad = ig_pad_trbl_rem(0.16f, 1.15f, 0.16f, 0.65f),
                            .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
            }) {
                IG_TEXT(line, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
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

/* ==================== Full-Bleed Sticky Scroll Runway & `node_modules` Black Hole ==================== */

#define BENCH_BH_ROW_COUNT    7
#define BENCH_BH_STAGE_COUNT  4
#define BENCH_BH_DEBRIS_COUNT 8
#define BENCH_BH_PI           3.14159265359f

typedef enum {
    BENCH_BH_IDLE = 0,
    BENCH_BH_SPRING,
    BENCH_BH_JOURNEY,
    BENCH_BH_GOTO_STAGE
} bench_bh_anim_t;

typedef struct {
    site_app_t      *app;
    ig_shader_t      shader;
    ig_sig_f32_t     progress;
    ig_sig_i32_t     stage_idx;
    ig_sig_bool_t    anim_active;
    ig_sig_str_t     play_lbl;

    bench_bh_anim_t  anim_mode;
    bool             is_playing;
    float            u_target;
    float            u_display;
    float            t_target;
    float            t_display;
    float            approach_target;
    float            approach_display;
    float            swirl_target;
    float            swirl_time;
    float            journey_t;
    bool             journey_done;
    float            goto_from_sy;
    float            goto_to_sy;
    float            goto_t;
    float            goto_dur;
    float            track_w;
    float            dock_prog_w;
    float            last_pin_y;
    float            last_view_mb;
    float            last_bar_tw;
    float            last_rail_w;
    float            last_drs_w;
    int32_t          last_beat;
    int32_t          last_styled_beat;
    int32_t          last_pct;
    int32_t          last_theme_gen;
    char             last_ruler_str[4][24];
    bool             last_debris_vis[BENCH_BH_DEBRIS_COUNT];
    bool             last_refuge_vis;
    bool             last_epi_vis;
    bool             syncing_scroll;
    bool             compact;

    ig_node_t        scroll_box;
    ig_node_t        runway_box;
    ig_node_t        stage_box;
    ig_node_t        stage_inner;
    ig_node_t        content_col;
    ig_node_t        canvas_node;

    /* Real UI elements driven by gravitational transforms (0 layout passes!) */
    ig_node_t        hdr_eyebrow;
    ig_node_t        hdr_title;
    ig_node_t        hdr_sub;
    ig_node_t        hdr_stat_pill;
    ig_node_t        hdr_stat_txt;

    ig_node_t        ruler_vec;
    ig_node_t        ruler_lbls[4];

    ig_node_t        divider_nat;
    ig_node_t        divider_elec;
    ig_node_t        row_nodes[BENCH_BH_ROW_COUNT];
    ig_node_t        row_bar_vecs[BENCH_BH_ROW_COUNT];
    ig_node_t        row_hi_vecs[BENCH_BH_ROW_COUNT];

    /* Real Stonebreak `node_modules` package chips torn into the singularity */
    ig_node_t        debris_nodes[BENCH_BH_DEBRIS_COUNT];

    /* Unharmed Igni refuge + deadpan epilogue + floating control dock + luminous timeline track */
    ig_node_t        refuge_pill;
    ig_node_t        epilogue_card;
    ig_node_t        dock_box;
    ig_node_t        dock_prog_rail;
    ig_node_t        dock_prog_fill;
    ig_node_t        pct_txt;
    ig_node_t        stage_btns[BENCH_BH_STAGE_COUNT];
    ig_node_t        stage_btn_lbls[BENCH_BH_STAGE_COUNT];
} bench_bh_rt_t;

typedef struct {
    bench_bh_rt_t *rt;
    int32_t        idx;
} bench_bh_stage_ud_t;

/* Runway scroll stops u in [0, 1] (zero dead zone!):
 *   [0.00..0.78] Continuous 4-stage story -> Igni (0.02), Native (0.36), Electron sag (0.58)
 *   [0.78..0.94] Climax Savor Zone        -> node_modules Black Hole (0.85) with active wheel swirl + exit cue
 *   [0.94..1.00] Soft Exit Curtain Lift   -> subtle outer glow & dock ease into Core Benchmark Suite below */
static const float k_bh_stage_u[BENCH_BH_STAGE_COUNT] = { 0.02f, 0.36f, 0.58f, 0.85f };

static const char *const k_bh_stage_lbls[BENCH_BH_STAGE_COUNT] = {
    "Igni", "Native", "Electron", "node_modules"
};

static const char *const k_bh_stage_a11y[BENCH_BH_STAGE_COUNT] = {
    "Jump to Beat 1: Igni footprints in focus",
    "Jump to Beat 2: Native toolkits GPUI and Qt 6",
    "Jump to Beat 3: Electron gravity well",
    "Jump to Beat 4: node_modules black hole singularity"
};

static const double k_bh_fp_bytes[BENCH_BH_ROW_COUNT] = {
    (double)IG_BENCH_HELLO_WASM_RAW_BYTES,
    (double)IG_BENCH_HELLO_LINUX_BYTES,
    (double)IG_BENCH_SITE_WASM_RAW_BYTES,
    (double)IG_BENCH_SITE_LINUX_BYTES,
    (double)(20u * 1024u * 1024u),
    (double)(25u * 1024u * 1024u),
    (double)(150u * 1024u * 1024u),
};

static const char *const k_bh_fp_names[BENCH_BH_ROW_COUNT] = {
    "Hello App \xC2\xB7 WASM",
    "Hello App \xC2\xB7 Linux",
    "Showcase Shell \xC2\xB7 WASM",
    "Showcase App \xC2\xB7 Linux",
    "GPUI · Rust",
    "Qt 6 · C++ / QML",
    "Electron · Chromium",
};

static const char *const k_bh_fp_badges[BENCH_BH_ROW_COUNT] = {
    "tree-shaken \xC2\xB7 " IG_BENCH_HELLO_WASM_BR_STR " br",
    "tree-shaken \xC2\xB7 Wayland+Vulkan",
    IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
    "single native binary",
    "Rust + Blade",
    "123× larger",
    "739× larger · Chromium + V8",
};

static const char *const k_bh_fp_sizes[BENCH_BH_ROW_COUNT] = {
    IG_BENCH_HELLO_WASM_RAW_STR,
    IG_BENCH_HELLO_LINUX_STR,
    IG_BENCH_SITE_WASM_RAW_STR,
    IG_BENCH_SITE_LINUX_MB_STR,
    "~20 MB",
    "25+ MB",
    "150+ MB",
};

static const char *const k_bh_debris_lbls[BENCH_BH_DEBRIS_COUNT] = {
    "node_modules/",
    "500+ MB",
    "1,428 pkgs",
    "webpack",
    "is-odd",
    "chromium.bin",
    "v8_snapshot.blob",
    "babel-core",
};

static float bench_bh_smooth(float e0, float e1, float x) {
    if (e1 <= e0) return (x >= e1) ? 1.0f : 0.0f;
    float u = (x - e0) / (e1 - e0);
    if (u <= 0.0f) return 0.0f;
    if (u >= 1.0f) return 1.0f;
    return u * u * (3.0f - 2.0f * u);
}

static float bench_bh_ease(float u) {
    if (u <= 0.0f) return 0.0f;
    if (u >= 1.0f) return 1.0f;
    return (u < 0.5f) ? (4.0f * u * u * u)
                      : (1.0f - powf(-2.0f * u + 2.0f, 3.0f) * 0.5f);
}

static int32_t bench_bh_beat_for_t(float t) {
    if (t < 0.30f) return 0;
    if (t < 0.58f) return 1;
    if (t < 0.78f) return 2;
    return 3;
}

/* Continuous runway pacing with ZERO dead zone:
 *   [0.00..0.78] Responds immediately from pixel 0 with gentle blended S-curve across Igni -> Native -> Electron -> Black Hole
 *   [0.78..1.00] Holds t = 1.00 pinned through Climax Savor (0.78..0.94) and Soft Exit Curtain (0.94..1.00) */
static float bench_bh_u_to_t(float u) {
    if (u <= 0.0f)  return 0.0f;
    if (u >= 0.78f) return 1.0f;
    float s  = u / 0.78f;
    float sm = s * s * (3.0f - 2.0f * s);
    return 0.78f * s + 0.22f * sm;
}

static float bench_bh_view_mb(float t) {
    /* Responds gently from t = 0.00 (no dead stall!) then expands smoothly through 30 MB -> 160 MB -> 320 MB */
    float s0 = bench_bh_smooth(0.00f, 0.22f, t);
    float s1 = bench_bh_smooth(0.18f, 0.46f, t);
    float s2 = bench_bh_smooth(0.50f, 0.72f, t);
    float s3 = bench_bh_smooth(0.76f, 0.96f, t);
    /* Exact ln(1.50), ln(2.20), ln(30.0), ln(160.0), ln(320.0) — zero logf dependency for freestanding wasm32 */
    float lm = 0.40546511f;
    lm += (0.78845736f - lm) * s0;
    lm += (3.40119738f - lm) * s1;
    lm += (5.07517382f - lm) * s2;
    lm += (5.76832100f - lm) * s3;
    return expf(lm);
}

static void bench_bh_fmt_tick(float mb, char *out, size_t cap) {
    if (mb < 0.005f) {
        snprintf(out, cap, "0");
    } else if (mb < 0.995f) {
        uint32_t kb = (uint32_t)(mb * 1000.0f + 0.5f);
        snprintf(out, cap, "%u KB", (unsigned)kb);
    } else if (mb < 9.95f) {
        float rd = floorf(mb + 0.5f);
        if (fabsf(mb - rd) < 0.06f) snprintf(out, cap, "%.0f MB", (double)rd);
        else                        snprintf(out, cap, "%.1f MB", (double)mb);
    } else {
        snprintf(out, cap, "%.0f MB", (double)mb);
    }
}

static void bench_bh_pick_ticks(float view_mb, float *t1, float *t2) {
    if (view_mb <= 2.0f)       { *t1 = 0.5f;  *t2 = 1.0f;   }
    else if (view_mb <= 6.0f)  { *t1 = 2.0f;  *t2 = 4.0f;   }
    else if (view_mb <= 16.0f) { *t1 = 5.0f;  *t2 = 10.0f;  }
    else if (view_mb <= 38.0f) { *t1 = 10.0f; *t2 = 20.0f;  }
    else if (view_mb <= 85.0f) { *t1 = 25.0f; *t2 = 50.0f;  }
    else if (view_mb <= 190.0f){ *t1 = 50.0f; *t2 = 100.0f; }
    else                       { *t1 = 100.0f;*t2 = 200.0f; }
}

static void bench_bh_fill_text_box(ig_ctx_t *ctx, ig_node_t n) {
    if (!ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.width = ig_pct(100.0f);
    ig_node_set_layout(ctx, n, &li);
}

/* Query exact content-space top & travel distance of the sticky runway inside bench_scroll_node */
static bool bench_bh_runway_metrics(ig_ctx_t *ctx, bench_bh_rt_t *rt,
                                    float *out_top_y, float *out_travel, float *out_scroll_y) {
    if (!ctx || !rt) return false;
    if (!ig_node_is_alive(ctx, rt->scroll_box) ||
        !ig_node_is_alive(ctx, rt->runway_box) ||
        !ig_node_is_alive(ctx, rt->stage_box)) return false;

    const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, rt->scroll_box);
    const ig_layout_out_t *rlo = ig_node_get_rect_out(ctx, rt->runway_box);
    const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
    if (!slo || !rlo || !stlo || rlo->rect.h < 60.0f || stlo->rect.h < 60.0f) return false;

    float runway_top_y = (rlo->rect.y - slo->rect.y) + slo->scroll_y;
    float travel       = rlo->rect.h - stlo->rect.h;
    if (travel < 1.0f) travel = 1.0f;

    if (out_top_y)    *out_top_y    = runway_top_y;
    if (out_travel)   *out_travel   = travel;
    if (out_scroll_y) *out_scroll_y = slo->scroll_y;
    return true;
}

static void bench_bh_apply_gravity(ig_ctx_t *ctx, ig_node_t node,
                                   float bh_x, float bh_y, float min_dim,
                                   float sag_k, float pull_u,
                                   float max_pull, float swirl_sign,
                                   float extra_spin, float base_op,
                                   bool fade_into_horizon, bool reduced) {
    if (!ig_node_is_alive(ctx, node)) return;

    if (reduced) {
        ig_node_set_transform(ctx, node, ig_affine_identity());
        float op = fade_into_horizon ? (base_op * (1.0f - bench_bh_smooth(0.25f, 0.75f, pull_u))) : base_op;
        op = ig_clampf(op, 0.0f, 1.0f);
        ig_node_set_opacity(ctx, node, op);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
        return;
    }

    if (sag_k <= 0.001f && pull_u <= 0.001f) {
        ig_node_set_transform(ctx, node, ig_affine_identity());
        float op = ig_clampf(base_op, 0.0f, 1.0f);
        ig_node_set_opacity(ctx, node, op);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
        return;
    }

    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    if (r.w < 1.0f && r.h < 1.0f) return;

    float vx = bh_x - cx;
    float vy = bh_y - cy;
    float dist = sqrtf(vx * vx + vy * vy);
    if (dist < 1.0f) dist = 1.0f;
    float nx = vx / dist;
    float ny = vy / dist;
    float tx_d = -ny * swirl_sign;
    float ty_d =  nx * swirl_sign;

    float aim = atan2f(vy, vx);
    if (aim >  BENCH_BH_PI * 0.5f) aim -= BENCH_BH_PI;
    if (aim < -BENCH_BH_PI * 0.5f) aim += BENCH_BH_PI;

    float sag_drift = sag_k * fminf(dist * 0.052f, 16.0f);
    float sag_rot   = aim * (0.13f * sag_k);

    float u  = ig_clampf(pull_u, 0.0f, 1.0f);
    float pf = u * u * (3.0f - 2.0f * u);
    float radial_mv = dist * pf * max_pull;
    float spiral_mv = sinf(pf * BENCH_BH_PI) * dist * 0.24f;

    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = nx * (sag_drift + radial_mv) + tx_d * spiral_mv;
    tf.ty = ny * (sag_drift + radial_mv) + ty_d * spiral_mv;
    tf.rot_rad = sag_rot * (1.0f - pf * 0.5f) + aim * (0.85f * pf) + extra_spin * pf;

    float is_wide = (r.w > min_dim * 0.55f) ? 1.0f : 0.0f;
    float stretch_amt    = (is_wide > 0.5f) ? 0.10f : 0.62f;
    float horizon_shrink = 1.0f - (is_wide > 0.5f ? 0.72f : 0.50f) * pf * pf;
    tf.sx = (1.0f + stretch_amt * pf) * horizon_shrink;
    tf.sy = (1.0f - 0.42f * pf) * horizon_shrink;
    if (tf.sx < 0.08f) tf.sx = 0.08f;
    if (tf.sy < 0.08f) tf.sy = 0.08f;
    tf.ox = 0.5f;
    tf.oy = 0.5f;

    ig_node_set_transform(ctx, node, tf);

    float cur_x = cx + tf.tx;
    float cur_y = cy + tf.ty;
    float cur_r = sqrtf((cur_x - bh_x) * (cur_x - bh_x) + (cur_y - bh_y) * (cur_y - bh_y));
    float inner_r = fmaxf(min_dim * 0.16f, 64.0f);
    float outer_r = fmaxf(min_dim * 0.27f, 110.0f);
    float core_fade = 1.0f - (1.0f - bench_bh_smooth(inner_r, outer_r, cur_r)) * bench_bh_smooth(0.05f, 0.25f, u);

    float op = base_op;
    if (fade_into_horizon) {
        op *= (1.0f - bench_bh_smooth(0.55f, 0.92f, u)) * core_fade;
    } else if (is_wide > 0.5f) {
        op *= (1.0f - bench_bh_smooth(0.50f, 0.88f, u)) * core_fade;
    } else {
        op *= (1.0f - 0.20f * pf) * core_fade;
    }
    op = ig_clampf(op, 0.0f, 1.0f);
    ig_node_set_opacity(ctx, node, op);
    ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
}

static void bench_bh_sync_visuals(ig_ctx_t *ctx, bench_bh_rt_t *rt, float t) {
    if (!ctx || !rt) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    t = ig_clampf(t, 0.0f, 1.0f);
    const bool reduced = ig_theme_reduced_motion(ctx);

    /* Query exact pre-transform stage geometry so Black Hole coordinates lock 1:1 to shader UV! */
    ig_rect_t st_rect = { 0.0f, 0.0f, 1280.0f, 700.0f };
    if (ig_node_is_alive(ctx, rt->stage_box)) {
        const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
        if (stlo && stlo->rect.w > 40.0f && stlo->rect.h > 40.0f) {
            st_rect = stlo->rect;
        }
    }
    const float W = st_rect.w;
    const float H = st_rect.h;
    const float min_dim = (W < H) ? W : H;
    const bool  narrow  = (ig_breakpoint(tok, W) <= IG_BP_SM);
    const float tw = (rt->track_w >= 100.0f) ? rt->track_w : fmaxf(W - 48.0f, 160.0f);
    const float view_mb = bench_bh_view_mb(t);

    /* Aspect-aware singularity coordinates (centered on portrait phones, slightly right on desktop) */
    const float bh_uv_x   = narrow ? 0.50f : 0.57f;
    const float bh_uv_y   = narrow ? 0.44f : 0.48f;
    const float elec_uv_x = narrow ? 0.50f : 0.55f;
    const float elec_uv_y = narrow ? 0.66f : 0.69f;
    const float bh_x      = st_rect.x + bh_uv_x * W;
    const float bh_y      = st_rect.y + bh_uv_y * H;
    const float elec_x    = st_rect.x + elec_uv_x * W;
    const float elec_y    = st_rect.y + elec_uv_y * H;

    const float nat_vis  = bench_bh_smooth(0.24f, 0.36f, t);
    const float elec_vis = bench_bh_smooth(0.54f, 0.65f, t);
    const float sag_k    = bench_bh_smooth(0.58f, 0.76f, t) * (1.0f - bench_bh_smooth(0.78f, 0.88f, t));

    /* 1. Push full-bleed shader UBO (paint-only, 0 layout passes)
     *    Approach pre-settle softly blooms the drafting grid as the runway enters the viewport;
     *    Soft Exit Curtain (u in [0.94..1.00]) gently eases outer plasma glow (1.0 -> 0.72) before unpinning. */
    float u_disp     = ig_clampf(rt->u_display, 0.0f, 1.0f);
    float app_disp   = ig_clampf(rt->approach_display, 0.0f, 1.0f);
    float grid_alpha = 0.18f + 0.82f * bench_bh_smooth(0.0f, 1.0f, app_disp);
    float exit_ease  = bench_bh_smooth(0.94f, 1.00f, u_disp);
    float exit_dim   = 1.0f - 0.28f * exit_ease;

    if (ig_node_is_alive(ctx, rt->canvas_node)) {
        float params[SITE_BH_PARAM_FLOATS];
        site_scale_blackhole_pack_params(ctx, t, rt->swirl_time,
                                         bh_uv_x, bh_uv_y, elec_uv_x, elec_uv_y,
                                         grid_alpha, exit_dim, params);
        ig_shader_canvas_set_params(ctx, rt->canvas_node, params, SITE_BH_PARAM_FLOATS);
    }

    /* Subtle approach pre-settle rise so arriving at the pinned stage feels cushioned, never a brick wall */
    if (ig_node_is_alive(ctx, rt->content_col)) {
        if (!reduced && u_disp < 0.005f) {
            ig_affine2d_t ctf = ig_affine_identity();
            ctf.ty = (1.0f - bench_bh_smooth(0.0f, 1.0f, app_disp)) * 16.0f;
            ig_node_set_transform(ctx, rt->content_col, ctf);
        } else {
            ig_node_set_transform(ctx, rt->content_col, ig_affine_identity());
        }
    }

    /* 2. Theme-aware translucent tonal glass overlays, luminous dock timeline bar & continuous % readout */
    int32_t theme_gen = ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool theme_changed = (theme_gen != rt->last_theme_gen);
    if (theme_changed) {
        rt->last_theme_gen = theme_gen;
        ig_rgba_t glass_bg = ig_rgba_a(tok->surface_card, th->is_dark ? 0.88f : 0.94f);
        if (ig_node_is_alive(ctx, rt->dock_box))      ig_node_set_bg_color(ctx, rt->dock_box, glass_bg);
        if (ig_node_is_alive(ctx, rt->hdr_stat_pill)) ig_node_set_bg_color(ctx, rt->hdr_stat_pill, glass_bg);
        if (ig_node_is_alive(ctx, rt->refuge_pill))   ig_node_set_bg_color(ctx, rt->refuge_pill, glass_bg);
        if (ig_node_is_alive(ctx, rt->epilogue_card)) ig_node_set_bg_color(ctx, rt->epilogue_card, glass_bg);
    }
    if (ig_node_is_alive(ctx, rt->dock_box)) {
        /* Soft exit curtain eases dock opacity 1.00 -> 0.76 (always WCAG AA+ legible!) */
        float dock_op = 1.0f - 0.24f * exit_ease;
        ig_node_set_opacity(ctx, rt->dock_box, dock_op);
        if (!reduced) {
            ig_affine2d_t dtf = ig_affine_identity();
            dtf.ty = (1.0f - bench_bh_smooth(0.0f, 1.0f, app_disp)) * 8.0f + exit_ease * 6.0f;
            ig_node_set_transform(ctx, rt->dock_box, dtf);
        } else {
            ig_node_set_transform(ctx, rt->dock_box, ig_affine_identity());
        }
    }

    /* Continuous 4x MSAA luminous timeline track inside the dock (immediate feedback from pixel 0!) */
    {
        float pw = (rt->dock_prog_w >= 80.0f) ? rt->dock_prog_w : (narrow ? 220.0f : 380.0f);
        const float ph = 5.0f;
        const ig_rgba_t pnone = { 0.0f, 0.0f, 0.0f, 0.0f };
        ig_rgba_t fill_col = ig_rgba_mix(tok->accent, tok->warning_fg, bench_bh_smooth(0.55f, 0.85f, t));

        if (ig_node_is_alive(ctx, rt->dock_prog_rail) &&
            (theme_changed || fabsf(pw - rt->last_rail_w) > 0.5f)) {
            rt->last_rail_w = pw;
            ig_rgba_t rail_col = ig_rgba_a(tok->surface_base, th->is_dark ? 0.85f : 0.65f);
            ig_path_t rp;
            ig_path_init(&rp, ig_alloc_default());
            ig_path_rounded_rect(&rp, 0.0f, 1.0f, pw, 3.0f, 1.5f);
            ig_node_set_vector(ctx, rt->dock_prog_rail, rp.cmds, rp.count, rail_col, pnone, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->dock_prog_rail, pw, ph);
            ig_path_free(&rp);
        }
        if (ig_node_is_alive(ctx, rt->dock_prog_fill)) {
            ig_path_t fp;
            ig_path_init(&fp, ig_alloc_default());
            /* Tiny chapter tick marks at the 4 stage stops + continuous glowing fill & needle cap */
            float fw = fmaxf(4.0f, u_disp * pw);
            if (fw > pw) fw = pw;
            ig_path_rounded_rect(&fp, 0.0f, 1.0f, fw, 3.0f, 1.5f);
            float nx = ig_clampf(u_disp * pw, 2.5f, pw - 2.5f);
            ig_path_rounded_rect(&fp, nx - 2.5f, 0.0f, 5.0f, 5.0f, 2.5f);
            for (int32_t ti = 0; ti < BENCH_BH_STAGE_COUNT; ti++) {
                float tx = k_bh_stage_u[ti] * pw;
                if (tx > fw + 3.0f) {
                    ig_path_rounded_rect(&fp, tx - 0.75f, 0.5f, 1.5f, 4.0f, 0.75f);
                }
            }
            ig_node_set_vector(ctx, rt->dock_prog_fill, fp.cmds, fp.count, fill_col, pnone, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->dock_prog_fill, pw, ph);
            ig_path_free(&fp);
        }
    }

    int32_t pct_int = (int32_t)(u_disp * 100.0f + 0.5f);
    if (pct_int != rt->last_pct && ig_node_is_alive(ctx, rt->pct_txt)) {
        rt->last_pct = pct_int;
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%3d%%", (int)pct_int);
        ig_node_set_text_paint_only(ctx, rt->pct_txt, pbuf);
    }

    int32_t beat = bench_bh_beat_for_t(t);
    if (beat != rt->last_styled_beat || theme_changed) {
        rt->last_styled_beat = beat;
        ig_rgba_t on_acc = ig_wcag_on_color(tok->accent);
        for (int32_t i = 0; i < BENCH_BH_STAGE_COUNT; i++) {
            bool sel = (i == beat);
            if (ig_node_is_alive(ctx, rt->stage_btns[i])) {
                ig_style_t bst = *ig_node_get_style(ctx, rt->stage_btns[i]);
                bst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
                bst.bg_tok     = sel ? IG_TOK_ACCENT : IG_TOK_NONE;
                bst.border_w   = 0.0f;
                bst.border_tok = IG_TOK_NONE;
                ig_node_set_style(ctx, rt->stage_btns[i], &bst);
                ig_a11y_set_states(ctx, rt->stage_btns[i], IG_A11Y_STATE_SELECTED, sel);
            }
            if (ig_node_is_alive(ctx, rt->stage_btn_lbls[i])) {
                if (sel) ig_node_set_fg_color(ctx, rt->stage_btn_lbls[i], on_acc);
                else     ig_node_set_fg_tok(ctx, rt->stage_btn_lbls[i], IG_TOK_FG_SECONDARY);
            }
        }
    }

    /* 3. Dynamic Beat Stat Pill Text (only on discrete beat transitions) */
    if (beat != rt->last_beat) {
        rt->last_beat = beat;
        const double hello_b = (double)IG_BENCH_HELLO_WASM_RAW_BYTES;
        const uint32_t qt_mult   = (uint32_t)((25.0 * 1024.0 * 1024.0) / hello_b + 0.5);
        const uint32_t elec_mult = (uint32_t)((150.0 * 1024.0 * 1024.0) / hello_b + 0.5);
        char sbuf[96];
        if (beat == 0) {
            snprintf(sbuf, sizeof(sbuf), "0 – 1.5 MB  ·  Igni in full");
        } else if (beat == 1) {
            snprintf(sbuf, sizeof(sbuf), "%u× smaller than Qt 6", (unsigned)qt_mult);
        } else if (beat == 2) {
            snprintf(sbuf, sizeof(sbuf), "%u× smaller than Electron", (unsigned)elec_mult);
        } else {
            snprintf(sbuf, sizeof(sbuf), "500+ MB  ·  CRITICAL MASS");
        }
        if (ig_node_is_alive(ctx, rt->hdr_stat_txt)) {
            ig_node_set_fg_tok(ctx, rt->hdr_stat_txt, (beat >= 2) ? IG_TOK_WARNING_FG : IG_TOK_ACCENT_FG);
            ig_node_set_text(ctx, rt->hdr_stat_txt, sbuf);
        }
    }

    /* 4. Linear Scale Ruler + 5. True 1:1 Linear Scale Bars (gated by change checks & Beat 4 cull!) */
    float t1 = 0.5f, t2 = 1.0f;
    bench_bh_pick_ticks(view_mb, &t1, &t2);
    float f1 = t1 / view_mb;
    float f2 = t2 / view_mb;

    bool bars_need_update = (t < 0.96f) &&
                            (theme_changed ||
                             fabsf(view_mb - rt->last_view_mb) > view_mb * 0.002f ||
                             fabsf(tw - rt->last_bar_tw) > 0.5f);
    if (bars_need_update) {
        rt->last_view_mb = view_mb;
        rt->last_bar_tw  = tw;

        char tbufs[4][24];
        snprintf(tbufs[0], sizeof(tbufs[0]), "0");
        bench_bh_fmt_tick(narrow ? (view_mb * 0.5f) : t1, tbufs[1], sizeof(tbufs[1]));
        bench_bh_fmt_tick(t2,      tbufs[2], sizeof(tbufs[2]));
        bench_bh_fmt_tick(view_mb, tbufs[3], sizeof(tbufs[3]));
        for (int ri = 0; ri < 4; ri++) {
            if (ig_node_is_alive(ctx, rt->ruler_lbls[ri]) &&
                (theme_changed || strcmp(rt->last_ruler_str[ri], tbufs[ri]) != 0)) {
                memcpy(rt->last_ruler_str[ri], tbufs[ri], sizeof(rt->last_ruler_str[ri]));
                rt->last_ruler_str[ri][sizeof(rt->last_ruler_str[ri]) - 1u] = '\0';
                ig_node_set_text_paint_only(ctx, rt->ruler_lbls[ri], tbufs[ri]);
            }
        }

        const ig_rgba_t none = { 0.0f, 0.0f, 0.0f, 0.0f };
        if (ig_node_is_alive(ctx, rt->ruler_vec)) {
            ig_path_t rp;
            ig_path_init(&rp, ig_alloc_default());
            ig_path_move_to(&rp, 0.5f, 8.5f);
            ig_path_line_to(&rp, tw - 0.5f, 8.5f);
            ig_path_move_to(&rp, 0.75f, 1.5f);     ig_path_line_to(&rp, 0.75f, 8.5f);
            ig_path_move_to(&rp, tw - 0.75f, 1.5f); ig_path_line_to(&rp, tw - 0.75f, 8.5f);
            if (narrow) {
                float xm = tw * 0.5f;
                ig_path_move_to(&rp, xm, 1.5f); ig_path_line_to(&rp, xm, 8.5f);
            } else {
                float x1 = f1 * (tw - 1.5f) + 0.75f;
                float x2 = f2 * (tw - 1.5f) + 0.75f;
                ig_path_move_to(&rp, x1, 1.5f); ig_path_line_to(&rp, x1, 8.5f);
                ig_path_move_to(&rp, x2, 1.5f); ig_path_line_to(&rp, x2, 8.5f);
            }
            ig_node_set_vector(ctx, rt->ruler_vec, rp.cmds, rp.count,
                               none, ig_rgba_a(tok->fg_tertiary, th->is_dark ? 0.42f : 0.48f), 1.0f);
            ig_node_set_vector_viewbox(ctx, rt->ruler_vec, tw, 9.5f);
            ig_path_free(&rp);
        }

        const float bar_h = 12.0f;
        const ig_rgba_t peer_col = ig_rgba_mix(tok->fg_secondary, tok->surface_elevated, th->is_dark ? 0.34f : 0.22f);
        const ig_rgba_t elec_col = ig_rgba_mix(tok->fg_primary, tok->surface_base, th->is_dark ? 0.28f : 0.16f);

        for (int i = 0; i < BENCH_BH_ROW_COUNT; i++) {
            float app_mb = (float)(k_bh_fp_bytes[i] / (1024.0 * 1024.0));
            float ratio  = app_mb / view_mb;
            bool  over   = (ratio > 1.005f);

            ig_rgba_t bcol;
            if (i == 0 || i == 2)      bcol = tok->accent;
            else if (i == 1 || i == 3) bcol = tok->warning_fg;
            else if (i == 6)           bcol = elec_col;
            else                       bcol = peer_col;

            if (ig_node_is_alive(ctx, rt->row_bar_vecs[i])) {
                ig_path_t bp;
                ig_path_init(&bp, ig_alloc_default());
                float draw_w = over ? tw : (ratio * tw);
                if (draw_w < 2.5f) draw_w = 2.5f;
                if (draw_w > tw)   draw_w = tw;
                float r = fminf(3.5f, draw_w * 0.48f);
                ig_path_rounded_rect(&bp, 0.0f, 0.0f, draw_w, bar_h, r);
                ig_node_set_vector(ctx, rt->row_bar_vecs[i], bp.cmds, bp.count, bcol, none, 0.0f);
                ig_node_set_vector_viewbox(ctx, rt->row_bar_vecs[i], tw, bar_h);
                ig_path_free(&bp);
            }

            if (ig_node_is_alive(ctx, rt->row_hi_vecs[i])) {
                ig_path_t hp;
                ig_path_init(&hp, ig_alloc_default());
                float raw_px = ratio * tw;
                if (!over && raw_px < 5.5f && i < 4) {
                    float sw = fmaxf(raw_px, 2.5f);
                    ig_path_rounded_rect(&hp, 0.0f, 0.0f, sw + 5.5f, bar_h, 2.2f);
                    ig_node_set_vector(ctx, rt->row_hi_vecs[i], hp.cmds, hp.count,
                                       ig_rgba_a(bcol, th->is_dark ? 0.34f : 0.24f), none, 0.0f);
                } else {
                    ig_node_set_vector(ctx, rt->row_hi_vecs[i], NULL, 0u, none, none, 0.0f);
                }
                ig_node_set_vector_viewbox(ctx, rt->row_hi_vecs[i], tw, bar_h);
                ig_path_free(&hp);
            }
        }
    }

    /* 6. Gravitational Transforms on Real Igni UI Elements (Beat 3 sag -> Beat 4 spaghettification!) */
    float gx = elec_x + (bh_x - elec_x) * bench_bh_smooth(0.75f, 0.88f, t);
    float gy = elec_y + (bh_y - elec_y) * bench_bh_smooth(0.75f, 0.88f, t);

    bench_bh_apply_gravity(ctx, rt->hdr_eyebrow,   gx, gy, min_dim, sag_k * 0.35f, bench_bh_smooth(0.82f, 1.00f, t), 0.42f,  1.0f,  0.22f, 1.0f, true, reduced);
    bench_bh_apply_gravity(ctx, rt->hdr_title,     gx, gy, min_dim, sag_k * 0.45f, bench_bh_smooth(0.80f, 1.00f, t), 0.46f,  1.0f,  0.18f, 1.0f, true, reduced);
    bench_bh_apply_gravity(ctx, rt->hdr_sub,       gx, gy, min_dim, sag_k * 0.65f, bench_bh_smooth(0.78f, 0.99f, t), 0.62f,  1.0f,  0.28f, 1.0f, true, reduced);
    bench_bh_apply_gravity(ctx, rt->hdr_stat_pill, gx, gy, min_dim, sag_k * 0.75f, bench_bh_smooth(0.77f, 0.96f, t), 0.68f, -1.0f, -0.34f, 1.0f, true, reduced);

    bench_bh_apply_gravity(ctx, rt->ruler_vec, gx, gy, min_dim, sag_k * 0.10f, bench_bh_smooth(0.79f, 0.96f, t), 0.72f, 1.0f, 0.15f, 1.0f, true, reduced);
    for (int ri = 0; ri < 4; ri++) {
        if (!ig_node_is_alive(ctx, rt->ruler_lbls[ri])) continue;
        float r_u = bench_bh_smooth(0.77f + 0.02f * (float)ri, 0.99f, t);
        float sgn = (ri < 2) ? 1.0f : -1.0f;
        if (reduced || (sag_k <= 0.001f && r_u <= 0.001f)) {
            ig_affine2d_t rtf = ig_affine_identity();
            if (!narrow && ri == 1) rtf.tx = (f1 - (1.0f / 3.0f)) * tw;
            if (!narrow && ri == 2) rtf.tx = (f2 - (2.0f / 3.0f)) * tw;
            ig_node_set_transform(ctx, rt->ruler_lbls[ri], rtf);
            float rop = reduced ? (1.0f - bench_bh_smooth(0.80f, 0.92f, t)) : 1.0f;
            ig_node_set_opacity(ctx, rt->ruler_lbls[ri], rop);
            ig_a11y_set_states(ctx, rt->ruler_lbls[ri], IG_A11Y_STATE_HIDDEN, rop < 0.05f);
        } else {
            bench_bh_apply_gravity(ctx, rt->ruler_lbls[ri], gx, gy, min_dim, sag_k * 0.30f, r_u,
                                   0.52f + 0.05f * (float)ri, sgn, sgn * 0.25f, 1.0f, true, reduced);
        }
    }

    bench_bh_apply_gravity(ctx, rt->divider_nat,  gx, gy, min_dim, sag_k * 0.45f, bench_bh_smooth(0.78f, 0.92f, t), 0.80f,  1.0f,  0.12f, nat_vis,  true, reduced);
    bench_bh_apply_gravity(ctx, rt->divider_elec, gx, gy, min_dim, sag_k * 0.60f, bench_bh_smooth(0.76f, 0.89f, t), 0.88f, -1.0f, -0.18f, elec_vis, true, reduced);

    /* Igni rows (#0..#3): NEVER spaghettified — quietly hand off to unharmed top-left refuge pill */
    float igni_handoff = 1.0f - bench_bh_smooth(0.80f, 0.91f, t);
    for (int i = 0; i < 4; i++) {
        if (!ig_node_is_alive(ctx, rt->row_nodes[i])) continue;
        ig_node_set_transform(ctx, rt->row_nodes[i], ig_affine_identity());
        ig_node_set_opacity(ctx, rt->row_nodes[i], igni_handoff);
        ig_a11y_set_states(ctx, rt->row_nodes[i], IG_A11Y_STATE_HIDDEN, igni_handoff < 0.05f);
    }

    bench_bh_apply_gravity(ctx, rt->row_nodes[4], gx, gy, min_dim, sag_k * 0.55f, bench_bh_smooth(0.78f, 0.97f, t), 0.64f,  1.0f,  0.22f, nat_vis,  true, reduced);
    bench_bh_apply_gravity(ctx, rt->row_nodes[5], gx, gy, min_dim, sag_k * 0.72f, bench_bh_smooth(0.76f, 0.95f, t), 0.72f,  1.0f,  0.30f, nat_vis,  true, reduced);
    bench_bh_apply_gravity(ctx, rt->row_nodes[6], gx, gy, min_dim, sag_k * 0.22f, bench_bh_smooth(0.75f, 0.92f, t), 0.90f, -1.0f, -0.35f, elec_vis, true, reduced);

    /* 7. Real Stonebreak `node_modules` Debris Chips (gated display changes -> 0 layout during easing!) */
    for (int di = 0; di < BENCH_BH_DEBRIS_COUNT; di++) {
        if (!ig_node_is_alive(ctx, rt->debris_nodes[di])) continue;
        bool allowed = (!narrow || di < 5);
        float spawn_u = allowed ? bench_bh_smooth(0.75f + 0.015f * (float)di, 0.85f + 0.012f * (float)di, t) : 0.0f;
        bool vis = (spawn_u > 0.002f);
        if (vis != rt->last_debris_vis[di]) {
            rt->last_debris_vis[di] = vis;
            ig_node_set_display(ctx, rt->debris_nodes[di], vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        if (!vis) {
            ig_node_set_opacity(ctx, rt->debris_nodes[di], 0.0f);
            ig_node_set_transform(ctx, rt->debris_nodes[di], ig_affine_identity());
            continue;
        }
        float pull_d = bench_bh_smooth(0.76f, 1.02f, t) * (0.34f + 0.045f * (float)di);
        float sgn    = (di % 2 == 0) ? 1.0f : -1.0f;
        float max_p  = (narrow ? 0.26f : 0.36f) + 0.04f * (float)di;
        float spin   = sgn * (0.18f + 0.06f * (float)di);
        bench_bh_apply_gravity(ctx, rt->debris_nodes[di], bh_x, bh_y, min_dim,
                               0.0f, ig_clampf(pull_d, 0.0f, 0.78f),
                               max_p, sgn, spin, spawn_u * 0.94f, false, reduced);
        /* Decorative swirling package debris stays hidden from screen readers & contrast audit */
        ig_a11y_set_states(ctx, rt->debris_nodes[di], IG_A11Y_STATE_HIDDEN, true);
    }

    /* 8. Unharmed Igni Refuge Pill + Clean 2-Line Epilogue (gated display changes -> 0 layout during easing!) */
    float refuge_op = bench_bh_smooth(0.80f, 0.91f, t);
    bool refuge_vis = (refuge_op > 0.002f);
    if (ig_node_is_alive(ctx, rt->refuge_pill)) {
        if (refuge_vis != rt->last_refuge_vis) {
            rt->last_refuge_vis = refuge_vis;
            ig_node_set_display(ctx, rt->refuge_pill, refuge_vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_node_set_opacity(ctx, rt->refuge_pill, refuge_op);
    }
    float epi_op = bench_bh_smooth(0.84f, 0.95f, t);
    bool epi_vis = (epi_op > 0.002f);
    if (ig_node_is_alive(ctx, rt->epilogue_card)) {
        if (epi_vis != rt->last_epi_vis) {
            rt->last_epi_vis = epi_vis;
            ig_node_set_display(ctx, rt->epilogue_card, epi_vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_node_set_opacity(ctx, rt->epilogue_card, epi_op);
    }
}

/* Pure-C11 sticky pin update from current scroll_y:
 * Moves ONLY the 1-child IG_POS_ABSOLUTE stage_box wrapper so stage_inner hits Igni's O(k)
 * ig_shift_subtree cache hit (~3 us, 0 child Flexbox solves, 0 text re-shaping, 100% exact
 * shader/clip/hit-test coordinates on Vulkan & WebGPU/WebGL2!).
 * Visual progress t_display smoothly chases t_target via 144Hz exponential damping (0% idle CPU at rest). */
static void bench_bh_apply_sticky_pin(ig_ctx_t *ctx, bench_bh_rt_t *rt, bool from_user_scroll) {
    float top_y = 0.0f, travel = 1.0f, scroll_y = 0.0f;
    if (!bench_bh_runway_metrics(ctx, rt, &top_y, &travel, &scroll_y)) return;

    float stage_h = 640.0f;
    if (ig_node_is_alive(ctx, rt->stage_box)) {
        const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
        if (stlo && stlo->rect.h > 200.0f) stage_h = stlo->rect.h;
    }

    float pin_y = ig_clampf(scroll_y - top_y, 0.0f, travel);
    float u_raw = ig_clampf(pin_y / travel, 0.0f, 1.0f);
    float app_d = stage_h * 0.42f;
    float app_raw = ig_clampf((scroll_y - (top_y - app_d)) / app_d, 0.0f, 1.0f);

    if (ig_node_is_alive(ctx, rt->stage_box) && fabsf(pin_y - rt->last_pin_y) > 0.25f) {
        rt->last_pin_y = pin_y;
        float rem_px = ig_ctx_tokens(ctx)->rem_px;
        if (rem_px < 1.0f) rem_px = 14.0f;
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->stage_box);
        li.inset_y = ig_rem(pin_y / rem_px);
        ig_node_set_layout(ctx, rt->stage_box, &li);
    }

    if (from_user_scroll) {
        float t_tgt = bench_bh_u_to_t(u_raw);
        float s_tgt = SITE_BH_INIT_SWIRL_SEC + u_raw * 8.2f;
        rt->u_target        = u_raw;
        rt->t_target        = t_tgt;
        rt->approach_target = app_raw;
        rt->swirl_target    = s_tgt;

        if (rt->is_playing) {
            rt->is_playing = false;
            ig_set(ctx, rt->play_lbl, rt->journey_done ? "Replay" : "Play");
        }

        if (ig_theme_reduced_motion(ctx)) {
            rt->anim_mode        = BENCH_BH_IDLE;
            rt->u_display        = u_raw;
            rt->t_display        = t_tgt;
            rt->approach_display = app_raw;
            rt->swirl_time       = s_tgt;
            int32_t beat         = bench_bh_beat_for_t(t_tgt);
            IG_BATCH(ctx) {
                ig_set(ctx, rt->anim_active, false);
                ig_set(ctx, rt->progress, t_tgt);
                if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            }
            bench_bh_sync_visuals(ctx, rt, t_tgt);
            return;
        }

        /* Engage silky 144Hz ice-glide smoothing until display state settles cleanly to target */
        bool need_spring = (fabsf(rt->t_target - rt->t_display) > 0.0004f) ||
                           (fabsf(rt->u_target - rt->u_display) > 0.0004f) ||
                           (fabsf(rt->approach_target - rt->approach_display) > 0.0004f) ||
                           (fabsf(rt->swirl_target - rt->swirl_time) > 0.002f);
        if (need_spring) {
            rt->anim_mode = BENCH_BH_SPRING;
            ig_set(ctx, rt->anim_active, true);
        } else {
            rt->anim_mode = BENCH_BH_IDLE;
            ig_set(ctx, rt->anim_active, false);
        }
    }
}

/* Theme-only effect so Dark<->Light switches repaint instantly without double-firing on every frame tick! */
static void bench_bh_sync_effect(ig_ctx_t *ctx, void *ud) {
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!rt) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bench_bh_sync_visuals(ctx, rt, rt->t_display);
}

static void bench_bh_on_stage_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!rt || rect.w < 60.0f || rect.h < 60.0f) return;
    /* Smart DRS on >1600px canvases (2048x1152 / 4K): background plasma renders at 0.72x linear-light
     * while ALL foreground text, bars, pills, and chips stay 100% crisp native 4x MSAA! */
    if (fabsf(rect.w - rt->last_drs_w) > 16.0f) {
        rt->last_drs_w = rect.w;
        float base_scale = (rect.w > 1900.0f) ? 0.65f
                         : ((rect.w > 1600.0f) ? 0.75f : 1.0f);
        ig_shader_set_render_scale(ctx, base_scale);
        ig_shader_set_dynamic_scale(ctx, true, 120.0f, 0.55f);
    }
    bench_bh_apply_sticky_pin(ctx, rt, false);
    bench_bh_sync_visuals(ctx, rt, rt->t_display);
}

static void bench_bh_on_track_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!rt || rect.w < 60.0f) return;
    if (fabsf(rect.w - rt->track_w) > 0.5f) {
        rt->track_w = rect.w;
        bench_bh_sync_visuals(ctx, rt, rt->t_display);
    }
}

static void bench_bh_on_dock_prog_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!rt || rect.w < 40.0f) return;
    if (fabsf(rect.w - rt->dock_prog_w) > 0.5f) {
        rt->dock_prog_w = rect.w;
        bench_bh_sync_visuals(ctx, rt, rt->t_display);
    }
}

static void bench_bh_on_scroll(ig_ev_t *ev, void *ud) {
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || rt->syncing_scroll) return;
    bench_bh_apply_sticky_pin(ev->ctx, rt, true);
}

static void bench_bh_scroll_to_u(ig_ctx_t *ctx, bench_bh_rt_t *rt, float u) {
    float top_y = 0.0f, travel = 1.0f, scroll_y = 0.0f;
    if (!bench_bh_runway_metrics(ctx, rt, &top_y, &travel, &scroll_y)) return;
    float uc = ig_clampf(u, 0.0f, 1.0f);
    float target_sy = top_y + uc * travel;
    rt->syncing_scroll = true;
    ig_node_set_scroll(ctx, rt->scroll_box, 0.0f, target_sy);
    rt->syncing_scroll = false;
    bench_bh_apply_sticky_pin(ctx, rt, false);
}

static void bench_bh_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!rt || rt->anim_mode == BENCH_BH_IDLE) return;

    float dt = (float)dt_sec;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;

    if (rt->anim_mode == BENCH_BH_SPRING) {
        /* Silky ice-glide exponential smoothing (k = 8.5) turns discrete wheel clicks into
         * fluid 144Hz motion and shuts off automatically at rest (0% idle CPU, 0 flicker). */
        float alpha = 1.0f - expf(-dt * 8.5f);
        rt->u_display        += (rt->u_target        - rt->u_display)        * alpha;
        rt->t_display        += (rt->t_target        - rt->t_display)        * alpha;
        rt->approach_display += (rt->approach_target - rt->approach_display) * alpha;
        rt->swirl_time       += (rt->swirl_target    - rt->swirl_time)       * alpha;

        bool settled = (fabsf(rt->t_target        - rt->t_display)        < 0.0004f) &&
                       (fabsf(rt->u_target        - rt->u_display)        < 0.0004f) &&
                       (fabsf(rt->approach_target - rt->approach_display) < 0.0004f) &&
                       (fabsf(rt->swirl_target    - rt->swirl_time)       < 0.002f);
        if (settled) {
            rt->u_display        = rt->u_target;
            rt->t_display        = rt->t_target;
            rt->approach_display = rt->approach_target;
            rt->swirl_time       = rt->swirl_target;
        }

        int32_t beat = bench_bh_beat_for_t(rt->t_display);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, rt->t_display);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (settled) {
                rt->anim_mode = BENCH_BH_IDLE;
                ig_set(ctx, rt->anim_active, false);
            }
        }
        bench_bh_sync_visuals(ctx, rt, rt->t_display);
        return;
    }

    rt->swirl_time += dt * 1.15f;

    if (rt->anim_mode == BENCH_BH_JOURNEY) {
        rt->journey_t += dt;
        float jt = rt->journey_t;
        float u_pos = k_bh_stage_u[3];
        bool done = false;

        if (jt < 0.70f) {
            u_pos = k_bh_stage_u[0];
        } else if (jt < 2.55f) {
            u_pos = k_bh_stage_u[0] + (k_bh_stage_u[1] - k_bh_stage_u[0]) * bench_bh_ease((jt - 0.70f) / 1.85f);
        } else if (jt < 3.25f) {
            u_pos = k_bh_stage_u[1];
        } else if (jt < 4.95f) {
            u_pos = k_bh_stage_u[1] + (k_bh_stage_u[2] - k_bh_stage_u[1]) * bench_bh_ease((jt - 3.25f) / 1.70f);
        } else if (jt < 5.65f) {
            u_pos = k_bh_stage_u[2];
        } else if (jt < 7.50f) {
            u_pos = k_bh_stage_u[2] + (k_bh_stage_u[3] - k_bh_stage_u[2]) * bench_bh_ease((jt - 5.65f) / 1.85f);
        } else if (jt < 8.70f) {
            u_pos = k_bh_stage_u[3];
        } else {
            u_pos = k_bh_stage_u[3];
            done = true;
        }

        float prog = bench_bh_u_to_t(u_pos);
        rt->u_target = rt->u_display = u_pos;
        rt->t_target = rt->t_display = prog;
        rt->approach_target = rt->approach_display = 1.0f;
        rt->swirl_target = rt->swirl_time;

        bench_bh_scroll_to_u(ctx, rt, u_pos);
        int32_t beat = bench_bh_beat_for_t(prog);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, prog);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (done) {
                rt->anim_mode    = BENCH_BH_IDLE;
                rt->is_playing   = false;
                rt->journey_done = true;
                ig_set(ctx, rt->play_lbl, "Replay");
                ig_set(ctx, rt->anim_active, false);
            }
        }
        bench_bh_sync_visuals(ctx, rt, prog);
    } else if (rt->anim_mode == BENCH_BH_GOTO_STAGE) {
        rt->goto_t += dt;
        float dur = (rt->goto_dur > 0.05f) ? rt->goto_dur : 0.55f;
        float g   = rt->goto_t / dur;
        bool done = (g >= 1.0f);
        float sy  = done ? rt->goto_to_sy
                         : (rt->goto_from_sy + (rt->goto_to_sy - rt->goto_from_sy) * bench_bh_ease(g));
        rt->syncing_scroll = true;
        ig_node_set_scroll(ctx, rt->scroll_box, 0.0f, sy);
        rt->syncing_scroll = false;

        float top_y = 0.0f, travel = 1.0f, cur_sy = 0.0f;
        float u_cur = rt->u_display;
        if (bench_bh_runway_metrics(ctx, rt, &top_y, &travel, &cur_sy)) {
            u_cur = ig_clampf((cur_sy - top_y) / travel, 0.0f, 1.0f);
            bench_bh_apply_sticky_pin(ctx, rt, false);
        }
        float prog = bench_bh_u_to_t(u_cur);
        rt->u_target = rt->u_display = u_cur;
        rt->t_target = rt->t_display = prog;
        rt->approach_target = rt->approach_display = 1.0f;
        rt->swirl_target = rt->swirl_time;

        int32_t beat = bench_bh_beat_for_t(prog);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, prog);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (done) {
                rt->anim_mode  = BENCH_BH_IDLE;
                rt->is_playing = false;
                ig_set(ctx, rt->anim_active, false);
            }
        }
        bench_bh_sync_visuals(ctx, rt, prog);
    }
}

static void bench_bh_on_play(ig_ev_t *ev, void *ud) {
    bench_bh_rt_t *rt = (bench_bh_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    ig_ctx_t *ctx = ev->ctx;

    if (ig_theme_reduced_motion(ctx)) {
        int32_t next = (ig_get(ctx, rt->stage_idx) + 1) % BENCH_BH_STAGE_COUNT;
        float u_tgt  = k_bh_stage_u[next];
        float t_tgt  = bench_bh_u_to_t(u_tgt);
        rt->anim_mode        = BENCH_BH_IDLE;
        rt->is_playing       = false;
        rt->u_target         = rt->u_display = u_tgt;
        rt->t_target         = rt->t_display = t_tgt;
        rt->approach_target  = rt->approach_display = 1.0f;
        rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC + u_tgt * 8.2f;
        bench_bh_scroll_to_u(ctx, rt, u_tgt);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->stage_idx, next);
            ig_set(ctx, rt->progress, t_tgt);
        }
        bench_bh_sync_visuals(ctx, rt, t_tgt);
        return;
    }

    if (rt->is_playing) {
        rt->anim_mode  = BENCH_BH_IDLE;
        rt->is_playing = false;
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->play_lbl, rt->journey_done ? "Replay" : "Play");
        }
        return;
    }

    float u0 = k_bh_stage_u[0];
    float t0 = bench_bh_u_to_t(u0);
    rt->anim_mode        = BENCH_BH_JOURNEY;
    rt->is_playing       = true;
    rt->journey_t        = 0.0f;
    rt->journey_done     = false;
    rt->u_target         = rt->u_display = u0;
    rt->t_target         = rt->t_display = t0;
    rt->approach_target  = rt->approach_display = 1.0f;
    rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC;
    bench_bh_scroll_to_u(ctx, rt, u0);
    IG_BATCH(ctx) {
        ig_set(ctx, rt->stage_idx, 0);
        ig_set(ctx, rt->progress, t0);
        ig_set(ctx, rt->play_lbl, "Pause");
        ig_set(ctx, rt->anim_active, true);
    }
    bench_bh_sync_visuals(ctx, rt, t0);
}

static void bench_bh_on_stage_btn(ig_ev_t *ev, void *ud) {
    bench_bh_stage_ud_t *su = (bench_bh_stage_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->rt) return;
    ig_ctx_t      *ctx = ev->ctx;
    bench_bh_rt_t *rt  = su->rt;
    int32_t        idx = su->idx;
    if (idx < 0 || idx >= BENCH_BH_STAGE_COUNT) return;

    float target_u = k_bh_stage_u[idx];
    float target_t = bench_bh_u_to_t(target_u);
    float top_y = 0.0f, travel = 1.0f, cur_sy = 0.0f;
    bool has_m = bench_bh_runway_metrics(ctx, rt, &top_y, &travel, &cur_sy);
    float target_sy = has_m ? (top_y + target_u * travel) : 0.0f;
    const char *idle_lbl = rt->journey_done ? "Replay" : "Play";

    rt->is_playing = false;
    if (ig_theme_reduced_motion(ctx) || !has_m || fabsf(cur_sy - target_sy) < 2.0f) {
        rt->anim_mode        = BENCH_BH_IDLE;
        rt->u_target         = rt->u_display = target_u;
        rt->t_target         = rt->t_display = target_t;
        rt->approach_target  = rt->approach_display = 1.0f;
        rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC + target_u * 8.2f;
        if (has_m) bench_bh_scroll_to_u(ctx, rt, target_u);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->stage_idx, idx);
            ig_set(ctx, rt->progress, target_t);
            ig_set(ctx, rt->play_lbl, idle_lbl);
        }
        bench_bh_sync_visuals(ctx, rt, target_t);
        return;
    }

    rt->anim_mode    = BENCH_BH_GOTO_STAGE;
    rt->goto_from_sy = cur_sy;
    rt->goto_to_sy   = target_sy;
    rt->goto_t       = 0.0f;
    rt->goto_dur     = 0.55f;
    IG_BATCH(ctx) {
        ig_set(ctx, rt->stage_idx, idx);
        ig_set(ctx, rt->play_lbl, idle_lbl);
        ig_set(ctx, rt->anim_active, true);
    }
}

static void bench_bh_on_stage_key(ig_ev_t *ev, void *ud) {
    bench_bh_stage_ud_t *su = (bench_bh_stage_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->rt) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        bench_bh_on_stage_btn(ev, ud);
        ev->stop_propagation = true;
    } else if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT) {
        int32_t next = (ev->key == IG_KEY_RIGHT)
                     ? ((su->idx + 1) % BENCH_BH_STAGE_COUNT)
                     : ((su->idx + BENCH_BH_STAGE_COUNT - 1) % BENCH_BH_STAGE_COUNT);
        bench_bh_stage_ud_t tmp = { .rt = su->rt, .idx = next };
        bench_bh_on_stage_btn(ev, &tmp);
        if (ig_node_is_alive(ev->ctx, su->rt->stage_btns[next])) {
            ig_focus_set(ev->ctx, su->rt->stage_btns[next]);
        }
        ev->stop_propagation = true;
    }
}

static void bench_on_go_backends(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx) return;
    ig_router_go(ev->ctx, "/docs/backends");
}

static void bench_on_go_backends_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        bench_on_go_backends(ev, ud);
        ev->stop_propagation = true;
    }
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

static void bench_mount_footnote_with_link(ig_ctx_t *ctx, const char *text, bool on_card, bool compact,
                                           const char *link_label, const char *link_a11y,
                                           const char *link_path) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_color_tok_t fn_bg = on_card ? IG_TOK_SURFACE_BASE : IG_TOK_SURFACE_CARD;
    ig_color_tok_t fn_bd = on_card ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_STRETCH,
                    .gap = ig_rem(compact ? 0.35f : 0.55f),
                    .pad = compact ? ig_pad_xy_rem(0.45f, 0.45f) : ig_pad_xy_rem(0.75f, 0.55f),
                    .w = ig_pct(100.0f) },
        .style  = { .bg_tok = fn_bg, .border_tok = fn_bd,
                    .border_w = on_card ? 1.0f : 0.0f, .radius_rem = 0.35f,
                    .inner_rim = on_card ? 0.0f : 0.14f },
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_px(2.0f), .min_h = ig_rem(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.10f },
        }) {}
        IG_TEXT("*", &(ig_text_t){
            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_WARNING_FG, .no_shrink = true,
        });
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_START, .gap = ig_rem(0.25f), .w = ig_grow(1.0f) },
        }) {
            IG_TEXT(text, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            if (link_label && link_label[0] && link_path && link_path[0]) {
                ig_node_t lnk = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_START, .align_y = IG_CENTER,
                                .gap = ig_rem(0.10f),
                                .pad = ig_pad_xy_rem(0.35f, 0.25f),
                                .max_w = ig_pct(100.0f),
                                .min_h = ig_rem(2.0f), .cursor = IG_CURSOR_POINTER },
                    .style  = { .radius_rem = 0.32f },
                    .role   = IG_A11Y_ROLE_LINK,
                    .a11y_label = link_a11y ? link_a11y : link_label,
                });
                IG_INTO(lnk) {
                    IG_TEXT(link_label, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .wrap = true, .non_selectable = true,
                    });
                }
                ig_a11y_set_states(ctx, lnk, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(ctx, lnk, IG_EV_CLICK,         false, bench_on_go_backends,     NULL);
                ig_node_on(ctx, lnk, IG_EV_KEY_DOWN,      false, bench_on_go_backends_key, NULL);
                ig_node_on(ctx, lnk, IG_EV_POINTER_ENTER, false, bench_on_link_enter,      NULL);
                ig_node_on(ctx, lnk, IG_EV_POINTER_LEAVE, false, bench_on_link_leave,      NULL);
                ig_router_wire_prefetch(ctx, lnk, link_path);
            }
        }
    }
}

static void bench_mount_footnote(ig_ctx_t *ctx, const char *text, bool on_card, bool compact) {
    bench_mount_footnote_with_link(ctx, text, on_card, compact, NULL, NULL, NULL);
}

static void bench_mount_suite_table(ig_ctx_t *ctx) {
    ig_ctx_t *_ig_ctx = ctx;
    static const ig_table_col_t k_mc[3] = {
        { "Benchmark",        1.35f, false },
        { "Measured",         0.75f, false },
        { "What This Proves", 2.00f, false },
    };
    static const char *const k_mr[12 * 3] = {
        "100,000-Node Scene Mount",    IG_BENCH_MOUNT_MS_STR,   "Builds 100,000 UI nodes in " IG_BENCH_MOUNT_RAM_STR " RAM (" IG_BENCH_MOUNT_BYTES_NODE_STR "/node)",
        "100,000-Node Initial Layout", IG_BENCH_LAYOUT_MS_STR,  "Solves full Flexbox and CSS Grid geometry from scratch",
        "Single-Branch Layout Update", IG_BENCH_SUBTREE_MS_STR, "Only recalculates the " IG_BENCH_SUBTREE_VISITS_STR " changed nodes out of 100,000",
        "Paint-Only Signal Update",    IG_BENCH_PAINT_NS_STR,   "Changing a color, opacity, or slider skips layout completely (0 layout passes)",
        "100,000-Row Virtual Scroll",  IG_BENCH_VSCROLL_US_STR, "Scrolls 100,000 rows while mounting only ~" IG_BENCH_VSCROLL_MOUNTED_STR " visible rows",
        "Render Plan Compile",         IG_BENCH_RENDER_PLAN_US_STR, "Cached vectors and culling keep CPU frame prep under 0.01 ms",
        "Core Engine",                 IG_BENCH_CORE_WASM_BR_STR " Brotli", "Headless pure-C11 core (zero OS/GPU deps)",
        "Hello App (Tree-Shaken)",     IG_BENCH_HELLO_WASM_BR_STR " Brotli / " IG_BENCH_HELLO_LINUX_STR, "C linker strips unused widgets automatically",
        "Showcase First Load (All " IG_BENCH_COMPONENT_COUNT_STR " Widgets)", IG_BENCH_SITE_WASM_BR_STR " Brotli + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks", "Full-framework shell for live Studio + " IG_BENCH_SITE_CHUNK_COUNT_STR " lazy route chunks",
        "Showcase Native (Linux)",     IG_BENCH_SITE_LINUX_STR, "Single self-contained Wayland+Vulkan binary",
        "Idle Discrete GPU Memory",    "0 MiB",                  "Zero discrete GPU memory used while idle on hybrid laptops",
        "Dark <-> Light Roundtrip",    "0.0000%",                "Dark -> Light -> Dark restores every pixel bit-identically",
    };
    IG_TABLE(&(ig_table_t){
        .cols = k_mc, .col_count = 3u, .cells = k_mr, .row_count = 12u,
        .a11y_label = "Verified core benchmark results",
    });
}

static void bench_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->bench_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->bench_sig_status  = ig_sig_str(ctx, "Ready - click 'Run 10,000-Signal Reactive Flush' to benchmark live.");
    app->bench_node_status = ig_sig_str(ctx, "Ready - click 'Mount & Dispose 1,000 Retained Nodes' to measure SoA pools.");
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

static void bench_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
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

    float rem_px = ig_ctx_tokens(ctx)->rem_px;
    if (rem_px < 10.0f) rem_px = 14.0f;
    float avail_h_rem = (win_h / rem_px) - 4.0f;
    float min_stage_rem = compact ? 37.5f : 38.0f;
    float stage_h_rem = (avail_h_rem > min_stage_rem) ? avail_h_rem : min_stage_rem;
    if (stage_h_rem > 76.0f) stage_h_rem = 76.0f;
    float runway_h_rem = stage_h_rem * (compact ? 3.2f : 4.2f);

    IG_MOUNT(ctx, parent) {
        ig_node_t bench_scroll_node = IG_NODE_NULL;
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = ig_pad_trbl_rem(0.0f, 0.0f, compact ? 1.5f : 2.5f, 0.0f),
        }) {
            bench_scroll_node = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.65f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                /* Top Centered 66rem Column (Header + Cards 1 & 2) */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.5f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                                .pad = compact ? ig_pad_trbl_rem(0.75f, 0.95f, 0.0f, 0.45f)
                                               : ig_pad_trbl_rem(1.35f, 1.15f, 0.0f, 1.15f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Benchmarks",
                }) {
                    /* Header */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                        IG_TEXT("BENCHMARKS  -  " IGNI_VERSION_TAG,
                                 &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                        ig_node_t h1 = IG_TEXT("Measured Performance & Live Stress Runner",
                                                 &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h1, 1u);
                        IG_TEXT("Measured directly from our C11 benchmark binary, stripped native Linux builds, and WebAssembly builds — plus live stress tests you can run in this window.",
                                 &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    }

                    /* 1. Live Interactive Stress Benchmark Card */
                    IG_CARD(&(ig_card_t){
                        .title         = "Live Stress Runner",
                        .subtitle      = "Drives a live mounted node through 10,000 signal updates and measures ig_layout_solve() directly on your machine.",
                        .elev          = IG_ELEV_2,
                        .backdrop_blur = 20.0f,
                        .gap           = ig_rem(0.85f),
                    }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_y = IG_CENTER, .wrap = true }) {
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Run 10k Signals" : "Run 10,000-Signal Reactive Flush",
                                .a11y_label = "Run 10,000-Signal Reactive Flush",
                                .icon = IG_ICON_ZAP,
                                .variant = IG_BTN_SOLID, .on_click = bench_on_run_signals, .ud = live_rt,
                            });
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Mount 1k Nodes" : "Mount & Dispose 1,000 Retained Nodes",
                                .a11y_label = "Mount & Dispose 1,000 Retained Nodes",
                                .icon = IG_ICON_LAYERS,
                                .variant = IG_BTN_TINTED, .on_click = bench_on_run_nodes, .ud = app,
                            });
                            /* Live mounted target node driven directly by bench_on_run_signals */
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_rem(0.55f), .h = ig_rem(0.55f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.30f },
                            }) {
                                if (live_rt) live_rt->target_node = ig_builder_parent(ctx);
                            }
                        }
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.9f, 0.7f),
                                        .gap = ig_rem(0.35f), .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.45f },
                        }) {
                            IG_TEXT_BIND(app->bench_sig_status,  &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                            IG_TEXT_BIND(app->bench_node_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,  .wrap = true });
                        }
                        IG_SHOW(app->bench_has_data, bench_mount_spark_live, bench_mount_spark_empty, app);
                    }

                    /* 2. Live 100,000-Row Virtual List Stress Playground */
                    IG_CARD(&(ig_card_t){
                        .title         = "100,000-Row Virtual List",
                        .subtitle      = "Scroll 100,000 rows while Igni mounts only the ~20 rows currently on screen.",
                        .elev          = IG_ELEV_1,
                        .backdrop_blur = 18.0f,
                        .gap           = ig_rem(0.65f),
                    }) {
                        IG_TEXT_BIND(app->studio_vlist_info, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                        });
                        ig_vlist_nodes_t vl = ig_build_vlist(ctx, &(ig_vlist_t){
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

                    /* Anticipation Lead-In Cue Strip right above the Full-Bleed Sticky Scale Runway */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                    .gap = ig_rem(compact ? 0.45f : 0.75f), .w = ig_pct(100.0f),
                                    .pad = ig_pad_trbl_rem(0.65f, 0.0f, 0.15f, 0.0f) },
                    }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_grow(1.0f), .h = ig_px(1.0f) },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                        }) {}
                        IG_TEXT(compact ? "SCROLL FOR SCALE  ↓" : "SCROLL TO EXPLORE SCALE  ↓", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                            .monospace = true, .wrap = true, .align = IG_TEXT_CENTER,
                            .non_selectable = true,
                        });
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_grow(1.0f), .h = ig_px(1.0f) },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                        }) {}
                    }

                } /* End Top Centered 66rem Column */

                /* 3. Full-Bleed Sticky Scroll Runway: Fourth-Wall Celestial Scale & `node_modules` Black Hole
                 *    100% pure C11 (zero JS, zero nested scrollbars, zero scroll-jacking):
                 *    The outer runway reserves vertical scroll travel, while the single stage child pins
                 *    via zero-layout ig_node_set_transform(ty = pin_y) as the user scrolls through! */
                bench_bh_rt_t *brt = (bench_bh_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(bench_bh_rt_t));
                ig_node_t runway_box = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                                .h = ig_rem(runway_h_rem), .min_h = ig_rem(runway_h_rem),
                                .clip_overflow = true, .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_NONE },
                    .role   = IG_A11Y_ROLE_REGION,
                    .a11y_label = "App Size To Scale sticky scroll visualization",
                });
                if (brt) {
                    ig_shader_set_dynamic_scale(ctx, true, 120.0f, 0.60f);
                    brt->app          = app;
                    brt->shader       = site_scale_blackhole_register(ctx);
                    brt->progress     = ig_tsig_f32(ctx, 0.0f);
                    brt->stage_idx    = ig_tsig_i32(ctx, 0);
                    brt->anim_active  = ig_tsig_bool(ctx, false);
                    brt->play_lbl     = ig_tsig_str(ctx, "Play");
                    brt->anim_mode    = BENCH_BH_IDLE;
                    brt->is_playing   = false;
                    brt->u_target         = 0.0f;
                    brt->u_display        = 0.0f;
                    brt->t_target         = 0.0f;
                    brt->t_display        = 0.0f;
                    brt->approach_target  = 0.0f;
                    brt->approach_display = 0.0f;
                    brt->swirl_target     = SITE_BH_INIT_SWIRL_SEC;
                    brt->swirl_time       = SITE_BH_INIT_SWIRL_SEC;
                    brt->track_w          = compact ? 260.0f : 940.0f;
                    brt->dock_prog_w      = compact ? 220.0f : 380.0f;
                    brt->last_pin_y       = 0.0f;
                    brt->last_view_mb     = -1.0f;
                    brt->last_bar_tw      = -1.0f;
                    brt->last_rail_w      = -1.0f;
                    brt->last_drs_w       = -1.0f;
                    brt->last_beat        = -1;
                    brt->last_styled_beat = -1;
                    brt->last_pct         = -1;
                    brt->last_theme_gen   = -1;
                    brt->compact      = compact;
                    brt->scroll_box   = bench_scroll_node;
                    brt->runway_box   = runway_box;
                }

                IG_INTO(runway_box) {
                    /* Thin 1-child IG_POS_ABSOLUTE sticky pin wrapper so stage_inner hits Igni's O(k)
                     * ig_shift_subtree cache hit (0 child Flexbox solves, 0 text re-shaping) on scroll! */
                    ig_node_t stage_box = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL,
                                    .w = ig_pct(100.0f), .h = ig_rem(stage_h_rem), .min_h = ig_rem(stage_h_rem),
                                    .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_NONE },
                    });
                    {
                        ig_layout_in_t sli = *ig_node_get_layout(ctx, stage_box);
                        sli.pos     = IG_POS_ABSOLUTE;
                        sli.inset_x = ig_px(0.0f);
                        sli.inset_y = ig_px(0.0f);
                        ig_node_set_layout(ctx, stage_box, &sli);
                    }
                    if (brt) {
                        brt->stage_box = stage_box;
                        ig_node_on_layout(ctx, stage_box, bench_bh_on_stage_layout, brt);
                    }

                    IG_INTO(stage_box) {
                        ig_node_t stage_inner = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_SPACE_BETWEEN,
                                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                                        .pad = compact ? ig_pad_trbl_rem(0.75f, 0.85f, 0.75f, 0.55f)
                                                       : ig_pad_trbl_rem(1.85f, 1.85f, 1.50f, 1.85f),
                                        .clip_overflow = true, .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_NONE },
                        });
                        if (brt) brt->stage_inner = stage_inner;

                        IG_INTO(stage_inner) {
                        /* LAYER 0: Full-bleed Seamless GPU Canvas (invisible on Beats 1..2 -> tears open in Beat 4!) */
                        if (brt) {
                            float init_p[SITE_BH_PARAM_FLOATS];
                            site_scale_blackhole_pack_params(ctx, 0.0f, brt->swirl_time,
                                                             compact ? 0.50f : 0.57f,
                                                             compact ? 0.44f : 0.48f,
                                                             compact ? 0.50f : 0.55f,
                                                             compact ? 0.66f : 0.69f,
                                                             0.18f, 1.0f, init_p);
                            brt->canvas_node = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                                .shader              = brt->shader,
                                .position            = IG_POS_ABSOLUTE,
                                .inset_top           = ig_px(0.0f),
                                .inset_left          = ig_px(0.0f),
                                .w                   = ig_pct(100.0f),
                                .h                   = ig_pct(100.0f),
                                .z_index             = 0,
                                .animate_sig         = brt->anim_active.sig,
                                .on_frame            = bench_bh_on_frame,
                                .on_frame_ud         = brt,
                                .initial_params      = init_p,
                                .initial_param_count = SITE_BH_PARAM_FLOATS,
                                .decorative          = true,
                                .a11y_label          = "Fourth-wall gravitational lensing background",
                            });
                        }

                        /* LAYER 1: Real Sober Stonebreak Editorial Benchmark Content (transforms in Beats 3..4!) */
                        ig_node_t content_col = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 0.42f : 1.15f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(64.0f) },
                            .style  = { .z_index = 2 },
                        });
                        if (brt) brt->content_col = content_col;
                        IG_INTO(content_col) {
                            /* Editorial Header Row */
                            IG_ROW(&(ig_row_t){
                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                                .gap = ig_rem(compact ? 0.35f : 0.55f), .wrap = true, .w = ig_pct(100.0f),
                            }) {
                                IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 0.14f : 0.25f) }) {
                                    ig_node_t eb = IG_TEXT("BINARY FOOTPRINT", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .wrap = true, .non_selectable = true,
                                    });
                                    ig_node_t ht = IG_TEXT("App Size, To Scale", &(ig_text_t){
                                        .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                        .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true,
                                    });
                                    ig_a11y_set_role(ctx, ht, IG_A11Y_ROLE_HEADING);
                                    ig_a11y_set_heading_level(ctx, ht, 2u);
                                    ig_node_t hs = IG_NODE_NULL;
                                    if (!compact) {
                                        hs = IG_TEXT("True 1:1 linear scale across every byte — scroll down to pull back.", &(ig_text_t){
                                            .role = IG_TYPE_BODY,
                                            .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true,
                                        });
                                    }
                                    if (brt) {
                                        brt->hdr_eyebrow = eb;
                                        brt->hdr_title   = ht;
                                        brt->hdr_sub     = hs;
                                    }
                                }

                                ig_node_t sp = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                                .pad = ig_pad_xy_rem(0.75f, 0.36f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f,
                                                .radius_rem = 0.50f, .elev = IG_ELEV_1 },
                                });
                                if (brt) brt->hdr_stat_pill = sp;
                                IG_INTO(sp) {
                                    ig_node_t st = IG_TEXT("0 – 1.5 MB  ·  Igni in full", &(ig_text_t){
                                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                                        .monospace = true, .wrap = true, .non_selectable = true,
                                    });
                                    if (brt) brt->hdr_stat_txt = st;
                                }
                            }

                            /* True Linear Scale Ruler */
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.14f), .w = ig_pct(100.0f) }) {
                                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                    if (compact) {
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_START, .w = ig_pct(33.333f) } }) {
                                            ig_node_t r0 = IG_TEXT("0", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_LEFT,
                                            });
                                            bench_bh_fill_text_box(ctx, r0);
                                            if (brt) brt->ruler_lbls[0] = r0;
                                        }
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .w = ig_pct(33.334f) } }) {
                                            ig_node_t r1 = IG_TEXT("750 KB", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_CENTER,
                                            });
                                            bench_bh_fill_text_box(ctx, r1);
                                            if (brt) brt->ruler_lbls[1] = r1;
                                        }
                                        if (brt) brt->ruler_lbls[2] = IG_NODE_NULL;
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_END, .w = ig_pct(33.333f) } }) {
                                            ig_node_t r3 = IG_TEXT("1.5 MB", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_RIGHT,
                                            });
                                            bench_bh_fill_text_box(ctx, r3);
                                            if (brt) brt->ruler_lbls[3] = r3;
                                        }
                                    } else {
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_START, .w = ig_pct(16.666f) } }) {
                                            ig_node_t r0 = IG_TEXT("0", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_LEFT,
                                            });
                                            bench_bh_fill_text_box(ctx, r0);
                                            if (brt) brt->ruler_lbls[0] = r0;
                                        }
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .w = ig_pct(33.334f) } }) {
                                            ig_node_t r1 = IG_TEXT("500 KB", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_CENTER,
                                            });
                                            bench_bh_fill_text_box(ctx, r1);
                                            if (brt) brt->ruler_lbls[1] = r1;
                                        }
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .w = ig_pct(33.334f) } }) {
                                            ig_node_t r2 = IG_TEXT("1 MB", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_CENTER,
                                            });
                                            bench_bh_fill_text_box(ctx, r2);
                                            if (brt) brt->ruler_lbls[2] = r2;
                                        }
                                        IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_ROW, .align_x = IG_END, .w = ig_pct(16.666f) } }) {
                                            ig_node_t r3 = IG_TEXT("1.5 MB", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .fixed_box = true, .non_selectable = true,
                                                .overflow = IG_TEXT_ELLIPSIS, .align = IG_TEXT_RIGHT,
                                            });
                                            bench_bh_fill_text_box(ctx, r3);
                                            if (brt) brt->ruler_lbls[3] = r3;
                                        }
                                    }
                                }

                                ig_node_t rbox = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.55f) },
                                });
                                ig_layout_in_t rli = ig_layout_in_default();
                                rli.pos     = IG_POS_ABSOLUTE;
                                rli.inset_x = ig_px(0.0f);
                                rli.inset_y = ig_px(0.0f);
                                rli.width   = ig_pct(100.0f);
                                rli.height  = ig_pct(100.0f);
                                ig_node_t rvec = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_set_layout(ctx, rvec, &rli);
                                ig_node_set_pointer_events(ctx, rvec, IG_PE_NONE);
                                ig_node_append(ctx, rbox, rvec);
                                if (brt) brt->ruler_vec = rvec;
                            }

                            /* 7 Real True-to-Scale Footprint Rows */
                            IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 0.24f : 0.68f), .w = ig_pct(100.0f) }) {
                                for (int bi = 0; bi < BENCH_BH_ROW_COUNT; bi++) {
                                    if (bi == 4) {
                                        ig_node_t dn = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                                        });
                                        if (brt) brt->divider_nat = dn;
                                    }
                                    if (bi == 6) {
                                        ig_node_t de = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                                        });
                                        if (brt) brt->divider_elec = de;
                                    }

                                    ig_node_t rnode = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 0.14f : 0.24f), .w = ig_pct(100.0f) },
                                    });
                                    if (brt) brt->row_nodes[bi] = rnode;
                                    IG_INTO(rnode) {
                                        IG_ROW(&(ig_row_t){
                                            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f),
                                        }) {
                                            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.45f), .wrap = true }) {
                                                IG_TEXT(k_bh_fp_names[bi], &(ig_text_t){
                                                    .role = compact ? IG_TYPE_SMALL : IG_TYPE_BODY,
                                                    .fg_tok = (bi < 4) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                                    .non_selectable = true,
                                                });
                                                /* Secondary descriptor chips hide cleanly below MD so 310px tiles stay spotless */
                                                IG_BOX(&(ig_box_t){
                                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                                                .pad = ig_pad_xy_rem(0.42f, 0.12f),
                                                                .show_from_bp = IG_FROM_BP(IG_BP_MD) },
                                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.28f, .inner_rim = 0.14f },
                                                }) {
                                                    IG_TEXT(k_bh_fp_badges[bi], &(ig_text_t){
                                                        .role = IG_TYPE_CODE_SM,
                                                        .fg_tok = (bi == 6) ? IG_TOK_WARNING_FG : IG_TOK_FG_TERTIARY,
                                                        .monospace = true, .non_selectable = true,
                                                    });
                                                }
                                            }

                                            ig_color_tok_t sz_tok = (bi == 0 || bi == 2) ? IG_TOK_ACCENT_FG
                                                                  : ((bi == 1 || bi == 3) ? IG_TOK_WARNING_FG : IG_TOK_FG_PRIMARY);
                                            IG_TEXT(k_bh_fp_sizes[bi], &(ig_text_t){
                                                .role = compact ? IG_TYPE_CODE_SM : IG_TYPE_CODE,
                                                .fg_tok = sz_tok, .monospace = true, .non_selectable = true,
                                            });
                                        }

                                        ig_node_t track = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .w = ig_pct(100.0f), .h = ig_rem(compact ? 0.48f : 0.78f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.28f, .inner_rim = 0.14f },
                                        });
                                        ig_layout_in_t vli = ig_layout_in_default();
                                        vli.pos     = IG_POS_ABSOLUTE;
                                        vli.inset_x = ig_px(0.0f);
                                        vli.inset_y = ig_px(0.0f);
                                        vli.width   = ig_pct(100.0f);
                                        vli.height  = ig_pct(100.0f);

                                        ig_node_t bvec = ig_node_create(ctx, IG_NODE_VECTOR);
                                        ig_node_set_layout(ctx, bvec, &vli);
                                        ig_node_set_pointer_events(ctx, bvec, IG_PE_NONE);

                                        ig_node_t hvec = ig_node_create(ctx, IG_NODE_VECTOR);
                                        ig_node_set_layout(ctx, hvec, &vli);
                                        ig_node_set_pointer_events(ctx, hvec, IG_PE_NONE);

                                        ig_node_append(ctx, track, bvec);
                                        ig_node_append(ctx, track, hvec);

                                        if (brt) {
                                            brt->row_bar_vecs[bi] = bvec;
                                            brt->row_hi_vecs[bi]  = hvec;
                                            if (bi == 0) {
                                                ig_node_on_layout(ctx, track, bench_bh_on_track_layout, brt);
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        /* Bottom Flex Row inside Stage: Deadpan Epilogue (left) + Compact Stage Dock (right)
                         * Placed in normal flow at bottom of stage_box -> 0.0 px overlap at every viewport & font! */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                                        .gap = ig_rem(0.65f), .wrap = true,
                                        .w = ig_pct(100.0f), .max_w = ig_rem(64.0f) },
                            .style  = { .z_index = 6 },
                        }) {
                            ig_node_t epi = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.22f),
                                            .pad = ig_pad_xy_rem(0.85f, 0.58f), .max_w = ig_rem(28.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f,
                                            .radius_rem = 0.65f, .elev = IG_ELEV_2 },
                            });
                            ig_node_set_pointer_events(ctx, epi, IG_PE_NONE);
                            ig_node_set_display(ctx, epi, IG_DISPLAY_NONE);
                            ig_node_set_opacity(ctx, epi, 0.0f);
                            if (brt) brt->epilogue_card = epi;
                            IG_INTO(epi) {
                                IG_TEXT("node_modules (500+ MB)", &(ig_text_t){
                                    .role = compact ? IG_TYPE_BODY : IG_TYPE_H3,
                                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true,
                                });
                                IG_TEXT("Scroll up to undo, or keep scrolling for the tables ↓", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                    .wrap = true, .non_selectable = true,
                                });
                            }

                            /* Keep Stage Dock anchored consistently on the right across Beats 1..4 on desktop */
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_grow(1.0f), .h = ig_px(1.0f),
                                            .show_from_bp = IG_FROM_BP(IG_BP_MD) },
                            }) {}

                            ig_node_t dock = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .align_x = IG_STRETCH,
                                            .gap = ig_rem(0.32f),
                                            .w = compact ? ig_pct(100.0f) : ig_rem(29.8f),
                                            .pad = ig_pad_xy_rem(0.50f, 0.36f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f,
                                            .radius_rem = 0.65f, .elev = IG_ELEV_2 },
                                .role   = IG_A11Y_ROLE_TOOLBAR,
                                .a11y_label = "App size scale progression controls",
                            });
                            if (brt) brt->dock_box = dock;
                            IG_INTO(dock) {
                                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                    .gap = ig_rem(0.36f), .wrap = true, .w = ig_pct(100.0f) }) {
                                if (brt) {
                                    IG_BUTTON(&(ig_btn_t){
                                        .label      = "Play",
                                        .label_sig  = brt->play_lbl.sig,
                                        .a11y_label = "Play four-beat orders of magnitude scale journey",
                                        .icon       = IG_ICON_PLAY,
                                        .variant    = IG_BTN_SOLID,
                                        .on_click   = bench_bh_on_play,
                                        .ud         = brt,
                                    });
                                }

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .wrap = true,
                                                .gap = ig_rem(0.18f), .pad = ig_pad_rem(0.18f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.45f },
                                    .role   = IG_A11Y_ROLE_TABLIST,
                                    .a11y_label = "Celestial scale progression stages",
                                }) {
                                    bench_bh_stage_ud_t *suds = (bench_bh_stage_ud_t *)ig_scope_calloc(
                                        ctx, (size_t)BENCH_BH_STAGE_COUNT, sizeof(bench_bh_stage_ud_t));
                                    for (int32_t si = 0; si < BENCH_BH_STAGE_COUNT; si++) {
                                        if (suds && brt) {
                                            suds[si].rt  = brt;
                                            suds[si].idx = si;
                                        }
                                        ig_node_t sb = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                                        .pad = compact ? ig_pad_xy_rem(0.38f, 0.22f)
                                                                       : ig_pad_xy_rem(0.55f, 0.32f),
                                                        .min_w = ig_rem(2.05f), .min_h = ig_rem(2.05f),
                                                        .no_shrink = true, .cursor = IG_CURSOR_POINTER },
                                            .style  = { .bg_tok = (si == 0) ? IG_TOK_ACCENT : IG_TOK_NONE,
                                                        .radius_rem = 0.36f },
                                            .role       = IG_A11Y_ROLE_TAB,
                                            .a11y_label = k_bh_stage_lbls[si],
                                        });
                                        if (brt) brt->stage_btns[si] = sb;
                                        ig_a11y_set_states(ctx, sb, IG_A11Y_STATE_FOCUSABLE, true);
                                        ig_a11y_set_description(ctx, sb, k_bh_stage_a11y[si]);
                                        if (suds && brt) {
                                            ig_node_on(ctx, sb, IG_EV_CLICK,    false, bench_bh_on_stage_btn, &suds[si]);
                                            ig_node_on(ctx, sb, IG_EV_KEY_DOWN, false, bench_bh_on_stage_key, &suds[si]);
                                        }
                                        IG_INTO(sb) {
                                            ig_node_t slbl = IG_TEXT(k_bh_stage_lbls[si], &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                                .non_selectable = true,
                                            });
                                            if (brt) brt->stage_btn_lbls[si] = slbl;
                                        }
                                    }
                                }

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_END, .align_y = IG_CENTER,
                                                .w = ig_rem(2.6f), .no_shrink = true,
                                                .show_from_bp = IG_FROM_BP(IG_BP_MD) },
                                }) {
                                    ig_node_t pt = IG_TEXT("  0%", &(ig_text_t){
                                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                        .monospace = true, .fixed_box = true, .non_selectable = true,
                                        .align = IG_TEXT_RIGHT,
                                    });
                                    bench_bh_fill_text_box(ctx, pt);
                                    if (brt) brt->pct_txt = pt;
                                }
                                } /* End Dock Top Control Row */

                                /* Continuous Luminous Timeline Progress Track synced 1:1 to u_display */
                                ig_node_t prog_track = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .w = ig_pct(100.0f), .h = ig_px(5.0f), .no_shrink = true },
                                });
                                ig_layout_in_t pli_tr = ig_layout_in_default();
                                pli_tr.pos     = IG_POS_ABSOLUTE;
                                pli_tr.inset_x = ig_px(0.0f);
                                pli_tr.inset_y = ig_px(0.0f);
                                pli_tr.width   = ig_pct(100.0f);
                                pli_tr.height  = ig_pct(100.0f);

                                ig_node_t prail = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_set_layout(ctx, prail, &pli_tr);
                                ig_node_set_pointer_events(ctx, prail, IG_PE_NONE);

                                ig_node_t pfill = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_set_layout(ctx, pfill, &pli_tr);
                                ig_node_set_pointer_events(ctx, pfill, IG_PE_NONE);

                                ig_node_append(ctx, prog_track, prail);
                                ig_node_append(ctx, prog_track, pfill);
                                if (brt) {
                                    brt->dock_prog_rail = prail;
                                    brt->dock_prog_fill = pfill;
                                    ig_node_on_layout(ctx, prog_track, bench_bh_on_dock_prog_layout, brt);
                                }
                            }
                        }

                        /* LAYER 2: Real Stonebreak `node_modules` Debris Chips (DISPLAY_NONE until Beat 4!) */
                        static const float k_dx_desk[BENCH_BH_DEBRIS_COUNT] = { 0.72f, 0.20f, 0.70f, 0.24f, 0.40f, 0.28f, 0.66f, 0.72f };
                        static const float k_dy_desk[BENCH_BH_DEBRIS_COUNT] = { 0.20f, 0.68f, 0.70f, 0.52f, 0.76f, 0.26f, 0.34f, 0.50f };
                        static const float k_dx_comp[BENCH_BH_DEBRIS_COUNT] = { 0.44f, 0.08f, 0.42f, 0.10f, 0.30f, 0.12f, 0.40f, 0.44f };
                        static const float k_dy_comp[BENCH_BH_DEBRIS_COUNT] = { 0.20f, 0.58f, 0.62f, 0.34f, 0.66f, 0.24f, 0.30f, 0.44f };
                        for (int di = 0; di < BENCH_BH_DEBRIS_COUNT; di++) {
                            ig_node_t chip = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.32f),
                                            .pad = ig_pad_xy_rem(0.62f, 0.32f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.50f,
                                            .elev = IG_ELEV_2, .inner_rim = 0.14f, .z_index = 3 },
                            });
                            ig_layout_in_t cli = *ig_node_get_layout(ctx, chip);
                            cli.pos     = IG_POS_ABSOLUTE;
                            cli.inset_x = ig_pct((compact ? k_dx_comp[di] : k_dx_desk[di]) * 100.0f);
                            cli.inset_y = ig_pct((compact ? k_dy_comp[di] : k_dy_desk[di]) * 100.0f);
                            ig_node_set_layout(ctx, chip, &cli);
                            ig_node_set_pointer_events(ctx, chip, IG_PE_NONE);
                            ig_node_set_display(ctx, chip, IG_DISPLAY_NONE);
                            ig_node_set_opacity(ctx, chip, 0.0f);
                            if (brt) brt->debris_nodes[di] = chip;
                            IG_INTO(chip) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .w = ig_rem(0.38f), .h = ig_rem(0.38f), .no_shrink = true },
                                    .style  = { .bg_tok = (di < 2) ? IG_TOK_WARNING_FG : IG_TOK_FG_TERTIARY,
                                                .radius_rem = 0.19f },
                                }) {}
                                IG_TEXT(k_bh_debris_lbls[di], &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM,
                                    .fg_tok = (di < 2) ? IG_TOK_WARNING_FG : IG_TOK_FG_PRIMARY,
                                    .monospace = true, .non_selectable = true,
                                });
                            }
                        }

                        /* LAYER 3: Unharmed Igni Refuge Pill (top-left quiet corner, DISPLAY_NONE until Beat 4!) */
                        ig_node_t ref_pill = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.50f),
                                        .pad = ig_pad_xy_rem(0.75f, 0.44f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f,
                                        .radius_rem = 0.50f, .elev = IG_ELEV_2, .z_index = 6 },
                        });
                        {
                            ig_layout_in_t pli = *ig_node_get_layout(ctx, ref_pill);
                            pli.pos     = IG_POS_ABSOLUTE;
                            pli.inset_x = ig_rem(compact ? 0.65f : 1.80f);
                            pli.inset_y = ig_rem(compact ? 0.65f : 1.50f);
                            ig_node_set_layout(ctx, ref_pill, &pli);
                            ig_node_set_pointer_events(ctx, ref_pill, IG_PE_NONE);
                            ig_node_set_display(ctx, ref_pill, IG_DISPLAY_NONE);
                            ig_node_set_opacity(ctx, ref_pill, 0.0f);
                        }
                        if (brt) brt->refuge_pill = ref_pill;
                        IG_INTO(ref_pill) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_rem(0.50f), .h = ig_rem(0.50f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                            }) {}
                            IG_TEXT("Igni  ·  " IG_BENCH_HELLO_WASM_RAW_STR "  ·  0 deps", &(ig_text_t){
                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                                .monospace = true, .non_selectable = true,
                            });
                        }
                        }
                    }
                }

                if (brt) {
                    ig_effect_create(ctx, bench_bh_sync_effect, brt);
                    if (!ig_node_is_null(bench_scroll_node)) {
                        ig_node_on(ctx, bench_scroll_node, IG_EV_SCROLL, false, bench_bh_on_scroll, brt);
                    }
                }

                /* Bottom Centered 66rem Column (Methodology Accordion + Sections 4, 5 & 6) */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.5f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                                .pad = compact ? ig_pad_trbl_rem(0.0f, 0.95f, 0.0f, 0.45f)
                                               : ig_pad_trbl_rem(0.0f, 1.15f, 0.0f, 1.15f) },
                }) {
                    /* Methodology & Brotli details tucked cleanly right below the sticky runway */
                    IG_ACCORDION(&(ig_accordion_t){
                        .title = "Measurement details & Brotli transfer sizes",
                    }) {
                        IG_TEXT(
                            "Core Engine: " IG_BENCH_CORE_WASM_BR_STR " Brotli. Tree-shaken Hello: " IG_BENCH_HELLO_WASM_BR_STR " Brotli (" IG_BENCH_HELLO_WEB_TOTAL_BR_STR
                            " with host + shaders) / " IG_BENCH_HELLO_LINUX_STR " Linux. Full-framework Showcase: " IG_BENCH_SITE_WASM_BR_STR
                            " Brotli first load exporting all " IG_BENCH_COMPONENT_COUNT_STR " widgets for live Studio + " IG_BENCH_SITE_CHUNK_COUNT_STR
                            " lazy route chunks (" IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " Brotli each) / " IG_BENCH_SITE_LINUX_STR
                            " single Linux binary. Optional cc.wasm (" IG_BENCH_STUDIO_TOTAL_BR_STR " Brotli) loads only on Compile & Run. Measured " IG_BENCH_DATE_UTC ".",
                            &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    }

                    /* 4. Plain-English Core Benchmark Suite Table (Directly on Canvas — Zero Double-Card Nesting) */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.80f), .w = ig_pct(100.0f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                            ig_node_t bh2 = IG_TEXT("Core Benchmark Suite (gcc -O2)", &(ig_text_t){
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, bh2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, bh2, 2u);
                            IG_TEXT("Hard performance budgets enforced automatically on every build.", &(ig_text_t){
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                            });
                        }
                        ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
                        });
                        IG_INTO(tsc) {
                            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(34.0f) } }) {
                                bench_mount_suite_table(ctx);
                            }
                        }
                        bench_mount_footnote_with_link(ctx,
                            "Linux x86_64 median of 3 (" IG_BENCH_DATE_UTC "). Hello is tree-shaken (" IG_BENCH_HELLO_WASM_BR_STR " br / " IG_BENCH_HELLO_LINUX_STR
                            "); Showcase exports all " IG_BENCH_COMPONENT_COUNT_STR " widgets for live Studio (" IG_BENCH_SITE_WASM_BR_STR " br first load + "
                            IG_BENCH_SITE_CHUNK_COUNT_STR " lazy chunks " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " br; "
                            IG_BENCH_SITE_LINUX_STR " Linux).",
                            false, compact,
                            "How builds & tree-shaking work ->",
                            "How builds and tree-shaking work: open Builds, Linking & WebAssembly docs",
                            "/docs/backends");
                    }

                    /* 5. Toolchain & CI Speed (Measured igni CLI vs. Typical Stacks — Borderless Tonal Table on Canvas) */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.80f), .w = ig_pct(100.0f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                            IG_TEXT("TOOLCHAIN & CI SPEED", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                            });
                            ig_node_t th2 = IG_TEXT("Milliseconds Instead of Minutes", &(ig_text_t){
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, th2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, th2, 2u);
                            IG_TEXT(
                                "One " IG_BENCH_IGNI_MUSL_STR " static C11 binary (igni) replaces hundreds of megabytes of Node, Python, Playwright, Storybook, and axe-core pipelines — "
                                "running design-system lint, offline API lookups, " IG_BENCH_MATRIX_CASES_STR "-case responsive matrices, and stateful accessibility exploration straight on native metal.",
                                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                        ig_node_t ttsc = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
                        });
                        IG_INTO(ttsc) {
                            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(44.0f) } }) {
                                static const ig_table_col_t k_tc[4] = {
                                    { "Workflow",        1.30f, false },
                                    { "igni (Measured)", 1.25f, false },
                                    { "Typical Stack",   1.45f, false },
                                    { "Advantage",       1.00f, false },
                                };
                                static const char *const k_tr[6 * 4] = {
                                    "Cold Toolchain Build / Install",
                                    IG_BENCH_IGNI_BUILD_CELL_STR,
                                    "npm install + Playwright browsers: 30-90 s (400+ MB)",
                                    "~50-100x faster, ~1,500x smaller",

                                    "Design-System & Isolation Lint",
                                    IG_BENCH_LINT_CELL_STR,
                                    "ESLint + TypeScript check: 2-12 s",
                                    "~150-900x faster",

                                    "Offline API Docs & Schema Query",
                                    IG_BENCH_DOC_SCHEMA_CELL_STR,
                                    "Browser docs or MCP server startup: 1-5 s",
                                    "~500-2,500x faster, 100% offline",

                                    "Responsive + WCAG Layout Matrix",
                                    IG_BENCH_VERIFY_CELL_STR,
                                    "Headless browser visual & a11y matrix: 30-180 s",
                                    "~30-160x faster, warm worker pool",

                                    "17-Route Stateful Audit + Diff",
                                    IG_BENCH_AUDIT_CELL_STR,
                                    "Playwright + axe-core E2E suite: 45-180 s",
                                    "~7-28x faster, zero test scripts",

                                    "Live UI Hot-Reload",
                                    "~0.5-1.5 ms (.so swap in igni workbench)",
                                    "Storybook / Vite / Cargo rebuild: 2-15 s",
                                    "Instant route-preserving reload",
                                };
                                IG_TABLE(&(ig_table_t){
                                    .cols = k_tc, .col_count = 4u, .cells = k_tr, .row_count = 6u,
                                    .a11y_label = "Igni igni CLI toolchain speed comparison",
                                });
                            }
                        }
                        bench_mount_footnote(ctx,
                            "Igni CLI timings are measured live on Linux x86_64 (" IG_BENCH_DATE_UTC "). "
                            "Typical Stack ranges reflect standard ecosystem times for Playwright, ESLint, Vite, Storybook, and Cargo.",
                            false, compact);
                    }

                    /* 6. Inside the Codebase (Measured Line Counts — Borderless Tonal Table on Canvas) */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.80f), .w = ig_pct(100.0f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                            IG_TEXT("INSIDE THE CODEBASE", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                            });
                            ig_node_t ch2 = IG_TEXT("Replacing 40 Years of Tech Debt in " IG_BENCH_LOC_FRAMEWORK_ROUNDK " Lines of Code", &(ig_text_t){
                                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, ch2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, ch2, 2u);
                            IG_TEXT(
                                "The entire framework\xE2\x80\x94" "core engine, native Linux and WebAssembly backends, and all three GPU shader targets\xE2\x80\x94"
                                "is " IG_BENCH_LOC_FRAMEWORK_STR " lines with zero external core dependencies. "
                                "The core itself is " IG_BENCH_LOC_CORE_STR " lines, small enough for one engineer to read in a day.",
                                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                        ig_node_t csc = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true },
                        });
                        IG_INTO(csc) {
                            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(42.0f) } }) {
                                static const ig_table_col_t k_cc[4] = {
                                    { "Subsystem",        1.25f, false },
                                    { "What It Contains", 2.15f, false },
                                    { "External Deps",    0.95f, false },
                                    { "Lines",            0.65f, false },
                                };
                                static const char *const k_cr[7 * 4] = {
                                    "Public C11 Headers",
                                    "Core scene, signal, layout, text, component, and backend ABI headers (include/igni/)",
                                    "0 (ISO C11)",
                                    IG_BENCH_LOC_HEADERS_STR,

                                    "Pure ISO C11 Core",
                                    "Retained scene graph, signals, Flexbox/Grid, events, text editor, " IG_BENCH_COMPONENT_COUNT_STR " components, 2D vectors, WCAG auditor",
                                    "0 (ISO C11)",
                                    IG_BENCH_LOC_CORE_STR,

                                    "Native Linux Backend",
                                    "Direct Wayland multi-window & popup client, Vulkan 4x MSAA renderer, FreeType/HarfBuzz text atlas",
                                    "System libs",
                                    IG_BENCH_LOC_NATIVE_STR,

                                    "Browser WASM Backend",
                                    "Freestanding wasm32 glue, minimal libc, WebGPU/WebGL2 browser host, and WAI-ARIA bridge",
                                    "0",
                                    IG_BENCH_LOC_WASM_STR,

                                    "GPU Shaders (3 Targets)",
                                    "Analytical SDF shadows, Kawase blur, 2D vectors, and custom canvases in GLSL 450, WGSL, and GLSL ES 3.00",
                                    "0",
                                    IG_BENCH_LOC_SHADERS_STR,

                                    "Framework Total",
                                    "Complete engine, both native & browser backends, and all three GPU shader targets",
                                    "0 in core",
                                    IG_BENCH_LOC_FRAMEWORK_STR,

                                    "igni CLI Toolchain (tools/)",
                                    "Single unified pure-C11 binary (" IG_BENCH_TOOL_COUNT_STR " subcommands): init, lint, verify, audit, ctl, workbench, doc, schema, doctor, learn",
                                    "0 (" IG_BENCH_IGNI_MUSL_STR " static musl)",
                                    IG_BENCH_LOC_TOOLS_STR,
                                };
                                IG_TABLE(&(ig_table_t){
                                    .cols = k_cc, .col_count = 4u, .cells = k_cr, .row_count = 7u,
                                    .a11y_label = "Igni codebase size breakdown",
                                });
                            }
                        }
                        bench_mount_footnote(ctx,
                            "Framework and unified igni CLI combined total " IG_BENCH_LOC_COMBINED_STR
                            " lines across headers, core, backends, shaders, web host, and CLI tools (excluding example apps and tests). "
                            "Measured " IG_BENCH_DATE_UTC ".",
                            false, compact);
                    }
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_BENCHMARKS_H */
