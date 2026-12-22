#include <igniteui/igniteui.h>

typedef struct {
    iui_win_t      win;
    iui_sig_i32_t  count;
    iui_sig_f32_t  energy;
    iui_sig_bool_t turbo;
    iui_sig_str_t  status_txt;
    iui_sig_str_t  inc_label;
    iui_sig_str_t  mode_badge;
    iui_sig_i32_t  mode_tone;
} hello_state_t;

static void compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    iui_str_fmt(out, "Clicks: %d  |  Energy: %d%%  |  %s",
                (int)iui_get(ctx, s->count),
                (int)(iui_get(ctx, s->energy) * 100.0f),
                iui_get(ctx, s->turbo) ? "144Hz Springs" : "Calm");
}

static void compute_inc_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    iui_str_fmt(out, "Increment (%d)", (int)iui_get(ctx, s->count));
}

static void compute_mode_badge(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    iui_str_buf_set_cstr(out, iui_get(ctx, s->turbo) ? "Turbo Active" : "Calm Mode");
}

static int32_t compute_mode_tone(iui_ctx_t *ctx, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    return (int32_t)(iui_get(ctx, s->turbo) ? IUI_TONE_SUCCESS : IUI_TONE_MUTED);
}

static void do_increment(iui_ctx_t *ctx, hello_state_t *s) {
    iui_set(ctx, s->count, iui_get(ctx, s->count) + 1);
    iui_toast_push(iui_win_toasts(ctx, s->win), "Counter incremented!", IUI_TONE_SUCCESS, 1600u);
}

static void on_inc(iui_ev_t *ev, void *ud) {
    do_increment(ev->ctx, (hello_state_t *)ud);
}

static void on_theme(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void on_palette_cmd(iui_ctx_t *ctx, uint32_t cmd_id, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    if (cmd_id == 1u) {
        do_increment(ctx, s);
    } else if (cmd_id == 2u) {
        iui_theme_toggle(ctx);
    } else if (cmd_id == 3u) {
        iui_set(ctx, s->count, 0);
        iui_toast_push(iui_win_toasts(ctx, s->win), "Counter reset to 0", IUI_TONE_ACCENT, 1600u);
    }
}

static void mount_hello(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    /* Scope-owned state: zero-initialized & automatically freed on teardown! */
    hello_state_t *s = (hello_state_t *)iui_scope_alloc(ctx, sizeof(hello_state_t));
    if (!s) return;
    s->win        = win;
    s->count      = iui_tsig_i32(ctx, 1);
    s->energy     = iui_tsig_f32(ctx, 0.72f);
    s->turbo      = iui_tsig_bool(ctx, true);
    s->status_txt = iui_tmemo_str(ctx, compute_status, s);
    s->inc_label  = iui_tmemo_str(ctx, compute_inc_label, s);
    s->mode_badge = iui_tmemo_str(ctx, compute_mode_badge, s);
    s->mode_tone  = iui_tmemo_i32(ctx, compute_mode_tone, s);

    /* Lazy per-window services: zero manual lifecycle wiring */
    iui_palette_t *pal = iui_win_palette(ctx, win);
    iui_palette_add_cmd(pal, 1u, "Counter", "Increment Counter", "Click",  on_palette_cmd, s);
    iui_palette_add_cmd(pal, 2u, "Theme",   "Toggle Dark/Light", "Theme",  on_palette_cmd, s);
    iui_palette_add_cmd(pal, 3u, "Counter", "Reset Counter",     "Reset",  on_palette_cmd, s);
    (void)iui_win_inspector(ctx, win);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .pad = iui_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Hello App",
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "Ignite UI " IGNITE_UI_VERSION_TAG, .badge = "Pure C11",
                .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2, .backdrop_blur = 14.0f,
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true, .align_y = IUI_CENTER }) {
                    IUI_BADGE(&(iui_badge_t){ .label_sig = s->mode_badge.sig, .tone_sig = s->mode_tone.sig });
                    IUI_TEXT("Ctrl+K Palette", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                }
                IUI_TEXT_BIND(s->status_txt.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true, .selectable = true });
                IUI_SLIDER(&(iui_slider_t){ .label = "Energy", .value = s->energy.sig });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label = "Turbo Springs", .sublabel = "144Hz GPU transform animations", .checked = s->turbo.sig,
                });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label_sig = s->inc_label.sig, .a11y_label = "Increment", .icon = IUI_ICON_PLUS,
                        .variant = IUI_BTN_SOLID, .on_click = on_inc, .ud = s,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Toggle Theme", .icon = IUI_ICON_SUN_MOON,
                        .variant = IUI_BTN_SURFACE, .on_click = on_theme,
                    });
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    iui_app_desc_t desc = {
        .title     = "Ignite UI " IGNITE_UI_VERSION_TAG " — Hello App",
        .app_id    = "ignite-ui-hello",
        .default_w = 560.0f,
        .default_h = 460.0f,
        .on_mount  = mount_hello,
    };
    return iui_app_run(&desc, argc, argv);
}
