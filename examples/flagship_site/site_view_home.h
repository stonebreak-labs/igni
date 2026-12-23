#ifndef IGNI_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNI_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "../../tools/igni_cli_catalog.h"
#include "site_stonebreak_bg.h"
#include "site_home_playground.h"
#include "site_widget_blackhole.h"
#include "site_home_agents.h"

/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

typedef struct {
    ig_node_t stage;
    ig_node_t vec_grid;
    ig_node_t vec_accent;
    ig_node_t vec_chroma;
    ig_node_t glass;
} home_glass_demo_rt_t;

static void home_glass_demo_sync(ig_ctx_t *ctx, void *ud) {
    home_glass_demo_rt_t *rt = (home_glass_demo_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (ig_node_is_alive(ctx, rt->vec_grid)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        for (int s = 1; s <= 7; s++) {
            float x0 = (float)s * 45.0f;
            ig_path_move_to(&p, x0, 0.0f);
            ig_path_line_to(&p, x0, 180.0f);
        }
        ig_path_move_to(&p, 0.0f, 60.0f);  ig_path_line_to(&p, 360.0f, 60.0f);
        ig_path_move_to(&p, 0.0f, 120.0f); ig_path_line_to(&p, 360.0f, 120.0f);
        ig_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.10f : 0.08f), 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_grid, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_accent)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 84.0f, 76.0f, 48.0f);
        ig_path_rounded_rect(&p, 214.0f, 24.0f, 96.0f, 52.0f, 26.0f);
        ig_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            ig_rgba_a(th->accent, th->is_dark ? 0.72f : 0.42f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_accent, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_chroma)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 274.0f, 114.0f, 44.0f);
        ig_path_rounded_rect(&p, 48.0f, 118.0f, 116.0f, 22.0f, 11.0f);
        ig_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            ig_rgba_a(th->amber, th->is_dark ? 0.72f : 0.44f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_chroma, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->stage)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->stage);
        st.bg_kind         = IG_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.54f : 0.28f), 0.0f
        };
        st.grad_stops[1]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->amber, th->is_dark ? 0.34f : 0.16f), 0.58f
        };
        st.grad_stops[2]   = (ig_grad_stop_t){
            ig_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.72f), 1.0f
        };
        ig_node_set_style(ctx, rt->stage, &st);
    }
    if (ig_node_is_alive(ctx, rt->glass)) {
        ig_style_t cs = *ig_node_get_style(ctx, rt->glass);
        cs.bg_kind          = IG_BG_SOLID;
        cs.bg_tok           = IG_TOK_NONE;
        cs.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.64f : 0.80f);
        cs.border_tok       = IG_TOK_NONE;
        cs.border_w         = 0.0f;
        cs.elev             = IG_ELEV_2;
        cs.inner_rim        = 0.16f;
        cs.backdrop_blur_px = 20.0f;
        ig_node_set_style(ctx, rt->glass, &cs);
    }
}

static void home_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IG_NODE_NULL;
    app->home_play_preview_root = IG_NODE_NULL;
    app->home_play_status_dot   = IG_NODE_NULL;
    app->home_play_host_scope   = IG_SCOPE_NULL;
}

typedef struct {
    site_app_t *app;
    ig_node_t  hero_glass;
    ig_node_t  motion_btn;
} home_hero_rt_t;

static void home_bg_on_toggle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    bool cur = ig_sig_get_bool(ev->ctx, app->bg_anim_sig);
    ig_sig_set_bool(ev->ctx, app->bg_anim_sig, !cur);
}

static void home_hero_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_hero_rt_t *rt = (home_hero_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool anim_on = ig_sig_get_bool(ctx, rt->app->bg_anim_sig);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    if (!tok) return;

    if (ig_node_is_alive(ctx, rt->hero_glass)) {
        ig_rgba_t base = th ? th->bg_card : tok->surface_card;
        ig_node_set_bg_color(ctx, rt->hero_glass,
                              ig_rgba_a(base, tok->is_dark ? 0.52f : 0.80f));
    }
    if (ig_node_is_alive(ctx, rt->motion_btn)) {
        bool running = anim_on && !ig_calm_motion(ctx);
        ig_a11y_set_label(ctx, rt->motion_btn,
                           running ? "Pause ambient backdrop drift" : "Enable gentle ambient backdrop drift");
        ig_node_t ic = ig_node_first_child(ctx, rt->motion_btn);
        if (ig_node_is_alive(ctx, ic) && ig_node_kind(ctx, ic) == IG_NODE_ICON) {
            ig_node_set_icon(ctx, ic, running ? IG_ICON_PAUSE : IG_ICON_PLAY,
                              0.75f, IG_TOK_FG_SECONDARY, ig_rgba(0, 0, 0, 0));
        }
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t   scroll_node;
    ig_node_t   outer_col;
    ig_node_t   top_pad_col;
    ig_node_t   bottom_pad_col;
    ig_node_t   hero_glass;
    ig_node_t   eyebrow_pill;
    ig_node_t   sb_link;
    ig_node_t   hero_title_col;
    ig_node_t   editorial_col;
    ig_node_t   cli_card;
    ig_node_t   agents_card;
    ig_node_t   cta_card;
    ig_node_t   footer_row;
    ig_node_t   section_h2[4];
    bool        is_compact;
} home_bp_rt_t;

static void home_bp_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_bp_rt_t *rt = (home_bp_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !ig_node_is_alive(ctx, rt->scroll_node)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->scroll_node) <= IG_BP_SM);
    if (compact == rt->is_compact) return;
    rt->is_compact = compact;

    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->scroll_node);
        li.pad = ig_pad_trbl_rem(0.0f, 0.0f, compact ? 2.0f : 3.25f, 0.0f);
        ig_node_set_layout(ctx, rt->scroll_node, &li);
    }
    if (ig_node_is_alive(ctx, rt->outer_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->outer_col);
        li.gap_x = ig_rem(compact ? 1.85f : 2.85f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->outer_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->top_pad_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->top_pad_col);
        li.pad   = compact ? ig_pad_trbl_rem(1.0f, 0.55f, 0.0f, 0.55f)
                           : ig_pad_trbl_rem(2.0f, 1.50f, 0.0f, 1.50f);
        li.gap_x = ig_rem(compact ? 2.0f : 3.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->top_pad_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->bottom_pad_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->bottom_pad_col);
        li.pad = compact ? ig_pad_xy_rem(0.55f, 0.0f) : ig_pad_xy_rem(1.50f, 0.0f);
        ig_node_set_layout(ctx, rt->bottom_pad_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->hero_glass)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->hero_glass);
        li.pad   = compact ? ig_pad_xy_rem(1.10f, 1.45f)
                           : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f);
        li.gap_x = ig_rem(compact ? 0.95f : 1.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->hero_glass, &li);
    }
    if (ig_node_is_alive(ctx, rt->eyebrow_pill)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->eyebrow_pill);
        li.gap_x = ig_rem(compact ? 0.26f : 0.40f);
        li.gap_y = li.gap_x;
        li.pad   = compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                           : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f);
        ig_node_set_layout(ctx, rt->eyebrow_pill, &li);
    }
    if (ig_node_is_alive(ctx, rt->sb_link)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->sb_link);
        li.pad = ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
        ig_node_set_layout(ctx, rt->sb_link, &li);
    }
    if (ig_node_is_alive(ctx, rt->hero_title_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->hero_title_col);
        li.gap_x = ig_rem(compact ? 0.35f : 0.50f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->hero_title_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->editorial_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->editorial_col);
        li.gap_x = ig_rem(compact ? 2.0f : 3.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->editorial_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->cli_card)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->cli_card);
        li.pad = ig_pad_rem(compact ? 1.0f : 1.35f);
        ig_node_set_layout(ctx, rt->cli_card, &li);
    }
    if (ig_node_is_alive(ctx, rt->agents_card)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->agents_card);
        li.pad = ig_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f);
        ig_node_set_layout(ctx, rt->agents_card, &li);
    }
    if (ig_node_is_alive(ctx, rt->cta_card)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->cta_card);
        li.pad = ig_pad_rem(compact ? 1.10f : 1.65f);
        ig_node_set_layout(ctx, rt->cta_card, &li);
    }
    if (ig_node_is_alive(ctx, rt->footer_row)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->footer_row);
        li.gap_x = ig_rem(compact ? 0.55f : 0.90f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->footer_row, &li);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        if (ig_node_is_alive(ctx, rt->section_h2[i])) {
            ig_node_set_text_style(ctx, rt->section_h2[i],
                                   compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                   IG_TOK_FG_PRIMARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
        }
    }
}

static void home_on_link_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_link_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_NONE;
    st.bg_tok  = IG_TOK_NONE;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_TINTED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_go_examples(ig_ev_t *ev, void *ud)   { (void)ev; site_navigate_example((site_app_t *)ud, 0); }
static void home_on_go_studio(ig_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void home_on_go_docs_cli(ig_ev_t *ev, void *ud)   { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, (int32_t)site_find_doc_slug("igni-cli")); }

typedef struct {
    site_app_t *app;
    const char *path;
} home_dest_ud_t;

static void home_on_dest_click(ig_ev_t *ev, void *ud) {
    home_dest_ud_t *du = (home_dest_ud_t *)ud;
    if (!ev || !ev->ctx || !du || !du->path) return;
    ig_router_go(ev->ctx, du->path);
}

static void home_on_dest_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_on_dest_click(ev, ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_on_why_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_on_go_manifesto(ev, ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_on_open_stonebreak(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_sb_url[] = "https://stonebreak.dev";
    if (!ig_open_url(ev->ctx, k_sb_url)) {
        ig_clipboard_set(ev->ctx, k_sb_url, sizeof(k_sb_url) - 1u);
        if (app && app->toasts) {
            ig_toast_push(app->toasts, "Copied stonebreak.dev URL to clipboard", IG_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_open_github(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_repo_url[] = "https://github.com/stonebreak-labs/igni";
    if (!ig_open_url(ev->ctx, k_repo_url)) {
        ig_clipboard_set(ev->ctx, k_repo_url, sizeof(k_repo_url) - 1u);
        if (app && app->toasts) {
            ig_toast_push(app->toasts, "Copied GitHub URL to clipboard", IG_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_inspect_live(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    ig_inspector_t *insp = ig_win_inspector(ev->ctx, app->win);
    if (!insp) return;
    ig_inspector_toggle(insp);
}

static void home_on_inspect_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_on_inspect_live(ev, ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_mount_ext_link(ig_ctx_t *ctx, site_app_t *app, const char *label,
                                const char *a11y_label, ig_ev_fn on_click) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_node_t btn = IG_BUTTON(&(ig_btn_t){
        .a11y_label = a11y_label,
        .variant    = IG_BTN_GHOST,
        .tone       = IG_TONE_ACCENT,
        .on_click   = on_click,
        .ud         = app,
    });
    ig_layout_in_t fli = *ig_node_get_layout(ctx, btn);
    fli.pad         = ig_pad_xy_rem(0.48f, 0.16f);
    fli.gap_x       = ig_rem(0.28f);
    fli.align_items = IG_CENTER;
    fli.min_w       = ig_rem(2.05f);
    fli.min_h       = ig_rem(2.05f);
    ig_node_set_layout(ctx, btn, &fli);
    IG_INTO(btn) {
        IG_TEXT(label, &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
            .non_selectable = true,
        });
        IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
            .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
        });
    }
}

static void home_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base     = ig_layout_stats(ctx).layout_pass_count;
    app->home_play_host_scope = ig_scope_current(ctx);
    ig_on_cleanup(ctx, home_unmount_cleanup, app);

    ig_sig_set_str(ctx, app->home_play_status, "Live");
    ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_ACCENT);
    ig_bp_t bp   = ig_node_breakpoint(ctx, parent);
    bool compact = (bp <= IG_BP_SM);

    home_bp_rt_t *bp_rt = (home_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_bp_rt_t));
    if (bp_rt) {
        bp_rt->app        = app;
        bp_rt->is_compact = compact;
    }

    IG_MOUNT(ctx, parent) {
        ig_node_t home_scroll_node = IG_NODE_NULL;
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = ig_pad_trbl_rem(0.0f, 0.0f, compact ? 2.0f : 3.25f, 0.0f),
        }) {
            home_scroll_node = ig_builder_parent(ctx);
            if (bp_rt) bp_rt->scroll_node = home_scroll_node;

            IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 1.85f : 2.85f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                if (bp_rt) bp_rt->outer_col = ig_builder_parent(ctx);

                /* ── TOP PADDED SECTION GROUP: 1. Hero + 2. Try Pure C11 Live ── */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                .gap = ig_rem(compact ? 2.0f : 3.25f),
                                .w = ig_pct(100.0f),
                                .pad = compact ? ig_pad_trbl_rem(1.0f, 0.55f, 0.0f, 0.55f)
                                               : ig_pad_trbl_rem(2.0f, 1.50f, 0.0f, 1.50f) },
                }) {
                    if (bp_rt) bp_rt->top_pad_col = ig_builder_parent(ctx);

                    /* ── 1. CENTERED FLOATING FROSTED HERO CARD ── */
                    home_hero_rt_t *hero_rt = (home_hero_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_hero_rt_t));
                    if (hero_rt) hero_rt->app = app;

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                                    .pad = compact ? ig_pad_xy_rem(1.10f, 1.45f)
                                                   : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f),
                                    .gap = ig_rem(compact ? 0.95f : 1.25f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 1.0f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.16f,
                                    .backdrop_blur = 28.0f, .glass_crystal = false },
                        .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Hero",
                    }) {
                        if (hero_rt) hero_rt->hero_glass = ig_builder_parent(ctx);
                        if (bp_rt)   bp_rt->hero_glass   = ig_builder_parent(ctx);

                        /* Centered Liquid-Glass Eyebrow Pill + Subtle Motion Toggle */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .gap = ig_rem(compact ? 0.26f : 0.40f),
                                        .pad = compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                                                       : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f),
                                        .max_w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 9.0f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.18f, .tactile_sheen = true },
                        }) {
                            if (bp_rt) bp_rt->eyebrow_pill = ig_builder_parent(ctx);
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_rem(0.42f), .h = ig_rem(0.42f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                            }) {}
                            ig_node_t sb_link = IG_BUTTON(&(ig_btn_t){
                                .a11y_label = "Visit Stonebreak Labs (stonebreak.dev)",
                                .variant    = IG_BTN_GHOST,
                                .tone       = IG_TONE_ACCENT,
                                .on_click   = home_on_open_stonebreak,
                                .ud         = app,
                            });
                            if (bp_rt) bp_rt->sb_link = sb_link;
                            {
                                ig_layout_in_t sbli = *ig_node_get_layout(ctx, sb_link);
                                sbli.pad           = ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
                                sbli.gap_x         = ig_rem(0.28f);
                                sbli.align_items   = IG_CENTER;
                                sbli.min_w         = ig_rem(2.05f);
                                sbli.min_h         = ig_rem(2.05f);
                                sbli.clip_overflow = true;
                                ig_node_set_layout(ctx, sb_link, &sbli);
                                ig_style_t sbst = *ig_node_get_style(ctx, sb_link);
                                sbst.radius = ig_radii_all(99.0f);
                                ig_node_set_style(ctx, sb_link, &sbst);
                                IG_INTO(sb_link) {
                                    IG_TEXT("STONEBREAK LABS", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .monospace = true, .align = IG_TEXT_CENTER,
                                        .non_selectable = true,
                                        .show_from_bp = IG_FROM_BP(IG_BP_MD),
                                    });
                                    IG_TEXT("STONEBREAK", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .monospace = true, .align = IG_TEXT_CENTER,
                                        .non_selectable = true, .overflow = IG_TEXT_ELLIPSIS,
                                        .show_until_bp = IG_UNTIL_BP(IG_BP_SM),
                                    });
                                    IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                }
                            }
                            if (app->tooltips) {
                                ig_tooltip_attach(app->tooltips, sb_link,
                                                   "Visit Stonebreak Labs (stonebreak.dev)");
                            }
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_px(1.0f), .h = ig_rem(0.75f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.85f },
                            }) {}
                            IG_TEXT(IGNI_VERSION_TAG, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .monospace = true, .align = IG_TEXT_CENTER,
                                .no_shrink = true,
                            });
                            ig_node_t mbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                                .icon       = IG_ICON_PAUSE,
                                .a11y_label = "Pause ambient backdrop drift",
                                .tooltip    = "Pause or resume ambient backdrop drift (0% idle CPU when paused)",
                                .variant    = IG_BTN_GHOST,
                                .on_click   = home_bg_on_toggle,
                                .ud         = app,
                            });
                            {
                                ig_layout_in_t mli = *ig_node_get_layout(ctx, mbtn);
                                mli.pad         = ig_pad_rem(0.24f);
                                mli.min_w       = ig_rem(2.05f);
                                mli.min_h       = ig_rem(2.05f);
                                mli.flex_shrink = 0.0f;
                                ig_node_set_layout(ctx, mbtn, &mli);
                                ig_style_t mst = *ig_node_get_style(ctx, mbtn);
                                mst.radius = ig_radii_all(99.0f);
                                ig_node_set_style(ctx, mbtn, &mst);
                            }
                            if (hero_rt) hero_rt->motion_btn = mbtn;
                            if (app->tooltips) {
                                ig_tooltip_attach(app->tooltips, mbtn,
                                                   "Toggle gentle ambient backdrop drift (0% idle CPU when paused)");
                            }
                        }

                        /* Centered Giant Display Headline + 3-Beat Stonebreak Payoff Line */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .gap = ig_rem(compact ? 0.35f : 0.50f),
                                        .w = ig_pct(100.0f), .max_w = ig_rem(58.0f) },
                        }) {
                            if (bp_rt) bp_rt->hero_title_col = ig_builder_parent(ctx);
                            static const char k_hero_h1[] = "Zero runtime native & web UI.";

                            ig_node_t h_title_lg = IG_TEXT(
                                k_hero_h1,
                                &(ig_text_t){ .role = IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                            ig_a11y_set_role(ctx, h_title_lg, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h_title_lg, 1u);

                            ig_node_t h_title_sm = IG_TEXT(
                                k_hero_h1,
                                &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                            ig_a11y_set_role(ctx, h_title_sm, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h_title_sm, 1u);

                            static const char k_sub_p0[] = "Compiles in ";
                            static const char k_sub_w1[] = "milliseconds";
                            static const char k_sub_p1[] = ", updates in ";
                            static const char k_sub_w2[] = "nanoseconds";
                            static const char k_sub_p2[] = ", ships ";
                            static const char k_sub_w3[] = "smaller than a JPEG.";
                            static const char k_sub_full[] =
                                "Compiles in milliseconds, updates in nanoseconds, ships smaller than a JPEG.";
                            static const ig_text_span_t k_sub_spans[3] = {
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w1) - 1u),
                                  .fg_tok = IG_TOK_ACCENT_FG },
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                       sizeof(k_sub_p1) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w2) - 1u),
                                  .fg_tok = IG_TOK_ACCENT_FG },
                                { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                       sizeof(k_sub_p1) - 1u + sizeof(k_sub_w2) - 1u +
                                                       sizeof(k_sub_p2) - 1u),
                                  .len    = (uint32_t)(sizeof(k_sub_w3) - 1u),
                                  .fg_tok = IG_TOK_WARNING_FG },
                            };

                            ig_node_t h_sub_lg = IG_TEXT(
                                k_sub_full,
                                &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                            ig_node_set_text_spans(ctx, h_sub_lg, k_sub_spans, 3u);

                            ig_node_t h_sub_sm = IG_TEXT(
                                k_sub_full,
                                &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                               .wrap = true, .align = IG_TEXT_CENTER,
                                               .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                            ig_node_set_text_spans(ctx, h_sub_sm, k_sub_spans, 3u);
                        }

                        /* Live Auto-Generated Proof Metrics Strip */
                        IG_ROW(&(ig_row_t){
                            .gap = ig_rem(0.50f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .w = ig_pct(100.0f),
                        }) {
                            static const struct { const char *val; const char *lbl; ig_color_tok_t tok; } k_hero_stats[4] = {
                                { IG_BENCH_HELLO_LINUX_STR,   "native Linux",   IG_TOK_WARNING_FG },
                                { IG_BENCH_CORE_WASM_RAW_STR, "core WASM",      IG_TOK_ACCENT_FG  },
                                { "0",                         "deps & runtime", IG_TOK_FG_PRIMARY },
                                { IG_BENCH_PAINT_NS_STR,      "signal update",  IG_TOK_ACCENT_FG  },
                            };
                            for (uint32_t si = 0u; si < 4u; si++) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.35f),
                                                .pad = ig_pad_xy_rem(0.65f, 0.26f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.45f, .inner_rim = 0.12f },
                                }) {
                                    IG_TEXT(k_hero_stats[si].val, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = k_hero_stats[si].tok,
                                        .monospace = true,
                                    });
                                    IG_TEXT(k_hero_stats[si].lbl, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    });
                                }
                            }
                        }

                        /* Centered Concise Pitch Paragraph */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                        }) {
                            IG_TEXT(
                                "What if one tiny C11 library replaced your UI framework, bundler, Electron, Storybook, and Playwright\xE2\x80\x94"
                                "and actually felt faster to build with? Reactive components, Flexbox & Grid, a cohesive design system, "
                                "hot-reload, live UI automation, and automatic WCAG compliance built in, "
                                "compiling to native desktop and WebAssembly from the exact same code.",
                                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                               .wrap = true, .align = IG_TEXT_CENTER, .selectable = true });
                        }

                        /* Centered CTA Row */
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER }) {
                            ig_node_t studio_cta = IG_BUTTON(&(ig_btn_t){
                                .label = "Try Live C11 Studio",
                                .a11y_label = "Try Live C11 Studio",
                                .variant = IG_BTN_SOLID, .on_click = home_on_go_studio, .ud = app,
                            });
                            ig_router_wire_prefetch(ctx, studio_cta, "/studio");

                            ig_node_t examples_cta = IG_BUTTON(&(ig_btn_t){
                                .label = "Explore Examples",
                                .a11y_label = "Explore Examples",
                                .variant = IG_BTN_SURFACE, .on_click = home_on_go_examples, .ud = app,
                            });
                            ig_router_wire_prefetch(ctx, examples_cta, "/examples");

                            ig_node_t why_link = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .align_x = IG_STRETCH, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.12f),
                                            .pad = ig_pad_xy_rem(0.55f, 0.32f),
                                            .min_h = ig_rem(2.15f), .cursor = IG_CURSOR_POINTER },
                                .style  = { .radius_rem = 0.35f },
                                .role   = IG_A11Y_ROLE_LINK,
                                .a11y_label = "Why C11? Read engineering manifesto",
                            });
                            IG_INTO(why_link) {
                                IG_TEXT("Why C11? \xE2\x86\x92", &(ig_text_t){
                                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                                });
                                IG_BOX(&(ig_box_t){
                                    .layout = { .w = ig_auto(), .h = ig_px(1.0f) },
                                    .style  = { .bg_tok = IG_TOK_ACCENT_FG, .opacity = 0.45f },
                                }) {}
                            }
                            ig_a11y_set_states(ctx, why_link, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_node_on(ctx, why_link, IG_EV_CLICK,         false, home_on_go_manifesto, app);
                            ig_node_on(ctx, why_link, IG_EV_KEY_DOWN,      false, home_on_why_key,      app);
                            ig_node_on(ctx, why_link, IG_EV_POINTER_ENTER, false, home_on_link_enter,   NULL);
                            ig_node_on(ctx, why_link, IG_EV_POINTER_LEAVE, false, home_on_link_leave,   NULL);
                            ig_router_wire_prefetch(ctx, why_link, "/manifesto");
                        }

                        /* Separated Dogfood Proof Footer + Interactive Built-In C11 Inspector Pill */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .w = ig_pct(100.0f), .max_w = ig_rem(44.0f),
                                        .pad = ig_pad_trbl_rem(0.45f, 0.0f, 0.0f, 0.0f),
                                        .gap = ig_rem(0.85f) },
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                            }) {}

                            IG_ROW(&(ig_row_t){
                                .gap = ig_rem(0.65f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f),
                            }) {
                                IG_TEXT("This entire site is pure C11 \xE2\x80\x94 Wayland + Vulkan & WebAssembly", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .align = IG_TEXT_CENTER,
                                });
                                ig_node_t insp_pill = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.38f),
                                                .pad = ig_pad_xy_rem(0.75f, 0.28f),
                                                .min_h = ig_rem(2.05f), .cursor = IG_CURSOR_POINTER, .no_shrink = true },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 9.0f,
                                                .inner_rim = 0.14f, .tactile_sheen = true },
                                    .role   = IG_A11Y_ROLE_BUTTON,
                                    .a11y_label = "Inspect this page with built-in C11 Element Inspector",
                                });
                                IG_INTO(insp_pill) {
                                    IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){
                                        .size_rem = 0.82f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                    IG_TEXT("Inspect live", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                                    });
                                }
                                ig_a11y_set_states(ctx, insp_pill, IG_A11Y_STATE_FOCUSABLE, true);
                                ig_node_on(ctx, insp_pill, IG_EV_CLICK,         false, home_on_inspect_live, app);
                                ig_node_on(ctx, insp_pill, IG_EV_KEY_DOWN,      false, home_on_inspect_key,  app);
                                ig_node_on(ctx, insp_pill, IG_EV_POINTER_ENTER, false, home_on_pill_enter,   NULL);
                                ig_node_on(ctx, insp_pill, IG_EV_POINTER_LEAVE, false, home_on_pill_leave,   NULL);
                            }
                        }
                    }
                    if (hero_rt) {
                        ig_effect_create(ctx, home_hero_sync_effect, hero_rt);
                    }

                    /* ── 2. TRY PURE C11 LIVE (Modular Inline Compiler Playground) ── */
                    site_home_mount_playground(ctx, app, parent, compact, bp_rt ? &bp_rt->section_h2[0] : NULL);
                }

                /* ── 3. FULL-BLEED BLACK HOLE SCALE VISUAL (Home Exclusive, Zero Duplication) ── */
                site_mount_blackhole_runway(ctx, app, home_scroll_node, compact);

                /* ── BOTTOM PADDED EDITORIAL BODY: 4. Craft -> 5. CLI/AI -> 6. Next-Steps CTA -> 7. Footer ── */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .w = ig_pct(100.0f),
                                .pad = compact ? ig_pad_xy_rem(0.55f, 0.0f) : ig_pad_xy_rem(1.50f, 0.0f) },
                }) {
                    if (bp_rt) bp_rt->bottom_pad_col = ig_builder_parent(ctx);

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 2.0f : 3.25f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f) },
                    }) {
                        if (bp_rt) bp_rt->editorial_col = ig_builder_parent(ctx);

                        /* ── 4. CRAFT & ARCHITECTURE PILLARS ── */
                        IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.28f), .w = ig_pct(100.0f) }) {
                                IG_TEXT("CRAFT & ARCHITECTURE", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                });
                                ig_node_t h2 = IG_TEXT("Native Optical Craft, Down to the Pixel", &(ig_text_t){
                                    .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                });
                                if (bp_rt) bp_rt->section_h2[1] = h2;
                                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                ig_a11y_set_heading_level(ctx, h2, 2u);
                                IG_TEXT(
                                    "Every surface, glyph, and signal update is built from first principles for 144 Hz clarity on desktop and browser GPUs alike.",
                                    &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }

                            IG_GRID(&(ig_grid_t){
                                .cols = "repeat(auto-fit, minmax(18rem, 1fr))",
                                .gap  = ig_rem(1.10f),
                            }) {
                                /* Craft Card 1: Layered Surfaces & Frosted Glass */
                                IG_CARD(&(ig_card_t){
                                    .title = "Layered Surfaces",
                                    .elev  = IG_ELEV_1,
                                    .gap   = ig_rem(0.70f),
                                }) {
                                    ig_node_t stg = IG_NODE_NULL, gls = IG_NODE_NULL;
                                    ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(10.5f),
                                                    .pad = ig_pad_xy_rem(1.05f, 1.40f),
                                                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                                                    .clip_overflow = true },
                                        .style  = { .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
                                    }) {
                                        stg = ig_builder_parent(ctx);

                                        ig_layout_in_t vli = ig_layout_in_default();
                                        vli.pos     = IG_POS_ABSOLUTE;
                                        vli.inset_x = ig_px(0.0f);
                                        vli.inset_y = ig_px(0.0f);
                                        vli.width   = ig_pct(100.0f);
                                        vli.height  = ig_pct(100.0f);

                                        vgrid = ig_node_create(ctx, IG_NODE_VECTOR);
                                        ig_node_append(ctx, stg, vgrid);
                                        ig_node_set_layout(ctx, vgrid, &vli);
                                        ig_node_set_pointer_events(ctx, vgrid, IG_PE_NONE);

                                        vacc = ig_node_create(ctx, IG_NODE_VECTOR);
                                        ig_node_append(ctx, stg, vacc);
                                        ig_node_set_layout(ctx, vacc, &vli);
                                        ig_node_set_pointer_events(ctx, vacc, IG_PE_NONE);

                                        vchr = ig_node_create(ctx, IG_NODE_VECTOR);
                                        ig_node_append(ctx, stg, vchr);
                                        ig_node_set_layout(ctx, vchr, &vli);
                                        ig_node_set_pointer_events(ctx, vchr, IG_PE_NONE);

                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_COL, .w = ig_pct(86.0f),
                                                        .pad = ig_pad_xy_rem(0.95f, 0.72f),
                                                        .gap = ig_rem(0.22f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                        .border_w = 0.0f, .radius_rem = 0.60f, .elev = IG_ELEV_2,
                                                        .inner_rim = 0.16f,
                                                        .backdrop_blur = 20.0f },
                                        }) {
                                            gls = ig_builder_parent(ctx);
                                            IG_TEXT("Frosted Glass",
                                                     &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                                            IG_TEXT("Single-pass shadows and live blur over vector geometry.",
                                                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                        }
                                    }
                                    {
                                        home_glass_demo_rt_t *grt = (home_glass_demo_rt_t *)ig_scope_calloc(
                                            ctx, 1u, sizeof(home_glass_demo_rt_t));
                                        if (grt) {
                                            grt->stage      = stg;
                                            grt->vec_grid   = vgrid;
                                            grt->vec_accent = vacc;
                                            grt->vec_chroma = vchr;
                                            grt->glass      = gls;
                                            ig_effect_create(ctx, home_glass_demo_sync, grt);
                                        }
                                    }
                                    IG_TEXT(
                                        "Stepped tonal tiers, curved top specular rims, analytical drop shadows, and frosted blur composite in linear light so overlays stay crisp over live scrolling content.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }

                                /* Craft Card 2: OLED 4-Phase Typography */
                                IG_CARD(&(ig_card_t){
                                    .title = "OLED 4-Phase Typography",
                                    .elev  = IG_ELEV_1,
                                    .gap   = ig_rem(0.70f),
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.90f, 0.75f),
                                                    .gap = ig_rem(0.28f), .w = ig_pct(100.0f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                                    .border_tok = IG_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.50f },
                                    }) {
                                        IG_TEXT("The quick brown fox jumps over 0123456789.",
                                                 &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                                        IG_TEXT("ig_set(ctx, state->opacity, 0.85f);",
                                                 &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true });
                                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER }) {
                                            IG_BADGE(&(ig_badge_t){ .text = "0 RGB fringing", .tone = IG_TONE_ACCENT });
                                            IG_BADGE(&(ig_badge_t){ .text = "1.0x / 1.25x / 1.5x", .tone = IG_TONE_MUTED });
                                        }
                                    }
                                    IG_TEXT(
                                        "Four-phase grayscale glyphs avoid the colored fringes subpixel text leaves on OLED monitors, while keeping stroke weight and wrapping identical across dark, light, and fractional-DPI displays.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }

                                /* Craft Card 3: Fine-Grained Signals & Zero-Layout Updates */
                                IG_CARD(&(ig_card_t){
                                    .title = "Fine-Grained Signals",
                                    .elev  = IG_ELEV_1,
                                    .gap   = ig_rem(0.70f),
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.90f, 0.75f),
                                                    .gap = ig_rem(0.50f), .w = ig_pct(100.0f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                                    .border_tok = IG_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.50f },
                                    }) {
                                        IG_ROW(&(ig_row_t){
                                            .gap = ig_rem(0.24f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                                        }) {
                                            IG_BOX(&(ig_box_t){
                                                .layout = { .pad = ig_pad_xy_rem(0.38f, 0.22f) },
                                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.35f,
                                                            .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                            }) {
                                                IG_TEXT("ig_set", &(ig_text_t){
                                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                                                });
                                            }
                                            IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                                .size_rem = 0.68f, .fg_tok = IG_TOK_FG_TERTIARY,
                                            });
                                            IG_BOX(&(ig_box_t){
                                                .layout = { .pad = ig_pad_xy_rem(0.38f, 0.22f) },
                                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.35f,
                                                            .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                            }) {
                                                IG_TEXT("Leaf", &(ig_text_t){
                                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                                                });
                                            }
                                            IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                                .size_rem = 0.68f, .fg_tok = IG_TOK_FG_TERTIARY,
                                            });
                                            IG_BOX(&(ig_box_t){
                                                .layout = { .pad = ig_pad_xy_rem(0.38f, 0.22f) },
                                                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.35f,
                                                            .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                            }) {
                                                IG_TEXT("0 Layout", &(ig_text_t){
                                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_SUCCESS_FG, .monospace = true,
                                                });
                                            }
                                        }
                                        IG_ROW(&(ig_row_t){
                                            .gap = ig_rem(0.55f), .wrap = true, .align_x = IG_SPACE_BETWEEN,
                                            .align_y = IG_CENTER, .w = ig_pct(100.0f),
                                        }) {
                                            IG_TEXT(IG_BENCH_PAINT_NS_STR " / paint update", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                            });
                                            IG_TEXT("0 Virtual DOM diffs", &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                                            });
                                        }
                                    }
                                    IG_TEXT(
                                        "Views mount once into flat C arrays. Updating a color, slider, opacity, or theme touches only the bound leaf node and skips layout completely, while closing a view frees its entire scope in one sweep.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                        }

                        /* ── 5. UNIFIED CLI & AI AGENT WORKFLOW (Deduplicated Highlight + Deep Links) ── */
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.95f), .w = ig_pct(100.0f) }) {
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                                IG_TEXT("UNIFIED CLI & AI WORKFLOW", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                });
                                ig_node_t h2 = IG_TEXT("One Binary for Humans & AI Agents", &(ig_text_t){
                                    .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                });
                                if (bp_rt) bp_rt->section_h2[2] = h2;
                                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                ig_a11y_set_heading_level(ctx, h2, 2u);
                                IG_TEXT(
                                    "Compiles from scratch in " IG_BENCH_IGNI_BUILD_S_STR
                                    " into a static, zero-dependency " IG_BENCH_IGNI_MUSL_STR
                                    " binary \xE2\x80\x94 replacing your bundler, Storybook, linter, Playwright, and axe-core with zero Python and zero Node.",
                                    &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }

                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.00f),
                                            .pad = ig_pad_rem(compact ? 1.0f : 1.35f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Unified igni CLI showcase",
                            }) {
                                if (bp_rt) bp_rt->cli_card = ig_builder_parent(ctx);

                                IG_ROW(&(ig_row_t){
                                    .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                    .wrap = true, .gap = ig_rem(0.65f),
                                }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .wrap = true }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_rem(2.15f), .h = ig_rem(2.15f), .no_shrink = true,
                                                        .align_x = IG_CENTER, .align_y = IG_CENTER },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                                        }) {
                                            IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){
                                                .size_rem = 1.05f, .fg_tok = IG_TOK_ACCENT_FG,
                                            });
                                        }
                                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f) }) {
                                            IG_TEXT("igni", &(ig_text_t){
                                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                                            });
                                            IG_TEXT(IG_BENCH_TOOL_COUNT_STR " subcommands in one static C11 executable", &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                    }
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER }) {
                                        IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_MUSL_STR " static", .tone = IG_TONE_ACCENT });
                                        IG_BADGE(&(ig_badge_t){ .text = "0 deps", .tone = IG_TONE_SUCCESS });
                                        IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_BUILD_S_STR " build", .tone = IG_TONE_WARNING });
                                    }
                                }

                                /* Compact Single-Source Subcommand Pill Strip (hover any pill for summary) */
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                    #define HOME_CLI_CMD_(name, usage, cli_sum, site_sum)  "igni " #name,
                                    #define HOME_CLI_DESC_(name, usage, cli_sum, site_sum) (site_sum),
                                    static const char *const k_igni_cmd[] = {
                                        IG_CLI_COMMANDS(HOME_CLI_CMD_)
                                    };
                                    static const char *const k_igni_desc[] = {
                                        IG_CLI_COMMANDS(HOME_CLI_DESC_)
                                    };
                                    #undef HOME_CLI_CMD_
                                    #undef HOME_CLI_DESC_
                                    _Static_assert(sizeof(k_igni_cmd) / sizeof(k_igni_cmd[0]) == IG_BENCH_TOOL_COUNT,
                                                   "k_igni_cmd must stay in sync with IG_BENCH_TOOL_COUNT");
                                    _Static_assert(sizeof(k_igni_desc) / sizeof(k_igni_desc[0]) == IG_BENCH_TOOL_COUNT,
                                                   "k_igni_desc must stay in sync with IG_BENCH_TOOL_COUNT");
                                    for (uint32_t i = 0u; i < (uint32_t)IG_BENCH_TOOL_COUNT; i++) {
                                        ig_node_t pill = ig_build_box(ctx, &(ig_box_t){
                                            .layout = { .pad = ig_pad_xy_rem(0.52f, 0.24f), .max_w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                        .border_w = 1.0f, .radius_rem = 0.40f },
                                        });
                                        IG_INTO(pill) {
                                            IG_TEXT(k_igni_cmd[i], &(ig_text_t){
                                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                                                .monospace = true,
                                            });
                                        }
                                        if (app->tooltips) {
                                            ig_tooltip_attach(app->tooltips, pill, k_igni_desc[i]);
                                        }
                                    }
                                }

                                /* 3 Focused Daily-Loop Highlights (Zero Wall-of-Boxes Duplication) */
                                IG_GRID(&(ig_grid_t){
                                    .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
                                    .gap  = ig_rem(0.65f),
                                }) {
                                    static const struct { const char *title; const char *body; } k_cli_loops[3] = {
                                        {
                                            "Sub-2 ms Live Studio",
                                            "igni workbench hot-reloads shared libraries in place while keeping your active route, breakpoint toggles, inline review pins, and live A/B diffs.",
                                        },
                                        {
                                            "Zero-Browser Mechanical QA",
                                            "igni lint, verify, and audit check viewports, fractional DPI, contrast, overlap, and theme roundtrips in milliseconds with structured JSON output.",
                                        },
                                        {
                                            "Offline Docs & Single-Source Shaders",
                                            "igni doc and schema answer API lookups offline, while igni shader compiles one GLSL 450 file into Vulkan, WebGPU, and WebGL2.",
                                        },
                                    };
                                    for (uint32_t li = 0u; li < 3u; li++) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                                                        .pad = ig_pad_xy_rem(0.85f, 0.72f), .w = ig_pct(100.0f) },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                        .border_w = 0.0f, .radius_rem = 0.50f,
                                                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                        }) {
                                            IG_TEXT(k_cli_loops[li].title, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                            });
                                            IG_TEXT(k_cli_loops[li].body, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                            });
                                        }
                                    }
                                }

                                /* Built for AI Coding Agents + 5 Bundled Skills + 10 Vector Marks */
                                {
                                    ig_node_t ac = site_home_mount_igni_agents(ctx, app, ig_builder_parent(ctx), compact);
                                    if (bp_rt) bp_rt->agents_card = ac;
                                }

                                site_build_code_card_lang(ctx, app, "Quickstart",
                                    "igni init dashboard my_app && make -C my_app\n"
                                    "igni audit --bin ./my_app/my_app --explore --json",
                                    "sh");

                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                    ig_node_t cli_docs_btn = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Read CLI & Agent Docs",
                                        .a11y_label = "Read CLI and Agent Workflow documentation",
                                        .icon       = IG_ICON_ARROW_RIGHT,
                                        .variant    = IG_BTN_TINTED,
                                        .on_click   = home_on_go_docs_cli,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cli_docs_btn, "/docs/igni-cli");

                                    ig_node_t cli_man_btn = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Why Agent-Native Tooling",
                                        .a11y_label = "Read Engineering Manifesto on Agent-Native Tooling",
                                        .icon       = IG_ICON_INFO,
                                        .variant    = IG_BTN_GHOST,
                                        .on_click   = home_on_go_manifesto,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cli_man_btn, "/manifesto");
                                }
                            }
                        }

                        /* ── 6. NEXT-STEPS CTA ("KEEP EXPLORING") ── */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.25f),
                                        .pad = ig_pad_rem(compact ? 1.10f : 1.65f),
                                        .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.85f, .elev = IG_ELEV_2,
                                        .inner_rim = 0.145f, .backdrop_blur = 20.0f },
                            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Keep exploring Igni",
                        }) {
                            if (bp_rt) bp_rt->cta_card = ig_builder_parent(ctx);

                            IG_ROW(&(ig_row_t){
                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                                .gap = ig_rem(0.95f), .wrap = true, .w = ig_pct(100.0f),
                            }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.28f),
                                                .max_w = ig_rem(36.0f),
                                                .flex_shrink_set = true, .flex_shrink = 1.0f },
                                }) {
                                    IG_TEXT("KEEP EXPLORING", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                                    });
                                    ig_node_t h2 = IG_TEXT("See What Pure C11 Can Do", &(ig_text_t){
                                        .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                        .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                    });
                                    if (bp_rt) bp_rt->section_h2[3] = h2;
                                    ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                    ig_a11y_set_heading_level(ctx, h2, 2u);
                                    IG_TEXT(
                                        "Read the engineering rationale, test every retained widget live, or run the full stress suite right inside this window.",
                                        &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }

                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .wrap = true, .align_y = IG_CENTER }) {
                                    ig_node_t cta_studio = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Launch Full Studio",
                                        .a11y_label = "Launch Full C11 Studio from Next Steps",
                                        .icon       = IG_ICON_TERMINAL,
                                        .variant    = IG_BTN_SOLID,
                                        .on_click   = home_on_go_studio,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cta_studio, "/studio");

                                    ig_node_t cta_man = IG_BUTTON(&(ig_btn_t){
                                        .label      = "Read the Manifesto",
                                        .a11y_label = "Read the Engineering Manifesto",
                                        .icon       = IG_ICON_ARROW_RIGHT,
                                        .variant    = IG_BTN_SURFACE,
                                        .on_click   = home_on_go_manifesto,
                                        .ud         = app,
                                    });
                                    ig_router_wire_prefetch(ctx, cta_man, "/manifesto");
                                }
                            }

                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.75f },
                            }) {}

                            IG_GRID(&(ig_grid_t){
                                .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
                                .gap  = ig_rem(0.75f),
                            }) {
                                static const struct {
                                    const char *title;
                                    const char *desc;
                                    const char *a11y;
                                    const char *path;
                                    ig_icon_t   icon;
                                } k_next_cards[3] = {
                                    {
                                        "Explore " IG_BENCH_COMPONENT_COUNT_STR " Components",
                                        "Live playgrounds, keyboard contracts, and copyable pure-C11 snippets for every built-in widget.",
                                        "Explore 42 Retained Components",
                                        "/components",
                                        IG_ICON_LAYERS,
                                    },
                                    {
                                        "Read the Docs",
                                        "15-chapter handbook and auto-generated C11 API reference from quick start to WebAssembly.",
                                        "Read the 15-Chapter Docs Handbook",
                                        "/docs",
                                        IG_ICON_FILE,
                                    },
                                    {
                                        "See Live Benchmarks",
                                        "10k-signal and 100k-row stress tests alongside honest peer comparisons against GPUI, Qt 6, React, and SolidJS.",
                                        "See Live Benchmarks and Peer Comparisons",
                                        "/benchmarks",
                                        IG_ICON_ZAP,
                                    },
                                };
                                home_dest_ud_t *duds = (home_dest_ud_t *)ig_scope_calloc(ctx, 3u, sizeof(home_dest_ud_t));
                                for (uint32_t ci = 0u; ci < 3u; ci++) {
                                    if (duds) {
                                        duds[ci].app  = app;
                                        duds[ci].path = k_next_cards[ci].path;
                                    }
                                    ig_node_t tile = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                                                    .gap = ig_rem(0.55f),
                                                    .pad = ig_pad_xy_rem(1.00f, 0.90f),
                                                    .w = ig_pct(100.0f), .min_h = ig_rem(6.5f),
                                                    .cursor = IG_CURSOR_POINTER },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.60f,
                                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                        .role   = IG_A11Y_ROLE_LINK,
                                        .a11y_label = k_next_cards[ci].a11y,
                                    });
                                    IG_INTO(tile) {
                                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                                            IG_ROW(&(ig_row_t){
                                                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.45f), .w = ig_pct(100.0f),
                                            }) {
                                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                                                    IG_ICON(k_next_cards[ci].icon, &(ig_icon_spec_t){
                                                        .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                                                    });
                                                    IG_BOX(&(ig_box_t){
                                                        .layout = { .w = ig_grow(1.0f) },
                                                    }) {
                                                        IG_TEXT(k_next_cards[ci].title, &(ig_text_t){
                                                            .role = compact ? IG_TYPE_BODY : IG_TYPE_H3,
                                                            .fg_tok = IG_TOK_FG_PRIMARY,
                                                            .wrap = true, .non_selectable = true,
                                                        });
                                                    }
                                                }
                                                IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                                    .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG,
                                                });
                                            }
                                            IG_TEXT(k_next_cards[ci].desc, &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                                .wrap = true, .non_selectable = true,
                                            });
                                        }
                                    }
                                    ig_a11y_set_states(ctx, tile, IG_A11Y_STATE_FOCUSABLE, true);
                                    if (duds) {
                                        ig_node_on(ctx, tile, IG_EV_CLICK,         false, home_on_dest_click, &duds[ci]);
                                        ig_node_on(ctx, tile, IG_EV_KEY_DOWN,      false, home_on_dest_key,   &duds[ci]);
                                    }
                                    ig_node_on(ctx, tile, IG_EV_POINTER_ENTER, false, home_on_pill_enter, NULL);
                                    ig_node_on(ctx, tile, IG_EV_POINTER_LEAVE, false, home_on_pill_leave, NULL);
                                    ig_router_wire_prefetch(ctx, tile, k_next_cards[ci].path);
                                }
                            }
                        }

                        /* ── 7. QUIET MINIMAL FOOTER ── */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                        .gap = ig_rem(0.85f), .w = ig_pct(100.0f),
                                        .pad = ig_pad_trbl_rem(0.50f, 0.0f, 0.25f, 0.0f) },
                            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Site Footer",
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                            }) {}

                            IG_ROW(&(ig_row_t){
                                .gap = ig_rem(compact ? 0.55f : 0.90f),
                                .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f),
                            }) {
                                if (bp_rt) bp_rt->footer_row = ig_builder_parent(ctx);
                                IG_TEXT("\xC2\xA9 2026 Stonebreak Labs", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .wrap = true, .align = IG_TEXT_CENTER,
                                });

                                home_mount_ext_link(ctx, app, "stonebreak.dev", "Visit stonebreak.dev", home_on_open_stonebreak);

                                IG_TEXT("MIT License", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .align = IG_TEXT_CENTER,
                                });

                                home_mount_ext_link(ctx, app, "GitHub", "Open Igni on GitHub", home_on_open_github);
                            }
                        }
                    }
                }
            }
        }
    }

    if (bp_rt) {
        (void)ig_effect_create(ctx, home_bp_sync_effect, bp_rt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_HOME_H */
