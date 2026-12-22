/*
 * Ignite UI — Hot-Reloadable Flagship Website Workbench Module (.so)
 *
 * Run live with human + agent collaboration:
 *   ./bin/igni workbench --module build/flagship_site_mod.so \
 *       --watch examples/flagship_site/site_view_home.h \
 *       --build-cmd "make flagship-mod" \
 *       --ctl-sock /tmp/ignite-live.sock --size 1440x900
 *
 * Preserves the active route across every sub-second .so hot-reload!
 */
#define _POSIX_C_SOURCE 200809L

#include "site_scene.h"
#include <igniteui/core/iui_workbench.h>

typedef struct {
    site_app_t app;
    char       saved_route[128];
    uint32_t   reloads;
} flagship_mod_state_t;

static void flagship_mod_init(iui_ctx_t *ctx, void *st_raw) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    memset(s, 0, sizeof(*s));
    snprintf(s->saved_route, sizeof(s->saved_route), "#/");
}

static void flagship_mod_save_route(flagship_mod_state_t *s, iui_ctx_t *ctx) {
    if (!s || !ctx) return;
    if (iui_sig_is_alive(ctx, s->app.route_sig)) {
        int32_t r = iui_sig_get_i32(ctx, s->app.route_sig);
        int32_t c = iui_sig_is_alive(ctx, s->app.comp_idx_sig) ? iui_sig_get_i32(ctx, s->app.comp_idx_sig) : 0;
        int32_t e = iui_sig_is_alive(ctx, s->app.ex_idx_sig)   ? iui_sig_get_i32(ctx, s->app.ex_idx_sig)   : 0;
        int32_t d = iui_sig_is_alive(ctx, s->app.doc_idx_sig)  ? iui_sig_get_i32(ctx, s->app.doc_idx_sig)  : 0;
        if (r == (int32_t)SITE_ROUTE_MANIFESTO) {
            snprintf(s->saved_route, sizeof(s->saved_route), "#/manifesto");
        } else if (r == (int32_t)SITE_ROUTE_COMPONENTS) {
            const site_comp_page_t *cp = site_get_comp_page((uint32_t)(c >= 0 ? c : 0));
            snprintf(s->saved_route, sizeof(s->saved_route), "#/components/%s", cp ? cp->slug : "buttons");
        } else if (r == (int32_t)SITE_ROUTE_EXAMPLES) {
            const site_ex_page_t *ep = site_get_ex_page((uint32_t)(e >= 0 ? e : 0));
            snprintf(s->saved_route, sizeof(s->saved_route), "#/examples/%s", ep ? ep->slug : "topology");
        } else if (r == (int32_t)SITE_ROUTE_DOCS) {
            const site_doc_page_t *dp = site_get_doc_page((uint32_t)(d >= 0 ? d : 0));
            snprintf(s->saved_route, sizeof(s->saved_route), "#/docs/%s", dp ? dp->slug : "quick-start");
        } else if (r == (int32_t)SITE_ROUTE_BENCHMARKS) {
            snprintf(s->saved_route, sizeof(s->saved_route), "#/benchmarks");
        } else if (r == (int32_t)SITE_ROUTE_STUDIO) {
            snprintf(s->saved_route, sizeof(s->saved_route), "#/studio");
        } else {
            snprintf(s->saved_route, sizeof(s->saved_route), "#/");
        }
    }
}

static void flagship_mod_reload(iui_ctx_t *ctx, void *st_raw, uint32_t gen) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s) return;
    s->reloads = gen;
}

static void flagship_mod_route_effect(iui_ctx_t *ctx, void *ud) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)ud;
    if (!s) return;
    (void)iui_sig_get_i32(ctx, s->app.route_sig);
    (void)iui_sig_get_i32(ctx, s->app.comp_idx_sig);
    (void)iui_sig_get_i32(ctx, s->app.ex_idx_sig);
    (void)iui_sig_get_i32(ctx, s->app.doc_idx_sig);
    flagship_mod_save_route(s, ctx);
}

static void flagship_mod_mount(iui_ctx_t *ctx, iui_node_t root, void *st_raw) {
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s) return;
    iui_win_t win = iui_node_window(ctx, root);
    snprintf(s->app.initial_route, sizeof(s->app.initial_route), "%s",
             s->saved_route[0] ? s->saved_route : "#/");
    site_app_mount_into(ctx, win, root, &s->app);
    (void)iui_effect_create(ctx, flagship_mod_route_effect, s);
}

static void flagship_mod_on_route(iui_ctx_t *ctx, const char *hash, void *st_raw) {
    (void)ctx;
    flagship_mod_state_t *s = (flagship_mod_state_t *)st_raw;
    if (!s || !hash) return;
    snprintf(s->saved_route, sizeof(s->saved_route), "%s", hash);
    site_apply_hash(&s->app, hash);
}

static const iui_workbench_module_t k_flagship_mod = {
    .abi_version = IGNITE_UI_WORKBENCH_ABI_VERSION,
    .state_size  = (uint32_t)sizeof(flagship_mod_state_t),
    .title       = "Ignite UI " IGNITE_UI_VERSION_TAG " Flagship Site",
    .on_init     = flagship_mod_init,
    .on_mount    = flagship_mod_mount,
    .on_reload   = flagship_mod_reload,
    .on_tick     = site_app_tick,
    .on_route    = flagship_mod_on_route,
};

IUI_WORKBENCH_EXPORT const iui_workbench_module_t *iui_workbench_entry(void) {
    return &k_flagship_mod;
}
