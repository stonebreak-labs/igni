#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

/* ==================== Deterministic Monospace-Like Measurer ==================== */
/* 8 px per UTF-8 codepoint at 14 px font (scales proportionally with font_px) */
static float test_adv_px(const char *s, size_t len, float font_px, bool mono, void *ud) {
    (void)mono; (void)ud;
    if (!s || len == 0u) return 0.0f;
    float cp_w = (font_px > 1.0f ? font_px : 14.0f) * 0.5714286f; /* 8.0 px at 14 px */
    size_t cps = 0u;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)s[i] & 0xC0u) != 0x80u) cps++;
    }
    return (float)cps * cp_w;
}

static ig_vec2_t test_measure_w(const char *s, size_t len, float font_px,
                                bool mono, uint8_t weight, bool wrap, float max_w, void *ud) {
    (void)weight; (void)wrap; (void)max_w;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float line_h = ceilf(fpx * 1.38f);
    if (!s || len == 0u) {
        ig_vec2_t z = { 0.0f, line_h };
        return z;
    }
    float max_lw = 0.0f;
    uint32_t lines = 1u;
    size_t ls = 0u;
    for (size_t i = 0u; i <= len; i++) {
        if (i == len || s[i] == '\n') {
            float lw = test_adv_px(s + ls, i - ls, fpx, mono, ud);
            if (lw > max_lw) max_lw = lw;
            if (i < len) lines++;
            ls = i + 1u;
        }
    }
    ig_vec2_t out = { ceilf(max_lw + 1.0f), (float)lines * line_h };
    return out;
}

static ig_ctx_t *make_ctx(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.measure_text_w  = test_measure_w;
    vt.measure_advance = test_adv_px;
    ig_ctx_set_backend(ctx, &vt);
    ig_theme_set_base_font(ctx, 14.0f);
    return ctx;
}

static const ig_render_cmd_t *find_text_cmd(const ig_render_plan_t *plan, ig_node_t node) {
    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        if (plan->cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan->cmds[i].node, node)) {
            return &plan->cmds[i];
        }
    }
    return NULL;
}

static uint32_t count_audit_code(const ig_audit_report_t *rep, ig_audit_code_t code) {
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == code) n++;
    }
    return n;
}

static bool is_valid_utf8_buf(const char *s, size_t len) {
    size_t i = 0u;
    while (i < len) {
        uint8_t c = (uint8_t)s[i];
        if (c < 0x80u) {
            i++;
        } else if ((c & 0xE0u) == 0xC0u) {
            if (i + 1u >= len || (((uint8_t)s[i + 1u] & 0xC0u) != 0x80u)) return false;
            i += 2u;
        } else if ((c & 0xF0u) == 0xE0u) {
            if (i + 2u >= len ||
                (((uint8_t)s[i + 1u] & 0xC0u) != 0x80u) ||
                (((uint8_t)s[i + 2u] & 0xC0u) != 0x80u)) return false;
            i += 3u;
        } else if ((c & 0xF8u) == 0xF0u) {
            if (i + 3u >= len ||
                (((uint8_t)s[i + 1u] & 0xC0u) != 0x80u) ||
                (((uint8_t)s[i + 2u] & 0xC0u) != 0x80u) ||
                (((uint8_t)s[i + 3u] & 0xC0u) != 0x80u)) return false;
            i += 4u;
        } else {
            return false;
        }
    }
    return true;
}

static bool find_visible_tooltip(const ig_ctx_t *ctx, ig_win_t win, char *out_text, size_t out_cap) {
    ig_node_t root = ig_win_root(ctx, win);
    if (ig_node_is_null(root)) return false;
    /* BFS over window tree for visible IG_A11Y_ROLE_TOOLTIP */
    ig_node_t q[512];
    uint32_t head = 0u, tail = 0u;
    q[tail++] = root;
    while (head < tail) {
        ig_node_t cur = q[head++];
        const ig_layout_in_t *li = ig_node_get_layout(ctx, cur);
        if (li && li->display == IG_DISPLAY_NONE) continue;
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, cur, &info) && info.role == IG_A11Y_ROLE_TOOLTIP) {
            ig_node_t ch = ig_node_first_child(ctx, cur);
            const char *txt = !ig_node_is_null(ch) ? ig_node_get_text(ctx, ch) : "";
            if (out_text && out_cap > 0u) snprintf(out_text, out_cap, "%s", txt ? txt : "");
            return true;
        }
        for (ig_node_t c = ig_node_first_child(ctx, cur); !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
            if (tail < 512u) q[tail++] = c;
        }
    }
    return false;
}

/* ==================== 1. Break-Word Unbroken URL / Repo-Slug / UTF-8 ==================== */

static void test_break_word_wrapping(void) {
    ig_ctx_t *ctx = make_ctx();
    ig_win_t win = ig_win_create(ctx, "BreakWord", 400.0f, 500.0f, 1.0f);

    const char *url  = "https://stonebreak.dev/orgs/stonebreak-labs/repos/multicast-extremely-long-slug";
    const char *utf8 = "stonebreak-labs/caf\xC3\xA9\xE2\x80\x94\xF0\x9F\x9A\x80"
                       "superlongtoken\xC3\xA9\xE2\x80\x94\xF0\x9F\x9A\x80"
                       "unbroken\xC3\xA9\xF0\x9F\x9A\x80" "end";

    ig_node_t box = IG_NODE_NULL, url_node = IG_NODE_NULL, utf8_node = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        box = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_px(180.0f), .gap = ig_rem(0.5f) }, /* ig-lint-ok: exact 180px wrap test fixture */
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        });
        IG_INTO(box) {
            url_node = IG_TEXT(url, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            utf8_node = IG_TEXT(utf8, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }
    }

    ig_layout_solve(ctx, win);
    float line_h = ceilf(ig_tok_font_px(ig_ctx_tokens(ctx), IG_TYPE_BODY) * 1.38f);
    ig_rect_t ur = ig_node_rect(ctx, url_node);
    ig_rect_t fr = ig_node_rect(ctx, utf8_node);

    CHECK(ur.w <= 180.5f, "break-word: unbroken URL stays within 180px container (0 horizontal overflow)");
    CHECK(ur.h >= line_h * 3.0f - 0.5f, "break-word: unbroken URL grows cleanly across >= 3 lines");
    CHECK(fr.w <= 180.5f, "break-word: multi-byte UTF-8 token stays within 180px container");
    CHECK(fr.h >= line_h * 2.0f - 0.5f, "break-word: multi-byte UTF-8 token wraps across >= 2 lines");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool ok = ig_audit_window(ctx, win, &rep);
    CHECK(ok && rep.count == 0u, "break-word: ig_audit_window passes with 0 overflow/layout defects");
    ig_audit_report_free(&rep);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);

    const ig_render_cmd_t *uc = find_text_cmd(&plan, url_node);
    const ig_render_cmd_t *fc = find_text_cmd(&plan, utf8_node);
    CHECK(uc != NULL && !uc->wrap && uc->text_len > strlen(url),
          "break-word: render plan pre-breaks unbroken URL with explicit newlines & tc->wrap == false");
    if (uc && plan.text_arena) {
        const char *es = plan.text_arena + uc->text_offset;
        uint32_t nl_cnt = 0u;
        char recon[256];
        size_t rlen = 0u;
        for (uint32_t i = 0u; i < uc->text_len; i++) {
            if (es[i] == '\n') nl_cnt++;
            else if (rlen + 1u < sizeof(recon)) recon[rlen++] = es[i];
        }
        recon[rlen] = '\0';
        CHECK(nl_cnt >= 2u, "break-word: emitted URL has >= 2 line breaks");
        CHECK(strcmp(recon, url) == 0, "break-word: stripping newlines reconstructs exact original URL");
    }

    CHECK(fc != NULL && !fc->wrap && fc->text_len > strlen(utf8),
          "break-word: render plan pre-breaks multi-byte UTF-8 token");
    if (fc && plan.text_arena) {
        const char *es = plan.text_arena + fc->text_offset;
        CHECK(is_valid_utf8_buf(es, fc->text_len),
              "break-word: every pre-broken UTF-8 line preserves exact UTF-8 codepoint boundaries");
        /* Check every individual line segment is valid UTF-8 and fits <= 180.5px */
        bool all_lines_ok = true;
        size_t ls = 0u;
        char recon[256];
        size_t rlen = 0u;
        for (size_t i = 0u; i <= fc->text_len; i++) {
            if (i == fc->text_len || es[i] == '\n') {
                if (!is_valid_utf8_buf(es + ls, i - ls)) all_lines_ok = false;
                float lw = test_adv_px(es + ls, i - ls, 14.0f, false, NULL);
                if (lw > 180.5f) all_lines_ok = false;
                ls = i + 1u;
            } else if (rlen + 1u < sizeof(recon)) {
                recon[rlen++] = es[i];
            }
        }
        recon[rlen] = '\0';
        CHECK(all_lines_ok, "break-word: every UTF-8 line is valid UTF-8 and <= 180.5px wide");
        CHECK(strcmp(recon, utf8) == 0, "break-word: UTF-8 reconstruction matches input byte-for-byte");
    }

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

/* ==================== 2. .max_lines = 2 Multi-Line Clamp + Auto-Tooltip ==================== */

static void test_max_lines_clamp_and_tooltip(void) {
    ig_ctx_t *ctx = make_ctx();
    ig_win_t win = ig_win_create(ctx, "MaxLines", 400.0f, 500.0f, 1.0f);
    (void)ig_timers_tick(ctx, 1000u);

    const char *short_str = "Fits cleanly on one line";
    const char *long_str  = "First sentence fills line one and wraps into line two and overflows well into line three and line four";

    ig_node_t short_n = IG_NODE_NULL, long_n = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_px(180.0f), .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.5f) }, /* ig-lint-ok: exact 180px clamp test fixture */
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            short_n = IG_TEXT(short_str, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .max_lines = 2u,
            });
            long_n = IG_TEXT(long_str, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .max_lines = 2u,
            });
        }
    }

    ig_layout_solve(ctx, win);
    float line_h = ceilf(ig_tok_font_px(ig_ctx_tokens(ctx), IG_TYPE_BODY) * 1.38f);
    ig_rect_t sr = ig_node_rect(ctx, short_n);
    ig_rect_t lr = ig_node_rect(ctx, long_n);

    CHECK(!ig_node_is_text_truncated(ctx, short_n), "max_lines: short text is NOT marked truncated");
    CHECK(ig_node_is_text_truncated(ctx, long_n),   "max_lines: overflowing multi-line text IS marked truncated");
    CHECK(fabsf(lr.h - 2.0f * line_h) < 1.0f,       "max_lines: clamped node height equals exactly 2 lines");
    CHECK(lr.w <= 180.5f,                           "max_lines: clamped node stays within container width");

    /* Verify render plan ellipsizes ONLY the truncated node and preserves valid UTF-8 */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    const ig_render_cmd_t *sc = find_text_cmd(&plan, short_n);
    const ig_render_cmd_t *lc = find_text_cmd(&plan, long_n);
    CHECK(sc != NULL && sc->text_len == strlen(short_str) &&
          memcmp(plan.text_arena + sc->text_offset, short_str, sc->text_len) == 0,
          "max_lines: non-truncated text emits verbatim without ellipsis");
    CHECK(lc != NULL && !lc->wrap && lc->text_len >= 4u,
          "max_lines: truncated text emits pre-wrapped lines with tc->wrap == false");
    if (lc && plan.text_arena) {
        const char *es = plan.text_arena + lc->text_offset;
        uint32_t nl = 0u;
        for (uint32_t i = 0u; i < lc->text_len; i++) if (es[i] == '\n') nl++;
        bool ends_dots = (lc->text_len >= 3u && memcmp(es + lc->text_len - 3u, "...", 3u) == 0);
        CHECK(nl == 1u, "max_lines=2: emitted text has exactly 2 lines (1 newline)");
        CHECK(ends_dots, "max_lines=2: final visible line ends with \"...\"");
        CHECK(is_valid_utf8_buf(es, lc->text_len), "max_lines=2: emitted text is valid UTF-8");
    }
    ig_render_plan_free(&plan);

    /* Hover short text: NO tooltip even after desktop delay */
    char tip_buf[256];
    ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 1000u);
    (void)ig_timers_tick(ctx, 1600u);
    CHECK(!find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)),
          "max_lines: non-truncated text does NOT show tooltip on hover");

    /* Hover truncated text: respects desktop hover delay, then shows FULL un-truncated string */
    ig_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 1600u);
    CHECK(!find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)),
          "max_lines: tooltip waits behind desktop hover delay (not instant)");
    (void)ig_timers_tick(ctx, 2100u);
    CHECK(find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)) && strcmp(tip_buf, long_str) == 0,
          "max_lines: hover tooltip reveals exact full un-truncated string after delay");

    /* Move pointer away -> tooltip dismisses cleanly */
    ig_input_pointer_move(ctx, win, 380.0f, 480.0f, 2200u);
    CHECK(!find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)),
          "max_lines: tooltip hides on pointer leave");

    ig_ctx_destroy(ctx);
}

/* ==================== 3. IG_ICON_BUTTON Visual Tooltip Wiring ==================== */

static void test_icon_button_visual_tooltip(void) {
    ig_ctx_t *ctx = make_ctx();
    ig_win_t win = ig_win_create(ctx, "IconBtnTip", 480.0f, 320.0f, 1.0f);
    (void)ig_timers_tick(ctx, 1000u);

    ig_node_t ibtn = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            ibtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon       = IG_ICON_EYE,
                .a11y_label = "Inspect",
                .tooltip    = "Inspect node",
            });
        }
    }

    ig_layout_solve(ctx, win);
    ig_a11y_info_t info;
    CHECK(ig_a11y_get_info(ctx, ibtn, &info) && info.description &&
          strcmp(info.description, "Inspect node") == 0,
          "IG_ICON_BUTTON: preserves a11y description for .tooltip");
    CHECK(ig_win_tooltips_peek(ctx, win) != NULL,
          "IG_ICON_BUTTON: automatically registers visual tooltip manager on ig_win_tooltips()");

    ig_rect_t r = ig_node_rect(ctx, ibtn);
    char tip_buf[128];
    ig_input_pointer_move(ctx, win, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 1000u);
    CHECK(!find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)),
          "IG_ICON_BUTTON: visual tooltip respects desktop hover delay");
    (void)ig_timers_tick(ctx, 1500u);
    CHECK(find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)) &&
          strcmp(tip_buf, "Inspect node") == 0,
          "IG_ICON_BUTTON: visual tooltip displays 'Inspect node' after hover delay");

    ig_input_pointer_move(ctx, win, 460.0f, 300.0f, 1600u);
    CHECK(!find_visible_tooltip(ctx, win, tip_buf, sizeof(tip_buf)),
          "IG_ICON_BUTTON: visual tooltip dismisses cleanly on leave");

    ig_ctx_destroy(ctx);
}

/* ==================== 4. ig_audit_stress_text_window() ==================== */

static void test_stress_text_auditor(void) {
    /* 4a. Signal-bound IG_TEXT_BIND without wrap/ellipsis MUST be caught */
    {
        ig_ctx_t *ctx = make_ctx();
        ig_win_t win = ig_win_create(ctx, "StressBindFail", 310.0f, 400.0f, 1.0f);
        ig_sig_str_t sig = ig_tsig_str(ctx, "OK");
        ig_node_t tnode = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_rem(0.75f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            }) {
                tnode = IG_TEXT_BIND(sig.sig, &(ig_text_t){ /* ig-lint-ok: intentional negative stress-text fixture */
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t base_rep, stress_rep;
        ig_audit_report_init(&base_rep, ig_alloc_default());
        ig_audit_report_init(&stress_rep, ig_alloc_default());
        CHECK(ig_audit_window(ctx, win, &base_rep), "stress-text(bind): short initial text passes normal audit");
        CHECK(!ig_audit_stress_text_window(ctx, win, &stress_rep),
              "stress-text(bind): unconstrained IG_TEXT_BIND fails stress pass");
        CHECK(count_audit_code(&stress_rep, IG_AUDIT_TEXT_OVERFLOW) > 0u ||
              count_audit_code(&stress_rep, IG_AUDIT_CHILD_OVERFLOW_X) > 0u ||
              count_audit_code(&stress_rep, IG_AUDIT_OVERFLOW_X) > 0u,
              "stress-text(bind): reports overflow defect code");
        CHECK(strcmp(ig_node_get_text(ctx, tnode), "OK") == 0,
              "stress-text(bind): restores original string cleanly after stress pass");
        ig_audit_report_free(&base_rep);
        ig_audit_report_free(&stress_rep);
        ig_ctx_destroy(ctx);
    }

    /* 4b. Runtime-updated ig_node_set_text() node without wrap/ellipsis MUST be caught */
    {
        ig_ctx_t *ctx = make_ctx();
        ig_win_t win = ig_win_create(ctx, "StressRuntimeFail", 310.0f, 400.0f, 1.0f);
        ig_node_t tnode = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_rem(0.75f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            }) {
                tnode = IG_TEXT("Init", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                });
            }
        }
        ig_node_set_text(ctx, tnode, "Live");
        ig_layout_solve(ctx, win);

        ig_audit_report_t base_rep, stress_rep;
        ig_audit_report_init(&base_rep, ig_alloc_default());
        ig_audit_report_init(&stress_rep, ig_alloc_default());
        CHECK(ig_audit_window(ctx, win, &base_rep), "stress-text(runtime): short runtime text passes normal audit");
        CHECK(!ig_audit_stress_text_window(ctx, win, &stress_rep),
              "stress-text(runtime): unconstrained ig_node_set_text node fails stress pass");
        CHECK(count_audit_code(&stress_rep, IG_AUDIT_TEXT_OVERFLOW) > 0u ||
              count_audit_code(&stress_rep, IG_AUDIT_CHILD_OVERFLOW_X) > 0u ||
              count_audit_code(&stress_rep, IG_AUDIT_OVERFLOW_X) > 0u,
              "stress-text(runtime): reports overflow defect code");
        CHECK(strcmp(ig_node_get_text(ctx, tnode), "Live") == 0,
              "stress-text(runtime): restores original string cleanly after stress pass");
        ig_audit_report_free(&base_rep);
        ig_audit_report_free(&stress_rep);
        ig_ctx_destroy(ctx);
    }

    /* 4c. Floating overlay (IG_POS_ANCHORED / DIALOG / MENU) with dynamic text & NO max_w/width cap MUST be caught */
    {
        ig_ctx_t *ctx = make_ctx();
        ig_win_t win = ig_win_create(ctx, "StressOverlayFail", 600.0f, 400.0f, 1.0f);
        ig_sig_str_t sig = ig_tsig_str(ctx, "Tip");
        ig_node_t anchor = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            anchor = IG_BUTTON(&(ig_btn_t){ .label = "Open" });
            ig_node_t pop = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, ig_win_root(ctx, win), pop);
            ig_layout_in_t li = ig_layout_in_default();
            li.pos         = IG_POS_ANCHORED;
            li.anchor      = anchor;
            li.anchor_side = IG_SIDE_BOTTOM;
            li.pad         = ig_pad_rem(0.5f);
            /* Intentionally NO li.w and NO li.max_w! */
            ig_node_set_layout(ctx, pop, &li);
            ig_a11y_set_role(ctx, pop, IG_A11Y_ROLE_DIALOG);
            IG_INTO(pop) {
                IG_TEXT_BIND(sig.sig, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }
        ig_layout_solve(ctx, win);

        ig_audit_report_t stress_rep;
        ig_audit_report_init(&stress_rep, ig_alloc_default());
        CHECK(!ig_audit_stress_text_window(ctx, win, &stress_rep),
              "stress-text(overlay): uncapped floating overlay fails stress pass");
        CHECK(count_audit_code(&stress_rep, IG_AUDIT_OVERLAY_UNBOUNDED) == 1u,
              "stress-text(overlay): flags IG_AUDIT_OVERLAY_UNBOUNDED on uncapped floating overlay");
        ig_audit_report_free(&stress_rep);
        ig_ctx_destroy(ctx);
    }

    /* 4d. Properly constrained widget (wrap + max_lines + ellipsis + capped overlay) MUST PASS with 0 defects */
    {
        ig_ctx_t *ctx = make_ctx();
        ig_win_t win = ig_win_create(ctx, "StressCleanPass", 310.0f, 620.0f, 1.0f);
        ig_sig_str_t sig_wrap = ig_tsig_str(ctx, "Wrapped status");
        ig_sig_str_t sig_el   = ig_tsig_str(ctx, "Short title");
        ig_sig_str_t sig_pop  = ig_tsig_str(ctx, "Popover detail");
        ig_node_t rt_node = IG_NODE_NULL, anchor = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f),
                            .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            }) {
                IG_TEXT_BIND(sig_wrap.sig, &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
                IG_TEXT_BIND(sig_el.sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS,
                });
                rt_node = IG_TEXT("Initial", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .max_lines = 2u,
                });
                anchor = IG_BUTTON(&(ig_btn_t){ .label = "Details" });
            }
            ig_node_t pop = ig_node_create(ctx, IG_NODE_BOX);
            ig_node_append(ctx, ig_win_root(ctx, win), pop);
            ig_layout_in_t li = ig_layout_in_default();
            li.pos         = IG_POS_ANCHORED;
            li.anchor      = anchor;
            li.anchor_side = IG_SIDE_BOTTOM;
            li.flip_clamp  = true;
            li.pad         = ig_pad_rem(0.5f);
            li.max_w       = ig_rem(16.0f);
            ig_node_set_layout(ctx, pop, &li);
            ig_style_t st = ig_style_default();
            st.bg_kind = IG_BG_SOLID;
            st.bg_tok  = IG_TOK_SURFACE_POPOVER;
            st.z_index = 500;
            ig_node_set_style(ctx, pop, &st);
            ig_a11y_set_role(ctx, pop, IG_A11Y_ROLE_DIALOG);
            IG_INTO(pop) {
                IG_TEXT_BIND(sig_pop.sig, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .max_lines = 3u,
                });
            }
        }
        ig_node_set_text(ctx, rt_node, "Updated runtime text");
        ig_layout_solve(ctx, win);

        ig_audit_report_t stress_rep;
        ig_audit_report_init(&stress_rep, ig_alloc_default());
        bool ok = ig_audit_stress_text_window(ctx, win, &stress_rep);
        if (!ok) {
            for (uint32_t i = 0u; i < stress_rep.count; i++) {
                fprintf(stderr, "  unexpected stress issue[%u]: %s — %s\n",
                        (unsigned)i, ig_audit_code_name(stress_rep.issues[i].code),
                        stress_rep.issues[i].detail);
            }
        }
        CHECK(ok && stress_rep.count == 0u,
              "stress-text(clean): properly wrapped/ellipsized/capped widget passes with 0 defects");
        CHECK(strcmp(ig_node_get_text(ctx, rt_node), "Updated runtime text") == 0,
              "stress-text(clean): runtime text restored identically after pass");
        ig_audit_report_free(&stress_rep);
        ig_ctx_destroy(ctx);
    }
}

/* ==================== 5. igni lint --strict-hygiene --json ==================== */

typedef struct {
    int   rc;
    char *out;
} proc_out_t;

static proc_out_t run_cmd(char *const argv[]) {
    proc_out_t res = { -1, NULL };
    int pfd[2];
    if (pipe(pfd) != 0) return res;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return res;
    }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execv(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (buf) {
        buf[0] = '\0';
        for (;;) {
            if (len + 1024u >= cap) {
                cap *= 2u;
                char *nb = (char *)realloc(buf, cap);
                if (!nb) break;
                buf = nb;
            }
            ssize_t r = read(pfd[0], buf + len, cap - 1u - len);
            if (r > 0) {
                len += (size_t)r;
                buf[len] = '\0';
            } else if (r == 0) {
                break;
            } else if (errno != EINTR) {
                break;
            }
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    res.rc  = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    res.out = buf;
    return res;
}

static void write_str_file(const char *path, const char *content) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    fputs(content, fp);
    fclose(fp);
}

static void test_lint_hygiene_and_dynamic_text(void) {
    const char *igni_bin = "./bin/igni";
    if (access(igni_bin, X_OK) != 0) {
        fprintf(stderr, "FAIL: %s not found/executable for lint subtest\n", igni_bin);
        g_fail++;
        return;
    }

    char tmp_bad_dyn[128], tmp_big_file[128], tmp_big_ok[128], tmp_big_fn[128], tmp_fn_ok[128], tmp_clean[128];
    int pid = (int)getpid();
    snprintf(tmp_bad_dyn,  sizeof(tmp_bad_dyn),  "/tmp/ig_tst_dyn_%d.c",    pid);
    snprintf(tmp_big_file, sizeof(tmp_big_file), "/tmp/ig_tst_bigf_%d.c",   pid);
    snprintf(tmp_big_ok,   sizeof(tmp_big_ok),   "/tmp/ig_tst_bigok_%d.c",  pid);
    snprintf(tmp_big_fn,   sizeof(tmp_big_fn),   "/tmp/ig_tst_bigfn_%d.c",  pid);
    snprintf(tmp_fn_ok,    sizeof(tmp_fn_ok),    "/tmp/ig_tst_fnok_%d.c",   pid);
    snprintf(tmp_clean,    sizeof(tmp_clean),    "/tmp/ig_tst_clean_%d.c",  pid);

    /* 5a. Unconstrained dynamic text (IG_TEXT, IG_TEXT_BIND, short TEXT, TEXT_BIND) */
    write_str_file(tmp_bad_dyn,
        "#include <igni/short.h>\n"
        "static void view_bad(ig_ctx_t *ctx, const char *dyn, ig_sig_t sig) {\n"
        "    IG_TEXT(dyn, &(ig_text_t){ .role = IG_TYPE_BODY });\n"
        "    IG_TEXT_BIND(sig, &(ig_text_t){ .role = IG_TYPE_SMALL });\n"
        "    TEXT(dyn, .role = IG_TYPE_BODY);\n"
        "    TEXT_BIND(sig, .role = IG_TYPE_BODY);\n"
        "}\n");

    /* Default mode: warnings only (rc == 0, ok == true, warnings == 4) */
    {
        char *av[] = { (char *)igni_bin, "lint", "--json", tmp_bad_dyn, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"warnings\":4") != NULL &&
              strstr(r.out, "\"severity\":\"warning\"") != NULL &&
              strstr(r.out, "\"DYNAMIC_TEXT_UNBOUNDED\"") != NULL,
              "igni lint: default mode reports DYNAMIC_TEXT_UNBOUNDED as warning (non-breaking)");
        free(r.out);
    }
    /* Strict mode: hard errors (rc == 1, ok == false, errors == 4) */
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_bad_dyn, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 1 && r.out &&
              strstr(r.out, "\"ok\":false") != NULL &&
              strstr(r.out, "\"errors\":4") != NULL &&
              strstr(r.out, "\"severity\":\"error\"") != NULL &&
              strstr(r.out, "\"DYNAMIC_TEXT_UNBOUNDED\"") != NULL,
              "igni lint --strict-hygiene: fails on unconstrained dynamic IG_TEXT/IG_TEXT_BIND/TEXT/TEXT_BIND");
        free(r.out);
    }

    /* 5b. > 1000-line file (flagged) vs top-10-line ig-lint-ok opt-out (passes) */
    {
        FILE *fp1 = fopen(tmp_big_file, "wb");
        FILE *fp2 = fopen(tmp_big_ok, "wb");
        if (fp1 && fp2) {
            fputs("/* ig-lint-ok: generated data blob */\n", fp2);
            fputs("static const int k_a[] = {\n", fp1);
            fputs("static const int k_b[] = {\n", fp2);
            for (int i = 0; i < 1010; i++) {
                fprintf(fp1, "    %d,\n", i);
                fprintf(fp2, "    %d,\n", i);
            }
            fputs("};\n", fp1);
            fputs("};\n", fp2);
        }
        if (fp1) fclose(fp1);
        if (fp2) fclose(fp2);

        char *av1[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_big_file, NULL };
        proc_out_t r1 = run_cmd(av1);
        CHECK(r1.rc == 1 && r1.out &&
              strstr(r1.out, "\"ok\":false") != NULL &&
              strstr(r1.out, "\"FILE_TOO_LARGE\"") != NULL,
              "igni lint --strict-hygiene: flags >1000-line file with FILE_TOO_LARGE");
        free(r1.out);

        char *av2[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_big_ok, NULL };
        proc_out_t r2 = run_cmd(av2);
        CHECK(r2.rc == 0 && r2.out &&
              strstr(r2.out, "\"ok\":true") != NULL &&
              strstr(r2.out, "\"FILE_TOO_LARGE\"") == NULL,
              "igni lint --strict-hygiene: honors top-10-line /* ig-lint-ok: ... */ on large generated files");
        free(r2.out);
    }

    /* 5c. > 220-line function (flagged) vs signature ig-lint-ok opt-out (passes) */
    {
        FILE *fp1 = fopen(tmp_big_fn, "wb");
        FILE *fp2 = fopen(tmp_fn_ok, "wb");
        if (fp1 && fp2) {
            fputs("static int mega_mount_fn(int x) {\n", fp1);
            fputs("/* ig-lint-ok: intentionally large dispatch table */\n"
                  "static int mega_mount_fn(int x) {\n", fp2);
            for (int i = 0; i < 230; i++) {
                fprintf(fp1, "    x += %d;\n", i & 7);
                fprintf(fp2, "    x += %d;\n", i & 7);
            }
            fputs("    return x;\n}\n", fp1);
            fputs("    return x;\n}\n", fp2);
        }
        if (fp1) fclose(fp1);
        if (fp2) fclose(fp2);

        char *av1[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_big_fn, NULL };
        proc_out_t r1 = run_cmd(av1);
        CHECK(r1.rc == 1 && r1.out &&
              strstr(r1.out, "\"ok\":false") != NULL &&
              strstr(r1.out, "\"FUNCTION_TOO_LARGE\"") != NULL &&
              strstr(r1.out, "mega_mount_fn") != NULL,
              "igni lint --strict-hygiene: flags >220-line function with FUNCTION_TOO_LARGE");
        free(r1.out);

        char *av2[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_fn_ok, NULL };
        proc_out_t r2 = run_cmd(av2);
        CHECK(r2.rc == 0 && r2.out &&
              strstr(r2.out, "\"ok\":true") != NULL &&
              strstr(r2.out, "\"FUNCTION_TOO_LARGE\"") == NULL,
              "igni lint --strict-hygiene: honors /* ig-lint-ok: ... */ above function signature");
        free(r2.out);
    }

    /* 5d. Clean file passes --strict-hygiene --json with 0 errors and 0 warnings */
    write_str_file(tmp_clean,
        "#include <igni/short.h>\n"
        "static void clean_view(ig_ctx_t *ctx, const char *dyn, ig_sig_t sig, bool on) {\n"
        "    IG_TEXT(\"Static title\", &(ig_text_t){ .role = IG_TYPE_H2 });\n"
        "    IG_TEXT(\"Igni \" IGNI_VERSION_TAG, &(ig_text_t){ .role = IG_TYPE_SMALL });\n"
        "    IG_TEXT(on ? \"Online\" : \"Offline\", &(ig_text_t){ .role = IG_TYPE_SMALL });\n"
        "    IG_TEXT(dyn, &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true, .max_lines = 2 });\n"
        "    IG_TEXT_BIND(sig, &(ig_text_t){ .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS });\n"
        "    TEXT(dyn, .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS);\n"
        "    TEXT_BIND(sig, .role = IG_TYPE_BODY, .wrap = true);\n"
        "    IG_TEXT(dyn, &(ig_text_t){ .role = IG_TYPE_SMALL }); /* ig-lint-ok: bounded numeric */\n"
        "}\n");
    {
        char *av[] = { (char *)igni_bin, "lint", "--strict-hygiene", "--json", tmp_clean, NULL };
        proc_out_t r = run_cmd(av);
        CHECK(r.rc == 0 && r.out &&
              strstr(r.out, "\"ok\":true") != NULL &&
              strstr(r.out, "\"errors\":0") != NULL &&
              strstr(r.out, "\"warnings\":0") != NULL &&
              strstr(r.out, "\"findings\":[]") != NULL,
              "igni lint --strict-hygiene --json: clean file passes with 0 findings");
        if (r.rc != 0 && r.out) fprintf(stderr, "clean lint out:\n%s\n", r.out);
        free(r.out);
    }

    unlink(tmp_bad_dyn);
    unlink(tmp_big_file);
    unlink(tmp_big_ok);
    unlink(tmp_big_fn);
    unlink(tmp_fn_ok);
    unlink(tmp_clean);
}

/* ==================== 6. Layout-Time needs_prewrap & Binary-Search Hover URL ==================== */

typedef struct {
    uint32_t measure_calls;
    uint32_t adv_calls;
} counting_meas_t;

static float counting_adv_px(const char *s, size_t len, float font_px, bool mono, void *ud) {
    counting_meas_t *cm = (counting_meas_t *)ud;
    if (cm) cm->adv_calls++;
    return test_adv_px(s, len, font_px, mono, NULL);
}

static ig_vec2_t counting_measure_w(const char *s, size_t len, float font_px,
                                    bool mono, uint8_t weight, bool wrap, float max_w, void *ud) {
    counting_meas_t *cm = (counting_meas_t *)ud;
    if (cm) cm->measure_calls++;
    return test_measure_w(s, len, font_px, mono, weight, wrap, max_w, NULL);
}

static void test_prewrap_layout_cache_and_hover_url_bsearch(void) {
    /* Part A: Normal wrapped paragraphs do 0 text measurement work during scroll frames,
     * while hostile unbroken tokens and overflowing .max_lines still pre-wrap identically. */
    {
        counting_meas_t cm = { 0u, 0u };
        ig_ctx_t *ctx = ig_ctx_create();
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud              = &cm;
        vt.measure_text_w  = counting_measure_w;
        vt.measure_advance = counting_adv_px;
        ig_ctx_set_backend(ctx, &vt);
        ig_theme_set_base_font(ctx, 14.0f);

        ig_win_t win = ig_win_create(ctx, "PrewrapScroll", 360.0f, 240.0f, 1.0f);
        ig_node_t scroller = IG_NODE_NULL, para = IG_NODE_NULL, fits_ml = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            scroller = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                            .scroll_y = true, .gap = ig_rem(0.5f), .pad = ig_pad_rem(0.5f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            });
            IG_INTO(scroller) {
                para = IG_TEXT("Normal wrapped paragraphs have spaces between every word and should never "
                               "re-run ig_text_next_line during scroll frames.",
                               &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                fits_ml = IG_TEXT("Short summary fits cleanly.",
                                  &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                .wrap = true, .max_lines = 2u });
                /* Spacer so scroller actually scrolls */
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(40.0f) } }) {}
            }
        }

        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);

        uint64_t lp_before = ig_layout_pass_count(ctx);
        cm.measure_calls = 0u;
        cm.adv_calls     = 0u;

        /* Scroll 5 frames: zero layout passes AND zero text-measurement calls! */
        for (int i = 0; i < 5; i++) {
            bool moved = ig_scroll_by(ctx, scroller, 0.0f, 12.0f);
            CHECK(moved, "prewrap-cache: scroller consumes scroll delta");
            (void)ig_layout_solve(ctx, win);
            ig_render_plan_compile(ctx, win, &plan, true);
        }
        uint64_t lp_after = ig_layout_pass_count(ctx);
        const ig_render_cmd_t *pc = find_text_cmd(&plan, para);
        const ig_render_cmd_t *fc = find_text_cmd(&plan, fits_ml);
        CHECK(lp_after == lp_before,
              "prewrap-cache: scrolling wrapped paragraphs triggers 0 layout passes");
        CHECK(cm.measure_calls == 0u && cm.adv_calls == 0u,
              "prewrap-cache: normal wrapped & non-overflowing max_lines nodes do 0 measurer calls on scroll frames");
        CHECK(pc != NULL && pc->wrap && fc != NULL && fc->wrap,
              "prewrap-cache: non-prewrapped nodes preserve tc->wrap == true");

        /* Dynamic resize narrow enough to trigger break-word on "ig_text_next_line", then wide again */
        ig_win_resize(ctx, win, 110.0f, 240.0f, 1.0f);
        ig_layout_solve(ctx, win);
        ig_render_plan_compile(ctx, win, &plan, true);
        const ig_render_cmd_t *pc_narrow = find_text_cmd(&plan, para);
        CHECK(pc_narrow != NULL && !pc_narrow->wrap,
              "prewrap-cache: narrowing window flips needs_prewrap=true for long token break-word");

        ig_win_resize(ctx, win, 360.0f, 240.0f, 1.0f);
        ig_layout_solve(ctx, win);
        cm.measure_calls = 0u;
        cm.adv_calls     = 0u;
        ig_render_plan_compile(ctx, win, &plan, true);
        const ig_render_cmd_t *pc_wide = find_text_cmd(&plan, para);
        CHECK(pc_wide != NULL && pc_wide->wrap && cm.measure_calls == 0u,
              "prewrap-cache: widening window back clears needs_prewrap and restores 0 measurer calls");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* Part B: Hostile token & overflowing .max_lines remain pre-wrapped identically */
    {
        ig_ctx_t *ctx = make_ctx();
        ig_win_t win = ig_win_create(ctx, "PrewrapHostile", 200.0f, 300.0f, 1.0f);
        ig_node_t hostile = IG_NODE_NULL, clamped = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_px(160.0f), .gap = ig_rem(0.5f) }, /* ig-lint-ok: exact 160px fixture */
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            }) {
                hostile = IG_TEXT("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                                  &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                clamped = IG_TEXT("One two three four five six seven eight nine ten eleven twelve thirteen",
                                  &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                                .wrap = true, .max_lines = 2u });
            }
        }
        ig_layout_solve(ctx, win);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        const ig_render_cmd_t *hc = find_text_cmd(&plan, hostile);
        const ig_render_cmd_t *cc = find_text_cmd(&plan, clamped);
        CHECK(hc != NULL && !hc->wrap && memchr(plan.text_arena + hc->text_offset, '\n', hc->text_len) != NULL,
              "prewrap-cache: hostile unbroken token sets needs_prewrap=true and emits pre-broken lines");
        CHECK(cc != NULL && !cc->wrap && cc->text_len >= 3u &&
              memcmp(plan.text_arena + cc->text_offset + cc->text_len - 3u, "...", 3u) == 0,
              "prewrap-cache: overflowing max_lines sets needs_prewrap=true and emits ellipsis");
        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* Part C: Hover URL preview pill uses binary-search prefix fitter (O(log N) measurer calls) */
    {
        counting_meas_t cm = { 0u, 0u };
        ig_ctx_t *ctx = ig_ctx_create();
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud              = &cm;
        vt.measure_text_w  = counting_measure_w;
        vt.measure_advance = counting_adv_px;
        ig_ctx_set_backend(ctx, &vt);
        ig_theme_set_base_font(ctx, 14.0f);

        ig_win_t win = ig_win_create(ctx, "HoverUrlBsearch", 320.0f, 200.0f, 1.0f);
        const char *long_url =
            "https://stonebreak.dev/docs/v0.4.0/architecture/retained-scene-graph/"
            "caf\xC3\xA9-unicode-segment/very-long-hover-preview-url-path-component-"
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        ig_node_t lnk = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f), .pad = ig_pad_rem(1.0f) } }) {
                lnk = IG_BUTTON(&(ig_btn_t){ .label = "Docs", .href = long_url });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t lr = ig_node_rect(ctx, lnk);
        ig_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 100u);

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        cm.measure_calls = 0u;
        cm.adv_calls     = 0u;
        ig_render_plan_compile(ctx, win, &plan, true);

        /* Find the hover URL pill text command (emitted on win root) */
        const ig_render_cmd_t *pill = NULL;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_TEXT &&
                ig_node_eq(plan.cmds[i].node, ig_win_root(ctx, win))) {
                pill = &plan.cmds[i];
            }
        }
        uint32_t total_meas = cm.measure_calls + cm.adv_calls;
        CHECK(pill != NULL && pill->text_len >= 4u &&
              memcmp(plan.text_arena + pill->text_offset + pill->text_len - 3u, "...", 3u) == 0,
              "hover-url: long hovered href truncates cleanly with \"...\" suffix");
        CHECK(pill != NULL && is_valid_utf8_buf(plan.text_arena + pill->text_offset, pill->text_len),
              "hover-url: truncated UTF-8 href preserves valid UTF-8 boundaries");
        CHECK(total_meas <= 20u,
              "hover-url: binary-search prefix fitter completes in O(log N) measurer calls (<= 20 vs ~200 linear)");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }
}

int main(void) {
    test_break_word_wrapping();
    test_max_lines_clamp_and_tooltip();
    test_icon_button_visual_tooltip();
    test_stress_text_auditor();
    test_lint_hygiene_and_dynamic_text();
    test_prewrap_layout_cache_and_hover_url_bsearch();

    printf("test_text_stress_and_lint: %d/%d assertions passed (failures=%d)\n",
           g_pass, g_pass + g_fail, g_fail);
    return g_fail == 0 ? 0 : 1;
}
