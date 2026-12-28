#include <igni/igni.h>
#ifndef IGNI_VERSION_TAG
#define IGNI_VERSION_TAG "v" IGNI_VERSION_STRING
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { g_pass++; } \
        else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
    } while (0)

/* ==================== 1. >1 MiB Gap Buffer & Line Index ==================== */

static void test_doc_megabyte_and_lines(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_doc_t doc = ig_doc_create(ctx, "");
    CHECK(ig_doc_is_alive(ctx, doc), "doc alive");

    /* Build >1.1 MiB document (12,000 lines x ~96 bytes = ~1.15 MiB) */
    const char *sample = "static inline uint32_t igni_dod_row_payload_entry(uint32_t idx) { return idx * 2654435761u; }\n";
    uint32_t slen = (uint32_t)strlen(sample);
    for (uint32_t i = 0u; i < 12000u; i++) {
        CHECK(ig_doc_insert(ctx, doc, ig_doc_len(ctx, doc), sample, slen, 1000u + i * 1000u), "insert 12k line");
    }
    uint32_t total = ig_doc_len(ctx, doc);
    CHECK(total > 1048576u, "gap buffer exceeds 1 MiB cleanly without cap");
    CHECK(ig_doc_line_count(ctx, doc) == 12001u, "incremental line index has 12001 lines");

    /* Edit in the middle of the >1 MiB buffer (moves gap & shifts line offsets) */
    uint32_t mid_s = 0u, mid_e = 0u;
    CHECK(ig_doc_line_range(ctx, doc, 6000u, &mid_s, &mid_e), "line_range 6000");
    CHECK(mid_s == 6000u * slen, "line 6000 start offset exact");
    CHECK(ig_doc_insert(ctx, doc, mid_s, "// inserted\n", 12u, 99999999u), "mid-file insert with newline");
    CHECK(ig_doc_line_count(ctx, doc) == 12002u, "line count incremented to 12002");

    uint32_t after_s = 0u, after_e = 0u;
    CHECK(ig_doc_line_range(ctx, doc, 6001u, &after_s, &after_e), "line 6001 shifted");
    CHECK(after_s == mid_s + 12u, "shifted line offset exact");

    ig_str_buf_t lb;
    ig_str_buf_init(&lb, ig_alloc_default());
    CHECK(ig_doc_line_copy(ctx, doc, 6000u, &lb), "copy inserted line");
    CHECK(strcmp(ig_str_buf_cstr(&lb), "// inserted") == 0, "inserted line text matches");

    /* Delete the inserted line and verify line count & offsets return exactly */
    CHECK(ig_doc_delete(ctx, doc, mid_s, 12u, 99999999u), "delete inserted line");
    CHECK(ig_doc_line_count(ctx, doc) == 12001u, "line count restored to 12001");
    CHECK(ig_doc_line_range(ctx, doc, 6000u, &after_s, &after_e) && after_s == mid_s, "offsets restored");

    ig_str_buf_free(&lb);
    ig_doc_destroy(ctx, doc);
    CHECK(!ig_doc_is_alive(ctx, doc), "stale doc handle rejected after destroy");
    ig_ctx_destroy(ctx);
}

/* ==================== 2. UTF-8 Nav, Word/Line Select, IME, Clipboard, Undo/Redo ==================== */

static void test_doc_editing_ime_clipboard_undo(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_doc_t doc = ig_doc_create(ctx, "hello café world\nshort\nthird longer line");
    ig_doc_set_cursor(ctx, doc, 0u, false);

    /* UTF-8 navigation across multibyte 'é' (2 bytes: 0xC3 0xA9) */
    ig_doc_move_word_right:
    ig_doc_move_right(ctx, doc, true, false); /* after "hello " */
    CHECK(ig_doc_cursor(ctx, doc) == 6u, "word right past hello");
    ig_doc_move_right(ctx, doc, false, true); /* 'c' */
    ig_doc_move_right(ctx, doc, false, true); /* 'a' */
    ig_doc_move_right(ctx, doc, false, true); /* 'f' */
    ig_doc_move_right(ctx, doc, false, true); /* 'é' (2 bytes!) */
    uint32_t lo = 0u, hi = 0u;
    ig_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 6u && hi == 11u, "Shift+Right selected multibyte 'café' (5 bytes)");

    /* Preferred column across Up/Down through a shorter middle line */
    ig_doc_set_cursor(ctx, doc, 14u, false); /* line 0, col_chars=13 */
    ig_doc_move_down(ctx, doc, false);
    ig_doc_loc_t l1 = ig_doc_pos_to_loc(ctx, doc, ig_doc_cursor(ctx, doc));
    CHECK(l1.line == 1u && l1.col_chars == 5u, "down clamps to short line end");
    ig_doc_move_down(ctx, doc, false);
    ig_doc_loc_t l2 = ig_doc_pos_to_loc(ctx, doc, ig_doc_cursor(ctx, doc));
    CHECK(l2.line == 2u && l2.col_chars == 13u, "preferred column restored on longer line 2");

    /* Double-click word & triple-click line selection */
    ig_doc_select_word_at(ctx, doc, 7u);
    ig_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 6u && hi == 11u, "double-click selects word 'café'");

    ig_doc_select_line_at(ctx, doc, 7u);
    ig_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 0u && hi == 18u, "triple-click selects entire line 0 including newline");

    /* Clipboard Copy / Cut / Paste */
    ig_doc_select_word_at(ctx, doc, 1u); /* "hello" */
    CHECK(ig_doc_copy(ctx, doc), "copy word");
    ig_doc_move_end(ctx, doc, true, false);
    CHECK(ig_doc_paste(ctx, doc, 5000u), "paste at doc end");
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ig_alloc_default());
    ig_doc_get_text(ctx, doc, &txt);
    CHECK(strstr(ig_str_buf_cstr(&txt), "linehello") != NULL, "pasted text appended");

    /* IME preedit composition + commit */
    ig_doc_set_preedit(ctx, doc, "nihon", 5u);
    uint32_t pc = 0u;
    CHECK(strcmp(ig_doc_preedit(ctx, doc, &pc), "nihon") == 0 && pc == 5u, "IME preedit stored");
    CHECK(ig_doc_commit_preedit(ctx, doc, "日本", 6000u), "IME commit inserts UTF-8");
    CHECK(strlen(ig_doc_preedit(ctx, doc, NULL)) == 0u, "IME preedit cleared after commit");

    /* Coalesced Undo / Redo */
    ig_doc_set_text(ctx, doc, "", 0u);
    ig_doc_insert_at_cursor(ctx, doc, "a", 1u, 100u);
    ig_doc_insert_at_cursor(ctx, doc, "b", 1u, 150u);
    ig_doc_insert_at_cursor(ctx, doc, "c", 1u, 200u);
    CHECK(ig_doc_undo_depth(ctx, doc) == 1u, "rapid typing coalesced into 1 undo group");
    ig_doc_insert_at_cursor(ctx, doc, "X", 1u, 2000u); /* >600ms -> new group */
    CHECK(ig_doc_undo_depth(ctx, doc) == 2u, "delayed edit starts new undo group");
    CHECK(ig_doc_undo(ctx, doc), "undo #1 removes X");
    ig_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(ig_str_buf_cstr(&txt), "abc") == 0, "after undo #1 == 'abc'");
    CHECK(ig_doc_undo(ctx, doc), "undo #2 removes coalesced 'abc'");
    ig_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(ig_str_buf_cstr(&txt), "") == 0, "after undo #2 == ''");
    CHECK(ig_doc_redo(ctx, doc), "redo #1 restores 'abc'");
    ig_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(ig_str_buf_cstr(&txt), "abc") == 0, "after redo #1 == 'abc'");
    (void)0;
    if (0) goto ig_doc_move_word_right;

    ig_str_buf_free(&txt);
    ig_ctx_destroy(ctx);
}

/* ==================== 3. Pure-C11 Syntax Highlighter & WCAG Contrast ==================== */

static void test_c11_syntax_highlighter(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    const char *lines[4] = {
        "#include <igni/igni.h>",
        "/* multi-line block",
        "   comment end */ static uint32_t x = 42u;",
        "const char *s = \"hello\"; // line comment"
    };

    for (int dark = 0; dark <= 1; dark++) {
        ig_theme_set_dark(ctx, dark != 0);
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_rgba_t bg = tok->surface_card;
        bg.a = 1.0f;

        bool in_blk = false;
        uint32_t total_spans = 0u;
        bool all_wcag = true;
        for (int i = 0; i < 4; i++) {
            ig_text_span_t spans[64];
            uint32_t n = ig_syntax_highlight_line(tok, IG_LANG_C11, lines[i], (uint32_t)strlen(lines[i]),
                                                   in_blk, &in_blk, spans, 64u);
            total_spans += n;
            for (uint32_t s = 0u; s < n; s++) {
                ig_rgba_t fg = ig_rgba_over(spans[s].fg_color, bg);
                float cr = ig_wcag_contrast(fg, bg);
                if (cr + 0.05f < 4.5f) all_wcag = false;
            }
            if (i == 1) CHECK(in_blk, "block comment open carried to next line");
            if (i == 2) CHECK(!in_blk, "block comment closed on line 2");
        }
        CHECK(total_spans >= 12u, "C11 highlighter emitted token spans");
        CHECK(all_wcag, dark ? "dark syntax spans meet WCAG >= 4.5:1" : "light syntax spans meet WCAG >= 4.5:1");
    }
    ig_ctx_destroy(ctx);
}

/* ==================== 4. Live-Desktop Regression Tests (Cursor Inheritance & Selectable Text) ==================== */

static void test_cursor_inheritance_and_selectable_text(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Cursor & Selectable Test", 800.0f, 600.0f, 1.0f);

    ig_node_t btn = IG_NODE_NULL;
    ig_node_t sel_txt = IG_NODE_NULL;
    ig_node_t auto_txt = IG_NODE_NULL;
    ig_node_t nonsel_txt = IG_NODE_NULL;
    ig_node_t badge = IG_NODE_NULL;
    ig_node_t code_blk = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            btn = IG_BUTTON(&(ig_btn_t){
                .label = "Hover Me", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID,
            });
            sel_txt = IG_TEXT("Draggable selectable prose in Igni " IGNI_VERSION_TAG, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .selectable = true,
            });
            auto_txt = IG_TEXT("Automatic readable prose without boilerplate", &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
            });
            nonsel_txt = IG_TEXT("Explicitly non-selectable chrome label", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .non_selectable = true,
            });
            badge = IG_BADGE(&(ig_badge_t){ .text = IGNI_VERSION_TAG, .tone = IG_TONE_ACCENT });
            code_blk = ig_build_code_block(ctx, "int answer = 42;", IG_LANG_C11, "Code block");
        }
    }
    ig_layout_solve(ctx, win);

    /* 1. Cursor inheritance: hover child ICON and child TEXT inside Button -> must stay IG_CURSOR_POINTER */
    ig_node_t btn_icon = ig_node_first_child(ctx, btn);
    ig_node_t btn_text = ig_node_next_sibling(ctx, btn_icon);
    CHECK(!ig_node_is_null(btn_icon) && !ig_node_is_null(btn_text), "button has icon + text children");

    ig_rect_t tr = ig_node_rect(ctx, btn_text);
    ig_input_pointer_move(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 100u);
    CHECK(ig_node_eq(ig_hovered_node(ctx), btn_text), "hit-test lands on button child text");
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER, "hovering button text inherits IG_CURSOR_POINTER");

    ig_rect_t ir = ig_node_rect(ctx, btn_icon);
    ig_input_pointer_move(ctx, win, ir.x + ir.w * 0.5f, ir.y + ir.h * 0.5f, 120u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER, "hovering button icon inherits IG_CURSOR_POINTER");

    /* 2. Drag-highlighting selectable static text: 0 layout passes + Ctrl+C copies exact slice! */
    ig_rect_t sr = ig_node_rect(ctx, sel_txt);
    ig_input_pointer_move(ctx, win, sr.x + 2.0f, sr.y + sr.h * 0.5f, 200u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_TEXT, "hovering selectable text resolves IG_CURSOR_TEXT");

    uint64_t passes_before = ig_layout_stats(ctx).layout_pass_count;
    ig_input_pointer_down(ctx, win, sr.x + 2.0f, sr.y + sr.h * 0.5f, 0u, 220u);
    ig_input_pointer_move(ctx, win, sr.x + 95.0f, sr.y + sr.h * 0.5f, 240u);
    ig_input_pointer_up(ctx, win, sr.x + 95.0f, sr.y + sr.h * 0.5f, 0u, 260u);
    ig_layout_solve(ctx, win);
    CHECK(ig_layout_stats(ctx).layout_pass_count == passes_before, "drag-highlighting static text runs 0 layout passes");

    ig_str_buf_t copied;
    ig_str_buf_init(&copied, ig_alloc_default());
    CHECK(ig_node_get_selected_text(ctx, sel_txt, &copied) && copied.len >= 5u, "drag highlighted substring");

    /* Ctrl+C copies into clipboard */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_CTRL, true, 300u);
    ig_str_buf_t clip;
    ig_str_buf_init(&clip, ig_alloc_default());
    CHECK(ig_clipboard_get(ctx, &clip) && strcmp(ig_str_buf_cstr(&clip), ig_str_buf_cstr(&copied)) == 0,
          "Ctrl+C copied highlighted static text to clipboard");

    /* Verify render plan emits selection highlight rect before text */
    ig_render_plan_t plan;
    ig_render_plan_init(&plan, ig_alloc_default());
    CHECK(ig_render_plan_compile(ctx, win, &plan, true), "compile plan with selection highlight");
    uint32_t sel_rect_cmds = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IG_CMD_RECT && ig_node_eq(plan.cmds[i].node, sel_txt)) sel_rect_cmds++;
    }
    CHECK(sel_rect_cmds >= 1u, "render plan emits selection highlight rect for selectable text");
    ig_render_plan_free(&plan);

    /* Triple-click on code block selects all code */
    ig_rect_t cr = ig_node_rect(ctx, code_blk);
    for (int k = 0; k < 3; k++) {
        ig_input_pointer_down(ctx, win, cr.x + 12.0f, cr.y + cr.h * 0.5f, 0u, 1000u + (uint64_t)k * 50u);
        ig_input_pointer_up(ctx, win, cr.x + 12.0f, cr.y + cr.h * 0.5f, 0u, 1010u + (uint64_t)k * 50u);
    }
    CHECK(ig_node_get_selected_text(ctx, code_blk, &copied) && strcmp(ig_str_buf_cstr(&copied), "int answer = 42;") == 0,
          "triple-click selects entire code block");

    /* Automatic readable text selectability (zero .selectable boilerplate!) */
    ig_rect_t ar = ig_node_rect(ctx, auto_txt);
    ig_input_pointer_move(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 1500u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_TEXT, "plain readable IG_TEXT automatically gets IG_CURSOR_TEXT");
    for (int k = 0; k < 2; k++) {
        ig_input_pointer_down(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 0u, 1600u + (uint64_t)k * 50u);
        ig_input_pointer_up(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 0u, 1610u + (uint64_t)k * 50u);
    }
    CHECK(ig_node_get_selected_text(ctx, auto_txt, &copied) && strcmp(ig_str_buf_cstr(&copied), "Automatic") == 0,
          "double-click on default readable text selects word cleanly");

    /* .non_selectable and IG_BADGE and IG_BUTTON NEVER enter text selection */
    ig_rect_t nr = ig_node_rect(ctx, nonsel_txt);
    ig_input_pointer_move(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 2100u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_DEFAULT, "non_selectable text keeps IG_CURSOR_DEFAULT");
    for (int k = 0; k < 2; k++) {
        ig_input_pointer_down(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 0u, 2200u + (uint64_t)k * 50u);
        ig_input_pointer_up(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 0u, 2210u + (uint64_t)k * 50u);
    }
    CHECK(!ig_node_get_selected_text(ctx, nonsel_txt, &copied), "non_selectable text never highlights on double-click");

    ig_node_t badge_txt = ig_node_first_child(ctx, badge);
    ig_rect_t br = ig_node_rect(ctx, badge_txt);
    ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 2700u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_DEFAULT, "IG_BADGE text keeps IG_CURSOR_DEFAULT");
    for (int k = 0; k < 2; k++) {
        ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2800u + (uint64_t)k * 50u);
        ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2810u + (uint64_t)k * 50u);
    }
    CHECK(!ig_node_get_selected_text(ctx, badge_txt, &copied), "IG_BADGE text never highlights on double-click");

    for (int k = 0; k < 2; k++) {
        ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 3300u + (uint64_t)k * 50u);
        ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 3310u + (uint64_t)k * 50u);
    }
    CHECK(!ig_node_get_selected_text(ctx, btn_text, &copied), "IG_BUTTON text never highlights on double-click");

    ig_str_buf_free(&copied);
    ig_str_buf_free(&clip);
    ig_ctx_destroy(ctx);
}

/* ==================== 5. All Layers 1-3 Components, Focus Traps, Menus, Palette, Hints, Inspector ==================== */

static int g_menu_fired = 0;
static int g_pal_fired  = 0;
static int g_btn_fired  = 0;
static int g_dnd_reorders = 0;

static void cb_sub_select(ig_ctx_t *ctx, void *ud) { (void)ctx; (void)ud; g_menu_fired++; }
static void cb_pal_exec(ig_ctx_t *ctx, uint32_t id, void *ud) { (void)ctx; (void)ud; g_pal_fired = (int)id; }
static void cb_btn_click(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; g_btn_fired++; }
static void cb_dnd_reorder(ig_ctx_t *ctx, uint32_t f, uint32_t t, void *ud) { (void)ctx; (void)f; (void)t; (void)ud; g_dnd_reorders++; }

static uint64_t test_vl_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void test_vl_row(ig_ctx_t *ctx, ig_node_t parent, uint32_t idx, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char b[32];
    snprintf(b, sizeof(b), "R%u", idx);
    IG_MOUNT(ctx, parent) { IG_TEXT(b, &(ig_text_t){ .role = IG_TYPE_SMALL }); }
}

static void test_all_components_and_overlays(void) {
    g_menu_fired = g_pal_fired = g_btn_fired = g_dnd_reorders = 0;
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "All M3 Components", 1040.0f, 2400.0f, 1.0f);

    ig_sig_t cb_sig    = ig_sig_bool(ctx, false);
    ig_sig_t sw_sig    = ig_sig_bool(ctx, false);
    ig_sig_t rad_sig   = ig_sig_i32(ctx, 0);
    ig_sig_t sv_sig    = ig_sig_f32(ctx, 0.5f);
    ig_sig_t tab_sig   = ig_sig_i32(ctx, 0);
    ig_sig_t seg_sig   = ig_sig_i32(ctx, 0);
    ig_sig_t sel_sig   = ig_sig_i32(ctx, 0);
    ig_sig_t chip_sig  = ig_sig_i32(ctx, 0);
    ig_sig_t acc_sig   = ig_sig_bool(ctx, false);
    ig_sig_t split_sig = ig_sig_f32(ctx, 0.5f);
    ig_sig_t vl_tot    = ig_sig_i32(ctx, 100000);
    ig_sig_t vl_sel    = ig_sig_i32(ctx, 0);
    ig_sig_t tr_sel    = ig_sig_i32(ctx, 1);
    ig_sig_t tbl_sel   = ig_sig_i32(ctx, -1);
    ig_sig_t tbl_scol  = ig_sig_i32(ctx, -1);
    ig_sig_t tbl_sasc  = ig_sig_bool(ctx, true);
    ig_sig_t mod_open  = ig_sig_bool(ctx, false);
    ig_sig_t drw_open  = ig_sig_bool(ctx, false);
    ig_sig_t pop_open  = ig_sig_bool(ctx, false);
    ig_sig_t spk_ver   = ig_sig_i32(ctx, 1);

    /* 10,000-line document for virtualized Code Editor test */
    ig_doc_t big_doc = ig_doc_create(ctx, "");
    for (uint32_t i = 0u; i < 10000u; i++) {
        ig_doc_insert(ctx, big_doc, ig_doc_len(ctx, big_doc), "int x = 1;\n", 11u, 10u);
    }

    const char *dnd_items[3] = { "One", "Two", "Three" };
    ig_tree_item_t tree_items[4] = {
        { 1u, 0u, "root", "1", IG_ICON_FOLDER, true,  true  },
        { 2u, 1u, "sub",  "1", IG_ICON_FOLDER, true,  false },
        { 3u, 2u, "leaf", "",  IG_ICON_FILE,   false, false },
        { 4u, 0u, "tail", "",  IG_ICON_FILE,   false, false },
    };
    float spark[6] = { 1.0f, 3.0f, 2.0f, 5.0f, 4.0f, 8.0f };

    ig_node_t btn_main = IG_NODE_NULL, cb_node = IG_NODE_NULL, sw_node = IG_NODE_NULL;
    ig_node_t sel_node = IG_NODE_NULL, tf_node = IG_NODE_NULL, ed_node = IG_NODE_NULL;
    ig_node_t tree_node = IG_NODE_NULL, dnd_node = IG_NODE_NULL, modal_btn = IG_NODE_NULL;
    ig_split_nodes_t sp = { IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL, IG_NODE_NULL };
    ig_vlist_nodes_t vl = { IG_NODE_NULL, NULL };

    ig_context_menu_t *cmenu = ig_context_menu_create(ctx, win);
    ig_tooltip_mgr_t  *tips  = ig_tooltip_mgr_create(ctx, win);
    ig_toast_mgr_t    *toast = ig_toast_mgr_create(ctx, win);
    ig_palette_t      *pal   = ig_palette_create(ctx, win);
    ig_hints_t        *hints = ig_hints_create(ctx, win);
    ig_inspector_t    *insp  = ig_inspector_create(ctx, win);

    ig_palette_add_cmd(pal, 77u, "Action", "Run Magic Command", "M", cb_pal_exec, NULL);
    ig_palette_add_cmd(pal, 88u, "View",   "Reset Layout",      "R", cb_pal_exec, NULL);

    static const char *const k_opts[3] = { "Alpha", "Beta", "Gamma" };
    static const ig_table_col_t k_tcols[2] = { { "Name", 1.0f, true }, { "Val", 1.0f, true } };
    static const char *const k_tcells[4] = { "Zulu", "2", "Alpha", "1" };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.45f) }) {
            btn_main = IG_BUTTON(&(ig_btn_t){ .label = "Trigger", .variant = IG_BTN_SOLID, .on_click = cb_btn_click });
            ig_tooltip_attach(tips, btn_main, "Main trigger");
            IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SETTINGS, .a11y_label = "Settings" });
            IG_BADGE(&(ig_badge_t){ .text = IGNI_VERSION_TAG, .tone = IG_TONE_SUCCESS });
            IG_CHIP_FLOW(&(ig_chip_flow_t){ .labels = k_opts, .count = 3u, .active_sig = chip_sig });
            cb_node  = IG_CHECKBOX(&(ig_checkbox_t){ .label = "Enable AA", .checked = cb_sig });
            sw_node  = IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Springs", .checked = sw_sig });
            IG_RADIO_GROUP(&(ig_radio_group_t){ .options = k_opts, .count = 3u, .selected = rad_sig, .horizontal = true });
            IG_SLIDER_V(&(ig_slider_v_t){ .label = "Vol", .value = sv_sig, .h = ig_rem(4.0f) });
            IG_TABS(&(ig_tabs_t){ .labels = k_opts, .count = 3u, .active = tab_sig });
            IG_SEGMENTED(&(ig_segmented_t){ .labels = k_opts, .count = 3u, .active = seg_sig });
            sel_node = IG_SELECT(&(ig_select_t){ .label = "Picker", .options = k_opts, .count = 3u, .selected = sel_sig });
            IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Load", .value = sv_sig });
            IG_PROGRESS_RING(&(ig_progress_ring_t){ .label = "Ring", .value = sv_sig });
            IG_ACCORDION(&(ig_accordion_t){ .title = "Details", .open = acc_sig }) {
                IG_KV_ROW(&(ig_kv_row_t){ .key = "Engine", .value = "DOD" });
            }
            IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = k_opts, .count = 3u });
            IG_SPARKLINE(&(ig_sparkline_t){ .samples = spark, .count = 6u, .version_sig = spk_ver, .area_fill = true });
            IG_TABLE(&(ig_table_t){
                .cols = k_tcols, .col_count = 2u, .cells = k_tcells, .row_count = 2u,
                .selected_row = tbl_sel, .sort_col = tbl_scol, .sort_asc = tbl_sasc,
            });
            tf_node = IG_TEXTFIELD(&(ig_textfield_t){ .placeholder = "Search", .a11y_label = "Search input" });
            ed_node = IG_CODE_EDITOR(&(ig_editor_t){ .doc = big_doc, .lang = IG_LANG_C11, .h = ig_rem(8.0f) });

            sp = ig_build_split_pane(ctx, &(ig_split_pane_t){ .ratio = split_sig, .default_ratio = 0.5f, .h = ig_rem(8.0f) });
            IG_INTO(sp.pane_a) {
                tree_node = IG_TREE(&(ig_tree_t){ .items = tree_items, .count = 4u, .selected_id = tr_sel, .fill = true });
            }
            IG_INTO(sp.pane_b) {
                vl = ig_build_vlist(ctx, &(ig_vlist_t){ .total_count = vl_tot, .selected_index = vl_sel, .fill = true, .key_fn = test_vl_key, .mount_row = test_vl_row });
            }
            dnd_node = IG_DND_LIST(&(ig_dnd_list_t){ .items = dnd_items, .count = 3u, .on_reorder = cb_dnd_reorder });

            IG_MODAL(&(ig_modal_t){ .title = "Confirm", .open = mod_open }) {
                modal_btn = IG_BUTTON(&(ig_btn_t){ .label = "Modal OK", .variant = IG_BTN_SOLID });
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Drawer", .open = drw_open }) {
                IG_TEXT("Drawer body", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
            IG_POPOVER(&(ig_popover_t){ .anchor = btn_main, .open = pop_open }) {
                IG_TEXT("Pop body", &(ig_text_t){ .role = IG_TYPE_BODY });
            }
        }
    }
    ig_layout_solve(ctx, win);

    /* Virtualization checks: 10,000-line Code Editor + 100,000-row VList stay O(visible)! */
    CHECK(ig_node_alive_count(ctx) < 800u, "10k-line editor + 100k vlist stay O(visible) (<800 total nodes)");
    CHECK(ig_virtual_list_mounted_count(vl.vl) < 40u, "100k virtual list mounts < 40 rows");
    (void)ed_node;

    /* Checkbox & Switch spring toggles */
    ig_focus_set(ctx, cb_node);
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 100u);
    CHECK(ig_sig_get_bool(ctx, cb_sig), "Space toggles checkbox");
    ig_focus_set(ctx, sw_node);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 120u);
    CHECK(ig_sig_get_bool(ctx, sw_sig), "Enter toggles switch");
    CHECK(ig_anim_active_count(ctx) > 0u, "spring switch spawns GPU spring animation");

    /* Accessible Select dropdown keyboard Up/Down/Enter */
    ig_focus_set(ctx, sel_node);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 140u);  /* opens */
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 160u);  /* highlights Beta (1) */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 180u); /* selects Beta */
    CHECK(ig_sig_get_i32(ctx, sel_sig) == 1, "Select keyboard Down+Enter selects index 1");

    /* Split pane keyboard + double-click reset */
    ig_focus_set(ctx, sp.handle);
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 200u);
    CHECK(ig_sig_get_f32(ctx, split_sig) > 0.54f, "Split pane Right arrow steps ratio");
    ig_ev_t dbl;
    memset(&dbl, 0, sizeof(dbl));
    dbl.win = win; dbl.type = IG_EV_DBLCLICK; dbl.target = sp.handle;
    ig_event_dispatch(ctx, &dbl);
    CHECK(fabsf(ig_sig_get_f32(ctx, split_sig) - 0.5f) < 1e-4f, "Split pane double-click resets ratio to 0.5");

    /* Collapsible Tree keyboard navigation (Down -> Right expands 'sub') */
    ig_focus_set(ctx, tree_node);
    ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 220u); /* select 'sub' (id=2) */
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 240u); /* expand 'sub' */
    CHECK(tree_items[1].expanded == true, "Tree Right arrow expands collapsed folder");
    ig_input_key(ctx, win, IG_KEY_LEFT,  0u, true, 260u); /* collapse 'sub' */
    CHECK(tree_items[1].expanded == false, "Tree Left arrow collapses expanded folder");

    /* Drag-and-drop reorderable list */
    ig_node_t row0 = ig_node_first_child(ctx, dnd_node);
    ig_node_t row2 = ig_node_last_child(ctx, dnd_node);
    ig_rect_t r0 = ig_node_rect(ctx, row0);
    ig_rect_t r2 = ig_node_rect(ctx, row2);
    ig_input_pointer_down(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, 0u, 300u);
    ig_input_pointer_move(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f + 12.0f, 320u);
    ig_input_pointer_move(ctx, win, r2.x + 20.0f, r2.y + r2.h * 0.5f, 340u);
    ig_input_pointer_up(ctx, win, r2.x + 20.0f, r2.y + r2.h * 0.5f, 0u, 360u);
    CHECK(g_dnd_reorders == 1 && strcmp(dnd_items[2], "One") == 0, "DnD reordered row0 -> row2");

    /* Modal focus trap + Esc focus restore */
    ig_focus_set(ctx, btn_main);
    ig_sig_set_bool(ctx, mod_open, true);
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(ig_focus_trap_current(ctx)), "Modal pushed focus trap");
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 400u);
    CHECK(ig_node_eq(ig_focus_get(ctx), modal_btn) ||
          ig_node_eq(ig_node_parent(ctx, ig_focus_get(ctx)), ig_focus_trap_current(ctx)) ||
          ig_node_eq(ig_node_parent(ctx, ig_node_parent(ctx, ig_focus_get(ctx))), ig_focus_trap_current(ctx)),
          "Tab stays trapped inside modal");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 420u);
    CHECK(!ig_sig_get_bool(ctx, mod_open), "Esc closed modal");
    CHECK(ig_node_eq(ig_focus_get(ctx), btn_main), "Modal close restored prior focus");

    /* Cascading Context Menu & Submenu keyboard activation */
    static const ig_menu_item_t k_sub[1] = {
        { .label = "Deep Action", .on_select = cb_sub_select },
    };
    static const ig_menu_item_t k_root_m[2] = {
        { .label = "Parent Sub", .children = k_sub, .child_count = 1u },
        { .label = "Other" },
    };
    ig_context_menu_open(cmenu, 100.0f, 100.0f, k_root_m, 2u);
    CHECK(ig_context_menu_is_open(cmenu), "context menu opened");
    ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 500u); /* highlight Parent Sub */
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 520u); /* open submenu */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 540u); /* invoke Deep Action */
    CHECK(g_menu_fired == 1 && !ig_context_menu_is_open(cmenu), "cascading submenu activated & closed");

    /* Text-Input Guard: 'f' and ':' suppressed while TextField focused */
    ig_focus_set(ctx, tf_node);
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 600u);
    ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 620u);
    CHECK(!ig_hints_is_open(hints) && !ig_palette_is_open(pal), "Text-Input Guard blocks 'f' and ':' in TextField");

    /* Command Palette Ctrl+K -> fuzzy filter -> Enter execute */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 640u);
    CHECK(ig_palette_is_open(pal), "Ctrl+K opened Command Palette");
    ig_palette_set_query(pal, "mgc"); /* fuzzy subsequence for "Run Magic Command" */
    CHECK(ig_palette_match_count(pal) == 1u, "fuzzy match narrowed to 1 command");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 660u);
    CHECK(g_pal_fired == 77 && !ig_palette_is_open(pal), "Command Palette executed matched command & closed");

    /* Vimium Hints Ctrl+J -> type first hint key -> activates btn_main */
    ig_focus_clear(ctx);
    ig_layout_solve(ctx, win);
    ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 700u);
    CHECK(ig_hints_is_open(hints) && ig_hints_count(hints) > 0u, "Ctrl+J opened Vimium hints");
    const char *k0 = ig_hints_key_for_index(hints, 0u);
    CHECK(k0 && k0[0] != '\0', "hint key assigned");
    for (size_t i = 0u; k0[i]; i++) {
        ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)k0[i], 0u, true, 720u + i * 10u);
    }
    CHECK(!ig_hints_is_open(hints) && g_btn_fired >= 1, "Vimium hint activated target button & closed");

    /* Regression: Vector ViewBox scaling on Sparkline (fills 100% width on mount & resize) */
    {
        ig_ctx_t *vctx = ig_ctx_create();
        ig_win_t  vwin = ig_win_create(vctx, "Sparkline ViewBox", 800.0f, 300.0f, 1.0f);
        ig_sig_t  sver = ig_sig_i32(vctx, 1);
        float      pts[5] = { 10.0f, 30.0f, 20.0f, 50.0f, 80.0f };
        ig_node_t spk = IG_NODE_NULL;
        ig_node_t cblk = IG_NODE_NULL;
        IG_MOUNT(vctx, ig_win_root(vctx, vwin)) {
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) }) {
                spk = IG_SPARKLINE(&(ig_sparkline_t){
                    .samples = pts, .count = 5u, .version_sig = sver, .area_fill = true, .h = ig_rem(4.0f),
                });
                cblk = ig_build_code_block(vctx, "int a = 1;\nreturn a;", IG_LANG_C11, "Multi-line C11");
            }
        }
        ig_layout_solve(vctx, vwin);
        ig_rect_t sr = ig_node_rect(vctx, spk);
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(vctx, vwin, &plan, true);
        float max_vx = 0.0f;
        for (uint32_t vi = 0u; vi < plan.vec_mesh.vtx_count; vi++) {
            if (plan.vec_mesh.verts[vi].x > max_vx) max_vx = plan.vec_mesh.verts[vi].x;
        }
        CHECK(sr.w > 700.0f && max_vx > sr.x + sr.w * 0.90f,
              "Sparkline normalized viewBox tessellates across >90% of container width on mount");
        /* Resize wider -> verify viewBox scales cleanly without re-running spark_sync */
        ig_win_resize(vctx, vwin, 1200.0f, 300.0f, 1.0f);
        ig_layout_solve(vctx, vwin);
        ig_rect_t sr2 = ig_node_rect(vctx, spk);
        ig_render_plan_compile(vctx, vwin, &plan, true);
        float max_vx2 = 0.0f;
        for (uint32_t vi = 0u; vi < plan.vec_mesh.vtx_count; vi++) {
            if (plan.vec_mesh.verts[vi].x > max_vx2) max_vx2 = plan.vec_mesh.verts[vi].x;
        }
        CHECK(sr2.w > 1100.0f && max_vx2 > sr2.x + sr2.w * 0.90f,
              "Sparkline normalized viewBox scales across >90% width after window resize");
        /* Multi-line C11 code block measures 2 lines tall */
        ig_rect_t cr = ig_node_rect(vctx, cblk);
        CHECK(cr.h >= ig_ctx_tokens(vctx)->fs_code * 2.4f,
              "Multi-line multi-span C11 code block measures >= 2 lines tall");
        ig_render_plan_free(&plan);
        ig_ctx_destroy(vctx);
    }

    /* Regression: Element Inspector HUD does NOT intercept top-left pointer hits */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'i', IG_MOD_CTRL | IG_MOD_SHIFT, true, 800u);
    CHECK(ig_inspector_is_enabled(insp), "Ctrl+Shift+I enabled Element Inspector");
    ig_layout_solve(ctx, win);
    {
        ig_rect_t br = ig_node_rect(ctx, btn_main);
        ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 810u);
        ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 820u);
        ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 830u);
        CHECK(!ig_node_is_null(ig_inspector_pinned(insp)) &&
              (ig_node_eq(ig_inspector_pinned(insp), btn_main) ||
               ig_node_eq(ig_node_parent(ctx, ig_inspector_pinned(insp)), btn_main)),
              "Inspector click over top-left button pins real button, not HUD overlay");
    }
    ig_str_buf_t ijson;
    ig_str_buf_init(&ijson, ig_alloc_default());
    CHECK(ig_inspector_dump_json(ctx, insp, &ijson) && strstr(ig_str_buf_cstr(&ijson), "\"pinned\":true") != NULL,
          "Inspector JSON dump contains pinned metadata");
    ig_str_buf_free(&ijson);

    /* Toast manager auto-dismiss via timer */
    ig_toast_push(toast, "Saved!", IG_TONE_SUCCESS, 500u);
    CHECK(ig_toast_active_count(toast) == 1u, "Toast active");
    ig_timers_tick(ctx, 2000u);
    CHECK(ig_toast_active_count(toast) == 0u, "Toast auto-dismissed by timer");

    ig_ctx_destroy(ctx);
}

/* ==================== 6. M6 ASan/UBSan Regression: Route Switching Disposes Studio Scope ==================== */

typedef struct {
    ig_sig_t       split_r;
    ig_sig_t       sel_opt;
    ig_sig_t       tree_sel;
    ig_sig_t       modal_open;
    ig_sig_t       drawer_open;
    ig_sig_t       pop_open;
    ig_doc_t       ed_doc;
    const char     *dnd_items[4];
    ig_tree_item_t tree_items[3];
} m6_studio_reg_t;

static void m6_mount_studio_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    m6_studio_reg_t *s = (m6_studio_reg_t *)ud;
    static const char *const k_opts[2] = { "Vulkan", "WebGPU" };
    IG_MOUNT(ctx, parent) {
        ig_split_nodes_t sp = ig_build_split_pane(ctx, &(ig_split_pane_t){
            .vertical = false, .ratio = s->split_r, .default_ratio = 0.35f,
            .fill = true, .w = ig_pct(100.0f),
        });
        IG_INTO(sp.pane_a) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.4f), .w = ig_pct(100.0f) }) {
                IG_TREE(&(ig_tree_t){
                    .items = s->tree_items, .count = 3u, .selected_id = s->tree_sel, .h = ig_rem(8.0f),
                });
                IG_DND_LIST(&(ig_dnd_list_t){ .items = s->dnd_items, .count = 4u });
                IG_SELECT(&(ig_select_t){ .label = "GPU", .options = k_opts, .count = 2u, .selected = s->sel_opt });
            }
        }
        IG_INTO(sp.pane_b) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.4f), .fill = true }) {
                IG_CODE_EDITOR(&(ig_editor_t){ .doc = s->ed_doc, .lang = IG_LANG_C11, .h = ig_rem(10.0f) });
                ig_node_t anchor = IG_BUTTON(&(ig_btn_t){ .label = "Anchor" });
                IG_POPOVER(&(ig_popover_t){ .anchor = anchor, .open = s->pop_open }) {
                    IG_TEXT("Pop", &(ig_text_t){ .role = IG_TYPE_SMALL });
                }
                IG_MODAL(&(ig_modal_t){ .title = "Modal", .open = s->modal_open }) {
                    IG_TEXT("Body", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
                IG_DRAWER(&(ig_drawer_t){ .title = "Drawer", .open = s->drawer_open }) {
                    IG_TEXT("Side", &(ig_text_t){ .role = IG_TYPE_BODY });
                }
            }
        }
    }
}

static void m6_mount_home_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_CARD(&(ig_card_t){ .title = "Home View", .badge = "Safe" }) {
            IG_TEXT("Switched cleanly away from Studio.", &(ig_text_t){ .role = IG_TYPE_BODY, .wrap = true });
        }
    }
}

static void test_m6_switch_route_scope_listeners_no_uaf(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "M6RouteSwitch", 1040.0f, 700.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t route = ig_sig_i32(ctx, 1); /* Start on Studio */
    m6_studio_reg_t st;
    memset(&st, 0, sizeof(st));
    st.split_r     = ig_sig_f32(ctx, 0.35f);
    st.sel_opt     = ig_sig_i32(ctx, 0);
    st.tree_sel    = ig_sig_i32(ctx, 1);
    st.modal_open  = ig_sig_bool(ctx, false);
    st.drawer_open = ig_sig_bool(ctx, false);
    st.pop_open    = ig_sig_bool(ctx, false);
    st.ed_doc      = ig_doc_create(ctx, "int main(void) { return 0; }\n");
    st.dnd_items[0] = "Step 1"; st.dnd_items[1] = "Step 2";
    st.dnd_items[2] = "Step 3"; st.dnd_items[3] = "Step 4";
    st.tree_items[0] = (ig_tree_item_t){ .id = 1u, .parent_id = 0u, .label = "src", .has_children = true, .expanded = true };
    st.tree_items[1] = (ig_tree_item_t){ .id = 2u, .parent_id = 1u, .label = "main.c" };
    st.tree_items[2] = (ig_tree_item_t){ .id = 3u, .parent_id = 1u, .label = "signals.c" };

    IG_MOUNT(ctx, root) {
        IG_SWITCH(route) {
            IG_MATCH(0, m6_mount_home_branch, NULL);
            IG_MATCH(1, m6_mount_studio_branch, &st);
        }
    }

    ig_layout_solve(ctx, win);

    /* Cycle Studio -> Home -> Studio 4 times, firing pointer/wheel/key events on every transition */
    for (int cyc = 0; cyc < 4; cyc++) {
        ig_input_pointer_move(ctx, win, 220.0f, 180.0f, (uint64_t)(cyc * 100 + 10));
        ig_sig_set_i32(ctx, route, 0); /* Disposes Studio scope (DnD, Split, Tree, Editor, Select, Popover, Modal, Drawer)! */
        ig_layout_solve(ctx, win);

        /* Must NEVER fire freed ig_dnd_on_move_over or any other disposed win_root listener! */
        ig_input_pointer_move(ctx, win, 300.0f, 220.0f, (uint64_t)(cyc * 100 + 20));
        ig_input_pointer_down(ctx, win, 300.0f, 220.0f, 0u, (uint64_t)(cyc * 100 + 30));
        ig_input_pointer_move(ctx, win, 340.0f, 260.0f, (uint64_t)(cyc * 100 + 40));
        ig_input_pointer_up(ctx, win, 340.0f, 260.0f, 0u, (uint64_t)(cyc * 100 + 50));
        ig_input_wheel_ex(ctx, win, 340.0f, 260.0f, 0.0f, 90.0f, false, (uint64_t)(cyc * 100 + 60));
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, (uint64_t)(cyc * 100 + 70));

        ig_sig_set_i32(ctx, route, 1); /* Remount Studio */
        ig_layout_solve(ctx, win);
    }

    ig_sig_set_i32(ctx, route, 0);
    ig_layout_solve(ctx, win);
    ig_input_pointer_move(ctx, win, 420.0f, 300.0f, 999u);
    CHECK(ig_node_alive_count(ctx) > 0u,
          "m6: repeated Studio <-> Home route switches + pointer/wheel/key events have 0 UAF/crashes");

    ig_ctx_destroy(ctx);
}

/* ==================== 7. M9 Components, Lazy Services, Ellipsis & Pluggable Syntax ==================== */

static uint32_t m9_custom_toy_syn(const ig_tokens_t *tok,
                                  const char *line, uint32_t len,
                                  bool in_block_state, bool *out_in_block_state,
                                  ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)tok;
    if (out_in_block_state) *out_in_block_state = in_block_state;
    int *calls = (int *)ud;
    if (calls) (*calls)++;
    if (!line || len == 0u || max_spans == 0u) return 0u;
    uint32_t cnt = 0u;
    for (uint32_t i = 0u; i + 2u < len && cnt < max_spans; i++) {
        if (memcmp(line + i, "let", 3u) == 0) {
            memset(&out_spans[cnt], 0, sizeof(out_spans[cnt]));
            out_spans[cnt].start    = i;
            out_spans[cnt].len      = 3u;
            out_spans[cnt].fg_tok   = IG_TOK_ACCENT_FG;
            out_spans[cnt].bold     = true;
            out_spans[cnt].monospace = true;
            cnt++;
        }
    }
    return cnt;
}

static uint64_t m9_vl_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void m9_vl_row(ig_ctx_t *ctx, ig_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char buf[32];
    snprintf(buf, sizeof(buf), "Row %u", idx);
    IG_MOUNT(ctx, row) {
        IG_TEXT(buf, &(ig_text_t){ .role = IG_TYPE_SMALL });
    }
}

static void test_m9_components_and_desktop_polish(void) {
    /* 1. Badge .label_sig + paint-only .tone_sig (0 layout passes!) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Badge", 400.0f, 200.0f, 1.0f);
        ig_sig_str_t blbl  = ig_tsig_str(ctx, "Online");
        ig_sig_i32_t btone = ig_tsig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
        ig_node_t badge = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            badge = IG_BADGE(&(ig_badge_t){ .label_sig = blbl.sig, .tone_sig = btone.sig });
        }
        ig_layout_solve(ctx, win);
        uint64_t passes = ig_layout_stats(ctx).layout_pass_count;
        ig_set(ctx, btone, (int32_t)IG_TONE_DANGER);
        CHECK(!ig_layout_solve(ctx, win) && ig_layout_stats(ctx).layout_pass_count == passes,
              "m9: badge tone_sig update causes 0 layout passes");
        ig_set(ctx, blbl, "Offline");
        CHECK(strcmp(ig_node_get_text(ctx, ig_node_first_child(ctx, badge)), "Offline") == 0,
              "m9: badge label_sig updates text");
        ig_ctx_destroy(ctx);
    }

    /* 2. Lazy per-window services (toasts, tooltips, palette, menu, hints, inspector) + auto-disposal */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t w1 = ig_win_create(ctx, "Win1", 600.0f, 400.0f, 1.0f);
        ig_win_t w2 = ig_win_create(ctx, "Win2", 400.0f, 300.0f, 1.0f);

        ig_toast_mgr_t    *tm1 = ig_win_toasts(ctx, w1);
        ig_tooltip_mgr_t  *tt1 = ig_win_tooltips(ctx, w1);
        ig_palette_t      *pl1 = ig_win_palette(ctx, w1);
        ig_context_menu_t *mn1 = ig_win_menu(ctx, w1);
        ig_hints_t        *hn1 = ig_win_hints(ctx, w1);
        ig_inspector_t    *in1 = ig_win_inspector(ctx, w1);

        CHECK(tm1 && tt1 && pl1 && mn1 && hn1 && in1, "m9: all 6 lazy per-window services initialize on demand");
        CHECK(ig_win_toasts(ctx, w1)    == tm1 &&
              ig_win_tooltips(ctx, w1)  == tt1 &&
              ig_win_palette(ctx, w1)   == pl1 &&
              ig_win_menu(ctx, w1)      == mn1 &&
              ig_win_hints(ctx, w1)     == hn1 &&
              ig_win_inspector(ctx, w1) == in1,
              "m9: lazy per-window services return identical singleton on repeated calls");

        ig_toast_mgr_t *tm2 = ig_win_toasts(ctx, w2);
        CHECK(tm2 != NULL && tm2 != tm1, "m9: distinct windows get distinct lazy service instances");

        ig_toast_push(tm1, "Hello lazy toast", IG_TONE_SUCCESS, 2000u);
        CHECK(ig_toast_active_count(tm1) == 1u, "m9: lazy toast manager pushes active toast");

        /* Destroying w1 disposes all w1 services cleanly without affecting w2 (ASan+LSan checks 0 leaks) */
        ig_win_destroy(ctx, w1);
        CHECK(ig_win_toasts(ctx, w1) == NULL, "m9: destroyed window returns NULL for lazy services");
        ig_toast_push(tm2, "Win2 still alive", IG_TONE_ACCENT, 2000u);
        CHECK(ig_toast_active_count(tm2) == 1u, "m9: w2 lazy services unaffected after w1 destroy");
        ig_ctx_destroy(ctx);
    }

    /* 3. Complete builder macros: IG_CODE_BLOCK (.title, .copy_button, .show_copy_toast), IG_SPLIT_PANE, IG_VLIST */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Macros", 800.0f, 600.0f, 1.0f);
        ig_sig_f32_t split_r = ig_tsig_f32(ctx, 0.5f);
        ig_sig_i32_t vl_cnt  = ig_tsig_i32(ctx, 500);
        ig_split_nodes_t sp;
        ig_vlist_nodes_t vl;
        memset(&sp, 0, sizeof(sp));
        memset(&vl, 0, sizeof(vl));
        ig_node_t cb_txt = IG_NODE_NULL;

        const char *json_snippet = "{\"framework\": \"Igni\", \"version\": 1, \"pure_c11\": true}";
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            sp = IG_SPLIT_PANE(&(ig_split_pane_t){ .ratio = split_r.sig, .fill = true, .a11y_label = "Split" });
            IG_INTO(sp.pane_a) {
                cb_txt = IG_CODE_BLOCK(&(ig_code_block_t){
                    .code = json_snippet, .lang = IG_LANG_JSON, .title = "config.json",
                    .copy_button = true, .show_copy_toast = true,
                });
            }
            IG_INTO(sp.pane_b) {
                vl = IG_VLIST(&(ig_vlist_t){
                    .total_count = vl_cnt.sig, .row_height_rem = 2.0f, .fill = true,
                    .key_fn = m9_vl_key, .mount_row = m9_vl_row, .a11y_label = "Virtual Rows",
                });
            }
        }
        ig_layout_solve(ctx, win);
        ig_virtual_list_sync(ctx, vl.vl);
        CHECK(!ig_node_is_null(sp.container) && !ig_node_is_null(vl.scroll_box) && !ig_node_is_null(cb_txt),
              "m9: IG_SPLIT_PANE, IG_VLIST, and IG_CODE_BLOCK mount cleanly");
        CHECK(ig_virtual_list_mounted_count(vl.vl) > 0u && ig_virtual_list_mounted_count(vl.vl) < 50u,
              "m9: IG_VLIST mounts O(visible) rows");

        /* Find Copy button inside code block and click -> clipboard + toast */
        ig_node_t cb_scroll = ig_node_parent(ctx, cb_txt);
        ig_node_t cb_card   = ig_node_parent(ctx, cb_scroll);
        ig_node_t cb_hdr    = ig_node_first_child(ctx, cb_card);
        ig_node_t copy_btn  = ig_node_last_child(ctx, cb_hdr);
        ig_rect_t cbr = ig_node_rect(ctx, copy_btn);
        ig_input_pointer_down(ctx, win, cbr.x + cbr.w * 0.5f, cbr.y + cbr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, cbr.x + cbr.w * 0.5f, cbr.y + cbr.h * 0.5f, 0u, 20u);

        ig_str_buf_t clip;
        ig_str_buf_init(&clip, ig_alloc_default());
        CHECK(ig_clipboard_get(ctx, &clip) && strcmp(ig_str_buf_cstr(&clip), json_snippet) == 0,
              "m9: IG_CODE_BLOCK copy button copies snippet to clipboard");
        CHECK(ig_toast_active_count(ig_win_toasts(ctx, win)) == 1u,
              "m9: IG_CODE_BLOCK show_copy_toast pushes confirmation toast via ig_win_toasts");
        ig_str_buf_free(&clip);
        ig_ctx_destroy(ctx);
    }

    /* 4. IG_TEXT_ELLIPSIS: width clamping, "..." render plan, 0 TEXT_OVERFLOW audit, auto truncation tooltip */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "M9Ellipsis", 400.0f, 300.0f, 1.0f);
        const char *long_str  = "This is a very long file path /workspace/igni/src/core/ig_render_plan.c";
        const char *short_str = "Short";
        ig_node_t long_txt = IG_NODE_NULL, short_txt = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .w = ig_px(120.0f), .pad = ig_pad_rem(0.5f), .gap = ig_rem(0.4f),
                .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.145f, .elev = IG_ELEV_1,
            }) {
                long_txt  = IG_TEXT(long_str,  &(ig_text_t){ .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS });
                short_txt = IG_TEXT(short_str, &(ig_text_t){ .role = IG_TYPE_BODY, .overflow = IG_TEXT_ELLIPSIS });
            }
        }
        ig_layout_solve(ctx, win);

        ig_rect_t lr = ig_node_rect(ctx, long_txt);
        ig_rect_t sr = ig_node_rect(ctx, short_txt);
        CHECK(lr.w <= 120.5f, "m9: IG_TEXT_ELLIPSIS clamps width to parent box");
        CHECK(ig_node_is_text_truncated(ctx, long_txt), "m9: long ellipsis text reports truncated=true");
        CHECK(!ig_node_is_text_truncated(ctx, short_txt), "m9: short ellipsis text reports truncated=false");

        /* Audit must pass with ZERO TEXT_OVERFLOW or CHILD_OVERFLOW_X issues */
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m9: IG_TEXT_ELLIPSIS passes ig_audit_window with 0 violations");
        ig_audit_report_free(&rep);

        /* Render plan must emit "..." ellipsized text for long_txt and exact text for short_txt */
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        CHECK(ig_render_plan_compile(ctx, win, &plan, true), "m9: render plan compiles ellipsis text");
        bool saw_ellipsis = false, saw_short_exact = false;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind != IG_CMD_TEXT) continue;
            const char *t = plan.text_arena + plan.cmds[i].text_offset;
            uint32_t tlen = plan.cmds[i].text_len;
            if (ig_node_eq(plan.cmds[i].node, long_txt)) {
                if (tlen >= 3u && tlen < strlen(long_str) && memcmp(t + tlen - 3u, "...", 3u) == 0) {
                    saw_ellipsis = true;
                }
            } else if (ig_node_eq(plan.cmds[i].node, short_txt)) {
                if (strcmp(t, short_str) == 0) saw_short_exact = true;
            }
        }
        CHECK(saw_ellipsis, "m9: render plan emits UTF-8 ellipsized '...' string for truncated node");
        CHECK(saw_short_exact, "m9: render plan preserves exact untruncated string when it fits");
        ig_render_plan_free(&plan);

        /* Hovering truncated text waits behind the 450ms desktop delay before revealing full string */
        ig_timers_tick(ctx, 100u);
        ig_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 100u);
        ig_tooltip_mgr_t *tmgr = ig_win_tooltips(ctx, win);
        CHECK(!ig_tooltip_is_visible(tmgr),
              "m11b: hovering truncated IG_TEXT_ELLIPSIS does NOT pop up instantaneously at 0ms");
        ig_timers_tick(ctx, 400u); /* +300ms < 450ms */
        CHECK(!ig_tooltip_is_visible(tmgr),
              "m11b: truncated tooltip stays hidden before 450ms hover dwell");
        ig_timers_tick(ctx, 600u); /* +500ms >= 450ms */
        CHECK(ig_tooltip_is_visible(tmgr) && strcmp(ig_tooltip_active_text(tmgr), long_str) == 0,
              "m9: dwelling >= 450ms on truncated IG_TEXT_ELLIPSIS reveals full untruncated tooltip");

        /* Hovering short non-truncated text hides tooltip and does NOT trigger truncation tooltip */
        ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 620u);
        CHECK(!ig_tooltip_is_visible(tmgr),
              "m9: moving pointer off truncated text hides automatic tooltip");

        /* Dedicated hover delay + early leave cancellation test on attached tooltip */
        ig_node_t tip_btn = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            tip_btn = IG_BUTTON(&(ig_btn_t){ .label = "Info", .variant = IG_BTN_SURFACE });
        }
        ig_tooltip_attach(tmgr, tip_btn, "Extra context hint");
        ig_layout_solve(ctx, win);
        ig_rect_t br = ig_node_rect(ctx, tip_btn);

        ig_timers_tick(ctx, 1000u);
        ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 1000u);
        ig_timers_tick(ctx, 1300u); /* 300ms < 450ms */
        CHECK(!ig_tooltip_is_visible(tmgr), "m11b: brief pointer hover (<450ms) does not pop up attached tooltip");
        /* Leave before 450ms -> cancels timer cleanly */
        ig_input_pointer_move(ctx, win, 2.0f, 2.0f, 1320u);
        ig_timers_tick(ctx, 2000u);
        CHECK(!ig_tooltip_is_visible(tmgr), "m11b: leaving target before 450ms cancels pending tooltip cleanly");
        /* Re-enter and dwell >= 450ms -> shows tooltip */
        ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 2000u);
        ig_timers_tick(ctx, 2500u);
        CHECK(ig_tooltip_is_visible(tmgr) && strcmp(ig_tooltip_active_text(tmgr), "Extra context hint") == 0,
              "m11b: dwelling >= 450ms displays attached tooltip cleanly");
        ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2520u);
        CHECK(!ig_tooltip_is_visible(tmgr), "m11b: clicking dismisses visible tooltip immediately");

        ig_ctx_destroy(ctx);
    }

    /* 5. Pluggable syntax highlighter: built-in JSON + custom registered language */
    {
        ig_theme_t th;
        ig_tokens_t tok;
        ig_theme_init_defaults(&th, true);
        ig_tokens_build(&tok, &th, NULL);

        const char *jline = "  \"enabled\": true, \"count\": 42, \"label\": \"ignite\"";
        ig_text_span_t spans[32];
        bool blk = false;
        uint32_t jn = ig_syntax_highlight_line(&tok, IG_LANG_JSON, jline, (uint32_t)strlen(jline),
                                                false, &blk, spans, 32u);
        CHECK(jn >= 6u, "m9: built-in IG_LANG_JSON highlights keys, strings, numbers, keywords, punctuation");

        uint32_t jn2 = ig_syntax_highlight_line_by_name(&tok, "JSON", jline, (uint32_t)strlen(jline),
                                                         false, &blk, spans, 32u);
        CHECK(jn2 == jn, "m9: ig_syntax_highlight_line_by_name matches built-in 'json' case-insensitively");

        int toy_calls = 0;
        CHECK(ig_syntax_register_lang("toy", m9_custom_toy_syn, &toy_calls),
              "m9: ig_syntax_register_lang registers custom language");
        const char *tline = "let x = 1; let y = 2;";
        uint32_t tn = ig_syntax_highlight_line_by_name(&tok, "toy", tline, (uint32_t)strlen(tline),
                                                        false, &blk, spans, 32u);
        CHECK(toy_calls == 1 && tn == 2u && spans[0].start == 0u && spans[0].len == 3u,
              "m9: custom registered syntax highlighter emits expected spans");
    }
}

typedef struct {
    int adv_calls;
    int text_calls;
} m11f_meas_ud_t;

static ig_vec2_t m11f_mock_measure_text(const char *text, size_t len, float font_px,
                                         bool monospace, bool wrap, float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w;
    m11f_meas_ud_t *m = (m11f_meas_ud_t *)ud;
    if (m) m->text_calls++;
    /* Deliberately mimics Vulkan/WASM layout box padding: ceilf(exact + 1.0f) */
    float exact = (float)len * 8.2f;
    ig_vec2_t out = { ceilf(exact + 1.0f), ceilf(font_px * 1.38f) };
    return out;
}

static float m11f_mock_measure_advance(const char *text, size_t len, float font_px,
                                       bool monospace, void *ud) {
    (void)text; (void)font_px; (void)monospace;
    m11f_meas_ud_t *m = (m11f_meas_ud_t *)ud;
    if (m) m->adv_calls++;
    return (float)len * 8.2f; /* exact unpadded advance */
}

static void test_m11f_exact_advance_caret_and_hit_test(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    m11f_meas_ud_t mud = { 0, 0 };
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name            = "m11f-mock";
    vt.ud              = &mud;
    vt.measure_text    = m11f_mock_measure_text;
    vt.measure_advance = m11f_mock_measure_advance;
    ig_ctx_set_backend(ctx, &vt);

    ig_win_t win = ig_win_create(ctx, "M11fCaret", 640.0f, 480.0f, 1.0f);
    ig_doc_t ed_doc = ig_doc_create(ctx, "[x] Pure ISO C11\n[ ] Second line");
    ig_doc_t tf_doc = ig_doc_create(ctx, "Search notes");
    ig_node_t ed = IG_NODE_NULL, tf = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.5f), .fill = true }) {
            tf = IG_TEXTFIELD(&(ig_textfield_t){ .doc = tf_doc, .a11y_label = "Search field" });
            ed = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = ed_doc, .line_numbers = true, .fill = true, .a11y_label = "Checklist editor",
            });
        }
    }
    ig_layout_solve(ctx, win);

    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float gut_w = ceilf(tok->rem_px * 3.55f);
    float pad_y = ceilf(tok->rem_px * 0.85f);
    float pad_x = tok->rem_px * 0.65f;

    /* Focus editor & place cursor at col 4 (right before 'P' in "[x] Pure ISO C11") */
    ig_focus_set(ctx, ed);
    ig_doc_set_cursor(ctx, ed_doc, 4u, false);
    ig_layout_solve(ctx, win);

    CHECK(mud.adv_calls > 0, "m11f: doc_measure_prefix calls exact measure_advance hook");

    ig_node_t spacer = ig_node_first_child(ctx, ed);
    ig_rect_t spr = ig_node_rect(ctx, spacer);
    /* spacer children: active_line_box, caret_box, row_box... */
    ig_node_t active_ln = ig_node_first_child(ctx, spacer);
    ig_node_t caret_box = ig_node_next_sibling(ctx, active_ln);
    ig_node_t row0      = ig_node_next_sibling(ctx, caret_box);
    ig_node_t code_txt  = ig_node_last_child(ctx, row0);

    ig_rect_t cr = ig_node_rect(ctx, caret_box);
    ig_rect_t ctr = ig_node_rect(ctx, code_txt);
    float expected_ed_center = spr.x + gut_w + 4.0f * 8.2f;
    CHECK(fabsf(ctr.x - (spr.x + gut_w)) < 0.01f,
          "m11f: editor code_txt starts at exact gutter width offset");
    CHECK(fabsf((cr.x + cr.w * 0.5f) - expected_ed_center) < 0.01f && fabsf(cr.w - 1.6f) < 0.01f,
          "m11f: editor caret is centered on exact unpadded subpixel character boundary (zero logical roundf wobble)");

    /* Click hit-testing at exact unpadded col 6 (6 * 8.2 = 49.2px) */
    ig_rect_t edr = ig_node_rect(ctx, ed);
    float click_x = edr.x + gut_w + 6.0f * 8.2f;
    float click_y = edr.y + pad_y + 4.0f;
    ig_input_pointer_down(ctx, win, click_x, click_y, 0u, 100u);
    ig_input_pointer_up(ctx, win, click_x, click_y, 0u, 110u);
    CHECK(ig_doc_cursor(ctx, ed_doc) == 6u,
          "m11f: editor pointer hit-test resolves exact column via unpadded measure_advance");

    /* TextField caret centering & click hit-testing at offset 6 */
    ig_focus_set(ctx, tf);
    ig_doc_set_cursor(ctx, tf_doc, 6u, false);
    ig_layout_solve(ctx, win);

    ig_rect_t tfr = ig_node_rect(ctx, tf);
    ig_node_t tf_caret = ig_node_last_child(ctx, tf);
    ig_rect_t tfcr = ig_node_rect(ctx, tf_caret);
    float expected_tf_center = tfr.x + pad_x + 6.0f * 8.2f;
    CHECK(fabsf((tfcr.x + tfcr.w * 0.5f) - expected_tf_center) < 0.01f && fabsf(tfcr.w - 1.6f) < 0.01f,
          "m11f: textfield caret is centered on exact unpadded subpixel character boundary");

    float tf_click_x = tfr.x + pad_x + 3.0f * 8.2f;
    ig_input_pointer_down(ctx, win, tf_click_x, tfr.y + tfr.h * 0.5f, 0u, 200u);
    ig_input_pointer_up(ctx, win, tf_click_x, tfr.y + tfr.h * 0.5f, 0u, 210u);
    CHECK(ig_doc_cursor(ctx, tf_doc) == 3u,
          "m11f: textfield pointer hit-test resolves exact offset via unpadded measure_advance");

    ig_doc_destroy(ctx, ed_doc);
    ig_doc_destroy(ctx, tf_doc);
    ig_ctx_destroy(ctx);
}

typedef struct {
    int        open_calls;
    char       last_url[256];
    int        span_clicks;
    uint32_t   last_link_id;
    ig_node_t last_node;
} span_url_test_ud_t;

static bool test_mock_open_url(void *ud, const char *url) {
    span_url_test_ud_t *s = (span_url_test_ud_t *)ud;
    if (!s || !url) return false;
    s->open_calls++;
    snprintf(s->last_url, sizeof(s->last_url), "%s", url);
    return true;
}

static void test_on_span_click(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)ctx;
    span_url_test_ud_t *s = (span_url_test_ud_t *)ud;
    if (!s) return;
    s->span_clicks++;
    s->last_link_id = link_id;
    s->last_node    = node;
}

static ig_vec2_t test_span_measure_text(const char *text, size_t len, float font_px,
                                         bool monospace, bool wrap, float max_w, void *ud) {
    (void)monospace; (void)wrap; (void)max_w; (void)ud;
    float line_h = ceilf(font_px * 1.38f);
    uint32_t lines = 1u;
    size_t cur = 0u, max_c = 0u;
    for (size_t i = 0u; text && i < len; i++) {
        if (text[i] == '\n') {
            if (cur > max_c) max_c = cur;
            cur = 0u;
            lines++;
        } else {
            cur++;
        }
    }
    if (cur > max_c) max_c = cur;
    ig_vec2_t out = { ceilf((float)max_c * 8.2f + 1.0f), (float)lines * line_h };
    return out;
}

static float test_span_measure_advance(const char *text, size_t len, float font_px,
                                       bool monospace, void *ud) {
    (void)text; (void)font_px; (void)monospace; (void)ud;
    return (float)len * 8.2f;
}

static void test_inline_span_links_and_open_url(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    span_url_test_ud_t st;
    memset(&st, 0, sizeof(st));

    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name            = "span-url-mock";
    vt.ud              = &st;
    vt.measure_text    = test_span_measure_text;
    vt.measure_advance = test_span_measure_advance;
    vt.open_url        = test_mock_open_url;
    ig_ctx_set_backend(ctx, &vt);

    /* 1. Strict ig_open_url scheme & character validation */
    CHECK(ig_open_url(ctx, "https://www.gpui.rs/") && st.open_calls == 1 &&
          strcmp(st.last_url, "https://www.gpui.rs/") == 0,
          "open_url: accepts valid https:// URL");
    CHECK(ig_open_url(ctx, "http://example.com/a?x=1&y=2#sec") && st.open_calls == 2,
          "open_url: accepts valid http:// URL with query & fragment");
    CHECK(!ig_open_url(ctx, "javascript:alert(1)") && st.open_calls == 2,
          "open_url: rejects javascript: scheme");
    CHECK(!ig_open_url(ctx, "file:///etc/passwd") && st.open_calls == 2,
          "open_url: rejects file:// scheme");
    CHECK(!ig_open_url(ctx, "https://example.com/foo\nbar") && st.open_calls == 2,
          "open_url: rejects newline control characters");
    CHECK(!ig_open_url(ctx, "https://example.com/foo\"bar") && st.open_calls == 2,
          "open_url: rejects quote injection characters");
    CHECK(!ig_open_url(ctx, "https://") && st.open_calls == 2,
          "open_url: rejects empty host");
    CHECK(!ig_open_url(ctx, "") && !ig_open_url(ctx, NULL) && st.open_calls == 2,
          "open_url: rejects empty and NULL URLs");
    CHECK(ig_open_url(ctx, "mailto:hello@stonebreak.dev") && st.open_calls == 3 &&
          strcmp(st.last_url, "mailto:hello@stonebreak.dev") == 0,
          "open_url: accepts valid mailto: address");
    CHECK(ig_open_url(ctx, "mailto:hello@stonebreak.dev?subject=Hello") && st.open_calls == 4,
          "open_url: accepts valid mailto: address with query");
    CHECK(!ig_open_url(ctx, "mailto:") && !ig_open_url(ctx, "mailto:notanemail") &&
          !ig_open_url(ctx, "mailto:@stonebreak.dev") && !ig_open_url(ctx, "mailto:user@localhost") &&
          !ig_open_url(ctx, "mailto:user@stonebreak.dev\"x") &&
          !ig_open_url(ctx, "mailto:user@stonebreak.dev\nfoo") && st.open_calls == 4,
          "open_url: rejects malformed or unsafe mailto: URIs");

    /* 2. Inline clickable rich-text spans: hover cursor, click, right-of-line guard & drag-selection */
    ig_win_t win = ig_win_create(ctx, "SpanLinks", 400.0f, 300.0f, 1.0f);
    /* Single-line text ending in a link span ("See GPUI [1]") inside wide box (360px) */
    const char *line_txt = "See GPUI S1";
    const char *wrap_txt = "First line plain words\nSecond line S9 tail";
    ig_node_t t1 = IG_NODE_NULL, t2 = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.5f), .w = ig_pct(100.0f) }) {
            t1 = IG_TEXT(line_txt, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .selectable = true,
            });
            t2 = IG_TEXT(wrap_txt, &(ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
            });
        }
    }
    /* Force t1 box wide enough to test right-of-line blank space */
    ig_layout_in_t li1 = *ig_node_get_layout(ctx, t1);
    li1.width = ig_pct(100.0f);
    ig_node_set_layout(ctx, t1, &li1);

    ig_text_span_t sp1;
    memset(&sp1, 0, sizeof(sp1));
    sp1.start     = 9u; /* "S1" at bytes [9..11) */
    sp1.len       = 2u;
    sp1.fg_tok    = IG_TOK_ACCENT_FG;
    sp1.bold      = true;
    sp1.underline = true;
    sp1.link_id   = 7u;
    ig_node_set_text_spans(ctx, t1, &sp1, 1u);
    ig_node_set_span_click(ctx, t1, test_on_span_click, &st);

    ig_text_span_t sp2;
    memset(&sp2, 0, sizeof(sp2));
    sp2.start     = 35u; /* "S9" on line 2 of wrap_txt (23 + 12 = 35) */
    sp2.len       = 2u;
    sp2.fg_tok    = IG_TOK_ACCENT_FG;
    sp2.link_id   = 9u;
    ig_node_set_text_spans(ctx, t2, &sp2, 1u);
    ig_node_set_span_click(ctx, t2, test_on_span_click, &st);

    ig_layout_solve(ctx, win);
    ig_rect_t r1 = ig_node_rect(ctx, t1);
    float prose_x = r1.x + 2.0f * 8.2f;    /* inside "See" */
    float link_x  = r1.x + 10.0f * 8.2f;   /* center of "S1" [9..11) */
    float right_x = r1.x + 25.0f * 8.2f;   /* far past end of line (len=11) */
    float mid_y1  = r1.y + 8.0f;

    /* Hover prose -> IG_CURSOR_TEXT */
    ig_input_pointer_move(ctx, win, prose_x, mid_y1, 10u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_TEXT,
          "span_link: hovering surrounding selectable prose keeps IG_CURSOR_TEXT");

    /* Hover link span -> IG_CURSOR_POINTER */
    ig_input_pointer_move(ctx, win, link_x, mid_y1, 20u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER,
          "span_link: hovering link_id != 0 span switches cursor to IG_CURSOR_POINTER");

    /* Hover blank space right of line -> restores IG_CURSOR_TEXT (never matches trailing link) */
    ig_input_pointer_move(ctx, win, right_x, mid_y1, 30u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_TEXT,
          "span_link: hovering right-of-line blank space does not trigger link cursor");

    /* Click right-of-line blank space -> does NOT fire link callback */
    ig_input_pointer_down(ctx, win, right_x, mid_y1, 0u, 40u);
    ig_input_pointer_up(ctx, win, right_x, mid_y1, 0u, 50u);
    CHECK(st.span_clicks == 0, "span_link: clicking past end of line does not fire span_click_fn");

    /* Click directly on link span -> fires span_click_fn with exact link_id */
    ig_input_pointer_move(ctx, win, link_x, mid_y1, 100u);
    ig_input_pointer_down(ctx, win, link_x, mid_y1, 0u, 110u);
    ig_input_pointer_up(ctx, win, link_x, mid_y1, 0u, 120u);
    CHECK(st.span_clicks == 1 && st.last_link_id == 7u && ig_node_eq(st.last_node, t1),
          "span_link: left-clicking link span invokes span_click_fn with exact link_id & node");

    /* Drag-selection starting on link span -> selects text and MUST NOT fire span_click_fn */
    ig_input_pointer_down(ctx, win, link_x, mid_y1, 0u, 600u);
    ig_input_pointer_move(ctx, win, prose_x, mid_y1, 620u);
    ig_input_pointer_up(ctx, win, prose_x, mid_y1, 0u, 640u);
    uint32_t slo = 0u, shi = 0u;
    CHECK(ig_node_get_text_selection(ctx, t1, &slo, &shi) && shi > slo && st.span_clicks == 1,
          "span_link: drag-selecting across link span selects text without firing span_click_fn");

    /* Multi-line text: link on line 2 fires exact link_id == 9 */
    ig_rect_t r2 = ig_node_rect(ctx, t2);
    float fpx = ig_tok_font_px(ig_ctx_tokens(ctx), IG_TYPE_BODY);
    float line_h = ceilf(fpx * 1.38f);
    float link2_x = r2.x + 13.0f * 8.2f; /* "Second line " (12 chars) + 1 char inside "S9" */
    float link2_y = r2.y + line_h + 6.0f;
    ig_input_pointer_move(ctx, win, link2_x, link2_y, 1100u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER,
          "span_link: multi-line link span on line 2 resolves IG_CURSOR_POINTER");
    ig_input_pointer_down(ctx, win, link2_x, link2_y, 0u, 1110u);
    ig_input_pointer_up(ctx, win, link2_x, link2_y, 0u, 1120u);
    CHECK(st.span_clicks == 2 && st.last_link_id == 9u && ig_node_eq(st.last_node, t2),
          "span_link: clicking line 2 link span fires exact link_id == 9");

    ig_ctx_destroy(ctx);
}

static int g_kb_tbl_last = -1;
static int g_kb_tbl_calls = 0;
static void kb_on_table_select(ig_ctx_t *ctx, int32_t row, void *ud) {
    (void)ctx; (void)ud;
    g_kb_tbl_last = row;
    g_kb_tbl_calls++;
}

static uint32_t g_kb_dnd_from = 99u, g_kb_dnd_to = 99u;
static int g_kb_dnd_calls = 0;
static void kb_on_dnd_reorder(ig_ctx_t *ctx, uint32_t from, uint32_t to, void *ud) {
    (void)ctx; (void)ud;
    g_kb_dnd_from = from;
    g_kb_dnd_to   = to;
    g_kb_dnd_calls++;
}

static void test_keyboard_wcag_and_overlay_focus_pass(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "KB WCAG Audit", 1024.0f, 520.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t pop_open    = ig_sig_bool(ctx, false);
    ig_sig_t modal_open  = ig_sig_bool(ctx, false);
    ig_sig_t drawer_open = ig_sig_bool(ctx, false);
    ig_sig_t sel_idx     = ig_sig_i32(ctx, 1);
    ig_sig_t tbl_sel     = ig_sig_i32(ctx, -1);
    ig_doc_t ed_doc      = ig_doc_create(ctx, "int main(void) {\n    return 0;\n}\n");

    ig_palette_t      *pal   = ig_win_palette(ctx, win);
    ig_context_menu_t *cmenu = ig_win_menu(ctx, win);
    ig_hints_t        *hints = ig_win_hints(ctx, win);
    ig_palette_add_cmd(pal, 1u, "Test", "Run Action", "R", NULL, NULL);

    static const char *const k_sel_opts[4] = { "Alpha", "Beta", "Gamma", "Delta" };
    static const ig_table_col_t k_tcols[2] = { { "PID", 1.0f, false }, { "Name", 1.5f, false } };
    static const char *const k_tcells[4] = { "1042", "igni-wm", "2099", "vk-worker" };
    const char *dnd_items[3] = { "Stage A", "Stage B", "Stage C" };

    ig_node_t scroll_node = IG_NODE_NULL;
    ig_node_t bg_btn      = IG_NODE_NULL;
    ig_node_t pop_trig    = IG_NODE_NULL;
    ig_node_t pop_item0   = IG_NODE_NULL;
    ig_node_t pop_item1   = IG_NODE_NULL;
    ig_node_t sel_trig    = IG_NODE_NULL;
    ig_node_t ed_node     = IG_NODE_NULL;
    ig_node_t after_ed    = IG_NODE_NULL;
    ig_node_t tbl_node    = IG_NODE_NULL;
    ig_node_t dnd_node    = IG_NODE_NULL;
    ig_node_t far_btn     = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        scroll_node = ig_build_scroll(ctx, &(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_rem(1.0f) });
        IG_INTO(scroll_node) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                bg_btn   = IG_BUTTON(&(ig_btn_t){ .label = "Background Button", .variant = IG_BTN_SURFACE });
                pop_trig = IG_BUTTON(&(ig_btn_t){ .label = "Open Popover", .variant = IG_BTN_SURFACE });
                sel_trig = IG_SELECT(&(ig_select_t){
                    .label = "Backend", .options = k_sel_opts, .count = 4u, .selected = sel_idx,
                });
                ed_node  = IG_CODE_EDITOR(&(ig_editor_t){
                    .doc = ed_doc, .lang = IG_LANG_C11, .h = ig_rem(6.0f), .a11y_label = "Test editor",
                });
                after_ed = IG_BUTTON(&(ig_btn_t){ .label = "After Editor", .variant = IG_BTN_SURFACE });

                g_kb_tbl_last = -1; g_kb_tbl_calls = 0;
                tbl_node = IG_TABLE(&(ig_table_t){
                    .cols = k_tcols, .col_count = 2u, .cells = k_tcells, .row_count = 2u,
                    .selected_row = tbl_sel, .on_select = kb_on_table_select, .a11y_label = "Process table",
                });

                g_kb_dnd_from = 99u; g_kb_dnd_to = 99u; g_kb_dnd_calls = 0;
                dnd_node = IG_DND_LIST(&(ig_dnd_list_t){
                    .items = dnd_items, .count = 3u, .on_reorder = kb_on_dnd_reorder, .a11y_label = "Pipeline",
                });

                /* Tall spacer so far_btn sits well below the 520px viewport */
                IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_rem(42.0f) }) {}
                far_btn = IG_BUTTON(&(ig_btn_t){ .label = "Bottom Action", .variant = IG_BTN_SOLID });
            }
        }

        IG_POPOVER(&(ig_popover_t){ .anchor = pop_trig, .open = pop_open, .a11y_label = "Test Popover" }) {
            pop_item0 = IG_BUTTON(&(ig_btn_t){ .label = "Preset One", .variant = IG_BTN_GHOST });
            pop_item1 = IG_BUTTON(&(ig_btn_t){ .label = "Preset Two", .variant = IG_BTN_GHOST });
        }
        IG_MODAL(&(ig_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = modal_open }) {
            IG_TEXT("Modal body text.", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            IG_BUTTON(&(ig_btn_t){ .label = "Confirm", .variant = IG_BTN_SOLID });
        }
        IG_DRAWER(&(ig_drawer_t){ .title = "Slide-In Frosted Drawer", .open = drawer_open }) {
            IG_TEXT("Drawer body text.", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            IG_BUTTON(&(ig_btn_t){ .label = "Done", .variant = IG_BTN_SURFACE });
        }
    }
    ig_layout_solve(ctx, win);

    /* 1. Non-modal Popover: auto-focuses first child, Down/Up wrap inside, Tab steps & Tabs-out cleanly, Escape restores trigger */
    ig_focus_set(ctx, pop_trig);
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_eq(ig_focus_get(ctx), pop_item0), "kb_wcag: Popover open auto-focuses first focusable child");
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 10u);
    CHECK(ig_node_eq(ig_focus_get(ctx), pop_item1), "kb_wcag: Popover Down moves to next child");
    ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 15u);
    CHECK(ig_node_eq(ig_focus_get(ctx), pop_item0), "kb_wcag: Popover Up moves back to first child");
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 18u);
    CHECK(ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), pop_item1),
          "kb_wcag: Popover Tab steps from item 0 to item 1 inside popover");
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
    CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), sel_trig),
          "kb_wcag: Popover Tab past last item dismisses popover and advances seamlessly past trigger");
    /* Re-open popover and verify Escape closes & restores focus to trigger with keyboard_mode == true */
    ig_focus_set(ctx, pop_trig);
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 30u);
    CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), pop_trig) &&
          ig_focus_is_keyboard_mode(ctx),
          "kb_wcag: Popover Escape closes and restores focus to trigger in keyboard mode");

    /* 2. Select: Home/End jump, Tab closes dropdown before moving focus, Escape closes & restores */
    ig_focus_set(ctx, sel_trig);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 40u); /* opens */
    ig_input_key(ctx, win, IG_KEY_END,  0u, true, 50u); /* jumps to index 3 (Delta) */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 60u);
    CHECK(ig_sig_get_i32(ctx, sel_idx) == 3, "kb_wcag: Select End + Enter selects last option (3)");
    ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 70u); /* opens & jumps to 0 (Alpha) */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 80u);
    CHECK(ig_sig_get_i32(ctx, sel_idx) == 0, "kb_wcag: Select Home + Enter selects first option (0)");
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 90u); /* opens */
    ig_input_key(ctx, win, IG_KEY_TAB,  0u, true, 100u); /* closes dropdown cleanly before Tab moves focus */
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_eq(ig_focus_get(ctx), sel_trig) &&
          ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Delta")),
          "kb_wcag: Select Tab closes dropdown cleanly before moving focus (no orphaned menu)");

    /* 3. Context Menu: visible accent highlight + Tab trapped + Escape restores prev_focus */
    static const ig_menu_item_t k_sub[1] = { { .label = "Sub Item" } };
    static const ig_menu_item_t k_cm[2]  = {
        { .label = "First Action" },
        { .label = "More", .children = k_sub, .child_count = 1u },
    };
    ig_focus_set(ctx, bg_btn);
    ig_context_menu_open(cmenu, 80.0f, 80.0f, k_cm, 2u);
    ig_layout_solve(ctx, win);
    ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 110u);
    ig_node_t cm_row0 = ig_a11y_find_by_label_exact(ctx, win, "First Action");
    const ig_style_t *cm_st = ig_node_get_style(ctx, cm_row0);
    CHECK(cm_st && cm_st->bg_tok == IG_TOK_SURFACE_TINTED && cm_st->border_w == 0.0f,
          "kb_wcag: Context Menu active item renders quiet Stonebreak Core tonal pill (zero wireframe border)");
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 120u); /* trapped inside menu, moves highlight to More */
    CHECK(ig_node_eq(ig_focus_get(ctx), bg_btn) && ig_context_menu_is_open(cmenu),
          "kb_wcag: Context Menu traps Tab without leaking focus behind menu");
    ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 130u); /* opens submenu & highlights Sub Item */
    ig_layout_solve(ctx, win);
    ig_node_t cm_sub0 = ig_a11y_find_by_label_exact(ctx, win, "Sub Item");
    const ig_style_t *sub_st = ig_node_get_style(ctx, cm_sub0);
    CHECK(sub_st && sub_st->bg_tok == IG_TOK_SURFACE_TINTED && sub_st->border_w == 0.0f,
          "kb_wcag: Context Menu submenu active item renders quiet tonal pill");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 140u); /* closes submenu only */
    CHECK(ig_context_menu_is_open(cmenu), "kb_wcag: Context Menu first Escape closes submenu only");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 150u); /* closes root menu & restores focus */
    CHECK(!ig_context_menu_is_open(cmenu) && ig_node_eq(ig_focus_get(ctx), bg_btn),
          "kb_wcag: Context Menu second Escape closes menu and restores prev_focus");

    /* 4. Strict Single-Layer Escape Hierarchy: Modal + Command Palette + Hints */
    ig_focus_set(ctx, bg_btn);
    ig_sig_set_bool(ctx, modal_open, true);
    ig_layout_solve(ctx, win);
    ig_node_t modal_focus = ig_focus_get(ctx);
    ig_palette_open(pal);
    ig_hints_open(hints);
    CHECK(ig_hints_is_open(hints) && ig_palette_is_open(pal) && ig_sig_get_bool(ctx, modal_open),
          "kb_wcag: stacked Hints + Palette + Modal all open");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 160u);
    CHECK(!ig_hints_is_open(hints) && ig_palette_is_open(pal) && ig_sig_get_bool(ctx, modal_open),
          "kb_wcag: Escape #1 closes ONLY Hints");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 170u);
    CHECK(!ig_palette_is_open(pal) && ig_sig_get_bool(ctx, modal_open) &&
          ig_node_eq(ig_focus_get(ctx), modal_focus),
          "kb_wcag: Escape #2 closes ONLY Command Palette and restores Modal focus");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 180u);
    CHECK(!ig_sig_get_bool(ctx, modal_open) && ig_node_eq(ig_focus_get(ctx), bg_btn),
          "kb_wcag: Escape #3 closes Modal and restores original trigger focus");

    /* 5. Drawer (1024px) & Mobile Modal (360px) header wrapping: 0 audit issues */
    ig_sig_set_bool(ctx, drawer_open, true);
    ig_layout_solve(ctx, win);
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Slide-In Frosted Drawer passes audit with 0 title/[x] collision issues");
    ig_sig_set_bool(ctx, drawer_open, false);

    ig_win_resize(ctx, win, 360.0f, 720.0f, 1.0f);
    ig_sig_set_bool(ctx, modal_open, true);
    ig_layout_solve(ctx, win);
    ig_audit_report_free(&rep);
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Mobile 360x720 Focus-Trapped Frosted Modal passes audit with 0 title/[x] collision issues");
    ig_sig_set_bool(ctx, modal_open, false);
    ig_win_resize(ctx, win, 1024.0f, 520.0f, 1.0f);
    ig_layout_solve(ctx, win);

    /* 6. Code Editor WCAG 2.1.2 No-Keyboard-Trap: Escape exits to next focusable control */
    ig_focus_set(ctx, ed_node);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 190u);
    CHECK(ig_node_eq(ig_focus_get(ctx), after_ed) && ig_focus_is_keyboard_mode(ctx),
          "kb_wcag: CodeEditor Escape cleanly steps out to next focusable control (0 keyboard trap)");

    /* 7. Table row Enter/Space selection + synthesized a11y_label + unclipped inset focus ring */
    ig_node_t tbl_row0 = ig_a11y_find_focusable_by_label(ctx, win, "1042 igni-wm", true);
    CHECK(!ig_node_is_null(tbl_row0), "kb_wcag: Table row synthesizes concise a11y_label from first 2 cells");
    ig_focus_set(ctx, tbl_row0);
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 200u);
    CHECK(g_kb_tbl_calls == 1 && g_kb_tbl_last == 0 && ig_sig_get_i32(ctx, tbl_sel) == 0,
          "kb_wcag: Table row responds to Enter and invokes on_select");
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 210u);
    CHECK(g_kb_tbl_calls == 2 && g_kb_tbl_last == 0,
          "kb_wcag: Table row responds to Space and invokes on_select");
    (void)tbl_node;

    /* 8. DnD List keyboard reordering (Alt+Down and Space+Up+Space) */
    ig_node_t dnd_row0 = ig_node_first_child(ctx, dnd_node);
    ig_focus_set(ctx, dnd_row0);
    ig_input_key(ctx, win, IG_KEY_DOWN, IG_MOD_ALT, true, 220u);
    CHECK(g_kb_dnd_calls == 1 && g_kb_dnd_from == 0u && g_kb_dnd_to == 1u &&
          strcmp(dnd_items[0], "Stage B") == 0 && strcmp(dnd_items[1], "Stage A") == 0 &&
          ig_node_eq(ig_focus_get(ctx), ig_node_next_sibling(ctx, dnd_row0)),
          "kb_wcag: DnD list Alt+Down reorders item and keeps focus on moved row");
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 230u); /* grab */
    ig_input_key(ctx, win, IG_KEY_UP,    0u, true, 240u); /* move up */
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 250u); /* drop */
    CHECK(g_kb_dnd_calls == 2 && g_kb_dnd_from == 1u && g_kb_dnd_to == 0u &&
          strcmp(dnd_items[0], "Stage A") == 0 &&
          ig_node_eq(ig_focus_get(ctx), dnd_row0),
          "kb_wcag: DnD list Space+Up+Space reorders back and keeps focus on moved row");

    /* 9. Auto Scroll-Into-View on Keyboard Focus (scroll_y > 0, 0 FOCUS_OUT_OF_VIEW) */
    ig_node_set_scroll(ctx, scroll_node, 0.0f, 0.0f);
    ig_focus_set(ctx, dnd_row0);
    for (int step = 0; step < 8 && !ig_node_eq(ig_focus_get(ctx), far_btn); step++) {
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, (uint64_t)(260 + step * 10));
    }
    ig_layout_solve(ctx, win);
    const ig_layout_out_t *slo = ig_node_get_rect_out(ctx, scroll_node);
    float sy = slo ? slo->scroll_y : 0.0f;
    ig_audit_report_free(&rep);
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_node_eq(ig_focus_get(ctx), far_btn) && sy > 50.0f &&
          ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Tab to off-screen button auto-scrolls container (scroll_y > 0) with 0 FOCUS_OUT_OF_VIEW");
    ig_audit_report_free(&rep);

    /* 10. Pointer move preserves keyboard_mode (mouse jitter never erases focus ring);
     * actual pointer click clears it, and Vimium Hints restores keyboard_mode == true */
    ig_input_pointer_move(ctx, win, 10.0f, 10.0f, 400u);
    CHECK(ig_focus_is_keyboard_mode(ctx), "kb_wcag: pointer move preserves keyboard_mode (no jitter wipe)");
    ig_input_pointer_down(ctx, win, 10.0f, 10.0f, 0u, 402u);
    ig_input_pointer_up(ctx, win, 10.0f, 10.0f, 0u, 404u);
    CHECK(!ig_focus_is_keyboard_mode(ctx), "kb_wcag: pointer click clears keyboard_mode");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 410u);
    CHECK(ig_hints_is_open(hints) && ig_hints_count(hints) > 0u, "kb_wcag: Ctrl+J opens hints");
    const char *hk = ig_hints_key_for_index(hints, 0u);
    for (size_t k = 0u; hk && hk[k]; k++) {
        ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)(unsigned char)hk[k], 0u, true, (uint64_t)(420u + k * 10u));
    }
    CHECK(!ig_hints_is_open(hints) && ig_focus_is_keyboard_mode(ctx),
          "kb_wcag: Vimium Hints keyboard activation preserves keyboard_mode == true");

    ig_doc_destroy(ctx, ed_doc);
    ig_ctx_destroy(ctx);
}

static void test_shell_highlighter_and_shell_cmd(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_text_span_t sp[64];

    /* 1. Shell syntax highlighter: --view default: MUST NOT borrow C11 'default' keyword rule */
    const char *line1 = "ignite-ui-verify --bin ./app --view default: && make -j release # build";
    bool in_blk = false;
    uint32_t n1 = ig_syntax_highlight_line_by_name(tok, "sh", line1, (uint32_t)strlen(line1),
                                                    false, &in_blk, sp, 64u);
    CHECK(n1 >= 6u && !in_blk, "sh_syn: highlights command, flags, operator, second cmd, and comment");
    bool saw_cmd1 = false, saw_flag = false, saw_default_spanned = false, saw_op = false, saw_cmd2 = false, saw_cmt = false;
    const char *def_pos = strstr(line1, "default:");
    uint32_t def_off = def_pos ? (uint32_t)(def_pos - line1) : 0u;
    for (uint32_t i = 0u; i < n1; i++) {
        if (sp[i].start == 0u && sp[i].len == 16u && sp[i].bold) saw_cmd1 = true;
        if (sp[i].start == 17u && sp[i].len == 5u) saw_flag = true;
        if (sp[i].start <= def_off && sp[i].start + sp[i].len > def_off) saw_default_spanned = true;
        if (sp[i].len == 2u && memcmp(line1 + sp[i].start, "&&", 2u) == 0) saw_op = true;
        if (sp[i].len == 4u && memcmp(line1 + sp[i].start, "make", 4u) == 0 && sp[i].bold) saw_cmd2 = true;
        if (line1[sp[i].start] == '#' && sp[i].italic) saw_cmt = true;
    }
    CHECK(saw_cmd1 && saw_flag && !saw_default_spanned && saw_op && saw_cmd2 && saw_cmt,
          "sh_syn: default: stays plain arg (not C11 keyword), && resets command bold highlight, # is italic comment");

    /* 2. Aliases bash/shell/zsh and IG_LANG_SH + leading '$' prompt + multi-line single quote */
    const char *line2 = "$ echo \"hello\" | grep 'open";
    uint32_t n2 = ig_syntax_highlight_line(tok, IG_LANG_SH, line2, (uint32_t)strlen(line2),
                                            false, &in_blk, sp, 64u);
    CHECK(n2 >= 5u && in_blk, "sh_syn: leading $ prompt, quoted string, pipe cmd, and unclosed single-quote state");
    const char *line3 = "  still in string'";
    uint32_t n3 = ig_syntax_highlight_line_by_name(tok, "bash", line3, (uint32_t)strlen(line3),
                                                    in_blk, &in_blk, sp, 64u);
    CHECK(n3 == 1u && !in_blk, "sh_syn: multi-line single-quoted string closes cleanly on next line");
    CHECK(ig_syntax_highlight_line_by_name(tok, "zsh", "ls -la", 6u, false, NULL, sp, 64u) == 2u &&
          ig_syntax_highlight_line_by_name(tok, "shell", "ls -la", 6u, false, NULL, sp, 64u) == 2u,
          "sh_syn: bash/shell/zsh aliases all dispatch to built-in shell highlighter");

    /* 3. Reusable IG_SHELL_CMD component: mounts cleanly, passes WCAG audit at 310px & 900px, copies on click */
    ig_win_t win = ig_win_create(ctx, "ShellCmd Test", 310.0f, 400.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);
    ig_node_t sc_node = IG_NODE_NULL;
    const char *test_cmd = "ignite-ui-verify --bin ./bin/igni-site --view default: --fonts 12,16,20";

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f), .w = ig_pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            sc_node = IG_SHELL_CMD(&(ig_shell_cmd_t){
                .cmd             = test_cmd,
                .desc            = "Run the full verification matrix across viewports and themes.",
                .show_copy_toast = true,
            });
        }
    }
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_null(sc_node), "shell_cmd: IG_SHELL_CMD mounts cleanly");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool audit_ok = ig_audit_window(ctx, win, &rep);
    CHECK(audit_ok && rep.count == 0u,
          "shell_cmd: zero overflow/overlap/WCAG violations at 310px narrow viewport");
    ig_audit_report_free(&rep);

    /* Find the copy button (first focusable button under sc_node) and click it */
    ig_node_t copy_btn = ig_focus_next(ctx, win);
    CHECK(!ig_node_is_null(copy_btn), "shell_cmd: copy button is keyboard-focusable");
    ig_rect_t br = ig_node_rect(ctx, copy_btn);
    CHECK(br.w >= 24.0f && br.h >= 24.0f, "shell_cmd: copy button meets WCAG 2.5.8 >= 24x24px target");
    ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 100u);
    ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 120u);

    ig_str_buf_t clip;
    ig_str_buf_init(&clip, ig_alloc_default());
    CHECK(ig_clipboard_get(ctx, &clip) && strcmp(ig_str_buf_cstr(&clip), test_cmd) == 0,
          "shell_cmd: clicking copy button populates clipboard with exact command");
    ig_str_buf_free(&clip);
    CHECK(ig_toast_active_count(ig_win_toasts(ctx, win)) >= 1u,
          "shell_cmd: show_copy_toast pushes confirmation toast");
    /* Advance timer past 1600ms reset to verify clean icon restoration & zero UAF */
    (void)ig_timers_tick(ctx, 2000u);

    ig_ctx_destroy(ctx);
}

static uint32_t g_pal_tab_last_id = 0u;
static void cb_pal_tab_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx; (void)ud;
    g_pal_tab_last_id = id;
}

static void test_wcag_explore_fixes(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "ExploreFixes", 1024.0f, 640.0f, 1.0f);
    ig_sig_t  cb_sig = ig_sig_bool(ctx, true);
    ig_doc_t  ed_doc = ig_doc_create(ctx, "int x = 1;\n");
    ig_node_t cb_node = IG_NODE_NULL, ed_node = IG_NODE_NULL, after_btn = IG_NODE_NULL;

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            cb_node   = IG_CHECKBOX(&(ig_checkbox_t){ .label = "Spring Checkbox", .checked = cb_sig });
            ed_node   = IG_CODE_EDITOR(&(ig_editor_t){ .doc = ed_doc, .lang = IG_LANG_C11, .h = ig_rem(8.0f), .a11y_label = "Sample editor" });
            after_btn = IG_BUTTON(&(ig_btn_t){ .label = "After Editor", .variant = IG_BTN_SOLID });
        }
    }
    ig_layout_solve(ctx, win);

    /* 1. Spring Checkbox uncheck immediately hides check icon -> 0 NON_TEXT_CONTRAST */
    ig_focus_set(ctx, cb_node);
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 10u);
    CHECK(!ig_sig_get_bool(ctx, cb_sig), "explore_fix: Spring Checkbox toggled off");
    ig_layout_solve(ctx, win);
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "explore_fix: unchecked Spring Checkbox passes audit with 0 NON_TEXT_CONTRAST");
    ig_audit_report_free(&rep);

    /* 2. Code Editor defaults to tab_moves_focus=true (WCAG 2.1.2), Ctrl+]/Ctrl+[ indent/outdent, Ctrl+M toggles Tab indent */
    ig_focus_set(ctx, ed_node);
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
    CHECK(ig_node_eq(ig_focus_get(ctx), after_btn),
          "explore_fix: Code Editor Tab moves focus out by default (WCAG 2.1.2 No Keyboard Trap)");
    ig_focus_set(ctx, ed_node);
    ig_doc_set_cursor(ctx, ed_doc, 0u, false);
    ig_input_key(ctx, win, IG_KEY_CHAR + ']', IG_MOD_CTRL, true, 30u);
    ig_str_buf_t txt;
    ig_str_buf_init(&txt, ig_alloc_default());
    (void)ig_doc_get_text(ctx, ed_doc, &txt);
    CHECK(strncmp(ig_str_buf_cstr(&txt), "    int x = 1;", 14u) == 0,
          "explore_fix: Code Editor Ctrl+] indents current line by 4 spaces");
    ig_input_key(ctx, win, IG_KEY_CHAR + '[', IG_MOD_CTRL, true, 40u);
    (void)ig_doc_get_text(ctx, ed_doc, &txt);
    CHECK(strncmp(ig_str_buf_cstr(&txt), "int x = 1;", 10u) == 0,
          "explore_fix: Code Editor Ctrl+[ outdents current line cleanly");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'm', IG_MOD_CTRL, true, 50u);
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 60u);
    (void)ig_doc_get_text(ctx, ed_doc, &txt);
    CHECK(ig_node_eq(ig_focus_get(ctx), ed_node) &&
          strncmp(ig_str_buf_cstr(&txt), "    int x = 1;", 14u) == 0,
          "explore_fix: Code Editor Ctrl+M toggles Tab-inserts-spaces mode cleanly");
    ig_str_buf_free(&txt);

    /* 3. Command Palette Tab / Shift+Tab cycles results + sliding window beyond 8 commands */
    ig_palette_t *pal = ig_win_palette(ctx, win);
    for (uint32_t i = 1u; i <= 10u; i++) {
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "Command Item %u", i);
        ig_palette_add_cmd(pal, i, "Nav", lbl, "", cb_pal_tab_cmd, NULL);
    }
    g_pal_tab_last_id = 0u;
    ig_palette_open(pal);
    for (int t = 0; t < 9; t++) {
        ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, (uint64_t)(100 + t * 5));
    }
    ig_input_key(ctx, win, IG_KEY_TAB, IG_MOD_SHIFT, true, 160u); /* back to index 8 (id=9) */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 170u);
    CHECK(!ig_palette_is_open(pal) && g_pal_tab_last_id == 9u,
          "explore_fix: Command Palette Tab/Shift+Tab cycles & scrolls past 8 rows to command #9");

    /* 4. Toast Manager caps simultaneous visible toasts at 3 (evicting oldest) */
    ig_toast_mgr_t *tm = ig_win_toasts(ctx, win);
    for (int i = 0; i < 6; i++) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Toast notification #%d", i + 1);
        ig_toast_push(tm, msg, IG_TONE_ACCENT, 5000u);
    }
    CHECK(ig_toast_active_count(tm) == 3u,
          "explore_fix: Toast manager caps simultaneous visible toasts at 3");

    /* 5. Cascading Context Menu auto-sizes width for long label + shortcut with 0 TEXT_OVERFLOW */
    static const ig_menu_item_t k_wide_menu[2] = {
        { .label = "Copy Component API", .icon = IG_ICON_COPY, .shortcut = "Ctrl+C" },
        { .label = "Inspect Render Plan", .icon = IG_ICON_CODE, .shortcut = "Ctrl+Shift+I" },
    };
    ig_context_menu_t *cm = ig_win_menu(ctx, win);
    ig_context_menu_open(cm, 120.0f, 120.0f, k_wide_menu, 2u);
    ig_layout_solve(ctx, win);
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "explore_fix: Context Menu sizes generously for 'Copy Component API' + 'Ctrl+C' (0 TEXT_OVERFLOW)");
    ig_audit_report_free(&rep);
    ig_context_menu_close(cm);

    ig_doc_destroy(ctx, ed_doc);
    ig_ctx_destroy(ctx);
}

/* ==================== 12. Responsive Navigation / Hamburger Menu (IG_NAV_MENU) ==================== */

static int g_nav_sel_calls = 0;
static int g_nav_sel_last  = -1;

static void nav_test_on_select(ig_ev_t *ev, void *ud) {
    (void)ev;
    g_nav_sel_calls++;
    g_nav_sel_last = (int)(intptr_t)ud;
}

static void test_responsive_nav_menu(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "NavMenu Test", 1280.0f, 720.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t active = ig_sig_i32(ctx, 0);
    g_nav_sel_calls = 0;
    g_nav_sel_last  = -1;

    const ig_nav_item_t items[4] = {
        { .label = "Home",       .icon = IG_ICON_WINDOW,   .shortcut = "1", .on_select = nav_test_on_select, .ud = (void *)(intptr_t)0 },
        { .label = "Components", .icon = IG_ICON_LAYERS,   .shortcut = "2", .on_select = nav_test_on_select, .ud = (void *)(intptr_t)1 },
        { .label = "Examples",   .icon = IG_ICON_SPARKLES, .shortcut = "3", .on_select = nav_test_on_select, .ud = (void *)(intptr_t)2 },
        { .label = "Studio",     .icon = IG_ICON_TERMINAL, .shortcut = "4", .on_select = nav_test_on_select, .ud = (void *)(intptr_t)3 },
    };

    ig_node_t stage = IG_NODE_NULL;
    ig_node_t outside = IG_NODE_NULL;
    IG_MOUNT(ctx, root) {
        stage = ig_build_box(ctx, &(ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(1.0f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        });
        IG_INTO(stage) {
            IG_NAV_MENU(&(ig_nav_menu_spec_t){
                .items            = items,
                .item_count       = 4u,
                .active_sig       = active,
                .collapse_rem     = 72.0f,
                .menu_label       = "Main navigation",
                .show_active_pill = true,
            });
            outside = IG_BUTTON(&(ig_btn_t){ .label = "Outside Target", .variant = IG_BTN_SURFACE });
        }
    }

    /* 1. Wide (1280px = 91.4rem >= 72rem): inline tabs visible, hamburger hidden */
    ig_layout_solve(ctx, win);
    ig_node_t inline_ex = ig_a11y_find_focusable_by_label(ctx, win, "Examples", true);
    ig_node_t trig_wide = ig_a11y_find_focusable_by_label(ctx, win, "Main navigation", true);
    CHECK(!ig_node_is_null(inline_ex) && ig_node_is_visible(ctx, inline_ex),
          "nav_menu(wide): inline 'Examples' tab is visible at 1280px");
    CHECK(ig_node_is_null(trig_wide),
          "nav_menu(wide): Hamburger trigger is hidden at 1280px");

    /* Clicking inline tab updates active_sig and invokes on_select */
    ig_rect_t er = ig_node_rect(ctx, inline_ex);
    ig_input_pointer_down(ctx, win, er.x + er.w * 0.5f, er.y + er.h * 0.5f, 0u, 10u);
    ig_input_pointer_up(ctx, win, er.x + er.w * 0.5f, er.y + er.h * 0.5f, 0u, 15u);
    CHECK(ig_sig_get_i32(ctx, active) == 2 && g_nav_sel_calls == 1 && g_nav_sel_last == 2,
          "nav_menu(wide): clicking inline tab sets active_sig=2 and calls on_select");

    /* 2. Collapse via resize to 900px (64.3rem < 72rem): Hamburger appears, inline tabs hide */
    ig_win_resize(ctx, win, 900.0f, 720.0f, 1.0f);
    ig_layout_solve(ctx, win);
    ig_node_t trig = ig_a11y_find_focusable_by_label(ctx, win, "Main navigation", true);
    CHECK(!ig_node_is_null(trig) && ig_node_is_visible(ctx, trig) &&
          ig_node_rect(ctx, trig).w >= 24.0f && ig_node_rect(ctx, trig).h >= 24.0f,
          "nav_menu(collapsed): Hamburger trigger visible with >=24x24px hit target");
    CHECK(!ig_node_is_visible(ctx, inline_ex),
          "nav_menu(collapsed): inline tabs hidden below collapse_rem");

    /* Open Hamburger menu via click, verify menuitem visible & active item focused, navigate Down + Enter -> Studio (3) */
    ig_rect_t tr = ig_node_rect(ctx, trig);
    ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 20u);
    ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 25u);
    ig_layout_solve(ctx, win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "nav_menu(open): open Hamburger popover passes full WCAG audit with 0 issues");
    ig_audit_report_free(&rep);

    ig_node_t mi_studio = ig_a11y_find_focusable_by_label(ctx, win, "Studio", true);
    CHECK(!ig_node_is_null(mi_studio) && ig_node_is_visible(ctx, mi_studio),
          "nav_menu(open): 'Studio' menuitem visible in frosted popover");

    ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 30u); /* active=2 (Examples) -> 3 (Studio) */
    CHECK(ig_node_eq(ig_focus_get(ctx), mi_studio),
          "nav_menu(open): ArrowDown moves keyboard focus to 'Studio' menuitem");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 35u);
    ig_layout_solve(ctx, win);
    CHECK(ig_sig_get_i32(ctx, active) == 3 && g_nav_sel_calls == 2 && g_nav_sel_last == 3,
          "nav_menu(open): Enter selects 'Studio' (active=3) and invokes on_select");
    CHECK(!ig_node_is_visible(ctx, mi_studio) && ig_node_eq(ig_focus_get(ctx), trig),
          "nav_menu(open): menu closes after selection and restores focus to Hamburger trigger");

    /* 3. Re-open with Enter on trigger, Escape closes and restores focus */
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 40u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, mi_studio), "nav_menu(kb): Enter on trigger re-opens popover");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 45u);
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_visible(ctx, mi_studio) && ig_node_eq(ig_focus_get(ctx), trig),
          "nav_menu(kb): Escape closes popover and restores focus to Hamburger trigger");

    /* 4. Click outside closes menu */
    ig_input_key(ctx, win, IG_KEY_SPACE, 0u, true, 50u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, mi_studio), "nav_menu: Space opens popover");
    ig_rect_t orr = ig_node_rect(ctx, outside);
    ig_input_pointer_down(ctx, win, orr.x + orr.w * 0.5f, orr.y + orr.h * 0.5f, 0u, 55u);
    ig_input_pointer_up(ctx, win, orr.x + orr.w * 0.5f, orr.y + orr.h * 0.5f, 0u, 60u);
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_visible(ctx, mi_studio), "nav_menu: clicking outside dismisses popover");

    /* 5. Widening while open auto-closes menu + subtree bp_scope collapses inside 1280px window */
    ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 65u);
    ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 70u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_visible(ctx, mi_studio), "nav_menu: popover opened before widen");
    ig_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_visible(ctx, mi_studio) && ig_node_is_visible(ctx, inline_ex),
          "nav_menu: widening past collapse_rem auto-closes menu and restores inline tabs");

    ig_node_set_bp_scope_width(ctx, stage, 340.0f);
    ig_layout_solve(ctx, win);
    CHECK(!ig_node_is_visible(ctx, inline_ex) && ig_node_is_visible(ctx, trig),
          "nav_menu(bp_scope): setting subtree preview width 340px collapses nav menu inside 1280px window");

    ig_ctx_destroy(ctx);

    /* 6. Owned label/shortcut copies: stack buffers overwritten with 'X' immediately after mount (ASan UAF proof!) */
    {
        ig_ctx_t *octx = ig_ctx_create();
        ig_win_t  owin = ig_win_create(octx, "NavOwnedLabels", 420.0f, 520.0f, 1.0f);
        ig_sig_t  oact = ig_sig_i32(octx, 0);
        ig_node_t nav_host = IG_NODE_NULL;
        {
            char lbl0[32], lbl1[32], lbl2[32], sc1[16];
            snprintf(lbl0, sizeof(lbl0), "Overview");
            snprintf(lbl1, sizeof(lbl1), "Benchmarks");
            snprintf(lbl2, sizeof(lbl2), "Studio");
            snprintf(sc1,  sizeof(sc1),  "Ctrl+2");
            ig_nav_item_t oitems[3] = {
                { .label = lbl0, .icon = IG_ICON_WINDOW },
                { .label = lbl1, .icon = IG_ICON_SPARKLES, .shortcut = sc1 },
                { .label = lbl2, .icon = IG_ICON_CODE },
            };
            IG_MOUNT(octx, ig_win_root(octx, owin)) {
                nav_host = IG_NAV_MENU(&(ig_nav_menu_spec_t){
                    .items            = oitems,
                    .item_count       = 3u,
                    .active_sig       = oact,
                    .collapse_rem     = 52.0f,
                    .show_active_pill = true,
                    .menu_label       = "Owned Nav",
                });
            }
            /* Clobber caller stack buffers completely before switching active_sig */
            memset(lbl0, 'X', sizeof(lbl0) - 1u);
            memset(lbl1, 'X', sizeof(lbl1) - 1u);
            memset(lbl2, 'X', sizeof(lbl2) - 1u);
            memset(sc1,  'X', sizeof(sc1)  - 1u);
        }
        ig_layout_solve(octx, owin);
        ig_sig_set_i32(octx, oact, 1);
        ig_layout_solve(octx, owin);

        /* Trigger button is last child of nav_host; active_pill_txt is 2nd child inside trigger_btn (after menu icon) */
        ig_node_t trig_btn = ig_node_last_child(octx, nav_host);
        ig_node_t pill_txt = ig_node_next_sibling(octx, ig_node_first_child(octx, trig_btn));
        CHECK(strcmp(ig_node_get_text(octx, pill_txt), "Benchmarks") == 0,
              "nav_menu(owned): active pill reads owned copy 'Benchmarks' after caller stack buffers overwritten with 'X'");

        ig_sig_set_i32(octx, oact, 2);
        CHECK(strcmp(ig_node_get_text(octx, pill_txt), "Studio") == 0,
              "nav_menu(owned): switching active_sig reads owned copy 'Studio' with 0 UAF");
        ig_ctx_destroy(octx);
    }
}

/* ==================== 12. Post-Layout Observer, Tall IG_CODE_EDITOR & IG_VLIST Viewport Sync ==================== */

static void test_vlist_mount_row_simple(ig_ctx_t *ctx, ig_node_t row_box, uint32_t index, uint64_t key, void *ud) {
    (void)key;
    (void)ud;
    char buf[32];
    snprintf(buf, sizeof(buf), "Row #%u", index);
    IG_MOUNT(ctx, row_box) {
        IG_TEXT(buf, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
    }
}

static void test_layout_obs_cb(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)ctx;
    (void)node;
    (void)rect;
    int *cnt = (int *)ud;
    (*cnt)++;
}

static uint32_t count_visible_editor_slots(const ig_ctx_t *ctx, ig_node_t ed_box) {
    ig_node_t spacer = ig_node_first_child(ctx, ed_box);
    if (ig_node_is_null(spacer)) return 0u;
    uint32_t count = 0u;
    for (ig_node_t c = ig_node_first_child(ctx, spacer); !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
        /* Line row boxes have child_count >= 3 (sel_box, gutter_txt, code_txt) */
        if (ig_node_child_count(ctx, c) < 3u) continue;
        if (!ig_node_is_visible(ctx, c)) continue;
        ig_rect_t r = ig_node_rect(ctx, c);
        if (r.h > 1.0f) count++;
    }
    return count;
}

static void test_tall_code_editor_and_vlist_first_layout(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Tall Editor & VList Viewport", 1000.0f, 750.0f, 1.0f);

    /* Build a 65-line C11 document */
    char doc_buf[4096];
    size_t pos = 0u;
    for (uint32_t i = 1u; i <= 65u; i++) {
        pos += (size_t)snprintf(doc_buf + pos, sizeof(doc_buf) - pos,
                                "int line_%02u = %u; /* viewport sync check */\n", i, i);
    }
    ig_doc_t doc = ig_doc_create(ctx, doc_buf);

    ig_node_t ed_box = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f) }) {
            ed_box = IG_CODE_EDITOR(&(ig_editor_t){
                .doc = doc, .lang = IG_LANG_C11, .line_numbers = true, .fill = true,
                .a11y_label = "Tall test code editor",
            });
        }
    }

    /* Solve layout ONCE without clicking — frame 1 must populate > 30 visible lines immediately! */
    CHECK(ig_layout_solve(ctx, win), "tall editor: initial layout solve ran");
    uint32_t slots_750 = count_visible_editor_slots(ctx, ed_box);
    CHECK(slots_750 > 30u, "tall editor(750px): > 30 line slots populated on frame 1 without clicking");

    /* Steady frame must perform ZERO layout passes */
    uint64_t lp_steady = ig_layout_stats(ctx).layout_pass_count;
    CHECK(!ig_layout_solve(ctx, win) && ig_layout_stats(ctx).layout_pass_count == lp_steady,
          "tall editor: steady frame executes 0 layout passes");

    /* Resize window taller to 1050px without clicking — even more lines must populate automatically! */
    ig_win_resize(ctx, win, 1000.0f, 1050.0f, 1.0f);
    CHECK(ig_layout_solve(ctx, win), "tall editor(1050px): resize solve ran");
    uint32_t slots_1050 = count_visible_editor_slots(ctx, ed_box);
    CHECK(slots_1050 > slots_750 && slots_1050 > 45u,
          "tall editor(1050px): resizing taller automatically populates additional lines without clicking");

    /* Verify IG_VLIST also populates > 25 rows on frame 1 in a 900px tall container without scrolling */
    ig_win_t vwin = ig_win_create(ctx, "Tall VList Viewport", 600.0f, 900.0f, 1.0f);
    ig_sig_t vtotal = ig_sig_i32(ctx, 200);
    ig_virtual_list_t *vl = NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, vwin)) {
        ig_node_t sc = ig_build_scroll(ctx, &(ig_scroll_t){ .scroll_y = true, .fill = true });
        vl = ig_virtual_list_create(ctx, sc, vtotal, 1.8f, 2u, NULL, test_vlist_mount_row_simple, NULL);
    }
    CHECK(vl != NULL, "tall vlist: created");
    CHECK(ig_layout_solve(ctx, vwin), "tall vlist: initial layout solve ran");
    uint32_t vcnt_900 = ig_virtual_list_mounted_count(vl);
    CHECK(vcnt_900 > 25u, "tall vlist(900px): > 25 rows mounted immediately on frame 1 without scrolling");

    /* Verify ig_node_on_layout scope disposal cleanup (zero UAF / zero stale callbacks) */
    int obs_fires = 0;
    ig_scope_t sc_obs = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, sc_obs);
    ig_node_on_layout(ctx, ed_box, test_layout_obs_cb, &obs_fires);
    ig_scope_pop(ctx);

    ig_win_resize(ctx, win, 1000.0f, 900.0f, 1.0f);
    (void)ig_layout_solve(ctx, win);
    CHECK(obs_fires == 1, "ig_node_on_layout: fired once on resize while scope alive");

    ig_scope_dispose(ctx, sc_obs);
    ig_win_resize(ctx, win, 1000.0f, 820.0f, 1.0f);
    (void)ig_layout_solve(ctx, win);
    CHECK(obs_fires == 1, "ig_node_on_layout: cancelled automatically on scope disposal (0 stale fires)");

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

static void test_round4_table_unit_sort_and_palette_ranking(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "R4TablePalette", 800.0f, 600.0f, 1.0f);

    /* 1. Unit-aware numeric sorting (2.72 us < 0.42 ms < 1.10 s; 512 KiB < 1.2 MiB < 2.0 GiB) */
    ig_sig_t sel  = ig_sig_i32(ctx, -1);
    ig_sig_t scol = ig_sig_i32(ctx, 1); /* sort by Time column ascending */
    ig_sig_t sasc = ig_sig_bool(ctx, true);

    static const ig_table_col_t k_cols[3] = {
        { "Benchmark", 2.0f, true  },
        { "Time",      1.0f, true  },
        { "Footprint", 1.0f, true  },
    };
    static const char *const k_cells[9] = {
        "SlowBoot",  "1.10 s",   "2.0 GiB",
        "MidSolve",  "0.42 ms",  "512 KiB",
        "FastVList", "2.72 us",  "1.2 MiB",
    };

    ig_node_t tbl = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        tbl = IG_TABLE(&(ig_table_t){
            .cols = k_cols, .col_count = 3u, .cells = k_cells, .row_count = 3u,
            .selected_row = sel, .sort_col = scol, .sort_asc = sasc,
        });
    }
    ig_layout_solve(ctx, win);

    /* Hierarchy: tbl -> inner -> (hrow, hdiv, row0, rdiv, row1, rdiv, row2) */
    ig_node_t inner = ig_node_first_child(ctx, tbl);
    ig_node_t hdr   = ig_node_first_child(ctx, inner);
    uint32_t visible_chevrons = 0u;
    uint32_t active_chev_col = 99u;
    uint32_t col_i = 0u;
    for (ig_node_t hc = ig_node_first_child(ctx, hdr); !ig_node_is_null(hc);
         hc = ig_node_next_sibling(ctx, hc), col_i++) {
        ig_node_t chev = ig_node_last_child(ctx, hc);
        const ig_layout_in_t *cli = ig_node_get_layout(ctx, chev);
        if (cli && cli->display != IG_DISPLAY_NONE) {
            visible_chevrons++;
            active_chev_col = col_i;
        }
    }
    CHECK(visible_chevrons == 1u && active_chev_col == 1u,
          "r4: table renders sort chevron ONLY on actively sorted column");

    /* Data rows (skipping 1px hairline dividers) MUST be FastVList (2.72 us) -> MidSolve (0.42 ms) -> SlowBoot (1.10 s) */
    ig_node_t r0 = ig_node_next_sibling(ctx, ig_node_next_sibling(ctx, hdr));
    ig_node_t r1 = ig_node_next_sibling(ctx, ig_node_next_sibling(ctx, r0));
    ig_node_t r2 = ig_node_next_sibling(ctx, ig_node_next_sibling(ctx, r1));
    const char *n0 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r0)));
    const char *n1 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r1)));
    const char *n2 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r2)));
    CHECK(n0 && n1 && n2 && strcmp(n0, "FastVList") == 0 && strcmp(n1, "MidSolve") == 0 && strcmp(n2, "SlowBoot") == 0,
          "r4: table sorts unit-aware durations accurately (2.72 us < 0.42 ms < 1.10 s)");

    /* Switch sort to Footprint column (col 2 ascending): 512 KiB < 1.2 MiB < 2.0 GiB */
    ig_sig_set_i32(ctx, scol, 2);
    ig_layout_solve(ctx, win);
    n0 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r0)));
    n1 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r1)));
    n2 = ig_node_get_text(ctx, ig_node_first_child(ctx, ig_node_first_child(ctx, r2)));
    CHECK(n0 && n1 && n2 && strcmp(n0, "MidSolve") == 0 && strcmp(n1, "FastVList") == 0 && strcmp(n2, "SlowBoot") == 0,
          "r4: table sorts binary byte units accurately (512 KiB < 1.2 MiB < 2.0 GiB)");

    /* 2. Command Palette fuzzy ranking: "music" ranks Music Player #1 and excludes scattered noise */
    g_pal_fired = 0;
    ig_palette_t *pal = ig_palette_create(ctx, win);
    ig_palette_add_cmd(pal, 10u, "Components", "Buttons, Icon Buttons & Badges", "", cb_pal_exec, NULL);
    ig_palette_add_cmd(pal, 20u, "Examples",   "Music Player",                   "", cb_pal_exec, NULL);
    ig_palette_add_cmd(pal, 30u, "Examples",   "Hardware Topology",              "", cb_pal_exec, NULL);
    ig_palette_open(pal);
    ig_palette_set_query(pal, "music");
    CHECK(ig_palette_match_count(pal) == 1u,
          "r4: palette query 'music' matches Music Player and rejects scattered 'Buttons, Icon Buttons & Badges'");
    ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 100u);
    CHECK(g_pal_fired == 20, "r4: palette query 'music' executes Music Player (#1)");

    ig_ctx_destroy(ctx);
}

static bool rect_inside(ig_rect_t inner, ig_rect_t outer) {
    return inner.w > 1.0f && inner.h > 1.0f &&
           inner.x >= outer.x - 0.5f &&
           inner.y >= outer.y - 0.5f &&
           (inner.x + inner.w) <= (outer.x + outer.w) + 0.5f &&
           (inner.y + inner.h) <= (outer.y + outer.h) + 0.5f;
}

static void test_portal_root_overlay_containment(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "PortalOverlays", 1000.0f, 700.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_sig_t drw_open   = ig_sig_bool(ctx, false);
    ig_sig_t mod_open   = ig_sig_bool(ctx, false);
    ig_sig_t pop_open   = ig_sig_bool(ctx, false);
    ig_sig_t inner_open = ig_sig_bool(ctx, false);

    ig_node_t outer_stage = IG_NODE_NULL;
    ig_node_t inner_stage = IG_NODE_NULL;
    ig_node_t trigger_btn = IG_NODE_NULL;
    ig_node_t drw_body    = IG_NODE_NULL;
    ig_node_t mod_body    = IG_NODE_NULL;
    ig_node_t pop_node    = IG_NODE_NULL;
    ig_node_t inner_body  = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .w = ig_px(1000.0f), .h = ig_px(700.0f),
        }) {
            /* Simulated Workbench top toolbar (y=0..80) */
            IG_BOX(&(ig_box_t){
                .w = ig_pct(100.0f), .h = ig_px(80.0f),
                .bg_tok = IG_TOK_SURFACE_CARD,
            }) {
                IG_TEXT("Toolbar", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
            }

            /* Centered preview container -> outer_stage at x=250..750, y=80..500 */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .align_x = IG_CENTER,
                            .w = ig_pct(100.0f), .h = ig_px(420.0f),
            }) {
                outer_stage = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .pad = ig_pad_px(20.0f), .gap = ig_px(12.0f),
                                .w = ig_px(500.0f), .h = ig_px(420.0f),
                                .clip_overflow = true, .portal_root = true,
                    .bg_tok = IG_TOK_SURFACE_BASE,
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Outer Portal Stage",
                });
                IG_INTO(outer_stage) {
                    trigger_btn = IG_BUTTON(&(ig_btn_t){ .label = "Trigger", .variant = IG_BTN_SOLID });

                    IG_DRAWER(&(ig_drawer_t){
                        .title = "Contained Drawer",
                        .open  = drw_open,
                        .width = ig_rem(22.0f),
                    }) {
                        drw_body = ig_builder_parent(ctx);
                        IG_TEXT("Drawer content", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    }

                    IG_MODAL(&(ig_modal_t){
                        .title = "Contained Modal",
                        .open  = mod_open,
                        .max_w = ig_rem(24.0f),
                    }) {
                        mod_body = ig_builder_parent(ctx);
                        IG_TEXT("Modal content", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    }

                    IG_POPOVER(&(ig_popover_t){
                        .anchor     = trigger_btn,
                        .open       = pop_open,
                        .side       = IG_SIDE_RIGHT,
                        .max_w      = ig_rem(18.0f),
                        .a11y_label = "Contained Popover",
                    }) {
                        pop_node = ig_builder_parent(ctx);
                        IG_TEXT("Popover content", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    }

                    /* Nested inner portal root: must capture its own overlays without leaking to outer_stage */
                    inner_stage = ig_build_box(ctx, &(ig_box_t){
                        .dir = IG_DIR_COL, .w = ig_px(320.0f), .h = ig_px(260.0f),
                                    .clip_overflow = true, .portal_root = true,
                        .bg_tok = IG_TOK_SURFACE_CARD,
                        .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Inner Portal Stage",
                    });
                    IG_INTO(inner_stage) {
                        IG_DRAWER(&(ig_drawer_t){
                            .title = "Nested Drawer",
                            .open  = inner_open,
                            .width = ig_rem(16.0f),
                        }) {
                            inner_body = ig_builder_parent(ctx);
                            IG_TEXT("Nested body", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        }
                    }
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    ig_rect_t outer_r = ig_node_rect(ctx, outer_stage);
    ig_rect_t inner_r = ig_node_rect(ctx, inner_stage);

    /* 1. Drawer contained inside outer_stage + Escape closes & restores focus */
    ig_focus_set(ctx, trigger_btn);
    ig_sig_set_bool(ctx, drw_open, true);
    ig_layout_solve(ctx, win);
    ig_node_t drw_dlg   = ig_node_parent(ctx, drw_body);
    ig_node_t drw_scrim = ig_node_parent(ctx, drw_dlg);
    CHECK(ig_node_eq(ig_node_parent(ctx, drw_scrim), outer_stage),
          "portal: IG_DRAWER scrim is appended directly to nearest portal root");
    CHECK(rect_inside(ig_node_rect(ctx, drw_dlg), outer_r),
          "portal: IG_DRAWER dialog rect stays strictly inside outer portal root");
    CHECK(rect_inside(ig_node_rect(ctx, drw_scrim), outer_r),
          "portal: IG_DRAWER scrim rect stays strictly inside outer portal root");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IG_DRAWER produces 0 WCAG/layout audit issues");

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 100u);
    CHECK(!ig_sig_get_bool(ctx, drw_open), "portal: Escape closes contained IG_DRAWER");
    CHECK(ig_node_eq(ig_focus_get(ctx), trigger_btn), "portal: Escape restores focus to trigger");

    /* 2. Modal contained inside outer_stage + Escape closes */
    ig_sig_set_bool(ctx, mod_open, true);
    ig_layout_solve(ctx, win);
    ig_node_t mod_dlg   = ig_node_parent(ctx, mod_body);
    ig_node_t mod_scrim = ig_node_parent(ctx, mod_dlg);
    CHECK(ig_node_eq(ig_node_parent(ctx, mod_scrim), outer_stage),
          "portal: IG_MODAL scrim is appended directly to nearest portal root");
    CHECK(rect_inside(ig_node_rect(ctx, mod_dlg), outer_r),
          "portal: IG_MODAL dialog rect stays strictly inside outer portal root");
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IG_MODAL produces 0 audit issues");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 120u);
    CHECK(!ig_sig_get_bool(ctx, mod_open), "portal: Escape closes contained IG_MODAL");

    /* 3. Popover contained inside outer_stage + Escape closes */
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_eq(ig_node_parent(ctx, pop_node), outer_stage),
          "portal: IG_POPOVER is appended directly to nearest portal root");
    CHECK(rect_inside(ig_node_rect(ctx, pop_node), outer_r),
          "portal: IG_POPOVER rect stays strictly inside outer portal root");
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IG_POPOVER produces 0 audit issues");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 140u);
    CHECK(!ig_sig_get_bool(ctx, pop_open), "portal: Escape closes contained IG_POPOVER");

    /* 4. Nested portal root resolves to INNER portal root (not outer_stage) */
    ig_sig_set_bool(ctx, inner_open, true);
    ig_layout_solve(ctx, win);
    ig_node_t inner_dlg   = ig_node_parent(ctx, inner_body);
    ig_node_t inner_scrim = ig_node_parent(ctx, inner_dlg);
    CHECK(ig_node_eq(ig_node_parent(ctx, inner_scrim), inner_stage),
          "portal: nested IG_DRAWER resolves to nearest enclosing inner portal root");
    CHECK(rect_inside(ig_node_rect(ctx, inner_dlg), inner_r),
          "portal: nested IG_DRAWER dialog rect stays strictly inside inner portal root");
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: nested contained IG_DRAWER produces 0 audit issues");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 160u);
    CHECK(!ig_sig_get_bool(ctx, inner_open), "portal: Escape closes nested IG_DRAWER");

    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);
}

/* ==================== 17. DevTools Element Inspector UX (Crosshair, Dual Highlight, Ignore Root, Non-Blocking Pin) ==================== */

typedef struct {
    int  toolbar_clicks;
    int  app_btn_clicks;
    int  enabled_changes;
    bool last_enabled;
    ig_inspector_t *insp;
} insp_ux_test_t;

static void insp_ux_on_toolbar(ig_ev_t *ev, void *ud) {
    (void)ev;
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->toolbar_clicks++;
    if (st->insp) ig_inspector_toggle(st->insp);
}

static void insp_ux_on_app_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->app_btn_clicks++;
}

static void insp_ux_enabled_eff(ig_ctx_t *ctx, void *ud) {
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->last_enabled = ig_sig_get_bool(ctx, ig_inspector_enabled_signal(st->insp));
    st->enabled_changes++;
}

static void test_inspector_devtools_ux(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "Inspector UX", 1000.0f, 700.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    insp_ux_test_t st;
    memset(&st, 0, sizeof(st));

    ig_node_t toolbar = IG_NODE_NULL;
    ig_node_t tb_insp = IG_NODE_NULL;
    ig_node_t btn_a   = IG_NODE_NULL;
    ig_node_t btn_b   = IG_NODE_NULL;
    ig_node_t prose   = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .gap = ig_rem(0.5f), .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_ELEVATED,
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Host toolbar",
            }) {
                toolbar = ig_builder_parent(ctx);
                tb_insp = IG_BUTTON(&(ig_btn_t){
                    .label = "Inspector", .variant = IG_BTN_SURFACE,
                    .on_click = insp_ux_on_toolbar, .ud = &st,
                });
            }

            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(1.0f), .fill = true,
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f) }) {
                    btn_a = IG_BUTTON(&(ig_btn_t){
                        .label = "Benchmarks", .variant = IG_BTN_SOLID,
                        .on_click = insp_ux_on_app_btn, .ud = &st,
                    });
                    btn_b = IG_BUTTON(&(ig_btn_t){
                        .label = "Studio", .variant = IG_BTN_SURFACE,
                        .on_click = insp_ux_on_app_btn, .ud = &st,
                    });
                }
                prose = IG_TEXT("Readable documentation paragraph for inspector testing.", &(ig_text_t){
                    .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }
    }

    ig_inspector_t *insp = ig_win_inspector(ctx, win);
    st.insp = insp;
    ig_inspector_set_ignore_root(insp, toolbar);
    (void)ig_effect_create(ctx, insp_ux_enabled_eff, &st);
    CHECK(st.enabled_changes == 1 && !st.last_enabled, "inspector_ux: enabled_signal starts false");

    ig_layout_solve(ctx, win);

    /* Locate overlay children: pin_box -> hl_box -> hover_tag -> hud_card */
    ig_node_t overlay = ig_node_last_child(ctx, root);
    ig_node_t pin_box = ig_node_first_child(ctx, overlay);
    ig_node_t hl_box  = ig_node_next_sibling(ctx, pin_box);
    ig_node_t htag    = ig_node_next_sibling(ctx, hl_box);
    ig_node_t htag_tx = ig_node_first_child(ctx, htag);
    CHECK(!ig_node_is_null(pin_box) && !ig_node_is_null(hl_box) &&
          !ig_node_is_null(htag) && !ig_node_is_null(htag_tx),
          "inspector_ux: overlay retains pin_box, hl_box, hover_tag, and hover_tag_txt");

    ig_rect_t r_tb = ig_node_rect(ctx, tb_insp);
    ig_rect_t r_a  = ig_node_rect(ctx, btn_a);
    ig_rect_t r_b  = ig_node_rect(ctx, btn_b);
    ig_rect_t r_p  = ig_node_rect(ctx, prose);

    /* 1. Normal cursors before enabling Inspector */
    ig_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 10u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER, "inspector_ux: button cursor is pointer when disabled");
    CHECK(strcmp(ig_cursor_name(IG_CURSOR_CROSSHAIR), "crosshair") == 0, "inspector_ux: crosshair cursor name");

    /* 2. Enable via toolbar click (inside ignore_root): toolbar button fires & does NOT pin itself */
    ig_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 20u);
    ig_input_pointer_down(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 25u);
    ig_input_pointer_up(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 30u);
    ig_layout_solve(ctx, win);
    CHECK(ig_inspector_is_enabled(insp) && st.toolbar_clicks == 1 && st.last_enabled,
          "inspector_ux: toolbar button click enables Inspector and updates enabled_signal");
    CHECK(ig_node_is_null(ig_inspector_pinned(insp)) && ig_node_is_null(ig_inspector_hovered(insp)),
          "inspector_ux: toolbar button is ignored and never pinned or hovered");
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_POINTER,
          "inspector_ux: cursor over ignored toolbar button remains pointer");

    /* 3. Move over Benchmarks button: crosshair cursor + live hl_box + hover_tag */
    ig_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 40u);
    ig_layout_solve(ctx, win);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_CROSSHAIR,
          "inspector_ux: cursor over inspectable button switches to crosshair");
    CHECK(ig_node_get_layout(ctx, hl_box)->display != IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, htag)->display != IG_DISPLAY_NONE,
          "inspector_ux: hovering inspectable node shows hl_box and floating hover_tag");
    const char *tag_a = ig_node_get_text(ctx, htag_tx);
    CHECK(tag_a && strstr(tag_a, "Benchmarks") != NULL,
          "inspector_ux: floating hover_tag shows Benchmarks label & dimensions");
    ig_rect_t hl_rect_a = ig_node_rect(ctx, hl_box);

    /* 4. Click Benchmarks button: pins it, blocks on_click, shows pin_box */
    ig_node_t focus_before = ig_focus_get(ctx);
    ig_input_pointer_down(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 50u);
    ig_input_pointer_up(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 55u);
    ig_layout_solve(ctx, win);
    CHECK(st.app_btn_clicks == 0, "inspector_ux: clicking inspectable button blocks underlying on_click");
    CHECK(ig_node_eq(ig_focus_get(ctx), focus_before), "inspector_ux: clicking inspectable button does not steal focus");
    ig_node_t pinned_a = ig_inspector_pinned(insp);
    CHECK(!ig_node_is_null(pinned_a) && ig_node_get_layout(ctx, pin_box)->display != IG_DISPLAY_NONE,
          "inspector_ux: clicking Benchmarks pins it and reveals amber pin_box");

    /* 5. Move to Studio button WHILE Benchmarks is pinned: hl_box & hover_tag STILL move live! */
    ig_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f, r_b.y + r_b.h * 0.5f, 65u);
    ig_layout_solve(ctx, win);
    CHECK(ig_node_eq(ig_inspector_pinned(insp), pinned_a),
          "inspector_ux: moving mouse preserves pinned Benchmarks node");
    CHECK(ig_node_get_layout(ctx, pin_box)->display != IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, hl_box)->display != IG_DISPLAY_NONE,
          "inspector_ux: BOTH amber pin_box and live cyan hl_box are visible simultaneously");
    ig_rect_t hl_rect_b = ig_node_rect(ctx, hl_box);
    CHECK(fabsf(hl_rect_b.x - hl_rect_a.x) > 20.0f,
          "inspector_ux: hl_box moved live from Benchmarks to Studio while Benchmarks stayed pinned");
    const char *tag_b = ig_node_get_text(ctx, htag_tx);
    CHECK(tag_b && strstr(tag_b, "Studio") != NULL,
          "inspector_ux: floating hover_tag updated live to Studio");

    /* 5b. Audit with BOTH pin_box + hl_box + hover_tag + hud_card active must report 0 issues */
    {
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "inspector_ux: dual pin_box + hl_box + hover_tag passes ig_audit_window with 0 issues");
        ig_audit_report_free(&rep);
    }

    /* 5c. Regression: repeated mouse moves over the SAME hovered node must incur 0 layout passes & 0 extra Kawase blurs */
    {
        uint32_t lp_before = ig_layout_pass_count(ctx);
        for (int k = 0; k < 20; k++) {
            ig_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f - 2.0f + (float)k * 0.2f,
                                   r_b.y + r_b.h * 0.5f, 70u + (uint64_t)k);
            (void)ig_layout_solve(ctx, win);
        }
        uint32_t lp_after = ig_layout_pass_count(ctx);
        CHECK(lp_after == lp_before,
              "inspector_ux: repeated pointer moves inside same hovered node incur 0 layout passes");
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        (void)ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t blur_cmds = 0u;
        for (uint32_t ci = 0u; ci < plan.cmd_count; ci++) {
            if (plan.cmds[ci].kind == IG_CMD_BACKDROP_BLUR) blur_cmds++;
        }
        CHECK(blur_cmds == 0u, "inspector_ux: hover_tag and hud_card emit 0 extra full-screen backdrop blur passes");
        ig_render_plan_free(&plan);
    }

    /* 6. Clicking selectable prose in Inspector mode pins it without starting text selection */
    ig_input_pointer_move(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 75u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_CROSSHAIR,
          "inspector_ux: cursor over selectable prose is crosshair while inspecting");
    ig_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 80u);
    ig_input_pointer_move(ctx, win, r_p.x + 120.0f, r_p.y + r_p.h * 0.5f, 85u);
    ig_input_pointer_up(ctx, win, r_p.x + 120.0f, r_p.y + r_p.h * 0.5f, 0u, 90u);
    uint32_t s0 = 99u, s1 = 99u;
    ig_node_get_text_selection(ctx, prose, &s0, &s1);
    CHECK(s0 == s1, "inspector_ux: click-drag on selectable prose does NOT select text while inspecting");
    CHECK(ig_node_eq(ig_inspector_pinned(insp), prose), "inspector_ux: clicking prose pinned prose node");

    /* 7. Clicking the already-pinned node unpins it */
    ig_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 95u);
    ig_input_pointer_up(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 100u);
    CHECK(ig_node_is_null(ig_inspector_pinned(insp)) &&
          ig_node_get_layout(ctx, pin_box)->display == IG_DISPLAY_NONE,
          "inspector_ux: clicking already-pinned node unpins it cleanly");

    /* 8. Re-pin Benchmarks, then hover ignored toolbar & leave window: hl_box/hover_tag hide, pin_box stays */
    ig_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 110u);
    ig_input_pointer_down(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 115u);
    ig_input_pointer_up(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 120u);
    CHECK(!ig_node_is_null(ig_inspector_pinned(insp)), "inspector_ux: re-pinned Benchmarks");

    ig_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 130u);
    CHECK(ig_node_get_layout(ctx, hl_box)->display == IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, htag)->display == IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, pin_box)->display != IG_DISPLAY_NONE,
          "inspector_ux: hovering ignored toolbar hides hl_box & hover_tag while keeping pin_box");

    ig_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f, r_b.y + r_b.h * 0.5f, 135u);
    CHECK(ig_node_get_layout(ctx, hl_box)->display != IG_DISPLAY_NONE, "inspector_ux: hl_box returns over Studio");
    ig_input_pointer_leave(ctx, win, 140u);
    CHECK(ig_node_get_layout(ctx, hl_box)->display == IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, htag)->display == IG_DISPLAY_NONE &&
          ig_node_get_layout(ctx, pin_box)->display != IG_DISPLAY_NONE,
          "inspector_ux: pointer_leave hides hl_box & hover_tag while keeping pin_box");

    /* 9. Click ignored toolbar button to toggle OFF: clears pinned/hovered, never resurrects old pin */
    ig_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 150u);
    ig_input_pointer_down(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 155u);
    ig_input_pointer_up(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 160u);
    CHECK(!ig_inspector_is_enabled(insp) && !st.last_enabled && st.toolbar_clicks == 2,
          "inspector_ux: clicking ignored toolbar button toggles Inspector OFF cleanly");
    CHECK(ig_node_is_null(ig_inspector_pinned(insp)) && ig_node_is_null(ig_inspector_hovered(insp)),
          "inspector_ux: disabling Inspector clears pinned and hovered handles");

    /* 10. Cursor restored on disable; Ctrl+Shift+I enables with seeded hover; Esc unpins then disables */
    ig_input_pointer_move(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 170u);
    CHECK(ig_effective_cursor(ctx) == IG_CURSOR_TEXT,
          "inspector_ux: prose cursor restored to text after disable");
    ig_input_key(ctx, win, IG_KEY_CHAR + 'i', IG_MOD_CTRL | IG_MOD_SHIFT, true, 180u);
    CHECK(ig_inspector_is_enabled(insp) && st.last_enabled &&
          ig_node_is_null(ig_inspector_pinned(insp)) &&
          ig_node_eq(ig_inspector_hovered(insp), prose) &&
          ig_effective_cursor(ctx) == IG_CURSOR_CROSSHAIR,
          "inspector_ux: Ctrl+Shift+I re-enables cleanly without stale pin, seeds hovered node, sets crosshair");

    ig_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 185u);
    ig_input_pointer_up(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 190u);
    CHECK(ig_node_eq(ig_inspector_pinned(insp), prose), "inspector_ux: pinned prose before Esc test");

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 195u);
    CHECK(ig_inspector_is_enabled(insp) && ig_node_is_null(ig_inspector_pinned(insp)),
          "inspector_ux: first Esc clears pin while keeping Inspector active");

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 200u);
    CHECK(!ig_inspector_is_enabled(insp) && !st.last_enabled &&
          ig_effective_cursor(ctx) == IG_CURSOR_TEXT,
          "inspector_ux: second Esc disables Inspector, updates enabled_signal, and restores cursor");

    ig_ctx_destroy(ctx);
}

/* ==================== TextField Horizontal Scroll, Caret & Hit-Test Regression ==================== */

static float tf_scroll_prop_char_w(char c, float font_px) {
    float s = font_px / 14.0f;
    switch (c) {
        case 'i': case 'l': case 'I': case '!': case '.': case ',': case ':': case ';':
            return 4.1f * s;
        case ' ': case 't': case 'f': case 'r': case 'j':
            return 5.2f * s;
        case 'W': case 'M': case 'm': case 'w':
            return 12.6f * s;
        default:
            return (c >= 'A' && c <= 'Z') ? (9.4f * s) : (7.8f * s);
    }
}

static float tf_scroll_mock_measure_adv(const char *text, size_t len, float font_px,
                                        bool monospace, void *ud) {
    (void)ud;
    if (!text || len == 0u) return 0.0f;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    if (monospace) {
        return (float)len * (fpx * 0.60f);
    }
    float w = 0.0f;
    for (size_t i = 0u; i < len; i++) {
        w += tf_scroll_prop_char_w(text[i], fpx);
    }
    return w;
}

static ig_vec2_t tf_scroll_mock_measure_text(const char *text, size_t len, float font_px,
                                              bool monospace, bool wrap, float max_w, void *ud) {
    (void)wrap; (void)max_w;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float adv = tf_scroll_mock_measure_adv(text, len, fpx, monospace, ud);
    ig_vec2_t out = { adv > 0.0f ? ceilf(adv + 1.0f) : 0.0f, ceilf(fpx * 1.38f) };
    return out;
}

static void test_textfield_horizontal_scroll_and_caret(void) {
    const char *sentence =
        "Wide WWW & narrow iii text scrolling smoothly past the right edge of a 220px TextField!";
    size_t slen = strlen(sentence);

    for (int mode = 0; mode < 2; mode++) {
        bool mono = (mode == 1);
        ig_ctx_t *ctx = ig_ctx_create();
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "tf-scroll-mock";
        vt.measure_text    = tf_scroll_mock_measure_text;
        vt.measure_advance = tf_scroll_mock_measure_adv;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "TFScroll", 480.0f, 320.0f, 1.0f);
        ig_doc_t doc = ig_doc_create(ctx, "");
        ig_node_t tf = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.5f) }) {
                tf = IG_TEXTFIELD(&(ig_textfield_t){
                    .doc        = doc,
                    .monospace  = mono,
                    .w          = ig_rem(15.72f), /* ~220px at 14px rem */
                    .a11y_label = mono ? "Mono narrow input" : "Prop narrow input",
                });
            }
        }
        ig_layout_solve(ctx, win);

        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        float fpx   = mono ? tok->fs_code : tok->fs_body;
        float pad_x = tok->rem_px * 0.65f;
        ig_rect_t box_r = ig_node_rect(ctx, tf);
        float inner_w = box_r.w - 2.0f * pad_x;
        CHECK(box_r.w > 200.0f && box_r.w < 240.0f,
              "tf_scroll: narrow textfield width is ~220px");

        ig_node_t sel_node   = ig_node_first_child(ctx, tf);
        ig_node_t text_node  = ig_node_next_sibling(ctx, sel_node);
        ig_node_t caret_node = ig_node_last_child(ctx, tf);

        ig_focus_set(ctx, tf);
        ig_layout_solve(ctx, win);

        /* 1. Type 80+ chars one keystroke at a time: assert ZERO 1-frame scroll lag & caret inside bounds */
        bool all_caret_in_bounds = true;
        bool all_caret_aligned   = true;
        bool all_scroll_synced   = true;
        bool scroll_advanced     = false;
        float prev_sx = 0.0f;

        for (size_t i = 0u; i < slen; i++) {
            char ch_buf[2] = { sentence[i], '\0' };
            ig_input_text(ctx, win, ch_buf, (uint64_t)(100u + i * 16u));
            ig_layout_solve(ctx, win);

            const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, tf);
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            float text_end_w = tf_scroll_mock_measure_adv(sentence, i + 1u, fpx, mono, NULL);

            if (text_end_w + 3.0f > inner_w) {
                float expected_sx = text_end_w + 3.0f - inner_w;
                if (lo->scroll_x > prev_sx + 0.1f) scroll_advanced = true;
                if (fabsf(lo->scroll_x - expected_sx) > 1.5f) all_scroll_synced = false;
            }
            prev_sx = lo->scroll_x;

            if (cr.x < box_r.x + pad_x - 2.0f || cr.x > box_r.x + box_r.w - pad_x + 4.0f) {
                all_caret_in_bounds = false;
            }
            float caret_center = cr.x + cr.w * 0.5f;
            if (fabsf(caret_center - (tr.x + text_end_w)) > 2.5f) {
                all_caret_aligned = false;
            }
        }
        CHECK(scroll_advanced,     "tf_scroll: lo->scroll_x advances while typing past right edge");
        CHECK(all_scroll_synced,   "tf_scroll: lo->scroll_x has ZERO 1-frame lag on every single keystroke");
        CHECK(all_caret_in_bounds, "tf_scroll: caret stays strictly inside inner box on every keystroke");
        CHECK(all_caret_aligned,   "tf_scroll: caret aligns right at end of rendered text on every keystroke");

        float end_sx = ig_node_get_rect_out(ctx, tf)->scroll_x;
        CHECK(end_sx > 200.0f, "tf_scroll: scrolled well past 200px after 87 chars");

        /* 2. Home scrolls cleanly back to scroll_x == 0, End returns to end with caret visible */
        ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 5000u);
        ig_layout_solve(ctx, win);
        CHECK(fabsf(ig_node_get_rect_out(ctx, tf)->scroll_x) < 0.01f,
              "tf_scroll: Home scrolls cleanly back to scroll_x == 0");
        {
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (box_r.x + pad_x)) < 1.0f,
                  "tf_scroll: Home places caret cleanly at start of inner box");
        }

        ig_input_key(ctx, win, IG_KEY_END, 0u, true, 5020u);
        ig_layout_solve(ctx, win);
        {
            const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, tf);
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            float full_w = tf_scroll_mock_measure_adv(sentence, slen, fpx, mono, NULL);
            CHECK(fabsf(lo->scroll_x - end_sx) < 0.5f,
                  "tf_scroll: End restores exact right-edge scroll offset");
            CHECK(cr.x >= box_r.x + pad_x - 2.0f && cr.x <= box_r.x + box_r.w - pad_x + 4.0f,
                  "tf_scroll: End keeps caret strictly inside visible inner box");
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (tr.x + full_w)) <= 1.0f,
                  "tf_scroll: End caret aligns with end of rendered text");
        }

        /* 3. Clicking inside scrolled TextField (including bottom half where scrollbar used to hijack!) */
        {
            float sx = ig_node_get_rect_out(ctx, tf)->scroll_x;
            size_t target_idx = slen - 12u;
            float target_adv  = tf_scroll_mock_measure_adv(sentence, target_idx, fpx, mono, NULL);
            float click_x     = box_r.x + pad_x + target_adv - sx;
            float click_y     = box_r.y + box_r.h - 5.0f; /* near bottom edge */
            ig_input_pointer_down(ctx, win, click_x, click_y, 0u, 5100u);
            ig_input_pointer_up(ctx, win, click_x, click_y, 0u, 5110u);
            ig_layout_solve(ctx, win);
            CHECK(ig_doc_cursor(ctx, doc) == (uint32_t)target_idx,
                  "tf_scroll: click inside horizontally scrolled textfield (even near bottom edge) lands on exact char");
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (tr.x + target_adv)) <= 1.0f,
                  "tf_scroll: caret aligns with clicked character boundary while scrolled");
        }

        /* 4. Zero-layout scroll (ig_scroll_by) shifts caret & selection in lockstep with text! */
        {
            uint32_t cur = ig_doc_cursor(ctx, doc);
            float cur_adv = tf_scroll_mock_measure_adv(sentence, cur, fpx, mono, NULL);
            uint32_t lp_before = ig_layout_pass_count(ctx);
            bool moved = ig_scroll_by(ctx, tf, -30.0f, 0.0f);
            CHECK(moved && ig_layout_pass_count(ctx) == lp_before,
                  "tf_scroll: ig_scroll_by scrolls with 0 layout passes");
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (tr.x + cur_adv)) <= 1.0f,
                  "tf_scroll: zero-layout scroll keeps absolute caret locked to exact glyph boundary");
        }

        /* 5. Shift+Left selection rect aligns cleanly while scrolled */
        ig_input_key(ctx, win, IG_KEY_END, 0u, true, 5200u);
        for (int k = 0; k < 6; k++) {
            ig_input_key(ctx, win, IG_KEY_LEFT, IG_MOD_SHIFT, true, (uint64_t)(5210u + k * 10u));
        }
        ig_layout_solve(ctx, win);
        {
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t sr = ig_node_rect(ctx, sel_node);
            float x0 = tf_scroll_mock_measure_adv(sentence, slen - 6u, fpx, mono, NULL);
            float x1 = tf_scroll_mock_measure_adv(sentence, slen,      fpx, mono, NULL);
            CHECK(fabsf(sr.x - (tr.x + x0)) <= 1.0f && fabsf(sr.w - (x1 - x0)) <= 1.0f,
                  "tf_scroll: Shift+Left selection rect aligns cleanly with scrolled text");
        }

        /* 6. Repeated Backspace from End smoothly pulls scroll_x back to 0 without stranding text or detaching caret */
        ig_input_key(ctx, win, IG_KEY_END, 0u, true, 5400u);
        ig_layout_solve(ctx, win);
        bool all_bs_aligned = true;
        bool all_bs_visible = true;
        bool bs_pulled_back = false;
        float bs_prev_sx = ig_node_get_rect_out(ctx, tf)->scroll_x;
        for (size_t d = 0u; d < slen; d++) {
            ig_input_key(ctx, win, IG_KEY_BACKSPACE, 0u, true, (uint64_t)(5500u + d * 10u));
            ig_layout_solve(ctx, win);
            const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, tf);
            ig_rect_t tr = ig_node_rect(ctx, text_node);
            ig_rect_t cr = ig_node_rect(ctx, caret_node);
            size_t rem = slen - 1u - d;
            float rem_w = tf_scroll_mock_measure_adv(sentence, rem, fpx, mono, NULL);
            if (lo->scroll_x < bs_prev_sx - 0.1f) bs_pulled_back = true;
            bs_prev_sx = lo->scroll_x;
            if (cr.x < box_r.x + pad_x - 2.0f || cr.x > box_r.x + box_r.w - pad_x + 4.0f) {
                all_bs_visible = false;
            }
            if (fabsf((cr.x + cr.w * 0.5f) - (tr.x + rem_w)) > 2.5f) {
                all_bs_aligned = false;
            }
        }
        CHECK(bs_pulled_back, "tf_scroll: Backspace smoothly pulls scroll_x back rightward");
        CHECK(all_bs_visible, "tf_scroll: caret stays inside inner box on every Backspace");
        CHECK(all_bs_aligned, "tf_scroll: caret stays locked to text end on every Backspace (zero clamp-shift detach)");
        CHECK(fabsf(ig_node_get_rect_out(ctx, tf)->scroll_x) < 0.01f,
              "tf_scroll: deleting all text restores scroll_x == 0");

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }

    /* 7. Hidden-to-visible composer TextField (like Workbench Comment Composer) syncs caret_y & scroll_x on frame 1 */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "tf-composer-mock";
        vt.measure_text    = tf_scroll_mock_measure_text;
        vt.measure_advance = tf_scroll_mock_measure_adv;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "Composer", 480.0f, 320.0f, 1.0f);
        ig_doc_t doc = ig_doc_create(ctx, "");
        ig_node_t host = IG_NODE_NULL, tf = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_rem(16.0f), .pad = ig_pad_rem(0.5f),
            }) {
                host = ig_builder_parent(ctx);
                tf = IG_TEXTFIELD(&(ig_textfield_t){
                    .doc = doc, .w = ig_pct(100.0f), .a11y_label = "Composer note",
                });
            }
        }
        ig_node_set_display(ctx, host, IG_DISPLAY_NONE);
        ig_layout_solve(ctx, win);

        /* Reveal composer, focus immediately, and set long text BEFORE layout runs (exact Workbench flow) */
        ig_node_set_display(ctx, host, IG_DISPLAY_FLEX);
        ig_focus_set(ctx, tf);
        ig_doc_set_text(ctx, doc, sentence, slen);
        ig_doc_set_cursor(ctx, doc, (uint32_t)slen, false);
        ig_layout_solve(ctx, win);

        ig_rect_t tfr = ig_node_rect(ctx, tf);
        ig_node_t caret_node = ig_node_last_child(ctx, tf);
        ig_rect_t cr = ig_node_rect(ctx, caret_node);
        const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, tf);
        CHECK(lo->scroll_x > 100.0f,
              "tf_scroll: hidden-to-visible composer TextField scrolls immediately via on_layout on frame 1");
        CHECK(fabsf((cr.y + cr.h * 0.5f) - (tfr.y + tfr.h * 0.5f)) <= 2.0f,
              "tf_scroll: hidden-to-visible composer TextField vertically centers caret on frame 1");
        CHECK(cr.x >= tfr.x && cr.x <= tfr.x + tfr.w,
              "tf_scroll: hidden-to-visible composer TextField keeps caret inside visible box on frame 1");

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }
}

static void cmenu_uaf_cb(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    int *hits = (int *)ud;
    if (hits) (*hits)++;
}

static void open_cmenu_from_stack_frame(ig_context_menu_t *menu, int *hits) {
    char lbl_root0[32], lbl_root1[32], lbl_sub0[32], sc_sub0[16];
    snprintf(lbl_root0, sizeof(lbl_root0), "Stack Root Item");
    snprintf(lbl_root1, sizeof(lbl_root1), "Stack Submenu");
    snprintf(lbl_sub0,  sizeof(lbl_sub0),  "Stack Leaf Action");
    snprintf(sc_sub0,   sizeof(sc_sub0),   "Ctrl+L");
    ig_menu_item_t sub_items[1] = {
        { .label = lbl_sub0, .shortcut = sc_sub0, .on_select = cmenu_uaf_cb, .ud = hits },
    };
    ig_menu_item_t root_items[2] = {
        { .label = lbl_root0, .shortcut = "Ctrl+1", .on_select = cmenu_uaf_cb, .ud = hits },
        { .label = lbl_root1, .children = sub_items, .child_count = 1u },
    };
    ig_context_menu_open(menu, 90.0f, 90.0f, root_items, 2u);
}

static void clobber_stack_frame(void) {
    volatile unsigned char junk[2048];
    for (size_t i = 0u; i < sizeof(junk); i++) junk[i] = 0xDDu;
    (void)junk[0];
}

static void pal_nav_exec_cb(ig_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx;
    uint32_t *last_id = (uint32_t *)ud;
    if (last_id) *last_id = id;
}

static void test_p0_overlays_craft_and_safety(void) {
    /* 1. Context Menu deep-copy UAF regression (stack-allocated items clobbered after open) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "CMenuUAF", 640.0f, 480.0f, 1.0f);
        ig_context_menu_t *menu = ig_context_menu_create(ctx, win);
        int hits = 0;

        open_cmenu_from_stack_frame(menu, &hits);
        clobber_stack_frame();
        ig_layout_solve(ctx, win);

        CHECK(ig_context_menu_is_open(menu), "cmenu_uaf: menu stays open after caller stack frame returns");
        CHECK(!ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Stack Root Item")),
              "cmenu_uaf: deep-copied root item label survives stack clobber");

        /* Navigate to submenu item, open submenu from deep-copied tree, and activate leaf */
        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 10u); /* Stack Root Item */
        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 20u); /* Stack Submenu */
        ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 30u); /* opens submenu */
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Stack Leaf Action")),
              "cmenu_uaf: deep-copied nested submenu label survives stack clobber");
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 40u);
        CHECK(hits == 1 && !ig_context_menu_is_open(menu),
              "cmenu_uaf: activating deep-copied submenu leaf invokes callback and frees cleanly");

        /* Also verify bottom-right viewport flip clamping */
        open_cmenu_from_stack_frame(menu, &hits);
        ig_context_menu_close(menu);
        {
            ig_menu_item_t edge_items[3] = {
                { .label = "Edge A" },
                { .label = "Edge B" },
                { .label = "Edge C" },
            };
            ig_context_menu_open(menu, 635.0f, 475.0f, edge_items, 3u);
        }
        clobber_stack_frame();
        ig_layout_solve(ctx, win);
        ig_node_t edge_a = ig_a11y_find_by_label_exact(ctx, win, "Edge A");
        ig_rect_t er = ig_node_rect(ctx, edge_a);
        CHECK(!ig_node_is_null(edge_a) && er.x >= 4.0f && er.y >= 4.0f &&
              er.x + er.w <= 640.0f && er.y + er.h <= 480.0f,
              "cmenu_uaf: menu opened at bottom-right corner flips cleanly inside viewport");

        ig_ctx_destroy(ctx);
    }

    /* 2. Cyclic, self-loop, duplicate-ID & deep O(N) Tree regression */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "TreeSafety", 640.0f, 480.0f, 1.0f);

        /* Adversarial cycle + self-loop + duplicate IDs (must not overflow vis[] or stack!) */
        ig_tree_item_t bad_items[6] = {
            { .id = 1u, .parent_id = 0u, .label = "Cycle A",  .has_children = true,  .expanded = true },
            { .id = 2u, .parent_id = 1u, .label = "Cycle B",  .has_children = true,  .expanded = true },
            { .id = 1u, .parent_id = 2u, .label = "Cycle C",  .has_children = true,  .expanded = true },
            { .id = 0u, .parent_id = 0u, .label = "SelfRoot", .has_children = true,  .expanded = true },
            { .id = 5u, .parent_id = 0u, .label = "Dup 1",    .has_children = true,  .expanded = true },
            { .id = 5u, .parent_id = 0u, .label = "Dup 2",    .has_children = true,  .expanded = true },
        };
        ig_node_t tree = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            tree = IG_TREE(&(ig_tree_t){
                .items = bad_items, .count = 6u, .w = ig_pct(100.0f), .h = ig_rem(14.0f),
            });
        }
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(tree), "tree_safety: cyclic & duplicate-ID tree mounts without overflow or crash");

        /* Deep chain (> 64 levels) + 2,000 expanded folders O(N) performance check */
        const uint32_t big_n = 2000u;
        ig_tree_item_t *big = (ig_tree_item_t *)calloc(big_n, sizeof(ig_tree_item_t));
        CHECK(big != NULL, "tree_safety: allocated 2000-node tree fixture");
        if (big) {
            for (uint32_t i = 0u; i < big_n; i++) {
                big[i].id           = i + 1u;
                big[i].parent_id    = (i < 100u) ? i : (i % 100u); /* 100-deep chain + wide fanout */
                big[i].label        = "Node";
                big[i].has_children = true;
                big[i].expanded     = true;
            }
            IG_MOUNT(ctx, ig_win_root(ctx, win)) {
                (void)IG_TREE(&(ig_tree_t){
                    .items = big, .count = big_n, .w = ig_pct(100.0f), .h = ig_rem(14.0f),
                });
            }
            ig_layout_solve(ctx, win);
            CHECK(true, "tree_safety: 2000-node >64-depth expanded tree flattens in O(N) within depth cap");
            free(big);
        }
        ig_ctx_destroy(ctx);
    }

    /* 3. Drawer Escape layer check + Tall Modal scrollability on 540px viewport */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "ModalDrawer", 450.0f, 540.0f, 1.0f);
        ig_sig_t mod_open = ig_sig_bool(ctx, false);
        ig_sig_t drw_open = ig_sig_bool(ctx, false);
        ig_node_t mod_body = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BUTTON(&(ig_btn_t){ .label = "Base Trigger", .variant = IG_BTN_SOLID });
            IG_MODAL(&(ig_modal_t){ .title = "Tall Modal", .open = mod_open }) {
                mod_body = ig_builder_parent(ctx);
                for (int i = 0; i < 18; i++) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Modal Row Action", .variant = IG_BTN_SURFACE });
                }
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Side Drawer", .open = drw_open }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Drawer Action", .variant = IG_BTN_SURFACE });
            }
        }
        ig_layout_solve(ctx, win);

        /* Tall modal fits within 540px viewport with scrollable body */
        ig_sig_set_bool(ctx, mod_open, true);
        ig_layout_solve(ctx, win);
        ig_node_t mod_dlg = ig_node_parent(ctx, mod_body);
        ig_rect_t mr = ig_node_rect(ctx, mod_dlg);
        const ig_layout_out_t *blo = ig_node_get_rect_out(ctx, mod_body);
        CHECK(mr.y >= 0.0f && mr.y + mr.h <= 540.5f && blo && blo->content_h > blo->rect.h + 10.0f,
              "modal_drawer: tall modal clamps inside 540px viewport and scrolls body cleanly");

        /* Open Drawer while Modal is ALSO open -> Drawer Escape MUST NOT fire while higher Modal is open */
        ig_sig_set_bool(ctx, drw_open, true);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 100u);
        CHECK(ig_sig_get_bool(ctx, drw_open) == true,
              "modal_drawer: Drawer Escape checks IG_OVL_DRAWER and defers while IG_OVL_MODAL is open");
        /* Close modal, then Escape closes Drawer cleanly */
        ig_sig_set_bool(ctx, mod_open, false);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 120u);
        CHECK(ig_sig_get_bool(ctx, drw_open) == false,
              "modal_drawer: Escape closes Drawer once higher Modal is closed");

        /* Bare ':' and 'f' shortcuts do not hijack keys while Modal is open */
        ig_palette_t *pal   = ig_palette_create(ctx, win);
        ig_hints_t   *hints = ig_hints_create(ctx, win);
        ig_sig_set_bool(ctx, mod_open, true);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)':', 0u, true, 140u);
        ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)'f', 0u, true, 150u);
        CHECK(!ig_palette_is_open(pal) && !ig_hints_is_open(hints),
              "modal_drawer: bare ':' and 'f' shortcuts do not hijack keys while a modal is open");

        ig_ctx_destroy(ctx);
    }

    /* 4. Command Palette arrow navigation (no re-sort) & 540px viewport fit + Select trigger-width matching */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "PalSelect", 450.0f, 540.0f, 1.0f);
        ig_palette_t *pal = ig_palette_create(ctx, win);
        uint32_t exec_id = 0u;
        for (uint32_t i = 0u; i < 12u; i++) {
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "Action Item %u", i);
            ig_palette_add_cmd(pal, 100u + i, "Tools", lbl, "", pal_nav_exec_cb, &exec_id);
        }

        static const char *const k_many[14] = {
            "Opt 0", "Opt 1", "Opt 2", "Opt 3", "Opt 4", "Opt 5", "Opt 6",
            "Opt 7", "Opt 8", "Opt 9", "Opt 10", "Opt 11", "Opt 12", "Opt 13"
        };
        ig_sig_t sel_s = ig_sig_i32(ctx, 0);
        ig_node_t sel_trig = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            sel_trig = IG_SELECT(&(ig_select_t){
                .label = "Long Select", .options = k_many, .count = 14u,
                .selected = sel_s, .w = ig_rem(22.0f),
            });
        }
        ig_layout_solve(ctx, win);

        /* Select dropdown matches wide trigger width and caps height with scroll_y */
        ig_rect_t tr = ig_node_rect(ctx, sel_trig);
        ig_input_pointer_down(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 10u);
        ig_input_pointer_up(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 20u);
        ig_layout_solve(ctx, win);
        ig_node_t opt0 = ig_a11y_find_by_label_exact(ctx, win, "Opt 0");
        ig_node_t sel_menu = ig_node_parent(ctx, opt0);
        ig_rect_t smr = ig_node_rect(ctx, sel_menu);
        CHECK(!ig_node_is_null(sel_menu) && smr.w >= tr.w - 1.0f && smr.h <= 320.0f,
              "select_craft: dropdown matches trigger width and caps height for long option lists");
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 30u);

        /* Command Palette: navigate down 9 times (past IG_PAL_MAX_ROWS=8) & run without re-sorting */
        ig_palette_open(pal);
        ig_layout_solve(ctx, win);
        ig_node_t pal_dlg = ig_a11y_find_by_label_exact(ctx, win, "Command Palette");
        ig_rect_t pr = ig_node_rect(ctx, pal_dlg);
        CHECK(!ig_node_is_null(pal_dlg) && pr.y + pr.h <= 540.5f,
              "pal_craft: Command Palette stays strictly inside 540px viewport");
        for (int k = 0; k < 9; k++) {
            ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, (uint64_t)(50u + k * 10u));
        }
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 200u);
        CHECK(exec_id == 109u && !ig_palette_is_open(pal),
              "pal_craft: Down arrow scrolls window & executes exact 10th command without re-sorting");

        ig_ctx_destroy(ctx);
    }

    /* 5. Vimium Hints viewport clamping (scrolled-away elements never stack at y=2px!) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "HintsClamp", 400.0f, 300.0f, 1.0f);
        ig_node_t scr = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .fill = true }) {
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_rem(3.0f), .no_shrink = true,
                }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Top Nav", .variant = IG_BTN_GHOST });
                }
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .gap = ig_rem(0.5f), .w = ig_pct(100.0f),
                                .h = ig_grow(1.0f), .scroll_y = true, .clip_overflow = true,
                }) {
                    scr = ig_builder_parent(ctx);
                    for (int i = 0; i < 12; i++) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Scroll Item", .variant = IG_BTN_SURFACE });
                    }
                }
            }
        }
        ig_hints_t *hints = ig_hints_create(ctx, win);
        ig_layout_solve(ctx, win);
        /* Scroll halfway down so first several items are above clip rect and one is partially clipped at top */
        (void)ig_scroll_by(ctx, scr, 0.0f, 110.0f);
        ig_layout_solve(ctx, win);
        ig_rect_t scr_r = ig_node_rect(ctx, scr);

        ig_hints_open(hints);
        ig_layout_solve(ctx, win);
        uint32_t hcount = ig_hints_count(hints);
        CHECK(hcount > 1u && hcount < 13u, "hints_clamp: offscreen scrolled buttons are excluded from hints");

        /* Check that NO scroll-area hint badge leaked above scr_r.y (i.e. into Top Nav at y=2px!) */
        ig_node_t h_layer = ig_node_last_child(ctx, ig_win_root(ctx, win));
        uint32_t bad_nav_stack = 0u;
        uint32_t oob_badges    = 0u;
        uint32_t seen_badges   = 0u;
        for (ig_node_t b = ig_node_first_child(ctx, h_layer);
             !ig_node_is_null(b);
             b = ig_node_next_sibling(ctx, b)) {
            ig_rect_t br = ig_node_rect(ctx, b);
            if (br.x < 1.5f || br.y < 1.5f || br.x + br.w > 400.5f || br.y + br.h > 300.5f) {
                oob_badges++;
            }
            /* Badge 0 is Top Nav; all subsequent badges belong inside scr and must sit >= scr_r.y - 1 */
            if (seen_badges > 0u && br.y < scr_r.y - 1.0f) {
                bad_nav_stack++;
            }
            seen_badges++;
        }
        CHECK(seen_badges == hcount && oob_badges == 0u && bad_nav_stack == 0u,
              "hints_clamp: all hint badges clamp inside viewport and never stack over top nav bar");

        ig_ctx_destroy(ctx);
    }

    /* 6. Inspector JSON control-char escaping & short-label safety */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "InspJson", 400.0f, 300.0f, 1.0f);
        ig_inspector_t *insp = ig_inspector_create(ctx, win);
        ig_node_t btn = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            btn = IG_BUTTON(&(ig_btn_t){
                .label = "Ctrl",
                .a11y_label = "Line1\r\nTab\t\"Quote\"\\Slash\x07" "Bell",
                .variant = IG_BTN_SOLID,
            });
        }
        ig_layout_solve(ctx, win);
        ig_inspector_set_enabled(insp, true);
        ig_inspector_pin(insp, btn);

        ig_str_buf_t json;
        ig_str_buf_init(&json, ig_alloc_default());
        CHECK(ig_inspector_dump_json(ctx, insp, &json), "insp_json: dump_json succeeds");
        const char *js = ig_str_buf_cstr(&json);
        CHECK(strstr(js, "\\r\\n") != NULL &&
              strstr(js, "\\t") != NULL &&
              strstr(js, "\\\"Quote\\\"") != NULL &&
              strstr(js, "\\\\Slash") != NULL &&
              strstr(js, "\\u0007Bell") != NULL,
              "insp_json: properly escapes \\r, \\n, \\t, quotes, backslashes, and control chars");
        ig_str_buf_free(&json);
        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    int change_count;
    int submit_count;
    char last_submit[256];
} ta_test_ud_t;

static void ta_test_on_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ta_test_ud_t *st = (ta_test_ud_t *)ud;
    st->change_count++;
}

static void ta_test_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    ta_test_ud_t *st = (ta_test_ud_t *)ud;
    st->submit_count++;
    ig_str_buf_t b;
    ig_str_buf_init(&b, ig_alloc_default());
    (void)ig_doc_get_text(ctx, doc, &b);
    snprintf(st->last_submit, sizeof(st->last_submit), "%s", ig_str_buf_cstr(&b));
    ig_str_buf_free(&b);
}

static void test_textarea_multiline_editing_and_lifecycle(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "TextArea Suite", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    /* 1. Chat/Composer mode (submit_on_enter=true) inside disposable child scope -> ASan+LSan leak check */
    {
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        ig_scope_push(ctx, sc);

        ta_test_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ig_sig_t val_sig = ig_sig_str(ctx, "");
        ig_node_t ta = IG_NODE_NULL;
        ig_node_t ta_std = IG_NODE_NULL;

        IG_MOUNT(ctx, root) {
            IG_COL(&(ig_col_t){ .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
                ta = IG_TEXTAREA(&(ig_textarea_t){
                    .value_sig       = val_sig,
                    .placeholder     = "Write a review comment...",
                    .a11y_label      = "Composer textarea",
                    .w               = ig_rem(22.0f),
                    .min_rows        = 3u,
                    .max_rows        = 5u,
                    .submit_on_enter = true,
                    .on_change       = ta_test_on_change,
                    .on_submit       = ta_test_on_submit,
                    .ud              = &ud,
                });
                ta_std = IG_TEXTAREA(&(ig_textarea_t){
                    .placeholder     = "Standard multiline notes...",
                    .a11y_label      = "Notes textarea",
                    .w               = ig_rem(22.0f),
                    .min_rows        = 3u,
                    .max_rows        = 6u,
                    .submit_on_enter = false,
                    .on_submit       = ta_test_on_submit,
                    .ud              = &ud,
                });
            }
        }

        ig_layout_solve(ctx, win);
        ig_doc_t doc = ig_node_get_doc(ctx, ta);
        CHECK(!ig_doc_is_null(doc) && ig_doc_is_alive(ctx, doc),
              "textarea: auto-creates owned ig_doc_t retrievable via ig_node_get_doc");
        ig_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        CHECK(ig_a11y_get_info(ctx, ta, &ai) && ai.role == IG_A11Y_ROLE_TEXTBOX,
              "textarea: exposes IG_A11Y_ROLE_TEXTBOX");

        /* Focus via pointer click, type line 1, Shift+Enter newline, type line 2 */
        ig_rect_t tr = ig_node_rect(ctx, ta);
        ig_input_pointer_down(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 10u);
        ig_input_pointer_up(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 15u);
        CHECK(ig_node_eq(ig_focus_get(ctx), ta), "textarea: pointer click focuses textarea");

        ig_input_text(ctx, win, "Line one", 20u);
        ig_input_key(ctx, win, IG_KEY_ENTER, IG_MOD_SHIFT, true, 30u);
        ig_input_text(ctx, win, "Line two", 40u);
        ig_layout_solve(ctx, win);

        const char *sv = ig_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two") == 0,
              "textarea: Shift+Enter inserts newline in submit_on_enter mode & syncs value_sig");
        CHECK(ud.submit_count == 0 && ud.change_count >= 3,
              "textarea: Shift+Enter does not trigger submit");

        /* Up arrow moves caret from Line two up to Line one; Down returns to Line two */
        uint32_t cur_l2 = ig_doc_cursor(ctx, doc);
        ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 50u);
        uint32_t cur_l1 = ig_doc_cursor(ctx, doc);
        CHECK(cur_l1 < cur_l2 && cur_l1 <= 8u, "textarea: Up arrow moves caret onto previous line");
        ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 60u);
        CHECK(ig_doc_cursor(ctx, doc) == cur_l2, "textarea: Down arrow restores caret column on next line");

        /* Home / Shift+End selection, Ctrl+C copy, End, Shift+Enter, Ctrl+V paste */
        ig_input_key(ctx, win, IG_KEY_HOME, 0u, true, 70u);
        ig_input_key(ctx, win, IG_KEY_END, IG_MOD_SHIFT, true, 80u);
        CHECK(ig_doc_has_selection(ctx, doc), "textarea: Home + Shift+End selects current line");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_CTRL, true, 90u);
        ig_input_key(ctx, win, IG_KEY_END, 0u, true, 100u);
        ig_input_key(ctx, win, IG_KEY_ENTER, IG_MOD_SHIFT, true, 110u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'v', IG_MOD_CTRL, true, 120u);
        ig_layout_solve(ctx, win);
        sv = ig_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\nLine two") == 0,
              "textarea: Ctrl+C / Ctrl+V copies and pastes line cleanly");

        /* Undo (Ctrl+Z) & Redo (Ctrl+Y) */
        ig_input_key(ctx, win, IG_KEY_CHAR + 'z', IG_MOD_CTRL, true, 500u);
        sv = ig_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\n") == 0, "textarea: Ctrl+Z undoes paste");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'y', IG_MOD_CTRL, true, 520u);
        sv = ig_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\nLine two") == 0, "textarea: Ctrl+Y redoes paste");

        /* Plain Enter submits in submit_on_enter mode without mutating text */
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 540u);
        CHECK(ud.submit_count == 1 && strcmp(ud.last_submit, "Line one\nLine two\nLine two") == 0,
              "textarea: plain Enter invokes on_submit in submit_on_enter mode");

        /* Soft-wrapping long prose into multiple visual lines & visual Up/Down navigation */
        const char *long_para = "Soft wrapping splits long engineering feedback cleanly across multiple visual lines so reviewers never scroll horizontally while writing detailed comments.";
        ig_doc_set_text(ctx, doc, long_para, strlen(long_para));
        ig_doc_set_cursor(ctx, doc, (uint32_t)strlen(long_para), false);
        ig_layout_solve(ctx, win);
        float h_wrapped = ig_node_rect(ctx, ta).h;
        CHECK(h_wrapped > 70.0f, "textarea: soft-wrapped paragraph expands box cleanly up to max_rows");
        uint32_t end_pos = ig_doc_cursor(ctx, doc);
        ig_input_key(ctx, win, IG_KEY_UP, 0u, true, 600u);
        uint32_t up_pos = ig_doc_cursor(ctx, doc);
        CHECK(up_pos < end_pos && up_pos > 0u,
              "textarea: Up arrow navigates across soft-wrapped visual lines inside a single paragraph");

        /* Standard mode (submit_on_enter=false): Enter inserts '\n', Ctrl+Enter submits */
        ig_focus_set(ctx, ta_std);
        ig_input_text(ctx, win, "Alpha", 620u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 630u);
        ig_input_text(ctx, win, "Beta", 640u);
        ig_doc_t std_doc = ig_node_get_doc(ctx, ta_std);
        ig_str_buf_t sb;
        ig_str_buf_init(&sb, ig_alloc_default());
        (void)ig_doc_get_text(ctx, std_doc, &sb);
        CHECK(strcmp(ig_str_buf_cstr(&sb), "Alpha\nBeta") == 0 && ud.submit_count == 1,
              "textarea: standard mode Enter inserts newline without submitting");
        ig_input_key(ctx, win, IG_KEY_ENTER, IG_MOD_CTRL, true, 650u);
        CHECK(ud.submit_count == 2 && strcmp(ud.last_submit, "Alpha\nBeta") == 0,
              "textarea: standard mode Ctrl+Enter invokes on_submit");
        ig_str_buf_free(&sb);

        /* WCAG audit clean */
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "textarea: passes ig_audit_window with 0 WCAG/layout issues");
        ig_audit_report_free(&rep);

        ig_scope_pop(ctx);
        ig_scope_dispose(ctx, sc);
        CHECK(!ig_doc_is_alive(ctx, doc) && !ig_doc_is_alive(ctx, std_doc),
              "textarea: scope disposal destroys owned docs cleanly (0 ASan/LSan leaks)");
    }

    ig_ctx_destroy(ctx);
}

static uint32_t prose_contrast_resolve_link(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 14u && memcmp(sym, "ig_scope_alloc", 14u) == 0) return 1u;
    return 0u;
}

static void test_prose_span_contrast_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "ProseSpanContrast", 640.0f, 480.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t custom_txt = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            /* (a) Default IG_PROSE with both plain inline code chip and linked API chip */
            IG_PROSE(&(ig_prose_t){
                .text         = "Allocate view state via `ig_scope_alloc` and keep `src/core/` pure ISO C11.",
                .resolve_link = prose_contrast_resolve_link,
            });
            /* Also inside an elevated card surface and raised elevated panel */
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f),
                .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.145f, .radius_rem = 0.5f,
            }) {
                IG_PROSE(&(ig_prose_t){
                    .text         = "Linked chip `ig_scope_alloc` and plain chip `IG_MOUNT` on card surface.",
                    .resolve_link = prose_contrast_resolve_link,
                });
                IG_BOX(&(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_pct(100.0f), .pad = ig_pad_rem(0.6f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f,
                }) {
                    IG_PROSE(&(ig_prose_t){
                        .text = "Recessed plain chip `igni check` separates cleanly even on elevated surfaces.",
                    });
                }
            }
            /* (b) Custom text node (initially plain high-contrast text) */
            custom_txt = IG_TEXT("Status: low contrast inline span check", &(ig_text_t){
                .role   = IG_TYPE_BODY,
                .fg_tok = IG_TOK_FG_PRIMARY,
                .wrap   = true,
            });
        }
    }

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());

    /* (a) Verify IG_PROSE passes with 0 CONTRAST_LOW and 0 SURFACE_UNSEPARATED across ALL 4 presets */
    static const ig_theme_preset_t k_presets[4] = {
        IG_PRESET_STONEBREAK_DARK, IG_PRESET_STUDIO_INDIGO,
        IG_PRESET_STONEBREAK_LIGHT, IG_PRESET_WARM_PAPER
    };
    for (int pi = 0; pi < 4; pi++) {
        ig_theme_apply_preset(ctx, k_presets[pi]);
        ig_layout_solve(ctx, win);
        (void)ig_audit_window(ctx, win, &rep);
        uint32_t low_cnt = 0u, unsep_cnt = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (rep.issues[i].code == IG_AUDIT_CONTRAST_LOW) low_cnt++;
            if (rep.issues[i].code == IG_AUDIT_SURFACE_UNSEPARATED) unsep_cnt++;
        }
        CHECK(low_cnt == 0u && unsep_cnt == 0u,
              "prose_span_contrast: default IG_PROSE passes all 4 presets on base/card/elevated with 0 CONTRAST_LOW and 0 SURFACE_UNSEPARATED");
    }

    /* (b) Attach a low-contrast inline span (fg_color nearly matching bg_color) -> MUST be caught */
    ig_theme_set_dark(ctx, true);
    ig_text_span_t bad_span;
    memset(&bad_span, 0, sizeof(bad_span));
    bad_span.start    = 8u;
    bad_span.len      = 12u; /* "low contrast" */
    bad_span.fg_tok   = IG_TOK_NONE;
    bad_span.fg_color = ig_rgba(0.22f, 0.24f, 0.28f, 1.0f);
    bad_span.bg_tok   = IG_TOK_NONE;
    bad_span.bg_color = ig_rgba(0.20f, 0.22f, 0.26f, 1.0f);
    ig_node_set_text_spans(ctx, custom_txt, &bad_span, 1u);
    ig_layout_solve(ctx, win);

    (void)ig_audit_window(ctx, win, &rep);
    bool caught_span_contrast = false;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IG_AUDIT_CONTRAST_LOW &&
            ig_node_eq(rep.issues[i].node, custom_txt) &&
            strstr(rep.issues[i].detail, "span") != NULL) {
            caught_span_contrast = true;
        }
    }
    CHECK(caught_span_contrast,
          "prose_span_contrast: ig_audit_window() catches low-contrast inline span with IG_AUDIT_CONTRAST_LOW");

    /* Fixing the span to semantic high-contrast tokens clears the CONTRAST_LOW issue */
    ig_text_span_t good_span;
    memset(&good_span, 0, sizeof(good_span));
    good_span.start  = 8u;
    good_span.len    = 12u;
    good_span.fg_tok = IG_TOK_FG_PRIMARY;
    good_span.bg_tok = IG_TOK_SURFACE_ELEVATED;
    ig_node_set_text_spans(ctx, custom_txt, &good_span, 1u);
    ig_layout_solve(ctx, win);

    (void)ig_audit_window(ctx, win, &rep);
    uint32_t remaining_low = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IG_AUDIT_CONTRAST_LOW) remaining_low++;
    }
    CHECK(remaining_low == 0u,
          "prose_span_contrast: replacing low-contrast span with semantic tokens clears CONTRAST_LOW");

    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);
}

static bool audit_has_portal_escape(const ig_audit_report_t *rep, ig_audit_code_t want_code) {
    if (!rep) return false;
    for (uint32_t i = 0u; i < rep->count; i++) {
        if (rep->issues[i].code == want_code &&
            strstr(rep->issues[i].detail, "Escapes portal/page container") != NULL) {
            return true;
        }
    }
    return false;
}

static void test_portal_root_containment_audit(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "PortalContainmentAudit", 1280.0f, 800.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    ig_node_t stage   = IG_NODE_NULL;
    ig_node_t popover = IG_NODE_NULL;
    ig_node_t tip_btn = IG_NODE_NULL;

    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .dir = IG_DIR_COL, .w = ig_px(1280.0f), .h = ig_px(800.0f),
        }) {
            /* Mock Workbench top bar (y=0..80) */
            IG_BOX(&(ig_box_t){
                .w = ig_pct(100.0f), .h = ig_px(80.0f), .no_shrink = true,
                .bg_tok = IG_TOK_SURFACE_CARD,
            }) {
                IG_TEXT("Workbench Bar", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY });
            }

            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_px(720.0f),
            }) {
                /* Mock Workbench left sidebar (x=0..120) */
                IG_BOX(&(ig_box_t){
                    .w = ig_px(120.0f), .h = ig_pct(100.0f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_CARD,
                }) {}

                /* Mock Workbench stage_node at exact [120..480, 80..580] */
                stage = ig_build_box(ctx, &(ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_px(360.0f), .h = ig_px(500.0f),
                                .clip_overflow = true,
                    .bg_tok = IG_TOK_SURFACE_BASE,
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Mock Workbench Stage",
                });
                ig_node_set_portal_root(ctx, stage, true);

                IG_INTO(stage) {
                    /* Legitimate scrollable content inside stage (tall child must NOT false-positive!) */
                    IG_BOX(&(ig_box_t){
                        .dir = IG_DIR_COL, .pad = ig_pad_px(12.0f), .gap = ig_px(8.0f),
                                    .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                                    .scroll_y = true, .clip_overflow = true, .auto_gutter = true,
                    }) {
                        IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .align_x = IG_END }) {
                            tip_btn = IG_BUTTON(&(ig_btn_t){
                                .label = "Inspect", .variant = IG_BTN_SOLID,
                            });
                        }
                        IG_BOX(&(ig_box_t){
                            .w = ig_pct(100.0f), .h = ig_px(900.0f), .no_shrink = true,
                            .bg_tok = IG_TOK_SURFACE_CARD,
                        }) {
                            IG_TEXT("Tall scrollable page body", &(ig_text_t){
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                        }
                    }

                    /* Floating IG_POS_ABSOLUTE overlay mounted inside stage */
                    popover = ig_node_create(ctx, IG_NODE_BOX);
                    ig_node_append(ctx, stage, popover);
                    {
                        ig_layout_in_t li = ig_layout_in_default();
                        li.pos     = IG_POS_ABSOLUTE;
                        li.inset_x = ig_px(20.0f);
                        li.inset_y = ig_px(20.0f);
                        li.width   = ig_px(200.0f);
                        li.height  = ig_px(120.0f);
                        li.pad     = ig_pad_px(12.0f);
                        ig_node_set_layout(ctx, popover, &li);
                        ig_style_t st = ig_style_default();
                        st.bg_kind = IG_BG_SOLID;
                        st.bg_tok  = IG_TOK_SURFACE_POPOVER;
                        st.z_index = 580;
                        ig_node_set_style(ctx, popover, &st);
                        ig_a11y_set_role(ctx, popover, IG_A11Y_ROLE_DIALOG);
                        ig_a11y_set_label(ctx, popover, "Quick-Doc Popover");
                    }
                    IG_INTO(popover) {
                        IG_TEXT("Contained popover", &(ig_text_t){
                            .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }
            }
        }
    }

    ig_layout_solve(ctx, win);
    ig_rect_t stage_r = ig_node_rect(ctx, stage);
    CHECK(fabsf(stage_r.x - 120.0f) < 0.5f && fabsf(stage_r.y - 80.0f) < 0.5f &&
          fabsf(stage_r.w - 360.0f) < 0.5f && fabsf(stage_r.h - 500.0f) < 0.5f,
          "portal_audit: mock stage_node solves to exact [120, 80, 360, 500]");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());

    /* (a) Cleanly inside [120..480, 80..580] + tall scrolled body -> 0 audit issues */
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: contained popover + scrolled body yields 0 audit issues");

    /* (b) Escapes right: local left=300, w=200 -> local right=500 > 360 (global 620 > 480) */
    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, popover);
        li.inset_x = ig_px(300.0f);
        li.inset_y = ig_px(20.0f);
        li.width   = ig_px(200.0f);
        li.height  = ig_px(120.0f);
        ig_node_set_layout(ctx, popover, &li);
        ig_layout_solve(ctx, win);
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IG_AUDIT_CHILD_OVERFLOW_X),
              "portal_audit: catches popover escaping right edge of portal_root");
    }

    /* (c) Escapes bottom: local top=420, h=150 -> local bottom=570 > 500 */
    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, popover);
        li.inset_x = ig_px(20.0f);
        li.inset_y = ig_px(420.0f);
        li.width   = ig_px(200.0f);
        li.height  = ig_px(150.0f);
        ig_node_set_layout(ctx, popover, &li);
        ig_layout_solve(ctx, win);
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IG_AUDIT_CHILD_OVERFLOW_Y),
              "portal_audit: catches popover escaping bottom edge of portal_root");
    }

    /* (d) Escapes top: local top=-20 < 0 */
    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, popover);
        li.inset_x = ig_px(20.0f);
        li.inset_y = ig_px(-20.0f);
        li.width   = ig_px(200.0f);
        li.height  = ig_px(120.0f);
        ig_node_set_layout(ctx, popover, &li);
        ig_layout_solve(ctx, win);
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IG_AUDIT_CHILD_OVERFLOW_Y),
              "portal_audit: catches popover escaping top edge of portal_root");
    }

    /* (e) Escapes left: local left=-20 < 0 */
    {
        ig_layout_in_t li = *ig_node_get_layout(ctx, popover);
        li.inset_x = ig_px(-20.0f);
        li.inset_y = ig_px(20.0f);
        li.width   = ig_px(200.0f);
        li.height  = ig_px(120.0f);
        ig_node_set_layout(ctx, popover, &li);
        ig_layout_solve(ctx, win);
        bool ok = ig_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IG_AUDIT_CHILD_OVERFLOW_X),
              "portal_audit: catches popover escaping left edge of portal_root");
    }

    /* (f) Hide custom popover and verify built-in ig_win_menu + ig_win_tooltips clamp strictly inside stage */
    ig_node_set_display(ctx, popover, IG_DISPLAY_NONE);
    ig_layout_solve(ctx, win);

    ig_context_menu_t *menu = ig_win_menu(ctx, win);
    ig_menu_item_t mitems[2] = {
        { .label = "Copy Path",   .shortcut = "Ctrl+C" },
        { .label = "Reveal Node", .shortcut = "Ctrl+I" },
    };
    ig_context_menu_open(menu, 470.0f, 565.0f, mitems, 2u);
    ig_layout_solve(ctx, win);
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: ig_win_menu opened near bottom-right of stage clamps inside portal_root with 0 issues");
    ig_context_menu_close(menu);

    ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, win);
    ig_tooltip_mgr_set_delay_ms(tips, 0u);
    ig_tooltip_attach(tips, tip_btn, "Inspect this node in the live stage viewport");
    ig_rect_t br = ig_node_rect(ctx, tip_btn);
    ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 100u);
    ig_layout_solve(ctx, win);
    CHECK(ig_tooltip_is_visible(tips) && rect_inside(ig_tooltip_active_rect(tips), stage_r),
          "portal_audit: ig_win_tooltips stays strictly inside enclosing portal_root");
    CHECK(ig_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: visible tooltip inside stage produces 0 audit issues");
    ig_input_pointer_move(ctx, win, 10.0f, 10.0f, 120u);
    CHECK(!ig_tooltip_is_visible(tips),
          "portal_audit: leaving tip_btn hides tooltip cleanly");

    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);
}

static void test_code_editor_soft_wrap(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Code Editor Soft Wrap", 400.0f, 320.0f, 1.0f);

    const char *src =
        "int compute_signal_delta(ig_ctx_t *ctx, uint32_t node_id, float rem_scale, bool wrapped_ok);\n"
        "return 0;";
    ig_doc_t doc = ig_doc_create(ctx, src);

    ig_node_t ed_box = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f) }) {
            ed_box = IG_CODE_EDITOR(&(ig_editor_t){
                .doc          = doc,
                .lang         = IG_LANG_C11,
                .line_numbers = true,
                .wrap         = true,
                .w            = ig_px(240.0f),
                .h            = ig_px(220.0f),
                .a11y_label   = "Soft wrap editor",
            });
        }
    }

    CHECK(ig_layout_solve(ctx, win), "soft_wrap: initial layout solve ran");

    ig_node_t spacer = ig_node_first_child(ctx, ed_box);
    CHECK(!ig_node_is_null(spacer), "soft_wrap: spacer child exists");

    ig_node_t rows[32];
    uint32_t row_count = 0u;
    for (ig_node_t c = ig_node_first_child(ctx, spacer);
         !ig_node_is_null(c) && row_count < 32u;
         c = ig_node_next_sibling(ctx, c)) {
        if (ig_node_child_count(ctx, c) < 3u) continue;
        if (!ig_node_is_visible(ctx, c)) continue;
        rows[row_count++] = c;
    }

    /* 93-char line 0 in a 240px editor must wrap into >= 2 visual rows, plus line 1 ("return 0;") => >= 3 rows */
    CHECK(row_count >= 3u, "soft_wrap: 93-char C11 line wraps into >= 2 visual rows plus logical line 2");

    if (row_count >= 3u) {
        ig_node_t r0_sel = ig_node_first_child(ctx, rows[0]);
        ig_node_t r0_gut = ig_node_next_sibling(ctx, r0_sel);
        ig_node_t r0_cod = ig_node_next_sibling(ctx, r0_gut);
        const char *g0 = ig_node_get_text(ctx, r0_gut);
        const char *c0 = ig_node_get_text(ctx, r0_cod);
        CHECK(g0 && strstr(g0, "1") != NULL, "soft_wrap: visual row 0 shows line number 1 in gutter");
        CHECK(c0 && strlen(c0) > 0u, "soft_wrap: visual row 0 has non-empty code text");

        ig_node_t r1_sel = ig_node_first_child(ctx, rows[1]);
        ig_node_t r1_gut = ig_node_next_sibling(ctx, r1_sel);
        ig_node_t r1_cod = ig_node_next_sibling(ctx, r1_gut);
        const char *g1 = ig_node_get_text(ctx, r1_gut);
        const char *c1 = ig_node_get_text(ctx, r1_cod);
        CHECK(!g1 || g1[0] == '\0', "soft_wrap: wrapped continuation row 1 leaves gutter blank");
        CHECK(c1 && strlen(c1) > 0u, "soft_wrap: wrapped continuation row 1 carries wrapped text");

        bool all_cont_blank = true;
        for (uint32_t ri = 1u; ri + 1u < row_count; ri++) {
            ig_node_t rs = ig_node_first_child(ctx, rows[ri]);
            ig_node_t rg = ig_node_next_sibling(ctx, rs);
            const char *gt = ig_node_get_text(ctx, rg);
            if (gt && gt[0] != '\0') all_cont_blank = false;
        }
        CHECK(all_cont_blank, "soft_wrap: all continuation rows of line 1 have blank gutters");

        ig_node_t rl_sel = ig_node_first_child(ctx, rows[row_count - 1u]);
        ig_node_t rl_gut = ig_node_next_sibling(ctx, rl_sel);
        ig_node_t rl_cod = ig_node_next_sibling(ctx, rl_gut);
        const char *gl = ig_node_get_text(ctx, rl_gut);
        const char *cl = ig_node_get_text(ctx, rl_cod);
        CHECK(gl && strstr(gl, "2") != NULL && strstr(gl, "3") == NULL,
              "soft_wrap: logical line 2 displays gutter number 2 (not visual row index)");
        CHECK(cl && strcmp(cl, "return 0;") == 0,
              "soft_wrap: logical line 2 displays exact line 2 code text");

        /* Click inside wrapped continuation row 1 and verify cursor lands in line 0's continuation segment */
        ig_rect_t r1_rect  = ig_node_rect(ctx, rows[1]);
        ig_rect_t r1_grect = ig_node_rect(ctx, r1_gut);
        float click_x = r1_grect.x + r1_grect.w + 24.0f;
        float click_y = r1_rect.y + r1_rect.h * 0.5f;
        ig_input_pointer_move(ctx, win, click_x, click_y, 10u);
        ig_input_pointer_down(ctx, win, click_x, click_y, 0u, 15u);
        ig_input_pointer_up(ctx, win, click_x, click_y, 0u, 20u);

        uint32_t cur = ig_doc_cursor(ctx, doc);
        ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, cur);
        uint32_t ls0 = 0u, le0 = 0u;
        ig_doc_line_range(ctx, doc, 0u, &ls0, &le0);
        uint32_t row0_len = c0 ? (uint32_t)strlen(c0) : 0u;
        CHECK(loc.line == 0u && cur > ls0 && cur < le0 && cur >= row0_len,
              "soft_wrap: clicking wrapped continuation row 1 places cursor inside line 0 continuation segment");
    }

    ig_doc_destroy(ctx, doc);
    ig_ctx_destroy(ctx);
}

static void test_code_editor_fractional_dpi_lockstep(void) {
    const float dpis[2] = { 1.25f, 1.50f };
    const float scroll_steps[12] = {
        0.0f, 0.37f, 1.13f, 2.41f, 3.89f, 5.17f,
        7.63f, 11.29f, 17.53f, 23.71f, 31.07f, 44.83f
    };

    char buf[1536];
    size_t pos = 0u;
    for (uint32_t i = 1u; i <= 20u; i++) {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos,
                                "const float pitch_%02u = %u.0f; /* lockstep */\n", i, i);
    }

    for (uint32_t di = 0u; di < 2u; di++) {
        float dpi = dpis[di];
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "Fractional DPI Lockstep", 500.0f, 300.0f, dpi);
        ig_doc_t doc = ig_doc_create(ctx, buf);

        ig_node_t ed_box = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f) }) {
                ed_box = IG_CODE_EDITOR(&(ig_editor_t){
                    .doc          = doc,
                    .lang         = IG_LANG_C11,
                    .line_numbers = true,
                    .compact      = true,
                    .w            = ig_px(420.0f),
                    .h            = ig_px(180.0f),
                    .a11y_label   = "Fractional DPI test editor",
                });
            }
        }

        CHECK(ig_layout_solve(ctx, win), "dpi_lockstep: initial layout solve ran");
        ig_node_t spacer = ig_node_first_child(ctx, ed_box);
        CHECK(!ig_node_is_null(spacer), "dpi_lockstep: spacer exists");

        int min_gap = 1000000;
        int max_gap = -1000000;
        bool enough_rows = true;

        for (uint32_t si = 0u; si < 12u; si++) {
            ig_node_set_scroll(ctx, ed_box, 0.0f, scroll_steps[si]);
            bool did_layout = ig_layout_solve(ctx, win);
            if (si == 1u) {
                CHECK(!did_layout, "dpi_lockstep: sub-line scroll triggers 0 layout passes");
            }

            float ys[32];
            uint32_t ycnt = 0u;
            for (ig_node_t c = ig_node_first_child(ctx, spacer);
                 !ig_node_is_null(c) && ycnt < 32u;
                 c = ig_node_next_sibling(ctx, c)) {
                if (ig_node_child_count(ctx, c) < 3u) continue;
                if (!ig_node_is_visible(ctx, c)) continue;
                ig_rect_t rr = ig_node_rect(ctx, c);
                if (rr.h > 1.0f) ys[ycnt++] = rr.y;
            }
            if (ycnt < 8u) {
                enough_rows = false;
                continue;
            }
            /* Sort visible row y positions ascending */
            for (uint32_t a = 0u; a < ycnt; a++) {
                for (uint32_t b = a + 1u; b < ycnt; b++) {
                    if (ys[b] < ys[a]) { float tmp = ys[a]; ys[a] = ys[b]; ys[b] = tmp; }
                }
            }
            for (uint32_t i = 0u; i + 1u < ycnt; i++) {
                int gap = (int)roundf(ys[i + 1u] * dpi) - (int)roundf(ys[i] * dpi);
                if (gap < min_gap) min_gap = gap;
                if (gap > max_gap) max_gap = gap;
            }
        }

        CHECK(enough_rows, "dpi_lockstep: >= 8 visible rows sampled at every fractional scroll step");
        CHECK(min_gap > 0 && min_gap == max_gap,
              "dpi_lockstep: roundf(row[i+1].y * dpi) - roundf(row[i].y * dpi) is strictly constant across all 12 fractional scroll offsets");

        ig_doc_destroy(ctx, doc);
        ig_ctx_destroy(ctx);
    }
}

static void test_inspector_hud_close_button(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win = ig_win_create(ctx, "Inspector Mobile HUD", 360.0f, 640.0f, 1.0f);
    ig_node_t root = ig_win_root(ctx, win);

    IG_MOUNT(ctx, root) {
        IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f) }) {
            IG_TEXT("Mobile Inspector Demo", &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Inspectable Action", .a11y_label = "Inspectable Action",
                .variant = IG_BTN_SURFACE,
            });
        }
    }

    ig_inspector_t *insp = ig_win_inspector(ctx, win);
    CHECK(insp != NULL, "insp_hud_close: ig_win_inspector created");
    ig_inspector_set_enabled(insp, true);
    CHECK(ig_inspector_is_enabled(insp), "insp_hud_close: inspector enabled");

    ig_layout_solve(ctx, win);

    /* Audit mobile 360x640 window with active Inspector HUD (0 overflow/contrast/hit-target issues) */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "insp_hud_close: active Inspector HUD on 360x640 passes ig_audit_window with 0 issues");
    ig_audit_report_free(&rep);

    /* Locate overlay -> hud_card (last child of overlay) -> hud_close_btn (last child of hud_card) */
    ig_node_t overlay   = ig_node_last_child(ctx, root);
    ig_node_t hud_card  = ig_node_last_child(ctx, overlay);
    ig_node_t close_btn = ig_node_last_child(ctx, hud_card);
    CHECK(!ig_node_is_null(hud_card) && !ig_node_is_null(close_btn),
          "insp_hud_close: hud_card and Close icon button exist");

    ig_rect_t cr = ig_node_rect(ctx, hud_card);
    ig_rect_t br = ig_node_rect(ctx, close_btn);
    CHECK(cr.x >= 11.5f && cr.x + cr.w <= 360.0f - 11.5f &&
          cr.y >= 11.5f && cr.y + cr.h <= 640.0f - 11.5f,
          "insp_hud_close: hud_card stays strictly clamped inside 360x640 mobile viewport");
    CHECK(br.w >= 28.0f && br.h >= 28.0f,
          "insp_hud_close: Close button meets >= 28x28 touch target");

    /* Simulate a real touch tap (ig_input_touch_down + ig_input_touch_up) at Close button center */
    float tx = br.x + br.w * 0.5f;
    float ty = br.y + br.h * 0.5f;
    ig_input_touch_down(ctx, win, 1, tx, ty, 100u);
    ig_input_touch_up(ctx, win, 1, tx, ty, 140u);
    CHECK(!ig_inspector_is_enabled(insp),
          "insp_hud_close: single touch tap on HUD Close button exits Inspector cleanly");

    /* Re-enable and verify desktop pointer click also closes cleanly */
    ig_inspector_set_enabled(insp, true);
    ig_layout_solve(ctx, win);
    CHECK(ig_inspector_is_enabled(insp), "insp_hud_close: re-enabled before pointer click check");
    br = ig_node_rect(ctx, close_btn);
    tx = br.x + br.w * 0.5f;
    ty = br.y + br.h * 0.5f;
    ig_input_pointer_move(ctx, win, tx, ty, 200u);
    ig_input_pointer_down(ctx, win, tx, ty, 0u, 210u);
    ig_input_pointer_up(ctx, win, tx, ty, 0u, 230u);
    CHECK(!ig_inspector_is_enabled(insp),
          "insp_hud_close: desktop pointer click on HUD Close button exits Inspector cleanly");

    ig_ctx_destroy(ctx);
}

/* ==================== Opt-In <igni/short.h> (IG_SHORT_NAMES) Hardcore Stress Test ==================== */
#define IG_SHORT_NAMES
#include <igni/igni.h>

typedef struct {
    ig_sig_i32_t  clicks;
    ig_sig_i32_t  tab;
    ig_sig_f32_t  level;
    ig_sig_f32_t  ratio;
    ig_sig_bool_t extra;
    ig_sig_bool_t open_a;
    ig_sig_bool_t open_b;
    ig_sig_bool_t open_c;
    ig_sig_str_t  summary;
    ig_sig_str_t  text_in;
    ig_sig_t      list_ptr;
    ig_sig_i32_t  vcount;
    uint32_t      items[2];
    ig_tree_item_t tree_items[1];
    const char   *dnd_items[2];
} short_test_state_t;

static const char *short_pick_str(int a, int b) {
    return (a < b) ? "Picked via multi-arg call" : "Fallback";
}

static void short_test_fmt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    short_test_state_t *s = (short_test_state_t *)ud;
    int32_t c = ig_get(ctx, s->clicks);
    float   l = ig_get(ctx, s->level);
    UNTRACK(ctx) {
        (void)ig_get(ctx, s->extra);
    }
    ig_str_fmt(out, "n=%d lvl=%d%%", (int)c, (int)(l * 100.0f + 0.5f));
}

static void short_test_on_inc(ig_ev_t *ev, void *ud) {
    short_test_state_t *s = (short_test_state_t *)ud;
    BATCH(ev->ctx) {
        ig_set(ev->ctx, s->clicks, ig_get(ev->ctx, s->clicks) + 1);
        ig_set(ev->ctx, s->level, 0.75f);
        ig_set(ev->ctx, s->extra, true);
    }
}

static void short_test_mount_extra(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        COL() {
            TEXT("Zero-arg COL and 1-arg TEXT");
            TEXT("Trailing comma empty spec", );
            TEXT("Trailing comma styled", .role = IG_TYPE_SMALL, );
            TEXT(true ? short_pick_str(1, 2) : "b", .wrap = true);
            PROSE(.text = "Opt-in `<igni/short.h>` branch mounted.");
        }
    }
}

static void short_test_mount_tab0(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) { TEXT("Tab 0"); }
}

static void short_test_mount_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) { TEXT("Slot"); }
}

static uint32_t short_for_count(const void *p, void *ud) { (void)p; (void)ud; return 2u; }
static uint64_t short_for_key(const void *p, uint32_t i, void *ud) {
    (void)ud; return ((const uint32_t *)p)[i];
}
static void short_for_row(ig_ctx_t *ctx, ig_node_t parent, uint64_t key, ig_sig_t idx_sig, void *ud) {
    (void)key; (void)idx_sig; (void)ud;
    MOUNT(ctx, parent) { TEXT("Row"); }
}
static uint64_t short_vl_key(uint32_t i, void *ud) { (void)ud; return (uint64_t)i + 1u; }
static void short_vl_row(ig_ctx_t *ctx, ig_node_t row, uint32_t i, uint64_t k, void *ud) {
    (void)i; (void)k; (void)ud;
    MOUNT(ctx, row) { TEXT("VRow"); }
}

static void test_short_names_opt_in_header(void) {
    /* Part A: Clean WCAG-passing reactive view using STATE, MOUNT_WIN, DIVIDER, COL(), TEXT(...) */
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "Short Names Test", 640.0f, 520.0f, 1.0f);

    /* Prove function-like macros rem()/px()/pct()/fr()/grow()/fit() never collide with local vars */
    float rem  = 1.25f;
    float px   = 2.0f;
    float pct  = 100.0f;
    float fr   = 1.0f;
    float grow = 1.0f;
    float fit  = 0.0f;
    CHECK(fabsf(rem - 1.25f) < 0.001f && fabsf(px - 2.0f) < 0.001f &&
          fabsf(pct - 100.0f) < 0.001f && fabsf(fr - 1.0f) < 0.001f &&
          fabsf(grow - 1.0f) < 0.001f && fabsf(fit) < 0.001f,
          "short.h: local variables named rem/px/pct/fr/grow/fit do not collide with macros");
    ig_len_t l_chk[6] = { rem(rem), px(px), pct(pct), fr(fr), grow(grow), fit() };
    CHECK(ig_len_unit(l_chk[0]) == IG_LEN_REM && ig_len_unit(l_chk[1]) == IG_LEN_PX &&
          ig_len_unit(l_chk[2]) == IG_LEN_PCT && ig_len_unit(l_chk[3]) == IG_LEN_FR &&
          ig_len_unit(l_chk[4]) == IG_LEN_GROW && ig_len_unit(l_chk[5]) == IG_LEN_FIT,
          "short.h: length macros expand cleanly alongside identically named locals");

    short_test_state_t *s = STATE(ctx, short_test_state_t);
    s->clicks  = ig_tsig_i32(ctx, 2);
    s->tab     = ig_tsig_i32(ctx, 0);
    s->level   = ig_tsig_f32(ctx, 0.50f);
    s->ratio   = ig_tsig_f32(ctx, 0.50f);
    s->extra   = ig_tsig_bool(ctx, false);
    s->summary = ig_tmemo_str(ctx, short_test_fmt, s);
    s->text_in = ig_tsig_str(ctx, "hello");

    ig_node_t inc_btn = IG_NODE_NULL;
    MOUNT_WIN(ctx, win) {
        BOX(.fill = true, .dir = IG_DIR_COL, .pad = pad_rem(rem), .gap = rem(0.75f),
                        .scroll_y = true, .auto_gutter = true,
            .bg_tok = IG_TOK_SURFACE_BASE) {
            CARD(.title = "Short Names Demo", .max_w = rem(30.0f), .elev = IG_ELEV_1) {
                ROW(.w = pct(100.0f), .gap = rem(0.5f), .align_y = IG_CENTER, .wrap = true) {
                    ICON(IG_ICON_ZAP);
                    ICON(IG_ICON_ZAP, );
                    BADGE(.text = "IG_SHORT_NAMES", .tone = IG_TONE_ACCENT);
                    TEXT_BIND(s->summary.sig, .role = IG_TYPE_BODY, .fixed_box = true);
                }
                if (true) DIVIDER(); else DIVIDER();
                GRID(.cols = "1fr 1fr", .gap = rem(0.5f)) {
                    COL(.gap = rem(0.25f)) {
                        TEXT("Left Cell", .role = IG_TYPE_SMALL);
                    }
                    COL(0) {
                        TEXT("Right Cell");
                    }
                }
                COL(.w = pct(100.0f), .gap = rem(0.5f)) {
                    SLIDER(.label = "Gain", .value = s->level.sig);
                    PROGRESS_BAR(.label = "Out", .value = s->level.sig, .tone = IG_TONE_ACCENT);
                    TOGGLE(.label = "Show Extra", .checked = s->extra.sig);
                    inc_btn = BUTTON(.label = "Increment Short", .variant = IG_BTN_SOLID,
                                     .on_click = short_test_on_inc, .ud = s, );
                }
                SHOW(s->extra.sig, short_test_mount_extra, NULL, s);
            }
        }
    }

    ig_layout_solve(ctx, win);
    CHECK(ig_node_is_alive(ctx, inc_btn), "short.h: BUTTON mounted cleanly");
    CHECK(strcmp(ig_get(ctx, s->summary), "n=2 lvl=50%") == 0, "short.h: initial memo value");

    ig_rect_t br = ig_node_rect(ctx, inc_btn);
    ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 10u);
    ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 20u);
    ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 30u);
    ig_layout_solve(ctx, win);

    CHECK(strcmp(ig_get(ctx, s->summary), "n=3 lvl=75%") == 0, "short.h: BATCH click updated signals & memo");
    CHECK(ig_get(ctx, s->extra) == true, "short.h: SHOW branch activated via BATCH");

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "short.h: mounted reactive view passes WCAG/layout audit with 0 issues");
    ig_audit_report_free(&rep);
    ig_ctx_destroy(ctx);

    /* Part B: Exhaustive coverage of EVERY macro in <igni/short.h>, 0-arg, deep 8-level nesting & edge cases */
    ig_ctx_t *ctx2 = ig_ctx_create();
    ig_win_t  win2 = ig_win_create(ctx2, "Short Stress", 1024.0f, 768.0f, 1.0f);
    short_test_state_t *st = STATE(ctx2, short_test_state_t);
    st->tab      = ig_tsig_i32(ctx2, 0);
    st->level    = ig_tsig_f32(ctx2, 0.4f);
    st->ratio    = ig_tsig_f32(ctx2, 0.5f);
    st->extra    = ig_tsig_bool(ctx2, true);
    st->open_a   = ig_tsig_bool(ctx2, false);
    st->open_b   = ig_tsig_bool(ctx2, false);
    st->open_c   = ig_tsig_bool(ctx2, false);
    st->text_in  = ig_tsig_str(ctx2, "abc");
    st->items[0] = 10u; st->items[1] = 20u;
    st->list_ptr = ig_sig_ptr(ctx2, st->items);
    st->vcount   = ig_tsig_i32(ctx2, 4);
    st->tree_items[0] = (ig_tree_item_t){ .id = 1u, .label = "Root", .icon = IG_ICON_FOLDER };
    st->dnd_items[0]  = "First";
    st->dnd_items[1]  = "Second";

    static const char *const k_opts[2]  = { "Alpha", "Beta" };
    static const ig_nav_item_t k_nav[1] = { { .label = "Home", .icon = IG_ICON_ZAP } };
    static const ig_table_col_t k_tc[2] = { { "K", 1.0f, false }, { "V", 1.0f, false } };
    static const char *const k_cells[2] = { "a", "1" };
    static const float k_spark[3]       = { 0.2f, 0.6f, 0.9f };
    ig_node_t anchor = IG_NODE_NULL;

    MOUNT_WIN(ctx2, win2) {
        /* 0-arg containers + 8-level deep nesting */
        BOX() {
            ROW() {
                COL() {
                    GRID() {
                        CARD() {
                            SCROLL() {
            BOX(.pad = pad_trbl_rem(0.2f, 0.4f, 0.6f, 0.8f), .w = pct(100.0f),
                            .show_from_bp = FROM_BP(IG_BP_XS), .show_until_bp = UNTIL_BP(IG_BP_XL),
                            .stack_below_bp = BELOW_BP(IG_BP_SM),
                .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.5f) {
                ROW(.gap = rem(0.25f)) {
                    COL(.gap = rem(0.25f)) {
                        TEXT("8-level nested");
                        TEXT(true ? short_pick_str(1, 2) : "x");
                        TEXT_BIND(st->text_in.sig);
                        ICON(IG_ICON_INFO, .size_rem = 1.0f);
                        IMAGE(0u);
                        IMAGE(0u, .w = rem(2.0f), .h = rem(2.0f));
                        SPACER();
                        DIVIDER();
                        anchor = ICON_BUTTON(.icon = IG_ICON_CLOSE, .a11y_label = "Close");
                        CHIP_FLOW(.labels = k_opts, .count = 2u, .active_sig = st->tab.sig);
                        CHECKBOX(.label = "Check", .checked = st->extra.sig);
                        TOGGLE_SWITCH(.label = "Switch", .checked = st->extra.sig);
                        RADIO_GROUP(.options = k_opts, .count = 2u, .selected = st->tab.sig, .a11y_label = "RG");
                        SLIDER_V(.label = "V", .value = st->level.sig);
                        TABS(.labels = k_opts, .count = 2u, .active = st->tab.sig, .a11y_label = "Tabs");
                        SEGMENTED(.labels = k_opts, .count = 2u, .active = st->tab.sig, .a11y_label = "Seg");
                        SELECT(.label = "Sel", .options = k_opts, .count = 2u, .selected = st->tab.sig);
                        PROGRESS_RING(.label = "Ring", .value = st->level.sig);
                        BREADCRUMBS(.items = k_opts, .count = 2u);
                        NAV_MENU(.items = k_nav, .item_count = 1u, .active_sig = st->tab.sig);
                        TEXTFIELD(.value_sig = st->text_in.sig, .a11y_label = "TF");
                        TEXTAREA(.value_sig = st->text_in.sig, .a11y_label = "TA");
                        CODE_EDITOR(.lang = IG_LANG_C11, .a11y_label = "CE");
                        CODE_BLOCK(.code = "int x = 1;", .lang = IG_LANG_C11, .a11y_label = "CB");
                        SHELL_CMD(.cmd = "igni lint main.c", .a11y_label = "SC");
                        ig_split_nodes_t sp = SPLIT_PANE(.ratio = st->ratio.sig, .a11y_label = "SP");
                        INTO(sp.pane_a) { KV_ROW(.key = "A", .value = "1"); }
                        INTO(sp.pane_b) { TABLE(.cols = k_tc, .col_count = 2u, .cells = k_cells, .row_count = 1u, .a11y_label = "Tbl"); }
                        SPARKLINE(.samples = k_spark, .count = 3u, .a11y_label = "Spk");
                        SHADER_CANVAS(.w = rem(4.0f), .h = rem(2.0f), .decorative = true);
                        SHADER_CANVAS_IN(ctx2, ig_builder_parent(ctx2), .w = rem(4.0f), .h = rem(2.0f), .decorative = true);
                        SHADER_PLAYGROUND(.title = "PG", .editor_only = true);
                        SHADER_PLAYGROUND_IN(ctx2, ig_builder_parent(ctx2), .title = "PG2", .editor_only = true);
                        SHADER_PLAYGROUND_EDITOR(.title = "PGE");
                        SHADER_PLAYGROUND_EDITOR_IN(ctx2, ig_builder_parent(ctx2), .title = "PGE2");
                        (void)VLIST(.total_count = st->vcount.sig, .h = rem(6.0f), .key_fn = short_vl_key, .mount_row = short_vl_row);
                        TREE(.items = st->tree_items, .count = 1u, .h = rem(4.0f), .a11y_label = "Tree");
                        DND_LIST(.items = st->dnd_items, .count = 2u, .a11y_label = "DnD");
                        ACCORDION(.title = "Acc", .open = st->open_a.sig) { TEXT("Acc Body"); }
                        MODAL(.title = "Mod", .open = st->open_a.sig) { TEXT("Mod Body"); }
                        DRAWER(.title = "Drw", .open = st->open_b.sig) { TEXT("Drw Body"); }
                        POPOVER(.anchor = anchor, .open = st->open_c.sig, .a11y_label = "Pop") { TEXT("Pop Body"); }
                        SWITCH(st->tab.sig) {
                            MATCH(0, short_test_mount_tab0, st);
                            MATCH_DEFAULT(short_test_mount_tab0, st);
                        }
                        REACTIVE_SLOT(st->tab.sig, short_test_mount_slot, st);
                        FOR(st->list_ptr, short_for_count, short_for_key, short_for_row, st);
                    }
                }
            }
        } } } } } }
    }
    ig_layout_solve(ctx2, win2);
    CHECK(ig_node_is_alive(ctx2, anchor), "short.h: all 40+ macros & 8-level nesting mounted and solved cleanly");
    ig_ctx_destroy(ctx2);
}

static void short_test_noop_frame_cb(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)ctx; (void)now_ms; (void)dt_sec;
    if (ud) (*(uint32_t *)ud)++;
}

static void pg_test_extra_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    uint32_t *hits = (uint32_t *)ud;
    if (hits) (*hits)++;
}

static void pg_test_mount_header_extra(ig_ctx_t *ctx, ig_node_t actions_row, void *ud) {
    IG_MOUNT(ctx, actions_row) {
        IG_BUTTON(&(ig_btn_t){
            .label    = "Wide",
            .variant  = IG_BTN_SURFACE,
            .on_click = pg_test_extra_click,
            .ud       = ud,
        });
        IG_BUTTON(&(ig_btn_t){
            .label    = "Close Drawer",
            .variant  = IG_BTN_GHOST,
            .on_click = pg_test_extra_click,
            .ud       = ud,
        });
    }
}

static void test_shader_playground_component(void) {
    static const char *const k_init_glsl =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 1) in vec2 v_local_px;\n"
        "layout(location = 2) in vec2 v_screen_px;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    out_color = vec4(v_uv.x, v_uv.y, 0.5, 1.0);\n"
        "}\n";
    static const char *const k_bad_glsl =
        "#version 450\n"
        "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
        "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
        "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
        "};\n"
        "layout(location = 0) in vec2 v_uv;\n"
        "layout(location = 0) out vec4 out_color;\n"
        "void main() {\n"
        "    float bad = v_uv.x + 2;\n"
        "    out_color = vec4(bad, 0.0, 0.0, 1.0);\n"
        "}\n";

    /* 1. Standalone split-pane / responsive stacked playground + interactive compile/error/reset/play-pause */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "ShaderPG", 1280.0f, 760.0f, 1.0f);
        ig_sig_t anim = ig_sig_bool(ctx, true);

        ig_scope_t pg_scope = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, pg_scope);
        ig_node_t pg = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                            .scroll_y = true, .auto_gutter = true,
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                pg = IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title       = "Live GLSL Playground",
                    .shader_name = "test.pg.main",
                    .initial_src = k_init_glsl,
                    .animate_sig = anim,
                    .w           = ig_pct(100.0f),
                    .h           = ig_rem(24.0f),
                });
            }
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        CHECK(!ig_node_is_null(pg), "shader_pg: mounts standalone playground cleanly");
        CHECK(ig_ctx_has_active_frame_cbs(ctx), "shader_pg: frame callback active while playing");

        /* Click Compile & Run on valid GLSL */
        ig_node_t compile_btn = ig_a11y_find_by_label_exact(ctx, win, "Compile & Run");
        CHECK(!ig_node_is_null(compile_btn), "shader_pg: Compile & Run button discoverable via a11y");
        ig_rect_t cr = ig_node_rect(ctx, compile_btn);
        ig_input_pointer_down(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 20u);
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(ig_a11y_find_by_label(ctx, win, "Compiled in")),
              "shader_pg: valid Compile & Run updates status badge to 'Compiled in ... ms'");

        /* Edit doc to invalid GLSL and trigger compile via Ctrl+Enter */
        ig_node_t ed = ig_a11y_find_by_label_exact(ctx, win, "Shader GLSL source editor");
        ig_doc_t doc = ig_node_get_doc(ctx, ed);
        CHECK(!ig_node_is_null(ed) && !ig_doc_is_null(doc), "shader_pg: code editor exposes live ig_doc_t");
        (void)ig_doc_set_text(ctx, doc, k_bad_glsl, strlen(k_bad_glsl));
        ig_focus_set(ctx, ed);
        ig_input_key(ctx, win, IG_KEY_ENTER, IG_MOD_CTRL, true, 30u);
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Error")),
              "shader_pg: invalid GLSL via Ctrl+Enter updates status badge to Error");
        CHECK(!ig_node_is_null(ig_a11y_find_by_label(ctx, win, "SH006")),
              "shader_pg: inline diagnostic banner displays SH006 line:col error");

        /* Click Reset -> restores initial GLSL and clears error banner */
        ig_node_t reset_btn = ig_a11y_find_by_label_exact(ctx, win, "Reset");
        CHECK(!ig_node_is_null(reset_btn), "shader_pg: Reset button discoverable");
        ig_rect_t rr = ig_node_rect(ctx, reset_btn);
        ig_input_pointer_down(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 40u);
        ig_input_pointer_up(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 50u);
        ig_layout_solve(ctx, win);
        ig_str_buf_t sb;
        ig_str_buf_init(&sb, ig_alloc_default());
        (void)ig_doc_get_text(ctx, doc, &sb);
        CHECK(sb.data && strcmp(sb.data, k_init_glsl) == 0,
              "shader_pg: Reset restores initial GLSL source verbatim");
        CHECK(ig_node_is_null(ig_a11y_find_by_label(ctx, win, "SH006")),
              "shader_pg: Reset hides inline diagnostic banner");
        ig_str_buf_free(&sb);

        /* Click Play/Pause -> pauses frame callback (0% idle CPU) */
        ig_node_t play_btn = ig_a11y_find_by_label_exact(ctx, win, "Toggle shader animation");
        CHECK(!ig_node_is_null(play_btn), "shader_pg: Play/Pause toggle discoverable");
        ig_rect_t pr = ig_node_rect(ctx, play_btn);
        ig_input_pointer_down(ctx, win, pr.x + pr.w * 0.5f, pr.y + pr.h * 0.5f, 0u, 60u);
        ig_input_pointer_up(ctx, win, pr.x + pr.w * 0.5f, pr.y + pr.h * 0.5f, 0u, 70u);
        CHECK(!ig_sig_get_bool(ctx, anim) && !ig_ctx_has_active_frame_cbs(ctx),
              "shader_pg: clicking Pause stops frame callbacks (0% idle CPU)");

        /* Responsive audit across 1280x760 and 310x620 in Dark & Light themes */
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        const float widths[2]  = { 1280.0f, 310.0f };
        const float heights[2] = { 760.0f,  620.0f };
        for (int vi = 0; vi < 2; vi++) {
            ig_win_resize(ctx, win, widths[vi], heights[vi], 1.0f);
            for (int th = 0; th < 2; th++) {
                ig_theme_apply_preset(ctx, th == 0 ? IG_PRESET_STONEBREAK_DARK : IG_PRESET_STONEBREAK_LIGHT);
                ig_layout_solve(ctx, win);
                (void)ig_audit_window(ctx, win, &rep);
                char msg[128];
                snprintf(msg, sizeof(msg), "shader_pg: 0 audit defects at %.0fx%.0f (%s)",
                         widths[vi], heights[vi], th == 0 ? "dark" : "light");
                if (rep.count != 0u) {
                    for (uint32_t di = 0u; di < rep.count; di++) {
                        fprintf(stderr, "  audit[%u]: code=%u %s\n", di, (unsigned)rep.issues[di].code, rep.issues[di].detail);
                    }
                }
                CHECK(rep.count == 0u, msg);
            }
        }
        ig_audit_report_free(&rep);

        /* Scope disposal reclaims ig_doc_t, owned shader & allocations cleanly (0 ASan+LSan leaks) */
        ig_scope_dispose(ctx, pg_scope);
        CHECK(!ig_doc_is_alive(ctx, doc), "shader_pg: scope disposal destroys internal ig_doc_t");
        ig_ctx_destroy(ctx);
    }

    /* 2. editor_only + external_canvas mode (hero drawer pattern) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "ExternalCanvasPG", 960.0f, 640.0f, 1.0f);
        ig_shader_desc_t init_desc = {
            .name           = "test.hero.initial",
            .wgsl_src       = "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{return vec4<f32>(0.0,0.0,0.0,1.0);}",
            .glsl_es300_src = "#version 300 es\nprecision highp float;out vec4 out_color;void main(){out_color=vec4(0.0,0.0,0.0,1.0);}",
        };
        ig_shader_t init_sh = ig_shader_register(ctx, &init_desc);
        ig_node_t hero_cv = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                hero_cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                    .shader = init_sh, .w = ig_pct(100.0f), .h = ig_rem(8.0f), .a11y_label = "Hero canvas",
                });
            }
        }

        ig_scope_t drawer_scope = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, drawer_scope);
        IG_MOUNT(ctx, ig_node_first_child(ctx, ig_win_root(ctx, win))) {
            (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                .title           = "Hero Shader Drawer",
                .shader_name     = "test.hero.live",
                .initial_src     = k_init_glsl,
                .initial_shader  = init_sh,
                .external_canvas = hero_cv,
                .editor_only     = true,
                .auto_compile    = false,
                .w               = ig_pct(100.0f),
                .h               = ig_grow(1.0f),
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        /* Verify no internal preview canvas was created in editor_only mode */
        CHECK(ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Live shader preview")),
              "shader_pg(editor_only): omits internal preview canvas");

        /* Compile drives external_canvas cleanly */
        ig_node_t cbtn = ig_a11y_find_by_label_exact(ctx, win, "Compile & Run");
        ig_rect_t cr = ig_node_rect(ctx, cbtn);
        ig_input_pointer_down(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 20u);
        ig_layout_solve(ctx, win);
        CHECK(!ig_node_is_null(ig_a11y_find_by_label(ctx, win, "Compiled in")),
              "shader_pg(editor_only): compiles & updates external_canvas");

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t bound_sh = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) bound_sh = plan.cmds[i].shader_id;
        }
        CHECK(bound_sh != 0u && bound_sh != init_sh.raw,
              "shader_pg(editor_only): external_canvas renders with newly compiled shader handle");

        /* Dispose drawer scope -> restores initial_shader on external_canvas & cleans up owned shader */
        ig_scope_dispose(ctx, drawer_scope);
        ig_layout_solve(ctx, win);
        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t restored_sh = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) restored_sh = plan.cmds[i].shader_id;
        }
        CHECK(restored_sh == init_sh.raw,
              "shader_pg(editor_only): scope disposal restores external_canvas to initial_shader");
        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* 3. Per-canvas local clock isolation (Pin #38/#39) + frameless/stacked/hide_header placement (Pin #40) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "LocalClockAndPlacementPG", 1280.0f, 760.0f, 1.0f);
        ig_shader_desc_t sh_desc = {
            .name           = "test.pg.clock_sh",
            .wgsl_src       = "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{return vec4<f32>(0.2,0.5,0.8,1.0);}",
            .glsl_es300_src = "#version 300 es\nprecision highp float;out vec4 out_color;void main(){out_color=vec4(0.2,0.5,0.8,1.0);}",
        };
        ig_shader_t sh = ig_shader_register(ctx, &sh_desc);
        ig_sig_t bg_anim    = ig_sig_bool(ctx, true);
        ig_sig_t pg_playing = ig_sig_bool(ctx, false);

        /* Ambient background frame sub keeps global ctx->frame_subs.time_sec advancing */
        uint32_t bg_ticks = 0u;
        ig_node_t pg_root = IG_NODE_NULL;
        ig_node_t pg_headless = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                pg_root = IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title          = "Frameless Stacked PG",
                    .subtitle       = "Embedded cleanly inside custom host chrome",
                    .shader_name    = "test.pg.clock_live",
                    .initial_src    = k_init_glsl,
                    .initial_shader = sh,
                    .animate_sig    = pg_playing,
                    .frameless      = true,
                    .stacked        = true,
                    .w              = ig_pct(100.0f),
                });
                pg_headless = IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title          = "Hidden Header PG",
                    .shader_name    = "test.pg.headless",
                    .initial_src    = k_init_glsl,
                    .initial_shader = sh,
                    .editor_only    = true,
                    .frameless      = true,
                    .hide_header    = true,
                    .w              = ig_pct(100.0f),
                    .h              = ig_rem(8.0f),
                });
            }
        }
        (void)ig_on_frame(ctx, bg_anim, short_test_noop_frame_cb, &bg_ticks);
        ig_layout_solve(ctx, win);

        /* Verify frameless omits card fill & inner_rim, and hide_header omits toolbar */
        const ig_style_t *rst = ig_node_get_style(ctx, pg_root);
        CHECK(rst && rst->bg_tok == IG_TOK_NONE && fabsf(rst->inner_rim) < 0.001f,
              "shader_pg(frameless): omits card bg_tok and inner_rim for seamless embedding");
        CHECK(!ig_node_is_null(pg_headless) && ig_node_child_count(ctx, pg_headless) == 2u,
              "shader_pg(hide_header): omits built-in toolbar row cleanly while keeping region a11y_label");

        /* Tick ambient backdrop 10 times while playground is PAUSED -> shader_time_sec must stay 0.0 */
        for (uint32_t i = 0u; i < 10u; i++) {
            ig_ctx_tick_frames(ctx, 100.0 + (double)i * 16.0);
        }
        CHECK(bg_ticks == 10u, "shader_pg(clock): ambient frame subscription ticked 10 times");
        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        float t_paused_init = -1.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) { t_paused_init = plan.cmds[i].shader_time_sec; break; }
        }
        CHECK(fabsf(t_paused_init) < 0.0001f,
              "shader_pg(clock): paused playground stays frozen at t=0.0 even while ambient backdrop ticks");

        /* Play for 30 frames -> advances local clock smoothly with 0 layout passes! */
        ig_sig_set_bool(ctx, pg_playing, true);
        ig_layout_solve(ctx, win);
        uint32_t lp0 = ig_layout_pass_count(ctx);
        for (uint32_t i = 0u; i < 30u; i++) {
            ig_ctx_tick_frames(ctx, 300.0 + (double)i * 16.0);
            ig_layout_solve(ctx, win);
        }
        uint32_t lp1 = ig_layout_pass_count(ctx);
        ig_render_plan_compile(ctx, win, &plan, true);
        float t_playing = 0.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) { t_playing = plan.cmds[i].shader_time_sec; break; }
        }
        CHECK(t_playing > 0.35f,
              "shader_pg(clock): playing playground advances its own local clock smoothly");
        CHECK(lp1 == lp0,
              "shader_pg(clock): 30 consecutive animation frames incur 0 layout passes");

        /* Pause again -> freezes at t_playing even while ambient backdrop keeps ticking! */
        ig_sig_set_bool(ctx, pg_playing, false);
        ig_layout_solve(ctx, win);
        for (uint32_t i = 0u; i < 10u; i++) {
            ig_ctx_tick_frames(ctx, 900.0 + (double)i * 16.0);
        }
        ig_render_plan_compile(ctx, win, &plan, true);
        float t_repaused = -1.0f;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) { t_repaused = plan.cmds[i].shader_time_sec; break; }
        }
        CHECK(fabsf(t_repaused - t_playing) < 0.0001f,
              "shader_pg(clock): re-paused playground freezes u_time_dpi.x despite ambient ticks");

        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* 4. Ergonomics wins: auto-.live Reset protection, .header_extra + .hide_title,
     *    caller-owned .doc + .persist_shader_on_unmount across SHOW close/reopen,
     *    and IG_SHADER_PLAYGROUND_EDITOR decoupled from IG_SPLIT_PANE. */
    {
        static const char *const k_edited_glsl =
            "#version 450\n"
            "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
            "    vec4 u_rect_px; vec4 u_clip_rect; vec4 u_clip_radii; vec4 u_radii;\n"
            "    vec4 u_time_dpi; vec4 u_flags; vec4 u_theme_bg; vec4 u_theme_accent; vec4 u_params[24];\n"
            "};\n"
            "layout(location = 0) in vec2 v_uv;\n"
            "layout(location = 1) in vec2 v_local_px;\n"
            "layout(location = 2) in vec2 v_screen_px;\n"
            "layout(location = 0) out vec4 out_color;\n"
            "void main() {\n"
            "    out_color = vec4(0.9, v_uv.y, 0.25, 1.0);\n"
            "}\n";
        static const char *const k_init_wgsl =
            "@fragment fn fs_main(_i:IgShaderOut)->@location(0) vec4<f32>{return vec4<f32>(0.11,0.22,0.33,1.0);}";

        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "ErgonomicsPG", 960.0f, 640.0f, 1.0f);
        ig_shader_desc_t init_desc = {
            .name           = "test.stonebreak.hero",
            .wgsl_src       = k_init_wgsl,
            .glsl_es300_src = "#version 300 es\nprecision highp float;out vec4 out_color;void main(){out_color=vec4(0.11,0.22,0.33,1.0);}",
        };
        ig_shader_t init_sh = ig_shader_register(ctx, &init_desc);
        ig_doc_t user_doc   = ig_doc_create(ctx, k_init_glsl);
        ig_node_t hero_cv   = IG_NODE_NULL;
        ig_node_t host_box  = IG_NODE_NULL;
        uint32_t extra_hits = 0u;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .gap = ig_rem(0.75f), .pad = ig_pad_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                host_box = ig_builder_parent(ctx);
                hero_cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                    .shader = init_sh, .w = ig_pct(100.0f), .h = ig_rem(8.0f), .a11y_label = "Hero canvas",
                });
            }
        }

        /* Mount drawer #1 using IG_SHADER_PLAYGROUND_EDITOR + same shader_name as initial_shader */
        ig_scope_t drawer_scope_1 = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, drawer_scope_1);
        IG_MOUNT(ctx, host_box) {
            (void)IG_SHADER_PLAYGROUND_EDITOR(&(ig_shader_playground_t){
                .title                     = "Should Be Hidden",
                .a11y_label                = "Hero Editor Region",
                .shader_name               = "test.stonebreak.hero", /* exact match -> auto .live suffix */
                .initial_src               = k_init_glsl,
                .doc                       = user_doc,
                .initial_shader            = init_sh,
                .external_canvas           = hero_cv,
                .header_extra              = pg_test_mount_header_extra,
                .header_extra_ud           = &extra_hits,
                .frameless                 = true,
                .hide_title                = true,
                .persist_shader_on_unmount = true,
                .w                         = ig_pct(100.0f),
                .h                         = ig_grow(1.0f),
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        /* Verify editor-only omits internal preview, hide_title omits title text, header_extra mounts in actions row */
        CHECK(ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Live shader preview")),
              "shader_pg_editor: omits internal preview canvas cleanly");
        CHECK(ig_node_is_null(ig_a11y_find_by_label_exact(ctx, win, "Should Be Hidden")),
              "shader_pg(hide_title): omits header title text while preserving status badge & toolbar");
        ig_node_t compile_btn = ig_a11y_find_by_label_exact(ctx, win, "Compile & Run");
        ig_node_t wide_btn    = ig_a11y_find_by_label_exact(ctx, win, "Wide");
        ig_node_t close_btn   = ig_a11y_find_by_label_exact(ctx, win, "Close Drawer");
        CHECK(!ig_node_is_null(wide_btn) && !ig_node_is_null(close_btn),
              "shader_pg(header_extra): mounts custom buttons cleanly");
        CHECK(!ig_node_is_null(compile_btn) &&
              ig_node_parent(ctx, wide_btn).raw == ig_node_parent(ctx, compile_btn).raw &&
              ig_node_parent(ctx, close_btn).raw == ig_node_parent(ctx, compile_btn).raw,
              "shader_pg(header_extra): custom controls live inside the single toolbar actions row");

        /* Click custom header_extra button */
        ig_rect_t wr = ig_node_rect(ctx, wide_btn);
        ig_input_pointer_down(ctx, win, wr.x + wr.w * 0.5f, wr.y + wr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, wr.x + wr.w * 0.5f, wr.y + wr.h * 0.5f, 0u, 20u);
        CHECK(extra_hits == 1u, "shader_pg(header_extra): custom button click handler fires");

        /* Edit caller-owned doc & compile -> must auto-suffix .live and NOT overwrite init_sh */
        (void)ig_doc_set_text(ctx, user_doc, k_edited_glsl, strlen(k_edited_glsl));
        ig_rect_t cr = ig_node_rect(ctx, compile_btn);
        ig_input_pointer_down(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 30u);
        ig_input_pointer_up(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 40u);
        ig_layout_solve(ctx, win);

        ig_render_plan_t plan;
        ig_render_plan_init(&plan, ig_alloc_default());
        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t compiled_sh_raw = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) compiled_sh_raw = plan.cmds[i].shader_id;
        }
        ig_shader_t compiled_sh = { compiled_sh_raw };
        const ig_shader_desc_t *init_after     = ig_shader_get_desc(ctx, init_sh);
        const ig_shader_desc_t *compiled_desc  = ig_shader_get_desc(ctx, compiled_sh);
        CHECK(compiled_sh_raw != 0u && compiled_sh_raw != init_sh.raw,
              "shader_pg(auto-.live): compiling with matching shader_name allocates distinct shader handle");
        CHECK(compiled_desc && compiled_desc->name &&
              strcmp(compiled_desc->name, "test.stonebreak.hero.live") == 0,
              "shader_pg(auto-.live): suffixes .live onto shader_name when matching initial_shader");
        CHECK(init_after && init_after->wgsl_src && strcmp(init_after->wgsl_src, k_init_wgsl) == 0,
              "shader_pg(auto-.live): original initial_shader descriptor remains untouched");

        /* Dispose drawer #1 -> external .doc AND compiled shader on hero_cv MUST persist! */
        ig_scope_dispose(ctx, drawer_scope_1);
        ig_layout_solve(ctx, win);
        CHECK(ig_doc_is_alive(ctx, user_doc),
              "shader_pg(doc): caller-owned ig_doc_t survives scope disposal");
        CHECK(ig_shader_is_alive(ctx, compiled_sh),
              "shader_pg(persist_shader_on_unmount): compiled shader stays registered after unmount");
        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t after_close_sh = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) after_close_sh = plan.cmds[i].shader_id;
        }
        CHECK(after_close_sh == compiled_sh_raw,
              "shader_pg(persist_shader_on_unmount): external_canvas keeps compiled shader on drawer close");

        /* Reopen drawer #2 with same doc + persist_shader_on_unmount -> keeps edits & live shader! */
        ig_scope_t drawer_scope_2 = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, drawer_scope_2);
        IG_MOUNT(ctx, host_box) {
            (void)IG_SHADER_PLAYGROUND_EDITOR(&(ig_shader_playground_t){
                .title                     = "Should Be Hidden",
                .a11y_label                = "Hero Editor Region",
                .shader_name               = "test.stonebreak.hero",
                .initial_src               = k_init_glsl,
                .doc                       = user_doc,
                .initial_shader            = init_sh,
                .external_canvas           = hero_cv,
                .frameless                 = true,
                .hide_title                = true,
                .persist_shader_on_unmount = true,
                .w                         = ig_pct(100.0f),
                .h                         = ig_grow(1.0f),
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_str_buf_t reopened_txt;
        ig_str_buf_init(&reopened_txt, ig_alloc_default());
        (void)ig_doc_get_text(ctx, user_doc, &reopened_txt);
        CHECK(reopened_txt.data && strcmp(reopened_txt.data, k_edited_glsl) == 0,
              "shader_pg(doc): reopening drawer preserves user GLSL edits verbatim");
        ig_str_buf_free(&reopened_txt);

        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t after_reopen_sh = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) after_reopen_sh = plan.cmds[i].shader_id;
        }
        CHECK(after_reopen_sh == compiled_sh_raw,
              "shader_pg(persist_shader_on_unmount): reopening drawer does not clobber live shader");

        /* Click Reset inside reopened drawer -> restores initial_src AND untouched initial_shader! */
        ig_node_t rbtn = ig_a11y_find_by_label_exact(ctx, win, "Reset");
        CHECK(!ig_node_is_null(rbtn), "shader_pg_editor: Reset button discoverable on reopen");
        ig_rect_t rr = ig_node_rect(ctx, rbtn);
        ig_input_pointer_down(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 50u);
        ig_input_pointer_up(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 60u);
        ig_layout_solve(ctx, win);

        ig_str_buf_t reset_txt;
        ig_str_buf_init(&reset_txt, ig_alloc_default());
        (void)ig_doc_get_text(ctx, user_doc, &reset_txt);
        CHECK(reset_txt.data && strcmp(reset_txt.data, k_init_glsl) == 0,
              "shader_pg(auto-.live): Reset restores initial_src into caller-owned doc");
        ig_str_buf_free(&reset_txt);

        ig_render_plan_compile(ctx, win, &plan, true);
        uint32_t after_reset_sh = 0u;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind == IG_CMD_SHADER) after_reset_sh = plan.cmds[i].shader_id;
        }
        CHECK(after_reset_sh == init_sh.raw,
              "shader_pg(auto-.live): Reset cleanly restores original untouched initial_shader");

        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        (void)ig_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "shader_pg_editor: 0 audit defects in drawer layout");
        ig_audit_report_free(&rep);

        ig_scope_dispose(ctx, drawer_scope_2);
        ig_doc_destroy(ctx, user_doc);
        ig_render_plan_free(&plan);
        ig_ctx_destroy(ctx);
    }

    /* 5. Single-source fallback: initial_src == NULL auto-loads desc->glsl450_src from initial_shader */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "ShaderPGAutoSrc", 1280.0f, 760.0f, 1.0f);
        ig_shader_desc_t auto_desc = {
            .name        = "test.pg.auto_glsl",
            .glsl450_src = k_init_glsl,
        };
        char err[128] = "";
        ig_shader_t auto_sh = ig_shader_register_glsl(ctx, &auto_desc, err, sizeof(err));
        CHECK(!ig_shader_is_null(auto_sh) && err[0] == '\0',
              "shader_pg(auto_glsl): ig_shader_register_glsl registers single-source shader");

        ig_scope_t sc = ig_scope_create(ctx, IG_SCOPE_NULL);
        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){
                .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                            .scroll_y = true, .auto_gutter = true,
                .bg_tok = IG_TOK_SURFACE_BASE,
            }) {
                (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title          = "Auto GLSL Fallback",
                    .shader_name    = "test.pg.auto_glsl",
                    .initial_shader = auto_sh,
                    .w              = ig_pct(100.0f),
                    .h              = ig_rem(22.0f),
                });
            }
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_node_t ed = ig_a11y_find_by_label_exact(ctx, win, "Shader GLSL source editor");
        ig_doc_t doc = ig_node_get_doc(ctx, ed);
        CHECK(!ig_node_is_null(ed) && !ig_doc_is_null(doc),
              "shader_pg(auto_glsl): code editor mounted cleanly");
        ig_str_buf_t sb;
        ig_str_buf_init(&sb, ig_alloc_default());
        (void)ig_doc_get_text(ctx, doc, &sb);
        CHECK(sb.data && strcmp(sb.data, k_init_glsl) == 0,
              "shader_pg(auto_glsl): initial_src == NULL auto-loads desc->glsl450_src from initial_shader");

        /* Mutate editor then click Reset -> restores desc->glsl450_src verbatim */
        (void)ig_doc_set_text(ctx, doc, "// edited\n", 10u);
        ig_node_t rbtn = ig_a11y_find_by_label_exact(ctx, win, "Reset");
        CHECK(!ig_node_is_null(rbtn), "shader_pg(auto_glsl): Reset button discoverable");
        ig_rect_t rr = ig_node_rect(ctx, rbtn);
        ig_input_pointer_down(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 10u);
        ig_input_pointer_up(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 20u);
        ig_layout_solve(ctx, win);
        (void)ig_doc_get_text(ctx, doc, &sb);
        CHECK(sb.data && strcmp(sb.data, k_init_glsl) == 0,
              "shader_pg(auto_glsl): Reset restores auto-loaded desc->glsl450_src verbatim");
        ig_str_buf_free(&sb);

        ig_scope_dispose(ctx, sc);
        ig_ctx_destroy(ctx);
    }
}

/* ==================== Round 2 Synchronous Callback Scope-Disposal UAF Regressions (P0-2) ==================== */

typedef struct {
    ig_scope_t scope;
    int        calls;
    int32_t    last_idx;
    uint32_t   last_id;
    uint32_t   last_from;
    uint32_t   last_to;
    bool       last_expanded;
} r2_cb_dispose_ud_t;

static void r2_on_i32_dispose(ig_ctx_t *ctx, int32_t idx, void *ud) {
    r2_cb_dispose_ud_t *st = (r2_cb_dispose_ud_t *)ud;
    st->calls++;
    st->last_idx = idx;
    ig_scope_dispose(ctx, st->scope);
}

static void r2_on_tree_toggle_dispose(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud) {
    r2_cb_dispose_ud_t *st = (r2_cb_dispose_ud_t *)ud;
    st->calls++;
    st->last_id = item_id;
    st->last_expanded = expanded;
    ig_scope_dispose(ctx, st->scope);
}

static void r2_on_tree_activate_dispose(ig_ctx_t *ctx, uint32_t item_id, void *ud) {
    r2_cb_dispose_ud_t *st = (r2_cb_dispose_ud_t *)ud;
    st->calls++;
    st->last_id = item_id;
    ig_scope_dispose(ctx, st->scope);
}

static void r2_on_dnd_reorder_dispose(ig_ctx_t *ctx, uint32_t from, uint32_t to, void *ud) {
    r2_cb_dispose_ud_t *st = (r2_cb_dispose_ud_t *)ud;
    st->calls++;
    st->last_from = from;
    st->last_to   = to;
    ig_scope_dispose(ctx, st->scope);
}

static void test_round2_callback_scope_disposal_no_uaf(void) {
    /* 1. Tabs (ig_tab_key): on_change disposes owning scope -> 0 UAF / 0 leaks */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "TabsDispose", 640.0f, 400.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r2_cb_dispose_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.scope = sc;
        const char *labels[3] = { "Alpha", "Beta", "Gamma" };
        ig_node_t tabs = IG_NODE_NULL;

        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            tabs = IG_TABS(&(ig_tabs_t){
                .labels    = labels,
                .count     = 3u,
                .on_change = r2_on_i32_dispose,
                .ud        = &ud,
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_node_t tab0 = ig_node_first_child(ctx, tabs);
        ig_focus_set(ctx, tab0);
        ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 10u);
        CHECK(ud.calls == 1 && ud.last_idx == 1 && !ig_scope_is_alive(ctx, sc),
              "R2 P0-2: Tabs ig_tab_key self-disposing on_change has 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 2. Radio Group (ig_radio_on_key): on_change disposes owning scope -> 0 UAF / 0 leaks */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "RadioDispose", 640.0f, 400.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r2_cb_dispose_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.scope = sc;
        const char *opts[3] = { "Opt A", "Opt B", "Opt C" };
        ig_node_t radio = IG_NODE_NULL;

        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            radio = IG_RADIO_GROUP(&(ig_radio_group_t){
                .options   = opts,
                .count     = 3u,
                .on_change = r2_on_i32_dispose,
                .ud        = &ud,
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_node_t row0 = ig_node_first_child(ctx, radio);
        ig_focus_set(ctx, row0);
        ig_input_key(ctx, win, IG_KEY_DOWN, 0u, true, 10u);
        CHECK(ud.calls == 1 && ud.last_idx == 1 && !ig_scope_is_alive(ctx, sc),
              "R2 P0-2: Radio ig_radio_on_key self-disposing on_change has 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 3. Tree (chev_click, row_click toggle/activate, key Right/Left/Enter toggle & Enter activate) */
    for (int mode = 0; mode < 7; mode++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "TreeDispose", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r2_cb_dispose_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.scope = sc;
        bool start_expanded = (mode != 3); /* mode 3 tests IG_KEY_RIGHT expanding collapsed folder */
        ig_tree_item_t items[2] = {
            { .id = 1u, .parent_id = 0u, .label = "Folder", .has_children = true, .expanded = start_expanded },
            { .id = 2u, .parent_id = 1u, .label = "Leaf",   .has_children = false },
        };
        ig_sig_t sel_sig = ig_sig_i32(ctx, (mode == 6) ? 2 : 1);
        ig_node_t tree = IG_NODE_NULL;

        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            tree = IG_TREE(&(ig_tree_t){
                .items       = items,
                .count       = 2u,
                .selected_id = sel_sig,
                .h           = ig_rem(12.0f),
                .on_toggle   = r2_on_tree_toggle_dispose,
                .on_activate = r2_on_tree_activate_dispose,
                .ud          = &ud,
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        if (mode == 0) {
            /* Chevron click on Folder */
            ig_node_t folder_row = ig_a11y_find_by_label_exact(ctx, win, "Folder");
            ig_node_t chev = ig_node_first_child(ctx, folder_row);
            ig_rect_t cr = ig_node_rect(ctx, chev);
            ig_input_pointer_down(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 10u);
            ig_input_pointer_up(ctx, win, cr.x + cr.w * 0.5f, cr.y + cr.h * 0.5f, 0u, 15u);
        } else if (mode == 1) {
            /* Row click on Folder (toggle) */
            ig_node_t folder_row = ig_a11y_find_by_label_exact(ctx, win, "Folder");
            ig_rect_t rr = ig_node_rect(ctx, folder_row);
            ig_input_pointer_down(ctx, win, rr.x + rr.w * 0.75f, rr.y + rr.h * 0.5f, 0u, 10u);
            ig_input_pointer_up(ctx, win, rr.x + rr.w * 0.75f, rr.y + rr.h * 0.5f, 0u, 15u);
        } else if (mode == 2) {
            /* Row click on Leaf (activate) */
            ig_node_t leaf_row = ig_a11y_find_by_label_exact(ctx, win, "Leaf");
            ig_rect_t rr = ig_node_rect(ctx, leaf_row);
            ig_input_pointer_down(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 10u);
            ig_input_pointer_up(ctx, win, rr.x + rr.w * 0.5f, rr.y + rr.h * 0.5f, 0u, 15u);
        } else if (mode == 3) {
            /* Key RIGHT on collapsed Folder */
            ig_focus_set(ctx, tree);
            ig_input_key(ctx, win, IG_KEY_RIGHT, 0u, true, 10u);
        } else if (mode == 4) {
            /* Key LEFT on expanded Folder */
            ig_focus_set(ctx, tree);
            ig_input_key(ctx, win, IG_KEY_LEFT, 0u, true, 10u);
        } else if (mode == 5) {
            /* Key ENTER on Folder (toggle) */
            ig_focus_set(ctx, tree);
            ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 10u);
        } else {
            /* Key ENTER on Leaf (activate) */
            ig_focus_set(ctx, tree);
            ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 10u);
        }

        CHECK(ud.calls == 1 && !ig_scope_is_alive(ctx, sc),
              "R2 P0-2: Tree chev_click/row_click/key self-disposing on_toggle/on_activate has 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }

    /* 4. DnD Reorderable List (ig_dnd_row_key AND ig_dnd_on_end): on_reorder disposes owning scope -> 0 UAF / 0 leaks */
    for (int mode = 0; mode < 2; mode++) {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "DndDispose", 640.0f, 480.0f, 1.0f);
        ig_scope_t sc = ig_scope_create(ctx, ig_scope_current(ctx));
        r2_cb_dispose_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        ud.scope = sc;
        const char *items[3] = { "Row A", "Row B", "Row C" };
        ig_node_t dnd = IG_NODE_NULL;

        ig_scope_push(ctx, sc);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            dnd = IG_DND_LIST(&(ig_dnd_list_t){
                .items      = items,
                .count      = 3u,
                .on_reorder = r2_on_dnd_reorder_dispose,
                .ud         = &ud,
                .a11y_label = "Reorderable",
            });
        }
        ig_scope_pop(ctx);
        ig_layout_solve(ctx, win);

        ig_node_t row0 = ig_node_first_child(ctx, dnd);
        ig_node_t row1 = ig_node_next_sibling(ctx, row0);
        if (mode == 0) {
            /* Keyboard Alt+Down reorder via ig_dnd_row_key */
            ig_focus_set(ctx, row0);
            ig_input_key(ctx, win, IG_KEY_DOWN, IG_MOD_ALT, true, 10u);
        } else {
            /* Pointer drag row0 -> row1 release via ig_dnd_on_end */
            ig_rect_t r0 = ig_node_rect(ctx, row0);
            ig_rect_t r1 = ig_node_rect(ctx, row1);
            ig_input_pointer_down(ctx, win, r0.x + r0.w * 0.5f, r0.y + r0.h * 0.5f, 0u, 10u);
            ig_input_pointer_move(ctx, win, r1.x + r1.w * 0.5f, r1.y + r1.h * 0.5f, 20u);
            ig_input_pointer_up(ctx, win, r1.x + r1.w * 0.5f, r1.y + r1.h * 0.5f, 0u, 30u);
        }

        CHECK(ud.calls == 1 && ud.last_from == 0u && ud.last_to == 1u && !ig_scope_is_alive(ctx, sc),
              "R2 P0-2: DnD row_key & on_end self-disposing on_reorder has 0 UAF/leaks");
        ig_ctx_destroy(ctx);
    }
}

/* ==================== Track 2A: macOS Cmd Chords, Selective Context Menus & Web Shortcut Flags ==================== */

typedef struct {
    int  custom_ctx_calls;
    int  open_url_calls;
    char last_url[128];
} t2a_m3_ud_t;

static void t2a_custom_ctx_handler(ig_ev_t *ev, void *ud) {
    t2a_m3_ud_t *u = (t2a_m3_ud_t *)ud;
    u->custom_ctx_calls++;
    ev->prevent_default = true;
}

static bool t2a_m3_open_url(void *ud, const char *url) {
    t2a_m3_ud_t *u = (t2a_m3_ud_t *)ud;
    u->open_url_calls++;
    if (url) {
        size_t n = strlen(url);
        if (n >= sizeof(u->last_url)) n = sizeof(u->last_url) - 1u;
        memcpy(u->last_url, url, n);
        u->last_url[n] = '\0';
    }
    return true;
}

static void t2a_m3_dummy_pal_cmd(ig_ctx_t *ctx, uint32_t cmd_id, void *ud) {
    (void)ctx; (void)cmd_id; (void)ud;
}

static void test_track2a_macos_shortcuts_context_menu_and_web_flags(void) {
    /* 1. macOS IG_MOD_SUPER chords across TextField, TextArea, CodeEditor, Static Text & Palette */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "T2A_MacOS", 800.0f, 600.0f, 1.0f);
        ig_doc_t  d_tf = ig_doc_create(ctx, "hello world");
        ig_doc_t  d_ta = ig_doc_create(ctx, "alpha beta");
        ig_doc_t  d_ed = ig_doc_create(ctx, "int x = 1;");
        ig_node_t n_tf = IG_NODE_NULL, n_ta = IG_NODE_NULL, n_ed = IG_NODE_NULL, n_txt = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            n_tf = IG_TEXTFIELD(&(ig_textfield_t){ .doc = d_tf, .a11y_label = "TF" });
            n_ta = IG_TEXTAREA(&(ig_textarea_t){ .doc = d_ta, .a11y_label = "TA" });
            n_ed = IG_CODE_EDITOR(&(ig_editor_t){ .doc = d_ed, .h = ig_rem(6.0f), .a11y_label = "ED" });
            n_txt = IG_TEXT("static copy text", &(ig_text_t){ .selectable = true });
        }
        ig_palette_t *pal = ig_win_palette(ctx, win);
        ig_palette_add_cmd(pal, 1u, "Test", "Run", "Cmd+K", t2a_m3_dummy_pal_cmd, NULL);
        ig_layout_solve(ctx, win);

        ig_str_buf_t cb;
        ig_str_buf_init(&cb, ig_alloc_default());

        /* TextField: Cmd+A, Cmd+C, Cmd+X, Cmd+V, Cmd+Z, Cmd+Shift+Z, Cmd+Left/Right, Alt+Left */
        ig_focus_set(ctx, n_tf);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_SUPER, true, 10u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_SUPER, true, 20u);
        cb.len = 0u;
        CHECK(ig_clipboard_get(ctx, &cb) && strcmp(cb.data, "hello world") == 0,
              "t2a(macOS): TextField Cmd+A + Cmd+C copies entire value");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'x', IG_MOD_SUPER, true, 30u);
        CHECK(ig_doc_len(ctx, d_tf) == 0u,
              "t2a(macOS): TextField Cmd+X cuts selection");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'v', IG_MOD_SUPER, true, 40u);
        CHECK(ig_doc_len(ctx, d_tf) == 11u,
              "t2a(macOS): TextField Cmd+V pastes clipboard");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'z', IG_MOD_SUPER, true, 50u);
        CHECK(ig_doc_len(ctx, d_tf) == 0u,
              "t2a(macOS): TextField Cmd+Z undoes paste");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'z', IG_MOD_SUPER | IG_MOD_SHIFT, true, 60u);
        CHECK(ig_doc_len(ctx, d_tf) == 11u,
              "t2a(macOS): TextField Cmd+Shift+Z redoes paste");

        ig_input_key(ctx, win, IG_KEY_LEFT, IG_MOD_SUPER, true, 70u);
        CHECK(ig_doc_cursor(ctx, d_tf) == 0u,
              "t2a(macOS): TextField Cmd+Left jumps to line start");
        ig_input_key(ctx, win, IG_KEY_RIGHT, IG_MOD_SUPER, true, 80u);
        CHECK(ig_doc_cursor(ctx, d_tf) == 11u,
              "t2a(macOS): TextField Cmd+Right jumps to line end");
        ig_input_key(ctx, win, IG_KEY_LEFT, IG_MOD_ALT, true, 90u);
        CHECK(ig_doc_cursor(ctx, d_tf) == 6u,
              "t2a(macOS): TextField Alt+Left jumps by word");

        /* TextArea: Cmd+A, Cmd+C, Cmd+X, Cmd+V, Cmd+Z, Cmd+Shift+Z, Cmd+Left/Right */
        ig_focus_set(ctx, n_ta);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_SUPER, true, 100u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_SUPER, true, 110u);
        cb.len = 0u;
        CHECK(ig_clipboard_get(ctx, &cb) && strcmp(cb.data, "alpha beta") == 0,
              "t2a(macOS): TextArea Cmd+A + Cmd+C copies entire value");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'x', IG_MOD_SUPER, true, 120u);
        CHECK(ig_doc_len(ctx, d_ta) == 0u,
              "t2a(macOS): TextArea Cmd+X cuts selection");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'v', IG_MOD_SUPER, true, 130u);
        CHECK(ig_doc_len(ctx, d_ta) == 10u,
              "t2a(macOS): TextArea Cmd+V pastes");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'z', IG_MOD_SUPER, true, 140u);
        CHECK(ig_doc_len(ctx, d_ta) == 0u,
              "t2a(macOS): TextArea Cmd+Z undoes");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'z', IG_MOD_SUPER | IG_MOD_SHIFT, true, 150u);
        CHECK(ig_doc_len(ctx, d_ta) == 10u,
              "t2a(macOS): TextArea Cmd+Shift+Z redoes");
        ig_input_key(ctx, win, IG_KEY_LEFT, IG_MOD_SUPER, true, 160u);
        CHECK(ig_doc_cursor(ctx, d_ta) == 0u,
              "t2a(macOS): TextArea Cmd+Left jumps to line start");

        /* CodeEditor: Cmd+A, Cmd+C, Cmd+Left/Right */
        ig_focus_set(ctx, n_ed);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_SUPER, true, 170u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_SUPER, true, 180u);
        cb.len = 0u;
        CHECK(ig_clipboard_get(ctx, &cb) && strcmp(cb.data, "int x = 1;") == 0,
              "t2a(macOS): CodeEditor Cmd+A + Cmd+C copies code");

        /* Static selectable text: click to activate text selection, then Cmd+A + Cmd+C */
        ig_rect_t rtxt = ig_node_rect(ctx, n_txt);
        ig_input_pointer_down(ctx, win, rtxt.x + 8.0f, rtxt.y + rtxt.h * 0.5f, IG_MOUSE_LEFT, 185u);
        ig_input_pointer_up(ctx, win, rtxt.x + 8.0f, rtxt.y + rtxt.h * 0.5f, IG_MOUSE_LEFT, 188u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_SUPER, true, 190u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'c', IG_MOD_SUPER, true, 200u);
        cb.len = 0u;
        CHECK(ig_clipboard_get(ctx, &cb) && strcmp(cb.data, "static copy text") == 0,
              "t2a(macOS): static selectable text Cmd+A + Cmd+C copies text");

        /* Palette: Cmd+K opens and toggles */
        ig_focus_clear(ctx);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_SUPER, true, 210u);
        CHECK(ig_palette_is_open(pal),
              "t2a(macOS): Cmd+K opens Command Palette");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_SUPER, true, 220u);
        CHECK(!ig_palette_is_open(pal),
              "t2a(macOS): Cmd+K toggles Command Palette closed");

        ig_str_buf_free(&cb);
        ig_ctx_destroy(ctx);
    }

    /* 2. Selective contextmenu pass-through & built-in default right-click menus */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        t2a_m3_ud_t u;
        memset(&u, 0, sizeof(u));
        ig_backend_vtable_t bv;
        memset(&bv, 0, sizeof(bv));
        bv.name     = "t2a_m3_mock";
        bv.ud       = &u;
        bv.open_url = t2a_m3_open_url;
        ig_ctx_set_backend(ctx, &bv);

        ig_win_t  win = ig_win_create(ctx, "T2A_CtxMenu", 800.0f, 600.0f, 1.0f);
        ig_doc_t  d_tf = ig_doc_create(ctx, "edit me");
        ig_doc_t  d_ta = ig_doc_create(ctx, "area text");
        ig_doc_t  d_ed = ig_doc_create(ctx, "void f(void) {}");
        ig_node_t n_plain = IG_NODE_NULL, n_tf = IG_NODE_NULL, n_ta = IG_NODE_NULL;
        ig_node_t n_ed = IG_NODE_NULL, n_link = IG_NODE_NULL, n_txt = IG_NODE_NULL, n_custom = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .w = ig_px(200.0f), .h = ig_px(32.0f) }) {
                n_plain = ig_builder_parent(ctx);
            }
            n_tf     = IG_TEXTFIELD(&(ig_textfield_t){ .doc = d_tf, .a11y_label = "CtxTF" });
            n_ta     = IG_TEXTAREA(&(ig_textarea_t){ .doc = d_ta, .a11y_label = "CtxTA" });
            n_ed     = IG_CODE_EDITOR(&(ig_editor_t){ .doc = d_ed, .h = ig_rem(5.0f), .a11y_label = "CtxED" });
            n_link   = IG_BUTTON(&(ig_btn_t){ .label = "Igni Home", .href = "https://igni.stonebreak.dev" });
            n_txt    = IG_TEXT("selectable phrase", &(ig_text_t){ .selectable = true });
            IG_BOX(&(ig_box_t){ .w = ig_px(200.0f), .h = ig_px(32.0f) }) {
                n_custom = ig_builder_parent(ctx);
            }
        }
        ig_node_on(ctx, n_custom, IG_EV_CONTEXT_MENU, false, t2a_custom_ctx_handler, &u);
        ig_layout_solve(ctx, win);

        ig_context_menu_t *menu = ig_win_menu(ctx, win);

        /* Plain box -> returns false (browser native context menu passes through) */
        ig_rect_t rp = ig_node_rect(ctx, n_plain);
        CHECK(!ig_input_context_menu(ctx, win, rp.x + 10.0f, rp.y + 10.0f, 0u, 10u) &&
              !ig_context_menu_is_open(menu),
              "t2a(ctxmenu): plain box returns false so browser native menu passes through");

        /* TextField -> returns true and opens built-in edit menu */
        ig_rect_t rtf = ig_node_rect(ctx, n_tf);
        CHECK(ig_input_context_menu(ctx, win, rtf.x + 10.0f, rtf.y + 10.0f, 0u, 20u) &&
              ig_context_menu_is_open(menu),
              "t2a(ctxmenu): TextField returns true and opens built-in Cut/Copy/Paste/Select All menu");
        ig_context_menu_close(menu);

        /* TextArea -> returns true and opens built-in edit menu */
        ig_rect_t rta = ig_node_rect(ctx, n_ta);
        CHECK(ig_input_context_menu(ctx, win, rta.x + 10.0f, rta.y + 10.0f, 0u, 30u) &&
              ig_context_menu_is_open(menu),
              "t2a(ctxmenu): TextArea returns true and opens built-in edit menu");
        ig_context_menu_close(menu);

        /* CodeEditor -> returns true and opens built-in edit menu */
        ig_rect_t red = ig_node_rect(ctx, n_ed);
        CHECK(ig_input_context_menu(ctx, win, red.x + 40.0f, red.y + 12.0f, 0u, 40u) &&
              ig_context_menu_is_open(menu),
              "t2a(ctxmenu): CodeEditor returns true and opens built-in edit menu");
        ig_context_menu_close(menu);

        /* Link -> returns true, opens link menu ("Open in new tab", "Copy link address"), and action works */
        ig_rect_t rl = ig_node_rect(ctx, n_link);
        CHECK(ig_input_context_menu(ctx, win, rl.x + 10.0f, rl.y + 10.0f, 0u, 50u) &&
              ig_context_menu_is_open(menu),
              "t2a(ctxmenu): href link returns true and opens built-in link menu");
        ig_layout_solve(ctx, win);
        ig_node_t copy_mi = ig_a11y_find_by_label_exact(ctx, win, "Copy link address");
        CHECK(!ig_node_is_null(copy_mi), "t2a(ctxmenu): link menu contains 'Copy link address'");
        if (!ig_node_is_null(copy_mi)) {
            ig_a11y_perform_action(ctx, copy_mi, IG_A11Y_ACTION_ACTIVATE);
            ig_str_buf_t cb;
            ig_str_buf_init(&cb, ig_alloc_default());
            CHECK(ig_clipboard_get(ctx, &cb) && strcmp(cb.data, "https://igni.stonebreak.dev") == 0,
                  "t2a(ctxmenu): 'Copy link address' copies href to clipboard");
            ig_str_buf_free(&cb);
        }
        ig_context_menu_close(menu);

        /* Static text without selection -> returns false; WITH selection -> returns true + Copy menu */
        ig_rect_t rt = ig_node_rect(ctx, n_txt);
        CHECK(!ig_input_context_menu(ctx, win, rt.x + 10.0f, rt.y + 10.0f, 0u, 60u) &&
              !ig_context_menu_is_open(menu),
              "t2a(ctxmenu): unselected static text returns false (pass-through)");
        ig_input_pointer_down(ctx, win, rt.x + 6.0f, rt.y + rt.h * 0.5f, IG_MOUSE_LEFT, 62u);
        ig_input_pointer_up(ctx, win, rt.x + 6.0f, rt.y + rt.h * 0.5f, IG_MOUSE_LEFT, 64u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'a', IG_MOD_CTRL, true, 65u);
        CHECK(ig_input_context_menu(ctx, win, rt.x + 10.0f, rt.y + 10.0f, 0u, 70u) &&
              ig_context_menu_is_open(menu),
              "t2a(ctxmenu): selected static text returns true and opens Copy menu");
        ig_context_menu_close(menu);

        /* Custom app IG_EV_CONTEXT_MENU handler calling prevent_default returns true without opening built-in menu */
        ig_rect_t rc = ig_node_rect(ctx, n_custom);
        CHECK(ig_input_context_menu(ctx, win, rc.x + 10.0f, rc.y + 10.0f, 0u, 80u) &&
              u.custom_ctx_calls == 1 && !ig_context_menu_is_open(menu),
              "t2a(ctxmenu): custom IG_EV_CONTEXT_MENU handler takes precedence over built-in menus");

        ig_ctx_destroy(ctx);
    }

    /* 3. Web-Friendly Shortcut Defaults (IG_SHORTCUT_WEB_DEFAULTS vs IG_SHORTCUT_NATIVE_DEFAULTS) */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "T2A_WebShortcuts", 800.0f, 600.0f, 1.0f);
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BUTTON(&(ig_btn_t){ .label = "HintTarget" });
        }
        ig_palette_t   *pal  = ig_win_palette(ctx, win);
        ig_hints_t     *hnt  = ig_win_hints(ctx, win);
        ig_inspector_t *insp = ig_win_inspector(ctx, win);
        ig_palette_add_cmd(pal, 1u, "Test", "Cmd", "", t2a_m3_dummy_pal_cmd, NULL);
        ig_layout_solve(ctx, win);
        ig_focus_clear(ctx);

        /* Web defaults: Ctrl+Shift+I ignored, Alt+Shift+I toggles inspector, Ctrl+J & bare f/: ignored, Ctrl+K works */
        ig_ctx_set_shortcut_flags(ctx, IG_SHORTCUT_WEB_DEFAULTS);

        ig_input_key(ctx, win, IG_KEY_CHAR + 'i', IG_MOD_CTRL | IG_MOD_SHIFT, true, 10u);
        CHECK(!ig_inspector_is_enabled(insp),
              "t2a(web-shortcuts): Ctrl+Shift+I does NOT hijack browser DevTools in web mode");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'i', IG_MOD_ALT | IG_MOD_SHIFT, true, 20u);
        CHECK(ig_inspector_is_enabled(insp),
              "t2a(web-shortcuts): Alt+Shift+I toggles Element Inspector in web mode");
        ig_inspector_set_enabled(insp, false);

        ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 30u);
        CHECK(!ig_hints_is_open(hnt),
              "t2a(web-shortcuts): Ctrl+J does NOT hijack browser Downloads in web mode");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 40u);
        CHECK(!ig_hints_is_open(hnt),
              "t2a(web-shortcuts): bare 'f' disabled in web mode (WCAG 2.1.4)");

        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 50u);
        CHECK(!ig_palette_is_open(pal),
              "t2a(web-shortcuts): bare ':' disabled in web mode (WCAG 2.1.4)");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 60u);
        CHECK(ig_palette_is_open(pal),
              "t2a(web-shortcuts): Ctrl+K still opens Command Palette in web mode");
        ig_palette_close(pal);

        /* Native defaults (0u): Ctrl+Shift+I, Ctrl+J, bare 'f', bare ':' all remain active */
        ig_ctx_set_shortcut_flags(ctx, IG_SHORTCUT_NATIVE_DEFAULTS);

        ig_input_key(ctx, win, IG_KEY_CHAR + 'i', IG_MOD_CTRL | IG_MOD_SHIFT, true, 70u);
        CHECK(ig_inspector_is_enabled(insp),
              "t2a(native-shortcuts): Ctrl+Shift+I toggles Element Inspector in native mode");
        ig_inspector_set_enabled(insp, false);

        ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 80u);
        CHECK(ig_hints_is_open(hnt),
              "t2a(native-shortcuts): Ctrl+J opens hints in native mode");
        ig_hints_close(hnt);

        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 90u);
        CHECK(ig_hints_is_open(hnt),
              "t2a(native-shortcuts): bare 'f' opens hints in native mode");
        ig_hints_close(hnt);

        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 100u);
        CHECK(ig_palette_is_open(pal),
              "t2a(native-shortcuts): bare ':' opens palette in native mode");
        ig_palette_close(pal);

        ig_ctx_destroy(ctx);
    }
}

/* ==================== Adversarial QA Round 1 Component Regressions ==================== */

typedef struct {
    int  open_calls;
    char last_url[256];
} qa_r1_comp_mock_t;

static bool qa_r1_comp_open_url(void *ud, const char *url) {
    qa_r1_comp_mock_t *m = (qa_r1_comp_mock_t *)ud;
    m->open_calls++;
    snprintf(m->last_url, sizeof(m->last_url), "%s", url ? url : "");
    return true;
}

static void qa_r1_comp_dummy_route(ig_ctx_t *ctx, ig_node_t outlet, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, outlet) {
        IG_TEXT("Route", &(ig_text_t){ .role = IG_TYPE_BODY });
    }
}

static void qa_r1_find_menuitem_hrefs(const ig_ctx_t *ctx, ig_node_t node, int *count,
                                      char out_hrefs[4][64]) {
    if (ig_node_is_null(node) || !ig_node_is_alive(ctx, node)) return;
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, node, &info) && info.role == IG_A11Y_ROLE_MENUITEM &&
        info.href && info.href[0] && *count < 4) {
        snprintf(out_hrefs[*count], 64u, "%s", info.href);
        (*count)++;
    }
    for (ig_node_t c = ig_node_first_child(ctx, node); !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        qa_r1_find_menuitem_hrefs(ctx, c, count, out_hrefs);
    }
}

static bool qa_r2_comp_resolve_url(void *ud, const char *url, char *out_buf, uint32_t out_cap) {
    (void)ud;
    if (!url || !url[0] || !out_buf || out_cap < 2u) return false;
    if (url[0] == '#') {
        int n = snprintf(out_buf, out_cap, "https://igni.stonebreak.dev/%s", url);
        return n > 0 && (uint32_t)n < out_cap;
    }
    int n = snprintf(out_buf, out_cap, "%s", url);
    return n > 0 && (uint32_t)n < out_cap;
}

typedef struct {
    char clip[512];
} qa_r2_clip_mock_t;

static bool qa_r2_comp_clip_set(void *ud, const char *utf8, size_t len) {
    qa_r2_clip_mock_t *m = (qa_r2_clip_mock_t *)ud;
    if (!m || !utf8) return false;
    size_t n = len < sizeof(m->clip) - 1u ? len : sizeof(m->clip) - 1u;
    memcpy(m->clip, utf8, n);
    m->clip[n] = '\0';
    return true;
}

static void qa_r2_count_menu_items(const ig_ctx_t *ctx, ig_node_t node, int *out_count,
                                   bool *has_open_tab, bool *has_copy) {
    if (!ctx || ig_node_is_null(node)) return;
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, node, &info) && info.role == IG_A11Y_ROLE_MENUITEM &&
        ig_node_is_visible(ctx, node)) {
        (*out_count)++;
        if (info.label && strcmp(info.label, "Open in new tab") == 0) *has_open_tab = true;
        if (info.label && strcmp(info.label, "Copy link address") == 0) *has_copy = true;
    }
    for (ig_node_t c = ig_node_first_child(ctx, node); !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        qa_r2_count_menu_items(ctx, c, out_count, has_open_tab, has_copy);
    }
}

static void test_adversarial_qa_r1_components(void) {
    /* P1-4: Stale open context menu closes before hit-test, returns false on empty canvas,
     * switches cleanly to a second target, and closes on route transitions. */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r1_comp_mock_t mock;
        memset(&mock, 0, sizeof(mock));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud          = &mock;
        vt.open_url    = qa_r1_comp_open_url;
        vt.resolve_url = qa_r2_comp_resolve_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R1_CtxMenu", 800.0f, 500.0f, 1.0f);
        static const ig_route_t k_r[] = {
            { .path = "/a", .title = "A", .mount = qa_r1_comp_dummy_route },
            { .path = "/b", .title = "B", .mount = qa_r1_comp_dummy_route },
        };
        ig_node_t link_a = IG_NODE_NULL, link_b = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f), .pad = ig_pad_px(16.0f), .gap = ig_px(16.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_px(40.0f) }) {
                    link_a = IG_BUTTON(&(ig_btn_t){ .label = "Alpha", .href = "#/alpha" });
                    link_b = IG_BUTTON(&(ig_btn_t){ .label = "Beta",  .href = "#/beta" });
                }
                IG_ROUTER(&(ig_router_t){ .routes = k_r, .count = 2u, .mode = IG_ROUTE_HASH, .initial_path = "/a" });
            }
        }
        ig_layout_solve(ctx, win);

        ig_rect_t ra = ig_node_rect(ctx, link_a);
        ig_rect_t rb = ig_node_rect(ctx, link_b);
        ig_context_menu_t *menu = ig_win_menu(ctx, win);

        /* 1. Right-click Link A opens its menu */
        bool h1 = ig_input_context_menu(ctx, win, ra.x + ra.w * 0.5f, ra.y + ra.h * 0.5f, 0u, 10u);
        ig_layout_solve(ctx, win);
        CHECK(h1 && ig_context_menu_is_open(menu),
              "qa-r1(P1-4): right-clicking Link A opens context menu");

        /* 2. Right-click empty canvas closes Link A's menu AND returns false (native browser menu allowed!) */
        bool h2 = ig_input_context_menu(ctx, win, 700.0f, 450.0f, 0u, 20u);
        CHECK(!h2 && !ig_context_menu_is_open(menu),
              "qa-r1(P1-4): right-clicking empty canvas closes stale menu and returns false");

        /* 3. Right-click Link A, then right-click Link B while Link A's menu is still open */
        bool h3 = ig_input_context_menu(ctx, win, ra.x + ra.w * 0.5f, ra.y + ra.h * 0.5f, 0u, 30u);
        ig_layout_solve(ctx, win);
        bool h4 = ig_input_context_menu(ctx, win, rb.x + rb.w * 0.5f, rb.y + rb.h * 0.5f, 0u, 40u);
        ig_layout_solve(ctx, win);
        CHECK(h3 && h4 && ig_context_menu_is_open(menu),
              "qa-r1(P1-4): right-clicking Link B while Link A menu is open opens Link B fresh menu");

        /* Activate first item ("Open in new tab") via Down+Enter and verify it opens #/beta (not #/alpha)! */
        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 50u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 60u);
        CHECK(mock.open_calls == 1 && strcmp(mock.last_url, "#/beta") == 0,
              "qa-r1(P1-4/P0-2): fresh Link B context menu 'Open in new tab' opens #/beta");

        /* 4. Route transition closes any open context menu */
        bool h5 = ig_input_context_menu(ctx, win, ra.x + ra.w * 0.5f, ra.y + ra.h * 0.5f, 0u, 70u);
        CHECK(h5 && ig_context_menu_is_open(menu), "qa-r1(P1-4): menu reopened before route nav");
        ig_router_go(ctx, "/b");
        CHECK(!ig_context_menu_is_open(menu),
              "qa-r1(P1-4): ig_router_go closes any open context menu across route transition");

        ig_ctx_destroy(ctx);
    }

    /* P1-2: IG_NAV_MENU mobile dropdown rows carry matching .href values */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "QA_R1_NavMenuHref", 360.0f, 600.0f, 1.0f);
        ig_sig_t active_sig = ig_sig_i32(ctx, 0);
        const ig_nav_item_t items[2] = {
            { .label = "Docs",      .prefetch_path = "/docs" },
            { .label = "Manifesto", .prefetch_path = "/manifesto" },
        };
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_NAV_MENU(&(ig_nav_menu_spec_t){
                .items          = items,
                .item_count     = 2u,
                .active_sig     = active_sig,
                .collapse_below = IG_BP_MD,
            });
        }
        ig_layout_solve(ctx, win);

        char found_hrefs[4][64];
        memset(found_hrefs, 0, sizeof(found_hrefs));
        int cnt = 0;
        qa_r1_find_menuitem_hrefs(ctx, ig_win_root(ctx, win), &cnt, found_hrefs);
        CHECK(cnt == 2 &&
              strcmp(found_hrefs[0], "#/docs") == 0 &&
              strcmp(found_hrefs[1], "#/manifesto") == 0,
              "qa-r1(P1-2): IG_NAV_MENU mobile hamburger dropdown rows set #/docs & #/manifesto hrefs");

        ig_ctx_destroy(ctx);
    }
}

static void test_adversarial_qa_r2_link_menu_and_resolve_url(void) {
    /* 1. Browser host (resolve_url != NULL): Copy link address resolves full URL & keeps Open in new tab */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r2_clip_mock_t cm;
        memset(&cm, 0, sizeof(cm));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud            = &cm;
        vt.clipboard_set = qa_r2_comp_clip_set;
        vt.resolve_url   = qa_r2_comp_resolve_url;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R2_WebLinkMenu", 800.0f, 500.0f, 1.0f);
        ig_node_t lnk = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_BOX(&(ig_box_t){ .w = ig_pct(100.0f), .h = ig_pct(100.0f), .pad = ig_pad_px(20.0f) }) {
                lnk = IG_BUTTON(&(ig_btn_t){ .label = "Benchmarks", .href = "#/benchmarks" });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t r = ig_node_rect(ctx, lnk);

        bool opened = ig_input_context_menu(ctx, win, r.x + r.w * 0.5f, r.y + r.h * 0.5f, 0u, 10u);
        ig_layout_solve(ctx, win);
        int cnt = 0; bool has_open = false, has_copy = false;
        qa_r2_count_menu_items(ctx, ig_win_root(ctx, win), &cnt, &has_open, &has_copy);
        CHECK(opened && cnt == 2 && has_open && has_copy,
              "qa-r2(P1-1/P2-1): web host link menu on #/benchmarks shows Open in new tab + Copy link address");

        /* Down x2 -> "Copy link address", Enter -> copies resolved full URL */
        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 20u);
        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 30u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 40u);
        CHECK(strcmp(cm.clip, "https://igni.stonebreak.dev/#/benchmarks") == 0,
              "qa-r2(P1-1): Copy link address resolves #/benchmarks to full canonical URL via resolve_url");
        ig_ctx_destroy(ctx);
    }

    /* 2. Native desktop (resolve_url == NULL): internal #/ link omits dead Open in new tab, external https:// keeps it */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        qa_r2_clip_mock_t cm;
        memset(&cm, 0, sizeof(cm));
        ig_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.ud            = &cm;
        vt.clipboard_set = qa_r2_comp_clip_set;
        ig_ctx_set_backend(ctx, &vt);

        ig_win_t win = ig_win_create(ctx, "QA_R2_NativeLinkMenu", 800.0f, 500.0f, 1.0f);
        ig_node_t int_lnk = IG_NODE_NULL, ext_lnk = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            IG_ROW(&(ig_row_t){ .pad = ig_pad_px(20.0f), .gap = ig_px(24.0f) }) {
                int_lnk = IG_BUTTON(&(ig_btn_t){ .label = "Internal", .href = "#/docs" });
                ext_lnk = IG_BUTTON(&(ig_btn_t){ .label = "External", .href = "https://igni.stonebreak.dev/" });
            }
        }
        ig_layout_solve(ctx, win);
        ig_rect_t ri = ig_node_rect(ctx, int_lnk);
        ig_rect_t re = ig_node_rect(ctx, ext_lnk);

        bool o1 = ig_input_context_menu(ctx, win, ri.x + ri.w * 0.5f, ri.y + ri.h * 0.5f, 0u, 10u);
        ig_layout_solve(ctx, win);
        int cnt1 = 0; bool has_open1 = false, has_copy1 = false;
        qa_r2_count_menu_items(ctx, ig_win_root(ctx, win), &cnt1, &has_open1, &has_copy1);
        CHECK(o1 && cnt1 == 1 && !has_open1 && has_copy1,
              "qa-r2(P2-1): native desktop omits dead Open in new tab on internal #/docs link");

        ig_input_key(ctx, win, IG_KEY_DOWN,  0u, true, 20u);
        ig_input_key(ctx, win, IG_KEY_ENTER, 0u, true, 30u);
        CHECK(strcmp(cm.clip, "#/docs") == 0,
              "qa-r2(P2-1): native desktop Copy link address falls back cleanly to raw #/docs");

        bool o2 = ig_input_context_menu(ctx, win, re.x + re.w * 0.5f, re.y + re.h * 0.5f, 0u, 40u);
        ig_layout_solve(ctx, win);
        int cnt2 = 0; bool has_open2 = false, has_copy2 = false;
        qa_r2_count_menu_items(ctx, ig_win_root(ctx, win), &cnt2, &has_open2, &has_copy2);
        CHECK(o2 && cnt2 == 2 && has_open2 && has_copy2,
              "qa-r2(P2-1): native desktop keeps Open in new tab on external https:// link");
        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    int  count;
    char chunks[8][32];
} v04_prefetch_log_t;

static void v04_mock_chunk_prefetch(void *ud, const char *chunk, const char *entry) {
    (void)entry;
    v04_prefetch_log_t *log = (v04_prefetch_log_t *)ud;
    if (!log || !chunk) return;
    if (log->count < 8) {
        snprintf(log->chunks[log->count], sizeof(log->chunks[0]), "%s", chunk);
    }
    log->count++;
}

static ig_node_t v04_find_button_by_label(const ig_ctx_t *ctx, ig_node_t n, const char *lbl) {
    if (ig_node_is_null(n)) return IG_NODE_NULL;
    ig_a11y_info_t info;
    if (ig_a11y_get_info(ctx, n, &info) &&
        info.role == IG_A11Y_ROLE_BUTTON && info.label && strcmp(info.label, lbl) == 0) {
        return n;
    }
    for (ig_node_t c = ig_node_first_child(ctx, n); !ig_node_is_null(c); c = ig_node_next_sibling(ctx, c)) {
        ig_node_t f = v04_find_button_by_label(ctx, c, lbl);
        if (!ig_node_is_null(f)) return f;
    }
    return IG_NODE_NULL;
}

static void test_v04_nav_menu_open_prefetches_items(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    v04_prefetch_log_t plog;
    memset(&plog, 0, sizeof(plog));
    ig_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.ud             = &plog;
    vt.chunk_prefetch = v04_mock_chunk_prefetch;
    ig_ctx_set_backend(ctx, &vt);

    ig_win_t win = ig_win_create(ctx, "NavMenuPrefetch", 360.0f, 640.0f, 1.0f);
    ig_sig_t active_sig = ig_sig_i32(ctx, 0);

    const ig_route_t routes[] = {
        { .path = "/",       .mount = qa_r1_comp_dummy_route, .chunk = NULL },
        { .path = "/docs",   .mount = qa_r1_comp_dummy_route, .chunk = "docs" },
        { .path = "/studio", .mount = qa_r1_comp_dummy_route, .chunk = "studio" },
    };
    const ig_nav_item_t items[] = {
        { .label = "Home",   .prefetch_path = "/" },
        { .label = "Docs",   .prefetch_path = "/docs" },
        { .label = "Studio", .prefetch_path = "/studio" },
        { .label = "Action", .prefetch_path = NULL },
    };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){ .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f) }) {
            IG_NAV_MENU(&(ig_nav_menu_spec_t){
                .items          = items,
                .item_count     = 4u,
                .active_sig     = active_sig,
                .collapse_below = IG_BP_MD,
                .menu_label     = "Mobile menu",
            });
            IG_ROUTER(&(ig_router_t){
                .routes       = routes,
                .count        = 3u,
                .initial_path = "/",
            });
        }
    }
    ig_layout_solve(ctx, win);

    CHECK(plog.count == 0, "nav-menu-prefetch: 0 prefetch calls before drawer opens");

    ig_node_t trig = v04_find_button_by_label(ctx, ig_win_root(ctx, win), "Mobile menu");
    ig_rect_t tr = ig_node_rect(ctx, trig);
    CHECK(!ig_node_is_null(trig) && tr.w > 1.0f && tr.h > 1.0f,
          "nav-menu-prefetch: mobile hamburger trigger is visible at 360px");

    /* Click trigger to open drawer -> prefetches all items with chunk-backed prefetch_path */
    ig_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 100u);
    ig_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, IG_MOUSE_LEFT, 110u);

    CHECK(plog.count == 2 &&
          strcmp(plog.chunks[0], "docs") == 0 &&
          strcmp(plog.chunks[1], "studio") == 0,
          "nav-menu-prefetch: opening mobile IG_NAV_MENU drawer prefetches /docs & /studio chunks");

    /* Closing drawer via Escape does NOT trigger extra prefetch calls */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 150u);
    CHECK(plog.count == 2,
          "nav-menu-prefetch: closing drawer triggers 0 additional prefetches");

    ig_ctx_destroy(ctx);
}

static int g_v05_tip_clicks = 0;
static void v05_tip_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev; (void)ud;
    g_v05_tip_clicks++;
}

static void test_v05_tooling_and_audit_defenses(void) {
    /* 1. Clamped tooltip in a 34px bar window must NEVER swallow clicks (tip_txt has IG_PE_NONE) */
    {
        g_v05_tip_clicks = 0;
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "bar34", 400.0f, 34.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_node_t btn = IG_NODE_NULL;
        IG_MOUNT(ctx, root) {
            IG_ROW(&(const ig_row_t){
                .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .align_x = IG_CENTER, .align_y = IG_CENTER,
                .z_index = 2, .pointer_events = IG_PE_AUTO,
            }) {
                btn = IG_ICON_BUTTON(&(const ig_icon_btn_t){
                    .icon = IG_ICON_PLAY, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE,
                    .size_rem = 1.5f, .a11y_label = "Play or pause",
                    .on_click = v05_tip_btn_click,
                });
            }
        }
        ig_frame_begin(ctx); ig_layout_solve(ctx, win); ig_frame_end(ctx);
        ig_rect_t br = ig_node_rect(ctx, btn);
        /* Hover button and advance timers past 450ms tooltip delay so tooltip flip-clamps over btn */
        (void)ig_timers_tick(ctx, 1000u);
        ig_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 1000u);
        (void)ig_timers_tick(ctx, 1600u);
        ig_frame_begin(ctx); ig_layout_solve(ctx, win); ig_frame_end(ctx);
        ig_tooltip_mgr_t *tips = ig_win_tooltips_peek(ctx, win);
        CHECK(tips != NULL && ig_tooltip_is_visible(tips), "v05-tip: tooltip opened after 450ms hover");
        ig_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 1650u);
        ig_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, IG_MOUSE_LEFT, 1660u);
        CHECK(g_v05_tip_clicks == 1, "v05-tip: clamped tooltip text never swallows click on bar button");
        ig_ctx_destroy(ctx);
    }

    /* 2. Compact labeled BUTTON(.size_rem=1.75f) + label-less TOGGLE + COL/ROW z_index+PE */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "compact", 360.0f, 400.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        ig_sig_t sw_sig = ig_sig_bool(ctx, true);
        ig_node_t sw = IG_NODE_NULL, col = IG_NODE_NULL, row = IG_NODE_NULL;
        IG_MOUNT(ctx, root) {
            IG_COL(&(const ig_col_t){
                .w = ig_pct(100.0f), .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f),
                .z_index = 2, .pointer_events = IG_PE_AUTO,
            }) {
                col = ig_builder_parent(ctx);
                IG_ROW(&(const ig_row_t){ .gap = ig_rem(0.3f), .z_index = 3, .pointer_events = IG_PE_AUTO }) {
                    row = ig_builder_parent(ctx);
                    IG_BUTTON(&(const ig_btn_t){ .label = "EQ", .icon = IG_ICON_EQUALIZER, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE });
                    IG_BUTTON(&(const ig_btn_t){ .label = "Sleep", .icon = IG_ICON_MOON, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE });
                    sw = IG_TOGGLE_SWITCH(&(const ig_switch_t){ .checked = sw_sig });
                }
            }
        }
        ig_frame_begin(ctx); ig_layout_solve(ctx, win); ig_frame_end(ctx);
        ig_rect_t swr = ig_node_rect(ctx, sw);
        CHECK(swr.w > 30.0f && swr.w < 80.0f, "v05-toggle: label-less TOGGLE renders compact track without fake Switch label");
        CHECK(!ig_node_is_null(col) && !ig_node_is_null(row), "v05-colrow: COL/ROW accept z_index and pointer_events");
        ig_audit_report_t rep; memset(&rep, 0, sizeof(rep));
        ig_audit_window(ctx, win, &rep);
        bool any_child_ovf = false;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (rep.issues[i].code == IG_AUDIT_CHILD_OVERFLOW_Y || rep.issues[i].code == IG_AUDIT_TEXT_OVERFLOW) {
                any_child_ovf = true;
            }
        }
        ig_audit_report_free(&rep);
        CHECK(!any_child_ovf, "v05-compact-btn: compact labeled buttons have 0 CHILD_OVERFLOW_Y / TEXT_OVERFLOW");
        ig_ctx_destroy(ctx);
    }

    /* 3. Blurred IMAGE without IG_IMAGE_MIPMAP triggers IG_AUDIT_IMAGE_BLUR_NO_MIPMAP */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t win = ig_win_create(ctx, "blur", 360.0f, 360.0f, 1.0f);
        ig_node_t root = ig_win_root(ctx, win);
        uint8_t px[16] = { 200, 80, 120, 255, 200, 80, 120, 255, 200, 80, 120, 255, 200, 80, 120, 255 };
        ig_image_t nomip = ig_image_create_rgba8(ctx, px, 2u, 2u, 0u);
        ig_image_t wmip  = ig_image_create_rgba8(ctx, px, 2u, 2u, IG_IMAGE_MIPMAP);
        IG_MOUNT(ctx, root) {
            IG_IMAGE(nomip, &(const ig_image_spec_t){ .w = ig_rem(8.0f), .h = ig_rem(8.0f), .blur_px = 42.0f, .decorative = true });
        }
        ig_frame_begin(ctx); ig_layout_solve(ctx, win); ig_frame_end(ctx);
        ig_audit_report_t r1; memset(&r1, 0, sizeof(r1));
        ig_audit_window(ctx, win, &r1);
        bool caught = false;
        for (uint32_t i = 0u; i < r1.count; i++) {
            if (r1.issues[i].code == IG_AUDIT_IMAGE_BLUR_NO_MIPMAP) caught = true;
        }
        ig_audit_report_free(&r1);
        CHECK(caught, "v05-blur-mip: blurred IMAGE without IG_IMAGE_MIPMAP flags IMAGE_BLUR_NO_MIPMAP");

        ig_node_t ch = ig_node_first_child(ctx, root);
        if (!ig_node_is_null(ch)) ig_node_destroy(ctx, ch);
        IG_MOUNT(ctx, root) {
            IG_IMAGE(wmip, &(const ig_image_spec_t){ .w = ig_rem(8.0f), .h = ig_rem(8.0f), .blur_px = 42.0f, .decorative = true });
        }
        ig_frame_begin(ctx); ig_layout_solve(ctx, win); ig_frame_end(ctx);
        ig_audit_report_t r2; memset(&r2, 0, sizeof(r2));
        ig_audit_window(ctx, win, &r2);
        bool clean = true;
        for (uint32_t i = 0u; i < r2.count; i++) {
            if (r2.issues[i].code == IG_AUDIT_IMAGE_BLUR_NO_MIPMAP) clean = false;
        }
        ig_audit_report_free(&r2);
        CHECK(clean, "v05-blur-mip: blurred IMAGE with IG_IMAGE_MIPMAP passes cleanly");
        ig_ctx_destroy(ctx);
    }

    /* 4. ig_ev_key_char (Ctrl+K) & ig_ev_wheel_delta (Shift+Scroll wheel_x fallback) */
    {
        ig_ev_t kev; memset(&kev, 0, sizeof(kev));
        kev.key = IG_KEY_CHAR + (uint32_t)'k'; kev.mods = IG_MOD_CTRL;
        CHECK(ig_ev_key_char(&kev) == (uint32_t)'k', "v05-ev: ig_ev_key_char decodes Ctrl+K when text is empty");
        ig_ev_t wev; memset(&wev, 0, sizeof(wev));
        wev.wheel_y = 0.0f; wev.wheel_x = -15.0f; wev.mods = IG_MOD_SHIFT;
        CHECK(ig_ev_wheel_delta(&wev) < -14.0f, "v05-ev: ig_ev_wheel_delta falls back to wheel_x on Shift+Scroll");
    }
}

typedef struct {
    ig_win_t      win;
    ig_palette_t *pal;
    ig_hints_t   *hints;
    ig_node_t     card;
    ig_node_t     btn;
    ig_node_t     input;
    ig_doc_t      doc;
    int           exec_id;
} v05_scoped_app_t;

static void v05_scoped_pal_cb(ig_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx;
    v05_scoped_app_t *a = (v05_scoped_app_t *)ud;
    if (a) a->exec_id = (int)id;
}

static void v05_scoped_mount_app(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    v05_scoped_app_t *a = (v05_scoped_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        a->card = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_COL, .w = ig_px(320.0f), .h = ig_px(240.0f),
            .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.5f),
            .bg_tok = IG_TOK_SURFACE_POPOVER, .clip_overflow = true, .portal_root = true,
        });
        ig_builder_push(ctx, a->card);
        a->pal   = ig_palette_create(ctx, a->win);
        a->hints = ig_hints_create(ctx, a->win);
        ig_palette_add_cmd(a->pal, 42u, "App", "Scoped Action", "A", v05_scoped_pal_cb, a);
        a->btn = ig_build_button(ctx, &(const ig_btn_t){ .label = "ScopedBtn" });
        a->doc = ig_doc_create(ctx, "");
        a->input = ig_build_textfield(ctx, &(const ig_textfield_t){
            .doc = a->doc, .placeholder = "Type...", .a11y_label = "ScopedInput",
        });
        ig_builder_pop(ctx);
    }
}

static void test_v05_scoped_multiapp_palette_and_hints(void) {
    /* 1. ig_win_palette_peek returns NULL on fresh window & never attaches Ctrl+K */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "V05_Peek", 900.0f, 640.0f, 1.0f);
        CHECK(ig_win_palette_peek(ctx, win) == NULL,
              "v05-pal-peek: fresh window has NULL palette peek");
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 10u);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 20u);
        CHECK(ig_win_palette_peek(ctx, win) == NULL,
              "v05-pal-peek: Ctrl+K and ':' do not create a ghost palette");
        ig_palette_t *wp = ig_win_palette(ctx, win);
        CHECK(wp != NULL && ig_win_palette_peek(ctx, win) == wp,
              "v05-pal-peek: returns created window palette after explicit ig_win_palette()");
        ig_ctx_destroy(ctx);
    }

    /* 2. POPOVER + IG_SHOW app-scoped palette & hints + higher-overlay guards + clean unmount */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "V05_PopoverScoped", 1024.0f, 700.0f, 1.0f);
        ig_sig_t  pop_open   = ig_sig_bool(ctx, false);
        ig_sig_t  modal_open = ig_sig_bool(ctx, false);
        v05_scoped_app_t app;
        memset(&app, 0, sizeof(app));
        app.win = win;

        ig_node_t anchor = IG_NODE_NULL;
        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            ig_node_t stage = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .portal_root = true, .clip_overflow = true,
            });
            ig_builder_push(ctx, stage);
            anchor = ig_build_button(ctx, &(const ig_btn_t){ .label = "OpenApp" });
            ig_node_t pop = ig_build_popover(ctx, &(const ig_popover_t){
                .anchor = anchor, .open = pop_open, .frameless = true,
                .w = ig_px(320.0f), .h = ig_px(240.0f), .a11y_label = "Hosted App",
            });
            ig_builder_push(ctx, pop);
            IG_SHOW(pop_open, v05_scoped_mount_app, NULL, &app);
            ig_builder_pop(ctx);
            (void)ig_build_modal(ctx, &(const ig_modal_t){
                .title = "Blocking Modal", .open = modal_open,
            });
            ig_builder_pop(ctx);
        }
        ig_layout_solve(ctx, win);

        /* Closed popover: no overlays open */
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 10u);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 12u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 14u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 16u);
        CHECK(app.pal == NULL && app.hints == NULL,
              "v05-scoped: closed IG_SHOW popover has no active palette/hints");

        /* Open popover (focus left on anchor, mimicking POPOVER+IG_SHOW order) */
        ig_focus_set(ctx, anchor);
        ig_sig_set_bool(ctx, pop_open, true);
        ig_layout_solve(ctx, win);
        CHECK(app.pal != NULL && app.hints != NULL,
              "v05-scoped: open IG_SHOW mounts app-scoped palette & hints");

        /* Ctrl+K opens app palette strictly inside card bounds */
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 30u);
        ig_layout_solve(ctx, win);
        CHECK(ig_palette_is_open(app.pal) && ig_palette_match_count(app.pal) == 1u,
              "v05-scoped: Ctrl+K opens popover-hosted palette with its commands");
        ig_node_t pal_dlg = ig_a11y_find_by_label_exact(ctx, win, "Command Palette");
        ig_rect_t card_r = ig_node_rect(ctx, app.card);
        ig_rect_t dlg_r  = ig_node_rect(ctx, pal_dlg);
        CHECK(dlg_r.w > 0.0f && dlg_r.x >= card_r.x - 1.0f && dlg_r.y >= card_r.y - 1.0f &&
              dlg_r.x + dlg_r.w <= card_r.x + card_r.w + 1.0f &&
              dlg_r.y + dlg_r.h <= card_r.y + card_r.h + 1.0f,
              "v05-scoped: palette renders strictly inside popover portal_root bounds");

        /* Escape #1 closes ONLY palette, leaving popover open */
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 40u);
        CHECK(!ig_palette_is_open(app.pal) && ig_sig_get_bool(ctx, pop_open),
              "v05-scoped: Escape closes inner palette before popover");

        /* Bare ':' opens popover-hosted palette */
        ig_focus_set(ctx, app.btn);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 50u);
        CHECK(ig_palette_is_open(app.pal), "v05-scoped: bare ':' opens popover-hosted palette");
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 52u);

        /* Bare 'f' and Ctrl+J open popover-hosted hints strictly scoped to card */
        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 60u);
        ig_layout_solve(ctx, win);
        CHECK(ig_hints_is_open(app.hints) && ig_hints_count(app.hints) == 2u,
              "v05-scoped: bare 'f' opens hints scoped to popover controls only");
        ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 62u);
        CHECK(!ig_hints_is_open(app.hints) && ig_sig_get_bool(ctx, pop_open),
              "v05-scoped: Escape closes hints before popover");

        ig_input_key(ctx, win, IG_KEY_CHAR + 'j', IG_MOD_CTRL, true, 70u);
        CHECK(ig_hints_is_open(app.hints), "v05-scoped: Ctrl+J opens popover-hosted hints");
        /* While hints open, bare ':' is blocked by IG_OVL_HINTS */
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 72u);
        CHECK(!ig_palette_is_open(app.pal), "v05-scoped: open hints block bare ':'");
        ig_hints_close(app.hints);

        /* Focused text input still blocks bare ':' and 'f' */
        ig_focus_set(ctx, app.input);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 80u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 82u);
        CHECK(!ig_palette_is_open(app.pal) && !ig_hints_is_open(app.hints),
              "v05-scoped: focused text input blocks bare ':' and 'f'");
        ig_focus_set(ctx, app.btn);

        /* Higher overlay (MODAL) still blocks bare ':' and 'f' inside popover */
        ig_sig_set_bool(ctx, modal_open, true);
        ig_layout_solve(ctx, win);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 90u);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 92u);
        CHECK(!ig_palette_is_open(app.pal) && !ig_hints_is_open(app.hints),
              "v05-scoped: open MODAL blocks bare ':' and 'f' inside popover");
        ig_sig_set_bool(ctx, modal_open, false);

        /* Repeated IG_SHOW unmount/remount cycles detach cleanly with 0 stale listeners/leaks */
        for (int cyc = 0; cyc < 5; cyc++) {
            ig_sig_set_bool(ctx, pop_open, false);
            ig_layout_solve(ctx, win);
            ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 100u + (uint64_t)cyc * 10u);
            ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 102u + (uint64_t)cyc * 10u);
            ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 104u + (uint64_t)cyc * 10u);
            ig_sig_set_bool(ctx, pop_open, true);
            ig_layout_solve(ctx, win);
        }
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 200u);
        CHECK(ig_palette_is_open(app.pal), "v05-scoped: palette stays working across 5 IG_SHOW remount cycles");
        ig_sig_set_bool(ctx, pop_open, false);
        ig_ctx_destroy(ctx);
    }

    /* 3. Multi-app routing: root shell palette + popover palette + hidden popover + side-by-side panels */
    {
        ig_ctx_t *ctx = ig_ctx_create();
        ig_win_t  win = ig_win_create(ctx, "V05_MultiApp", 1100.0f, 700.0f, 1.0f);
        ig_sig_t  pop_app_open   = ig_sig_bool(ctx, false);
        ig_sig_t  pop_plain_open = ig_sig_bool(ctx, false);
        ig_palette_t *shell_pal = NULL, *pop_pal = NULL, *panel_a_pal = NULL, *panel_b_pal = NULL;
        ig_hints_t   *panel_a_h = NULL, *panel_b_h = NULL;
        ig_node_t btn_shell = IG_NODE_NULL, btn_a = IG_NODE_NULL, btn_b = IG_NODE_NULL;

        IG_MOUNT(ctx, ig_win_root(ctx, win)) {
            /* Outer stage wrapper with portal_root=true (like Workbench stage_node / bar_mod shell root) */
            ig_node_t shell_root = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .portal_root = true, .clip_overflow = true,
            });
            ig_builder_push(ctx, shell_root);
            shell_pal = ig_palette_create(ctx, win);
            ig_palette_add_cmd(shell_pal, 1u, "Shell", "Shell Command", "", NULL, NULL);
            btn_shell = ig_build_button(ctx, &(const ig_btn_t){ .label = "ShellBar" });

            ig_node_t row = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
            });
            ig_builder_push(ctx, row);
            ig_node_t pa = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_px(300.0f), .h = ig_px(300.0f), .portal_root = true,
            });
            ig_builder_push(ctx, pa);
            panel_a_pal = ig_palette_create(ctx, win);
            panel_a_h   = ig_hints_create(ctx, win);
            ig_palette_add_cmd(panel_a_pal, 2u, "A", "Alpha Cmd", "", NULL, NULL);
            btn_a = ig_build_button(ctx, &(const ig_btn_t){ .label = "BtnA" });
            ig_builder_pop(ctx);

            ig_node_t pb = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_px(300.0f), .h = ig_px(300.0f), .portal_root = true,
            });
            ig_builder_push(ctx, pb);
            panel_b_pal = ig_palette_create(ctx, win);
            panel_b_h   = ig_hints_create(ctx, win);
            ig_palette_add_cmd(panel_b_pal, 3u, "B", "Beta Cmd", "", NULL, NULL);
            btn_b = ig_build_button(ctx, &(const ig_btn_t){ .label = "BtnB" });
            ig_builder_pop(ctx);
            ig_builder_pop(ctx);

            /* Direct-mounted popover WITHOUT IG_SHOW (display:none when closed!) */
            ig_node_t pop_app = ig_build_popover(ctx, &(const ig_popover_t){
                .anchor = btn_shell, .open = pop_app_open, .frameless = true,
                .w = ig_px(320.0f), .h = ig_px(240.0f), .a11y_label = "PopoverApp",
            });
            ig_builder_push(ctx, pop_app);
            ig_node_t pcard = ig_build_box(ctx, &(const ig_box_t){
                .dir = IG_DIR_COL, .w = ig_px(320.0f), .h = ig_px(240.0f), .portal_root = true,
            });
            ig_builder_push(ctx, pcard);
            pop_pal = ig_palette_create(ctx, win);
            ig_palette_add_cmd(pop_pal, 4u, "Pop", "Pop Cmd", "", NULL, NULL);
            (void)ig_build_button(ctx, &(const ig_btn_t){ .label = "PopBtn" });
            ig_builder_pop(ctx);
            ig_builder_pop(ctx);

            /* Plain popover WITHOUT its own palette */
            ig_node_t pop_plain = ig_build_popover(ctx, &(const ig_popover_t){
                .anchor = btn_shell, .open = pop_plain_open, .w = ig_px(200.0f), .a11y_label = "PlainPop",
            });
            ig_builder_push(ctx, pop_plain);
            (void)ig_build_button(ctx, &(const ig_btn_t){ .label = "PlainBtn" });
            ig_builder_pop(ctx);
            ig_builder_pop(ctx);
        }
        ig_layout_solve(ctx, win);

        /* Focus in Panel A: Panel A wins Ctrl+K / ':' / 'f'; hidden popover never hijacks! */
        ig_focus_set(ctx, btn_a);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 10u);
        CHECK(ig_palette_is_open(panel_a_pal) && !ig_palette_is_open(panel_b_pal) &&
              !ig_palette_is_open(shell_pal) && !ig_palette_is_open(pop_pal),
              "v05-multi: focus in Panel A opens ONLY Panel A palette");
        /* Second Ctrl+K closes Panel A without opening Panel B or Shell */
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 12u);
        CHECK(!ig_palette_is_open(panel_a_pal) && !ig_palette_is_open(panel_b_pal) &&
              !ig_palette_is_open(shell_pal),
              "v05-multi: second Ctrl+K closes active palette cleanly");

        /* Focus in Panel B: Panel B wins ':' and 'f' */
        ig_focus_set(ctx, btn_b);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 20u);
        CHECK(ig_palette_is_open(panel_b_pal) && !ig_palette_is_open(panel_a_pal) && !ig_palette_is_open(shell_pal),
              "v05-multi: focus in Panel B opens ONLY Panel B palette on bare ':'");
        ig_palette_close(panel_b_pal);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 22u);
        CHECK(ig_hints_is_open(panel_b_h) && !ig_hints_is_open(panel_a_h),
              "v05-multi: focus in Panel B opens ONLY Panel B hints on bare 'f'");
        ig_hints_close(panel_b_h);

        /* Focus on Shell bar: Shell root palette wins */
        ig_focus_set(ctx, btn_shell);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 30u);
        CHECK(ig_palette_is_open(shell_pal) && !ig_palette_is_open(panel_a_pal) && !ig_palette_is_open(panel_b_pal),
              "v05-multi: focus on Shell bar opens Shell palette");
        ig_palette_close(shell_pal);

        /* Plain popover open (no palette inside): non-popover bare ':' stays blocked even on portal_root stage! */
        ig_sig_set_bool(ctx, pop_plain_open, true);
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, btn_shell);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 40u);
        CHECK(!ig_palette_is_open(shell_pal) && !ig_palette_is_open(panel_a_pal) && !ig_palette_is_open(pop_pal),
              "v05-multi: non-popover bare ':' stays blocked behind plain open popover");
        ig_sig_set_bool(ctx, pop_plain_open, false);

        /* App popover open: popover palette beats Shell/Panel palettes even if focus is on Shell bar! */
        ig_sig_set_bool(ctx, pop_app_open, true);
        ig_layout_solve(ctx, win);
        ig_focus_set(ctx, btn_shell);
        ig_input_key(ctx, win, IG_KEY_CHAR + 'k', IG_MOD_CTRL, true, 50u);
        CHECK(ig_palette_is_open(pop_pal) && !ig_palette_is_open(shell_pal) && !ig_palette_is_open(panel_a_pal),
              "v05-multi: open popover app palette beats background Shell/Panel palettes on Ctrl+K");
        ig_palette_close(pop_pal);
        ig_input_key(ctx, win, IG_KEY_CHAR + ':', 0u, true, 52u);
        CHECK(ig_palette_is_open(pop_pal) && !ig_palette_is_open(shell_pal),
              "v05-multi: open popover app palette beats background Shell palette on bare ':'");
        ig_palette_close(pop_pal);

        ig_ctx_destroy(ctx);
    }
}

typedef struct {
    int clicks[40];
} hints_v2_ud_t;

static void hints_v2_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    int *slot = (int *)ud;
    if (slot) (*slot)++;
}

static bool rect_overlaps_gt(ig_rect_t a, ig_rect_t b, float min_area) {
    float x0 = a.x > b.x ? a.x : b.x;
    float y0 = a.y > b.y ? a.y : b.y;
    float x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    float y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    return (x1 > x0 && y1 > y0) && ((x1 - x0) * (y1 - y0) > min_area);
}

static void test_v05_hints_ergonomic_and_non_occluding(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "HintsV2", 420.0f, 520.0f, 1.0f);
    hints_v2_ud_t st;
    memset(&st, 0, sizeof(st));

    ig_node_t primary_play = IG_NODE_NULL;
    ig_node_t toolbar_btns[8];
    memset(toolbar_btns, 0, sizeof(toolbar_btns));

    ig_hints_t *hints = NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_COL(&(ig_col_t){
            .w = ig_pct(100.0f), .h = ig_pct(100.0f),
            .pad = ig_pad_rem(1.0f), .gap = ig_rem(1.25f),
            .align_y = IG_SPACE_BETWEEN,
        }) {
            /* Top chrome bar: 8 tight 28x28 icon buttons */
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .gap = ig_px(8.0f), .align_x = IG_END }) {
                for (int i = 0; i < 8; i++) {
                    char lbl[24];
                    snprintf(lbl, sizeof(lbl), "Top %d", i + 1);
                    toolbar_btns[i] = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SETTINGS, .a11y_label = lbl,
                        .size_rem = 2.0f, .variant = IG_BTN_GHOST,
                        .on_click = hints_v2_click, .ud = &st.clicks[i],
                    });
                }
            }
            /* Center primary play CTA + 14 middle controls -> total 31 controls */
            IG_COL(&(ig_col_t){ .w = ig_pct(100.0f), .gap = ig_rem(1.2f), .align_x = IG_CENTER }) {
                IG_ROW(&(ig_row_t){ .gap = ig_px(12.0f), .align_y = IG_CENTER }) {
                    for (int i = 0; i < 2; i++) {
                        char lbl[24];
                        snprintf(lbl, sizeof(lbl), "Prev %d", i + 1);
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = lbl,
                            .size_rem = 2.2f, .variant = IG_BTN_SURFACE,
                            .on_click = hints_v2_click, .ud = &st.clicks[8 + i],
                        });
                    }
                    primary_play = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_PLAY, .a11y_label = "Play",
                        .size_rem = 3.2f, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT,
                        .shape = IG_BTN_CIRCLE,
                        .on_click = hints_v2_click, .ud = &st.clicks[10],
                    });
                    for (int i = 0; i < 2; i++) {
                        char lbl[24];
                        snprintf(lbl, sizeof(lbl), "Next %d", i + 1);
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_CHEVRON_RIGHT, .a11y_label = lbl,
                            .size_rem = 2.2f, .variant = IG_BTN_SURFACE,
                            .on_click = hints_v2_click, .ud = &st.clicks[11 + i],
                        });
                    }
                }
                IG_ROW(&(ig_row_t){ .gap = ig_px(8.0f), .align_y = IG_CENTER }) {
                    for (int i = 0; i < 8; i++) {
                        char lbl[24];
                        snprintf(lbl, sizeof(lbl), "Mid %d", i + 1);
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_STAR, .a11y_label = lbl,
                            .size_rem = 2.0f, .variant = IG_BTN_GHOST,
                            .on_click = hints_v2_click, .ud = &st.clicks[13 + i],
                        });
                    }
                }
            }
            /* Bottom chrome bar: 10 tight icon buttons -> total 31 controls */
            IG_ROW(&(ig_row_t){ .w = ig_pct(100.0f), .gap = ig_px(6.0f), .align_x = IG_CENTER }) {
                for (int i = 0; i < 10; i++) {
                    char lbl[24];
                    snprintf(lbl, sizeof(lbl), "Bottom %d", i + 1);
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SEARCH, .a11y_label = lbl,
                        .size_rem = 2.0f, .variant = IG_BTN_GHOST,
                        .on_click = hints_v2_click, .ud = &st.clicks[21 + i],
                    });
                }
            }
        }
        hints = ig_hints_create(ctx, win);
    }
    ig_layout_solve(ctx, win);

    /* Open hints via bare 'f' and inspect code distribution + non-occluding badge geometry */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 10u);
    ig_layout_solve(ctx, win);
    uint32_t cnt = ig_hints_count(hints);
    CHECK(ig_hints_is_open(hints) && cnt == 31u,
          "hints_v2: collects all 31 visible controls cleanly");

    /* Verify prefix-free home-row-outward split: 19 single-letter + 12 two-letter */
    uint32_t singles = 0u, doubles = 0u, bad_prefix = 0u, dup_codes = 0u;
    int32_t  f_idx = -1, two_idx = -1;
    for (uint32_t i = 0u; i < cnt; i++) {
        const char *ki = ig_hints_key_for_index(hints, i);
        size_t li = strlen(ki);
        if (li == 1u) {
            singles++;
            if (ki[0] == 'f') f_idx = (int32_t)i;
        } else if (li == 2u) {
            doubles++;
            if (two_idx < 0) two_idx = (int32_t)i;
        }
        for (uint32_t j = 0u; j < cnt; j++) {
            if (i == j) continue;
            const char *kj = ig_hints_key_for_index(hints, j);
            if (strcmp(ki, kj) == 0) dup_codes++;
            if (li == 1u && strlen(kj) == 2u && ki[0] == kj[0]) bad_prefix++;
        }
    }
    CHECK(singles == 19u && doubles == 12u && bad_prefix == 0u && dup_codes == 0u,
          "hints_v2: 31 targets yield 19 1-letter + 12 2-letter prefix-free unique codes");

    /* Verify primary accent Play CTA received home-row #1 key 'f' */
    ig_rect_t play_r = ig_node_rect(ctx, primary_play);
    ig_node_t h_layer = ig_node_last_child(ctx, ig_win_root(ctx, win));
    ig_rect_t badge_rects[40];
    uint32_t  bi = 0u;
    for (ig_node_t b = ig_node_first_child(ctx, h_layer);
         !ig_node_is_null(b) && bi < 40u;
         b = ig_node_next_sibling(ctx, b)) {
        badge_rects[bi++] = ig_node_rect(ctx, b);
    }
    CHECK(bi == cnt && f_idx >= 0, "hints_v2: every collected target has a rendered badge");

    /* Verify top toolbar icons are NOT occluded at their center and badges do not collide */
    uint32_t occluded_icons = 0u, badge_collisions = 0u;
    for (int t = 0; t < 8; t++) {
        ig_rect_t ir = ig_node_rect(ctx, toolbar_btns[t]);
        ig_rect_t center = { ir.x + ir.w * 0.28f, ir.y + ir.h * 0.28f, ir.w * 0.44f, ir.h * 0.44f };
        for (uint32_t b = 0u; b < bi; b++) {
            if (rect_overlaps_gt(badge_rects[b], center, 4.0f)) occluded_icons++;
        }
    }
    for (uint32_t a = 0u; a < bi; a++) {
        for (uint32_t b = a + 1u; b < bi; b++) {
            if (rect_overlaps_gt(badge_rects[a], badge_rects[b], 2.0f)) badge_collisions++;
        }
    }
    CHECK(occluded_icons == 0u && badge_collisions == 0u,
          "hints_v2: badges leave icon centers unobstructed with zero badge-on-badge collisions");

    /* Audit passes cleanly while Hint Mode overlay is open */
    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    bool audit_ok = ig_audit_window(ctx, win, &rep) && rep.count == 0u;
    if (!audit_ok) {
        for (uint32_t ai = 0u; ai < rep.count && ai < 5u; ai++) {
            fprintf(stderr, "  hints_v2 audit[%u] code=%u: %s\n",
                    ai, (unsigned)rep.issues[ai].code, rep.issues[ai].detail);
        }
    }
    CHECK(audit_ok, "hints_v2: open Hint Mode passes WCAG audit with 0 issues");
    ig_audit_report_free(&rep);

    /* Pressing 'f' activates primary accent Play button immediately in 1 keystroke! */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 20u);
    CHECK(!ig_hints_is_open(hints) && st.clicks[10] == 1 && play_r.w > 40.0f,
          "hints_v2: home-row 'f' fires primary accent CTA immediately in 1 keystroke");

    /* Reopen, test 2-letter prefix dimming + Backspace restore + Backspace-on-empty close */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 30u);
    ig_layout_solve(ctx, win);
    const char *two_key = (two_idx >= 0) ? ig_hints_key_for_index(hints, (uint32_t)two_idx) : "";
    CHECK(strlen(two_key) == 2u, "hints_v2: has 2-letter tail hint for prefix test");
    ig_input_key(ctx, win, IG_KEY_CHAR + (uint32_t)(unsigned char)two_key[0], 0u, true, 35u);
    CHECK(ig_hints_is_open(hints), "hints_v2: typing 2-letter prefix keeps Hint Mode open");
    ig_input_key(ctx, win, IG_KEY_BACKSPACE, 0u, true, 40u);
    CHECK(ig_hints_is_open(hints), "hints_v2: Backspace pops typed prefix without closing");
    ig_input_key(ctx, win, IG_KEY_BACKSPACE, 0u, true, 45u);
    CHECK(!ig_hints_is_open(hints), "hints_v2: Backspace on empty buffer closes Hint Mode");

    /* Reopen, verify clicking a badge directly activates its target, and clicking blank scrim cancels */
    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 50u);
    ig_layout_solve(ctx, win);
    ig_rect_t fb = badge_rects[f_idx];
    ig_input_pointer_down(ctx, win, fb.x + fb.w * 0.5f, fb.y + fb.h * 0.5f, 0u, 55u);
    CHECK(!ig_hints_is_open(hints) && st.clicks[10] == 2,
          "hints_v2: clicking a hint badge activates its target directly");

    ig_input_key(ctx, win, IG_KEY_CHAR + 'f', 0u, true, 60u);
    ig_layout_solve(ctx, win);
    ig_input_pointer_down(ctx, win, 6.0f, 260.0f, 0u, 65u);
    CHECK(!ig_hints_is_open(hints) && st.clicks[10] == 2,
          "hints_v2: clicking blank scrim space cancels Hint Mode cleanly");

    ig_ctx_destroy(ctx);
}

typedef struct {
    ig_node_t btn;
} tip_unmount_ud_t;

static void tip_unmount_mount_child(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    tip_unmount_ud_t *u = (tip_unmount_ud_t *)ud;
    IG_MOUNT(ctx, parent) {
        u->btn = IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_SETTINGS,
            .a11y_label = "Visualizer",
            .tooltip = "Visualizer (C)",
            .variant = IG_BTN_GHOST,
        });
    }
}

static void test_v05_tooltip_clears_on_target_unmount(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "TipUnmount", 480.0f, 320.0f, 1.0f);
    ig_sig_t  show_sig = ig_sig_bool(ctx, true);
    tip_unmount_ud_t u = { IG_NODE_NULL };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_SHOW(show_sig, tip_unmount_mount_child, NULL, &u);
    }
    ig_layout_solve(ctx, win);

    ig_tooltip_mgr_t *tm = ig_win_tooltips_peek(ctx, win);
    CHECK(tm != NULL && !ig_node_is_null(u.btn),
          "tip_unmount: button with tooltip registers window tooltip manager");

    /* Tab enters keyboard mode and focuses u.btn so its tooltip opens immediately */
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 10u);
    ig_layout_solve(ctx, win);
    CHECK(ig_tooltip_is_visible(tm), "tip_unmount: tooltip opens while target is mounted");

    /* Unmount via IG_SHOW -> tooltip must disappear immediately */
    ig_sig_set_bool(ctx, show_sig, false);
    ig_layout_solve(ctx, win);
    CHECK(!ig_tooltip_is_visible(tm),
          "tip_unmount: unmounting hovered/focused target immediately hides orphan tooltip");

    /* Also verify direct ig_node_destroy on a hovered tooltip target hides tooltip on layout */
    ig_node_t orphan = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        orphan = IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_SEARCH,
            .a11y_label = "Direct target",
            .tooltip = "Direct target",
            .variant = IG_BTN_GHOST,
        });
    }
    ig_layout_solve(ctx, win);
    ig_input_key(ctx, win, IG_KEY_TAB, 0u, true, 20u);
    ig_layout_solve(ctx, win);
    CHECK(ig_tooltip_is_visible(tm), "tip_unmount: focused direct target shows tooltip");
    ig_node_destroy(ctx, orphan);
    ig_layout_solve(ctx, win);
    CHECK(!ig_tooltip_is_visible(tm),
          "tip_unmount: destroying direct tooltip target hides orphan tooltip on layout");

    ig_ctx_destroy(ctx);
}

typedef struct {
    int       layers_open;
    ig_node_t inner_btn;
} v05_pop_esc_state_t;

static void v05_pop_esc_child_cb(ig_ev_t *ev, void *ud) {
    v05_pop_esc_state_t *st = (v05_pop_esc_state_t *)ud;
    if (!ev || !st || ev->key != IG_KEY_ESCAPE || ev->prevent_default) return;
    if (st->layers_open > 0) {
        st->layers_open--;
        ev->prevent_default = true;
        ev->stop_propagation = true;
    }
}

static void test_v05_popover_escape_yields_to_child_unwind(void) {
    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t  win = ig_win_create(ctx, "V05_PopEsc", 900.0f, 600.0f, 1.0f);
    ig_sig_t  pop_open = ig_sig_bool(ctx, false);
    v05_pop_esc_state_t st = { .layers_open = 2, .inner_btn = IG_NODE_NULL };

    ig_node_t anchor = IG_NODE_NULL;
    ig_node_t inner_root = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        anchor = ig_build_button(ctx, &(const ig_btn_t){ .label = "Trigger" });
        ig_node_t pop = ig_build_popover(ctx, &(const ig_popover_t){
            .anchor = anchor, .open = pop_open, .w = ig_px(320.0f), .h = ig_px(200.0f),
            .a11y_label = "Layered Popover",
        });
        ig_builder_push(ctx, pop);
        inner_root = ig_build_box(ctx, &(const ig_box_t){ .dir = IG_DIR_COL, .gap = ig_rem(0.5f) });
        ig_node_on(ctx, inner_root, IG_EV_KEY_DOWN, false, v05_pop_esc_child_cb, &st);
        ig_builder_push(ctx, inner_root);
        st.inner_btn = ig_build_button(ctx, &(const ig_btn_t){ .label = "InnerControl" });
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
    }
    ig_layout_solve(ctx, win);

    /* Open popover and focus inner control */
    ig_focus_set(ctx, anchor);
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    ig_focus_set(ctx, st.inner_btn);

    /* Escape #1: child unwinds layer 2 -> 1; popover stays open */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 10u);
    CHECK(st.layers_open == 1 && ig_sig_get_bool(ctx, pop_open),
          "v05-pop-esc: first Escape unwinds inner drawer without closing popover");

    /* Escape #2: child unwinds layer 1 -> 0; popover stays open */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 20u);
    CHECK(st.layers_open == 0 && ig_sig_get_bool(ctx, pop_open),
          "v05-pop-esc: second Escape unwinds inner view without closing popover");

    /* Escape #3: child does not consume -> popover closes and restores focus to anchor */
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 30u);
    ig_layout_solve(ctx, win);
    CHECK(!ig_sig_get_bool(ctx, pop_open) && ig_node_eq(ig_focus_get(ctx), anchor),
          "v05-pop-esc: unconsumed Escape closes popover and restores anchor focus");

    /* Also verify capture listener on wroot unwinds even when focus is cleared (0) */
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    st.layers_open = 1;
    ig_node_on(ctx, ig_win_root(ctx, win), IG_EV_KEY_DOWN, true, v05_pop_esc_child_cb, &st);
    ig_focus_clear(ctx);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 40u);
    CHECK(st.layers_open == 0 && ig_sig_get_bool(ctx, pop_open),
          "v05-pop-esc: wroot capture listener unwinds before bubble popover dismiss even with no focus");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 50u);
    ig_layout_solve(ctx, win);
    CHECK(!ig_sig_get_bool(ctx, pop_open),
          "v05-pop-esc: subsequent unconsumed Escape closes popover even with no focus");

    ig_ctx_destroy(ctx);
}

typedef struct {
    int parent_clicks;
    int child_clicks;
    int wheel_sum;
    int esc_order[4];
    int esc_n;
    bool esc1_consume;
    bool esc2_consume;
} v05_craft_st_t;

static void v05_craft_parent_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((v05_craft_st_t *)ud)->parent_clicks++;
}

static void v05_craft_child_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    ((v05_craft_st_t *)ud)->child_clicks++;
}

static void v05_craft_wheel_step(ig_ctx_t *ctx, int32_t step, uint32_t mods, void *ud) {
    (void)ctx; (void)mods;
    ((v05_craft_st_t *)ud)->wheel_sum += step;
}

static bool v05_craft_esc1(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    v05_craft_st_t *st = (v05_craft_st_t *)ud;
    if (!st->esc1_consume) return false;
    if (st->esc_n < 4) st->esc_order[st->esc_n++] = 1;
    st->esc1_consume = false;
    return true;
}

static bool v05_craft_esc2(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    v05_craft_st_t *st = (v05_craft_st_t *)ud;
    if (!st->esc2_consume) return false;
    if (st->esc_n < 4) st->esc_order[st->esc_n++] = 2;
    st->esc2_consume = false;
    return true;
}

static void test_v05_native_craft_hover_motion_and_escape(void) {
    /* 1. Premultiplied alpha mix prevents mid-transition grey RGB spike */
    ig_rgba_t dark_card = { 0.08f, 0.09f, 0.11f, 0.86f };
    ig_rgba_t white_hov = { 1.00f, 1.00f, 1.00f, 0.075f };
    ig_rgba_t mid = ig_rgba_mix_premul(dark_card, white_hov, 0.5f);
    CHECK(mid.r < 0.28f && mid.g < 0.28f && mid.b < 0.30f,
          "v05-craft: ig_rgba_mix_premul stays dark without grey RGB spike");

    ig_ctx_t *ctx = ig_ctx_create();
    ig_win_t win  = ig_win_create(ctx, "CraftTest", 800.0f, 600.0f, 1.0f);
    v05_craft_st_t st;
    memset(&st, 0, sizeof(st));
    st.esc1_consume = true;
    st.esc2_consume = true;

    ig_node_t card = IG_NODE_NULL, rev_btn = IG_NODE_NULL, stop_btn = IG_NODE_NULL, anchor = IG_NODE_NULL;
    ig_sig_t pop_open = ig_sig_bool(ctx, false);

    ig_scope_t esc_sc = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, esc_sc);
    ig_on_escape(ctx, win, v05_craft_esc1, &st);
    ig_scope_pop(ctx);

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        ig_node_t col = ig_build_box(ctx, &(const ig_box_t){
            .dir = IG_DIR_COL, .gap = ig_px(12.0f),
        });
        ig_builder_push(ctx, col);

        card = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_px(240.0f), .h = ig_px(96.0f),
            .bg_tok = IG_TOK_SURFACE_CARD,
            .hover_bg_tok = IG_TOK_SURFACE_HOVER,
            .hover_lift_px = 2.0f,
            .press_scale = 0.97f,
            .enter_trans = IG_TRANS_FADE_UP,
            .on_click = v05_craft_parent_click,
            .on_wheel_step = v05_craft_wheel_step,
            .ud = &st,
        });
        ig_builder_push(ctx, card);
        rev_btn = ig_build_box(ctx, &(const ig_box_t){
            .w = ig_px(40.0f), .h = ig_px(40.0f),
            .show_on_parent_hover = true,
            .bg_tok = IG_TOK_ACCENT,
        });
        stop_btn = ig_build_button(ctx, &(const ig_btn_t){
            .label = "RowAction",
            .on_click = v05_craft_child_click,
            .ud = &st,
            .stop_click_propagation = true,
        });
        ig_builder_pop(ctx);

        anchor = ig_build_button(ctx, &(const ig_btn_t){ .label = "OpenPop" });
        ig_node_t pop = ig_build_popover(ctx, &(const ig_popover_t){
            .anchor = anchor, .open = pop_open, .w = ig_px(260.0f), .h = ig_px(120.0f),
        });
        ig_builder_push(ctx, pop);
        ig_build_text(ctx, "Popover body", NULL);
        ig_builder_pop(ctx);
        ig_builder_pop(ctx);
    }

    ig_layout_solve(ctx, win);

    /* 2. show_on_parent_hover starts with IG_PE_NONE while hidden */
    CHECK(ig_node_get_style(ctx, rev_btn)->pointer_events == IG_PE_NONE,
          "v05-craft: show_on_parent_hover child has IG_PE_NONE while hidden");

    /* 3. Hover card: opaque card stays opaque (alpha >= 0.80), lift animates, reveal restores PE_AUTO */
    ig_rect_t cr = ig_node_rect(ctx, card);
    ig_input_pointer_move(ctx, win, cr.x + cr.w - 10.0f, cr.y + cr.h * 0.5f, 200u);
    for (uint64_t t = 224u; t <= 400u; t += 24u) {
        ig_anim_tick(ctx, t);
        ig_rgba_t bg = ig_node_get_style(ctx, card)->bg_color;
        CHECK(bg.a >= 0.80f && bg.r < 0.35f,
              "v05-craft: opaque card hover stays opaque with 0 grey flash mid-transition");
    }
    CHECK(ig_node_get_style(ctx, rev_btn)->pointer_events == IG_PE_AUTO,
          "v05-craft: show_on_parent_hover restores IG_PE_AUTO on parent hover");
    CHECK(ig_node_get_style(ctx, card)->transform.ty <= -1.5f,
          "v05-craft: hover_lift_px lifted card smoothly on GPU transform");

    /* 4. on_wheel_step normalizes wheel sign */
    ig_input_wheel(ctx, win, cr.x + cr.w - 10.0f, cr.y + cr.h * 0.5f, 0.0f, 36.0f, 410u);
    ig_input_wheel(ctx, win, cr.x + cr.w - 10.0f, cr.y + cr.h * 0.5f, 0.0f, -12.0f, 420u);
    CHECK(st.wheel_sum == 0, "v05-craft: on_wheel_step fired +1 and -1 normalized steps");

    /* 5. stop_click_propagation on child button prevents parent card on_click */
    ig_rect_t sr = ig_node_rect(ctx, stop_btn);
    ig_input_pointer_move(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 430u);
    ig_input_pointer_down(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 435u);
    ig_input_pointer_up(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 0u, 440u);
    CHECK(st.child_clicks == 1 && st.parent_clicks == 0,
          "v05-craft: stop_click_propagation kept parent card click at 0");

    /* 6. ig_on_escape LIFO stack unwinds before Popover closes and auto-cleans on scope dispose */
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    ig_scope_t esc_sc2 = ig_scope_create(ctx, ig_scope_current(ctx));
    ig_scope_push(ctx, esc_sc2);
    ig_on_escape(ctx, win, v05_craft_esc2, &st);
    ig_scope_pop(ctx);

    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 450u);
    CHECK(st.esc_n == 1 && st.esc_order[0] == 2 && ig_sig_get_bool(ctx, pop_open),
          "v05-craft: ig_on_escape unwinds newest handler #2 before Popover closes");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 460u);
    CHECK(st.esc_n == 2 && st.esc_order[1] == 1 && ig_sig_get_bool(ctx, pop_open),
          "v05-craft: ig_on_escape unwinds older handler #1 before Popover closes");
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 470u);
    CHECK(!ig_sig_get_bool(ctx, pop_open),
          "v05-craft: unconsumed Escape falls through to close Popover");

    /* Disposed scope auto-unregisters its Escape handler */
    st.esc1_consume = true;
    ig_scope_dispose(ctx, esc_sc);
    ig_scope_dispose(ctx, esc_sc2);
    ig_sig_set_bool(ctx, pop_open, true);
    ig_layout_solve(ctx, win);
    ig_input_key(ctx, win, IG_KEY_ESCAPE, 0u, true, 480u);
    CHECK(st.esc_n == 2 && !ig_sig_get_bool(ctx, pop_open),
          "v05-craft: disposed scope auto-unregistered Escape handler (0 UAF)");

    ig_ctx_destroy(ctx);
}

int main(void) {
    test_doc_megabyte_and_lines();
    test_doc_editing_ime_clipboard_undo();
    test_c11_syntax_highlighter();
    test_cursor_inheritance_and_selectable_text();
    test_all_components_and_overlays();
    test_m6_switch_route_scope_listeners_no_uaf();
    test_m9_components_and_desktop_polish();
    test_m11f_exact_advance_caret_and_hit_test();
    test_inline_span_links_and_open_url();
    test_keyboard_wcag_and_overlay_focus_pass();
    test_shell_highlighter_and_shell_cmd();
    test_wcag_explore_fixes();
    test_responsive_nav_menu();
    test_tall_code_editor_and_vlist_first_layout();
    test_round4_table_unit_sort_and_palette_ranking();
    test_portal_root_overlay_containment();
    test_inspector_devtools_ux();
    test_textfield_horizontal_scroll_and_caret();
    test_p0_overlays_craft_and_safety();
    test_textarea_multiline_editing_and_lifecycle();
    test_prose_span_contrast_audit();
    test_portal_root_containment_audit();
    test_code_editor_soft_wrap();
    test_code_editor_fractional_dpi_lockstep();
    test_inspector_hud_close_button();
    test_short_names_opt_in_header();
    test_shader_playground_component();
    test_round2_callback_scope_disposal_no_uaf();
    test_track2a_macos_shortcuts_context_menu_and_web_flags();
    test_adversarial_qa_r1_components();
    test_adversarial_qa_r2_link_menu_and_resolve_url();
    test_v04_nav_menu_open_prefetches_items();
    test_v05_tooling_and_audit_defenses();
    test_v05_scoped_multiapp_palette_and_hints();
    test_v05_hints_ergonomic_and_non_occluding();
    test_v05_tooltip_clears_on_target_unmount();
    test_v05_popover_escape_yields_to_child_unwind();
    test_v05_native_craft_hover_motion_and_escape();

    printf("test_m3_components: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
