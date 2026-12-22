#include <igni/igni.h>
#include <igni/core/ig_workbench.h>

/*
 * Hot-reloadable Igni Workbench Demo Module (.so).
 * Edit and recompile into build/demo_mod.so while `igni workbench` is running:
 * clicks, slider value, and switch state survive every reload intact!
 */

typedef struct {
    int32_t  clicks;
    uint32_t reloads;
    float    level;
    bool     live_mode;

    ig_sig_t clicks_sig;
    ig_sig_t level_sig;
    ig_sig_t live_sig;
    ig_sig_t stats_txt;
} demo_state_t;

static void demo_init(ig_ctx_t *ctx, void *st_raw) {
    (void)ctx;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->clicks    = 0;
    s->reloads   = 0u;
    s->level     = 0.65f;
    s->live_mode = true;
}

static void demo_reload(ig_ctx_t *ctx, void *st_raw, uint32_t gen) {
    (void)ctx;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->reloads = gen;
}

static void demo_compute_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    demo_state_t *s = (demo_state_t *)ud;
    s->clicks    = ig_sig_get_i32(ctx, s->clicks_sig);
    s->level     = ig_sig_get_f32(ctx, s->level_sig);
    s->live_mode = ig_sig_get_bool(ctx, s->live_sig);
    ig_str_fmt(out, "Clicks: %d  |  Reloads: %u  |  Intensity: %d%%",
                (int)s->clicks, s->reloads, (int)(s->level * 100.0f));
}

static void demo_on_bump(ig_ev_t *ev, void *ud) {
    demo_state_t *s = (demo_state_t *)ud;
    ig_sig_set_i32(ev->ctx, s->clicks_sig, ig_sig_get_i32(ev->ctx, s->clicks_sig) + 1);
}

static void demo_mount(ig_ctx_t *ctx, ig_node_t root, void *st_raw) {
    demo_state_t *s = (demo_state_t *)st_raw;
    s->clicks_sig = ig_sig_i32(ctx, s->clicks);
    s->level_sig  = ig_sig_f32(ctx, s->level);
    s->live_sig   = ig_sig_bool(ctx, s->live_mode);
    s->stats_txt  = ig_memo_str(ctx, demo_compute_stats, s);

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER, .pad = ig_pad_rem(1.25f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hot-Reload Demo Stage",
        }) {
            IG_CARD(&(ig_card_t){
                .title = "HOT-RELOAD SANDBOX", .badge = "State Preserved",
                .tone  = IG_TONE_ACCENT, .max_w = ig_rem(32.0f), .elev = IG_ELEV_2,
            }) {
                IG_TEXT_BIND(s->stats_txt, &(ig_text_t){ .role = IG_TYPE_H3, .wrap = true, .selectable = true });
                IG_SLIDER(&(ig_slider_t){ .label = "Prototype Intensity", .value = s->level_sig });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "Hot Reload Active", .sublabel = "Keep state across .so reloads", .checked = s->live_sig,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Increment State", .icon = IG_ICON_PLUS,
                    .variant = IG_BTN_SOLID, .on_click = demo_on_bump, .ud = s,
                });
            }
        }
    }
}

static const ig_workbench_module_t k_demo_mod = {
    .abi_version = IGNI_WORKBENCH_ABI_VERSION,
    .state_size  = (uint32_t)sizeof(demo_state_t),
    .title       = "Igni " IGNI_VERSION_TAG " Hot-Reload Demo",
    .on_init     = demo_init,
    .on_mount    = demo_mount,
    .on_reload   = demo_reload,
    .on_tick     = NULL,
};

IG_WORKBENCH_EXPORT const ig_workbench_module_t *ig_workbench_entry(void) {
    return &k_demo_mod;
}
