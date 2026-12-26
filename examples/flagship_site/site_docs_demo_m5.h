#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMO_M5_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMO_M5_H

#include "site_state.h"

/* ==================== v0.5.0-M5 Interactive Live Demos ====================
 *   1. ACTION (ig_action_t) optimistic toggle + single-flight drop + rollback
 *   2. ig_channel_t recorded-trace & chaos replay + debounced RESOURCE_VIEW
 *   3. ig_smooth.h 30 Hz -> 360 Hz continuous-time envelope + peak-hold + phase
 */

static const char k_doc_m5_trace[] =
    "{\"trace\":\"connect\",\"frame\":{\"event\":\"ready\",\"node\":\"eu-west-1\"}}\n"
    "{\"trace\":\"match\",\"contains\":\"ping\",\"reply\":{\"ok\":true,\"rtt_ms\":18}}\n";

typedef struct {
    site_app_t    *app;
    ig_action_t   *star_act;
    ig_act_req_t   star_req;
    ig_sig_bool_t  starred;
    ig_sig_bool_t  force_fail;
    ig_sig_i32_t   star_count;
    ig_sig_str_t   star_label;
    ig_sig_str_t   act_status;
    bool           prev_starred;
    int32_t        prev_count;

    ig_channel_t  *ch;
    ig_sig_bool_t  chaos_on;
    ig_sig_str_t   chan_status;
    uint32_t       rpc_ok_count;

    ig_resource_t *search_res;
    ig_sig_str_t   query_sig;
    uint32_t       match_n;
    const char    *matches[4];
} doc_m5_async_rt_t;

static const char *const k_doc_m5_nodes[4] = {
    "edge-gateway (us-east)",
    "shader-cache (eu-west)",
    "vulkan-worker (ap-east)",
    "trace-replay (us-west)",
};

static void doc_m5_sync_star_label(ig_ctx_t *ctx, doc_m5_async_rt_t *rt) {
    bool on = ig_get(ctx, rt->starred);
    ig_tsig_fmt(ctx, rt->star_label, "%s (%d)", on ? "Starred" : "Star Release",
                (int)ig_get(ctx, rt->star_count));
}

static void doc_m5_star_opt(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)arg;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    rt->prev_starred = ig_get(ctx, rt->starred);
    rt->prev_count   = ig_get(ctx, rt->star_count);
    bool next = !rt->prev_starred;
    IG_BATCH(ctx) {
        ig_set(ctx, rt->starred, next);
        ig_set(ctx, rt->star_count, rt->prev_count + (next ? 1 : -1));
        ig_set(ctx, rt->act_status, "Optimistic lease active (extra clicks dropped while pending)...");
    }
    doc_m5_sync_star_label(ctx, rt);
}

static void doc_m5_star_rollback(ig_ctx_t *ctx, const void *arg, const char *err, void *ud) {
    (void)arg;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    IG_BATCH(ctx) {
        ig_set(ctx, rt->starred, rt->prev_starred);
        ig_set(ctx, rt->star_count, rt->prev_count);
        ig_tsig_fmt(ctx, rt->act_status, "Rolled back cleanly: %s", err ? err : "rejected");
    }
    doc_m5_sync_star_label(ctx, rt);
}

static void doc_m5_star_done(ig_ctx_t *ctx, const void *arg, void *ud) {
    (void)arg;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    ig_set(ctx, rt->act_status, "Committed! Single-owner toast fired once for this token.");
}

static void doc_m5_star_timer(ig_ctx_t *ctx, void *ud) {
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    if (ig_get(ctx, rt->force_fail)) {
        ig_action_reject(rt->star_req, "Upstream 503 (simulated rollback)");
    } else {
        ig_action_resolve(rt->star_req);
    }
}

static void doc_m5_star_run(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)arg;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    rt->star_req = req;
    ig_timer_after(ctx, 240u, doc_m5_star_timer, rt);
}

static void doc_m5_on_chan_event(ig_ctx_t *ctx, ig_channel_t *ch,
                                 const char *frame, size_t len, void *ud) {
    (void)ch; (void)len;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    if (frame && strstr(frame, "\"ready\"")) {
        ig_set(ctx, rt->chan_status, "Connected to recorded NDJSON trace (ready)");
    }
}

static void doc_m5_on_ping_reply(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                                 const char *frame, size_t len, void *ud) {
    (void)ch; (void)frame; (void)len;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    rt->rpc_ok_count++;
    ig_tsig_fmt(ctx, rt->chan_status, "RPC #%llu replied OK (total %u, chaos %s)",
                (unsigned long long)req_id, (unsigned)rt->rpc_ok_count,
                ig_get(ctx, rt->chaos_on) ? "ON" : "OFF");
}

static void doc_m5_on_ping_err(ig_ctx_t *ctx, ig_channel_t *ch, uint64_t req_id,
                               const char *err_msg, void *ud) {
    (void)ch;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    ig_tsig_fmt(ctx, rt->chan_status, "RPC #%llu error: %s",
                (unsigned long long)req_id, err_msg ? err_msg : "timeout");
}

static void doc_m5_on_chaos_toggle(ig_ctx_t *ctx, bool on, void *ud) {
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    ig_chaos_cfg_t cfg = {
        .enabled        = on,
        .latency_min_ms = 220u,
        .latency_max_ms = 420u,
        .jitter_ms      = 60u,
        .seed           = 42u,
    };
    ig_channel_enable_chaos(rt->ch, &cfg);
    ig_set(ctx, rt->chan_status, on
           ? "Chaos ON: 220-420 ms correlated RPC latency enabled"
           : "Chaos OFF: immediate recorded-trace replies");
}

static void doc_m5_on_ping_click(ig_ev_t *ev, void *ud) {
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    ig_set(ev->ctx, rt->chan_status, "Sending correlated NDJSON RPC...");
    ig_channel_request(rt->ch, "ping", "{}", 2500u,
                       doc_m5_on_ping_reply, doc_m5_on_ping_err, rt);
}

static bool doc_m5_search_is_empty(const void *data, void *ud) {
    (void)data;
    const doc_m5_async_rt_t *rt = (const doc_m5_async_rt_t *)ud;
    return !rt || rt->match_n == 0u;
}

static void doc_m5_search_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    const char *q = ig_get(ctx, rt->query_sig);
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < 4u; i++) {
        if (!q || !q[0] || site_str_icontains(k_doc_m5_nodes[i], q)) {
            rt->matches[n++] = k_doc_m5_nodes[i];
        }
    }
    rt->match_n = n;
    ig_resource_resolve(req, rt, NULL, NULL);
}

static void doc_m5_mount_search_ready(ig_ctx_t *ctx, void *data, void *ud) {
    (void)data;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
            for (uint32_t i = 0u; i < rt->match_n; i++) {
                IG_KV_ROW(&(ig_kv_row_t){ .key = "Node", .value = rt->matches[i], .tone = IG_TONE_SUCCESS });
            }
        }
    }
}

static void doc_m5_on_query_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ud;
    ig_resource_refetch(ctx, rt->search_res);
}

static void doc_mount_demo_m5_async_suite(ig_ctx_t *ctx, site_app_t *app) {
    doc_m5_async_rt_t *rt = (doc_m5_async_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_m5_async_rt_t));
    if (!rt) return;
    rt->app         = app;
    rt->starred     = ig_tsig_bool(ctx, false);
    rt->force_fail  = ig_tsig_bool(ctx, false);
    rt->star_count  = ig_tsig_i32(ctx, 41);
    rt->star_label  = ig_tsig_str(ctx, "Star Release (41)");
    rt->act_status  = ig_tsig_str(ctx, "Click rapidly: single-flight drops duplicate clicks while pending.");
    rt->chaos_on    = ig_tsig_bool(ctx, false);
    rt->chan_status = ig_tsig_str(ctx, "Connected to recorded NDJSON trace (ready)");
    rt->query_sig   = ig_tsig_str(ctx, "");

    rt->star_act = IG_ACTION(ctx, &(ig_action_desc_t){
        .policy      = IG_ACT_DROP_WHILE_PENDING,
        .optimistic  = doc_m5_star_opt,
        .run         = doc_m5_star_run,
        .rollback    = doc_m5_star_rollback,
        .on_done     = doc_m5_star_done,
        .win         = app ? app->win : IG_WIN_NULL,
        .toast_done  = "Release star synced",
        .toast_error = "Star mutation rolled back",
        .toast_tone  = IG_TONE_SUCCESS,
        .ud          = rt,
    });

    rt->ch = ig_channel_create(ctx, &(ig_channel_desc_t){
        .framing  = IG_CHAN_NDJSON,
        .on_event = doc_m5_on_chan_event,
        .ud       = rt,
    });
    ig_channel_attach_replay_mem(rt->ch, k_doc_m5_trace, sizeof(k_doc_m5_trace) - 1u, NULL);
    ig_channel_connect(rt->ch);

    rt->search_res = ig_resource_create(ctx, &(ig_resource_desc_t){
        .fetch    = doc_m5_search_fetch,
        .is_empty = doc_m5_search_is_empty,
        .ud       = rt,
    });

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(16rem, 1fr))", .gap = ig_rem(0.75f) }) {
            IG_CARD(&(ig_card_t){
                .title    = "Optimistic ACTION & Rollback",
                .subtitle = "Single-flight drop policy with mutation lease and single-owner toast.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label_sig  = rt->star_label.sig,
                        .a11y_label = "Toggle optimistic release star",
                        .icon       = IG_ICON_HEART,
                        .variant    = IG_BTN_SOLID,
                        .action     = rt->star_act,
                    });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label   = "Simulate Failure",
                        .checked = rt->force_fail.sig,
                    });
                }
                IG_TEXT_BIND(rt->act_status.sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Wire Channel Replay & Debounced ResourceView",
                .subtitle = "One production ig_channel_t + debounced search feeding IG_RESOURCE_VIEW.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label      = "Ping RPC",
                        .a11y_label = "Send correlated NDJSON ping RPC",
                        .icon       = IG_ICON_ZAP,
                        .variant    = IG_BTN_TINTED,
                        .on_click   = doc_m5_on_ping_click,
                        .ud         = rt,
                    });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label     = "Network Chaos",
                        .checked   = rt->chaos_on.sig,
                        .on_change = doc_m5_on_chaos_toggle,
                        .ud        = rt,
                    });
                }
                IG_TEXT_BIND(rt->chan_status.sig, &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .value_sig   = rt->query_sig.sig,
                    .placeholder = "Filter nodes (200 ms debounce)...",
                    .a11y_label  = "Filter recorded nodes with debounce",
                    .w           = ig_pct(100.0f),
                    .debounce_ms = 200u,
                    .on_change   = doc_m5_on_query_change,
                    .ud          = rt,
                });
                IG_RESOURCE_VIEW(&(ig_resource_view_t){
                    .resource    = rt->search_res,
                    .mount_ready = doc_m5_mount_search_ready,
                    .empty_icon  = IG_ICON_SEARCH,
                    .empty_title = "No matching nodes",
                    .empty_desc  = "Try 'edge', 'shader', or clear the filter.",
                    .ud          = rt,
                });
            }
        }
    }
}

/* ==================== Ch. 17: ig_smooth.h 30 Hz -> 360 Hz Smoother Demo ==================== */

typedef struct {
    ig_smooth_bank_t bank;
    ig_peak_hold_t   peaks[8];
    ig_phase_accum_t phase;
    float            raw[8];
    float            smoothed[8];
    float            held[8];
    ig_sig_bool_t    running;
    ig_sig_i32_t     watch_sig;
    ig_sig_str_t     readout;
    uint32_t         pkt_seq;
    float            pkt_accum;
} doc_m5_smooth_rt_t;

static void doc_m5_smooth_feed_burst(doc_m5_smooth_rt_t *rt) {
    rt->pkt_seq++;
    for (uint32_t i = 0u; i < 8u; i++) {
        uint32_t h = (rt->pkt_seq * 29u + i * 17u + 5u) % 100u;
        rt->raw[i] = 0.14f + 0.82f * ((float)h / 100.0f);
    }
    ig_smooth_bank_feed(&rt->bank, rt->raw, 8u);
}

static void doc_m5_smooth_step_once(ig_ctx_t *ctx, doc_m5_smooth_rt_t *rt, float dt_sec) {
    ig_smooth_bank_step(&rt->bank, dt_sec, rt->smoothed);
    ig_peak_hold_bank_step(rt->peaks, rt->smoothed, 8u, dt_sec, NULL, rt->held);
    float ph = ig_phase_accum_step(&rt->phase, dt_sec, rt->smoothed[0]);
    ig_tsig_fmt(ctx, rt->readout,
                "Packet #%u  |  Bar 0 raw %.2f -> smoothed %.2f (peak %.2f)  |  Phase %.2f rad",
                (unsigned)rt->pkt_seq, (double)rt->raw[0], (double)rt->smoothed[0],
                (double)rt->held[0], (double)ph);
    ig_set(ctx, rt->watch_sig, ig_get(ctx, rt->watch_sig) + 1);
}

static void doc_m5_smooth_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    doc_m5_smooth_rt_t *rt = (doc_m5_smooth_rt_t *)ud;
    rt->pkt_accum += (float)dt_sec;
    if (rt->pkt_accum >= (1.0f / 30.0f)) {
        rt->pkt_accum = 0.0f;
        doc_m5_smooth_feed_burst(rt);
    }
    doc_m5_smooth_step_once(ctx, rt, (float)dt_sec);
}

static void doc_m5_smooth_on_pulse(ig_ev_t *ev, void *ud) {
    doc_m5_smooth_rt_t *rt = (doc_m5_smooth_rt_t *)ud;
    doc_m5_smooth_feed_burst(rt);
    doc_m5_smooth_step_once(ev->ctx, rt, 1.0f / 60.0f);
}

static void doc_m5_smooth_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    doc_m5_smooth_rt_t *rt = (doc_m5_smooth_rt_t *)ud;
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    if (!rt || !tk || rect.w < 32.0f || rect.h < 32.0f) return;

    float pad = 12.0f;
    float gap = 8.0f;
    float bw  = (rect.w - pad * 2.0f - gap * 7.0f) / 8.0f;
    float max_h = rect.h - pad * 2.0f;

    for (uint32_t i = 0u; i < 8u; i++) {
        float x = pad + (float)i * (bw + gap);
        float raw_h = rt->raw[i] * max_h;
        float sm_h  = rt->smoothed[i] * max_h;
        float pk_y  = rect.h - pad - rt->held[i] * max_h;

        ig_rect_t raw_r = { x, rect.h - pad - raw_h, bw * 0.42f, raw_h };
        ig_rect_t sm_r  = { x + bw * 0.48f, rect.h - pad - sm_h, bw * 0.52f, sm_h };
        ig_paint_round_rect(p, raw_r, ig_radii_all(3.0f), ig_rgba_a(tk->fg_tertiary, 0.35f),
                            0.0f, ig_rgba(0, 0, 0, 0), 0.0f);
        ig_paint_round_rect(p, sm_r, ig_radii_all(3.0f), tk->accent,
                            0.0f, ig_rgba(0, 0, 0, 0), 0.0f);
        ig_paint_line(p, (ig_vec2_t){ x + bw * 0.48f, pk_y },
                      (ig_vec2_t){ x + bw, pk_y }, 2.0f, tk->warning_fg);
    }
}

static void doc_mount_demo_m5_smooth_card(ig_ctx_t *ctx, site_app_t *app) {
    (void)app;
    doc_m5_smooth_rt_t *rt = (doc_m5_smooth_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_m5_smooth_rt_t));
    if (!rt) return;

    ig_smooth_cfg_t cfg = ig_smooth_cfg_default();
    cfg.packet_interval_sec = 1.0f / 30.0f;
    ig_smooth_bank_init(&rt->bank, 8u, &cfg);
    ig_phase_accum_init(&rt->phase, 1.2f, 2.0f, IG_SMOOTH_TWO_PI);
    for (uint32_t i = 0u; i < 8u; i++) {
        float seed = 0.22f + 0.08f * (float)((i * 3u + 1u) % 8u);
        rt->raw[i]      = seed;
        rt->smoothed[i] = seed * 0.86f;
        rt->held[i]     = seed;
        ig_smooth_val_init(&rt->bank.vals[i], rt->smoothed[i]);
        ig_peak_hold_init(&rt->peaks[i], rt->held[i]);
    }
    rt->running   = ig_tsig_bool(ctx, false);
    rt->watch_sig = ig_tsig_i32(ctx, 1);
    rt->readout   = ig_tsig_str(ctx, "30 Hz packets smoothed continuously to display rate (0% idle when paused).");

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_CARD(&(ig_card_t){
            .title    = "Frame-Rate-Invariant Stream Smoother (ig_smooth.h)",
            .subtitle = "Muted bars show raw 30 Hz impulses; cyan bars show inter-packet slewed envelopes with amber O(dt) kinematic peak-hold.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.55f),
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){
                    .label      = "Pulse 30 Hz Packet",
                    .a11y_label = "Inject one 30 Hz telemetry burst into ig_smooth_bank_t",
                    .icon       = IG_ICON_ZAP,
                    .variant    = IG_BTN_SOLID,
                    .on_click   = doc_m5_smooth_on_pulse,
                    .ud         = rt,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label   = "Live 30 Hz Stream",
                    .checked = rt->running.sig,
                });
            }
            IG_TEXT_BIND(rt->readout.sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .fixed_box = true,
            });
            IG_CANVAS_2D(&(ig_canvas_2d_t){
                .w           = ig_pct(100.0f),
                .h           = ig_rem(8.5f),
                .bg_tok      = IG_TOK_SURFACE_BASE,
                .border_tok  = IG_TOK_BORDER_SUBTLE,
                .radius_rem  = 0.55f,
                .watch_sig   = rt->watch_sig.sig,
                .animate_sig = rt->running.sig,
                .on_paint    = doc_m5_smooth_paint,
                .a11y_label  = "30 Hz to 360 Hz stream smoother comparison bars",
                .ud          = rt,
            });
        }
    }
    ig_on_frame(ctx, rt->running.sig, doc_m5_smooth_on_frame, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMO_M5_H */
