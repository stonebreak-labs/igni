#ifndef IGNI_FLAGSHIP_SITE_SCENE_H
#define IGNI_FLAGSHIP_SITE_SCENE_H

#include "site_state.h"
#include "site_chunk_loading.h"
#include "site_stonebreak_bg.h"
#include "site_studio_compiler.h"
#include "site_view_home.h"
#if !defined(__wasm__) || defined(IG_WASM_MONOLITH)
#include "site_data/site_docs_blob_z.h"
#include "site_data/site_components_blob_z.h"
#include "site_view_manifesto.h"
#include "site_view_components.h"
#include "site_view_examples.h"
#include "site_view_docs.h"
#include "site_view_benchmarks.h"
#include "site_view_studio.h"
#define SITE_NATIVE_MOUNT(fn) (fn)
#else
#define SITE_NATIVE_MOUNT(fn) NULL
#endif

/* ==================== Top Navigation Bar & Global Shell ==================== */

static void nav_on_home(ig_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_HOME, -1); }
static void nav_on_manifesto(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void nav_on_components(ig_ev_t *ev, void *ud) { (void)ev; site_navigate_comp((site_app_t *)ud, -1); }
static void nav_on_examples(ig_ev_t *ev, void *ud)   { (void)ev; site_navigate_example((site_app_t *)ud, -1); }
static void nav_on_docs(ig_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, -1); }
static void nav_on_benchmarks(ig_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }
static void nav_on_studio(ig_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void nav_on_search(ig_ev_t *ev, void *ud)     { (void)ev; ig_palette_open(((site_app_t *)ud)->palette); }

static const char *site_route_slug(const char *path, size_t plen) {
    return (path[plen] == '/' && path[plen + 1u] != '\0') ? (path + plen + 1u) : NULL;
}

static void site_on_route_change(ig_ctx_t *ctx, const char *path, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ctx || !app || !path) return;

    site_route_t route = SITE_ROUTE_HOME;
    int32_t doc_idx  = ig_sig_get_i32(ctx, app->doc_idx_sig);
    int32_t comp_idx = ig_sig_get_i32(ctx, app->comp_idx_sig);
    int32_t ex_idx   = ig_sig_get_i32(ctx, app->ex_idx_sig);
    if (doc_idx < 0 || (uint32_t)doc_idx >= SITE_DOC_COUNT) doc_idx = 0;
    if (comp_idx < 0 || (uint32_t)comp_idx >= SITE_COMP_COUNT) comp_idx = 0;
    if (ex_idx < 0 || (uint32_t)ex_idx >= SITE_EX_COUNT) ex_idx = 0;

    char win_title[160];
    if (strncmp(path, "/manifesto", 10) == 0) {
        route = SITE_ROUTE_MANIFESTO;
        snprintf(win_title, sizeof(win_title), "Manifesto — Igni " IGNI_VERSION_TAG);
    } else if (strncmp(path, "/components", 11) == 0) {
        route = SITE_ROUTE_COMPONENTS;
        const char *slug = site_route_slug(path, 11u);
        comp_idx = slug ? (int32_t)site_find_comp_slug(slug) : 0;
        if (comp_idx == 0) {
            snprintf(win_title, sizeof(win_title), "Component Wiki — Igni " IGNI_VERSION_TAG);
        } else {
            snprintf(win_title, sizeof(win_title), "%s — Igni " IGNI_VERSION_TAG " Components",
                     k_site_comp_meta[comp_idx].title);
        }
    } else if (strncmp(path, "/examples", 9) == 0) {
        route = SITE_ROUTE_EXAMPLES;
        const char *slug = site_route_slug(path, 9u);
        ex_idx = slug ? (int32_t)site_find_ex_slug(slug) : 0;
        snprintf(win_title, sizeof(win_title), "%s — Igni " IGNI_VERSION_TAG " Examples",
                 k_site_ex_meta[ex_idx].title);
    } else if (strncmp(path, "/docs", 5) == 0) {
        route = SITE_ROUTE_DOCS;
        const char *slug = site_route_slug(path, 5u);
        doc_idx = slug ? (int32_t)site_find_doc_slug(slug) : 0;
        snprintf(win_title, sizeof(win_title), "%s — Igni " IGNI_VERSION_TAG " Docs",
                 k_site_doc_meta[doc_idx].title);
    } else if (strncmp(path, "/benchmarks", 11) == 0) {
        route = SITE_ROUTE_BENCHMARKS;
        snprintf(win_title, sizeof(win_title), "Benchmarks — Igni " IGNI_VERSION_TAG);
    } else if (strncmp(path, "/studio", 7) == 0) {
        route = SITE_ROUTE_STUDIO;
        snprintf(win_title, sizeof(win_title), "Agentic Studio — Igni " IGNI_VERSION_TAG);
    } else {
        route = SITE_ROUTE_HOME;
        snprintf(win_title, sizeof(win_title), "Igni " IGNI_VERSION_TAG " — Native & WebAssembly UI in Plain C11");
    }

    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, app->doc_idx_sig, doc_idx);
        ig_sig_set_i32(ctx, app->comp_idx_sig, comp_idx);
        ig_sig_set_i32(ctx, app->ex_idx_sig, ex_idx);
        ig_sig_set_i32(ctx, app->route_sig, (int32_t)route);
    }
    ig_router_set_title(ctx, win_title);
}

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
    static const float k_gh_c[150] = {
         5.37f,  0.50f,  0.00f,  5.87f,  0.00f, 12.50f,
         0.00f, 17.80f,  3.44f, 22.30f,  8.21f, 23.89f,
         8.81f, 24.00f,  9.03f, 23.63f,  9.03f, 23.31f,
         9.03f, 23.02f,  9.02f, 22.07f,  9.01f, 21.05f,
         5.67f, 21.78f,  4.97f, 19.64f,  4.97f, 19.64f,
         4.42f, 18.25f,  3.63f, 17.88f,  3.63f, 17.88f,
         2.70f, 17.28f,  3.35f, 17.15f,  3.71f, 17.15f,
         4.92f, 17.24f,  5.55f, 18.39f,  5.55f, 18.39f,
         6.62f, 20.23f,  8.37f, 19.70f,  9.06f, 19.39f,
         9.17f, 18.61f,  9.48f, 18.08f,  9.82f, 17.78f,
         7.15f, 17.48f,  4.34f, 16.44f,  4.34f, 11.84f,
         4.34f, 10.53f,  4.81f,  9.46f,  5.58f,  8.62f,
         5.45f,  8.32f,  5.04f,  7.09f,  5.70f,  5.44f,
         6.15f,  5.36f,  7.25f,  5.52f,  9.00f,  6.67f,
         9.96f,  6.40f, 10.98f,  6.27f, 12.00f,  6.26f,
        13.02f,  6.27f, 14.04f,  6.40f, 15.00f,  6.67f,
        16.75f,  5.52f, 17.85f,  5.36f, 18.30f,  5.44f,
        18.96f,  7.09f, 18.55f,  8.32f, 18.42f,  8.62f,
        19.19f,  9.46f, 19.66f, 10.53f, 19.66f, 11.84f,
        19.66f, 16.45f, 16.85f, 17.47f, 14.17f, 17.77f,
        14.60f, 18.14f, 14.98f, 18.87f, 14.98f, 19.99f,
        14.98f, 21.60f, 14.97f, 22.89f, 14.97f, 23.31f,
        14.97f, 23.63f, 15.19f, 24.01f, 15.80f, 23.89f,
        20.56f, 22.30f, 24.00f, 17.80f, 24.00f, 12.50f,
        24.00f,  5.87f, 18.63f,  0.50f, 12.00f,  0.50f,
    };
    const float ox = 1.0f, oy = 0.75f;
    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());
    ig_path_move_to(&p, ox + 12.00f, oy + 0.50f);
    for (uint32_t i = 0u; i < 150u; i += 6u) {
        ig_path_cubic_to(&p, ox + k_gh_c[i], oy + k_gh_c[i + 1u],
                         ox + k_gh_c[i + 2u], oy + k_gh_c[i + 3u],
                         ox + k_gh_c[i + 4u], oy + k_gh_c[i + 5u]);
    }
    ig_path_close(&p);
    ig_node_set_vector(ctx, vec_node, p.cmds, p.count, fill, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
    ig_node_set_vector_viewbox(ctx, vec_node, 26.0f, 26.0f);
    ig_path_free(&p);
}

static SITE_NOINLINE void site_style_topbar_pill(ig_ctx_t *ctx, ig_node_t n, float pad_x, float pad_y, float gap_x) {
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.pad         = ig_pad_xy_rem(pad_x, pad_y);
    if (gap_x > 0.0f) li.gap_x = ig_rem(gap_x);
    li.min_w       = ig_rem(2.15f);
    li.min_h       = ig_rem(2.15f);
    li.flex_shrink = 0.0f;
    ig_node_set_layout(ctx, n, &li);
    ig_style_t st = *ig_node_get_style(ctx, n);
    st.border_w      = 0.0f;
    st.border_tok    = IG_TOK_NONE;
    st.radius        = ig_radii_all(99.0f);
    st.inner_rim     = 0.19f;
    st.tactile_sheen = true;
    st.elev          = IG_ELEV_1;
    ig_node_set_style(ctx, n, &st);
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

static float site_bg_intensity_for_route(ig_ctx_t *ctx, const site_app_t *app) {
    if (!ctx || !app) return 1.0f;
    site_route_t r = (site_route_t)ig_sig_get_i32(ctx, app->route_sig);
    switch (r) {
        case SITE_ROUTE_DOCS:
        case SITE_ROUTE_MANIFESTO:
        case SITE_ROUTE_COMPONENTS:
        case SITE_ROUTE_BENCHMARKS:
            return 0.46f;
        case SITE_ROUTE_HOME:
        default:
            return 1.0f;
    }
}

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
        site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, site_bg_intensity_for_route(ctx, app), bp);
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
        site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, site_bg_intensity_for_route(ctx, app), bp);
        ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
    }

    ig_theme_preset_t active_pr = ig_theme_get_preset(ctx);
    for (uint32_t p = 0u; p < 4u; p++) {
        bool sel = ((uint32_t)active_pr == p);
        if (ig_node_is_alive(ctx, app->theme_preset_rows[p])) {
            ig_style_t pst = *ig_node_get_style(ctx, app->theme_preset_rows[p]);
            pst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
            pst.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE;
            pst.border_w   = sel ? 1.0f : 0.0f;
            pst.border_tok = sel ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
            pst.inner_rim  = sel ? 0.14f : 0.0f;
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
        if (id == (uint32_t)SITE_ROUTE_COMPONENTS)    site_navigate_comp(app, 0);
        else if (id == (uint32_t)SITE_ROUTE_EXAMPLES) site_navigate_example(app, 0);
        else                                          site_navigate(app, (site_route_t)id, -1);
    } else if (id >= 100u && id < 100u + SITE_DOC_COUNT) {
        site_navigate(app, SITE_ROUTE_DOCS, (int32_t)(id - 100u));
    } else if (id >= 300u && id < 300u + SITE_COMP_COUNT) {
        site_navigate_comp(app, (int32_t)(id - 300u));
    } else if (id >= 400u && id < 400u + SITE_EX_COUNT) {
        site_navigate_example(app, (int32_t)(id - 400u));
    } else if (id == 200u) {
        ig_theme_toggle(ctx);
    } else if (id >= 201u && id <= 204u) {
        ig_theme_apply_preset(ctx, (ig_theme_preset_t)(id - 201u));
    } else if (id >= 210u && id <= 212u) {
        static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
        uint32_t zi = id - 210u;
        ig_theme_set_zoom(ctx, k_zooms[zi]);
        ig_sig_set_i32(ctx, app->zoom_idx_sig, (int32_t)zi);
    } else if (id == 220u || id == 221u || id == 224u) {
        site_devtools_trigger(ctx, app, (id == 221u) ? 1u : ((id == 220u) ? 2u : 3u));
    } else if (id == 222u || id == 223u) {
        (void)ig_open_url(ctx, (id == 222u) ? "https://github.com/stonebreak-labs/igni" : "https://stonebreak.dev");
    }
}

#if defined(__wasm__) && !defined(IG_WASM_MONOLITH)
static void site_wasm_devtools_key_cap(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app || app->devtools_act_fn) return;
    if (ev->stop_propagation || ev->prevent_default) return;
    uint32_t ch = (ev->key >= IG_KEY_CHAR) ? (ev->key - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
    uint32_t sflags = ig_ctx_shortcut_flags(ev->ctx);
    bool toggle_insp = (sflags & IG_SHORTCUT_INSPECTOR_ALT_SHIFT)
        ? ((ev->mods & IG_MOD_ALT) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u &&
           (ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) == 0u && ch == 'i')
        : ((ev->mods & IG_MOD_CTRL) != 0u && (ev->mods & IG_MOD_SHIFT) != 0u && ch == 'i');
    if (toggle_insp) {
        ev->stop_propagation = true; ev->prevent_default = true;
        site_devtools_trigger(ev->ctx, app, 1u);
        return;
    }
    if ((ev->mods & (IG_MOD_CTRL | IG_MOD_SUPER)) != 0u &&
        (ev->mods & (IG_MOD_ALT | IG_MOD_SHIFT)) == 0u && ch == 'f') {
        ev->stop_propagation = true; ev->prevent_default = true;
        site_devtools_trigger(ev->ctx, app, 3u);
        return;
    }
    if ((!(sflags & IG_SHORTCUT_DISABLE_CTRL_J) && (ev->mods & IG_MOD_CTRL) != 0u && ch == 'j') ||
        (!(sflags & IG_SHORTCUT_DISABLE_BARE_KEYS) && ch == 'f' &&
         (ev->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u &&
         !ig_focus_is_text_input(ev->ctx) && !ig_palette_is_open(app->palette))) {
        ev->stop_propagation = true; ev->prevent_default = true;
        site_devtools_trigger(ev->ctx, app, 2u);
    }
}
#endif

static inline bool site_app_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (app && app->studio_tick_fn && app->studio_real_wb) {
        return app->studio_tick_fn(app->studio_real_wb, dt_sec);
    }
    return false; /* 0% idle CPU when no spring or smooth-scroll animation is active! */
}

static void site_app_cleanup_docs(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    site_studio_shutdown_async(app->ctx, app);
    /* Cleanly cancel any pending site demo timers */
    if (ig_doc_is_alive(app->ctx, app->cw_search_doc))   ig_doc_destroy(app->ctx, app->cw_search_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_tf_doc))       ig_doc_destroy(app->ctx, app->cw_tf_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_ed_doc))       ig_doc_destroy(app->ctx, app->cw_ed_doc);
    if (ig_doc_is_alive(app->ctx, app->cw_ta_doc))       ig_doc_destroy(app->ctx, app->cw_ta_doc);
    if (ig_doc_is_alive(app->ctx, app->doc5_editor_doc)) ig_doc_destroy(app->ctx, app->doc5_editor_doc);
    if (ig_doc_is_alive(app->ctx, app->home_play_doc))   ig_doc_destroy(app->ctx, app->home_play_doc);
    if (ig_doc_is_alive(app->ctx, app->studio_doc))      ig_doc_destroy(app->ctx, app->studio_doc);
}

typedef struct {
    site_app_t *app;
    ig_node_t  topbar;
    ig_node_t  brand_text;
    ig_node_t  ver_badge;
    ig_node_t  search_hint;
} site_topbar_lbl_rt_t;

static void site_topbar_wide_labels_effect(ig_ctx_t *ctx, void *ud) {
    site_topbar_lbl_rt_t *rt = (site_topbar_lbl_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->topbar)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float w_rem = ig_node_bp_width_rem(ctx, rt->topbar);
    ig_display_t d_brand = (w_rem + 1e-3f >= 15.0f) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    ig_display_t d_ver   = (w_rem + 1e-3f >= 52.0f) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    ig_display_t d_kbd   = (w_rem + 1e-3f >= 72.0f) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
    if (ig_node_is_alive(ctx, rt->brand_text))  ig_node_set_display(ctx, rt->brand_text,  d_brand);
    if (ig_node_is_alive(ctx, rt->ver_badge))   ig_node_set_display(ctx, rt->ver_badge,   d_ver);
    if (ig_node_is_alive(ctx, rt->search_hint)) ig_node_set_display(ctx, rt->search_hint, d_kbd);
    ig_layout_in_t tli = *ig_node_get_layout(ctx, rt->topbar);
    float want_px = (w_rem + 1e-3f >= 48.0f) ? 1.10f : 0.42f;
    float want_gx = (w_rem + 1e-3f >= 48.0f) ? 0.40f : 0.22f;
    if (fabsf(ig_len_val(tli.pad.left) - want_px) > 1e-3f || fabsf(ig_len_val(tli.gap_x) - want_gx) > 1e-3f) {
        tli.pad   = ig_pad_xy_rem(want_px, 0.36f);
        tli.gap_x = ig_rem(want_gx);
        ig_node_set_layout(ctx, rt->topbar, &tli);
    }
}

static SITE_NOINLINE void site_register_palette_cmds(site_app_t *app) {
    static const char *const k_cats[6] = { "Navigate", "Theme", "Zoom", "DevTools", "Search", "Links" };
    static const struct { uint16_t id; uint8_t cat; const char *lbl; const char *hint; } k_fixed[] = {
        { (uint16_t)SITE_ROUTE_HOME,       0u, "Home — Overview",                       "#/"           },
        { (uint16_t)SITE_ROUTE_MANIFESTO,  0u, "Engineering Manifesto",                 "#/manifesto"  },
        { (uint16_t)SITE_ROUTE_COMPONENTS, 0u, "Component Wiki (" IG_BENCH_COMPONENT_COUNT_STR ")", "#/components" },
        { (uint16_t)SITE_ROUTE_DOCS,       0u, "Documentation Wiki",                    "#/docs"       },
        { (uint16_t)SITE_ROUTE_BENCHMARKS, 0u, "Live Benchmarks & Stress",              "#/benchmarks" },
        { (uint16_t)SITE_ROUTE_STUDIO,     0u, "Agentic UI Studio",                     "#/studio"     },
        { (uint16_t)SITE_ROUTE_EXAMPLES,   0u, "Real App Examples (2)",                 "#/examples"   },
        { 200u, 1u, "Toggle Dark / Light Theme",        "T"            },
        { 201u, 1u, "Preset: Stonebreak Dark",          "Stonebreak"   },
        { 202u, 1u, "Preset: Studio Indigo (Dark)",     "Indigo"       },
        { 203u, 1u, "Preset: Stonebreak Light",         "Light"        },
        { 204u, 1u, "Preset: Warm Paper (Light)",       "Paper"        },
        { 210u, 2u, "Font Scale 100%",                  "Ctrl+0"       },
        { 211u, 2u, "Font Scale 125%",                  "125%"         },
        { 212u, 2u, "Font Scale 150%",                  "150%"         },
        { 220u, 3u, "Toggle Vimium Hints",              "Ctrl+J"       },
        { 221u, 3u, "Toggle Element Inspector",         "Ctrl+Shift+I" },
        { 224u, 4u, "Find in Page",                     "Ctrl+F"       },
        { 222u, 5u, "Open GitHub Repository",               "GitHub"         },
        { 223u, 5u, "Open Stonebreak Labs (stonebreak.dev)", "stonebreak.dev" },
    };
    ig_palette_clear_cmds(app->palette);
    for (uint32_t i = 0u; i < 7u; i++) {
        ig_palette_add_cmd(app->palette, k_fixed[i].id, k_cats[k_fixed[i].cat], k_fixed[i].lbl, k_fixed[i].hint, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 400u + i, "Examples", k_site_ex_meta[i].short_label, k_site_ex_meta[i].slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 300u + i, "Components", k_site_comp_meta[i].title, k_site_comp_meta[i].slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 100u + i, "Docs", k_site_doc_meta[i].title, k_site_doc_meta[i].slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 7u; i < (uint32_t)(sizeof(k_fixed) / sizeof(k_fixed[0])); i++) {
        ig_palette_add_cmd(app->palette, k_fixed[i].id, k_cats[k_fixed[i].cat], k_fixed[i].lbl, k_fixed[i].hint, site_on_palette_cmd, app);
    }
}

static SITE_NOINLINE void site_mount_topbar(ig_ctx_t *ctx, site_app_t *app, const ig_nav_item_t *nav_items) {
    VIEW(ctx) {
    /* ── Ultra-Clean Frosted Translucent Header (1:1 Stonebreak Core Stitch) ── */
    BOX(
        .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = rem(0.22f),
                    .pad = pad_xy_rem(0.42f, 0.36f),
                    .w = pct(100.0f), .no_shrink = true,
        .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .elev = IG_ELEV_0, .backdrop_blur = 20.0f,
                    .glass_crystal = false, .z_index = 20,
        .role   = IG_A11Y_ROLE_BANNER, .a11y_label = "Primary Navigation"
    ) {
        app->topbar_node = ig_builder_parent(ctx);
        site_topbar_lbl_rt_t *tbrt = (site_topbar_lbl_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_topbar_lbl_rt_t));
        if (tbrt) { tbrt->app = app; tbrt->topbar = app->topbar_node; }

        /* Left: Clickable Unboxed Stonebreak Crest + Igni + Quiet Cyan version tag (Navigates Home) */
        ig_node_t brand_link = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_ROW, .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.35f, 0.22f), .min_w = ig_px(0.0f), .min_h = ig_rem(2.05f),
                        .cursor = IG_CURSOR_POINTER, .interactive = true,
            .hover_bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f,
            .role   = IG_A11Y_ROLE_LINK, .a11y_label = "Igni Home",
        });
        INTO(brand_link) {
            site_build_brand_emblem(ctx, 1.55f, false);
            ig_node_t bt = TEXT("Igni",
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .no_shrink = true, .non_selectable = true
            );
            ig_node_t vb = TEXT(IGNI_VERSION_TAG,
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true
            );
            if (tbrt) {
                tbrt->brand_text = bt;
                tbrt->ver_badge  = vb;
            }
        }
        ig_a11y_set_href(ctx, brand_link, "#/");
        ig_a11y_set_states(ctx, brand_link, IG_A11Y_STATE_FOCUSABLE, true);
        ig_node_on(ctx, brand_link, IG_EV_CLICK,         false, nav_on_home,        app);

        /* Center: Clean Quiet Rounded Tonal Pill Nav Menu */
        NAV_MENU(
            .items            = nav_items,
            .item_count       = SITE_NAV_COUNT,
            .active_sig       = app->route_sig,
            .collapse_rem     = 66.5f,
            .menu_label       = "Navigation menu",
            .show_active_pill = true
        );

        /* Right: Ultra-Minimal Translucent Glass Utility Pills (Zero 4-sided borders!) */
        ROW(.gap = rem(0.32f), .align_y = IG_CENTER) {
            ig_node_t sb = BUTTON(
                .icon = IG_ICON_SEARCH,
                .a11y_label = "Search docs, components and commands (Ctrl+K)",
                .variant = IG_BTN_SURFACE, .on_click = nav_on_search, .ud = app
            );
            site_style_topbar_pill(ctx, sb, 0.55f, 0.30f, 0.32f);
            INTO(sb) {
                ig_node_t shint = TEXT("Ctrl+K",
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .non_selectable = true, .no_shrink = true
                );
                if (tbrt) tbrt->search_hint = shint;
            }
            ig_tooltip_attach(app->tooltips, sb, "Open Command Palette (Ctrl+K)");

            app->theme_picker_anchor = ICON_BUTTON(
                .icon = IG_ICON_SPARKLES, .a11y_label = "Theme preset picker",
                .tooltip = "Switch among 4 built-in color palettes",
                .variant = IG_BTN_SURFACE, .on_click = nav_on_theme_picker_toggle, .ud = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD)
            );
            site_style_topbar_pill(ctx, app->theme_picker_anchor, 0.36f, 0.36f, 0.0f);
            if (tbrt) (void)ig_effect_create(ctx, site_topbar_wide_labels_effect, tbrt);
            ig_tooltip_attach(app->tooltips, app->theme_picker_anchor,
                               "Switch among 4 built-in color palettes");

            ig_node_t tb = ICON_BUTTON(
                .icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle Dark or Light theme",
                .tooltip = "Toggle Dark / Light theme", .variant = IG_BTN_SURFACE,
                .on_click = nav_on_theme_toggle, .ud = app
            );
            site_style_topbar_pill(ctx, tb, 0.36f, 0.36f, 0.0f);
            ig_tooltip_attach(app->tooltips, tb, "Switch between Dark and Light themes");

            ig_node_t zb = BUTTON(
                .label = "Aa", .a11y_label = "Cycle font scale 100% 125% 150%",
                .variant = IG_BTN_SURFACE, .on_click = nav_on_zoom_cycle, .ud = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD)
            );
            site_style_topbar_pill(ctx, zb, 0.45f, 0.30f, 0.0f);
            ig_tooltip_attach(app->tooltips, zb, "Cycle text scale (100% / 125% / 150%)");

            ig_node_t gh = BUTTON(
                .a11y_label   = "View Igni on GitHub",
                .href         = "https://github.com/stonebreak-labs/igni",
                .variant      = IG_BTN_SURFACE,
                .on_click     = nav_on_github,
                .ud           = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD)
            );
            site_style_topbar_pill(ctx, gh, 0.36f, 0.36f, 0.0f);
            INTO(gh) {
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
            ig_tooltip_attach(app->tooltips, gh, "Open stonebreak-labs/igni on GitHub");
        }
    }
    }
}

static SITE_NOINLINE void site_mount_theme_popover(ig_ctx_t *ctx, site_app_t *app) {
    VIEW(ctx) {
    /* ── Live Theme Preset Picker Popover (4 Curated Palettes, 0 Layout Passes!) ── */
    POPOVER(
        .open       = app->theme_popover_open,
        .anchor     = app->theme_picker_anchor,
        .side       = IG_SIDE_BOTTOM,
        .max_w      = rem(19.5f),
        .a11y_label = "Theme preset menu"
    ) {
        COL(.gap = rem(0.30f), .w = pct(100.0f)) {
            TEXT("THEME PRESETS", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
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

                ig_node_t pr_row = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .gap = ig_rem(0.55f), .pad = ig_pad_xy_rem(0.55f, 0.40f),
                                .w = ig_pct(100.0f), .min_h = ig_rem(2.50f),
                    .radius_rem = 0.35f,
                    .role   = IG_A11Y_ROLE_MENUITEM, .a11y_label = pr_name,
                });
                INTO(pr_row) {
                    ROW(.gap = rem(0.55f), .align_y = IG_CENTER) {
                        /* Single-source-of-truth preview swatch derived from ig_theme_init_preset() */
                        ig_node_t sw = ig_build_box(ctx, &(const ig_box_t){
                            .w = ig_rem(1.45f), .h = ig_rem(1.45f),
                                        .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .border_tok = IG_TOK_BORDER_STRONG, .border_w = 1.0f,
                                        .radius_rem = 0.28f,
                        });
                        ig_node_set_bg_color(ctx, sw, pth.bg_card);
                        INTO(sw) {
                            ig_node_t dot = ig_build_box(ctx, &(const ig_box_t){
                                .w = ig_rem(0.65f), .h = ig_rem(0.65f),
                                .radius_rem = 0.35f,
                            });
                            ig_node_set_bg_color(ctx, dot, pth.accent);
                        }

                        COL(.gap = rem(0.05f)) {
                            TEXT(pr_name, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS);
                            TEXT(k_pr_descs[p], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS);
                        }
                    }
                    app->theme_preset_checks[p] = ICON(IG_ICON_CHECK,
                        .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG
                    );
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
    }
}

static void site_app_mount_into(ig_ctx_t *ctx, ig_win_t win, ig_node_t mount_root, site_app_t *app) {
#ifndef __wasm__
    site_native_master_ensure_();
#endif
    char saved_init_route[128];
    snprintf(saved_init_route, sizeof(saved_init_route), "%s", app->initial_route);
    memset(app, 0, sizeof(*app));
    snprintf(app->initial_route, sizeof(app->initial_route), "%s", saved_init_route);
    app->ctx               = ctx;
    app->win               = win;
    app->app_scope         = ig_scope_current(ctx);
    app->studio_compile_fn     = site_studio_compile_and_mount;
    app->studio_detach_fn      = site_studio_detach_target;

    /* Ephemeral Workbench A/B Review deck (native Workbench only; zero bytes in browser WASM) */
    /* Initialize core navigation & Home signals (non-Home routes initialize lazily on first visit!) */
    app->route_sig          = ig_sig_i32(ctx, (int32_t)SITE_ROUTE_HOME);
    app->comp_idx_sig       = ig_sig_i32(ctx, 0);
    app->ex_idx_sig         = ig_sig_i32(ctx, 0);
    app->doc_idx_sig        = ig_sig_i32(ctx, 0);
    app->zoom_idx_sig       = ig_sig_i32(ctx, 0);
    app->comp_sidebar_sig   = ig_sig_bool(ctx, true);
    app->docs_sidebar_sig   = ig_sig_bool(ctx, true);
    app->theme_popover_open = ig_sig_bool(ctx, false);
    app->bg_shader          = site_stonebreak_bg_register(ctx);
    app->bg_anim_sig        = ig_sig_bool(ctx, false); /* 0% idle CPU/GPU at rest; stationary Stonebreak ambient lighting */
    app->bg_sim_sec         = SITE_STONEBREAK_BG_INIT_SEC;
    (void)ig_effect_create(ctx, site_bg_tier_guard_effect, app);

    /* Home Inline "Try Pure C11 Live" Playground */
    app->home_play_doc       = ig_doc_create(ctx, k_home_play_default_src);
    app->home_play_status    = ig_sig_str(ctx, "Ready");
    app->home_play_tone      = ig_sig_i32(ctx, (int32_t)IG_TONE_ACCENT);
    app->home_play_telemetry = ig_sig_str(ctx, "WCAG 2.2 AA");
    app->home_play_has_err   = ig_sig_bool(ctx, false);
    app->home_play_diag      = ig_sig_str(ctx, "");

    ig_on_cleanup(ctx, site_app_cleanup_docs, app);

    const char *init_route = "/";
    if (app->initial_route[0]) {
        init_route = app->initial_route;
    }
#ifdef __wasm__
    else {
        const char *h = ig_wasm_initial_hash();
        if (h && h[0]) init_route = h;
    }
#endif

#ifdef __wasm__
#define SN_P(p) , p
#define SR_W(ch, sym) ch, sym,
#else
#define SN_P(p)
#define SR_W(ch, sym)
#endif
    static const struct { const char *label; ig_icon_t icon; ig_ev_fn fn;
#ifdef __wasm__
        const char *pref;
#endif
    } k_nav_defs[SITE_NAV_COUNT] = {
        { "Home",       IG_ICON_WINDOW,   nav_on_home       SN_P("/")           },
        { "Manifesto",  IG_ICON_INFO,     nav_on_manifesto  SN_P("/manifesto")  },
        { "Components", IG_ICON_LAYERS,   nav_on_components SN_P("/components") },
        { "Docs",       IG_ICON_FILE,     nav_on_docs       SN_P("/docs")       },
        { "Benchmarks", IG_ICON_ZAP,      nav_on_benchmarks SN_P("/benchmarks") },
        { "Studio",     IG_ICON_TERMINAL, nav_on_studio     SN_P("/studio")     },
        { "Examples",   IG_ICON_SPARKLES, nav_on_examples   SN_P("/examples")   },
    };
    ig_nav_item_t nav_items[SITE_NAV_COUNT];
    memset(nav_items, 0, sizeof(nav_items));
    for (uint32_t i = 0u; i < SITE_NAV_COUNT; i++) {
        nav_items[i].label = k_nav_defs[i].label; nav_items[i].icon = k_nav_defs[i].icon;
        nav_items[i].on_select = k_nav_defs[i].fn; nav_items[i].ud = app;
#ifdef __wasm__
        nav_items[i].prefetch_path = k_nav_defs[i].pref;
#endif
    }
    static const struct {
        const char *pattern; const char *title; ig_mount_fn mount;
#ifdef __wasm__
        const char *chunk; const char *chunk_sym;
#endif
        bool keep_shell;
    } k_route_defs[] = {
        { "/",                 "Igni " IGNI_VERSION_TAG " — Native & WebAssembly UI in Plain C11", home_mount_section,                       SR_W(NULL,         NULL)                        false },
        { "/home",             "Igni " IGNI_VERSION_TAG " — Native & WebAssembly UI in Plain C11", home_mount_section,                       SR_W(NULL,         NULL)                        false },
        { "/manifesto",        "Manifesto — Igni " IGNI_VERSION_TAG,                               SITE_NATIVE_MOUNT(manifesto_mount_section),  SR_W("manifesto",  "ig_chunk_manifesto_mount")  false },
        { "/components",       "Component Wiki — Igni " IGNI_VERSION_TAG,                          SITE_NATIVE_MOUNT(components_mount_section), SR_W("components", "ig_chunk_components_mount") true  },
#ifdef __wasm__
        { "/components/shader-playground", "Shader Playground — Igni " IGNI_VERSION_TAG,           SITE_NATIVE_MOUNT(components_mount_section), SR_W("shader_pg",  "ig_chunk_shader_pg_mount")  true  },
        { "/components/ai-chat",           "AI & Agent Components — Igni " IGNI_VERSION_TAG,       SITE_NATIVE_MOUNT(components_mount_section), SR_W("ai_chat",    "ig_chunk_ai_chat_mount")    true  },
        { "/components/lists-collections", "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/vgrid",             "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/list-item",         "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/inline-edit",       "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/canvas-2d",         "Canvas2D Painter & Pan/Zoom Viewport — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/canvas",            "Canvas2D Painter & Pan/Zoom Viewport — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/prose",             "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/arc-text",          "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/arctext",           "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/typography",        "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp", "ig_chunk_v5_comp_mount") true },
        { "/components/forms-pickers",     "Forms & Pickers — Igni " IGNI_VERSION_TAG,             SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp",    "ig_chunk_v5_comp_mount")    true  },
        { "/components/forms",             "Forms & Pickers — Igni " IGNI_VERSION_TAG,             SITE_NATIVE_MOUNT(components_mount_section), SR_W("v5_comp",    "ig_chunk_v5_comp_mount")    true  },
#endif
        { "/components/:slug", "Component Wiki — Igni " IGNI_VERSION_TAG,                          SITE_NATIVE_MOUNT(components_mount_section), SR_W("components", "ig_chunk_components_mount") true  },
#ifdef __wasm__
        { "/examples/music-player", "Music Player — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   SR_W("ex_music",   "ig_chunk_ex_music_mount")   true  },
        { "/examples/swampbox",     "Music Player — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   SR_W("ex_music",   "ig_chunk_ex_music_mount")   true  },
#endif
        { "/examples",         "Real App Examples — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   SR_W("examples",   "ig_chunk_examples_mount")   true  },
        { "/examples/:slug",   "Real App Examples — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   SR_W("examples",   "ig_chunk_examples_mount")   true  },
        { "/docs",             "Docs — Igni " IGNI_VERSION_TAG,                                    SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs",       "ig_chunk_docs_mount")       true  },
#ifdef __wasm__
        { "/docs/async-data",        "Async Data & Networking — Igni " IGNI_VERSION_TAG,           SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/platform-apis",     "GPU Images, Temporal & OS Plumbing — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/canvas-motion",     "2D Canvas, Custom Vectors & Motion — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/native-ux-craft",   "Crafting Tactile Native Interfaces — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/native_ux_craft",   "Crafting Tactile Native Interfaces — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/native-ux",         "Crafting Tactile Native Interfaces — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/ux-craft",          "Crafting Tactile Native Interfaces — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(docs_mount_section),      SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/custom-components", "Authoring Custom Components — Igni " IGNI_VERSION_TAG,       SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/custom_components", "Authoring Custom Components — Igni " IGNI_VERSION_TAG,       SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
        { "/docs/custom-component",  "Authoring Custom Components — Igni " IGNI_VERSION_TAG,       SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs_adv",   "ig_chunk_docs_adv_mount")   true  },
#endif
        { "/docs/:slug",       "Docs — Igni " IGNI_VERSION_TAG,                                    SITE_NATIVE_MOUNT(docs_mount_section),       SR_W("docs",       "ig_chunk_docs_mount")       true  },
        { "/benchmarks",       "Benchmarks — Igni " IGNI_VERSION_TAG,                              SITE_NATIVE_MOUNT(bench_mount_section),      SR_W("benchmarks", "ig_chunk_benchmarks_mount") false },
        { "/studio",           "Agentic Studio — Igni " IGNI_VERSION_TAG,                          SITE_NATIVE_MOUNT(studio_mount_section),     SR_W("studio",     "ig_chunk_studio_mount")     false },
#undef SN_P
#undef SR_W
    };
    enum { SITE_ROUTE_DEF_COUNT = (int)(sizeof(k_route_defs) / sizeof(k_route_defs[0])) };
    ig_route_t site_routes[SITE_ROUTE_DEF_COUNT];
    for (uint32_t i = 0u; i < (uint32_t)SITE_ROUTE_DEF_COUNT; i++) {
        site_routes[i] = (ig_route_t){
            k_route_defs[i].pattern, k_route_defs[i].title, k_route_defs[i].mount, app,
#ifdef __wasm__
            k_route_defs[i].chunk, k_route_defs[i].chunk_sym,
#else
            NULL, NULL,
#endif
            k_route_defs[i].keep_shell
        };
    }

    ig_node_t root = !ig_node_is_null(mount_root) ? mount_root : ig_win_root(ctx, win);
    MOUNT(ctx, root) {
        ig_provide(ctx, IG_CONTEXT_KEY("site_app"), app);
#ifndef __wasm__
        app->audit_window_fn = ig_audit_window;
#endif
        /* Lazy Per-Window Services (mounted inside `root` so they inherit any enclosing portal_root!) */
        app->cmenu     = ig_win_menu(ctx, win);
        app->tooltips  = ig_win_tooltips(ctx, win);
        app->toasts    = ig_win_toasts(ctx, win);
        app->palette   = ig_win_palette(ctx, win);
#if !defined(__wasm__) || defined(IG_WASM_MONOLITH)
        app->hints     = ig_win_hints(ctx, win);
        app->inspector = ig_win_inspector(ctx, win);
        app->find      = ig_win_find(ctx, win);
#else
        {
            ig_node_t wroot = ig_win_root(ctx, win);
            if (!ig_node_is_null(wroot)) {
                app->wasm_devtools_key_lid = ig_node_on(ctx, wroot, IG_EV_KEY_DOWN, true,
                                                        site_wasm_devtools_key_cap, app);
            }
        }
#endif

        site_register_palette_cmds(app);

        ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.55f);

        BOX(
            .dir = IG_DIR_COL, .fill = true,
            .bg_tok = IG_TOK_NONE,
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Flagship Site"
        ) {
            /* ── Whole-Page Stonebreak Atmospheric Ambient GPU Backdrop (0% idle CPU/GPU at rest!) ── */
            site_bg_frame_rt_t *bg_rt = (site_bg_frame_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_bg_frame_rt_t));
            if (bg_rt) bg_rt->app = app;
            app->bg_canvas_node = SHADER_CANVAS(
                .shader      = app->bg_shader,
                .position    = IG_POS_ABSOLUTE,
                .inset_left  = px(0.0f),
                .inset_top   = px(0.0f),
                .w           = pct(100.0f),
                .h           = pct(100.0f),
                .z_index     = 0,
                .animate_sig = app->bg_anim_sig,
                .on_frame    = site_bg_on_frame,
                .on_frame_ud = bg_rt,
                .decorative  = true
            );
            {
                float bp[8];
                site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, site_bg_intensity_for_route(ctx, app), bp);
                ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
            }

            site_mount_topbar(ctx, app, nav_items);

            /* Single whisper-quiet 1px bottom hairline beneath the frosted header */
            BOX(
                .w = pct(100.0f), .h = px(1.0f), .no_shrink = true,
                .bg_tok = IG_TOK_BORDER_SUBTLE, .z_index = 20
            ) {}

            site_mount_theme_popover(ctx, app);

            /* ── Main Routed Content Viewport (First-Class IG_ROUTER + Lazy WASM Chunks) ── */
            BOX(
                .dir = IG_DIR_COL, .fill = true, .w = pct(100.0f), .h = grow(1.0f),
                .bg_tok = IG_TOK_NONE, .z_index = 2,
                .role   = IG_A11Y_ROLE_MAIN, .a11y_label = "Main Content"
            ) {
                ROUTER(
                    .routes       = site_routes,
                    .count        = (uint32_t)(sizeof(site_routes) / sizeof(site_routes[0])),
                    .mode         = IG_ROUTE_HASH,
                    .initial_path = init_route,
                    .fallback     = home_mount_section,
                    .fallback_ud  = app,
#ifdef __wasm__
                    .loading      = site_mount_chunk_loading,
                    .loading_ud   = app,
#endif
                    .on_change    = site_on_route_change,
                    .on_change_ud = app
                );
            }
        }
    }

    (void)ig_effect_create(ctx, nav_sync_active_effect, app);
}

static inline void site_app_mount(ig_ctx_t *ctx, ig_win_t win, site_app_t *app) {
    site_app_mount_into(ctx, win, ig_win_root(ctx, win), app);
}

#endif /* IGNI_FLAGSHIP_SITE_SCENE_H */
