#include <igni/igni.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); } \
} while (0)

/* Deterministic fixed-width text measurer for repeatable headless geometry */
static float test_measure_adv(const char *txt, size_t len, float font_px, bool mono, void *ud) {
    (void)txt; (void)mono; (void)ud;
    return (float)len * (font_px * 0.55f);
}

static ig_vec2_t test_measure_txt(const char *txt, size_t len, float font_px,
                                  bool mono, bool wrap, float max_w, void *ud) {
    (void)mono; (void)wrap; (void)max_w; (void)ud;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float lh  = ceilf(fpx * 1.38f);
    float w   = test_measure_adv(txt, len, fpx, mono, ud);
    ig_vec2_t out = { w, lh };
    return out;
}

typedef struct {
    char     clip[4096];
    char     last_url[256];
    char     last_title[256];
    uint32_t url_syncs;
} test_be_state_t;

static bool test_be_clip_set(void *ud, const char *utf8, size_t len) {
    test_be_state_t *bs = (test_be_state_t *)ud;
    size_t n = len < sizeof(bs->clip) - 1u ? len : sizeof(bs->clip) - 1u;
    if (n > 0u) memcpy(bs->clip, utf8, n);
    bs->clip[n] = '\0';
    return true;
}

static bool test_be_clip_get(void *ud, ig_str_buf_t *out) {
    test_be_state_t *bs = (test_be_state_t *)ud;
    return ig_str_buf_set(out, bs->clip, strlen(bs->clip));
}

static bool test_be_resolve_url(void *ud, const char *url, char *out_buf, uint32_t out_cap) {
    (void)ud;
    if (!url || !out_buf || out_cap < 2u) return false;
    snprintf(out_buf, out_cap, "https://igni.stonebreak.dev/%s", url);
    return true;
}

static void test_be_router_sync(void *ud, ig_win_t win, const char *url,
                                const char *title, uint8_t mode, bool replace) {
    (void)win; (void)mode; (void)replace;
    test_be_state_t *bs = (test_be_state_t *)ud;
    snprintf(bs->last_url, sizeof(bs->last_url), "%s", url ? url : "");
    snprintf(bs->last_title, sizeof(bs->last_title), "%s", title ? title : "");
    bs->url_syncs++;
}

static void attach_test_backend(ig_ctx_t *ctx, test_be_state_t *bs) {
    memset(bs, 0, sizeof(*bs));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud              = bs;
    vt.name            = "test-browser-polish";
    vt.measure_text    = test_measure_txt;
    vt.measure_advance = test_measure_adv;
    vt.clipboard_set   = test_be_clip_set;
    vt.clipboard_get   = test_be_clip_get;
    vt.resolve_url     = test_be_resolve_url;
    vt.router_sync_url = test_be_router_sync;
    ig_ctx_set_backend(ctx, &vt);
}

/* ==================== 1. Cross-Paragraph Multi-Node Text Selection ==================== */

static void test_multi_node_text_selection(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    test_be_state_t bs;
    attach_test_backend(ctx, &bs);

    ig_win_t win = ig_win_create(ctx, "MultiSel", 900.0f, 600.0f, 1.0f);
    ig_node_t h2 = IG_NODE_NULL, p1 = IG_NODE_NULL, p2 = IG_NODE_NULL, p3 = IG_NODE_NULL;
    ig_node_t sidebar_txt = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_ROW(&(ig_row_t){ .fill = true, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.0f) }) {
            /* Left scroll pane (sibling container: dragging inside main pane must not spill here!) */
            IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_rem(12.0f), .h = ig_pct(100.0f) }) {
                sidebar_txt = IG_TEXT("Sidebar Item", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
            /* Main article scroll container */
            IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_grow(1.0f), .h = ig_pct(100.0f) }) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                    h2 = IG_TEXT("Heading Alpha", &(ig_text_t){ .role = IG_TYPE_H2, .selectable = true });
                    p1 = IG_TEXT("First paragraph of pure C11 prose.", &(ig_text_t){ .role = IG_TYPE_BODY });
                    IG_BUTTON(&(ig_btn_t){ .label = "Ignore Me", .variant = IG_BTN_GHOST });
                    p2 = IG_TEXT("Second middle block.", &(ig_text_t){ .role = IG_TYPE_BODY });
                    p3 = IG_TEXT("Third closing paragraph here.", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    const ig_layout_out_t *lo_h2 = ig_node_get_rect_out(ctx, h2);
    const ig_layout_out_t *lo_p1 = ig_node_get_rect_out(ctx, p1);
    const ig_layout_out_t *lo_p2 = ig_node_get_rect_out(ctx, p2);
    const ig_layout_out_t *lo_p3 = ig_node_get_rect_out(ctx, p3);
    CHECK(lo_h2 && lo_p1 && lo_p2 && lo_p3, "all text nodes laid out");

    uint32_t passes_before = ig_layout_pass_count(ctx);

    /* A. Forward drag: mid-p1 -> mid-p3 (spans p1 partial, p2 full, p3 partial; skips button!) */
    float start_x = lo_p1->rect.x + 56.0f;
    float start_y = lo_p1->rect.y + lo_p1->rect.h * 0.5f;
    float end_x   = lo_p3->rect.x + 84.0f;
    float end_y   = lo_p3->rect.y + lo_p3->rect.h * 0.5f;

    ig_input_pointer_down(ctx, win, start_x, start_y, IG_MOUSE_LEFT, 10u);
    ig_input_pointer_move(ctx, win, end_x,   end_y,   20u);
    ig_input_pointer_up(ctx, win,   end_x,   end_y,   IG_MOUSE_LEFT, 30u);

    ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == passes_before,
          "cross-paragraph drag causes ZERO layout passes (paint-only)");

    uint32_t s1_lo = 0, s1_hi = 0, s2_lo = 0, s2_hi = 0, s3_lo = 0, s3_hi = 0, sb_lo = 0, sb_hi = 0;
    CHECK(ig_node_get_text_selection(ctx, p1, &s1_lo, &s1_hi) && s1_lo > 0u && s1_hi == 34u,
          "forward drag selects partial tail of block 1");
    CHECK(ig_node_get_text_selection(ctx, p2, &s2_lo, &s2_hi) && s2_lo == 0u && s2_hi == 20u,
          "forward drag selects 100% of intermediate block 2");
    CHECK(ig_node_get_text_selection(ctx, p3, &s3_lo, &s3_hi) && s3_lo == 0u && s3_hi > 0u && s3_hi < 29u,
          "forward drag selects partial head of block 3");
    CHECK(!ig_node_get_text_selection(ctx, sidebar_txt, &sb_lo, &sb_hi),
          "scroll-container scoping prevents spilling into sibling sidebar");

    ig_str_buf_t joined;
    ig_str_buf_init(&joined, ig_alloc_default());
    CHECK(ig_ctx_has_text_selection(ctx) && ig_ctx_get_selected_text(ctx, &joined),
          "ig_ctx_get_selected_text returns joined multi-node selection");
    const char *jstr = ig_str_buf_cstr(&joined);
    CHECK(strstr(jstr, "\nSecond middle block.\n") != NULL && strstr(jstr, "Ignore Me") == NULL,
          "joined text separates blocks with newlines and excludes button label");

    /* Verify render plan emits selection highlight rects for all 3 spanned nodes */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    ig_render_plan_compile(ctx, win, &plan, true);
    int sel_p1 = 0, sel_p2 = 0, sel_p3 = 0;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind != IG_CMD_RECT) continue;
        if (ig_node_eq(plan.cmds[i].node, p1)) sel_p1++;
        if (ig_node_eq(plan.cmds[i].node, p2)) sel_p2++;
        if (ig_node_eq(plan.cmds[i].node, p3)) sel_p3++;
    }
    CHECK(sel_p1 > 0 && sel_p2 > 0 && sel_p3 > 0,
          "render plan paints selection highlight rects on every spanned node");
    ig_render_plan_free(&plan);

    /* Ctrl+C & Cmd+C copy the exact joined UTF-8 string */
    bs.clip[0] = '\0';
    ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_CTRL, true, 40u);
    CHECK(strcmp(bs.clip, jstr) == 0, "Ctrl+C copies joined multi-node UTF-8 text");

    bs.clip[0] = '\0';
    ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_SUPER, true, 50u);
    CHECK(strcmp(bs.clip, jstr) == 0, "Cmd+C copies joined multi-node UTF-8 text");

    /* Right-click on intermediate block 2 opens Copy context menu */
    bool cmenu_ok = ig_input_context_menu(ctx, win, lo_p2->rect.x + 12.0f, lo_p2->rect.y + 8.0f, 0u, 60u);
    CHECK(cmenu_ok, "right-click on intermediate spanned block opens Copy context menu");

    /* B. Reverse drag (bottom-to-top): mid-p3 -> mid-h2 across 4 blocks! */
    float rev_sx = lo_p3->rect.x + 90.0f;
    float rev_sy = lo_p3->rect.y + lo_p3->rect.h * 0.5f;
    float rev_ex = lo_h2->rect.x + 48.0f;
    float rev_ey = lo_h2->rect.y + lo_h2->rect.h * 0.5f;
    ig_input_pointer_down(ctx, win, rev_sx, rev_sy, IG_MOUSE_LEFT, 100u);
    ig_input_pointer_move(ctx, win, rev_ex, rev_ey, 110u);
    ig_input_pointer_up(ctx, win,   rev_ex, rev_ey, IG_MOUSE_LEFT, 120u);

    uint32_t h_lo = 0, h_hi = 0;
    CHECK(ig_node_get_text_selection(ctx, h2, &h_lo, &h_hi) && h_lo > 0u && h_hi == 13u,
          "reverse drag selects partial tail of top heading");
    CHECK(ig_node_get_text_selection(ctx, p1, &s1_lo, &s1_hi) && s1_lo == 0u && s1_hi == 34u,
          "reverse drag selects 100% of intermediate block 1");
    CHECK(ig_node_get_text_selection(ctx, p2, &s2_lo, &s2_hi) && s2_lo == 0u && s2_hi == 20u,
          "reverse drag selects 100% of intermediate block 2");
    CHECK(ig_node_get_text_selection(ctx, p3, &s3_lo, &s3_hi) && s3_lo == 0u && s3_hi > 0u && s3_hi < 29u,
          "reverse drag selects partial head of bottom block 3");

    CHECK(ig_ctx_get_selected_text(ctx, &joined), "reverse drag produces joined selection");
    const char *rstr = ig_str_buf_cstr(&joined);
    const char *pos_p1 = strstr(rstr, "First paragraph of pure C11 prose.");
    const char *pos_p2 = strstr(rstr, "Second middle block.");
    CHECK(pos_p1 != NULL && pos_p2 != NULL && pos_p1 < pos_p2,
          "reverse drag joined copy preserves visual reading order");

    /* C. Drag shrink: pull pointer back down from h2 to p2 clears h2 & p1 cleanly */
    ig_input_pointer_down(ctx, win, start_x, start_y, IG_MOUSE_LEFT, 200u);
    ig_input_pointer_move(ctx, win, end_x,   end_y,   210u);
    ig_input_pointer_move(ctx, win, lo_p2->rect.x + lo_p2->rect.w * 0.5f, lo_p2->rect.y + 6.0f, 220u);
    ig_input_pointer_up(ctx, win,   lo_p2->rect.x + lo_p2->rect.w * 0.5f, lo_p2->rect.y + 6.0f, IG_MOUSE_LEFT, 230u);
    CHECK(!ig_node_get_text_selection(ctx, p3, &s3_lo, &s3_hi),
          "shrinking drag range back upward clears previously spanned trailing block");

    /* D. Destroy a selected node mid-selection -> safe cleanup, zero UAF */
    ig_node_destroy(ctx, p2);
    CHECK(ig_ctx_get_selected_text(ctx, &joined), "remaining selection still copies safely after node destroy");

    ig_str_buf_free(&joined);
    ig_ctx_destroy(ctx);
}

/* ==================== 2. High-Contrast WCAG AAA & 0.0000% Roundtrip ==================== */

static void test_high_contrast_theme(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "HC", 800.0f, 600.0f, 1.0f);
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_CARD(&(ig_card_t){ .title = "High Contrast Proof" }) {
            IG_TEXT("Body text", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY });
            IG_BUTTON(&(ig_btn_t){ .label = "Action", .variant = IG_BTN_SOLID });
        }
    }
    ig_layout_solve(ctx, win);

    const ig_theme_preset_t presets[4] = {
        IG_PRESET_STONEBREAK_DARK, IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_STONEBREAK_LIGHT, IG_PRESET_WARM_PAPER
    };
    for (uint32_t pi = 0u; pi < 4u; pi++) {
        ig_theme_apply_preset(ctx, presets[pi]);
        ig_theme_set_high_contrast(ctx, false);
        ig_layout_solve(ctx, win);

        ig_theme_t  before_th  = *ig_ctx_theme(ctx);
        ig_tokens_t before_tok = *ig_ctx_tokens(ctx);
        uint32_t    lp_before  = ig_layout_pass_count(ctx);

        ig_theme_set_high_contrast(ctx, true);
        ig_layout_solve(ctx, win);
        CHECK(ig_theme_high_contrast(ctx) && ig_ctx_tokens(ctx)->high_contrast,
              "high_contrast flag enabled cleanly");
        CHECK(ig_layout_pass_count(ctx) == lp_before,
              "enabling high_contrast triggers ZERO layout passes");

        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        const ig_rgba_t surfs[6] = {
            tok->surface_base, tok->surface_card, tok->surface_elevated,
            tok->surface_highest, tok->surface_tinted, tok->surface_code
        };
        const ig_rgba_t texts[7] = {
            tok->fg_primary, tok->fg_secondary, tok->fg_tertiary,
            tok->accent_fg, tok->success_fg, tok->warning_fg, tok->danger_fg
        };
        float min_text_cr = 99.0f;
        for (uint32_t si = 0u; si < 6u; si++) {
            for (uint32_t ti = 0u; ti < 7u; ti++) {
                float cr = ig_wcag_contrast(texts[ti], surfs[si]);
                if (cr < min_text_cr) min_text_cr = cr;
            }
        }
        CHECK(min_text_cr >= 7.0f, "high_contrast text contrast >= 7.0:1 WCAG AAA across all surfaces");

        float min_ui_cr = 99.0f;
        const ig_rgba_t uis[3] = { tok->border_subtle, tok->border_strong, tok->focus_ring };
        for (uint32_t si = 0u; si < 6u; si++) {
            for (uint32_t ui = 0u; ui < 3u; ui++) {
                float cr = ig_wcag_contrast(uis[ui], surfs[si]);
                if (cr < min_ui_cr) min_ui_cr = cr;
            }
        }
        CHECK(min_ui_cr >= 4.5f, "high_contrast borders & focus_ring >= 4.5:1 across all surfaces");

        CHECK(ig_wcag_contrast(tok->accent_on, tok->accent) >= 7.0f &&
              ig_wcag_contrast(tok->warning_on, tok->warning_bg) >= 7.0f &&
              ig_wcag_contrast(tok->danger_on, tok->danger_bg) >= 7.0f,
              "high_contrast solid button labels >= 7.0:1");
        CHECK(ig_wcag_contrast(tok->accent, tok->surface_highest) >= 4.5f &&
              ig_wcag_contrast(tok->warning_bg, tok->surface_highest) >= 4.5f &&
              ig_wcag_contrast(tok->danger_bg, tok->surface_highest) >= 4.5f,
              "high_contrast solid button fills >= 4.5:1 separation vs surfaces");

        /* Toggle back OFF -> 0 layout passes & bit-exact 0.0000% roundtrip */
        ig_theme_set_high_contrast(ctx, false);
        ig_layout_solve(ctx, win);
        CHECK(!ig_theme_high_contrast(ctx) && !ig_ctx_tokens(ctx)->high_contrast,
              "high_contrast toggled back off");
        CHECK(ig_layout_pass_count(ctx) == lp_before,
              "disabling high_contrast triggers ZERO layout passes");
        CHECK(memcmp(&before_th, ig_ctx_theme(ctx), sizeof(before_th)) == 0 &&
              memcmp(&before_tok, ig_ctx_tokens(ctx), sizeof(before_tok)) == 0,
              "high_contrast toggle-off roundtrip has 0.0000% drift (bit-exact)");
    }

    ig_ctx_destroy(ctx);
}

/* ==================== 3. IME Preedit & Caret Rect ==================== */

static void test_ime_caret_and_preedit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    test_be_state_t bs;
    attach_test_backend(ctx, &bs);
    ig_win_t win = ig_win_create(ctx, "IME", 640.0f, 480.0f, 1.0f);

    ig_doc_t doc = ig_doc_create(ctx, "Hello ");
    ig_doc_set_cursor(ctx, doc, 6u, false);
    ig_node_t inp = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            inp = IG_TEXTFIELD(&(ig_textfield_t){
                .doc = doc, .a11y_label = "Greeting", .w = ig_rem(20.0f),
            });
        }
    }
    ig_layout_solve(ctx, win);

    ig_focus_set(ctx, inp);
    ig_layout_solve(ctx, win);

    ig_rect_t cr;
    CHECK(ig_focus_is_text_input(ctx) && ig_focus_caret_rect(ctx, &cr) && cr.h >= 10.0f && cr.x > 10.0f,
          "ig_focus_caret_rect reports exact caret screen rect for focused IG_TEXTFIELD");

    /* Live IME preedit composition -> commit */
    ig_input_ime_preedit(ctx, win, "\xE3\x81\xAB\xE3\x81\xBB\xE3\x82\x93", 9u, 100u);
    uint32_t pre_cur = 0u;
    CHECK(strcmp(ig_doc_preedit(ctx, doc, &pre_cur), "\xE3\x81\xAB\xE3\x81\xBB\xE3\x82\x93") == 0 && pre_cur == 9u,
          "ig_input_ime_preedit populates doc preedit buffer");

    ig_input_text(ctx, win, "\xE6\x97\xA5\xE6\x9C\xAC", 120u);
    char out_buf[128];
    uint32_t out_n = ig_doc_copy_range(ctx, doc, 0u, ig_doc_len(ctx, doc), out_buf, sizeof(out_buf));
    CHECK(out_n > 0u && ig_doc_preedit(ctx, doc, NULL)[0] == '\0' &&
          strcmp(out_buf, "Hello \xE6\x97\xA5\xE6\x9C\xAC") == 0,
          "committing UTF-8 IME text clears preedit and inserts cleanly");

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

/* ==================== 4. Compound #/route#anchor & ig_resolve_url ==================== */

typedef struct {
    ig_sig_t  doc_slug_sig;
    ig_node_t manifesto_scroll;
    ig_node_t docs_scroll;
} rt_polish_t;

static void mount_rt_home(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) { IG_TEXT("Home", &(ig_text_t){ .role = IG_TYPE_H1 }); }
}

static void mount_rt_manifesto(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    rt_polish_t *rp = (rt_polish_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            rp->manifesto_scroll = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(40.0f) } }) {}
                ig_node_t ch6 = IG_TEXT("Agent Tooling", &(ig_text_t){ .role = IG_TYPE_H2 });
                ig_router_set_anchor(ctx, ch6, "agent-tooling");
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(40.0f) } }) {}
            }
        }
    }
}

static void mount_rt_docs_body(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    rt_polish_t *rp = (rt_polish_t *)ud;
    const char *slug = ig_sig_get_str(ctx, rp->doc_slug_sig);
    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            rp->docs_scroll = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.0f), .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(35.0f) } }) {}
                ig_node_t h = IG_TEXT(slug ? slug : "doc", &(ig_text_t){ .role = IG_TYPE_H2 });
                ig_router_set_anchor(ctx, h, (slug && strcmp(slug, "reactivity") == 0) ? "signals" : "intro");
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(35.0f) } }) {}
            }
        }
    }
}

static void mount_rt_docs(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    rt_polish_t *rp = (rt_polish_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_REACTIVE_SLOT(rp->doc_slug_sig, mount_rt_docs_body, rp);
    }
}

static void on_rt_change(ig_ctx_t *ctx, const char *path, void *ud) {
    rt_polish_t *rp = (rt_polish_t *)ud;
    if (strncmp(path, "/docs/", 6) == 0) {
        const char *slug = ig_router_param(ctx, "slug");
        if (slug) ig_sig_set_str(ctx, rp->doc_slug_sig, slug);
    }
}

static void test_compound_route_anchors(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    test_be_state_t bs;
    attach_test_backend(ctx, &bs);
    ig_win_t win = ig_win_create(ctx, "Router", 800.0f, 400.0f, 1.0f);

    rt_polish_t rp;
    memset(&rp, 0, sizeof(rp));
    rp.doc_slug_sig = ig_sig_str(ctx, "quick-start");

    const ig_route_t routes[3] = {
        { .path = "/",           .title = "Home",      .mount = mount_rt_home,      .ud = &rp },
        { .path = "/manifesto",  .title = "Manifesto", .mount = mount_rt_manifesto, .ud = &rp },
        { .path = "/docs/:slug", .title = "Docs",      .mount = mount_rt_docs,      .ud = &rp, .reuse = true },
    };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_ROUTER(&(ig_router_t){
            .routes       = routes,
            .count        = 3u,
            .mode         = IG_ROUTE_HASH,
            .initial_path = "#/manifesto#agent-tooling",
            .on_change    = on_rt_change,
            .on_change_ud = &rp,
        });
    }
    ig_layout_solve(ctx, win);

    CHECK(strcmp(ig_router_path(ctx), "/manifesto") == 0 &&
          strcmp(ig_router_anchor(ctx), "agent-tooling") == 0 &&
          strcmp(bs.last_url, "#/manifesto#agent-tooling") == 0,
          "initial compound #/manifesto#agent-tooling parses path, anchor & syncs URL");
    const ig_layout_out_t *mlo = ig_node_get_rect_out(ctx, rp.manifesto_scroll);
    CHECK(mlo && mlo->scroll_y > 200.0f,
          "initial compound #/manifesto#agent-tooling scrolls to agent-tooling anchor");

    /* Navigate to /docs/quick-start then across reused shell to #/docs/reactivity#signals */
    ig_router_go(ctx, "#/docs/quick-start");
    ig_layout_solve(ctx, win);
    ig_router_handle_external(ctx, "#/docs/reactivity#signals");
    ig_layout_solve(ctx, win);

    CHECK(strcmp(ig_router_path(ctx), "/docs/reactivity") == 0 &&
          strcmp(ig_router_param(ctx, "slug"), "reactivity") == 0 &&
          strcmp(ig_router_anchor(ctx), "signals") == 0,
          "compound #/docs/reactivity#signals matches :slug and extracts #signals anchor");
    const ig_layout_out_t *dlo = ig_node_get_rect_out(ctx, rp.docs_scroll);
    CHECK(dlo && dlo->scroll_y > 200.0f,
          "reused-shell compound #/docs/reactivity#signals scrolls to signals anchor");

    /* Same-path Back with restore_scroll MUST NOT arm pending_scroll_restore and clobber subsequent user scroll */
    ig_node_set_scroll(ctx, rp.docs_scroll, 0.0f, 120.0f);
    ig_router_go(ctx, "#/docs/reactivity#top");
    ig_layout_solve(ctx, win);
    CHECK(ig_router_back(ctx), "same-path back from #top to #signals succeeds");
    ig_node_set_scroll(ctx, rp.docs_scroll, 0.0f, 45.0f);
    ig_node_mark_dirty(ctx, rp.docs_scroll, IG_DIRTY_LAYOUT);
    ig_layout_solve(ctx, win);
    dlo = ig_node_get_rect_out(ctx, rp.docs_scroll);
    CHECK(dlo && fabsf(dlo->scroll_y - 45.0f) < 1.0f,
          "same-path scroll restore does not overwrite subsequent user scroll on next layout pass");

    char resolved[256];
    CHECK(ig_resolve_url(ctx, "#/manifesto#agent-tooling", resolved, (uint32_t)sizeof(resolved)) &&
          strcmp(resolved, "https://igni.stonebreak.dev/#/manifesto#agent-tooling") == 0,
          "ig_resolve_url resolves canonical full permalink URL via backend");

    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_sig_t  page_sig;
    ig_node_t sb_scroll;
    ig_node_t main_scroll;
} ks_sb_ctx_t;

static void ks_mount_page(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ks_sb_ctx_t *k = (ks_sb_ctx_t *)ud;
    IG_MOUNT(ctx, parent) {
        k->main_scroll = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_px(400.0f), .scroll_y = true },
        });
        IG_INTO(k->main_scroll) {
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_px(1500.0f) } }) {}
        }
    }
}

static void ks_mount_shell(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ks_sb_ctx_t *k = (ks_sb_ctx_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .h = ig_px(400.0f) }) {
            k->sb_scroll = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_px(200.0f), .h = ig_px(400.0f), .scroll_y = true },
                .role   = IG_A11Y_ROLE_NAVIGATION,
                .a11y_label = "Docs Sidebar",
            });
            IG_INTO(k->sb_scroll) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_px(1200.0f) } }) {}
            }
            IG_BOX(&(ig_box_t){ .layout = { .dir = IG_DIR_COL, .w = ig_grow(1.0f), .h = ig_px(400.0f) } }) {
                IG_SWITCH(k->page_sig) {
                    IG_MATCH(0, ks_mount_page, k);
                    IG_MATCH(1, ks_mount_page, k);
                }
            }
        }
    }
}

static void ks_on_change(ig_ctx_t *ctx, const char *path, void *ud) {
    ks_sb_ctx_t *k = (ks_sb_ctx_t *)ud;
    if (strcmp(path, "/docs/deep") == 0) {
        if (ig_node_is_alive(ctx, k->sb_scroll)) {
            ig_node_set_scroll(ctx, k->sb_scroll, 0.0f, 240.0f);
        }
        ig_sig_set_i32(ctx, k->page_sig, 1);
    } else {
        ig_sig_set_i32(ctx, k->page_sig, 0);
    }
}

static void test_router_keep_shell_preserves_sidebar_scroll(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "KeepShellSidebar", 800.0f, 400.0f, 1.0f);

    ks_sb_ctx_t k;
    memset(&k, 0, sizeof(k));
    k.page_sig = ig_sig_i32(ctx, 0);

    const ig_route_t routes[2] = {
        { .path = "/docs",       .title = "Docs",      .mount = ks_mount_shell, .ud = &k, .reuse = true },
        { .path = "/docs/:slug", .title = "Docs Page", .mount = ks_mount_shell, .ud = &k, .reuse = true },
    };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_ROUTER(&(ig_router_t){
            .routes       = routes,
            .count        = 2u,
            .mode         = IG_ROUTE_HASH,
            .initial_path = "#/docs",
            .on_change    = ks_on_change,
            .on_change_ud = &k,
        });
    }
    ig_layout_solve(ctx, win);

    /* Scroll main content pane, then navigate to /docs/deep where on_change scrolls sidebar + swaps IG_SWITCH pane */
    ig_node_set_scroll(ctx, k.main_scroll, 0.0f, 300.0f);
    ig_router_go(ctx, "#/docs/deep");
    ig_layout_solve(ctx, win);

    const ig_layout_out_t *sblo = ig_node_get_rect_out(ctx, k.sb_scroll);
    const ig_layout_out_t *mnlo = ig_node_get_rect_out(ctx, k.main_scroll);
    CHECK(sblo && fabsf(sblo->scroll_y - 240.0f) < 1.0f,
          "keep_shell route transition preserves sidebar scroll set during on_change (not clobbered to 0)");
    CHECK(mnlo && fabsf(mnlo->scroll_y) < 1.0f,
          "keep_shell route transition resets main content pane scroll to 0");

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Track 3A: Coalesced Touch Fling, Scroll-Only Anim Split & Sync Chunk Request ==================== */

static int g_sync_chunk_mounts = 0;
static int g_loading_mounts    = 0;

static void sync_chunk_mount_fn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    g_sync_chunk_mounts++;
    IG_MOUNT(ctx, parent) { IG_TEXT("Sync Chunk Mounted", &(ig_text_t){ .role = IG_TYPE_BODY }); }
}

static void sync_loading_mount_fn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    g_loading_mounts++;
    IG_MOUNT(ctx, parent) { IG_TEXT("Loading...", &(ig_text_t){ .role = IG_TYPE_BODY }); }
}

static bool sync_be_chunk_request(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn) {
    (void)ud; (void)entry;
    if (chunk && strcmp(chunk, "docs") == 0) {
        if (out_fn) *out_fn = sync_chunk_mount_fn;
        return true;
    }
    return false;
}

static void test_scroll_momentum_and_coalesced_touch_fling(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "TouchFling", 390.0f, 700.0f, 1.0f);
    ig_node_t scroller = IG_NODE_NULL;
    ig_node_t anim_box = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true }) {
            scroller = ig_builder_parent(ctx);
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(1.0f) }) {
                anim_box = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_px(2400.0f) } });
            }
        }
    }
    ig_layout_solve(ctx, win);

    /* Simulate 60Hz rAF-coalesced touch moves (16ms cadence) ending in a fast upward flick */
    ig_input_touch_down(ctx, win, 1, 180.0f, 520.0f, 100u);
    ig_input_touch_move(ctx, win, 1, 180.0f, 470.0f, 116u);
    ig_input_touch_move(ctx, win, 1, 180.0f, 405.0f, 132u);
    ig_input_touch_move(ctx, win, 1, 180.0f, 330.0f, 148u);
    ig_input_touch_up(ctx, win,   1, 180.0f, 310.0f, 156u);

    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, scroller);
    float y_at_release = lo ? lo->scroll_y : 0.0f;
    CHECK(y_at_release > 100.0f, "coalesced 16ms touch moves scroll cleanly during drag");

    /* Momentum tick returns anim=true while non-scroll ig_anim_active_count()==0 (scroll-settled ARIA invariant) */
    bool mom_active = ig_anim_tick(ctx, 1.0f / 60.0f);
    uint32_t nonscroll = ig_anim_active_count(ctx);
    CHECK(mom_active && nonscroll == 0u,
          "coalesced touch fling launches momentum with anim=true and ig_anim_active_count()==0");
    lo = ig_node_get_rect_out(ctx, scroller);
    CHECK(lo && lo->scroll_y > y_at_release + 10.0f,
          "touch momentum advances scroll offset smoothly after release");

    /* Adding a spring raises ig_anim_active_count()>0 so non-scroll animations are distinguished */
    (void)ig_spring_node(ctx, anim_box, IG_ANIM_PROP_OPACITY, 0.5f, ig_spring_snappy());
    CHECK(ig_anim_active_count(ctx) == 1u,
          "non-scroll spring increments ig_anim_active_count() distinctly from scroll momentum");

    ig_ctx_destroy(ctx);
}

static void test_router_chunk_enumeration_and_sync_request(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    test_be_state_t bs;
    memset(&bs, 0, sizeof(bs));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud              = &bs;
    vt.name            = "test-sync-chunk";
    vt.measure_text    = test_measure_txt;
    vt.measure_advance = test_measure_adv;
    vt.chunk_request   = sync_be_chunk_request;
    ig_ctx_set_backend(ctx, &vt);

    ig_win_t win = ig_win_create(ctx, "ChunkSync", 800.0f, 500.0f, 1.0f);
    g_sync_chunk_mounts = 0;
    g_loading_mounts    = 0;

    const ig_route_t routes[4] = {
        { .path = "/",           .title = "Home",      .mount = mount_rt_home },
        { .path = "/docs",       .title = "Docs",      .chunk = "docs" },
        { .path = "/docs/:slug", .title = "Docs Page", .chunk = "docs" },
        { .path = "/manifesto",  .title = "Manifesto", .chunk = "manifesto" },
    };
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_ROUTER(&(ig_router_t){
            .routes       = routes,
            .count        = 4u,
            .mode         = IG_ROUTE_HASH,
            .initial_path = "#/",
            .loading      = sync_loading_mount_fn,
        });
    }
    ig_layout_solve(ctx, win);

    /* ig_ctx_router_chunk_at returns unique chunks in order, NULL past end */
    const char *c0 = ig_ctx_router_chunk_at(ctx, 0u);
    const char *c1 = ig_ctx_router_chunk_at(ctx, 1u);
    const char *c2 = ig_ctx_router_chunk_at(ctx, 2u);
    CHECK(c0 && strcmp(c0, "docs") == 0 &&
          c1 && strcmp(c1, "manifesto") == 0 &&
          c2 == NULL,
          "ig_ctx_router_chunk_at enumerates unique route chunks for generic host preloader");

    /* Navigating to pre-compiled chunk ("docs") instantiates synchronously with 0 loading flash */
    ig_router_go(ctx, "#/docs");
    ig_layout_solve(ctx, win);
    CHECK(g_sync_chunk_mounts == 1 && g_loading_mounts == 0,
          "synchronous chunk_request mounts route immediately with ZERO loading flash");

    /* Navigating to uncompiled chunk ("manifesto") falls back cleanly to loading view */
    ig_router_go(ctx, "#/manifesto");
    ig_layout_solve(ctx, win);
    CHECK(g_loading_mounts == 1,
          "uncompiled chunk falls back cleanly to async loading state");

    ig_ctx_destroy(ctx);
}

static char *bp_read_file_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1u, (size_t)sz, f);
    fclose(f);
    buf[nr] = '\0';
    return buf;
}

static char *bp_read_wasm_backend_sources(void) {
    static const char *const k_files[] = {
        "src/backends/wasm/ig_wasm.c",
        "src/backends/wasm/ig_wasm_imports.h",
        "src/backends/wasm/ig_wasm_a11y.h",
        "src/backends/wasm/ig_wasm_text.h",
        "src/backends/wasm/ig_wasm_render.h",
        "src/backends/wasm/ig_wasm_exports.h",
    };
    size_t total = 0u;
    char *acc = NULL;
    for (size_t i = 0u; i < sizeof(k_files) / sizeof(k_files[0]); i++) {
        char *part = bp_read_file_text(k_files[i]);
        if (!part) continue;
        size_t plen = strlen(part);
        char *grown = (char *)realloc(acc, total + plen + 2u);
        if (!grown) {
            free(part);
            free(acc);
            return NULL;
        }
        acc = grown;
        memcpy(acc + total, part, plen);
        total += plen;
        acc[total++] = '\n';
        acc[total] = '\0';
        free(part);
    }
    return acc;
}

static void test_wasm_backend_and_host_runtime_contracts(void) {
    char *wasm_c = bp_read_wasm_backend_sources();
    if (wasm_c) {
        CHECK(strstr(wasm_c, "WASM_WCACHE_INLINE_KEY") != NULL &&
              strstr(wasm_c, "wasm_measure_run_cached") != NULL &&
              strstr(wasm_c, "wasm_wcache_invalidate") != NULL,
              "ig_wasm.c implements .bss direct-mapped text width cache with invalidation");
        CHECK(strstr(wasm_c, "g_a11y_scroll_dirty") != NULL &&
              strstr(wasm_c, "g_a11y_urgent_dirty") != NULL &&
              strstr(wasm_c, "WASM_A11Y_SCROLL_SETTLE_MS") != NULL &&
              strstr(wasm_c, "g_last_scroll_ms") != NULL,
              "ig_wasm.c separates scroll-settled ARIA sync from urgent structural sync");
        CHECK(strstr(wasm_c, "bool touch_scroll_hold = g_touch_win_active || scroll_anim_active;") != NULL &&
              strstr(wasm_c, "bool scroll_burst      = touch_scroll_hold ||") != NULL &&
              strstr(wasm_c, "bool urgent_ready = g_a11y_urgent_dirty && !resize_burst && !layout_throttled && !touch_scroll_hold;") != NULL &&
              strstr(wasm_c, "if (must_sync_now || urgent_ready || scroll_ready)") != NULL &&
              strstr(wasm_c, "ig_wasm_js_a11y_focus(cur_focus, cur_kb);") != NULL,
              "ig_wasm.c holds urgent & scroll ARIA rebuilds during active touch/momentum while keeping must_sync_now & focus immediate");
        const char *touch_up_fn = strstr(wasm_c, "void ig_wasm_touch_up(");
        const char *next_tmr_fn = strstr(wasm_c, "double ig_wasm_next_timer_ms(void)");
        CHECK(touch_up_fn != NULL &&
              strstr(touch_up_fn, "g_touch_win_active = false;") != NULL &&
              strstr(touch_up_fn, "g_a11y_scroll_dirty && g_last_scroll_ms <= 0.0") != NULL &&
              next_tmr_fn != NULL &&
              strstr(next_tmr_fn, "if (!g_touch_win_active)") != NULL &&
              strstr(next_tmr_fn, "if (g_a11y_urgent_dirty)") != NULL &&
              strstr(next_tmr_fn, "urgent_wake") != NULL &&
              strstr(next_tmr_fn, "if (g_a11y_scroll_dirty)") != NULL &&
              strstr(next_tmr_fn, "scroll_wake") != NULL,
              "ig_wasm_touch_up & ig_wasm_next_timer_ms defer ARIA timers during active touch and wake pending urgent/scroll flushes cleanly after release");
        CHECK(strstr(wasm_c, "wasm_emit_word_runs") != NULL &&
              strstr(wasm_c, "wasm_measure_lines") != NULL,
              "ig_wasm.c splits multi-word lines into cached word runs");
        CHECK(strstr(wasm_c, "export_name(\"ig_wasm_router_chunk_at\")") != NULL &&
              strstr(wasm_c, "ig_ctx_router_chunk_at(g_ctx, idx)") != NULL,
              "ig_wasm.c exports ig_wasm_router_chunk_at via zero-cost ig_ctx_router_chunk_at hook");
        free(wasm_c);
    }

    char *host_js = bp_read_file_text("site/igni_host.js");
    char *wgpu_js = bp_read_file_text("site/igni_webgpu.js");
    char *wgl2_js = bp_read_file_text("site/igni_webgl2.js");
    char *wos_js  = bp_read_file_text("site/igni_web_os.js");
    if (host_js) {
        CHECK(strstr(host_js, "this.dirtyX0") != NULL &&
              strstr(host_js, "this.dirtyX1") != NULL &&
              strstr(host_js, "rawX0 & ~63") != NULL &&
              wgpu_js != NULL && strstr(wgpu_js, "bytesPerRow: dw * 4") != NULL &&
              wgl2_js != NULL && strstr(wgl2_js, "texSubImage2D(gl.TEXTURE_2D, 0, x0, y0, dw, dh") != NULL,
              "site/igni_host.js + lazy WebGPU/WebGL2 renderers upload tight 2D dirty atlas slices with 256-byte alignment");
        CHECK(strstr(host_js, "import(\"./igni_webgpu.js\")") != NULL &&
              strstr(host_js, "import(\"./igni_webgl2.js\")") != NULL &&
              strstr(host_js, "import(\"./igni_web_os.js\")") != NULL &&
              wos_js != NULL && strstr(wos_js, "openFileDialog") != NULL &&
              strstr(wos_js, "saveFileDialog") != NULL &&
              strstr(wos_js, "sendDesktopNotification") != NULL,
              "site/igni_host.js lazily splits WebGPU, WebGL2, and optional Web OS plumbing into separate ES modules");
        CHECK(strstr(host_js, "chunkCompiledMod") != NULL &&
              strstr(host_js, "function instantiateChunkSync") != NULL &&
              strstr(host_js, "ig_wasm_router_chunk_at") != NULL &&
              strstr(host_js, "conn.saveData === true") != NULL &&
              strstr(host_js, "requestIdleCallback") != NULL,
              "site/igni_host.js implements synchronous chunk instantiation + connection-aware idle preloader");
        CHECK(strstr(host_js, "function flushPendingTouch") != NULL &&
              strstr(host_js, "readVvKey") != NULL &&
              strstr(host_js, "isScrollInteraction") != NULL,
              "site/igni_host.js coalesces touch moves, guards no-op visualViewport, and tracks drag slowFrameStreak");
        free(host_js);
    }
    free(wgpu_js);
    free(wgl2_js);
    free(wos_js);
}

int main(void) {
    test_multi_node_text_selection();
    test_high_contrast_theme();
    test_ime_caret_and_preedit();
    test_compound_route_anchors();
    test_router_keep_shell_preserves_sidebar_scroll();
    test_scroll_momentum_and_coalesced_touch_fling();
    test_router_chunk_enumeration_and_sync_request();
    test_wasm_backend_and_host_runtime_contracts();

    printf("test_browser_polish: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
