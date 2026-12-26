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

static void site_style_topbar_pill(ig_ctx_t *ctx, ig_node_t n, float pad_x, float pad_y, float gap_x) {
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
    } else if (id == 224u) {
        ig_find_open(app->find);
    }
}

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
    if (!ig_timer_is_null(app->ex_swamp_timer)) {
        ig_timer_cancel(app->ctx, app->ex_swamp_timer);
        app->ex_swamp_timer = IG_TIMER_NULL;
    }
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

static void site_register_palette_cmds(site_app_t *app) {
    /* Clear any prior commands on hot-reload before indexing routes, examples, components, docs & theme presets */
    ig_palette_clear_cmds(app->palette);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_HOME,       "Navigate", "Home — Overview",            "#/",           site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_MANIFESTO,  "Navigate", "Engineering Manifesto",      "#/manifesto",  site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_COMPONENTS, "Navigate", "Component Wiki (" IG_BENCH_COMPONENT_COUNT_STR ")", "#/components", site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_DOCS,       "Navigate", "Documentation Wiki",         "#/docs",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_BENCHMARKS, "Navigate", "Live Benchmarks & Stress",   "#/benchmarks", site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_STUDIO,     "Navigate", "Agentic UI Studio",          "#/studio",     site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_EXAMPLES,   "Navigate", "Real App Examples (2)",      "#/examples",   site_on_palette_cmd, app);
    for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 400u + i, "Examples", k_site_ex_meta[i].short_label, k_site_ex_meta[i].slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 300u + i, "Components", k_site_comp_meta[i].title, k_site_comp_meta[i].slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        ig_palette_add_cmd(app->palette, 100u + i, "Docs", k_site_doc_meta[i].title, k_site_doc_meta[i].slug, site_on_palette_cmd, app);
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
    ig_palette_add_cmd(app->palette, 224u, "Search",   "Find in Page",                  "Ctrl+F",       site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 222u, "Links",    "Open GitHub Repository",               "GitHub",         site_on_palette_cmd, app);
    ig_palette_add_cmd(app->palette, 223u, "Links",    "Open Stonebreak Labs (stonebreak.dev)", "stonebreak.dev", site_on_palette_cmd, app);
}

static void site_mount_topbar(ig_ctx_t *ctx, site_app_t *app, const ig_nav_item_t *nav_items) {
    ig_ctx_t *_ig_ctx = ctx;
    /* ── Ultra-Clean Frosted Translucent Header (1:1 Stonebreak Core Stitch) ── */
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = ig_rem(0.22f),
                    .pad = ig_pad_xy_rem(0.42f, 0.36f),
                    .w = ig_pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .elev = IG_ELEV_0, .backdrop_blur = 20.0f,
                    .glass_crystal = false, .z_index = 20 },
        .role   = IG_A11Y_ROLE_BANNER, .a11y_label = "Primary Navigation",
    }) {
        app->topbar_node = ig_builder_parent(ctx);
        site_topbar_lbl_rt_t *tbrt = (site_topbar_lbl_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(site_topbar_lbl_rt_t));
        if (tbrt) { tbrt->app = app; tbrt->topbar = app->topbar_node; }

        /* Left: Clickable Unboxed Stonebreak Crest + Igni + Quiet Cyan version tag (Navigates Home) */
        ig_node_t brand_link = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                        .pad = ig_pad_xy_rem(0.35f, 0.22f), .min_w = ig_px(0.0f), .min_h = ig_rem(2.05f),
                        .cursor = IG_CURSOR_POINTER },
            .style  = { .radius_rem = 0.40f },
            .role   = IG_A11Y_ROLE_LINK, .a11y_label = "Igni Home",
        });
        IG_INTO(brand_link) {
            site_build_brand_emblem(ctx, 1.55f, false);
            ig_node_t bt = IG_TEXT("Igni", &(ig_text_t){
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .no_shrink = true, .non_selectable = true,
            });
            ig_node_t vb = IG_TEXT(IGNI_VERSION_TAG, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true,
            });
            if (tbrt) {
                tbrt->brand_text = bt;
                tbrt->ver_badge  = vb;
            }
        }
        ig_a11y_set_href(ctx, brand_link, "#/");
        ig_a11y_set_states(ctx, brand_link, IG_A11Y_STATE_FOCUSABLE, true);
        ig_node_on(ctx, brand_link, IG_EV_CLICK,         false, nav_on_home,        app);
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
            site_style_topbar_pill(ctx, sb, 0.55f, 0.30f, 0.32f);
            IG_INTO(sb) {
                ig_node_t shint = IG_TEXT("Ctrl+K", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .non_selectable = true, .no_shrink = true,
                });
                if (tbrt) tbrt->search_hint = shint;
            }
            ig_tooltip_attach(app->tooltips, sb, "Open Command Palette (Ctrl+K)");

            app->theme_picker_anchor = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SPARKLES, .a11y_label = "Theme preset picker",
                .tooltip = "Switch among 4 built-in color palettes",
                .variant = IG_BTN_SURFACE, .on_click = nav_on_theme_picker_toggle, .ud = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD),
            });
            site_style_topbar_pill(ctx, app->theme_picker_anchor, 0.36f, 0.36f, 0.0f);
            if (tbrt) (void)ig_effect_create(ctx, site_topbar_wide_labels_effect, tbrt);
            ig_tooltip_attach(app->tooltips, app->theme_picker_anchor,
                               "Switch among 4 built-in color palettes");

            ig_node_t tb = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle Dark or Light theme",
                .tooltip = "Toggle Dark / Light theme", .variant = IG_BTN_SURFACE,
                .on_click = nav_on_theme_toggle, .ud = app,
            });
            site_style_topbar_pill(ctx, tb, 0.36f, 0.36f, 0.0f);
            ig_tooltip_attach(app->tooltips, tb, "Switch between Dark and Light themes");

            ig_node_t zb = IG_BUTTON(&(ig_btn_t){
                .label = "Aa", .a11y_label = "Cycle font scale 100% 125% 150%",
                .variant = IG_BTN_SURFACE, .on_click = nav_on_zoom_cycle, .ud = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD),
            });
            site_style_topbar_pill(ctx, zb, 0.45f, 0.30f, 0.0f);
            ig_tooltip_attach(app->tooltips, zb, "Cycle text scale (100% / 125% / 150%)");

            ig_node_t gh = IG_BUTTON(&(ig_btn_t){
                .a11y_label   = "View Igni on GitHub",
                .href         = "https://github.com/stonebreak-labs/igni",
                .variant      = IG_BTN_SURFACE,
                .on_click     = nav_on_github,
                .ud           = app,
                .show_from_bp = IG_FROM_BP(IG_BP_MD),
            });
            site_style_topbar_pill(ctx, gh, 0.36f, 0.36f, 0.0f);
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
            ig_tooltip_attach(app->tooltips, gh, "Open stonebreak-labs/igni on GitHub");
        }
    }
}

static void site_mount_theme_popover(ig_ctx_t *ctx, site_app_t *app) {
    ig_ctx_t *_ig_ctx = ctx;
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
                            IG_TEXT(pr_name, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS });
                            IG_TEXT(k_pr_descs[p], &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS });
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
}

static void site_app_mount_into(ig_ctx_t *ctx, ig_win_t win, ig_node_t mount_root, site_app_t *app) {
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

    const ig_nav_item_t nav_items[SITE_NAV_COUNT] = {
        { .label = "Home",       .icon = IG_ICON_WINDOW,   .on_select = nav_on_home,       .ud = app, .prefetch_path = "/"           },
        { .label = "Manifesto",  .icon = IG_ICON_INFO,     .on_select = nav_on_manifesto,  .ud = app, .prefetch_path = "/manifesto"  },
        { .label = "Components", .icon = IG_ICON_LAYERS,   .on_select = nav_on_components, .ud = app, .prefetch_path = "/components" },
        { .label = "Docs",       .icon = IG_ICON_FILE,     .on_select = nav_on_docs,       .ud = app, .prefetch_path = "/docs"       },
        { .label = "Benchmarks", .icon = IG_ICON_ZAP,      .on_select = nav_on_benchmarks, .ud = app, .prefetch_path = "/benchmarks" },
        { .label = "Studio",     .icon = IG_ICON_TERMINAL, .on_select = nav_on_studio,     .ud = app, .prefetch_path = "/studio"     },
        { .label = "Examples",   .icon = IG_ICON_SPARKLES, .on_select = nav_on_examples,   .ud = app, .prefetch_path = "/examples"   },
    };

    const ig_route_t site_routes[] = {
        { "/",                 "Igni " IGNI_VERSION_TAG " — Native & WebAssembly UI in Plain C11", home_mount_section,                       app, NULL,         NULL,                        false },
        { "/home",             "Igni " IGNI_VERSION_TAG " — Native & WebAssembly UI in Plain C11", home_mount_section,                       app, NULL,         NULL,                        false },
        { "/manifesto",        "Manifesto — Igni " IGNI_VERSION_TAG,                               SITE_NATIVE_MOUNT(manifesto_mount_section),  app, "manifesto",  "ig_chunk_manifesto_mount",  false },
        { "/components",                   "Component Wiki — Igni " IGNI_VERSION_TAG,     SITE_NATIVE_MOUNT(components_mount_section), app, "components", "ig_chunk_components_mount", true  },
        { "/components/shader-playground", "Shader Playground — Igni " IGNI_VERSION_TAG,  SITE_NATIVE_MOUNT(components_mount_section), app, "shader_pg",  "ig_chunk_shader_pg_mount",  true  },
        { "/components/ai-chat",           "AI & Agent Components — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "ai_chat", "ig_chunk_ai_chat_mount",    true  },
        { "/components/lists-collections", "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/vgrid",             "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/list-item",         "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/inline-edit",       "List Items, Inline Edit & 2D Virtual Grid — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/canvas-2d",         "Canvas2D Painter & Pan/Zoom Viewport — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/canvas",            "Canvas2D Painter & Pan/Zoom Viewport — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/prose",             "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/arc-text",          "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/arctext",           "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/typography",        "Prose, Arched Text & Editorial Typography — Igni " IGNI_VERSION_TAG, SITE_NATIVE_MOUNT(components_mount_section), app, "v5_comp", "ig_chunk_v5_comp_mount", true },
        { "/components/:slug",             "Component Wiki — Igni " IGNI_VERSION_TAG,     SITE_NATIVE_MOUNT(components_mount_section), app, "components", "ig_chunk_components_mount", true  },
        { "/examples",         "Real App Examples — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   app, "examples",   "ig_chunk_examples_mount",   true  },
        { "/examples/:slug",   "Real App Examples — Igni " IGNI_VERSION_TAG,                       SITE_NATIVE_MOUNT(examples_mount_section),   app, "examples",   "ig_chunk_examples_mount",   true  },
        { "/docs",             "Docs — Igni " IGNI_VERSION_TAG,                                    SITE_NATIVE_MOUNT(docs_mount_section),       app, "docs",       "ig_chunk_docs_mount",       true  },
        { "/docs/:slug",       "Docs — Igni " IGNI_VERSION_TAG,                                    SITE_NATIVE_MOUNT(docs_mount_section),       app, "docs",       "ig_chunk_docs_mount",       true  },
        { "/benchmarks",       "Benchmarks — Igni " IGNI_VERSION_TAG,                              SITE_NATIVE_MOUNT(bench_mount_section),      app, "benchmarks", "ig_chunk_benchmarks_mount", false },
        { "/studio",           "Agentic Studio — Igni " IGNI_VERSION_TAG,                          SITE_NATIVE_MOUNT(studio_mount_section),     app, "studio",     "ig_chunk_studio_mount",     false },
    };

    ig_node_t root = !ig_node_is_null(mount_root) ? mount_root : ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        /* Lazy Per-Window Services (mounted inside `root` so they inherit any enclosing portal_root!) */
        app->cmenu     = ig_win_menu(ctx, win);
        app->tooltips  = ig_win_tooltips(ctx, win);
        app->toasts    = ig_win_toasts(ctx, win);
        app->palette   = ig_win_palette(ctx, win);
        app->hints     = ig_win_hints(ctx, win);
        app->inspector = ig_win_inspector(ctx, win);
        app->find      = ig_win_find(ctx, win);

        site_register_palette_cmds(app);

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
                site_stonebreak_bg_pack_params(ctx, app->bg_sim_sec, site_bg_intensity_for_route(ctx, app), bp);
                ig_shader_canvas_set_params(ctx, app->bg_canvas_node, bp, 8u);
            }

            site_mount_topbar(ctx, app, nav_items);

            /* Single whisper-quiet 1px bottom hairline beneath the frosted header */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .z_index = 20 },
            }) {}

            site_mount_theme_popover(ctx, app);

            /* ── Main Routed Content Viewport (First-Class IG_ROUTER + Lazy WASM Chunks) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
                .style  = { .bg_tok = IG_TOK_NONE, .z_index = 2 },
                .role   = IG_A11Y_ROLE_MAIN, .a11y_label = "Main Content",
            }) {
                IG_ROUTER(&(ig_router_t){
                    .routes       = site_routes,
                    .count        = (uint32_t)(sizeof(site_routes) / sizeof(site_routes[0])),
                    .mode         = IG_ROUTE_HASH,
                    .initial_path = init_route,
                    .fallback     = home_mount_section,
                    .fallback_ud  = app,
                    .loading      = site_mount_chunk_loading,
                    .loading_ud   = app,
                    .on_change    = site_on_route_change,
                    .on_change_ud = app,
                });
            }
        }
    }

    (void)ig_effect_create(ctx, nav_sync_active_effect, app);
}

static inline void site_app_mount(ig_ctx_t *ctx, ig_win_t win, site_app_t *app) {
    site_app_mount_into(ctx, win, ig_win_root(ctx, win), app);
}

#endif /* IGNI_FLAGSHIP_SITE_SCENE_H */
