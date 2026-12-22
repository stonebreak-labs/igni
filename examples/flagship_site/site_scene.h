#ifndef IGNI_FLAGSHIP_SITE_SCENE_H
#define IGNI_FLAGSHIP_SITE_SCENE_H

#include "site_state.h"
#include "site_stonebreak_bg.h"
#include "site_studio_compiler.h"
#include "site_docs_data.h"
#include "site_components_data.h"
#include "site_view_home.h"
#include "site_view_manifesto.h"
#include "site_view_components.h"
#include "site_view_examples.h"
#include "site_view_docs.h"
#include "site_view_benchmarks.h"
#include "site_view_studio.h"

/* ==================== Top Navigation Bar & Global Shell ==================== */

static void nav_on_home(ig_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_HOME, -1); }
static void nav_on_brand_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ud) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        site_navigate((site_app_t *)ud, SITE_ROUTE_HOME, -1);
        ev->stop_propagation = true;
    }
}
static void nav_on_brand_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}
static void nav_on_brand_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_NONE;
    st.bg_tok  = IG_TOK_NONE;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}
static void nav_on_manifesto(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void nav_on_components(ig_ev_t *ev, void *ud) { (void)ev; site_navigate_comp((site_app_t *)ud, -1); }
static void nav_on_examples(ig_ev_t *ev, void *ud)   { (void)ev; site_navigate_example((site_app_t *)ud, -1); }
static void nav_on_docs(ig_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, -1); }
static void nav_on_benchmarks(ig_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }
static void nav_on_studio(ig_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void nav_on_search(ig_ev_t *ev, void *ud)     { (void)ev; ig_palette_open(((site_app_t *)ud)->palette); }

#ifndef __wasm__
static void site_on_nav_back(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    const char *prev = ig_ctx_history_back(ev->ctx);
    if (prev) {
        app->history_applying = true;
        site_apply_hash(app, prev);
        app->history_applying = false;
        ev->stop_propagation = true;
    }
}

static void site_on_nav_forward(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    const char *next = ig_ctx_history_forward(ev->ctx);
    if (next) {
        app->history_applying = true;
        site_apply_hash(app, next);
        app->history_applying = false;
        ev->stop_propagation = true;
    }
}
#endif

static void nav_on_theme_toggle(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void nav_on_github(ig_ev_t *ev, void *ud) {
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

/* Crisp 4x MSAA GitHub Octocat vector mark (single closed contour, 26x26 viewBox with 1u AA margin) */
static void site_sync_github_icon(ig_ctx_t *ctx, ig_node_t vec_node, ig_rgba_t fill) {
    if (!ctx || !ig_node_is_alive(ctx, vec_node)) return;
    const float ox = 1.0f, oy = 0.75f;
    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());
    ig_path_move_to(&p, ox + 12.00f, oy + 0.50f);
    ig_path_cubic_to(&p, ox +  5.37f, oy +  0.50f, ox +  0.00f, oy +  5.87f, ox +  0.00f, oy + 12.50f);
    ig_path_cubic_to(&p, ox +  0.00f, oy + 17.80f, ox +  3.44f, oy + 22.30f, ox +  8.21f, oy + 23.89f);
    ig_path_cubic_to(&p, ox +  8.81f, oy + 24.00f, ox +  9.03f, oy + 23.63f, ox +  9.03f, oy + 23.31f);
    ig_path_cubic_to(&p, ox +  9.03f, oy + 23.02f, ox +  9.02f, oy + 22.07f, ox +  9.01f, oy + 21.05f);
    ig_path_cubic_to(&p, ox +  5.67f, oy + 21.78f, ox +  4.97f, oy + 19.64f, ox +  4.97f, oy + 19.64f);
    ig_path_cubic_to(&p, ox +  4.42f, oy + 18.25f, ox +  3.63f, oy + 17.88f, ox +  3.63f, oy + 17.88f);
    ig_path_cubic_to(&p, ox +  2.70f, oy + 17.28f, ox +  3.35f, oy + 17.15f, ox +  3.71f, oy + 17.15f);
    ig_path_cubic_to(&p, ox +  4.92f, oy + 17.24f, ox +  5.55f, oy + 18.39f, ox +  5.55f, oy + 18.39f);
    ig_path_cubic_to(&p, ox +  6.62f, oy + 20.23f, ox +  8.37f, oy + 19.70f, ox +  9.06f, oy + 19.39f);
    ig_path_cubic_to(&p, ox +  9.17f, oy + 18.61f, ox +  9.48f, oy + 18.08f, ox +  9.82f, oy + 17.78f);
    ig_path_cubic_to(&p, ox +  7.15f, oy + 17.48f, ox +  4.34f, oy + 16.44f, ox +  4.34f, oy + 11.84f);
    ig_path_cubic_to(&p, ox +  4.34f, oy + 10.53f, ox +  4.81f, oy +  9.46f, ox +  5.58f, oy +  8.62f);
    ig_path_cubic_to(&p, ox +  5.45f, oy +  8.32f, ox +  5.04f, oy +  7.09f, ox +  5.70f, oy +  5.44f);
    ig_path_cubic_to(&p, ox +  6.15f, oy +  5.36f, ox +  7.25f, oy +  5.52f, ox +  9.00f, oy +  6.67f);
    ig_path_cubic_to(&p, ox +  9.96f, oy +  6.40f, ox + 10.98f, oy +  6.27f, ox + 12.00f, oy +  6.26f);
    ig_path_cubic_to(&p, ox + 13.02f, oy +  6.27f, ox + 14.04f, oy +  6.40f, ox + 15.00f, oy +  6.67f);
    ig_path_cubic_to(&p, ox + 16.75f, oy +  5.52f, ox + 17.85f, oy +  5.36f, ox + 18.30f, oy +  5.44f);
    ig_path_cubic_to(&p, ox + 18.96f, oy +  7.09f, ox + 18.55f, oy +  8.32f, ox + 18.42f, oy +  8.62f);
    ig_path_cubic_to(&p, ox + 19.19f, oy +  9.46f, ox + 19.66f, oy + 10.53f, ox + 19.66f, oy + 11.84f);
    ig_path_cubic_to(&p, ox + 19.66f, oy + 16.45f, ox + 16.85f, oy + 17.47f, ox + 14.17f, oy + 17.77f);
    ig_path_cubic_to(&p, ox + 14.60f, oy + 18.14f, ox + 14.98f, oy + 18.87f, ox + 14.98f, oy + 19.99f);
    ig_path_cubic_to(&p, ox + 14.98f, oy + 21.60f, ox + 14.97f, oy + 22.89f, ox + 14.97f, oy + 23.31f);
    ig_path_cubic_to(&p, ox + 14.97f, oy + 23.63f, ox + 15.19f, oy + 24.01f, ox + 15.80f, oy + 23.89f);
    ig_path_cubic_to(&p, ox + 20.56f, oy + 22.30f, ox + 24.00f, oy + 17.80f, ox + 24.00f, oy + 12.50f);
    ig_path_cubic_to(&p, ox + 24.00f, oy +  5.87f, ox + 18.63f, oy +  0.50f, ox + 12.00f, oy +  0.50f);
    ig_path_close(&p);
    ig_node_set_vector(ctx, vec_node, p.cmds, p.count, fill, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
    ig_node_set_vector_viewbox(ctx, vec_node, 26.0f, 26.0f);
    ig_path_free(&p);
}

static void nav_on_theme_picker_toggle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool cur = ig_sig_get_bool(ev->ctx, app->theme_popover_open);
    ig_sig_set_bool(ev->ctx, app->theme_popover_open, !cur);
}

typedef struct {
    site_app_t        *app;
    ig_theme_preset_t preset;
} nav_preset_ud_t;

static nav_preset_ud_t g_nav_preset_uds[4];

static void nav_on_select_preset(ig_ev_t *ev, void *ud) {
    nav_preset_ud_t *pu = (nav_preset_ud_t *)ud;
    if (!pu || !pu->app) return;
    ig_theme_apply_preset(ev->ctx, pu->preset);
    ig_sig_set_bool(ev->ctx, pu->app->theme_popover_open, false);
}

static void nav_on_zoom_cycle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t zi = (ig_sig_get_i32(ev->ctx, app->zoom_idx_sig) + 1) % 3;
    ig_sig_set_i32(ev->ctx, app->zoom_idx_sig, zi);
    static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
    ig_theme_set_zoom(ev->ctx, k_zooms[zi]);
    if (app->toasts) {
        static const char *const k_zmsg[3] = { "Font scale: 100%", "Font scale: 125%", "Font scale: 150%" };
        ig_toast_push(app->toasts, k_zmsg[zi], IG_TONE_ACCENT, 1400u);
    }
}

typedef struct {
    site_app_t *app;
    double      last_draw_ms;
    double      accum_dt;
} site_bg_frame_rt_t;

static void site_bg_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    site_bg_frame_rt_t *rt = (site_bg_frame_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    double dt = dt_sec;
    if (dt < 0.0) dt = 0.0;
    if (dt > 0.05) dt = 0.05;
    rt->accum_dt += dt;
    /* Pace ambient aurora uniform updates cleanly (~30 Hz) so 360 Hz displays never starve input */
    if (rt->last_draw_ms > 0.0 && now_ms >= rt->last_draw_ms && (now_ms - rt->last_draw_ms) < 32.0) {
        return;
    }
    rt->last_draw_ms = now_ms;
    app->bg_sim_sec += rt->accum_dt;
    rt->accum_dt = 0.0;
    if (ig_node_is_alive(ctx, app->bg_canvas_node)) {
        float bp[8];
        site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, 1.0f, bp);
        ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
    }
}

static void site_bg_tier_guard_effect(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ctx || !app) return;
    int32_t tier = ig_sig_get_i32(ctx, ig_gpu_tier_signal(ctx));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (tier < (int32_t)IG_GPU_TIER_FULL || ig_theme_reduced_motion(ctx)) {
        if (ig_sig_get_bool(ctx, app->bg_anim_sig)) {
            ig_sig_set_bool(ctx, app->bg_anim_sig, false);
        }
    }
}

static void nav_sync_active_effect(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_sig_get_i32(ctx, app->route_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    if (!tok) return;

    if (ig_node_is_alive(ctx, app->topbar_node)) {
        ig_rgba_t hdr_base = th ? (tok->is_dark ? th->bg : th->bg_card) : tok->surface_base;
        ig_node_set_bg_color(ctx, app->topbar_node,
                              ig_rgba_a(hdr_base, tok->is_dark ? 0.72f : 0.78f));
    }
    if (ig_node_is_alive(ctx, app->github_icon_node)) {
        site_sync_github_icon(ctx, app->github_icon_node, tok->fg_primary);
    }
    if (ig_node_is_alive(ctx, app->bg_canvas_node)) {
        float bp[8];
        site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, 1.0f, bp);
        ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
    }

    ig_theme_preset_t active_pr = ig_theme_get_preset(ctx);
    for (uint32_t p = 0u; p < 4u; p++) {
        bool sel = ((uint32_t)active_pr == p);
        if (ig_node_is_alive(ctx, app->theme_preset_rows[p])) {
            ig_style_t pst = *ig_node_get_style(ctx, app->theme_preset_rows[p]);
            pst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
            pst.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
            pst.border_w   = 0.0f;
            pst.border_tok = IG_TOK_NONE;
            ig_node_set_style(ctx, app->theme_preset_rows[p], &pst);
            ig_a11y_set_states(ctx, app->theme_preset_rows[p], IG_A11Y_STATE_SELECTED, sel);
        }
        if (ig_node_is_alive(ctx, app->theme_preset_checks[p])) {
            ig_node_set_opacity(ctx, app->theme_preset_checks[p], sel ? 1.0f : 0.0f);
        }
    }
}

/* Command Palette Dispatcher (7 routes + 5 examples + 8 component wiki pages + 9 docs + 4 theme presets + zoom + devtools) */
static void site_on_palette_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (id < SITE_NAV_COUNT) {
        if (id == (uint32_t)SITE_ROUTE_COMPONENTS) {
            site_navigate_comp(app, 0);
        } else if (id == (uint32_t)SITE_ROUTE_EXAMPLES) {
            site_navigate_example(app, 0);
        } else {
            site_navigate(app, (site_route_t)id, -1);
        }
    } else if (id >= 100u && id < 100u + SITE_DOC_COUNT) {
        site_navigate(app, SITE_ROUTE_DOCS, (int32_t)(id - 100u));
    } else if (id >= 300u && id < 300u + SITE_COMP_COUNT) {
        site_navigate_comp(app, (int32_t)(id - 300u));
    } else if (id >= 400u && id < 400u + SITE_EX_COUNT) {
        site_navigate_example(app, (int32_t)(id - 400u));
    } else if (id == 200u) {
        ig_theme_toggle(ctx);
    } else if (id == 201u) {
        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    } else if (id == 202u) {
        ig_theme_apply_preset(ctx, IG_PRESET_STUDIO_INDIGO);
    } else if (id == 203u) {
        ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_LIGHT);
    } else if (id == 204u) {
        ig_theme_apply_preset(ctx, IG_PRESET_WARM_PAPER);
    } else if (id == 210u) {
        ig_theme_set_zoom(ctx, 1.0f);
        ig_sig_set_i32(ctx, app->zoom_idx_sig, 0);
    } else if (id == 211u) {
        ig_theme_set_zoom(ctx, 1.25f);
        ig_sig_set_i32(ctx, app->zoom_idx_sig, 1);
    } else if (id == 212u) {
        ig_theme_set_zoom(ctx, 1.50f);
        ig_sig_set_i32(ctx, app->zoom_idx_sig, 2);
    } else if (id == 220u) {
        ig_hints_toggle(app->hints);
    } else if (id == 221u) {
        ig_inspector_toggle(app->inspector);
    } else if (id == 222u) {
        (void)ig_open_url(ctx, "https://github.com/stonebreak-labs/igni");
    } else if (id == 223u) {
        (void)ig_open_url(ctx, "https://stonebreak.dev");
    }
}

static inline bool site_app_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    (void)ctx; (void)dt_sec; (void)ud;
    return false; /* 0% idle CPU when no spring or smooth-scroll animation is active! */
}

static void site_app_cleanup_docs(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    ex_cleanup_docs(app);
    if (ig_doc_is_alive(app->ctx, app->cw_search_doc)) ig_doc_destroy(app->ctx, app->cw_search_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_tf_doc))     ig_doc_destroy(app->ctx, app->cw_tf_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_ed_doc))     ig_doc_destroy(app->ctx, app->cw_ed_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_ta_doc))     ig_doc_destroy(app->ctx, app->cw_ta_doc);
    if (ig_doc_is_alive(app->ctx, app->doc5_editor_doc)) ig_doc_destroy(app->ctx, app->doc5_editor_doc);
    if (ig_doc_is_alive(app->ctx, app->home_play_doc))   ig_doc_destroy(app->ctx, app->home_play_doc);
    if (ig_doc_is_alive(app->ctx, app->studio_doc))      ig_doc_destroy(app->ctx, app->studio_doc);
}

typedef struct {
    site_app_t *app;
    ig_node_t  topbar;
    ig_node_t  ver_badge;
    ig_node_t  search_hint;
} site_topbar_lbl_rt_t;

static void site_topbar_wide_labels_effect(ig_ctx_t *ctx, void *ud) {
    site_topbar_lbl_rt_t *rt = (site_topbar_lbl_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->topbar)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float w_rem = ig_node_bp_width_rem(ctx, rt->topbar);
    ig_display_t d_ver = (w_rem + 1e-3f >= 52.0f) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    ig_display_t d_kbd = (w_rem + 1e-3f >= 72.0f) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    if (ig_node_is_alive(ctx, rt->ver_badge))   ig_node_set_display(ctx, rt->ver_badge,   d_ver);
    if (ig_node_is_alive(ctx, rt->search_hint)) ig_node_set_display(ctx, rt->search_hint, d_kbd);
    ig_layout_in_t tli = *ig_node_get_layout(ctx, rt->topbar);
    float want_px = (w_rem + 1e-3f >= 48.0f) ? 1.10f : 0.42f;
    float want_gx = (w_rem + 1e-3f >= 48.0f) ? 0.40f : 0.22f;
    if (fabsf(tli.pad.left.val - want_px) > 1e-3f || fabsf(tli.gap_x.val - want_gx) > 1e-3f) {
        tli.pad   = ig_pad_xy_rem(want_px, 0.36f);
        tli.gap_x = ig_rem(want_gx);
        ig_node_set_layout(ctx, rt->topbar, &tli);
    }
}

static void site_app_mount_into(ig_ctx_t *ctx, ig_win_t win, ig_node_t mount_root, site_app_t *app) {
    char saved_init_route[128];
    snprintf(saved_init_route, sizeof(saved_init_route), "%s", app->initial_route);
    memset(app, 0, sizeof(*app));
    snprintf(app->initial_route, sizeof(app->initial_route), "%s", saved_init_route);
    app->ctx = ctx;
    app->win = win;

    /* Initialize core navigation & section signals */
    app->route_sig          = ig_sig_i32(ctx, (int32_t)SITE_ROUTE_HOME);
    app->comp_idx_sig       = ig_sig_i32(ctx, 0);
    app->ex_idx_sig         = ig_sig_i32(ctx, 0);
    app->doc_idx_sig        = ig_sig_i32(ctx, 0);
    app->zoom_idx_sig       = ig_sig_i32(ctx, 0);
    app->comp_sidebar_sig   = ig_sig_bool(ctx, true);
    app->docs_sidebar_sig   = ig_sig_bool(ctx, true);
    app->theme_popover_open = ig_sig_bool(ctx, false);
    app->bg_shader          = site_stonebreak_bg_register(ctx);
    app->bg_anim_sig        = ig_sig_bool(ctx, true); /* gentle ~30Hz drift on FULL GPU; tier guard auto-pauses on low-power/reduced-motion */
    app->bg_sim_sec         = SITE_STONEBREAK_BG_INIT_SEC;
    (void)ig_effect_create(ctx, site_bg_tier_guard_effect, app);

    /* Home Inline "Try Pure C11 Live" Playground & Peer Comparison */
    app->home_play_doc       = ig_doc_create(ctx, k_home_play_default_src);
    app->home_play_status    = ig_sig_str(ctx, "Ready");
    app->home_play_tone      = ig_sig_i32(ctx, (int32_t)IG_TONE_ACCENT);
    app->home_play_telemetry = ig_sig_str(ctx, "WCAG 2.2 AA");
    app->home_play_has_err   = ig_sig_bool(ctx, false);
    app->home_play_diag      = ig_sig_str(ctx, "");
    app->home_peer_idx       = ig_sig_i32(ctx, 0);

    /* Manifesto Interactive Pipeline & Live Self-Auditor state */
    app->man_pipe_mode       = ig_sig_i32(ctx, 0);
    app->man_audit_runs      = ig_sig_i32(ctx, 0);
    app->man_audit_nodes     = ig_sig_str(ctx, "--");
    app->man_audit_overflows = ig_sig_str(ctx, "--");
    app->man_audit_text_ov   = ig_sig_str(ctx, "--");
    app->man_audit_overlaps  = ig_sig_str(ctx, "--");
    app->man_audit_contrast  = ig_sig_str(ctx, "--");
    app->man_audit_targets   = ig_sig_str(ctx, "--");
    app->man_audit_summary   = ig_sig_str(ctx, "Click Run Live Audit to inspect every node on this page.");
    app->man_audit_json      = ig_sig_str(ctx, "{\"status\":\"ready\",\"hint\":\"Click Run Live Audit above\"}");

    /* Dedicated Component Wiki (#/components & #/components/<slug>) */
    app->cw_search_doc = ig_doc_create(ctx, "");
    app->cw_search_sig = ig_sig_str(ctx, "");
    app->cw_cat_filter = ig_sig_i32(ctx, 0);

    /* Component Page 1: Buttons */
    app->cw_btn_variant  = ig_sig_i32(ctx, 0);
    app->cw_btn_disabled = ig_sig_bool(ctx, false);
    app->cw_btn_icon     = ig_sig_bool(ctx, true);
    app->cw_btn_clicks   = ig_sig_i32(ctx, 0);
    app->cw_btn_status   = ig_memo_str(ctx, cw_btn_compute_status, app);

    /* Component Page 2: Selection */
    app->cw_sel_chk     = ig_sig_bool(ctx, true);
    app->cw_sel_sw      = ig_sig_bool(ctx, true);
    app->cw_sel_radio   = ig_sig_i32(ctx, 0);
    app->cw_sel_seg     = ig_sig_i32(ctx, 0);
    app->cw_sel_drop    = ig_sig_i32(ctx, 0);
    app->cw_sel_ops     = ig_sig_i32(ctx, 0);
    app->cw_sel_readout = ig_memo_str(ctx, cw_sel_compute_readout, app);

    /* Component Page 3: Sliders & Progress (1 shared float signal) */
    app->cw_sl_val      = ig_sig_f32(ctx, 0.68f);
    app->cw_sl_readout  = ig_memo_str(ctx, cw_sl_compute_readout, app);
    app->cw_sl_ring_lbl = ig_memo_str(ctx, cw_sl_compute_ring_lbl, app);

    /* Component Page 4: Text Inputs & Code Editor */
    app->cw_tf_doc   = ig_doc_create(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_val   = ig_sig_str(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_stats = ig_memo_str(ctx, cw_tf_compute_stats, app);
    app->cw_ed_doc   = ig_doc_create(ctx,
        "/* Live Component Wiki C11 Editor (ig_doc_t) */\n"
        "#include <igni/igni.h>\n"
        "\n"
        "static void mount_badge(ig_ctx_t *ctx, ig_node_t root) {\n"
        "    IG_MOUNT(ctx, root) {\n"
        "        IG_BADGE(&(ig_badge_t){ .text = \"Zero UAF\", .tone = IG_TONE_SUCCESS });\n"
        "    }\n"
        "}\n");
    app->cw_ed_stats = ig_memo_str(ctx, cw_ed_compute_stats, app);

    /* Component Page 5: Prose + Page 6: TextArea */
    app->cw_prose_status = ig_sig_str(ctx, "Click any highlighted inline code chip above to inspect its signature.");
    app->cw_ta_doc       = ig_doc_create(ctx,
        "IG_TEXTAREA soft-wraps proportional UTF-8 text cleanly across 310px mobile tiles and wide desktop panels.\n"
        "Edit here, try Ctrl+Z / Ctrl+Y undo/redo, or press Ctrl+Enter to submit.");
    app->cw_ta_val       = ig_sig_str(ctx, "");
    app->cw_ta_stats     = ig_memo_str(ctx, cw_ta_compute_stats, app);

    /* Component Page 5: Layout & Nav */
    app->cw_ln_tab    = ig_sig_i32(ctx, 0);
    app->cw_ln_chip   = ig_sig_i32(ctx, 0);
    app->cw_ln_acc1   = ig_sig_bool(ctx, true);
    app->cw_ln_acc2   = ig_sig_bool(ctx, false);
    app->cw_ln_hsplit = ig_sig_f32(ctx, 0.44f);
    app->cw_ln_vsplit = ig_sig_f32(ctx, 0.50f);
    app->cw_ln_bc_txt = ig_sig_str(ctx, "Click any breadcrumb segment above to inspect its callback.");

    /* Component Page 6: Data Views */
    app->cw_dv_tbl_sel     = ig_sig_i32(ctx, 0);
    app->cw_dv_tbl_sort    = ig_sig_i32(ctx, -1);
    app->cw_dv_tbl_asc     = ig_sig_bool(ctx, true);
    app->cw_dv_spark_ver   = ig_sig_i32(ctx, 1);
    static const float k_dv_sp[16] = { 28, 34, 31, 42, 48, 39, 52, 46, 55, 61, 53, 58, 64, 59, 66, 62 };
    memcpy(app->cw_dv_spark_samples, k_dv_sp, sizeof(k_dv_sp));
    app->cw_dv_vlist_total = ig_sig_i32(ctx, 100000);
    app->cw_dv_vlist_sel   = ig_sig_i32(ctx, 0);
    app->cw_dv_tree_sel    = ig_sig_i32(ctx, 3);
    app->cw_dv_tree_items[0] = (ig_tree_item_t){ 1u, 0u, "components",    IG_BENCH_COMPONENT_COUNT_STR, IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[1] = (ig_tree_item_t){ 2u, 1u, "controls",      "8",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[2] = (ig_tree_item_t){ 3u, 2u, "button.c",      "WCAG", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[3] = (ig_tree_item_t){ 4u, 2u, "slider.c",      "144Hz",IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[4] = (ig_tree_item_t){ 5u, 1u, "overlays",      "9",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[5] = (ig_tree_item_t){ 6u, 5u, "modal.c",       "Trap", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[6] = (ig_tree_item_t){ 7u, 5u, "palette.c",     "CtrlK",IG_ICON_CODE,   false, false };
    app->cw_dv_dnd_items[0] = "1. Static Lint Gate";
    app->cw_dv_dnd_items[1] = "2. ASan + UBSan Suite";
    app->cw_dv_dnd_items[2] = "3. " IG_BENCH_MATRIX_CASES_STR "x Overflow Matrix";
    app->cw_dv_dnd_items[3] = "4. Vulkan 4x MSAA Diff";

    /* Component Page 7: Overlays & Nav */
    app->cw_ov_modal   = ig_sig_bool(ctx, false);
    app->cw_ov_drawer  = ig_sig_bool(ctx, false);
    app->cw_ov_popover = ig_sig_bool(ctx, false);
    app->cw_ov_status  = ig_sig_str(ctx, "Ready - click any overlay trigger below (Escape dismisses active overlay).");

    /* Component Page 8: Custom GPU Shader Canvas */
    app->cw_sh_mode      = ig_sig_i32(ctx, 0);
    app->cw_sh_playing   = ig_sig_bool(ctx, false);
    app->cw_sh_intensity = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_speed     = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_status    = ig_sig_str(ctx, "Mode: Spectrum  |  Paused (0% idle CPU)  |  Layout passes delta: 0");

    /* Section 3b: Real App Examples Showcase (#/examples/<slug>) */
    ex_init_state(ctx, app);

    /* Docs embedded live demos */
    app->doc0_clicks      = ig_sig_i32(ctx, 1);
    app->doc0_energy      = ig_sig_f32(ctx, 0.72f);
    app->doc0_summary     = ig_memo_str(ctx, doc0_compute_summary, app);

    app->doc1_rev         = ig_sig_i32(ctx, 0);
    app->doc1_pool_txt    = ig_memo_str(ctx, doc1_compute_pool, app);

    app->doc2_show_panel  = ig_sig_bool(ctx, true);
    app->doc2_paint_pulse = ig_sig_i32(ctx, 0);
    app->doc2_list.count    = 3u;
    app->doc2_list.next_key = 4u;
    app->doc2_list.items[0] = (site_for_item_t){ 1u, "Signal Atom #1",  88 };
    app->doc2_list.items[1] = (site_for_item_t){ 2u, "Derived Memo #2", 95 };
    app->doc2_list.items[2] = (site_for_item_t){ 3u, "Effect Binding #3", 99 };
    app->doc2_list_sig   = ig_sig_ptr(ctx, &app->doc2_list);
    app->doc2_status_txt = ig_memo_str(ctx, doc2_compute_status, app);

    app->doc3_cols_mode = ig_sig_i32(ctx, 2);
    app->doc3_gap_mode  = ig_sig_i32(ctx, 1);

    app->doc4_elev   = ig_sig_i32(ctx, 2);
    app->doc4_blur   = ig_sig_f32(ctx, 18.0f);
    app->doc4_radial = ig_sig_bool(ctx, false);

    app->doc5_editor_doc = ig_doc_create(ctx,
        "/* Live Gap-Buffer Editor (ig_doc_t) */\n"
        "#include <igni/igni.h>\n"
        "\n"
        "static int32_t igni_hz(void) {\n"
        "    const char *mode = \"4x MSAA Linear\";\n"
        "    return 144; /* zero layout passes */\n"
        "}\n");
    app->doc5_metrics_txt = ig_memo_str(ctx, doc5_compute_metrics, app);

    app->doc6_tab     = ig_sig_i32(ctx, 0);
    app->doc6_seg     = ig_sig_i32(ctx, 0);
    app->doc6_sel     = ig_sig_i32(ctx, 0);
    app->doc6_chk     = ig_sig_bool(ctx, true);
    app->doc6_sw      = ig_sig_bool(ctx, true);
    app->doc6_prog    = ig_sig_f32(ctx, 0.78f);
    app->doc6_acc     = ig_sig_bool(ctx, true);
    app->doc6_modal   = ig_sig_bool(ctx, false);
    app->doc6_drawer  = ig_sig_bool(ctx, false);
    app->doc6_popover = ig_sig_bool(ctx, false);

    app->doc7_wcag_txt = ig_memo_str(ctx, doc7_compute_wcag, app);

    /* Benchmarks live runner (starts clean & empty until user clicks a live benchmark) */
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

    /* Real Live In-Browser & Native C11 Compiler Studio */
    (void)site_get_studio_file;
    app->studio_template_idx  = ig_sig_i32(ctx, 0);
    app->studio_viewport_mode = ig_sig_i32(ctx, 0);
    app->studio_zoom_mode     = ig_sig_i32(ctx, 0);
    app->studio_h_split       = ig_sig_f32(ctx, 0.50f);
    app->studio_compile_badge = ig_sig_str(ctx, "Ready");
    app->studio_compile_tone  = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    app->studio_diag_badge    = ig_sig_str(ctx, "0 errors - 0 lint warnings");
    app->studio_diag_tone     = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_diag_text     = ig_sig_str(ctx, "Click Compile & Run (Ctrl+Enter) to compile studio.c live.");
    app->studio_audit_badge   = ig_sig_str(ctx, "PASS \xC2\xB7 0 issues");
    app->studio_audit_tone    = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_audit_summary = ig_sig_str(ctx, "Nodes mounted: 0  |  Layout passes since mount: 0");
    app->studio_audit_details = ig_sig_str(ctx, "Click Run WCAG Audit to inspect the live compiled preview.");
    app->studio_doc           = ig_doc_create(ctx, site_get_studio_template(0u)->source);

    ig_on_cleanup(ctx, site_app_cleanup_docs, app);

    /* Apply initial route (CLI --route or browser window.location.hash) before mounting! */
    if (app->initial_route[0]) {
        site_apply_hash(app, app->initial_route);
    }
#ifdef __wasm__
    else {
        const char *h = ig_wasm_initial_hash();
        if (h && h[0]) site_apply_hash(app, h);
    }
#else
    else {
        site_sync_browser_route(app, SITE_ROUTE_HOME, 0u, 0u, 0u, true);
    }
#endif

    /* Lazy Per-Window Services (M9 Ergonomics — shared seamlessly with IG_CODE_BLOCK copy toasts) */
    app->cmenu     = ig_win_menu(ctx, win);
    app->tooltips  = ig_win_tooltips(ctx, win);
    app->toasts    = ig_win_toasts(ctx, win);
    app->palette   = ig_win_palette(ctx, win);
    app->hints     = ig_win_hints(ctx, win);
    app->inspector = ig_win_inspector(ctx, win);

    /* Clear any prior commands on hot-reload before indexing routes, examples, components, docs & theme presets */
    ig_palette_clear_cmds(app->palette);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_HOME,       "Navigate", "Home — Overview",            "#/",           site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_MANIFESTO,  "Navigate", "Engineering Manifesto",      "#/manifesto",  site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_COMPONENTS, "Navigate", "Component Wiki (" IG_BENCH_COMPONENT_COUNT_STR ")", "#/components", site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_EXAMPLES,   "Navigate", "Real App Examples (2)",      "#/examples",   site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_DOCS,       "Navigate", "Documentation Wiki",         "#/docs",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_BENCHMARKS, "Navigate", "Live Benchmarks & Stress",   "#/benchmarks", site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_STUDIO,     "Navigate", "Developer Studio",           "#/studio",     site_on_palette_cmd, app);
    for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
        const site_ex_page_t *ep = site_get_ex_page(i);
        ig_palette_add_cmd(app->palette, 400u + i, "Examples", ep->short_label, ep->slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *cp = site_get_comp_page(i);
        ig_palette_add_cmd(app->palette, 300u + i, "Components", cp->title, cp->slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *pg = site_get_doc_page(i);
        ig_palette_add_cmd(app->palette, 100u + i, "Docs", pg->title, pg->slug, site_on_palette_cmd, app);
    }
    ig_palette_add_cmd(app->palette, 200u, "Theme", "Toggle Dark / Light Theme",        "T",            site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 201u, "Theme", "Preset: Stonebreak Dark",          "Stonebreak",   site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 202u, "Theme", "Preset: Studio Indigo (Dark)",     "Indigo",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 203u, "Theme", "Preset: Stonebreak Light",         "Light",        site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 204u, "Theme", "Preset: Warm Paper (Light)",       "Paper",        site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 210u, "Zoom",  "Font Scale 100%",                  "Ctrl+0",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 211u, "Zoom",  "Font Scale 125%",                  "125%",         site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 212u, "Zoom",  "Font Scale 150%",                  "150%",         site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 220u, "DevTools", "Toggle Vimium Hints",           "Ctrl+J",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 221u, "DevTools", "Toggle Element Inspector",      "Ctrl+Shift+I", site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 222u, "Links",    "Open GitHub Repository",               "GitHub",         site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 223u, "Links",    "Open Stonebreak Labs (stonebreak.dev)", "stonebreak.dev", site_on_palette_cmd, app);

    const ig_nav_item_t nav_items[SITE_NAV_COUNT] = {
        { "Home",       IG_ICON_WINDOW,   NULL, nav_on_home,       app },
        { "Manifesto",  IG_ICON_INFO,     NULL, nav_on_manifesto,  app },
        { "Components", IG_ICON_LAYERS,   NULL, nav_on_components, app },
        { "Examples",   IG_ICON_SPARKLES, NULL, nav_on_examples,   app },
        { "Docs",       IG_ICON_FILE,     NULL, nav_on_docs,       app },
        { "Benchmarks", IG_ICON_ZAP,      NULL, nav_on_benchmarks, app },
        { "Studio",     IG_ICON_TERMINAL, NULL, nav_on_studio,     app },
    };

    ig_node_t root = !ig_node_is_null(mount_root) ? mount_root : ig_win_root(ctx, win);
#ifndef __wasm__
    ig_node_on(ctx, root, IG_EV_NAV_BACK,    false, site_on_nav_back,    app);
    ig_node_on(ctx, root, IG_EV_NAV_FORWARD, false, site_on_nav_forward, app);
#endif
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Flagship Site",
        }) {
            /* ── Whole-Page Stonebreak Atmospheric Ambient GPU Backdrop (0% idle CPU/GPU at rest!) ── */
            site_bg_frame_rt_t *bg_rt = (site_bg_frame_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_bg_frame_rt_t));
            if (bg_rt) bg_rt->app = app;
            app->bg_canvas_node = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader      = app->bg_shader,
                .position    = IG_POS_ABSOLUTE,
                .inset_left  = ig_px(0.0f),
                .inset_top   = ig_px(0.0f),
                .w           = ig_pct(100.0f),
                .h           = ig_pct(100.0f),
                .z_index     = 0,
                .animate_sig = app->bg_anim_sig,
                .on_frame    = site_bg_on_frame,
                .on_frame_ud = bg_rt,
                .decorative  = true,
            });
            {
                float bp[8];
                site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, 1.0f, bp);
                ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
            }

            /* ── Ultra-Clean Frosted Translucent Header (1:1 Stonebreak Core Stitch) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .gap = ig_rem(0.22f),
                            .pad = ig_pad_xy_rem(0.42f, 0.36f),
                            .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .elev = IG_ELEV_0, .backdrop_blur = 20.0f,
                            .glass_crystal = false, .z_index = 20 },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Primary Navigation",
            }) {
                app->topbar_node = ig_builder_parent(ctx);
                site_topbar_lbl_rt_t *tbrt = (site_topbar_lbl_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_topbar_lbl_rt_t));
                if (tbrt) { tbrt->app = app; tbrt->topbar = app->topbar_node; }

                /* Left: Clickable Unboxed Stonebreak Crest + Igni + Quiet Cyan version tag (Navigates Home) */
                ig_node_t brand_link = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                                .pad = ig_pad_xy_rem(0.35f, 0.22f), .min_h = ig_rem(2.05f),
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .radius_rem = 0.40f },
                    .role   = IG_A11Y_ROLE_LINK, .a11y_label = "Igni Home",
                });
                IG_INTO(brand_link) {
                    site_build_brand_emblem(ctx, 1.55f, false);
                    IG_TEXT("Igni", &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .no_shrink = true, .non_selectable = true,
                    });
                    ig_node_t vb = IG_TEXT(IGNI_VERSION_TAG, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .no_shrink = true, .non_selectable = true,
                    });
                    if (tbrt) tbrt->ver_badge = vb;
                }
                ig_a11y_set_states(ctx, brand_link, IG_A11Y_STATE_FOCUSABLE, true);
                ig_node_on(ctx, brand_link, IG_EV_CLICK,         false, nav_on_home,        app);
                ig_node_on(ctx, brand_link, IG_EV_KEY_DOWN,      false, nav_on_brand_key,   app);
                ig_node_on(ctx, brand_link, IG_EV_POINTER_ENTER, false, nav_on_brand_enter, NULL);
                ig_node_on(ctx, brand_link, IG_EV_POINTER_LEAVE, false, nav_on_brand_leave, NULL);

                /* Center: Clean Quiet Rounded Tonal Pill Nav Menu */
                IG_NAV_MENU(&(ig_nav_menu_spec_t){
                    .items            = nav_items,
                    .item_count       = SITE_NAV_COUNT,
                    .active_sig       = app->route_sig,
                    .collapse_rem     = 66.5f,
                    .menu_label       = "Navigation menu",
                    .show_active_pill = true,
                });

                /* Right: Ultra-Minimal Translucent Glass Utility Pills (Zero 4-sided borders!) */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .align_y = IG_CENTER }) {
                    ig_node_t sb = IG_BUTTON(&(ig_btn_t){
                        .icon = IG_ICON_SEARCH,
                        .a11y_label = "Search docs, components and commands (Ctrl+K)",
                        .variant = IG_BTN_SURFACE, .on_click = nav_on_search, .ud = app,
                    });
                    {
                        ig_layout_in_t sli = *ig_node_get_layout(ctx, sb);
                        sli.pad         = ig_pad_xy_rem(0.55f, 0.30f);
                        sli.gap_x       = ig_rem(0.32f);
                        sli.min_w       = ig_rem(2.15f);
                        sli.min_h       = ig_rem(2.15f);
                        sli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, sb, &sli);
                        ig_style_t sst = *ig_node_get_style(ctx, sb);
                        sst.border_w      = 0.0f;
                        sst.border_tok    = IG_TOK_NONE;
                        sst.radius        = ig_radii_all(99.0f);
                        sst.inner_rim     = 0.19f;
                        sst.tactile_sheen = true;
                        sst.elev          = IG_ELEV_1;
                        ig_node_set_style(ctx, sb, &sst);
                        IG_INTO(sb) {
                            ig_node_t shint = IG_TEXT("Ctrl+K", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .monospace = true, .non_selectable = true, .no_shrink = true,
                            });
                            if (tbrt) tbrt->search_hint = shint;
                        }
                    }
                    ig_tooltip_attach(app->tooltips, sb, "Open Command Palette (Ctrl+K)");

                    app->theme_picker_anchor = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SPARKLES, .a11y_label = "Theme preset picker",
                        .tooltip = "Switch among 4 built-in color palettes",
                        .variant = IG_BTN_SURFACE, .on_click = nav_on_theme_picker_toggle, .ud = app,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD),
                    });
                    {
                        ig_layout_in_t tli = *ig_node_get_layout(ctx, app->theme_picker_anchor);
                        tli.pad         = ig_pad_rem(0.36f);
                        tli.min_w       = ig_rem(2.15f);
                        tli.min_h       = ig_rem(2.15f);
                        tli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, app->theme_picker_anchor, &tli);
                        ig_style_t tst = *ig_node_get_style(ctx, app->theme_picker_anchor);
                        tst.border_w      = 0.0f;
                        tst.border_tok    = IG_TOK_NONE;
                        tst.radius        = ig_radii_all(99.0f);
                        tst.inner_rim     = 0.19f;
                        tst.tactile_sheen = true;
                        tst.elev          = IG_ELEV_1;
                        ig_node_set_style(ctx, app->theme_picker_anchor, &tst);
                    }
                    if (tbrt) (void)ig_effect_create(ctx, site_topbar_wide_labels_effect, tbrt);
                    ig_tooltip_attach(app->tooltips, app->theme_picker_anchor,
                                       "Switch among 4 built-in color palettes");

                    ig_node_t tb = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle Dark or Light theme",
                        .tooltip = "Toggle Dark / Light theme", .variant = IG_BTN_SURFACE,
                        .on_click = nav_on_theme_toggle, .ud = app,
                    });
                    {
                        ig_layout_in_t tbli = *ig_node_get_layout(ctx, tb);
                        tbli.pad         = ig_pad_rem(0.36f);
                        tbli.min_w       = ig_rem(2.15f);
                        tbli.min_h       = ig_rem(2.15f);
                        tbli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, tb, &tbli);
                        ig_style_t tbst = *ig_node_get_style(ctx, tb);
                        tbst.border_w      = 0.0f;
                        tbst.border_tok    = IG_TOK_NONE;
                        tbst.radius        = ig_radii_all(99.0f);
                        tbst.inner_rim     = 0.19f;
                        tbst.tactile_sheen = true;
                        tbst.elev          = IG_ELEV_1;
                        ig_node_set_style(ctx, tb, &tbst);
                    }
                    ig_tooltip_attach(app->tooltips, tb, "Switch between Dark and Light themes");

                    ig_node_t zb = IG_BUTTON(&(ig_btn_t){
                        .label = "Aa", .a11y_label = "Cycle font scale 100% 125% 150%",
                        .variant = IG_BTN_SURFACE, .on_click = nav_on_zoom_cycle, .ud = app,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD),
                    });
                    {
                        ig_layout_in_t zli = *ig_node_get_layout(ctx, zb);
                        zli.pad         = ig_pad_xy_rem(0.45f, 0.30f);
                        zli.min_w       = ig_rem(2.15f);
                        zli.min_h       = ig_rem(2.15f);
                        zli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, zb, &zli);
                        ig_style_t zst = *ig_node_get_style(ctx, zb);
                        zst.border_w      = 0.0f;
                        zst.border_tok    = IG_TOK_NONE;
                        zst.radius        = ig_radii_all(99.0f);
                        zst.inner_rim     = 0.19f;
                        zst.tactile_sheen = true;
                        zst.elev          = IG_ELEV_1;
                        ig_node_set_style(ctx, zb, &zst);
                    }
                    ig_tooltip_attach(app->tooltips, zb, "Cycle text scale (100% / 125% / 150%)");

                    ig_node_t gh = IG_BUTTON(&(ig_btn_t){
                        .a11y_label   = "View Igni on GitHub",
                        .variant      = IG_BTN_SURFACE,
                        .on_click     = nav_on_github,
                        .ud           = app,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD),
                    });
                    {
                        ig_layout_in_t ghli = *ig_node_get_layout(ctx, gh);
                        ghli.pad         = ig_pad_rem(0.36f);
                        ghli.min_w       = ig_rem(2.15f);
                        ghli.min_h       = ig_rem(2.15f);
                        ghli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, gh, &ghli);
                        ig_style_t ghst = *ig_node_get_style(ctx, gh);
                        ghst.border_w      = 0.0f;
                        ghst.border_tok    = IG_TOK_NONE;
                        ghst.radius        = ig_radii_all(99.0f);
                        ghst.inner_rim     = 0.19f;
                        ghst.tactile_sheen = true;
                        ghst.elev          = IG_ELEV_1;
                        ig_node_set_style(ctx, gh, &ghst);
                        IG_INTO(gh) {
                            ig_node_t gvec = ig_node_create(ctx, IG_NODE_VECTOR);
                            if (!ig_node_is_null(gvec)) {
                                ig_node_append(ctx, gh, gvec);
                                ig_layout_in_t vli = ig_layout_in_default();
                                vli.width       = ig_rem(1.12f);
                                vli.height      = ig_rem(1.12f);
                                vli.flex_shrink = 0.0f;
                                ig_node_set_layout(ctx, gvec, &vli);
                                ig_node_set_pointer_events(ctx, gvec, IG_PE_NONE);
                                app->github_icon_node = gvec;
                            }
                        }
                    }
                    ig_tooltip_attach(app->tooltips, gh, "Open stonebreak-labs/igni on GitHub");
                }
            }

            /* Single whisper-quiet 1px bottom hairline beneath the frosted header */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .z_index = 20 },
            }) {}

            /* ── Live Theme Preset Picker Popover (4 Curated Palettes, 0 Layout Passes!) ── */
            IG_POPOVER(&(ig_popover_t){
                .open       = app->theme_popover_open,
                .anchor     = app->theme_picker_anchor,
                .side       = IG_SIDE_BOTTOM,
                .max_w      = ig_rem(19.5f),
                .a11y_label = "Theme preset menu",
            }) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("THEME PRESETS", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                    static const char *const k_pr_descs[4] = {
                        "Dark - Basalt + Cyan", "Dark - Graphite + Indigo",
                        "Light - Alabaster + Cyan", "Light - Ivory + Terracotta"
                    };
                    for (uint32_t p = 0u; p < 4u; p++) {
                        const char *pr_name = ig_theme_preset_name((ig_theme_preset_t)p);
                        ig_theme_t pth;
                        ig_theme_init_preset(&pth, (ig_theme_preset_t)p);
                        g_nav_preset_uds[p].app    = app;
                        g_nav_preset_uds[p].preset = (ig_theme_preset_t)p;

                        ig_node_t pr_row = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                        .gap = ig_rem(0.55f), .pad = ig_pad_xy_rem(0.55f, 0.40f),
                                        .w = ig_pct(100.0f), .min_h = ig_rem(2.50f) },
                            .style  = { .radius_rem = 0.35f },
                            .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = pr_name,
                        });
                        IG_INTO(pr_row) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER }) {
                                /* Single-source-of-truth preview swatch derived from ig_theme_init_preset() */
                                ig_node_t sw = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .w = ig_rem(1.45f), .h = ig_rem(1.45f),
                                                .align_x = IG_CENTER, .align_y = IG_CENTER },
                                    .style  = { .border_tok = IG_TOK_BORDER_STRONG, .border_w = 1.0f,
                                                .radius_rem = 0.28f },
                                });
                                ig_node_set_bg_color(ctx, sw, pth.bg_card);
                                IG_INTO(sw) {
                                    ig_node_t dot = ig_build_box(ctx, &(ig_box_t){
                                        .layout = { .w = ig_rem(0.65f), .h = ig_rem(0.65f) },
                                        .style  = { .radius_rem = 0.35f },
                                    });
                                    ig_node_set_bg_color(ctx, dot, pth.accent);
                                }

                                IG_COL(&(ig_col_t){ .gap = ig_rem(0.05f) }) {
                                    IG_TEXT(pr_name, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
                                    IG_TEXT(k_pr_descs[p], &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                                }
                            }
                            app->theme_preset_checks[p] = IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){
                                .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG,
                            });
                        }
                        ig_style_t r_st = *ig_node_get_style(ctx, pr_row);
                        r_st.cursor = IG_CURSOR_POINTER;
                        ig_node_set_style(ctx, pr_row, &r_st);
                        ig_a11y_set_states(ctx, pr_row, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, pr_row, IG_EV_CLICK, false, nav_on_select_preset, &g_nav_preset_uds[p]);
                        app->theme_preset_rows[p] = pr_row;
                    }
                }
            }

            /* ── Main Routed Content Viewport (Transparent over Whole-Page Ambient Backdrop) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
                .style  = { .bg_tok = IG_TOK_NONE, .z_index = 2 },
            }) {
                IG_SWITCH(app->route_sig) {
                    IG_MATCH((int32_t)SITE_ROUTE_HOME,       home_mount_section,       app);
                    IG_MATCH((int32_t)SITE_ROUTE_MANIFESTO,  manifesto_mount_section,  app);
                    IG_MATCH((int32_t)SITE_ROUTE_COMPONENTS, components_mount_section, app);
                    IG_MATCH((int32_t)SITE_ROUTE_EXAMPLES,   examples_mount_section,   app);
                    IG_MATCH((int32_t)SITE_ROUTE_DOCS,       docs_mount_section,       app);
                    IG_MATCH((int32_t)SITE_ROUTE_BENCHMARKS, bench_mount_section,      app);
                    IG_MATCH((int32_t)SITE_ROUTE_STUDIO,     studio_mount_section,     app);
                    IG_MATCH_DEFAULT(home_mount_section, app);
                }
            }
        }
    }

    (void)ig_effect_create(ctx, nav_sync_active_effect, app);
}

static inline void site_app_mount(ig_ctx_t *ctx, ig_win_t win, site_app_t *app) {
    site_app_mount_into(ctx, win, ig_win_root(ctx, win), app);
}

#endif /* IGNI_FLAGSHIP_SITE_SCENE_H */
