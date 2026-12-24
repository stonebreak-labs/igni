#ifndef IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H
#define IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H

#include <stdbool.h>
#include <stdint.h>

/* ==================== Agentic UI Studio — 3 Guided Workflows + New Chat ==================== */

#define STUDIO_SESSION_COUNT 4u
#define STUDIO_GUIDED_COUNT  3u
#define STUDIO_MAX_STEPS     4u

typedef enum {
    STUDIO_SESS_BUILD_AUDIT = 0,
    STUDIO_SESS_AB_REVIEW   = 1,
    STUDIO_SESS_REVIEW_PINS = 2,
    STUDIO_SESS_NEW_CHAT    = 3
} studio_session_id_t;

typedef enum {
    STUDIO_ACT_NONE = 0,
    STUDIO_ACT_COMPILE_AND_AUDIT,
    STUDIO_ACT_COMPILE_FIX_AND_BP_CHECK,
    STUDIO_ACT_COMPILE_AB_OPEN_REVIEW,
    STUDIO_ACT_AB_SELECT_A,
    STUDIO_ACT_AB_SELECT_B,
    STUDIO_ACT_COMPILE_AND_DROP_PINS,
    STUDIO_ACT_COMPILE_PINS_FIX,
    STUDIO_ACT_RESOLVE_PINS
} studio_step_action_t;

typedef struct {
    const char          *prompt_or_reply;
    const char          *tool_label;
    const char          *code_title;
    const char          *code_src;
    studio_step_action_t action;
} studio_guided_step_t;

typedef struct {
    studio_session_id_t  id;
    const char          *label;
    const char          *user_prompt;
    const char          *summary;
    uint32_t             step_count;
    studio_guided_step_t steps[STUDIO_MAX_STEPS];
} studio_session_spec_t;

/* ── 0ms Default Clean Guest & Build-Audit Fixed Source ──────────────────── */
static const char k_studio_build_buggy[] =
    "#include <igni/short.h>\n"
    "\n"
    "/* Deliberate starter defects: 1.6:1 contrast banner + 16x16 OK button */\n"
    "static void on_ok(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"GPU Telemetry Card\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            ig_node_t banner = ig_build_box(ctx, &(ig_box_t){\n"
    "                .layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.75f), .w = pct(100.0f) },\n"
    "                .style  = { .radius_rem = 0.45f },\n"
    "            });\n"
    "            ig_node_set_bg_color(ctx, banner, ig_rgba(0.32f, 0.33f, 0.36f, 1.0f));\n"
    "            INTO(banner) {\n"
    "                ig_node_t t = TEXT(\n"
    "                    \"GPU frame load 58% on canary node (low 1.6:1 contrast).\",\n"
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
    "                TEXT(\"16x16 button fails WCAG 2.5.8\", .role = IG_TYPE_SMALL,\n"
    "                    .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_studio_build_clean[] =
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
    "} telemetry_t;\n"
    "\n"
    "static void on_boost(ig_ev_t *ev, void *ud) {\n"
    "    telemetry_t *s = (telemetry_t *)ud;\n"
    "    BATCH(ev->ctx) {\n"
    "        float v = ig_get(ev->ctx, s->load) + 0.10f;\n"
    "        ig_set(ev->ctx, s->load, v > 1.0f ? 1.0f : v);\n"
    "        ig_set(ev->ctx, s->pulses, ig_get(ev->ctx, s->pulses) + 1);\n"
    "    }\n"
    "}\n"
    "static void on_reset_panel(ig_ev_t *ev, void *ud) {\n"
    "    telemetry_t *s = (telemetry_t *)ud;\n"
    "    BATCH(ev->ctx) {\n"
    "        ig_set(ev->ctx, s->load, 0.58f);\n"
    "        ig_set(ev->ctx, s->turbo, false);\n"
    "        ig_set(ev->ctx, s->pulses, 0);\n"
    "    }\n"
    "}\n"
    "static void fmt_readout(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    telemetry_t *s = (telemetry_t *)u;\n"
    "    int pct_v = (int)(ig_get(c, s->load) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, \"Load: %d%% | Turbo: %s | Cap: %s | Events: %d\",\n"
    "               pct_v,\n"
    "               ig_get(c, s->turbo) ? \"On\" : \"Off\",\n"
    "               ig_get(c, s->thermal_cap) ? \"85C\" : \"Off\",\n"
    "               ig_get(c, s->pulses));\n"
    "}\n"
    "static void fmt_badge(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    float v = ig_get(c, ((telemetry_t *)u)->load);\n"
    "    ig_str_fmt(b, v >= 0.85f ? \"Peak\" : (v >= 0.45f ? \"Nominal\" : \"Idle\"));\n"
    "}\n"
    "static int32_t calc_tone(ig_ctx_t *c, void *u) {\n"
    "    float v = ig_get(c, ((telemetry_t *)u)->load);\n"
    "    if (v >= 0.85f) return (int32_t)IG_TONE_WARNING;\n"
    "    if (v >= 0.45f) return (int32_t)IG_TONE_SUCCESS;\n"
    "    return (int32_t)IG_TONE_ACCENT;\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    telemetry_t *s = STATE(ctx, telemetry_t);\n"
    "    s->load        = ig_tsig_f32(ctx, 0.58f);\n"
    "    s->turbo       = ig_tsig_bool(ctx, false);\n"
    "    s->thermal_cap = ig_tsig_bool(ctx, true);\n"
    "    s->pulses      = ig_tsig_i32(ctx, 2);\n"
    "    s->readout     = ig_memo_str(ctx, fmt_readout, s);\n"
    "    s->badge_txt   = ig_memo_str(ctx, fmt_badge, s);\n"
    "    s->badge_tone  = ig_memo_i32(ctx, calc_tone, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"GPU Telemetry Card\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.45f)) {\n"
    "                BADGE(.label_sig = s->badge_txt, .tone_sig = s->badge_tone);\n"
    "                TEXT_BIND(s->readout, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true);\n"
    "            }\n"
    "            SLIDER(.label = \"GPU Frame Load\", .value = s->load.sig, .min_val = 0.0f, .max_val = 1.0f, .step = 0.01f);\n"
    "            PROGRESS_BAR(.label = \"Thermal Headroom\", .value = s->load.sig, .tone = IG_TONE_ACCENT);\n"
    "            ROW(.gap = rem(0.85f), .wrap = true, .align_y = IG_CENTER) {\n"
    "                TOGGLE_SWITCH(.label = \"Turbo Clocks\", .checked = s->turbo.sig);\n"
    "                TOGGLE_SWITCH(.label = \"Thermal Cap\", .checked = s->thermal_cap.sig);\n"
    "            }\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Boost +10%\", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID, .on_click = on_boost, .ud = s);\n"
    "                BUTTON(.label = \"Reset Panel\", .variant = IG_BTN_SURFACE, .on_click = on_reset_panel, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* ── Session 2: Real ig_ab_register() Live A/B Review Guest ─────────────── */
static const char k_studio_ab_live[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct {\n"
    "    ig_sig_i32_t  ab;\n"
    "    ig_sig_i32_t  pings;\n"
    "    ig_sig_f32_t  rollout;\n"
    "    ig_sig_bool_t guard;\n"
    "    ig_sig_t      headline;\n"
    "    ig_sig_t      subtitle;\n"
    "    ig_sig_t      ping_lbl;\n"
    "    ig_sig_t      roll_lbl;\n"
    "} edge_ab_t;\n"
    "\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "    edge_ab_t *s = (edge_ab_t *)ud;\n"
    "    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void on_advance(ig_ev_t *ev, void *ud) {\n"
    "    edge_ab_t *s = (edge_ab_t *)ud;\n"
    "    float v = ig_get(ev->ctx, s->rollout) + 0.25f;\n"
    "    if (v > 1.01f) v = 0.25f;\n"
    "    ig_set(ev->ctx, s->rollout, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void fmt_head(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    int32_t opt = ig_get(c, ((edge_ab_t *)u)->ab);\n"
    "    if (opt == 1)      ig_str_fmt(b, \"Edge Node Telemetry Strip\");\n"
    "    else if (opt == 2) ig_str_fmt(b, \"Canary Edge Rollout Console\");\n"
    "    else               ig_str_fmt(b, \"Stonebreak Edge Node\");\n"
    "}\n"
    "static void fmt_sub(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    int32_t opt = ig_get(c, ((edge_ab_t *)u)->ab);\n"
    "    if (opt == 1)      ig_str_fmt(b, \"Live latency, uptime, and zero-layout paint metrics across eu-west-1.\");\n"
    "    else if (opt == 2) ig_str_fmt(b, \"Progressive canary rollout with instant automatic p99 rollback guard.\");\n"
    "    else               ig_str_fmt(b, \"Primary region eu-west-1 serving static WebAssembly bundles.\");\n"
    "}\n"
    "static void fmt_ping(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, \"Checks: %d\", ig_get(c, ((edge_ab_t *)u)->pings));\n"
    "}\n"
    "static void fmt_roll(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    edge_ab_t *s = (edge_ab_t *)u;\n"
    "    int p = (int)(ig_get(c, s->rollout) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, \"Traffic shifted: %d%% | Guard: %s\", p, ig_get(c, s->guard) ? \"Active\" : \"Bypassed\");\n"
    "}\n"
    "\n"
    "static void mount_opt_orig(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
    "    edge_ab_t *s = (edge_ab_t *)ud;\n"
    "    MOUNT(ctx, parent) {\n"
    "        ROW(.gap = rem(0.45f), .align_y = IG_CENTER, .wrap = true) {\n"
    "            BADGE(.label_sig = s->ping_lbl, .tone = IG_TONE_DEFAULT);\n"
    "            BUTTON(.label = \"Ping Node\", .variant = IG_BTN_SOLID, .on_click = on_ping, .ud = s);\n"
    "        }\n"
    "    }\n"
    "}\n"
    "static void mount_opt_a(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
    "    edge_ab_t *s = (edge_ab_t *)ud;\n"
    "    MOUNT(ctx, parent) {\n"
    "        COL(.gap = rem(0.65f), .w = pct(100.0f)) {\n"
    "            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.40f)) {\n"
    "                BADGE(.text = \"Online · eu-west-1\", .tone = IG_TONE_SUCCESS);\n"
    "                BADGE(.label_sig = s->ping_lbl, .tone = IG_TONE_ACCENT);\n"
    "            }\n"
    "            GRID(.cols = \"repeat(auto-fit, minmax(7.0rem, 1fr))\", .gap = rem(0.50f)) {\n"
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
    "}\n"
    "static void mount_opt_b(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
    "    edge_ab_t *s = (edge_ab_t *)ud;\n"
    "    MOUNT(ctx, parent) {\n"
    "        COL(.gap = rem(0.65f), .w = pct(100.0f)) {\n"
    "            BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.65f), .gap = rem(0.30f), .w = pct(100.0f) },\n"
    "                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.45f }) {\n"
    "                ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.35f)) {\n"
    "                    BADGE(.text = \"Canary Live\", .tone = IG_TONE_ACCENT);\n"
    "                    TEXT(\"eu-west-1 · 4x MSAA\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);\n"
    "                }\n"
    "                TEXT_BIND(s->roll_lbl, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            }\n"
    "            PROGRESS_BAR(.label = \"Canary Rollout\", .value = s->rollout.sig, .tone = IG_TONE_ACCENT);\n"
    "            TOGGLE_SWITCH(.label = \"Auto-rollback on p99 spike\", .checked = s->guard.sig);\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Advance +25%\", .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SOLID, .on_click = on_advance, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n"
    "\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    edge_ab_t *s = STATE(ctx, edge_ab_t);\n"
    "    static const char *const k_opts[3]  = { \"Original\", \"Option A: Metrics\", \"Option B: Rollout\" };\n"
    "    static const char *const k_notes[3] = {\n"
    "        \"Compact baseline status card\",\n"
    "        \"3-column live metric strip with zero-layout delta\",\n"
    "        \"Canary traffic rollout console with auto-rollback guard\"\n"
    "    };\n"
    "    s->ab = ig_ab_register(ctx, &(ig_ab_spec_t){\n"
    "        .id = \"edge_card_redesign\",\n"
    "        .title = \"Edge Node Hero Card\",\n"
    "        .description = \"Compare baseline vs metric strip vs canary rollout card.\",\n"
    "        .route = \"\",\n"
    "        .options = k_opts,\n"
    "        .option_notes = k_notes,\n"
    "        .option_count = 3u,\n"
    "        .default_idx = 0,\n"
    "    });\n"
    "    s->pings    = ig_tsig_i32(ctx, 4);\n"
    "    s->rollout  = ig_tsig_f32(ctx, 0.50f);\n"
    "    s->guard    = ig_tsig_bool(ctx, true);\n"
    "    s->headline = ig_memo_str(ctx, fmt_head, s);\n"
    "    s->subtitle = ig_memo_str(ctx, fmt_sub, s);\n"
    "    s->ping_lbl = ig_memo_str(ctx, fmt_ping, s);\n"
    "    s->roll_lbl = ig_memo_str(ctx, fmt_roll, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.elev = IG_ELEV_2, .gap = rem(0.65f)) {\n"
    "            ig_node_t card = ig_builder_parent(ctx);\n"
    "            ig_ab_mark_node(ctx, \"edge_card_redesign\", card);\n"
    "            TEXT_BIND(s->headline, .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            TEXT_BIND(s->subtitle, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            SWITCH(s->ab.sig) {\n"
    "                MATCH(0, mount_opt_orig, s);\n"
    "                MATCH(1, mount_opt_a, s);\n"
    "                MATCH(2, mount_opt_b, s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* Clean baked winners (ig_ab_register stripped!) */
static const char k_studio_ab_baked_orig[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_i32_t pings; ig_sig_t note; } edge_orig_t;\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "    edge_orig_t *s = (edge_orig_t *)ud;\n"
    "    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void fmt_note(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, \"Checks: %d\", ig_get(c, ((edge_orig_t *)u)->pings));\n"
    "}\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    edge_orig_t *s = STATE(ctx, edge_orig_t);\n"
    "    s->pings = ig_tsig_i32(ctx, 4);\n"
    "    s->note  = ig_memo_str(ctx, fmt_note, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Stonebreak Edge Node\", .elev = IG_ELEV_1, .gap = rem(0.65f)) {\n"
    "            TEXT(\"Primary region eu-west-1 serving static WebAssembly bundles.\",\n"
    "                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);\n"
    "            ROW(.gap = rem(0.45f), .align_y = IG_CENTER, .wrap = true) {\n"
    "                BADGE(.label_sig = s->note, .tone = IG_TONE_DEFAULT);\n"
    "                BUTTON(.label = \"Ping Node\", .variant = IG_BTN_SOLID, .on_click = on_ping, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

static const char k_studio_ab_baked_a[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_i32_t pings; ig_sig_t note; } edge_a_t;\n"
    "static void on_ping(ig_ev_t *ev, void *ud) {\n"
    "    edge_a_t *s = (edge_a_t *)ud;\n"
    "    ig_set(ev->ctx, s->pings, ig_get(ev->ctx, s->pings) + 1);\n"
    "}\n"
    "static void fmt_note(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    ig_str_fmt(b, \"Checks: %d\", ig_get(c, ((edge_a_t *)u)->pings));\n"
    "}\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    edge_a_t *s = STATE(ctx, edge_a_t);\n"
    "    s->pings = ig_tsig_i32(ctx, 4);\n"
    "    s->note  = ig_memo_str(ctx, fmt_note, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Edge Node Telemetry Strip\", .elev = IG_ELEV_2, .gap = rem(0.65f)) {\n"
    "            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.40f)) {\n"
    "                BADGE(.text = \"Online · eu-west-1\", .tone = IG_TONE_SUCCESS);\n"
    "                BADGE(.label_sig = s->note, .tone = IG_TONE_ACCENT);\n"
    "            }\n"
    "            GRID(.cols = \"repeat(auto-fit, minmax(7.0rem, 1fr))\", .gap = rem(0.50f)) {\n"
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

static const char k_studio_ab_baked_b[] =
    "#include <igni/short.h>\n"
    "\n"
    "typedef struct { ig_sig_f32_t rollout; ig_sig_bool_t guard; ig_sig_t readout; } edge_b_t;\n"
    "static void on_advance(ig_ev_t *ev, void *ud) {\n"
    "    edge_b_t *s = (edge_b_t *)ud;\n"
    "    float v = ig_get(ev->ctx, s->rollout) + 0.25f;\n"
    "    if (v > 1.01f) v = 0.25f;\n"
    "    ig_set(ev->ctx, s->rollout, v > 1.0f ? 1.0f : v);\n"
    "}\n"
    "static void fmt_ro(ig_ctx_t *c, ig_str_buf_t *b, void *u) {\n"
    "    edge_b_t *s = (edge_b_t *)u;\n"
    "    int p = (int)(ig_get(c, s->rollout) * 100.0f + 0.5f);\n"
    "    ig_str_fmt(b, \"Traffic shifted: %d%% | Guard: %s\", p, ig_get(c, s->guard) ? \"Active\" : \"Bypassed\");\n"
    "}\n"
    "void on_mount(ig_ctx_t *ctx, ig_win_t win, ig_node_t root, void *ud) {\n"
    "    (void)win; (void)ud;\n"
    "    edge_b_t *s = STATE(ctx, edge_b_t);\n"
    "    s->rollout = ig_tsig_f32(ctx, 0.50f);\n"
    "    s->guard   = ig_tsig_bool(ctx, true);\n"
    "    s->readout = ig_memo_str(ctx, fmt_ro, s);\n"
    "    MOUNT(ctx, root) {\n"
    "        CARD(.title = \"Canary Edge Rollout Console\", .elev = IG_ELEV_2, .gap = rem(0.65f)) {\n"
    "            BOX(.layout = { .dir = IG_DIR_COL, .pad = pad_rem(0.65f), .gap = rem(0.30f), .w = pct(100.0f) },\n"
    "                .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .radius_rem = 0.45f }) {\n"
    "                ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .gap = rem(0.35f)) {\n"
    "                    BADGE(.text = \"Canary Live\", .tone = IG_TONE_ACCENT);\n"
    "                    TEXT(\"eu-west-1 · 4x MSAA\", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);\n"
    "                }\n"
    "                TEXT_BIND(s->readout, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);\n"
    "            }\n"
    "            PROGRESS_BAR(.label = \"Canary Rollout\", .value = s->rollout.sig, .tone = IG_TONE_ACCENT);\n"
    "            TOGGLE_SWITCH(.label = \"Auto-rollback on p99 spike\", .checked = s->guard.sig);\n"
    "            ROW(.gap = rem(0.45f), .wrap = true) {\n"
    "                BUTTON(.label = \"Advance +25%\", .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_SOLID, .on_click = on_advance, .ud = s);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* ── Session 3: Review Pins Workflow ────────────────────────────────────── */
static const char k_studio_pins_before[] =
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

static const char k_studio_pins_after[] =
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

static const studio_session_spec_t g_studio_sessions[STUDIO_SESSION_COUNT] = {
    {
        .id          = STUDIO_SESS_BUILD_AUDIT,
        .label       = "Build & Audit",
        .user_prompt = "Build a GPU telemetry widget, run the live WCAG 2.2 AA stage auditor, fix any defects, and verify narrow XS width.",
        .summary     = "Compiles a buggy starter card into the real Workbench stage, catches real WCAG defects, streams a semantic-token C11 fix, and verifies XS & Full breakpoints.",
        .step_count  = 2u,
        .steps       = {
            {
                .prompt_or_reply = "Drafting a first pass of the GPU Telemetry Card and compiling it live into the Workbench stage so the runtime auditor can inspect real contrast and hit targets.",
                .tool_label      = "Edit studio.c (initial draft)",
                .code_title      = "studio.c",
                .code_src        = k_studio_build_buggy,
                .action          = STUDIO_ACT_COMPILE_AND_AUDIT,
            },
            {
                .prompt_or_reply = "The live Workbench stage auditor caught real WCAG defects: 1.6:1 contrast on the raw-color banner and an undersized 16x16 button (< 24x24 px). Replacing raw colors with semantic tokens, adding reactive load controls, and verifying both XS and Full breakpoints.",
                .tool_label      = "Edit studio.c (WCAG fix)",
                .code_title      = "studio.c",
                .code_src        = k_studio_build_clean,
                .action          = STUDIO_ACT_COMPILE_FIX_AND_BP_CHECK,
            },
        },
    },
    {
        .id          = STUDIO_SESS_AB_REVIEW,
        .label       = "A/B Review",
        .user_prompt = "Create two Edge Node Hero Card redesign options using real ig_ab_register() so I can compare them side by side in Workbench A/B Review.",
        .summary     = "Compiles a guest calling real ig_ab_register(), opens Workbench A/B Review with scene-graph diff outlines & word-level LCS diffs, and bakes your chosen winner.",
        .step_count  = 3u,
        .steps       = {
            {
                .prompt_or_reply = "Compiling an Edge Node card that registers Original, Option A (Metrics), and Option B (Rollout) through real ig_ab_register(), then opening the Workbench A/B Review sidebar.",
                .tool_label      = "Edit studio.c (ig_ab_register)",
                .code_title      = "studio.c",
                .code_src        = k_studio_ab_live,
                .action          = STUDIO_ACT_COMPILE_AB_OPEN_REVIEW,
            },
            {
                .prompt_or_reply = "Switching Workbench A/B Review to Option A (Metrics). Watch the live stage highlight modified copy in cyan and the new 3-column telemetry grid in green with word-level diffs in the sidebar.",
                .tool_label      = "Workbench: Select Option A",
                .code_title      = NULL,
                .code_src        = NULL,
                .action          = STUDIO_ACT_AB_SELECT_A,
            },
            {
                .prompt_or_reply = "Now previewing Option B (Rollout) with a canary progress bar and rollback toggle. Try Hold to Peek Original or Pick a winner in the right Workbench sidebar, then click Bake Winner above the chat box.",
                .tool_label      = "Workbench: Select Option B",
                .code_title      = NULL,
                .code_src        = NULL,
                .action          = STUDIO_ACT_AB_SELECT_B,
            },
        },
    },
    {
        .id          = STUDIO_SESS_REVIEW_PINS,
        .label       = "Review Pins",
        .user_prompt = "Mount the Deploy Pipeline card, pin the narrow layout and missing status readout on stage, then fix and resolve both pins.",
        .summary     = "Drops 2 real Review Pins anchored to stage widgets via ig_wb_add_comment(), applies a responsive C11 patch, and resolves both pins with replies.",
        .step_count  = 3u,
        .steps       = {
            {
                .prompt_or_reply = "Mounting the Deploy Pipeline card onto the Workbench stage, anchoring two real Review Pins directly on the widgets, and opening the Workbench Comments drawer.",
                .tool_label      = "Edit studio.c + Drop 2 Pins",
                .code_title      = "studio.c",
                .code_src        = k_studio_pins_before,
                .action          = STUDIO_ACT_COMPILE_AND_DROP_PINS,
            },
            {
                .prompt_or_reply = "Read both open pins from the Workbench. Adding .wrap = true to the action row, a tinted status banner, and a reactive Deployment Progress bar, then hot-reloading and checking XS width.",
                .tool_label      = "Edit studio.c (responsive fix)",
                .code_title      = "studio.c",
                .code_src        = k_studio_pins_after,
                .action          = STUDIO_ACT_COMPILE_PINS_FIX,
            },
            {
                .prompt_or_reply = "Stage audit reports 0 issues across XS and Full breakpoints. Resolving both Review Pins directly in the Workbench with verification notes.",
                .tool_label      = "Workbench: Resolve 2 Pins",
                .code_title      = NULL,
                .code_src        = NULL,
                .action          = STUDIO_ACT_RESOLVE_PINS,
            },
        },
    },
    {
        .id          = STUDIO_SESS_NEW_CHAT,
        .label       = "+ New Chat",
        .user_prompt = "",
        .summary     = "Chat directly with a local OpenAI-compatible server (Ollama / llama.cpp SSE) or opt-in WebGPU WebLLM model to build and audit pure C11 UI live.",
        .step_count  = 0u,
        .steps       = { { 0 } },
    },
};

static inline const studio_session_spec_t *studio_get_session(uint32_t idx) {
    if (idx >= STUDIO_SESSION_COUNT) idx = 0u;
    return &g_studio_sessions[idx];
}

static inline const char *studio_ab_baked_code(int32_t opt_idx) {
    if (opt_idx == 1) return k_studio_ab_baked_a;
    if (opt_idx == 2) return k_studio_ab_baked_b;
    return k_studio_ab_baked_orig;
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_DEMOS_H */
