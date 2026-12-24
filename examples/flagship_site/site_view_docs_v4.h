#ifndef IGNI_FLAGSHIP_SITE_VIEW_DOCS_V4_H
#define IGNI_FLAGSHIP_SITE_VIEW_DOCS_V4_H

#include "site_state.h"
#include "site_art_gen.h"

/* ==================== Phase 3B: Interactive Playgrounds for Docs Ch. 15 & Ch. 16 ====================
 *   Ch. 15 (async-data)    : Real ig_resource_t + scope-owned simulated async fetch, stale-while-revalidate,
 *                            monotonic generation token cancellation, Skeleton, Spinner, Alert & EmptyState.
 *   Ch. 16 (platform-apis) : Pure-C11 Temporal calendar arithmetic (end-of-month clamp, ISO week, days between)
 *                            + live hardware blurred GPU Image preview.
 */

/* -------------------- Ch. 15: Simulated Async Resource Playground -------------------- */

typedef struct {
    char     region[32];
    char     build_sha[24];
    int32_t  p50_us;
    int32_t  p99_us;
    uint32_t seq;
} doc_async_payload_t;

typedef struct doc_async_rt {
    site_app_t    *app;
    ig_resource_t *res;
    ig_sig_t       log_sig;
    bool           next_should_fail;
    uint32_t       next_delay_ms;
    uint32_t       seq;
    uint32_t       discarded_count;
} doc_async_rt_t;

typedef struct {
    doc_async_rt_t *rt;
    ig_res_req_t    req;
    bool            fail;
    uint32_t        seq;
} doc_async_job_t;

static void doc_async_free_payload(void *data, void *ud) {
    (void)ud;
    free(data);
}

static void doc_async_on_timer(ig_ctx_t *ctx, void *ud) {
    doc_async_job_t *job = (doc_async_job_t *)ud;
    if (!job || !job->rt) {
        free(job);
        return;
    }
    doc_async_rt_t *rt = job->rt;
    bool stale = (rt->res && ig_resource_active_token(rt->res) != job->req.token);

    if (job->fail) {
        bool applied = ig_resource_reject(job->req, "HTTP 503: upstream telemetry node timed out (simulated)");
        if (!applied) rt->discarded_count++;
        char msg[144];
        snprintf(msg, sizeof(msg),
                 "Request #%u (token %llu) %s  |  Stale discarded: %u",
                 (unsigned)job->seq, (unsigned long long)job->req.token,
                 applied ? "rejected -> IG_RES_ERROR" : "discarded (stale token)",
                 (unsigned)rt->discarded_count);
        ig_sig_set_str(ctx, rt->log_sig, msg);
    } else {
        doc_async_payload_t *pl = (doc_async_payload_t *)calloc(1u, sizeof(doc_async_payload_t));
        if (pl) {
            static const char *const k_regs[4] = { "us-east-1", "eu-central", "ap-northeast", "us-west-2" };
            static const char *const k_shas[4] = { "9107834", "b05f475", "3b530aa", "8d667f3" };
            snprintf(pl->region, sizeof(pl->region), "%s", k_regs[job->seq % 4u]);
            snprintf(pl->build_sha, sizeof(pl->build_sha), "%s", k_shas[job->seq % 4u]);
            pl->p50_us = 180 + (int32_t)((job->seq * 23u) % 90u);
            pl->p99_us = 540 + (int32_t)((job->seq * 67u) % 210u);
            pl->seq    = job->seq;
            bool applied = ig_resource_resolve(job->req, pl, doc_async_free_payload, NULL);
            if (!applied || stale) {
                rt->discarded_count++;
            }
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "Request #%u (token %llu) %s  |  Stale discarded: %u",
                     (unsigned)job->seq, (unsigned long long)job->req.token,
                     applied ? "resolved -> IG_RES_READY" : "auto-discarded (stale token freed cleanly)",
                     (unsigned)rt->discarded_count);
            ig_sig_set_str(ctx, rt->log_sig, msg);
        }
    }
    free(job);
}

static void doc_async_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt) return;
    doc_async_job_t *job = (doc_async_job_t *)calloc(1u, sizeof(doc_async_job_t));
    if (!job) {
        ig_resource_reject(req, "Out of memory");
        return;
    }
    rt->seq++;
    job->rt   = rt;
    job->req  = req;
    job->fail = rt->next_should_fail;
    job->seq  = rt->seq;
    uint32_t delay = rt->next_delay_ms > 0u ? rt->next_delay_ms : 420u;
    char msg[144];
    snprintf(msg, sizeof(msg),
             "Dispatched request #%u (token %llu, %ums delay)...",
             (unsigned)job->seq, (unsigned long long)req.token, (unsigned)delay);
    ig_sig_set_str(ctx, rt->log_sig, msg);
    ig_timer_after(ctx, delay, doc_async_on_timer, job);
}

static void doc_async_on_fetch_ok(ig_ev_t *ev, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    rt->next_should_fail = false;
    rt->next_delay_ms    = 420u;
    ig_resource_refetch(ev->ctx, rt->res);
}

static void doc_async_on_fetch_err(ig_ev_t *ev, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    rt->next_should_fail = true;
    rt->next_delay_ms    = 360u;
    ig_resource_refetch(ev->ctx, rt->res);
}

static void doc_async_on_race_3(ig_ev_t *ev, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    /* Fire 3 overlapping fetches where the FIRST is slowest (750ms) and LAST is fastest (220ms).
     * Tokens #1 and #2 are automatically discarded when they complete out of order! */
    rt->next_should_fail = false;
    rt->next_delay_ms    = 750u;
    ig_resource_refetch(ev->ctx, rt->res);
    rt->next_delay_ms    = 480u;
    ig_resource_refetch(ev->ctx, rt->res);
    rt->next_delay_ms    = 220u;
    ig_resource_refetch(ev->ctx, rt->res);
}

static void doc_async_on_cancel(ig_ev_t *ev, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    ig_resource_cancel(ev->ctx, rt->res);
    ig_sig_set_str(ev->ctx, rt->log_sig, "Cancelled active request token — late completions will be dropped.");
}

static void doc_async_mount_idle(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_EMPTY_STATE(&(ig_empty_state_t){
            .icon         = IG_ICON_ZAP,
            .title        = "Resource is IG_RES_IDLE",
            .description  = "Trigger a simulated async fetch to observe LOADING -> READY -> REFRESHING transitions.",
            .action_label = "Fetch Cluster Snapshot",
            .action_icon  = IG_ICON_ZAP,
            .on_action    = doc_async_on_fetch_ok,
            .ud           = rt,
            .a11y_label   = "Async resource idle state",
        });
    }
}

static void doc_async_mount_loading(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    ig_sig_t loading_sig = rt && rt->res ? ig_resource_loading_sig(rt->res) : IG_SIG_NULL;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .w = ig_pct(100.0f) }) {
            IG_SPINNER(&(ig_spinner_t){
                .size_rem   = 1.5f,
                .tone       = IG_TONE_ACCENT,
                .label      = "IG_RES_LOADING — fetching cluster telemetry...",
                .active_sig = loading_sig,
            });
            IG_SKELETON(&(ig_skeleton_t){
                .kind = IG_SKELETON_TEXT, .lines = 3u, .active_sig = loading_sig,
                .a11y_label = "Async telemetry loading skeleton",
            });
        }
    }
}

static void doc_async_mount_data_inner(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    (void)ig_sig_get_i32(ctx, ig_resource_version_sig(rt->res));
    ig_res_state_t st = ig_resource_state(ctx, rt->res);
    const doc_async_payload_t *pl = (const doc_async_payload_t *)ig_resource_data(ctx, rt->res);

    char p50_s[32] = "194 us", p99_s[32] = "612 us", seq_s[32] = "#1";
    const char *reg = "us-east-1";
    const char *sha = "9107834";
    if (pl) {
        reg = pl->region;
        sha = pl->build_sha;
        snprintf(p50_s, sizeof(p50_s), "%d us", (int)pl->p50_us);
        snprintf(p99_s, sizeof(p99_s), "%d us", (int)pl->p99_us);
        snprintf(seq_s, sizeof(seq_s), "#%u", (unsigned)pl->seq);
    }

    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_BADGE(&(ig_badge_t){
                    .text = (st == IG_RES_REFRESHING) ? "IG_RES_REFRESHING (stale visible)" : "IG_RES_READY",
                    .tone = (st == IG_RES_REFRESHING) ? IG_TONE_WARNING : IG_TONE_SUCCESS,
                });
                if (st == IG_RES_REFRESHING) {
                    IG_SPINNER(&(ig_spinner_t){
                        .size_rem   = 1.25f,
                        .tone       = IG_TONE_ACCENT,
                        .label      = "Revalidating...",
                        .active_sig = ig_resource_loading_sig(rt->res),
                    });
                }
            }
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Snapshot Sequence", .value = seq_s, .tone = IG_TONE_ACCENT });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Active Region",     .value = reg });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Commit SHA",        .value = sha });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Frame Solve p50",   .value = p50_s, .tone = IG_TONE_SUCCESS });
            IG_KV_ROW(&(ig_kv_row_t){ .key = "Frame Solve p99",   .value = p99_s });
        }
    }
}

static void doc_async_mount_ready(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    if (!rt || !rt->res) return;
    IG_MOUNT(ctx, parent) {
        IG_REACTIVE_SLOT(ig_resource_version_sig(rt->res), doc_async_mount_data_inner, rt);
    }
}

static void doc_async_mount_error(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ud;
    const char *err = (rt && rt->res) ? ig_resource_error(ctx, rt->res) : "Unknown error";
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_ALERT(&(ig_alert_t){
                .tone        = IG_ALERT_ERROR,
                .title       = "IG_RES_ERROR",
                .description = err,
                .a11y_label  = "Async resource error banner",
            });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f) }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Retry Fetch", .icon = IG_ICON_PLAY,
                    .variant = IG_BTN_SOLID, .on_click = doc_async_on_fetch_ok, .ud = rt,
                });
            }
        }
    }
}

static void doc_mount_demo_async_data(ig_ctx_t *ctx, site_app_t *app) {
    doc_async_rt_t *rt = (doc_async_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_async_rt_t));
    if (!rt) return;
    rt->app     = app;
    rt->log_sig = ig_sig_str(ctx, "Seeded with initial snapshot #1 (IG_RES_READY). Click any action below to run live async transitions.");
    rt->seq     = 1u;

    rt->res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .fetch     = doc_async_fetch,
        .free_data = doc_async_free_payload,
        .ud        = rt,
        .lazy      = true,
    });

    /* Seed initial snapshot cleanly so idle initial render has 0 animations & 0 flicker */
    doc_async_payload_t *seed = (doc_async_payload_t *)calloc(1u, sizeof(doc_async_payload_t));
    if (seed && rt->res) {
        snprintf(seed->region, sizeof(seed->region), "us-east-1");
        snprintf(seed->build_sha, sizeof(seed->build_sha), "9107834");
        seed->p50_us = 186;
        seed->p99_us = 582;
        seed->seq    = 1u;
        ig_resource_mutate(ctx, rt->res, seed, doc_async_free_payload, NULL);
    } else {
        free(seed);
    }

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Refetch (SWR)", .icon = IG_ICON_PLAY,
                    .a11y_label = "Trigger stale-while-revalidate fetch",
                    .variant = IG_BTN_SOLID, .on_click = doc_async_on_fetch_ok, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Race 3 Requests", .icon = IG_ICON_ZAP,
                    .a11y_label = "Dispatch 3 overlapping requests to test stale cancellation",
                    .variant = IG_BTN_TINTED, .on_click = doc_async_on_race_3, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Simulate Error", .icon = IG_ICON_WARNING,
                    .a11y_label = "Simulate network error on async resource",
                    .variant = IG_BTN_SURFACE, .on_click = doc_async_on_fetch_err, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Cancel", .icon = IG_ICON_CLOSE,
                    .a11y_label = "Cancel active async request",
                    .variant = IG_BTN_GHOST, .on_click = doc_async_on_cancel, .ud = rt,
                });
            }

            IG_TEXT_BIND(rt->log_sig, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
            });

            if (rt->res) {
                IG_SWITCH(ig_resource_state_sig(rt->res)) {
                    IG_MATCH(IG_RES_IDLE,       doc_async_mount_idle,    rt);
                    IG_MATCH(IG_RES_LOADING,    doc_async_mount_loading, rt);
                    IG_MATCH(IG_RES_READY,      doc_async_mount_ready,   rt);
                    IG_MATCH(IG_RES_REFRESHING, doc_async_mount_ready,   rt);
                    IG_MATCH(IG_RES_ERROR,      doc_async_mount_error,   rt);
                }
            }
        }
    }
}

/* -------------------- Ch. 16: Temporal Math & Blurred GPU Image Playground -------------------- */

typedef struct {
    ig_sig_t   packed_date;
    ig_sig_t   iso_sig;
    ig_sig_t   meta_sig;
    ig_image_t art_img;
    ig_sig_t   blur_sig;
    ig_node_t  img_node;
} doc_plat_rt_t;

static void doc_plat_sync_date(ig_ctx_t *ctx, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_plain_date_t d = ig_date_unpack(ig_sig_get_i32(ctx, rt->packed_date));
    if (!ig_date_is_valid(d)) d = ig_plain_date(2026, 1, 31);
    static const char *const k_dow[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    char iso[16] = "";
    ig_date_format_iso(d, iso, sizeof(iso));
    uint8_t dow = ig_date_day_of_week(d);
    uint16_t doy = ig_date_day_of_year(d);
    int32_t iso_y = 0;
    uint8_t wk = ig_date_iso_week(d, &iso_y);
    bool leap = ig_date_is_leap_year(d.year);
    int64_t to_eoy = ig_date_days_between(d, ig_plain_date(d.year, 12, 31));
    char hdr[64], meta[160];
    snprintf(hdr, sizeof(hdr), "%s  (%s)", iso, k_dow[dow % 7u]);
    snprintf(meta, sizeof(meta),
             "ISO Week %d-W%02u  |  Day %u of %u  |  Leap year: %s  |  %lld days to Dec 31",
             (int)iso_y, (unsigned)wk, (unsigned)doy, leap ? 366u : 365u,
             leap ? "Yes" : "No", (long long)to_eoy);
    ig_sig_set_str(ctx, rt->iso_sig, hdr);
    ig_sig_set_str(ctx, rt->meta_sig, meta);
}

static void doc_plat_step_days(ig_ev_t *ev, void *ud, int64_t delta) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_plain_date_t d = ig_date_unpack(ig_sig_get_i32(ev->ctx, rt->packed_date));
    d = ig_date_add_days(d, delta);
    ig_sig_set_i32(ev->ctx, rt->packed_date, ig_date_pack(d));
}

static void doc_plat_on_add_day(ig_ev_t *ev, void *ud)   { doc_plat_step_days(ev, ud, 1); }
static void doc_plat_on_add_month(ig_ev_t *ev, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_plain_date_t d = ig_date_unpack(ig_sig_get_i32(ev->ctx, rt->packed_date));
    d = ig_date_add_months(d, 1);
    ig_sig_set_i32(ev->ctx, rt->packed_date, ig_date_pack(d));
}
static void doc_plat_on_add_year(ig_ev_t *ev, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_plain_date_t d = ig_date_unpack(ig_sig_get_i32(ev->ctx, rt->packed_date));
    d = ig_date_add_years(d, 1);
    ig_sig_set_i32(ev->ctx, rt->packed_date, ig_date_pack(d));
}
static void doc_plat_on_jan31(ig_ev_t *ev, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_sig_set_i32(ev->ctx, rt->packed_date, ig_date_pack(ig_plain_date(2028, 1, 31)));
}
static void doc_plat_on_today(ig_ev_t *ev, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt) return;
    ig_sig_set_i32(ev->ctx, rt->packed_date, ig_date_pack(ig_temporal_today(ev->ctx)));
}

static void doc_plat_sync_img(ig_ctx_t *ctx, void *ud) {
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->img_node)) return;
    float blur = ig_sig_get_f32(ctx, rt->blur_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    if (!tok || !th) return;
    ig_rgba_t tint = th->is_dark
                   ? ig_rgba_mix(tok->fg_primary, tok->accent, 0.20f)
                   : ig_rgba_mix(tok->surface_card, tok->accent, 0.18f);
    tint.a = th->is_dark ? 0.85f : 0.65f;
    ig_node_set_image_fx(ctx, rt->img_node, blur, 1.20f, tint);
}

static void doc_mount_demo_platform_apis(ig_ctx_t *ctx, site_app_t *app) {
    (void)app;
    doc_plat_rt_t *rt = (doc_plat_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_plat_rt_t));
    if (!rt) return;
    rt->packed_date = ig_sig_i32(ctx, ig_date_pack(ig_plain_date(2026, 1, 31)));
    rt->iso_sig     = ig_sig_str(ctx, "");
    rt->meta_sig    = ig_sig_str(ctx, "");
    rt->art_img     = site_art_create_album_cover(ctx, 2);
    rt->blur_sig    = ig_sig_f32(ctx, 14.0f);

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Pure-C11 Temporal Calendar Math", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT_BIND(rt->iso_sig, &(ig_text_t){
                    .role = IG_TYPE_H2, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                });
                IG_TEXT_BIND(rt->meta_sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "+1 Day", .variant = IG_BTN_SURFACE,
                        .on_click = doc_plat_on_add_day, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "+1 Month (Clamp)", .variant = IG_BTN_TINTED,
                        .on_click = doc_plat_on_add_month, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "+1 Year", .variant = IG_BTN_SURFACE,
                        .on_click = doc_plat_on_add_year, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "2028-01-31 (Leap)", .variant = IG_BTN_GHOST,
                        .on_click = doc_plat_on_jan31, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Today", .variant = IG_BTN_GHOST,
                        .on_click = doc_plat_on_today, .ud = rt,
                    });
                }
            }

            IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Direct-to-Metal GPU Image Backdrop", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .h = ig_rem(6.8f), .pad = ig_pad_rem(0.75f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.60f },
                }) {
                    rt->img_node = IG_IMAGE(rt->art_img, &(ig_image_spec_t){
                        .w              = ig_pct(100.0f),
                        .h              = ig_pct(100.0f),
                        .fit            = IG_FIT_COVER,
                        .radius_rem     = 0.60f,
                        .dimmed         = true,
                        .blur_px        = 14.0f,
                        .saturation     = 1.20f,
                        .has_saturation = true,
                        .alt            = "Oceanic waves GPU blurred backdrop",
                    });
                    if (!ig_node_is_null(rt->img_node)) {
                        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->img_node);
                        li.pos     = IG_POS_ABSOLUTE;
                        li.inset_x = ig_px(0.0f);
                        li.inset_y = ig_px(0.0f);
                        ig_node_set_layout(ctx, rt->img_node, &li);
                        ig_node_set_pointer_events(ctx, rt->img_node, IG_PE_NONE);
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.75f, 0.40f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.45f, .elev = IG_ELEV_1 },
                    }) {
                        IG_TEXT("GPU Mip-Blur — 0 layout passes", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }
                IG_SLIDER(&(ig_slider_t){
                    .label = "Mip Blur (px)", .value = rt->blur_sig,
                    .min_val = 0.0f, .max_val = 32.0f, .step = 1.0f,
                });
            }
        }
    }

    ig_effect_create(ctx, doc_plat_sync_date, rt);
    ig_effect_create(ctx, doc_plat_sync_img, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_DOCS_V4_H */
