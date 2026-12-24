#ifndef IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H
#define IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ==================== Guided AI Workbench Demos (Pure ISO C11, <igni/short.h>) ==================== */

#define STUDIO_DEMO_COUNT 4u

typedef enum {
    STUDIO_DEMO_CONTRAST = 0,
    STUDIO_DEMO_AB       = 1,
    STUDIO_DEMO_REACTIVE = 2,
    STUDIO_DEMO_PINS     = 3
} studio_demo_id_t;

typedef struct {
    studio_demo_id_t id;
    const char      *title;
    const char      *short_title;
    const char      *summary;
    const char      *code_before;
    const char      *code_after;
    const char      *code_opt_a;
    const char      *code_opt_b;
    const char      *opt_a_title;
    const char      *opt_b_title;
    const char      *opt_a_desc;
    const char      *opt_b_desc;
} studio_demo_spec_t;

/* ── Demo 0: Fix Contrast & Overflow ─────────────────────────────────────── */
static const char k_demo0_before[] =
    "#include <igni/short.h>\n"
    "\n"
    "/* Starter card with low contrast (1.6:1) and undersized 16x16 button */\n"
    "static void on_ok(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Release Status Card\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            ig_node_t banner = ig_build_box(ctx, &(ig_box_t){\n"
    "                .layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.75f), .w = pct(100.0f) },\n"
    "                .style  = { .radius_rem = 0.45f },\n"
    "            });\n"
    "            ig_node_set_bg_color(ctx, banner, ig_rgba(0.32f, 0.33f, 0.36f, 1.0f));\n"
    "            INTO(banner) {\n"
    "                ig_node_t t = TEXT(\n"
    "                    \"Build v0.4.0 staged on canary cluster (low 1.6:1 contrast).\",\n"
    "                    .role = IG_TYPE_BODY, .wrap = true);\n"
    "                ig_node_set_fg_color(ctx, t, ig_rgba(0.46f, 0.47f, 0.50f, 1.0f));\n"
    "            }\n"
    "            ROW(.gap = rem(0.50f), .align_y = IG_CENTER) {\n"
    "                ig_node_t tiny = BUTTON(.label = \"Ok\", .a11y_label = \"Undersized OK\",\n"
    "                    .variant = IG_BTN_SOLID, .on_click = on_ok);\n"
    "                ig_layout_in_t li = *ig_node_get_layout(ctx, tiny);\n"
    "                li.width = px(16.0f); li.height = px(16.0f);\n"
    "                li.min_w = px(16.0f); li.min_h  = px(16.0f);\n"
    "                li.pad   = pad_xy_rem(0.0f, 0.0f);\n"
    "                ig_node_set_layout(ctx, tiny, &li);\n"
    "                TEXT(\"16x16 target fails WCAG 2.5.8\", .role = IG_TYPE_SMALL,\n"
    "                    .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_demo0_after[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_bool_t published; ig_sig_t status_lbl; ig_sig_t status_tone; } rel_t;\n"
    "\n"
    "static void on_publish(ig_ev_t *ev, void *ud) {\n"
    "    rel_t *s = (rel_t *)ud;\n"
    "    ig_set(ev->ctx, s->published, !ig_get(ev->ctx, s->published));\n"
    "}\n"
    "static void fmt_status(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, ig_get(c, ((rel_t *)u)->published) ? \"Published\" : \"Staged\");\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "    return ig_get(c, ((rel_t *)u)->published) ? (int32_t)IG_TONE_SUCCESS : (int32_t)IG_TONE_ACCENT;\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    rel_t *s = STATE(ctx, rel_t);\n"
    "    s->published   = ig_tsig_bool(ctx, false);\n"
    "    s->status_lbl  = ig_memo_str(ctx, fmt_status, s);\n"
    "    s->status_tone = ig_memo_i32(ctx, calc_tone, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Release Status Card\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            ROW(.gap = rem(0.50f), .align_y = IG_CENTER, .wrap = true) {\n"
    "                BADGE(.label_sig = s->status_lbl, .tone_sig = s->status_tone);\n"
    "                TEXT(\"WCAG AA tokens verified (>= 7:1 contrast)\",\n"
    "                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            }\n"
    "            BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.75f), .w = pct(100.0f) },\n"
    "                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f }) {\n"
    "                TEXT(\"Build v0.4.0 staged on canary cluster and ready for rollout.\",\n"
    "                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            }\n"
    "            ROW(.gap = rem(0.50f), .align_y = IG_CENTER, .wrap = true) {\n"
    "                BUTTON(.label = \"Publish Build\", .icon = IG_ICON_CHECK,\n"
    "                    .variant = IG_BTN_SOLID, .on_click = on_publish, .ud = s);\n"
    "                BUTTON(.label = \"View Changelog\", .variant = IG_BTN_SURFACE,\n"
    "                    .on_click = on_publish, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* ── Demo 1: Hero Card A/B Redesign ──────────────────────────────────────── */
static const char k_demo1_orig[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_i32_t pings; ig_sig_t note; } node_t;\n"
    "\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "    node_t *s = (node_t *)ud;\n"
    "    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void fmt_note(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, \"Health checks run: %d\", ig_get(c, ((node_t *)u)->pings));\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    node_t *s = STATE(ctx, node_t);\n"
    "    s->pings = ig_tsig_i32(ctx, 1);\n"
    "    s->note  = ig_memo_str(ctx, fmt_note, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Stonebreak Edge Node\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            TEXT(\"Primary region eu-west-1 serving static WASM bundles.\",\n"
    "                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            TEXT_BIND(s->note, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Ping Node\", .variant = IG_BTN_SOLID,\n"
    "                    .on_click = on_ping, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_demo1_opt_a[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_i32_t pings; ig_sig_t note; } node_a_t;\n"
    "\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "    node_a_t *s = (node_a_t *)ud;\n"
    "    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void fmt_note(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, \"Checks: %d\", ig_get(c, ((node_a_t *)u)->pings));\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    node_a_t *s = STATE(ctx, node_a_t);\n"
    "    s->pings = ig_tsig_i32(ctx, 4);\n"
    "    s->note  = ig_memo_str(ctx, fmt_note, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Stonebreak Edge Node\", .elev = IG_ELEV_2, .gap = rem(0.70f)) {\n"
    "            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.40f)) {\n"
    "                BADGE(.text = \"Online · eu-west-1\", .tone = IG_TONE_SUCCESS);\n"
    "                BADGE(.label_sig = s->note, .tone = IG_TONE_ACCENT);\n"
    "            }\n"
    "            GRID(.cols = \"repeat(auto-fit, minmax(7.2rem, 1fr))\", .gap = rem(0.50f)) {\n"
    "                BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.60f), .gap = rem(0.15f) },\n"
    "                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f }) {\n"
    "                    TEXT(\"UPTIME\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);\n"
    "                    TEXT(\"99.98%\", .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true);\n"
    "                }\n"
    "                BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.60f), .gap = rem(0.15f) },\n"
    "                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f }) {\n"
    "                    TEXT(\"P99 FRAME\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);\n"
    "                    TEXT(\"0.38 ms\", .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true);\n"
    "                }\n"
    "                BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.60f), .gap = rem(0.15f) },\n"
    "                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f }) {\n"
    "                    TEXT(\"LAYOUTS\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);\n"
    "                    TEXT(\"0 delta\", .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true);\n"
    "                }\n"
    "            }\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Ping Node\", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID, .on_click = on_ping, .ud = s);\n"
    "                BUTTON(.label = \"Drain Traffic\", .variant = IG_BTN_SURFACE, .on_click = on_ping, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_demo1_opt_b[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_f32_t rollout; ig_sig_bool_t canary; ig_sig_t readout; } node_b_t;\n"
    "\n"
    "static void on_advance(ig_ev_t *ev, void *ud) {\n"
    "    node_b_t *s = (node_b_t *)ud;\n"
    "    float v = ig_get(ev->ctx, s->rollout) + 0.25f;\n"
    "    if (v > 1.01f) v = 0.25f;\n"
    "    ig_set(ev->ctx, s->rollout, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void fmt_ro(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    node_b_t *s = (node_b_t *)u;\n"
    "    int pct_v = (int)(ig_get(c, s->rollout) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, \"Traffic shifted: %d%% | Canary guard: %s\",\n"
    "               pct_v, ig_get(c, s->canary) ? \"Active\" : \"Bypassed\");\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    node_b_t *s = STATE(ctx, node_b_t);\n"
    "    s->rollout = ig_tsig_f32(ctx, 0.50f);\n"
    "    s->canary  = ig_tsig_bool(ctx, true);\n"
    "    s->readout = ig_memo_str(ctx, fmt_ro, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Stonebreak Edge Rollout\", .elev = IG_ELEV_2, .gap = rem(0.70f)) {\n"
    "            BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.70f), .gap = rem(0.35f), .w = pct(100.0f) },\n"
    "                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.50f }) {\n"
    "                ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.40f)) {\n"
    "                    BADGE(.text = \"v0.4.0 Featured\", .tone = IG_TONE_ACCENT);\n"
    "                    TEXT(\"eu-west-1 · 4x MSAA\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);\n"
    "                }\n"
    "                TEXT_BIND(s->readout, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            }\n"
    "            PROGRESS_BAR(.label = \"Canary Rollout\", .value = s->rollout.sig, .tone = IG_TONE_ACCENT);\n"
    "            TOGGLE_SWITCH(.label = \"Auto-rollback on p99 spike\", .checked = s->canary.sig);\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Advance +25%\", .icon = IG_ICON_ARROW_RIGHT,\n"
    "                    .variant = IG_BTN_SOLID, .on_click = on_advance, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* ── Demo 2: Interactive Reactive Dashboard (Clean Default on Mount!) ─────── */
static const char k_demo2_before[] =
    "#include <igni/short.h>\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Reactive Telemetry Panel\", .elev = IG_ELEV_1, .gap = rem(0.60f)) {\n"
    "            TEXT(\"Preparing multi-signal sliders, toggles, and 0-layout readouts...\",\n"
    "                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_demo2_after[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct {\n"
    "    ig_sig_f32_t  load;\n"
    "    ig_sig_bool_t turbo;\n"
    "    ig_sig_bool_t thermal_cap;\n"
    "    ig_sig_i32_t  pulses;\n"
    "    ig_sig_t      readout;\n"
    "    ig_sig_t      badge_txt;\n"
    "    ig_sig_t      badge_tone;\n"
    "} dash_t;\n"
    "\n"
    "static void on_boost(ig_ev_t *ev, void *ud) {\n"
    "    dash_t *s = (dash_t *)ud;\n"
    "    BATCH(ev->ctx) {\n"
    "        float v = ig_get(ev->ctx, s->load) + 0.10f;\n"
    "        ig_set(ev->ctx, s->load, v > 1.0f ? 1.0f : v);\n"
    "        ig_set(ev->ctx, s->pulses, ig_get(ev->ctx, s->pulses) + 1);\n"
    "    }\n"
    "}\n"
    "static void on_reset_dash(ig_ev_t *ev, void *ud) {\n"
    "    dash_t *s = (dash_t *)ud;\n"
    "    BATCH(ev->ctx) {\n"
    "        ig_set(ev->ctx, s->load, 0.58f);\n"
    "        ig_set(ev->ctx, s->turbo, false);\n"
    "        ig_set(ev->ctx, s->pulses, 0);\n"
    "    }\n"
    "}\n"
    "static void fmt_readout(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    dash_t *s = (dash_t *)u;\n"
    "    int pct_v = (int)(ig_get(c, s->load) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, \"Load: %d%% | Turbo: %s | Cap: %s | Events: %d\",\n"
    "               pct_v,\n"
    "               ig_get(c, s->turbo) ? \"On\" : \"Off\",\n"
    "               ig_get(c, s->thermal_cap) ? \"85C\" : \"Off\",\n"
    "               ig_get(c, s->pulses));\n"
    "}\n"
    "static void fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    float v = ig_get(c, ((dash_t *)u)->load);\n"
    "    ig_str_fmt(b, v >= 0.85f ? \"Peak\" : (v >= 0.45f ? \"Nominal\" : \"Idle\"));\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "    float v = ig_get(c, ((dash_t *)u)->load);\n"
    "    if (v >= 0.85f) return (int32_t)IG_TONE_WARNING;\n"
    "    if (v >= 0.45f) return (int32_t)IG_TONE_SUCCESS;\n"
    "    return (int32_t)IG_TONE_ACCENT;\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    dash_t *s = STATE(ctx, dash_t);\n"
    "    s->load        = ig_tsig_f32(ctx, 0.58f);\n"
    "    s->turbo       = ig_tsig_bool(ctx, false);\n"
    "    s->thermal_cap = ig_tsig_bool(ctx, true);\n"
    "    s->pulses      = ig_tsig_i32(ctx, 2);\n"
    "    s->readout     = ig_memo_str(ctx, fmt_readout, s);\n"
    "    s->badge_txt   = ig_memo_str(ctx, fmt_badge, s);\n"
    "    s->badge_tone  = ig_memo_i32(ctx, calc_tone, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Reactive Telemetry Panel\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.45f)) {\n"
    "                BADGE(.label_sig = s->badge_txt, .tone_sig = s->badge_tone);\n"
    "                TEXT_BIND(s->readout, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true);\n"
    "            }\n"
    "            SLIDER(.label = \"GPU Frame Load\", .value = s->load.sig, .min_val = 0.0f, .max_val = 1.0f, .step = 0.01f);\n"
    "            PROGRESS_BAR(.label = \"Headroom\", .value = s->load.sig, .tone = IG_TONE_ACCENT);\n"
    "            ROW(.gap = rem(0.85f), .wrap = true, .align_y = IG_CENTER) {\n"
    "                TOGGLE_SWITCH(.label = \"Turbo Clocks\", .checked = s->turbo.sig);\n"
    "                TOGGLE_SWITCH(.label = \"Thermal Cap\", .checked = s->thermal_cap.sig);\n"
    "            }\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Boost +10%\", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID, .on_click = on_boost, .ud = s);\n"
    "                BUTTON(.label = \"Reset Panel\", .variant = IG_BTN_SURFACE, .on_click = on_reset_dash, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* ── Demo 3: Resolve Review Pins ─────────────────────────────────────────── */
static const char k_demo3_before[] =
    "#include <igni/short.h>\n"
    "\n"
    "static void on_act(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Deploy Pipeline\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            TEXT(\"Staging artifact sha256:9f41e8 ready for promotion.\",\n"
    "                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            ROW(.gap = rem(0.45f)) {\n"
    "                BUTTON(.label = \"Deploy\", .variant = IG_BTN_SOLID, .on_click = on_act);\n"
    "                BUTTON(.label = \"Logs\", .variant = IG_BTN_SURFACE, .on_click = on_act);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_demo3_after[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_f32_t progress; ig_sig_t status; } pipe_t;\n"
    "\n"
    "static void on_step_deploy(ig_ev_t *ev, void *ud) {\n"
    "    pipe_t *s = (pipe_t *)ud;\n"
    "    float v = ig_get(ev->ctx, s->progress) + 0.25f;\n"
    "    if (v > 1.01f) v = 0.25f;\n"
    "    ig_set(ev->ctx, s->progress, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void on_rollback(ig_ev_t *ev, void *ud) {\n"
    "    ig_set(ev->ctx, ((pipe_t *)ud)->progress, 0.25f);\n"
    "}\n"
    "static void fmt_pipe(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    int p = (int)(ig_get(c, ((pipe_t *)u)->progress) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, p >= 100 ? \"Rollout complete (100%%) · all health probes green\"\n"
    "                           : \"Promoting release (%d%%) · zero failed probes\", p);\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    pipe_t *s = STATE(ctx, pipe_t);\n"
    "    s->progress = ig_tsig_f32(ctx, 0.75f);\n"
    "    s->status   = ig_memo_str(ctx, fmt_pipe, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Deploy Pipeline\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            BOX(.layout = { .dir = IG_DIR_ROW, .gap = rem(0.45f), .align_y = IG_CENTER,\n"
    "                            .wrap = true, .pad = pad_xy_rem(0.70f, 0.55f), .w = pct(100.0f) },\n"
    "                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.45f }) {\n"
    "                ICON(IG_ICON_CHECK, .size_rem = 0.95f, .fg_tok = IG_TOK_SUCCESS_FG);\n"
    "                BADGE(.text = \"Healthy\", .tone = IG_TONE_SUCCESS);\n"
    "                TEXT_BIND(s->status, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            }\n"
    "            PROGRESS_BAR(.label = \"Deployment Progress\", .value = s->progress.sig, .tone = IG_TONE_SUCCESS);\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Advance +25%\", .icon = IG_ICON_PLAY,\n"
    "                    .variant = IG_BTN_SOLID, .on_click = on_step_deploy, .ud = s);\n"
    "                BUTTON(.label = \"Rollback\", .variant = IG_BTN_SURFACE,\n"
    "                    .on_click = on_rollback, .ud = s);\n"
    "                BUTTON(.label = \"View Logs\", .variant = IG_BTN_GHOST,\n"
    "                    .on_click = on_step_deploy, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const studio_demo_spec_t g_studio_demos[STUDIO_DEMO_COUNT] = {
    {
        .id          = STUDIO_DEMO_CONTRAST,
        .title       = "1. Fix Contrast & Overflow",
        .short_title = "1. Fix Contrast",
        .summary     = "Compiles a card with real 1.6:1 contrast & 16px target bugs, runs ig_audit_window(), pins the defect, applies the C11 token fix, and proves 0 issues.",
        .code_before = k_demo0_before,
        .code_after  = k_demo0_after,
    },
    {
        .id          = STUDIO_DEMO_AB,
        .title       = "2. Hero Card A/B Redesign",
        .short_title = "2. A/B Redesign",
        .summary     = "Generates two Stonebreak redesigns (Option A metric strip vs Option B featured rollout), opens live A/B Review with line diffs, and bakes the chosen winner.",
        .code_before = k_demo1_orig,
        .code_after  = k_demo1_opt_a,
        .code_opt_a  = k_demo1_opt_a,
        .code_opt_b  = k_demo1_opt_b,
        .opt_a_title = "Option A: Compact Metric Strip",
        .opt_b_title = "Option B: Featured Rollout Card",
        .opt_a_desc  = "3-column responsive metric grid (Uptime, p99 frame, 0 layout delta) with dual status badges and wrapping action row.",
        .opt_b_desc  = "Tinted rollout summary banner, live progress bar bound to a float signal, auto-rollback toggle, and Advance +25% action.",
    },
    {
        .id          = STUDIO_DEMO_REACTIVE,
        .title       = "3. Reactive Dashboard",
        .short_title = "3. Reactive",
        .summary     = "Builds a multi-signal control panel (slider, toggles, formatted memo readout, progress bar) proving 0 layout passes on live updates.",
        .code_before = k_demo2_before,
        .code_after  = k_demo2_after,
    },
    {
        .id          = STUDIO_DEMO_PINS,
        .title       = "4. Resolve Review Pins",
        .short_title = "4. Review Pins",
        .summary     = "Reads 2 open stage pins (wrap narrow buttons + add status alert & progress), applies targeted C11 edits, verifies XS narrow width, and resolves both pins.",
        .code_before = k_demo3_before,
        .code_after  = k_demo3_after,
    },
};

static inline const studio_demo_spec_t *studio_get_demo(uint32_t idx) {
    if (idx >= STUDIO_DEMO_COUNT) idx = STUDIO_DEMO_REACTIVE;
    return &g_studio_demos[idx];
}

/* ==================== Pure-C11 Line Diff Engine for A/B Review ==================== */

#define STUDIO_DIFF_MAX_LINES 32u

typedef enum {
    STUDIO_DIFF_EQ  = 0,
    STUDIO_DIFF_DEL = 1,
    STUDIO_DIFF_ADD = 2
} studio_diff_kind_t;

typedef struct {
    studio_diff_kind_t kind;
    char               text[128];
} studio_diff_line_t;

typedef struct {
    studio_diff_line_t lines[STUDIO_DIFF_MAX_LINES];
    uint32_t           count;
    uint32_t           added;
    uint32_t           removed;
} studio_diff_t;

typedef struct {
    const char *ptr;
    size_t      len;
} studio_line_slice_t;

static inline uint32_t studio_split_lines_(const char *src, studio_line_slice_t *out, uint32_t max_n) {
    if (!src || !out || max_n == 0u) return 0u;
    uint32_t n = 0u;
    const char *p = src;
    while (*p && n < max_n) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        out[n].ptr = p;
        out[n].len = len;
        n++;
        if (!nl) break;
        p = nl + 1;
    }
    return n;
}

static inline bool studio_line_eq_(studio_line_slice_t a, studio_line_slice_t b) {
    return a.len == b.len && (a.len == 0u || memcmp(a.ptr, b.ptr, a.len) == 0);
}

static inline void studio_diff_push_(studio_diff_t *d, studio_diff_kind_t k, studio_line_slice_t s) {
    if (k == STUDIO_DIFF_ADD) d->added++;
    else if (k == STUDIO_DIFF_DEL) d->removed++;
    if (d->count >= STUDIO_DIFF_MAX_LINES) return;
    studio_diff_line_t *dl = &d->lines[d->count++];
    dl->kind = k;
    char pfx = (k == STUDIO_DIFF_ADD) ? '+' : (k == STUDIO_DIFF_DEL ? '-' : ' ');
    size_t n = s.len;
    if (n > sizeof(dl->text) - 4u) n = sizeof(dl->text) - 4u;
    dl->text[0] = pfx;
    dl->text[1] = ' ';
    if (n > 0u) memcpy(dl->text + 2, s.ptr, n);
    dl->text[2u + n] = '\0';
}

static inline void studio_compute_line_diff(const char *orig, const char *cand, studio_diff_t *out) {
    memset(out, 0, sizeof(*out));
    if (!orig || !cand) return;
    studio_line_slice_t a[96], b[96];
    uint32_t na = studio_split_lines_(orig, a, 96u);
    uint32_t nb = studio_split_lines_(cand, b, 96u);
    uint32_t ia = 0u, ib = 0u;

    while (ia < na || ib < nb) {
        if (ia < na && ib < nb && studio_line_eq_(a[ia], b[ib])) {
            ia++;
            ib++;
            continue;
        }
        /* Look ahead up to 10 lines for next sync anchor */
        uint32_t best_a = na, best_b = nb, best_cost = 999u;
        for (uint32_t da = 0u; da < 10u && ia + da < na; da++) {
            for (uint32_t db = 0u; db < 10u && ib + db < nb; db++) {
                if (studio_line_eq_(a[ia + da], b[ib + db]) && da + db < best_cost) {
                    best_cost = da + db;
                    best_a = ia + da;
                    best_b = ib + db;
                }
            }
        }
        if (best_cost < 999u) {
            while (ia < best_a) studio_diff_push_(out, STUDIO_DIFF_DEL, a[ia++]);
            while (ib < best_b) studio_diff_push_(out, STUDIO_DIFF_ADD, b[ib++]);
            if (ia < na && ib < nb) {
                studio_diff_push_(out, STUDIO_DIFF_EQ, a[ia]);
                ia++;
                ib++;
            }
        } else {
            if (ia < na) studio_diff_push_(out, STUDIO_DIFF_DEL, a[ia++]);
            if (ib < nb) studio_diff_push_(out, STUDIO_DIFF_ADD, b[ib++]);
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H */
