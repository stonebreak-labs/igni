#ifndef IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_H
#define IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_H

#include "site_state.h"
#include "site_stage_dots.h"
#include "site_studio_compiler.h"

#include "site_home_playground_presets.h"

static void home_play_mount_diag(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .max_w = ig_rem(26.0f),
                        .max_h = ig_rem(7.5f), .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.65f, 0.45f), .align_y = IG_STRETCH,
                        .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f, .inner_rim = 0.12f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_DANGER_FG, .radius_rem = 0.15f },
            }) {}
            IG_TEXT_BIND(app->home_play_diag, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                .monospace = true, .wrap = true, .selectable = true,
            });
        }
    }
}

static void home_status_dot_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    int32_t tone = ig_sig_get_i32(ctx, app->home_play_tone);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_color_tok_t dot_tok = IG_TOK_ACCENT;
    ig_color_tok_t fg_tok  = IG_TOK_ACCENT_FG;
    if (tone == (int32_t)IG_TONE_SUCCESS) {
        dot_tok = IG_TOK_SUCCESS_FG;
        fg_tok  = IG_TOK_SUCCESS_FG;
    } else if (tone == (int32_t)IG_TONE_WARNING) {
        dot_tok = IG_TOK_WARNING_FG;
        fg_tok  = IG_TOK_WARNING_FG;
    } else if (tone == (int32_t)IG_TONE_DANGER) {
        dot_tok = IG_TOK_DANGER_FG;
        fg_tok  = IG_TOK_DANGER_FG;
    }
    if (ig_node_is_alive(ctx, app->home_play_status_dot)) {
        ig_node_set_bg_tok(ctx, app->home_play_status_dot, dot_tok);
    }
    if (ig_node_is_alive(ctx, rt->status_lbl)) {
        ig_node_set_fg_tok(ctx, rt->status_lbl, fg_tok);
    }
}

static void home_play_tabs_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !ig_sig_is_alive(ctx, rt->preset_sig)) return;
    int32_t active = ig_sig_get_i32(ctx, rt->preset_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        bool sel = ((int32_t)i == active);
        if (ig_node_is_alive(ctx, rt->tab_btns[i])) {
            ig_style_t st = *ig_node_get_style(ctx, rt->tab_btns[i]);
            st.bg_kind = sel ? IG_BG_SOLID : IG_BG_NONE;
            st.bg_tok  = sel ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE;
            ig_node_set_style(ctx, rt->tab_btns[i], &st);
            ig_a11y_set_states(ctx, rt->tab_btns[i], IG_A11Y_STATE_SELECTED, sel);
        }
        if (ig_node_is_alive(ctx, rt->tab_dots[i])) {
            ig_display_t want = sel ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            if (ig_node_get_layout(ctx, rt->tab_dots[i])->display != want) {
                ig_node_set_display(ctx, rt->tab_dots[i], want);
            }
        }
        if (ig_node_is_alive(ctx, rt->tab_lbls[i])) {
            ig_node_set_fg_tok(ctx, rt->tab_lbls[i],
                                sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY);
        }
    }
}

static void home_play_layout_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !ig_node_is_alive(ctx, rt->frame_box)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float w_rem = ig_node_bp_width_rem(ctx, rt->frame_box);
    int32_t wide = (w_rem + 1e-3f >= 52.0f) ? 1 : 0;
    if (wide == rt->last_wide) return;
    rt->last_wide = wide;
    if (ig_sig_is_alive(ctx, rt->wide_sig)) {
        ig_sig_set_bool(ctx, rt->wide_sig, wide != 0);
    }
}

static void home_play_lp_set(ig_ctx_t *ctx, home_play_rt_t *rt, uint64_t delta) {
    if (!ctx || !rt) return;
    char cue[48];
    char hint[128];
    snprintf(cue, sizeof(cue), "%llu layout %s", (unsigned long long)delta,
             delta == 1u ? "pass" : "passes");
    if (delta == 0u) {
        snprintf(hint, sizeof(hint),
                 "Live signal updated in place \xE2\x80\x94 0 layout passes.");
    } else {
        snprintf(hint, sizeof(hint),
                 "Live signal updated (%llu layout %s).",
                 (unsigned long long)delta, delta == 1u ? "pass" : "passes");
    }
    IG_BATCH(ctx) {
        if (ig_sig_is_alive(ctx, rt->lp_str)) {
            ig_sig_set_str(ctx, rt->lp_str, cue);
        }
        if (ig_sig_is_alive(ctx, rt->status_hint_sig)) {
            ig_sig_set_str(ctx, rt->status_hint_sig, hint);
        }
    }
}

static void home_play_lp_on_ev(ig_ev_t *ev, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->app) return;
    if (ev->type == IG_EV_POINTER_DOWN) {
        rt->dragging = true;
    } else if (ev->type == IG_EV_POINTER_UP) {
        rt->dragging = false;
    } else if (ev->type == IG_EV_POINTER_MOVE && !rt->dragging) {
        return;
    }
    if (!ig_node_is_alive(ev->ctx, rt->app->home_play_preview_root)) return;
    if (ig_node_eq(ev->target, rt->app->home_play_preview_root)) return;
    uint8_t dm = ig_node_dirty_mask(ev->ctx, rt->app->home_play_preview_root);
    if ((dm & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u) {
        rt->ev_base    = ig_layout_stats(ev->ctx).layout_pass_count;
        rt->pending_ev = true;
    } else {
        rt->pending_ev = false;
        home_play_lp_set(ev->ctx, rt, 0u);
    }
}

static void home_play_lp_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->pending_ev) return;
    /* ig_node_on_layout fires right before ig_layout_solve increments layout_pass_count */
    uint64_t cur   = ig_layout_stats(ctx).layout_pass_count + 1u;
    uint64_t delta = (cur >= rt->ev_base) ? (cur - rt->ev_base) : 1u;
    rt->pending_ev = false;
    home_play_lp_set(ctx, rt, delta);
}

static void home_play_branch_cleanup(void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!rt || !rt->app || !rt->app->ctx) return;
    site_app_t *app = rt->app;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IG_NODE_NULL;
    app->home_play_preview_root = IG_NODE_NULL;
    app->home_play_status_dot   = IG_NODE_NULL;
    app->home_play_host_scope   = IG_SCOPE_NULL;
    rt->editor                  = IG_NODE_NULL;
    rt->status_lbl              = IG_NODE_NULL;
    rt->code_toggle_btn         = IG_NODE_NULL;
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        rt->tab_btns[i] = IG_NODE_NULL;
        rt->tab_dots[i] = IG_NODE_NULL;
        rt->tab_lbls[i] = IG_NODE_NULL;
    }
}

static void home_play_mount_tabs(ig_ctx_t *ctx, home_play_rt_t *rt) {
    int32_t cur = ig_sig_is_alive(ctx, rt->preset_sig) ? ig_sig_get_i32(ctx, rt->preset_sig) : 0;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.25f),
                    .align_y = IG_CENTER, .wrap = true },
        .role   = IG_A11Y_ROLE_TABLIST,
        .a11y_label = "Playground C11 source files",
    }) {
        for (uint32_t ti = 0u; ti < HOME_PLAY_PRESET_COUNT; ti++) {
            bool active = ((int32_t)ti == cur);
            ig_node_t tbtn = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.65f, 0.25f),
                            .min_h = ig_rem(2.05f), .cursor = IG_CURSOR_POINTER,
                            .no_shrink = true },
                .style  = { .bg_tok = active ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE,
                            .radius_rem = 0.35f },
                .role   = IG_A11Y_ROLE_TAB,
                .a11y_label = k_home_play_presets[ti].a11y_label,
            });
            ig_a11y_set_states(ctx, tbtn, IG_A11Y_STATE_FOCUSABLE, true);
            ig_a11y_set_states(ctx, tbtn, IG_A11Y_STATE_SELECTED, active);
            IG_INTO(tbtn) {
                ig_node_t tdot = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_rem(0.42f), .h = ig_rem(0.42f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.25f },
                });
                if (!active) ig_node_set_display(ctx, tdot, IG_DISPLAY_NONE);
                ig_node_t tlbl = IG_TEXT(k_home_play_presets[ti].filename, &(ig_text_t){
                    .role = IG_TYPE_CODE_SM,
                    .fg_tok = active ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                rt->tab_btns[ti] = tbtn;
                rt->tab_dots[ti] = tdot;
                rt->tab_lbls[ti] = tlbl;
            }
            home_play_tab_ud_t *tu =
                (home_play_tab_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_tab_ud_t));
            if (tu) {
                tu->rt  = rt;
                tu->idx = (int32_t)ti;
                ig_node_on(ctx, tbtn, IG_EV_CLICK,    false, home_play_on_tab_click, tu);
                ig_node_on(ctx, tbtn, IG_EV_KEY_DOWN, false, home_play_on_tab_key,   tu);
            }
        }
    }
}

static void home_play_mount_actions(ig_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .wrap = true }) {
        ig_node_t rst_btn = IG_BUTTON(&(ig_btn_t){
            .label = "Reset",
            .a11y_label = "Reset Home C11 playground to default",
            .variant = IG_BTN_GHOST,
            .on_click = home_play_on_reset, .ud = rt,
        });
        {
            ig_layout_in_t rli = *ig_node_get_layout(ctx, rst_btn);
            rli.pad   = ig_pad_xy_rem(0.50f, 0.20f);
            rli.min_h = ig_rem(2.05f);
            ig_node_set_layout(ctx, rst_btn, &rli);
            ig_node_t rlbl = ig_node_last_child(ctx, rst_btn);
            if (ig_node_is_alive(ctx, rlbl) && ig_node_kind(ctx, rlbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, rlbl, IG_TYPE_SMALL, IG_TOK_FG_SECONDARY,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }

        /* Co-located Live / Modified / Compile-Speed Pill right next to Compile & Run */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .gap = ig_rem(0.35f), .pad = ig_pad_xy_rem(0.58f, 0.20f),
                        .max_w = ig_rem(16.0f), .min_w = ig_px(0.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_rem(0.38f), .h = ig_rem(0.38f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
            }) {
                app->home_play_status_dot = ig_builder_parent(ctx);
            }
            rt->status_lbl = IG_TEXT_BIND(app->home_play_status, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
            });
        }

        ig_node_t cmp_btn = IG_BUTTON(&(ig_btn_t){
            .label = "Compile & Run",
            .a11y_label = "Compile and run Home C11 playground (Ctrl+Enter)",
            .icon = IG_ICON_PLAY,
            .variant = IG_BTN_SOLID,
            .on_click = home_play_on_compile_click, .ud = rt,
        });
        {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, cmp_btn);
            cli.pad   = ig_pad_xy_rem(0.60f, 0.20f);
            cli.min_h = ig_rem(2.05f);
            ig_node_set_layout(ctx, cmp_btn, &cli);
            ig_node_t clbl = ig_node_last_child(ctx, cmp_btn);
            if (ig_node_is_alive(ctx, clbl) && ig_node_kind(ctx, clbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, clbl, IG_TYPE_SMALL, IG_TOK_SURFACE_BASE,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
}

static void home_play_mount_editor_pane(ig_ctx_t *ctx, home_play_rt_t *rt, float h_rem) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
    }) {
        app->home_play_editor_node = IG_CODE_EDITOR(&(ig_editor_t){
            .doc          = app->home_play_doc,
            .lang         = IG_LANG_C11,
            .line_numbers = true,
            .compact      = true,
            .flush        = true,
            .wrap         = true,
            .w            = ig_pct(100.0f),
            .h            = ig_rem(h_rem),
            .on_change    = home_play_on_doc_change,
            .ud           = rt,
            .a11y_label   = "Home inline C11 playground editor",
        });
        rt->editor = app->home_play_editor_node;
    }
}

static void home_play_mount_preview_stage(ig_ctx_t *ctx, home_play_rt_t *rt, bool narrow) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .pad = narrow ? ig_pad_xy_rem(0.95f, 1.05f) : ig_pad_xy_rem(1.35f, 1.25f),
                    .gap = ig_rem(0.75f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f },
    }) {
        ig_shader_t dots_sh = site_stage_dots_register(ctx);
        if (!ig_shader_is_null(dots_sh)) {
            ig_node_t dots_cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader     = dots_sh,
                .w          = ig_pct(100.0f),
                .h          = ig_pct(100.0f),
                .a11y_label = "Preview stage dot grid",
            });
            ig_layout_in_t dli = *ig_node_get_layout(ctx, dots_cv);
            dli.pos     = IG_POS_ABSOLUTE;
            dli.inset_x = ig_px(0.0f);
            dli.inset_y = ig_px(0.0f);
            ig_node_set_layout(ctx, dots_cv, &dli);
            ig_node_set_pointer_events(ctx, dots_cv, IG_PE_NONE);
            ig_a11y_set_role(ctx, dots_cv, IG_A11Y_ROLE_NONE);
        }

        app->home_play_preview_root = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                        .max_w = ig_rem(26.0f), .pad = ig_pad_rem(1.25f),
                        .gap = ig_rem(0.85f), .clip_overflow = true,
                        .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD,
                        .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.75f,
                        .elev = IG_ELEV_2, .inner_rim = 0.145f },
            .role   = IG_A11Y_ROLE_REGION,
            .a11y_label = "Home live C11 preview",
        });
        ig_node_set_portal_root(ctx, app->home_play_preview_root, true);
        IG_SHOW(app->home_play_has_err, home_play_mount_diag, NULL, app);
    }
}

static void home_play_finish_branch(ig_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    app->home_play_host_scope = ig_scope_current(ctx);
    if (!ig_node_is_null(app->home_play_preview_root)) {
        ig_node_on_layout(ctx, app->home_play_preview_root, home_play_lp_on_layout, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_DOWN, false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_MOVE, false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_UP,   false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_CLICK,        false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_KEY_DOWN,     false, home_play_lp_on_ev, rt);
    }
    (void)ig_effect_create(ctx, home_play_tabs_sync, rt);
    (void)ig_effect_create(ctx, home_status_dot_sync, rt);

    int32_t idx = ig_sig_is_alive(ctx, rt->preset_sig) ? ig_sig_get_i32(ctx, rt->preset_sig) : 0;
    if (idx < 0 || (uint32_t)idx >= HOME_PLAY_PRESET_COUNT) idx = 0;
    site_studio_mount_native_fn(ctx, app, app->home_play_host_scope,
                                app->home_play_preview_root,
                                k_home_play_presets[(uint32_t)idx].native_mount);
}

static void home_play_mount_wide(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    ig_on_cleanup(ctx, home_play_branch_cleanup, rt);

    IG_MOUNT(ctx, parent) {
        /* Unified Top Chrome Bar: File Tabs Left | Reset + Status Pill + Compile & Run Right */
        IG_ROW(&(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .gap = ig_rem(0.50f), .w = ig_pct(100.0f),
            .pad = ig_pad_xy_rem(0.90f, 0.50f),
        }) {
            home_play_mount_tabs(ctx, rt);
            home_play_mount_actions(ctx, rt);
        }

        /* 1px Top Hairline */
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Middle Split: 1.52fr 1fr with 1px BORDER_SUBTLE vertical hairline gap */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {
            IG_GRID(&(ig_grid_t){
                .cols = "1.52fr 1fr",
                .gap  = ig_px(1.0f),
            }) {
                home_play_mount_editor_pane(ctx, rt, 35.5f);
                home_play_mount_preview_stage(ctx, rt, false);
            }
        }
    }

    home_play_finish_branch(ctx, rt);
}

static void home_play_mount_narrow(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    ig_on_cleanup(ctx, home_play_branch_cleanup, rt);
    bool open = ig_sig_is_alive(ctx, rt->code_open_sig)
              ? ig_sig_get_bool(ctx, rt->code_open_sig) : false;

    IG_MOUNT(ctx, parent) {
        /* 1. Live Interactive Preview FIRST on small screens */
        home_play_mount_preview_stage(ctx, rt, true);

        /* 1px Hairline */
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* 2. Full-Width Collapsible Source Toggle Bar */
        ig_node_t tgl = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .min_h = ig_rem(2.40f),
                        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true,
                        .gap = ig_rem(0.45f), .pad = ig_pad_xy_rem(0.95f, 0.45f),
                        .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
            .role   = IG_A11Y_ROLE_BUTTON,
            .a11y_label = "Toggle C11 source editor",
        });
        ig_a11y_set_states(ctx, tgl, IG_A11Y_STATE_FOCUSABLE, true);
        ig_a11y_set_states(ctx, tgl, IG_A11Y_STATE_EXPANDED, open);
        rt->code_toggle_btn = tgl;
        IG_INTO(tgl) {
            IG_TEXT_BIND(rt->code_toggle_lbl_sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .wrap = true, .non_selectable = true,
            });
            ig_node_t af_node = IG_TEXT_BIND(rt->active_file_sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                .non_selectable = true,
            });
            if (ig_node_is_alive(ctx, af_node)) {
                ig_layout_in_t afli = *ig_node_get_layout(ctx, af_node);
                afli.max_w = ig_pct(100.0f);
                afli.min_w = ig_px(0.0f);
                ig_node_set_layout(ctx, af_node, &afli);
            }
        }
        ig_node_on(ctx, tgl, IG_EV_CLICK,    false, home_play_on_code_toggle_click, rt);
        ig_node_on(ctx, tgl, IG_EV_KEY_DOWN, false, home_play_on_code_toggle_key,   rt);

        /* 3. Collapsible Code Drawer (Tabs + Reset/Status/Compile & Run + Soft-Wrapped Editor) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            .style  = { .visible_sig = rt->code_open_sig },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}

            IG_ROW(&(ig_row_t){
                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .wrap = true, .gap = ig_rem(0.50f), .w = ig_pct(100.0f),
                .pad = ig_pad_xy_rem(0.90f, 0.50f),
            }) {
                home_play_mount_tabs(ctx, rt);
                home_play_mount_actions(ctx, rt);
            }

            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}

            home_play_mount_editor_pane(ctx, rt, 20.0f);
        }
    }

    home_play_sync_toggle_lbl(ctx, rt);
    home_play_finish_branch(ctx, rt);
}

static void home_play_on_open_studio(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1);
}

static void site_home_mount_playground(ig_ctx_t *ctx, site_app_t *app, ig_node_t bp_ref_node,
                                       bool compact, ig_node_t *out_h2) {
    ig_ctx_t *_ig_ctx = ctx;
    bool play_wide = (ig_node_bp_width_rem(ctx, bp_ref_node) + 1e-3f >= 52.0f);

    home_play_rt_t *play_rt = (home_play_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_rt_t));
    if (play_rt) {
        play_rt->app                 = app;
        play_rt->preset_sig          = ig_sig_i32(ctx, 0);
        play_rt->wide_sig            = ig_sig_bool(ctx, play_wide);
        play_rt->code_open_sig       = ig_sig_bool(ctx, false);
        play_rt->code_toggle_lbl_sig = ig_sig_str(ctx, "");
        play_rt->active_file_sig     = ig_sig_str(ctx, k_home_play_presets[0].filename);
        play_rt->status_hint_sig     = ig_sig_str(ctx, k_home_play_default_hint);
        play_rt->lp_str              = ig_sig_str(ctx, k_home_play_default_cue);
        play_rt->last_wide           = play_wide ? 1 : 0;
        home_play_sync_toggle_lbl(ctx, play_rt);
    }

    ig_node_t play_card_node = IG_NODE_NULL;

    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                    .w = ig_pct(100.0f), .max_w = ig_rem(74.0f) },
    }) {
        play_card_node = ig_builder_parent(ctx);

        /* Clean Header Row Above Studio Frame: Title + Subtitle Left | Open Full Studio Right */
        IG_ROW(&(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
            .gap = ig_rem(0.75f), .wrap = true, .w = ig_pct(100.0f),
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                            .flex_shrink_set = true, .flex_shrink = 1.0f },
            }) {
                IG_TEXT("LIVE PLAYGROUND", &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                });
                ig_node_t h2 = IG_TEXT("Try Pure C Live", &(ig_text_t){
                    .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                if (out_h2) *out_h2 = h2;
                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                ig_a11y_set_heading_level(ctx, h2, 2u);
                IG_TEXT("A real C11 compiler runs locally right here \xE2\x80\x94 edit the code below to compile and hot-swap live GPU UI in milliseconds, with zero server.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }

            ig_node_t hdr_studio_btn = IG_BUTTON(&(ig_btn_t){
                .label      = "Open Full Studio \xE2\x86\x92",
                .a11y_label = "Open Full C11 Studio workspace",
                .href       = "#/studio",
                .variant    = IG_BTN_GHOST,
                .on_click   = home_play_on_open_studio,
                .ud         = app,
            });
            ig_router_wire_prefetch(ctx, hdr_studio_btn, "/studio");
            {
                ig_layout_in_t hli = *ig_node_get_layout(ctx, hdr_studio_btn);
                hli.pad   = ig_pad_xy_rem(0.55f, 0.24f);
                hli.min_h = ig_rem(2.05f);
                ig_node_set_layout(ctx, hdr_studio_btn, &hli);
                ig_node_t hlbl = ig_node_last_child(ctx, hdr_studio_btn);
                if (ig_node_is_alive(ctx, hlbl) && ig_node_kind(ctx, hlbl) == IG_NODE_TEXT) {
                    ig_node_set_text_style(ctx, hlbl, IG_TYPE_SMALL, IG_TOK_ACCENT_FG,
                                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
                }
            }
        }

        /* Unified Single-Frame Studio Window */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                        .inner_rim = 0.145f },
        }) {
            if (play_rt) play_rt->frame_box = ig_builder_parent(ctx);

            /* Responsive Body Slot: Side-by-side Studio (>= 52rem) vs Preview-first + Collapsible Source (< 52rem) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            }) {
                if (play_rt) {
                    IG_SHOW(play_rt->wide_sig, home_play_mount_wide, home_play_mount_narrow, play_rt);
                }
            }

            /* 1px Bottom Hairline */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}

            /* Slim Full-Width Bottom Status Bar */
            IG_ROW(&(ig_row_t){
                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .wrap = true, .gap = ig_rem(0.60f), .w = ig_pct(100.0f),
                .pad = ig_pad_xy_rem(1.00f, 0.52f),
            }) {
                if (play_rt) {
                    IG_TEXT_BIND(play_rt->status_hint_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true,
                    });
                    IG_TEXT_BIND(play_rt->lp_str, &(ig_text_t){
                        .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                        .monospace = true, .wrap = true,
                    });
                }
            }
        }
    }

    if (!ig_node_is_null(play_card_node) && play_rt) {
        ig_node_on(ctx, play_card_node, IG_EV_KEY_DOWN, true, home_play_on_key_capture, play_rt);
    }
    if (play_rt) {
        (void)ig_effect_create(ctx, home_play_layout_sync, play_rt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_H */
