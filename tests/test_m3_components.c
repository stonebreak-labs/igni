#include <igniteui/igniteui.h>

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
    iui_node_t code_blk = IUI_NODE_NULL;

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_COL(&(iui_col_t){ .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
            btn = IUI_BUTTON(&(iui_btn_t){
                .label = "Hover Me", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID,
            });
            sel_txt = IUI_TEXT("Draggable selectable prose in Ignite UI v1.0", &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .selectable = true,
            });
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
            IUI_BADGE(&(iui_badge_t){ .text = "v1.0", .tone = IUI_TONE_SUCCESS });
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

int main(void) {
    test_doc_megabyte_and_lines();
    test_doc_editing_ime_clipboard_undo();
    test_c11_syntax_highlighter();
    test_cursor_inheritance_and_selectable_text();
    test_all_components_and_overlays();
    test_m6_switch_route_scope_listeners_no_uaf();

    printf("test_m3_components: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
