#ifndef IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_H
#define IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_scale_blackhole.h"

#include "site_widget_blackhole_sim.h"

static void site_bh_set_col_gap(ig_ctx_t *ctx, ig_node_t n, float rem_val) {
    if (!ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.gap_x = ig_rem(rem_val);
    li.gap_y = li.gap_x;
    ig_node_set_layout(ctx, n, &li);
}

static void site_bh_set_node_h(ig_ctx_t *ctx, ig_node_t n, float rem_val) {
    if (!ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.height = ig_rem(rem_val);
    li.min_h  = li.height;
    ig_node_set_layout(ctx, n, &li);
}

static void site_bh_sync_stage_height(ig_ctx_t *ctx, site_bh_rt_t *rt, ig_rect_t scroll_rect) {
    if (!ctx || !rt || scroll_rect.h < 120.0f) return;
    float rem_px = ig_ctx_tokens(ctx)->rem_px;
    if (rem_px < 10.0f) rem_px = 14.0f;

    float avail_h_rem = scroll_rect.h / rem_px;
    bool  tight       = (!rt->compact && avail_h_rem < 39.5f);
    float min_stage   = rt->compact ? 28.5f : (tight ? 33.5f : 38.5f);
    float stage_h_rem = (avail_h_rem > min_stage) ? avail_h_rem : min_stage;
    if (stage_h_rem > 76.0f) stage_h_rem = 76.0f;
    float target_h_px = stage_h_rem * rem_px;

    if (!rt->compact && tight != rt->is_tight) {
        rt->is_tight = tight;
        if (ig_node_is_alive(ctx, rt->stage_inner)) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, rt->stage_inner);
            li.pad = tight ? ig_pad_trbl_rem(0.85f, 1.85f, 0.85f, 1.85f)
                           : ig_pad_trbl_rem(1.85f, 1.85f, 1.50f, 1.85f);
            ig_node_set_layout(ctx, rt->stage_inner, &li);
        }
        site_bh_set_col_gap(ctx, rt->content_col, tight ? 0.55f : 1.15f);
        site_bh_set_col_gap(ctx, rt->rows_col,    tight ? 0.30f : 0.68f);
    }

    if (fabsf(target_h_px - rt->last_stage_h_px) > 1.0f ||
        fabsf(rem_px - rt->last_rem_px) > 0.25f) {
        rt->last_stage_h_px = target_h_px;
        rt->last_rem_px     = rem_px;
        site_bh_set_node_h(ctx, rt->stage_box,  stage_h_rem);
        site_bh_set_node_h(ctx, rt->runway_box, stage_h_rem * (rt->compact ? 3.2f : 4.2f));
        rt->last_pin_y = -1.0f;
        site_bh_apply_sticky_pin(ctx, rt, false);
    }
}

static void site_bh_on_scroll_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt) return;
    site_bh_sync_stage_height(ctx, rt, rect);
}

static void site_bh_on_stage_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt || rect.w < 60.0f || rect.h < 60.0f) return;
    if (fabsf(rect.w - rt->last_drs_w) > 16.0f) {
        rt->last_drs_w = rect.w;
        float base_scale = (rect.w > 1900.0f) ? 0.65f
                         : ((rect.w > 1600.0f) ? 0.75f : 1.0f);
        ig_shader_set_render_scale(ctx, base_scale);
        ig_shader_set_dynamic_scale(ctx, true, 120.0f, 0.55f);
    }
    site_bh_apply_sticky_pin(ctx, rt, false);
    site_bh_sync_visuals(ctx, rt, rt->t_display);
}

static void site_bh_on_track_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt || rect.w < 60.0f) return;
    if (fabsf(rect.w - rt->track_w) > 0.5f) {
        rt->track_w = rect.w;
        site_bh_sync_visuals(ctx, rt, rt->t_display);
    }
}

static void site_bh_on_dock_prog_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt || rect.w < 40.0f) return;
    if (fabsf(rect.w - rt->dock_prog_w) > 0.5f) {
        rt->dock_prog_w = rect.w;
        site_bh_sync_visuals(ctx, rt, rt->t_display);
    }
}

static void site_bh_on_scroll(ig_ev_t *ev, void *ud) {
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || rt->syncing_scroll) return;
    site_bh_apply_sticky_pin(ev->ctx, rt, true);
}

static void site_bh_scroll_to_u(ig_ctx_t *ctx, site_bh_rt_t *rt, float u) {
    float top_y = 0.0f, travel = 1.0f, scroll_y = 0.0f;
    if (!site_bh_runway_metrics(ctx, rt, &top_y, &travel, &scroll_y)) return;
    float uc = ig_clampf(u, 0.0f, 1.0f);
    float target_sy = top_y + uc * travel;
    rt->syncing_scroll = true;
    ig_node_set_scroll(ctx, rt->scroll_box, 0.0f, target_sy);
    rt->syncing_scroll = false;
    site_bh_apply_sticky_pin(ctx, rt, false);
}

static void site_bh_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt || rt->anim_mode == SITE_BH_IDLE) return;

    float dt = (float)dt_sec;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.05f) dt = 0.05f;

    if (rt->anim_mode == SITE_BH_SPRING) {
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

        int32_t beat = site_bh_beat_for_t(rt->t_display);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, rt->t_display);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (settled) {
                rt->anim_mode = SITE_BH_IDLE;
                ig_set(ctx, rt->anim_active, false);
            }
        }
        site_bh_sync_visuals(ctx, rt, rt->t_display);
        return;
    }

    rt->swirl_time += dt * 1.15f;

    if (rt->anim_mode == SITE_BH_JOURNEY) {
        rt->journey_t += dt;
        float jt = rt->journey_t;
        float u_pos = k_bh_stage_u[3];
        bool done = false;

        if (jt < 0.70f) {
            u_pos = k_bh_stage_u[0];
        } else if (jt < 2.55f) {
            u_pos = k_bh_stage_u[0] + (k_bh_stage_u[1] - k_bh_stage_u[0]) * site_bh_ease((jt - 0.70f) / 1.85f);
        } else if (jt < 3.25f) {
            u_pos = k_bh_stage_u[1];
        } else if (jt < 4.95f) {
            u_pos = k_bh_stage_u[1] + (k_bh_stage_u[2] - k_bh_stage_u[1]) * site_bh_ease((jt - 3.25f) / 1.70f);
        } else if (jt < 5.65f) {
            u_pos = k_bh_stage_u[2];
        } else if (jt < 7.50f) {
            u_pos = k_bh_stage_u[2] + (k_bh_stage_u[3] - k_bh_stage_u[2]) * site_bh_ease((jt - 5.65f) / 1.85f);
        } else if (jt < 8.70f) {
            u_pos = k_bh_stage_u[3];
        } else {
            u_pos = k_bh_stage_u[3];
            done = true;
        }

        float prog = site_bh_u_to_t(u_pos);
        rt->u_target = rt->u_display = u_pos;
        rt->t_target = rt->t_display = prog;
        rt->approach_target = rt->approach_display = 1.0f;
        rt->swirl_target = rt->swirl_time;

        site_bh_scroll_to_u(ctx, rt, u_pos);
        int32_t beat = site_bh_beat_for_t(prog);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, prog);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (done) {
                rt->anim_mode    = SITE_BH_IDLE;
                rt->is_playing   = false;
                rt->journey_done = true;
                ig_set(ctx, rt->play_lbl, "Replay");
                ig_set(ctx, rt->anim_active, false);
            }
        }
        site_bh_sync_visuals(ctx, rt, prog);
    } else if (rt->anim_mode == SITE_BH_GOTO_STAGE) {
        rt->goto_t += dt;
        float dur = (rt->goto_dur > 0.05f) ? rt->goto_dur : 0.55f;
        float g   = rt->goto_t / dur;
        bool done = (g >= 1.0f);
        float sy  = done ? rt->goto_to_sy
                         : (rt->goto_from_sy + (rt->goto_to_sy - rt->goto_from_sy) * site_bh_ease(g));
        rt->syncing_scroll = true;
        ig_node_set_scroll(ctx, rt->scroll_box, 0.0f, sy);
        rt->syncing_scroll = false;

        float top_y = 0.0f, travel = 1.0f, cur_sy = 0.0f;
        float u_cur = rt->u_display;
        if (site_bh_runway_metrics(ctx, rt, &top_y, &travel, &cur_sy)) {
            u_cur = ig_clampf((cur_sy - top_y) / travel, 0.0f, 1.0f);
            site_bh_apply_sticky_pin(ctx, rt, false);
        }
        float prog = site_bh_u_to_t(u_cur);
        rt->u_target = rt->u_display = u_cur;
        rt->t_target = rt->t_display = prog;
        rt->approach_target = rt->approach_display = 1.0f;
        rt->swirl_target = rt->swirl_time;

        int32_t beat = site_bh_beat_for_t(prog);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->progress, prog);
            if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            if (done) {
                rt->anim_mode  = SITE_BH_IDLE;
                rt->is_playing = false;
                ig_set(ctx, rt->anim_active, false);
            }
        }
        site_bh_sync_visuals(ctx, rt, prog);
    }
}

static void site_bh_on_play(ig_ev_t *ev, void *ud) {
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    ig_ctx_t *ctx = ev->ctx;

    if (ig_theme_reduced_motion(ctx)) {
        int32_t next = (ig_get(ctx, rt->stage_idx) + 1) % SITE_BH_STAGE_COUNT;
        float u_tgt  = k_bh_stage_u[next];
        float t_tgt  = site_bh_u_to_t(u_tgt);
        rt->anim_mode        = SITE_BH_IDLE;
        rt->is_playing       = false;
        rt->u_target         = rt->u_display = u_tgt;
        rt->t_target         = rt->t_display = t_tgt;
        rt->approach_target  = rt->approach_display = 1.0f;
        rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC + u_tgt * 8.2f;
        site_bh_scroll_to_u(ctx, rt, u_tgt);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->stage_idx, next);
            ig_set(ctx, rt->progress, t_tgt);
        }
        site_bh_sync_visuals(ctx, rt, t_tgt);
        return;
    }

    if (rt->is_playing) {
        rt->anim_mode  = SITE_BH_IDLE;
        rt->is_playing = false;
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->play_lbl, rt->journey_done ? "Replay" : "Play");
        }
        return;
    }

    float u0 = k_bh_stage_u[0];
    float t0 = site_bh_u_to_t(u0);
    rt->anim_mode        = SITE_BH_JOURNEY;
    rt->is_playing       = true;
    rt->journey_t        = 0.0f;
    rt->journey_done     = false;
    rt->u_target         = rt->u_display = u0;
    rt->t_target         = rt->t_display = t0;
    rt->approach_target  = rt->approach_display = 1.0f;
    rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC;
    site_bh_scroll_to_u(ctx, rt, u0);
    IG_BATCH(ctx) {
        ig_set(ctx, rt->stage_idx, 0);
        ig_set(ctx, rt->progress, t0);
        ig_set(ctx, rt->play_lbl, "Pause");
        ig_set(ctx, rt->anim_active, true);
    }
    site_bh_sync_visuals(ctx, rt, t0);
}

static void site_bh_on_stage_btn(ig_ev_t *ev, void *ud) {
    site_bh_stage_ud_t *su = (site_bh_stage_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->rt) return;
    ig_ctx_t     *ctx = ev->ctx;
    site_bh_rt_t *rt  = su->rt;
    int32_t       idx = su->idx;
    if (idx < 0 || idx >= SITE_BH_STAGE_COUNT) return;

    float target_u = k_bh_stage_u[idx];
    float target_t = site_bh_u_to_t(target_u);
    float top_y = 0.0f, travel = 1.0f, cur_sy = 0.0f;
    bool has_m = site_bh_runway_metrics(ctx, rt, &top_y, &travel, &cur_sy);
    float target_sy = has_m ? (top_y + target_u * travel) : 0.0f;
    const char *idle_lbl = rt->journey_done ? "Replay" : "Play";

    rt->is_playing = false;
    if (ig_theme_reduced_motion(ctx) || !has_m || fabsf(cur_sy - target_sy) < 2.0f) {
        rt->anim_mode        = SITE_BH_IDLE;
        rt->u_target         = rt->u_display = target_u;
        rt->t_target         = rt->t_display = target_t;
        rt->approach_target  = rt->approach_display = 1.0f;
        rt->swirl_time       = rt->swirl_target = SITE_BH_INIT_SWIRL_SEC + target_u * 8.2f;
        if (has_m) site_bh_scroll_to_u(ctx, rt, target_u);
        IG_BATCH(ctx) {
            ig_set(ctx, rt->anim_active, false);
            ig_set(ctx, rt->stage_idx, idx);
            ig_set(ctx, rt->progress, target_t);
            ig_set(ctx, rt->play_lbl, idle_lbl);
        }
        site_bh_sync_visuals(ctx, rt, target_t);
        return;
    }

    rt->anim_mode    = SITE_BH_GOTO_STAGE;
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

static void site_bh_on_stage_key(ig_ev_t *ev, void *ud) {
    site_bh_stage_ud_t *su = (site_bh_stage_ud_t *)ud;
    if (!ev || !ev->ctx || !su || !su->rt) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        site_bh_on_stage_btn(ev, ud);
        ev->stop_propagation = true;
    } else if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT) {
        int32_t next = (ev->key == IG_KEY_RIGHT)
                     ? ((su->idx + 1) % SITE_BH_STAGE_COUNT)
                     : ((su->idx + SITE_BH_STAGE_COUNT - 1) % SITE_BH_STAGE_COUNT);
        site_bh_stage_ud_t tmp = { .rt = su->rt, .idx = next };
        site_bh_on_stage_btn(ev, &tmp);
        if (ig_node_is_alive(ev->ctx, su->rt->stage_btns[next])) {
            ig_focus_set(ev->ctx, su->rt->stage_btns[next]);
        }
        ev->stop_propagation = true;
    }
}

static void site_mount_blackhole_runway(ig_ctx_t *ctx, site_app_t *app,
                                        ig_node_t scroll_node, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    float rem_px = ig_ctx_tokens(ctx)->rem_px;
    if (rem_px < 10.0f) rem_px = 14.0f;
    float avail_h_rem   = (win_h / rem_px) - 4.0f;
    float min_stage_rem = compact ? 28.5f : 38.0f;
    float stage_h_rem   = (avail_h_rem > min_stage_rem) ? avail_h_rem : min_stage_rem;
    if (stage_h_rem > 76.0f) stage_h_rem = 76.0f;
    float runway_h_rem  = stage_h_rem * (compact ? 3.2f : 4.2f);

    /* Anticipation Lead-In Cue Strip right above the Full-Bleed Sticky Scale Runway */
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .gap = ig_rem(compact ? 0.45f : 0.75f),
                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                    .pad = compact ? ig_pad_trbl_rem(0.35f, 0.55f, 0.10f, 0.55f)
                                   : ig_pad_trbl_rem(0.45f, 1.50f, 0.10f, 1.50f) },
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_grow(1.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}
        IG_TEXT(compact ? "SCROLL FOR SCALE  \xE2\x86\x93" : "SCROLL TO EXPLORE SCALE  \xE2\x86\x93", &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
            .monospace = true, .wrap = true, .align = IG_TEXT_CENTER,
            .non_selectable = true,
        });
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_grow(1.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}
    }

    site_bh_rt_t *brt = (site_bh_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_bh_rt_t));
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
        brt->app              = app;
        brt->shader           = site_scale_blackhole_register(ctx);
        brt->progress         = ig_tsig_f32(ctx, 0.0f);
        brt->stage_idx        = ig_tsig_i32(ctx, 0);
        brt->anim_active      = ig_tsig_bool(ctx, false);
        brt->play_lbl         = ig_tsig_str(ctx, "Play");
        brt->anim_mode        = SITE_BH_IDLE;
        brt->is_playing       = false;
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
        brt->last_stage_h_px  = stage_h_rem * rem_px;
        brt->last_rem_px      = rem_px;
        brt->last_beat        = -1;
        brt->last_styled_beat = -1;
        brt->last_pct         = -1;
        brt->last_theme_gen   = -1;
        brt->compact          = compact;
        brt->scroll_box       = scroll_node;
        brt->runway_box       = runway_box;
    }

    IG_INTO(runway_box) {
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
            ig_node_on_layout(ctx, stage_box, site_bh_on_stage_layout, brt);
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
                        .on_frame            = site_bh_on_frame,
                        .on_frame_ud         = brt,
                        .initial_params      = init_p,
                        .initial_param_count = SITE_BH_PARAM_FLOATS,
                        .decorative          = true,
                        .a11y_label          = "Fourth-wall gravitational lensing background",
                    });
                }

                ig_node_t content_col = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 0.42f : 1.15f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(64.0f) },
                    .style  = { .z_index = 2 },
                });
                if (brt) brt->content_col = content_col;
                IG_INTO(content_col) {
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
                                hs = IG_TEXT("True 1:1 linear scale across every byte \xE2\x80\x94 scroll down to pull back.", &(ig_text_t){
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
                                        .pad = ig_pad_xy_rem(0.75f, 0.36f),
                                        .max_w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f,
                                        .radius_rem = 0.50f, .elev = IG_ELEV_1 },
                        });
                        if (brt) brt->hdr_stat_pill = sp;
                        IG_INTO(sp) {
                            ig_node_t st = IG_TEXT("0 \xE2\x80\x93 1.5 MB  \xC2\xB7  Igni in full", &(ig_text_t){
                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                            if (brt) brt->hdr_stat_txt = st;
                        }
                    }

                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.14f), .w = ig_pct(100.0f) }) {
                        IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                            if (compact) {
                                ig_node_t r0 = site_bh_mount_ruler_lbl(ctx, 33.333f, IG_START,  IG_TEXT_LEFT,   "0");
                                ig_node_t r1 = site_bh_mount_ruler_lbl(ctx, 33.334f, IG_CENTER, IG_TEXT_CENTER, "750 KB");
                                ig_node_t r3 = site_bh_mount_ruler_lbl(ctx, 33.333f, IG_END,    IG_TEXT_RIGHT,  "1.5 MB");
                                if (brt) { brt->ruler_lbls[0] = r0; brt->ruler_lbls[1] = r1; brt->ruler_lbls[2] = IG_NODE_NULL; brt->ruler_lbls[3] = r3; }
                            } else {
                                ig_node_t r0 = site_bh_mount_ruler_lbl(ctx, 16.666f, IG_START,  IG_TEXT_LEFT,   "0");
                                ig_node_t r1 = site_bh_mount_ruler_lbl(ctx, 33.334f, IG_CENTER, IG_TEXT_CENTER, "500 KB");
                                ig_node_t r2 = site_bh_mount_ruler_lbl(ctx, 33.334f, IG_CENTER, IG_TEXT_CENTER, "1 MB");
                                ig_node_t r3 = site_bh_mount_ruler_lbl(ctx, 16.666f, IG_END,    IG_TEXT_RIGHT,  "1.5 MB");
                                if (brt) { brt->ruler_lbls[0] = r0; brt->ruler_lbls[1] = r1; brt->ruler_lbls[2] = r2; brt->ruler_lbls[3] = r3; }
                            }
                        }

                        ig_node_t rbox = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.55f) },
                        });
                        ig_node_t rvec = site_bh_add_vec_layer(ctx, rbox);
                        if (brt) brt->ruler_vec = rvec;
                    }

                    IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 0.24f : 0.68f), .w = ig_pct(100.0f) }) {
                        if (brt) brt->rows_col = ig_builder_parent(ctx);
                        char qt_badge_buf[32], elec_badge_buf[48];
                        {
                            const double hello_b = (double)IG_BENCH_HELLO_WASM_RAW_BYTES;
                            unsigned qt_m   = (unsigned)((25.0 * 1024.0 * 1024.0) / hello_b + 0.5);
                            unsigned elec_m = (unsigned)((150.0 * 1024.0 * 1024.0) / hello_b + 0.5);
                            snprintf(qt_badge_buf,   sizeof(qt_badge_buf),   "%u\xC3\x97 larger", qt_m);
                            snprintf(elec_badge_buf, sizeof(elec_badge_buf), "%u\xC3\x97 larger \xC2\xB7 Chromium + V8", elec_m);
                        }
                        for (int bi = 0; bi < SITE_BH_ROW_COUNT; bi++) {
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
                                            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                        });
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                                        .pad = ig_pad_xy_rem(0.42f, 0.12f),
                                                        .show_from_bp = IG_FROM_BP(IG_BP_MD) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.28f,
                                                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                        }) {
                                            const char *badge_txt = (bi == 5) ? qt_badge_buf
                                                                  : ((bi == 6) ? elec_badge_buf : k_bh_fp_badges[bi]);
                                            IG_TEXT(badge_txt, &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM,
                                                .fg_tok = (bi == 6) ? IG_TOK_WARNING_FG : IG_TOK_FG_TERTIARY,
                                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                            });
                                        }
                                    }

                                    ig_color_tok_t sz_tok = (bi == 0 || bi == 2) ? IG_TOK_ACCENT_FG
                                                          : ((bi == 1 || bi == 3) ? IG_TOK_WARNING_FG : IG_TOK_FG_PRIMARY);
                                    IG_TEXT(k_bh_fp_sizes[bi], &(ig_text_t){
                                        .role = compact ? IG_TYPE_CODE_SM : IG_TYPE_CODE,
                                        .fg_tok = sz_tok, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                    });
                                }

                                ig_node_t track = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(compact ? 0.48f : 0.78f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.28f,
                                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                });
                                ig_node_t bvec = site_bh_add_vec_layer(ctx, track);
                                ig_node_t hvec = site_bh_add_vec_layer(ctx, track);

                                if (brt) {
                                    brt->row_bar_vecs[bi] = bvec;
                                    brt->row_hi_vecs[bi]  = hvec;
                                    if (bi == 0) {
                                        ig_node_on_layout(ctx, track, site_bh_on_track_layout, brt);
                                    }
                                }
                            }
                        }
                    }
                }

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
                        IG_TEXT("Scroll back up to replay, or keep reading \xE2\x86\x93", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .wrap = true, .non_selectable = true,
                        });
                    }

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
                                ig_node_t pbtn = IG_BUTTON(&(ig_btn_t){
                                    .label      = "Play",
                                    .label_sig  = brt->play_lbl.sig,
                                    .a11y_label = "Play four-beat orders of magnitude scale journey",
                                    .icon       = IG_ICON_PLAY,
                                    .variant    = IG_BTN_SOLID,
                                    .on_click   = site_bh_on_play,
                                    .ud         = brt,
                                });
                                if (ig_node_is_alive(ctx, pbtn)) {
                                    ig_layout_in_t pli = *ig_node_get_layout(ctx, pbtn);
                                    pli.max_w = ig_rem(7.5f);
                                    ig_node_set_layout(ctx, pbtn, &pli);
                                }
                            }

                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .wrap = true,
                                            .gap = ig_rem(0.18f), .pad = ig_pad_rem(0.18f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                            .border_w = 1.0f, .radius_rem = 0.45f },
                                .role   = IG_A11Y_ROLE_TABLIST,
                                .a11y_label = "Celestial scale progression stages",
                            }) {
                                site_bh_stage_ud_t *suds = (site_bh_stage_ud_t *)ig_scope_calloc(
                                    ctx, (size_t)SITE_BH_STAGE_COUNT, sizeof(site_bh_stage_ud_t));
                                for (int32_t si = 0; si < SITE_BH_STAGE_COUNT; si++) {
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
                                        ig_node_on(ctx, sb, IG_EV_CLICK,    false, site_bh_on_stage_btn, &suds[si]);
                                        ig_node_on(ctx, sb, IG_EV_KEY_DOWN, false, site_bh_on_stage_key, &suds[si]);
                                    }
                                    IG_INTO(sb) {
                                        ig_node_t slbl = IG_TEXT(k_bh_stage_lbls[si], &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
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
                                site_bh_fill_text_box(ctx, pt);
                                if (brt) brt->pct_txt = pt;
                            }
                        }

                        ig_node_t prog_track = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .h = ig_px(5.0f), .no_shrink = true },
                        });
                        ig_node_t prail = site_bh_add_vec_layer(ctx, prog_track);
                        ig_node_t pfill = site_bh_add_vec_layer(ctx, prog_track);
                        if (brt) {
                            brt->dock_prog_rail = prail;
                            brt->dock_prog_fill = pfill;
                            ig_node_on_layout(ctx, prog_track, site_bh_on_dock_prog_layout, brt);
                        }
                    }
                }

                static const float k_dx_desk[SITE_BH_DEBRIS_COUNT] = { 0.72f, 0.20f, 0.70f, 0.24f, 0.40f, 0.28f, 0.66f, 0.72f };
                static const float k_dy_desk[SITE_BH_DEBRIS_COUNT] = { 0.20f, 0.68f, 0.70f, 0.52f, 0.76f, 0.26f, 0.34f, 0.50f };
                static const float k_dx_comp[SITE_BH_DEBRIS_COUNT] = { 0.44f, 0.08f, 0.42f, 0.10f, 0.30f, 0.12f, 0.40f, 0.44f };
                static const float k_dy_comp[SITE_BH_DEBRIS_COUNT] = { 0.20f, 0.58f, 0.62f, 0.34f, 0.66f, 0.24f, 0.30f, 0.44f };
                for (int di = 0; di < SITE_BH_DEBRIS_COUNT; di++) {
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
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                        });
                    }
                }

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
                    IG_TEXT("Igni  \xC2\xB7  " IG_BENCH_HELLO_WASM_RAW_STR "  \xC2\xB7  0 deps", &(ig_text_t){
                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                        .monospace = true, .non_selectable = true,
                    });
                }
            }
        }
    }

    if (brt) {
        ig_effect_create(ctx, site_bh_sync_effect, brt);
        if (!ig_node_is_null(scroll_node)) {
            ig_node_on(ctx, scroll_node, IG_EV_SCROLL, false, site_bh_on_scroll, brt);
            ig_node_on_layout(ctx, scroll_node, site_bh_on_scroll_layout, brt);
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_H */
