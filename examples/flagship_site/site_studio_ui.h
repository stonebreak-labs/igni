#ifndef IGNI_FLAGSHIP_SITE_STUDIO_UI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_UI_H

/* ==================== UI Callbacks ==================== */

typedef struct {
    studio_wb_t *st;
    uint32_t     turn_idx;
    uint32_t     step_idx;
} studio_step_ud_t;

typedef struct {
    studio_wb_t *st;
    uint32_t     idx;
} studio_btn_ud_t;

static void studio_on_thread_select_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st || st->syncing_select) return;
    if (idx < 0 || idx >= (int32_t)STUDIO_SESSION_COUNT) idx = 0;
    /* Guided demos ALWAYS open in a clean, fresh ready state — ZERO auto-play until Start Demo! */
    studio_select_session(st, (uint32_t)idx, false, false);
}

static void studio_on_start_demo_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    studio_select_session(st, (uint32_t)sid, true, false);
}

static void studio_on_new_chat_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, false);
}

static void studio_on_try_local_ai_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    /* Switch cleanly into Local AI Chat while preserving the current live stage! */
    studio_select_session(st, STUDIO_SESS_NEW_CHAT, false, true);
}

static void studio_on_replay_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    if (sid < 0 || sid >= (int32_t)STUDIO_GUIDED_COUNT) sid = 0;
    /* Reset guided demo cleanly back to its fresh ready state (never auto-play). */
    studio_select_session(st, (uint32_t)sid, false, false);
}

static void studio_on_rate_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ctx || !st) return;
    /* Seamlessly adapt mid-stream pacing and tok/s window to the new speed! */
    if (st->streamer.streaming && !st->streamer.is_live_sse) {
        st->streamer.t0_ms          = 0.0;
        st->streamer.last_ms        = 0.0;
        st->streamer.tokens_emitted = 0.0;
        st->streamer.token_accum    = 0.0;
        char pill[64];
        studio_format_tok_rate(studio_rate_target_tok_s(idx), 0.4, false, pill, sizeof(pill));
        ig_sig_set_str(ctx, st->telemetry_sig, pill);
    }
}

static void studio_on_toggle_step_code(ig_ev_t *ev, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!ev || !ev->ctx || !u || !u->st) return;
    if (u->turn_idx >= u->st->turn_count) return;
    studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    ig_sig_t csig = t->steps[u->step_idx].code_open_sig;
    ig_sig_set_bool(ev->ctx, csig, !ig_sig_get_bool(ev->ctx, csig));
}

static void studio_on_step_code_key(ig_ev_t *ev, void *ud) {
    if (!ev) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        studio_on_toggle_step_code(ev, ud);
        ev->prevent_default = true;
    }
}

static void studio_on_ctx_action_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->real_wb) return;
    int32_t sid = ig_sig_get_i32(ev->ctx, st->session_sig);
    bool is_new_chat = (sid == (int32_t)STUDIO_SESS_NEW_CHAT);

    if (st->ctx_kind == STUDIO_CTX_PINS) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Address all open Workbench review pins cleanly in studio.c and resolve them.", true);
            return;
        }
        uint32_t open_n = ig_wb_comment_open_count(st->real_wb);
        char user_msg[96];
        snprintf(user_msg, sizeof(user_msg), "Fix %u open review %s and verify XS width.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");
        char reply_msg[224];
        snprintf(reply_msg, sizeof(reply_msg),
                 "Patched studio.c for all %u open review %s with responsive wrapping and live status progress, verified 0 WCAG issues at XS, and resolved every pin in the Workbench.",
                 (unsigned)open_n, open_n == 1u ? "pin" : "pins");

        const char *target_src = (sid == (int32_t)STUDIO_SESS_REVIEW_PINS)
                               ? k_studio_pins_after : k_studio_build_clean;
        studio_collapse_open_code_steps(st);
        (void)studio_turn_append(st, STUDIO_ROLE_USER, user_msg);
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        studio_begin_scripted_stream(st, tidx, reply_msg, "studio.c", "Patch studio.c",
                                     target_src, STUDIO_ACT_COMPILE_PINS_FIX_XS,
                                     "Compiling & resolving pins...");
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AB_BAKE) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Bake the selected Workbench A/B Review winner into clean production C11 without ig_ab_register.", true);
            return;
        }
        int32_t win_opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *short_name = (win_opt == 1) ? "Option A" : (win_opt == 2 ? "Option B" : "Original");
        const char *full_name  = (win_opt == 1) ? "Option A (Metrics)"
                               : (win_opt == 2 ? "Option B (Rollout)" : "Original");
        const char *baked = studio_ab_baked_code(win_opt);

        char user_msg[96];
        snprintf(user_msg, sizeof(user_msg), "Bake %s into clean production C11.", short_name);
        char step_lbl[64];
        snprintf(step_lbl, sizeof(step_lbl), "Bake studio.c (%s)", short_name);
        char reply_msg[224];
        snprintf(reply_msg, sizeof(reply_msg),
                 "Baked %s into clean production C11 with temporary ig_ab_register() hooks stripped and hot-reloaded the Workbench stage.",
                 full_name);

        st->wb_ab_baked = true;
        ig_wb_set_sidebar_tab(st->real_wb, IG_WB_TAB_NONE);

        studio_collapse_open_code_steps(st);
        (void)studio_turn_append(st, STUDIO_ROLE_USER, user_msg);
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        studio_begin_scripted_stream(st, tidx, reply_msg, "studio.c", step_lbl,
                                     baked, STUDIO_ACT_COMPILE_CUSTOM_CLEAN,
                                     "Compiling clean C11...");
        return;
    }

    if (st->ctx_kind == STUDIO_CTX_AUTOFIX) {
        if (is_new_chat) {
            studio_send_ai_prompt(st, "Fix all compiler and WCAG stage audit issues while preserving functionality.", true);
            return;
        }
        studio_collapse_open_code_steps(st);
        (void)studio_turn_append(st, STUDIO_ROLE_USER, "Fix all WCAG stage audit issues.");
        uint32_t tidx = studio_turn_append(st, STUDIO_ROLE_AGENT, "");
        studio_begin_scripted_stream(
            st, tidx,
            "Applied semantic Stonebreak tokens and >= 24px wrapping controls; live stage audit now reports 0 WCAG issues across XS and Full widths.",
            "studio.c", "Patch studio.c", k_studio_build_clean,
            STUDIO_ACT_COMPILE_AUTOFIX_FULL, "Re-auditing & checking XS...");
    }
}

static void studio_on_send_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    if (st->ai_busy) {
        st->ai_req_gen++;
        st->pending_tool_active  = false;
        st->auto_repair_attempts = 2u; /* do not auto-retry after explicit Stop */
        if (st->app && st->app->studio_ai_send_fn) {
            st->app->studio_ai_send_fn(STUDIO_AI_OP_CANCEL, "", 0u);
        }
        st->ai_busy = false;
        uint32_t tidx = st->streamer.turn_idx;
        if (tidx < st->turn_count && st->ai_status_step_idx < STUDIO_MAX_TOOL_STEPS) {
            studio_turn_update_step(st, tidx, st->ai_status_step_idx,
                                    STUDIO_STEP_WARN, "Stopped by user", "cancelled");
        }
        studio_stop_stream(st, "Stopped", IG_TONE_WARNING, true);
        IG_BATCH(ev->ctx) {
            ig_sig_set_bool(ev->ctx, st->ai_busy_sig, false);
            ig_sig_set_str(ev->ctx, st->ai_send_label_sig, "Send");
        }
        return;
    }
    studio_send_ai_prompt(st, NULL, true);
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
    bool open = ig_sig_get_bool(ev->ctx, st->model_pop_open);
    ig_sig_set_bool(ev->ctx, st->model_pop_open, !open);
}

static void studio_on_backend_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx; (void)idx;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_webgpu_model_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx; (void)idx;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_model_doc_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    studio_sync_model_btn_label((studio_wb_t *)ud);
}

static void studio_on_webgpu_load_click(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st || !st->app || !st->app->studio_ai_send_fn) return;
    if (st->ai_webgpu_loading) return;
    int32_t wm = ig_sig_get_i32(ev->ctx, st->ai_webgpu_model_sig);
    if (wm < 0 || wm >= (int32_t)STUDIO_WEBGPU_MODEL_COUNT) wm = 0;
    st->ai_webgpu_loading = true;
    IG_BATCH(ev->ctx) {
        ig_sig_set_str(ev->ctx, st->ai_status_sig, "Initializing WebGPU model on demand...");
        ig_sig_set_i32(ev->ctx, st->ai_status_tone, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_f32(ev->ctx, st->ai_progress_sig, 0.08f);
        ig_sig_set_bool(ev->ctx, st->ai_show_progress, true);
    }
    st->app->studio_ai_send_fn(STUDIO_AI_OP_WEBGPU_LOAD, k_studio_webgpu_models[wm],
                               (uint32_t)strlen(k_studio_webgpu_models[wm]));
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

static void studio_on_prompt_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    studio_wb_t *st = (studio_wb_t *)ud;
    if (st && !st->ai_busy) studio_send_ai_prompt(st, NULL, true);
}

static void studio_on_key_capture(ig_ev_t *ev, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!ev || !ev->ctx || !st) return;
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        if (!ig_sig_get_bool(ev->ctx, st->is_guided_sig)) {
            studio_send_ai_prompt(st, NULL, true);
            ev->prevent_default = true;
        }
    }
}

/* ==================== Left Pane Mount Helpers ==================== */

static void studio_mount_step_icon(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    int32_t s = ig_sig_get_i32(ctx, t->steps[u->step_idx].status_sig);
    ig_icon_t ic = IG_ICON_ZAP;
    ig_color_tok_t fg = IG_TOK_ACCENT_FG;
    if (s == (int32_t)STUDIO_STEP_DONE) {
        ic = IG_ICON_CHECK;
        fg = IG_TOK_SUCCESS_FG;
    } else if (s == (int32_t)STUDIO_STEP_WARN) {
        ic = IG_ICON_WARNING;
        fg = IG_TOK_WARNING_FG;
    } else if (s == (int32_t)STUDIO_STEP_ERROR) {
        ic = IG_ICON_ERROR;
        fg = IG_TOK_DANGER_FG;
    }
    IG_MOUNT(ctx, parent) {
        IG_ICON(ic, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = fg });
    }
}

static void studio_mount_step_chevron(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    bool open = ig_sig_get_bool(ctx, t->steps[u->step_idx].code_open_sig);
    IG_MOUNT(ctx, parent) {
        IG_ICON(open ? IG_ICON_CHEVRON_DOWN : IG_ICON_CHEVRON_RIGHT,
                &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG });
    }
}

static void studio_mount_step_code_live(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    const studio_tool_step_t *sp = &t->steps[u->step_idx];
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Streaming C11 source",
        }) {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.75f, 0.36f) }) {
                IG_TEXT(sp->code_title[0] ? sp->code_title : "studio.c", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                });
                IG_TEXT("Streaming...", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                });
            }
            studio_hairline(ctx);
            ig_node_t sc = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .max_h = ig_rem(14.5f),
                            .pad = ig_pad_trbl_rem(0.55f, 0.70f, 0.70f, 0.70f),
                            .scroll_y = true, .auto_gutter = true, .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            });
            if (!ig_node_is_null(sc)) {
                if (u->st->streamer.streaming &&
                    u->st->streamer.turn_idx == u->turn_idx &&
                    u->st->streamer.code_step_idx == u->step_idx) {
                    u->st->streamer.code_scroll = sc;
                }
                IG_INTO(sc) {
                    IG_TEXT_BIND(sp->code_text_sig, &(ig_text_t){
                        .role      = IG_TYPE_CODE,
                        .fg_tok    = IG_TOK_FG_PRIMARY,
                        .monospace = true,
                        .wrap      = true,
                    });
                }
            }
        }
    }
}

static void studio_mount_step_code_final(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    const studio_tool_step_t *sp = &t->steps[u->step_idx];
    const char *src = studio_step_code_str(sp);
    if (!src || !src[0]) return;
    IG_MOUNT(ctx, parent) {
        ig_build_code_block_spec(ctx, &(ig_code_block_t){
            .title           = sp->code_title[0] ? sp->code_title : "studio.c",
            .code            = src,
            .lang            = IG_LANG_C11,
            .a11y_label      = "Read-only generated C11 source",
            .copy_button     = true,
            .show_copy_toast = true,
        });
    }
}

static void studio_mount_step_code(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_step_ud_t *u = (studio_step_ud_t *)ud;
    if (!u || !u->st || u->turn_idx >= u->st->turn_count) return;
    const studio_turn_t *t = &u->st->turns[u->turn_idx];
    if (u->step_idx >= t->step_count) return;
    const studio_tool_step_t *sp = &t->steps[u->step_idx];
    IG_MOUNT(ctx, parent) {
        ig_node_t sw = IG_SHOW(sp->code_live_sig, studio_mount_step_code_live,
                               studio_mount_step_code_final, u);
        if (!ig_node_is_null(sw)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, sw);
            li.width = ig_pct(100.0f);
            ig_node_set_layout(ctx, sw, &li);
        }
    }
}

static void studio_mount_tool_step_row(ig_ctx_t *ctx, ig_node_t parent, studio_wb_t *st,
                                       uint32_t tidx, uint32_t si) {
    const studio_tool_step_t *sp = &st->turns[tidx].steps[si];
    studio_step_ud_t *su = (studio_step_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(*su));
    if (su) { su->st = st; su->turn_idx = tidx; su->step_idx = si; }

    IG_MOUNT(ctx, parent) {
        if (sp->has_code) {
            char a11y[96];
            const char *lbl_now = ig_sig_get_str(ctx, sp->label_sig);
            snprintf(a11y, sizeof(a11y), "Toggle C11 code for %s",
                     (lbl_now && lbl_now[0]) ? lbl_now : "studio.c");
            ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN,
                            .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f),
                            .pad = ig_pad_xy_rem(0.50f, 0.28f),
                            .w = ig_pct(100.0f), .min_h = ig_rem(2.05f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.42f },
                .role   = IG_A11Y_ROLE_BUTTON,
                .a11y_label = a11y,
            });
            if (!ig_node_is_null(row)) {
                ig_style_t rsty = *ig_node_get_style(ctx, row);
                rsty.cursor = IG_CURSOR_POINTER;
                ig_node_set_style(ctx, row, &rsty);
                ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(ctx, row, IG_EV_CLICK,    false, studio_on_toggle_step_code, su);
                ig_node_on(ctx, row, IG_EV_KEY_DOWN, false, studio_on_step_code_key,    su);
                IG_INTO(row) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .align_y = IG_CENTER, .wrap = true }) {
                        (void)IG_REACTIVE_SLOT(sp->code_open_sig, studio_mount_step_chevron, su);
                        (void)IG_REACTIVE_SLOT(sp->status_sig, studio_mount_step_icon, su);
                        IG_TEXT_BIND(sp->label_sig, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                            .monospace = true, .wrap = true,
                        });
                    }
                    IG_TEXT_BIND(sp->metric_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .overflow = IG_TEXT_ELLIPSIS,
                    });
                }
            }
            ig_node_t code_slot = IG_SHOW(sp->code_open_sig, studio_mount_step_code, NULL, su);
            if (!ig_node_is_null(code_slot)) {
                ig_layout_in_t cli = *ig_node_get_layout(ctx, code_slot);
                cli.width = ig_pct(100.0f);
                ig_node_set_layout(ctx, code_slot, &cli);
            }
        } else {
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.35f, 0.14f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .align_y = IG_CENTER, .wrap = true }) {
                    (void)IG_REACTIVE_SLOT(sp->status_sig, studio_mount_step_icon, su);
                    IG_TEXT_BIND(sp->label_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }
                IG_TEXT_BIND(sp->metric_sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                });
            }
        }
    }
}

static void studio_mount_chat_turns(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t sid = ig_sig_get_i32(ctx, st->session_sig);

    IG_MOUNT(ctx, parent) {
        if (st->turn_count == 0u && sid >= 0 && sid < (int32_t)STUDIO_GUIDED_COUNT) {
            /* Clean, welcoming ready state for every guided demo — ZERO auto-play until Start Demo! */
            const studio_session_spec_t *sess = studio_get_session((uint32_t)sid);
            static const char *const k_demo_titles[STUDIO_GUIDED_COUNT] = {
                "Build & Audit",
                "A/B Review",
                "Review Pins",
            };
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_xy_rem(0.25f, 0.55f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                        .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                    });
                    IG_TEXT(k_demo_titles[sid], &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
                IG_TEXT(sess->summary, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label      = "Start Demo",
                        .a11y_label = "Start guided demo",
                        .icon       = IG_ICON_PLAY,
                        .variant    = IG_BTN_SOLID,
                        .on_click   = studio_on_start_demo_click,
                        .ud         = st,
                    });
                }
            }
        } else if (st->turn_count == 0u && sid == (int32_t)STUDIO_SESS_NEW_CHAT) {
            /* Calm borderless empty state for Local AI Chat */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.25f, 0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Start a local AI chat", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT("Connect a local 7B+ tool-calling server (Ollama / llama.cpp) to inspect, patch, compile, and audit studio.c across multiple turns — or try WebGPU for a single-turn C11 preview. Zero network calls happen until you send.", &(ig_text_t){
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
        } else {
            for (uint32_t i = 0u; i < st->turn_count; i++) {
            const studio_turn_t *t = &st->turns[i];
            if (t->role == STUDIO_ROLE_USER) {
                /* Unmistakably right-aligned compact user bubble (zero loud 'YOU' header!) */
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_END }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.75f, 0.55f),
                                    .max_w = ig_pct(86.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.75f },
                    }) {
                        IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }
            } else {
                /* Left-aligned open borderless Agent prose + indented Workbench Tool-Call rows */
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.08f, 0.12f),
                                    .w = ig_pct(100.0f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER }) {
                        IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                            .size_rem = 0.78f, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        IG_TEXT("Agent", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        });
                    }

                    /* Open borderless prose directly on chat surface */
                    IG_TEXT_BIND(t->text_sig, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });

                    /* Compact indented Workbench Tool-Call rows underneath */
                    if (t->step_count > 0u) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.20f),
                                        .pad = ig_pad_trbl_rem(0.08f, 0.0f, 0.0f, 0.65f),
                                        .w = ig_pct(100.0f) },
                        }) {
                            ig_node_t steps_box = ig_builder_parent(ctx);
                            for (uint32_t si = 0u; si < t->step_count; si++) {
                                studio_mount_tool_step_row(ctx, steps_box, st, i, si);
                            }
                        }
                    }
                }
            }
            }
        }
    }
}

static void studio_mount_webgpu_progress(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_PROGRESS_BAR(&(ig_progress_t){
            .label = "Model download & shader compile",
            .value = st->ai_progress_sig,
            .tone  = IG_TONE_ACCENT,
        });
    }
}

static void studio_mount_model_popover_body(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    int32_t backend = ig_sig_get_i32(ctx, st->ai_backend_sig);

    IG_MOUNT(ctx, parent) {
        if (backend == 0) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    IG_TEXT("OpenAI-compatible SSE endpoint", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .text = "Recommended", .tone = IG_TONE_SUCCESS });
                }
                IG_TEXT("Full multi-turn Workbench tool loop (read, patch, compile, audit, pins & A/B).", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->endpoint_doc,
                    .placeholder = "http://localhost:11434/v1/chat/completions",
                    .a11y_label  = "Local AI endpoint URL",
                });
                IG_TEXT("Model name (7B+ tool-calling recommended)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = st->model_doc,
                    .placeholder = "qwen2.5-coder:7b",
                    .a11y_label  = "Local AI model name",
                    .on_change   = studio_on_model_doc_change, .ud = st,
                });
                IG_TEXT("Run Ollama or llama.cpp with qwen2.5-coder:7b or qwen3:8b and CORS enabled (OLLAMA_ORIGINS=\"*\" ollama serve).", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        } else {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    IG_TEXT("In-Browser WebGPU", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){ .text = "Experimental", .tone = IG_TONE_WARNING });
                }
                IG_TEXT("Experimental sandbox (single-turn C11 preview)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                {
                    ig_node_t msel = IG_SELECT(&(ig_select_t){
                        .options   = k_studio_webgpu_labels,
                        .count     = STUDIO_WEBGPU_MODEL_COUNT,
                        .selected  = st->ai_webgpu_model_sig,
                        .w         = ig_pct(100.0f),
                        .on_change = studio_on_webgpu_model_change,
                        .ud        = st,
                    });
                    if (!ig_node_is_null(msel)) {
                        ig_a11y_set_label(ctx, msel, "WebGPU model choice");
                    }
                }
                ig_node_t load_btn = IG_BUTTON(&(ig_btn_t){
                    .label = "Load WebGPU Model", .icon = IG_ICON_ZAP,
                    .variant = IG_BTN_SOLID,
                    .on_click = studio_on_webgpu_load_click, .ud = st,
                });
                if (!ig_node_is_null(load_btn)) {
                    ig_layout_in_t lbi = *ig_node_get_layout(ctx, load_btn);
                    lbi.width = ig_pct(100.0f);
                    ig_node_set_layout(ctx, load_btn, &lbi);
                }
                /* IG_SHOW guarantees 0px height when hidden and clean in-flow layout when loading! */
                {
                    ig_node_t ps = IG_SHOW(st->ai_show_progress, studio_mount_webgpu_progress, NULL, st);
                    if (!ig_node_is_null(ps)) {
                        ig_layout_in_t pli = *ig_node_get_layout(ctx, ps);
                        pli.width = ig_pct(100.0f);
                        ig_node_set_layout(ctx, ps, &pli);
                    }
                }
                /* Full-width wrapping status well — NEVER a non-wrapping IG_BADGE! */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.55f, 0.42f),
                                .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.42f },
                }) {
                    IG_TEXT_BIND(st->ai_status_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }
                IG_TEXT("0 bytes fetched until you click Load. For multi-turn Workbench tools, use Local Server with a 7B+ model.", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }
    }
}

static void studio_mount_replay_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon       = IG_ICON_PLAY,
            .a11y_label = "Replay demo",
            .tooltip    = "Reset demo to clean start",
            .variant    = IG_BTN_GHOST,
            .on_click   = studio_on_replay_click,
            .ud         = st,
        });
    }
}

static void studio_mount_telemetry_pill(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        IG_BADGE(&(ig_badge_t){
            .label_sig = st->telemetry_sig,
            .tone_sig  = st->telemetry_tone_sig,
        });
    }
}

static void studio_mount_demo_ctx_bar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    IG_MOUNT(ctx, parent) {
        ig_node_t btn = IG_BUTTON(&(ig_btn_t){
            .label_sig  = st->ctx_btn_label_sig,
            .a11y_label = "Run contextual Workbench action",
            .icon       = IG_ICON_ARROW_RIGHT,
            .variant    = IG_BTN_SOLID,
            .on_click   = studio_on_ctx_action_click, .ud = st,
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
            /* ONE contextual action button (Watch WCAG fix / Bake Option A / Fix 2 open pins) */
            {
                ig_node_t cb = IG_SHOW(st->ctx_visible_sig, studio_mount_demo_ctx_bar, NULL, st);
                if (!ig_node_is_null(cb)) {
                    ig_layout_in_t li = *ig_node_get_layout(ctx, cb);
                    li.width       = ig_pct(100.0f);
                    li.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cb, &li);
                }
            }
            studio_hairline(ctx);
            /* Clean Demo Footer: Speed [10/s | 100/s | 1k/s] + live tok/s pill + Local AI -> */
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.28f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER, .wrap = true }) {
                    ig_node_t lbl_speed = IG_TEXT("Speed", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    });
                    ig_node_t rate_seg = IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_studio_rate_labels,
                        .count      = 3u,
                        .active     = st->rate_sig,
                        .a11y_label = "Token streaming speed",
                        .on_change  = studio_on_rate_change,
                        .ud         = st,
                    });
                    if (!ig_node_is_null(rate_seg)) {
                        for (ig_node_t ch = ig_node_first_child(ctx, rate_seg);
                             !ig_node_is_null(ch);
                             ch = ig_node_next_sibling(ctx, ch)) {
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
                    .label      = "Local AI",
                    .a11y_label = "Switch to Local AI Chat",
                    .icon       = IG_ICON_ARROW_RIGHT,
                    .variant    = IG_BTN_GHOST,
                    .on_click   = studio_on_try_local_ai_click,
                    .ud         = st,
                });
                if (!ig_node_is_null(try_btn)) {
                    ig_layout_in_t tli = *ig_node_get_layout(ctx, try_btn);
                    tli.pad = ig_pad_xy_rem(0.36f, 0.26f);
                    ig_node_set_layout(ctx, try_btn, &tli);
                }
            }
        }
    }
}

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
            IG_BADGE(&(ig_badge_t){
                .label_sig = st->ctx_label_sig,
                .tone_sig  = st->ctx_tone_sig,
            });
            IG_BUTTON(&(ig_btn_t){
                .label_sig  = st->ctx_btn_label_sig,
                .a11y_label = "Send Workbench context to Local AI",
                .icon       = IG_ICON_ARROW_RIGHT,
                .variant    = IG_BTN_SOLID,
                .on_click   = studio_on_ctx_action_click, .ud = st,
            });
        }
    }
}

static void studio_mount_local_ai_composer(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_wb_t *st = (studio_wb_t *)ud;
    if (!st) return;
    static const char *const k_backend_labels[2] = { "Local Server", "WebGPU" };

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            /* Live Workbench Pin / A-B / Error Context Pill when present */
            {
                ig_node_t cp = IG_SHOW(st->ctx_visible_sig, studio_mount_local_ctx_pill, NULL, st);
                if (!ig_node_is_null(cp)) {
                    ig_layout_in_t cli = *ig_node_get_layout(ctx, cp);
                    cli.width       = ig_pct(100.0f);
                    cli.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cp, &cli);
                }
            }

            /* Real Local AI Prompt Composer */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.38f),
                            .pad = ig_pad_rem(0.52f), .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.60f,
                            .inner_rim = 0.12f },
            }) {
                IG_TEXTAREA(&(ig_textarea_t){
                    .doc             = st->prompt_doc,
                    .placeholder     = "Ask local AI to build or refine C11 UI...",
                    .a11y_label      = "Agent prompt composer",
                    .min_rows        = 2u,
                    .max_rows        = 4u,
                    .submit_on_enter = true,
                    .on_submit       = studio_on_prompt_submit,
                    .ud              = st,
                });
                IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                    .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                    st->model_pop_anchor = IG_BUTTON(&(ig_btn_t){
                        .label_sig  = st->model_btn_label,
                        .a11y_label = "Configure local AI model",
                        .icon       = IG_ICON_SLIDERS,
                        .variant    = IG_BTN_GHOST,
                        .on_click   = studio_on_model_btn_click, .ud = st,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER, .wrap = true }) {
                        (void)IG_SHOW(st->telemetry_visible_sig, studio_mount_telemetry_pill, NULL, st);
                        IG_BUTTON(&(ig_btn_t){
                            .label_sig  = st->ai_send_label_sig,
                            .a11y_label = "Send prompt to local AI",
                            .icon       = IG_ICON_ARROW_RIGHT,
                            .variant    = IG_BTN_SOLID,
                            .on_click   = studio_on_send_click, .ud = st,
                        });
                    }
                }
            }

            /* Clean Model Picker Popover (owned in the same scope as its anchor!) */
            IG_POPOVER(&(ig_popover_t){
                .open       = st->model_pop_open,
                .anchor     = st->model_pop_anchor,
                .side       = IG_SIDE_TOP,
                .max_w      = ig_rem(24.0f),
                .a11y_label = "Local AI model settings",
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                                .w = ig_rem(22.0f), .max_w = ig_pct(100.0f) },
                }) {
                    IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
                                        .align_y = IG_CENTER, .wrap = true, .gap = ig_rem(0.35f) }) {
                        IG_TEXT("Model & Runtime", &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                        });
                        IG_BADGE(&(ig_badge_t){ .text = "100% Local", .tone = IG_TONE_SUCCESS });
                    }
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_backend_labels,
                        .count      = 2u,
                        .active     = st->ai_backend_sig,
                        .a11y_label = "AI runtime backend",
                        .on_change  = studio_on_backend_change, .ud = st,
                    });
                    IG_REACTIVE_SLOT(st->ai_backend_sig, studio_mount_model_popover_body, st);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_UI_H */
