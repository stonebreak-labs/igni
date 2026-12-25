/*
 * tools/igni_lint_offroad.h — Anti-Off-Road & Coarse Reactive Slot Scanners
 *
 * Included by tools/igni_lint.c after token/lexer helpers to keep both files <= 1,000 lines:
 *   1. RAW_BOX_SLIDER:          raw IG_BOX/BOX/IG_ROW/ROW/IG_COL/COL wired with pointer-drag scrub
 *                               or manual (ev->x - rect.x) / rect.w track-fraction math.
 *   2. VECTOR_RAW_PX_STROKE:    unscaled IG_STROKE_RAW_PX / IG_STROKE_LOCAL_PX or > 2.5f
 *                               stroke width inside a <= 24x24 viewBox without IG_STROKE_VIEWBOX.
 *   3. MANUAL_HOVER_BOILERPLATE: 3+ imperative pointer-state ig_node_on() listeners
 *                               (ENTER + LEAVE + DOWN/UP) instead of declarative .interactive.
 *   4. COARSE_REACTIVE_SLOT:    IG_REACTIVE_SLOT / REACTIVE_SLOT callbacks exceeding > 60 lines
 *                               or mounting >= 8 interactive widgets or heavy entire-view widgets.
 */
#ifndef IGNI_LINT_OFFROAD_H
#define IGNI_LINT_OFFROAD_H

#define OFFROAD_MAX_FNS     512
#define OFFROAD_MAX_TARGETS 64
#define OFFROAD_MAX_SLOTS   64
#define OFFROAD_MAX_DEPTH   32

typedef struct {
    size_t name_idx;
    size_t param_open;
    size_t param_close;
    size_t brace_open;
    size_t brace_close;
} offroad_fn_t;

typedef struct {
    size_t s;
    size_t e;
} offroad_span_t;

typedef struct {
    offroad_span_t target;
    uint32_t       tag;
    uint32_t       ev_mask;
    int            first_line;
    int            last_line;
    bool           is_raw_box;
} offroad_node_ev_t;

typedef struct {
    size_t   close_idx;
    uint32_t scope_id;
    uint32_t last_id;
    bool     is_raw_box;
    bool     last_was_raw_box;
} offroad_scope_t;

typedef struct {
    size_t fn_tok_idx;
    int    call_line;
    int    call_end_line;
} offroad_slot_ref_t;

enum {
    OFFROAD_EV_ENTER = 1u << 0,
    OFFROAD_EV_LEAVE = 1u << 1,
    OFFROAD_EV_DOWN  = 1u << 2,
    OFFROAD_EV_UP    = 1u << 3,
    OFFROAD_EV_MOVE  = 1u << 4
};

static size_t offroad_split_args(const lex_result_t *lr, size_t open_p, size_t close_p,
                                 offroad_span_t *out, size_t max_args) {
    if (open_p >= close_p || open_p + 1u >= close_p || max_args == 0u) return 0u;
    size_t argc = 0u;
    size_t cur_s = open_p + 1u;
    int depth = 0;
    for (size_t j = open_p + 1u; j < close_p; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_PUNCT && tj->len == 1u) {
            char ch = tj->start[0];
            if (ch == '(' || ch == '{' || ch == '[') depth++;
            else if ((ch == ')' || ch == '}' || ch == ']') && depth > 0) depth--;
            else if (depth == 0 && ch == ',') {
                if (argc < max_args) out[argc++] = (offroad_span_t){ cur_s, j };
                cur_s = j + 1u;
            }
        }
    }
    if (argc < max_args && cur_s <= close_p) {
        out[argc++] = (offroad_span_t){ cur_s, close_p };
    }
    return argc;
}

static bool offroad_span_eq(const lex_result_t *lr, offroad_span_t a, offroad_span_t b) {
    if (a.e - a.s != b.e - b.s) return false;
    for (size_t k = 0u; k < a.e - a.s; k++) {
        const token_t *ta = &lr->items[a.s + k];
        const token_t *tb = &lr->items[b.s + k];
        if (ta->kind != tb->kind || ta->len != tb->len ||
            memcmp(ta->start, tb->start, ta->len) != 0) {
            return false;
        }
    }
    return true;
}

static bool offroad_parse_num_span(const lex_result_t *lr, offroad_span_t sp, double *out) {
    size_t s = sp.s, e = sp.e;
    while (s + 2u <= e && tok_eq(&lr->items[s], "(") && tok_eq(&lr->items[e - 1u], ")")) {
        size_t mp = find_matching_paren(lr, s);
        if (mp == e - 1u) { s++; e--; }
        else break;
    }
    double sign = 1.0;
    if (s < e && tok_eq(&lr->items[s], "+")) { s++; }
    else if (s < e && tok_eq(&lr->items[s], "-")) { sign = -1.0; s++; }
    if (s + 1u == e && lr->items[s].kind == TOK_NUMBER) {
        *out = sign * parse_tok_double(&lr->items[s]);
        return true;
    }
    return false;
}

static bool offroad_line_has_tokens(const lex_result_t *lr, int line) {
    for (size_t i = 0u; i < lr->count; i++) {
        if (lr->items[i].line == line) return true;
        if (lr->items[i].line > line) break;
    }
    return false;
}

static bool offroad_fn_header_ok(const lex_result_t *lr, const offroad_fn_t *fn) {
    int l0 = lr->items[fn->name_idx].line;
    int l1 = lr->items[fn->brace_open].line;
    if (range_has_ok(lr, l0, l1)) return true;
    return l0 > 1 && line_is_ok(lr, l0 - 1) && !offroad_line_has_tokens(lr, l0 - 1);
}

static size_t offroad_collect_fns(const lex_result_t *lr, offroad_fn_t *out, size_t max_fns) {
    size_t n = 0u;
    int bdepth = 0;
    for (size_t i = 0u; i < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_PUNCT) continue;
        if (tok_eq(t, "}")) { if (bdepth > 0) bdepth--; continue; }
        if (!tok_eq(t, "{")) continue;
        if (bdepth == 0 && i >= 2u) {
            size_t cb = find_matching_brace(lr, i);
            size_t pe = i - 1u;
            while (pe >= 2u && tok_eq(&lr->items[pe], ")")) {
                size_t op = find_matching_open_paren(lr, pe);
                if (op < lr->count && op >= 2u && tok_eq(&lr->items[op - 1u], "__attribute__")) {
                    pe = op - 2u;
                    continue;
                }
                if (op < lr->count && op >= 1u && lr->items[op - 1u].kind == TOK_IDENT &&
                    !is_c_control_kw(&lr->items[op - 1u]) && cb < lr->count && n < max_fns) {
                    out[n++] = (offroad_fn_t){ op - 1u, op, pe, i, cb };
                }
                break;
            }
        }
        bdepth++;
    }
    return n;
}

static bool offroad_is_header_path(const char *path) {
    size_t n = strlen(path);
    return n >= 2u && path[n - 2u] == '.' && path[n - 1u] == 'h';
}

static bool offroad_pp_has_short_names(const token_t *t) {
    char pp_buf[256];
    size_t cp = t->len < sizeof(pp_buf) - 1u ? t->len : sizeof(pp_buf) - 1u;
    memcpy(pp_buf, t->start, cp);
    pp_buf[cp] = '\0';
    return strstr(pp_buf, "IG_SHORT_NAMES") != NULL ||
           strstr(pp_buf, "igni/short.h") != NULL ||
           strstr(pp_buf, "\"short.h\"") != NULL;
}

static bool offroad_detect_short_names(const lex_result_t *lr, bool is_hdr) {
    for (size_t i = 0u; i < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind == TOK_PP_LINE && offroad_pp_has_short_names(t)) return true;
        if (!is_hdr || t->kind != TOK_IDENT || i + 1u >= lr->count ||
            !tok_eq(&lr->items[i + 1u], "(")) {
            continue;
        }
        if (tok_in_list(t, "MOUNT MOUNT_WIN REACTIVE_SLOT FOR_SLICE CANVAS_2D")) {
            return true;
        }
        if (tok_in_list(t, "BOX ROW COL CARD SCROLL GRID BUTTON ICON_BUTTON SLIDER TOGGLE") &&
            i + 2u < lr->count) {
            const token_t *a0 = &lr->items[i + 2u];
            if (tok_eq(a0, ".")) return true;
            if (tok_eq(a0, "&") && i + 4u < lr->count &&
                tok_eq(&lr->items[i + 3u], "(") &&
                lr->items[i + 4u].kind == TOK_IDENT &&
                lr->items[i + 4u].len >= 3u &&
                memcmp(lr->items[i + 4u].start, "ig_", 3u) == 0) {
                return true;
            }
            if (tok_in_list(t, "BOX ROW COL CARD SCROLL") &&
                tok_eq(a0, ")") && i + 3u < lr->count && tok_eq(&lr->items[i + 3u], "{") &&
                i > 0u && lr->items[i - 1u].kind == TOK_PUNCT &&
                (tok_eq(&lr->items[i - 1u], "{") || tok_eq(&lr->items[i - 1u], ";") ||
                 tok_eq(&lr->items[i - 1u], "}") || tok_eq(&lr->items[i - 1u], ")"))) {
                return true;
            }
        }
    }
    return false;
}

static bool offroad_file_pp_uses_short_names(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    char line[512];
    bool found = false;
    bool in_blk = false;
    while (fgets(line, (int)sizeof(line), fp)) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (in_blk) {
            const char *end = strstr(p, "*/");
            if (end) { in_blk = false; p = end + 2; while (*p == ' ' || *p == '\t') p++; }
            else continue;
        }
        if (p[0] == '/' && p[1] == '*') {
            if (!strstr(p + 2, "*/")) in_blk = true;
            continue;
        }
        if (*p != '#') continue;
        char *lc = strstr(line, "//");
        if (lc) *lc = '\0';
        char *bc = strstr(line, "/*");
        if (bc) *bc = '\0';
        if (strstr(p, "IG_SHORT_NAMES") != NULL ||
            strstr(p, "igni/short.h") != NULL ||
            strstr(p, "\"short.h\"") != NULL) {
            found = true;
            break;
        }
    }
    fclose(fp);
    return found;
}

static bool offroad_is_raw_box_macro(const token_t *t, bool has_short_names) {
    if (tok_eq(t, "IG_BOX") || tok_eq(t, "IG_ROW") || tok_eq(t, "IG_COL")) return true;
    if (has_short_names && (tok_eq(t, "BOX") || tok_eq(t, "ROW") || tok_eq(t, "COL"))) return true;
    return false;
}

static bool offroad_is_raw_box_fn(const token_t *t) {
    return tok_eq(t, "ig_build_box") || tok_eq(t, "ig_build_row") || tok_eq(t, "ig_build_col") ||
           tok_eq(t, "ig_build_box_plain_") || tok_eq(t, "ig_build_row_plain_") ||
           tok_eq(t, "ig_build_col_plain_");
}

static bool offroad_is_other_container_macro(const token_t *t, bool has_short_names) {
    if (tok_in_list(t,
                    "IG_MOUNT IG_INTO IG_CARD IG_SCROLL IG_GRID IG_MODAL IG_DRAWER "
                    "IG_POPOVER IG_ACCORDION IG_FORM_FIELD IG_SWITCH")) {
        return true;
    }
    if (has_short_names && tok_in_list(t,
                    "MOUNT MOUNT_WIN INTO CARD SCROLL GRID MODAL DRAWER "
                    "POPOVER ACCORDION FORM_FIELD SWITCH")) {
        return true;
    }
    return false;
}

static bool offroad_is_interactive_widget(const token_t *t, bool has_short_names) {
    if (tok_in_list(t,
                    "IG_BUTTON IG_ICON_BUTTON IG_CHECKBOX IG_TOGGLE_SWITCH IG_RADIO_GROUP "
                    "IG_SLIDER IG_SLIDER_V IG_TABS IG_SEGMENTED IG_SELECT IG_TEXTFIELD "
                    "IG_TEXTAREA IG_CODE_EDITOR IG_INLINE_EDIT IG_COMBOBOX IG_NUMBER_INPUT "
                    "IG_DATE_PICKER IG_COLOR_PICKER IG_MENU_BAR IG_LIST_ITEM IG_CHAT_COMPOSER "
                    "ig_build_button ig_build_icon_button ig_build_slider")) {
        return true;
    }
    if (has_short_names && tok_in_list(t,
                    "BUTTON ICON_BUTTON CHECKBOX TOGGLE_SWITCH TOGGLE RADIO_GROUP "
                    "SLIDER SLIDER_V TABS SEGMENTED SELECT TEXTFIELD TEXTAREA CODE_EDITOR "
                    "INLINE_EDIT COMBOBOX NUMBER_INPUT DATE_PICKER COLOR_PICKER MENU_BAR "
                    "LIST_ITEM CHAT_COMPOSER")) {
        return true;
    }
    return false;
}

static bool offroad_is_heavy_view_widget(const token_t *t, bool has_short_names) {
    if (tok_in_list(t,
                    "IG_SCROLL IG_ROUTER IG_DATA_GRID IG_VLIST IG_VGRID "
                    "IG_CANVAS_2D IG_SHADER_CANVAS IG_SHADER_PLAYGROUND ig_build_scroll")) {
        return true;
    }
    if (has_short_names && tok_in_list(t,
                    "SCROLL ROUTER DATA_GRID VLIST VGRID CANVAS_2D SHADER_CANVAS SHADER_PLAYGROUND")) {
        return true;
    }
    return false;
}

static bool offroad_is_other_builder_call(const token_t *t, bool has_short_names) {
    if (offroad_is_raw_box_macro(t, has_short_names) || offroad_is_raw_box_fn(t)) return false;
    if (t->len > 9u && memcmp(t->start, "ig_build_", 9u) == 0) return true;
    if (t->len > 3u && memcmp(t->start, "IG_", 3u) == 0 &&
        !tok_in_list(t, "IG_BATCH IG_UNTRACK IG_FROM_BP IG_UNTIL_BP IG_BELOW_BP "
                        "IG_SLICE_AT IG_MATCH IG_MATCH_DEFAULT")) {
        return true;
    }
    if (has_short_names &&
        (offroad_is_other_container_macro(t, true) ||
         offroad_is_interactive_widget(t, true) ||
         offroad_is_heavy_view_widget(t, true) ||
         tok_in_list(t,
                     "TEXT TEXT_BIND TEXT_SIG ICON IMAGE SPACER DIVIDER PROSE BADGE CHIP_FLOW "
                     "PROGRESS_BAR PROGRESS_RING BREADCRUMBS NAV_MENU CODE_BLOCK SHELL_CMD "
                     "SPLIT_PANE KV_ROW TABLE SKELETON SPINNER ALERT EMPTY_STATE SPARKLINE "
                     "TREE DND_LIST AVATAR CHART TOOL_STEP CHAT_THREAD SHOW REACTIVE_SLOT "
                     "FOR FOR_SLICE SHADER_CANVAS_IN SHADER_PLAYGROUND_IN"))) {
        return true;
    }
    return false;
}

static bool offroad_tok_in_set(const lex_result_t *lr, const token_t *t,
                               const size_t *idxs, size_t cnt) {
    for (size_t k = 0u; k < cnt; k++) {
        const token_t *s = &lr->items[idxs[k]];
        if (s->len == t->len && memcmp(s->start, t->start, t->len) == 0) return true;
    }
    return false;
}

static void offroad_extract_canvas_cbs_in_range(const lex_result_t *lr, size_t s, size_t e,
                                                size_t *out, size_t *cnt, size_t max_cbs) {
    for (size_t j = s; j + 2u < e; j++) {
        if (!tok_eq(&lr->items[j], ".")) continue;
        const token_t *fld = &lr->items[j + 1u];
        if (fld->kind != TOK_IDENT ||
            !(tok_eq(fld, "on_hit") || tok_eq(fld, "on_pointer"))) {
            continue;
        }
        if (!tok_eq(&lr->items[j + 2u], "=")) continue;
        size_t v = j + 3u;
        while (v < e && (tok_eq(&lr->items[v], "&") || tok_eq(&lr->items[v], "("))) v++;
        if (v < e && lr->items[v].kind == TOK_IDENT &&
            !tok_eq(&lr->items[v], "NULL") &&
            !offroad_tok_in_set(lr, &lr->items[v], out, *cnt) &&
            *cnt < max_cbs) {
            out[(*cnt)++] = v;
        }
    }
}

static size_t offroad_collect_canvas_cbs(const lex_result_t *lr, bool has_short_names,
                                         size_t *out, size_t max_cbs) {
    size_t cnt = 0u;
    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT) continue;
        if ((tok_eq(t, "IG_CANVAS_2D") || tok_eq(t, "ig_build_canvas_2d") ||
             (has_short_names && tok_eq(t, "CANVAS_2D"))) &&
            tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < lr->count) {
                offroad_extract_canvas_cbs_in_range(lr, i + 2u, cp, out, &cnt, max_cbs);
            }
        } else if (tok_eq(t, "ig_canvas_2d_t")) {
            size_t k = i + 1u;
            while (k < lr->count && k < i + 6u && !tok_eq(&lr->items[k], ";")) {
                if (tok_eq(&lr->items[k], "{")) {
                    size_t cb = find_matching_brace(lr, k);
                    if (cb < lr->count) {
                        offroad_extract_canvas_cbs_in_range(lr, k + 1u, cb, out, &cnt, max_cbs);
                    }
                    break;
                }
                k++;
            }
        }
    }
    return cnt;
}

static bool offroad_is_raw_box_var(const lex_result_t *lr, offroad_span_t sp,
                                   const offroad_span_t *vars, size_t var_count) {
    for (size_t k = 0u; k < var_count; k++) {
        if (offroad_span_eq(lr, sp, vars[k])) return true;
    }
    return false;
}

static bool offroad_extract_lhs_span(const lex_result_t *lr, size_t fn_brace_open,
                                     size_t eq_idx, offroad_span_t *out) {
    size_t pos = eq_idx;
    bool ok_lhs = false;
    for (;;) {
        if (pos > fn_brace_open + 1u && tok_eq(&lr->items[pos - 1u], "]")) {
            size_t ob = find_matching_delim(lr, pos - 1u, ']', '[', -1);
            if (ob >= lr->count || ob <= fn_brace_open) return false;
            pos = ob;
            continue;
        }
        if (pos > fn_brace_open + 1u && lr->items[pos - 1u].kind == TOK_IDENT) {
            pos--;
            ok_lhs = true;
            if (pos > fn_brace_open + 1u &&
                (tok_eq(&lr->items[pos - 1u], ".") || tok_eq(&lr->items[pos - 1u], "->"))) {
                pos--;
                ok_lhs = false;
                continue;
            }
        }
        break;
    }
    if (!ok_lhs || pos >= eq_idx) return false;
    *out = (offroad_span_t){ pos, eq_idx };
    return true;
}

static int offroad_find_or_add_target(const lex_result_t *lr, offroad_node_ev_t *arr,
                                      size_t *cnt, offroad_span_t target, uint32_t tag,
                                      int line, bool raw_box) {
    for (size_t k = 0u; k < *cnt; k++) {
        if (arr[k].tag == tag && offroad_span_eq(lr, arr[k].target, target)) {
            if (raw_box) arr[k].is_raw_box = true;
            if (line < arr[k].first_line) arr[k].first_line = line;
            if (line > arr[k].last_line)  arr[k].last_line  = line;
            return (int)k;
        }
    }
    if (*cnt >= OFFROAD_MAX_TARGETS) return -1;
    size_t idx = (*cnt)++;
    arr[idx].target     = target;
    arr[idx].tag        = tag;
    arr[idx].ev_mask    = 0u;
    arr[idx].first_line = line;
    arr[idx].last_line  = line;
    arr[idx].is_raw_box = raw_box;
    return (int)idx;
}

static bool offroad_match_math_slider(const lex_result_t *lr, size_t arrow_idx,
                                      size_t brace_close, size_t *end_j_out) {
    if (arrow_idx + 1u >= brace_close || lr->items[arrow_idx + 1u].kind != TOK_IDENT) return false;
    const token_t *fld = &lr->items[arrow_idx + 1u];
    bool is_xy = tok_eq(fld, "x") || tok_eq(fld, "y");
    bool is_lxy = tok_eq(fld, "local_x") || tok_eq(fld, "local_y");
    if (!is_xy && !is_lxy) return false;

    const char *axis = (tok_eq(fld, "x") || tok_eq(fld, "local_x")) ? "x" : "y";
    const char *dim  = (axis[0] == 'x') ? "w" : "h";
    bool saw_sub = is_lxy;
    bool saw_div = false;
    for (size_t j = arrow_idx + 2u; j < brace_close && j < arrow_idx + 20u; j++) {
        const token_t *tj = &lr->items[j];
        if (tj->kind == TOK_PUNCT && (tok_eq(tj, ";") || tok_eq(tj, "{") || tok_eq(tj, "}"))) break;
        if (!saw_sub && tok_eq(tj, "-")) {
            for (size_t k = j + 1u; k < brace_close && k < j + 6u; k++) {
                if ((tok_eq(&lr->items[k], ".") || tok_eq(&lr->items[k], "->")) &&
                    k + 1u < brace_close && tok_eq(&lr->items[k + 1u], axis)) {
                    saw_sub = true;
                    j = k + 1u;
                    break;
                }
            }
        } else if (saw_sub && !saw_div && tok_eq(tj, "/")) {
            saw_div = true;
        } else if (saw_div && (tok_eq(tj, ".") || tok_eq(tj, "->")) &&
                   j + 1u < brace_close && tok_eq(&lr->items[j + 1u], dim)) {
            *end_j_out = j + 1u;
            return true;
        }
    }
    return false;
}

/* ==================== Rules 1 & 3: RAW_BOX_SLIDER + MANUAL_HOVER_BOILERPLATE ==================== */

static void offroad_scan_pointer_and_slider_fn(const char *path, const lex_result_t *lr,
                                               const offroad_fn_t *fn, bool has_short_names,
                                               const size_t *canvas_cbs, size_t canvas_cb_cnt) {
    static const char k_slider_fix[] =
        "Use IG_SLIDER / SLIDER(.variant = IG_SLIDER_SLIM, .a11y_label = ..., .on_input = ..., "
        ".on_commit = ...) instead of hand-rolling raw-box pointer-drag sliders.";
    static const char k_hover_fix[] =
        "Use declarative .interactive = true, .on_click, .hover_bg_tok, .press_bg_tok, "
        ".active_sig, and .show_on_parent_hover = true on IG_BOX/IG_ROW/IG_COL/IG_CARD.";

    if (offroad_fn_header_ok(lr, fn)) return;

    bool has_ev_param = false;
    bool has_u64_param = false;
    for (size_t k = fn->param_open; k <= fn->param_close; k++) {
        if (lr->items[k].kind != TOK_IDENT) continue;
        if (tok_eq(&lr->items[k], "ig_ev_t"))  has_ev_param = true;
        if (tok_eq(&lr->items[k], "uint64_t")) has_u64_param = true;
    }
    bool is_canvas_cb = (has_ev_param && has_u64_param) ||
                        offroad_tok_in_set(lr, &lr->items[fn->name_idx], canvas_cbs, canvas_cb_cnt);

    offroad_span_t    raw_vars[OFFROAD_MAX_TARGETS];
    size_t            raw_var_cnt = 0u;
    offroad_node_ev_t targets[OFFROAD_MAX_TARGETS];
    size_t            target_cnt = 0u;
    offroad_scope_t   scope_stack[OFFROAD_MAX_DEPTH];
    size_t            scope_depth = 0u;
    bool              top_last_raw = false;
    uint32_t          top_last_id  = 0u;
    uint32_t          builder_seq  = 0u;
    bool              reported_math_slider = false;

    for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
        while (scope_depth > 0u && i > scope_stack[scope_depth - 1u].close_idx) scope_depth--;
        const token_t *t = &lr->items[i];
        bool     cur_parent_is_raw = (scope_depth > 0u) ? scope_stack[scope_depth - 1u].is_raw_box : false;
        bool     cur_last_is_raw   = (scope_depth > 0u) ? scope_stack[scope_depth - 1u].last_was_raw_box : top_last_raw;
        uint32_t cur_parent_id     = (scope_depth > 0u) ? scope_stack[scope_depth - 1u].scope_id : 0u;
        uint32_t cur_last_id       = (scope_depth > 0u) ? scope_stack[scope_depth - 1u].last_id : top_last_id;

        /* Track container scopes & most recent builder call in the active scope */
        if (t->kind == TOK_IDENT && i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
            bool is_raw_mac   = offroad_is_raw_box_macro(t, has_short_names);
            bool is_other_con = !is_raw_mac && offroad_is_other_container_macro(t, has_short_names);
            bool is_raw_fn    = !is_raw_mac && !is_other_con && offroad_is_raw_box_fn(t);
            bool is_other_bld = !is_raw_mac && !is_other_con && !is_raw_fn &&
                                offroad_is_other_builder_call(t, has_short_names);

            if (is_raw_mac || is_other_con || is_raw_fn || is_other_bld) {
                size_t cp = find_matching_paren(lr, i + 1u);
                bool bld_is_raw = (is_raw_mac || is_raw_fn);
                if (is_other_con && (tok_eq(t, "IG_INTO") || (has_short_names && tok_eq(t, "INTO"))) &&
                    cp < fn->brace_close) {
                    offroad_span_t a[2];
                    if (offroad_split_args(lr, i + 1u, cp, a, 2u) >= 1u) {
                        bld_is_raw = offroad_is_raw_box_var(lr, a[0], raw_vars, raw_var_cnt);
                    }
                }
                uint32_t seq = ++builder_seq;
                if (scope_depth > 0u) {
                    scope_stack[scope_depth - 1u].last_was_raw_box = bld_is_raw;
                    scope_stack[scope_depth - 1u].last_id          = seq;
                } else {
                    top_last_raw = bld_is_raw;
                    top_last_id  = seq;
                }
                if ((is_raw_mac || is_other_con) &&
                    cp + 1u < fn->brace_close && tok_eq(&lr->items[cp + 1u], "{")) {
                    size_t cb = find_matching_brace(lr, cp + 1u);
                    if (cb < fn->brace_close && scope_depth < OFFROAD_MAX_DEPTH) {
                        scope_stack[scope_depth++] = (offroad_scope_t){
                            cb, seq, seq, bld_is_raw, bld_is_raw
                        };
                    }
                    i = cp + 1u;
                    continue;
                }
            }
        }

        /* Track raw box/row/col variable assignments (including indexed arrays like rt->bars[i]) */
        if (t->kind == TOK_PUNCT && tok_eq(t, "=") &&
            i > fn->brace_open + 1u && i + 1u < fn->brace_close) {
            const token_t *rhs = &lr->items[i + 1u];
            bool rhs_raw = false;
            if (rhs->kind == TOK_IDENT) {
                if (offroad_is_raw_box_fn(rhs)) {
                    rhs_raw = true;
                } else if (tok_eq(rhs, "ig_node_create") && i + 2u < fn->brace_close &&
                           tok_eq(&lr->items[i + 2u], "(")) {
                    size_t cp = find_matching_paren(lr, i + 2u);
                    if (cp < fn->brace_close) {
                        for (size_t k = i + 3u; k < cp; k++) {
                            if (lr->items[k].kind == TOK_IDENT && tok_eq(&lr->items[k], "IG_NODE_BOX")) {
                                rhs_raw = true;
                                break;
                            }
                        }
                    }
                } else if (tok_eq(rhs, "ig_builder_parent")) {
                    rhs_raw = cur_parent_is_raw;
                } else if (tok_eq(rhs, "ig_builder_last")) {
                    rhs_raw = cur_last_is_raw;
                }
            }
            offroad_span_t lhs_sp;
            if (rhs_raw && raw_var_cnt < OFFROAD_MAX_TARGETS &&
                offroad_extract_lhs_span(lr, fn->brace_open, i, &lhs_sp)) {
                raw_vars[raw_var_cnt++] = lhs_sp;
            }
        }

        /* Track ig_node_on(ctx, target, ev_type, ...) */
        if (t->kind == TOK_IDENT && tok_eq(t, "ig_node_on") &&
            i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < fn->brace_close) {
                offroad_span_t args[6];
                size_t argc = offroad_split_args(lr, i + 1u, cp, args, 6u);
                if (argc >= 3u && args[2].s < args[2].e) {
                    const token_t *ev = &lr->items[args[2].s];
                    uint32_t bit = 0u;
                    if (tok_eq(ev, "IG_EV_POINTER_ENTER"))      bit = OFFROAD_EV_ENTER;
                    else if (tok_eq(ev, "IG_EV_POINTER_LEAVE")) bit = OFFROAD_EV_LEAVE;
                    else if (tok_eq(ev, "IG_EV_POINTER_DOWN"))  bit = OFFROAD_EV_DOWN;
                    else if (tok_eq(ev, "IG_EV_POINTER_UP"))    bit = OFFROAD_EV_UP;
                    else if (tok_eq(ev, "IG_EV_POINTER_MOVE"))  bit = OFFROAD_EV_MOVE;
                    if (bit != 0u && args[1].s < args[1].e) {
                        bool is_parent_call = (lr->items[args[1].s].kind == TOK_IDENT &&
                                               tok_eq(&lr->items[args[1].s], "ig_builder_parent"));
                        bool is_last_call   = (lr->items[args[1].s].kind == TOK_IDENT &&
                                               tok_eq(&lr->items[args[1].s], "ig_builder_last"));
                        bool is_rb = offroad_is_raw_box_var(lr, args[1], raw_vars, raw_var_cnt) ||
                                     (is_parent_call && cur_parent_is_raw) ||
                                     (is_last_call && cur_last_is_raw);
                        uint32_t tag = is_parent_call ? cur_parent_id : (is_last_call ? cur_last_id : 0u);
                        int ti = offroad_find_or_add_target(lr, targets, &target_cnt, args[1], tag, t->line, is_rb);
                        if (ti >= 0) targets[ti].ev_mask |= bit;
                    }
                }
            }
        }

        /* Pattern 1B: manual (ev->x - rect.x) / rect.w or ev->local_x / rect.w or paint_w_frac in ig_ev_t cb */
        if (!reported_math_slider && has_ev_param && !is_canvas_cb) {
            size_t end_j = 0u;
            if (t->kind == TOK_PUNCT && tok_eq(t, "->") &&
                offroad_match_math_slider(lr, i, fn->brace_close, &end_j) &&
                !range_has_ok(lr, t->line, lr->items[end_j].line)) {
                add_finding(path, t->line, "RAW_BOX_SLIDER",
                            "Manual pointer-to-track fraction ((ev->x - rect.x) / rect.w) on raw box",
                            k_slider_fix);
                reported_math_slider = true;
            } else if (t->kind == TOK_IDENT &&
                       (tok_eq(t, "paint_w_frac") || tok_eq(t, "paint_h_frac")) &&
                       !line_is_ok(lr, t->line)) {
                add_finding(path, t->line, "RAW_BOX_SLIDER",
                            "Manual raw-box track fill fraction (paint_w_frac/paint_h_frac) inside pointer handler",
                            k_slider_fix);
                reported_math_slider = true;
            }
        }
    }

    for (size_t k = 0u; k < target_cnt; k++) {
        const offroad_node_ev_t *nd = &targets[k];
        if (range_has_ok(lr, nd->first_line, nd->last_line) ||
            (nd->first_line > 1 && line_is_ok(lr, nd->first_line - 1) &&
             !offroad_line_has_tokens(lr, nd->first_line - 1))) {
            continue;
        }

        if (nd->is_raw_box &&
            (nd->ev_mask & OFFROAD_EV_DOWN) != 0u &&
            (nd->ev_mask & OFFROAD_EV_MOVE) != 0u) {
            add_finding(path, nd->first_line, "RAW_BOX_SLIDER",
                        "Hand-rolled raw-box pointer-drag slider (IG_EV_POINTER_DOWN + IG_EV_POINTER_MOVE on raw box/row/col)",
                        k_slider_fix);
        }

        if ((nd->ev_mask & OFFROAD_EV_ENTER) != 0u &&
            (nd->ev_mask & OFFROAD_EV_LEAVE) != 0u &&
            (nd->ev_mask & (OFFROAD_EV_DOWN | OFFROAD_EV_UP)) != 0u) {
            add_finding(path, nd->first_line, "MANUAL_HOVER_BOILERPLATE",
                        "Manual 3+ callback pointer-state hover/press boilerplate (ig_node_on ENTER/LEAVE/DOWN/UP)",
                        k_hover_fix);
        }
    }
}

/* ==================== Rule 2: VECTOR_RAW_PX_STROKE ==================== */

static const char k_offroad_vec_fix[] =
    "Use IG_STROKE_VIEWBOX (~1.05 px optical hairline floor) with <= 2.5 viewBox stroke width, "
    "or .on_paint_vec on IG_ICON_BUTTON / ICON_BUTTON.";

static void offroad_scan_vector_stroke_modes(const char *path, const lex_result_t *lr,
                                             const offroad_fn_t *fns, size_t fn_cnt) {
    for (size_t i = 0u; i < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT) continue;
        if (!(tok_eq(t, "IG_STROKE_RAW_PX") || tok_eq(t, "IG_STROKE_LOCAL_PX"))) continue;
        if (line_is_ok(lr, t->line)) continue;
        bool fn_suppressed = false;
        for (size_t f = 0u; f < fn_cnt; f++) {
            if (i > fns[f].brace_open && i < fns[f].brace_close) {
                fn_suppressed = offroad_fn_header_ok(lr, &fns[f]);
                break;
            }
        }
        if (!fn_suppressed) {
            add_finding(path, t->line, "VECTOR_RAW_PX_STROKE",
                        "Unscaled raw-pixel IG_NODE_VECTOR stroke mode (IG_STROKE_RAW_PX / IG_STROKE_LOCAL_PX) in app code",
                        k_offroad_vec_fix);
        }
    }
}

static void offroad_scan_vector_stroke_fn(const char *path, const lex_result_t *lr,
                                          const offroad_fn_t *fn) {
    if (offroad_fn_header_ok(lr, fn)) return;

    offroad_span_t vb24_nodes[OFFROAD_MAX_TARGETS];
    size_t         vb24_cnt = 0u;
    offroad_span_t explicit_vb_nodes[OFFROAD_MAX_TARGETS];
    size_t         explicit_vb_cnt = 0u;

    /* Pass 1: discover 0..24 viewBoxes and explicit IG_STROKE_VIEWBOX */
    for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT) continue;

        if (tok_eq(t, "ig_node_set_vector_viewbox") &&
            i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < fn->brace_close) {
                offroad_span_t args[4];
                size_t argc = offroad_split_args(lr, i + 1u, cp, args, 4u);
                double vw = 0.0, vh = 0.0;
                if (argc >= 4u &&
                    offroad_parse_num_span(lr, args[2], &vw) &&
                    offroad_parse_num_span(lr, args[3], &vh) &&
                    vw > 0.0 && vw <= 24.0 && vh > 0.0 && vh <= 24.0 &&
                    vb24_cnt < OFFROAD_MAX_TARGETS) {
                    vb24_nodes[vb24_cnt++] = args[1];
                }
            }
        } else if (tok_eq(t, "ig_node_set_vector_stroke_mode") &&
                   i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < fn->brace_close) {
                offroad_span_t args[3];
                size_t argc = offroad_split_args(lr, i + 1u, cp, args, 3u);
                if (argc >= 3u && args[2].s < args[2].e &&
                    tok_eq(&lr->items[args[2].s], "IG_STROKE_VIEWBOX") &&
                    explicit_vb_cnt < OFFROAD_MAX_TARGETS) {
                    explicit_vb_nodes[explicit_vb_cnt++] = args[1];
                }
            }
        }
    }

    if (vb24_cnt == 0u) return;

    /* Pass 2: flag ig_node_set_vector(..., stroke_w > 2.5f) on <= 24x24 viewBox without explicit IG_STROKE_VIEWBOX */
    for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(t, "ig_node_set_vector")) continue;
        if (i + 1u >= fn->brace_close || !tok_eq(&lr->items[i + 1u], "(")) continue;
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= fn->brace_close || range_has_ok(lr, t->line, lr->items[cp].line)) continue;

        offroad_span_t args[7];
        size_t argc = offroad_split_args(lr, i + 1u, cp, args, 7u);
        if (argc < 7u) continue;

        double sw = 0.0;
        if (!offroad_parse_num_span(lr, args[6], &sw) || sw <= 2.5) continue;

        bool has_24_vb = offroad_is_raw_box_var(lr, args[1], vb24_nodes, vb24_cnt);
        bool has_exp_vb = offroad_is_raw_box_var(lr, args[1], explicit_vb_nodes, explicit_vb_cnt);
        if (has_24_vb && !has_exp_vb) {
            char msg[160];
            snprintf(msg, sizeof(msg),
                     "IG_NODE_VECTOR stroke width %.2f > 2.5 in <= 24x24 viewBox without IG_STROKE_VIEWBOX",
                     sw);
            add_finding(path, t->line, "VECTOR_RAW_PX_STROKE", msg, k_offroad_vec_fix);
        }
    }
}

/* ==================== Rule 4: COARSE_REACTIVE_SLOT ==================== */

static void offroad_scan_coarse_reactive_slots(const char *path, const lex_result_t *lr,
                                               const offroad_fn_t *fns, size_t fn_cnt,
                                               bool has_short_names) {
    static const char k_slot_fix[] =
        "Mount subtree once and bind fine-grained signals (.label_sig, .bg_sig, .visible_sig, "
        "IG_SHOW, IG_FOR_SLICE) instead of remounting a whole panel inside IG_REACTIVE_SLOT.";

    offroad_slot_ref_t slots[OFFROAD_MAX_SLOTS];
    size_t slot_cnt = 0u;

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        size_t fn_arg_idx = 0u;
        if (tok_eq(t, "IG_REACTIVE_SLOT") || (has_short_names && tok_eq(t, "REACTIVE_SLOT"))) {
            fn_arg_idx = 1u;
        } else if (tok_eq(t, "ig_reactive_slot")) {
            fn_arg_idx = 3u;
        } else {
            continue;
        }
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= lr->count) continue;
        offroad_span_t args[6];
        size_t argc = offroad_split_args(lr, i + 1u, cp, args, 6u);
        if (argc > fn_arg_idx && slot_cnt < OFFROAD_MAX_SLOTS) {
            size_t fs = args[fn_arg_idx].s;
            size_t fe = args[fn_arg_idx].e;
            while (fs + 2u <= fe && tok_eq(&lr->items[fs], "(") && tok_eq(&lr->items[fe - 1u], ")")) {
                if (find_matching_paren(lr, fs) == fe - 1u) { fs++; fe--; }
                else break;
            }
            if (fs < fe && tok_eq(&lr->items[fs], "&")) fs++;
            if (fs + 1u == fe && lr->items[fs].kind == TOK_IDENT) {
                slots[slot_cnt++] = (offroad_slot_ref_t){
                    fs, t->line, lr->items[cp].line
                };
            }
        }
    }
    if (slot_cnt == 0u) return;

    for (size_t f = 0u; f < fn_cnt; f++) {
        const offroad_fn_t *fn = &fns[f];
        const token_t *fname = &lr->items[fn->name_idx];
        const offroad_slot_ref_t *matched_slot = NULL;
        for (size_t s = 0u; s < slot_cnt; s++) {
            const token_t *st = &lr->items[slots[s].fn_tok_idx];
            if (st->len == fname->len && memcmp(st->start, fname->start, fname->len) == 0) {
                matched_slot = &slots[s];
                break;
            }
        }
        if (!matched_slot) continue;
        if (offroad_fn_header_ok(lr, fn) ||
            range_has_ok(lr, matched_slot->call_line, matched_slot->call_end_line)) {
            continue;
        }

        int body_lines = lr->items[fn->brace_close].line - lr->items[fn->brace_open].line + 1;
        int interactive_cnt = 0;
        const token_t *heavy_tok = NULL;

        for (size_t i = fn->brace_open + 1u; i + 1u < fn->brace_close; i++) {
            const token_t *ti = &lr->items[i];
            if (ti->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
            if (offroad_is_interactive_widget(ti, has_short_names)) interactive_cnt++;
            if (!heavy_tok && offroad_is_heavy_view_widget(ti, has_short_names)) heavy_tok = ti;
        }

        if (body_lines > 60 || interactive_cnt >= 8 || heavy_tok != NULL) {
            char msg[240];
            int flen = (int)(fname->len < 48u ? fname->len : 48u);
            if (heavy_tok != NULL) {
                int hlen = (int)(heavy_tok->len < 32u ? heavy_tok->len : 32u);
                snprintf(msg, sizeof(msg),
                         "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines, mounts %.*s) cancels in-flight clicks and thrashes layout",
                         flen, fname->start, body_lines, hlen, heavy_tok->start);
            } else if (interactive_cnt >= 8) {
                snprintf(msg, sizeof(msg),
                         "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines, %d interactive widgets) cancels in-flight clicks and thrashes layout",
                         flen, fname->start, body_lines, interactive_cnt);
            } else {
                snprintf(msg, sizeof(msg),
                         "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines > 60) cancels in-flight clicks and thrashes layout",
                         flen, fname->start, body_lines);
            }
            add_finding_ex(path, fname->line, "COARSE_REACTIVE_SLOT", msg, k_slot_fix, !g_strict_hygiene);
        }
    }
}

static void check_offroad_rules(const char *path, const lex_result_t *lr, bool has_short_names) {
    offroad_fn_t fns[OFFROAD_MAX_FNS];
    size_t fn_cnt = offroad_collect_fns(lr, fns, OFFROAD_MAX_FNS);
    size_t canvas_cbs[OFFROAD_MAX_TARGETS];
    size_t canvas_cb_cnt = offroad_collect_canvas_cbs(lr, has_short_names, canvas_cbs, OFFROAD_MAX_TARGETS);

    offroad_scan_vector_stroke_modes(path, lr, fns, fn_cnt);
    for (size_t f = 0u; f < fn_cnt; f++) {
        offroad_scan_pointer_and_slider_fn(path, lr, &fns[f], has_short_names,
                                           canvas_cbs, canvas_cb_cnt);
        offroad_scan_vector_stroke_fn(path, lr, &fns[f]);
    }
    offroad_scan_coarse_reactive_slots(path, lr, fns, fn_cnt, has_short_names);
}

#endif /* IGNI_LINT_OFFROAD_H */
