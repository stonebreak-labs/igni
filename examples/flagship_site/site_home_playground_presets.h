#ifndef IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_PRESETS_H
#define IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_PRESETS_H
/* ==================== Home Inline "Try Pure C11 Live" Playground ==================== */

#define HOME_PLAY_PRESET_COUNT 4u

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
    "        BOX(.pad = pad_xy_rem(0.7f, 0.5f),\n"
    "            .bg_tok = IG_TOK_SURFACE_ELEVATED,\n"
    "                        .radius_rem = 0.45f) {\n"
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

static const char k_home_play_comp_src[] =
    "#include <igni/short.h>\n"
    "typedef struct {\n"
    "  ig_sig_i32_t pings; ig_sig_f32_t headroom;\n"
    "  ig_sig_t ping_txt;  ig_sig_t load_txt; ig_sig_t load_tone;\n"
    "} comp_t;\n"
    "\n"
    "typedef struct {\n"
    "  const char *label; ig_sig_t val_sig; ig_sig_t tone_sig;\n"
    "} status_row_t;\n"
    "COMPONENT(build_status_row, status_row_t, ctx, sp) {\n"
    "  BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
    "      .align_y = IG_CENTER, .pad = pad_xy_rem(0.70f, 0.45f), .min_h = rem(2.2f),\n"
    "      .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f,\n"
    "      .gap = rem(0.45f), .wrap = true) {\n"
    "    TEXT(sp->label ? sp->label : \"Metric\",\n"
    "         .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "    BADGE(.label_sig = sp->val_sig, .tone_sig = sp->tone_sig);\n"
    "  }\n"
    "}\n"
    "#define STATUS_ROW(...) CALL_COMPONENT(build_status_row, status_row_t, __VA_ARGS__)\n"
    "\n"
    "typedef struct { const char *title; const char *badge; } metric_panel_t;\n"
    "CONTAINER(build_metric_panel, metric_panel_t, ctx, sp) {\n"
    "  ig_node_t slot = IG_NODE_NULL;\n"
    "  BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f),\n"
    "      .gap = rem(0.55f), .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.55f) {\n"
    "    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN,\n"
    "        .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {\n"
    "      TEXT(sp->title ? sp->title : \"Panel\",\n"
    "           .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "      BADGE(.text = sp->badge ? sp->badge : \"ISO C11\", .tone = IG_TONE_ACCENT);\n"
    "    }\n"
    "    slot = ig_build_col(ctx, &(ig_col_t){ .w = pct(100.0f), .gap = rem(0.45f) });\n"
    "  }\n"
    "  return slot;\n"
    "}\n"
    "#define METRIC_PANEL(...) CALL_CONTAINER(build_metric_panel, metric_panel_t, __VA_ARGS__)\n"
    "\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "  comp_t *s = (comp_t *)ud;\n"
    "  ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void on_reset(ig_ev_t *ev, void *ud) {\n"
    "  comp_t *s = (comp_t *)ud;\n"
    "  BATCH(ev->ctx) { ig_set(ev->ctx, s->pings, 1); ig_set(ev->ctx, s->headroom, 0.72f); }\n"
    "}\n"
    "static void fmt_pings(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  ig_str_fmt(b, \"%d pings\", (int)ig_get(c, ((comp_t *)u)->pings));\n"
    "}\n"
    "static void fmt_load(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "  int p = (int)(ig_get(c, ((comp_t *)u)->headroom) * 100.0f + 0.5f);\n"
    "  ig_str_fmt(b, \"%d%% ready\", p);\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "  float v = ig_get(c, ((comp_t *)u)->headroom);\n"
    "  return v >= 0.70f ? (int32_t)IG_TONE_SUCCESS\n"
    "       : (v >= 0.35f ? (int32_t)IG_TONE_ACCENT : (int32_t)IG_TONE_WARNING);\n"
    "}\n"
    "static void mount_actions(ig_ctx_t *ctx, comp_t *s) {\n"
    "  VIEW(ctx) {\n"
    "    ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "      BUTTON(.label = \"Ping +1\", .icon = IG_ICON_ZAP,\n"
    "             .variant = IG_BTN_SOLID, .on_click = on_ping, .ud = s);\n"
    "      BUTTON(.label = \"Reset\", .variant = IG_BTN_SURFACE,\n"
    "             .on_click = on_reset, .ud = s);\n"
    "    }\n"
    "  }\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "  (void)win; (void)ud;\n"
    "  comp_t *s = STATE(ctx, comp_t);\n"
    "  s->pings     = ig_tsig_i32(ctx, 1);\n"
    "  s->headroom  = ig_tsig_f32(ctx, 0.72f);\n"
    "  s->ping_txt  = ig_memo_str(ctx, fmt_pings, s);\n"
    "  s->load_txt  = ig_memo_str(ctx, fmt_load, s);\n"
    "  s->load_tone = ig_memo_i32(ctx, calc_tone, s);\n"
    "  MOUNT(ctx, root) {\n"
    "    METRIC_PANEL(.title = \"Custom Components\", .badge = \"ISO C11\") {\n"
    "      ig_node_t r = STATUS_ROW(.label = \"Click Row\", .val_sig = s->ping_txt, .tone_sig = s->load_tone);\n"
    "      ig_node_set_tooltip(ctx, r, \"Decorated with ig_node_set_tooltip + ig_node_on_click\");\n"
    "      ig_node_on_click(ctx, r, on_ping, s);\n"
    "      ig_node_t h = STATUS_ROW(.label = \"Headroom\", .val_sig = s->load_txt, .tone_sig = s->load_tone);\n"
    "      ig_node_set_tooltip(ctx, h, \"Live memo updated with 0 layout passes\");\n"
    "      SLIDER(.label = \"GPU Headroom\", .value = s->headroom.sig,\n"
    "             .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f);\n"
    "      mount_actions(ctx, s);\n"
    "    }\n"
    "  }\n"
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
            .w = ig_pct(100.0f), .h = ig_px(1.0f),
            .bg_tok = IG_TOK_BORDER_SUBTLE,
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
                    .pad = ig_pad_xy_rem(0.70f, 0.50f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.50f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f,
                }) {
                    s->cards[i] = ig_builder_parent(ctx);
                    IG_TEXT(k_lbl[i], &(ig_text_t){
                        .role = IG_TYPE_SMALL, .monospace = true, .fg_tok = IG_TOK_FG_SECONDARY,
                        .overflow = IG_TEXT_ELLIPSIS,
                    });
                    IG_TEXT(k_val[i], &(ig_text_t){
                        .role = IG_TYPE_H3, .monospace = true, .fg_tok = IG_TOK_FG_PRIMARY,
                        .overflow = IG_TEXT_ELLIPSIS,
                    });
                }
            }
        }
    }
    (void)ig_effect_create(ctx, home_play_grid_sync, s);
}

/* ── Preset 3 Native Preview: components.c ── */
typedef struct {
    ig_sig_i32_t pings;
    ig_sig_f32_t headroom;
    ig_sig_t     ping_txt;
    ig_sig_t     load_txt;
    ig_sig_t     load_tone;
} home_play_comp_demo_t;

typedef struct {
    const char *label;
    ig_sig_t    val_sig;
    ig_sig_t    tone_sig;
} home_play_status_row_t;

IG_COMPONENT(home_play_build_status_row, home_play_status_row_t, ctx, sp) {
    IG_BOX(&(ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
        .align_y = IG_CENTER, .pad = ig_pad_xy_rem(0.70f, 0.45f), .min_h = ig_rem(2.2f),
        .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f,
        .gap = ig_rem(0.45f), .wrap = true,
    }) {
        IG_TEXT(sp->label ? sp->label : "Metric", &(ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
        });
        IG_BADGE(&(ig_badge_t){ .label_sig = sp->val_sig, .tone_sig = sp->tone_sig });
    }
}
#define HOME_PLAY_STATUS_ROW(...) IG_CALL_COMPONENT(home_play_build_status_row, home_play_status_row_t, __VA_ARGS__)

typedef struct {
    const char *title;
    const char *badge;
} home_play_metric_panel_t;

IG_CONTAINER(home_play_build_metric_panel, home_play_metric_panel_t, ctx, sp) {
    ig_node_t slot = IG_NODE_NULL;
    IG_BOX(&(ig_box_t){
        .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_rem(0.75f),
        .gap = ig_rem(0.55f), .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.55f,
    }) {
        IG_ROW(&(ig_row_t){
            .w = ig_pct(100.0f), .align_x = IG_SPACE_BETWEEN,
            .align_y = IG_CENTER, .gap = ig_rem(0.45f), .wrap = true,
        }) {
            IG_TEXT(sp->title ? sp->title : "Panel", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            IG_BADGE(&(ig_badge_t){
                .text = sp->badge ? sp->badge : "ISO C11", .tone = IG_TONE_ACCENT,
            });
        }
        slot = ig_build_col(ctx, &(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(0.45f) });
    }
    return slot;
}
#define HOME_PLAY_METRIC_PANEL(...) IG_CALL_CONTAINER(home_play_build_metric_panel, home_play_metric_panel_t, __VA_ARGS__)

static void home_play_comp_on_ping(ig_ev_t *ev, void *ud) {
    home_play_comp_demo_t *s = (home_play_comp_demo_t *)ud;
    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);
}

static void home_play_comp_on_reset(ig_ev_t *ev, void *ud) {
    home_play_comp_demo_t *s = (home_play_comp_demo_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, s->pings, 1);
        ig_set(ev->ctx, s->headroom, 0.72f);
    }
}

static void home_play_comp_fmt_pings(ig_ctx_t *ctx, ig_str_buf_t *b, void *ud) {
    home_play_comp_demo_t *s = (home_play_comp_demo_t *)ud;
    ig_str_fmt(b, "%d pings", (int)ig_get(ctx, s->pings));
}

static void home_play_comp_fmt_load(ig_ctx_t *ctx, ig_str_buf_t *b, void *ud) {
    home_play_comp_demo_t *s = (home_play_comp_demo_t *)ud;
    int p = (int)(ig_get(ctx, s->headroom) * 100.0f + 0.5f);
    ig_str_fmt(b, "%d%% ready", p);
}

static int32_t home_play_comp_calc_tone(ig_ctx_t *ctx, void *ud) {
    float v = ig_get(ctx, ((home_play_comp_demo_t *)ud)->headroom);
    if (v >= 0.70f) return (int32_t)IG_TONE_SUCCESS;
    return (int32_t)(v >= 0.35f ? IG_TONE_ACCENT : IG_TONE_WARNING);
}

static void home_play_comp_mount_actions(ig_ctx_t *ctx, home_play_comp_demo_t *s) {
    IG_VIEW(ctx) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
            IG_BUTTON(&(ig_btn_t){
                .label = "Ping +1", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_SOLID, .on_click = home_play_comp_on_ping, .ud = s,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Reset", .variant = IG_BTN_SURFACE,
                .on_click = home_play_comp_on_reset, .ud = s,
            });
        }
    }
}

static void home_play_comp_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {
    (void)win; (void)ud;
    home_play_comp_demo_t *s = (home_play_comp_demo_t *)ig_scope_calloc(ctx, 1u, sizeof(*s));
    if (!s) return;
    s->pings     = ig_tsig_i32(ctx, 1);
    s->headroom  = ig_tsig_f32(ctx, 0.72f);
    s->ping_txt  = ig_memo_str(ctx, home_play_comp_fmt_pings, s);
    s->load_txt  = ig_memo_str(ctx, home_play_comp_fmt_load, s);
    s->load_tone = ig_memo_i32(ctx, home_play_comp_calc_tone, s);
    IG_MOUNT(ctx, root) {
        HOME_PLAY_METRIC_PANEL(.title = "Custom Components", .badge = "ISO C11") {
            ig_node_t r = HOME_PLAY_STATUS_ROW(
                .label = "Click Row", .val_sig = s->ping_txt, .tone_sig = s->load_tone);
            ig_node_set_tooltip(ctx, r, "Decorated with ig_node_set_tooltip + ig_node_on_click");
            ig_node_on_click(ctx, r, home_play_comp_on_ping, s);
            ig_node_t h = HOME_PLAY_STATUS_ROW(
                .label = "Headroom", .val_sig = s->load_txt, .tone_sig = s->load_tone);
            ig_node_set_tooltip(ctx, h, "Live memo updated with 0 layout passes");
            IG_SLIDER(&(ig_slider_t){
                .label = "GPU Headroom", .value = s->headroom.sig,
                .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
            });
            home_play_comp_mount_actions(ctx, s);
        }
    }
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
    { "components.c",  "Load components.c preset",  k_home_play_comp_src,    home_play_comp_mount    },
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

#endif /* IGNI_FLAGSHIP_SITE_HOME_PLAYGROUND_PRESETS_H */
