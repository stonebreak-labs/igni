#include <igniteui/igniteui.h>
#include <igniteui/core/iui_workbench.h>

#include <stdio.h>

/*
 * Hot-reloadable Ignite UI Workbench Demo Module (.so).
 * Edit and recompile into build/demo_mod.so while ignite-ui-workbench is running:
 * clicks, slider value, and switch state survive every reload intact!
 */

typedef struct {
    int      clicks;
    uint32_t reloads;
    float    level;
    bool     live_mode;
} demo_state_t;

static void demo_init(iui_app_t *app, void *st_raw) {
    (void)app;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->clicks = 0;
    s->reloads = 0;
    s->level = 0.65f;
    s->live_mode = true;
}

static void demo_reload(iui_app_t *app, void *st_raw, uint32_t gen) {
    (void)app;
    demo_state_t *s = (demo_state_t *)st_raw;
    s->reloads = gen;
}

static void demo_frame(iui_app_t *app, iui_ctx_t *ctx, void *st_raw, float w, float h) {
    demo_state_t *s = (demo_state_t *)st_raw;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    uint16_t pad = (uint16_t)tok->space_lg;
    float col_w = fminf(w - tok->space_lg * 2.0f, iui_rem(tok, 34.0f));

    CLAY(CLAY_ID("WbDemoRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { pad, pad, pad, pad },
            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(tok->surface_base),
    }) {
        IUI_CARD(ctx, CLAY_ID("WbDemoCard"), &(iui_card_opts_t){
            .variant = IUI_CARD_ELEVATED, .tone = IUI_TONE_ACCENT,
            .title = "HOT-RELOAD SANDBOX", .badge = "State Preserved", .badge_tone = IUI_TONE_SUCCESS,
            .fixed_w_only = true, .width_px = col_w,
        }) {
            Clay_String stats = iui_fmt(ctx->arena, "Clicks: %d  |  Reloads: %u", s->clicks, s->reloads);
            CLAY_TEXT(stats, CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_BOLD, .fontSize = th->fs_title,
                .textColor = iui_clay_color(tok->fg_primary),
            }));
            iui_slider_opts_t so = { .min = 0.0f, .max = 1.0f, .label = "Prototype Intensity", .tone = IUI_TONE_ACCENT };
            iui_w_slider_h(ctx, CLAY_ID("WbLevel"), &s->level, &so);
            iui_check_opts_t co = { .sublabel = "Keep state across .so reloads", .grow_x = true };
            iui_w_switch(ctx, CLAY_ID("WbLive"), "Hot Reload Active", &s->live_mode, &co);
            if (iui_w_button(ctx, CLAY_ID("WbBump"), NULL, iui_str("Increment State"),
                             IUI_BTN_SOLID, false, true, "Increment persisted state counter")) {
                s->clicks++;
                iui_app_toast(app, "State incremented (survives reload!)", 1200.0);
            }
        }
    }
}

static const iui_workbench_module_t k_demo_mod = {
    .abi_version = IGNITE_UI_ABI_VERSION,
    .state_size  = sizeof(demo_state_t),
    .title       = "Ignite UI Hot-Reload Demo",
    .on_init     = demo_init,
    .on_reload   = demo_reload,
    .on_frame    = demo_frame,
};

IUI_WORKBENCH_EXPORT const iui_workbench_module_t *iui_workbench_entry(void) {
    return &k_demo_mod;
}
