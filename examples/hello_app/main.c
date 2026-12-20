#include <igniteui/igniteui.h>
#include <stdio.h>

typedef struct {
    int   count;
    float energy;
    bool  turbo;
} hello_state_t;

static void on_init(iui_app_t *app) {
    iui_palette_add_cmd(&app->palette, 1, "Action", "Increment counter", "+", false);
    iui_palette_add_cmd(&app->palette, 2, "Theme",  "Toggle Dark / Light", "T", false);
    iui_palette_add_cmd(&app->palette, 3, "Tools",  "Toggle Element Inspector", "Ctrl+Shift+I", false);
}

static void on_palette(iui_app_t *app, uint32_t cmd) {
    hello_state_t *st = (hello_state_t *)app->desc.user_data;
    if (cmd == 1) { st->count++; iui_app_toast(app, "Counter incremented", 1400.0); }
    else if (cmd == 2) { iui_app_set_dark(app, !app->theme.is_dark); }
    else if (cmd == 3) { app->ui.inspector.enabled = !app->ui.inspector.enabled; }
}

static void on_frame(iui_app_t *app, iui_ctx_t *ctx, float w, float h) {
    hello_state_t *st = (hello_state_t *)app->desc.user_data;
    const iui_tokens_t *tok = ctx->tok;
    const iui_theme_t *th = ctx->theme;
    uint16_t pad = (uint16_t)tok->space_lg;
    float col_w = fminf(w - tok->space_lg * 2.0f, iui_rem(tok, 34.0f));

    CLAY(CLAY_ID("HelloRoot"), {
        .layout = {
            .sizing = { CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h) },
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
            .padding = { pad, pad, pad, pad },
            .childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER },
        },
        .backgroundColor = iui_clay_color(tok->surface_base),
    }) {
        IUI_CARD(ctx, CLAY_ID("HelloCard"), &(iui_card_opts_t){
            .variant = IUI_CARD_ELEVATED, .tone = IUI_TONE_ACCENT,
            .title = "IGNITE UI", .badge = "Pure C11 + SDF", .badge_tone = IUI_TONE_ACCENT,
            .fixed_w_only = true, .width_px = col_w,
        }) {
            Clay_String msg = iui_fmt(ctx->arena, "Clicks: %d  |  Energy: %d%%",
                                      st->count, (int)(st->energy * 100.0f));
            CLAY_TEXT(msg, CLAY_TEXT_CONFIG({
                .fontId = IUI_FONT_BOLD, .fontSize = th->fs_title,
                .textColor = iui_clay_color(tok->fg_primary),
            }));
            iui_slider_opts_t so = { .min = 0.0f, .max = 1.0f, .label = "Energy", .tone = IUI_TONE_ACCENT };
            iui_w_slider_h(ctx, CLAY_ID("HelloEnergy"), &st->energy, &so);
            iui_check_opts_t sw = { .sublabel = "144Hz spring physics enabled", .grow_x = true };
            iui_w_switch(ctx, CLAY_ID("HelloTurbo"), "Turbo Mode", &st->turbo, &sw);
            CLAY_AUTO_ID({
                .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0) },
                            .layoutDirection = CLAY_LEFT_TO_RIGHT, .childGap = (uint16_t)tok->space_sm },
            }) {
                if (iui_w_button(ctx, CLAY_ID("BtnInc"), NULL, iui_str("Increment"),
                                 IUI_BTN_SOLID, false, true, "Increment counter")) {
                    st->count++;
                    iui_app_toast(app, "Incremented!", 1200.0);
                }
                if (iui_w_button(ctx, CLAY_ID("BtnTheme"), NULL,
                                 iui_str(th->is_dark ? "Light" : "Dark"),
                                 IUI_BTN_SURFACE, false, false, "Toggle Dark / Light")) {
                    iui_app_set_dark(app, !th->is_dark);
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    hello_state_t st = { .count = 1, .energy = 0.72f, .turbo = true };
    iui_app_desc_t desc = {
        .title = "Ignite UI — Hello App",
        .app_id = "ignite-ui-hello",
        .width = 560, .height = 420,
        .user_data = &st,
        .on_init = on_init,
        .on_frame = on_frame,
        .on_palette_cmd = on_palette,
    };
    return iui_app_run(&desc, argc, argv);
}
