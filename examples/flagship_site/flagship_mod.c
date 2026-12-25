/*
 * Igni — Hot-Reloadable Flagship Website Workbench Module (.so)
 *
 * Run live with human + agent collaboration:
 *   ./bin/igni workbench --module build/flagship_site_mod.so \
 *       --watch examples/flagship_site/site_view_home.h \
 *       --build-cmd "make flagship-mod" \
 *       --ctl-sock /tmp/igni-live.sock --size 1440x900
 *
 * Preserves the active route across every sub-second .so hot-reload!
 */
#define _POSIX_C_SOURCE 200809L
#define IG_WORKBENCH_MODULE 1

#include "site_scene.h"
#include <igni/core/ig_workbench.h>

typedef struct {
    site_app_t   app;
    char         saved_route[128];
    uint32_t     reloads;
    ig_sig_i32_t clarity_ab_sig;
} flagship_mod_state_t;

static void flagship_mod_init(ig_ctx_t *ctx, void *st_raw) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    memset(s, 0, sizeof(*s));
    snprintf(s->saved_route, sizeof(s->saved_route), "#/");
}

static void flagship_mod_save_route(flagship_mod_state_t *s, ig_ctx_t *ctx) {
    if (!s || !ctx) return;
    const char *p = ig_router_path(ctx);
    if (p && p[0]) {
        snprintf(s->saved_route, sizeof(s->saved_route), "#%s", p);
    }
}

static void flagship_mod_reload(ig_ctx_t *ctx, void *st_raw, uint32_t gen) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s) return;
    s->reloads = gen;
}

static void flagship_mod_route_effect(ig_ctx_t *ctx, void *ud) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)ud;
    if (!s) return;
    (void)ig_sig_get_i32(ctx, s->app.route_sig);
    (void)ig_sig_get_i32(ctx, s->app.comp_idx_sig);
    (void)ig_sig_get_i32(ctx, s->app.ex_idx_sig);
    (void)ig_sig_get_i32(ctx, s->app.doc_idx_sig);
    flagship_mod_save_route(s, ctx);
}

static void flagship_mod_clarity_effect(ig_ctx_t *ctx, void *ud) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)ud;
    if (!s || ig_sig_is_null(s->clarity_ab_sig.sig)) return;
    int32_t opt = ig_get(ctx, s->clarity_ab_sig);
    if (opt < 0 || opt > 2) opt = 0;
    ig_theme_set_text_clarity(ctx, (ig_text_clarity_t)opt);
    if (!ig_sig_is_null(s->app.cw_clarity_mode) && ig_sig_is_alive(ctx, s->app.cw_clarity_mode)) {
        IG_UNTRACK(ctx) {
            ig_sig_set_i32(ctx, s->app.cw_clarity_mode, opt);
        }
    }
}

static void flagship_mod_mount(ig_ctx_t *ctx, ig_node_t root, void *st_raw) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s) return;
    static const char *const k_clarity_opts[3] = {
        "Balanced Desktop & OLED (Default)",
        "Crisp Stem Grid-Fit",
        "Soft Editorial (v0.4.1)",
    };
    static const char *const k_clarity_notes[3] = {
        "DPI-aware 1.0x/1.25x integer-snapped stem grid-fit + smooth 4-phase at HiDPI (0 LSB chroma).",
        "Integer-snapped horizontal & vertical stem grid-fit + high-acuity CIE L* curve.",
        "Unhinted-X 4-phase FT_LOAD_TARGET_LIGHT + v0.4.1 editorial CIE L* curve.",
    };
    s->clarity_ab_sig = ig_ab_register(ctx, &(ig_ab_spec_t){
        .id           = "text_clarity",
        .title        = "Desktop & OLED Text Clarity (1.0x / 1.25x)",
        .description  = "Compare stem alignment & CIE L* coverage calibration live across routes, zoom, and themes.",
        .options      = k_clarity_opts,
        .option_notes = k_clarity_notes,
        .option_count = 3u,
        .default_idx  = 0,
    });
    ig_win_t win = ig_node_window(ctx, root);
    snprintf(s->app.initial_route, sizeof(s->app.initial_route), "%s",
             s->saved_route[0] ? s->saved_route : "#/");
    site_app_mount_into(ctx, win, root, &s->app);
    (void)ig_effect_create(ctx, flagship_mod_route_effect, s);
    (void)ig_effect_create(ctx, flagship_mod_clarity_effect, s);
}

static void flagship_mod_on_route(ig_ctx_t *ctx, const char *hash, void *st_raw) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s || !hash) return;
    snprintf(s->saved_route, sizeof(s->saved_route), "%s", hash);
    site_apply_hash(&s->app, hash);
}

static const ig_workbench_module_t k_flagship_mod = {
    .abi_version = IGNI_WORKBENCH_ABI_VERSION,
    .state_size  = (uint32_t)sizeof(flagship_mod_state_t),
    .title       = "Igni " IGNI_VERSION_TAG " Flagship Site",
    .on_init     = flagship_mod_init,
    .on_mount    = flagship_mod_mount,
    .on_reload   = flagship_mod_reload,
    .on_tick     = site_app_tick,
    .on_route    = flagship_mod_on_route,
};

IG_WORKBENCH_EXPORT const ig_workbench_module_t *ig_workbench_entry(void) {
    return &k_flagship_mod;
}
