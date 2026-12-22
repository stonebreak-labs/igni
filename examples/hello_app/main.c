#include <igni/igni.h>

typedef struct {
    ig_win_t      win;
    ig_sig_i32_t  count;
    ig_sig_f32_t  energy;
    ig_sig_bool_t turbo;
    ig_sig_str_t  status_txt;
    ig_sig_str_t  inc_label;
    ig_sig_str_t  mode_badge;
    ig_sig_i32_t  mode_tone;
} hello_state_t;

static void compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    ig_str_fmt(out, "Clicks: %d  |  Energy: %d%%  |  %s",
                (int)ig_get(ctx, s->count),
                (int)(ig_get(ctx, s->energy) * 100.0f),
                ig_get(ctx, s->turbo) ? "144Hz Springs" : "Calm");
}

static void compute_inc_label(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    ig_str_fmt(out, "Increment (%d)", (int)ig_get(ctx, s->count));
}

static void compute_mode_badge(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    ig_str_buf_set_cstr(out, ig_get(ctx, s->turbo) ? "Turbo Active" : "Calm Mode");
}

static int32_t compute_mode_tone(ig_ctx_t *ctx, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    return (int32_t)(ig_get(ctx, s->turbo) ? IG_TONE_SUCCESS : IG_TONE_MUTED);
}

static void do_increment(ig_ctx_t *ctx, hello_state_t *s) {
    ig_set(ctx, s->count, ig_get(ctx, s->count) + 1);
    ig_toast_push(ig_win_toasts(ctx, s->win), "Counter incremented!", IG_TONE_SUCCESS, 1600u);
}

static void on_inc(ig_ev_t *ev, void *ud) {
    do_increment(ev->ctx, (hello_state_t *)ud);
}

static void on_theme(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void on_palette_cmd(ig_ctx_t *ctx, uint32_t cmd_id, void *ud) {
    hello_state_t *s = (hello_state_t *)ud;
    if (cmd_id == 1u) {
        do_increment(ctx, s);
    } else if (cmd_id == 2u) {
        ig_theme_toggle(ctx);
    } else if (cmd_id == 3u) {
        ig_set(ctx, s->count, 0);
        ig_toast_push(ig_win_toasts(ctx, s->win), "Counter reset to 0", IG_TONE_ACCENT, 1600u);
    }
}

static void mount_hello(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    /* Scope-owned state: zero-initialized & automatically freed on teardown! */
    hello_state_t *s = (hello_state_t *)ig_scope_alloc(ctx, sizeof(hello_state_t));
    if (!s) return;
    s->win        = win;
    s->count      = ig_tsig_i32(ctx, 1);
    s->energy     = ig_tsig_f32(ctx, 0.72f);
    s->turbo      = ig_tsig_bool(ctx, true);
    s->status_txt = ig_tmemo_str(ctx, compute_status, s);
    s->inc_label  = ig_tmemo_str(ctx, compute_inc_label, s);
    s->mode_badge = ig_tmemo_str(ctx, compute_mode_badge, s);
    s->mode_tone  = ig_tmemo_i32(ctx, compute_mode_tone, s);

    /* Lazy per-window services: zero manual lifecycle wiring */
    ig_palette_t *pal = ig_win_palette(ctx, win);
    ig_palette_add_cmd(pal, 1u, "Counter", "Increment Counter", "Click",  on_palette_cmd, s);
    ig_palette_add_cmd(pal, 2u, "Theme",   "Toggle Dark/Light", "Theme",  on_palette_cmd, s);
    ig_palette_add_cmd(pal, 3u, "Counter", "Reset Counter",     "Reset",  on_palette_cmd, s);
    (void)ig_win_inspector(ctx, win);

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .pad = ig_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Hello App",
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Igni " IGNI_VERSION_TAG, .badge = "Pure C11",
                .max_w = ig_rem(32.0f), .elev = IG_ELEV_2, .backdrop_blur = 14.0f,
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true, .align_y = IG_CENTER }) {
                    IG_BADGE(&(ig_badge_t){ .label_sig = s->mode_badge.sig, .tone_sig = s->mode_tone.sig });
                    IG_TEXT("Ctrl+K Palette", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
                }
                IG_TEXT_BIND(s->status_txt.sig, &(ig_text_t){ .role = IG_TYPE_H3, .wrap = true, .selectable = true });
                IG_SLIDER(&(ig_slider_t){ .label = "Energy", .value = s->energy.sig });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "Turbo Springs", .sublabel = "144Hz GPU transform animations", .checked = s->turbo.sig,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label_sig = s->inc_label.sig, .a11y_label = "Increment", .icon = IG_ICON_PLUS,
                        .variant = IG_BTN_SOLID, .on_click = on_inc, .ud = s,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Toggle Theme", .icon = IG_ICON_SUN_MOON,
                        .variant = IG_BTN_SURFACE, .on_click = on_theme,
                    });
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    ig_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — Hello App",
        .app_id    = "igni-hello",
        .default_w = 560.0f,
        .default_h = 460.0f,
        .on_mount  = mount_hello,
    };
    return ig_app_run(&desc, argc, argv);
}
