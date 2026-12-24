#ifndef IGNI_FLAGSHIP_SITE_STUDIO_UI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_UI_H

/* ==================== UI Callbacks ==================== */

typedef struct {
    studio_wb_t *st;
    uint32_t     idx;
} studio_btn_ud_t;

static void studio_on_thread_select_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || st->syncing_select) return;
    if (idx < 0 || idx >= (int32_t)STUDIO_SESSION_COUNT) idx = 0;
    bool want_local_ai = (idx == (int32_t)STUDIO_SESS_NEW_CHAT);
#if !STUDIO_HAS_DEMOS
    bool on_local_ai = true;
#elif !STUDIO_HAS_LOCAL_AI
    bool on_local_ai = false;
#else
    const char *rpath = ctx ? ig_router_path(ctx) : NULL;
    bool on_local_ai  = (rpath && strncmp(rpath, "/studio/local-ai", 16) == 0);
#endif
    if (want_local_ai && !on_local_ai) {
        if (ctx) ig_router_go(ctx, "/studio/local-ai");
        return;
    }
    if (!want_local_ai && on_local_ai) {
        if (st->app) st->app->studio_initial_sess = (uint32_t)idx;
        if (ctx) ig_router_go(ctx, "/studio");
        return;
    }
    studio_select_session(st, (uint32_t)idx, false, false);
}

#if STUDIO_HAS_DEMOS
static void studio_on_start_demo_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, true, false);
}
#endif

static void studio_on_new_chat_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
#if !STUDIO_HAS_DEMOS
    studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
#elif !STUDIO_HAS_LOCAL_AI
    ig_router_go(ev->ctx, "/studio/local-ai");
#else
    const char *rpath = ig_router_path(ev->ctx);
    if (rpath && strncmp(rpath, "/studio/local-ai", 16) == 0) {
        studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
    } else {
        ig_router_go(ev->ctx, "/studio/local-ai");
    }
#endif
}

#if STUDIO_HAS_DEMOS
static void studio_on_try_local_ai_click(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx) ig_router_go(ev->ctx, "/studio/local-ai");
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
#endif /* STUDIO_HAS_DEMOS */

static void studio_on_ctx_action_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->real_wb || !st->agent) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    bool is_new_chat = (sid == (int32_t)STUDIO_SESS_NEW_CHAT);
    (void)is_new_chat;

    if (st->ctx_kind == STUDIO_CTX_PINS) {
#if STUDIO_HAS_LOCAL_AI
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Address all open Workbench review pins cleanly in studio.c and resolve them.", true);
            return;
        }
#endif
#if STUDIO_HAS_DEMOS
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
#endif
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AB_BAKE) {
#if STUDIO_HAS_LOCAL_AI
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Bake the selected Workbench A/B Review winner into clean production C11 without ig_ab_register.", true);
            return;
        }
#endif
#if STUDIO_HAS_DEMOS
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
#endif
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AUTOFIX) {
#if STUDIO_HAS_LOCAL_AI
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Fix all compiler and WCAG stage audit issues while preserving functionality.", true);
            return;
        }
#endif
#if STUDIO_HAS_DEMOS
        ig_agent_collapse_all_steps(ev->ctx, st->agent);
        (void)ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_USER, "Fix all WCAG stage audit issues.");
        uint32_t tidx = ig_agent_append_turn(ev->ctx, st->agent, IG_AGENT_ASSISTANT, "");
        studio_begin_scripted_stream(
            st, tidx,
            "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues across XS and Full widths.",
            "studio.c", "Patch studio.c", k_studio_build_clean,
            STUDIO_ACT_COMPILE_AUTOFIX_FULL, "Re-auditing & checking XS...");
#endif
    }
}

#if STUDIO_HAS_LOCAL_AI
static void studio_on_composer_send(ig_ctx_t *ctx, const char *text, void *ud) {
    (void)ctx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (st && text && text[0]) studio_send_ai_prompt(st, text, true);
}

static void studio_on_composer_cancel(ig_ctx_t *ctx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st || !st->agent) return;
    st->pending_tool_active  = false;
    st->auto_repair_attempts = 2u;
    uint32_t tidx = studio_active_turn_idx(st);
    if (tidx != STUDIO_STEP_NONE) {
        if (st->ai_stream_step_idx != STUDIO_STEP_NONE) {
            IG_BATCH(ctx) {
                ig_agent_set_step_streaming(ctx, st->agent, tidx, st->ai_stream_step_idx, false);
                ig_agent_update_step(ctx, st->agent, tidx, st->ai_stream_step_idx,
                                     IG_AGENT_STEP_WARN, "Stopped by user", "cancelled");
            }
            st->ai_stream_step_idx = STUDIO_STEP_NONE;
        } else if (st->ai_status_step_idx != STUDIO_STEP_NONE) {
            ig_agent_update_step(ctx, st->agent, tidx, st->ai_status_step_idx,
                                 IG_AGENT_STEP_WARN, "Stopped by user", "cancelled");
            st->ai_status_step_idx = STUDIO_STEP_NONE;
        } else {
            (void)ig_agent_add_step(ctx, st->agent, tidx, IG_AGENT_STEP_WARN,
                                    "Stopped by user", "cancelled", NULL, NULL);
        }
    }
    st->ai_stream_step_idx = STUDIO_STEP_NONE;
    ig_agent_cancel(ctx, st->agent);
    studio_sync_context_and_mobile(st);
}

static void studio_on_chip_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st || u->idx >= STUDIO_PROMPT_CHIPS) return;
    if (ig_doc_is_alive(ev->ctx, u->st->prompt_doc)) {
        const char *txt = k_studio_prompt_chip_texts[u->idx];
        ig_doc_set_text(ev->ctx, u->st->prompt_doc, txt, strlen(txt));
        ig_doc_set_cursor(ev->ctx, u->st->prompt_doc, (uint32_t)strlen(txt), false);
    }
}

static void studio_on_model_btn_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    ig_sig_set_bool(ev->ctx, st->model_pop_open, !ig_sig_get_bool(ev->ctx, st->model_pop_open));
}

static void studio_on_model_doc_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_server_preset_click(ig_ev_t *ev, void *ud) {
    studio_btn_ud_t *u = (studio_btn_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st || u->idx >= STUDIO_SERVER_PRESET_COUNT) return;
    const studio_server_preset_t *p = &k_studio_server_presets[u->idx];
    if (ig_doc_is_alive(ev->ctx, u->st->endpoint_doc)) {
        ig_doc_set_text(ev->ctx, u->st->endpoint_doc, p->endpoint, strlen(p->endpoint));
    }
    if (ig_doc_is_alive(ev->ctx, u->st->model_doc)) {
        ig_doc_set_text(ev->ctx, u->st->model_doc, p->model, strlen(p->model));
    }
    studio_sync_model_btn_label(u->st);
}
#endif /* STUDIO_HAS_LOCAL_AI */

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

#if STUDIO_HAS_LOCAL_AI
static void studio_on_key_capture(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->agent) return;
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        if (!ig_sig_get_bool(ev->ctx, st->is_guided_sig) &&
            !ig_sig_get_bool(ev->ctx, ig_agent_busy_sig(st->agent))) {
            studio_send_ai_prompt(st, NULL, true);
            ev->prevent_default = true;
        }
    }
}
#endif /* STUDIO_HAS_LOCAL_AI */

/* ==================== IG_CHAT_THREAD Empty-State & Mode-Adaptive Footers ==================== */

static void studio_mount_empty_state(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);
    (void)sid;

    IG_MOUNT(ctx, parent) {
#if STUDIO_HAS_DEMOS
        if (sid >= 0 && sid < (int32_t)STUDIO_GUIDED_COUNT) {
            const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
            static const char *const k_demo_titles[STUDIO_GUIDED_COUNT] = {
                "Build & Audit", "A/B Review", "Review Pins",
            };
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
#if STUDIO_HAS_LOCAL_AI
        else
#endif
#endif /* STUDIO_HAS_DEMOS */
#if STUDIO_HAS_LOCAL_AI
        {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.25f, 0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Start a local AI chat", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT("Connect a local OpenAI-compatible server (Ollama, llama.cpp, or LM Studio) to inspect, patch, compile, and audit studio.c across multiple turns. Zero network calls happen until you send.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                    for (uint32_t ci = 0u; ci < STUDIO_PROMPT_CHIPS; ci++) {
                        studio_btn_ud_t *cu = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*cu));
                        if (cu) { cu->st = st; cu->idx = ci; }
                        ig_node_t b = IG_BUTTON(&(ig_btn_t){
                            .label = k_studio_prompt_chip_labels[ci],
                            .variant = IG_BTN_SURFACE,
                            .on_click = studio_on_chip_click, .ud = cu,
                        });
                        site_btn_borderless(ctx, b);
                    }
                }
            }
        }
#endif /* STUDIO_HAS_LOCAL_AI */
    }
}

#if STUDIO_HAS_DEMOS
static void studio_mount_replay_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_PLAY, .a11y_label = "Replay demo",
            .tooltip = "Reset demo to clean start", .variant = IG_BTN_GHOST,
            .on_click = studio_on_replay_click, .ud = st,
        });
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

static void studio_mount_demo_footer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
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
                    (void)IG_SHOW(st->telemetry_visible_sig, studio_mount_telemetry_pill, NULL, st);
                }
                ig_node_t try_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Local AI", .a11y_label = "Switch to Local AI Chat",
                    .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_GHOST,
                    .on_click = studio_on_try_local_ai_click, .ud = st,
                });
                if (!ig_node_is_null(try_btn)) {
                    ig_layout_in_t tli = *ig_node_get_layout(ctx, try_btn);
                    tli.pad = ig_pad_xy_rem(0.36f, 0.26f);
                    ig_node_set_layout(ctx, try_btn, &tli);
                    ig_router_wire_prefetch(ctx, try_btn, "/studio/local-ai");
                }
            }
        }
    }
}
#endif /* STUDIO_HAS_DEMOS */

#if STUDIO_HAS_LOCAL_AI
static void studio_mount_local_ctx_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.35f),
                        .pad = ig_pad_xy_rem(0.55f, 0.32f), .w = ig_pct(100.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.50f },
        }) {
            IG_BADGE(&(ig_badge_t){ .label_sig = st->ctx_label_sig, .tone_sig = st->ctx_tone_sig });
            IG_BUTTON(&(ig_btn_t){
                .label_sig = st->ctx_btn_label_sig, .a11y_label = "Send Workbench context to Local AI",
                .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SOLID,
                .on_click = studio_on_ctx_action_click, .ud = st,
            });
        }
    }
}

static void studio_mount_local_ctx_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        ig_node_t cp = IG_SHOW(st->ctx_visible_sig, studio_mount_local_ctx_pill, NULL, st);
        if (!ig_node_is_null(cp)) {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, cp);
            cli.width = ig_pct(100.0f); cli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, cp, &cli);
        }
    }
}

static void studio_mount_model_picker_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        st->model_pop_anchor = IG_BUTTON(&(ig_btn_t){
            .label_sig  = st->model_btn_label,
            .a11y_label = "Configure local AI model",
            .icon       = IG_ICON_SLIDERS,
            .variant    = IG_BTN_GHOST,
            .on_click   = studio_on_model_btn_click,
            .ud         = st,
        });
        if (!ig_node_is_null(st->model_pop_anchor)) {
            ig_layout_in_t mli = *ig_node_get_layout(ctx, st->model_pop_anchor);
            mli.flex_shrink = 0.0f;
            mli.pad         = ig_pad_xy_rem(0.45f, 0.25f);
            ig_node_set_layout(ctx, st->model_pop_anchor, &mli);
        }
    }
}

static void studio_mount_local_ai_composer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            IG_CHAT_COMPOSER(&(ig_chat_composer_t){
                .agent             = st->agent,
                .doc               = st->prompt_doc,
                .placeholder       = "Ask local AI to build or refine C11 UI...",
                .send_label        = "Send",
                .stop_label        = "Stop",
                .a11y_label        = "Agent prompt composer",
                .min_rows          = 2u,
                .max_rows          = 4u,
                .mount_banner_slot = studio_mount_local_ctx_slot,
                .mount_left_slot   = studio_mount_model_picker_btn,
                .on_send           = studio_on_composer_send,
                .on_cancel         = studio_on_composer_cancel,
                .ud                = st,
            });

            IG_POPOVER(&(ig_popover_t){
                .open = st->model_pop_open, .anchor = st->model_pop_anchor,
                .side = IG_SIDE_TOP, .max_w = ig_rem(25.0f),
                .a11y_label = "Local AI server settings",
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f),
                                .w = ig_rem(23.0f), .max_w = ig_pct(100.0f) },
                }) {
                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                        .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                        IG_TEXT("Local AI Server", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
                        IG_BADGE(&(ig_badge_t){ .text = "100% Local", .tone = IG_TONE_SUCCESS });
                    }
                    IG_TEXT("OpenAI-compatible endpoint for multi-turn Workbench tools (read, patch, compile, audit, pins & A/B).", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .wrap = true, .w = ig_pct(100.0f) }) {
                        for (uint32_t pi = 0u; pi < STUDIO_SERVER_PRESET_COUNT; pi++) {
                            studio_btn_ud_t *pu = (studio_btn_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*pu));
                            if (pu) { pu->st = st; pu->idx = pi; }
                            ig_node_t pb = IG_BUTTON(&(ig_btn_t){
                                .label = k_studio_server_presets[pi].label,
                                .a11y_label = k_studio_server_presets[pi].label,
                                .variant = IG_BTN_SURFACE,
                                .on_click = studio_on_server_preset_click, .ud = pu,
                            });
                            site_btn_borderless(ctx, pb);
                        }
                    }
                    IG_TEXT("Endpoint URL", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc = st->endpoint_doc, .placeholder = "http://localhost:11434/v1/chat/completions",
                        .a11y_label = "Local AI endpoint URL",
                    });
                    IG_TEXT("Model name", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc = st->model_doc, .placeholder = "qwen2.5-coder:14b",
                        .a11y_label = "Local AI model name",
                        .on_change = studio_on_model_doc_change, .ud = st,
                    });
                    IG_TEXT("Recommended: 14B+ coding model (or qwen2.5-coder:7b on 8 GB GPUs).", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                    });
                    IG_TEXT("Quick start (Ollama with CORS & 16k ctx):", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                    });
                    IG_SHELL_CMD(&(ig_shell_cmd_t){
                        .cmd = "OLLAMA_CONTEXT_LENGTH=16384 OLLAMA_ORIGINS=\"*\" ollama serve",
                        .a11y_label = "Copy Ollama setup command", .show_copy_toast = true,
                    });
                }
            }
        }
    }
}
#endif /* STUDIO_HAS_LOCAL_AI */

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_UI_H */
