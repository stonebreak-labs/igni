#include <igni/igni.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond) do { \
    if (cond) { g_pass++; } \
    else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static bool rgba_near(ig_rgba_t a, ig_rgba_t b, float eps) {
    return fabsf(a.r - b.r) <= eps && fabsf(a.g - b.g) <= eps &&
           fabsf(a.b - b.b) <= eps && fabsf(a.a - b.a) <= eps;
}

typedef struct {
    uint32_t total_amber;
    uint32_t total_cyan;
    uint32_t amber_for_node;
    uint32_t cyan_for_node;
    ig_rect_t last_cyan_rect;
    ig_rect_t last_amber_rect;
} hl_counts_t;

static hl_counts_t count_find_highlights(const ig_ctx_t *ctx, const ig_render_plan_t *plan,
                                         ig_node_t filter_node) {
    hl_counts_t out;
    memset(&out, 0, sizeof(out));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_rgba_t want_amber_bg  = ig_rgba_a(tok->warning_bg, tok->is_dark ? 0.34f : 0.28f);
    ig_rgba_t want_amber_ovl = ig_rgba_a(tok->warning_bg, tok->is_dark ? 0.38f : 0.36f);
    ig_rgba_t want_cyan_bg   = ig_rgba_a(tok->accent,     tok->is_dark ? 0.46f : 0.36f);
    ig_rgba_t want_cyan_ovl  = ig_rgba_a(tok->accent,     tok->is_dark ? 0.42f : 0.36f);

    for (uint32_t i = 0u; i < plan->cmd_count; i++) {
        const ig_render_cmd_t *c = &plan->cmds[i];
        if (c->kind != IG_CMD_RECT || c->bg_kind != IG_BG_SOLID) continue;
        bool is_amber = (rgba_near(c->color, want_amber_bg, 0.02f) && c->border_w < 0.1f) ||
                        (rgba_near(c->color, want_amber_ovl, 0.02f) && c->border_w >= 0.9f && c->border_w < 1.3f);
        bool is_cyan  = (rgba_near(c->color, want_cyan_bg, 0.02f) && c->border_w >= 0.9f) ||
                        (rgba_near(c->color, want_cyan_ovl, 0.02f) && c->border_w >= 1.4f);
        if (is_amber) {
            out.total_amber++;
            out.last_amber_rect = c->rect;
            if (!ig_node_is_null(filter_node) && ig_node_eq(c->node, filter_node)) {
                out.amber_for_node++;
            }
        } else if (is_cyan) {
            out.total_cyan++;
            out.last_cyan_rect = c->rect;
            if (!ig_node_is_null(filter_node) && ig_node_eq(c->node, filter_node)) {
                out.cyan_for_node++;
            }
        }
    }
    return out;
}

/* ==================== 1. Core Search, Case Sensitivity, Navigation & Esc ==================== */

static void test_search_types_and_navigation(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    CHECK(ctx != NULL);
    ig_win_t win = ig_win_create(ctx, "Find Test", 1040.0f, 700.0f, 1.0f);
    ig_win_t win2 = ig_win_create(ctx, "No Find Win", 400.0f, 300.0f, 1.0f);

    /* Before opting in: backend queries must report false */
    CHECK(!ig_ctx_has_find_win(ctx, win));
    CHECK(!ig_ctx_find_is_open(ctx, win));
    CHECK(ig_win_find_peek(ctx, win) == NULL);

    ig_doc_t tf_doc = ig_doc_create(ctx, "alpha Igni textfield");
    ig_doc_t ta_doc = ig_doc_create(ctx, "line one\nsecond IGNI line\nthird igni line");
    ig_doc_t ed_doc = ig_doc_create(ctx, "int igni_main(void) {\n    // Igni editor\n    return 0;\n}");

    ig_node_t btn_before = IG_NODE_NULL;
    ig_node_t plain_txt  = IG_NODE_NULL;
    ig_node_t wrap_txt   = IG_NODE_NULL;
    ig_node_t prose_txt  = IG_NODE_NULL;
    ig_node_t hidden_txt = IG_NODE_NULL;
    ig_node_t tf_node    = IG_NODE_NULL;
    ig_node_t ta_node    = IG_NODE_NULL;
    ig_node_t ed_node    = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                        .scroll_y = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            btn_before = IG_BUTTON(&(ig_btn_t){ .label = "Start Action", .variant = IG_BTN_SOLID });
            plain_txt  = IG_TEXT("Hello Igni world — cafe\xC3\xA9 igni!", &(ig_text_t){ .role = IG_TYPE_H2 });
            wrap_txt   = IG_TEXT("This is a long wrapped paragraph that repeats igni early and later mentions IGNI on a wrapped second line inside the narrow column.",
                                 &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
            prose_txt  = IG_PROSE(&(ig_prose_t){
                .text = "Call `ig_win_find` in Igni to search inline `igni_chip` tokens.",
            });
            hidden_txt = IG_TEXT("Hidden igni should never match", &(ig_text_t){ .role = IG_TYPE_BODY });
            ig_node_set_display(ctx, hidden_txt, IG_DISPLAY_NONE);

            tf_node = IG_TEXTFIELD(&(ig_textfield_t){ .doc = tf_doc, .a11y_label = "Sample input" });
            ta_node = IG_TEXTAREA(&(ig_textarea_t){ .doc = ta_doc, .a11y_label = "Sample notes" });
            ed_node = IG_CODE_EDITOR(&(ig_editor_t){ .doc = ed_doc, .lang = IG_LANG_C11, .a11y_label = "Sample code" });
        }
    }

    /* Opt in on win only (not win2) */
    ig_find_t *f = ig_win_find(ctx, win);
    CHECK(f != NULL);
    CHECK(ig_win_find(ctx, win) == f);
    CHECK(ig_win_find_peek(ctx, win) == f);
    CHECK(ig_ctx_has_find_win(ctx, win));
    CHECK(!ig_ctx_has_find_win(ctx, win2));
    CHECK(!ig_ctx_find_is_open(ctx, win));
    CHECK(!ig_find_is_open(f));

    ig_layout_solve(ctx, win);

    /* Focus a page button before pressing Ctrl+F */
    ig_focus_set(ctx, btn_before);
    CHECK(ig_node_eq(ig_focus_get(ctx), btn_before));

    /* Ctrl+F opens Find bar and focuses query input */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', IG_MOD_CTRL, true, 100u);
    CHECK(ig_find_is_open(f));
    CHECK(ig_ctx_find_is_open(ctx, win));
    CHECK(!ig_node_eq(ig_focus_get(ctx), btn_before));
    CHECK(ig_focus_is_text_input(ctx));

    /* Set query "igni" (case-insensitive by default) */
    ig_find_set_query(f, "igni");
    /* Expected matches:
     * plain_txt: "Igni", "igni" (2)
     * wrap_txt:  "igni", "IGNI" (2)
     * prose_txt: "Igni", "igni" inside `igni_chip` (2)
     * hidden_txt: 0 (skipped!)
     * tf_node:   "Igni" (1)
     * ta_node:   "IGNI", "igni" (2)
     * ed_node:   "igni", "Igni" (2)
     * Total = 11 matches! (Find bar's own query input must NOT match!)
     */
    CHECK(ig_find_match_count(f) == 11u);
    CHECK(ig_find_active_index(f) == 0);

    ig_find_match_t m0;
    CHECK(ig_find_get_match(f, 0u, &m0));
    CHECK(ig_node_eq(m0.node, plain_txt));
    CHECK(m0.start_byte == 6u && m0.end_byte == 10u);

    /* Verify prose inline code chip match was found */
    bool found_prose_chip = false;
    bool found_tf = false, found_ta = false, found_ed = false;
    for (uint32_t i = 0u; i < ig_find_match_count(f); i++) {
        ig_find_match_t m;
        CHECK(ig_find_get_match(f, i, &m));
        CHECK(!ig_node_eq(m.node, hidden_txt));
        if (ig_node_eq(m.node, prose_txt) && m.start_byte > 30u) found_prose_chip = true;
        if (ig_node_eq(m.node, tf_node)) found_tf = true;
        if (ig_node_eq(m.node, ta_node)) found_ta = true;
        if (ig_node_eq(m.node, ed_node)) found_ed = true;
    }
    CHECK(found_prose_chip);
    CHECK(found_tf);
    CHECK(found_ta);
    CHECK(found_ed);

    /* Repeat Ctrl+F selects existing query text and keeps restore_focus intact */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', IG_MOD_CTRL, true, 120u);
    CHECK(ig_find_is_open(f));
    ig_node_t focused_inp = ig_focus_get(ctx);
    ig_doc_t qdoc = ig_node_get_doc(ctx, focused_inp);
    CHECK(!ig_doc_is_null(qdoc));
    uint32_t slo = 0u, shi = 0u;
    ig_doc_get_selection(ctx, qdoc, &slo, &shi);
    CHECK(slo == 0u && shi == 4u);

    /* Layout once, then verify Next/Prev wrap-around with 0 layout passes! */
    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));

    hl_counts_t hc0 = count_find_highlights(ctx, &plan, plain_txt);
    CHECK(hc0.total_cyan == 1u);
    CHECK(hc0.cyan_for_node == 1u);
    CHECK(hc0.amber_for_node == 1u);
    CHECK(hc0.total_amber >= 9u); /* all other visible matches highlighted warm amber */
    hl_counts_t hc_wrap = count_find_highlights(ctx, &plan, wrap_txt);
    CHECK(hc_wrap.amber_for_node == 2u);
    hl_counts_t hc_prose = count_find_highlights(ctx, &plan, prose_txt);
    CHECK(hc_prose.amber_for_node == 2u);

    uint32_t lp_before = ig_layout_pass_count(ctx);

    /* Enter steps Next */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 140u);
    CHECK(ig_find_active_index(f) == 1);
    /* F3 steps Next */
    ig_input_key(ctx, win, IG_KEY_F3, 0u, true, 160u);
    CHECK(ig_find_active_index(f) == 2);
    /* Shift+Enter steps Prev */
    ig_input_key(ctx, win, IG_KEY_ENTER, IG_MOD_SHIFT, true, 180u);
    CHECK(ig_find_active_index(f) == 1);
    /* Shift+F3 steps Prev back to 0 */
    ig_input_key(ctx, win, IG_KEY_F3, IG_MOD_SHIFT, true, 200u);
    CHECK(ig_find_active_index(f) == 0);
    /* Prev from 0 wraps around to last match (10) */
    ig_input_key(ctx, win, IG_KEY_F3, IG_MOD_SHIFT, true, 220u);
    CHECK(ig_find_active_index(f) == 10);
    /* Next from 10 wraps around to 0 */
    ig_input_key(ctx, win, IG_KEY_F3, 0u, true, 240u);
    CHECK(ig_find_active_index(f) == 0);

    /* Solve & compile: MUST be 0 layout passes on Next/Prev! */
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == lp_before);

    /* Step to match 1 (still on plain_txt) and verify cyan highlight moved horizontally */
    ig_find_next(f);
    CHECK(ig_find_active_index(f) == 1);
    (void)ig_layout_solve(ctx, win);
    CHECK(ig_layout_pass_count(ctx) == lp_before);
    CHECK(ig_render_plan_compile(ctx, win, &plan, false));
    hl_counts_t hc1 = count_find_highlights(ctx, &plan, plain_txt);
    CHECK(hc1.total_cyan == 1u);
    CHECK(hc1.cyan_for_node == 1u);
    CHECK(hc1.last_cyan_rect.x > hc0.last_cyan_rect.x + 10.0f);

    /* Case-sensitive toggle ("Igni" matches ONLY exact-case "Igni": plain, prose, tf, ed = 4) */
    ig_find_set_query(f, "Igni");
    ig_find_set_case_sensitive(f, true);
    CHECK(ig_find_case_sensitive(f));
    CHECK(ig_find_match_count(f) == 4u);

    /* Query with zero matches */
    ig_find_set_query(f, "nonexistent_token_xyz");
    CHECK(ig_find_match_count(f) == 0u);
    CHECK(ig_find_active_index(f) == -1);
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    hl_counts_t hc_empty = count_find_highlights(ctx, &plan, IG_NODE_NULL);
    CHECK(hc_empty.total_amber == 0u && hc_empty.total_cyan == 0u);

    /* Restore query, then test Esc dismissal: clears highlights & restores focus to btn_before! */
    ig_find_set_case_sensitive(f, false);
    ig_find_set_query(f, "igni");
    CHECK(ig_find_match_count(f) == 11u);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 300u);
    CHECK(!ig_find_is_open(f));
    CHECK(!ig_ctx_find_is_open(ctx, win));
    CHECK(ig_find_match_count(f) == 0u);
    CHECK(ig_node_eq(ig_focus_get(ctx), btn_before));

    ig_layout_solve(ctx, win);
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    hl_counts_t hc_closed = count_find_highlights(ctx, &plan, IG_NODE_NULL);
    CHECK(hc_closed.total_amber == 0u && hc_closed.total_cyan == 0u);

    /* Cmd+F (IG_MOD_SUPER) opens Find identically (macOS parity) */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', IG_MOD_SUPER, true, 320u);
    CHECK(ig_find_is_open(f));
    CHECK(ig_find_match_count(f) == 11u); /* re-indexed preserved query on reopen */

    /* Overlay hierarchy: Palette on top of Find -> first Esc closes Palette, second closes Find */
    ig_palette_t *pal = ig_win_palette(ctx, win);
    ig_palette_open(pal);
    CHECK(ig_palette_is_open(pal));
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 340u);
    CHECK(!ig_palette_is_open(pal));
    CHECK(ig_find_is_open(f));
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 360u);
    CHECK(!ig_find_is_open(f));

    ig_render_plan_free(&plan);
    ig_doc_destroy(ctx, tf_doc);
    ig_doc_destroy(ctx, ta_doc);
    ig_doc_destroy(ctx, ed_doc);
    ig_ctx_destroy(ctx);
}

/* ==================== 2. Live Deletion / Mutation & Generational Handle Safety ==================== */

static void test_live_mutation_and_uaf_safety(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Mutation Safety", 800.0f, 600.0f, 1.0f);

    ig_sig_bool_t show_sec = ig_tsig_bool(ctx, true);
    ig_doc_t ed_doc = ig_doc_create(ctx, "first needle\nsecond needle");
    ig_node_t dynamic_node = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.5f), .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_TEXT("Static needle one", &(ig_text_t){ .role = IG_TYPE_BODY });
            dynamic_node = IG_TEXT("Dynamic needle two", &(ig_text_t){ .role = IG_TYPE_BODY });
            IG_CODE_EDITOR(&(ig_editor_t){ .doc = ed_doc, .a11y_label = "Live doc" });
        }
    }
    (void)show_sec;

    ig_find_t *f = ig_win_find(ctx, win);
    ig_layout_solve(ctx, win);
    ig_find_open(f);
    ig_find_set_query(f, "needle");
    CHECK(ig_find_match_count(f) == 4u);

    /* Destroy dynamic_node while Find is open and holds its handle! */
    ig_node_destroy(ctx, dynamic_node);
    CHECK(!ig_node_is_alive(ctx, dynamic_node));

    /* Compile render plan immediately -> auto re-indexes & drops dead handle safely (0 UAF!) */
    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    CHECK(ig_find_match_count(f) == 3u);

    /* Mutate doc while Find is open -> auto re-indexes on next compile / navigation */
    ig_doc_set_text(ctx, ed_doc, "only one needle now", 19u);
    ig_layout_solve(ctx, win);
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    CHECK(ig_find_match_count(f) == 2u);

    ig_find_next(f);
    CHECK(ig_find_active_index(f) >= 0 && ig_find_active_index(f) < 2);

    /* Destroy window while Find is still open -> clean teardown with 0 leaks under ASan+LSan */
    ig_win_destroy(ctx, win);
    CHECK(!ig_ctx_has_find_win(ctx, win));

    ig_render_plan_free(&plan);
    ig_doc_destroy(ctx, ed_doc);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Nested Vertical + Horizontal Scroll-to-Match & Virtualized Editor ==================== */

static void test_nested_scroll_into_view(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Scroll Test", 640.0f, 360.0f, 1.0f);

    ig_node_t outer_scroll = IG_NODE_NULL;
    ig_node_t inner_vscroll = IG_NODE_NULL;
    ig_node_t inner_hscroll = IG_NODE_NULL;
    ig_node_t deep_v_target = IG_NODE_NULL;
    ig_node_t deep_h_target = IG_NODE_NULL;
    ig_node_t ed_node = IG_NODE_NULL;

    /* Build a 60-line document with a unique target on line 52 */
    ig_str_buf_t big_doc_s;
    ig_str_buf_init(&big_doc_s, ig_alloc_default());
    for (int i = 0; i < 60; i++) {
        if (i == 52) ig_str_buf_append_cstr(&big_doc_s, "    int deep_editor_beacon = 42;\n");
        else         ig_str_buf_append_cstr(&big_doc_s, "    int filler_line_value = 0;\n");
    }
    ig_doc_t ed_doc = ig_doc_create(ctx, ig_str_buf_cstr(&big_doc_s));
    ig_str_buf_free(&big_doc_s);

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(1.0f), .pad = ig_pad_rem(1.0f),
                        .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            outer_scroll = ig_builder_parent(ctx);
            /* Tall top spacer pushing everything below fold */
            for (int i = 0; i < 16; i++) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(2.5f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
                }) {
                    IG_TEXT("Filler row above fold", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }

            /* Nested inner vertical scroll container */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_rem(10.0f), .dir = IG_DIR_COL, .gap = ig_rem(0.5f),
                            .scroll_y = true, .clip_overflow = true, .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
            }) {
                inner_vscroll = ig_builder_parent(ctx);
                for (int i = 0; i < 14; i++) {
                    IG_TEXT("Inner vertical filler", &(ig_text_t){ .role = IG_TYPE_BODY, .no_shrink = true });
                }
                deep_v_target = IG_TEXT("Found nested_vertical_beacon here!", &(ig_text_t){ .role = IG_TYPE_BODY, .no_shrink = true });
            }

            /* Nested horizontal scroll container */
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_rem(4.0f), .dir = IG_DIR_ROW, .gap = ig_rem(1.0f),
                            .scroll_x = true, .clip_overflow = true, .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
            }) {
                inner_hscroll = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(70.0f), .h = ig_rem(2.0f), .no_shrink = true } }) {
                    IG_TEXT("Wide left spacer", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
                deep_h_target = IG_TEXT("nested_horizontal_beacon", &(ig_text_t){ .role = IG_TYPE_BODY, .no_shrink = true });
            }

            /* Virtualized 60-line Code Editor */
            ed_node = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = ed_doc, .lang = IG_LANG_C11, .h = ig_rem(10.0f), .a11y_label = "Big editor",
            });
        }
    }

    ig_find_t *f = ig_win_find(ctx, win);
    ig_layout_solve(ctx, win);

    /* 1. Verify nested vertical scroll-to-match scrolls BOTH outer and inner scroll boxes */
    ig_find_open(f);
    ig_find_set_query(f, "nested_vertical_beacon");
    CHECK(ig_find_match_count(f) == 1u);

    ig_rect_t outer_r = ig_node_rect(ctx, outer_scroll);
    ig_rect_t inner_vr = ig_node_rect(ctx, inner_vscroll);
    ig_rect_t v_tgt_r = ig_node_rect(ctx, deep_v_target);
    CHECK(v_tgt_r.y >= inner_vr.y - 1.0f && (v_tgt_r.y + v_tgt_r.h) <= inner_vr.y + inner_vr.h + 1.0f);
    CHECK(v_tgt_r.y >= outer_r.y - 1.0f && (v_tgt_r.y + v_tgt_r.h) <= outer_r.y + outer_r.h + 1.0f);

    /* 2. Verify nested horizontal scroll-to-match scrolls BOTH outer vertical AND inner horizontal */
    ig_find_set_query(f, "nested_horizontal_beacon");
    CHECK(ig_find_match_count(f) == 1u);
    ig_rect_t inner_hr = ig_node_rect(ctx, inner_hscroll);
    ig_rect_t h_tgt_r = ig_node_rect(ctx, deep_h_target);
    CHECK(h_tgt_r.x >= inner_hr.x - 1.0f && h_tgt_r.x < inner_hr.x + inner_hr.w);
    CHECK(inner_hr.y >= outer_r.y - 1.0f && inner_hr.y < outer_r.y + outer_r.h);

    /* 3. Verify off-screen line 52 inside virtualized IG_CODE_EDITOR scrolls into view & highlights! */
    ig_find_set_query(f, "deep_editor_beacon");
    CHECK(ig_find_match_count(f) == 1u);
    ig_find_match_t edm;
    CHECK(ig_find_get_match(f, 0u, &edm));
    CHECK(ig_node_eq(edm.node, ed_node) && edm.line_idx == 52u);

    ig_layout_solve(ctx, win);
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    hl_counts_t ed_hc = count_find_highlights(ctx, &plan, IG_NODE_NULL);
    CHECK(ed_hc.total_cyan == 1u);

    ig_render_plan_free(&plan);
    ig_doc_destroy(ctx, ed_doc);
    ig_ctx_destroy(ctx);
}

/* ==================== 4. External Virtualized Search Source Hook (IG_VLIST ready) ==================== */

typedef struct {
    ig_node_t host;
    uint32_t  reveal_calls;
    uint32_t  last_revealed_item;
} mock_vlist_src_t;

static void mock_vlist_search(ig_ctx_t *ctx, const char *query, uint32_t query_len,
                              bool case_sensitive, ig_find_emit_fn emit, void *emit_ud, void *ud) {
    (void)ctx; (void)case_sensitive;
    mock_vlist_src_t *s = (mock_vlist_src_t *)ud;
    if (query_len == 4u && memcmp(query, "item", 4u) == 0) {
        emit(NULL, s->host, 0u, 4u, 100u, emit_ud);
    }
}

static void mock_vlist_search_ok(ig_ctx_t *ctx, const char *query, uint32_t query_len,
                                 bool case_sensitive, ig_find_emit_fn emit, void *emit_ud, void *ud) {
    (void)ctx; (void)case_sensitive;
    mock_vlist_src_t *s = (mock_vlist_src_t *)ud;
    ig_find_t *f = ig_win_find_peek(ctx, ig_node_window(ctx, s->host));
    if (query_len == 4u && memcmp(query, "item", 4u) == 0) {
        emit(f, s->host, 0u, 4u, 10u, emit_ud);
        emit(f, s->host, 0u, 4u, 500u, emit_ud);
        emit(f, s->host, 0u, 4u, 9999u, emit_ud);
    }
}

static void mock_vlist_reveal(ig_ctx_t *ctx, const ig_find_match_t *m, void *ud) {
    (void)ctx;
    mock_vlist_src_t *s = (mock_vlist_src_t *)ud;
    s->reveal_calls++;
    s->last_revealed_item = m->line_idx;
}

static void test_virtual_source_hook(void) {
    (void)mock_vlist_search;
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "VList Source", 800.0f, 600.0f, 1.0f);
    ig_node_t host = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            host = ig_builder_parent(ctx);
            IG_TEXT("Header item zero", &(ig_text_t){ .role = IG_TYPE_BODY });
        }
    }

    ig_find_t *f = ig_win_find(ctx, win);
    mock_vlist_src_t ms = { .host = host, .reveal_calls = 0u, .last_revealed_item = 0u };
    uint32_t sid = ig_find_register_source(f, &(ig_find_source_t){
        .search = mock_vlist_search_ok,
        .reveal = mock_vlist_reveal,
        .ud     = &ms,
    });
    CHECK(sid != 0u);

    ig_layout_solve(ctx, win);
    ig_find_open(f);
    ig_find_set_query(f, "item");
    /* 1 scene match + 3 virtualized matches = 4 */
    CHECK(ig_find_match_count(f) == 4u);

    ig_find_next(f);
    CHECK(ms.reveal_calls == 1u && ms.last_revealed_item == 10u);
    ig_find_next(f);
    CHECK(ms.reveal_calls == 2u && ms.last_revealed_item == 500u);
    ig_find_next(f);
    CHECK(ms.reveal_calls == 3u && ms.last_revealed_item == 9999u);

    ig_find_unregister_source(f, sid);
    CHECK(ig_find_match_count(f) == 1u);

    ig_ctx_destroy(ctx);
}

/* ==================== 5. Portal-Root Containment & WCAG / Overflow Matrix ==================== */

static void test_portal_containment_and_wcag_matrix(void) {
    static const float k_vw[] = { 310.0f, 450.0f, 760.0f, 1040.0f, 1280.0f };
    static const float k_vh[] = { 620.0f, 540.0f, 620.0f,  700.0f,  760.0f };
    static const float k_fs[] = { 12.0f, 14.0f, 20.0f };

    for (int theme_i = 0; theme_i < 2; theme_i++) {
        for (size_t fi = 0u; fi < 3u; fi++) {
            for (size_t vi = 0u; vi < 5u; vi++) {
                ig_ctx_t *ctx = ig_ctx_create();
                ig_theme_set_dark(ctx, theme_i == 0);
                ig_theme_set_base_font(ctx, k_fs[fi]);
                ig_win_t win = ig_win_create(ctx, "Audit Matrix", k_vw[vi], k_vh[vi], 1.0f);

                IG_MOUNT(ctx, ig_win_root(ctx, win)) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f),
                                    .scroll_y = true, .auto_gutter = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
                    }) {
                        IG_TEXT("Igni Find Bar Audit Page", &(ig_text_t){ .role = IG_TYPE_H2, .wrap = true });
                        IG_PROSE(&(ig_prose_t){
                            .text = "Testing responsive `ig_win_find` overlay across dark and light presets.",
                        });
                    }
                }

                ig_find_t *f = ig_win_find(ctx, win);
                ig_find_open(f);
                ig_find_set_query(f, "igni");
                ig_layout_solve(ctx, win);

                ig_audit_report_t rep;
                ig_audit_report_init(&rep, ig_alloc_default());
                bool ok = ig_audit_window(ctx, win, &rep);
                if (!ok || rep.count != 0u) {
                    fprintf(stderr, "AUDIT FAIL (dark=%d fs=%.0f vp=%.0fx%.0f query='igni'): ok=%d count=%u\n",
                            theme_i == 0 ? 1 : 0, (double)k_fs[fi], (double)k_vw[vi], (double)k_vh[vi], ok ? 1 : 0, rep.count);
                    for (uint32_t di = 0u; di < rep.count; di++) {
                        fprintf(stderr, "  code=%d node=%u: %s\n",
                                (int)rep.issues[di].code, rep.issues[di].node.raw, rep.issues[di].detail);
                    }
                }
                CHECK(ok && rep.count == 0u);
                ig_audit_report_free(&rep);

                /* Also audit "No matches" + Case-Sensitive active state! */
                ig_find_set_case_sensitive(f, true);
                ig_find_set_query(f, "zzzz_no_hit");
                ig_layout_solve(ctx, win);
                ig_audit_report_init(&rep, ig_alloc_default());
                bool ok2 = ig_audit_window(ctx, win, &rep);
                if (!ok2 || rep.count != 0u) {
                    fprintf(stderr, "AUDIT FAIL (dark=%d fs=%.0f vp=%.0fx%.0f no-match): ok=%d count=%u\n",
                            theme_i == 0 ? 1 : 0, (double)k_fs[fi], (double)k_vw[vi], (double)k_vh[vi], ok2 ? 1 : 0, rep.count);
                    for (uint32_t di = 0u; di < rep.count; di++) {
                        fprintf(stderr, "  code=%d node=%u: %s\n",
                                (int)rep.issues[di].code, rep.issues[di].node.raw, rep.issues[di].detail);
                    }
                }
                CHECK(ok2 && rep.count == 0u);
                ig_audit_report_free(&rep);

                ig_ctx_destroy(ctx);
            }
        }
    }

    /* Workbench-style nested portal_root containment test */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "Workbench Portal Host", 1280.0f, 760.0f, 1.0f);
        ig_node_t stage = IG_NODE_NULL;
        ig_find_t *f = NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROW(&(ig_row_t){ .fill = true }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(16.0f), .h = ig_pct(100.0f), .pad = ig_pad_rem(0.75f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.14f },
                }) {
                    IG_TEXT("Workbench chrome portal_token should NOT be searched",
                            &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(28.0f), .h = ig_rem(32.0f), .pad = ig_pad_rem(1.0f),
                                .clip_overflow = true, .portal_root = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Preview Stage",
                }) {
                    stage = ig_builder_parent(ctx);
                    IG_TEXT("Preview portal_token inside stage", &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
                    f = ig_win_find(ctx, win);
                }
            }
        }

        CHECK(f != NULL);
        ig_find_open(f);
        ig_find_set_query(f, "portal_token");
        ig_layout_solve(ctx, win);

        /* Must match ONLY inside stage (1 match), NEVER the Workbench sidebar chrome! */
        CHECK(ig_find_match_count(f) == 1u);

        /* Audit confirms zero portal-root escape! */
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool pok = ig_audit_window(ctx, win, &rep);
        if (!pok || rep.count != 0u) {
            for (uint32_t di = 0u; di < rep.count; di++) {
                fprintf(stderr, "PORTAL AUDIT FAIL: code=%d node=%u: %s\n",
                        (int)rep.issues[di].code, rep.issues[di].node.raw, rep.issues[di].detail);
            }
        }
        CHECK(pok && rep.count == 0u);
        ig_audit_report_free(&rep);
        (void)stage;

        ig_ctx_destroy(ctx);
    }
}

/* ==================== 6. Workbench Stage+Content Portal Containment, Reload & Sibling Audit ==================== */

static ig_node_t find_node_by_a11y_label(const ig_ctx_t *ctx, ig_node_t node, const char *want) {
    if (!ctx || ig_node_is_null(node) || !ig_node_is_alive(ctx, node) || !want) return IG_NODE_NULL;
    ig_a11y_info_t ai;
    memset(&ai, 0, sizeof(ai));
    if (ig_a11y_get_info(ctx, node, &ai) && ai.label && strcmp(ai.label, want) == 0) {
        return node;
    }
    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_node_t found = find_node_by_a11y_label(ctx, ch, want);
        if (!ig_node_is_null(found)) return found;
    }
    return IG_NODE_NULL;
}

static void test_workbench_stage_containment_and_siblings(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Workbench Stage Portal Containment", 1280.0f, 760.0f, 1.0f);
    ig_node_t wroot = ig_win_root(ctx, win);

    /* Simulate services touched BEFORE entering portal_root (must rebind cleanly once mounted inside stage_content!) */
    ig_find_t         *f_pre    = ig_win_find(ctx, win);
    ig_palette_t      *pal_pre  = ig_win_palette(ctx, win);
    ig_toast_mgr_t    *tst_pre  = ig_win_toasts(ctx, win);
    ig_context_menu_t *menu_pre = ig_win_menu(ctx, win);
    ig_tooltip_mgr_t  *tip_pre  = ig_win_tooltips(ctx, win);
    ig_hints_t        *hnt_pre  = ig_win_hints(ctx, win);
    CHECK(f_pre && pal_pre && tst_pre && menu_pre && tip_pre && hnt_pre);

    ig_node_t toolbar       = IG_NODE_NULL;
    ig_node_t stage_node    = IG_NODE_NULL;
    ig_node_t stage_content = IG_NODE_NULL;
    ig_node_t stage_btn     = IG_NODE_NULL;

    IG_MOUNT(ctx, wroot) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            /* Workbench top toolbar at y = 0..48 */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_rem(3.0f),
                            .pad = ig_pad_xy_rem(0.75f, 0.25f), .gap = ig_rem(0.5f),
                            .align_y = IG_CENTER, .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Workbench toolbar",
            }) {
                toolbar = ig_builder_parent(ctx);
                IG_TEXT("WORKBENCH toolbar_probe label", &(ig_text_t){ .role = IG_TYPE_SMALL });
                IG_BUTTON(&(ig_btn_t){ .label = "Toolbar Action", .variant = IG_BTN_GHOST });
            }

            /* Hosted application preview stage (portal_root = true) below toolbar */
            stage_node = ig_build_box(ctx, &(ig_box_t){
                .layout = { .fill = true, .dir = IG_DIR_COL,
                            .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                            .clip_overflow = true, .portal_root = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hosted application preview",
            });
            ig_node_set_portal_root(ctx, stage_node, true);
            IG_INTO(stage_node) {
                stage_content = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .fill = true, .dir = IG_DIR_COL,
                                .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                                .clip_overflow = true },
                });
            }
        }
    }

    /* Mount hosted module into stage_content (with builder parent pushed, just like wb_load_module) */
    ig_find_t         *f    = NULL;
    ig_palette_t      *pal  = NULL;
    ig_toast_mgr_t    *tst  = NULL;
    ig_context_menu_t *menu = NULL;
    ig_tooltip_mgr_t  *tip  = NULL;
    ig_hints_t        *hnt  = NULL;

    IG_MOUNT(ctx, stage_content) {
        f    = ig_win_find(ctx, win);
        pal  = ig_win_palette(ctx, win);
        tst  = ig_win_toasts(ctx, win);
        menu = ig_win_menu(ctx, win);
        tip  = ig_win_tooltips(ctx, win);
        hnt  = ig_win_hints(ctx, win);

        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_TEXT("Hosted page stage_probe content", &(ig_text_t){ .role = IG_TYPE_H2, .wrap = true });
            stage_btn = IG_BUTTON(&(ig_btn_t){ .label = "Hosted Action", .variant = IG_BTN_SOLID });
        }
    }

    CHECK(f == f_pre && pal == pal_pre && tst == tst_pre && menu == menu_pre && tip == tip_pre && hnt == hnt_pre);
    ig_layout_solve(ctx, win);

    ig_rect_t tb_r = ig_node_rect(ctx, toolbar);
    ig_rect_t st_r = ig_node_rect(ctx, stage_node);
    CHECK(tb_r.h >= 36.0f);
    CHECK(st_r.y >= tb_r.y + tb_r.h - 0.5f);

    /* 1. Find bar must stay strictly inside stage_node and NEVER match toolbar text */
    ig_find_open(f);
    ig_find_set_query(f, "toolbar_probe");
    CHECK(ig_find_match_count(f) == 0u);
    ig_find_set_query(f, "stage_probe");
    CHECK(ig_find_match_count(f) == 1u);
    ig_layout_solve(ctx, win);

    ig_node_t find_card = find_node_by_a11y_label(ctx, stage_node, "Find in page");
    CHECK(!ig_node_is_null(find_card));
    ig_rect_t fc_r = ig_node_rect(ctx, find_card);
    CHECK(fc_r.y >= st_r.y - 0.5f);
    CHECK(fc_r.x >= st_r.x - 0.5f);
    CHECK(fc_r.x + fc_r.w <= st_r.x + st_r.w + 0.5f);

    /* Calling ig_win_find outside IG_MOUNT (e.g. click handler) must NOT un-portal it back to wroot! */
    CHECK(ig_win_find(ctx, win) == f);
    ig_layout_solve(ctx, win);
    fc_r = ig_node_rect(ctx, find_card);
    CHECK(fc_r.y >= st_r.y - 0.5f);

    {
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(ok && rep.count == 0u);
        ig_audit_report_free(&rep);
    }

    /* 2. Simulated hot-reload: clear ONLY stage_content, remount new content -> Find survives inside stage_node! */
    ig_node_clear_children(ctx, stage_content);
    IG_MOUNT(ctx, stage_content) {
        CHECK(ig_win_find(ctx, win) == f);
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_TEXT("Reloaded page reloaded_probe content", &(ig_text_t){ .role = IG_TYPE_H2, .wrap = true });
            stage_btn = IG_BUTTON(&(ig_btn_t){ .label = "Reloaded Action", .variant = IG_BTN_SOLID });
        }
    }
    ig_find_set_query(f, "toolbar_probe");
    CHECK(ig_find_match_count(f) == 0u);
    ig_find_set_query(f, "reloaded_probe");
    CHECK(ig_find_match_count(f) == 1u);
    ig_layout_solve(ctx, win);

    find_card = find_node_by_a11y_label(ctx, stage_node, "Find in page");
    CHECK(!ig_node_is_null(find_card));
    fc_r = ig_node_rect(ctx, find_card);
    CHECK(fc_r.y >= st_r.y - 0.5f);
    ig_find_close(f);

    /* 3. Sibling services containment audit inside stage_node */
    /* 3a. Command Palette */
    ig_palette_add_cmd(pal, 1u, "Test", "Stage Command", "Ctrl+1", NULL, NULL);
    ig_palette_open(pal);
    ig_layout_solve(ctx, win);
    ig_node_t pal_card = find_node_by_a11y_label(ctx, stage_node, "Command Palette");
    CHECK(!ig_node_is_null(pal_card));
    CHECK(ig_node_rect(ctx, pal_card).y >= st_r.y - 0.5f);
    ig_palette_close(pal);

    /* 3b. Vimium Hints: must target ONLY Hosted button (1), NEVER Toolbar Action! */
    ig_hints_open(hnt);
    ig_layout_solve(ctx, win);
    CHECK(ig_hints_count(hnt) == 1u);
    {
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(ok && rep.count == 0u);
        ig_audit_report_free(&rep);
    }
    ig_hints_close(hnt);

    /* 3c. Toasts */
    ig_toast_push(tst, "Stage toast notification", IG_TONE_ACCENT, 0u);
    ig_layout_solve(ctx, win);
    ig_node_t tst_card = find_node_by_a11y_label(ctx, stage_node, "Stage toast notification");
    CHECK(!ig_node_is_null(tst_card));
    CHECK(ig_node_rect(ctx, tst_card).y >= st_r.y - 0.5f);

    /* 3d. Context Menu */
    const ig_menu_item_t mitems[1] = { { .label = "Stage Menu Item" } };
    ig_context_menu_open(menu, st_r.x + 24.0f, st_r.y + 4.0f, mitems, 1u);
    ig_layout_solve(ctx, win);
    ig_node_t menu_panel = find_node_by_a11y_label(ctx, stage_node, "Context menu");
    CHECK(!ig_node_is_null(menu_panel));
    CHECK(ig_node_rect(ctx, menu_panel).y >= st_r.y - 0.5f);
    ig_context_menu_close(menu);

    /* 3e. Tooltips */
    ig_tooltip_mgr_set_delay_ms(tip, 0u);
    ig_tooltip_attach(tip, stage_btn, "Stage button tooltip");
    ig_rect_t btn_r = ig_node_rect(ctx, stage_btn);
    ig_input_pointer_move(ctx, win, btn_r.x + btn_r.w * 0.5f, btn_r.y + btn_r.h * 0.5f, 100u);
    ig_layout_solve(ctx, win);
    CHECK(ig_tooltip_is_visible(tip));
    ig_rect_t tip_r = ig_tooltip_active_rect(tip);
    CHECK(tip_r.y >= st_r.y - 0.5f);
    ig_input_pointer_move(ctx, win, st_r.x + 2.0f, st_r.y + st_r.h - 2.0f, 120u);

    ig_ctx_destroy(ctx);
}

/* ==================== 7. IG_PROSE Inline Code-Chip Highlight & Selection Z-Order ==================== */

static void test_prose_code_chip_highlight_zorder(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Prose Highlight Z-Order", 960.0f, 540.0f, 1.0f);
    ig_node_t prose = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            prose = IG_PROSE(&(ig_prose_t){
                .text = "Run `igni build` and `igni check` for plain igni apps.",
            });
        }
    }

    ig_find_t *f = ig_win_find(ctx, win);
    ig_layout_solve(ctx, win);
    ig_find_open(f);
    ig_find_set_query(f, "igni");
    CHECK(ig_find_match_count(f) == 3u);

    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    const ig_theme_preset_t presets[2] = { IG_PRESET_STONEBREAK_DARK, IG_PRESET_STONEBREAK_LIGHT };
    for (uint32_t pi = 0u; pi < 2u; pi++) {
        ig_theme_apply_preset(ctx, presets[pi]);
        ig_theme_commit_pending(ctx);
        ig_find_set_query(f, "igni"); /* reset active index to 0 (first code chip) */
        ig_layout_solve(ctx, win);
        CHECK(ig_render_plan_compile(ctx, win, &plan, true));

        uint32_t text_idx = UINT32_MAX;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan.cmds[i].node, prose)) {
                text_idx = i; break;
            }
        }
        CHECK(text_idx != UINT32_MAX);

        uint32_t before_cnt = 0u, after_cnt = 0u, after_act = 0u, after_inact = 0u;
        float before_x = 0.0f, after_x0 = 0.0f, after_x1 = 0.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            const ig_render_cmd_t *c = &plan.cmds[i];
            if (c->kind != IG_CMD_RECT || !ig_node_eq(c->node, prose)) continue;
            if (i < text_idx) {
                before_cnt++;
                before_x = c->rect.x;
                CHECK(c->border_w < 0.1f); /* inactive plain-text match */
            } else if (i > text_idx) {
                if (after_cnt == 0u) after_x0 = c->rect.x;
                else if (after_cnt == 1u) after_x1 = c->rect.x;
                after_cnt++;
                if (c->border_w >= 1.4f) after_act++;
                else if (c->border_w >= 0.9f) after_inact++;
            }
        }
        /* Plain-text "igni" BEFORE IG_CMD_TEXT; both code-chip matches AFTER IG_CMD_TEXT! */
        CHECK(before_cnt == 1u && after_cnt == 2u && after_act == 1u && after_inact == 1u);
        CHECK(after_x1 > after_x0 + 20.0f && before_x > after_x1 + 20.0f);

        /* Step to match 2 (plain-text "igni"): active plain highlight MUST still emit BEFORE text! */
        ig_find_next(f);
        ig_find_next(f);
        CHECK(ig_find_active_index(f) == 2);
        CHECK(ig_render_plan_compile(ctx, win, &plan, true));
        text_idx = UINT32_MAX;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan.cmds[i].node, prose)) {
                text_idx = i; break;
            }
        }
        uint32_t act_before = 0u, inact_after = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            const ig_render_cmd_t *c = &plan.cmds[i];
            if (c->kind != IG_CMD_RECT || !ig_node_eq(c->node, prose)) continue;
            if (i < text_idx && c->border_w >= 0.9f) act_before++;
            if (i > text_idx && c->border_w >= 0.9f && c->border_w < 1.3f) inact_after++;
        }
        CHECK(act_before == 1u && inact_after == 2u);
    }

    /* Close Find, then verify text selection spanning plain text + code chips splits cleanly pre/post text */
    ig_find_close(f);
    ig_node_set_text_selection(ctx, prose, 0u, 50u);
    CHECK(ig_render_plan_compile(ctx, win, &plan, true));
    uint32_t sel_text_idx = UINT32_MAX;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_TEXT && ig_node_eq(plan.cmds[i].node, prose)) {
            sel_text_idx = i; break;
        }
    }
    CHECK(sel_text_idx != UINT32_MAX);
    uint32_t sel_before = 0u, sel_after = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        const ig_render_cmd_t *c = &plan.cmds[i];
        if (c->kind != IG_CMD_RECT || !ig_node_eq(c->node, prose)) continue;
        if (i < sel_text_idx) sel_before++;
        else if (i > sel_text_idx) sel_after++;
    }
    /* Plain segments ("Run ", " and ", " for plain igni apps.") BEFORE; 2 code-chip pills AFTER */
    CHECK(sel_before == 3u && sel_after == 2u);

    ig_render_plan_free(&plan);
    ig_ctx_destroy(ctx);
}

int main(void) {
    test_search_types_and_navigation();
    test_live_mutation_and_uaf_safety();
    test_nested_scroll_into_view();
    test_virtual_source_hook();
    test_portal_containment_and_wcag_matrix();
    test_workbench_stage_containment_and_siblings();
    test_prose_code_chip_highlight_zorder();

    printf("test_find: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
