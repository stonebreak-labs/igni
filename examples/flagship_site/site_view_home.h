#ifndef IGNI_FLAGSHIP_SITE_VIEW_HOME_H
#define IGNI_FLAGSHIP_SITE_VIEW_HOME_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "../../tools/igni_cli_catalog.h"
#include "site_stonebreak_bg.h"
#include "site_stage_dots.h"
#include "site_studio_compiler.h"

/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

typedef struct {
    ig_node_t stage;
    ig_node_t vec_grid;
    ig_node_t vec_accent;
    ig_node_t vec_chroma;
    ig_node_t glass;
} home_glass_demo_rt_t;

static void home_glass_demo_sync(ig_ctx_t *ctx, void *ud) {
    home_glass_demo_rt_t *rt = (home_glass_demo_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (ig_node_is_alive(ctx, rt->vec_grid)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        for (int s = 1; s <= 7; s++) {
            float x0 = (float)s * 45.0f;
            ig_path_move_to(&p, x0, 0.0f);
            ig_path_line_to(&p, x0, 180.0f);
        }
        ig_path_move_to(&p, 0.0f, 60.0f);  ig_path_line_to(&p, 360.0f, 60.0f);
        ig_path_move_to(&p, 0.0f, 120.0f); ig_path_line_to(&p, 360.0f, 120.0f);
        ig_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.10f : 0.08f), 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_grid, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_accent)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 84.0f, 76.0f, 48.0f);
        ig_path_rounded_rect(&p, 214.0f, 24.0f, 96.0f, 52.0f, 26.0f);
        ig_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            ig_rgba_a(th->accent, th->is_dark ? 0.72f : 0.42f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_accent, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_chroma)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 274.0f, 114.0f, 44.0f);
        ig_path_rounded_rect(&p, 48.0f, 118.0f, 116.0f, 22.0f, 11.0f);
        ig_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            ig_rgba_a(th->amber, th->is_dark ? 0.72f : 0.44f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_chroma, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->stage)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->stage);
        st.bg_kind         = IG_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.54f : 0.28f), 0.0f
        };
        st.grad_stops[1]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->amber, th->is_dark ? 0.34f : 0.16f), 0.58f
        };
        st.grad_stops[2]   = (ig_grad_stop_t){
            ig_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.72f), 1.0f
        };
        ig_node_set_style(ctx, rt->stage, &st);
    }
    if (ig_node_is_alive(ctx, rt->glass)) {
        ig_style_t cs = *ig_node_get_style(ctx, rt->glass);
        cs.bg_kind          = IG_BG_SOLID;
        cs.bg_tok           = IG_TOK_NONE;
        cs.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.64f : 0.80f);
        cs.border_tok       = IG_TOK_NONE;
        cs.border_w         = 0.0f;
        cs.elev             = IG_ELEV_2;
        cs.inner_rim        = 0.16f;
        cs.backdrop_blur_px = 20.0f;
        ig_node_set_style(ctx, rt->glass, &cs);
    }
}

/* ── Inline "Try Pure C11 Live" Presets & Zero-Latency Native Previews (Option 4B) ── */

#define HOME_PLAY_PRESET_COUNT 3u

static const char k_home_play_default_src[] =
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_i32_t clicks; ig_sig_f32_t load; } demo_t;\n"
    "\n"
    "static void on_pulse(ig_ev_t *ev, void *ud) {\n"
    "  demo_t *s = ud;\n"
    "  ig_set(ev->ctx, s->clicks, ig_get(ev->ctx, s->clicks) + 1);\n"
    "}\n"
    "static void fmt_cnt(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  ig_str_fmt(b, \"%d\", ig_get(c, ((demo_t *)u)->clicks));\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  demo_t *s = STATE(ctx, demo_t);\n"
    "  s->clicks = ig_tsig_i32(ctx, 0);\n"
    "  s->load   = ig_tsig_f32(ctx, 0.64f);\n"
    "  MOUNT(ctx, root) {\n"
    "    SLIDER(.label = \"Target Load\", .value = s->load.sig);\n"
    "    DIVIDER();\n"
    "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
    "      COL() {\n"
    "        TEXT(\"PULSE COUNTER\", .role = IG_TYPE_SMALL);\n"
    "        TEXT_BIND(ig_memo_str(ctx, fmt_cnt, s),\n"
    "          .role = IG_TYPE_H1, .monospace = true);\n"
    "      }\n"
    "      BUTTON(.label = \"Pulse +1\", .icon = IG_ICON_ZAP,\n"
    "        .variant = IG_BTN_SOLID, .on_click = on_pulse, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}";

static const char k_home_play_signal_src[] =
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_f32_t load; } sig_t;\n"
    "\n"
    "static void on_boost(ig_ev_t *ev, void *ud) {\n"
    "  sig_t *s = ud;\n"
    "  float v = ig_get(ev->ctx, s->load) + 0.10f;\n"
    "  ig_set(ev->ctx, s->load, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void on_reset(ig_ev_t *ev, void *ud) {\n"
    "  ig_set(ev->ctx, ((sig_t *)ud)->load, 0.40f);\n"
    "}\n"
    "static void fmt_st(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  float v = ig_get(c, ((sig_t *)u)->load);\n"
    "  ig_str_fmt(b, v >= 0.85f ? \"Peak\" : v >= 0.65f ? \"High\" : \"Nominal\");\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "  float v = ig_get(c, ((sig_t *)u)->load);\n"
    "  return v >= 0.85f ? IG_TONE_DANGER\n"
    "       : (v >= 0.65f ? IG_TONE_WARNING : IG_TONE_SUCCESS);\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  sig_t *s = STATE(ctx, sig_t);\n"
    "  s->load = ig_tsig_f32(ctx, 0.40f);\n"
    "  MOUNT(ctx, root) {\n"
    "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
    "      TEXT(\"GPU Budget\", .role = IG_TYPE_SMALL);\n"
    "      BADGE(.label_sig = ig_memo_str(ctx, fmt_st, s),\n"
    "        .tone_sig = ig_memo_i32(ctx, calc_tone, s));\n"
    "    }\n"
    "    PROGRESS_BAR(.label = \"Frame Headroom\",\n"
    "      .value = s->load.sig, .tone = IG_TONE_ACCENT);\n"
    "    ROW(.gap = rem(0.5f), .wrap = true) {\n"
    "      BUTTON(.label = \"Boost +10%\",\n"
    "        .variant = IG_BTN_SOLID, .on_click = on_boost, .ud = s);\n"
    "      BUTTON(.label = \"Reset 40%\",\n"
    "        .variant = IG_BTN_SURFACE, .on_click = on_reset, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}";

static const char k_home_play_grid_src[] =
    "#include <igni/short.h>\n"
    "typedef struct { ig_sig_bool_t hi; ig_node_t cards[4]; } grid_t;\n"
    "\n"
    "static void sync_cards(ig_ctx_t *ctx, void *ud) {\n"
    "  grid_t *s = ud;\n"
    "  bool on = ig_get(ctx, s->hi);\n"
    "  for (int i = 0; i < 4; i++) {\n"
    "    ig_color_tok_t t = (on && (i == 0 || i == 3))\n"
    "      ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;\n"
    "    ig_node_set_bg_tok(ctx, s->cards[i], t);\n"
    "  }\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  grid_t *s = STATE(ctx, grid_t);\n"
    "  s->hi = ig_tsig_bool(ctx, true);\n"
    "  static const char *k[4] = { \"FPS\", \"VRAM\", \"CPU\", \"MSAA\" };\n"
    "  static const char *v[4] = { \"144 Hz\", \"0 MiB\", \"0%\", \"4x\" };\n"
    "  MOUNT(ctx, root) {\n"
    "    TOGGLE(.label = \"Highlight Active\", .checked = s->hi.sig);\n"
    "    GRID(.cols = \"1fr 1fr\", .gap = rem(0.55f)) {\n"
    "      for (int i = 0; i < 4; i++) {\n"
    "        BOX(.layout = { .pad = pad_xy_rem(0.7f, 0.5f) },\n"
    "            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED,\n"
    "                        .radius_rem = 0.45f }) {\n"
    "          s->cards[i] = ig_builder_parent(ctx);\n"
    "          TEXT(k[i], .role = IG_TYPE_SMALL,\n"
    "            .monospace = true, .fg_tok = IG_TOK_FG_SECONDARY);\n"
    "          TEXT(v[i], .role = IG_TYPE_H3, .monospace = true);\n"
    "        }\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  ig_effect_create(ctx, sync_cards, s);\n"
    "}";

typedef struct {
    site_app_t *app;
    ig_sig_t   preset_sig;
    ig_sig_t   wide_sig;
    ig_sig_t   code_open_sig;
    ig_sig_t   code_toggle_lbl_sig;
    ig_sig_t   active_file_sig;
    ig_sig_t   status_hint_sig;
    ig_sig_t   lp_str;
    ig_node_t  frame_box;
    ig_node_t  editor;
    ig_node_t  status_lbl;
    ig_node_t  code_toggle_btn;
    ig_node_t  tab_btns[HOME_PLAY_PRESET_COUNT];
    ig_node_t  tab_dots[HOME_PLAY_PRESET_COUNT];
    ig_node_t  tab_lbls[HOME_PLAY_PRESET_COUNT];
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
    ig_sig_t clicks, load;
} home_play_demo_t;

static void home_play_demo_on_pulse(ig_ev_t *ev, void *ud) {
    home_play_demo_t *s = (home_play_demo_t *)ud;
    int32_t n = ig_sig_get_i32(ev->ctx, s->clicks);
    ig_sig_set_i32(ev->ctx, s->clicks, n + 1);
}

static void home_play_demo_fmt_cnt(ig_ctx_t *ctx, ig_str_buf_t *b, void *ud) {
    home_play_demo_t *s = (home_play_demo_t *)ud;
    ig_str_fmt(b, "%d", (int)ig_sig_get_i32(ctx, s->clicks));
}

static void home_play_default_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_demo_t *s = (home_play_demo_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_demo_t));
    if (!s) return;
    s->clicks = ig_sig_i32(ctx, 0);
    s->load   = ig_sig_f32(ctx, 0.64f);
    IG_MOUNT(ctx, root) {
        IG_SLIDER(&(ig_slider_t){
            .label = "Target Load", .value = s->load, .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
        });
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}
        IG_ROW(&(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = ig_rem(0.75f), .wrap = true, .w = ig_pct(100.0f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f) }) {
                IG_TEXT("PULSE COUNTER", &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true,
                });
                IG_TEXT_BIND(ig_memo_str(ctx, home_play_demo_fmt_cnt, s), &(ig_text_t){
                    .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY,
                    .monospace = true, .fixed_box = true,
                });
            }
            IG_BUTTON(&(ig_btn_t){
                .label = "Pulse +1", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_SOLID, .on_click = home_play_demo_on_pulse, .ud = s,
            });
        }
    }
}

/* ── Preset 1 Native Preview: live_signal.c ── */
typedef struct {
    ig_sig_t load;
} home_play_sig_demo_t;

static const char *home_play_sig_label(float v) {
    return v >= 0.85f ? "Peak" : (v >= 0.65f ? "High" : "Nominal");
}

static void home_play_sig_on_boost(ig_ev_t *ev, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    float next = ig_sig_get_f32(ev->ctx, s->load) + 0.10f;
    if (next > 1.0f) next = 1.0f;
    ig_sig_set_f32(ev->ctx, s->load, next);
}

static void home_play_sig_on_reset(ig_ev_t *ev, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    ig_sig_set_f32(ev->ctx, s->load, 0.40f);
}

static void home_play_sig_fmt_st(ig_ctx_t *ctx, ig_str_buf_t *b, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    ig_str_fmt(b, "%s", home_play_sig_label(ig_sig_get_f32(ctx, s->load)));
}

static int32_t home_play_sig_calc_tone(ig_ctx_t *ctx, void *ud) {
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ud;
    float v = ig_sig_get_f32(ctx, s->load);
    if (v >= 0.85f) return (int32_t)IG_TONE_DANGER;
    return (int32_t)(v >= 0.65f ? IG_TONE_WARNING : IG_TONE_SUCCESS);
}

static void home_play_signal_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_sig_demo_t *s = (home_play_sig_demo_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_sig_demo_t));
    if (!s) return;
    s->load = ig_sig_f32(ctx, 0.40f);
    IG_MOUNT(ctx, root) {
        IG_ROW(&(ig_row_t){
            .w = ig_pct(100.0f), .wrap = true, .align_x = IG_SPACE_BETWEEN, .gap = ig_rem(0.50f),
        }) {
            IG_TEXT("GPU Budget", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
            });
            IG_BADGE(&(ig_badge_t){
                .label_sig = ig_memo_str(ctx, home_play_sig_fmt_st, s),
                .tone_sig  = ig_memo_i32(ctx, home_play_sig_calc_tone, s),
            });
        }
        IG_PROGRESS_BAR(&(ig_progress_t){
            .label = "Frame Headroom", .value = s->load, .tone = IG_TONE_ACCENT,
        });
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){
                .label = "Boost +10%", .variant = IG_BTN_SOLID,
                .on_click = home_play_sig_on_boost, .ud = s,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Reset 40%", .variant = IG_BTN_SURFACE,
                .on_click = home_play_sig_on_reset, .ud = s,
            });
        }
    }
}

/* ── Preset 2 Native Preview: layout_grid.c ── */
typedef struct {
    ig_sig_t  hi;
    ig_node_t cards[4];
} home_play_grid_demo_t;

static void home_play_grid_sync(ig_ctx_t *ctx, void *ud) {
    home_play_grid_demo_t *s = (home_play_grid_demo_t *)ud;
    bool on = ig_sig_get_bool(ctx, s->hi);
    for (int i = 0; i < 4; i++) {
        if (!ig_node_is_alive(ctx, s->cards[i])) continue;
        ig_color_tok_t tok = (on && (i == 0 || i == 3))
            ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_ELEVATED;
        ig_node_set_bg_tok(ctx, s->cards[i], tok);
    }
}

static void home_play_grid_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_grid_demo_t *s = (home_play_grid_demo_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_grid_demo_t));
    if (!s) return;
    s->hi = ig_sig_bool(ctx, true);
    static const char *const k_lbl[4] = { "FPS", "VRAM", "CPU", "MSAA" };
    static const char *const k_val[4] = { "144 Hz", "0 MiB", "0%", "4x" };
    IG_MOUNT(ctx, root) {
        IG_TOGGLE_SWITCH(&(ig_switch_t){
            .label = "Highlight Active", .checked = s->hi,
        });
        IG_GRID(&(ig_grid_t){ .cols = "1fr 1fr", .gap = ig_rem(0.55f) }) {
            for (int i = 0; i < 4; i++) {
                IG_BOX(&(ig_box_t){
                    .layout = { .pad = ig_pad_xy_rem(0.70f, 0.50f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.50f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                }) {
                    s->cards[i] = ig_builder_parent(ctx);
                    IG_TEXT(k_lbl[i], &(ig_text_t){
                        .role = IG_TYPE_SMALL, .monospace = true, .fg_tok = IG_TOK_FG_SECONDARY,
                    });
                    IG_TEXT(k_val[i], &(ig_text_t){
                        .role = IG_TYPE_H3, .monospace = true, .fg_tok = IG_TOK_FG_PRIMARY,
                    });
                }
            }
        }
    }
    (void)ig_effect_create(ctx, home_play_grid_sync, s);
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

static uint32_t home_play_doc_lines(const ig_ctx_t *ctx, ig_doc_t doc) {
    if (!ctx || !ig_doc_is_alive(ctx, doc)) return 0u;
    uint32_t n = ig_doc_line_count(ctx, doc);
    if (n > 1u) {
        uint32_t ls = 0u, le = 0u;
        if (ig_doc_line_range(ctx, doc, n - 1u, &ls, &le) && ls == le) {
            n--;
        }
    }
    return n;
}

static void home_play_sync_toggle_lbl(ig_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !rt->app || !ig_sig_is_alive(ctx, rt->code_toggle_lbl_sig)) return;
    bool open = ig_sig_is_alive(ctx, rt->code_open_sig)
              ? ig_sig_get_bool(ctx, rt->code_open_sig) : false;
    char buf[64];
    if (open) {
        snprintf(buf, sizeof(buf), "Hide C11 source \xE2\x96\xB4");
    } else {
        uint32_t lines = home_play_doc_lines(ctx, rt->app->home_play_doc);
        snprintf(buf, sizeof(buf), "View C11 source (%u %s) \xE2\x96\xBE",
                 (unsigned)lines, lines == 1u ? "line" : "lines");
    }
    ig_sig_set_str(ctx, rt->code_toggle_lbl_sig, buf);
    if (ig_node_is_alive(ctx, rt->code_toggle_btn)) {
        ig_a11y_set_states(ctx, rt->code_toggle_btn, IG_A11Y_STATE_EXPANDED, open);
    }
}

static void home_play_toggle_code(ig_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !ig_sig_is_alive(ctx, rt->code_open_sig)) return;
    bool next = !ig_sig_get_bool(ctx, rt->code_open_sig);
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, rt->code_open_sig, next);
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_code_toggle_click(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    home_play_toggle_code(ev->ctx, (home_play_rt_t *)ud);
}

static void home_play_on_code_toggle_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_play_toggle_code(ev->ctx, (home_play_rt_t *)ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_play_on_doc_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app || rt->suppress_change) return;
    site_app_t *app = rt->app;
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->home_play_status, "Modified");
        ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_WARNING);
        if (ig_sig_is_alive(ctx, rt->status_hint_sig)) {
            ig_sig_set_str(ctx, rt->status_hint_sig,
                            "Edits ready \xE2\x80\x94 click Compile & Run (or Ctrl+Enter) to hot-swap the live preview.");
        }
        if (ig_sig_is_alive(ctx, rt->lp_str)) {
            ig_sig_set_str(ctx, rt->lp_str, k_home_play_default_cue);
        }
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                        double compile_ms, uint32_t bin_bytes,
                                        uint32_t lint_warnings, const char *diag, void *ud) {
    (void)lint_warnings;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !app) return;

    bool has_rt = (rt != NULL && ig_sig_is_alive(ctx, rt->status_hint_sig));
    char status[96];
    char hint[144];
    char cue[48];

    if (ok) {
        (void)ig_layout_solve(ctx, app->win);
        app->home_layout_base = ig_layout_stats(ctx).layout_pass_count;

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, app->win, &rep);
        uint32_t preview_issues = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (site_studio_node_in_subtree(ctx, rep.issues[i].node, app->home_play_preview_root)) {
                preview_issues++;
            }
        }
        ig_audit_report_free(&rep);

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
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->home_play_status, status);
            ig_sig_set_i32(ctx, app->home_play_tone,
                            (int32_t)(preview_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_WARNING));
            ig_sig_set_str(ctx, app->home_play_telemetry, cue);
            ig_sig_set_bool(ctx, app->home_play_has_err, false);
            ig_sig_set_str(ctx, app->home_play_diag, "");
            if (has_rt) {
                ig_sig_set_str(ctx, rt->status_hint_sig, hint);
                ig_sig_set_str(ctx, rt->lp_str, cue);
            }
        }
    } else {
        if (rt) {
            rt->pending_ev = false;
            rt->dragging   = false;
        }
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->home_play_status, "Build failed");
            ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_DANGER);
            ig_sig_set_bool(ctx, app->home_play_has_err, true);
            ig_sig_set_str(ctx, app->home_play_diag,
                            (diag && diag[0]) ? diag : "Compilation failed.");
            if (has_rt) {
                ig_sig_set_str(ctx, rt->status_hint_sig,
                                "Build failed \xE2\x80\x94 fix the error shown in the preview pane and try again.");
                ig_sig_set_str(ctx, rt->lp_str, "Ctrl+Enter to retry");
            }
        }
    }
}

static void home_play_trigger_compile(ig_ctx_t *ctx, home_play_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (!ig_doc_is_alive(ctx, app->home_play_doc)) return;
    if (!ig_node_is_alive(ctx, app->home_play_preview_root)) return;

    ig_str_buf_t src;
    ig_str_buf_init(&src, ig_alloc_default());
    if (!ig_doc_get_text(ctx, app->home_play_doc, &src)) {
        ig_str_buf_free(&src);
        return;
    }

    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->home_play_status, "Compiling...");
        ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_bool(ctx, app->home_play_has_err, false);
        if (ig_sig_is_alive(ctx, rt->status_hint_sig)) {
#ifdef __wasm__
            ig_sig_set_str(ctx, rt->status_hint_sig, "Compiling live to WebAssembly...");
#else
            ig_sig_set_str(ctx, rt->status_hint_sig, "Compiling C11 source natively...");
#endif
        }
    }

    site_studio_compile_and_mount(ctx, app, app->home_play_host_scope, app->home_play_preview_root,
                                  ig_str_buf_cstr(&src), src.len,
                                  home_play_on_compile_result, rt);
    ig_str_buf_free(&src);
}

static void home_play_on_compile_click(ig_ev_t *ev, void *ud) {
    home_play_trigger_compile(ev->ctx, (home_play_rt_t *)ud);
}

static void home_play_apply_preset(ig_ctx_t *ctx, home_play_rt_t *rt, int32_t idx) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (idx < 0 || (uint32_t)idx >= HOME_PLAY_PRESET_COUNT) idx = 0;
    const home_play_preset_t *pr = &k_home_play_presets[(uint32_t)idx];

    if (ig_doc_is_alive(ctx, app->home_play_doc)) {
        rt->suppress_change = true;
        ig_doc_set_text(ctx, app->home_play_doc, pr->src, strlen(pr->src));
        ig_doc_set_cursor(ctx, app->home_play_doc, 0u, false);
        rt->suppress_change = false;
    }
    if (ig_node_is_alive(ctx, app->home_play_editor_node)) {
        ig_node_set_scroll(ctx, app->home_play_editor_node, 0.0f, 0.0f);
    }
    rt->pending_ev = false;
    rt->dragging   = false;

    site_studio_mount_native_fn(ctx, app, app->home_play_host_scope,
                                app->home_play_preview_root, pr->native_mount);
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->preset_sig, idx);
        ig_sig_set_str(ctx, rt->active_file_sig, pr->filename);
        ig_sig_set_str(ctx, app->home_play_status, "Live");
        ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_ACCENT);
        ig_sig_set_str(ctx, app->home_play_telemetry, "WCAG 2.2 AA");
        ig_sig_set_bool(ctx, app->home_play_has_err, false);
        ig_sig_set_str(ctx, app->home_play_diag, "");
        ig_sig_set_str(ctx, rt->status_hint_sig, k_home_play_default_hint);
        ig_sig_set_str(ctx, rt->lp_str, k_home_play_default_cue);
        home_play_sync_toggle_lbl(ctx, rt);
    }
}

static void home_play_on_tab_click(ig_ev_t *ev, void *ud) {
    home_play_tab_ud_t *tu = (home_play_tab_ud_t *)ud;
    if (!ev || !ev->ctx || !tu || !tu->rt) return;
    home_play_apply_preset(ev->ctx, tu->rt, tu->idx);
}

static void home_play_on_tab_key(ig_ev_t *ev, void *ud) {
    home_play_tab_ud_t *tu = (home_play_tab_ud_t *)ud;
    if (!ev || !ev->ctx || !tu || !tu->rt) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_play_apply_preset(ev->ctx, tu->rt, tu->idx);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    } else if (ev->key == IG_KEY_LEFT || ev->key == IG_KEY_RIGHT) {
        int32_t cur = ig_sig_get_i32(ev->ctx, tu->rt->preset_sig);
        int32_t next = (cur + (ev->key == IG_KEY_RIGHT ? 1 : (int32_t)HOME_PLAY_PRESET_COUNT - 1))
                     % (int32_t)HOME_PLAY_PRESET_COUNT;
        home_play_apply_preset(ev->ctx, tu->rt, next);
        if (ig_node_is_alive(ev->ctx, tu->rt->tab_btns[next])) {
            ig_focus_set(ev->ctx, tu->rt->tab_btns[next]);
        }
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_play_on_reset(ig_ev_t *ev, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ev || !ev->ctx || !rt) return;
    int32_t idx = ig_sig_is_alive(ev->ctx, rt->preset_sig)
                ? ig_sig_get_i32(ev->ctx, rt->preset_sig) : 0;
    home_play_apply_preset(ev->ctx, rt, idx);
}

static void home_play_on_key_capture(ig_ev_t *ev, void *ud) {
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        home_play_trigger_compile(ev->ctx, (home_play_rt_t *)ud);
    }
}

static void home_play_mount_diag(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .max_w = ig_rem(26.0f),
                        .max_h = ig_rem(7.5f), .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.65f, 0.45f), .align_y = IG_STRETCH,
                        .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f, .inner_rim = 0.12f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_px(3.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_DANGER_FG, .radius_rem = 0.15f },
            }) {}
            IG_TEXT_BIND(app->home_play_diag, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY,
                .monospace = true, .wrap = true, .selectable = true,
            });
        }
    }
}

static void home_status_dot_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    int32_t tone = ig_sig_get_i32(ctx, app->home_play_tone);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ig_color_tok_t dot_tok = IG_TOK_ACCENT;
    ig_color_tok_t fg_tok  = IG_TOK_ACCENT_FG;
    if (tone == (int32_t)IG_TONE_SUCCESS) {
        dot_tok = IG_TOK_SUCCESS_FG;
        fg_tok  = IG_TOK_SUCCESS_FG;
    } else if (tone == (int32_t)IG_TONE_WARNING) {
        dot_tok = IG_TOK_WARNING_FG;
        fg_tok  = IG_TOK_WARNING_FG;
    } else if (tone == (int32_t)IG_TONE_DANGER) {
        dot_tok = IG_TOK_DANGER_FG;
        fg_tok  = IG_TOK_DANGER_FG;
    }
    if (ig_node_is_alive(ctx, app->home_play_status_dot)) {
        ig_node_set_bg_tok(ctx, app->home_play_status_dot, dot_tok);
    }
    if (ig_node_is_alive(ctx, rt->status_lbl)) {
        ig_node_set_fg_tok(ctx, rt->status_lbl, fg_tok);
    }
}

static void home_play_tabs_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !ig_sig_is_alive(ctx, rt->preset_sig)) return;
    int32_t active = ig_sig_get_i32(ctx, rt->preset_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        bool sel = ((int32_t)i == active);
        if (ig_node_is_alive(ctx, rt->tab_btns[i])) {
            ig_style_t st = *ig_node_get_style(ctx, rt->tab_btns[i]);
            st.bg_kind = sel ? IG_BG_SOLID : IG_BG_NONE;
            st.bg_tok  = sel ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE;
            ig_node_set_style(ctx, rt->tab_btns[i], &st);
            ig_a11y_set_states(ctx, rt->tab_btns[i], IG_A11Y_STATE_SELECTED, sel);
        }
        if (ig_node_is_alive(ctx, rt->tab_dots[i])) {
            ig_display_t want = sel ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            if (ig_node_get_layout(ctx, rt->tab_dots[i])->display != want) {
                ig_node_set_display(ctx, rt->tab_dots[i], want);
            }
        }
        if (ig_node_is_alive(ctx, rt->tab_lbls[i])) {
            ig_node_set_fg_tok(ctx, rt->tab_lbls[i],
                                sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY);
        }
    }
}

static void home_play_layout_sync(ig_ctx_t *ctx, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !ig_node_is_alive(ctx, rt->frame_box)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float w_rem = ig_node_bp_width_rem(ctx, rt->frame_box);
    int32_t wide = (w_rem + 1e-3f >= 52.0f) ? 1 : 0;
    if (wide == rt->last_wide) return;
    rt->last_wide = wide;
    if (ig_sig_is_alive(ctx, rt->wide_sig)) {
        ig_sig_set_bool(ctx, rt->wide_sig, wide != 0);
    }
}

static void home_play_lp_set(ig_ctx_t *ctx, home_play_rt_t *rt, uint64_t delta) {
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
    IG_BATCH(ctx) {
        if (ig_sig_is_alive(ctx, rt->lp_str)) {
            ig_sig_set_str(ctx, rt->lp_str, cue);
        }
        if (ig_sig_is_alive(ctx, rt->status_hint_sig)) {
            ig_sig_set_str(ctx, rt->status_hint_sig, hint);
        }
    }
}

static void home_play_lp_on_ev(ig_ev_t *ev, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->app) return;
    if (ev->type == IG_EV_POINTER_DOWN) {
        rt->dragging = true;
    } else if (ev->type == IG_EV_POINTER_UP) {
        rt->dragging = false;
    } else if (ev->type == IG_EV_POINTER_MOVE && !rt->dragging) {
        return;
    }
    if (!ig_node_is_alive(ev->ctx, rt->app->home_play_preview_root)) return;
    if (ig_node_eq(ev->target, rt->app->home_play_preview_root)) return;
    uint8_t dm = ig_node_dirty_mask(ev->ctx, rt->app->home_play_preview_root);
    if ((dm & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u) {
        rt->ev_base    = ig_layout_stats(ev->ctx).layout_pass_count;
        rt->pending_ev = true;
    } else {
        rt->pending_ev = false;
        home_play_lp_set(ev->ctx, rt, 0u);
    }
}

static void home_play_lp_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->pending_ev) return;
    /* ig_node_on_layout fires right before ig_layout_solve increments layout_pass_count */
    uint64_t cur   = ig_layout_stats(ctx).layout_pass_count + 1u;
    uint64_t delta = (cur >= rt->ev_base) ? (cur - rt->ev_base) : 1u;
    rt->pending_ev = false;
    home_play_lp_set(ctx, rt, delta);
}

static void home_play_branch_cleanup(void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!rt || !rt->app || !rt->app->ctx) return;
    site_app_t *app = rt->app;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IG_NODE_NULL;
    app->home_play_preview_root = IG_NODE_NULL;
    app->home_play_status_dot   = IG_NODE_NULL;
    app->home_play_host_scope   = IG_SCOPE_NULL;
    rt->editor                  = IG_NODE_NULL;
    rt->status_lbl              = IG_NODE_NULL;
    rt->code_toggle_btn         = IG_NODE_NULL;
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        rt->tab_btns[i] = IG_NODE_NULL;
        rt->tab_dots[i] = IG_NODE_NULL;
        rt->tab_lbls[i] = IG_NODE_NULL;
    }
}

static void home_play_mount_tabs(ig_ctx_t *ctx, home_play_rt_t *rt) {
    int32_t cur = ig_sig_is_alive(ctx, rt->preset_sig) ? ig_sig_get_i32(ctx, rt->preset_sig) : 0;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.25f),
                    .align_y = IG_CENTER, .wrap = true },
        .role   = IG_A11Y_ROLE_TABLIST,
        .a11y_label = "Playground C11 source files",
    }) {
        for (uint32_t ti = 0u; ti < HOME_PLAY_PRESET_COUNT; ti++) {
            bool active = ((int32_t)ti == cur);
            ig_node_t tbtn = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.65f, 0.25f),
                            .min_h = ig_rem(2.05f), .cursor = IG_CURSOR_POINTER,
                            .no_shrink = true },
                .style  = { .bg_tok = active ? IG_TOK_SURFACE_ELEVATED : IG_TOK_NONE,
                            .radius_rem = 0.35f },
                .role   = IG_A11Y_ROLE_TAB,
                .a11y_label = k_home_play_presets[ti].a11y_label,
            });
            ig_a11y_set_states(ctx, tbtn, IG_A11Y_STATE_FOCUSABLE, true);
            ig_a11y_set_states(ctx, tbtn, IG_A11Y_STATE_SELECTED, active);
            IG_INTO(tbtn) {
                ig_node_t tdot = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_rem(0.42f), .h = ig_rem(0.42f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.25f },
                });
                if (!active) ig_node_set_display(ctx, tdot, IG_DISPLAY_NONE);
                ig_node_t tlbl = IG_TEXT(k_home_play_presets[ti].filename, &(ig_text_t){
                    .role = IG_TYPE_CODE_SM,
                    .fg_tok = active ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                    .monospace = true, .non_selectable = true,
                });
                rt->tab_btns[ti] = tbtn;
                rt->tab_dots[ti] = tdot;
                rt->tab_lbls[ti] = tlbl;
            }
            home_play_tab_ud_t *tu =
                (home_play_tab_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_tab_ud_t));
            if (tu) {
                tu->rt  = rt;
                tu->idx = (int32_t)ti;
                ig_node_on(ctx, tbtn, IG_EV_CLICK,    false, home_play_on_tab_click, tu);
                ig_node_on(ctx, tbtn, IG_EV_KEY_DOWN, false, home_play_on_tab_key,   tu);
            }
        }
    }
}

static void home_play_mount_actions(ig_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .wrap = true }) {
        ig_node_t rst_btn = IG_BUTTON(&(ig_btn_t){
            .label = "Reset",
            .a11y_label = "Reset Home C11 playground to default",
            .variant = IG_BTN_GHOST,
            .on_click = home_play_on_reset, .ud = rt,
        });
        {
            ig_layout_in_t rli = *ig_node_get_layout(ctx, rst_btn);
            rli.pad   = ig_pad_xy_rem(0.50f, 0.20f);
            rli.min_h = ig_rem(2.05f);
            ig_node_set_layout(ctx, rst_btn, &rli);
            ig_node_t rlbl = ig_node_last_child(ctx, rst_btn);
            if (ig_node_is_alive(ctx, rlbl) && ig_node_kind(ctx, rlbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, rlbl, IG_TYPE_SMALL, IG_TOK_FG_SECONDARY,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }

        /* Co-located Live / Modified / Compile-Speed Pill right next to Compile & Run */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                        .gap = ig_rem(0.35f), .pad = ig_pad_xy_rem(0.58f, 0.20f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 9.0f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_rem(0.38f), .h = ig_rem(0.38f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
            }) {
                app->home_play_status_dot = ig_builder_parent(ctx);
            }
            rt->status_lbl = IG_TEXT_BIND(app->home_play_status, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .no_shrink = true,
            });
        }

        ig_node_t cmp_btn = IG_BUTTON(&(ig_btn_t){
            .label = "Compile & Run",
            .a11y_label = "Compile and run Home C11 playground (Ctrl+Enter)",
            .icon = IG_ICON_PLAY,
            .variant = IG_BTN_SOLID,
            .on_click = home_play_on_compile_click, .ud = rt,
        });
        {
            ig_layout_in_t cli = *ig_node_get_layout(ctx, cmp_btn);
            cli.pad   = ig_pad_xy_rem(0.60f, 0.20f);
            cli.min_h = ig_rem(2.05f);
            ig_node_set_layout(ctx, cmp_btn, &cli);
            ig_node_t clbl = ig_node_last_child(ctx, cmp_btn);
            if (ig_node_is_alive(ctx, clbl) && ig_node_kind(ctx, clbl) == IG_NODE_TEXT) {
                ig_node_set_text_style(ctx, clbl, IG_TYPE_SMALL, IG_TOK_SURFACE_BASE,
                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
            }
        }
    }
}

static void home_play_mount_editor_pane(ig_ctx_t *ctx, home_play_rt_t *rt, float h_rem) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
    }) {
        app->home_play_editor_node = IG_CODE_EDITOR(&(ig_editor_t){
            .doc          = app->home_play_doc,
            .lang         = IG_LANG_C11,
            .line_numbers = true,
            .compact      = true,
            .flush        = true,
            .wrap         = true,
            .w            = ig_pct(100.0f),
            .h            = ig_rem(h_rem),
            .on_change    = home_play_on_doc_change,
            .ud           = rt,
            .a11y_label   = "Home inline C11 playground editor",
        });
        rt->editor = app->home_play_editor_node;
    }
}

static void home_play_mount_preview_stage(ig_ctx_t *ctx, home_play_rt_t *rt, bool narrow) {
    site_app_t *app = rt->app;
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .pad = narrow ? ig_pad_xy_rem(0.95f, 1.05f) : ig_pad_xy_rem(1.35f, 1.25f),
                    .gap = ig_rem(0.75f), .clip_overflow = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f },
    }) {
        ig_shader_t dots_sh = site_stage_dots_register(ctx);
        if (!ig_shader_is_null(dots_sh)) {
            ig_node_t dots_cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader     = dots_sh,
                .w          = ig_pct(100.0f),
                .h          = ig_pct(100.0f),
                .a11y_label = "Preview stage dot grid",
            });
            ig_layout_in_t dli = *ig_node_get_layout(ctx, dots_cv);
            dli.pos     = IG_POS_ABSOLUTE;
            dli.inset_x = ig_px(0.0f);
            dli.inset_y = ig_px(0.0f);
            ig_node_set_layout(ctx, dots_cv, &dli);
            ig_node_set_pointer_events(ctx, dots_cv, IG_PE_NONE);
            ig_a11y_set_role(ctx, dots_cv, IG_A11Y_ROLE_NONE);
        }

        app->home_play_preview_root = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                        .max_w = ig_rem(26.0f), .pad = ig_pad_rem(1.25f),
                        .gap = ig_rem(0.85f), .clip_overflow = true,
                        .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD,
                        .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.75f,
                        .elev = IG_ELEV_2, .inner_rim = 0.145f },
            .role   = IG_A11Y_ROLE_REGION,
            .a11y_label = "Home live C11 preview",
        });
        ig_node_set_portal_root(ctx, app->home_play_preview_root, true);
        IG_SHOW(app->home_play_has_err, home_play_mount_diag, NULL, app);
    }
}

static void home_play_finish_branch(ig_ctx_t *ctx, home_play_rt_t *rt) {
    site_app_t *app = rt->app;
    app->home_play_host_scope = ig_scope_current(ctx);
    if (!ig_node_is_null(app->home_play_preview_root)) {
        ig_node_on_layout(ctx, app->home_play_preview_root, home_play_lp_on_layout, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_DOWN, false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_MOVE, false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_POINTER_UP,   false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_CLICK,        false, home_play_lp_on_ev, rt);
        ig_node_on(ctx, app->home_play_preview_root, IG_EV_KEY_DOWN,     false, home_play_lp_on_ev, rt);
    }
    (void)ig_effect_create(ctx, home_play_tabs_sync, rt);
    (void)ig_effect_create(ctx, home_status_dot_sync, rt);

    int32_t idx = ig_sig_is_alive(ctx, rt->preset_sig) ? ig_sig_get_i32(ctx, rt->preset_sig) : 0;
    if (idx < 0 || (uint32_t)idx >= HOME_PLAY_PRESET_COUNT) idx = 0;
    site_studio_mount_native_fn(ctx, app, app->home_play_host_scope,
                                app->home_play_preview_root,
                                k_home_play_presets[(uint32_t)idx].native_mount);
}

static void home_play_mount_wide(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    ig_on_cleanup(ctx, home_play_branch_cleanup, rt);

    IG_MOUNT(ctx, parent) {
        /* Unified Top Chrome Bar: File Tabs Left | Reset + Status Pill + Compile & Run Right */
        IG_ROW(&(ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .wrap = true, .gap = ig_rem(0.50f), .w = ig_pct(100.0f),
            .pad = ig_pad_xy_rem(0.90f, 0.50f),
        }) {
            home_play_mount_tabs(ctx, rt);
            home_play_mount_actions(ctx, rt);
        }

        /* 1px Top Hairline */
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Middle Split: 1.52fr 1fr with 1px BORDER_SUBTLE vertical hairline gap */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {
            IG_GRID(&(ig_grid_t){
                .cols = "1.52fr 1fr",
                .gap  = ig_px(1.0f),
            }) {
                home_play_mount_editor_pane(ctx, rt, 35.5f);
                home_play_mount_preview_stage(ctx, rt, false);
            }
        }
    }

    home_play_finish_branch(ctx, rt);
}

static void home_play_mount_narrow(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    home_play_rt_t *rt = (home_play_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    ig_on_cleanup(ctx, home_play_branch_cleanup, rt);
    bool open = ig_sig_is_alive(ctx, rt->code_open_sig)
              ? ig_sig_get_bool(ctx, rt->code_open_sig) : false;

    IG_MOUNT(ctx, parent) {
        /* 1. Live Interactive Preview FIRST on small screens */
        home_play_mount_preview_stage(ctx, rt, true);

        /* 1px Hairline */
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* 2. Full-Width Collapsible Source Toggle Bar */
        ig_node_t tgl = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .min_h = ig_rem(2.40f),
                        .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true,
                        .gap = ig_rem(0.45f), .pad = ig_pad_xy_rem(0.95f, 0.45f),
                        .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
            .role   = IG_A11Y_ROLE_BUTTON,
            .a11y_label = "Toggle C11 source editor",
        });
        ig_a11y_set_states(ctx, tgl, IG_A11Y_STATE_FOCUSABLE, true);
        ig_a11y_set_states(ctx, tgl, IG_A11Y_STATE_EXPANDED, open);
        rt->code_toggle_btn = tgl;
        IG_INTO(tgl) {
            IG_TEXT_BIND(rt->code_toggle_lbl_sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                .monospace = true, .wrap = true, .non_selectable = true,
            });
            IG_TEXT_BIND(rt->active_file_sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                .monospace = true, .non_selectable = true,
            });
        }
        ig_node_on(ctx, tgl, IG_EV_CLICK,    false, home_play_on_code_toggle_click, rt);
        ig_node_on(ctx, tgl, IG_EV_KEY_DOWN, false, home_play_on_code_toggle_key,   rt);

        /* 3. Collapsible Code Drawer (Tabs + Reset/Status/Compile & Run + Soft-Wrapped Editor) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
            .style  = { .visible_sig = rt->code_open_sig },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}

            IG_ROW(&(ig_row_t){
                .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .wrap = true, .gap = ig_rem(0.50f), .w = ig_pct(100.0f),
                .pad = ig_pad_xy_rem(0.90f, 0.50f),
            }) {
                home_play_mount_tabs(ctx, rt);
                home_play_mount_actions(ctx, rt);
            }

            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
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
    app->home_play_editor_node  = IG_NODE_NULL;
    app->home_play_preview_root = IG_NODE_NULL;
    app->home_play_status_dot   = IG_NODE_NULL;
    app->home_play_host_scope   = IG_SCOPE_NULL;
}

typedef struct {
    site_app_t *app;
    ig_node_t  hero_glass;
    ig_node_t  motion_btn;
} home_hero_rt_t;

static void home_bg_on_toggle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    bool cur = ig_sig_get_bool(ev->ctx, app->bg_anim_sig);
    ig_sig_set_bool(ev->ctx, app->bg_anim_sig, !cur);
}

static void home_hero_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_hero_rt_t *rt = (home_hero_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool anim_on = ig_sig_get_bool(ctx, rt->app->bg_anim_sig);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    if (!tok) return;

    if (ig_node_is_alive(ctx, rt->hero_glass)) {
        ig_rgba_t base = th ? th->bg_card : tok->surface_card;
        ig_node_set_bg_color(ctx, rt->hero_glass,
                              ig_rgba_a(base, tok->is_dark ? 0.52f : 0.80f));
    }
    if (ig_node_is_alive(ctx, rt->motion_btn)) {
        bool running = anim_on && !ig_calm_motion(ctx);
        ig_a11y_set_label(ctx, rt->motion_btn,
                           running ? "Pause ambient backdrop drift" : "Enable gentle ambient backdrop drift");
        ig_node_t ic = ig_node_first_child(ctx, rt->motion_btn);
        if (ig_node_is_alive(ctx, ic) && ig_node_kind(ctx, ic) == IG_NODE_ICON) {
            ig_node_set_icon(ctx, ic, running ? IG_ICON_PAUSE : IG_ICON_PLAY,
                              0.75f, IG_TOK_FG_SECONDARY, ig_rgba(0, 0, 0, 0));
        }
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t   scroll_node;
    ig_node_t   outer_col;
    ig_node_t   hero_glass;
    ig_node_t   eyebrow_pill;
    ig_node_t   sb_link;
    ig_node_t   hero_title_col;
    ig_node_t   editorial_col;
    ig_node_t   cli_card;
    ig_node_t   agents_card;
    ig_node_t   footer_row;
    ig_node_t   section_h2[4];
    bool        is_compact;
} home_bp_rt_t;

static void home_bp_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_bp_rt_t *rt = (home_bp_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !ig_node_is_alive(ctx, rt->scroll_node)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->scroll_node) <= IG_BP_SM);
    if (compact == rt->is_compact) return;
    rt->is_compact = compact;

    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->scroll_node);
        li.pad = compact ? ig_pad_trbl_rem(1.0f, 0.55f, 2.0f, 0.55f)
                         : ig_pad_trbl_rem(2.0f, 1.50f, 3.25f, 1.50f);
        ig_node_set_layout(ctx, rt->scroll_node, &li);
    }
    if (ig_node_is_alive(ctx, rt->outer_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->outer_col);
        li.gap_x = ig_rem(compact ? 2.0f : 3.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->outer_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->hero_glass)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->hero_glass);
        li.pad   = compact ? ig_pad_xy_rem(1.10f, 1.45f)
                           : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f);
        li.gap_x = ig_rem(compact ? 0.95f : 1.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->hero_glass, &li);
    }
    if (ig_node_is_alive(ctx, rt->eyebrow_pill)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->eyebrow_pill);
        li.gap_x = ig_rem(compact ? 0.26f : 0.40f);
        li.gap_y = li.gap_x;
        li.pad   = compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                           : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f);
        ig_node_set_layout(ctx, rt->eyebrow_pill, &li);
    }
    if (ig_node_is_alive(ctx, rt->sb_link)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->sb_link);
        li.pad = ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
        ig_node_set_layout(ctx, rt->sb_link, &li);
    }
    if (ig_node_is_alive(ctx, rt->hero_title_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->hero_title_col);
        li.gap_x = ig_rem(compact ? 0.35f : 0.50f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->hero_title_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->editorial_col)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->editorial_col);
        li.gap_x = ig_rem(compact ? 2.0f : 3.25f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->editorial_col, &li);
    }
    if (ig_node_is_alive(ctx, rt->cli_card)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->cli_card);
        li.pad = ig_pad_rem(compact ? 1.0f : 1.35f);
        ig_node_set_layout(ctx, rt->cli_card, &li);
    }
    if (ig_node_is_alive(ctx, rt->agents_card)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->agents_card);
        li.pad = ig_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f);
        ig_node_set_layout(ctx, rt->agents_card, &li);
    }
    if (ig_node_is_alive(ctx, rt->footer_row)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->footer_row);
        li.gap_x = ig_rem(compact ? 0.55f : 0.90f);
        li.gap_y = li.gap_x;
        ig_node_set_layout(ctx, rt->footer_row, &li);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        if (ig_node_is_alive(ctx, rt->section_h2[i])) {
            ig_node_set_text_style(ctx, rt->section_h2[i],
                                   compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                   IG_TOK_FG_PRIMARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
        }
    }
}

static void home_on_link_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_link_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_NONE;
    st.bg_tok  = IG_TOK_NONE;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_TINTED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_pill_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (!ev || !ev->ctx || !ig_node_is_alive(ev->ctx, ev->current_target)) return;
    ig_style_t st = *ig_node_get_style(ev->ctx, ev->current_target);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_style(ev->ctx, ev->current_target, &st);
}

static void home_on_go_examples(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate_example((site_app_t *)ud, 0); }
static void home_on_go_studio(ig_ev_t *ev, void *ud)    { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(ig_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }

static void home_on_open_stonebreak(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_sb_url[] = "https://stonebreak.dev";
    if (!ig_open_url(ev->ctx, k_sb_url)) {
        ig_clipboard_set(ev->ctx, k_sb_url, sizeof(k_sb_url) - 1u);
        if (app && app->toasts) {
            ig_toast_push(app->toasts, "Copied stonebreak.dev URL to clipboard", IG_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_open_github(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx) return;
    static const char k_repo_url[] = "https://github.com/stonebreak-labs/igni";
    if (!ig_open_url(ev->ctx, k_repo_url)) {
        ig_clipboard_set(ev->ctx, k_repo_url, sizeof(k_repo_url) - 1u);
        if (app && app->toasts) {
            ig_toast_push(app->toasts, "Copied GitHub URL to clipboard", IG_TONE_ACCENT, 1800u);
        }
    }
}

static void home_on_inspect_live(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    ig_inspector_t *insp = ig_win_inspector(ev->ctx, app->win);
    if (!insp) return;
    ig_inspector_toggle(insp);
}

typedef struct {
    site_app_t *app;
    int32_t     ex_idx;
} home_ex_link_ud_t;

static void home_on_open_ex(ig_ev_t *ev, void *ud) {
    (void)ev;
    home_ex_link_ud_t *lu = (home_ex_link_ud_t *)ud;
    if (!lu || !lu->app) return;
    site_navigate_example(lu->app, lu->ex_idx);
}

/* ── Clean, Spacious 3-Column Interactive Peer Comparison Table ── */

static void home_mount_peer_table(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t peer = ig_sig_get_i32(ctx, app->home_peer_idx);
    if (peer < 0 || peer > 3) peer = 0;

    static const char *const k_peer_names[4] = { "GPUI (Rust)", "Qt 6 (C++)", "React (JS)", "SolidJS (JS)" };
    static const char *const k_rows_gpui[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello (" IG_BENCH_SITE_LINUX_STR " full site), " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "Rust native binary (~15-25+ MB stripped release binary)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines — readable in a day)",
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
        "Built-in layout overflow & " IG_BENCH_AUDIT_RULE_COUNT_STR "-rule WCAG auditor plus 1 static igni CLI (" IG_BENCH_TOOL_COUNT_STR " subcommands)",
        "Cargo test harness with platform accessibility bridges",

        "Where GPUI is ahead",
        IGNI_VERSION_TAG " is Linux + WASM only so far; macOS and Windows come next",
        "Ships on macOS and Windows today with Rust's type system and Zed battle-testing",
    };
    static const char *const k_rows_qt[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11, " IG_BENCH_HELLO_LINUX_STR " native Linux hello, " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM, no code generator",
        "C++ with moc preprocessor and QML JavaScript engine (25+ MB runtime)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines — readable in a day)",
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
        "Early " IGNI_VERSION_TAG " focused on lean desktop tools and small web builds",
        "Decades of widgets, mobile platforms, internationalization, and multimedia",
    };
    static const char *const k_rows_react[7 * 3] = {
        "Language & footprint",
        "Pure ISO C11 compiling to " IG_BENCH_HELLO_LINUX_STR " native Linux or " IG_BENCH_HELLO_WASM_RAW_STR " browser WASM",
        "JavaScript / TypeScript running inside a browser or Electron (~150 MB)",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines — readable in a day)",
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
        "Pure ISO C11, " IG_BENCH_CORE_WASM_RAW_STR " core WASM (" IG_BENCH_CORE_WASM_BR_STR " Brotli), compiles native & web",
        "JavaScript / TypeScript (~7 KB runtime) running on the browser DOM",

        "Codebase size",
        IG_BENCH_LOC_FRAMEWORK_SHORT " lines of pure C11, host JS & shaders (core is " IG_BENCH_LOC_CORE_STR " lines — readable in a day)",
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

    ig_table_col_t cols[3] = {
        { "Capability",         0.90f, false },
        { "Igni " IGNI_VERSION_TAG,   1.45f, false },
        { k_peer_names[peer],   1.45f, false },
    };

    IG_MOUNT(ctx, parent) {
        /* Declarative breakpoint swap: stacked cards on XS/SM (<= 34rem), 3-column table on MD+ */
        IG_COL(&(ig_col_t){
            .gap = ig_rem(0.55f), .w = ig_pct(100.0f),
            .show_until_bp = IG_UNTIL_BP(IG_BP_SM),
        }) {
            for (uint32_t r = 0u; r < 7u; r++) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.95f, 0.75f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.145f },
                }) {
                    IG_TEXT(cells[r * 3u + 0u], &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_pct(100.0f) }) {
                        IG_TEXT("Igni " IGNI_VERSION_TAG, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        IG_TEXT(cells[r * 3u + 1u], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_pct(100.0f) }) {
                        IG_TEXT(k_peer_names[peer], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                        });
                        IG_TEXT(cells[r * 3u + 2u], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                        });
                    }
                }
            }
        }
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true, .auto_gutter = true,
                        .show_from_bp = IG_FROM_BP(IG_BP_MD) },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(28.0f) },
            }) {
                ig_node_t tbl = IG_TABLE(&(ig_table_t){
                    .cols       = cols,
                    .col_count  = 3u,
                    .cells      = cells,
                    .row_count  = 7u,
                    .a11y_label = "Framework comparison table",
                });
                /* Highlight Igni version column header in Electric Cyan (1:1 Stitch landing) */
                ig_node_t inner = ig_node_first_child(ctx, tbl);
                ig_node_t hrow  = !ig_node_is_null(inner) ? ig_node_first_child(ctx, inner) : IG_NODE_NULL;
                ig_node_t hc0   = !ig_node_is_null(hrow)  ? ig_node_first_child(ctx, hrow)  : IG_NODE_NULL;
                ig_node_t hc1   = !ig_node_is_null(hc0)   ? ig_node_next_sibling(ctx, hc0)  : IG_NODE_NULL;
                ig_node_t htxt1 = !ig_node_is_null(hc1)   ? ig_node_first_child(ctx, hc1)   : IG_NODE_NULL;
                if (!ig_node_is_null(htxt1)) {
                    ig_node_set_fg_tok(ctx, htxt1, IG_TOK_ACCENT_FG);
                }
            }
        }
    }
}

static void home_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->home_layout_base     = ig_layout_stats(ctx).layout_pass_count;
    app->home_play_host_scope = ig_scope_current(ctx);
    ig_on_cleanup(ctx, home_unmount_cleanup, app);

    ig_sig_set_str(ctx, app->home_play_status, "Live");
    ig_sig_set_i32(ctx, app->home_play_tone, (int32_t)IG_TONE_ACCENT);
    ig_bp_t bp = ig_node_breakpoint(ctx, parent);
    bool compact   = (bp <= IG_BP_SM);
    bool play_wide = (ig_node_bp_width_rem(ctx, parent) + 1e-3f >= 52.0f);

    home_play_rt_t *play_rt = (home_play_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_play_rt_t));
    if (play_rt) {
        play_rt->app                 = app;
        play_rt->preset_sig          = ig_sig_i32(ctx, 0);
        play_rt->wide_sig            = ig_sig_bool(ctx, play_wide);
        play_rt->code_open_sig       = ig_sig_bool(ctx, false);
        play_rt->code_toggle_lbl_sig = ig_sig_str(ctx, "");
        play_rt->active_file_sig     = ig_sig_str(ctx, k_home_play_presets[0].filename);
        play_rt->status_hint_sig     = ig_sig_str(ctx, k_home_play_default_hint);
        play_rt->lp_str              = ig_sig_str(ctx, k_home_play_default_cue);
        play_rt->last_wide           = play_wide ? 1 : 0;
        home_play_sync_toggle_lbl(ctx, play_rt);
    }

    static const char *const k_peer_opts[4] = { "vs. GPUI", "vs. Qt 6", "vs. React", "vs. SolidJS" };
    ig_node_t play_card_node = IG_NODE_NULL;
    home_bp_rt_t *bp_rt = (home_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_bp_rt_t));
    if (bp_rt) {
        bp_rt->app        = app;
        bp_rt->is_compact = compact;
    }

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? ig_pad_trbl_rem(1.0f, 0.55f, 2.0f, 0.55f)
                           : ig_pad_trbl_rem(2.0f, 1.50f, 3.25f, 1.50f),
        }) {
            if (bp_rt) bp_rt->scroll_node = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(compact ? 2.0f : 3.25f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                if (bp_rt) bp_rt->outer_col = ig_builder_parent(ctx);

                /* ── 1. CENTERED FLOATING FROSTED HERO CARD (1:1 Stonebreak Core Stitch) ── */
                home_hero_rt_t *hero_rt = (home_hero_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_hero_rt_t));
                if (hero_rt) hero_rt->app = app;

                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                .w = ig_pct(100.0f), .max_w = ig_rem(66.0f),
                                .pad = compact ? ig_pad_xy_rem(1.10f, 1.45f)
                                               : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f),
                                .gap = ig_rem(compact ? 0.95f : 1.25f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 1.0f, .elev = IG_ELEV_2,
                                .inner_rim = 0.16f,
                                .backdrop_blur = 28.0f, .glass_crystal = false },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Hero",
                }) {
                    if (hero_rt) hero_rt->hero_glass = ig_builder_parent(ctx);
                    if (bp_rt)   bp_rt->hero_glass   = ig_builder_parent(ctx);

                    /* Centered Liquid-Glass Eyebrow Pill + Subtle Motion Toggle */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                    .gap = ig_rem(compact ? 0.26f : 0.40f),
                                    .pad = compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                                                   : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f),
                                    .max_w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 9.0f, .elev = IG_ELEV_1,
                                    .inner_rim = 0.18f, .tactile_sheen = true },
                    }) {
                        if (bp_rt) bp_rt->eyebrow_pill = ig_builder_parent(ctx);
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(0.42f), .h = ig_rem(0.42f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                        }) {}
                        ig_node_t sb_link = IG_BUTTON(&(ig_btn_t){
                            .a11y_label = "Visit Stonebreak Labs (stonebreak.dev)",
                            .variant    = IG_BTN_GHOST,
                            .tone       = IG_TONE_ACCENT,
                            .on_click   = home_on_open_stonebreak,
                            .ud         = app,
                        });
                        if (bp_rt) bp_rt->sb_link = sb_link;
                        {
                            ig_layout_in_t sbli = *ig_node_get_layout(ctx, sb_link);
                            sbli.pad           = ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f);
                            sbli.gap_x         = ig_rem(0.28f);
                            sbli.align_items   = IG_CENTER;
                            sbli.min_w         = ig_rem(2.05f);
                            sbli.min_h         = ig_rem(2.05f);
                            sbli.clip_overflow = true;
                            ig_node_set_layout(ctx, sb_link, &sbli);
                            ig_style_t sbst = *ig_node_get_style(ctx, sb_link);
                            sbst.radius = ig_radii_all(99.0f);
                            ig_node_set_style(ctx, sb_link, &sbst);
                            IG_INTO(sb_link) {
                                IG_TEXT("STONEBREAK LABS", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                    .monospace = true, .align = IG_TEXT_CENTER,
                                    .non_selectable = true,
                                    .show_from_bp = IG_FROM_BP(IG_BP_MD),
                                });
                                IG_TEXT("STONEBREAK", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                    .monospace = true, .align = IG_TEXT_CENTER,
                                    .non_selectable = true, .overflow = IG_TEXT_ELLIPSIS,
                                    .show_until_bp = IG_UNTIL_BP(IG_BP_SM),
                                });
                                IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
                                    .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
                                });
                            }
                        }
                        if (app->tooltips) {
                            ig_tooltip_attach(app->tooltips, sb_link,
                                               "Visit Stonebreak Labs (stonebreak.dev)");
                        }
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_px(1.0f), .h = ig_rem(0.75f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.85f },
                        }) {}
                        IG_TEXT(IGNI_VERSION_TAG, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                            .monospace = true, .align = IG_TEXT_CENTER,
                            .no_shrink = true,
                        });
                        ig_node_t mbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon       = IG_ICON_PAUSE,
                            .a11y_label = "Pause ambient backdrop drift",
                            .tooltip    = "Pause or resume ambient backdrop drift (0% idle CPU when paused)",
                            .variant    = IG_BTN_GHOST,
                            .on_click   = home_bg_on_toggle,
                            .ud         = app,
                        });
                        {
                            ig_layout_in_t mli = *ig_node_get_layout(ctx, mbtn);
                            mli.pad         = ig_pad_rem(0.24f);
                            mli.min_w       = ig_rem(2.05f);
                            mli.min_h       = ig_rem(2.05f);
                            mli.flex_shrink = 0.0f;
                            ig_node_set_layout(ctx, mbtn, &mli);
                            ig_style_t mst = *ig_node_get_style(ctx, mbtn);
                            mst.radius = ig_radii_all(99.0f);
                            ig_node_set_style(ctx, mbtn, &mst);
                        }
                        if (hero_rt) hero_rt->motion_btn = mbtn;
                        if (app->tooltips) {
                            ig_tooltip_attach(app->tooltips, mbtn,
                                               "Toggle gentle ambient backdrop drift (0% idle CPU when paused)");
                        }
                    }

                    /* Centered Giant Display Headline + 3-Beat Stonebreak Payoff Line */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .gap = ig_rem(compact ? 0.35f : 0.50f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(58.0f) },
                    }) {
                        if (bp_rt) bp_rt->hero_title_col = ig_builder_parent(ctx);
                        static const char k_hero_h1[] = "Zero runtime native & web UI.";

                        ig_node_t h_title_lg = IG_TEXT(
                            k_hero_h1,
                            &(ig_text_t){ .role = IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IG_TEXT_CENTER,
                                           .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                        ig_a11y_set_role(ctx, h_title_lg, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h_title_lg, 1u);

                        ig_node_t h_title_sm = IG_TEXT(
                            k_hero_h1,
                            &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IG_TEXT_CENTER,
                                           .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                        ig_a11y_set_role(ctx, h_title_sm, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h_title_sm, 1u);

                        static const char k_sub_p0[] = "Compiles in ";
                        static const char k_sub_w1[] = "milliseconds";
                        static const char k_sub_p1[] = ", updates in ";
                        static const char k_sub_w2[] = "nanoseconds";
                        static const char k_sub_p2[] = ", ships ";
                        static const char k_sub_w3[] = "smaller than a JPEG.";
                        static const char k_sub_full[] =
                            "Compiles in milliseconds, updates in nanoseconds, ships smaller than a JPEG.";
                        static const ig_text_span_t k_sub_spans[3] = {
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w1) - 1u),
                              .fg_tok = IG_TOK_ACCENT_FG },
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                   sizeof(k_sub_p1) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w2) - 1u),
                              .fg_tok = IG_TOK_ACCENT_FG },
                            { .start  = (uint32_t)(sizeof(k_sub_p0) - 1u + sizeof(k_sub_w1) - 1u +
                                                   sizeof(k_sub_p1) - 1u + sizeof(k_sub_w2) - 1u +
                                                   sizeof(k_sub_p2) - 1u),
                              .len    = (uint32_t)(sizeof(k_sub_w3) - 1u),
                              .fg_tok = IG_TOK_WARNING_FG },
                        };

                        ig_node_t h_sub_lg = IG_TEXT(
                            k_sub_full,
                            &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IG_TEXT_CENTER,
                                           .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                        ig_node_set_text_spans(ctx, h_sub_lg, k_sub_spans, 3u);

                        ig_node_t h_sub_sm = IG_TEXT(
                            k_sub_full,
                            &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                           .wrap = true, .align = IG_TEXT_CENTER,
                                           .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                        ig_node_set_text_spans(ctx, h_sub_sm, k_sub_spans, 3u);
                    }

                    /* Live Auto-Generated Proof Metrics Strip (zero drift from site_benchmarks_data.h) */
                    IG_ROW(&(ig_row_t){
                        .gap = ig_rem(0.50f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .w = ig_pct(100.0f),
                    }) {
                        static const struct { const char *val; const char *lbl; ig_color_tok_t tok; } k_hero_stats[4] = {
                            { IG_BENCH_HELLO_LINUX_STR,   "native Linux",   IG_TOK_WARNING_FG },
                            { IG_BENCH_CORE_WASM_RAW_STR, "core WASM",      IG_TOK_ACCENT_FG  },
                            { "0",                         "deps & runtime", IG_TOK_FG_PRIMARY },
                            { IG_BENCH_PAINT_NS_STR,      "signal update",  IG_TOK_ACCENT_FG  },
                        };
                        for (uint32_t si = 0u; si < 4u; si++) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.35f),
                                            .pad = ig_pad_xy_rem(0.65f, 0.26f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.45f, .inner_rim = 0.12f },
                            }) {
                                IG_TEXT(k_hero_stats[si].val, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = k_hero_stats[si].tok,
                                    .monospace = true,
                                });
                                IG_TEXT(k_hero_stats[si].lbl, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                });
                            }
                        }
                    }

                    /* Centered Concise Body Paragraph */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f) },
                    }) {
                        IG_TEXT(
                            "What if one tiny C11 library replaced your UI framework, bundler, Electron, Storybook, and Playwright\xE2\x80\x94"
                            "and actually felt faster to build with? Reactive components, Flexbox & Grid, a cohesive design system, "
                            "hot-reload, live UI automation, and automatic WCAG compliance built in, "
                            "compiling to native desktop and WebAssembly from the exact same code.",
                            &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                           .wrap = true, .align = IG_TEXT_CENTER, .selectable = true });
                    }

                    /* Centered CTA Row: Monochrome Solid Primary + Quiet Tonal Surface + Underlined Cyan Link */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER }) {
                        ig_node_t studio_cta = IG_BUTTON(&(ig_btn_t){
                            .label = "Try Live C11 Studio",
                            .a11y_label = "Try Live C11 Studio",
                            .variant = IG_BTN_SOLID, .on_click = home_on_go_studio, .ud = app,
                        });
                        ig_router_wire_prefetch(ctx, studio_cta, "/studio");

                        ig_node_t examples_cta = IG_BUTTON(&(ig_btn_t){
                            .label = "Explore Examples",
                            .a11y_label = "Explore Examples",
                            .variant = IG_BTN_SURFACE, .on_click = home_on_go_examples, .ud = app,
                        });
                        ig_router_wire_prefetch(ctx, examples_cta, "/examples");

                        ig_node_t why_link = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .align_x = IG_STRETCH, .align_y = IG_CENTER,
                                        .gap = ig_rem(0.12f),
                                        .pad = ig_pad_xy_rem(0.55f, 0.32f),
                                        .min_h = ig_rem(2.15f), .cursor = IG_CURSOR_POINTER },
                            .style  = { .radius_rem = 0.35f },
                            .role   = IG_A11Y_ROLE_LINK,
                            .a11y_label = "Why C11? Read engineering manifesto",
                        });
                        IG_INTO(why_link) {
                            IG_TEXT("Why C11? \xE2\x86\x92", &(ig_text_t){
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_ACCENT_FG, .non_selectable = true,
                            });
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_auto(), .h = ig_px(1.0f) },
                                .style  = { .bg_tok = IG_TOK_ACCENT_FG, .opacity = 0.45f },
                            }) {}
                        }
                        ig_a11y_set_states(ctx, why_link, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, why_link, IG_EV_CLICK,         false, home_on_go_manifesto, app);
                        ig_node_on(ctx, why_link, IG_EV_POINTER_ENTER, false, home_on_link_enter,   NULL);
                        ig_node_on(ctx, why_link, IG_EV_POINTER_LEAVE, false, home_on_link_leave,   NULL);
                        ig_router_wire_prefetch(ctx, why_link, "/manifesto");
                    }

                    /* Separated Dogfood Proof Footer + Interactive Built-In C11 Inspector Pill */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .w = ig_pct(100.0f), .max_w = ig_rem(44.0f),
                                    .pad = ig_pad_trbl_rem(0.45f, 0.0f, 0.0f, 0.0f),
                                    .gap = ig_rem(0.85f) },
                    }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                        }) {}

                        IG_ROW(&(ig_row_t){
                            .gap = ig_rem(0.65f), .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .w = ig_pct(100.0f),
                        }) {
                            IG_TEXT("This entire site is pure C11 — Wayland + Vulkan & WebAssembly", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .align = IG_TEXT_CENTER,
                            });
                            ig_node_t insp_pill = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.38f),
                                            .pad = ig_pad_xy_rem(0.75f, 0.28f),
                                            .min_h = ig_rem(2.05f), .cursor = IG_CURSOR_POINTER, .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 9.0f,
                                            .inner_rim = 0.14f, .tactile_sheen = true },
                                .role   = IG_A11Y_ROLE_BUTTON,
                                .a11y_label = "Inspect this page with built-in C11 Element Inspector",
                            });
                            IG_INTO(insp_pill) {
                                IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){
                                    .size_rem = 0.82f, .fg_tok = IG_TOK_ACCENT_FG,
                                });
                                IG_TEXT("Inspect live", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                                });
                            }
                            ig_a11y_set_states(ctx, insp_pill, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_node_on(ctx, insp_pill, IG_EV_CLICK,         false, home_on_inspect_live, app);
                            ig_node_on(ctx, insp_pill, IG_EV_POINTER_ENTER, false, home_on_pill_enter,   NULL);
                            ig_node_on(ctx, insp_pill, IG_EV_POINTER_LEAVE, false, home_on_pill_leave,   NULL);
                        }
                    }
                }
                if (hero_rt) {
                    ig_effect_create(ctx, home_hero_sync_effect, hero_rt);
                }

                /* ── 2. LIVE C11 COMPILER / TRY PURE C11 LIVE (Stitch Option 4B — Unified Single-Frame Studio Window) ── */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(74.0f) },
                }) {
                    play_card_node = ig_builder_parent(ctx);

                    /* Clean Header Row Above Studio Frame: Title + Subtitle Left | Open Full Studio Right */
                    IG_ROW(&(ig_row_t){
                        .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                        .gap = ig_rem(0.75f), .wrap = true, .w = ig_pct(100.0f),
                    }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                                        .flex_shrink_set = true, .flex_shrink = 1.0f },
                        }) {
                            IG_TEXT("LIVE C11 COMPILER", &(ig_text_t){
                                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                            });
                            ig_node_t h2 = IG_TEXT("Try Pure C11 Live", &(ig_text_t){
                                .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            if (bp_rt) bp_rt->section_h2[0] = h2;
                            ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h2, 2u);
                            IG_TEXT("A real C11 compiler runs locally right here \xE2\x80\x94 edit the code below to compile and hot-swap live GPU UI in milliseconds, with zero server.",
                                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }

                        ig_node_t hdr_studio_btn = IG_BUTTON(&(ig_btn_t){
                            .label      = "Open Full Studio \xE2\x86\x92",
                            .a11y_label = "Open Full C11 Studio workspace",
                            .variant    = IG_BTN_GHOST,
                            .on_click   = home_on_go_studio,
                            .ud         = app,
                        });
                        {
                            ig_layout_in_t hli = *ig_node_get_layout(ctx, hdr_studio_btn);
                            hli.pad   = ig_pad_xy_rem(0.55f, 0.24f);
                            hli.min_h = ig_rem(2.05f);
                            ig_node_set_layout(ctx, hdr_studio_btn, &hli);
                            ig_node_t hlbl = ig_node_last_child(ctx, hdr_studio_btn);
                            if (ig_node_is_alive(ctx, hlbl) && ig_node_kind(ctx, hlbl) == IG_NODE_TEXT) {
                                ig_node_set_text_style(ctx, hlbl, IG_TYPE_SMALL, IG_TOK_ACCENT_FG,
                                                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
                            }
                        }
                    }

                    /* Unified Single-Frame Studio Window (Stonebreak Core borderless stepped-tonal card;
                     * opaque editor + preview stage body needs 0 extra full-screen Kawase blur passes) */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .clip_overflow = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.145f },
                    }) {
                        if (play_rt) play_rt->frame_box = ig_builder_parent(ctx);

                        /* Responsive Body Slot: Side-by-side Studio (>= 52rem) vs Preview-first + Collapsible Source (< 52rem) */
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f) },
                        }) {
                            if (play_rt) {
                                IG_SHOW(play_rt->wide_sig, home_play_mount_wide, home_play_mount_narrow, play_rt);
                            }
                        }

                        /* 1px Bottom Hairline */
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
                        }) {}

                        /* Slim Full-Width Bottom Status Bar (Contextual Human Guidance + Concise Live Cue) */
                        IG_ROW(&(ig_row_t){
                            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .wrap = true, .gap = ig_rem(0.60f), .w = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(1.00f, 0.52f),
                        }) {
                            if (play_rt) {
                                IG_TEXT_BIND(play_rt->status_hint_sig, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                    .wrap = true,
                                });
                                IG_TEXT_BIND(play_rt->lp_str, &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .monospace = true, .wrap = true,
                                });
                            }
                        }
                    }
                }

                /* Centered Editorial Body Below Playground (capped at 66rem on wide monitors) */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(compact ? 2.0f : 3.25f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(66.0f) },
                }) {
                    if (bp_rt) bp_rt->editorial_col = ig_builder_parent(ctx);

                    /* ── 3. ARCHITECTURE BENCHMARKS / HOW IGNI COMPARES (Right-Aligned Pill Segmented) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
                        IG_ROW(&(ig_row_t){
                            .align_x = IG_SPACE_BETWEEN, .align_y = IG_END,
                            .gap = ig_rem(0.85f), .wrap = true, .w = ig_pct(100.0f),
                        }) {
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f) }) {
                                IG_TEXT("ARCHITECTURE BENCHMARKS", &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                                });
                                ig_node_t h2 = IG_TEXT("How Igni Compares", &(ig_text_t){
                                    .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                    .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                                });
                                if (bp_rt) bp_rt->section_h2[1] = h2;
                                ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                                ig_a11y_set_heading_level(ctx, h2, 2u);
                            }
                            IG_SEGMENTED(&(ig_segmented_t){
                                .labels = k_peer_opts, .count = 4u,
                                .active = app->home_peer_idx,
                                .a11y_label = "Compare Igni against peer framework",
                            });
                        }
                        IG_REACTIVE_SLOT(app->home_peer_idx, home_mount_peer_table, app);
                    }

                    /* ── 4. PRODUCTION EXAMPLES / BUILT WITH IGNI (2 Generous Frosted Cards) ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(1.10f), .w = ig_pct(100.0f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f), .w = ig_pct(100.0f) }) {
                            IG_TEXT("PRODUCTION EXAMPLES", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                            });
                            ig_node_t h2 = IG_TEXT("Built With Igni", &(ig_text_t){
                                .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            if (bp_rt) bp_rt->section_h2[2] = h2;
                            ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h2, 2u);
                        }

                        IG_GRID(&(ig_grid_t){
                            .cols = "repeat(auto-fit, minmax(20rem, 1fr))",
                            .gap  = ig_rem(1.25f),
                        }) {
                            /* Card 1: Hardware Topology */
                            home_ex_link_ud_t *lu0 = (home_ex_link_ud_t *)ig_scope_alloc(ctx, sizeof(home_ex_link_ud_t));
                            if (lu0) { lu0->app = app; lu0->ex_idx = 0; }
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                                            .gap = ig_rem(0.95f), .pad = ig_pad_rem(1.35f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hardware Topology example",
                            }) {
                                IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true }) {
                                        IG_TEXT("Hardware Topology", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                        });
                                        IG_BADGE(&(ig_badge_t){ .text = "Sample Rig", .tone = IG_TONE_MUTED });
                                    }
                                    IG_TEXT("Interactive Linux multi-GPU routing demo with simulated workstation data, live Bezier ribbons, VRAM bars, and a per-app affinity inspector.", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }

                                /* Recessed mini node-flow strip */
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                .wrap = true, .gap = ig_rem(0.55f),
                                                .pad = ig_pad_xy_rem(0.85f, 0.75f), .w = ig_pct(100.0f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.50f },
                                }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.40f),
                                                    .pad = ig_pad_xy_rem(0.60f, 0.30f), .max_w = ig_pct(100.0f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.38f,
                                                    .elev = IG_ELEV_1, .inner_rim = 0.15f },
                                    }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_rem(0.40f), .h = ig_rem(0.40f), .no_shrink = true },
                                            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                                        }) {}
                                        IG_TEXT("Ryzen 9 (32-Thread)", &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                                        });
                                    }
                                    IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                        .size_rem = 0.90f, .fg_tok = IG_TOK_FG_SECONDARY,
                                    });
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.40f),
                                                    .pad = ig_pad_xy_rem(0.60f, 0.30f), .max_w = ig_pct(100.0f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.38f,
                                                    .elev = IG_ELEV_1, .inner_rim = 0.15f },
                                    }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_rem(0.40f), .h = ig_rem(0.40f), .no_shrink = true },
                                            .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.25f },
                                        }) {}
                                        IG_TEXT("RTX 5060 / 610M", &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                                        });
                                    }
                                }

                                IG_ROW(&(ig_row_t){ .align_x = IG_END, .align_y = IG_CENTER,
                                                      .wrap = true, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                                    ig_node_t ex0_btn = IG_BUTTON(&(ig_btn_t){
                                        .label = "Launch Example",
                                        .a11y_label = "Launch Hardware Topology interactive app example",
                                        .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SURFACE,
                                        .on_click = home_on_open_ex, .ud = lu0,
                                    });
                                    {
                                        ig_layout_in_t eli = *ig_node_get_layout(ctx, ex0_btn);
                                        eli.pad   = ig_pad_xy_rem(0.75f, 0.28f);
                                        eli.min_h = ig_rem(2.05f);
                                        ig_node_set_layout(ctx, ex0_btn, &eli);
                                    }
                                }
                            }

                            /* Card 2: Music Player */
                            home_ex_link_ud_t *lu1 = (home_ex_link_ud_t *)ig_scope_alloc(ctx, sizeof(home_ex_link_ud_t));
                            if (lu1) { lu1->app = app; lu1->ex_idx = 1; }
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                                            .gap = ig_rem(0.95f), .pad = ig_pad_rem(1.35f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                            .inner_rim = 0.145f,
                                            .backdrop_blur = 20.0f },
                                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Music Player example",
                            }) {
                                IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                                    IG_TEXT("Music Player", &(ig_text_t){
                                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY,
                                    });
                                    IG_TEXT("Desktop audio player with a spinning CD wheel, live 3-mode GPU spectrum visualizer, and frosted EQ, queue, and lyrics drawers.", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                    });
                                }

                                /* Recessed mini player strip */
                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                                .gap = ig_rem(0.65f),
                                                .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.50f },
                                }) {
                                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                                        IG_BOX(&(ig_box_t){
                                            .layout = { .w = ig_rem(2.10f), .h = ig_rem(2.10f), .no_shrink = true,
                                                        .align_x = IG_CENTER, .align_y = IG_CENTER },
                                            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.40f,
                                                        .inner_rim = 0.15f },
                                        }) {
                                            IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){
                                                .size_rem = 1.00f, .fg_tok = IG_TOK_ACCENT_FG,
                                            });
                                        }
                                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_grow(1.0f) }) {
                                            IG_TEXT("Midnight Crystal Reverie", &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS,
                                            });
                                            IG_TEXT("01:54 / 04:28", &(ig_text_t){
                                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                                            });
                                        }
                                    }
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_rem(2.00f), .h = ig_rem(2.00f), .no_shrink = true,
                                                    .align_x = IG_CENTER, .align_y = IG_CENTER },
                                        .style  = { .bg_tok = IG_TOK_FG_PRIMARY, .radius_rem = 9.0f,
                                                    .inner_rim = 0.20f, .elev = IG_ELEV_1 },
                                    }) {
                                        IG_ICON(IG_ICON_PLAY, &(ig_icon_spec_t){
                                            .size_rem = 0.85f, .fg_tok = IG_TOK_SURFACE_BASE,
                                        });
                                    }
                                }

                                IG_ROW(&(ig_row_t){ .align_x = IG_END, .align_y = IG_CENTER,
                                                      .wrap = true, .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                                    ig_node_t ex1_btn = IG_BUTTON(&(ig_btn_t){
                                        .label = "Launch Example",
                                        .a11y_label = "Launch Music Player interactive app example",
                                        .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SURFACE,
                                        .on_click = home_on_open_ex, .ud = lu1,
                                    });
                                    {
                                        ig_layout_in_t eli = *ig_node_get_layout(ctx, ex1_btn);
                                        eli.pad   = ig_pad_xy_rem(0.75f, 0.28f);
                                        eli.min_h = ig_rem(2.05f);
                                        ig_node_set_layout(ctx, ex1_btn, &eli);
                                    }
                                }
                            }
                        }
                    }

                    /* ── 5. CRAFT PILLARS (Borderless Translucent Cards over Ambient Backdrop) ── */
                    IG_GRID(&(ig_grid_t){
                        .cols = "repeat(auto-fit, minmax(18rem, 1fr))",
                        .gap  = ig_rem(1.10f),
                    }) {
                        IG_CARD(&(ig_card_t){
                            .title = "Frosted Glass & Shadows",
                            .elev  = IG_ELEV_1,
                            .gap   = ig_rem(0.70f),
                        }) {
                            ig_node_t stg = IG_NODE_NULL, gls = IG_NODE_NULL;
                            ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(10.5f),
                                            .pad = ig_pad_xy_rem(1.05f, 1.40f),
                                            .align_x = IG_CENTER, .align_y = IG_CENTER,
                                            .clip_overflow = true },
                                .style  = { .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
                            }) {
                                stg = ig_builder_parent(ctx);

                                ig_layout_in_t vli = ig_layout_in_default();
                                vli.pos     = IG_POS_ABSOLUTE;
                                vli.inset_x = ig_px(0.0f);
                                vli.inset_y = ig_px(0.0f);
                                vli.width   = ig_pct(100.0f);
                                vli.height  = ig_pct(100.0f);

                                vgrid = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_append(ctx, stg, vgrid);
                                ig_node_set_layout(ctx, vgrid, &vli);
                                ig_node_set_pointer_events(ctx, vgrid, IG_PE_NONE);

                                vacc = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_append(ctx, stg, vacc);
                                ig_node_set_layout(ctx, vacc, &vli);
                                ig_node_set_pointer_events(ctx, vacc, IG_PE_NONE);

                                vchr = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_append(ctx, stg, vchr);
                                ig_node_set_layout(ctx, vchr, &vli);
                                ig_node_set_pointer_events(ctx, vchr, IG_PE_NONE);

                                IG_BOX(&(ig_box_t){
                                    .layout = { .dir = IG_DIR_COL, .w = ig_pct(86.0f),
                                                .pad = ig_pad_xy_rem(0.95f, 0.72f),
                                                .gap = ig_rem(0.22f) },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.60f, .elev = IG_ELEV_2,
                                                .inner_rim = 0.16f,
                                                .backdrop_blur = 20.0f },
                                }) {
                                    gls = ig_builder_parent(ctx);
                                    IG_TEXT("Layered Surfaces",
                                             &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                                    IG_TEXT("Frosted glass blur and soft drop shadows over live vector geometry.",
                                             &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                                }
                            }
                            {
                                home_glass_demo_rt_t *grt = (home_glass_demo_rt_t *)ig_scope_calloc(
                                    ctx, 1u, sizeof(home_glass_demo_rt_t));
                                if (grt) {
                                    grt->stage      = stg;
                                    grt->vec_grid   = vgrid;
                                    grt->vec_accent = vacc;
                                    grt->vec_chroma = vchr;
                                    grt->glass      = gls;
                                    ig_effect_create(ctx, home_glass_demo_sync, grt);
                                }
                            }
                            IG_TEXT(
                                "GPU-accelerated drop shadows and frosted backdrop blur composite in linear light so overlays stay sharp over live scrolling content.",
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IG_CARD(&(ig_card_t){
                            .title = "Crisp Text on OLED Displays",
                            .elev  = IG_ELEV_1,
                            .gap   = ig_rem(0.70f),
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.90f, 0.75f),
                                            .gap = ig_rem(0.25f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                            .border_tok = IG_TOK_BORDER_SUBTLE,
                                            .border_w = 1.0f, .radius_rem = 0.50f },
                            }) {
                                IG_TEXT("The quick brown fox jumps over 0123456789.",
                                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                                IG_TEXT("ig_set(ctx, state->opacity, 0.85f);",
                                         &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true });
                            }
                            IG_TEXT(
                                "Pure grayscale rendering avoids the red and green fringes subpixel text leaves on modern OLED monitors, while matching stroke weight and physical-pixel sizing across dark, light, and fractional-DPI displays.",
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IG_CARD(&(ig_card_t){
                            .title = "Built-In Vector Icons",
                            .elev  = IG_ELEV_1,
                            .gap   = ig_rem(0.70f),
                        }) {
                            IG_GRID(&(ig_grid_t){ .cols = "repeat(6, 1fr)", .gap = ig_rem(0.45f) }) {
                                static const ig_icon_t k_ic[12] = {
                                    IG_ICON_SPARKLES, IG_ICON_ZAP, IG_ICON_LAYERS, IG_ICON_CODE,
                                    IG_ICON_TERMINAL, IG_ICON_SLIDERS, IG_ICON_SEARCH, IG_ICON_SUN_MOON,
                                    IG_ICON_FOLDER, IG_ICON_PLAY, IG_ICON_CHECK, IG_ICON_SETTINGS
                                };
                                for (uint32_t k = 0u; k < 12u; k++) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(2.15f),
                                                    .align_x = IG_CENTER, .align_y = IG_CENTER },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED,
                                                    .border_tok = IG_TOK_NONE,
                                                    .border_w = 0.0f, .radius_rem = 0.40f,
                                                    .inner_rim = 0.14f },
                                    }) {
                                        IG_ICON(k_ic[k], &(ig_icon_spec_t){
                                            .size_rem = 1.00f,
                                            .fg_tok = (k < 2u) ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                        });
                                    }
                                }
                            }
                            IG_TEXT(
                                IG_BENCH_ICON_COUNT_STR " resolution-independent icons drawn directly from C path commands, with no icon fonts or sprite sheets to bundle.",
                                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }

                    /* ── 6. DEVELOPER & VERIFICATION CLI TOOLS ── */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.95f), .w = ig_pct(100.0f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                            IG_TEXT("UNIFIED CLI", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true,
                            });
                            ig_node_t h2 = IG_TEXT("One Binary for Humans & AI Agents", &(ig_text_t){
                                .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            if (bp_rt) bp_rt->section_h2[3] = h2;
                            ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h2, 2u);
                            IG_TEXT(
                                "Compiles itself from scratch in " IG_BENCH_IGNI_BUILD_S_STR
                                " into a completely static, zero-dependency " IG_BENCH_IGNI_MUSL_STR
                                " single binary \xE2\x80\x94 replacing your bundler, Storybook, linter, Playwright, and axe-core with zero Python and zero Node.",
                                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }

                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.05f),
                                        .pad = ig_pad_rem(compact ? 1.0f : 1.35f), .w = ig_pct(100.0f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                                        .inner_rim = 0.145f,
                                        .backdrop_blur = 20.0f },
                            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Unified igni CLI showcase",
                        }) {
                            if (bp_rt) bp_rt->cli_card = ig_builder_parent(ctx);
                            IG_ROW(&(ig_row_t){
                                .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.65f),
                            }) {
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_y = IG_CENTER, .wrap = true }) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .w = ig_rem(2.15f), .h = ig_rem(2.15f), .no_shrink = true,
                                                    .align_x = IG_CENTER, .align_y = IG_CENTER },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                                    }) {
                                        IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){
                                            .size_rem = 1.05f, .fg_tok = IG_TOK_ACCENT_FG,
                                        });
                                    }
                                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f) }) {
                                        IG_TEXT("igni", &(ig_text_t){
                                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                                        });
                                        IG_TEXT(IG_BENCH_TOOL_COUNT_STR " subcommands in one static, zero-dependency C11 binary", &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                    }
                                }
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER }) {
                                    IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_MUSL_STR " static", .tone = IG_TONE_ACCENT });
                                    IG_BADGE(&(ig_badge_t){ .text = "0 deps", .tone = IG_TONE_SUCCESS });
                                    IG_BADGE(&(ig_badge_t){ .text = IG_BENCH_IGNI_BUILD_S_STR " build", .tone = IG_TONE_WARNING });
                                }
                            }

                            IG_GRID(&(ig_grid_t){
                                .cols = "repeat(auto-fit, minmax(16rem, 1fr))",
                                .gap  = ig_rem(0.45f),
                            }) {
                                #define HOME_CLI_CMD_(name, usage, cli_sum, site_sum)  "igni " #name,
                                #define HOME_CLI_DESC_(name, usage, cli_sum, site_sum) (site_sum),
                                static const char *const k_igni_cmd[] = {
                                    IG_CLI_COMMANDS(HOME_CLI_CMD_)
                                };
                                static const char *const k_igni_desc[] = {
                                    IG_CLI_COMMANDS(HOME_CLI_DESC_)
                                };
                                #undef HOME_CLI_CMD_
                                #undef HOME_CLI_DESC_
                                _Static_assert(sizeof(k_igni_cmd) / sizeof(k_igni_cmd[0]) == IG_BENCH_TOOL_COUNT,
                                               "k_igni_cmd must stay in sync with IG_BENCH_TOOL_COUNT");
                                _Static_assert(sizeof(k_igni_desc) / sizeof(k_igni_desc[0]) == IG_BENCH_TOOL_COUNT,
                                               "k_igni_desc must stay in sync with IG_BENCH_TOOL_COUNT");
                                for (uint32_t i = 0u; i < (uint32_t)IG_BENCH_TOOL_COUNT; i++) {
                                    IG_BOX(&(ig_box_t){
                                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.15f),
                                                    .pad = ig_pad_xy_rem(0.75f, 0.55f), .w = ig_pct(100.0f) },
                                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.45f },
                                    }) {
                                        IG_TEXT(k_igni_cmd[i], &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                            .monospace = true, .wrap = true,
                                        });
                                        IG_TEXT(k_igni_desc[i], &(ig_text_t){
                                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                                        });
                                    }
                                }
                            }

                            {
                                extern void site_home_mount_igni_agents_(ig_ctx_t *c, site_app_t *a,
                                                                         ig_node_t p, bool is_compact);
                                site_home_mount_igni_agents_(ctx, app, ig_builder_parent(ctx), compact);
                                if (bp_rt) bp_rt->agents_card = ig_node_last_child(ctx, ig_builder_parent(ctx));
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
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .gap = ig_rem(0.85f), .w = ig_pct(100.0f),
                                    .pad = ig_pad_trbl_rem(0.50f, 0.0f, 0.25f, 0.0f) },
                        .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Site Footer",
                    }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f) },
                            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE, .opacity = 0.70f },
                        }) {}

                        IG_ROW(&(ig_row_t){
                            .gap = ig_rem(compact ? 0.55f : 0.90f),
                            .wrap = true, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .w = ig_pct(100.0f),
                        }) {
                            if (bp_rt) bp_rt->footer_row = ig_builder_parent(ctx);
                            IG_TEXT("\xC2\xA9 2026 Stonebreak Labs", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .wrap = true, .align = IG_TEXT_CENTER,
                            });

                            ig_node_t ft_sb = IG_BUTTON(&(ig_btn_t){
                                .a11y_label = "Visit stonebreak.dev",
                                .variant    = IG_BTN_GHOST,
                                .tone       = IG_TONE_ACCENT,
                                .on_click   = home_on_open_stonebreak,
                                .ud         = app,
                            });
                            {
                                ig_layout_in_t fli = *ig_node_get_layout(ctx, ft_sb);
                                fli.pad     = ig_pad_xy_rem(0.48f, 0.16f);
                                fli.gap_x       = ig_rem(0.28f);
                                fli.align_items = IG_CENTER;
                                fli.min_w   = ig_rem(2.05f);
                                fli.min_h   = ig_rem(2.05f);
                                ig_node_set_layout(ctx, ft_sb, &fli);
                                IG_INTO(ft_sb) {
                                    IG_TEXT("stonebreak.dev", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .non_selectable = true,
                                    });
                                    IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                }
                            }

                            IG_TEXT("MIT License", &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .align = IG_TEXT_CENTER,
                            });

                            ig_node_t ft_gh = IG_BUTTON(&(ig_btn_t){
                                .a11y_label = "Open Igni on GitHub",
                                .variant    = IG_BTN_GHOST,
                                .tone       = IG_TONE_ACCENT,
                                .on_click   = home_on_open_github,
                                .ud         = app,
                            });
                            {
                                ig_layout_in_t fli = *ig_node_get_layout(ctx, ft_gh);
                                fli.pad     = ig_pad_xy_rem(0.48f, 0.16f);
                                fli.gap_x       = ig_rem(0.28f);
                                fli.align_items = IG_CENTER;
                                fli.min_w   = ig_rem(2.05f);
                                fli.min_h   = ig_rem(2.05f);
                                ig_node_set_layout(ctx, ft_gh, &fli);
                                IG_INTO(ft_gh) {
                                    IG_TEXT("GitHub", &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                        .non_selectable = true,
                                    });
                                    IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){
                                        .size_rem = 0.76f, .fg_tok = IG_TOK_ACCENT_FG,
                                    });
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (!ig_node_is_null(play_card_node) && play_rt) {
        ig_node_on(ctx, play_card_node, IG_EV_KEY_DOWN, true, home_play_on_key_capture, play_rt);
    }
    if (play_rt) {
        (void)ig_effect_create(ctx, home_play_layout_sync, play_rt);
    }
    if (bp_rt) {
        (void)ig_effect_create(ctx, home_bp_sync_effect, bp_rt);
    }
}

/* ── Section 6 Helper: Built for AI Coding Agents + 4 Bundled Skills + 9 Monochrome Vector Marks ── */

#define HOME_IGNI_AGENT_COUNT 10u

typedef struct {
    ig_node_t chips[HOME_IGNI_AGENT_COUNT];
    ig_node_t vec_a[HOME_IGNI_AGENT_COUNT];
    ig_node_t vec_b[HOME_IGNI_AGENT_COUNT];
    ig_sig_t  hovered;
} home_igni_agents_rt_t;

typedef struct {
    home_igni_agents_rt_t *rt;
    int32_t                idx;
} home_igni_agent_hover_ud_t;

static void home_igni_agent_on_enter_(ig_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    ig_sig_set_i32(ev->ctx, h->rt->hovered, h->idx);
}

static void home_igni_agent_on_leave_(ig_ev_t *ev, void *ud) {
    home_igni_agent_hover_ud_t *h = (home_igni_agent_hover_ud_t *)ud;
    if (!ev || !ev->ctx || !h || !h->rt) return;
    if (ig_sig_get_i32(ev->ctx, h->rt->hovered) == h->idx) {
        ig_sig_set_i32(ev->ctx, h->rt->hovered, -1);
    }
}

static void home_igni_paint_agent_mark_(ig_ctx_t *ctx, uint32_t idx,
                                        ig_node_t va, ig_node_t vb,
                                        ig_rgba_t ink, float rem_scale) {
    const ig_rgba_t clear = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    ig_path_t pa, pb;
    ig_path_init(&pa, ig_alloc_default());
    ig_path_init(&pb, ig_alloc_default());

    ig_rgba_t fa = clear, sa = clear;
    float      swa = 0.0f;
    ig_rgba_t fb = clear, sb = clear;
    float      swb = 0.0f;

    switch (idx) {
        case 0u: {
            /* 1. Antigravity — exact Omarchy agy.svg 6-cubic arch silhouette */
            ig_path_move_to(&pa, 18.931f, 19.283f);
            ig_path_cubic_to(&pa, 19.878f, 19.994f, 21.300f, 19.520f, 19.997f, 18.217f);
            ig_path_cubic_to(&pa, 16.087f, 14.425f, 16.917f,  4.000f, 12.059f,  4.000f);
            ig_path_cubic_to(&pa,  7.202f,  4.000f,  8.031f, 14.425f,  4.122f, 18.217f);
            ig_path_cubic_to(&pa,  2.700f, 19.638f,  4.240f, 19.994f,  5.188f, 19.283f);
            ig_path_cubic_to(&pa,  8.860f, 16.795f,  8.624f, 12.412f, 12.059f, 12.412f);
            ig_path_cubic_to(&pa, 15.495f, 12.412f, 15.258f, 16.795f, 18.931f, 19.283f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 1u: {
            /* 2. Claude Code — crisp 8-ray geometric starburst */
            const float rc = 8.6f;
            const float rd = 7.7f * 0.70710678f;
            ig_path_move_to(&pa, 12.0f - rc, 12.0f); ig_path_line_to(&pa, 12.0f + rc, 12.0f);
            ig_path_move_to(&pa, 12.0f, 12.0f - rc); ig_path_line_to(&pa, 12.0f, 12.0f + rc);
            ig_path_move_to(&pa, 12.0f - rd, 12.0f - rd); ig_path_line_to(&pa, 12.0f + rd, 12.0f + rd);
            ig_path_move_to(&pa, 12.0f + rd, 12.0f - rd); ig_path_line_to(&pa, 12.0f - rd, 12.0f + rd);
            sa  = ink;
            swa = 1.90f * rem_scale;
            ig_path_circle(&pb, 12.0f, 12.0f, 2.0f);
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
                ig_path_move_to(&pa, vx, vy);
                ig_path_line_to(&pa, px, py);
                ig_path_arc(&pa, cx, cy, r, a0, a1, false);
            }
            sa  = ink;
            swa = 1.48f * rem_scale;
            break;
        }
        case 3u: {
            /* 4. Gemini CLI — crisp 4-point concave diamond star */
            ig_path_move_to(&pa, 12.0f, 2.8f);
            ig_path_cubic_to(&pa, 12.0f, 8.2f, 15.8f, 12.0f, 21.2f, 12.0f);
            ig_path_cubic_to(&pa, 15.8f, 12.0f, 12.0f, 15.8f, 12.0f, 21.2f);
            ig_path_cubic_to(&pa, 12.0f, 15.8f, 8.2f, 12.0f, 2.8f, 12.0f);
            ig_path_cubic_to(&pa, 8.2f, 12.0f, 12.0f, 8.2f, 12.0f, 2.8f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 4u: {
            /* 5. OpenCode — crisp geometric square-bracketed >_ terminal mark */
            ig_path_move_to(&pa, 6.4f, 4.4f);
            ig_path_line_to(&pa, 3.4f, 4.4f);
            ig_path_line_to(&pa, 3.4f, 19.6f);
            ig_path_line_to(&pa, 6.4f, 19.6f);
            ig_path_move_to(&pa, 17.6f, 4.4f);
            ig_path_line_to(&pa, 20.6f, 4.4f);
            ig_path_line_to(&pa, 20.6f, 19.6f);
            ig_path_line_to(&pa, 17.6f, 19.6f);
            ig_path_move_to(&pa, 7.6f, 8.8f);
            ig_path_line_to(&pa, 11.2f, 12.0f);
            ig_path_line_to(&pa, 7.6f, 15.2f);
            ig_path_move_to(&pa, 12.6f, 15.2f);
            ig_path_line_to(&pa, 16.4f, 15.2f);
            sa  = ink;
            swa = 1.75f * rem_scale;
            break;
        }
        case 5u: {
            /* 6. Cursor — crisp faceted isometric cube / angled cursor prism */
            ig_path_move_to(&pa, 12.0f, 3.0f);
            ig_path_line_to(&pa, 19.8f, 7.5f);
            ig_path_line_to(&pa, 12.0f, 12.0f);
            ig_path_close(&pa);
            fa = ink;

            ig_path_move_to(&pb, 12.0f, 3.0f);
            ig_path_line_to(&pb, 19.8f, 7.5f);
            ig_path_line_to(&pb, 19.8f, 16.5f);
            ig_path_line_to(&pb, 12.0f, 21.0f);
            ig_path_line_to(&pb, 4.2f, 16.5f);
            ig_path_line_to(&pb, 4.2f, 7.5f);
            ig_path_close(&pb);
            ig_path_move_to(&pb, 4.2f, 7.5f);  ig_path_line_to(&pb, 12.0f, 12.0f);
            ig_path_move_to(&pb, 19.8f, 7.5f); ig_path_line_to(&pb, 12.0f, 12.0f);
            ig_path_move_to(&pb, 12.0f, 12.0f); ig_path_line_to(&pb, 12.0f, 21.0f);
            sb  = ink;
            swb = 1.60f * rem_scale;
            break;
        }
        case 6u: {
            /* 7. Grok — crisp circle intersected by a bold diagonal slash */
            ig_path_circle(&pa, 12.0f, 12.0f, 6.5f);
            sa  = ink;
            swa = 1.80f * rem_scale;
            ig_path_move_to(&pb, 4.0f, 20.0f);
            ig_path_line_to(&pb, 20.0f, 4.0f);
            sb  = ink;
            swb = 2.25f * rem_scale;
            break;
        }
        case 7u: {
            /* 8. GitHub Copilot — crisp rounded visor/goggles silhouette with two eye lenses */
            ig_path_rounded_rect(&pa, 3.0f, 7.4f, 18.0f, 10.2f, 4.5f);
            ig_path_move_to(&pa, 7.0f, 7.4f);
            ig_path_cubic_to(&pa, 7.8f, 4.4f, 16.2f, 4.4f, 17.0f, 7.4f);
            sa  = ink;
            swa = 1.72f * rem_scale;
            ig_path_move_to(&pb, 8.9f, 11.1f);  ig_path_line_to(&pb, 8.9f, 13.9f);
            ig_path_move_to(&pb, 15.1f, 11.1f); ig_path_line_to(&pb, 15.1f, 13.9f);
            sb  = ink;
            swb = 2.20f * rem_scale;
            break;
        }
        case 8u: {
            /* 9. Amp — crisp sharp geometric lightning bolt */
            ig_path_move_to(&pa, 13.6f, 2.8f);
            ig_path_line_to(&pa, 5.0f, 13.3f);
            ig_path_line_to(&pa, 11.3f, 13.3f);
            ig_path_line_to(&pa, 10.4f, 21.2f);
            ig_path_line_to(&pa, 19.0f, 10.7f);
            ig_path_line_to(&pa, 12.7f, 10.7f);
            ig_path_close(&pa);
            fa = ink;
            break;
        }
        case 9u:
        default: {
            /* 10. Pi — crisp geometric pi glyph (horizontal bar + two clean stems, subtle right-foot curl) */
            ig_path_move_to(&pa, 4.4f, 8.0f);
            ig_path_quad_to(&pa, 5.4f, 6.4f, 7.2f, 6.4f);
            ig_path_line_to(&pa, 19.4f, 6.4f);
            ig_path_move_to(&pa, 8.8f, 6.4f);
            ig_path_line_to(&pa, 8.8f, 15.6f);
            ig_path_quad_to(&pa, 8.8f, 18.2f, 7.0f, 18.8f);
            ig_path_move_to(&pa, 15.2f, 6.4f);
            ig_path_line_to(&pa, 15.2f, 16.0f);
            ig_path_quad_to(&pa, 15.2f, 18.8f, 17.4f, 18.8f);
            ig_path_quad_to(&pa, 18.8f, 18.8f, 19.4f, 17.8f);
            sa  = ink;
            swa = 1.92f * rem_scale;
            break;
        }
    }

    if (ig_node_is_alive(ctx, va)) {
        ig_node_set_vector(ctx, va, pa.cmds, pa.count, fa, sa, swa);
        ig_node_set_vector_viewbox(ctx, va, 24.0f, 24.0f);
    }
    if (ig_node_is_alive(ctx, vb)) {
        ig_node_set_vector(ctx, vb, pb.cmds, pb.count, fb, sb, swb);
        ig_node_set_vector_viewbox(ctx, vb, 24.0f, 24.0f);
    }

    ig_path_free(&pa);
    ig_path_free(&pb);
}

static void home_igni_agents_sync_(ig_ctx_t *ctx, void *ud) {
    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt) return;
    int32_t hov = ig_sig_get_i32(ctx, rt->hovered);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!tok) return;

    float rem_scale = ig_clampf(tok->rem_px / 16.0f, 0.78f, 1.32f);
    /* Resolve opaque monochrome ink over chip surface so overlapping strokes never darken junctions */
    ig_rgba_t rest_bg = ig_rgba_over(tok->surface_card, tok->surface_base);
    ig_rgba_t hot_bg  = ig_rgba_over(tok->surface_elevated, tok->surface_base);
    ig_rgba_t ink_rest = ig_rgba_over(tok->fg_secondary, rest_bg);
    ig_rgba_t ink_hot  = ig_rgba_over(tok->fg_primary, hot_bg);
    ink_rest.a = 1.0f;
    ink_hot.a  = 1.0f;

    for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
        bool hot = (hov == (int32_t)i);
        if (ig_node_is_alive(ctx, rt->chips[i])) {
            ig_node_set_bg_tok(ctx, rt->chips[i],
                                hot ? IG_TOK_SURFACE_ELEVATED : IG_TOK_SURFACE_CARD);
        }
        ig_rgba_t ink = hot ? ink_hot : ink_rest;
        home_igni_paint_agent_mark_(ctx, i, rt->vec_a[i], rt->vec_b[i], ink, rem_scale);
    }
}

void site_home_mount_igni_agents_(ig_ctx_t *ctx, site_app_t *app, ig_node_t parent, bool compact) {
    static const char *const k_skills[5] = {
        "igni-craft",
        "igni-components",
        "igni-shaders",
        "igni-testing",
        "igni-backends",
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

    home_igni_agents_rt_t *rt = (home_igni_agents_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(home_igni_agents_rt_t));
    if (!rt) return;
    rt->hovered = ig_sig_i32(ctx, -1);

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.70f),
                        .pad = ig_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f),
                        .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.50f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "AI coding agents and bundled skills",
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Built for AI Coding Agents", &(ig_text_t){
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT(
                    "Every igni command returns structured JSON in milliseconds offline and ships with " IG_BENCH_SKILL_COUNT_STR " built-in Agent Skills so coding agents write WCAG-clean, zero-overflow UI and verify every pixel without guessing.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }

            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                for (uint32_t s = 0u; s < (uint32_t)(sizeof(k_skills) / sizeof(k_skills[0])); s++) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.48f, 0.22f), .max_w = ig_pct(100.0f),
                                    .clip_overflow = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.35f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        IG_TEXT(k_skills[s], &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                        });
                    }
                }
            }

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.55f), .wrap = true,
                            .align_y = IG_CENTER, .w = ig_pct(100.0f) },
                .role   = IG_A11Y_ROLE_GROUP, .a11y_label = "Supported AI coding agents",
            }) {
                for (uint32_t i = 0u; i < HOME_IGNI_AGENT_COUNT; i++) {
                    ig_node_t chip = IG_NODE_NULL;
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(2.15f), .h = ig_rem(2.15f),
                                    .min_w = ig_rem(2.15f), .min_h = ig_rem(2.15f),
                                    .no_shrink = true, .align_x = IG_CENTER, .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                        .role   = IG_A11Y_ROLE_IMAGE, .a11y_label = k_agents[i],
                    }) {
                        chip = ig_builder_parent(ctx);
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(1.22f), .h = ig_rem(1.22f), .no_shrink = true },
                        }) {
                            ig_node_t wrap = ig_builder_parent(ctx);
                            ig_node_set_pointer_events(ctx, wrap, IG_PE_NONE);

                            ig_layout_in_t vli = ig_layout_in_default();
                            vli.pos     = IG_POS_ABSOLUTE;
                            vli.inset_x = ig_px(0.0f);
                            vli.inset_y = ig_px(0.0f);
                            vli.width   = ig_pct(100.0f);
                            vli.height  = ig_pct(100.0f);

                            ig_node_t va = ig_node_create(ctx, IG_NODE_VECTOR);
                            ig_node_append(ctx, wrap, va);
                            ig_node_set_layout(ctx, va, &vli);
                            ig_node_set_pointer_events(ctx, va, IG_PE_NONE);
                            rt->vec_a[i] = va;

                            if (i == 0u || i == 4u || i == 5u || i == 6u) {
                                ig_node_t vb = ig_node_create(ctx, IG_NODE_VECTOR);
                                ig_node_append(ctx, wrap, vb);
                                ig_node_set_layout(ctx, vb, &vli);
                                ig_node_set_pointer_events(ctx, vb, IG_PE_NONE);
                                rt->vec_b[i] = vb;
                            } else {
                                rt->vec_b[i] = IG_NODE_NULL;
                            }
                        }
                    }
                    rt->chips[i] = chip;
                    if (!ig_node_is_null(chip)) {
                        home_igni_agent_hover_ud_t *hud =
                            (home_igni_agent_hover_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(home_igni_agent_hover_ud_t));
                        if (hud) {
                            hud->rt  = rt;
                            hud->idx = (int32_t)i;
                            ig_node_on(ctx, chip, IG_EV_POINTER_ENTER, false, home_igni_agent_on_enter_, hud);
                            ig_node_on(ctx, chip, IG_EV_POINTER_LEAVE, false, home_igni_agent_on_leave_, hud);
                        }
                        if (app && app->tooltips) {
                            ig_tooltip_attach(app->tooltips, chip, k_agents[i]);
                        }
                    }
                }
            }
        }
    }

    (void)ig_effect_create(ctx, home_igni_agents_sync_, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_HOME_H */
