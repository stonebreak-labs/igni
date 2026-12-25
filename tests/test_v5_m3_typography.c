/*
 * Igni v0.5.0-M3 Slice W3 — Editorial Typography & Baseline Alignment Suite
 *
 * Tests:
 *  1. 0 B hot_slab guardrail: sizeof(ig_layout_hot_t) == 64, sizeof(ig_style_hot_t) == 40.
 *  2. Item 16: Cross-axis typographic baseline alignment (IG_ALIGN_BASELINE / IG_BASELINE)
 *     for mixed Display + Small + IG_BADGE + IG_ICON, wrapping rows, align_self,
 *     AUTO-height ascent+descent enclosure (including bottom margins), empty-box fallback,
 *     column fallback, and 0 ig_audit_window() overflow issues.
 *  3. Item 17: .weight overrides (IG_WEIGHT_AUTO..IG_WEIGHT_BOLD), .tabular_nums, and
 *     .letter_spacing_em clamping, tracking width math (no trailing overhang on 1-char "A"),
 *     IG_TEXT_CENTER alignment, runtime setters, and IG_CMD_TEXT render-plan propagation.
 *  4. Real FreeType + HarfBuzz validation (-DIG_TEST_TYPO_VK):
 *     - Proportional vs OpenType `tnum` exact width equality ("11:11.11" == "88:88.88").
 *     - Shaped-run cache isolation between proportional and tabular_nums runs on identical text.
 *     - Real HarfBuzz letter-spacing width delta `(N - 1) * ls_em * phys_px / scale` & 1-char 0 overhang.
 *     - Full layout + render-plan + audit pass backed by real HarfBuzz metrics.
 */
#if defined(IG_TEST_TYPO_VK)
#define _POSIX_C_SOURCE 200809L
#endif

#include "../src/core/ig_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(IG_TEST_TYPO_VK)
#include <igni/backends/vulkan/ig_text_atlas.h>
#endif

_Static_assert(sizeof(ig_layout_hot_t) == 64u, "ig_layout_hot_t must remain 64 bytes (0 B hot_slab growth)");
_Static_assert(sizeof(ig_style_hot_t) == 40u, "ig_style_hot_t must remain 40 bytes (0 B hot_slab growth)");

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); g_fail++; } \
} while (0)

static float expected_first_baseline(float fpx) {
    float eff = fpx > 1.0f ? fpx : 14.0f;
    float lh = ceilf(eff * 1.38f);
    float hl = fmaxf(0.0f, (lh - eff) * 0.5f);
    return roundf(hl + eff * 0.80f);
}

static const ig_render_cmd_t *find_text_cmd(const ig_render_plan_t *plan, ig_node_t node) {
    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        if (plan->cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan->cmds[i].node, node)) {
            return &plan->cmds[i];
        }
    }
    return NULL;
}

static ig_node_t find_first_text_descendant(const ig_ctx_t *ctx, ig_node_t node) {
    if (ig_node_kind(ctx, node) == IG_NODE_TEXT) return node;
    for (ig_node_t c = ig_node_first_child(ctx, node); !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
        ig_node_t found = find_first_text_descendant(ctx, c);
        if (!ig_node_is_null(found)) return found;
    }
    return IG_NODE_NULL;
}

/* ==================== 1. Guardrails & Baseline Alignment ==================== */

static void test_hot_slab_and_baseline_alignment(void) {
    CHECK(sizeof(ig_layout_hot_t) == 64u, "sizeof(ig_layout_hot_t) == 64");
    CHECK(sizeof(ig_style_hot_t) == 40u, "sizeof(ig_style_hot_t) == 40");
    CHECK(IG_BASELINE == IG_ALIGN_BASELINE, "IG_BASELINE aliases IG_ALIGN_BASELINE");
    CHECK(IG_WEIGHT_DEFAULT == IG_WEIGHT_AUTO, "IG_WEIGHT_DEFAULT aliases IG_WEIGHT_AUTO");

    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL, "ctx created");
    ig_win_t win = ig_win_create(ctx, "typo-baseline", 640.0f, 680.0f, 1.0f);
    CHECK(!ig_win_is_null(win), "win created");

    ig_node_t row_bl = IG_NODE_NULL, row_start = IG_NODE_NULL, row_center = IG_NODE_NULL;
    ig_node_t disp_bl = IG_NODE_NULL, am_bl = IG_NODE_NULL, badge_bl = IG_NODE_NULL, icon_bl = IG_NODE_NULL;
    ig_node_t disp_st = IG_NODE_NULL, am_st = IG_NODE_NULL;
    ig_node_t disp_ct = IG_NODE_NULL, am_ct = IG_NODE_NULL;
    ig_node_t row_margin = IG_NODE_NULL, m_big = IG_NODE_NULL, m_small = IG_NODE_NULL;
    ig_node_t row_wrap = IG_NODE_NULL, w_big = IG_NODE_NULL, w_small = IG_NODE_NULL;
    ig_node_t w_line2_h1 = IG_NODE_NULL, w_line2_bdg = IG_NODE_NULL, w_line2_ico = IG_NODE_NULL;
    ig_node_t row_empty = IG_NODE_NULL, e_txt = IG_NODE_NULL, e_box = IG_NODE_NULL;
    ig_node_t col_fb = IG_NODE_NULL, col_child = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            /* Baseline-aligned hero clock row */
            IG_ROW(&(ig_row_t){ .align_y = IG_ALIGN_BASELINE, .gap = ig_rem(0.5f) }) {
                row_bl = ig_builder_parent(_ig_ctx);
                disp_bl = IG_TEXT("09:41", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                am_bl   = IG_TEXT("AM",    &(ig_text_t){ .role = IG_TYPE_SMALL });
                badge_bl = IG_BADGE(&(ig_badge_t){ .text = "LIVE", .tone = IG_TONE_SUCCESS });
                icon_bl = IG_ICON(IG_ICON_SUN, &(ig_icon_spec_t){ .size_rem = 1.25f });
            }

            /* Reference IG_START row */
            IG_ROW(&(ig_row_t){ .align_y = IG_START, .gap = ig_rem(0.5f) }) {
                row_start = ig_builder_parent(_ig_ctx);
                disp_st = IG_TEXT("09:41", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                am_st   = IG_TEXT("AM",    &(ig_text_t){ .role = IG_TYPE_SMALL });
            }

            /* Reference IG_CENTER row */
            IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.5f) }) {
                row_center = ig_builder_parent(_ig_ctx);
                disp_ct = IG_TEXT("09:41", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                am_ct   = IG_TEXT("AM",    &(ig_text_t){ .role = IG_TYPE_SMALL });
            }

            /* AUTO-height enclosure with extra bottom margin on small baseline item */
            IG_ROW(&(ig_row_t){ .align_y = IG_BASELINE, .gap = ig_rem(0.5f) }) {
                row_margin = ig_builder_parent(_ig_ctx);
                m_big = IG_TEXT("42", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                m_small = IG_TEXT("ms", &(ig_text_t){ .role = IG_TYPE_SMALL });
                ig_layout_in_t ml = *ig_node_get_layout(_ig_ctx, m_small);
                ml.margin.bottom = ig_rem(2.0f);
                ig_node_set_layout(_ig_ctx, m_small, &ml);
            }

            /* Multi-line wrapping baseline row (forces 2 wrapped flex lines!) */
            IG_ROW(&(ig_row_t){ .align_y = IG_BASELINE, .wrap = true, .gap = ig_rem(0.5f), .w = ig_rem(12.0f) }) {
                row_wrap = ig_builder_parent(_ig_ctx);
                w_big   = IG_TEXT("09:55", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                w_small = IG_TEXT("PM",    &(ig_text_t){ .role = IG_TYPE_SMALL });
                w_line2_h1  = IG_TEXT("24", &(ig_text_t){ .role = IG_TYPE_H1 });
                w_line2_bdg = IG_BADGE(&(ig_badge_t){ .text = "DEC", .tone = IG_TONE_ACCENT });
                w_line2_ico = IG_ICON(IG_ICON_SUN, &(ig_icon_spec_t){ .size_rem = 1.15f });
            }

            /* Empty-box fallback to bottom border edge + align_self override */
            IG_ROW(&(ig_row_t){ .align_y = IG_START, .gap = ig_rem(0.5f) }) {
                row_empty = ig_builder_parent(_ig_ctx);
                e_txt = IG_TEXT("75%", &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                ig_layout_in_t etl = *ig_node_get_layout(_ig_ctx, e_txt);
                etl.align_self = IG_ALIGN_BASELINE;
                ig_node_set_layout(_ig_ctx, e_txt, &etl);

                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(1.1f), .h = ig_rem(1.1f) },
                    .style  = { .bg_tok = IG_TOK_ACCENT },
                }) {
                    e_box = ig_builder_parent(_ig_ctx);
                }
                ig_layout_in_t ebl = *ig_node_get_layout(_ig_ctx, e_box);
                ebl.align_self = IG_ALIGN_BASELINE;
                ig_node_set_layout(_ig_ctx, e_box, &ebl);
            }

            /* Column with IG_ALIGN_BASELINE falls back safely to IG_START */
            IG_COL(&(ig_col_t){ .align_x = IG_ALIGN_BASELINE, .w = ig_rem(14.0f) }) {
                col_fb = ig_builder_parent(_ig_ctx);
                col_child = IG_TEXT("ColItem", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
        }
    }

    (void)row_start; (void)row_center; (void)row_wrap; (void)row_empty;
    CHECK(ig_layout_solve(ctx, win), "initial baseline layout solved");

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float disp_bl_off  = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_DISPLAY));
    float small_bl_off = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_SMALL));
    float h1_bl_off    = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_H1));

    ig_rect_t r_row_bl = ig_node_rect(ctx, row_bl);
    ig_rect_t r_disp   = ig_node_rect(ctx, disp_bl);
    ig_rect_t r_am     = ig_node_rect(ctx, am_bl);
    ig_rect_t r_badge  = ig_node_rect(ctx, badge_bl);
    ig_rect_t r_icon   = ig_node_rect(ctx, icon_bl);
    ig_node_t badge_txt = find_first_text_descendant(ctx, badge_bl);
    ig_rect_t r_btxt   = ig_node_rect(ctx, badge_txt);
    ig_rect_t r_disp_st = ig_node_rect(ctx, disp_st);
    ig_rect_t r_am_st   = ig_node_rect(ctx, am_st);
    ig_rect_t r_disp_ct = ig_node_rect(ctx, disp_ct);
    ig_rect_t r_am_ct   = ig_node_rect(ctx, am_ct);

    float rel_am_bl = r_am.y - r_disp.y;
    float rel_am_st = r_am_st.y - r_disp_st.y;
    float rel_am_ct = r_am_ct.y - r_disp_ct.y;

    CHECK(rel_am_bl > rel_am_st + 10.0f, "baseline AM sits significantly lower than IG_START");
    CHECK(fabsf(rel_am_bl - rel_am_ct) > 2.0f, "baseline AM differs from IG_CENTER");
    CHECK(fabsf((r_disp.y + disp_bl_off) - (r_am.y + small_bl_off)) < 0.5f,
          "Display '09:41' and Small 'AM' share exact typographic baseline");

    CHECK(!ig_node_is_null(badge_txt), "IG_BADGE contains inner text node");
    const ig_node_content_t *bcn = ig_node_content_ro(ctx, ig_handle_idx(badge_txt.raw));
    float btxt_bl_off = expected_first_baseline(ig_tok_font_px(tok, bcn ? bcn->type_role : IG_TYPE_SMALL));
    CHECK(fabsf((r_disp.y + disp_bl_off) - (r_btxt.y + btxt_bl_off)) < 0.5f,
          "IG_BADGE text shares exact typographic baseline with Display text");
    CHECK(r_badge.y + r_badge.h <= r_row_bl.y + r_row_bl.h + 0.5f,
          "AUTO-height baseline row encloses IG_BADGE completely");
    CHECK(fabsf((r_disp.y + disp_bl_off) - (r_icon.y + r_icon.h * 0.84f)) < 0.5f,
          "IG_ICON aligns along optical 0.84 baseline");

    /* Bottom-margin descent enclosure */
    ig_rect_t r_rm = ig_node_rect(ctx, row_margin);
    ig_rect_t r_mb = ig_node_rect(ctx, m_big);
    ig_rect_t r_ms = ig_node_rect(ctx, m_small);
    CHECK(fabsf((r_mb.y + disp_bl_off) - (r_ms.y + small_bl_off)) < 0.5f,
          "margin baseline row aligns Display + Small");
    CHECK(r_ms.y + r_ms.h + 28.0f <= r_rm.y + r_rm.h + 0.5f,
          "AUTO-height baseline row expands to enclose max_ascent + max_descent + bottom margin");
    CHECK(r_rm.h > r_mb.h + 5.0f,
          "AUTO-height baseline row height grew beyond tallest single child to prevent descent clip");

    /* Multi-line wrapping baseline row */
    ig_rect_t r_rw = ig_node_rect(ctx, row_wrap);
    ig_rect_t r_wb = ig_node_rect(ctx, w_big);
    ig_rect_t r_ws = ig_node_rect(ctx, w_small);
    ig_rect_t r_w2h = ig_node_rect(ctx, w_line2_h1);
    ig_rect_t r_w2b = ig_node_rect(ctx, w_line2_bdg);
    ig_rect_t r_w2i = ig_node_rect(ctx, w_line2_ico);
    ig_node_t w2_btxt = find_first_text_descendant(ctx, w_line2_bdg);
    ig_rect_t r_w2bt  = ig_node_rect(ctx, w2_btxt);
    CHECK(fabsf((r_wb.y + disp_bl_off) - (r_ws.y + small_bl_off)) < 0.5f,
          "wrapped flex line 1 aligns Display '09:55' + Small 'PM'");
    CHECK(r_w2h.y >= r_wb.y + r_wb.h - 0.5f,
          "wrapped flex line 2 actually wrapped below line 1");
    CHECK(fabsf((r_w2h.y + h1_bl_off) - (r_w2bt.y + btxt_bl_off)) < 0.5f,
          "wrapped flex line 2 aligns H1 '24' + IG_BADGE 'DEC' along its own baseline");
    CHECK(fabsf((r_w2h.y + h1_bl_off) - (r_w2i.y + r_w2i.h * 0.84f)) < 0.5f,
          "wrapped flex line 2 aligns icon along line 2 baseline");
    CHECK(r_w2b.y + r_w2b.h <= r_rw.y + r_rw.h + 0.5f,
          "wrapped AUTO-height baseline row encloses all wrapped lines without clip");

    /* Empty-box bottom border-box edge aligns with baseline via align_self */
    ig_rect_t r_et = ig_node_rect(ctx, e_txt);
    ig_rect_t r_eb = ig_node_rect(ctx, e_box);
    CHECK(fabsf((r_et.y + disp_bl_off) - (r_eb.y + r_eb.h)) < 0.5f,
          "empty box aligns its bottom border edge to typographic baseline via align_self");

    /* Column fallback to IG_START */
    ig_rect_t r_col = ig_node_rect(ctx, col_fb);
    ig_rect_t r_cc  = ig_node_rect(ctx, col_child);
    CHECK(fabsf(r_cc.x - r_col.x) < 0.5f, "column with IG_ALIGN_BASELINE falls back cleanly to IG_START");

    /* Mechanical layout audit: 0 overflow issues */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ctx->alloc);
    ig_audit_window(ctx, win, &rep);
    uint32_t overflow_issues = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_X ||
            rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_Y ||
            rep.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) {
            overflow_issues++;
            fprintf(stderr, "AUDIT OVERFLOW: %s\n", rep.issues[i].detail);
        }
    }
    CHECK(overflow_issues == 0u, "0 ig_audit_window() overflow/clipping issues on baseline rows");
    ig_audit_report_free(&rep);

    ig_ctx_destroy(ctx);
}

static void test_nested_wrapping_and_align_self_baseline(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "typo-nested-bl", 640.0f, 480.0f, 1.0f);
    ig_node_t ref_small = IG_NODE_NULL, nest_l1 = IG_NODE_NULL, nest_l2_disp = IG_NODE_NULL;
    ig_node_t ref_h1 = IG_NODE_NULL, self_small = IG_NODE_NULL, self_disp = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
            /* Nested wrapping baseline row: line 2 Display item must NOT corrupt line 1 baseline */
            IG_ROW(&(ig_row_t){ .align_y = IG_ALIGN_BASELINE, .gap = ig_rem(0.75f) }) {
                ref_small = IG_TEXT("REF", &(ig_text_t){ .role = IG_TYPE_SMALL });
                IG_ROW(&(ig_row_t){ .align_y = IG_ALIGN_BASELINE, .wrap = true, .gap = ig_rem(0.4f), .w = ig_rem(6.0f) }) {
                    nest_l1      = IG_TEXT("LINE1", &(ig_text_t){ .role = IG_TYPE_SMALL });
                    nest_l2_disp = IG_TEXT("999",   &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                }
            }

            /* Nested row with align_y=IG_START but children setting align_self=IG_ALIGN_BASELINE */
            IG_ROW(&(ig_row_t){ .align_y = IG_ALIGN_BASELINE, .gap = ig_rem(0.75f) }) {
                ref_h1 = IG_TEXT("H1", &(ig_text_t){ .role = IG_TYPE_H1 });
                IG_ROW(&(ig_row_t){ .align_y = IG_START, .gap = ig_rem(0.4f) }) {
                    self_small = IG_TEXT("sm",  &(ig_text_t){ .role = IG_TYPE_SMALL });
                    self_disp  = IG_TEXT("42",  &(ig_text_t){ .role = IG_TYPE_DISPLAY });
                    ig_layout_in_t sl = *ig_node_get_layout(_ig_ctx, self_small);
                    sl.align_self = IG_ALIGN_BASELINE;
                    ig_node_set_layout(_ig_ctx, self_small, &sl);
                    ig_layout_in_t dl = *ig_node_get_layout(_ig_ctx, self_disp);
                    dl.align_self = IG_ALIGN_BASELINE;
                    ig_node_set_layout(_ig_ctx, self_disp, &dl);
                }
            }
        }
    }

    CHECK(ig_layout_solve(ctx, win), "nested wrapping/align_self baseline layout solved");
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float small_bl = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_SMALL));
    float h1_bl    = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_H1));
    float disp_bl  = expected_first_baseline(ig_tok_font_px(tok, IG_TYPE_DISPLAY));

    ig_rect_t r_ref  = ig_node_rect(ctx, ref_small);
    ig_rect_t r_l1   = ig_node_rect(ctx, nest_l1);
    ig_rect_t r_l2   = ig_node_rect(ctx, nest_l2_disp);
    CHECK(r_l2.y >= r_l1.y + r_l1.h - 0.5f, "nested wrapping row actually wrapped Display '999' onto line 2");
    CHECK(fabsf((r_ref.y + small_bl) - (r_l1.y + small_bl)) < 0.5f,
          "nested wrapping baseline row stops at line 1 (line 2 Display does not shift line 1 baseline)");

    ig_rect_t r_h1   = ig_node_rect(ctx, ref_h1);
    ig_rect_t r_ss   = ig_node_rect(ctx, self_small);
    ig_rect_t r_sd   = ig_node_rect(ctx, self_disp);
    CHECK(fabsf((r_ss.y + small_bl) - (r_sd.y + disp_bl)) < 0.5f,
          "nested row children with align_self=IG_ALIGN_BASELINE align along shared baseline");
    CHECK(fabsf((r_h1.y + h1_bl) - (r_sd.y + disp_bl)) < 0.5f,
          "outer baseline row aligns with nested row's align_self=IG_ALIGN_BASELINE group");

    ig_ctx_destroy(ctx);
}

/* ==================== 2. Weight, Letter-Spacing & Tabular Nums (Core) ==================== */

typedef struct {
    uint32_t calls;
    uint32_t adv_calls;
    uint8_t  last_weight;
    uint8_t  last_flags;
    float    last_ls_em;
} mock_ex_state_t;

static float mock_measure_adv(const char *text, size_t len, float font_px,
                              bool monospace, void *ud) {
    (void)monospace;
    mock_ex_state_t *st = (mock_ex_state_t *)ud;
    if (st) st->adv_calls++;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float w = 0.0f;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)text[i] & 0xC0u) == 0x80u) continue;
        w += fpx * 0.55f;
    }
    return w;
}

static ig_vec2_t mock_measure_ex(const char *text, size_t len, float font_px,
                                 const ig_text_meas_opts_t *opts, float max_w, void *ud) {
    (void)max_w;
    mock_ex_state_t *st = (mock_ex_state_t *)ud;
    if (st && opts) {
        st->calls++;
        st->last_weight = opts->weight;
        st->last_flags  = opts->flags;
        st->last_ls_em  = opts->letter_spacing_em;
    }
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float lh = ceilf(fpx * 1.38f);
    bool tnum  = opts && ((opts->flags & IG_TEXT_MEAS_TABULAR_NUMS) != 0u);
    bool exact = opts && ((opts->flags & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u);
    float ls = opts ? opts->letter_spacing_em : 0.0f;
    float w = 0.0f;
    uint32_t cps = 0u;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)text[i] & 0xC0u) == 0x80u) continue;
        float ch_w = fpx * 0.55f;
        if (!tnum && text[i] == '1') ch_w = fpx * 0.35f;
        if (!tnum && text[i] == '8') ch_w = fpx * 0.65f;
        w += ch_w;
        cps++;
    }
    if (cps > 1u && ls != 0.0f) w += (float)(cps - 1u) * ls * fpx;
    float ow = exact ? fmaxf(0.0f, w) : ceilf(fmaxf(0.0f, w) + 1.0f);
    ig_vec2_t out = { ow, lh };
    return out;
}

static void test_weight_letter_spacing_and_tabular_core(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "typo-props", 800.0f, 820.0f, 1.0f);

    ig_node_t t_body_auto = IG_NODE_NULL, t_body_bold = IG_NODE_NULL;
    ig_node_t t_h2_auto = IG_NODE_NULL, t_h2_reg = IG_NODE_NULL;
    ig_node_t t_med = IG_NODE_NULL, t_semi = IG_NODE_NULL;
    ig_node_t t_ls0 = IG_NODE_NULL, t_ls12 = IG_NODE_NULL, t_ls_neg = IG_NODE_NULL, t_ls06 = IG_NODE_NULL;
    ig_node_t t_1c0 = IG_NODE_NULL, t_1c25 = IG_NODE_NULL;
    ig_node_t t_center_ls = IG_NODE_NULL;
    ig_node_t t_clamp_hi = IG_NODE_NULL, t_clamp_lo = IG_NODE_NULL, t_clamp_nan = IG_NODE_NULL;
    ig_node_t t_tnum_11 = IG_NODE_NULL, t_tnum_88 = IG_NODE_NULL;
    ig_node_t t_bind_clk = IG_NODE_NULL, t_wrap_ls = IG_NODE_NULL, t_ellip_ls = IG_NODE_NULL;
    ig_node_t t_hit_ls = IG_NODE_NULL;
    ig_sig_str_t clk_sig = ig_tsig_str(ctx, "00:00");

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f), .align_x = IG_START }) {
            t_body_auto = IG_TEXT("Body Auto",   &(ig_text_t){ .role = IG_TYPE_BODY });
            t_body_bold = IG_TEXT("Body Bold",   &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD });
            t_h2_auto   = IG_TEXT("H2 Auto",     &(ig_text_t){ .role = IG_TYPE_H2 });
            t_h2_reg    = IG_TEXT("H2 Regular",  &(ig_text_t){ .role = IG_TYPE_H2, .weight = IG_WEIGHT_REGULAR });
            t_med       = IG_TEXT("Medium",      &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_MEDIUM });
            t_semi      = IG_TEXT("SemiBold",    &(ig_text_t){ .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD });

            t_ls_neg    = IG_TEXT("HELLO", &(ig_text_t){ .role = IG_TYPE_BODY, .letter_spacing_em = -0.02f });
            t_ls0       = IG_TEXT("HELLO", &(ig_text_t){ .role = IG_TYPE_BODY });
            t_ls06      = IG_TEXT("HELLO", &(ig_text_t){ .role = IG_TYPE_BODY, .letter_spacing_em = 0.06f });
            t_ls12      = IG_TEXT("HELLO", &(ig_text_t){ .role = IG_TYPE_BODY, .letter_spacing_em = 0.12f });
            t_1c0       = IG_TEXT("A",     &(ig_text_t){ .role = IG_TYPE_BODY });
            t_1c25      = IG_TEXT("A",     &(ig_text_t){ .role = IG_TYPE_BODY, .letter_spacing_em = 0.25f });

            IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(16.0f) } }) {
                t_center_ls = IG_TEXT("TRACKED", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .align = IG_TEXT_CENTER, .letter_spacing_em = 0.12f,
                });
            }

            IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(10.0f) } }) {
                t_wrap_ls = IG_TEXT("TRACKED WRAPPING HEADLINE WORDS", &(ig_text_t){
                    .role = IG_TYPE_BODY, .wrap = true, .letter_spacing_em = 0.10f, .weight = IG_WEIGHT_SEMIBOLD,
                });
                t_ellip_ls = IG_TEXT("SINGLE LINE TRACKED ELLIPSIS OVERFLOW CHECK", &(ig_text_t){
                    .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS, .letter_spacing_em = 0.08f,
                });
            }

            t_bind_clk = IG_TEXT_BIND(clk_sig.sig, &(ig_text_t){
                .role = IG_TYPE_H2, .tabular_nums = true, .letter_spacing_em = 0.04f,
                .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS,
            });
            t_hit_ls = IG_TEXT("ABCDE", &(ig_text_t){
                .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .letter_spacing_em = 0.18f, .selectable = true,
            });

            t_clamp_hi  = IG_TEXT("HI",  &(ig_text_t){ .letter_spacing_em = 5.0f });
            t_clamp_lo  = IG_TEXT("LO",  &(ig_text_t){ .letter_spacing_em = -5.0f });
            t_clamp_nan = IG_TEXT("NAN", &(ig_text_t){ .letter_spacing_em = (float)NAN });

            t_tnum_11   = IG_TEXT("11:11.11", &(ig_text_t){ .role = IG_TYPE_BODY, .tabular_nums = true });
            t_tnum_88   = IG_TEXT("88:88.88", &(ig_text_t){ .role = IG_TYPE_BODY, .tabular_nums = true });
        }
    }

    CHECK(ig_layout_solve(ctx, win), "props layout solved");

    float body_fpx = ig_tok_font_px(ig_ctx_tokens(ctx), IG_TYPE_BODY);
    ig_rect_t r_lsn  = ig_node_rect(ctx, t_ls_neg);
    ig_rect_t r_ls0  = ig_node_rect(ctx, t_ls0);
    ig_rect_t r_ls06 = ig_node_rect(ctx, t_ls06);
    ig_rect_t r_ls12 = ig_node_rect(ctx, t_ls12);
    float expected_delta = 4.0f * 0.12f * body_fpx;
    CHECK(r_lsn.w < r_ls0.w && r_ls0.w < r_ls06.w && r_ls06.w < r_ls12.w,
          "letter_spacing_em scales measured width monotonically (-0.02 < 0 < 0.06 < 0.12)");
    CHECK(fabsf((r_ls12.w - r_ls0.w) - expected_delta) <= 1.0f,
          "5-char 'HELLO' with 0.12em tracking widens by (N-1)*0.12*font_px");

    /* Wrapped & ellipsized tracked text wraps cleanly with 0 TEXT_OVERFLOW */
    ig_rect_t r_wls = ig_node_rect(ctx, t_wrap_ls);
    CHECK(r_wls.h > ceilf(body_fpx * 1.38f) * 1.5f,
          "tracked wrapped text wraps across multiple lines inside narrow box");
    CHECK(ig_node_is_text_truncated(ctx, t_ellip_ls),
          "tracked single-line text detects truncation cleanly for ellipsis");

    /* IG_TEXT_BIND propagates weight, tabular_nums, letter_spacing_em & keeps width stable */
    float clk_w_00 = ig_node_rect(ctx, t_bind_clk).w;
    ig_set(ctx, clk_sig, "11:11");
    CHECK(ig_layout_solve(ctx, win), "IG_TEXT_BIND '11:11' solved");
    float clk_w_11 = ig_node_rect(ctx, t_bind_clk).w;
    ig_set(ctx, clk_sig, "88:88");
    CHECK(ig_layout_solve(ctx, win), "IG_TEXT_BIND '88:88' solved");
    float clk_w_88 = ig_node_rect(ctx, t_bind_clk).w;
    CHECK(fabsf(clk_w_00 - clk_w_11) < 0.01f && fabsf(clk_w_11 - clk_w_88) < 0.01f,
          "IG_TEXT_BIND with tabular_nums keeps '00:00' == '11:11' == '88:88' width");

    /* Drag selection hit-testing on bold + tracked text maps right edge to end of string */
    ig_rect_t r_hit = ig_node_rect(ctx, t_hit_ls);
    ig_input_pointer_down(ctx, win, r_hit.x + 1.0f, r_hit.y + r_hit.h * 0.5f, 0u, 10u);
    ig_input_pointer_move(ctx, win, r_hit.x + r_hit.w - 1.0f, r_hit.y + r_hit.h * 0.5f, 20u);
    ig_input_pointer_up(ctx, win, r_hit.x + r_hit.w - 1.0f, r_hit.y + r_hit.h * 0.5f, 0u, 30u);
    const ig_node_content_t *hit_cn = ig_node_content_ro(ctx, ig_handle_idx(t_hit_ls.raw));
    CHECK(hit_cn && hit_cn->sel_anchor == 0u && hit_cn->sel_cursor == 5u,
          "hit-testing & drag-selection on bold+tracked text selects full 5-char range");

    ig_audit_report_t prop_rep;
    ig_audit_report_init(&prop_rep, ctx->alloc);
    ig_audit_window(ctx, win, &prop_rep);
    uint32_t prop_ov = 0u;
    for (uint32_t i = 0u; i < prop_rep.count; i++) {
        if (prop_rep.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) {
            fprintf(stderr, "PROP AUDIT: %s\n", prop_rep.issues[i].detail);
            prop_ov++;
        }
    }
    CHECK(prop_ov == 0u, "0 IG_AUDIT_TEXT_OVERFLOW on wrapped/ellipsized tracked text");
    ig_audit_report_free(&prop_rep);

    ig_rect_t r_1c0  = ig_node_rect(ctx, t_1c0);
    ig_rect_t r_1c25 = ig_node_rect(ctx, t_1c25);
    CHECK(fabsf(r_1c25.w - r_1c0.w) < 0.01f,
          "1-char 'A' with letter_spacing_em adds 0 trailing right overhang");

    ig_rect_t r_t11 = ig_node_rect(ctx, t_tnum_11);
    ig_rect_t r_t88 = ig_node_rect(ctx, t_tnum_88);
    CHECK(fabsf(r_t11.w - r_t88.w) < 0.01f,
          "core fallback tabular_nums makes '11:11.11' and '88:88.88' identical width");

    /* Compile render plan and verify IG_CMD_TEXT fields */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ctx->alloc);
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan compiled");

    const ig_render_cmd_t *c_ba = find_text_cmd(&plan, t_body_auto);
    const ig_render_cmd_t *c_bb = find_text_cmd(&plan, t_body_bold);
    const ig_render_cmd_t *c_ha = find_text_cmd(&plan, t_h2_auto);
    const ig_render_cmd_t *c_hr = find_text_cmd(&plan, t_h2_reg);
    const ig_render_cmd_t *c_md = find_text_cmd(&plan, t_med);
    const ig_render_cmd_t *c_sb = find_text_cmd(&plan, t_semi);
    const ig_render_cmd_t *c_cl = find_text_cmd(&plan, t_center_ls);
    const ig_render_cmd_t *c_hi = find_text_cmd(&plan, t_clamp_hi);
    const ig_render_cmd_t *c_lo = find_text_cmd(&plan, t_clamp_lo);
    const ig_render_cmd_t *c_nn = find_text_cmd(&plan, t_clamp_nan);
    const ig_render_cmd_t *c_tn = find_text_cmd(&plan, t_tnum_11);
    const ig_render_cmd_t *c_bk = find_text_cmd(&plan, t_bind_clk);

    CHECK(c_ba && c_ba->font_weight == 0u, "IG_TYPE_BODY + IG_WEIGHT_AUTO -> weight 0 (400)");
    CHECK(c_bb && c_bb->font_weight == 3u, "IG_TYPE_BODY + IG_WEIGHT_BOLD -> weight 3 (700)");
    CHECK(c_ha && c_ha->font_weight == 2u, "IG_TYPE_H2 + IG_WEIGHT_AUTO -> weight 2 (600)");
    CHECK(c_hr && c_hr->font_weight == 0u, "IG_TYPE_H2 + IG_WEIGHT_REGULAR -> weight 0 (400)");
    CHECK(c_md && c_md->font_weight == 1u, "IG_WEIGHT_MEDIUM -> weight 1 (500)");
    CHECK(c_sb && c_sb->font_weight == 2u, "IG_WEIGHT_SEMIBOLD -> weight 2 (600)");

    CHECK(c_cl && c_cl->text_align == (uint8_t)IG_TEXT_CENTER &&
          fabsf(c_cl->letter_spacing_em - 0.12f) < 1e-5f,
          "IG_TEXT_CENTER preserves .letter_spacing_em = 0.12f in IG_CMD_TEXT");
    CHECK(c_hi && fabsf(c_hi->letter_spacing_em - 1.0f) < 1e-5f, "letter_spacing_em clamped <= 1.0f");
    CHECK(c_lo && fabsf(c_lo->letter_spacing_em - (-0.25f)) < 1e-5f, "letter_spacing_em clamped >= -0.25f");
    CHECK(c_nn && fabsf(c_nn->letter_spacing_em) < 1e-5f, "NAN letter_spacing_em sanitized to 0.0f");
    CHECK(c_tn && c_tn->tabular_nums == true, "IG_CMD_TEXT propagates tabular_nums=true");
    CHECK(c_bk && c_bk->font_weight == 2u && c_bk->tabular_nums &&
          fabsf(c_bk->letter_spacing_em - 0.04f) < 1e-5f,
          "IG_TEXT_BIND propagates weight, tabular_nums & letter_spacing_em into IG_CMD_TEXT");

    /* Runtime setters trigger layout dirty + propagate to render plan */
    ig_node_set_text_weight(ctx, t_body_auto, IG_WEIGHT_BOLD);
    ig_node_set_text_tabular_nums(ctx, t_body_auto, true);
    ig_node_set_text_letter_spacing(ctx, t_body_auto, 0.08f);
    CHECK(ig_layout_solve(ctx, win), "runtime typography setters re-solved layout");
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "render plan recompiled");
    const ig_render_cmd_t *c_mut = find_text_cmd(&plan, t_body_auto);
    CHECK(c_mut && c_mut->font_weight == 3u && c_mut->tabular_nums &&
          fabsf(c_mut->letter_spacing_em - 0.08f) < 1e-5f,
          "runtime setters update weight, tabular_nums & letter_spacing_em");

    /* Extended measurer callback dispatch */
    mock_ex_state_t mst;
    memset(&mst, 0, sizeof(mst));
    ig_layout_set_measurer_ex(ctx, mock_measure_ex, &mst);
    CHECK(ig_layout_solve(ctx, win), "mock measure_text_ex layout solved");
    CHECK(mst.calls > 0u, "measure_text_ex callback invoked during layout");
    CHECK(fabsf(ig_node_rect(ctx, t_tnum_11).w - ig_node_rect(ctx, t_tnum_88).w) < 0.01f,
          "mock measure_text_ex tabular_nums produces identical '11:11.11' and '88:88.88' widths");

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

static void test_exact_advance_and_tracked_highlights(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "typo-hl", 640.0f, 320.0f, 1.0f);
    mock_ex_state_t mst;
    memset(&mst, 0, sizeof(mst));
    ig_layout_set_measurer_ex(ctx, mock_measure_ex, &mst);
    ctx->measure_advance = mock_measure_adv;

    /* Exact advance flag returns un-ceiled float advance; plain mono stays on measure_advance */
    uint32_t prev_ex = mst.calls, prev_adv = mst.adv_calls;
    float mono_exact = ig_layout_measure_run_exact_ex(ctx, "abc", 3u, 15.0f, true, 0u, 0u, 0.0f);
    CHECK(mst.adv_calls == prev_adv + 1u && mst.calls == prev_ex,
          "plain mono (flags=0, ls=0, wt=0) stays on measure_advance without diverting to measure_text_ex");
    CHECK(fabsf(mono_exact - (3.0f * 15.0f * 0.55f)) < 1e-4f,
          "plain mono exact advance has zero ceilf(+1) inflation");

    float bold_exact = ig_layout_measure_run_exact_ex(ctx, "abc", 3u, 15.0f, false, 3u, 0u, 0.10f);
    float bold_expected = 3.0f * (15.0f * 0.55f) + 2.0f * 0.10f * 15.0f;
    CHECK((mst.last_flags & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u && fabsf(bold_exact - bold_expected) < 1e-4f,
          "IG_TEXT_MEAS_EXACT_ADVANCE returns exact un-ceiled float width (zero per-word ceil inflation)");

    /* Mid-line Ctrl+F & selection highlight x0..x1 on positive/negative tracked ASCII & UTF-8 */
    float fpx = 15.0f;
    float ch_w = fpx * 0.55f;
    ig_node_content_t cn;
    memset(&cn, 0, sizeof(cn));

    /* Positive tracking on ASCII "HELLO", mid-line "LL" [2..4) */
    cn.text = (char *)"HELLO"; cn.text_len = 5u; cn.letter_spacing_em = 0.12f;
    float x0 = 0.0f, x1 = 0.0f;
    float step_pos = 0.12f * fpx;
    ig_text_measure_highlight_x(ctx, &cn, fpx, false, 0u, 0u, 2u, 4u, &x0, &x1);
    CHECK(fabsf(x0 - (2.0f * ch_w + 2.0f * step_pos)) < 1e-3f &&
          fabsf(x1 - (4.0f * ch_w + 3.0f * step_pos)) < 1e-3f &&
          fabsf((x1 - x0) - (2.0f * ch_w + step_pos)) < 1e-3f,
          "mid-line highlight x0..x1 on positive-tracked ASCII aligns with exact rendered glyph edges");

    /* Negative tracking on ASCII "HELLO", mid-line "LL" [2..4) */
    cn.letter_spacing_em = -0.06f;
    float step_neg = -0.06f * fpx;
    ig_text_measure_highlight_x(ctx, &cn, fpx, false, 0u, 0u, 2u, 4u, &x0, &x1);
    CHECK(fabsf(x0 - (2.0f * ch_w + 2.0f * step_neg)) < 1e-3f &&
          fabsf(x1 - (4.0f * ch_w + 3.0f * step_neg)) < 1e-3f &&
          fabsf((x1 - x0) - (2.0f * ch_w + step_neg)) < 1e-3f,
          "mid-line highlight x0..x1 on negative-tracked ASCII aligns with exact rendered glyph edges");

    /* Multi-byte UTF-8 "caf\xC3\xA9!" ('é' = bytes [3..5), '!' = bytes [5..6)) */
    cn.text = (char *)"caf\xC3\xA9!"; cn.text_len = 6u; cn.letter_spacing_em = 0.15f;
    float step_u = 0.15f * fpx;
    ig_text_measure_highlight_x(ctx, &cn, fpx, false, 0u, 0u, 3u, 5u, &x0, &x1);
    CHECK(fabsf(x0 - (3.0f * ch_w + 3.0f * step_u)) < 1e-3f &&
          fabsf(x1 - (4.0f * ch_w + 3.0f * step_u)) < 1e-3f &&
          fabsf((x1 - x0) - ch_w) < 1e-3f,
          "mid-line highlight on multi-byte UTF-8 'é' has exact glyph start and single-glyph width");

    cn.letter_spacing_em = -0.05f;
    float step_un = -0.05f * fpx;
    ig_text_measure_highlight_x(ctx, &cn, fpx, false, 0u, 0u, 5u, 6u, &x0, &x1);
    CHECK(fabsf(x0 - (4.0f * ch_w + 4.0f * step_un)) < 1e-3f &&
          fabsf(x1 - (5.0f * ch_w + 4.0f * step_un)) < 1e-3f &&
          fabsf((x1 - x0) - ch_w) < 1e-3f,
          "mid-line highlight after multi-byte UTF-8 under negative tracking aligns with exact glyph edge");

    (void)win;
    ig_ctx_destroy(ctx);
}

#if defined(IG_TEST_TYPO_VK)
/* ==================== 3. Real FreeType + HarfBuzz Validation ==================== */

static float expected_metric_baseline(float fpx, float asc_em, float desc_em) {
    float eff = fpx > 1.0f ? fpx : 14.0f;
    float lh = ceilf(eff * 1.38f);
    float asc = eff * asc_em;
    float desc = eff * desc_em;
    float hl = fmaxf(0.0f, (lh - (asc + desc)) * 0.5f);
    return roundf(hl + asc);
}

static void test_real_harfbuzz_typography(void) {
    ig_text_atlas_t atlas;
    memset(&atlas, 0, sizeof(atlas));
    bool ok = ig_text_atlas_init(&atlas);
    CHECK(ok, "real FreeType+HarfBuzz ig_text_atlas_init succeeded");
    if (!ok) return;

    atlas.measure_dpi_scale = 1.0f;
    uint16_t sans_reg = ig_text_atlas_slot(false, 0u);
    float fpx = 24.0f;

    /* 1. Proportional vs OpenType `tnum` tabular numerals across 1.0x, 1.25x & 1.5x DPI */
    static const float k_dpis[3] = { 1.0f, 1.25f, 1.5f };
    for (uint32_t di = 0u; di < 3u; di++) {
        float sc = k_dpis[di];
        atlas.measure_dpi_scale = sc;
        float w00 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, sc, IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "00:00", 5u);
        float w11 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, sc, IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "11:11", 5u);
        float w88 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, sc, IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "88:88", 5u);
        float w95 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, sc, IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "99:55", 5u);
        CHECK(w00 > 20.0f && fabsf(w00 - w11) < 0.01f && fabsf(w11 - w88) < 0.01f && fabsf(w88 - w95) < 0.01f,
              "real HarfBuzz tabular_nums '00:00'=='11:11'=='88:88'=='99:55' across 1.0x/1.25x/1.5x DPI");

        uint16_t ppx20 = (uint16_t)lroundf(20.0f * sc);
        float wh_neg = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, sc, 0u, -0.02f, "HELLO", 5u);
        float wh_0   = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, sc, 0u,  0.00f, "HELLO", 5u);
        float wh_06  = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, sc, 0u,  0.06f, "HELLO", 5u);
        float wh_12  = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, sc, 0u,  0.12f, "HELLO", 5u);
        CHECK(wh_neg < wh_0 && wh_0 < wh_06 && wh_06 < wh_12,
              "real HarfBuzz letter_spacing_em monotonic (-0.02 < 0 < 0.06 < 0.12) across DPI");
        CHECK(fabsf((wh_12 - wh_0) - (4.0f * 0.12f * (float)ppx20 / sc)) < 0.01f,
              "real HarfBuzz 'HELLO' +0.12em exact physical-pixel tracking delta across DPI");
    }
    atlas.measure_dpi_scale = 1.0f;

    float w11_tnum = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, 1.0f,
                                                  IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "11:11.11", 8u);
    float w88_tnum = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, 1.0f,
                                                  IG_TEXT_MEAS_TABULAR_NUMS, 0.0f, "88:88.88", 8u);
    float w11_prop = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, 1.0f,
                                                  0u, 0.0f, "11:11.11", 8u);
    float w88_prop = ig_text_atlas_measure_run_ex(&atlas, sans_reg, fpx, 1.0f,
                                                  0u, 0.0f, "88:88.88", 8u);
    printf("  [HarfBuzz %s asc=%.3fem desc=%.3fem] prop: '11:11.11'=%.3fpx '88:88.88'=%.3fpx | tnum: '11:11.11'=%.3fpx '88:88.88'=%.3fpx\n",
           atlas.sans_family, atlas.sans_ascent_em, atlas.sans_descent_em,
           w11_prop, w88_prop, w11_tnum, w88_tnum);
    CHECK(atlas.sans_ascent_em > 0.5f && atlas.sans_descent_em > 0.05f,
          "real FreeType atlas caches positive sans ascent/descent ratios");
    CHECK(w11_tnum > 20.0f && w88_tnum > 20.0f, "real HarfBuzz measured non-zero tabular width");
    CHECK(fabsf(w11_tnum - w88_tnum) < 0.01f,
          "real HarfBuzz tabular_nums makes '11:11.11' and '88:88.88' exact same pixel width (< 0.01px)");
    if (atlas.sans_is_proportional) {
        CHECK(fabsf(w88_prop - w11_prop) > 0.5f,
              "proportional sans without tabular_nums keeps '11:11.11' narrower than '88:88.88'");
    }

    /* Weight slots 0..3 produce valid real HarfBuzz shaping */
    float wt_w[4];
    for (uint8_t wi = 0u; wi < 4u; wi++) {
        wt_w[wi] = ig_text_atlas_measure_run_ex(&atlas, ig_text_atlas_slot(false, wi), 20.0f, 1.0f,
                                                0u, 0.0f, "WEIGHT SAMPLE", 13u);
    }
    CHECK(wt_w[0] > 40.0f && wt_w[3] >= wt_w[0],
          "real HarfBuzz weight slots 400..700 shape cleanly with Bold >= Regular width");

    /* 2. Shaped-run cache collision check: identical text "11:11" proportional vs tabular_nums */
    const ig_shaped_run_t *r_prop_1 = ig_text_atlas_shape_run_ex(&atlas, sans_reg, 24u, 0u, "11:11", 5u);
    const ig_shaped_run_t *r_tnum_1 = ig_text_atlas_shape_run_ex(&atlas, sans_reg, 24u,
                                                                 IG_TEXT_MEAS_TABULAR_NUMS, "11:11", 5u);
    const ig_shaped_run_t *r_prop_2 = ig_text_atlas_shape_run_ex(&atlas, sans_reg, 24u, 0u, "11:11", 5u);
    const ig_shaped_run_t *r_tnum_2 = ig_text_atlas_shape_run_ex(&atlas, sans_reg, 24u,
                                                                 IG_TEXT_MEAS_TABULAR_NUMS, "11:11", 5u);
    CHECK(r_prop_1 && r_tnum_1 && r_prop_2 && r_tnum_2, "all 4 shaped-run lookups succeeded");
    CHECK(r_prop_1 != r_tnum_1, "proportional and tabular_nums runs occupy distinct cache entries");
    CHECK(r_prop_1 == r_prop_2 && r_prop_2->flags == 0u, "re-querying proportional '11:11' hits proportional slot");
    CHECK(r_tnum_1 == r_tnum_2 && r_tnum_2->flags == IG_TEXT_MEAS_TABULAR_NUMS,
          "re-querying tabular_nums '11:11' hits tabular_nums slot");
    if (atlas.sans_is_proportional) {
        CHECK(fabsf(r_tnum_1->total_adv_phys - r_prop_1->total_adv_phys) > 0.25f,
              "cached proportional vs tabular_nums '11:11' retain distinct shaped widths");
    }

    /* 3. Letter-spacing width math with real HarfBuzz clusters */
    float w_hello_0  = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, 0.0f,  "HELLO", 5u);
    float w_hello_12 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, 0.12f, "HELLO", 5u);
    CHECK(fabsf((w_hello_12 - w_hello_0) - (4.0f * 0.12f * 20.0f)) < 0.01f,
          "real HarfBuzz 'HELLO' +0.12em widens by exactly 4 * 0.12 * 20px");

    float w_a_0  = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, 0.0f,  "A", 1u);
    float w_a_12 = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, 0.12f, "A", 1u);
    CHECK(fabsf(w_a_12 - w_a_0) < 0.001f,
          "real HarfBuzz 1-char 'A' with +0.12em has 0 trailing overhang");
    float w_ii_neg = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, -0.25f, "iiiii", 5u);
    CHECK(w_ii_neg >= 0.0f, "real HarfBuzz extreme negative tracking clamps advance >= 0.0f");

    /* Exact advance flag returns un-ceiled float width matching ig_text_atlas_measure_run_ex */
    ig_text_meas_opts_t ex_opts = { .weight = 0u, .flags = IG_TEXT_MEAS_EXACT_ADVANCE, .letter_spacing_em = 0.06f };
    float hb_exact_w = ig_text_atlas_measure_v1_ex("HELLO", 5u, 20.0f, &ex_opts, 1e6f, &atlas).x;
    float hb_run_w   = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 20.0f, 1.0f, 0u, 0.06f, "HELLO", 5u);
    CHECK(fabsf(hb_exact_w - hb_run_w) < 1e-4f,
          "real HarfBuzz IG_TEXT_MEAS_EXACT_ADVANCE matches un-ceiled run width to < 0.0001px");

    /* 4. Full Igni layout + audit integration backed by real HarfBuzz measure_text_ex + cached font metrics */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_layout_set_measurer_ex(ctx, ig_text_atlas_measure_v1_ex, &atlas);
    ig_layout_set_font_metrics(ctx, atlas.sans_ascent_em, atlas.sans_descent_em,
                               atlas.mono_ascent_em, atlas.mono_descent_em);
    ig_win_t win = ig_win_create(ctx, "typo-hb", 640.0f, 360.0f, 1.0f);

    ig_node_t n_11 = IG_NODE_NULL, n_88 = IG_NODE_NULL, n_11_p = IG_NODE_NULL, n_88_p = IG_NODE_NULL, n_hdr = IG_NODE_NULL;
    ig_node_t n_disp = IG_NODE_NULL, n_pm = IG_NODE_NULL, n_wrap_hb = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f), .align_x = IG_START }) {
            IG_ROW(&(ig_row_t){ .align_y = IG_ALIGN_BASELINE, .gap = ig_rem(0.5f) }) {
                n_disp = IG_TEXT("09:41", &(ig_text_t){ .role = IG_TYPE_DISPLAY, .tabular_nums = true });
                n_pm   = IG_TEXT("PM",    &(ig_text_t){ .role = IG_TYPE_SMALL, .letter_spacing_em = 0.08f, .weight = IG_WEIGHT_SEMIBOLD });
            }
            n_11   = IG_TEXT("11:11.11", &(ig_text_t){ .role = IG_TYPE_H2, .tabular_nums = true });
            n_88   = IG_TEXT("88:88.88", &(ig_text_t){ .role = IG_TYPE_H2, .tabular_nums = true });
            n_11_p = IG_TEXT("11:11.11", &(ig_text_t){ .role = IG_TYPE_H2, .tabular_nums = false });
            n_88_p = IG_TEXT("88:88.88", &(ig_text_t){ .role = IG_TYPE_H2, .tabular_nums = false });
            n_hdr  = IG_TEXT("TRACKED HEADER", &(ig_text_t){
                .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_BOLD, .letter_spacing_em = 0.12f,
            });
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(12.0f) } }) {
                n_wrap_hb = IG_TEXT("TRACKED HARFBUZZ MULTI LINE WRAP PARAGRAPH", &(ig_text_t){
                    .role = IG_TYPE_BODY, .wrap = true, .letter_spacing_em = 0.08f, .weight = IG_WEIGHT_MEDIUM,
                });
            }
        }
    }

    CHECK(ig_layout_solve(ctx, win), "real HarfBuzz layout solved");
    CHECK(fabsf(ig_node_rect(ctx, n_11).w - ig_node_rect(ctx, n_88).w) < 0.01f,
          "real HarfBuzz layout boxes for tabular '11:11.11' and '88:88.88' match identically");
    if (atlas.sans_is_proportional) {
        CHECK(ig_node_rect(ctx, n_88_p).w > ig_node_rect(ctx, n_11_p).w + 0.5f,
              "real HarfBuzz proportional layout box '88:88.88' is wider than '11:11.11'");
    }
    const ig_tokens_t *hb_tok = ig_ctx_tokens(ctx);
    float disp_bl = expected_metric_baseline(ig_tok_font_px(hb_tok, IG_TYPE_DISPLAY),
                                             atlas.sans_ascent_em, atlas.sans_descent_em);
    float pm_bl   = expected_metric_baseline(ig_tok_font_px(hb_tok, IG_TYPE_SMALL),
                                             atlas.sans_ascent_em, atlas.sans_descent_em);
    CHECK(fabsf((ig_node_rect(ctx, n_disp).y + disp_bl) - (ig_node_rect(ctx, n_pm).y + pm_bl)) <= 0.5f,
          "real HarfBuzz IG_ALIGN_BASELINE aligns Display '09:41' + Small 'PM' within <= 0.5px using cached ascent");
    CHECK(ig_node_rect(ctx, n_hdr).w > 80.0f, "tracked bold header measured non-zero width");
    CHECK(ig_node_rect(ctx, n_wrap_hb).h > ceilf(ig_tok_font_px(hb_tok, IG_TYPE_BODY) * 1.38f) * 1.5f,
          "real HarfBuzz tracked wrapped text breaks across lines cleanly");

    for (uint32_t di = 0u; di < 3u; di++) {
        atlas.measure_dpi_scale = k_dpis[di];
        ig_win_resize(ctx, win, 640.0f, 360.0f, k_dpis[di]);
        ig_layout_set_measurer_ex(ctx, ig_text_atlas_measure_v1_ex, &atlas);
        CHECK(ig_layout_solve(ctx, win), "real HarfBuzz layout re-solved across DPI");
        ig_node_content_t hcn;
        memset(&hcn, 0, sizeof(hcn));
        hcn.text = (char *)"HELLO"; hcn.text_len = 5u; hcn.letter_spacing_em = 0.12f;
        float hx0 = 0.0f, hx1 = 0.0f;
        ig_text_measure_highlight_x(ctx, &hcn, 15.0f, false, 0u, 0u, 2u, 4u, &hx0, &hx1);
        float ppx15 = floorf(15.0f * k_dpis[di] + 0.5f);
        float step15 = (0.12f * ppx15) / k_dpis[di];
        float w_he = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 15.0f, k_dpis[di], 0u, 0.12f, "HE", 2u);
        float w_hell = ig_text_atlas_measure_run_ex(&atlas, sans_reg, 15.0f, k_dpis[di], 0u, 0.12f, "HELL", 4u);
        CHECK(fabsf(hx0 - (w_he + step15)) < 0.02f && fabsf(hx1 - w_hell) < 0.02f,
              "real HarfBuzz mid-line highlight x0..x1 locks to physical-pixel tracking step across DPI");
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ctx->alloc);
        ig_audit_window(ctx, win, &rep);
        uint32_t layout_errs = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_X ||
                rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_Y ||
                rep.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) {
                layout_errs++;
            }
        }
        CHECK(layout_errs == 0u, "real HarfBuzz layout audit reports 0 overflow/clipping issues across DPI");
        ig_audit_report_free(&rep);
    }

    ig_ctx_destroy(ctx);
    ig_text_atlas_destroy(&atlas);
}
#endif

int main(void) {
    test_hot_slab_and_baseline_alignment();
    test_nested_wrapping_and_align_self_baseline();
    test_weight_letter_spacing_and_tabular_core();
    test_exact_advance_and_tracked_highlights();
#if defined(IG_TEST_TYPO_VK)
    test_real_harfbuzz_typography();
#endif

    printf("test_v5_m3_typography%s: %d passed, %d failed\n",
#if defined(IG_TEST_TYPO_VK)
           "_vk",
#else
           "",
#endif
           g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
