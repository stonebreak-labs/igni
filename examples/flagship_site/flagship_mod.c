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

static void flagship_mod_mount(ig_ctx_t *ctx, ig_node_t root, void *st_raw) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s) return;
    ig_win_t win = ig_node_window(ctx, root);
    snprintf(s->app.initial_route, sizeof(s->app.initial_route), "%s",
             s->saved_route[0] ? s->saved_route : "#/");
    site_app_mount_into(ctx, win, root, &s->app);
    (void)ig_effect_create(ctx, flagship_mod_route_effect, s);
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
