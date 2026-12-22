#ifndef IGNITE_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNITE_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_stonebreak_bg.h"
#include "site_stage_dots.h"
#include "site_studio_compiler.h"

/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

typedef struct {
    iui_node_t stage;
    iui_node_t vec_grid;
    iui_node_t vec_accent;
    iui_node_t vec_chroma;
    iui_node_t glass;
} home_glass_demo_rt_t;

static void home_glass_demo_sync(iui_ctx_t *ctx, void *ud) {
    home_glass_demo_rt_t *rt = (home_glass_demo_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt) return;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (iui_node_is_alive(ctx, rt->vec_grid)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        for (int s = 1; s <= 7; s++) {
            float x0 = (float)s * 45.0f;
            iui_path_move_to(&p, x0, 0.0f);
            iui_path_line_to(&p, x0, 180.0f);
        }
        iui_path_move_to(&p, 0.0f, 60.0f);  iui_path_line_to(&p, 360.0f, 60.0f);
        iui_path_move_to(&p, 0.0f, 120.0f); iui_path_line_to(&p, 360.0f, 120.0f);
        iui_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.10f : 0.08f), 1.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_grid, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, rt->vec_accent)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 84.0f, 76.0f, 48.0f);
        iui_path_rounded_rect(&p, 214.0f, 24.0f, 96.0f, 52.0f, 26.0f);
        iui_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            iui_rgba_a(th->accent, th->is_dark ? 0.72f : 0.42f),
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_accent, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, rt->vec_chroma)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        iui_path_circle(&p, 274.0f, 114.0f, 44.0f);
        iui_path_rounded_rect(&p, 48.0f, 118.0f, 116.0f, 22.0f, 11.0f);
        iui_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            iui_rgba_a(th->amber, th->is_dark ? 0.72f : 0.44f),
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_chroma, 360.0f, 180.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, rt->stage)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->stage);
        st.bg_kind         = IUI_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){
            iui_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.54f : 0.28f), 0.0f
        };
        st.grad_stops[1]   = (iui_grad_stop_t){
            iui_rgba_mix(th->bg_card, th->amber, th->is_dark ? 0.34f : 0.16f), 0.58f
        };
        st.grad_stops[2]   = (iui_grad_stop_t){
            iui_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.72f), 1.0f
        };
        iui_node_set_style(ctx, rt->stage, &st);
    }
    if (iui_node_is_alive(ctx, rt->glass)) {
        iui_style_t cs = *iui_node_get_style(ctx, rt->glass);
        cs.bg_kind          = IUI_BG_SOLID;
        cs.bg_tok           = IUI_TOK_NONE;
        cs.bg_color         = iui_rgba_a(tok->surface_card, th->is_dark ? 0.64f : 0.80f);
        cs.border_tok       = IUI_TOK_NONE;
        cs.border_w         = 0.0f;
        cs.elev             = IUI_ELEV_2;
        cs.inner_rim        = 0.16f;
        cs.backdrop_blur_px = 20.0f;
        iui_node_set_style(ctx, rt->glass, &cs);
    }
}

/* ── Inline "Try Pure C11 Live" Presets & Zero-Latency Native Previews (Option 4B) ── */

#define HOME_PLAY_PRESET_COUNT 3u

static const char k_home_play_default_src[] =
    "#include <igniteui/igniteui.h>\n"
    "typedef struct { iui_sig_t clicks, load; } demo_t;\n"
    "\n"
    "static void on_pulse(iui_ev_t *ev, void *ud) {\n"
    "  iui_sig_t c = ((demo_t *)ud)->clicks;\n"
    "  iui_sig_set_i32(ev->ctx, c, iui_sig_get_i32(ev->ctx, c) + 1);\n"
    "}\n"
    "static void fmt_cnt(iui_ctx_t *c, iui_str_buf_t *b, void *u) {\n"
    "  iui_str_fmt(b, \"%d\", iui_sig_get_i32(c, ((demo_t *)u)->clicks));\n"
    "}\n"
    "\n"
    "void on_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {\n"
    "  (void)win; (void)ud;\n"
    "  demo_t *s = iui_scope_calloc(ctx, 1, sizeof(*s));\n"
    "  s->clicks = iui_sig_i32(ctx, 0);\n"
    "  s->load   = iui_sig_f32(ctx, 0.64f);\n"
    "  IUI_MOUNT(ctx, root) {\n"
    "    IUI_SLIDER(&(iui_slider_t){ .label = \"Target Load\", .value = s->load });\n"
    "    IUI_ROW(&(iui_row_t){ .w = iui_pct(100), .align_x = IUI_SPACE_BETWEEN }) {\n"
    "      IUI_COL(&(iui_col_t){0}) {\n"
    "        IUI_TEXT(\"PULSE COUNTER\", &(iui_text_t){ .role = IUI_TYPE_SMALL });\n"
    "        IUI_TEXT_BIND(iui_memo_str(ctx, fmt_cnt, s), &(iui_text_t){\n"
    "          .role = IUI_TYPE_H1, .monospace = true, .fixed_box = true });\n"
    "      }\n"
    "      IUI_BUTTON(&(iui_btn_t){ .label = \"Pulse +1\", .icon = IUI_ICON_ZAP,\n"
    "        .variant = IUI_BTN_SOLID, .on_click = on_pulse, .ud = s });\n"
    "    }\n"
    "  }\n"
    "}";

static const char k_home_play_signal_src[] =
    "#include <igniteui/igniteui.h>\n"
    "typedef struct { iui_sig_t load; } sig_t;\n"
    "\n"
    "static void on_boost(iui_ev_t *ev, void *ud) {\n"
    "  sig_t *s = ud;\n"
    "  float v = iui_sig_get_f32(ev->ctx, s->load) + 0.10f;\n"
    "  iui_sig_set_f32(ev->ctx, s->load, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void on_reset(iui_ev_t *ev, void *ud) {\n"
    "  iui_sig_set_f32(ev->ctx, ((sig_t *)ud)->load, 0.40f);\n"
    "}\n"
    "static void fmt_st(iui_ctx_t *c, iui_str_buf_t *b, void *u) {\n"
    "  float v = iui_sig_get_f32(c, ((sig_t *)u)->load);\n"
    "  iui_str_fmt(b, v >= 0.85f ? \"Peak\" : v >= 0.65f ? \"High\" : \"Nominal\");\n"
    "}\n"
    "static int32_t calc_tone(iui_ctx_t *c, void *u) {\n"
    "  float v = iui_sig_get_f32(c, ((sig_t *)u)->load);\n"
    "  return v >= 0.85f ? IUI_TONE_DANGER\n"
    "       : (v >= 0.65f ? IUI_TONE_WARNING : IUI_TONE_SUCCESS);\n"
    "}\n"
    "\n"
    "void on_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {\n"
    "  (void)win; (void)ud;\n"
    "  sig_t *s = iui_scope_calloc(ctx, 1, sizeof(*s));\n"
    "  s->load = iui_sig_f32(ctx, 0.40f);\n"
    "  IUI_MOUNT(ctx, root) {\n"
    "    IUI_ROW(&(iui_row_t){ .w = iui_pct(100), .align_x = IUI_SPACE_BETWEEN }) {\n"
    "      IUI_TEXT(\"GPU Budget\", &(iui_text_t){ .role = IUI_TYPE_SMALL });\n"
    "      IUI_BADGE(&(iui_badge_t){ .label_sig = iui_memo_str(ctx, fmt_st, s),\n"
    "        .tone_sig = iui_memo_i32(ctx, calc_tone, s) });\n"
    "    }\n"
    "    IUI_PROGRESS_BAR(&(iui_progress_t){ .label = \"Frame Headroom\",\n"
    "      .value = s->load, .tone = IUI_TONE_ACCENT });\n"
    "    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {\n"
    "      IUI_BUTTON(&(iui_btn_t){ .label = \"Boost +10%\",\n"
    "        .variant = IUI_BTN_SOLID, .on_click = on_boost, .ud = s });\n"
    "      IUI_BUTTON(&(iui_btn_t){ .label = \"Reset 40%\",\n"
    "        .variant = IUI_BTN_SURFACE, .on_click = on_reset, .ud = s });\n"
    "    }\n"
    "  }\n"
    "}";

static const char k_home_play_grid_src[] =
    "#include <igniteui/igniteui.h>\n"
    "typedef struct { iui_sig_t hi; iui_node_t cards[4]; } grid_t;\n"
    "\n"
    "static void sync_cards(iui_ctx_t *ctx, void *ud) {\n"
    "  grid_t *s = ud;\n"
    "  bool on = iui_sig_get_bool(ctx, s->hi);\n"
    "  for (int i = 0; i < 4; i++) {\n"
    "    iui_color_tok_t t = (on && (i == 0 || i == 3))\n"
    "      ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;\n"
    "    iui_node_set_bg_tok(ctx, s->cards[i], t);\n"
    "  }\n"
    "}\n"
    "\n"
    "void on_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {\n"
    "  (void)win; (void)ud;\n"
    "  grid_t *s = iui_scope_calloc(ctx, 1, sizeof(*s));\n"
    "  s->hi = iui_sig_bool(ctx, true);\n"
    "  static const char *k[4] = { \"FPS\", \"VRAM\", \"CPU\", \"MSAA\" };\n"
    "  static const char *v[4] = { \"144 Hz\", \"0 MiB\", \"0%\", \"4x\" };\n"
    "  IUI_MOUNT(ctx, root) {\n"
    "    IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = \"Highlight Active\",\n"
    "      .checked = s->hi });\n"
    "    IUI_GRID(&(iui_grid_t){ .cols = \"1fr 1fr\", .gap = iui_rem(0.55f) }) {\n"
    "      for (int i = 0; i < 4; i++) {\n"
    "        IUI_BOX(&(iui_box_t){\n"
    "          .layout = { .pad = iui_pad_xy_rem(0.7f, 0.5f) },\n"
    "          .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,\n"
    "                      .radius_rem = 0.45f } }) {\n"
    "          s->cards[i] = iui_builder_parent(ctx);\n"
    "          IUI_TEXT(k[i], &(iui_text_t){ .role = IUI_TYPE_SMALL,\n"
    "            .monospace = true, .fg_tok = IUI_TOK_FG_SECONDARY });\n"
    "          IUI_TEXT(v[i], &(iui_text_t){ .role = IUI_TYPE_H3,\n"
    "            .monospace = true });\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  iui_effect_create(ctx, sync_cards, s);\n"
    "}";

typedef struct {
    site_app_t *app;
    iui_sig_t   preset_sig;
    iui_sig_t   wide_sig;
    iui_sig_t   code_open_sig;
    iui_sig_t   code_toggle_lbl_sig;
    iui_sig_t   active_file_sig;
    iui_sig_t   status_hint_sig;
    iui_sig_t   lp_str;
    iui_node_t  frame_box;
    iui_node_t  editor;
    iui_node_t  status_lbl;
    iui_node_t  code_toggle_btn;
    iui_node_t  tab_btns[HOME_PLAY_PRESET_COUNT];
    iui_node_t  tab_dots[HOME_PLAY_PRESET_COUNT];
    iui_node_t  tab_lbls[HOME_PLAY_PRESET_COUNT];
    int32_t     last_wide;
    uint64_t    ev_base;
    bool        pending_ev;
    bool        dragging;
    bool        suppress_change;
} home_play_rt_t;

typedef struct {
    home_play_rt_t *rt;
    int32_t         idx;
} home_play_tab_ud_t;

/* ── Preset 0 Native Preview: pulse_card.c ── */
typedef struct {
    iui_sig_t clicks, load;
} home_play_demo_t;

static void home_play_demo_on_pulse(iui_ev_t *ev, void *ud) {
    home_play_demo_t *s = (home_play_demo_t *)ud;
    int32_t n = iui_sig_get_i32(ev->ctx, s->clicks);
    iui_sig_set_i32(ev->ctx, s->clicks, n + 1);
}

static void home_play_demo_fmt_cnt(iui_ctx_t *ctx, iui_str_buf_t *b, void *ud) {
    home_play_demo_t *s = (home_play_demo_t *)ud;
    iui_str_fmt(b, "%d", (int)iui_sig_get_i32(ctx, s->clicks));
}

static void home_play_default_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_demo_t *s = (home_play_demo_t *)iui_scope_calloc(ctx, 1u, sizeof(home_play_demo_t));
    if (!s) return;
    s->clicks = iui_sig_i32(ctx, 0);
    s->load   = iui_sig_f32(ctx, 0.64f);
    IUI_MOUNT(ctx, root) {
        IUI_SLIDER(&(iui_slider_t){
            .label = "Target Load", .value = s->load, .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
        });
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {}
        IUI_ROW(&(iui_row_t){
            .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
            .gap = iui_rem(0.75f), .wrap = true, .w = iui_pct(100.0f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f) }) {
                IUI_TEXT("PULSE COUNTER", &(iui_text_t){
                    .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                });
                IUI_TEXT_BIND(iui_memo_str(ctx, home_play_demo_fmt_cnt, s), &(iui_text_t){
                    .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY,
                    .monospace = true, .fixed_box = true,
                });
            }
            IUI_BUTTON(&(iui_btn_t){
                .label = "Pulse +1", .icon = IUI_ICON_ZAP,
                .variant = IUI_BTN_SOLID, .on_click = home_play_demo_on_pulse, .ud = s,
            });
        }
    }
}

/* ── Preset 1 Native Preview: live_signal.c ── */
typedef struct {
    iui_sig_t load;
} home_play_sig_demo_t;

static const char *home_play_sig_label(float v) {
    return v >= 0.85f ? "Peak" : (v >= 0.65f ? "High" : "Nominal");
}

static void home_play_sig_on_boost(iui_ev_t *ev, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    float next = iui_sig_get_f32(ev->ctx, s->load) + 0.10f;
    if (next > 1.0f) next = 1.0f;
    iui_sig_set_f32(ev->ctx, s->load, next);
}

static void home_play_sig_on_reset(iui_ev_t *ev, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    iui_sig_set_f32(ev->ctx, s->load, 0.40f);
}

static void home_play_sig_fmt_st(iui_ctx_t *ctx, iui_str_buf_t *b, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    iui_str_fmt(b, "%s", home_play_sig_label(iui_sig_get_f32(ctx, s->load)));
}

static int32_t home_play_sig_calc_tone(iui_ctx_t *ctx, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    float v = iui_sig_get_f32(ctx, s->load);
    if (v >= 0.85f) return (int32_t)IUI_TONE_DANGER;
    return (int32_t)(v >= 0.65f ? IUI_TONE_WARNING : IUI_TONE_SUCCESS);
}

static void home_play_signal_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)iui_scope_calloc(ctx, 1u, sizeof(home_play_sig_demo_t));
    if (!s) return;
    s->load = iui_sig_f32(ctx, 0.40f);
    IUI_MOUNT(ctx, root) {
        IUI_ROW(&(iui_row_t){
            .w = iui_pct(100.0f), .wrap = true, .align_x = IUI_SPACE_BETWEEN, .gap = iui_rem(0.50f),
        }) {
            IUI_TEXT("GPU Budget", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
            });
            IUI_BADGE(&(iui_badge_t){
                .label_sig = iui_memo_str(ctx, home_play_sig_fmt_st, s),
                .tone_sig  = iui_memo_i32(ctx, home_play_sig_calc_tone, s),
            });
        }
        IUI_PROGRESS_BAR(&(iui_progress_t){
            .label = "Frame Headroom", .value = s->load, .tone = IUI_TONE_ACCENT,
        });
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .wrap = true }) {
            IUI_BUTTON(&(iui_btn_t){
                .label = "Boost +10%", .variant = IUI_BTN_SOLID,
                .on_click = home_play_sig_on_boost, .ud = s,
            });
            IUI_BUTTON(&(iui_btn_t){
                .label = "Reset 40%", .variant = IUI_BTN_SURFACE,
                .on_click = home_play_sig_on_reset, .ud = s,
            });
        }
    }
}

/* ── Preset 2 Native Preview: layout_grid.c ── */
typedef struct {
    iui_sig_t  hi;
    iui_node_t cards[4];
} home_play_grid_demo_t;

static void home_play_grid_sync(iui_ctx_t *ctx, void *ud) {
    home_play_grid_demo_t *s = (home_play_grid_demo_t *)ud;
    bool on = iui_sig_get_bool(ctx, s->hi);
    for (int i = 0; i < 4; i++) {
        if (!iui_node_is_alive(ctx, s->cards[i])) continue;
        iui_color_tok_t tok = (on && (i == 0 || i == 3))
            ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
        iui_node_set_bg_tok(ctx, s->cards[i], tok);
    }
}

static void home_play_grid_mount(iui_ctx_t *ctx, iui_win_t win, iui_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_grid_demo_t *s = (home_play_grid_demo_t *)iui_scope_calloc(ctx, 1u, sizeof(home_play_grid_demo_t));
    if (!s) return;
    s->hi = iui_sig_bool(ctx, true);
    static const char *const k_lbl[4] = { "FPS", "VRAM", "CPU", "MSAA" };
    static const char *const k_val[4] = { "144 Hz", "0 MiB", "0%", "4x" };
    IUI_MOUNT(ctx, root) {
        IUI_TOGGLE_SWITCH(&(iui_switch_t){
            .label = "Highlight Active", .checked = s->hi,
        });
        IUI_GRID(&(iui_grid_t){ .cols = "1fr 1fr", .gap = iui_rem(0.55f) }) {
            for (int i = 0; i < 4; i++) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .pad = iui_pad_xy_rem(0.70f, 0.50f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    s->cards[i] = iui_builder_parent(ctx);
                    IUI_TEXT(k_lbl[i], &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .monospace = true, .fg_tok = IUI_TOK_FG_SECONDARY,
                    });
                    IUI_TEXT(k_val[i], &(iui_text_t){
                        .role = IUI_TYPE_H3, .monospace = true, .fg_tok = IUI_TOK_FG_PRIMARY,
                    });
                }
            }
        }
    }
    (void)iui_effect_create(ctx, home_play_grid_sync, s);
}

typedef struct {
    const char          *filename;
    const char          *a11y_label;
    const char          *src;
    site_studio_mount_fn native_mount;
} home_play_preset_t;

static const home_play_preset_t k_home_play_presets[HOME_PLAY_PRESET_COUNT] = {
    { "pulse_card.c",  "Load pulse_card.c preset",  k_home_play_default_src, home_play_default_mount },
    { "live_signal.c", "Load live_signal.c preset", k_home_play_signal_src,  home_play_signal_mount  },
    { "layout_grid.c", "Load layout_grid.c preset", k_home_play_grid_src,    home_play_grid_mount    },
};

static const char k_home_play_default_hint[] =
    "Try the controls, or edit any line and click Compile & Run.";
static const char k_home_play_default_cue[] = "Ctrl+Enter to run";

static uint32_t home_play_doc_lines(const iui_ctx_t *ctx, iui_doc_t doc) {
    if (!ctx || !iui_doc_is_alive(ctx, doc)) return 0u;
    uint32_t n = iui_doc_line_count(ctx, doc);
    if (n > 1u) {
        uint32_t ls = 0u, le = 0u;
        if (iui_doc_line_range(ctx, doc, n - 1u, &ls, &le) && ls == le) {
            n--;
        }
    }
    return n;
}

static void home_play_sync_toggle_lbl(iui_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !rt->app || !iui_sig_is_alive(ctx, rt->code_toggle_lbl_sig)) return;
    bool open = iui_sig_is_alive(ctx, rt->code_open_sig)
              ? iui_sig_get_bool(ctx, rt->code_open_sig) : false;
    char buf[64];
    if (open) {
        snprintf(buf, sizeof(buf), "Hide C11 source \xE2\x96\xB4");
    } else {
        uint32_t lines = home_play_doc_lines(ctx, rt->app->home_play_doc);
        snprintf(buf, sizeof(buf), "View C11 source (%u %s) \xE2\x96\xBE",
                 (unsigned)lines, lines == 1u ? "line" : "lines");
    }
    iui_sig_set_str(ctx, rt->code_toggle_lbl_sig, buf);
    if (iui_node_is_alive(ctx, rt->code_toggle_btn)) {
        iui_a11y_set_states(ctx, rt->code_toggle_btn, IUI_A11Y_STATE_EXPANDED, open);
    }
}

static void home_play_toggle_code(iui_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !iui_sig_is_alive(ctx, rt->code_open_sig)) return;
    bool next = !iui_sig_get_bool(ctx, rt->code_open_sig);
    IUI_BATCH(ctx) {
        iui_sig_set_bool(ctx, rt->code_open_sig, next);
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_code_toggle_click(iui_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    home_play_toggle_code(ev->ctx, (home_play_rt_t *)ud);
}

static void home_play_on_code_toggle_key(iui_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        home_play_toggle_code(ev->ctx, (home_play_rt_t *)ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_play_on_doc_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)doc;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app || rt->suppress_change) return;
    site_app_t *app = rt->app;
    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->home_play_status, "Modified");
        iui_sig_set_i32(ctx, app->home_play_tone, (int32_t)IUI_TONE_WARNING);
        if (iui_sig_is_alive(ctx, rt->status_hint_sig)) {
            iui_sig_set_str(ctx, rt->status_hint_sig,
                            "Edits ready \xE2\x80\x94 click Compile & Run (or Ctrl+Enter) to hot-swap the live preview.");
        }
        if (iui_sig_is_alive(ctx, rt->lp_str)) {
            iui_sig_set_str(ctx, rt->lp_str, k_home_play_default_cue);
        }
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_compile_result(iui_ctx_t *ctx, site_app_t *app, bool ok,
                                        double compile_ms, uint32_t bin_bytes,
                                        uint32_t lint_warnings, const char *diag, void *ud) {
    (void)lint_warnings;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !app) return;

    bool has_rt = (rt != NULL && iui_sig_is_alive(ctx, rt->status_hint_sig));
    char status[96];
    char hint[144];
    char cue[48];

    if (ok) {
        (void)iui_layout_solve(ctx, app->win);
        app->home_layout_base = iui_layout_stats(ctx).layout_pass_count;

        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        (void)iui_audit_window(ctx, app->win, &rep);
        uint32_t preview_issues = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (site_studio_node_in_subtree(ctx, rep.issues[i].node, app->home_play_preview_root)) {
                preview_issues++;
            }
        }
        iui_audit_report_free(&rep);

        double kb = (double)bin_bytes / 1024.0;
        if (bin_bytes > 0u) {
            snprintf(status, sizeof(status), "\xE2\x9C\x93 %.0f ms \xC2\xB7 %.1f KB", compile_ms, kb);
        } else {
            snprintf(status, sizeof(status), "\xE2\x9C\x93 %.0f ms", compile_ms);
        }
        if (preview_issues == 0u) {
            snprintf(hint, sizeof(hint),
                     "Fresh C11 hot-swapped live on GPU \xE2\x80\x94 0 WCAG issues.");
            snprintf(cue, sizeof(cue), "WCAG 2.2 AA");
        } else {
            snprintf(hint, sizeof(hint),
                     "Fresh C11 hot-swapped live on GPU \xE2\x80\x94 %u WCAG %s.",
                     (unsigned)preview_issues, preview_issues == 1u ? "note" : "notes");
            snprintf(cue, sizeof(cue), "%u WCAG %s",
                     (unsigned)preview_issues, preview_issues == 1u ? "note" : "notes");
        }

        if (rt) {
            rt->pending_ev = false;
            rt->dragging   = false;
        }
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->home_play_status, status);
            iui_sig_set_i32(ctx, app->home_play_tone,
                            (int32_t)(preview_issues == 0u ? IUI_TONE_SUCCESS : IUI_TONE_WARNING));
            iui_sig_set_str(ctx, app->home_play_telemetry, cue);
            iui_sig_set_bool(ctx, app->home_play_has_err, false);
            iui_sig_set_str(ctx, app->home_play_diag, "");
            if (has_rt) {
                iui_sig_set_str(ctx, rt->status_hint_sig, hint);
                iui_sig_set_str(ctx, rt->lp_str, cue);
            }
        }
    } else {
        if (rt) {
            rt->pending_ev = false;
            rt->dragging   = false;
        }
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->home_play_status, "Build failed");
            iui_sig_set_i32(ctx, app->home_play_tone, (int32_t)IUI_TONE_DANGER);
            iui_sig_set_bool(ctx, app->home_play_has_err, true);
            iui_sig_set_str(ctx, app->home_play_diag,
                            (diag && diag[0]) ? diag : "Compilation failed.");
            if (has_rt) {
                iui_sig_set_str(ctx, rt->status_hint_sig,
                                "Build failed \xE2\x80\x94 fix the error shown in the preview pane and try again.");
                iui_sig_set_str(ctx, rt->lp_str, "Ctrl+Enter to retry");
            }
        }
    }
}

static void home_play_trigger_compile(iui_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (!iui_doc_is_alive(ctx, app->home_play_doc)) return;
    if (!iui_node_is_alive(ctx, app->home_play_preview_root)) return;

    iui_str_buf_t src;
    iui_str_buf_init(&src, iui_alloc_default());
    if (!iui_doc_get_text(ctx, app->home_play_doc, &src)) {
        iui_str_buf_free(&src);
        return;
    }

    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->home_play_status, "Compiling...");
        iui_sig_set_i32(ctx, app->home_play_tone, (int32_t)IUI_TONE_ACCENT);
        iui_sig_set_bool(ctx, app->home_play_has_err, false);
        if (iui_sig_is_alive(ctx, rt->status_hint_sig)) {
#ifdef __wasm__
            iui_sig_set_str(ctx, rt->status_hint_sig, "Compiling live to WebAssembly...");
#else
            iui_sig_set_str(ctx, rt->status_hint_sig, "Compiling C11 source natively...");
#endif
        }
    }

    site_studio_compile_and_mount(ctx, app, app->home_play_host_scope, app->home_play_preview_root,
                                  iui_str_buf_cstr(&src), src.len,
                                  home_play_on_compile_result, rt);
    iui_str_buf_free(&src);
}

static void home_play_on_compile_click(iui_ev_t *ev, void *ud) {
    home_play_trigger_compile(ev->ctx, (home_play_rt_t *)ud);
}

static void home_play_apply_preset(iui_ctx_t *ctx, home_play_rt_t *rt, int32_t idx) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (idx < 0 || (uint32_t)idx >= HOME_PLAY_PRESET_COUNT) idx = 0;
    const home_play_preset_t *pr = &k_home_play_presets[(uint32_t)idx];

    if (iui_doc_is_alive(ctx, app->home_play_doc)) {
        rt->suppress_change = true;
        iui_doc_set_text(ctx, app->home_play_doc, pr->src, strlen(pr->src));
        iui_doc_set_cursor(ctx, app->home_play_doc, 0u, false);
        rt->suppress_change = false;
    }
    if (iui_node_is_alive(ctx, app->home_play_editor_node)) {
        iui_node_set_scroll(ctx, app->home_play_editor_node, 0.0f, 0.0f);
    }
    rt->pending_ev = false;
    rt->dragging   = false;

    site_studio_mount_native_fn(ctx, app, app->home_play_host_scope,
                                app->home_play_preview_root, pr->native_mount);
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, rt->preset_sig, idx);
        iui_sig_set_str(ctx, rt->active_file_sig, pr->filename);
        iui_sig_set_str(ctx, app->home_play_status, "Live");
        iui_sig_set_i32(ctx, app->home_play_tone, (int32_t)IUI_TONE_ACCENT);
        iui_sig_set_str(ctx, app->home_play_telemetry, "WCAG 2.2 AA");
        iui_sig_set_bool(ctx, app->home_play_has_err, false);
        iui_sig_set_str(ctx, app->home_play_diag, "");
        iui_sig_set_str(ctx, rt->status_hint_sig, k_home_play_default_hint);
        iui_sig_set_str(ctx, rt->lp_str, k_home_play_default_cue);
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_tab_click(iui_ev_t *ev, void *ud) {
    home_play_tab_ud_t *tu = (home_play_tab_ud_t *)ud;
    if (!ev || !ev->ctx || !tu || !tu->rt) return;
    home_play_apply_preset(ev->ctx, tu->rt, tu->idx);
}

static void home_play_on_tab_key(iui_ev_t *ev, void *ud) {
    home_play_tab_ud_t *tu = (home_play_tab_ud_t *)ud;
    if (!ev || !ev->ctx || !tu || !tu->rt) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        home_play_apply_preset(ev->ctx, tu->rt, tu->idx);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IUI_KEY_LEFT || ev->key == IUI_KEY_RIGHT) {
        int32_t cur = iui_sig_get_i32(ev->ctx, tu->rt->preset_sig);
        int32_t next = (cur + (ev->key == IUI_KEY_RIGHT ? 1 : (int32_t)HOME_PLAY_PRESET_COUNT - 1))
                     % (int32_t)HOME_PLAY_PRESET_COUNT;
        home_play_apply_preset(ev->ctx, tu->rt, next);
        if (iui_node_is_alive(ev->ctx, tu->rt->tab_btns[next])) {
            iui_focus_set(ev->ctx, tu->rt->tab_btns[next]);
        }
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_play_on_reset(iui_ev_t *ev, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    int32_t idx = iui_sig_is_alive(ev->ctx, rt->preset_sig)
                ? iui_sig_get_i32(ev->ctx, rt->preset_sig) : 0;
    home_play_apply_preset(ev->ctx, rt, idx);
}

static void home_play_on_key_capture(iui_ev_t *ev, void *ud) {
    if ((ev->mods & IUI_MOD_CTRL) != 0u && ev->key == IUI_KEY_ENTER) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        home_play_trigger_compile(ev->ctx, (home_play_rt_t *)ud);
    }
}

static void home_play_mount_diag(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .max_w = iui_rem(26.0f),
                        .max_h = iui_rem(7.5f), .gap = iui_rem(0.45f),
                        .pad = iui_pad_xy_rem(0.65f, 0.45f), .align_y = IUI_STRETCH,
                        .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_px(3.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_DANGER_FG, .radius_rem = 0.15f },
            }) {}
            IUI_TEXT_BIND(app->home_play_diag, &(iui_text_t){
                .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_FG_PRIMARY,
                .monospace = true, .wrap = true, .selectable = true,
            });
        }
    }
}

static void home_status_dot_sync(iui_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    int32_t tone = iui_sig_get_i32(ctx, app->home_play_tone);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    iui_color_tok_t dot_tok = IUI_TOK_ACCENT;
    iui_color_tok_t fg_tok  = IUI_TOK_ACCENT_FG;
    if (tone == (int32_t)IUI_TONE_SUCCESS) {
        dot_tok = IUI_TOK_SUCCESS_FG;
        fg_tok  = IUI_TOK_SUCCESS_FG;
    } else if (tone == (int32_t)IUI_TONE_WARNING) {
        dot_tok = IUI_TOK_WARNING_FG;
        fg_tok  = IUI_TOK_WARNING_FG;
    } else if (tone == (int32_t)IUI_TONE_DANGER) {
        dot_tok = IUI_TOK_DANGER_FG;
        fg_tok  = IUI_TOK_DANGER_FG;
    }
    if (iui_node_is_alive(ctx, app->home_play_status_dot)) {
        iui_node_set_bg_tok(ctx, app->home_play_status_dot, dot_tok);
    }
    if (iui_node_is_alive(ctx, rt->status_lbl)) {
        iui_node_set_fg_tok(ctx, rt->status_lbl, fg_tok);
    }
}

static void home_play_tabs_sync(iui_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !iui_sig_is_alive(ctx, rt->preset_sig)) return;
    int32_t active = iui_sig_get_i32(ctx, rt->preset_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        bool sel = ((int32_t)i == active);
        if (iui_node_is_alive(ctx, rt->tab_btns[i])) {
            iui_style_t st = *iui_node_get_style(ctx, rt->tab_btns[i]);
            st.bg_kind = sel ? IUI_BG_SOLID : IUI_BG_NONE;
            st.bg_tok  = sel ? IUI_TOK_SURFACE_ELEVATED : IUI_TOK_NONE;
            iui_node_set_style(ctx, rt->tab_btns[i], &st);
            iui_a11y_set_states(ctx, rt->tab_btns[i], IUI_A11Y_STATE_SELECTED, sel);
        }
        if (iui_node_is_alive(ctx, rt->tab_dots[i])) {
            iui_display_t want = sel ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
            if (iui_node_get_layout(ctx, rt->tab_dots[i])->display != want) {
                iui_node_set_display(ctx, rt->tab_dots[i], want);
            }
        }
        if (iui_node_is_alive(ctx, rt->tab_lbls[i])) {
            iui_node_set_fg_tok(ctx, rt->tab_lbls[i],
                                sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY);
        }
    }
}

static void home_play_layout_sync(iui_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !iui_node_is_alive(ctx, rt->frame_box)) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float w_rem = iui_node_bp_width_rem(ctx, rt->frame_box);
    int32_t wide = (w_rem + 1e-3f >= 52.0f) ? 1 : 0;
    if (wide == rt->last_wide) return;
    rt->last_wide = wide;
    if (iui_sig_is_alive(ctx, rt->wide_sig)) {
        iui_sig_set_bool(ctx, rt->wide_sig, wide != 0);
    }
}

static void home_play_lp_set(iui_ctx_t *ctx, home_play_rt_t *rt, uint64_t delta) {
    if (!ctx || !rt) return;
    char cue[48];
    char hint[128];
    snprintf(cue, sizeof(cue), "%llu layout %s", (unsigned long long)delta,
             delta == 1u ? "pass" : "passes");
    if (delta == 0u) {
        snprintf(hint, sizeof(hint),
                 "Live signal updated in place \xE2\x80\x94 0 layout passes.");
    } else {
        snprintf(hint, sizeof(hint),
                 "Live signal updated (%llu layout %s).",
                 (unsigned long long)delta, delta == 1u ? "pass" : "passes");
    }
    IUI_BATCH(ctx) {
        if (iui_sig_is_alive(ctx, rt->lp_str)) {
            iui_sig_set_str(ctx, rt->lp_str, cue);
        }
        if (iui_sig_is_alive(ctx, rt->status_hint_sig)) {
            iui_sig_set_str(ctx, rt->status_hint_sig, hint);
        }
    }
}

static void home_play_lp_on_ev(iui_ev_t *ev, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->app) return;
    if (ev->type == IUI_EV_POINTER_DOWN) {
        rt->dragging = true;
    } else if (ev->type == IUI_EV_POINTER_UP) {
        rt->dragging = false;
    } else if (ev->type == IUI_EV_POINTER_MOVE && !rt->dragging) {
        return;
    }
    if (!iui_node_is_alive(ev->ctx, rt->app->home_play_preview_root)) return;
    if (iui_node_eq(ev->target, rt->app->home_play_preview_root)) return;
    uint8_t dm = iui_node_dirty_mask(ev->ctx, rt->app->home_play_preview_root);
    if ((dm & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) != 0u) {
        rt->ev_base    = iui_layout_stats(ev->ctx).layout_pass_count;
        rt->pending_ev = true;
    } else {
        rt->pending_ev = false;
        home_play_lp_set(ev->ctx, rt, 0u);
    }
}

static void home_play_lp_on_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->pending_ev) return;
    /* iui_node_on_layout fires right before iui_layout_solve increments layout_pass_count */
    uint64_t cur   = iui_layout_stats(ctx).layout_pass_count + 1u;
    uint64_t delta = (cur >= rt->ev_base) ? (cur - rt->ev_base) : 1u;
    rt->pending_ev = false;
    home_play_lp_set(ctx, rt, delta);
}

static void home_play_branch_cleanup(void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!rt || !rt->app || !rt->app->ctx) return;
    site_app_t *app = rt->app;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IUI_NODE_NULL;
    app->home_play_preview_root = IUI_NODE_NULL;
    app->home_play_status_dot   = IUI_NODE_NULL;
    app->home_play_host_scope   = IUI_SCOPE_NULL;
    rt->editor                  = IUI_NODE_NULL;
    rt->status_lbl              = IUI_NODE_NULL;
    rt->code_toggle_btn         = IUI_NODE_NULL;
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        rt->tab_btns[i] = IUI_NODE_NULL;
        rt->tab_dots[i] = IUI_NODE_NULL;
        rt->tab_lbls[i] = IUI_NODE_NULL;
    }
}

static void home_play_mount_tabs(iui_ctx_t *ctx, home_play_rt_t *rt) {
    int32_t cur = iui_sig_is_alive(ctx, rt->preset_sig) ? iui_sig_get_i32(ctx, rt->preset_sig) : 0;
    iui_ctx_t *_iui_ctx = ctx;
    IUI_BOX(&(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .gap = iui_rem(0.25f),
                    .align_y = IUI_CENTER, .wrap = true },
        .role   = IUI_A11Y_ROLE_TABLIST,
        .a11y_label = "Playground C11 source files",
    }) {
        for (uint32_t ti = 0u; ti < HOME_PLAY_PRESET_COUNT; ti++) {
            bool active = ((int32_t)ti == cur);
            iui_node_t tbtn = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .gap = iui_rem(0.42f), .pad = iui_pad_xy_rem(0.65f, 0.25f),
                            .min_h = iui_rem(2.05f), .cursor = IUI_CURSOR_POINTER,
                            .no_shrink = true },
                .style  = { .bg_tok = active ? IUI_TOK_SURFACE_ELEVATED : IUI_TOK_NONE,
                            .radius_rem = 0.35f },
                .role   = IUI_A11Y_ROLE_TAB,
                .a11y_label = k_home_play_presets[ti].a11y_label,
            });
            iui_a11y_set_states(ctx, tbtn, IUI_A11Y_STATE_FOCUSABLE, true);
            iui_a11y_set_states(ctx, tbtn, IUI_A11Y_STATE_SELECTED, active);
            IUI_INTO(tbtn) {
                iui_node_t tdot = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_rem(0.42f), .h = iui_rem(0.42f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.25f },
                });
                if (!active) iui_node_set_display(ctx, tdot, IUI_DISPLAY_NONE);
                iui_node_t tlbl = IUI_TEXT(k_home_play_presets[ti].filename, &(iui_text_t){
                    .role = IUI_TYPE_CODE_SM,
                    .fg_tok = active ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                    .monospace = true, .non_selectable = true,
                });
                rt->tab_btns[ti] = tbtn;
                rt->tab_dots[ti] = tdot;
                rt->tab_lbls[ti] = tlbl;
            }
            home_play_tab_ud_t *tu =
                (home_play_tab_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(home_play_tab_ud_t));
            if (tu) {
                tu->rt  = rt;
                tu->idx = (int32_t)ti;
                iui_node_on(ctx, tbtn, IUI_EV_CLICK,    false, home_play_on_tab_click, tu);
                iui_node_on(ctx, tbtn, IUI_EV_KEY_DOWN, false, home_play_on_tab_key,   tu);
            }
        }
    }
}

static void home_play_mount_actions(iui_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    iui_ctx_t *_iui_ctx = ctx;
    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .wrap = true }) {
        iui_node_t rst_btn = IUI_BUTTON(&(iui_btn_t){
            .label = "Reset",
            .a11y_label = "Reset Home C11 playground to default",
            .variant = IUI_BTN_GHOST,
            .on_click = home_play_on_reset, .ud = rt,
        });
        {
            iui_layout_in_t rli = *iui_node_get_layout(ctx, rst_btn);
            rli.pad   = iui_pad_xy_rem(0.50f, 0.20f);
            rli.min_h = iui_rem(2.05f);
            iui_node_set_layout(ctx, rst_btn, &rli);
            iui_node_t rlbl = iui_node_last_child(ctx, rst_btn);
            if (iui_node_is_alive(ctx, rlbl) && iui_node_kind(ctx, rlbl) == IUI_NODE_TEXT) {
                iui_node_set_text_style(ctx, rlbl, IUI_TYPE_SMALL, IUI_TOK_FG_SECONDARY,
                                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }

        /* Co-located Live / Modified / Compile-Speed Pill right next to Compile & Run */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                        .gap = iui_rem(0.35f), .pad = iui_pad_xy_rem(0.58f, 0.20f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_rem(0.38f), .h = iui_rem(0.38f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
            }) {
                app->home_play_status_dot = iui_builder_parent(ctx);
            }
            rt->status_lbl = IUI_TEXT_BIND(app->home_play_status, &(iui_text_t){
                .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_ACCENT_FG,
                .monospace = true, .no_shrink = true,
            });
        }

        iui_node_t cmp_btn = IUI_BUTTON(&(iui_btn_t){
            .label = "Compile & Run",
            .a11y_label = "Compile and run Home C11 playground (Ctrl+Enter)",
            .icon = IUI_ICON_PLAY,
            .variant = IUI_BTN_SOLID,
            .on_click = home_play_on_compile_click, .ud = rt,
        });
        {
            iui_layout_in_t cli = *iui_node_get_layout(ctx, cmp_btn);
            cli.pad   = iui_pad_xy_rem(0.60f, 0.20f);
            cli.min_h = iui_rem(2.05f);
            iui_node_set_layout(ctx, cmp_btn, &cli);
            iui_node_t clbl = iui_node_last_child(ctx, cmp_btn);
            if (iui_node_is_alive(ctx, clbl) && iui_node_kind(ctx, clbl) == IUI_NODE_TEXT) {
                iui_node_set_text_style(ctx, clbl, IUI_TYPE_SMALL, IUI_TOK_SURFACE_BASE,
                                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
}

static void home_play_mount_editor_pane(iui_ctx_t *ctx, home_play_rt_t *rt, float h_rem) {
    site_app_t *app = rt->app;
    iui_ctx_t *_iui_ctx = ctx;
    IUI_BOX(&(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
    }) {
        app->home_play_editor_node = IUI_CODE_EDITOR(&(iui_editor_t){
            .doc          = app->home_play_doc,
            .lang         = IUI_LANG_C11,
            .line_numbers = true,
            .compact      = true,
            .flush        = true,
            .wrap         = true,
            .w            = iui_pct(100.0f),
            .h            = iui_rem(h_rem),
            .on_change    = home_play_on_doc_change,
            .ud           = rt,
            .a11y_label   = "Home inline C11 playground editor",
        });
        rt->editor = app->home_play_editor_node;
    }
}

static void home_play_mount_preview_stage(iui_ctx_t *ctx, home_play_rt_t *rt, bool narrow) {
    site_app_t *app = rt->app;
    iui_ctx_t *_iui_ctx = ctx;
    IUI_BOX(&(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                    .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .pad = narrow ? iui_pad_xy_rem(0.95f, 1.05f) : iui_pad_xy_rem(1.35f, 1.25f),
                    .gap = iui_rem(0.75f), .clip_overflow = true },
        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
    }) {
        iui_shader_t dots_sh = site_stage_dots_register(ctx);
        if (!iui_shader_is_null(dots_sh)) {
            iui_node_t dots_cv = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
                .shader     = dots_sh,
                .w          = iui_pct(100.0f),
                .h          = iui_pct(100.0f),
                .a11y_label = "Preview stage dot grid",
            });
            iui_layout_in_t dli = *iui_node_get_layout(ctx, dots_cv);
            dli.pos     = IUI_POS_ABSOLUTE;
            dli.inset_x = iui_px(0.0f);
            dli.inset_y = iui_px(0.0f);
            iui_node_set_layout(ctx, dots_cv, &dli);
            iui_node_set_pointer_events(ctx, dots_cv, IUI_PE_NONE);
            iui_a11y_set_role(ctx, dots_cv, IUI_A11Y_ROLE_NONE);
        }

        app->home_play_preview_root = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                        .max_w = iui_rem(26.0f), .pad = iui_pad_rem(1.25f),
                        .gap = iui_rem(0.85f), .clip_overflow = true,
                        .portal_root = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD,
                        .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.75f,
                        .elev = IUI_ELEV_2, .inner_rim = 0.145f },
            .role   = IUI_A11Y_ROLE_REGION,
            .a11y_label = "Home live C11 preview",
        });
        iui_node_set_portal_root(ctx, app->home_play_preview_root, true);
        IUI_SHOW(app->home_play_has_err, home_play_mount_diag, NULL, app);
    }
}

static void home_play_finish_branch(iui_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    app->home_play_host_scope = iui_scope_current(ctx);
    if (!iui_node_is_null(app->home_play_preview_root)) {
        iui_node_on_layout(ctx, app->home_play_preview_root, home_play_lp_on_layout, rt);
        iui_node_on(ctx, app->home_play_preview_root, IUI_EV_POINTER_DOWN, false, home_play_lp_on_ev, rt);
        iui_node_on(ctx, app->home_play_preview_root, IUI_EV_POINTER_MOVE, false, home_play_lp_on_ev, rt);
        iui_node_on(ctx, app->home_play_preview_root, IUI_EV_POINTER_UP,   false, home_play_lp_on_ev, rt);
        iui_node_on(ctx, app->home_play_preview_root, IUI_EV_CLICK,        false, home_play_lp_on_ev, rt);
        iui_node_on(ctx, app->home_play_preview_root, IUI_EV_KEY_DOWN,     false, home_play_lp_on_ev, rt);
    }
    (void)iui_effect_create(ctx, home_play_tabs_sync, rt);
    (void)iui_effect_create(ctx, home_status_dot_sync, rt);

    int32_t idx = iui_sig_is_alive(ctx, rt->preset_sig) ? iui_sig_get_i32(ctx, rt->preset_sig) : 0;
    if (idx < 0 || (uint32_t)idx >= HOME_PLAY_PRESET_COUNT) idx = 0;
    site_studio_mount_native_fn(ctx, app, app->home_play_host_scope,
                                app->home_play_preview_root,
                                k_home_play_presets[(uint32_t)idx].native_mount);
}

static void home_play_mount_wide(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    iui_on_cleanup(ctx, home_play_branch_cleanup, rt);

    IUI_MOUNT(ctx, parent) {
        /* Unified Top Chrome Bar: File Tabs Left | Reset + Status Pill + Compile & Run Right */
        IUI_ROW(&(iui_row_t){
            .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
            .wrap = true, .gap = iui_rem(0.50f), .w = iui_pct(100.0f),
            .pad = iui_pad_xy_rem(0.90f, 0.50f),
        }) {
            home_play_mount_tabs(ctx, rt);
            home_play_mount_actions(ctx, rt);
        }

        /* 1px Top Hairline */
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {}

        /* Middle Split: 1.52fr 1fr with 1px BORDER_SUBTLE vertical hairline gap */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {
            IUI_GRID(&(iui_grid_t){
                .cols = "1.52fr 1fr",
                .gap  = iui_px(1.0f),
            }) {
                home_play_mount_editor_pane(ctx, rt, 35.5f);
                home_play_mount_preview_stage(ctx, rt, false);
            }
        }
    }

    home_play_finish_branch(ctx, rt);
}

static void home_play_mount_narrow(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    iui_on_cleanup(ctx, home_play_branch_cleanup, rt);
    bool open = iui_sig_is_alive(ctx, rt->code_open_sig)
              ? iui_sig_get_bool(ctx, rt->code_open_sig) : false;

    IUI_MOUNT(ctx, parent) {
        /* 1. Live Interactive Preview FIRST on small screens */
        home_play_mount_preview_stage(ctx, rt, true);

        /* 1px Hairline */
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {}

        /* 2. Full-Width Collapsible Source Toggle Bar */
        iui_node_t tgl = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .min_h = iui_rem(2.40f),
                        .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true,
                        .gap = iui_rem(0.45f), .pad = iui_pad_xy_rem(0.95f, 0.45f),
                        .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
            .role   = IUI_A11Y_ROLE_BUTTON,
            .a11y_label = "Toggle C11 source editor",
        });
        iui_a11y_set_states(ctx, tgl, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_a11y_set_states(ctx, tgl, IUI_A11Y_STATE_EXPANDED, open);
        rt->code_toggle_btn = tgl;
        IUI_INTO(tgl) {
            IUI_TEXT_BIND(rt->code_toggle_lbl_sig, &(iui_text_t){
                .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_ACCENT_FG,
                .monospace = true, .wrap = true, .non_selectable = true,
            });
            IUI_TEXT_BIND(rt->active_file_sig, &(iui_text_t){
                .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_FG_TERTIARY,
                .monospace = true, .non_selectable = true,
            });
        }
        iui_node_on(ctx, tgl, IUI_EV_CLICK,    false, home_play_on_code_toggle_click, rt);
        iui_node_on(ctx, tgl, IUI_EV_KEY_DOWN, false, home_play_on_code_toggle_key,   rt);

        /* 3. Collapsible Code Drawer (Tabs + Reset/Status/Compile & Run + Soft-Wrapped Editor) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
            .style  = { .visible_sig = rt->code_open_sig },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            }) {}

            IUI_ROW(&(iui_row_t){
                .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                .wrap = true, .gap = iui_rem(0.50f), .w = iui_pct(100.0f),
                .pad = iui_pad_xy_rem(0.90f, 0.50f),
            }) {
                home_play_mount_tabs(ctx, rt);
                home_play_mount_actions(ctx, rt);
            }

            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            }) {}

            home_play_mount_editor_pane(ctx, rt, 20.0f);
        }
    }

    home_play_sync_toggle_lbl(ctx, rt);
    home_play_finish_branch(ctx, rt);
}

static void home_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IUI_NODE_NULL;
    app->home_play_preview_root = IUI_NODE_NULL;
    app->home_play_status_dot   = IUI_NODE_NULL;
    app->home_play_host_scope   = IUI_SCOPE_NULL;
}

typedef struct {
    site_app_t *app;
    iui_node_t  hero_glass;
    iui_node_t  motion_btn;
} home_hero_rt_t;

static void home_bg_on_toggle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    bool cur = iui_sig_get_bool(ev->ctx, app->bg_anim_sig);
    iui_sig_set_bool(ev->ctx, app->bg_anim_sig, !cur);
}

static void home_hero_sync_effect(iui_ctx_t *ctx, void *ud) {
    home_hero_rt_t *rt = (home_hero_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool anim_on = iui_sig_get_bool(ctx, rt->app->bg_anim_sig);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    if (!tok) return;

    if (iui_node_is_alive(ctx, rt->hero_glass)) {
        iui_rgba_t base = th ? th->bg_card : tok->surface_card;
        iui_node_set_bg_color(ctx, rt->hero_glass,
                              iui_rgba_a(base, tok->is_dark ? 0.52f : 0.80f));
    }
    if (iui_node_is_alive(ctx, rt->motion_btn)) {
        bool running = anim_on && !iui_calm_motion(ctx);
        iui_a11y_set_label(ctx, rt->motion_btn,
                           running ? "Pause ambient backdrop drift" : "Enable gentle ambient backdrop drift");
        iui_node_t ic = iui_node_first_child(ctx, rt->motion_btn);
        if (iui_node_is_alive(ctx, ic) && iui_node_kind(ctx, ic) == IUI_NODE_ICON) {
            iui_node_set_icon(ctx, ic, running ? IUI_ICON_PAUSE : IUI_ICON_PLAY,
                              0.75f, IUI_TOK_FG_SECONDARY, iui_rgba(0, 0, 0, 0));
        }
    }
}

static void home_on_link_enter(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !iui_node_is_alive(ev->ctx, ev->current_target)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IUI_BG_SOLID;
    st.bg_tok  = IUI_TOK_SURFACE_ELEVATED;
    iui_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_link_leave(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !iui_node_is_alive(ev->ctx, ev->current_target)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IUI_BG_NONE;
    st.bg_tok  = IUI_TOK_NONE;
    iui_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_enter(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !iui_node_is_alive(ev->ctx, ev->current_target)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IUI_BG_SOLID;
    st.bg_tok  = IUI_TOK_SURFACE_TINTED;
    iui_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_leave(iui_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !iui_node_is_alive(ev->ctx, ev->current_target)) return;
    iui_style_t st = *iui_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IUI_BG_SOLID;
    st.bg_tok  = IUI_TOK_SURFACE_ELEVATED;
    iui_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_go_examples(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate_example((site_app_t *)ud, 0); }
static void home_on_go_studio(iui_ev_t *ev, void *ud)    { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }

static void home_on_open_stonebreak(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_sb_url[] = "https://stonebreak.dev";
    if (!iui_open_url(ev->ctx, k_sb_url)) {
        iui_clipboard_set(ev->ctx, k_sb_url, sizeof(k_sb_url) - 1u);
        if (app && app->toasts) {
            iui_toast_push(app->toasts, "Copied stonebreak.dev URL to clipboard", IUI_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_open_github(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_repo_url[] = "https://github.com/stonebreak-labs/ignite-ui";
    if (!iui_open_url(ev->ctx, k_repo_url)) {
        iui_clipboard_set(ev->ctx, k_repo_url, sizeof(k_repo_url) - 1u);
        if (app && app->toasts) {
            iui_toast_push(app->toasts, "Copied GitHub URL to clipboard", IUI_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_inspect_live(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    iui_inspector_t *insp = iui_win_inspector(ev->ctx, app->win);
    if (!insp) return;
    iui_inspector_toggle(insp);
}

typedef struct {
    site_app_t *app;
    int32_t     ex_idx;
} home_ex_link_ud_t;

static void home_on_open_ex(iui_ev_t *ev, void *ud) {
    (void)ev;
    home_ex_link_ud_t *lu = (home_ex_link_ud_t *)ud;
    if (!lu || !lu->app) return;
    site_navigate_example(lu->app, lu->ex_idx);
}

/* ── Clean, Spacious 3-Column Interactive Peer Comparison Table ── */

static void home_mount_peer_table(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = iui_sig_get_i32(ctx, app->home_peer_idx);
    if (peer < 0 || peer > 3) peer = 0;

    static const char *const k_peer_names[4] = { "GPUI (Rust)", "Qt 6 (C++)", "React (JS)", "SolidJS (JS)" };
    static const char *const k_rows_gpui[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IUI_BENCH_HELLO_LINUX_STR " native Linux hello (" IUI_BENCH_SITE_LINUX_STR " full site), " IUI_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "Rust native binary (~15-25+ MB stripped release binary)",

        "Codebase size",
        IUI_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IUI_BENCH_LOC_CORE_STR " lines — readable in a day)",
        "~120k+ lines of Rust inside Zed plus hundreds of Cargo crate dependencies",

        "How updates work",
        "Mount-once nodes with fine-grained signals; paint updates skip layout",
        "Entity observers and immediate-style element trees per frame",

        "Layout & styling",
        "Built-in Flexbox, Flex-Wrap, and CSS Grid sized in rem",
        "Taffy Flexbox and Grid with Tailwind-style builder chains",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and browser WebAssembly (WebGPU / WebGL2)",
        "macOS, Linux, and Windows native GPU backends",

        "Testing & accessibility",
        "Built-in layout overflow & " IUI_BENCH_AUDIT_RULE_COUNT_STR "-rule WCAG auditor plus 1 static igni CLI (" IUI_BENCH_TOOL_COUNT_STR " subcommands)",
        "Cargo test harness with platform accessibility bridges",

        "Where GPUI is ahead",
        IGNITE_UI_VERSION_TAG " is Linux + WASM only so far; macOS and Windows come next",
        "Ships on macOS and Windows today with Rust's type system and Zed battle-testing",
    };
    static const char *const k_rows_qt[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IUI_BENCH_HELLO_LINUX_STR " native Linux hello, " IUI_BENCH_HELLO_WASM_RAW_STR " browser WASM, no code generator",
        "C++ with moc preprocessor and QML JavaScript engine (25+ MB runtime)",

        "Codebase size",
        IUI_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IUI_BENCH_LOC_CORE_STR " lines — readable in a day)",
        "Millions of lines of C++ across qtbase, qtdeclarative, and platform plugins",

        "How updates work",
        "Fine-grained signals wired directly to leaf properties in flat arrays",
        "QObject signals/slots and QML property bindings on heap objects",

        "Layout & styling",
        "Owned Flexbox, Flex-Wrap, and CSS Grid with 4 WCAG-checked palettes",
        "QLayout and Qt Quick anchors, styling via QSS or custom QML themes",

        "Where it runs today",
        "Linux (Wayland + Vulkan) and browser WebAssembly from one .c file",
        "Desktop (Linux, macOS, Windows), mobile (iOS, Android), and embedded",

        "Testing & accessibility",
        "Runtime overflow, portal containment, inline-span contrast, and focus checks in core",
        "QTest, Squish, and mature OS screen-reader integrations",

        "Where Qt 6 is ahead",
        "Early " IGNITE_UI_VERSION_TAG " focused on lean desktop tools and small web builds",
        "Decades of widgets, mobile platforms, internationalization, and multimedia",
    };
    static const char *const k_rows_react[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11 compiling to " IUI_BENCH_HELLO_LINUX_STR " native Linux or " IUI_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "JavaScript / TypeScript running inside a browser or Electron (~150 MB)",

        "Codebase size",
        IUI_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IUI_BENCH_LOC_CORE_STR " lines — readable in a day)",
        "~300k+ lines of JS/Flow across React packages plus a multi-million-line browser/Electron runtime",

        "How updates work",
        "Components mount once; signals update only the changed leaf node",
        "Component functions re-run on state change and reconcile a Virtual DOM",

        "Layout & styling",
        "Owned Flexbox and CSS Grid in C with single-pass GPU shadows and blur",
        "Full browser CSS engine, DOM layout, and external CSS toolchains",

        "Where it runs today",
        "Native Linux Wayland + Vulkan and browser WebAssembly",
        "Every web browser, plus mobile via React Native and desktop via Electron",

        "Testing & accessibility",
        "Zero-browser, zero-Python igni CLI verifies viewports, fractional DPI, contrast, and roundtrips",
        "Playwright, Jest, and axe-core through Node and browser automation",

        "Where React is ahead",
        "Focused on native-speed apps and self-contained tools in C",
        "Massive ecosystem, server rendering, rich web APIs, and instant hiring pool",
    };
    static const char *const k_rows_solid[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IUI_BENCH_CORE_WASM_RAW_STR " core WASM (" IUI_BENCH_CORE_WASM_BR_STR " Brotli), compiles native & web",
        "JavaScript / TypeScript (~7 KB runtime) running on the browser DOM",

        "Codebase size",
        IUI_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IUI_BENCH_LOC_CORE_STR " lines — readable in a day)",
        "Small JS core (~15k lines), delegating layout, text, and GPU rendering to the browser engine",

        "How updates work",
        "Same SolidJS mental model: mount once, track signals, flush without glitches",
        "Fine-grained signals, memos, and effects updating real DOM nodes directly",

        "Layout & styling",
        "Owned C Flexbox/Grid plus custom Vulkan / WebGPU shaders and 2D vectors",
        "Browser CSS layout, HTML elements, and standard web styling",

        "Where it runs today",
        "Native Linux desktop (0% idle CPU) and browser WebAssembly",
        "All web browsers, plus server rendering through SolidStart",

        "Testing & accessibility",
        "Built-in overflow, portal containment, sibling overlap, and WCAG contrast checks",
        "Native browser accessibility tree plus Playwright / Vitest",

        "Where SolidJS is ahead",
        "Trades the browser DOM for native GPU rendering and tiny C binaries",
        "Direct HTML/CSS/ARIA compatibility, JSX ergonomics, and zero WASM boundary",
    };

    const char *const *cells = k_rows_gpui;
    if (peer == 1) cells = k_rows_qt;
    else if (peer == 2) cells = k_rows_react;
    else if (peer == 3) cells = k_rows_solid;

    iui_table_col_t cols[3] = {
        { "Capability",         0.90f, false },
        { "Ignite UI " IGNITE_UI_VERSION_TAG,   1.45f, false },
        { k_peer_names[peer],   1.45f, false },
    };

    IUI_MOUNT(ctx, parent) {
        /* Declarative breakpoint swap: stacked cards on XS/SM (<= 34rem), 3-column table on MD+ */
        IUI_COL(&(iui_col_t){
            .gap = iui_rem(0.55f), .w = iui_pct(100.0f),
            .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM),
        }) {
            for (uint32_t r = 0u; r < 7u; r++) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.35f),
                                .pad = iui_pad_xy_rem(0.95f, 0.75f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_1,
                                .inner_rim = 0.145f },
                }) {
                    IUI_TEXT(cells[r * 3u + 0u], &(iui_text_t){
                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("Ignite UI " IGNITE_UI_VERSION_TAG, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                        });
                        IUI_TEXT(cells[r * 3u + 1u], &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT(k_peer_names[peer], &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                        });
                        IUI_TEXT(cells[r * 3u + 2u], &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                        });
                    }
                }
            }
        }
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        .show_from_bp = IUI_FROM_BP(IUI_BP_MD) },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(28.0f) },
            }) {
                iui_node_t tbl = IUI_TABLE(&(iui_table_t){
                    .cols       = cols,
                    .col_count  = 3u,
                    .cells      = cells,
                    .row_count  = 7u,
                    .a11y_label = "Framework comparison table",
                });
                /* Highlight Ignite UI version column header in Electric Cyan (1:1 Stitch landing) */
                iui_node_t inner = iui_node_first_child(ctx, tbl);
                iui_node_t hrow  = !iui_node_is_null(inner) ? iui_node_first_child(ctx, inner) : IUI_NODE_NULL;
                iui_node_t hc0   = !iui_node_is_null(hrow)  ? iui_node_first_child(ctx, hrow)  : IUI_NODE_NULL;
                iui_node_t hc1   = !iui_node_is_null(hc0)   ? iui_node_next_sibling(ctx, hc0)  : IUI_NODE_NULL;
                iui_node_t htxt1 = !iui_node_is_null(hc1)   ? iui_node_first_child(ctx, hc1)   : IUI_NODE_NULL;
                if (!iui_node_is_null(htxt1)) {
                    iui_node_set_fg_tok(ctx, htxt1, IUI_TOK_ACCENT_FG);
                }
            }
        }
    }
}

static void home_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base     = iui_layout_stats(ctx).layout_pass_count;
    app->home_play_host_scope = iui_scope_current(ctx);
    iui_on_cleanup(ctx, home_unmount_cleanup, app);

    iui_sig_set_str(ctx, app->home_play_status, "Live");
    iui_sig_set_i32(ctx, app->home_play_tone, (int32_t)IUI_TONE_ACCENT);
    iui_bp_t bp = iui_node_breakpoint(ctx, parent);
    bool compact   = (bp <= IUI_BP_SM);
    bool play_wide = (iui_node_bp_width_rem(ctx, parent) + 1e-3f >= 52.0f);

    home_play_rt_t *play_rt = (home_play_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(home_play_rt_t));
    if (play_rt) {
        play_rt->app                 = app;
        play_rt->preset_sig          = iui_sig_i32(ctx, 0);
        play_rt->wide_sig            = iui_sig_bool(ctx, play_wide);
        play_rt->code_open_sig       = iui_sig_bool(ctx, false);
        play_rt->code_toggle_lbl_sig = iui_sig_str(ctx, "");
        play_rt->active_file_sig     = iui_sig_str(ctx, k_home_play_presets[0].filename);
        play_rt->status_hint_sig     = iui_sig_str(ctx, k_home_play_default_hint);
        play_rt->lp_str              = iui_sig_str(ctx, k_home_play_default_cue);
        play_rt->last_wide           = play_wide ? 1 : 0;
        home_play_sync_toggle_lbl(ctx, play_rt);
    }

    static const char *const k_peer_opts[4] = { "vs. GPUI", "vs. Qt 6", "vs. React", "vs. SolidJS" };
    iui_node_t play_card_node = IUI_NODE_NULL;

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(1.0f, 0.55f, 2.0f, 0.55f)
                           : iui_pad_trbl_rem(2.0f, 1.50f, 3.25f, 1.50f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(compact ? 2.0f : 3.25f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {

                /* ── 1. CENTERED FLOATING FROSTED HERO CARD (1:1 Stonebreak Core Stitch) ── */
                home_hero_rt_t *hero_rt = (home_hero_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(home_hero_rt_t));
                if (hero_rt) hero_rt->app = app;

                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                .w = iui_pct(100.0f), .max_w = iui_rem(66.0f),
                                .pad = compact ? iui_pad_xy_rem(1.10f, 1.45f)
                                               : iui_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f),
                                .gap = iui_rem(compact ? 0.95f : 1.25f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 1.0f, .elev = IUI_ELEV_2,
                                .inner_rim = 0.16f,
                                .backdrop_blur = 28.0f, .glass_crystal = false },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Hero",
                }) {
                    if (hero_rt) hero_rt->hero_glass = iui_builder_parent(ctx);

                    /* Centered Liquid-Glass Eyebrow Pill + Subtle Motion Toggle */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                    .gap = iui_rem(compact ? 0.26f : 0.40f),
                                    .pad = compact ? iui_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                                                   : iui_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f),
                                    .max_w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 9.0f, .elev = IUI_ELEV_1,
                                    .inner_rim = 0.18f, .tactile_sheen = true },
                    }) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_rem(0.42f), .h = iui_rem(0.42f), .no_shrink = true },
                            .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                        }) {}
                        iui_node_t sb_link = IUI_BUTTON(&(iui_btn_t){
                            .a11y_label = "Visit Stonebreak Labs (stonebreak.dev)",
                            .variant    = IUI_BTN_GHOST,
                            .tone       = IUI_TONE_ACCENT,
                            .on_click   = home_on_open_stonebreak,
                            .ud         = app,
                        });
                        {
                            iui_layout_in_t sbli = *iui_node_get_layout(ctx, sb_link);
                            sbli.pad           = iui_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
                            sbli.gap_x         = iui_rem(0.28f);
                            sbli.align_items   = IUI_CENTER;
                            sbli.min_w         = iui_rem(2.05f);
                            sbli.min_h         = iui_rem(2.05f);
                            sbli.clip_overflow = true;
                            iui_node_set_layout(ctx, sb_link, &sbli);
                            iui_style_t sbst = *iui_node_get_style(ctx, sb_link);
                            sbst.radius = iui_radii_all(99.0f);
                            iui_node_set_style(ctx, sb_link, &sbst);
                            IUI_INTO(sb_link) {
                                IUI_TEXT("STONEBREAK LABS", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                    .monospace = true, .align = IUI_TEXT_CENTER,
                                    .non_selectable = true,
                                    .show_from_bp = IUI_FROM_BP(IUI_BP_MD),
                                });
                                IUI_TEXT("STONEBREAK", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                    .monospace = true, .align = IUI_TEXT_CENTER,
                                    .non_selectable = true, .overflow = IUI_TEXT_ELLIPSIS,
                                    .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM),
                                });
                                IUI_ICON(IUI_ICON_EXTERNAL_LINK, &(iui_icon_spec_t){
                                    .size_rem = 0.76f, .fg_tok = IUI_TOK_ACCENT_FG,
                                });
                            }
                        }
                        if (app->tooltips) {
                            iui_tooltip_attach(app->tooltips, sb_link,
                                               "Visit Stonebreak Labs (stonebreak.dev)");
                        }
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_px(1.0f), .h = iui_rem(0.75f), .no_shrink = true },
                            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.85f },
                        }) {}
                        IUI_TEXT(IGNITE_UI_VERSION_TAG, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                            .monospace = true, .align = IUI_TEXT_CENTER,
                            .no_shrink = true,
                        });
                        iui_node_t mbtn = IUI_ICON_BUTTON(&(iui_icon_btn_t){
                            .icon       = IUI_ICON_PAUSE,
                            .a11y_label = "Pause ambient backdrop drift",
                            .tooltip    = "Pause or resume ambient backdrop drift (0% idle CPU when paused)",
                            .variant    = IUI_BTN_GHOST,
                            .on_click   = home_bg_on_toggle,
                            .ud         = app,
                        });
                        {
                            iui_layout_in_t mli = *iui_node_get_layout(ctx, mbtn);
                            mli.pad         = iui_pad_rem(0.24f);
                            mli.min_w       = iui_rem(2.05f);
                            mli.min_h       = iui_rem(2.05f);
                            mli.flex_shrink = 0.0f;
                            iui_node_set_layout(ctx, mbtn, &mli);
                            iui_style_t mst = *iui_node_get_style(ctx, mbtn);
                            mst.radius = iui_radii_all(99.0f);
                            iui_node_set_style(ctx, mbtn, &mst);
                        }
                        if (hero_rt) hero_rt->motion_btn = mbtn;
                        if (app->tooltips) {
                            iui_tooltip_attach(app->tooltips, mbtn,
                                               "Toggle gentle ambient backdrop drift (0% idle CPU when paused)");
                        }
                    }

                    /* Centered Giant Display Headline + 3-Beat Stonebreak Payoff Line */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .gap = iui_rem(compact ? 0.35f : 0.50f),
                                    .w = iui_pct(100.0f), .max_w = iui_rem(58.0f) },
                    }) {
                        static const char k_hero_h1[] = "Zero runtime native & web UI.";

                        iui_node_t h_title_lg = IUI_TEXT(
                            k_hero_h1,
                            &(iui_text_t){ .role = IUI_TYPE_DISPLAY, .fg_tok = IUI_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IUI_TEXT_CENTER,
                                           .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                        iui_a11y_set_role(ctx, h_title_lg, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, h_title_lg, 1u);

                        iui_node_t h_title_sm = IUI_TEXT(
                            k_hero_h1,
                            &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IUI_TEXT_CENTER,
                                           .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) });
                        iui_a11y_set_role(ctx, h_title_sm, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, h_title_sm, 1u);

                        static const char k_sub_p0[] = "Compiles in ";
                        static const char k_sub_w1[] = "milliseconds";
                        static const char k_sub_p1[] = ", updates in ";
                        static const char k_sub_w2[] = "nanoseconds";
                        static const char k_sub_p2[] = ", ships ";
                        static const char k_sub_w3[] = "smaller than a JPEG.";
                        static const char k_sub_full[] =
                            "Compiles in milliseconds, updates in nanoseconds, ships smaller than a JPEG.";
                        static const iui_text_span_t k_sub_spans[3] = {
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w1) - 1u),
                              .fg_tok = IUI_TOK_ACCENT_FG },
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                   sizeof(k_sub_p1) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w2) - 1u),
                              .fg_tok = IUI_TOK_ACCENT_FG },
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                   sizeof(k_sub_p1) - 1u + sizeof(k_sub_w2) - 1u +
                                                   sizeof(k_sub_p2) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w3) - 1u),
                              .fg_tok = IUI_TOK_WARNING_FG },
                        };

                        iui_node_t h_sub_lg = IUI_TEXT(
                            k_sub_full,
                            &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IUI_TEXT_CENTER,
                                           .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                        iui_node_set_text_spans(ctx, h_sub_lg, k_sub_spans, 3u);

                        iui_node_t h_sub_sm = IUI_TEXT(
                            k_sub_full,
                            &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IUI_TEXT_CENTER,
                                           .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) });
                        iui_node_set_text_spans(ctx, h_sub_sm, k_sub_spans, 3u);
                    }

                    /* Live Auto-Generated Proof Metrics Strip (zero drift from site_benchmarks_data.h) */
                    IUI_ROW(&(iui_row_t){
                        .gap = iui_rem(0.50f), .wrap = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                        .w = iui_pct(100.0f),
                    }) {
                        static const struct { const char *val; const char *lbl; iui_color_tok_t tok; } k_hero_stats[4] = {
                            { IUI_BENCH_HELLO_LINUX_STR,   "native Linux",   IUI_TOK_WARNING_FG },
                            { IUI_BENCH_CORE_WASM_RAW_STR, "core WASM",      IUI_TOK_ACCENT_FG  },
                            { "0",                         "deps & runtime", IUI_TOK_FG_PRIMARY },
                            { IUI_BENCH_PAINT_NS_STR,      "signal update",  IUI_TOK_ACCENT_FG  },
                        };
                        for (uint32_t si = 0u; si < 4u; si++) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                                            .gap = iui_rem(0.35f),
                                            .pad = iui_pad_xy_rem(0.65f, 0.26f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.45f, .inner_rim = 0.12f },
                            }) {
                                IUI_TEXT(k_hero_stats[si].val, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = k_hero_stats[si].tok,
                                    .monospace = true,
                                });
                                IUI_TEXT(k_hero_stats[si].lbl, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                });
                            }
                        }
                    }

                    /* Centered Concise Body Paragraph */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .w = iui_pct(100.0f), .max_w = iui_rem(44.0f) },
                    }) {
                        IUI_TEXT(
                            "What if one tiny C11 library replaced your UI framework, bundler, Electron, Storybook, and Playwright\xE2\x80\x94"
                            "and actually felt faster to build with? Reactive components, Flexbox & Grid, a cohesive design system, "
                            "hot-reload, live UI automation, and automatic WCAG compliance built in, "
                            "compiling to native desktop and WebAssembly from the exact same code.",
                            &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY,
                                           .wrap = true, .align = IUI_TEXT_CENTER, .selectable = true });
                    }

                    /* Centered CTA Row: Monochrome Solid Primary + Quiet Tonal Surface + Underlined Cyan Link */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .wrap = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER }) {
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Try Live C11 Studio",
                            .a11y_label = "Try Live C11 Studio",
                            .variant = IUI_BTN_SOLID, .on_click = home_on_go_studio, .ud = app,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Explore Examples",
                            .a11y_label = "Explore Examples",
                            .variant = IUI_BTN_SURFACE, .on_click = home_on_go_examples, .ud = app,
                        });

                        iui_node_t why_link = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_STRETCH, .align_y = IUI_CENTER,
                                        .gap = iui_rem(0.12f),
                                        .pad = iui_pad_xy_rem(0.55f, 0.32f),
                                        .min_h = iui_rem(2.15f), .cursor = IUI_CURSOR_POINTER },
                            .style  = { .radius_rem = 0.35f },
                            .role   = IUI_A11Y_ROLE_LINK,
                            .a11y_label = "Why C11? Read engineering manifesto",
                        });
                        IUI_INTO(why_link) {
                            IUI_TEXT("Why C11? \xE2\x86\x92", &(iui_text_t){
                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_ACCENT_FG, .non_selectable = true,
                            });
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_auto(), .h = iui_px(1.0f) },
                                .style  = { .bg_tok = IUI_TOK_ACCENT_FG, .opacity = 0.45f },
                            }) {}
                        }
                        iui_a11y_set_states(ctx, why_link, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, why_link, IUI_EV_CLICK,         false, home_on_go_manifesto, app);
                        iui_node_on(ctx, why_link, IUI_EV_POINTER_ENTER, false, home_on_link_enter,   NULL);
                        iui_node_on(ctx, why_link, IUI_EV_POINTER_LEAVE, false, home_on_link_leave,   NULL);
                    }

                    /* Separated Dogfood Proof Footer + Interactive Built-In C11 Inspector Pill */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .w = iui_pct(100.0f), .max_w = iui_rem(44.0f),
                                    .pad = iui_pad_trbl_rem(0.45f, 0.0f, 0.0f, 0.0f),
                                    .gap = iui_rem(0.85f) },
                    }) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                        }) {}

                        IUI_ROW(&(iui_row_t){
                            .gap = iui_rem(0.65f), .wrap = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .w = iui_pct(100.0f),
                        }) {
                            IUI_TEXT("This entire site is pure C11 — Wayland + Vulkan & WebAssembly", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .align = IUI_TEXT_CENTER,
                            });
                            iui_node_t insp_pill = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                            .gap = iui_rem(0.38f),
                                            .pad = iui_pad_xy_rem(0.75f, 0.28f),
                                            .min_h = iui_rem(2.05f), .cursor = IUI_CURSOR_POINTER, .no_shrink = true },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 9.0f,
                                            .inner_rim = 0.14f, .tactile_sheen = true },
                                .role   = IUI_A11Y_ROLE_BUTTON,
                                .a11y_label = "Inspect this page with built-in C11 Element Inspector",
                            });
                            IUI_INTO(insp_pill) {
                                IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){
                                    .size_rem = 0.82f, .fg_tok = IUI_TOK_ACCENT_FG,
                                });
                                IUI_TEXT("Inspect live", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
                                });
                            }
                            iui_a11y_set_states(ctx, insp_pill, IUI_A11Y_STATE_FOCUSABLE, true);
                            iui_node_on(ctx, insp_pill, IUI_EV_CLICK,         false, home_on_inspect_live, app);
                            iui_node_on(ctx, insp_pill, IUI_EV_POINTER_ENTER, false, home_on_pill_enter,   NULL);
                            iui_node_on(ctx, insp_pill, IUI_EV_POINTER_LEAVE, false, home_on_pill_leave,   NULL);
                        }
                    }
                }
                if (hero_rt) {
                    iui_effect_create(ctx, home_hero_sync_effect, hero_rt);
                }

                /* ── 2. LIVE C11 COMPILER / TRY PURE C11 LIVE (Stitch Option 4B — Unified Single-Frame Studio Window) ── */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.95f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(74.0f) },
                }) {
                    play_card_node = iui_builder_parent(ctx);

                    /* Clean Header Row Above Studio Frame: Title + Subtitle Left | Open Full Studio Right */
                    IUI_ROW(&(iui_row_t){
                        .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_END,
                        .gap = iui_rem(0.75f), .wrap = true, .w = iui_pct(100.0f),
                    }) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.24f),
                                        .flex_shrink_set = true, .flex_shrink = 1.0f },
                        }) {
                            IUI_TEXT("LIVE C11 COMPILER", &(iui_text_t){
                                .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true,
                            });
                            iui_node_t h2 = IUI_TEXT("Try Pure C11 Live", &(iui_text_t){
                                .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                                .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, h2, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h2, 2u);
                            IUI_TEXT("A real C11 compiler runs locally right here \xE2\x80\x94 edit the code below to compile and hot-swap live GPU UI in milliseconds, with zero server.",
                                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        iui_node_t hdr_studio_btn = IUI_BUTTON(&(iui_btn_t){
                            .label      = "Open Full Studio \xE2\x86\x92",
                            .a11y_label = "Open Full C11 Studio workspace",
                            .variant    = IUI_BTN_GHOST,
                            .on_click   = home_on_go_studio,
                            .ud         = app,
                        });
                        {
                            iui_layout_in_t hli = *iui_node_get_layout(ctx, hdr_studio_btn);
                            hli.pad   = iui_pad_xy_rem(0.55f, 0.24f);
                            hli.min_h = iui_rem(2.05f);
                            iui_node_set_layout(ctx, hdr_studio_btn, &hli);
                            iui_node_t hlbl = iui_node_last_child(ctx, hdr_studio_btn);
                            if (iui_node_is_alive(ctx, hlbl) && iui_node_kind(ctx, hlbl) == IUI_NODE_TEXT) {
                                iui_node_set_text_style(ctx, hlbl, IUI_TYPE_SMALL, IUI_TOK_ACCENT_FG,
                                                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
                            }
                        }
                    }

                    /* Unified Single-Frame Studio Window (Stonebreak Core borderless stepped-tonal card;
                     * opaque editor + preview stage body needs 0 extra full-screen Kawase blur passes) */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .clip_overflow = true },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                                    .inner_rim = 0.145f },
                    }) {
                        if (play_rt) play_rt->frame_box = iui_builder_parent(ctx);

                        /* Responsive Body Slot: Side-by-side Studio (>= 52rem) vs Preview-first + Collapsible Source (< 52rem) */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
                        }) {
                            if (play_rt) {
                                IUI_SHOW(play_rt->wide_sig, home_play_mount_wide, home_play_mount_narrow, play_rt);
                            }
                        }

                        /* 1px Bottom Hairline */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
                        }) {}

                        /* Slim Full-Width Bottom Status Bar (Contextual Human Guidance + Concise Live Cue) */
                        IUI_ROW(&(iui_row_t){
                            .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.60f), .w = iui_pct(100.0f),
                            .pad = iui_pad_xy_rem(1.00f, 0.52f),
                        }) {
                            if (play_rt) {
                                IUI_TEXT_BIND(play_rt->status_hint_sig, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    .wrap = true,
                                });
                                IUI_TEXT_BIND(play_rt->lp_str, &(iui_text_t){
                                    .role = IUI_TYPE_CODE_SM, .fg_tok = IUI_TOK_FG_TERTIARY,
                                    .monospace = true, .wrap = true,
                                });
                            }
                        }
                    }
                }

                /* Centered Editorial Body Below Playground (capped at 66rem on wide monitors) */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(compact ? 2.0f : 3.25f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(66.0f) },
                }) {

                    /* ── 3. ARCHITECTURE BENCHMARKS / HOW IGNITE UI COMPARES (Right-Aligned Pill Segmented) ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(1.10f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){
                            .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_END,
                            .gap = iui_rem(0.85f), .wrap = true, .w = iui_pct(100.0f),
                        }) {
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.25f) }) {
                                IUI_TEXT("ARCHITECTURE BENCHMARKS", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true,
                                });
                                iui_node_t h2 = IUI_TEXT("How Ignite UI Compares", &(iui_text_t){
                                    .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                                    .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                                });
                                iui_a11y_set_role(ctx, h2, IUI_A11Y_ROLE_HEADING);
                                iui_a11y_set_heading_level(ctx, h2, 2u);
                            }
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_peer_opts, .count = 4u,
                                .active = app->home_peer_idx,
                                .a11y_label = "Compare Ignite UI against peer framework",
                            });
                        }
                        IUI_REACTIVE_SLOT(app->home_peer_idx, home_mount_peer_table, app);
                    }

                    /* ── 4. PRODUCTION EXAMPLES / BUILT WITH IGNITE UI (2 Generous Frosted Cards) ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(1.10f), .w = iui_pct(100.0f) }) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.25f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("PRODUCTION EXAMPLES", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true,
                            });
                            iui_node_t h2 = IUI_TEXT("Built With Ignite UI", &(iui_text_t){
                                .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                                .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, h2, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h2, 2u);
                        }

                        IUI_GRID(&(iui_grid_t){
                            .cols = "repeat(auto-fit, minmax(20rem, 1fr))",
                            .gap  = iui_rem(1.25f),
                        }) {
                            /* Card 1: Hardware Topology */
                            home_ex_link_ud_t *lu0 = (home_ex_link_ud_t *)iui_scope_alloc(ctx, sizeof(home_ex_link_ud_t));
                            if (lu0) { lu0->app = app; lu0->ex_idx = 0; }
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .align_y = IUI_SPACE_BETWEEN,
                                            .gap = iui_rem(0.95f), .pad = iui_pad_rem(1.35f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Hardware Topology example",
                            }) {
                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                                        IUI_TEXT("Hardware Topology", &(iui_text_t){
                                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY,
                                        });
                                        IUI_BADGE(&(iui_badge_t){ .text = "Sample Rig", .tone = IUI_TONE_MUTED });
                                    }
                                    IUI_TEXT("Interactive demo of a Linux multi-GPU routing app using simulated workstation data — live Bezier ribbons, VRAM bars, and per-app affinity inspector.", &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }

                                /* Recessed mini node-flow strip */
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                .wrap = true, .gap = iui_rem(0.55f),
                                                .pad = iui_pad_xy_rem(0.85f, 0.75f), .w = iui_pct(100.0f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .radius_rem = 0.50f },
                                }) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.40f),
                                                    .pad = iui_pad_xy_rem(0.60f, 0.30f), .max_w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.38f,
                                                    .elev = IUI_ELEV_1, .inner_rim = 0.15f },
                                    }) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .w = iui_rem(0.40f), .h = iui_rem(0.40f), .no_shrink = true },
                                            .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                                        }) {}
                                        IUI_TEXT("Ryzen 9 (32-Thread)", &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                                            .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                                        });
                                    }
                                    IUI_ICON(IUI_ICON_ARROW_RIGHT, &(iui_icon_spec_t){
                                        .size_rem = 0.90f, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    });
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.40f),
                                                    .pad = iui_pad_xy_rem(0.60f, 0.30f), .max_w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.38f,
                                                    .elev = IUI_ELEV_1, .inner_rim = 0.15f },
                                    }) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .w = iui_rem(0.40f), .h = iui_rem(0.40f), .no_shrink = true },
                                            .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.25f },
                                        }) {}
                                        IUI_TEXT("RTX 5060 / 610M", &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                                            .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                                        });
                                    }
                                }

                                IUI_ROW(&(iui_row_t){ .align_x = IUI_END, .align_y = IUI_CENTER,
                                                      .wrap = true, .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                                    iui_node_t ex0_btn = IUI_BUTTON(&(iui_btn_t){
                                        .label = "Launch Example",
                                        .a11y_label = "Launch Hardware Topology interactive app example",
                                        .icon = IUI_ICON_ARROW_RIGHT, .variant = IUI_BTN_SURFACE,
                                        .on_click = home_on_open_ex, .ud = lu0,
                                    });
                                    {
                                        iui_layout_in_t eli = *iui_node_get_layout(ctx, ex0_btn);
                                        eli.pad   = iui_pad_xy_rem(0.75f, 0.28f);
                                        eli.min_h = iui_rem(2.05f);
                                        iui_node_set_layout(ctx, ex0_btn, &eli);
                                    }
                                }
                            }

                            /* Card 2: Music Player */
                            home_ex_link_ud_t *lu1 = (home_ex_link_ud_t *)iui_scope_alloc(ctx, sizeof(home_ex_link_ud_t));
                            if (lu1) { lu1->app = app; lu1->ex_idx = 1; }
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .align_y = IUI_SPACE_BETWEEN,
                                            .gap = iui_rem(0.95f), .pad = iui_pad_rem(1.35f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Music Player example",
                            }) {
                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                                    IUI_TEXT("Music Player", &(iui_text_t){
                                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY,
                                    });
                                    IUI_TEXT("Atmospheric desktop player with CD wheel, 3-mode GPU spectrum visualizer, and frosted drawers.", &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }

                                /* Recessed mini player strip */
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                .gap = iui_rem(0.65f),
                                                .pad = iui_pad_xy_rem(0.85f, 0.65f), .w = iui_pct(100.0f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .radius_rem = 0.50f },
                                }) {
                                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_y = IUI_CENTER, .w = iui_grow(1.0f) }) {
                                        IUI_BOX(&(iui_box_t){
                                            .layout = { .w = iui_rem(2.10f), .h = iui_rem(2.10f), .no_shrink = true,
                                                        .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f,
                                                        .inner_rim = 0.15f },
                                        }) {
                                            IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){
                                                .size_rem = 1.00f, .fg_tok = IUI_TOK_ACCENT_FG,
                                            });
                                        }
                                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_grow(1.0f) }) {
                                            IUI_TEXT("Midnight Crystal Reverie", &(iui_text_t){
                                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                                            });
                                            IUI_TEXT("01:54 / 04:28", &(iui_text_t){
                                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                                .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                                            });
                                        }
                                    }
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .w = iui_rem(2.00f), .h = iui_rem(2.00f), .no_shrink = true,
                                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_FG_PRIMARY, .radius_rem = 9.0f,
                                                    .inner_rim = 0.20f, .elev = IUI_ELEV_1 },
                                    }) {
                                        IUI_ICON(IUI_ICON_PLAY, &(iui_icon_spec_t){
                                            .size_rem = 0.85f, .fg_tok = IUI_TOK_SURFACE_BASE,
                                        });
                                    }
                                }

                                IUI_ROW(&(iui_row_t){ .align_x = IUI_END, .align_y = IUI_CENTER,
                                                      .wrap = true, .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                                    iui_node_t ex1_btn = IUI_BUTTON(&(iui_btn_t){
                                        .label = "Launch Example",
                                        .a11y_label = "Launch Music Player interactive app example",
                                        .icon = IUI_ICON_ARROW_RIGHT, .variant = IUI_BTN_SURFACE,
                                        .on_click = home_on_open_ex, .ud = lu1,
                                    });
                                    {
                                        iui_layout_in_t eli = *iui_node_get_layout(ctx, ex1_btn);
                                        eli.pad   = iui_pad_xy_rem(0.75f, 0.28f);
                                        eli.min_h = iui_rem(2.05f);
                                        iui_node_set_layout(ctx, ex1_btn, &eli);
                                    }
                                }
                            }
                        }
                    }

                    /* ── 5. CRAFT PILLARS (Borderless Translucent Cards over Ambient Backdrop) ── */
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(18rem, 1fr))",
                        .gap  = iui_rem(1.10f),
                    }) {
                        IUI_CARD(&(iui_card_t){
                            .title = "Frosted Glass & Shadows",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.70f),
                        }) {
                            iui_node_t stg = IUI_NODE_NULL, gls = IUI_NODE_NULL;
                            iui_node_t vgrid = IUI_NODE_NULL, vacc = IUI_NODE_NULL, vchr = IUI_NODE_NULL;
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(10.5f),
                                            .pad = iui_pad_xy_rem(1.05f, 1.40f),
                                            .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                            .clip_overflow = true },
                                .style  = { .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
                            }) {
                                stg = iui_builder_parent(ctx);

                                iui_layout_in_t vli = iui_layout_in_default();
                                vli.pos     = IUI_POS_ABSOLUTE;
                                vli.inset_x = iui_px(0.0f);
                                vli.inset_y = iui_px(0.0f);
                                vli.width   = iui_pct(100.0f);
                                vli.height  = iui_pct(100.0f);

                                vgrid = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vgrid);
                                iui_node_set_layout(ctx, vgrid, &vli);
                                iui_node_set_pointer_events(ctx, vgrid, IUI_PE_NONE);

                                vacc = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vacc);
                                iui_node_set_layout(ctx, vacc, &vli);
                                iui_node_set_pointer_events(ctx, vacc, IUI_PE_NONE);

                                vchr = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, stg, vchr);
                                iui_node_set_layout(ctx, vchr, &vli);
                                iui_node_set_pointer_events(ctx, vchr, IUI_PE_NONE);

                                IUI_BOX(&(iui_box_t){
                                    .layout = { .dir = IUI_DIR_COL, .w = iui_pct(86.0f),
                                                .pad = iui_pad_xy_rem(0.95f, 0.72f),
                                                .gap = iui_rem(0.22f) },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.60f, .elev = IUI_ELEV_2,
                                                .inner_rim = 0.16f,
                                                .backdrop_blur = 20.0f },
                                }) {
                                    gls = iui_builder_parent(ctx);
                                    IUI_TEXT("Layered Surfaces",
                                             &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                    IUI_TEXT("Kawase backdrop blur & analytical drop shadows over crisp geometry.",
                                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                            {
                                home_glass_demo_rt_t *grt = (home_glass_demo_rt_t *)iui_scope_calloc(
                                    ctx, 1u, sizeof(home_glass_demo_rt_t));
                                if (grt) {
                                    grt->stage      = stg;
                                    grt->vec_grid   = vgrid;
                                    grt->vec_accent = vacc;
                                    grt->vec_chroma = vchr;
                                    grt->glass      = gls;
                                    iui_effect_create(ctx, home_glass_demo_sync, grt);
                                }
                            }
                            IUI_TEXT(
                                "Single-pass analytical drop shadows and multi-pass Kawase backdrop blur composite in linear light so frosted overlays stay crisp over live scrolling content.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IUI_CARD(&(iui_card_t){
                            .title = "Crisp Text on OLED Displays",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.70f),
                        }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.90f, 0.75f),
                                            .gap = iui_rem(0.25f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE,
                                            .border_tok = IUI_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.50f },
                            }) {
                                IUI_TEXT("The quick brown fox jumps over 0123456789.",
                                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                                IUI_TEXT("iui_set(ctx, state->opacity, 0.85f);",
                                         &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .wrap = true });
                            }
                            IUI_TEXT(
                                "Pure grayscale rendering avoids the red and green fringes subpixel text leaves on modern OLED monitors, while matching stroke weight and physical-pixel sizing across dark, light, and fractional-DPI displays.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IUI_CARD(&(iui_card_t){
                            .title = "Built-In Vector Icons",
                            .elev  = IUI_ELEV_1,
                            .gap   = iui_rem(0.70f),
                        }) {
                            IUI_GRID(&(iui_grid_t){ .cols = "repeat(6, 1fr)", .gap = iui_rem(0.45f) }) {
                                static const iui_icon_t k_ic[12] = {
                                    IUI_ICON_SPARKLES, IUI_ICON_ZAP, IUI_ICON_LAYERS, IUI_ICON_CODE,
                                    IUI_ICON_TERMINAL, IUI_ICON_SLIDERS, IUI_ICON_SEARCH, IUI_ICON_SUN_MOON,
                                    IUI_ICON_FOLDER, IUI_ICON_PLAY, IUI_ICON_CHECK, IUI_ICON_SETTINGS
                                };
                                for (uint32_t k = 0u; k < 12u; k++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(2.15f),
                                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.40f,
                                                    .inner_rim = 0.14f },
                                    }) {
                                        IUI_ICON(k_ic[k], &(iui_icon_spec_t){
                                            .size_rem = 1.00f,
                                            .fg_tok = (k < 2u) ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY,
                                        });
                                    }
                                }
                            }
                            IUI_TEXT(
                                IUI_BENCH_ICON_COUNT_STR " resolution-independent icons drawn straight from C path commands — no icon font files or sprite sheets to bundle.",
                                &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }

                    /* ── 6. DEVELOPER & VERIFICATION CLI TOOLS ── */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("UNIFIED CLI", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true,
                            });
                            iui_node_t h2 = IUI_TEXT("One Binary for Humans & AI Agents", &(iui_text_t){
                                .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                                .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, h2, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h2, 2u);
                            IUI_TEXT(
                                "Compiles itself from scratch in " IUI_BENCH_IGNI_BUILD_S_STR " into a completely static, zero-dependency " IUI_BENCH_IGNI_MUSL_STR " single binary \xE2\x80\x94 replacing your bundler, Storybook, linter, Playwright, and axe-core with zero Python and zero Node.",
                                &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.05f),
                                        .pad = iui_pad_rem(compact ? 1.0f : 1.35f), .w = iui_pct(100.0f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                                        .inner_rim = 0.08f,
                                        .backdrop_blur = 20.0f },
                            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Unified igni CLI showcase",
                        }) {
                            IUI_ROW(&(iui_row_t){
                                .w = iui_pct(100.0f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .wrap = true, .gap = iui_rem(0.65f),
                            }) {
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_y = IUI_CENTER, .wrap = true }) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .w = iui_rem(2.15f), .h = iui_rem(2.15f), .no_shrink = true,
                                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                                    }) {
                                        IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){
                                            .size_rem = 1.05f, .fg_tok = IUI_TOK_ACCENT_FG,
                                        });
                                    }
                                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f) }) {
                                        IUI_TEXT("igni", &(iui_text_t){
                                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true,
                                        });
                                        IUI_TEXT(IUI_BENCH_TOOL_COUNT_STR " subcommands in one static, zero-dependency C11 binary", &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                    }
                                }
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true, .align_y = IUI_CENTER }) {
                                    IUI_BADGE(&(iui_badge_t){ .text = IUI_BENCH_IGNI_MUSL_STR " static", .tone = IUI_TONE_ACCENT });
                                    IUI_BADGE(&(iui_badge_t){ .text = "0 deps", .tone = IUI_TONE_SUCCESS });
                                    IUI_BADGE(&(iui_badge_t){ .text = IUI_BENCH_IGNI_BUILD_S_STR " build", .tone = IUI_TONE_WARNING });
                                }
                            }

                            IUI_GRID(&(iui_grid_t){
                                .cols = compact ? "1fr" : "1fr 1fr",
                                .gap  = iui_rem(0.45f),
                            }) {
                                static const char *const k_igni_cmd[10] = {
                                    "igni init",
                                    "igni workbench",
                                    "igni lint",
                                    "igni verify",
                                    "igni audit",
                                    "igni ctl",
                                    "igni doc",
                                    "igni doctor",
                                    "igni schema",
                                    "igni learn",
                                };
                                static const char *const k_igni_desc[10] = {
                                    "Scaffold a hello, dashboard, or editor project",
                                    "Live .so hot-reload studio with breakpoints, zoom, Inspector & review pins",
                                    "Catch raw pixels, hard-coded colors, and OS leaks",
                                    "Test viewports, fractional DPI, font scales, and themes in parallel",
                                    "Explore controls, WCAG rules, flicker, and roundtrip",
                                    "Drive live windows (pointer, touch swipe, keys) and diff PNGs",
                                    "Read offline API docs, widgets, and skills in <2 ms",
                                    "Verify your toolchain and catch header, doc, or web-shell drift",
                                    "Export a JSON catalog of all " IUI_BENCH_COMPONENT_COUNT_STR " widgets and " IUI_BENCH_AUDIT_RULE_COUNT_STR " rules",
                                    "Turn failed audits into reusable lint guardrails",
                                };
                                for (uint32_t i = 0u; i < 10u; i++) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.15f),
                                                    .pad = iui_pad_xy_rem(0.75f, 0.55f), .w = iui_pct(100.0f) },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.45f },
                                    }) {
                                        IUI_TEXT(k_igni_cmd[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                            .monospace = true, .wrap = true,
                                        });
                                        IUI_TEXT(k_igni_desc[i], &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                    }
                                }
                            }

                            {
                                extern void site_home_mount_igni_agents_(iui_ctx_t *c, site_app_t *a,
                                                                         iui_node_t p, bool is_compact);
                                site_home_mount_igni_agents_(ctx, app, iui_builder_parent(ctx), compact);
                            }

                            site_build_code_card_lang(ctx, app, "Quickstart Workflow",
                                "igni init dashboard my_dash && make -C my_dash\n"
                                "igni lint --json my_dash/main.c\n"
                                "igni verify --bin ./my_dash/my_dash --view default: \\\n"
                                "  --viewports 310x620,450x540,760x620,1040x700,1280x760 --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light\n"
                                "igni audit --bin ./my_dash/my_dash --explore --json",
                                "sh");
                        }
                    }

                    /* ── 7. QUIET MINIMAL FOOTER (Stonebreak Labs + License + External Links) ── */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .gap = iui_rem(0.85f), .w = iui_pct(100.0f),
                                    .pad = iui_pad_trbl_rem(0.50f, 0.0f, 0.25f, 0.0f) },
                        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Site Footer",
                    }) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f) },
                            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                        }) {}

                        IUI_ROW(&(iui_row_t){
                            .gap = iui_rem(compact ? 0.55f : 0.90f),
                            .wrap = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .w = iui_pct(100.0f),
                        }) {
                            IUI_TEXT("\xC2\xA9 2026 Stonebreak Labs", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                .wrap = true, .align = IUI_TEXT_CENTER,
                            });

                            iui_node_t ft_sb = IUI_BUTTON(&(iui_btn_t){
                                .a11y_label = "Visit stonebreak.dev",
                                .variant    = IUI_BTN_GHOST,
                                .tone       = IUI_TONE_ACCENT,
                                .on_click   = home_on_open_stonebreak,
                                .ud         = app,
                            });
                            {
                                iui_layout_in_t fli = *iui_node_get_layout(ctx, ft_sb);
                                fli.pad     = iui_pad_xy_rem(0.48f, 0.16f);
                                fli.gap_x       = iui_rem(0.28f);
                                fli.align_items = IUI_CENTER;
                                fli.min_w   = iui_rem(2.05f);
                                fli.min_h   = iui_rem(2.05f);
                                iui_node_set_layout(ctx, ft_sb, &fli);
                                IUI_INTO(ft_sb) {
                                    IUI_TEXT("stonebreak.dev", &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                        .non_selectable = true,
                                    });
                                    IUI_ICON(IUI_ICON_EXTERNAL_LINK, &(iui_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IUI_TOK_ACCENT_FG,
                                    });
                                }
                            }

                            IUI_TEXT("MIT License", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                .align = IUI_TEXT_CENTER,
                            });

                            iui_node_t ft_gh = IUI_BUTTON(&(iui_btn_t){
                                .a11y_label = "Open Ignite UI on GitHub",
                                .variant    = IUI_BTN_GHOST,
                                .tone       = IUI_TONE_ACCENT,
                                .on_click   = home_on_open_github,
                                .ud         = app,
                            });
                            {
                                iui_layout_in_t fli = *iui_node_get_layout(ctx, ft_gh);
                                fli.pad     = iui_pad_xy_rem(0.48f, 0.16f);
                                fli.gap_x       = iui_rem(0.28f);
                                fli.align_items = IUI_CENTER;
                                fli.min_w   = iui_rem(2.05f);
                                fli.min_h   = iui_rem(2.05f);
                                iui_node_set_layout(ctx, ft_gh, &fli);
                                IUI_INTO(ft_gh) {
                                    IUI_TEXT("GitHub", &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                        .non_selectable = true,
                                    });
                                    IUI_ICON(IUI_ICON_EXTERNAL_LINK, &(iui_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IUI_TOK_ACCENT_FG,
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (!iui_node_is_null(play_card_node) && play_rt) {
        iui_node_on(ctx, play_card_node, IUI_EV_KEY_DOWN, true, home_play_on_key_capture, play_rt);
    }
    if (play_rt) {
        (void)iui_effect_create(ctx, home_play_layout_sync, play_rt);
    }
}

/* ── Section 6 Helper: Built for AI Coding Agents + 4 Bundled Skills + 9 Monochrome Vector Marks ── */

#define HOME_IGNI_AGENT_COUNT 10u

typedef struct {
    iui_node_t chips[HOME_IGNI_AGENT_COUNT];
    iui_node_t vec_a[HOME_IGNI_AGENT_COUNT];
    iui_node_t vec_b[HOME_IGNI_AGENT_COUNT];
    iui_sig_t  hovered;
} home_igni_agents_rt_t;

typedef struct {
    home_igni_agents_rt_t *rt;
    int32_t                idx;
} home_igni_agent_hover_ud_t;

static void home_igni_agent_on_enter_(iui_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    iui_sig_set_i32(ev->ctx, h->rt->hovered, h->idx);
}

static void home_igni_agent_on_leave_(iui_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    if (iui_sig_get_i32(ev->ctx, h->rt->hovered) == h->idx) {
        iui_sig_set_i32(ev->ctx, h->rt->hovered, -1);
    }
}

static void home_igni_paint_agent_mark_(iui_ctx_t *ctx, uint32_t idx,
                                        iui_node_t va, iui_node_t vb,
                                        iui_rgba_t ink, float rem_scale) {
    const iui_rgba_t clear = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    iui_path_t pa, pb;
    iui_path_init(&pa, iui_alloc_default());
    iui_path_init(&pb, iui_alloc_default());

    iui_rgba_t fa = clear, sa = clear;
    float      swa = 0.0f;
    iui_rgba_t fb = clear, sb = clear;
    float      swb = 0.0f;

    switch (idx) {
        case 0u: {
            /* 1. Antigravity — exact Omarchy agy.svg 6-cubic arch silhouette */
            iui_path_move_to(&pa, 18.931f, 19.283f);
            iui_path_cubic_to(&pa, 19.878f, 19.994f, 21.300f, 19.520f, 19.997f, 18.217f);
            iui_path_cubic_to(&pa, 16.087f, 14.425f, 16.917f,  4.000f, 12.059f,  4.000f);
            iui_path_cubic_to(&pa,  7.202f,  4.000f,  8.031f, 14.425f,  4.122f, 18.217f);
            iui_path_cubic_to(&pa,  2.700f, 19.638f,  4.240f, 19.994f,  5.188f, 19.283f);
            iui_path_cubic_to(&pa,  8.860f, 16.795f,  8.624f, 12.412f, 12.059f, 12.412f);
            iui_path_cubic_to(&pa, 15.495f, 12.412f, 15.258f, 16.795f, 18.931f, 19.283f);
            iui_path_close(&pa);
            fa = ink;
            break;
        }
        case 1u: {
            /* 2. Claude Code — crisp 8-ray geometric starburst */
            const float rc = 8.6f;
            const float rd = 7.7f * 0.70710678f;
            iui_path_move_to(&pa, 12.0f - rc, 12.0f); iui_path_line_to(&pa, 12.0f + rc, 12.0f);
            iui_path_move_to(&pa, 12.0f, 12.0f - rc); iui_path_line_to(&pa, 12.0f, 12.0f + rc);
            iui_path_move_to(&pa, 12.0f - rd, 12.0f - rd); iui_path_line_to(&pa, 12.0f + rd, 12.0f + rd);
            iui_path_move_to(&pa, 12.0f + rd, 12.0f - rd); iui_path_line_to(&pa, 12.0f - rd, 12.0f + rd);
            sa  = ink;
            swa = 1.90f * rem_scale;
            iui_path_circle(&pb, 12.0f, 12.0f, 2.0f);
            fb = ink;
            break;
        }
        case 2u: {
            /* 3. Codex — crisp 6-lobe hexagonal interlocking knot */
            const float pi    = 3.14159265f;
            const float d     = 4.10f;
            const float r     = 4.45f;
            const float r_in  = (r - 0.5f * d) / 0.86602540f;
            const float alpha = 1.09211f; /* acos((d * 0.5f) / r) */
            for (int k = 0; k < 6; k++) {
                float a   = (float)k * (pi / 3.0f) - (pi * 0.5f);
                float cx  = 12.0f + d * cosf(a);
                float cy  = 12.0f + d * sinf(a);
                float av  = a + (5.0f * pi / 6.0f);
                float a0  = a + (2.0f * pi / 3.0f);
                float a1  = a - ((2.0f * pi / 3.0f) - alpha);
                float vx  = 12.0f + r_in * cosf(av);
                float vy  = 12.0f + r_in * sinf(av);
                float px  = cx + r * cosf(a0);
                float py  = cy + r * sinf(a0);
                iui_path_move_to(&pa, vx, vy);
                iui_path_line_to(&pa, px, py);
                iui_path_arc(&pa, cx, cy, r, a0, a1, false);
            }
            sa  = ink;
            swa = 1.48f * rem_scale;
            break;
        }
        case 3u: {
            /* 4. Gemini CLI — crisp 4-point concave diamond star */
            iui_path_move_to(&pa, 12.0f, 2.8f);
            iui_path_cubic_to(&pa, 12.0f, 8.2f, 15.8f, 12.0f, 21.2f, 12.0f);
            iui_path_cubic_to(&pa, 15.8f, 12.0f, 12.0f, 15.8f, 12.0f, 21.2f);
            iui_path_cubic_to(&pa, 12.0f, 15.8f, 8.2f, 12.0f, 2.8f, 12.0f);
            iui_path_cubic_to(&pa, 8.2f, 12.0f, 12.0f, 8.2f, 12.0f, 2.8f);
            iui_path_close(&pa);
            fa = ink;
            break;
        }
        case 4u: {
            /* 5. OpenCode — crisp geometric square-bracketed >_ terminal mark */
            iui_path_move_to(&pa, 6.4f, 4.4f);
            iui_path_line_to(&pa, 3.4f, 4.4f);
            iui_path_line_to(&pa, 3.4f, 19.6f);
            iui_path_line_to(&pa, 6.4f, 19.6f);
            iui_path_move_to(&pa, 17.6f, 4.4f);
            iui_path_line_to(&pa, 20.6f, 4.4f);
            iui_path_line_to(&pa, 20.6f, 19.6f);
            iui_path_line_to(&pa, 17.6f, 19.6f);
            iui_path_move_to(&pa, 7.6f, 8.8f);
            iui_path_line_to(&pa, 11.2f, 12.0f);
            iui_path_line_to(&pa, 7.6f, 15.2f);
            iui_path_move_to(&pa, 12.6f, 15.2f);
            iui_path_line_to(&pa, 16.4f, 15.2f);
            sa  = ink;
            swa = 1.75f * rem_scale;
            break;
        }
        case 5u: {
            /* 6. Cursor — crisp faceted isometric cube / angled cursor prism */
            iui_path_move_to(&pa, 12.0f, 3.0f);
            iui_path_line_to(&pa, 19.8f, 7.5f);
            iui_path_line_to(&pa, 12.0f, 12.0f);
            iui_path_close(&pa);
            fa = ink;

            iui_path_move_to(&pb, 12.0f, 3.0f);
            iui_path_line_to(&pb, 19.8f, 7.5f);
            iui_path_line_to(&pb, 19.8f, 16.5f);
            iui_path_line_to(&pb, 12.0f, 21.0f);
            iui_path_line_to(&pb, 4.2f, 16.5f);
            iui_path_line_to(&pb, 4.2f, 7.5f);
            iui_path_close(&pb);
            iui_path_move_to(&pb, 4.2f, 7.5f);  iui_path_line_to(&pb, 12.0f, 12.0f);
            iui_path_move_to(&pb, 19.8f, 7.5f); iui_path_line_to(&pb, 12.0f, 12.0f);
            iui_path_move_to(&pb, 12.0f, 12.0f); iui_path_line_to(&pb, 12.0f, 21.0f);
            sb  = ink;
            swb = 1.60f * rem_scale;
            break;
        }
        case 6u: {
            /* 7. Grok — crisp circle intersected by a bold diagonal slash */
            iui_path_circle(&pa, 12.0f, 12.0f, 6.5f);
            sa  = ink;
            swa = 1.80f * rem_scale;
            iui_path_move_to(&pb, 4.0f, 20.0f);
            iui_path_line_to(&pb, 20.0f, 4.0f);
            sb  = ink;
            swb = 2.25f * rem_scale;
            break;
        }
        case 7u: {
            /* 8. GitHub Copilot — crisp rounded visor/goggles silhouette with two eye lenses */
            iui_path_rounded_rect(&pa, 3.0f, 7.4f, 18.0f, 10.2f, 4.5f);
            iui_path_move_to(&pa, 7.0f, 7.4f);
            iui_path_cubic_to(&pa, 7.8f, 4.4f, 16.2f, 4.4f, 17.0f, 7.4f);
            sa  = ink;
            swa = 1.72f * rem_scale;
            iui_path_move_to(&pb, 8.9f, 11.1f);  iui_path_line_to(&pb, 8.9f, 13.9f);
            iui_path_move_to(&pb, 15.1f, 11.1f); iui_path_line_to(&pb, 15.1f, 13.9f);
            sb  = ink;
            swb = 2.20f * rem_scale;
            break;
        }
        case 8u: {
            /* 9. Amp — crisp sharp geometric lightning bolt */
            iui_path_move_to(&pa, 13.6f, 2.8f);
            iui_path_line_to(&pa, 5.0f, 13.3f);
            iui_path_line_to(&pa, 11.3f, 13.3f);
            iui_path_line_to(&pa, 10.4f, 21.2f);
            iui_path_line_to(&pa, 19.0f, 10.7f);
            iui_path_line_to(&pa, 12.7f, 10.7f);
            iui_path_close(&pa);
            fa = ink;
            break;
        }
        case 9u:
        default: {
            /* 10. Pi — crisp geometric pi glyph (horizontal bar + two clean stems, subtle right-foot curl) */
            iui_path_move_to(&pa, 4.4f, 8.0f);
            iui_path_quad_to(&pa, 5.4f, 6.4f, 7.2f, 6.4f);
            iui_path_line_to(&pa, 19.4f, 6.4f);
            iui_path_move_to(&pa, 8.8f, 6.4f);
            iui_path_line_to(&pa, 8.8f, 15.6f);
            iui_path_quad_to(&pa, 8.8f, 18.2f, 7.0f, 18.8f);
            iui_path_move_to(&pa, 15.2f, 6.4f);
            iui_path_line_to(&pa, 15.2f, 16.0f);
            iui_path_quad_to(&pa, 15.2f, 18.8f, 17.4f, 18.8f);
            iui_path_quad_to(&pa, 18.8f, 18.8f, 19.4f, 17.8f);
            sa  = ink;
            swa = 1.92f * rem_scale;
            break;
        }
    }

    if (iui_node_is_alive(ctx, va)) {
        iui_node_set_vector(ctx, va, pa.cmds, pa.count, fa, sa, swa);
        iui_node_set_vector_viewbox(ctx, va, 24.0f, 24.0f);
    }
    if (iui_node_is_alive(ctx, vb)) {
        iui_node_set_vector(ctx, vb, pb.cmds, pb.count, fb, sb, swb);
        iui_node_set_vector_viewbox(ctx, vb, 24.0f, 24.0f);
    }

    iui_path_free(&pa);
    iui_path_free(&pb);
}

static void home_igni_agents_sync_(iui_ctx_t *ctx, void *ud) {
    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt) return;
    int32_t hov = iui_sig_get_i32(ctx, rt->hovered);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    float rem_scale = iui_clampf(tok->rem_px / 16.0f, 0.78f, 1.32f);
    /* Resolve opaque monochrome ink over chip surface so overlapping strokes never darken junctions */
    iui_rgba_t rest_bg = iui_rgba_over(tok->surface_card, tok->surface_base);
    iui_rgba_t hot_bg  = iui_rgba_over(tok->surface_elevated, tok->surface_base);
    iui_rgba_t ink_rest = iui_rgba_over(tok->fg_secondary, rest_bg);
    iui_rgba_t ink_hot  = iui_rgba_over(tok->fg_primary, hot_bg);
    ink_rest.a = 1.0f;
    ink_hot.a  = 1.0f;

    for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
        bool hot = (hov == (int32_t)i);
        if (iui_node_is_alive(ctx, rt->chips[i])) {
            iui_node_set_bg_tok(ctx, rt->chips[i],
                                hot ? IUI_TOK_SURFACE_ELEVATED : IUI_TOK_SURFACE_CARD);
        }
        iui_rgba_t ink = hot ? ink_hot : ink_rest;
        home_igni_paint_agent_mark_(ctx, i, rt->vec_a[i], rt->vec_b[i], ink, rem_scale);
    }
}

void site_home_mount_igni_agents_(iui_ctx_t *ctx, site_app_t *app, iui_node_t parent, bool compact) {
    static const char *const k_skills[4] = {
        "ignite-ui-craft",
        "ignite-ui-components",
        "ignite-ui-testing",
        "ignite-ui-backends",
    };
    static const char *const k_agents[HOME_IGNI_AGENT_COUNT] = {
        "Antigravity",
        "Claude Code",
        "Codex",
        "Gemini CLI",
        "OpenCode",
        "Cursor",
        "Grok",
        "GitHub Copilot",
        "Amp",
        "Pi",
    };

    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(home_igni_agents_rt_t));
    if (!rt) return;
    rt->hovered = iui_sig_i32(ctx, -1);

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.70f),
                        .pad = iui_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f),
                        .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.55f },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "AI coding agents and bundled skills",
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("Built for AI Coding Agents", &(iui_text_t){
                    .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                });
                IUI_TEXT(
                    "Every igni command returns structured JSON in milliseconds offline and ships with " IUI_BENCH_SKILL_COUNT_STR " built-in Agent Skills so coding agents write WCAG-clean, zero-overflow UI and verify every pixel without guessing.",
                    &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            }

            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                for (uint32_t s = 0u; s < 4u; s++) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .pad = iui_pad_xy_rem(0.48f, 0.22f), .max_w = iui_pct(100.0f),
                                    .clip_overflow = true },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.35f },
                    }) {
                        IUI_TEXT(k_skills[s], &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                            .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                        });
                    }
                }
            }

            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .gap = iui_rem(0.55f), .wrap = true,
                            .align_y = IUI_CENTER, .w = iui_pct(100.0f) },
                .role   = IUI_A11Y_ROLE_GROUP, .a11y_label = "Supported AI coding agents",
            }) {
                for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
                    iui_node_t chip = IUI_NODE_NULL;
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(2.15f), .h = iui_rem(2.15f),
                                    .min_w = iui_rem(2.15f), .min_h = iui_rem(2.15f),
                                    .no_shrink = true, .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.45f },
                        .role   = IUI_A11Y_ROLE_IMAGE, .a11y_label = k_agents[i],
                    }) {
                        chip = iui_builder_parent(ctx);
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_rem(1.22f), .h = iui_rem(1.22f), .no_shrink = true },
                        }) {
                            iui_node_t wrap = iui_builder_parent(ctx);
                            iui_node_set_pointer_events(ctx, wrap, IUI_PE_NONE);

                            iui_layout_in_t vli = iui_layout_in_default();
                            vli.pos     = IUI_POS_ABSOLUTE;
                            vli.inset_x = iui_px(0.0f);
                            vli.inset_y = iui_px(0.0f);
                            vli.width   = iui_pct(100.0f);
                            vli.height  = iui_pct(100.0f);

                            iui_node_t va = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, wrap, va);
                            iui_node_set_layout(ctx, va, &vli);
                            iui_node_set_pointer_events(ctx, va, IUI_PE_NONE);
                            rt->vec_a[i] = va;

                            if (i == 0u || i == 4u || i == 5u || i == 6u) {
                                iui_node_t vb = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, wrap, vb);
                                iui_node_set_layout(ctx, vb, &vli);
                                iui_node_set_pointer_events(ctx, vb, IUI_PE_NONE);
                                rt->vec_b[i] = vb;
                            } else {
                                rt->vec_b[i] = IUI_NODE_NULL;
                            }
                        }
                    }
                    rt->chips[i] = chip;
                    if (!iui_node_is_null(chip)) {
                        home_igni_agent_hover_ud_t *hud =
                            (home_igni_agent_hover_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(home_igni_agent_hover_ud_t));
                        if (hud) {
                            hud->rt  = rt;
                            hud->idx = (int32_t)i;
                            iui_node_on(ctx, chip, IUI_EV_POINTER_ENTER, false, home_igni_agent_on_enter_, hud);
                            iui_node_on(ctx, chip, IUI_EV_POINTER_LEAVE, false, home_igni_agent_on_leave_, hud);
                        }
                        if (app && app->tooltips) {
                            iui_tooltip_attach(app->tooltips, chip, k_agents[i]);
                        }
                    }
                }
            }
        }
    }

    (void)iui_effect_create(ctx, home_igni_agents_sync_, rt);
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_HOME_H */
