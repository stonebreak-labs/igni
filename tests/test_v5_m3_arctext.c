/*
 * Igni v0.5.0-M3 Slice W1 (Item 19): Opt-In Curved / Arched Text Primitive (IG_ARC_TEXT / ARC_TEXT)
 * Verifies 0 B hot_slab growth, upward/downward/flat/extreme circular-arc geometry,
 * UTF-8 multi-byte & combining-mark cluster segmentation, exact rotated-glyph AABB containment,
 * reactive text_sig / rise_rem_sig / 0-layout fg_sig updates, a11y & hit-testing,
 * WCAG 1.4.3 contrast auditing across all 4 presets / fonts / DPIs, and 0-leak disposal.
 */

#define IG_SHORT_NAMES
#include <igni/igni.h>
#include "../src/core/ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t g_pass = 0u;
static uint32_t g_fail = 0u;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

typedef struct {
    ig_rect_t     rect;
    ig_affine2d_t tf;
    bool          has_tf;
    uint8_t       text_align;
    ig_rgba_t     color;
    char          text[32];
    uint32_t      text_len;
} arc_draw_t;

static uint32_t collect_arc_draws(const ig_render_plan_t *plan,
                                  arc_draw_t *out, uint32_t cap,
                                  int32_t *out_layer_bal) {
    uint32_t count = 0u;
    int32_t bal = 0;
    ig_affine2d_t tf_stack[16];
    bool has_tf_stack[16];
    uint32_t sp = 0u;
    tf_stack[0] = ig_affine_identity();
    has_tf_stack[0] = false;

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t *c = &plan->cmds[i];
        if (c->kind == IG_CMD_LAYER_PUSH) {
            bal++;
            if (sp + 1u < 16u) {
                sp++;
                tf_stack[sp] = c->transform;
                has_tf_stack[sp] = true;
            }
        } else if (c->kind == IG_CMD_LAYER_POP) {
            bal--;
            if (sp > 0u) sp--;
        } else if (c->kind == IG_CMD_TEXT) {
            if (out && count < cap) {
                arc_draw_t *d = &out[count];
                memset(d, 0, sizeof(*d));
                d->rect       = c->rect;
                d->tf         = tf_stack[sp];
                d->has_tf     = has_tf_stack[sp];
                d->text_align = c->text_align;
                d->color      = c->color;
                d->text_len   = c->text_len;
                uint32_t cp = c->text_len < (sizeof(d->text) - 1u)
                            ? c->text_len : (uint32_t)(sizeof(d->text) - 1u);
                if (cp > 0u && plan->text_arena) {
                    memcpy(d->text, plan->text_arena + c->text_offset, cp);
                }
                d->text[cp] = '\0';
            }
            count++;
        }
    }
    if (out_layer_bal) *out_layer_bal = bal;
    return count;
}

static bool all_rotated_corners_inside(const arc_draw_t *draws, uint32_t count, ig_rect_t bounds) {
    const float eps = 0.75f;
    for (uint32_t i = 0u; i < count; i++) {
        ig_rect_t r = draws[i].rect;
        if (!isfinite(r.x) || !isfinite(r.y) || !isfinite(r.w) || !isfinite(r.h)) return false;
        if (!isfinite(draws[i].tf.rot_rad)) return false;
        ig_vec2_t corners[4] = {
            { r.x,       r.y       },
            { r.x + r.w, r.y       },
            { r.x,       r.y + r.h },
            { r.x + r.w, r.y + r.h }
        };
        for (int k = 0; k < 4; k++) {
            ig_vec2_t p = draws[i].has_tf
                        ? ig_affine_apply_rect(draws[i].tf, r, corners[k])
                        : corners[k];
            if (!isfinite(p.x) || !isfinite(p.y)) return false;
            if (p.x < bounds.x - eps || p.x > bounds.x + bounds.w + eps ||
                p.y < bounds.y - eps || p.y > bounds.y + bounds.h + eps) {
                return false;
            }
        }
    }
    return true;
}

static ig_vec2_t mock_measure_w(const char *s, size_t len, float fpx,
                                bool mono, uint8_t weight, bool wrap,
                                float max_w, void *ud) {
    (void)mono; (void)wrap; (void)max_w;
    uint32_t *calls = (uint32_t *)ud;
    if (calls) (*calls)++;
    float w = 0.0f;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)s[i] & 0xC0u) != 0x80u) {
            w += (s[i] == 'i' || s[i] == 'l') ? (fpx * 0.32f) : (fpx * 0.62f);
        }
    }
    w *= (weight >= 2u ? 1.08f : 1.0f);
    ig_vec2_t out = { ceilf(w) + 1.0f, ceilf(fpx * 1.40f) };
    return out;
}

static void on_arc_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    uint32_t *hits = (uint32_t *)ud;
    if (hits) (*hits)++;
}

/* ==================== Test 1: Hot-Slab Invariant ==================== */

static void test_hot_slab_invariants(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "sizeof(ig_layout_hot_t) == 64 B");
    CHECK(sizeof(ig_style_hot_t)  == 40u, "sizeof(ig_style_hot_t) == 40 B");
}

/* ==================== Test 2: Upward / Downward / Flat / Extreme Arcs ==================== */

static void test_arc_curves_and_edge_cases(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created for curve tests");
    ig_win_t win = ig_win_create(ctx, "ArcCurves", 800.0f, 600.0f, 1.0f);

    ig_node_t n_up = IG_NODE_NULL, n_dn = IG_NODE_NULL, n_flat = IG_NODE_NULL;
    ig_node_t n_ext = IG_NODE_NULL, n_one = IG_NODE_NULL, n_empty = IG_NODE_NULL;
    ig_node_t n_utf8 = IG_NODE_NULL, n_nfd = IG_NODE_NULL, n_wide = IG_NODE_NULL;
    ig_node_t n_nan = IG_NODE_NULL;
    uint32_t meas_calls = 0u;
    ig_layout_set_measurer_w(ctx, mock_measure_w, &meas_calls);

    MOUNT_WIN(ctx, win) {
        COL(.gap = rem(0.75f), .pad = pad_rem(1.0f)) {
            n_up    = IG_ARC_TEXT(&(ig_arc_text_t){ .text = "OOOOO", .rise_rem = +0.85f, .role = IG_TYPE_H2 });
            n_dn    = ARC_TEXT(.text = "OOOOO", .rise_rem = -0.75f, .role = IG_TYPE_H2);
            n_flat  = ARC_TEXT(.text = "FLAT", .rise_rem = 0.0f, .role = IG_TYPE_BODY, .monospace = true);
            n_ext   = ARC_TEXT(.text = "EXTREME", .rise_rem = +6.0f, .role = IG_TYPE_H3);
            n_one   = ARC_TEXT(.text = "A", .rise_rem = +1.0f, .role = IG_TYPE_H2);
            n_empty = ARC_TEXT(.text = "", .rise_rem = +0.85f, .role = IG_TYPE_BODY);
            n_utf8  = ARC_TEXT(.text = "Caf\xC3\xA9 \xE2\x80\x94 M\xC3\xBCnchen",
                               .rise_rem = +0.65f, .role = IG_TYPE_H3, .letter_spacing_em = 0.06f);
            n_nfd   = ARC_TEXT(.text = "Cafe\xCC\x81", .rise_rem = +0.5f, .role = IG_TYPE_BODY);
            n_wide  = ARC_TEXT(.text = "CENTER", .rise_rem = +0.5f, .w = rem(20.0f));
            n_nan   = ARC_TEXT(.text = "SAFE", .rise_rem = NAN, .role = IG_TYPE_BODY);
        }
    }

    CHECK(meas_calls > 0u, "backend measure_text_w invoked for cluster measurement");
    ig_layout_solve(ctx, win);

    /* Inspect each node individually via single-window renders */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan compiled");

    arc_draw_t all_draws[128];
    int32_t bal = 99;
    uint32_t tot = collect_arc_draws(&plan, all_draws, 128u, &bal);
    CHECK(bal == 0, "LAYER_PUSH / LAYER_POP balanced across all arc texts");
    /* 5 + 5 + 4 + 7 + 1 + 0 + 14 + 4 + 6 + 4 = 50 clusters (0 from audit_probe!) */
    CHECK(tot == 50u, "exact cluster draw count (50) with 0 probe draws");

    /* Slice 0..4: Upward "OOOOO" (+0.85 rem) */
    ig_rect_t r_up = ig_node_rect(ctx, n_up);
    CHECK(r_up.w > 20.0f && r_up.h > 20.0f, "upward arc has finite positive bounds");
    CHECK(all_rotated_corners_inside(&all_draws[0], 5u, r_up), "upward rotated glyphs stay inside bounds");
    CHECK(all_draws[0].tf.rot_rad < -0.05f, "upward left cluster tilts counter-clockwise (rot < 0)");
    CHECK(fabsf(all_draws[2].tf.rot_rad) < 1e-3f, "upward center cluster has ~0 rotation");
    CHECK(all_draws[4].tf.rot_rad > 0.05f, "upward right cluster tilts clockwise (rot > 0)");
    CHECK(fabsf(all_draws[0].tf.rot_rad + all_draws[4].tf.rot_rad) < 1e-4f, "upward arc rotation is symmetric");
    CHECK(fabsf(all_draws[0].rect.y - all_draws[4].rect.y) < 1e-3f, "upward arc end Y positions are symmetric");
    CHECK(all_draws[2].rect.y < all_draws[0].rect.y - 1.0f, "upward arc center rises above ends");

    /* Slice 5..9: Downward "OOOOO" (-0.75 rem) */
    ig_rect_t r_dn = ig_node_rect(ctx, n_dn);
    CHECK(all_rotated_corners_inside(&all_draws[5], 5u, r_dn), "downward rotated glyphs stay inside bounds");
    CHECK(all_draws[5].tf.rot_rad > 0.05f, "downward left cluster tilts clockwise (rot > 0)");
    CHECK(fabsf(all_draws[7].tf.rot_rad) < 1e-3f, "downward center cluster has ~0 rotation");
    CHECK(all_draws[9].tf.rot_rad < -0.05f, "downward right cluster tilts counter-clockwise (rot < 0)");
    CHECK(fabsf(all_draws[5].tf.rot_rad + all_draws[9].tf.rot_rad) < 1e-4f, "downward smile rotation is symmetric");
    CHECK(all_draws[7].rect.y > all_draws[5].rect.y + 1.0f, "downward smile center dips below ends");

    /* Slice 10..13: Flat "FLAT" (rise_rem == 0) */
    ig_rect_t r_flat = ig_node_rect(ctx, n_flat);
    CHECK(all_rotated_corners_inside(&all_draws[10], 4u, r_flat), "flat glyphs inside bounds");
    CHECK(!all_draws[10].has_tf && !all_draws[13].has_tf, "flat baseline emits 0 rotation layers");
    CHECK(fabsf(all_draws[10].rect.y - all_draws[13].rect.y) < 1e-3f, "flat baseline has uniform Y");

    /* Slice 14..20: Extreme (+6.0 rem) */
    ig_rect_t r_ext = ig_node_rect(ctx, n_ext);
    CHECK(all_rotated_corners_inside(&all_draws[14], 7u, r_ext), "extreme +6.0rem arc finite & non-clipped");
    CHECK(fabsf(all_draws[14].tf.rot_rad) <= 1.6f, "extreme arc rotation clamped safely within semicircle");

    /* Slice 21: Single char "A" */
    ig_rect_t r_one = ig_node_rect(ctx, n_one);
    CHECK(all_rotated_corners_inside(&all_draws[21], 1u, r_one), "1-char arc inside bounds");
    CHECK(!all_draws[21].has_tf && strcmp(all_draws[21].text, "A") == 0, "1-char arc unrotated 'A'");

    /* Empty string */
    ig_rect_t r_empty = ig_node_rect(ctx, n_empty);
    CHECK(isfinite(r_empty.w) && isfinite(r_empty.h) && r_empty.w == 0.0f, "empty arc has 0 width & finite height");

    /* Slice 22..35: Multi-byte UTF-8 "Café — München" (14 clusters) */
    ig_rect_t r_utf8 = ig_node_rect(ctx, n_utf8);
    CHECK(all_rotated_corners_inside(&all_draws[22], 14u, r_utf8), "multi-byte UTF-8 arc non-clipped");
    CHECK(strcmp(all_draws[25].text, "\xC3\xA9") == 0, "UTF-8 'e-acute' preserved intact");
    CHECK(strcmp(all_draws[27].text, "\xE2\x80\x94") == 0, "UTF-8 em-dash preserved intact");
    CHECK(strcmp(all_draws[30].text, "\xC3\xBC") == 0, "UTF-8 'u-umlaut' preserved intact");

    /* Slice 36..39: NFD combining mark "Cafe\xCC\x81" (4 clusters) */
    ig_rect_t r_nfd = ig_node_rect(ctx, n_nfd);
    CHECK(all_rotated_corners_inside(&all_draws[36], 4u, r_nfd), "NFD combining-mark arc non-clipped");
    CHECK(strcmp(all_draws[39].text, "e\xCC\x81") == 0, "NFD combining acute stays attached to base 'e'");

    /* Slice 40..45: Explicit width centers clusters horizontally */
    ig_rect_t r_wide = ig_node_rect(ctx, n_wide);
    float first_x = all_draws[40].rect.x;
    float last_r  = all_draws[45].rect.x + all_draws[45].rect.w;
    float mid_glyphs = 0.5f * (first_x + last_r);
    float mid_box    = r_wide.x + 0.5f * r_wide.w;
    CHECK(fabsf(mid_glyphs - mid_box) < 4.0f, "explicit width centers arched text horizontally");

    /* Slice 46..49: NaN rise_rem safely sanitizes to flat baseline */
    ig_rect_t r_nan = ig_node_rect(ctx, n_nan);
    CHECK(all_rotated_corners_inside(&all_draws[46], 4u, r_nan), "NaN rise_rem produces finite non-clipped bounds");
    CHECK(!all_draws[46].has_tf && !all_draws[49].has_tf, "NaN rise_rem falls back to flat baseline");

    /* Every cluster node uses IG_TEXT_CENTER for symmetric (0.5, 0.5) rotation pivot */
    bool all_centered = true;
    for (uint32_t i = 0u; i < tot; i++) {
        if (all_draws[i].text_align != (uint8_t)IG_TEXT_CENTER) {
            all_centered = false;
            break;
        }
    }
    CHECK(all_centered, "all IG_ARC_TEXT cluster draws use IG_TEXT_CENTER pivot alignment");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 3: Reactive Signals & 0-Layout Paint-Only fg_sig ==================== */

static void test_reactive_signals_and_zero_layout_fg(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ArcReactive", 800.0f, 500.0f, 1.0f);

    ig_sig_str_t  s_txt  = ig_tsig_str(ctx, "HI");
    ig_sig_f32_t  s_rise = ig_tsig_f32(ctx, 0.85f);
    ig_sig_rgba_t s_fg   = ig_tsig_rgba(ctx, ig_ctx_tokens(ctx)->fg_primary);
    ig_node_t arc = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        COL(.pad = pad_rem(1.0f)) {
            arc = ARC_TEXT(.text_sig = s_txt.sig, .rise_rem_sig = s_rise.sig,
                           .fg_sig = s_fg.sig, .role = IG_TYPE_H2);
        }
    }

    ig_layout_solve(ctx, win);
    ig_rect_t r0 = ig_node_rect(ctx, arc);

    /* Paint-only fg_sig mutation -> STRICT 0 layout passes! */
    ig_layout_stats_t st_before = ig_layout_stats(ctx);
    for (int i = 0; i < 8; i++) {
        ig_rgba_t c = (i % 2 == 0) ? ig_ctx_tokens(ctx)->accent_fg : ig_ctx_tokens(ctx)->fg_primary;
        ig_set(ctx, s_fg, c);
        ig_layout_solve(ctx, win);
    }
    ig_layout_stats_t st_after = ig_layout_stats(ctx);
    CHECK(st_after.layout_pass_count == st_before.layout_pass_count,
          "fg_sig updates cause layout_passes_delta == 0");

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_set(ctx, s_fg, ig_ctx_tokens(ctx)->accent_fg);
    CHECK(ig_render_plan_compile(ctx, win, &plan, false), "fg_sig dirties paint for render plan");
    arc_draw_t draws[32];
    uint32_t n0 = collect_arc_draws(&plan, draws, 32u, NULL);
    CHECK(n0 == 2u, "initial 'HI' emits 2 clusters");
    CHECK(ig_rgba_eq(draws[0].color, ig_ctx_tokens(ctx)->accent_fg), "fg_sig updated cluster ink color");

    /* Pure Dark <-> Light theme flip -> 0 layout passes */
    st_before = ig_layout_stats(ctx);
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_LIGHT);
    ig_layout_solve(ctx, win);
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_layout_solve(ctx, win);
    st_after = ig_layout_stats(ctx);
    CHECK(st_after.layout_pass_count == st_before.layout_pass_count,
          "Dark<->Light preset switch causes 0 arc layout passes");

    /* Reactive text_sig growth & shrink */
    ig_set(ctx, s_txt, "STONEBREAK");
    ig_layout_solve(ctx, win);
    ig_rect_t r1 = ig_node_rect(ctx, arc);
    CHECK(r1.w > r0.w + 20.0f, "text_sig growth widens arc bounding box");

    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, arc, &info) && strcmp(info.label, "STONEBREAK") == 0,
          "a11y_label updates reactively with text_sig");

    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t n1 = collect_arc_draws(&plan, draws, 32u, NULL);
    CHECK(n1 == 10u, "'STONEBREAK' emits 10 clusters");
    CHECK(all_rotated_corners_inside(draws, n1, r1), "updated text_sig clusters stay inside bounds");

    /* Reactive rise_rem_sig -> flat 0.0f */
    ig_set(ctx, s_rise, 0.0f);
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    uint32_t n2 = collect_arc_draws(&plan, draws, 32u, NULL);
    CHECK(n2 == 10u && !draws[0].has_tf && !draws[9].has_tf, "rise_rem_sig -> 0 flattens baseline");

    /* Shrink text_sig back down */
    ig_set(ctx, s_txt, "OK");
    ig_layout_solve(ctx, win);
    ig_render_plan_compile(ctx, win, &plan, true);
    CHECK(collect_arc_draws(&plan, draws, 32u, NULL) == 2u, "shrinking text_sig reclaims excess clusters");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 4: A11y, Hit-Testing & WCAG Contrast Audit ==================== */

static void test_a11y_hit_test_and_wcag_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ArcAudit", 900.0f, 600.0f, 1.0f);

    ig_node_t arc_h = IG_NODE_NULL;
    ig_node_t arc_b = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        COL(.pad = pad_rem(1.25f), .gap = rem(1.0f)) {
            CARD(.title = "Crest") {
                arc_h = ARC_TEXT(.text = "IGNI CREST", .rise_rem = 0.85f,
                                 .role = IG_TYPE_H2, .heading_level = 2u);
                arc_b = ARC_TEXT(.text = "Pure ISO C11", .rise_rem = -0.60f,
                                 .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY,
                                 .a11y_label = "Subtitle Arc");
            }
        }
    }

    /* Check single clean accessible node + hit-testing */
    ig_layout_solve(ctx, win);
    ig_a11y_info_t hinfo, binfo;
    CHECK(ig_a11y_get_info(ctx, arc_h, &hinfo), "a11y info available on heading arc");
    CHECK(hinfo.role == IG_A11Y_ROLE_HEADING && hinfo.heading_level == 2u, "heading_level=2 sets ROLE_HEADING");
    CHECK(strcmp(hinfo.label, "IGNI CREST") == 0, "default a11y_label matches full UTF-8 string");

    CHECK(ig_a11y_get_info(ctx, arc_b, &binfo), "a11y info available on body arc");
    CHECK(binfo.role == IG_A11Y_ROLE_TEXT && strcmp(binfo.label, "Subtitle Arc") == 0,
          "explicit a11y_label honored");
    CHECK(ig_node_eq(ig_a11y_find_by_label(ctx, win, "IGNI CREST"), arc_h),
          "ig_a11y_find_by_label resolves outer arc node");

    ig_rect_t rh = ig_node_rect(ctx, arc_h);
    float cx = rh.x + rh.w * 0.5f;
    float cy = rh.y + rh.h * 0.5f;
    ig_node_t hit = ig_hit_test(ctx, win, cx, cy, NULL);
    CHECK(ig_node_eq(hit, arc_h), "ig_hit_test hits IG_ARC_TEXT container cleanly");
    uint32_t click_cnt = 0u;
    ig_node_on(ctx, arc_h, IG_EV_CLICK, false, on_arc_click, &click_cnt);
    ig_input_pointer_move(ctx, win, cx, cy, 0u);
    ig_input_pointer_down(ctx, win, cx, cy, 0u, 0u);
    ig_input_pointer_up(ctx, win, cx, cy, 0u, 0u);
    CHECK(click_cnt == 1u, "click on IG_ARC_TEXT dispatches to outer container");

    /* Matrix audit across all 4 Dark & Light presets, 10/16/24px fonts & 1.0/1.5/2.0x DPI */
    static const ig_theme_preset_t presets[4] = {
        IG_PRESET_STONEBREAK_DARK, IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_STONEBREAK_LIGHT, IG_PRESET_WARM_PAPER
    };
    static const float fonts[3] = { 10.0f, 16.0f, 24.0f };
    static const float dpis[3]  = { 1.0f, 1.5f, 2.0f };

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    uint32_t matrix_failures = 0u;
    for (int pi = 0; pi < 4; pi++) {
        ig_theme_apply_preset(ctx, presets[pi]);
        for (int fi = 0; fi < 3; fi++) {
            ig_theme_set_base_font(ctx, fonts[fi]);
            for (int di = 0; di < 3; di++) {
                ig_win_resize(ctx, win, 900.0f, 600.0f, dpis[di]);
                ig_layout_solve(ctx, win);
                if (!ig_audit_window(ctx, win, &rep) || rep.count > 0u) {
                    matrix_failures++;
                    for (uint32_t k = 0u; k < rep.count; k++) {
                        fprintf(stderr, "AUDIT matrix p=%d f=%.0f dpi=%.1f: %s (%s)\n",
                                pi, (double)fonts[fi], (double)dpis[di],
                                ig_audit_code_name(rep.issues[k].code), rep.issues[k].detail);
                    }
                }
            }
        }
    }
    CHECK(matrix_failures == 0u, "ig_audit_window passes 0 issues across 4 presets x 3 fonts x 3 DPIs");

    /* Forced low-contrast dark ink on dark card MUST flag IG_AUDIT_CONTRAST_LOW */
    ig_theme_apply_preset(ctx, IG_PRESET_STONEBREAK_DARK);
    ig_theme_set_base_font(ctx, 14.0f);
    ig_win_t bad_win = ig_win_create(ctx, "BadContrast", 640.0f, 400.0f, 1.0f);
    MOUNT_WIN(ctx, bad_win) {
        COL(.pad = pad_rem(1.0f)) {
            CARD(.title = "Dark Card") {
                ARC_TEXT(.text = "Unreadable", .rise_rem = 0.6f, .role = IG_TYPE_BODY,
                         .fg_color = ig_ctx_tokens(ctx)->surface_base);
            }
        }
    }
    ig_layout_solve(ctx, bad_win);
    (void)ig_audit_window(ctx, bad_win, &rep);
    bool saw_low = false;
    for (uint32_t k = 0u; k < rep.count; k++) {
        if (rep.issues[k].code == IG_AUDIT_CONTRAST_LOW) saw_low = true;
    }
    CHECK(saw_low, "ig_audit_window flags IG_AUDIT_CONTRAST_LOW on low-contrast IG_ARC_TEXT");

    /* Narrow explicit .w < aabb_w MUST flag IG_AUDIT_CHILD_OVERFLOW_X via un-hidden stage */
    ig_win_t narrow_win = ig_win_create(ctx, "NarrowArc", 640.0f, 400.0f, 1.0f);
    MOUNT_WIN(ctx, narrow_win) {
        COL(.pad = pad_rem(1.0f)) {
            ARC_TEXT(.text = "OVERFLOWING ARCHED HEADLINE", .rise_rem = 0.65f,
                     .role = IG_TYPE_H2, .w = rem(4.0f));
        }
    }
    ig_layout_solve(ctx, narrow_win);
    (void)ig_audit_window(ctx, narrow_win, &rep);
    bool saw_child_ov_x = false;
    for (uint32_t k = 0u; k < rep.count; k++) {
        if (rep.issues[k].code == IG_AUDIT_CHILD_OVERFLOW_X) saw_child_ov_x = true;
    }
    CHECK(saw_child_ov_x, "ig_audit_window flags IG_AUDIT_CHILD_OVERFLOW_X when .w < aabb_w");

    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 6: Transformed Ancestor Probe Culling ==================== */

static void test_transformed_ancestor_probe_culling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ArcXform", 800.0f, 500.0f, 1.0f);
    ig_node_t xparent = IG_NODE_NULL;

    MOUNT_WIN(ctx, win) {
        COL(.pad = pad_rem(1.0f)) {
            COL(.pad = pad_rem(1.0f)) {
                xparent = ig_builder_parent(ctx);
                ARC_TEXT(.text = "ANIM", .rise_rem = 0.75f, .role = IG_TYPE_H2);
            }
        }
    }

    ig_affine2d_t parent_tf = { 12.0f, 6.0f, 0.96f, 0.96f, 0.03f, 0.5f, 0.5f };
    ig_node_set_transform(ctx, xparent, parent_tf);
    ig_layout_solve(ctx, win);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan compiled under transformed ancestor");

    uint32_t text_cmds = 0u;
    uint32_t probe_draws = 0u;
    uint32_t empty_clips = 0u;
    int32_t clip_bal = 0;
    int32_t layer_bal = 0;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind == IG_CMD_LAYER_PUSH) layer_bal++;
        else if (c->kind == IG_CMD_LAYER_POP) layer_bal--;
        else if (c->kind == IG_CMD_CLIP_PUSH) {
            clip_bal++;
            if (c->rect.w <= 0.01f || c->rect.h <= 0.01f) empty_clips++;
        } else if (c->kind == IG_CMD_CLIP_POP) {
            clip_bal--;
        } else if (c->kind == IG_CMD_TEXT) {
            text_cmds++;
            if (c->text_len == 1u && plan.text_arena && plan.text_arena[c->text_offset] == ' ') {
                probe_draws++;
            }
        }
    }
    CHECK(layer_bal == 0 && clip_bal == 0, "transformed ancestor plan has balanced layers and clips");
    CHECK(text_cmds == 4u && probe_draws == 0u, "0 audit_probe ' ' text draws inside transformed ancestor");
    CHECK(empty_clips == 0u, "0 empty 0x0 CLIP_PUSH commands inside transformed ancestor");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 7: Negative letter_spacing_em & Subtle Arc Smoothness ==================== */

static void test_negative_tracking_and_subtle_arc_smoothness(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ArcNumeric", 1200.0f, 600.0f, 1.0f);
    ig_layout_set_measurer_w(ctx, mock_measure_w, NULL);

    ig_node_t n_neg1 = IG_NODE_NULL;
    ig_node_t n_neg2 = IG_NODE_NULL;
    ig_node_t n_sub  = IG_NODE_NULL;

    /* 41-char wide string for subtle-arc float32 cancellation regression */
    static const char *const k_wide = "OOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOOO";

    MOUNT_WIN(ctx, win) {
        COL(.gap = rem(0.75f), .pad = pad_rem(1.0f)) {
            n_neg1 = ARC_TEXT(.text = "WiWiWi", .rise_rem = 0.85f, .role = IG_TYPE_H2,
                              .letter_spacing_em = -0.8f);
            n_neg2 = ARC_TEXT(.text = "MONOTONIC", .rise_rem = 6.0f, .role = IG_TYPE_H2,
                              .letter_spacing_em = -2.0f);
            n_sub  = ARC_TEXT(.text = k_wide, .rise_rem = 0.05f, .role = IG_TYPE_BODY);
        }
    }

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "numeric stress render plan compiled");

    arc_draw_t draws[64];
    int32_t bal = 99;
    uint32_t tot = collect_arc_draws(&plan, draws, 64u, &bal);
    CHECK(bal == 0 && tot == 6u + 9u + 41u, "exact cluster count (56) for negative tracking & subtle arc");

    const float half_pi = 1.5707963267948966f + 1e-5f;

    /* Check letter_spacing_em = -0.8f on mixed widths "WiWiWi" (0..5) */
    ig_rect_t r_neg1 = ig_node_rect(ctx, n_neg1);
    CHECK(all_rotated_corners_inside(&draws[0], 6u, r_neg1), "letter_spacing -0.8em stays inside bounds");
    bool neg1_mono = true;
    bool neg1_bounded = true;
    for (uint32_t i = 0u; i < 6u; i++) {
        if (fabsf(draws[i].tf.rot_rad) > half_pi) neg1_bounded = false;
        if (i > 0u) {
            float prev_cx = draws[i - 1u].rect.x + 0.5f * draws[i - 1u].rect.w;
            float cur_cx  = draws[i].rect.x + 0.5f * draws[i].rect.w;
            if (!(cur_cx > prev_cx) || !(draws[i].tf.rot_rad > draws[i - 1u].tf.rot_rad)) {
                neg1_mono = false;
            }
        }
    }
    CHECK(neg1_mono, "letter_spacing -0.8em preserves strictly monotonic centers and angles");
    CHECK(neg1_bounded, "letter_spacing -0.8em keeps angles within [-pi/2, +pi/2]");

    /* Check extreme negative letter_spacing_em = -2.0f on "MONOTONIC" (6..14) */
    ig_rect_t r_neg2 = ig_node_rect(ctx, n_neg2);
    CHECK(all_rotated_corners_inside(&draws[6], 9u, r_neg2), "letter_spacing -2.0em stays inside bounds");
    bool neg2_mono = true;
    bool neg2_bounded = true;
    for (uint32_t i = 0u; i < 9u; i++) {
        const arc_draw_t *d = &draws[6u + i];
        if (fabsf(d->tf.rot_rad) > half_pi) neg2_bounded = false;
        if (i > 0u) {
            const arc_draw_t *p = &draws[6u + i - 1u];
            float prev_cx = p->rect.x + 0.5f * p->rect.w;
            float cur_cx  = d->rect.x + 0.5f * d->rect.w;
            if (!(cur_cx > prev_cx) || !(d->tf.rot_rad > p->tf.rot_rad)) {
                neg2_mono = false;
            }
        }
    }
    CHECK(neg2_mono, "letter_spacing -2.0em preserves strictly monotonic centers and angles");
    CHECK(neg2_bounded, "letter_spacing -2.0em keeps angles within [-pi/2, +pi/2]");

    /* Check subtle arc rise_rem = 0.05f on 41-char wide string (15..55):
     * Must have zero float32 cancellation plateaus and strictly increasing outward slope */
    ig_rect_t r_sub = ig_node_rect(ctx, n_sub);
    CHECK(all_rotated_corners_inside(&draws[15], 41u, r_sub), "subtle 0.05rem wide arc stays inside bounds");
    const uint32_t base = 15u;
    const uint32_t mid  = 20u;
    bool sub_sym = true;
    bool sub_strict_mono = true;
    bool sub_smooth_convex = true;
    float prev_dy = 0.0f;
    for (uint32_t k = 1u; k <= mid; k++) {
        float y_l = draws[base + mid - k].rect.y;
        float y_r = draws[base + mid + k].rect.y;
        float y_prev = draws[base + mid + k - 1u].rect.y;
        float dy = y_r - y_prev;
        if (fabsf(y_l - y_r) > 1e-4f) sub_sym = false;
        if (!(dy > 0.0f)) sub_strict_mono = false;
        if (k > 1u && !(dy > prev_dy)) sub_smooth_convex = false;
        prev_dy = dy;
    }
    CHECK(sub_sym, "subtle 0.05rem wide arc is symmetric across center");
    CHECK(sub_strict_mono, "subtle 0.05rem wide arc has zero cancellation flat plateaus");
    CHECK(sub_smooth_convex, "subtle 0.05rem wide arc has strictly smooth convex slope");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== Test 5: Scope Disposal & Direct Node Destroy (ASan+LSan) ==================== */

static void test_disposal_and_zero_leaks(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "ArcDispose", 640.0f, 400.0f, 1.0f);
    ig_sig_str_t  s_txt  = ig_tsig_str(ctx, "SCOPE");
    ig_sig_f32_t  s_rise = ig_tsig_f32(ctx, 0.7f);
    ig_sig_rgba_t s_fg   = ig_tsig_rgba(ctx, ig_ctx_tokens(ctx)->fg_primary);

    /* Case A: Child scope disposal */
    ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc);
    ig_node_t n1 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        n1 = ARC_TEXT(.text_sig = s_txt.sig, .rise_rem_sig = s_rise.sig, .fg_sig = s_fg.sig);
    }
    ig_scope_pop(ctx);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_alive(ctx, n1), "arc node alive before scope dispose");
    ig_scope_dispose(ctx, sc);
    CHECK(!ig_node_is_alive(ctx, n1), "arc node destroyed on scope dispose");

    /* Mutate signals post-dispose -> must not UAF */
    ig_set(ctx, s_txt, "AFTER DISPOSE");
    ig_set(ctx, s_rise, -0.5f);
    ig_set(ctx, s_fg, ig_ctx_tokens(ctx)->accent_fg);

    /* Case B: Direct ig_node_destroy */
    ig_node_t n2 = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        n2 = ARC_TEXT(.text_sig = s_txt.sig, .rise_rem_sig = s_rise.sig,
                      .fg_sig = s_fg.sig, .a11y_label = "Direct Destroy");
    }
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_alive(ctx, n2), "arc node alive before direct destroy");
    ig_node_destroy(ctx, n2);
    CHECK(!ig_node_is_alive(ctx, n2), "arc node destroyed cleanly");

    /* Mutate signals after direct node destroy -> must not UAF */
    ig_set(ctx, s_txt, "STILL SAFE");
    ig_set(ctx, s_rise, 0.9f);
    ig_set(ctx, s_fg, ig_ctx_tokens(ctx)->fg_primary);
    ig_layout_solve(ctx, win);

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_hot_slab_invariants();
    test_arc_curves_and_edge_cases();
    test_reactive_signals_and_zero_layout_fg();
    test_a11y_hit_test_and_wcag_audit();
    test_disposal_and_zero_leaks();
    test_transformed_ancestor_probe_culling();
    test_negative_tracking_and_subtle_arc_smoothness();
    printf("test_v5_m3_arctext: %u passed, %u failed\n", g_pass, g_fail);
    return g_fail == 0u ? 0 : 1;
}
