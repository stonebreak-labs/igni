#ifndef IGNI_FLAGSHIP_SITE_STUDIO_UI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_UI_H

/* ==================== UI Callbacks ==================== */

typedef struct {
    studio_wb_t *st;
    uint32_t     idx;
} studio_btn_ud_t;

static void studio_on_thread_select_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || st->syncing_select) return;
    if (idx < 0 || idx >= (int32_t)STUDIO_SESSION_COUNT) idx = 0;
    studio_select_session(st, (uint32_t)idx, false, false);
}

static void studio_on_start_demo_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, true, false);
}

static void studio_on_replay_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, false, false);
}

static void studio_on_rate_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st || !st->streamer.streaming) return;
    st->streamer.t0_ms = st->streamer.last_ms = 0.0;
    st->streamer.tokens_emitted = st->streamer.token_accum = 0.0;
    char pill[64];
    studio_format_tok_rate(studio_rate_target_tok_s(idx), pill, sizeof(pill));
    ig_sig_set_str(ctx, st->telemetry_sig, pill);
}

static void studio_on_ctx_action_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->real_wb || !st->agent) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);

    if (st->ctx_kind == STUDIO_CTX_PINS) {
        uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
        char user_msg[96], reply_msg[224];
        snprintf(user_msg, sizeof(user_msg), "Fix %u open review %s and verify XS width.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        snprintf(reply_msg, sizeof(reply_msg),
                 "Patched studio.c for all %u open review %s with responsive wrapping and live status progress, verified 0 WCAG issues at XS, and resolved every pin in the Workbench.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        const char *target_src = (sid == (int32_t)STUDIO_SESS_REVIEW_PINS)
                               ? k_studio_pins_after : k_studio_build_clean;
        ig_agent_collapse_all_steps(ev->ctx, st->agent);
        (void)ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_USER, user_msg);
        uint32_t tidx = ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_ASSISTANT, "");
        studio_begin_scripted_stream(st, tidx, reply_msg, "studio.c", "Patch studio.c",
                                     target_src, STUDIO_ACT_COMPILE_PINS_FIX_XS,
                                     "Compiling & resolving pins...");
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AB_BAKE) {
        int32_t win_opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *short_name = (win_opt == 1) ? "Option A" : (win_opt == 2 ? "Option B" : "Original");
        const char *full_name  = (win_opt == 1) ? "Option A (Metrics)"
                               : (win_opt == 2 ? "Option B (Rollout)" : "Original");
        char user_msg[96], step_lbl[64], reply_msg[224];
        snprintf(user_msg, sizeof(user_msg), "Bake %s into clean production C11.", short_name);
        snprintf(step_lbl, sizeof(step_lbl), "Bake studio.c (%s)", short_name);
        snprintf(reply_msg, sizeof(reply_msg),
                 "Baked %s into clean production C11 with temporary ig_ab_register() hooks stripped and hot-reloaded the Workbench stage.",
                 full_name);
        st->wb_ab_baked = true;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);
        ig_agent_collapse_all_steps(ev->ctx, st->agent);
        (void)ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_USER, user_msg);
        uint32_t tidx = ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_ASSISTANT, "");
        studio_begin_scripted_stream(st, tidx, reply_msg, "studio.c", step_lbl,
                                     studio_ab_baked_code(win_opt), STUDIO_ACT_COMPILE_CUSTOM_CLEAN,
                                     "Compiling clean C11...");
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AUTOFIX) {
        ig_agent_collapse_all_steps(ev->ctx, st->agent);
        (void)ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_USER, "Fix all WCAG stage audit issues.");
        uint32_t tidx = ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_ASSISTANT, "");
        studio_begin_scripted_stream(
            st, tidx,
            "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues across XS and Full widths.",
            "studio.c", "Patch studio.c", k_studio_build_clean,
            STUDIO_ACT_COMPILE_AUTOFIX_FULL, "Re-auditing & checking XS...");
    }
}

static void studio_on_mobile_tab_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    ig_sig_set_i32(ev->ctx, u->st->mobile_tab_sig, (int32_t)u->idx);
    if (u->idx == 1u) {
        u->st->wb_stage_updated = false;
        studio_sync_context_and_mobile(u->st);
    }
    studio_sync_panes_visibility(u->st);
}

/* ==================== IG_CHAT_THREAD Empty-State & Demo Footer ==================== */

static void studio_mount_empty_state(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
    static const char *const k_demo_titles[STUDIO_GUIDED_COUNT] = {
        "Build & Audit", "A/B Review", "Review Pins",
    };

    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_xy_rem(0.25f, 0.55f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG });
                IG_TEXT(k_demo_titles[sid], &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
            IG_TEXT(sess->summary, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Start Demo", .a11y_label = "Start guided demo",
                    .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID,
                    .on_click = studio_on_start_demo_click, .ud = st,
                });
            }
        }
    }
}

static void studio_mount_telemetry_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        ig_node_t b = IG_BADGE(&(ig_badge_t){
            .label_sig = st->telemetry_sig,
            .tone_sig  = st->telemetry_tone_sig,
        });
        if (!ig_node_is_null(b)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, b);
            li.min_w       = ig_rem(5.6f);
            li.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, b, &li);
        }
    }
}

static void studio_mount_demo_ctx_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        ig_node_t btn = IG_BUTTON(&(ig_btn_t){
            .label_sig = st->ctx_btn_label_sig, .a11y_label = "Run contextual Workbench action",
            .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SOLID,
            .on_click = studio_on_ctx_action_click, .ud = st,
        });
        if (!ig_node_is_null(btn)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, btn);
            li.width = ig_pct(100.0f);
            ig_node_set_layout(ctx, btn, &li);
        }
    }
}

static void studio_mount_demo_footer(ig_ctx_t *ctx, studio_wb_t *st) {
    if (!ctx || !st) return;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .w = ig_pct(100.0f), .no_shrink = true },
    }) {
        ig_node_t cb = IG_SHOW(st->ctx_visible_sig, studio_mount_demo_ctx_bar, NULL, st);
        if (!ig_node_is_null(cb)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, cb);
            li.width = ig_pct(100.0f); li.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, cb, &li);
        }
        studio_hairline(ctx);
        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                            .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.28f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER, .wrap = true }) {
                ig_node_t lbl_speed = IG_TEXT("Speed", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                });
                ig_node_t rate_seg = IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_studio_rate_labels, .count = 3u, .active = st->rate_sig,
                    .a11y_label = "Token streaming speed",
                    .on_change = studio_on_rate_change, .ud = st,
                });
                if (!ig_node_is_null(rate_seg)) {
                    for (ig_node_t ch = ig_node_first_child(ctx, rate_seg);
                         !ig_node_is_null(ch); ch = ig_node_next_sibling(ctx, ch)) {
                        ig_layout_in_t cli = *ig_node_get_layout(ctx, ch);
                        cli.pad = ig_pad_xy_rem(0.38f, 0.28f);
                        ig_node_set_layout(ctx, ch, &cli);
                    }
                }
                ig_tooltip_mgr_t *tt = (st->app && st->app->tooltips)
                    ? st->app->tooltips : (st->app ? ig_win_tooltips(ctx, st->app->win) : NULL);
                if (tt) {
                    const char *tip = "Token streaming speed (tokens/sec) \xE2\x80\x94 switch live mid-stream to test Igni at 1,000 tok/s.";
                    if (!ig_node_is_null(rate_seg))  ig_tooltip_attach(tt, rate_seg,  tip);
                    if (!ig_node_is_null(lbl_speed)) ig_tooltip_attach(tt, lbl_speed, tip);
                }
            }
            (void)IG_SHOW(st->telemetry_visible_sig, studio_mount_telemetry_pill, NULL, st);
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_UI_H */
