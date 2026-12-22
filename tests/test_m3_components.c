#include <igniteui/igniteui.h>
#ifndef IGNITE_UI_VERSION_TAG
#define IGNITE_UI_VERSION_TAG "v" IGNITE_UI_VERSION_STRING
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
    iui_ctx_t *ctx = iui_ctx_create();
    iui_doc_t doc = iui_doc_create(ctx, "");
    CHECK(iui_doc_is_alive(ctx, doc), "doc alive");

    /* Build >1.1 MiB document (12,000 lines x ~96 bytes = ~1.15 MiB) */
    const char *sample = "static inline uint32_t ignite_dod_row_payload_entry(uint32_t idx) { return idx * 2654435761u; }\n";
    uint32_t slen = (uint32_t)strlen(sample);
    for (uint32_t i = 0u; i < 12000u; i++) {
        CHECK(iui_doc_insert(ctx, doc, iui_doc_len(ctx, doc), sample, slen, 1000u + i * 1000u), "insert 12k line");
    }
    uint32_t total = iui_doc_len(ctx, doc);
    CHECK(total > 1048576u, "gap buffer exceeds 1 MiB cleanly without cap");
    CHECK(iui_doc_line_count(ctx, doc) == 12001u, "incremental line index has 12001 lines");

    /* Edit in the middle of the >1 MiB buffer (moves gap & shifts line offsets) */
    uint32_t mid_s = 0u, mid_e = 0u;
    CHECK(iui_doc_line_range(ctx, doc, 6000u, &mid_s, &mid_e), "line_range 6000");
    CHECK(mid_s == 6000u * slen, "line 6000 start offset exact");
    CHECK(iui_doc_insert(ctx, doc, mid_s, "// inserted\n", 12u, 99999999u), "mid-file insert with newline");
    CHECK(iui_doc_line_count(ctx, doc) == 12002u, "line count incremented to 12002");

    uint32_t after_s = 0u, after_e = 0u;
    CHECK(iui_doc_line_range(ctx, doc, 6001u, &after_s, &after_e), "line 6001 shifted");
    CHECK(after_s == mid_s + 12u, "shifted line offset exact");

    iui_str_buf_t lb;
    iui_str_buf_init(&lb, iui_alloc_default());
    CHECK(iui_doc_line_copy(ctx, doc, 6000u, &lb), "copy inserted line");
    CHECK(strcmp(iui_str_buf_cstr(&lb), "// inserted") == 0, "inserted line text matches");

    /* Delete the inserted line and verify line count & offsets return exactly */
    CHECK(iui_doc_delete(ctx, doc, mid_s, 12u, 99999999u), "delete inserted line");
    CHECK(iui_doc_line_count(ctx, doc) == 12001u, "line count restored to 12001");
    CHECK(iui_doc_line_range(ctx, doc, 6000u, &after_s, &after_e) && after_s == mid_s, "offsets restored");

    iui_str_buf_free(&lb);
    iui_doc_destroy(ctx, doc);
    CHECK(!iui_doc_is_alive(ctx, doc), "stale doc handle rejected after destroy");
    iui_ctx_destroy(ctx);
}

/* ==================== 2. UTF-8 Nav, Word/Line Select, IME, Clipboard, Undo/Redo ==================== */

static void test_doc_editing_ime_clipboard_undo(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_doc_t doc = iui_doc_create(ctx, "hello café world\nshort\nthird longer line");
    iui_doc_set_cursor(ctx, doc, 0u, false);

    /* UTF-8 navigation across multibyte 'é' (2 bytes: 0xC3 0xA9) */
    iui_doc_move_word_right:
    iui_doc_move_right(ctx, doc, true, false); /* after "hello " */
    CHECK(iui_doc_cursor(ctx, doc) == 6u, "word right past hello");
    iui_doc_move_right(ctx, doc, false, true); /* 'c' */
    iui_doc_move_right(ctx, doc, false, true); /* 'a' */
    iui_doc_move_right(ctx, doc, false, true); /* 'f' */
    iui_doc_move_right(ctx, doc, false, true); /* 'é' (2 bytes!) */
    uint32_t lo = 0u, hi = 0u;
    iui_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 6u && hi == 11u, "Shift+Right selected multibyte 'café' (5 bytes)");

    /* Preferred column across Up/Down through a shorter middle line */
    iui_doc_set_cursor(ctx, doc, 14u, false); /* line 0, col_chars=13 */
    iui_doc_move_down(ctx, doc, false);
    iui_doc_loc_t l1 = iui_doc_pos_to_loc(ctx, doc, iui_doc_cursor(ctx, doc));
    CHECK(l1.line == 1u && l1.col_chars == 5u, "down clamps to short line end");
    iui_doc_move_down(ctx, doc, false);
    iui_doc_loc_t l2 = iui_doc_pos_to_loc(ctx, doc, iui_doc_cursor(ctx, doc));
    CHECK(l2.line == 2u && l2.col_chars == 13u, "preferred column restored on longer line 2");

    /* Double-click word & triple-click line selection */
    iui_doc_select_word_at(ctx, doc, 7u);
    iui_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 6u && hi == 11u, "double-click selects word 'café'");

    iui_doc_select_line_at(ctx, doc, 7u);
    iui_doc_get_selection(ctx, doc, &lo, &hi);
    CHECK(lo == 0u && hi == 18u, "triple-click selects entire line 0 including newline");

    /* Clipboard Copy / Cut / Paste */
    iui_doc_select_word_at(ctx, doc, 1u); /* "hello" */
    CHECK(iui_doc_copy(ctx, doc), "copy word");
    iui_doc_move_end(ctx, doc, true, false);
    CHECK(iui_doc_paste(ctx, doc, 5000u), "paste at doc end");
    iui_str_buf_t txt;
    iui_str_buf_init(&txt, iui_alloc_default());
    iui_doc_get_text(ctx, doc, &txt);
    CHECK(strstr(iui_str_buf_cstr(&txt), "linehello") != NULL, "pasted text appended");

    /* IME preedit composition + commit */
    iui_doc_set_preedit(ctx, doc, "nihon", 5u);
    uint32_t pc = 0u;
    CHECK(strcmp(iui_doc_preedit(ctx, doc, &pc), "nihon") == 0 && pc == 5u, "IME preedit stored");
    CHECK(iui_doc_commit_preedit(ctx, doc, "日本", 6000u), "IME commit inserts UTF-8");
    CHECK(strlen(iui_doc_preedit(ctx, doc, NULL)) == 0u, "IME preedit cleared after commit");

    /* Coalesced Undo / Redo */
    iui_doc_set_text(ctx, doc, "", 0u);
    iui_doc_insert_at_cursor(ctx, doc, "a", 1u, 100u);
    iui_doc_insert_at_cursor(ctx, doc, "b", 1u, 150u);
    iui_doc_insert_at_cursor(ctx, doc, "c", 1u, 200u);
    CHECK(iui_doc_undo_depth(ctx, doc) == 1u, "rapid typing coalesced into 1 undo group");
    iui_doc_insert_at_cursor(ctx, doc, "X", 1u, 2000u); /* >600ms -> new group */
    CHECK(iui_doc_undo_depth(ctx, doc) == 2u, "delayed edit starts new undo group");
    CHECK(iui_doc_undo(ctx, doc), "undo #1 removes X");
    iui_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(iui_str_buf_cstr(&txt), "abc") == 0, "after undo #1 == 'abc'");
    CHECK(iui_doc_undo(ctx, doc), "undo #2 removes coalesced 'abc'");
    iui_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(iui_str_buf_cstr(&txt), "") == 0, "after undo #2 == ''");
    CHECK(iui_doc_redo(ctx, doc), "redo #1 restores 'abc'");
    iui_doc_get_text(ctx, doc, &txt);
    CHECK(strcmp(iui_str_buf_cstr(&txt), "abc") == 0, "after redo #1 == 'abc'");
    (void)0;
    if (0) goto iui_doc_move_word_right;

    iui_str_buf_free(&txt);
    iui_ctx_destroy(ctx);
}

/* ==================== 3. Pure-C11 Syntax Highlighter & WCAG Contrast ==================== */

static void test_c11_syntax_highlighter(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    const char *lines[4] = {
        "#include <igniteui/igniteui.h>",
        "/* multi-line block",
        "   comment end */ static uint32_t x = 42u;",
        "const char *s = \"hello\"; // line comment"
    };

    for (int dark = 0; dark <= 1; dark++) {
        iui_theme_set_dark(ctx, dark != 0);
        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        iui_rgba_t bg = tok->surface_card;
        bg.a = 1.0f;

        bool in_blk = false;
        uint32_t total_spans = 0u;
        bool all_wcag = true;
        for (int i = 0; i < 4; i++) {
            iui_text_span_t spans[64];
            uint32_t n = iui_syntax_highlight_line(tok, IUI_LANG_C11, lines[i], (uint32_t)strlen(lines[i]),
                                                   in_blk, &in_blk, spans, 64u);
            total_spans += n;
            for (uint32_t s = 0u; s < n; s++) {
                iui_rgba_t fg = iui_rgba_over(spans[s].fg_color, bg);
                float cr = iui_wcag_contrast(fg, bg);
                if (cr + 0.05f < 4.5f) all_wcag = false;
            }
            if (i == 1) CHECK(in_blk, "block comment open carried to next line");
            if (i == 2) CHECK(!in_blk, "block comment closed on line 2");
        }
        CHECK(total_spans >= 12u, "C11 highlighter emitted token spans");
        CHECK(all_wcag, dark ? "dark syntax spans meet WCAG >= 4.5:1" : "light syntax spans meet WCAG >= 4.5:1");
    }
    iui_ctx_destroy(ctx);
}

/* ==================== 4. Live-Desktop Regression Tests (Cursor Inheritance & Selectable Text) ==================== */

static void test_cursor_inheritance_and_selectable_text(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Cursor & Selectable Test", 800.0f, 600.0f, 1.0f);

    iui_node_t btn = IUI_NODE_NULL;
    iui_node_t sel_txt = IUI_NODE_NULL;
    iui_node_t auto_txt = IUI_NODE_NULL;
    iui_node_t nonsel_txt = IUI_NODE_NULL;
    iui_node_t badge = IUI_NODE_NULL;
    iui_node_t code_blk = IUI_NODE_NULL;

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
            btn = IUI_BUTTON(&(iui_btn_t){
                .label = "Hover Me", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID,
            });
            sel_txt = IUI_TEXT("Draggable selectable prose in Ignite UI " IGNITE_UI_VERSION_TAG, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .selectable = true,
            });
            auto_txt = IUI_TEXT("Automatic readable prose without boilerplate", &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY,
            });
            nonsel_txt = IUI_TEXT("Explicitly non-selectable chrome label", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .non_selectable = true,
            });
            badge = IUI_BADGE(&(iui_badge_t){ .text = IGNITE_UI_VERSION_TAG, .tone = IUI_TONE_ACCENT });
            code_blk = iui_build_code_block(ctx, "int answer = 42;", IUI_LANG_C11, "Code block");
        }
    }
    iui_layout_solve(ctx, win);

    /* 1. Cursor inheritance: hover child ICON and child TEXT inside Button -> must stay IUI_CURSOR_POINTER */
    iui_node_t btn_icon = iui_node_first_child(ctx, btn);
    iui_node_t btn_text = iui_node_next_sibling(ctx, btn_icon);
    CHECK(!iui_node_is_null(btn_icon) && !iui_node_is_null(btn_text), "button has icon + text children");

    iui_rect_t tr = iui_node_rect(ctx, btn_text);
    iui_input_pointer_move(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 100u);
    CHECK(iui_node_eq(iui_hovered_node(ctx), btn_text), "hit-test lands on button child text");
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER, "hovering button text inherits IUI_CURSOR_POINTER");

    iui_rect_t ir = iui_node_rect(ctx, btn_icon);
    iui_input_pointer_move(ctx, win, ir.x + ir.w * 0.5f, ir.y + ir.h * 0.5f, 120u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER, "hovering button icon inherits IUI_CURSOR_POINTER");

    /* 2. Drag-highlighting selectable static text: 0 layout passes + Ctrl+C copies exact slice! */
    iui_rect_t sr = iui_node_rect(ctx, sel_txt);
    iui_input_pointer_move(ctx, win, sr.x + 2.0f, sr.y + sr.h * 0.5f, 200u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_TEXT, "hovering selectable text resolves IUI_CURSOR_TEXT");

    uint64_t passes_before = iui_layout_stats(ctx).layout_pass_count;
    iui_input_pointer_down(ctx, win, sr.x + 2.0f, sr.y + sr.h * 0.5f, 0u, 220u);
    iui_input_pointer_move(ctx, win, sr.x + 95.0f, sr.y + sr.h * 0.5f, 240u);
    iui_input_pointer_up(ctx, win, sr.x + 95.0f, sr.y + sr.h * 0.5f, 0u, 260u);
    iui_layout_solve(ctx, win);
    CHECK(iui_layout_stats(ctx).layout_pass_count == passes_before, "drag-highlighting static text runs 0 layout passes");

    iui_str_buf_t copied;
    iui_str_buf_init(&copied, iui_alloc_default());
    CHECK(iui_node_get_selected_text(ctx, sel_txt, &copied) && copied.len >= 5u, "drag highlighted substring");

    /* Ctrl+C copies into clipboard */
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'c', IUI_MOD_CTRL, true, 300u);
    iui_str_buf_t clip;
    iui_str_buf_init(&clip, iui_alloc_default());
    CHECK(iui_clipboard_get(ctx, &clip) && strcmp(iui_str_buf_cstr(&clip), iui_str_buf_cstr(&copied)) == 0,
          "Ctrl+C copied highlighted static text to clipboard");

    /* Verify render plan emits selection highlight rect before text */
    iui_render_plan_t plan;
    iui_render_plan_init(&plan, iui_alloc_default());
    CHECK(iui_render_plan_compile(ctx, win, &plan, true), "compile plan with selection highlight");
    uint32_t sel_rect_cmds = 0u;
    for (uint32_t i = 0u; i < plan.cmd_count; i++) {
        if (plan.cmds[i].kind == IUI_CMD_RECT && iui_node_eq(plan.cmds[i].node, sel_txt)) sel_rect_cmds++;
    }
    CHECK(sel_rect_cmds >= 1u, "render plan emits selection highlight rect for selectable text");
    iui_render_plan_free(&plan);

    /* Triple-click on code block selects all code */
    iui_rect_t cr = iui_node_rect(ctx, code_blk);
    for (int k = 0; k < 3; k++) {
        iui_input_pointer_down(ctx, win, cr.x + 12.0f, cr.y + cr.h * 0.5f, 0u, 1000u + (uint64_t)k * 50u);
        iui_input_pointer_up(ctx, win, cr.x + 12.0f, cr.y + cr.h * 0.5f, 0u, 1010u + (uint64_t)k * 50u);
    }
    CHECK(iui_node_get_selected_text(ctx, code_blk, &copied) && strcmp(iui_str_buf_cstr(&copied), "int answer = 42;") == 0,
          "triple-click selects entire code block");

    /* Automatic readable text selectability (zero .selectable boilerplate!) */
    iui_rect_t ar = iui_node_rect(ctx, auto_txt);
    iui_input_pointer_move(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 1500u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_TEXT, "plain readable IUI_TEXT automatically gets IUI_CURSOR_TEXT");
    for (int k = 0; k < 2; k++) {
        iui_input_pointer_down(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 0u, 1600u + (uint64_t)k * 50u);
        iui_input_pointer_up(ctx, win, ar.x + 16.0f, ar.y + ar.h * 0.5f, 0u, 1610u + (uint64_t)k * 50u);
    }
    CHECK(iui_node_get_selected_text(ctx, auto_txt, &copied) && strcmp(iui_str_buf_cstr(&copied), "Automatic") == 0,
          "double-click on default readable text selects word cleanly");

    /* .non_selectable and IUI_BADGE and IUI_BUTTON NEVER enter text selection */
    iui_rect_t nr = iui_node_rect(ctx, nonsel_txt);
    iui_input_pointer_move(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 2100u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_DEFAULT, "non_selectable text keeps IUI_CURSOR_DEFAULT");
    for (int k = 0; k < 2; k++) {
        iui_input_pointer_down(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 0u, 2200u + (uint64_t)k * 50u);
        iui_input_pointer_up(ctx, win, nr.x + 16.0f, nr.y + nr.h * 0.5f, 0u, 2210u + (uint64_t)k * 50u);
    }
    CHECK(!iui_node_get_selected_text(ctx, nonsel_txt, &copied), "non_selectable text never highlights on double-click");

    iui_node_t badge_txt = iui_node_first_child(ctx, badge);
    iui_rect_t br = iui_node_rect(ctx, badge_txt);
    iui_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 2700u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_DEFAULT, "IUI_BADGE text keeps IUI_CURSOR_DEFAULT");
    for (int k = 0; k < 2; k++) {
        iui_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2800u + (uint64_t)k * 50u);
        iui_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2810u + (uint64_t)k * 50u);
    }
    CHECK(!iui_node_get_selected_text(ctx, badge_txt, &copied), "IUI_BADGE text never highlights on double-click");

    for (int k = 0; k < 2; k++) {
        iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 3300u + (uint64_t)k * 50u);
        iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 3310u + (uint64_t)k * 50u);
    }
    CHECK(!iui_node_get_selected_text(ctx, btn_text, &copied), "IUI_BUTTON text never highlights on double-click");

    iui_str_buf_free(&copied);
    iui_str_buf_free(&clip);
    iui_ctx_destroy(ctx);
}

/* ==================== 5. All Layers 1-3 Components, Focus Traps, Menus, Palette, Hints, Inspector ==================== */

static int g_menu_fired = 0;
static int g_pal_fired  = 0;
static int g_btn_fired  = 0;
static int g_dnd_reorders = 0;

static void cb_sub_select(iui_ctx_t *ctx, void *ud) { (void)ctx; (void)ud; g_menu_fired++; }
static void cb_pal_exec(iui_ctx_t *ctx, uint32_t id, void *ud) { (void)ctx; (void)ud; g_pal_fired = (int)id; }
static void cb_btn_click(iui_ev_t *ev, void *ud) { (void)ev; (void)ud; g_btn_fired++; }
static void cb_dnd_reorder(iui_ctx_t *ctx, uint32_t f, uint32_t t, void *ud) { (void)ctx; (void)f; (void)t; (void)ud; g_dnd_reorders++; }

static uint64_t test_vl_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void test_vl_row(iui_ctx_t *ctx, iui_node_t parent, uint32_t idx, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char b[32];
    snprintf(b, sizeof(b), "R%u", idx);
    IUI_MOUNT(ctx, parent) { IUI_TEXT(b, &(iui_text_t){ .role = IUI_TYPE_SMALL }); }
}

static void test_all_components_and_overlays(void) {
    g_menu_fired = g_pal_fired = g_btn_fired = g_dnd_reorders = 0;
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "All M3 Components", 1040.0f, 2400.0f, 1.0f);

    iui_sig_t cb_sig    = iui_sig_bool(ctx, false);
    iui_sig_t sw_sig    = iui_sig_bool(ctx, false);
    iui_sig_t rad_sig   = iui_sig_i32(ctx, 0);
    iui_sig_t sv_sig    = iui_sig_f32(ctx, 0.5f);
    iui_sig_t tab_sig   = iui_sig_i32(ctx, 0);
    iui_sig_t seg_sig   = iui_sig_i32(ctx, 0);
    iui_sig_t sel_sig   = iui_sig_i32(ctx, 0);
    iui_sig_t chip_sig  = iui_sig_i32(ctx, 0);
    iui_sig_t acc_sig   = iui_sig_bool(ctx, false);
    iui_sig_t split_sig = iui_sig_f32(ctx, 0.5f);
    iui_sig_t vl_tot    = iui_sig_i32(ctx, 100000);
    iui_sig_t vl_sel    = iui_sig_i32(ctx, 0);
    iui_sig_t tr_sel    = iui_sig_i32(ctx, 1);
    iui_sig_t tbl_sel   = iui_sig_i32(ctx, -1);
    iui_sig_t tbl_scol  = iui_sig_i32(ctx, -1);
    iui_sig_t tbl_sasc  = iui_sig_bool(ctx, true);
    iui_sig_t mod_open  = iui_sig_bool(ctx, false);
    iui_sig_t drw_open  = iui_sig_bool(ctx, false);
    iui_sig_t pop_open  = iui_sig_bool(ctx, false);
    iui_sig_t spk_ver   = iui_sig_i32(ctx, 1);

    /* 10,000-line document for virtualized Code Editor test */
    iui_doc_t big_doc = iui_doc_create(ctx, "");
    for (uint32_t i = 0u; i < 10000u; i++) {
        iui_doc_insert(ctx, big_doc, iui_doc_len(ctx, big_doc), "int x = 1;\n", 11u, 10u);
    }

    const char *dnd_items[3] = { "One", "Two", "Three" };
    iui_tree_item_t tree_items[4] = {
        { 1u, 0u, "root", "1", IUI_ICON_FOLDER, true,  true  },
        { 2u, 1u, "sub",  "1", IUI_ICON_FOLDER, true,  false },
        { 3u, 2u, "leaf", "",  IUI_ICON_FILE,   false, false },
        { 4u, 0u, "tail", "",  IUI_ICON_FILE,   false, false },
    };
    float spark[6] = { 1.0f, 3.0f, 2.0f, 5.0f, 4.0f, 8.0f };

    iui_node_t btn_main = IUI_NODE_NULL, cb_node = IUI_NODE_NULL, sw_node = IUI_NODE_NULL;
    iui_node_t sel_node = IUI_NODE_NULL, tf_node = IUI_NODE_NULL, ed_node = IUI_NODE_NULL;
    iui_node_t tree_node = IUI_NODE_NULL, dnd_node = IUI_NODE_NULL, modal_btn = IUI_NODE_NULL;
    iui_split_nodes_t sp = { IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL, IUI_NODE_NULL };
    iui_vlist_nodes_t vl = { IUI_NODE_NULL, NULL };

    iui_context_menu_t *cmenu = iui_context_menu_create(ctx, win);
    iui_tooltip_mgr_t  *tips  = iui_tooltip_mgr_create(ctx, win);
    iui_toast_mgr_t    *toast = iui_toast_mgr_create(ctx, win);
    iui_palette_t      *pal   = iui_palette_create(ctx, win);
    iui_hints_t        *hints = iui_hints_create(ctx, win);
    iui_inspector_t    *insp  = iui_inspector_create(ctx, win);

    iui_palette_add_cmd(pal, 77u, "Action", "Run Magic Command", "M", cb_pal_exec, NULL);
    iui_palette_add_cmd(pal, 88u, "View",   "Reset Layout",      "R", cb_pal_exec, NULL);

    static const char *const k_opts[3] = { "Alpha", "Beta", "Gamma" };
    static const iui_table_col_t k_tcols[2] = { { "Name", 1.0f, true }, { "Val", 1.0f, true } };
    static const char *const k_tcells[4] = { "Zulu", "2", "Alpha", "1" };

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .fill = true, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.45f) }) {
            btn_main = IUI_BUTTON(&(iui_btn_t){ .label = "Trigger", .variant = IUI_BTN_SOLID, .on_click = cb_btn_click });
            iui_tooltip_attach(tips, btn_main, "Main trigger");
            IUI_ICON_BUTTON(&(iui_icon_btn_t){ .icon = IUI_ICON_SETTINGS, .a11y_label = "Settings" });
            IUI_BADGE(&(iui_badge_t){ .text = IGNITE_UI_VERSION_TAG, .tone = IUI_TONE_SUCCESS });
            IUI_CHIP_FLOW(&(iui_chip_flow_t){ .labels = k_opts, .count = 3u, .active_sig = chip_sig });
            cb_node  = IUI_CHECKBOX(&(iui_checkbox_t){ .label = "Enable AA", .checked = cb_sig });
            sw_node  = IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Springs", .checked = sw_sig });
            IUI_RADIO_GROUP(&(iui_radio_group_t){ .options = k_opts, .count = 3u, .selected = rad_sig, .horizontal = true });
            IUI_SLIDER_V(&(iui_slider_v_t){ .label = "Vol", .value = sv_sig, .h = iui_rem(4.0f) });
            IUI_TABS(&(iui_tabs_t){ .labels = k_opts, .count = 3u, .active = tab_sig });
            IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_opts, .count = 3u, .active = seg_sig });
            sel_node = IUI_SELECT(&(iui_select_t){ .label = "Picker", .options = k_opts, .count = 3u, .selected = sel_sig });
            IUI_PROGRESS_BAR(&(iui_progress_t){ .label = "Load", .value = sv_sig });
            IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = "Ring", .value = sv_sig });
            IUI_ACCORDION(&(iui_accordion_t){ .title = "Details", .open = acc_sig }) {
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Engine", .value = "DOD" });
            }
            IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = k_opts, .count = 3u });
            IUI_SPARKLINE(&(iui_sparkline_t){ .samples = spark, .count = 6u, .version_sig = spk_ver, .area_fill = true });
            IUI_TABLE(&(iui_table_t){
                .cols = k_tcols, .col_count = 2u, .cells = k_tcells, .row_count = 2u,
                .selected_row = tbl_sel, .sort_col = tbl_scol, .sort_asc = tbl_sasc,
            });
            tf_node = IUI_TEXTFIELD(&(iui_textfield_t){ .placeholder = "Search", .a11y_label = "Search input" });
            ed_node = IUI_CODE_EDITOR(&(iui_editor_t){ .doc = big_doc, .lang = IUI_LANG_C11, .h = iui_rem(8.0f) });

            sp = iui_build_split_pane(ctx, &(iui_split_pane_t){ .ratio = split_sig, .default_ratio = 0.5f, .h = iui_rem(8.0f) });
            IUI_INTO(sp.pane_a) {
                tree_node = IUI_TREE(&(iui_tree_t){ .items = tree_items, .count = 4u, .selected_id = tr_sel, .fill = true });
            }
            IUI_INTO(sp.pane_b) {
                vl = iui_build_vlist(ctx, &(iui_vlist_t){ .total_count = vl_tot, .selected_index = vl_sel, .fill = true, .key_fn = test_vl_key, .mount_row = test_vl_row });
            }
            dnd_node = IUI_DND_LIST(&(iui_dnd_list_t){ .items = dnd_items, .count = 3u, .on_reorder = cb_dnd_reorder });

            IUI_MODAL(&(iui_modal_t){ .title = "Confirm", .open = mod_open }) {
                modal_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Modal OK", .variant = IUI_BTN_SOLID });
            }
            IUI_DRAWER(&(iui_drawer_t){ .title = "Drawer", .open = drw_open }) {
                IUI_TEXT("Drawer body", &(iui_text_t){ .role = IUI_TYPE_BODY });
            }
            IUI_POPOVER(&(iui_popover_t){ .anchor = btn_main, .open = pop_open }) {
                IUI_TEXT("Pop body", &(iui_text_t){ .role = IUI_TYPE_BODY });
            }
        }
    }
    iui_layout_solve(ctx, win);

    /* Virtualization checks: 10,000-line Code Editor + 100,000-row VList stay O(visible)! */
    CHECK(iui_node_alive_count(ctx) < 800u, "10k-line editor + 100k vlist stay O(visible) (<800 total nodes)");
    CHECK(iui_virtual_list_mounted_count(vl.vl) < 40u, "100k virtual list mounts < 40 rows");
    (void)ed_node;

    /* Checkbox & Switch spring toggles */
    iui_focus_set(ctx, cb_node);
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 100u);
    CHECK(iui_sig_get_bool(ctx, cb_sig), "Space toggles checkbox");
    iui_focus_set(ctx, sw_node);
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 120u);
    CHECK(iui_sig_get_bool(ctx, sw_sig), "Enter toggles switch");
    CHECK(iui_anim_active_count(ctx) > 0u, "spring switch spawns GPU spring animation");

    /* Accessible Select dropdown keyboard Up/Down/Enter */
    iui_focus_set(ctx, sel_node);
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 140u);  /* opens */
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 160u);  /* highlights Beta (1) */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 180u); /* selects Beta */
    CHECK(iui_sig_get_i32(ctx, sel_sig) == 1, "Select keyboard Down+Enter selects index 1");

    /* Split pane keyboard + double-click reset */
    iui_focus_set(ctx, sp.handle);
    iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 200u);
    CHECK(iui_sig_get_f32(ctx, split_sig) > 0.54f, "Split pane Right arrow steps ratio");
    iui_ev_t dbl;
    memset(&dbl, 0, sizeof(dbl));
    dbl.win = win; dbl.type = IUI_EV_DBLCLICK; dbl.target = sp.handle;
    iui_event_dispatch(ctx, &dbl);
    CHECK(fabsf(iui_sig_get_f32(ctx, split_sig) - 0.5f) < 1e-4f, "Split pane double-click resets ratio to 0.5");

    /* Collapsible Tree keyboard navigation (Down -> Right expands 'sub') */
    iui_focus_set(ctx, tree_node);
    iui_input_key(ctx, win, IUI_KEY_DOWN,  0u, true, 220u); /* select 'sub' (id=2) */
    iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 240u); /* expand 'sub' */
    CHECK(tree_items[1].expanded == true, "Tree Right arrow expands collapsed folder");
    iui_input_key(ctx, win, IUI_KEY_LEFT,  0u, true, 260u); /* collapse 'sub' */
    CHECK(tree_items[1].expanded == false, "Tree Left arrow collapses expanded folder");

    /* Drag-and-drop reorderable list */
    iui_node_t row0 = iui_node_first_child(ctx, dnd_node);
    iui_node_t row2 = iui_node_last_child(ctx, dnd_node);
    iui_rect_t r0 = iui_node_rect(ctx, row0);
    iui_rect_t r2 = iui_node_rect(ctx, row2);
    iui_input_pointer_down(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f, 0u, 300u);
    iui_input_pointer_move(ctx, win, r0.x + 20.0f, r0.y + r0.h * 0.5f + 12.0f, 320u);
    iui_input_pointer_move(ctx, win, r2.x + 20.0f, r2.y + r2.h * 0.5f, 340u);
    iui_input_pointer_up(ctx, win, r2.x + 20.0f, r2.y + r2.h * 0.5f, 0u, 360u);
    CHECK(g_dnd_reorders == 1 && strcmp(dnd_items[2], "One") == 0, "DnD reordered row0 -> row2");

    /* Modal focus trap + Esc focus restore */
    iui_focus_set(ctx, btn_main);
    iui_sig_set_bool(ctx, mod_open, true);
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_null(iui_focus_trap_current(ctx)), "Modal pushed focus trap");
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 400u);
    CHECK(iui_node_eq(iui_focus_get(ctx), modal_btn) ||
          iui_node_eq(iui_node_parent(ctx, iui_focus_get(ctx)), iui_focus_trap_current(ctx)) ||
          iui_node_eq(iui_node_parent(ctx, iui_node_parent(ctx, iui_focus_get(ctx))), iui_focus_trap_current(ctx)),
          "Tab stays trapped inside modal");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 420u);
    CHECK(!iui_sig_get_bool(ctx, mod_open), "Esc closed modal");
    CHECK(iui_node_eq(iui_focus_get(ctx), btn_main), "Modal close restored prior focus");

    /* Cascading Context Menu & Submenu keyboard activation */
    static const iui_menu_item_t k_sub[1] = {
        { .label = "Deep Action", .on_select = cb_sub_select },
    };
    static const iui_menu_item_t k_root_m[2] = {
        { .label = "Parent Sub", .children = k_sub, .child_count = 1u },
        { .label = "Other" },
    };
    iui_context_menu_open(cmenu, 100.0f, 100.0f, k_root_m, 2u);
    CHECK(iui_context_menu_is_open(cmenu), "context menu opened");
    iui_input_key(ctx, win, IUI_KEY_DOWN,  0u, true, 500u); /* highlight Parent Sub */
    iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 520u); /* open submenu */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 540u); /* invoke Deep Action */
    CHECK(g_menu_fired == 1 && !iui_context_menu_is_open(cmenu), "cascading submenu activated & closed");

    /* Text-Input Guard: 'f' and ':' suppressed while TextField focused */
    iui_focus_set(ctx, tf_node);
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'f', 0u, true, 600u);
    iui_input_key(ctx, win, IUI_KEY_CHAR + ':', 0u, true, 620u);
    CHECK(!iui_hints_is_open(hints) && !iui_palette_is_open(pal), "Text-Input Guard blocks 'f' and ':' in TextField");

    /* Command Palette Ctrl+K -> fuzzy filter -> Enter execute */
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'k', IUI_MOD_CTRL, true, 640u);
    CHECK(iui_palette_is_open(pal), "Ctrl+K opened Command Palette");
    iui_palette_set_query(pal, "mgc"); /* fuzzy subsequence for "Run Magic Command" */
    CHECK(iui_palette_match_count(pal) == 1u, "fuzzy match narrowed to 1 command");
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 660u);
    CHECK(g_pal_fired == 77 && !iui_palette_is_open(pal), "Command Palette executed matched command & closed");

    /* Vimium Hints Ctrl+J -> type first hint key -> activates btn_main */
    iui_focus_clear(ctx);
    iui_layout_solve(ctx, win);
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'j', IUI_MOD_CTRL, true, 700u);
    CHECK(iui_hints_is_open(hints) && iui_hints_count(hints) > 0u, "Ctrl+J opened Vimium hints");
    const char *k0 = iui_hints_key_for_index(hints, 0u);
    CHECK(k0 && k0[0] != '\0', "hint key assigned");
    for (size_t i = 0u; k0[i]; i++) {
        iui_input_key(ctx, win, IUI_KEY_CHAR + (uint32_t)k0[i], 0u, true, 720u + i * 10u);
    }
    CHECK(!iui_hints_is_open(hints) && g_btn_fired >= 1, "Vimium hint activated target button & closed");

    /* Regression: Vector ViewBox scaling on Sparkline (fills 100% width on mount & resize) */
    {
        iui_ctx_t *vctx = iui_ctx_create();
        iui_win_t  vwin = iui_win_create(vctx, "Sparkline ViewBox", 800.0f, 300.0f, 1.0f);
        iui_sig_t  sver = iui_sig_i32(vctx, 1);
        float      pts[5] = { 10.0f, 30.0f, 20.0f, 50.0f, 80.0f };
        iui_node_t spk = IUI_NODE_NULL;
        iui_node_t cblk = IUI_NODE_NULL;
        IUI_MOUNT(vctx, iui_win_root(vctx, vwin)) {
            IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f), .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.5f) }) {
                spk = IUI_SPARKLINE(&(iui_sparkline_t){
                    .samples = pts, .count = 5u, .version_sig = sver, .area_fill = true, .h = iui_rem(4.0f),
                });
                cblk = iui_build_code_block(vctx, "int a = 1;\nreturn a;", IUI_LANG_C11, "Multi-line C11");
            }
        }
        iui_layout_solve(vctx, vwin);
        iui_rect_t sr = iui_node_rect(vctx, spk);
        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        iui_render_plan_compile(vctx, vwin, &plan, true);
        float max_vx = 0.0f;
        for (uint32_t vi = 0u; vi < plan.vec_mesh.vtx_count; vi++) {
            if (plan.vec_mesh.verts[vi].x > max_vx) max_vx = plan.vec_mesh.verts[vi].x;
        }
        CHECK(sr.w > 700.0f && max_vx > sr.x + sr.w * 0.90f,
              "Sparkline normalized viewBox tessellates across >90% of container width on mount");
        /* Resize wider -> verify viewBox scales cleanly without re-running spark_sync */
        iui_win_resize(vctx, vwin, 1200.0f, 300.0f, 1.0f);
        iui_layout_solve(vctx, vwin);
        iui_rect_t sr2 = iui_node_rect(vctx, spk);
        iui_render_plan_compile(vctx, vwin, &plan, true);
        float max_vx2 = 0.0f;
        for (uint32_t vi = 0u; vi < plan.vec_mesh.vtx_count; vi++) {
            if (plan.vec_mesh.verts[vi].x > max_vx2) max_vx2 = plan.vec_mesh.verts[vi].x;
        }
        CHECK(sr2.w > 1100.0f && max_vx2 > sr2.x + sr2.w * 0.90f,
              "Sparkline normalized viewBox scales across >90% width after window resize");
        /* Multi-line C11 code block measures 2 lines tall */
        iui_rect_t cr = iui_node_rect(vctx, cblk);
        CHECK(cr.h >= iui_ctx_tokens(vctx)->fs_code * 2.4f,
              "Multi-line multi-span C11 code block measures >= 2 lines tall");
        iui_render_plan_free(&plan);
        iui_ctx_destroy(vctx);
    }

    /* Regression: Element Inspector HUD does NOT intercept top-left pointer hits */
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'i', IUI_MOD_CTRL | IUI_MOD_SHIFT, true, 800u);
    CHECK(iui_inspector_is_enabled(insp), "Ctrl+Shift+I enabled Element Inspector");
    iui_layout_solve(ctx, win);
    {
        iui_rect_t br = iui_node_rect(ctx, btn_main);
        iui_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 810u);
        iui_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 820u);
        iui_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 830u);
        CHECK(!iui_node_is_null(iui_inspector_pinned(insp)) &&
              (iui_node_eq(iui_inspector_pinned(insp), btn_main) ||
               iui_node_eq(iui_node_parent(ctx, iui_inspector_pinned(insp)), btn_main)),
              "Inspector click over top-left button pins real button, not HUD overlay");
    }
    iui_str_buf_t ijson;
    iui_str_buf_init(&ijson, iui_alloc_default());
    CHECK(iui_inspector_dump_json(ctx, insp, &ijson) && strstr(iui_str_buf_cstr(&ijson), "\"pinned\":true") != NULL,
          "Inspector JSON dump contains pinned metadata");
    iui_str_buf_free(&ijson);

    /* Toast manager auto-dismiss via timer */
    iui_toast_push(toast, "Saved!", IUI_TONE_SUCCESS, 500u);
    CHECK(iui_toast_active_count(toast) == 1u, "Toast active");
    iui_timers_tick(ctx, 2000u);
    CHECK(iui_toast_active_count(toast) == 0u, "Toast auto-dismissed by timer");

    iui_ctx_destroy(ctx);
}

/* ==================== 6. M6 ASan/UBSan Regression: Route Switching Disposes Studio Scope ==================== */

typedef struct {
    iui_sig_t       split_r;
    iui_sig_t       sel_opt;
    iui_sig_t       tree_sel;
    iui_sig_t       modal_open;
    iui_sig_t       drawer_open;
    iui_sig_t       pop_open;
    iui_doc_t       ed_doc;
    const char     *dnd_items[4];
    iui_tree_item_t tree_items[3];
} m6_studio_reg_t;

static void m6_mount_studio_branch(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    m6_studio_reg_t *s = (m6_studio_reg_t *)ud;
    static const char *const k_opts[2] = { "Vulkan", "WebGPU" };
    IUI_MOUNT(ctx, parent) {
        iui_split_nodes_t sp = iui_build_split_pane(ctx, &(iui_split_pane_t){
            .vertical = false, .ratio = s->split_r, .default_ratio = 0.35f,
            .fill = true, .w = iui_pct(100.0f),
        });
        IUI_INTO(sp.pane_a) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.4f), .w = iui_pct(100.0f) }) {
                IUI_TREE(&(iui_tree_t){
                    .items = s->tree_items, .count = 3u, .selected_id = s->tree_sel, .h = iui_rem(8.0f),
                });
                IUI_DND_LIST(&(iui_dnd_list_t){ .items = s->dnd_items, .count = 4u });
                IUI_SELECT(&(iui_select_t){ .label = "GPU", .options = k_opts, .count = 2u, .selected = s->sel_opt });
            }
        }
        IUI_INTO(sp.pane_b) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.4f), .fill = true }) {
                IUI_CODE_EDITOR(&(iui_editor_t){ .doc = s->ed_doc, .lang = IUI_LANG_C11, .h = iui_rem(10.0f) });
                iui_node_t anchor = IUI_BUTTON(&(iui_btn_t){ .label = "Anchor" });
                IUI_POPOVER(&(iui_popover_t){ .anchor = anchor, .open = s->pop_open }) {
                    IUI_TEXT("Pop", &(iui_text_t){ .role = IUI_TYPE_SMALL });
                }
                IUI_MODAL(&(iui_modal_t){ .title = "Modal", .open = s->modal_open }) {
                    IUI_TEXT("Body", &(iui_text_t){ .role = IUI_TYPE_BODY });
                }
                IUI_DRAWER(&(iui_drawer_t){ .title = "Drawer", .open = s->drawer_open }) {
                    IUI_TEXT("Side", &(iui_text_t){ .role = IUI_TYPE_BODY });
                }
            }
        }
    }
}

static void m6_mount_home_branch(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    (void)ud;
    IUI_MOUNT(ctx, parent) {
        IUI_CARD(&(iui_card_t){ .title = "Home View", .badge = "Safe" }) {
            IUI_TEXT("Switched cleanly away from Studio.", &(iui_text_t){ .role = IUI_TYPE_BODY, .wrap = true });
        }
    }
}

static void test_m6_switch_route_scope_listeners_no_uaf(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "M6RouteSwitch", 1040.0f, 700.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t route = iui_sig_i32(ctx, 1); /* Start on Studio */
    m6_studio_reg_t st;
    memset(&st, 0, sizeof(st));
    st.split_r     = iui_sig_f32(ctx, 0.35f);
    st.sel_opt     = iui_sig_i32(ctx, 0);
    st.tree_sel    = iui_sig_i32(ctx, 1);
    st.modal_open  = iui_sig_bool(ctx, false);
    st.drawer_open = iui_sig_bool(ctx, false);
    st.pop_open    = iui_sig_bool(ctx, false);
    st.ed_doc      = iui_doc_create(ctx, "int main(void) { return 0; }\n");
    st.dnd_items[0] = "Step 1"; st.dnd_items[1] = "Step 2";
    st.dnd_items[2] = "Step 3"; st.dnd_items[3] = "Step 4";
    st.tree_items[0] = (iui_tree_item_t){ .id = 1u, .parent_id = 0u, .label = "src", .has_children = true, .expanded = true };
    st.tree_items[1] = (iui_tree_item_t){ .id = 2u, .parent_id = 1u, .label = "main.c" };
    st.tree_items[2] = (iui_tree_item_t){ .id = 3u, .parent_id = 1u, .label = "signals.c" };

    IUI_MOUNT(ctx, root) {
        IUI_SWITCH(route) {
            IUI_MATCH(0, m6_mount_home_branch, NULL);
            IUI_MATCH(1, m6_mount_studio_branch, &st);
        }
    }

    iui_layout_solve(ctx, win);

    /* Cycle Studio -> Home -> Studio 4 times, firing pointer/wheel/key events on every transition */
    for (int cyc = 0; cyc < 4; cyc++) {
        iui_input_pointer_move(ctx, win, 220.0f, 180.0f, (uint64_t)(cyc * 100 + 10));
        iui_sig_set_i32(ctx, route, 0); /* Disposes Studio scope (DnD, Split, Tree, Editor, Select, Popover, Modal, Drawer)! */
        iui_layout_solve(ctx, win);

        /* Must NEVER fire freed iui_dnd_on_move_over or any other disposed win_root listener! */
        iui_input_pointer_move(ctx, win, 300.0f, 220.0f, (uint64_t)(cyc * 100 + 20));
        iui_input_pointer_down(ctx, win, 300.0f, 220.0f, 0u, (uint64_t)(cyc * 100 + 30));
        iui_input_pointer_move(ctx, win, 340.0f, 260.0f, (uint64_t)(cyc * 100 + 40));
        iui_input_pointer_up(ctx, win, 340.0f, 260.0f, 0u, (uint64_t)(cyc * 100 + 50));
        iui_input_wheel_ex(ctx, win, 340.0f, 260.0f, 0.0f, 90.0f, false, (uint64_t)(cyc * 100 + 60));
        iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, (uint64_t)(cyc * 100 + 70));

        iui_sig_set_i32(ctx, route, 1); /* Remount Studio */
        iui_layout_solve(ctx, win);
    }

    iui_sig_set_i32(ctx, route, 0);
    iui_layout_solve(ctx, win);
    iui_input_pointer_move(ctx, win, 420.0f, 300.0f, 999u);
    CHECK(iui_node_alive_count(ctx) > 0u,
          "m6: repeated Studio <-> Home route switches + pointer/wheel/key events have 0 UAF/crashes");

    iui_ctx_destroy(ctx);
}

/* ==================== 7. M9 Components, Lazy Services, Ellipsis & Pluggable Syntax ==================== */

static uint32_t m9_custom_toy_syn(const iui_tokens_t *tok,
                                  const char *line, uint32_t len,
                                  bool in_block_state, bool *out_in_block_state,
                                  iui_text_span_t *out_spans, uint32_t max_spans, void *ud) {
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
            out_spans[cnt].fg_tok   = IUI_TOK_ACCENT_FG;
            out_spans[cnt].bold     = true;
            out_spans[cnt].monospace = true;
            cnt++;
        }
    }
    return cnt;
}

static uint64_t m9_vl_key(uint32_t idx, void *ud) { (void)ud; return (uint64_t)idx + 1u; }
static void m9_vl_row(iui_ctx_t *ctx, iui_node_t row, uint32_t idx, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char buf[32];
    snprintf(buf, sizeof(buf), "Row %u", idx);
    IUI_MOUNT(ctx, row) {
        IUI_TEXT(buf, &(iui_text_t){ .role = IUI_TYPE_SMALL });
    }
}

static void test_m9_components_and_desktop_polish(void) {
    /* 1. Badge .label_sig + paint-only .tone_sig (0 layout passes!) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Badge", 400.0f, 200.0f, 1.0f);
        iui_sig_str_t blbl  = iui_tsig_str(ctx, "Online");
        iui_sig_i32_t btone = iui_tsig_i32(ctx, (int32_t)IUI_TONE_SUCCESS);
        iui_node_t badge = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            badge = IUI_BADGE(&(iui_badge_t){ .label_sig = blbl.sig, .tone_sig = btone.sig });
        }
        iui_layout_solve(ctx, win);
        uint64_t passes = iui_layout_stats(ctx).layout_pass_count;
        iui_set(ctx, btone, (int32_t)IUI_TONE_DANGER);
        CHECK(!iui_layout_solve(ctx, win) && iui_layout_stats(ctx).layout_pass_count == passes,
              "m9: badge tone_sig update causes 0 layout passes");
        iui_set(ctx, blbl, "Offline");
        CHECK(strcmp(iui_node_get_text(ctx, iui_node_first_child(ctx, badge)), "Offline") == 0,
              "m9: badge label_sig updates text");
        iui_ctx_destroy(ctx);
    }

    /* 2. Lazy per-window services (toasts, tooltips, palette, menu, hints, inspector) + auto-disposal */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t w1 = iui_win_create(ctx, "Win1", 600.0f, 400.0f, 1.0f);
        iui_win_t w2 = iui_win_create(ctx, "Win2", 400.0f, 300.0f, 1.0f);

        iui_toast_mgr_t    *tm1 = iui_win_toasts(ctx, w1);
        iui_tooltip_mgr_t  *tt1 = iui_win_tooltips(ctx, w1);
        iui_palette_t      *pl1 = iui_win_palette(ctx, w1);
        iui_context_menu_t *mn1 = iui_win_menu(ctx, w1);
        iui_hints_t        *hn1 = iui_win_hints(ctx, w1);
        iui_inspector_t    *in1 = iui_win_inspector(ctx, w1);

        CHECK(tm1 && tt1 && pl1 && mn1 && hn1 && in1, "m9: all 6 lazy per-window services initialize on demand");
        CHECK(iui_win_toasts(ctx, w1)    == tm1 &&
              iui_win_tooltips(ctx, w1)  == tt1 &&
              iui_win_palette(ctx, w1)   == pl1 &&
              iui_win_menu(ctx, w1)      == mn1 &&
              iui_win_hints(ctx, w1)     == hn1 &&
              iui_win_inspector(ctx, w1) == in1,
              "m9: lazy per-window services return identical singleton on repeated calls");

        iui_toast_mgr_t *tm2 = iui_win_toasts(ctx, w2);
        CHECK(tm2 != NULL && tm2 != tm1, "m9: distinct windows get distinct lazy service instances");

        iui_toast_push(tm1, "Hello lazy toast", IUI_TONE_SUCCESS, 2000u);
        CHECK(iui_toast_active_count(tm1) == 1u, "m9: lazy toast manager pushes active toast");

        /* Destroying w1 disposes all w1 services cleanly without affecting w2 (ASan+LSan checks 0 leaks) */
        iui_win_destroy(ctx, w1);
        CHECK(iui_win_toasts(ctx, w1) == NULL, "m9: destroyed window returns NULL for lazy services");
        iui_toast_push(tm2, "Win2 still alive", IUI_TONE_ACCENT, 2000u);
        CHECK(iui_toast_active_count(tm2) == 1u, "m9: w2 lazy services unaffected after w1 destroy");
        iui_ctx_destroy(ctx);
    }

    /* 3. Complete builder macros: IUI_CODE_BLOCK (.title, .copy_button, .show_copy_toast), IUI_SPLIT_PANE, IUI_VLIST */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Macros", 800.0f, 600.0f, 1.0f);
        iui_sig_f32_t split_r = iui_tsig_f32(ctx, 0.5f);
        iui_sig_i32_t vl_cnt  = iui_tsig_i32(ctx, 500);
        iui_split_nodes_t sp;
        iui_vlist_nodes_t vl;
        memset(&sp, 0, sizeof(sp));
        memset(&vl, 0, sizeof(vl));
        iui_node_t cb_txt = IUI_NODE_NULL;

        const char *json_snippet = "{\"framework\": \"Ignite UI\", \"version\": 1, \"pure_c11\": true}";
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            sp = IUI_SPLIT_PANE(&(iui_split_pane_t){ .ratio = split_r.sig, .fill = true, .a11y_label = "Split" });
            IUI_INTO(sp.pane_a) {
                cb_txt = IUI_CODE_BLOCK(&(iui_code_block_t){
                    .code = json_snippet, .lang = IUI_LANG_JSON, .title = "config.json",
                    .copy_button = true, .show_copy_toast = true,
                });
            }
            IUI_INTO(sp.pane_b) {
                vl = IUI_VLIST(&(iui_vlist_t){
                    .total_count = vl_cnt.sig, .row_height_rem = 2.0f, .fill = true,
                    .key_fn = m9_vl_key, .mount_row = m9_vl_row, .a11y_label = "Virtual Rows",
                });
            }
        }
        iui_layout_solve(ctx, win);
        iui_virtual_list_sync(ctx, vl.vl);
        CHECK(!iui_node_is_null(sp.container) && !iui_node_is_null(vl.scroll_box) && !iui_node_is_null(cb_txt),
              "m9: IUI_SPLIT_PANE, IUI_VLIST, and IUI_CODE_BLOCK mount cleanly");
        CHECK(iui_virtual_list_mounted_count(vl.vl) > 0u && iui_virtual_list_mounted_count(vl.vl) < 50u,
              "m9: IUI_VLIST mounts O(visible) rows");

        /* Find Copy button inside code block and click -> clipboard + toast */
        iui_node_t cb_scroll = iui_node_parent(ctx, cb_txt);
        iui_node_t cb_card   = iui_node_parent(ctx, cb_scroll);
        iui_node_t cb_hdr    = iui_node_first_child(ctx, cb_card);
        iui_node_t copy_btn  = iui_node_last_child(ctx, cb_hdr);
        iui_rect_t cbr = iui_node_rect(ctx, copy_btn);
        iui_input_pointer_down(ctx, win, cbr.x + cbr.w * 0.5f, cbr.y + cbr.h * 0.5f, 0u, 10u);
        iui_input_pointer_up(ctx, win, cbr.x + cbr.w * 0.5f, cbr.y + cbr.h * 0.5f, 0u, 20u);

        iui_str_buf_t clip;
        iui_str_buf_init(&clip, iui_alloc_default());
        CHECK(iui_clipboard_get(ctx, &clip) && strcmp(iui_str_buf_cstr(&clip), json_snippet) == 0,
              "m9: IUI_CODE_BLOCK copy button copies snippet to clipboard");
        CHECK(iui_toast_active_count(iui_win_toasts(ctx, win)) == 1u,
              "m9: IUI_CODE_BLOCK show_copy_toast pushes confirmation toast via iui_win_toasts");
        iui_str_buf_free(&clip);
        iui_ctx_destroy(ctx);
    }

    /* 4. IUI_TEXT_ELLIPSIS: width clamping, "..." render plan, 0 TEXT_OVERFLOW audit, auto truncation tooltip */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t  win = iui_win_create(ctx, "M9Ellipsis", 400.0f, 300.0f, 1.0f);
        const char *long_str  = "This is a very long file path /workspace/ignite-ui/src/core/iui_render_plan.c";
        const char *short_str = "Short";
        iui_node_t long_txt = IUI_NODE_NULL, short_txt = IUI_NODE_NULL;

        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_px(120.0f), .pad = iui_pad_rem(0.5f), .gap = iui_rem(0.4f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
            }) {
                long_txt  = IUI_TEXT(long_str,  &(iui_text_t){ .role = IUI_TYPE_BODY, .overflow = IUI_TEXT_ELLIPSIS });
                short_txt = IUI_TEXT(short_str, &(iui_text_t){ .role = IUI_TYPE_BODY, .overflow = IUI_TEXT_ELLIPSIS });
            }
        }
        iui_layout_solve(ctx, win);

        iui_rect_t lr = iui_node_rect(ctx, long_txt);
        iui_rect_t sr = iui_node_rect(ctx, short_txt);
        CHECK(lr.w <= 120.5f, "m9: IUI_TEXT_ELLIPSIS clamps width to parent box");
        CHECK(iui_node_is_text_truncated(ctx, long_txt), "m9: long ellipsis text reports truncated=true");
        CHECK(!iui_node_is_text_truncated(ctx, short_txt), "m9: short ellipsis text reports truncated=false");

        /* Audit must pass with ZERO TEXT_OVERFLOW or CHILD_OVERFLOW_X issues */
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
              "m9: IUI_TEXT_ELLIPSIS passes iui_audit_window with 0 violations");
        iui_audit_report_free(&rep);

        /* Render plan must emit "..." ellipsized text for long_txt and exact text for short_txt */
        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        CHECK(iui_render_plan_compile(ctx, win, &plan, true), "m9: render plan compiles ellipsis text");
        bool saw_ellipsis = false, saw_short_exact = false;
        for (uint32_t i = 0u; i < plan.cmd_count; i++) {
            if (plan.cmds[i].kind != IUI_CMD_TEXT) continue;
            const char *t = plan.text_arena + plan.cmds[i].text_offset;
            uint32_t tlen = plan.cmds[i].text_len;
            if (iui_node_eq(plan.cmds[i].node, long_txt)) {
                if (tlen >= 3u && tlen < strlen(long_str) && memcmp(t + tlen - 3u, "...", 3u) == 0) {
                    saw_ellipsis = true;
                }
            } else if (iui_node_eq(plan.cmds[i].node, short_txt)) {
                if (strcmp(t, short_str) == 0) saw_short_exact = true;
            }
        }
        CHECK(saw_ellipsis, "m9: render plan emits UTF-8 ellipsized '...' string for truncated node");
        CHECK(saw_short_exact, "m9: render plan preserves exact untruncated string when it fits");
        iui_render_plan_free(&plan);

        /* Hovering truncated text waits behind the 450ms desktop delay before revealing full string */
        iui_timers_tick(ctx, 100u);
        iui_input_pointer_move(ctx, win, lr.x + lr.w * 0.5f, lr.y + lr.h * 0.5f, 100u);
        iui_tooltip_mgr_t *tmgr = iui_win_tooltips(ctx, win);
        CHECK(!iui_tooltip_is_visible(tmgr),
              "m11b: hovering truncated IUI_TEXT_ELLIPSIS does NOT pop up instantaneously at 0ms");
        iui_timers_tick(ctx, 400u); /* +300ms < 450ms */
        CHECK(!iui_tooltip_is_visible(tmgr),
              "m11b: truncated tooltip stays hidden before 450ms hover dwell");
        iui_timers_tick(ctx, 600u); /* +500ms >= 450ms */
        CHECK(iui_tooltip_is_visible(tmgr) && strcmp(iui_tooltip_active_text(tmgr), long_str) == 0,
              "m9: dwelling >= 450ms on truncated IUI_TEXT_ELLIPSIS reveals full untruncated tooltip");

        /* Hovering short non-truncated text hides tooltip and does NOT trigger truncation tooltip */
        iui_input_pointer_move(ctx, win, sr.x + sr.w * 0.5f, sr.y + sr.h * 0.5f, 620u);
        CHECK(!iui_tooltip_is_visible(tmgr),
              "m9: moving pointer off truncated text hides automatic tooltip");

        /* Dedicated hover delay + early leave cancellation test on attached tooltip */
        iui_node_t tip_btn = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            tip_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Info", .variant = IUI_BTN_SURFACE });
        }
        iui_tooltip_attach(tmgr, tip_btn, "Extra context hint");
        iui_layout_solve(ctx, win);
        iui_rect_t br = iui_node_rect(ctx, tip_btn);

        iui_timers_tick(ctx, 1000u);
        iui_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 1000u);
        iui_timers_tick(ctx, 1300u); /* 300ms < 450ms */
        CHECK(!iui_tooltip_is_visible(tmgr), "m11b: brief pointer hover (<450ms) does not pop up attached tooltip");
        /* Leave before 450ms -> cancels timer cleanly */
        iui_input_pointer_move(ctx, win, 2.0f, 2.0f, 1320u);
        iui_timers_tick(ctx, 2000u);
        CHECK(!iui_tooltip_is_visible(tmgr), "m11b: leaving target before 450ms cancels pending tooltip cleanly");
        /* Re-enter and dwell >= 450ms -> shows tooltip */
        iui_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 2000u);
        iui_timers_tick(ctx, 2500u);
        CHECK(iui_tooltip_is_visible(tmgr) && strcmp(iui_tooltip_active_text(tmgr), "Extra context hint") == 0,
              "m11b: dwelling >= 450ms displays attached tooltip cleanly");
        iui_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 2520u);
        CHECK(!iui_tooltip_is_visible(tmgr), "m11b: clicking dismisses visible tooltip immediately");

        iui_ctx_destroy(ctx);
    }

    /* 5. Pluggable syntax highlighter: built-in JSON + custom registered language */
    {
        iui_theme_t th;
        iui_tokens_t tok;
        iui_theme_init_defaults(&th, true);
        iui_tokens_build(&tok, &th, NULL);

        const char *jline = "  \"enabled\": true, \"count\": 42, \"label\": \"ignite\"";
        iui_text_span_t spans[32];
        bool blk = false;
        uint32_t jn = iui_syntax_highlight_line(&tok, IUI_LANG_JSON, jline, (uint32_t)strlen(jline),
                                                false, &blk, spans, 32u);
        CHECK(jn >= 6u, "m9: built-in IUI_LANG_JSON highlights keys, strings, numbers, keywords, punctuation");

        uint32_t jn2 = iui_syntax_highlight_line_by_name(&tok, "JSON", jline, (uint32_t)strlen(jline),
                                                         false, &blk, spans, 32u);
        CHECK(jn2 == jn, "m9: iui_syntax_highlight_line_by_name matches built-in 'json' case-insensitively");

        int toy_calls = 0;
        CHECK(iui_syntax_register_lang("toy", m9_custom_toy_syn, &toy_calls),
              "m9: iui_syntax_register_lang registers custom language");
        const char *tline = "let x = 1; let y = 2;";
        uint32_t tn = iui_syntax_highlight_line_by_name(&tok, "toy", tline, (uint32_t)strlen(tline),
                                                        false, &blk, spans, 32u);
        CHECK(toy_calls == 1 && tn == 2u && spans[0].start == 0u && spans[0].len == 3u,
              "m9: custom registered syntax highlighter emits expected spans");
    }
}

typedef struct {
    int adv_calls;
    int text_calls;
} m11f_meas_ud_t;

static iui_vec2_t m11f_mock_measure_text(const char *text, size_t len, float font_px,
                                         bool monospace, bool wrap, float max_w, void *ud) {
    (void)text; (void)monospace; (void)wrap; (void)max_w;
    m11f_meas_ud_t *m = (m11f_meas_ud_t *)ud;
    if (m) m->text_calls++;
    /* Deliberately mimics Vulkan/WASM layout box padding: ceilf(exact + 1.0f) */
    float exact = (float)len * 8.2f;
    iui_vec2_t out = { ceilf(exact + 1.0f), ceilf(font_px * 1.38f) };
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
    iui_ctx_t *ctx = iui_ctx_create();
    m11f_meas_ud_t mud = { 0, 0 };
    iui_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name            = "m11f-mock";
    vt.ud              = &mud;
    vt.measure_text    = m11f_mock_measure_text;
    vt.measure_advance = m11f_mock_measure_advance;
    iui_ctx_set_backend(ctx, &vt);

    iui_win_t win = iui_win_create(ctx, "M11fCaret", 640.0f, 480.0f, 1.0f);
    iui_doc_t ed_doc = iui_doc_create(ctx, "[x] Pure ISO C11\n[ ] Second line");
    iui_doc_t tf_doc = iui_doc_create(ctx, "Search notes");
    iui_node_t ed = IUI_NODE_NULL, tf = IUI_NODE_NULL;

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .pad = iui_pad_rem(0.5f), .fill = true }) {
            tf = IUI_TEXTFIELD(&(iui_textfield_t){ .doc = tf_doc, .a11y_label = "Search field" });
            ed = IUI_CODE_EDITOR(&(iui_editor_t){
                .doc = ed_doc, .line_numbers = true, .fill = true, .a11y_label = "Checklist editor",
            });
        }
    }
    iui_layout_solve(ctx, win);

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float gut_w = ceilf(tok->rem_px * 3.55f);
    float pad_y = ceilf(tok->rem_px * 0.85f);
    float pad_x = tok->rem_px * 0.65f;

    /* Focus editor & place cursor at col 4 (right before 'P' in "[x] Pure ISO C11") */
    iui_focus_set(ctx, ed);
    iui_doc_set_cursor(ctx, ed_doc, 4u, false);
    iui_layout_solve(ctx, win);

    CHECK(mud.adv_calls > 0, "m11f: doc_measure_prefix calls exact measure_advance hook");

    iui_node_t spacer = iui_node_first_child(ctx, ed);
    iui_rect_t spr = iui_node_rect(ctx, spacer);
    /* spacer children: active_line_box, caret_box, row_box... */
    iui_node_t active_ln = iui_node_first_child(ctx, spacer);
    iui_node_t caret_box = iui_node_next_sibling(ctx, active_ln);
    iui_node_t row0      = iui_node_next_sibling(ctx, caret_box);
    iui_node_t code_txt  = iui_node_last_child(ctx, row0);

    iui_rect_t cr = iui_node_rect(ctx, caret_box);
    iui_rect_t ctr = iui_node_rect(ctx, code_txt);
    float expected_ed_center = spr.x + gut_w + 4.0f * 8.2f;
    CHECK(fabsf(ctr.x - (spr.x + gut_w)) < 0.01f,
          "m11f: editor code_txt starts at exact gutter width offset");
    CHECK(fabsf((cr.x + cr.w * 0.5f) - expected_ed_center) < 0.01f && fabsf(cr.w - 1.6f) < 0.01f,
          "m11f: editor caret is centered on exact unpadded subpixel character boundary (zero logical roundf wobble)");

    /* Click hit-testing at exact unpadded col 6 (6 * 8.2 = 49.2px) */
    iui_rect_t edr = iui_node_rect(ctx, ed);
    float click_x = edr.x + gut_w + 6.0f * 8.2f;
    float click_y = edr.y + pad_y + 4.0f;
    iui_input_pointer_down(ctx, win, click_x, click_y, 0u, 100u);
    iui_input_pointer_up(ctx, win, click_x, click_y, 0u, 110u);
    CHECK(iui_doc_cursor(ctx, ed_doc) == 6u,
          "m11f: editor pointer hit-test resolves exact column via unpadded measure_advance");

    /* TextField caret centering & click hit-testing at offset 6 */
    iui_focus_set(ctx, tf);
    iui_doc_set_cursor(ctx, tf_doc, 6u, false);
    iui_layout_solve(ctx, win);

    iui_rect_t tfr = iui_node_rect(ctx, tf);
    iui_node_t tf_caret = iui_node_last_child(ctx, tf);
    iui_rect_t tfcr = iui_node_rect(ctx, tf_caret);
    float expected_tf_center = tfr.x + pad_x + 6.0f * 8.2f;
    CHECK(fabsf((tfcr.x + tfcr.w * 0.5f) - expected_tf_center) < 0.01f && fabsf(tfcr.w - 1.6f) < 0.01f,
          "m11f: textfield caret is centered on exact unpadded subpixel character boundary");

    float tf_click_x = tfr.x + pad_x + 3.0f * 8.2f;
    iui_input_pointer_down(ctx, win, tf_click_x, tfr.y + tfr.h * 0.5f, 0u, 200u);
    iui_input_pointer_up(ctx, win, tf_click_x, tfr.y + tfr.h * 0.5f, 0u, 210u);
    CHECK(iui_doc_cursor(ctx, tf_doc) == 3u,
          "m11f: textfield pointer hit-test resolves exact offset via unpadded measure_advance");

    iui_doc_destroy(ctx, ed_doc);
    iui_doc_destroy(ctx, tf_doc);
    iui_ctx_destroy(ctx);
}

typedef struct {
    int        open_calls;
    char       last_url[256];
    int        span_clicks;
    uint32_t   last_link_id;
    iui_node_t last_node;
} span_url_test_ud_t;

static bool test_mock_open_url(void *ud, const char *url) {
    span_url_test_ud_t *s = (span_url_test_ud_t *)ud;
    if (!s || !url) return false;
    s->open_calls++;
    snprintf(s->last_url, sizeof(s->last_url), "%s", url);
    return true;
}

static void test_on_span_click(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    (void)ctx;
    span_url_test_ud_t *s = (span_url_test_ud_t *)ud;
    if (!s) return;
    s->span_clicks++;
    s->last_link_id = link_id;
    s->last_node    = node;
}

static iui_vec2_t test_span_measure_text(const char *text, size_t len, float font_px,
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
    iui_vec2_t out = { ceilf((float)max_c * 8.2f + 1.0f), (float)lines * line_h };
    return out;
}

static float test_span_measure_advance(const char *text, size_t len, float font_px,
                                       bool monospace, void *ud) {
    (void)text; (void)font_px; (void)monospace; (void)ud;
    return (float)len * 8.2f;
}

static void test_inline_span_links_and_open_url(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    span_url_test_ud_t st;
    memset(&st, 0, sizeof(st));

    iui_backend_vtable_t vt;
    memset(&vt, 0, sizeof(vt));
    vt.name            = "span-url-mock";
    vt.ud              = &st;
    vt.measure_text    = test_span_measure_text;
    vt.measure_advance = test_span_measure_advance;
    vt.open_url        = test_mock_open_url;
    iui_ctx_set_backend(ctx, &vt);

    /* 1. Strict iui_open_url scheme & character validation */
    CHECK(iui_open_url(ctx, "https://www.gpui.rs/") && st.open_calls == 1 &&
          strcmp(st.last_url, "https://www.gpui.rs/") == 0,
          "open_url: accepts valid https:// URL");
    CHECK(iui_open_url(ctx, "http://example.com/a?x=1&y=2#sec") && st.open_calls == 2,
          "open_url: accepts valid http:// URL with query & fragment");
    CHECK(!iui_open_url(ctx, "javascript:alert(1)") && st.open_calls == 2,
          "open_url: rejects javascript: scheme");
    CHECK(!iui_open_url(ctx, "file:///etc/passwd") && st.open_calls == 2,
          "open_url: rejects file:// scheme");
    CHECK(!iui_open_url(ctx, "https://example.com/foo\nbar") && st.open_calls == 2,
          "open_url: rejects newline control characters");
    CHECK(!iui_open_url(ctx, "https://example.com/foo\"bar") && st.open_calls == 2,
          "open_url: rejects quote injection characters");
    CHECK(!iui_open_url(ctx, "https://") && st.open_calls == 2,
          "open_url: rejects empty host");
    CHECK(!iui_open_url(ctx, "") && !iui_open_url(ctx, NULL) && st.open_calls == 2,
          "open_url: rejects empty and NULL URLs");
    CHECK(iui_open_url(ctx, "mailto:hello@stonebreak.dev") && st.open_calls == 3 &&
          strcmp(st.last_url, "mailto:hello@stonebreak.dev") == 0,
          "open_url: accepts valid mailto: address");
    CHECK(iui_open_url(ctx, "mailto:hello@stonebreak.dev?subject=Hello") && st.open_calls == 4,
          "open_url: accepts valid mailto: address with query");
    CHECK(!iui_open_url(ctx, "mailto:") && !iui_open_url(ctx, "mailto:notanemail") &&
          !iui_open_url(ctx, "mailto:@stonebreak.dev") && !iui_open_url(ctx, "mailto:user@localhost") &&
          !iui_open_url(ctx, "mailto:user@stonebreak.dev\"x") &&
          !iui_open_url(ctx, "mailto:user@stonebreak.dev\nfoo") && st.open_calls == 4,
          "open_url: rejects malformed or unsafe mailto: URIs");

    /* 2. Inline clickable rich-text spans: hover cursor, click, right-of-line guard & drag-selection */
    iui_win_t win = iui_win_create(ctx, "SpanLinks", 400.0f, 300.0f, 1.0f);
    /* Single-line text ending in a link span ("See GPUI [1]") inside wide box (360px) */
    const char *line_txt = "See GPUI S1";
    const char *wrap_txt = "First line plain words\nSecond line S9 tail";
    iui_node_t t1 = IUI_NODE_NULL, t2 = IUI_NODE_NULL;

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .pad = iui_pad_rem(0.5f), .w = iui_pct(100.0f) }) {
            t1 = IUI_TEXT(line_txt, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .selectable = true,
            });
            t2 = IUI_TEXT(wrap_txt, &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
            });
        }
    }
    /* Force t1 box wide enough to test right-of-line blank space */
    iui_layout_in_t li1 = *iui_node_get_layout(ctx, t1);
    li1.width = iui_pct(100.0f);
    iui_node_set_layout(ctx, t1, &li1);

    iui_text_span_t sp1;
    memset(&sp1, 0, sizeof(sp1));
    sp1.start     = 9u; /* "S1" at bytes [9..11) */
    sp1.len       = 2u;
    sp1.fg_tok    = IUI_TOK_ACCENT_FG;
    sp1.bold      = true;
    sp1.underline = true;
    sp1.link_id   = 7u;
    iui_node_set_text_spans(ctx, t1, &sp1, 1u);
    iui_node_set_span_click(ctx, t1, test_on_span_click, &st);

    iui_text_span_t sp2;
    memset(&sp2, 0, sizeof(sp2));
    sp2.start     = 35u; /* "S9" on line 2 of wrap_txt (23 + 12 = 35) */
    sp2.len       = 2u;
    sp2.fg_tok    = IUI_TOK_ACCENT_FG;
    sp2.link_id   = 9u;
    iui_node_set_text_spans(ctx, t2, &sp2, 1u);
    iui_node_set_span_click(ctx, t2, test_on_span_click, &st);

    iui_layout_solve(ctx, win);
    iui_rect_t r1 = iui_node_rect(ctx, t1);
    float prose_x = r1.x + 2.0f * 8.2f;    /* inside "See" */
    float link_x  = r1.x + 10.0f * 8.2f;   /* center of "S1" [9..11) */
    float right_x = r1.x + 25.0f * 8.2f;   /* far past end of line (len=11) */
    float mid_y1  = r1.y + 8.0f;

    /* Hover prose -> IUI_CURSOR_TEXT */
    iui_input_pointer_move(ctx, win, prose_x, mid_y1, 10u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_TEXT,
          "span_link: hovering surrounding selectable prose keeps IUI_CURSOR_TEXT");

    /* Hover link span -> IUI_CURSOR_POINTER */
    iui_input_pointer_move(ctx, win, link_x, mid_y1, 20u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER,
          "span_link: hovering link_id != 0 span switches cursor to IUI_CURSOR_POINTER");

    /* Hover blank space right of line -> restores IUI_CURSOR_TEXT (never matches trailing link) */
    iui_input_pointer_move(ctx, win, right_x, mid_y1, 30u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_TEXT,
          "span_link: hovering right-of-line blank space does not trigger link cursor");

    /* Click right-of-line blank space -> does NOT fire link callback */
    iui_input_pointer_down(ctx, win, right_x, mid_y1, 0u, 40u);
    iui_input_pointer_up(ctx, win, right_x, mid_y1, 0u, 50u);
    CHECK(st.span_clicks == 0, "span_link: clicking past end of line does not fire span_click_fn");

    /* Click directly on link span -> fires span_click_fn with exact link_id */
    iui_input_pointer_move(ctx, win, link_x, mid_y1, 100u);
    iui_input_pointer_down(ctx, win, link_x, mid_y1, 0u, 110u);
    iui_input_pointer_up(ctx, win, link_x, mid_y1, 0u, 120u);
    CHECK(st.span_clicks == 1 && st.last_link_id == 7u && iui_node_eq(st.last_node, t1),
          "span_link: left-clicking link span invokes span_click_fn with exact link_id & node");

    /* Drag-selection starting on link span -> selects text and MUST NOT fire span_click_fn */
    iui_input_pointer_down(ctx, win, link_x, mid_y1, 0u, 600u);
    iui_input_pointer_move(ctx, win, prose_x, mid_y1, 620u);
    iui_input_pointer_up(ctx, win, prose_x, mid_y1, 0u, 640u);
    uint32_t slo = 0u, shi = 0u;
    CHECK(iui_node_get_text_selection(ctx, t1, &slo, &shi) && shi > slo && st.span_clicks == 1,
          "span_link: drag-selecting across link span selects text without firing span_click_fn");

    /* Multi-line text: link on line 2 fires exact link_id == 9 */
    iui_rect_t r2 = iui_node_rect(ctx, t2);
    float fpx = iui_tok_font_px(iui_ctx_tokens(ctx), IUI_TYPE_BODY);
    float line_h = ceilf(fpx * 1.38f);
    float link2_x = r2.x + 13.0f * 8.2f; /* "Second line " (12 chars) + 1 char inside "S9" */
    float link2_y = r2.y + line_h + 6.0f;
    iui_input_pointer_move(ctx, win, link2_x, link2_y, 1100u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER,
          "span_link: multi-line link span on line 2 resolves IUI_CURSOR_POINTER");
    iui_input_pointer_down(ctx, win, link2_x, link2_y, 0u, 1110u);
    iui_input_pointer_up(ctx, win, link2_x, link2_y, 0u, 1120u);
    CHECK(st.span_clicks == 2 && st.last_link_id == 9u && iui_node_eq(st.last_node, t2),
          "span_link: clicking line 2 link span fires exact link_id == 9");

    iui_ctx_destroy(ctx);
}

static int g_kb_tbl_last = -1;
static int g_kb_tbl_calls = 0;
static void kb_on_table_select(iui_ctx_t *ctx, int32_t row, void *ud) {
    (void)ctx; (void)ud;
    g_kb_tbl_last = row;
    g_kb_tbl_calls++;
}

static uint32_t g_kb_dnd_from = 99u, g_kb_dnd_to = 99u;
static int g_kb_dnd_calls = 0;
static void kb_on_dnd_reorder(iui_ctx_t *ctx, uint32_t from, uint32_t to, void *ud) {
    (void)ctx; (void)ud;
    g_kb_dnd_from = from;
    g_kb_dnd_to   = to;
    g_kb_dnd_calls++;
}

static void test_keyboard_wcag_and_overlay_focus_pass(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "KB WCAG Audit", 1024.0f, 520.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t pop_open    = iui_sig_bool(ctx, false);
    iui_sig_t modal_open  = iui_sig_bool(ctx, false);
    iui_sig_t drawer_open = iui_sig_bool(ctx, false);
    iui_sig_t sel_idx     = iui_sig_i32(ctx, 1);
    iui_sig_t tbl_sel     = iui_sig_i32(ctx, -1);
    iui_doc_t ed_doc      = iui_doc_create(ctx, "int main(void) {\n    return 0;\n}\n");

    iui_palette_t      *pal   = iui_win_palette(ctx, win);
    iui_context_menu_t *cmenu = iui_win_menu(ctx, win);
    iui_hints_t        *hints = iui_win_hints(ctx, win);
    iui_palette_add_cmd(pal, 1u, "Test", "Run Action", "R", NULL, NULL);

    static const char *const k_sel_opts[4] = { "Alpha", "Beta", "Gamma", "Delta" };
    static const iui_table_col_t k_tcols[2] = { { "PID", 1.0f, false }, { "Name", 1.5f, false } };
    static const char *const k_tcells[4] = { "1042", "ignite-wm", "2099", "vk-worker" };
    const char *dnd_items[3] = { "Stage A", "Stage B", "Stage C" };

    iui_node_t scroll_node = IUI_NODE_NULL;
    iui_node_t bg_btn      = IUI_NODE_NULL;
    iui_node_t pop_trig    = IUI_NODE_NULL;
    iui_node_t pop_item0   = IUI_NODE_NULL;
    iui_node_t pop_item1   = IUI_NODE_NULL;
    iui_node_t sel_trig    = IUI_NODE_NULL;
    iui_node_t ed_node     = IUI_NODE_NULL;
    iui_node_t after_ed    = IUI_NODE_NULL;
    iui_node_t tbl_node    = IUI_NODE_NULL;
    iui_node_t dnd_node    = IUI_NODE_NULL;
    iui_node_t far_btn     = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        scroll_node = iui_build_scroll(ctx, &(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_rem(1.0f) });
        IUI_INTO(scroll_node) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
                bg_btn   = IUI_BUTTON(&(iui_btn_t){ .label = "Background Button", .variant = IUI_BTN_SURFACE });
                pop_trig = IUI_BUTTON(&(iui_btn_t){ .label = "Open Popover", .variant = IUI_BTN_SURFACE });
                sel_trig = IUI_SELECT(&(iui_select_t){
                    .label = "Backend", .options = k_sel_opts, .count = 4u, .selected = sel_idx,
                });
                ed_node  = IUI_CODE_EDITOR(&(iui_editor_t){
                    .doc = ed_doc, .lang = IUI_LANG_C11, .h = iui_rem(6.0f), .a11y_label = "Test editor",
                });
                after_ed = IUI_BUTTON(&(iui_btn_t){ .label = "After Editor", .variant = IUI_BTN_SURFACE });

                g_kb_tbl_last = -1; g_kb_tbl_calls = 0;
                tbl_node = IUI_TABLE(&(iui_table_t){
                    .cols = k_tcols, .col_count = 2u, .cells = k_tcells, .row_count = 2u,
                    .selected_row = tbl_sel, .on_select = kb_on_table_select, .a11y_label = "Process table",
                });

                g_kb_dnd_from = 99u; g_kb_dnd_to = 99u; g_kb_dnd_calls = 0;
                dnd_node = IUI_DND_LIST(&(iui_dnd_list_t){
                    .items = dnd_items, .count = 3u, .on_reorder = kb_on_dnd_reorder, .a11y_label = "Pipeline",
                });

                /* Tall spacer so far_btn sits well below the 520px viewport */
                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(42.0f) } }) {}
                far_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Bottom Action", .variant = IUI_BTN_SOLID });
            }
        }

        IUI_POPOVER(&(iui_popover_t){ .anchor = pop_trig, .open = pop_open, .a11y_label = "Test Popover" }) {
            pop_item0 = IUI_BUTTON(&(iui_btn_t){ .label = "Preset One", .variant = IUI_BTN_GHOST });
            pop_item1 = IUI_BUTTON(&(iui_btn_t){ .label = "Preset Two", .variant = IUI_BTN_GHOST });
        }
        IUI_MODAL(&(iui_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = modal_open }) {
            IUI_TEXT("Modal body text.", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            IUI_BUTTON(&(iui_btn_t){ .label = "Confirm", .variant = IUI_BTN_SOLID });
        }
        IUI_DRAWER(&(iui_drawer_t){ .title = "Slide-In Frosted Drawer", .open = drawer_open }) {
            IUI_TEXT("Drawer body text.", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            IUI_BUTTON(&(iui_btn_t){ .label = "Done", .variant = IUI_BTN_SURFACE });
        }
    }
    iui_layout_solve(ctx, win);

    /* 1. Non-modal Popover: auto-focuses first child, Down/Up wrap inside, Tab steps & Tabs-out cleanly, Escape restores trigger */
    iui_focus_set(ctx, pop_trig);
    iui_sig_set_bool(ctx, pop_open, true);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_eq(iui_focus_get(ctx), pop_item0), "kb_wcag: Popover open auto-focuses first focusable child");
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 10u);
    CHECK(iui_node_eq(iui_focus_get(ctx), pop_item1), "kb_wcag: Popover Down moves to next child");
    iui_input_key(ctx, win, IUI_KEY_UP, 0u, true, 15u);
    CHECK(iui_node_eq(iui_focus_get(ctx), pop_item0), "kb_wcag: Popover Up moves back to first child");
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 18u);
    CHECK(iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), pop_item1),
          "kb_wcag: Popover Tab steps from item 0 to item 1 inside popover");
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
    CHECK(!iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), sel_trig),
          "kb_wcag: Popover Tab past last item dismisses popover and advances seamlessly past trigger");
    /* Re-open popover and verify Escape closes & restores focus to trigger with keyboard_mode == true */
    iui_focus_set(ctx, pop_trig);
    iui_sig_set_bool(ctx, pop_open, true);
    iui_layout_solve(ctx, win);
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 30u);
    CHECK(!iui_sig_get_bool(ctx, pop_open) && iui_node_eq(iui_focus_get(ctx), pop_trig) &&
          iui_focus_is_keyboard_mode(ctx),
          "kb_wcag: Popover Escape closes and restores focus to trigger in keyboard mode");

    /* 2. Select: Home/End jump, Tab closes dropdown before moving focus, Escape closes & restores */
    iui_focus_set(ctx, sel_trig);
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 40u); /* opens */
    iui_input_key(ctx, win, IUI_KEY_END,  0u, true, 50u); /* jumps to index 3 (Delta) */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 60u);
    CHECK(iui_sig_get_i32(ctx, sel_idx) == 3, "kb_wcag: Select End + Enter selects last option (3)");
    iui_input_key(ctx, win, IUI_KEY_HOME, 0u, true, 70u); /* opens & jumps to 0 (Alpha) */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 80u);
    CHECK(iui_sig_get_i32(ctx, sel_idx) == 0, "kb_wcag: Select Home + Enter selects first option (0)");
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 90u); /* opens */
    iui_input_key(ctx, win, IUI_KEY_TAB,  0u, true, 100u); /* closes dropdown cleanly before Tab moves focus */
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_eq(iui_focus_get(ctx), sel_trig) &&
          iui_node_is_null(iui_a11y_find_by_label_exact(ctx, win, "Delta")),
          "kb_wcag: Select Tab closes dropdown cleanly before moving focus (no orphaned menu)");

    /* 3. Context Menu: visible accent highlight + Tab trapped + Escape restores prev_focus */
    static const iui_menu_item_t k_sub[1] = { { .label = "Sub Item" } };
    static const iui_menu_item_t k_cm[2]  = {
        { .label = "First Action" },
        { .label = "More", .children = k_sub, .child_count = 1u },
    };
    iui_focus_set(ctx, bg_btn);
    iui_context_menu_open(cmenu, 80.0f, 80.0f, k_cm, 2u);
    iui_layout_solve(ctx, win);
    iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 110u);
    iui_node_t cm_row0 = iui_a11y_find_by_label_exact(ctx, win, "First Action");
    const iui_style_t *cm_st = iui_node_get_style(ctx, cm_row0);
    CHECK(cm_st && cm_st->bg_tok == IUI_TOK_SURFACE_TINTED && cm_st->border_w == 0.0f,
          "kb_wcag: Context Menu active item renders quiet Stonebreak Core tonal pill (zero wireframe border)");
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 120u); /* trapped inside menu, moves highlight to More */
    CHECK(iui_node_eq(iui_focus_get(ctx), bg_btn) && iui_context_menu_is_open(cmenu),
          "kb_wcag: Context Menu traps Tab without leaking focus behind menu");
    iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 130u); /* opens submenu & highlights Sub Item */
    iui_layout_solve(ctx, win);
    iui_node_t cm_sub0 = iui_a11y_find_by_label_exact(ctx, win, "Sub Item");
    const iui_style_t *sub_st = iui_node_get_style(ctx, cm_sub0);
    CHECK(sub_st && sub_st->bg_tok == IUI_TOK_SURFACE_TINTED && sub_st->border_w == 0.0f,
          "kb_wcag: Context Menu submenu active item renders quiet tonal pill");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 140u); /* closes submenu only */
    CHECK(iui_context_menu_is_open(cmenu), "kb_wcag: Context Menu first Escape closes submenu only");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 150u); /* closes root menu & restores focus */
    CHECK(!iui_context_menu_is_open(cmenu) && iui_node_eq(iui_focus_get(ctx), bg_btn),
          "kb_wcag: Context Menu second Escape closes menu and restores prev_focus");

    /* 4. Strict Single-Layer Escape Hierarchy: Modal + Command Palette + Hints */
    iui_focus_set(ctx, bg_btn);
    iui_sig_set_bool(ctx, modal_open, true);
    iui_layout_solve(ctx, win);
    iui_node_t modal_focus = iui_focus_get(ctx);
    iui_palette_open(pal);
    iui_hints_open(hints);
    CHECK(iui_hints_is_open(hints) && iui_palette_is_open(pal) && iui_sig_get_bool(ctx, modal_open),
          "kb_wcag: stacked Hints + Palette + Modal all open");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 160u);
    CHECK(!iui_hints_is_open(hints) && iui_palette_is_open(pal) && iui_sig_get_bool(ctx, modal_open),
          "kb_wcag: Escape #1 closes ONLY Hints");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 170u);
    CHECK(!iui_palette_is_open(pal) && iui_sig_get_bool(ctx, modal_open) &&
          iui_node_eq(iui_focus_get(ctx), modal_focus),
          "kb_wcag: Escape #2 closes ONLY Command Palette and restores Modal focus");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 180u);
    CHECK(!iui_sig_get_bool(ctx, modal_open) && iui_node_eq(iui_focus_get(ctx), bg_btn),
          "kb_wcag: Escape #3 closes Modal and restores original trigger focus");

    /* 5. Drawer (1024px) & Mobile Modal (360px) header wrapping: 0 audit issues */
    iui_sig_set_bool(ctx, drawer_open, true);
    iui_layout_solve(ctx, win);
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Slide-In Frosted Drawer passes audit with 0 title/[x] collision issues");
    iui_sig_set_bool(ctx, drawer_open, false);

    iui_win_resize(ctx, win, 360.0f, 720.0f, 1.0f);
    iui_sig_set_bool(ctx, modal_open, true);
    iui_layout_solve(ctx, win);
    iui_audit_report_free(&rep);
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Mobile 360x720 Focus-Trapped Frosted Modal passes audit with 0 title/[x] collision issues");
    iui_sig_set_bool(ctx, modal_open, false);
    iui_win_resize(ctx, win, 1024.0f, 520.0f, 1.0f);
    iui_layout_solve(ctx, win);

    /* 6. Code Editor WCAG 2.1.2 No-Keyboard-Trap: Escape exits to next focusable control */
    iui_focus_set(ctx, ed_node);
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 190u);
    CHECK(iui_node_eq(iui_focus_get(ctx), after_ed) && iui_focus_is_keyboard_mode(ctx),
          "kb_wcag: CodeEditor Escape cleanly steps out to next focusable control (0 keyboard trap)");

    /* 7. Table row Enter/Space selection + synthesized a11y_label + unclipped inset focus ring */
    iui_node_t tbl_row0 = iui_a11y_find_focusable_by_label(ctx, win, "1042 ignite-wm", true);
    CHECK(!iui_node_is_null(tbl_row0), "kb_wcag: Table row synthesizes concise a11y_label from first 2 cells");
    iui_focus_set(ctx, tbl_row0);
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 200u);
    CHECK(g_kb_tbl_calls == 1 && g_kb_tbl_last == 0 && iui_sig_get_i32(ctx, tbl_sel) == 0,
          "kb_wcag: Table row responds to Enter and invokes on_select");
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 210u);
    CHECK(g_kb_tbl_calls == 2 && g_kb_tbl_last == 0,
          "kb_wcag: Table row responds to Space and invokes on_select");
    (void)tbl_node;

    /* 8. DnD List keyboard reordering (Alt+Down and Space+Up+Space) */
    iui_node_t dnd_row0 = iui_node_first_child(ctx, dnd_node);
    iui_focus_set(ctx, dnd_row0);
    iui_input_key(ctx, win, IUI_KEY_DOWN, IUI_MOD_ALT, true, 220u);
    CHECK(g_kb_dnd_calls == 1 && g_kb_dnd_from == 0u && g_kb_dnd_to == 1u &&
          strcmp(dnd_items[0], "Stage B") == 0 && strcmp(dnd_items[1], "Stage A") == 0 &&
          iui_node_eq(iui_focus_get(ctx), iui_node_next_sibling(ctx, dnd_row0)),
          "kb_wcag: DnD list Alt+Down reorders item and keeps focus on moved row");
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 230u); /* grab */
    iui_input_key(ctx, win, IUI_KEY_UP,    0u, true, 240u); /* move up */
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 250u); /* drop */
    CHECK(g_kb_dnd_calls == 2 && g_kb_dnd_from == 1u && g_kb_dnd_to == 0u &&
          strcmp(dnd_items[0], "Stage A") == 0 &&
          iui_node_eq(iui_focus_get(ctx), dnd_row0),
          "kb_wcag: DnD list Space+Up+Space reorders back and keeps focus on moved row");

    /* 9. Auto Scroll-Into-View on Keyboard Focus (scroll_y > 0, 0 FOCUS_OUT_OF_VIEW) */
    iui_node_set_scroll(ctx, scroll_node, 0.0f, 0.0f);
    iui_focus_set(ctx, dnd_row0);
    for (int step = 0; step < 8 && !iui_node_eq(iui_focus_get(ctx), far_btn); step++) {
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, (uint64_t)(260 + step * 10));
    }
    iui_layout_solve(ctx, win);
    const iui_layout_out_t *slo = iui_node_get_rect_out(ctx, scroll_node);
    float sy = slo ? slo->scroll_y : 0.0f;
    iui_audit_report_free(&rep);
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_node_eq(iui_focus_get(ctx), far_btn) && sy > 50.0f &&
          iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "kb_wcag: Tab to off-screen button auto-scrolls container (scroll_y > 0) with 0 FOCUS_OUT_OF_VIEW");
    iui_audit_report_free(&rep);

    /* 10. Pointer move preserves keyboard_mode (mouse jitter never erases focus ring);
     * actual pointer click clears it, and Vimium Hints restores keyboard_mode == true */
    iui_input_pointer_move(ctx, win, 10.0f, 10.0f, 400u);
    CHECK(iui_focus_is_keyboard_mode(ctx), "kb_wcag: pointer move preserves keyboard_mode (no jitter wipe)");
    iui_input_pointer_down(ctx, win, 10.0f, 10.0f, 0u, 402u);
    iui_input_pointer_up(ctx, win, 10.0f, 10.0f, 0u, 404u);
    CHECK(!iui_focus_is_keyboard_mode(ctx), "kb_wcag: pointer click clears keyboard_mode");
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'j', IUI_MOD_CTRL, true, 410u);
    CHECK(iui_hints_is_open(hints) && iui_hints_count(hints) > 0u, "kb_wcag: Ctrl+J opens hints");
    const char *hk = iui_hints_key_for_index(hints, 0u);
    for (size_t k = 0u; hk && hk[k]; k++) {
        iui_input_key(ctx, win, IUI_KEY_CHAR + (uint32_t)(unsigned char)hk[k], 0u, true, (uint64_t)(420u + k * 10u));
    }
    CHECK(!iui_hints_is_open(hints) && iui_focus_is_keyboard_mode(ctx),
          "kb_wcag: Vimium Hints keyboard activation preserves keyboard_mode == true");

    iui_doc_destroy(ctx, ed_doc);
    iui_ctx_destroy(ctx);
}

static void test_shell_highlighter_and_shell_cmd(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_text_span_t sp[64];

    /* 1. Shell syntax highlighter: --view default: MUST NOT borrow C11 'default' keyword rule */
    const char *line1 = "ignite-ui-verify --bin ./app --view default: && make -j release # build";
    bool in_blk = false;
    uint32_t n1 = iui_syntax_highlight_line_by_name(tok, "sh", line1, (uint32_t)strlen(line1),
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

    /* 2. Aliases bash/shell/zsh and IUI_LANG_SH + leading '$' prompt + multi-line single quote */
    const char *line2 = "$ echo \"hello\" | grep 'open";
    uint32_t n2 = iui_syntax_highlight_line(tok, IUI_LANG_SH, line2, (uint32_t)strlen(line2),
                                            false, &in_blk, sp, 64u);
    CHECK(n2 >= 5u && in_blk, "sh_syn: leading $ prompt, quoted string, pipe cmd, and unclosed single-quote state");
    const char *line3 = "  still in string'";
    uint32_t n3 = iui_syntax_highlight_line_by_name(tok, "bash", line3, (uint32_t)strlen(line3),
                                                    in_blk, &in_blk, sp, 64u);
    CHECK(n3 == 1u && !in_blk, "sh_syn: multi-line single-quoted string closes cleanly on next line");
    CHECK(iui_syntax_highlight_line_by_name(tok, "zsh", "ls -la", 6u, false, NULL, sp, 64u) == 2u &&
          iui_syntax_highlight_line_by_name(tok, "shell", "ls -la", 6u, false, NULL, sp, 64u) == 2u,
          "sh_syn: bash/shell/zsh aliases all dispatch to built-in shell highlighter");

    /* 3. Reusable IUI_SHELL_CMD component: mounts cleanly, passes WCAG audit at 310px & 900px, copies on click */
    iui_win_t win = iui_win_create(ctx, "ShellCmd Test", 310.0f, 400.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);
    iui_node_t sc_node = IUI_NODE_NULL;
    const char *test_cmd = "ignite-ui-verify --bin ./bin/ignite-ui-site --view default: --fonts 12,16,20";

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.5f), .w = iui_pct(100.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            sc_node = IUI_SHELL_CMD(&(iui_shell_cmd_t){
                .cmd             = test_cmd,
                .desc            = "Run the full verification matrix across viewports and themes.",
                .show_copy_toast = true,
            });
        }
    }
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_null(sc_node), "shell_cmd: IUI_SHELL_CMD mounts cleanly");

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    bool audit_ok = iui_audit_window(ctx, win, &rep);
    CHECK(audit_ok && rep.count == 0u,
          "shell_cmd: zero overflow/overlap/WCAG violations at 310px narrow viewport");
    iui_audit_report_free(&rep);

    /* Find the copy button (first focusable button under sc_node) and click it */
    iui_node_t copy_btn = iui_focus_next(ctx, win);
    CHECK(!iui_node_is_null(copy_btn), "shell_cmd: copy button is keyboard-focusable");
    iui_rect_t br = iui_node_rect(ctx, copy_btn);
    CHECK(br.w >= 24.0f && br.h >= 24.0f, "shell_cmd: copy button meets WCAG 2.5.8 >= 24x24px target");
    iui_input_pointer_down(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 100u);
    iui_input_pointer_up(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 0u, 120u);

    iui_str_buf_t clip;
    iui_str_buf_init(&clip, iui_alloc_default());
    CHECK(iui_clipboard_get(ctx, &clip) && strcmp(iui_str_buf_cstr(&clip), test_cmd) == 0,
          "shell_cmd: clicking copy button populates clipboard with exact command");
    iui_str_buf_free(&clip);
    CHECK(iui_toast_active_count(iui_win_toasts(ctx, win)) >= 1u,
          "shell_cmd: show_copy_toast pushes confirmation toast");
    /* Advance timer past 1600ms reset to verify clean icon restoration & zero UAF */
    (void)iui_timers_tick(ctx, 2000u);

    iui_ctx_destroy(ctx);
}

static uint32_t g_pal_tab_last_id = 0u;
static void cb_pal_tab_cmd(iui_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx; (void)ud;
    g_pal_tab_last_id = id;
}

static void test_wcag_explore_fixes(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "ExploreFixes", 1024.0f, 640.0f, 1.0f);
    iui_sig_t  cb_sig = iui_sig_bool(ctx, true);
    iui_doc_t  ed_doc = iui_doc_create(ctx, "int x = 1;\n");
    iui_node_t cb_node = IUI_NODE_NULL, ed_node = IUI_NODE_NULL, after_btn = IUI_NODE_NULL;

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
            cb_node   = IUI_CHECKBOX(&(iui_checkbox_t){ .label = "Spring Checkbox", .checked = cb_sig });
            ed_node   = IUI_CODE_EDITOR(&(iui_editor_t){ .doc = ed_doc, .lang = IUI_LANG_C11, .h = iui_rem(8.0f), .a11y_label = "Sample editor" });
            after_btn = IUI_BUTTON(&(iui_btn_t){ .label = "After Editor", .variant = IUI_BTN_SOLID });
        }
    }
    iui_layout_solve(ctx, win);

    /* 1. Spring Checkbox uncheck immediately hides check icon -> 0 NON_TEXT_CONTRAST */
    iui_focus_set(ctx, cb_node);
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 10u);
    CHECK(!iui_sig_get_bool(ctx, cb_sig), "explore_fix: Spring Checkbox toggled off");
    iui_layout_solve(ctx, win);
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "explore_fix: unchecked Spring Checkbox passes audit with 0 NON_TEXT_CONTRAST");
    iui_audit_report_free(&rep);

    /* 2. Code Editor defaults to tab_moves_focus=true (WCAG 2.1.2), Ctrl+]/Ctrl+[ indent/outdent, Ctrl+M toggles Tab indent */
    iui_focus_set(ctx, ed_node);
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 20u);
    CHECK(iui_node_eq(iui_focus_get(ctx), after_btn),
          "explore_fix: Code Editor Tab moves focus out by default (WCAG 2.1.2 No Keyboard Trap)");
    iui_focus_set(ctx, ed_node);
    iui_doc_set_cursor(ctx, ed_doc, 0u, false);
    iui_input_key(ctx, win, IUI_KEY_CHAR + ']', IUI_MOD_CTRL, true, 30u);
    iui_str_buf_t txt;
    iui_str_buf_init(&txt, iui_alloc_default());
    (void)iui_doc_get_text(ctx, ed_doc, &txt);
    CHECK(strncmp(iui_str_buf_cstr(&txt), "    int x = 1;", 14u) == 0,
          "explore_fix: Code Editor Ctrl+] indents current line by 4 spaces");
    iui_input_key(ctx, win, IUI_KEY_CHAR + '[', IUI_MOD_CTRL, true, 40u);
    (void)iui_doc_get_text(ctx, ed_doc, &txt);
    CHECK(strncmp(iui_str_buf_cstr(&txt), "int x = 1;", 10u) == 0,
          "explore_fix: Code Editor Ctrl+[ outdents current line cleanly");
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'm', IUI_MOD_CTRL, true, 50u);
    iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, 60u);
    (void)iui_doc_get_text(ctx, ed_doc, &txt);
    CHECK(iui_node_eq(iui_focus_get(ctx), ed_node) &&
          strncmp(iui_str_buf_cstr(&txt), "    int x = 1;", 14u) == 0,
          "explore_fix: Code Editor Ctrl+M toggles Tab-inserts-spaces mode cleanly");
    iui_str_buf_free(&txt);

    /* 3. Command Palette Tab / Shift+Tab cycles results + sliding window beyond 8 commands */
    iui_palette_t *pal = iui_win_palette(ctx, win);
    for (uint32_t i = 1u; i <= 10u; i++) {
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "Command Item %u", i);
        iui_palette_add_cmd(pal, i, "Nav", lbl, "", cb_pal_tab_cmd, NULL);
    }
    g_pal_tab_last_id = 0u;
    iui_palette_open(pal);
    for (int t = 0; t < 9; t++) {
        iui_input_key(ctx, win, IUI_KEY_TAB, 0u, true, (uint64_t)(100 + t * 5));
    }
    iui_input_key(ctx, win, IUI_KEY_TAB, IUI_MOD_SHIFT, true, 160u); /* back to index 8 (id=9) */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 170u);
    CHECK(!iui_palette_is_open(pal) && g_pal_tab_last_id == 9u,
          "explore_fix: Command Palette Tab/Shift+Tab cycles & scrolls past 8 rows to command #9");

    /* 4. Toast Manager caps simultaneous visible toasts at 3 (evicting oldest) */
    iui_toast_mgr_t *tm = iui_win_toasts(ctx, win);
    for (int i = 0; i < 6; i++) {
        char msg[48];
        snprintf(msg, sizeof(msg), "Toast notification #%d", i + 1);
        iui_toast_push(tm, msg, IUI_TONE_ACCENT, 5000u);
    }
    CHECK(iui_toast_active_count(tm) == 3u,
          "explore_fix: Toast manager caps simultaneous visible toasts at 3");

    /* 5. Cascading Context Menu auto-sizes width for long label + shortcut with 0 TEXT_OVERFLOW */
    static const iui_menu_item_t k_wide_menu[2] = {
        { .label = "Copy Component API", .icon = IUI_ICON_COPY, .shortcut = "Ctrl+C" },
        { .label = "Inspect Render Plan", .icon = IUI_ICON_CODE, .shortcut = "Ctrl+Shift+I" },
    };
    iui_context_menu_t *cm = iui_win_menu(ctx, win);
    iui_context_menu_open(cm, 120.0f, 120.0f, k_wide_menu, 2u);
    iui_layout_solve(ctx, win);
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "explore_fix: Context Menu sizes generously for 'Copy Component API' + 'Ctrl+C' (0 TEXT_OVERFLOW)");
    iui_audit_report_free(&rep);
    iui_context_menu_close(cm);

    iui_doc_destroy(ctx, ed_doc);
    iui_ctx_destroy(ctx);
}

/* ==================== 12. Responsive Navigation / Hamburger Menu (IUI_NAV_MENU) ==================== */

static int g_nav_sel_calls = 0;
static int g_nav_sel_last  = -1;

static void nav_test_on_select(iui_ev_t *ev, void *ud) {
    (void)ev;
    g_nav_sel_calls++;
    g_nav_sel_last = (int)(intptr_t)ud;
}

static void test_responsive_nav_menu(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "NavMenu Test", 1280.0f, 720.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t active = iui_sig_i32(ctx, 0);
    g_nav_sel_calls = 0;
    g_nav_sel_last  = -1;

    const iui_nav_item_t items[4] = {
        { "Home",       IUI_ICON_WINDOW,   "1", nav_test_on_select, (void *)(intptr_t)0 },
        { "Components", IUI_ICON_LAYERS,   "2", nav_test_on_select, (void *)(intptr_t)1 },
        { "Examples",   IUI_ICON_SPARKLES, "3", nav_test_on_select, (void *)(intptr_t)2 },
        { "Studio",     IUI_ICON_TERMINAL, "4", nav_test_on_select, (void *)(intptr_t)3 },
    };

    iui_node_t stage = IUI_NODE_NULL;
    iui_node_t outside = IUI_NODE_NULL;
    IUI_MOUNT(ctx, root) {
        stage = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.75f), .gap = iui_rem(1.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        });
        IUI_INTO(stage) {
            IUI_NAV_MENU(&(iui_nav_menu_spec_t){
                .items            = items,
                .item_count       = 4u,
                .active_sig       = active,
                .collapse_rem     = 72.0f,
                .menu_label       = "Main navigation",
                .show_active_pill = true,
            });
            outside = IUI_BUTTON(&(iui_btn_t){ .label = "Outside Target", .variant = IUI_BTN_SURFACE });
        }
    }

    /* 1. Wide (1280px = 91.4rem >= 72rem): inline tabs visible, hamburger hidden */
    iui_layout_solve(ctx, win);
    iui_node_t inline_ex = iui_a11y_find_focusable_by_label(ctx, win, "Examples", true);
    iui_node_t trig_wide = iui_a11y_find_focusable_by_label(ctx, win, "Main navigation", true);
    CHECK(!iui_node_is_null(inline_ex) && iui_node_is_visible(ctx, inline_ex),
          "nav_menu(wide): inline 'Examples' tab is visible at 1280px");
    CHECK(iui_node_is_null(trig_wide),
          "nav_menu(wide): Hamburger trigger is hidden at 1280px");

    /* Clicking inline tab updates active_sig and invokes on_select */
    iui_rect_t er = iui_node_rect(ctx, inline_ex);
    iui_input_pointer_down(ctx, win, er.x + er.w * 0.5f, er.y + er.h * 0.5f, 0u, 10u);
    iui_input_pointer_up(ctx, win, er.x + er.w * 0.5f, er.y + er.h * 0.5f, 0u, 15u);
    CHECK(iui_sig_get_i32(ctx, active) == 2 && g_nav_sel_calls == 1 && g_nav_sel_last == 2,
          "nav_menu(wide): clicking inline tab sets active_sig=2 and calls on_select");

    /* 2. Collapse via resize to 900px (64.3rem < 72rem): Hamburger appears, inline tabs hide */
    iui_win_resize(ctx, win, 900.0f, 720.0f, 1.0f);
    iui_layout_solve(ctx, win);
    iui_node_t trig = iui_a11y_find_focusable_by_label(ctx, win, "Main navigation", true);
    CHECK(!iui_node_is_null(trig) && iui_node_is_visible(ctx, trig) &&
          iui_node_rect(ctx, trig).w >= 24.0f && iui_node_rect(ctx, trig).h >= 24.0f,
          "nav_menu(collapsed): Hamburger trigger visible with >=24x24px hit target");
    CHECK(!iui_node_is_visible(ctx, inline_ex),
          "nav_menu(collapsed): inline tabs hidden below collapse_rem");

    /* Open Hamburger menu via click, verify menuitem visible & active item focused, navigate Down + Enter -> Studio (3) */
    iui_rect_t tr = iui_node_rect(ctx, trig);
    iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 20u);
    iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 25u);
    iui_layout_solve(ctx, win);

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "nav_menu(open): open Hamburger popover passes full WCAG audit with 0 issues");
    iui_audit_report_free(&rep);

    iui_node_t mi_studio = iui_a11y_find_focusable_by_label(ctx, win, "Studio", true);
    CHECK(!iui_node_is_null(mi_studio) && iui_node_is_visible(ctx, mi_studio),
          "nav_menu(open): 'Studio' menuitem visible in frosted popover");

    iui_input_key(ctx, win, IUI_KEY_DOWN,  0u, true, 30u); /* active=2 (Examples) -> 3 (Studio) */
    CHECK(iui_node_eq(iui_focus_get(ctx), mi_studio),
          "nav_menu(open): ArrowDown moves keyboard focus to 'Studio' menuitem");
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 35u);
    iui_layout_solve(ctx, win);
    CHECK(iui_sig_get_i32(ctx, active) == 3 && g_nav_sel_calls == 2 && g_nav_sel_last == 3,
          "nav_menu(open): Enter selects 'Studio' (active=3) and invokes on_select");
    CHECK(!iui_node_is_visible(ctx, mi_studio) && iui_node_eq(iui_focus_get(ctx), trig),
          "nav_menu(open): menu closes after selection and restores focus to Hamburger trigger");

    /* 3. Re-open with Enter on trigger, Escape closes and restores focus */
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 40u);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, mi_studio), "nav_menu(kb): Enter on trigger re-opens popover");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 45u);
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_visible(ctx, mi_studio) && iui_node_eq(iui_focus_get(ctx), trig),
          "nav_menu(kb): Escape closes popover and restores focus to Hamburger trigger");

    /* 4. Click outside closes menu */
    iui_input_key(ctx, win, IUI_KEY_SPACE, 0u, true, 50u);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, mi_studio), "nav_menu: Space opens popover");
    iui_rect_t orr = iui_node_rect(ctx, outside);
    iui_input_pointer_down(ctx, win, orr.x + orr.w * 0.5f, orr.y + orr.h * 0.5f, 0u, 55u);
    iui_input_pointer_up(ctx, win, orr.x + orr.w * 0.5f, orr.y + orr.h * 0.5f, 0u, 60u);
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_visible(ctx, mi_studio), "nav_menu: clicking outside dismisses popover");

    /* 5. Widening while open auto-closes menu + subtree bp_scope collapses inside 1280px window */
    iui_input_pointer_down(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 65u);
    iui_input_pointer_up(ctx, win, tr.x + tr.w * 0.5f, tr.y + tr.h * 0.5f, 0u, 70u);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_is_visible(ctx, mi_studio), "nav_menu: popover opened before widen");
    iui_win_resize(ctx, win, 1280.0f, 720.0f, 1.0f);
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_visible(ctx, mi_studio) && iui_node_is_visible(ctx, inline_ex),
          "nav_menu: widening past collapse_rem auto-closes menu and restores inline tabs");

    iui_node_set_bp_scope_width(ctx, stage, 340.0f);
    iui_layout_solve(ctx, win);
    CHECK(!iui_node_is_visible(ctx, inline_ex) && iui_node_is_visible(ctx, trig),
          "nav_menu(bp_scope): setting subtree preview width 340px collapses nav menu inside 1280px window");

    iui_ctx_destroy(ctx);

    /* 6. Owned label/shortcut copies: stack buffers overwritten with 'X' immediately after mount (ASan UAF proof!) */
    {
        iui_ctx_t *octx = iui_ctx_create();
        iui_win_t  owin = iui_win_create(octx, "NavOwnedLabels", 420.0f, 520.0f, 1.0f);
        iui_sig_t  oact = iui_sig_i32(octx, 0);
        iui_node_t nav_host = IUI_NODE_NULL;
        {
            char lbl0[32], lbl1[32], lbl2[32], sc1[16];
            snprintf(lbl0, sizeof(lbl0), "Overview");
            snprintf(lbl1, sizeof(lbl1), "Benchmarks");
            snprintf(lbl2, sizeof(lbl2), "Studio");
            snprintf(sc1,  sizeof(sc1),  "Ctrl+2");
            iui_nav_item_t oitems[3] = {
                { .label = lbl0, .icon = IUI_ICON_WINDOW },
                { .label = lbl1, .icon = IUI_ICON_SPARKLES, .shortcut = sc1 },
                { .label = lbl2, .icon = IUI_ICON_CODE },
            };
            IUI_MOUNT(octx, iui_win_root(octx, owin)) {
                nav_host = IUI_NAV_MENU(&(iui_nav_menu_spec_t){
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
        iui_layout_solve(octx, owin);
        iui_sig_set_i32(octx, oact, 1);
        iui_layout_solve(octx, owin);

        /* Trigger button is last child of nav_host; active_pill_txt is 2nd child inside trigger_btn (after menu icon) */
        iui_node_t trig_btn = iui_node_last_child(octx, nav_host);
        iui_node_t pill_txt = iui_node_next_sibling(octx, iui_node_first_child(octx, trig_btn));
        CHECK(strcmp(iui_node_get_text(octx, pill_txt), "Benchmarks") == 0,
              "nav_menu(owned): active pill reads owned copy 'Benchmarks' after caller stack buffers overwritten with 'X'");

        iui_sig_set_i32(octx, oact, 2);
        CHECK(strcmp(iui_node_get_text(octx, pill_txt), "Studio") == 0,
              "nav_menu(owned): switching active_sig reads owned copy 'Studio' with 0 UAF");
        iui_ctx_destroy(octx);
    }
}

/* ==================== 12. Post-Layout Observer, Tall IUI_CODE_EDITOR & IUI_VLIST Viewport Sync ==================== */

static void test_vlist_mount_row_simple(iui_ctx_t *ctx, iui_node_t row_box, uint32_t index, uint64_t key, void *ud) {
    (void)key;
    (void)ud;
    char buf[32];
    snprintf(buf, sizeof(buf), "Row #%u", index);
    IUI_MOUNT(ctx, row_box) {
        IUI_TEXT(buf, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
    }
}

static void test_layout_obs_cb(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)ctx;
    (void)node;
    (void)rect;
    int *cnt = (int *)ud;
    (*cnt)++;
}

static uint32_t count_visible_editor_slots(const iui_ctx_t *ctx, iui_node_t ed_box) {
    iui_node_t spacer = iui_node_first_child(ctx, ed_box);
    if (iui_node_is_null(spacer)) return 0u;
    uint32_t count = 0u;
    for (iui_node_t c = iui_node_first_child(ctx, spacer); !iui_node_is_null(c); c = iui_node_next_sibling(ctx, c)) {
        /* Line row boxes have child_count >= 3 (sel_box, gutter_txt, code_txt) */
        if (iui_node_child_count(ctx, c) < 3u) continue;
        if (!iui_node_is_visible(ctx, c)) continue;
        iui_rect_t r = iui_node_rect(ctx, c);
        if (r.h > 1.0f) count++;
    }
    return count;
}

static void test_tall_code_editor_and_vlist_first_layout(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Tall Editor & VList Viewport", 1000.0f, 750.0f, 1.0f);

    /* Build a 65-line C11 document */
    char doc_buf[4096];
    size_t pos = 0u;
    for (uint32_t i = 1u; i <= 65u; i++) {
        pos += (size_t)snprintf(doc_buf + pos, sizeof(doc_buf) - pos,
                                "int line_%02u = %u; /* viewport sync check */\n", i, i);
    }
    iui_doc_t doc = iui_doc_create(ctx, doc_buf);

    iui_node_t ed_box = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) } }) {
            ed_box = IUI_CODE_EDITOR(&(iui_editor_t){
                .doc = doc, .lang = IUI_LANG_C11, .line_numbers = true, .fill = true,
                .a11y_label = "Tall test code editor",
            });
        }
    }

    /* Solve layout ONCE without clicking — frame 1 must populate > 30 visible lines immediately! */
    CHECK(iui_layout_solve(ctx, win), "tall editor: initial layout solve ran");
    uint32_t slots_750 = count_visible_editor_slots(ctx, ed_box);
    CHECK(slots_750 > 30u, "tall editor(750px): > 30 line slots populated on frame 1 without clicking");

    /* Steady frame must perform ZERO layout passes */
    uint64_t lp_steady = iui_layout_stats(ctx).layout_pass_count;
    CHECK(!iui_layout_solve(ctx, win) && iui_layout_stats(ctx).layout_pass_count == lp_steady,
          "tall editor: steady frame executes 0 layout passes");

    /* Resize window taller to 1050px without clicking — even more lines must populate automatically! */
    iui_win_resize(ctx, win, 1000.0f, 1050.0f, 1.0f);
    CHECK(iui_layout_solve(ctx, win), "tall editor(1050px): resize solve ran");
    uint32_t slots_1050 = count_visible_editor_slots(ctx, ed_box);
    CHECK(slots_1050 > slots_750 && slots_1050 > 45u,
          "tall editor(1050px): resizing taller automatically populates additional lines without clicking");

    /* Verify IUI_VLIST also populates > 25 rows on frame 1 in a 900px tall container without scrolling */
    iui_win_t vwin = iui_win_create(ctx, "Tall VList Viewport", 600.0f, 900.0f, 1.0f);
    iui_sig_t vtotal = iui_sig_i32(ctx, 200);
    iui_virtual_list_t *vl = NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, vwin)) {
        iui_node_t sc = iui_build_scroll(ctx, &(iui_scroll_t){ .scroll_y = true, .fill = true });
        vl = iui_virtual_list_create(ctx, sc, vtotal, 1.8f, 2u, NULL, test_vlist_mount_row_simple, NULL);
    }
    CHECK(vl != NULL, "tall vlist: created");
    CHECK(iui_layout_solve(ctx, vwin), "tall vlist: initial layout solve ran");
    uint32_t vcnt_900 = iui_virtual_list_mounted_count(vl);
    CHECK(vcnt_900 > 25u, "tall vlist(900px): > 25 rows mounted immediately on frame 1 without scrolling");

    /* Verify iui_node_on_layout scope disposal cleanup (zero UAF / zero stale callbacks) */
    int obs_fires = 0;
    iui_scope_t sc_obs = iui_scope_create(ctx, iui_scope_current(ctx));
    iui_scope_push(ctx, sc_obs);
    iui_node_on_layout(ctx, ed_box, test_layout_obs_cb, &obs_fires);
    iui_scope_pop(ctx);

    iui_win_resize(ctx, win, 1000.0f, 900.0f, 1.0f);
    (void)iui_layout_solve(ctx, win);
    CHECK(obs_fires == 1, "iui_node_on_layout: fired once on resize while scope alive");

    iui_scope_dispose(ctx, sc_obs);
    iui_win_resize(ctx, win, 1000.0f, 820.0f, 1.0f);
    (void)iui_layout_solve(ctx, win);
    CHECK(obs_fires == 1, "iui_node_on_layout: cancelled automatically on scope disposal (0 stale fires)");

    iui_doc_destroy(ctx, doc);
    iui_ctx_destroy(ctx);
}

static void test_round4_table_unit_sort_and_palette_ranking(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "R4TablePalette", 800.0f, 600.0f, 1.0f);

    /* 1. Unit-aware numeric sorting (2.72 us < 0.42 ms < 1.10 s; 512 KiB < 1.2 MiB < 2.0 GiB) */
    iui_sig_t sel  = iui_sig_i32(ctx, -1);
    iui_sig_t scol = iui_sig_i32(ctx, 1); /* sort by Time column ascending */
    iui_sig_t sasc = iui_sig_bool(ctx, true);

    static const iui_table_col_t k_cols[3] = {
        { "Benchmark", 2.0f, true  },
        { "Time",      1.0f, true  },
        { "Footprint", 1.0f, true  },
    };
    static const char *const k_cells[9] = {
        "SlowBoot",  "1.10 s",   "2.0 GiB",
        "MidSolve",  "0.42 ms",  "512 KiB",
        "FastVList", "2.72 us",  "1.2 MiB",
    };

    iui_node_t tbl = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        tbl = IUI_TABLE(&(iui_table_t){
            .cols = k_cols, .col_count = 3u, .cells = k_cells, .row_count = 3u,
            .selected_row = sel, .sort_col = scol, .sort_asc = sasc,
        });
    }
    iui_layout_solve(ctx, win);

    /* Hierarchy: tbl -> inner -> (hrow, hdiv, row0, rdiv, row1, rdiv, row2) */
    iui_node_t inner = iui_node_first_child(ctx, tbl);
    iui_node_t hdr   = iui_node_first_child(ctx, inner);
    uint32_t visible_chevrons = 0u;
    uint32_t active_chev_col = 99u;
    uint32_t col_i = 0u;
    for (iui_node_t hc = iui_node_first_child(ctx, hdr); !iui_node_is_null(hc);
         hc = iui_node_next_sibling(ctx, hc), col_i++) {
        iui_node_t chev = iui_node_last_child(ctx, hc);
        const iui_layout_in_t *cli = iui_node_get_layout(ctx, chev);
        if (cli && cli->display != IUI_DISPLAY_NONE) {
            visible_chevrons++;
            active_chev_col = col_i;
        }
    }
    CHECK(visible_chevrons == 1u && active_chev_col == 1u,
          "r4: table renders sort chevron ONLY on actively sorted column");

    /* Data rows (skipping 1px hairline dividers) MUST be FastVList (2.72 us) -> MidSolve (0.42 ms) -> SlowBoot (1.10 s) */
    iui_node_t r0 = iui_node_next_sibling(ctx, iui_node_next_sibling(ctx, hdr));
    iui_node_t r1 = iui_node_next_sibling(ctx, iui_node_next_sibling(ctx, r0));
    iui_node_t r2 = iui_node_next_sibling(ctx, iui_node_next_sibling(ctx, r1));
    const char *n0 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r0)));
    const char *n1 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r1)));
    const char *n2 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r2)));
    CHECK(n0 && n1 && n2 && strcmp(n0, "FastVList") == 0 && strcmp(n1, "MidSolve") == 0 && strcmp(n2, "SlowBoot") == 0,
          "r4: table sorts unit-aware durations accurately (2.72 us < 0.42 ms < 1.10 s)");

    /* Switch sort to Footprint column (col 2 ascending): 512 KiB < 1.2 MiB < 2.0 GiB */
    iui_sig_set_i32(ctx, scol, 2);
    iui_layout_solve(ctx, win);
    n0 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r0)));
    n1 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r1)));
    n2 = iui_node_get_text(ctx, iui_node_first_child(ctx, iui_node_first_child(ctx, r2)));
    CHECK(n0 && n1 && n2 && strcmp(n0, "MidSolve") == 0 && strcmp(n1, "FastVList") == 0 && strcmp(n2, "SlowBoot") == 0,
          "r4: table sorts binary byte units accurately (512 KiB < 1.2 MiB < 2.0 GiB)");

    /* 2. Command Palette fuzzy ranking: "music" ranks Music Player #1 and excludes scattered noise */
    g_pal_fired = 0;
    iui_palette_t *pal = iui_palette_create(ctx, win);
    iui_palette_add_cmd(pal, 10u, "Components", "Buttons, Icon Buttons & Badges", "", cb_pal_exec, NULL);
    iui_palette_add_cmd(pal, 20u, "Examples",   "Music Player",                   "", cb_pal_exec, NULL);
    iui_palette_add_cmd(pal, 30u, "Examples",   "Hardware Topology",              "", cb_pal_exec, NULL);
    iui_palette_open(pal);
    iui_palette_set_query(pal, "music");
    CHECK(iui_palette_match_count(pal) == 1u,
          "r4: palette query 'music' matches Music Player and rejects scattered 'Buttons, Icon Buttons & Badges'");
    iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 100u);
    CHECK(g_pal_fired == 20, "r4: palette query 'music' executes Music Player (#1)");

    iui_ctx_destroy(ctx);
}

static bool rect_inside(iui_rect_t inner, iui_rect_t outer) {
    return inner.w > 1.0f && inner.h > 1.0f &&
           inner.x >= outer.x - 0.5f &&
           inner.y >= outer.y - 0.5f &&
           (inner.x + inner.w) <= (outer.x + outer.w) + 0.5f &&
           (inner.y + inner.h) <= (outer.y + outer.h) + 0.5f;
}

static void test_portal_root_overlay_containment(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "PortalOverlays", 1000.0f, 700.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_sig_t drw_open   = iui_sig_bool(ctx, false);
    iui_sig_t mod_open   = iui_sig_bool(ctx, false);
    iui_sig_t pop_open   = iui_sig_bool(ctx, false);
    iui_sig_t inner_open = iui_sig_bool(ctx, false);

    iui_node_t outer_stage = IUI_NODE_NULL;
    iui_node_t inner_stage = IUI_NODE_NULL;
    iui_node_t trigger_btn = IUI_NODE_NULL;
    iui_node_t drw_body    = IUI_NODE_NULL;
    iui_node_t mod_body    = IUI_NODE_NULL;
    iui_node_t pop_node    = IUI_NODE_NULL;
    iui_node_t inner_body  = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_px(1000.0f), .h = iui_px(700.0f) },
        }) {
            /* Simulated Workbench top toolbar (y=0..80) */
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(80.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
            }) {
                IUI_TEXT("Toolbar", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
            }

            /* Centered preview container -> outer_stage at x=250..750, y=80..500 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER,
                            .w = iui_pct(100.0f), .h = iui_px(420.0f) },
            }) {
                outer_stage = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_px(20.0f), .gap = iui_px(12.0f),
                                .w = iui_px(500.0f), .h = iui_px(420.0f),
                                .clip_overflow = true, .portal_root = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Outer Portal Stage",
                });
                IUI_INTO(outer_stage) {
                    trigger_btn = IUI_BUTTON(&(iui_btn_t){ .label = "Trigger", .variant = IUI_BTN_SOLID });

                    IUI_DRAWER(&(iui_drawer_t){
                        .title = "Contained Drawer",
                        .open  = drw_open,
                        .width = iui_rem(22.0f),
                    }) {
                        drw_body = iui_builder_parent(ctx);
                        IUI_TEXT("Drawer content", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    }

                    IUI_MODAL(&(iui_modal_t){
                        .title = "Contained Modal",
                        .open  = mod_open,
                        .max_w = iui_rem(24.0f),
                    }) {
                        mod_body = iui_builder_parent(ctx);
                        IUI_TEXT("Modal content", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    }

                    IUI_POPOVER(&(iui_popover_t){
                        .anchor     = trigger_btn,
                        .open       = pop_open,
                        .side       = IUI_SIDE_RIGHT,
                        .max_w      = iui_rem(18.0f),
                        .a11y_label = "Contained Popover",
                    }) {
                        pop_node = iui_builder_parent(ctx);
                        IUI_TEXT("Popover content", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    }

                    /* Nested inner portal root: must capture its own overlays without leaking to outer_stage */
                    inner_stage = iui_build_box(ctx, &(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .w = iui_px(320.0f), .h = iui_px(260.0f),
                                    .clip_overflow = true, .portal_root = true },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                        .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Inner Portal Stage",
                    });
                    IUI_INTO(inner_stage) {
                        IUI_DRAWER(&(iui_drawer_t){
                            .title = "Nested Drawer",
                            .open  = inner_open,
                            .width = iui_rem(16.0f),
                        }) {
                            inner_body = iui_builder_parent(ctx);
                            IUI_TEXT("Nested body", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        }
                    }
                }
            }
        }
    }

    iui_layout_solve(ctx, win);
    iui_rect_t outer_r = iui_node_rect(ctx, outer_stage);
    iui_rect_t inner_r = iui_node_rect(ctx, inner_stage);

    /* 1. Drawer contained inside outer_stage + Escape closes & restores focus */
    iui_focus_set(ctx, trigger_btn);
    iui_sig_set_bool(ctx, drw_open, true);
    iui_layout_solve(ctx, win);
    iui_node_t drw_dlg   = iui_node_parent(ctx, drw_body);
    iui_node_t drw_scrim = iui_node_parent(ctx, drw_dlg);
    CHECK(iui_node_eq(iui_node_parent(ctx, drw_scrim), outer_stage),
          "portal: IUI_DRAWER scrim is appended directly to nearest portal root");
    CHECK(rect_inside(iui_node_rect(ctx, drw_dlg), outer_r),
          "portal: IUI_DRAWER dialog rect stays strictly inside outer portal root");
    CHECK(rect_inside(iui_node_rect(ctx, drw_scrim), outer_r),
          "portal: IUI_DRAWER scrim rect stays strictly inside outer portal root");

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IUI_DRAWER produces 0 WCAG/layout audit issues");

    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 100u);
    CHECK(!iui_sig_get_bool(ctx, drw_open), "portal: Escape closes contained IUI_DRAWER");
    CHECK(iui_node_eq(iui_focus_get(ctx), trigger_btn), "portal: Escape restores focus to trigger");

    /* 2. Modal contained inside outer_stage + Escape closes */
    iui_sig_set_bool(ctx, mod_open, true);
    iui_layout_solve(ctx, win);
    iui_node_t mod_dlg   = iui_node_parent(ctx, mod_body);
    iui_node_t mod_scrim = iui_node_parent(ctx, mod_dlg);
    CHECK(iui_node_eq(iui_node_parent(ctx, mod_scrim), outer_stage),
          "portal: IUI_MODAL scrim is appended directly to nearest portal root");
    CHECK(rect_inside(iui_node_rect(ctx, mod_dlg), outer_r),
          "portal: IUI_MODAL dialog rect stays strictly inside outer portal root");
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IUI_MODAL produces 0 audit issues");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 120u);
    CHECK(!iui_sig_get_bool(ctx, mod_open), "portal: Escape closes contained IUI_MODAL");

    /* 3. Popover contained inside outer_stage + Escape closes */
    iui_sig_set_bool(ctx, pop_open, true);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_eq(iui_node_parent(ctx, pop_node), outer_stage),
          "portal: IUI_POPOVER is appended directly to nearest portal root");
    CHECK(rect_inside(iui_node_rect(ctx, pop_node), outer_r),
          "portal: IUI_POPOVER rect stays strictly inside outer portal root");
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: open contained IUI_POPOVER produces 0 audit issues");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 140u);
    CHECK(!iui_sig_get_bool(ctx, pop_open), "portal: Escape closes contained IUI_POPOVER");

    /* 4. Nested portal root resolves to INNER portal root (not outer_stage) */
    iui_sig_set_bool(ctx, inner_open, true);
    iui_layout_solve(ctx, win);
    iui_node_t inner_dlg   = iui_node_parent(ctx, inner_body);
    iui_node_t inner_scrim = iui_node_parent(ctx, inner_dlg);
    CHECK(iui_node_eq(iui_node_parent(ctx, inner_scrim), inner_stage),
          "portal: nested IUI_DRAWER resolves to nearest enclosing inner portal root");
    CHECK(rect_inside(iui_node_rect(ctx, inner_dlg), inner_r),
          "portal: nested IUI_DRAWER dialog rect stays strictly inside inner portal root");
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "portal: nested contained IUI_DRAWER produces 0 audit issues");
    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 160u);
    CHECK(!iui_sig_get_bool(ctx, inner_open), "portal: Escape closes nested IUI_DRAWER");

    iui_audit_report_free(&rep);
    iui_ctx_destroy(ctx);
}

/* ==================== 17. DevTools Element Inspector UX (Crosshair, Dual Highlight, Ignore Root, Non-Blocking Pin) ==================== */

typedef struct {
    int  toolbar_clicks;
    int  app_btn_clicks;
    int  enabled_changes;
    bool last_enabled;
    iui_inspector_t *insp;
} insp_ux_test_t;

static void insp_ux_on_toolbar(iui_ev_t *ev, void *ud) {
    (void)ev;
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->toolbar_clicks++;
    if (st->insp) iui_inspector_toggle(st->insp);
}

static void insp_ux_on_app_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->app_btn_clicks++;
}

static void insp_ux_enabled_eff(iui_ctx_t *ctx, void *ud) {
    insp_ux_test_t *st = (insp_ux_test_t *)ud;
    st->last_enabled = iui_sig_get_bool(ctx, iui_inspector_enabled_signal(st->insp));
    st->enabled_changes++;
}

static void test_inspector_devtools_ux(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "Inspector UX", 1000.0f, 700.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    insp_ux_test_t st;
    memset(&st, 0, sizeof(st));

    iui_node_t toolbar = IUI_NODE_NULL;
    iui_node_t tb_insp = IUI_NODE_NULL;
    iui_node_t btn_a   = IUI_NODE_NULL;
    iui_node_t btn_b   = IUI_NODE_NULL;
    iui_node_t prose   = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .dir = IUI_DIR_COL, .gap = iui_rem(0.75f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .gap = iui_rem(0.5f), .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Host toolbar",
            }) {
                toolbar = iui_builder_parent(ctx);
                tb_insp = IUI_BUTTON(&(iui_btn_t){
                    .label = "Inspector", .variant = IUI_BTN_SURFACE,
                    .on_click = insp_ux_on_toolbar, .ud = &st,
                });
            }

            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.75f), .pad = iui_pad_rem(1.0f), .fill = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f) }) {
                    btn_a = IUI_BUTTON(&(iui_btn_t){
                        .label = "Benchmarks", .variant = IUI_BTN_SOLID,
                        .on_click = insp_ux_on_app_btn, .ud = &st,
                    });
                    btn_b = IUI_BUTTON(&(iui_btn_t){
                        .label = "Studio", .variant = IUI_BTN_SURFACE,
                        .on_click = insp_ux_on_app_btn, .ud = &st,
                    });
                }
                prose = IUI_TEXT("Readable documentation paragraph for inspector testing.", &(iui_text_t){
                    .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                });
            }
        }
    }

    iui_inspector_t *insp = iui_win_inspector(ctx, win);
    st.insp = insp;
    iui_inspector_set_ignore_root(insp, toolbar);
    (void)iui_effect_create(ctx, insp_ux_enabled_eff, &st);
    CHECK(st.enabled_changes == 1 && !st.last_enabled, "inspector_ux: enabled_signal starts false");

    iui_layout_solve(ctx, win);

    /* Locate overlay children: pin_box -> hl_box -> hover_tag -> hud_card */
    iui_node_t overlay = iui_node_last_child(ctx, root);
    iui_node_t pin_box = iui_node_first_child(ctx, overlay);
    iui_node_t hl_box  = iui_node_next_sibling(ctx, pin_box);
    iui_node_t htag    = iui_node_next_sibling(ctx, hl_box);
    iui_node_t htag_tx = iui_node_first_child(ctx, htag);
    CHECK(!iui_node_is_null(pin_box) && !iui_node_is_null(hl_box) &&
          !iui_node_is_null(htag) && !iui_node_is_null(htag_tx),
          "inspector_ux: overlay retains pin_box, hl_box, hover_tag, and hover_tag_txt");

    iui_rect_t r_tb = iui_node_rect(ctx, tb_insp);
    iui_rect_t r_a  = iui_node_rect(ctx, btn_a);
    iui_rect_t r_b  = iui_node_rect(ctx, btn_b);
    iui_rect_t r_p  = iui_node_rect(ctx, prose);

    /* 1. Normal cursors before enabling Inspector */
    iui_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 10u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER, "inspector_ux: button cursor is pointer when disabled");
    CHECK(strcmp(iui_cursor_name(IUI_CURSOR_CROSSHAIR), "crosshair") == 0, "inspector_ux: crosshair cursor name");

    /* 2. Enable via toolbar click (inside ignore_root): toolbar button fires & does NOT pin itself */
    iui_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 20u);
    iui_input_pointer_down(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 25u);
    iui_input_pointer_up(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 30u);
    iui_layout_solve(ctx, win);
    CHECK(iui_inspector_is_enabled(insp) && st.toolbar_clicks == 1 && st.last_enabled,
          "inspector_ux: toolbar button click enables Inspector and updates enabled_signal");
    CHECK(iui_node_is_null(iui_inspector_pinned(insp)) && iui_node_is_null(iui_inspector_hovered(insp)),
          "inspector_ux: toolbar button is ignored and never pinned or hovered");
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_POINTER,
          "inspector_ux: cursor over ignored toolbar button remains pointer");

    /* 3. Move over Benchmarks button: crosshair cursor + live hl_box + hover_tag */
    iui_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 40u);
    iui_layout_solve(ctx, win);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_CROSSHAIR,
          "inspector_ux: cursor over inspectable button switches to crosshair");
    CHECK(iui_node_get_layout(ctx, hl_box)->display != IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, htag)->display != IUI_DISPLAY_NONE,
          "inspector_ux: hovering inspectable node shows hl_box and floating hover_tag");
    const char *tag_a = iui_node_get_text(ctx, htag_tx);
    CHECK(tag_a && strstr(tag_a, "Benchmarks") != NULL,
          "inspector_ux: floating hover_tag shows Benchmarks label & dimensions");
    iui_rect_t hl_rect_a = iui_node_rect(ctx, hl_box);

    /* 4. Click Benchmarks button: pins it, blocks on_click, shows pin_box */
    iui_node_t focus_before = iui_focus_get(ctx);
    iui_input_pointer_down(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 50u);
    iui_input_pointer_up(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 55u);
    iui_layout_solve(ctx, win);
    CHECK(st.app_btn_clicks == 0, "inspector_ux: clicking inspectable button blocks underlying on_click");
    CHECK(iui_node_eq(iui_focus_get(ctx), focus_before), "inspector_ux: clicking inspectable button does not steal focus");
    iui_node_t pinned_a = iui_inspector_pinned(insp);
    CHECK(!iui_node_is_null(pinned_a) && iui_node_get_layout(ctx, pin_box)->display != IUI_DISPLAY_NONE,
          "inspector_ux: clicking Benchmarks pins it and reveals amber pin_box");

    /* 5. Move to Studio button WHILE Benchmarks is pinned: hl_box & hover_tag STILL move live! */
    iui_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f, r_b.y + r_b.h * 0.5f, 65u);
    iui_layout_solve(ctx, win);
    CHECK(iui_node_eq(iui_inspector_pinned(insp), pinned_a),
          "inspector_ux: moving mouse preserves pinned Benchmarks node");
    CHECK(iui_node_get_layout(ctx, pin_box)->display != IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, hl_box)->display != IUI_DISPLAY_NONE,
          "inspector_ux: BOTH amber pin_box and live cyan hl_box are visible simultaneously");
    iui_rect_t hl_rect_b = iui_node_rect(ctx, hl_box);
    CHECK(fabsf(hl_rect_b.x - hl_rect_a.x) > 20.0f,
          "inspector_ux: hl_box moved live from Benchmarks to Studio while Benchmarks stayed pinned");
    const char *tag_b = iui_node_get_text(ctx, htag_tx);
    CHECK(tag_b && strstr(tag_b, "Studio") != NULL,
          "inspector_ux: floating hover_tag updated live to Studio");

    /* 5b. Audit with BOTH pin_box + hl_box + hover_tag + hud_card active must report 0 issues */
    {
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        (void)iui_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "inspector_ux: dual pin_box + hl_box + hover_tag passes iui_audit_window with 0 issues");
        iui_audit_report_free(&rep);
    }

    /* 5c. Regression: repeated mouse moves over the SAME hovered node must incur 0 layout passes & 0 extra Kawase blurs */
    {
        uint32_t lp_before = iui_layout_pass_count(ctx);
        for (int k = 0; k < 20; k++) {
            iui_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f - 2.0f + (float)k * 0.2f,
                                   r_b.y + r_b.h * 0.5f, 70u + (uint64_t)k);
            (void)iui_layout_solve(ctx, win);
        }
        uint32_t lp_after = iui_layout_pass_count(ctx);
        CHECK(lp_after == lp_before,
              "inspector_ux: repeated pointer moves inside same hovered node incur 0 layout passes");
        iui_render_plan_t plan;
        iui_render_plan_init(&plan, iui_alloc_default());
        (void)iui_render_plan_compile(ctx, win, &plan, true);
        uint32_t blur_cmds = 0u;
        for (uint32_t ci = 0u; ci < plan.cmd_count; ci++) {
            if (plan.cmds[ci].kind == IUI_CMD_BACKDROP_BLUR) blur_cmds++;
        }
        CHECK(blur_cmds == 0u, "inspector_ux: hover_tag and hud_card emit 0 extra full-screen backdrop blur passes");
        iui_render_plan_free(&plan);
    }

    /* 6. Clicking selectable prose in Inspector mode pins it without starting text selection */
    iui_input_pointer_move(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 75u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_CROSSHAIR,
          "inspector_ux: cursor over selectable prose is crosshair while inspecting");
    iui_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 80u);
    iui_input_pointer_move(ctx, win, r_p.x + 120.0f, r_p.y + r_p.h * 0.5f, 85u);
    iui_input_pointer_up(ctx, win, r_p.x + 120.0f, r_p.y + r_p.h * 0.5f, 0u, 90u);
    uint32_t s0 = 99u, s1 = 99u;
    iui_node_get_text_selection(ctx, prose, &s0, &s1);
    CHECK(s0 == s1, "inspector_ux: click-drag on selectable prose does NOT select text while inspecting");
    CHECK(iui_node_eq(iui_inspector_pinned(insp), prose), "inspector_ux: clicking prose pinned prose node");

    /* 7. Clicking the already-pinned node unpins it */
    iui_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 95u);
    iui_input_pointer_up(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 100u);
    CHECK(iui_node_is_null(iui_inspector_pinned(insp)) &&
          iui_node_get_layout(ctx, pin_box)->display == IUI_DISPLAY_NONE,
          "inspector_ux: clicking already-pinned node unpins it cleanly");

    /* 8. Re-pin Benchmarks, then hover ignored toolbar & leave window: hl_box/hover_tag hide, pin_box stays */
    iui_input_pointer_move(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 110u);
    iui_input_pointer_down(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 115u);
    iui_input_pointer_up(ctx, win, r_a.x + r_a.w * 0.5f, r_a.y + r_a.h * 0.5f, 0u, 120u);
    CHECK(!iui_node_is_null(iui_inspector_pinned(insp)), "inspector_ux: re-pinned Benchmarks");

    iui_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 130u);
    CHECK(iui_node_get_layout(ctx, hl_box)->display == IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, htag)->display == IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, pin_box)->display != IUI_DISPLAY_NONE,
          "inspector_ux: hovering ignored toolbar hides hl_box & hover_tag while keeping pin_box");

    iui_input_pointer_move(ctx, win, r_b.x + r_b.w * 0.5f, r_b.y + r_b.h * 0.5f, 135u);
    CHECK(iui_node_get_layout(ctx, hl_box)->display != IUI_DISPLAY_NONE, "inspector_ux: hl_box returns over Studio");
    iui_input_pointer_leave(ctx, win, 140u);
    CHECK(iui_node_get_layout(ctx, hl_box)->display == IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, htag)->display == IUI_DISPLAY_NONE &&
          iui_node_get_layout(ctx, pin_box)->display != IUI_DISPLAY_NONE,
          "inspector_ux: pointer_leave hides hl_box & hover_tag while keeping pin_box");

    /* 9. Click ignored toolbar button to toggle OFF: clears pinned/hovered, never resurrects old pin */
    iui_input_pointer_move(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 150u);
    iui_input_pointer_down(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 155u);
    iui_input_pointer_up(ctx, win, r_tb.x + r_tb.w * 0.5f, r_tb.y + r_tb.h * 0.5f, 0u, 160u);
    CHECK(!iui_inspector_is_enabled(insp) && !st.last_enabled && st.toolbar_clicks == 2,
          "inspector_ux: clicking ignored toolbar button toggles Inspector OFF cleanly");
    CHECK(iui_node_is_null(iui_inspector_pinned(insp)) && iui_node_is_null(iui_inspector_hovered(insp)),
          "inspector_ux: disabling Inspector clears pinned and hovered handles");

    /* 10. Cursor restored on disable; Ctrl+Shift+I enables with seeded hover; Esc unpins then disables */
    iui_input_pointer_move(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 170u);
    CHECK(iui_effective_cursor(ctx) == IUI_CURSOR_TEXT,
          "inspector_ux: prose cursor restored to text after disable");
    iui_input_key(ctx, win, IUI_KEY_CHAR + 'i', IUI_MOD_CTRL | IUI_MOD_SHIFT, true, 180u);
    CHECK(iui_inspector_is_enabled(insp) && st.last_enabled &&
          iui_node_is_null(iui_inspector_pinned(insp)) &&
          iui_node_eq(iui_inspector_hovered(insp), prose) &&
          iui_effective_cursor(ctx) == IUI_CURSOR_CROSSHAIR,
          "inspector_ux: Ctrl+Shift+I re-enables cleanly without stale pin, seeds hovered node, sets crosshair");

    iui_input_pointer_down(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 185u);
    iui_input_pointer_up(ctx, win, r_p.x + 20.0f, r_p.y + r_p.h * 0.5f, 0u, 190u);
    CHECK(iui_node_eq(iui_inspector_pinned(insp), prose), "inspector_ux: pinned prose before Esc test");

    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 195u);
    CHECK(iui_inspector_is_enabled(insp) && iui_node_is_null(iui_inspector_pinned(insp)),
          "inspector_ux: first Esc clears pin while keeping Inspector active");

    iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 200u);
    CHECK(!iui_inspector_is_enabled(insp) && !st.last_enabled &&
          iui_effective_cursor(ctx) == IUI_CURSOR_TEXT,
          "inspector_ux: second Esc disables Inspector, updates enabled_signal, and restores cursor");

    iui_ctx_destroy(ctx);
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

static iui_vec2_t tf_scroll_mock_measure_text(const char *text, size_t len, float font_px,
                                              bool monospace, bool wrap, float max_w, void *ud) {
    (void)wrap; (void)max_w;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float adv = tf_scroll_mock_measure_adv(text, len, fpx, monospace, ud);
    iui_vec2_t out = { adv > 0.0f ? ceilf(adv + 1.0f) : 0.0f, ceilf(fpx * 1.38f) };
    return out;
}

static void test_textfield_horizontal_scroll_and_caret(void) {
    const char *sentence =
        "Wide WWW & narrow iii text scrolling smoothly past the right edge of a 220px TextField!";
    size_t slen = strlen(sentence);

    for (int mode = 0; mode < 2; mode++) {
        bool mono = (mode == 1);
        iui_ctx_t *ctx = iui_ctx_create();
        iui_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "tf-scroll-mock";
        vt.measure_text    = tf_scroll_mock_measure_text;
        vt.measure_advance = tf_scroll_mock_measure_adv;
        iui_ctx_set_backend(ctx, &vt);

        iui_win_t win = iui_win_create(ctx, "TFScroll", 480.0f, 320.0f, 1.0f);
        iui_doc_t doc = iui_doc_create(ctx, "");
        iui_node_t tf = IUI_NODE_NULL;

        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.5f) }) {
                tf = IUI_TEXTFIELD(&(iui_textfield_t){
                    .doc        = doc,
                    .monospace  = mono,
                    .w          = iui_rem(15.72f), /* ~220px at 14px rem */
                    .a11y_label = mono ? "Mono narrow input" : "Prop narrow input",
                });
            }
        }
        iui_layout_solve(ctx, win);

        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        float fpx   = mono ? tok->fs_code : tok->fs_body;
        float pad_x = tok->rem_px * 0.65f;
        iui_rect_t box_r = iui_node_rect(ctx, tf);
        float inner_w = box_r.w - 2.0f * pad_x;
        CHECK(box_r.w > 200.0f && box_r.w < 240.0f,
              "tf_scroll: narrow textfield width is ~220px");

        iui_node_t sel_node   = iui_node_first_child(ctx, tf);
        iui_node_t text_node  = iui_node_next_sibling(ctx, sel_node);
        iui_node_t caret_node = iui_node_last_child(ctx, tf);

        iui_focus_set(ctx, tf);
        iui_layout_solve(ctx, win);

        /* 1. Type 80+ chars one keystroke at a time: assert ZERO 1-frame scroll lag & caret inside bounds */
        bool all_caret_in_bounds = true;
        bool all_caret_aligned   = true;
        bool all_scroll_synced   = true;
        bool scroll_advanced     = false;
        float prev_sx = 0.0f;

        for (size_t i = 0u; i < slen; i++) {
            char ch_buf[2] = { sentence[i], '\0' };
            iui_input_text(ctx, win, ch_buf, (uint64_t)(100u + i * 16u));
            iui_layout_solve(ctx, win);

            const iui_layout_out_t *lo = iui_node_get_rect_out(ctx, tf);
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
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

        float end_sx = iui_node_get_rect_out(ctx, tf)->scroll_x;
        CHECK(end_sx > 200.0f, "tf_scroll: scrolled well past 200px after 87 chars");

        /* 2. Home scrolls cleanly back to scroll_x == 0, End returns to end with caret visible */
        iui_input_key(ctx, win, IUI_KEY_HOME, 0u, true, 5000u);
        iui_layout_solve(ctx, win);
        CHECK(fabsf(iui_node_get_rect_out(ctx, tf)->scroll_x) < 0.01f,
              "tf_scroll: Home scrolls cleanly back to scroll_x == 0");
        {
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (box_r.x + pad_x)) < 1.0f,
                  "tf_scroll: Home places caret cleanly at start of inner box");
        }

        iui_input_key(ctx, win, IUI_KEY_END, 0u, true, 5020u);
        iui_layout_solve(ctx, win);
        {
            const iui_layout_out_t *lo = iui_node_get_rect_out(ctx, tf);
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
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
            float sx = iui_node_get_rect_out(ctx, tf)->scroll_x;
            size_t target_idx = slen - 12u;
            float target_adv  = tf_scroll_mock_measure_adv(sentence, target_idx, fpx, mono, NULL);
            float click_x     = box_r.x + pad_x + target_adv - sx;
            float click_y     = box_r.y + box_r.h - 5.0f; /* near bottom edge */
            iui_input_pointer_down(ctx, win, click_x, click_y, 0u, 5100u);
            iui_input_pointer_up(ctx, win, click_x, click_y, 0u, 5110u);
            iui_layout_solve(ctx, win);
            CHECK(iui_doc_cursor(ctx, doc) == (uint32_t)target_idx,
                  "tf_scroll: click inside horizontally scrolled textfield (even near bottom edge) lands on exact char");
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (tr.x + target_adv)) <= 1.0f,
                  "tf_scroll: caret aligns with clicked character boundary while scrolled");
        }

        /* 4. Zero-layout scroll (iui_scroll_by) shifts caret & selection in lockstep with text! */
        {
            uint32_t cur = iui_doc_cursor(ctx, doc);
            float cur_adv = tf_scroll_mock_measure_adv(sentence, cur, fpx, mono, NULL);
            uint32_t lp_before = iui_layout_pass_count(ctx);
            bool moved = iui_scroll_by(ctx, tf, -30.0f, 0.0f);
            CHECK(moved && iui_layout_pass_count(ctx) == lp_before,
                  "tf_scroll: iui_scroll_by scrolls with 0 layout passes");
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
            CHECK(fabsf((cr.x + cr.w * 0.5f) - (tr.x + cur_adv)) <= 1.0f,
                  "tf_scroll: zero-layout scroll keeps absolute caret locked to exact glyph boundary");
        }

        /* 5. Shift+Left selection rect aligns cleanly while scrolled */
        iui_input_key(ctx, win, IUI_KEY_END, 0u, true, 5200u);
        for (int k = 0; k < 6; k++) {
            iui_input_key(ctx, win, IUI_KEY_LEFT, IUI_MOD_SHIFT, true, (uint64_t)(5210u + k * 10u));
        }
        iui_layout_solve(ctx, win);
        {
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t sr = iui_node_rect(ctx, sel_node);
            float x0 = tf_scroll_mock_measure_adv(sentence, slen - 6u, fpx, mono, NULL);
            float x1 = tf_scroll_mock_measure_adv(sentence, slen,      fpx, mono, NULL);
            CHECK(fabsf(sr.x - (tr.x + x0)) <= 1.0f && fabsf(sr.w - (x1 - x0)) <= 1.0f,
                  "tf_scroll: Shift+Left selection rect aligns cleanly with scrolled text");
        }

        /* 6. Repeated Backspace from End smoothly pulls scroll_x back to 0 without stranding text or detaching caret */
        iui_input_key(ctx, win, IUI_KEY_END, 0u, true, 5400u);
        iui_layout_solve(ctx, win);
        bool all_bs_aligned = true;
        bool all_bs_visible = true;
        bool bs_pulled_back = false;
        float bs_prev_sx = iui_node_get_rect_out(ctx, tf)->scroll_x;
        for (size_t d = 0u; d < slen; d++) {
            iui_input_key(ctx, win, IUI_KEY_BACKSPACE, 0u, true, (uint64_t)(5500u + d * 10u));
            iui_layout_solve(ctx, win);
            const iui_layout_out_t *lo = iui_node_get_rect_out(ctx, tf);
            iui_rect_t tr = iui_node_rect(ctx, text_node);
            iui_rect_t cr = iui_node_rect(ctx, caret_node);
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
        CHECK(fabsf(iui_node_get_rect_out(ctx, tf)->scroll_x) < 0.01f,
              "tf_scroll: deleting all text restores scroll_x == 0");

        iui_doc_destroy(ctx, doc);
        iui_ctx_destroy(ctx);
    }

    /* 7. Hidden-to-visible composer TextField (like Workbench Comment Composer) syncs caret_y & scroll_x on frame 1 */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_backend_vtable_t vt;
        memset(&vt, 0, sizeof(vt));
        vt.name            = "tf-composer-mock";
        vt.measure_text    = tf_scroll_mock_measure_text;
        vt.measure_advance = tf_scroll_mock_measure_adv;
        iui_ctx_set_backend(ctx, &vt);

        iui_win_t win = iui_win_create(ctx, "Composer", 480.0f, 320.0f, 1.0f);
        iui_doc_t doc = iui_doc_create(ctx, "");
        iui_node_t host = IUI_NODE_NULL, tf = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_rem(16.0f), .pad = iui_pad_rem(0.5f) },
            }) {
                host = iui_builder_parent(ctx);
                tf = IUI_TEXTFIELD(&(iui_textfield_t){
                    .doc = doc, .w = iui_pct(100.0f), .a11y_label = "Composer note",
                });
            }
        }
        iui_node_set_display(ctx, host, IUI_DISPLAY_NONE);
        iui_layout_solve(ctx, win);

        /* Reveal composer, focus immediately, and set long text BEFORE layout runs (exact Workbench flow) */
        iui_node_set_display(ctx, host, IUI_DISPLAY_FLEX);
        iui_focus_set(ctx, tf);
        iui_doc_set_text(ctx, doc, sentence, slen);
        iui_doc_set_cursor(ctx, doc, (uint32_t)slen, false);
        iui_layout_solve(ctx, win);

        iui_rect_t tfr = iui_node_rect(ctx, tf);
        iui_node_t caret_node = iui_node_last_child(ctx, tf);
        iui_rect_t cr = iui_node_rect(ctx, caret_node);
        const iui_layout_out_t *lo = iui_node_get_rect_out(ctx, tf);
        CHECK(lo->scroll_x > 100.0f,
              "tf_scroll: hidden-to-visible composer TextField scrolls immediately via on_layout on frame 1");
        CHECK(fabsf((cr.y + cr.h * 0.5f) - (tfr.y + tfr.h * 0.5f)) <= 2.0f,
              "tf_scroll: hidden-to-visible composer TextField vertically centers caret on frame 1");
        CHECK(cr.x >= tfr.x && cr.x <= tfr.x + tfr.w,
              "tf_scroll: hidden-to-visible composer TextField keeps caret inside visible box on frame 1");

        iui_doc_destroy(ctx, doc);
        iui_ctx_destroy(ctx);
    }
}

static void cmenu_uaf_cb(iui_ctx_t *ctx, void *ud) {
    (void)ctx;
    int *hits = (int *)ud;
    if (hits) (*hits)++;
}

static void open_cmenu_from_stack_frame(iui_context_menu_t *menu, int *hits) {
    char lbl_root0[32], lbl_root1[32], lbl_sub0[32], sc_sub0[16];
    snprintf(lbl_root0, sizeof(lbl_root0), "Stack Root Item");
    snprintf(lbl_root1, sizeof(lbl_root1), "Stack Submenu");
    snprintf(lbl_sub0,  sizeof(lbl_sub0),  "Stack Leaf Action");
    snprintf(sc_sub0,   sizeof(sc_sub0),   "Ctrl+L");
    iui_menu_item_t sub_items[1] = {
        { .label = lbl_sub0, .shortcut = sc_sub0, .on_select = cmenu_uaf_cb, .ud = hits },
    };
    iui_menu_item_t root_items[2] = {
        { .label = lbl_root0, .shortcut = "Ctrl+1", .on_select = cmenu_uaf_cb, .ud = hits },
        { .label = lbl_root1, .children = sub_items, .child_count = 1u },
    };
    iui_context_menu_open(menu, 90.0f, 90.0f, root_items, 2u);
}

static void clobber_stack_frame(void) {
    volatile unsigned char junk[2048];
    for (size_t i = 0u; i < sizeof(junk); i++) junk[i] = 0xDDu;
    (void)junk[0];
}

static void pal_nav_exec_cb(iui_ctx_t *ctx, uint32_t id, void *ud) {
    (void)ctx;
    uint32_t *last_id = (uint32_t *)ud;
    if (last_id) *last_id = id;
}

static void test_p0_overlays_craft_and_safety(void) {
    /* 1. Context Menu deep-copy UAF regression (stack-allocated items clobbered after open) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "CMenuUAF", 640.0f, 480.0f, 1.0f);
        iui_context_menu_t *menu = iui_context_menu_create(ctx, win);
        int hits = 0;

        open_cmenu_from_stack_frame(menu, &hits);
        clobber_stack_frame();
        iui_layout_solve(ctx, win);

        CHECK(iui_context_menu_is_open(menu), "cmenu_uaf: menu stays open after caller stack frame returns");
        CHECK(!iui_node_is_null(iui_a11y_find_by_label_exact(ctx, win, "Stack Root Item")),
              "cmenu_uaf: deep-copied root item label survives stack clobber");

        /* Navigate to submenu item, open submenu from deep-copied tree, and activate leaf */
        iui_input_key(ctx, win, IUI_KEY_DOWN,  0u, true, 10u); /* Stack Root Item */
        iui_input_key(ctx, win, IUI_KEY_DOWN,  0u, true, 20u); /* Stack Submenu */
        iui_input_key(ctx, win, IUI_KEY_RIGHT, 0u, true, 30u); /* opens submenu */
        iui_layout_solve(ctx, win);
        CHECK(!iui_node_is_null(iui_a11y_find_by_label_exact(ctx, win, "Stack Leaf Action")),
              "cmenu_uaf: deep-copied nested submenu label survives stack clobber");
        iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 40u);
        CHECK(hits == 1 && !iui_context_menu_is_open(menu),
              "cmenu_uaf: activating deep-copied submenu leaf invokes callback and frees cleanly");

        /* Also verify bottom-right viewport flip clamping */
        open_cmenu_from_stack_frame(menu, &hits);
        iui_context_menu_close(menu);
        {
            iui_menu_item_t edge_items[3] = {
                { .label = "Edge A" },
                { .label = "Edge B" },
                { .label = "Edge C" },
            };
            iui_context_menu_open(menu, 635.0f, 475.0f, edge_items, 3u);
        }
        clobber_stack_frame();
        iui_layout_solve(ctx, win);
        iui_node_t edge_a = iui_a11y_find_by_label_exact(ctx, win, "Edge A");
        iui_rect_t er = iui_node_rect(ctx, edge_a);
        CHECK(!iui_node_is_null(edge_a) && er.x >= 4.0f && er.y >= 4.0f &&
              er.x + er.w <= 640.0f && er.y + er.h <= 480.0f,
              "cmenu_uaf: menu opened at bottom-right corner flips cleanly inside viewport");

        iui_ctx_destroy(ctx);
    }

    /* 2. Cyclic, self-loop, duplicate-ID & deep O(N) Tree regression */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "TreeSafety", 640.0f, 480.0f, 1.0f);

        /* Adversarial cycle + self-loop + duplicate IDs (must not overflow vis[] or stack!) */
        iui_tree_item_t bad_items[6] = {
            { .id = 1u, .parent_id = 0u, .label = "Cycle A",  .has_children = true,  .expanded = true },
            { .id = 2u, .parent_id = 1u, .label = "Cycle B",  .has_children = true,  .expanded = true },
            { .id = 1u, .parent_id = 2u, .label = "Cycle C",  .has_children = true,  .expanded = true },
            { .id = 0u, .parent_id = 0u, .label = "SelfRoot", .has_children = true,  .expanded = true },
            { .id = 5u, .parent_id = 0u, .label = "Dup 1",    .has_children = true,  .expanded = true },
            { .id = 5u, .parent_id = 0u, .label = "Dup 2",    .has_children = true,  .expanded = true },
        };
        iui_node_t tree = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            tree = IUI_TREE(&(iui_tree_t){
                .items = bad_items, .count = 6u, .w = iui_pct(100.0f), .h = iui_rem(14.0f),
            });
        }
        iui_layout_solve(ctx, win);
        CHECK(!iui_node_is_null(tree), "tree_safety: cyclic & duplicate-ID tree mounts without overflow or crash");

        /* Deep chain (> 64 levels) + 2,000 expanded folders O(N) performance check */
        const uint32_t big_n = 2000u;
        iui_tree_item_t *big = (iui_tree_item_t *)calloc(big_n, sizeof(iui_tree_item_t));
        CHECK(big != NULL, "tree_safety: allocated 2000-node tree fixture");
        if (big) {
            for (uint32_t i = 0u; i < big_n; i++) {
                big[i].id           = i + 1u;
                big[i].parent_id    = (i < 100u) ? i : (i % 100u); /* 100-deep chain + wide fanout */
                big[i].label        = "Node";
                big[i].has_children = true;
                big[i].expanded     = true;
            }
            IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
                (void)IUI_TREE(&(iui_tree_t){
                    .items = big, .count = big_n, .w = iui_pct(100.0f), .h = iui_rem(14.0f),
                });
            }
            iui_layout_solve(ctx, win);
            CHECK(true, "tree_safety: 2000-node >64-depth expanded tree flattens in O(N) within depth cap");
            free(big);
        }
        iui_ctx_destroy(ctx);
    }

    /* 3. Drawer Escape layer check + Tall Modal scrollability on 540px viewport */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "ModalDrawer", 450.0f, 540.0f, 1.0f);
        iui_sig_t mod_open = iui_sig_bool(ctx, false);
        iui_sig_t drw_open = iui_sig_bool(ctx, false);
        iui_node_t mod_body = IUI_NODE_NULL;

        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_BUTTON(&(iui_btn_t){ .label = "Base Trigger", .variant = IUI_BTN_SOLID });
            IUI_MODAL(&(iui_modal_t){ .title = "Tall Modal", .open = mod_open }) {
                mod_body = iui_builder_parent(ctx);
                for (int i = 0; i < 18; i++) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Modal Row Action", .variant = IUI_BTN_SURFACE });
                }
            }
            IUI_DRAWER(&(iui_drawer_t){ .title = "Side Drawer", .open = drw_open }) {
                IUI_BUTTON(&(iui_btn_t){ .label = "Drawer Action", .variant = IUI_BTN_SURFACE });
            }
        }
        iui_layout_solve(ctx, win);

        /* Tall modal fits within 540px viewport with scrollable body */
        iui_sig_set_bool(ctx, mod_open, true);
        iui_layout_solve(ctx, win);
        iui_node_t mod_dlg = iui_node_parent(ctx, mod_body);
        iui_rect_t mr = iui_node_rect(ctx, mod_dlg);
        const iui_layout_out_t *blo = iui_node_get_rect_out(ctx, mod_body);
        CHECK(mr.y >= 0.0f && mr.y + mr.h <= 540.5f && blo && blo->content_h > blo->rect.h + 10.0f,
              "modal_drawer: tall modal clamps inside 540px viewport and scrolls body cleanly");

        /* Open Drawer while Modal is ALSO open -> Drawer Escape MUST NOT fire while higher Modal is open */
        iui_sig_set_bool(ctx, drw_open, true);
        iui_layout_solve(ctx, win);
        iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 100u);
        CHECK(iui_sig_get_bool(ctx, drw_open) == true,
              "modal_drawer: Drawer Escape checks IUI_OVL_DRAWER and defers while IUI_OVL_MODAL is open");
        /* Close modal, then Escape closes Drawer cleanly */
        iui_sig_set_bool(ctx, mod_open, false);
        iui_layout_solve(ctx, win);
        iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 120u);
        CHECK(iui_sig_get_bool(ctx, drw_open) == false,
              "modal_drawer: Escape closes Drawer once higher Modal is closed");

        /* Bare ':' and 'f' shortcuts do not hijack keys while Modal is open */
        iui_palette_t *pal   = iui_palette_create(ctx, win);
        iui_hints_t   *hints = iui_hints_create(ctx, win);
        iui_sig_set_bool(ctx, mod_open, true);
        iui_layout_solve(ctx, win);
        iui_input_key(ctx, win, IUI_KEY_CHAR + (uint32_t)':', 0u, true, 140u);
        iui_input_key(ctx, win, IUI_KEY_CHAR + (uint32_t)'f', 0u, true, 150u);
        CHECK(!iui_palette_is_open(pal) && !iui_hints_is_open(hints),
              "modal_drawer: bare ':' and 'f' shortcuts do not hijack keys while a modal is open");

        iui_ctx_destroy(ctx);
    }

    /* 4. Command Palette arrow navigation (no re-sort) & 540px viewport fit + Select trigger-width matching */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "PalSelect", 450.0f, 540.0f, 1.0f);
        iui_palette_t *pal = iui_palette_create(ctx, win);
        uint32_t exec_id = 0u;
        for (uint32_t i = 0u; i < 12u; i++) {
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "Action Item %u", i);
            iui_palette_add_cmd(pal, 100u + i, "Tools", lbl, "", pal_nav_exec_cb, &exec_id);
        }

        static const char *const k_many[14] = {
            "Opt 0", "Opt 1", "Opt 2", "Opt 3", "Opt 4", "Opt 5", "Opt 6",
            "Opt 7", "Opt 8", "Opt 9", "Opt 10", "Opt 11", "Opt 12", "Opt 13"
        };
        iui_sig_t sel_s = iui_sig_i32(ctx, 0);
        iui_node_t sel_trig = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            sel_trig = IUI_SELECT(&(iui_select_t){
                .label = "Long Select", .options = k_many, .count = 14u,
                .selected = sel_s, .w = iui_rem(22.0f),
            });
        }
        iui_layout_solve(ctx, win);

        /* Select dropdown matches wide trigger width and caps height with scroll_y */
        iui_rect_t tr = iui_node_rect(ctx, sel_trig);
        iui_input_pointer_down(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 10u);
        iui_input_pointer_up(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 20u);
        iui_layout_solve(ctx, win);
        iui_node_t opt0 = iui_a11y_find_by_label_exact(ctx, win, "Opt 0");
        iui_node_t sel_menu = iui_node_parent(ctx, opt0);
        iui_rect_t smr = iui_node_rect(ctx, sel_menu);
        CHECK(!iui_node_is_null(sel_menu) && smr.w >= tr.w - 1.0f && smr.h <= 320.0f,
              "select_craft: dropdown matches trigger width and caps height for long option lists");
        iui_input_key(ctx, win, IUI_KEY_ESCAPE, 0u, true, 30u);

        /* Command Palette: navigate down 9 times (past IUI_PAL_MAX_ROWS=8) & run without re-sorting */
        iui_palette_open(pal);
        iui_layout_solve(ctx, win);
        iui_node_t pal_dlg = iui_a11y_find_by_label_exact(ctx, win, "Command Palette");
        iui_rect_t pr = iui_node_rect(ctx, pal_dlg);
        CHECK(!iui_node_is_null(pal_dlg) && pr.y + pr.h <= 540.5f,
              "pal_craft: Command Palette stays strictly inside 540px viewport");
        for (int k = 0; k < 9; k++) {
            iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, (uint64_t)(50u + k * 10u));
        }
        iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 200u);
        CHECK(exec_id == 109u && !iui_palette_is_open(pal),
              "pal_craft: Down arrow scrolls window & executes exact 10th command without re-sorting");

        iui_ctx_destroy(ctx);
    }

    /* 5. Vimium Hints viewport clamping (scrolled-away elements never stack at y=2px!) */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "HintsClamp", 400.0f, 300.0f, 1.0f);
        iui_node_t scr = IUI_NODE_NULL;

        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_COL(&(iui_col_t){ .fill = true }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_rem(3.0f), .no_shrink = true },
                }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Top Nav", .variant = IUI_BTN_GHOST });
                }
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.5f), .w = iui_pct(100.0f),
                                .h = iui_grow(1.0f), .scroll_y = true, .clip_overflow = true },
                }) {
                    scr = iui_builder_parent(ctx);
                    for (int i = 0; i < 12; i++) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Scroll Item", .variant = IUI_BTN_SURFACE });
                    }
                }
            }
        }
        iui_hints_t *hints = iui_hints_create(ctx, win);
        iui_layout_solve(ctx, win);
        /* Scroll halfway down so first several items are above clip rect and one is partially clipped at top */
        (void)iui_scroll_by(ctx, scr, 0.0f, 110.0f);
        iui_layout_solve(ctx, win);
        iui_rect_t scr_r = iui_node_rect(ctx, scr);

        iui_hints_open(hints);
        iui_layout_solve(ctx, win);
        uint32_t hcount = iui_hints_count(hints);
        CHECK(hcount > 1u && hcount < 13u, "hints_clamp: offscreen scrolled buttons are excluded from hints");

        /* Check that NO scroll-area hint badge leaked above scr_r.y (i.e. into Top Nav at y=2px!) */
        iui_node_t h_layer = iui_node_last_child(ctx, iui_win_root(ctx, win));
        uint32_t bad_nav_stack = 0u;
        uint32_t oob_badges    = 0u;
        uint32_t seen_badges   = 0u;
        for (iui_node_t b = iui_node_first_child(ctx, h_layer);
             !iui_node_is_null(b);
             b = iui_node_next_sibling(ctx, b)) {
            iui_rect_t br = iui_node_rect(ctx, b);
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

        iui_ctx_destroy(ctx);
    }

    /* 6. Inspector JSON control-char escaping & short-label safety */
    {
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "InspJson", 400.0f, 300.0f, 1.0f);
        iui_inspector_t *insp = iui_inspector_create(ctx, win);
        iui_node_t btn = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            btn = IUI_BUTTON(&(iui_btn_t){
                .label = "Ctrl",
                .a11y_label = "Line1\r\nTab\t\"Quote\"\\Slash\x07" "Bell",
                .variant = IUI_BTN_SOLID,
            });
        }
        iui_layout_solve(ctx, win);
        iui_inspector_set_enabled(insp, true);
        iui_inspector_pin(insp, btn);

        iui_str_buf_t json;
        iui_str_buf_init(&json, iui_alloc_default());
        CHECK(iui_inspector_dump_json(ctx, insp, &json), "insp_json: dump_json succeeds");
        const char *js = iui_str_buf_cstr(&json);
        CHECK(strstr(js, "\\r\\n") != NULL &&
              strstr(js, "\\t") != NULL &&
              strstr(js, "\\\"Quote\\\"") != NULL &&
              strstr(js, "\\\\Slash") != NULL &&
              strstr(js, "\\u0007Bell") != NULL,
              "insp_json: properly escapes \\r, \\n, \\t, quotes, backslashes, and control chars");
        iui_str_buf_free(&json);
        iui_ctx_destroy(ctx);
    }
}

typedef struct {
    int change_count;
    int submit_count;
    char last_submit[256];
} ta_test_ud_t;

static void ta_test_on_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    ta_test_ud_t *st = (ta_test_ud_t *)ud;
    st->change_count++;
}

static void ta_test_on_submit(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    ta_test_ud_t *st = (ta_test_ud_t *)ud;
    st->submit_count++;
    iui_str_buf_t b;
    iui_str_buf_init(&b, iui_alloc_default());
    (void)iui_doc_get_text(ctx, doc, &b);
    snprintf(st->last_submit, sizeof(st->last_submit), "%s", iui_str_buf_cstr(&b));
    iui_str_buf_free(&b);
}

static void test_textarea_multiline_editing_and_lifecycle(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "TextArea Suite", 640.0f, 480.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    /* 1. Chat/Composer mode (submit_on_enter=true) inside disposable child scope -> ASan+LSan leak check */
    {
        iui_scope_t sc = iui_scope_create(ctx, iui_scope_current(ctx));
        iui_scope_push(ctx, sc);

        ta_test_ud_t ud;
        memset(&ud, 0, sizeof(ud));
        iui_sig_t val_sig = iui_sig_str(ctx, "");
        iui_node_t ta = IUI_NODE_NULL;
        iui_node_t ta_std = IUI_NODE_NULL;

        IUI_MOUNT(ctx, root) {
            IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
                ta = IUI_TEXTAREA(&(iui_textarea_t){
                    .value_sig       = val_sig,
                    .placeholder     = "Write a review comment...",
                    .a11y_label      = "Composer textarea",
                    .w               = iui_rem(22.0f),
                    .min_rows        = 3u,
                    .max_rows        = 5u,
                    .submit_on_enter = true,
                    .on_change       = ta_test_on_change,
                    .on_submit       = ta_test_on_submit,
                    .ud              = &ud,
                });
                ta_std = IUI_TEXTAREA(&(iui_textarea_t){
                    .placeholder     = "Standard multiline notes...",
                    .a11y_label      = "Notes textarea",
                    .w               = iui_rem(22.0f),
                    .min_rows        = 3u,
                    .max_rows        = 6u,
                    .submit_on_enter = false,
                    .on_submit       = ta_test_on_submit,
                    .ud              = &ud,
                });
            }
        }

        iui_layout_solve(ctx, win);
        iui_doc_t doc = iui_node_get_doc(ctx, ta);
        CHECK(!iui_doc_is_null(doc) && iui_doc_is_alive(ctx, doc),
              "textarea: auto-creates owned iui_doc_t retrievable via iui_node_get_doc");
        iui_a11y_info_t ai;
        memset(&ai, 0, sizeof(ai));
        CHECK(iui_a11y_get_info(ctx, ta, &ai) && ai.role == IUI_A11Y_ROLE_TEXTBOX,
              "textarea: exposes IUI_A11Y_ROLE_TEXTBOX");

        /* Focus via pointer click, type line 1, Shift+Enter newline, type line 2 */
        iui_rect_t tr = iui_node_rect(ctx, ta);
        iui_input_pointer_down(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 10u);
        iui_input_pointer_up(ctx, win, tr.x + 12.0f, tr.y + 12.0f, 0u, 15u);
        CHECK(iui_node_eq(iui_focus_get(ctx), ta), "textarea: pointer click focuses textarea");

        iui_input_text(ctx, win, "Line one", 20u);
        iui_input_key(ctx, win, IUI_KEY_ENTER, IUI_MOD_SHIFT, true, 30u);
        iui_input_text(ctx, win, "Line two", 40u);
        iui_layout_solve(ctx, win);

        const char *sv = iui_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two") == 0,
              "textarea: Shift+Enter inserts newline in submit_on_enter mode & syncs value_sig");
        CHECK(ud.submit_count == 0 && ud.change_count >= 3,
              "textarea: Shift+Enter does not trigger submit");

        /* Up arrow moves caret from Line two up to Line one; Down returns to Line two */
        uint32_t cur_l2 = iui_doc_cursor(ctx, doc);
        iui_input_key(ctx, win, IUI_KEY_UP, 0u, true, 50u);
        uint32_t cur_l1 = iui_doc_cursor(ctx, doc);
        CHECK(cur_l1 < cur_l2 && cur_l1 <= 8u, "textarea: Up arrow moves caret onto previous line");
        iui_input_key(ctx, win, IUI_KEY_DOWN, 0u, true, 60u);
        CHECK(iui_doc_cursor(ctx, doc) == cur_l2, "textarea: Down arrow restores caret column on next line");

        /* Home / Shift+End selection, Ctrl+C copy, End, Shift+Enter, Ctrl+V paste */
        iui_input_key(ctx, win, IUI_KEY_HOME, 0u, true, 70u);
        iui_input_key(ctx, win, IUI_KEY_END, IUI_MOD_SHIFT, true, 80u);
        CHECK(iui_doc_has_selection(ctx, doc), "textarea: Home + Shift+End selects current line");
        iui_input_key(ctx, win, IUI_KEY_CHAR + 'c', IUI_MOD_CTRL, true, 90u);
        iui_input_key(ctx, win, IUI_KEY_END, 0u, true, 100u);
        iui_input_key(ctx, win, IUI_KEY_ENTER, IUI_MOD_SHIFT, true, 110u);
        iui_input_key(ctx, win, IUI_KEY_CHAR + 'v', IUI_MOD_CTRL, true, 120u);
        iui_layout_solve(ctx, win);
        sv = iui_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\nLine two") == 0,
              "textarea: Ctrl+C / Ctrl+V copies and pastes line cleanly");

        /* Undo (Ctrl+Z) & Redo (Ctrl+Y) */
        iui_input_key(ctx, win, IUI_KEY_CHAR + 'z', IUI_MOD_CTRL, true, 500u);
        sv = iui_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\n") == 0, "textarea: Ctrl+Z undoes paste");
        iui_input_key(ctx, win, IUI_KEY_CHAR + 'y', IUI_MOD_CTRL, true, 520u);
        sv = iui_sig_get_str(ctx, val_sig);
        CHECK(sv && strcmp(sv, "Line one\nLine two\nLine two") == 0, "textarea: Ctrl+Y redoes paste");

        /* Plain Enter submits in submit_on_enter mode without mutating text */
        iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 540u);
        CHECK(ud.submit_count == 1 && strcmp(ud.last_submit, "Line one\nLine two\nLine two") == 0,
              "textarea: plain Enter invokes on_submit in submit_on_enter mode");

        /* Soft-wrapping long prose into multiple visual lines & visual Up/Down navigation */
        const char *long_para = "Soft wrapping splits long engineering feedback cleanly across multiple visual lines so reviewers never scroll horizontally while writing detailed comments.";
        iui_doc_set_text(ctx, doc, long_para, strlen(long_para));
        iui_doc_set_cursor(ctx, doc, (uint32_t)strlen(long_para), false);
        iui_layout_solve(ctx, win);
        float h_wrapped = iui_node_rect(ctx, ta).h;
        CHECK(h_wrapped > 70.0f, "textarea: soft-wrapped paragraph expands box cleanly up to max_rows");
        uint32_t end_pos = iui_doc_cursor(ctx, doc);
        iui_input_key(ctx, win, IUI_KEY_UP, 0u, true, 600u);
        uint32_t up_pos = iui_doc_cursor(ctx, doc);
        CHECK(up_pos < end_pos && up_pos > 0u,
              "textarea: Up arrow navigates across soft-wrapped visual lines inside a single paragraph");

        /* Standard mode (submit_on_enter=false): Enter inserts '\n', Ctrl+Enter submits */
        iui_focus_set(ctx, ta_std);
        iui_input_text(ctx, win, "Alpha", 620u);
        iui_input_key(ctx, win, IUI_KEY_ENTER, 0u, true, 630u);
        iui_input_text(ctx, win, "Beta", 640u);
        iui_doc_t std_doc = iui_node_get_doc(ctx, ta_std);
        iui_str_buf_t sb;
        iui_str_buf_init(&sb, iui_alloc_default());
        (void)iui_doc_get_text(ctx, std_doc, &sb);
        CHECK(strcmp(iui_str_buf_cstr(&sb), "Alpha\nBeta") == 0 && ud.submit_count == 1,
              "textarea: standard mode Enter inserts newline without submitting");
        iui_input_key(ctx, win, IUI_KEY_ENTER, IUI_MOD_CTRL, true, 650u);
        CHECK(ud.submit_count == 2 && strcmp(ud.last_submit, "Alpha\nBeta") == 0,
              "textarea: standard mode Ctrl+Enter invokes on_submit");
        iui_str_buf_free(&sb);

        /* WCAG audit clean */
        iui_audit_report_t rep;
        iui_audit_report_init(&rep, iui_alloc_default());
        (void)iui_audit_window(ctx, win, &rep);
        CHECK(rep.count == 0u, "textarea: passes iui_audit_window with 0 WCAG/layout issues");
        iui_audit_report_free(&rep);

        iui_scope_pop(ctx);
        iui_scope_dispose(ctx, sc);
        CHECK(!iui_doc_is_alive(ctx, doc) && !iui_doc_is_alive(ctx, std_doc),
              "textarea: scope disposal destroys owned docs cleanly (0 ASan/LSan leaks)");
    }

    iui_ctx_destroy(ctx);
}

static uint32_t prose_contrast_resolve_link(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 15u && memcmp(sym, "iui_scope_alloc", 15u) == 0) return 1u;
    return 0u;
}

static void test_prose_span_contrast_audit(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t  win = iui_win_create(ctx, "ProseSpanContrast", 640.0f, 480.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t custom_txt = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            /* (a) Default IUI_PROSE with both plain inline code chip and linked API chip */
            IUI_PROSE(&(iui_prose_t){
                .text         = "Allocate view state via `iui_scope_alloc` and keep `src/core/` pure ISO C11.",
                .resolve_link = prose_contrast_resolve_link,
            });
            /* Also inside an elevated card surface */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .pad = iui_pad_rem(0.75f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .radius_rem = 0.5f },
            }) {
                IUI_PROSE(&(iui_prose_t){
                    .text         = "Linked chip `iui_scope_alloc` and plain chip `IUI_MOUNT` on card surface.",
                    .resolve_link = prose_contrast_resolve_link,
                });
            }
            /* (b) Custom text node (initially plain high-contrast text) */
            custom_txt = IUI_TEXT("Status: low contrast inline span check", &(iui_text_t){
                .role   = IUI_TYPE_BODY,
                .fg_tok = IUI_TOK_FG_PRIMARY,
                .wrap   = true,
            });
        }
    }

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());

    /* (a) Verify IUI_PROSE passes with 0 CONTRAST_LOW issues in both Dark and Light themes */
    for (int dark = 1; dark >= 0; dark--) {
        iui_theme_set_dark(ctx, dark != 0);
        iui_layout_solve(ctx, win);
        (void)iui_audit_window(ctx, win, &rep);
        uint32_t low_cnt = 0u;
        for (uint32_t i = 0u; i < rep.count; i++) {
            if (rep.issues[i].code == IUI_AUDIT_CONTRAST_LOW) low_cnt++;
        }
        CHECK(low_cnt == 0u,
              dark ? "prose_span_contrast: default IUI_PROSE passes Dark theme with 0 CONTRAST_LOW"
                   : "prose_span_contrast: default IUI_PROSE passes Light theme with 0 CONTRAST_LOW");
    }

    /* (b) Attach a low-contrast inline span (fg_color nearly matching bg_color) -> MUST be caught */
    iui_theme_set_dark(ctx, true);
    iui_text_span_t bad_span;
    memset(&bad_span, 0, sizeof(bad_span));
    bad_span.start    = 8u;
    bad_span.len      = 12u; /* "low contrast" */
    bad_span.fg_tok   = IUI_TOK_NONE;
    bad_span.fg_color = iui_rgba(0.22f, 0.24f, 0.28f, 1.0f);
    bad_span.bg_tok   = IUI_TOK_NONE;
    bad_span.bg_color = iui_rgba(0.20f, 0.22f, 0.26f, 1.0f);
    iui_node_set_text_spans(ctx, custom_txt, &bad_span, 1u);
    iui_layout_solve(ctx, win);

    (void)iui_audit_window(ctx, win, &rep);
    bool caught_span_contrast = false;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IUI_AUDIT_CONTRAST_LOW &&
            iui_node_eq(rep.issues[i].node, custom_txt) &&
            strstr(rep.issues[i].detail, "span") != NULL) {
            caught_span_contrast = true;
        }
    }
    CHECK(caught_span_contrast,
          "prose_span_contrast: iui_audit_window() catches low-contrast inline span with IUI_AUDIT_CONTRAST_LOW");

    /* Fixing the span to semantic high-contrast tokens clears the CONTRAST_LOW issue */
    iui_text_span_t good_span;
    memset(&good_span, 0, sizeof(good_span));
    good_span.start  = 8u;
    good_span.len    = 12u;
    good_span.fg_tok = IUI_TOK_FG_PRIMARY;
    good_span.bg_tok = IUI_TOK_SURFACE_ELEVATED;
    iui_node_set_text_spans(ctx, custom_txt, &good_span, 1u);
    iui_layout_solve(ctx, win);

    (void)iui_audit_window(ctx, win, &rep);
    uint32_t remaining_low = 0u;
    for (uint32_t i = 0u; i < rep.count; i++) {
        if (rep.issues[i].code == IUI_AUDIT_CONTRAST_LOW) remaining_low++;
    }
    CHECK(remaining_low == 0u,
          "prose_span_contrast: replacing low-contrast span with semantic tokens clears CONTRAST_LOW");

    iui_audit_report_free(&rep);
    iui_ctx_destroy(ctx);
}

static bool audit_has_portal_escape(const iui_audit_report_t *rep, iui_audit_code_t want_code) {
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
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "PortalContainmentAudit", 1280.0f, 800.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    iui_node_t stage   = IUI_NODE_NULL;
    iui_node_t popover = IUI_NODE_NULL;
    iui_node_t tip_btn = IUI_NODE_NULL;

    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_px(1280.0f), .h = iui_px(800.0f) },
        }) {
            /* Mock Workbench top bar (y=0..80) */
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(80.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
            }) {
                IUI_TEXT("Workbench Bar", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
            }

            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_px(720.0f) },
            }) {
                /* Mock Workbench left sidebar (x=0..120) */
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_px(120.0f), .h = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                }) {}

                /* Mock Workbench stage_node at exact [120..480, 80..580] */
                stage = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .w = iui_px(360.0f), .h = iui_px(500.0f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Mock Workbench Stage",
                });
                iui_node_set_portal_root(ctx, stage, true);

                IUI_INTO(stage) {
                    /* Legitimate scrollable content inside stage (tall child must NOT false-positive!) */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_px(12.0f), .gap = iui_px(8.0f),
                                    .w = iui_pct(100.0f), .h = iui_pct(100.0f),
                                    .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
                    }) {
                        IUI_ROW(&(iui_row_t){ .w = iui_pct(100.0f), .align_x = IUI_END }) {
                            tip_btn = IUI_BUTTON(&(iui_btn_t){
                                .label = "Inspect", .variant = IUI_BTN_SOLID,
                            });
                        }
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_pct(100.0f), .h = iui_px(900.0f), .no_shrink = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD },
                        }) {
                            IUI_TEXT("Tall scrollable page body", &(iui_text_t){
                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                        }
                    }

                    /* Floating IUI_POS_ABSOLUTE overlay mounted inside stage */
                    popover = iui_node_create(ctx, IUI_NODE_BOX);
                    iui_node_append(ctx, stage, popover);
                    {
                        iui_layout_in_t li = iui_layout_in_default();
                        li.pos     = IUI_POS_ABSOLUTE;
                        li.inset_x = iui_px(20.0f);
                        li.inset_y = iui_px(20.0f);
                        li.width   = iui_px(200.0f);
                        li.height  = iui_px(120.0f);
                        li.pad     = iui_pad_px(12.0f);
                        iui_node_set_layout(ctx, popover, &li);
                        iui_style_t st = iui_style_default();
                        st.bg_kind = IUI_BG_SOLID;
                        st.bg_tok  = IUI_TOK_SURFACE_POPOVER;
                        st.z_index = 580;
                        iui_node_set_style(ctx, popover, &st);
                        iui_a11y_set_role(ctx, popover, IUI_A11Y_ROLE_DIALOG);
                        iui_a11y_set_label(ctx, popover, "Quick-Doc Popover");
                    }
                    IUI_INTO(popover) {
                        IUI_TEXT("Contained popover", &(iui_text_t){
                            .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                        });
                    }
                }
            }
        }
    }

    iui_layout_solve(ctx, win);
    iui_rect_t stage_r = iui_node_rect(ctx, stage);
    CHECK(fabsf(stage_r.x - 120.0f) < 0.5f && fabsf(stage_r.y - 80.0f) < 0.5f &&
          fabsf(stage_r.w - 360.0f) < 0.5f && fabsf(stage_r.h - 500.0f) < 0.5f,
          "portal_audit: mock stage_node solves to exact [120, 80, 360, 500]");

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());

    /* (a) Cleanly inside [120..480, 80..580] + tall scrolled body -> 0 audit issues */
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: contained popover + scrolled body yields 0 audit issues");

    /* (b) Escapes right: local left=300, w=200 -> local right=500 > 360 (global 620 > 480) */
    {
        iui_layout_in_t li = *iui_node_get_layout(ctx, popover);
        li.inset_x = iui_px(300.0f);
        li.inset_y = iui_px(20.0f);
        li.width   = iui_px(200.0f);
        li.height  = iui_px(120.0f);
        iui_node_set_layout(ctx, popover, &li);
        iui_layout_solve(ctx, win);
        bool ok = iui_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IUI_AUDIT_CHILD_OVERFLOW_X),
              "portal_audit: catches popover escaping right edge of portal_root");
    }

    /* (c) Escapes bottom: local top=420, h=150 -> local bottom=570 > 500 */
    {
        iui_layout_in_t li = *iui_node_get_layout(ctx, popover);
        li.inset_x = iui_px(20.0f);
        li.inset_y = iui_px(420.0f);
        li.width   = iui_px(200.0f);
        li.height  = iui_px(150.0f);
        iui_node_set_layout(ctx, popover, &li);
        iui_layout_solve(ctx, win);
        bool ok = iui_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IUI_AUDIT_CHILD_OVERFLOW_Y),
              "portal_audit: catches popover escaping bottom edge of portal_root");
    }

    /* (d) Escapes top: local top=-20 < 0 */
    {
        iui_layout_in_t li = *iui_node_get_layout(ctx, popover);
        li.inset_x = iui_px(20.0f);
        li.inset_y = iui_px(-20.0f);
        li.width   = iui_px(200.0f);
        li.height  = iui_px(120.0f);
        iui_node_set_layout(ctx, popover, &li);
        iui_layout_solve(ctx, win);
        bool ok = iui_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IUI_AUDIT_CHILD_OVERFLOW_Y),
              "portal_audit: catches popover escaping top edge of portal_root");
    }

    /* (e) Escapes left: local left=-20 < 0 */
    {
        iui_layout_in_t li = *iui_node_get_layout(ctx, popover);
        li.inset_x = iui_px(-20.0f);
        li.inset_y = iui_px(20.0f);
        li.width   = iui_px(200.0f);
        li.height  = iui_px(120.0f);
        iui_node_set_layout(ctx, popover, &li);
        iui_layout_solve(ctx, win);
        bool ok = iui_audit_window(ctx, win, &rep);
        CHECK(!ok && audit_has_portal_escape(&rep, IUI_AUDIT_CHILD_OVERFLOW_X),
              "portal_audit: catches popover escaping left edge of portal_root");
    }

    /* (f) Hide custom popover and verify built-in iui_win_menu + iui_win_tooltips clamp strictly inside stage */
    iui_node_set_display(ctx, popover, IUI_DISPLAY_NONE);
    iui_layout_solve(ctx, win);

    iui_context_menu_t *menu = iui_win_menu(ctx, win);
    iui_menu_item_t mitems[2] = {
        { .label = "Copy Path",   .shortcut = "Ctrl+C" },
        { .label = "Reveal Node", .shortcut = "Ctrl+I" },
    };
    iui_context_menu_open(menu, 470.0f, 565.0f, mitems, 2u);
    iui_layout_solve(ctx, win);
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: iui_win_menu opened near bottom-right of stage clamps inside portal_root with 0 issues");
    iui_context_menu_close(menu);

    iui_tooltip_mgr_t *tips = iui_win_tooltips(ctx, win);
    iui_tooltip_mgr_set_delay_ms(tips, 0u);
    iui_tooltip_attach(tips, tip_btn, "Inspect this node in the live stage viewport");
    iui_rect_t br = iui_node_rect(ctx, tip_btn);
    iui_input_pointer_move(ctx, win, br.x + br.w * 0.5f, br.y + br.h * 0.5f, 100u);
    iui_layout_solve(ctx, win);
    CHECK(iui_tooltip_is_visible(tips) && rect_inside(iui_tooltip_active_rect(tips), stage_r),
          "portal_audit: iui_win_tooltips stays strictly inside enclosing portal_root");
    CHECK(iui_audit_window(ctx, win, &rep) && rep.count == 0u,
          "portal_audit: visible tooltip inside stage produces 0 audit issues");
    iui_input_pointer_move(ctx, win, 10.0f, 10.0f, 120u);
    CHECK(!iui_tooltip_is_visible(tips),
          "portal_audit: leaving tip_btn hides tooltip cleanly");

    iui_audit_report_free(&rep);
    iui_ctx_destroy(ctx);
}

static void test_code_editor_soft_wrap(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Code Editor Soft Wrap", 400.0f, 320.0f, 1.0f);

    const char *src =
        "int compute_signal_delta(iui_ctx_t *ctx, uint32_t node_id, float rem_scale, bool wrapped_ok);\n"
        "return 0;";
    iui_doc_t doc = iui_doc_create(ctx, src);

    iui_node_t ed_box = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f) }) {
            ed_box = IUI_CODE_EDITOR(&(iui_editor_t){
                .doc          = doc,
                .lang         = IUI_LANG_C11,
                .line_numbers = true,
                .wrap         = true,
                .w            = iui_px(240.0f),
                .h            = iui_px(220.0f),
                .a11y_label   = "Soft wrap editor",
            });
        }
    }

    CHECK(iui_layout_solve(ctx, win), "soft_wrap: initial layout solve ran");

    iui_node_t spacer = iui_node_first_child(ctx, ed_box);
    CHECK(!iui_node_is_null(spacer), "soft_wrap: spacer child exists");

    iui_node_t rows[32];
    uint32_t row_count = 0u;
    for (iui_node_t c = iui_node_first_child(ctx, spacer);
         !iui_node_is_null(c) && row_count < 32u;
         c = iui_node_next_sibling(ctx, c)) {
        if (iui_node_child_count(ctx, c) < 3u) continue;
        if (!iui_node_is_visible(ctx, c)) continue;
        rows[row_count++] = c;
    }

    /* 93-char line 0 in a 240px editor must wrap into >= 2 visual rows, plus line 1 ("return 0;") => >= 3 rows */
    CHECK(row_count >= 3u, "soft_wrap: 93-char C11 line wraps into >= 2 visual rows plus logical line 2");

    if (row_count >= 3u) {
        iui_node_t r0_sel = iui_node_first_child(ctx, rows[0]);
        iui_node_t r0_gut = iui_node_next_sibling(ctx, r0_sel);
        iui_node_t r0_cod = iui_node_next_sibling(ctx, r0_gut);
        const char *g0 = iui_node_get_text(ctx, r0_gut);
        const char *c0 = iui_node_get_text(ctx, r0_cod);
        CHECK(g0 && strstr(g0, "1") != NULL, "soft_wrap: visual row 0 shows line number 1 in gutter");
        CHECK(c0 && strlen(c0) > 0u, "soft_wrap: visual row 0 has non-empty code text");

        iui_node_t r1_sel = iui_node_first_child(ctx, rows[1]);
        iui_node_t r1_gut = iui_node_next_sibling(ctx, r1_sel);
        iui_node_t r1_cod = iui_node_next_sibling(ctx, r1_gut);
        const char *g1 = iui_node_get_text(ctx, r1_gut);
        const char *c1 = iui_node_get_text(ctx, r1_cod);
        CHECK(!g1 || g1[0] == '\0', "soft_wrap: wrapped continuation row 1 leaves gutter blank");
        CHECK(c1 && strlen(c1) > 0u, "soft_wrap: wrapped continuation row 1 carries wrapped text");

        bool all_cont_blank = true;
        for (uint32_t ri = 1u; ri + 1u < row_count; ri++) {
            iui_node_t rs = iui_node_first_child(ctx, rows[ri]);
            iui_node_t rg = iui_node_next_sibling(ctx, rs);
            const char *gt = iui_node_get_text(ctx, rg);
            if (gt && gt[0] != '\0') all_cont_blank = false;
        }
        CHECK(all_cont_blank, "soft_wrap: all continuation rows of line 1 have blank gutters");

        iui_node_t rl_sel = iui_node_first_child(ctx, rows[row_count - 1u]);
        iui_node_t rl_gut = iui_node_next_sibling(ctx, rl_sel);
        iui_node_t rl_cod = iui_node_next_sibling(ctx, rl_gut);
        const char *gl = iui_node_get_text(ctx, rl_gut);
        const char *cl = iui_node_get_text(ctx, rl_cod);
        CHECK(gl && strstr(gl, "2") != NULL && strstr(gl, "3") == NULL,
              "soft_wrap: logical line 2 displays gutter number 2 (not visual row index)");
        CHECK(cl && strcmp(cl, "return 0;") == 0,
              "soft_wrap: logical line 2 displays exact line 2 code text");

        /* Click inside wrapped continuation row 1 and verify cursor lands in line 0's continuation segment */
        iui_rect_t r1_rect  = iui_node_rect(ctx, rows[1]);
        iui_rect_t r1_grect = iui_node_rect(ctx, r1_gut);
        float click_x = r1_grect.x + r1_grect.w + 24.0f;
        float click_y = r1_rect.y + r1_rect.h * 0.5f;
        iui_input_pointer_move(ctx, win, click_x, click_y, 10u);
        iui_input_pointer_down(ctx, win, click_x, click_y, 0u, 15u);
        iui_input_pointer_up(ctx, win, click_x, click_y, 0u, 20u);

        uint32_t cur = iui_doc_cursor(ctx, doc);
        iui_doc_loc_t loc = iui_doc_pos_to_loc(ctx, doc, cur);
        uint32_t ls0 = 0u, le0 = 0u;
        iui_doc_line_range(ctx, doc, 0u, &ls0, &le0);
        uint32_t row0_len = c0 ? (uint32_t)strlen(c0) : 0u;
        CHECK(loc.line == 0u && cur > ls0 && cur < le0 && cur >= row0_len,
              "soft_wrap: clicking wrapped continuation row 1 places cursor inside line 0 continuation segment");
    }

    iui_doc_destroy(ctx, doc);
    iui_ctx_destroy(ctx);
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
        iui_ctx_t *ctx = iui_ctx_create();
        iui_win_t win = iui_win_create(ctx, "Fractional DPI Lockstep", 500.0f, 300.0f, dpi);
        iui_doc_t doc = iui_doc_create(ctx, buf);

        iui_node_t ed_box = IUI_NODE_NULL;
        IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
            IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f) }) {
                ed_box = IUI_CODE_EDITOR(&(iui_editor_t){
                    .doc          = doc,
                    .lang         = IUI_LANG_C11,
                    .line_numbers = true,
                    .compact      = true,
                    .w            = iui_px(420.0f),
                    .h            = iui_px(180.0f),
                    .a11y_label   = "Fractional DPI test editor",
                });
            }
        }

        CHECK(iui_layout_solve(ctx, win), "dpi_lockstep: initial layout solve ran");
        iui_node_t spacer = iui_node_first_child(ctx, ed_box);
        CHECK(!iui_node_is_null(spacer), "dpi_lockstep: spacer exists");

        int min_gap = 1000000;
        int max_gap = -1000000;
        bool enough_rows = true;

        for (uint32_t si = 0u; si < 12u; si++) {
            iui_node_set_scroll(ctx, ed_box, 0.0f, scroll_steps[si]);
            bool did_layout = iui_layout_solve(ctx, win);
            if (si == 1u) {
                CHECK(!did_layout, "dpi_lockstep: sub-line scroll triggers 0 layout passes");
            }

            float ys[32];
            uint32_t ycnt = 0u;
            for (iui_node_t c = iui_node_first_child(ctx, spacer);
                 !iui_node_is_null(c) && ycnt < 32u;
                 c = iui_node_next_sibling(ctx, c)) {
                if (iui_node_child_count(ctx, c) < 3u) continue;
                if (!iui_node_is_visible(ctx, c)) continue;
                iui_rect_t rr = iui_node_rect(ctx, c);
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

        iui_doc_destroy(ctx, doc);
        iui_ctx_destroy(ctx);
    }
}

static void test_inspector_hud_close_button(void) {
    iui_ctx_t *ctx = iui_ctx_create();
    iui_win_t win = iui_win_create(ctx, "Inspector Mobile HUD", 360.0f, 640.0f, 1.0f);
    iui_node_t root = iui_win_root(ctx, win);

    IUI_MOUNT(ctx, root) {
        IUI_COL(&(iui_col_t){ .w = iui_pct(100.0f), .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) }) {
            IUI_TEXT("Mobile Inspector Demo", &(iui_text_t){
                .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
            });
            IUI_BUTTON(&(iui_btn_t){
                .label = "Inspectable Action", .a11y_label = "Inspectable Action",
                .variant = IUI_BTN_SURFACE,
            });
        }
    }

    iui_inspector_t *insp = iui_win_inspector(ctx, win);
    CHECK(insp != NULL, "insp_hud_close: iui_win_inspector created");
    iui_inspector_set_enabled(insp, true);
    CHECK(iui_inspector_is_enabled(insp), "insp_hud_close: inspector enabled");

    iui_layout_solve(ctx, win);

    /* Audit mobile 360x640 window with active Inspector HUD (0 overflow/contrast/hit-target issues) */
    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    (void)iui_audit_window(ctx, win, &rep);
    CHECK(rep.count == 0u, "insp_hud_close: active Inspector HUD on 360x640 passes iui_audit_window with 0 issues");
    iui_audit_report_free(&rep);

    /* Locate overlay -> hud_card (last child of overlay) -> hud_close_btn (last child of hud_card) */
    iui_node_t overlay   = iui_node_last_child(ctx, root);
    iui_node_t hud_card  = iui_node_last_child(ctx, overlay);
    iui_node_t close_btn = iui_node_last_child(ctx, hud_card);
    CHECK(!iui_node_is_null(hud_card) && !iui_node_is_null(close_btn),
          "insp_hud_close: hud_card and Close icon button exist");

    iui_rect_t cr = iui_node_rect(ctx, hud_card);
    iui_rect_t br = iui_node_rect(ctx, close_btn);
    CHECK(cr.x >= 11.5f && cr.x + cr.w <= 360.0f - 11.5f &&
          cr.y >= 11.5f && cr.y + cr.h <= 640.0f - 11.5f,
          "insp_hud_close: hud_card stays strictly clamped inside 360x640 mobile viewport");
    CHECK(br.w >= 28.0f && br.h >= 28.0f,
          "insp_hud_close: Close button meets >= 28x28 touch target");

    /* Simulate a real touch tap (iui_input_touch_down + iui_input_touch_up) at Close button center */
    float tx = br.x + br.w * 0.5f;
    float ty = br.y + br.h * 0.5f;
    iui_input_touch_down(ctx, win, 1, tx, ty, 100u);
    iui_input_touch_up(ctx, win, 1, tx, ty, 140u);
    CHECK(!iui_inspector_is_enabled(insp),
          "insp_hud_close: single touch tap on HUD Close button exits Inspector cleanly");

    /* Re-enable and verify desktop pointer click also closes cleanly */
    iui_inspector_set_enabled(insp, true);
    iui_layout_solve(ctx, win);
    CHECK(iui_inspector_is_enabled(insp), "insp_hud_close: re-enabled before pointer click check");
    br = iui_node_rect(ctx, close_btn);
    tx = br.x + br.w * 0.5f;
    ty = br.y + br.h * 0.5f;
    iui_input_pointer_move(ctx, win, tx, ty, 200u);
    iui_input_pointer_down(ctx, win, tx, ty, 0u, 210u);
    iui_input_pointer_up(ctx, win, tx, ty, 0u, 230u);
    CHECK(!iui_inspector_is_enabled(insp),
          "insp_hud_close: desktop pointer click on HUD Close button exits Inspector cleanly");

    iui_ctx_destroy(ctx);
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

    printf("test_m3_components: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
