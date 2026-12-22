#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>

/*
 * Hot-reloadable Ignite UI Workbench Demo Module (.so).
 * Edit and recompile into build/demo_mod.so while `igni workbench` is running:
 * clicks, slider value, and switch state survive every reload intact!
 */

typedef struct {
    int32_t  clicks;
    uint32_t reloads;
    float    level;
    bool     live_mode;

    iui_sig_t clicks_sig;
    iui_sig_t level_sig;
    iui_sig_t live_sig;
    iui_sig_t stats_txt;
} demo_state_t;

static void demo_init(iui_ctx_t *ctx, void *st_raw) {
    (void)ctx;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->clicks    = 0;
    s->reloads   = 0u;
    s->level     = 0.65f;
    s->live_mode = true;
}

static void demo_reload(iui_ctx_t *ctx, void *st_raw, uint32_t gen) {
    (void)ctx;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->reloads = gen;
}

static void demo_compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    demo_state_t *s = (demo_state_t *)ud;
    s->clicks    = iui_sig_get_i32(ctx, s->clicks_sig);
    s->level     = iui_sig_get_f32(ctx, s->level_sig);
    s->live_mode = iui_sig_get_bool(ctx, s->live_sig);
    iui_str_fmt(out, "Clicks: %d  |  Reloads: %u  |  Intensity: %d%%",
                (int)s->clicks, s->reloads, (int)(s->level * 100.0f));
}

static void demo_on_bump(iui_ev_t *ev, void *ud) {
    demo_state_t *s = (demo_state_t *)ud;
    iui_sig_set_i32(ev->ctx, s->clicks_sig, iui_sig_get_i32(ev->ctx, s->clicks_sig) + 1);
}

static void demo_mount(iui_ctx_t *ctx, iui_node_t root, void *st_raw) {
    demo_state_t *s = (demo_state_t *)st_raw;
    s->clicks_sig = iui_sig_i32(ctx, s->clicks);
    s->level_sig  = iui_sig_f32(ctx, s->level);
    s->live_sig   = iui_sig_bool(ctx, s->live_mode);
    s->stats_txt  = iui_memo_str(ctx, demo_compute_stats, s);

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.25f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Hot-Reload Demo Stage",
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "HOT-RELOAD SANDBOX", .badge = "State Preserved",
                .tone  = IUI_TONE_ACCENT, .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2,
            }) {
                IUI_TEXT_BIND(s->stats_txt, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true, .selectable = true });
                IUI_SLIDER(&(iui_slider_t){ .label = "Prototype Intensity", .value = s->level_sig });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label = "Hot Reload Active", .sublabel = "Keep state across .so reloads", .checked = s->live_sig,
                });
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Increment State", .icon = IUI_ICON_PLUS,
                    .variant = IUI_BTN_SOLID, .on_click = demo_on_bump, .ud = s,
                });
            }
        }
    }
}

static const iui_workbench_module_t k_demo_mod = {
    .abi_version = IGNITE_UI_WORKBENCH_ABI_VERSION,
    .state_size  = (uint32_t)sizeof(demo_state_t),
    .title       = "Ignite UI " IGNITE_UI_VERSION_TAG " Hot-Reload Demo",
    .on_init     = demo_init,
    .on_mount    = demo_mount,
    .on_reload   = demo_reload,
    .on_tick     = NULL,
};

IUI_WORKBENCH_EXPORT const iui_workbench_module_t *iui_workbench_entry(void) {
    return &k_demo_mod;
}
