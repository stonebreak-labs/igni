#include <igniteui/igniteui.h>
#include <igniteui/backends/wayland/iui_wayland.h>

typedef struct {
    iui_sig_t        count;
    iui_sig_t        energy;
    iui_sig_t        turbo;
    iui_sig_t        status_txt;
    iui_toast_mgr_t *toasts;
} hello_state_t;

static void compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    iui_str_fmt(out, "Clicks: %d  |  Energy: %d%%  |  %s",
                (int)iui_sig_get_i32(ctx, s->count),
                (int)(iui_sig_get_f32(ctx, s->energy) * 100.0f),
                iui_sig_get_bool(ctx, s->turbo) ? "144Hz Springs" : "Calm");
}

static void on_inc(iui_ev_t *ev, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    iui_sig_set_i32(ev->ctx, s->count, iui_sig_get_i32(ev->ctx, s->count) + 1);
    iui_toast_push(s->toasts, "Counter incremented!", IUI_TONE_SUCCESS, 1600u);
}

static void on_theme(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void mount_hello(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    s->count      = iui_sig_i32(ctx, 1);
    s->energy     = iui_sig_f32(ctx, 0.72f);
    s->turbo      = iui_sig_bool(ctx, true);
    s->status_txt = iui_memo_str(ctx, compute_status, s);
    s->toasts     = iui_toast_mgr_create(ctx, win);
    (void)iui_inspector_create(ctx, win);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER, .pad = iui_pad_rem(1.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Hello App",
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "Ignite UI v1.0", .badge = "Pure C11 DOD",
                .max_w = iui_rem(32.0f), .elev = IUI_ELEV_2, .backdrop_blur = 14.0f,
            }) {
                IUI_TEXT_BIND(s->status_txt, &(iui_text_t){ .role = IUI_TYPE_H3, .wrap = true, .selectable = true });
                IUI_SLIDER(&(iui_slider_t){ .label = "Energy", .value = s->energy });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label = "Turbo Springs", .sublabel = "144Hz GPU transform animations", .checked = s->turbo,
                });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Increment", .icon = IUI_ICON_PLUS,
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
    hello_state_t st = { 0 };
    iui_wl_app_desc_t desc = {
        .title     = "Ignite UI v1.0 — Hello App",
        .app_id    = "ignite-ui-hello",
        .default_w = 560.0f,
        .default_h = 440.0f,
        .on_mount  = mount_hello,
        .ud        = &st,
    };
    return iui_wl_app_run(&desc, argc, argv);
}
