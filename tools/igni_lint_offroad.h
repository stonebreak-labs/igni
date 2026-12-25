/*
 * tools/igni_lint_offroad.h — Anti-Off-Road & Coarse Reactive Slot Scanners
 *
 * Included by tools/igni_lint.c after token/lexer helpers to keep both files <= 1,000 lines:
 *   1. RAW_BOX_SLIDER:          raw IG_BOX/BOX/IG_ROW/ROW wired with pointer-drag scrub or
 *                               manual (ev->x - rect.x) / rect.w track-fraction math.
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
    uint32_t       ev_mask;
    int            first_line;
    int            last_line;
    bool           is_raw_box;
} offroad_node_ev_t;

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

static bool offroad_fn_header_ok(const lex_result_t *lr, const offroad_fn_t *fn) {
    int l0 = lr->items[fn->name_idx].line;
    int l1 = lr->items[fn->brace_open].line;
    return range_has_ok(lr, l0 > 1 ? l0 - 1 : 1, l1);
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

static bool offroad_is_raw_box_macro(const token_t *t, bool has_short_names) {
    if (tok_eq(t, "IG_BOX") || tok_eq(t, "IG_ROW")) return true;
    if (has_short_names && (tok_eq(t, "BOX") || tok_eq(t, "ROW"))) return true;
    return false;
}

static bool offroad_is_raw_box_var(const lex_result_t *lr, offroad_span_t sp,
                                   const offroad_span_t *vars, size_t var_count) {
    for (size_t k = 0u; k < var_count; k++) {
        if (offroad_span_eq(lr, sp, vars[k])) return true;
    }
    return false;
}

static bool offroad_is_builder_parent_call(const lex_result_t *lr, offroad_span_t sp) {
    if (sp.s >= sp.e || lr->items[sp.s].kind != TOK_IDENT) return false;
    return tok_eq(&lr->items[sp.s], "ig_builder_parent") ||
           tok_eq(&lr->items[sp.s], "ig_builder_last");
}

static int offroad_find_or_add_target(const lex_result_t *lr, offroad_node_ev_t *arr,
                                      size_t *cnt, offroad_span_t target, int line, bool raw_box) {
    for (size_t k = 0u; k < *cnt; k++) {
        if (offroad_span_eq(lr, arr[k].target, target)) {
            if (raw_box) arr[k].is_raw_box = true;
            if (line < arr[k].first_line) arr[k].first_line = line;
            if (line > arr[k].last_line)  arr[k].last_line  = line;
            return (int)k;
        }
    }
    if (*cnt >= OFFROAD_MAX_TARGETS) return -1;
    size_t idx = (*cnt)++;
    arr[idx].target     = target;
    arr[idx].ev_mask    = 0u;
    arr[idx].first_line = line;
    arr[idx].last_line  = line;
    arr[idx].is_raw_box = raw_box;
    return (int)idx;
}

/* ==================== Rules 1 & 3: RAW_BOX_SLIDER + MANUAL_HOVER_BOILERPLATE ==================== */

static void offroad_scan_pointer_and_slider_fn(const char *path, const lex_result_t *lr,
                                               const offroad_fn_t *fn, bool has_short_names) {
    static const char k_slider_fix[] =
        "Use IG_SLIDER / SLIDER(.variant = IG_SLIDER_SLIM, .a11y_label = ..., .on_input = ..., "
        ".on_commit = ...) instead of hand-rolling raw-box pointer-drag sliders.";
    static const char k_hover_fix[] =
        "Use declarative .interactive = true, .on_click, .hover_bg_tok, .press_bg_tok, "
        ".active_sig, and .show_on_parent_hover = true on IG_BOX/IG_ROW/IG_COL/IG_CARD.";

    if (offroad_fn_header_ok(lr, fn)) return;

    bool has_ev_param = false;
    for (size_t k = fn->param_open; k <= fn->param_close; k++) {
        if (lr->items[k].kind == TOK_IDENT && tok_eq(&lr->items[k], "ig_ev_t")) {
            has_ev_param = true;
            break;
        }
    }

    offroad_span_t    raw_vars[OFFROAD_MAX_TARGETS];
    size_t            raw_var_cnt = 0u;
    offroad_node_ev_t targets[OFFROAD_MAX_TARGETS];
    size_t            target_cnt = 0u;
    size_t            box_close_stack[OFFROAD_MAX_DEPTH];
    size_t            box_depth = 0u;
    bool              reported_math_slider = false;

    for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
        while (box_depth > 0u && i > box_close_stack[box_depth - 1u]) box_depth--;
        const token_t *t = &lr->items[i];

        /* Track enclosing IG_BOX / BOX / IG_ROW / ROW container scopes */
        if (t->kind == TOK_IDENT && offroad_is_raw_box_macro(t, has_short_names) &&
            i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp + 1u < fn->brace_close && tok_eq(&lr->items[cp + 1u], "{")) {
                size_t cb = find_matching_brace(lr, cp + 1u);
                if (cb < fn->brace_close && box_depth < OFFROAD_MAX_DEPTH) {
                    box_close_stack[box_depth++] = cb;
                }
            }
        }

        /* Track raw box/row variable assignments: var = ig_build_box/row(...) / ig_node_create(..., IG_NODE_BOX) / ig_builder_parent(...) */
        if (t->kind == TOK_IDENT && i + 2u < fn->brace_close && tok_eq(&lr->items[i + 1u], "=")) {
            const token_t *rhs = &lr->items[i + 2u];
            bool rhs_raw = false;
            if (rhs->kind == TOK_IDENT) {
                if (tok_eq(rhs, "ig_build_box") || tok_eq(rhs, "ig_build_row") ||
                    tok_eq(rhs, "ig_build_box_plain_") || tok_eq(rhs, "ig_build_row_plain_")) {
                    rhs_raw = true;
                } else if (tok_eq(rhs, "ig_node_create") && i + 3u < fn->brace_close &&
                           tok_eq(&lr->items[i + 3u], "(")) {
                    size_t cp = find_matching_paren(lr, i + 3u);
                    if (cp < fn->brace_close) {
                        for (size_t k = i + 4u; k < cp; k++) {
                            if (lr->items[k].kind == TOK_IDENT && tok_eq(&lr->items[k], "IG_NODE_BOX")) {
                                rhs_raw = true;
                                break;
                            }
                        }
                    }
                } else if (box_depth > 0u && (tok_eq(rhs, "ig_builder_parent") || tok_eq(rhs, "ig_builder_last"))) {
                    rhs_raw = true;
                }
            }
            if (rhs_raw && raw_var_cnt < OFFROAD_MAX_TARGETS) {
                size_t lhs_s = i;
                while (lhs_s >= 2u &&
                       (tok_eq(&lr->items[lhs_s - 1u], ".") || tok_eq(&lr->items[lhs_s - 1u], "->")) &&
                       lr->items[lhs_s - 2u].kind == TOK_IDENT) {
                    lhs_s -= 2u;
                }
                raw_vars[raw_var_cnt++] = (offroad_span_t){ lhs_s, i + 1u };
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
                    if (tok_eq(ev, "IG_EV_POINTER_ENTER"))     bit = OFFROAD_EV_ENTER;
                    else if (tok_eq(ev, "IG_EV_POINTER_LEAVE")) bit = OFFROAD_EV_LEAVE;
                    else if (tok_eq(ev, "IG_EV_POINTER_DOWN"))  bit = OFFROAD_EV_DOWN;
                    else if (tok_eq(ev, "IG_EV_POINTER_UP"))    bit = OFFROAD_EV_UP;
                    else if (tok_eq(ev, "IG_EV_POINTER_MOVE"))  bit = OFFROAD_EV_MOVE;
                    if (bit != 0u && args[1].s < args[1].e) {
                        bool is_rb = offroad_is_raw_box_var(lr, args[1], raw_vars, raw_var_cnt) ||
                                     (box_depth > 0u && offroad_is_builder_parent_call(lr, args[1]));
                        int ti = offroad_find_or_add_target(lr, targets, &target_cnt, args[1], t->line, is_rb);
                        if (ti >= 0) targets[ti].ev_mask |= bit;
                    }
                }
            }
        }

        /* Pattern 1B: manual (ev->x - rect.x) / rect.w or ev->local_x / rect.w or paint_w_frac in ig_ev_t cb */
        if (!reported_math_slider && t->kind == TOK_PUNCT && tok_eq(t, "->") &&
            i + 1u < fn->brace_close && lr->items[i + 1u].kind == TOK_IDENT) {
            const token_t *fld = &lr->items[i + 1u];
            bool is_xy = tok_eq(fld, "x") || tok_eq(fld, "y");
            bool is_lxy = tok_eq(fld, "local_x") || tok_eq(fld, "local_y");
            if (is_xy || is_lxy) {
                const char *axis = (tok_eq(fld, "x") || tok_eq(fld, "local_x")) ? "x" : "y";
                const char *dim  = (axis[0] == 'x') ? "w" : "h";
                bool saw_sub = is_lxy;
                bool saw_div = false;
                bool matched = false;
                size_t end_j = i + 1u;
                for (size_t j = i + 2u; j < fn->brace_close && j < i + 20u; j++) {
                    const token_t *tj = &lr->items[j];
                    if (tj->kind == TOK_PUNCT && (tok_eq(tj, ";") || tok_eq(tj, "{") || tok_eq(tj, "}"))) break;
                    if (!saw_sub && tok_eq(tj, "-")) {
                        /* Look ahead for .x / ->x (or .y / ->y) */
                        for (size_t k = j + 1u; k < fn->brace_close && k < j + 6u; k++) {
                            if ((tok_eq(&lr->items[k], ".") || tok_eq(&lr->items[k], "->")) &&
                                k + 1u < fn->brace_close && tok_eq(&lr->items[k + 1u], axis)) {
                                saw_sub = true;
                                j = k + 1u;
                                break;
                            }
                        }
                    } else if (saw_sub && !saw_div && tok_eq(tj, "/")) {
                        saw_div = true;
                    } else if (saw_div && (tok_eq(tj, ".") || tok_eq(tj, "->")) &&
                               j + 1u < fn->brace_close && tok_eq(&lr->items[j + 1u], dim)) {
                        matched = true;
                        end_j = j + 1u;
                        break;
                    }
                }
                if (matched && !range_has_ok(lr, t->line, lr->items[end_j].line)) {
                    add_finding(path, t->line, "RAW_BOX_SLIDER",
                                "Manual pointer-to-track fraction ((ev->x - rect.x) / rect.w) on raw box",
                                k_slider_fix);
                    reported_math_slider = true;
                }
            }
        }
        if (!reported_math_slider && has_ev_param && t->kind == TOK_IDENT &&
            (tok_eq(t, "paint_w_frac") || tok_eq(t, "paint_h_frac")) &&
            !line_is_ok(lr, t->line)) {
            add_finding(path, t->line, "RAW_BOX_SLIDER",
                        "Manual raw-box track fill fraction (paint_w_frac/paint_h_frac) inside pointer handler",
                        k_slider_fix);
            reported_math_slider = true;
        }
    }

    for (size_t k = 0u; k < target_cnt; k++) {
        const offroad_node_ev_t *nd = &targets[k];
        int l0 = nd->first_line > 1 ? nd->first_line - 1 : 1;
        if (range_has_ok(lr, l0, nd->last_line)) continue;

        if (nd->is_raw_box &&
            (nd->ev_mask & OFFROAD_EV_DOWN) != 0u &&
            (nd->ev_mask & OFFROAD_EV_MOVE) != 0u) {
            add_finding(path, nd->first_line, "RAW_BOX_SLIDER",
                        "Hand-rolled raw-box pointer-drag slider (IG_EV_POINTER_DOWN + IG_EV_POINTER_MOVE on raw box/row)",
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

static void offroad_scan_vector_stroke_fn(const char *path, const lex_result_t *lr,
                                          const offroad_fn_t *fn) {
    static const char k_vec_fix[] =
        "Use IG_STROKE_VIEWBOX (~1.05 px optical hairline floor) with <= 2.5 viewBox stroke width, "
        "or .on_paint_vec on IG_ICON_BUTTON / ICON_BUTTON.";

    if (offroad_fn_header_ok(lr, fn)) return;

    offroad_span_t vb24_nodes[OFFROAD_MAX_TARGETS];
    size_t         vb24_cnt = 0u;
    offroad_span_t explicit_vb_nodes[OFFROAD_MAX_TARGETS];
    size_t         explicit_vb_cnt = 0u;

    /* Pass 1: discover 0..24 viewBoxes, explicit IG_STROKE_VIEWBOX, and raw-px mode flags */
    for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT) continue;

        if (tok_eq(t, "IG_STROKE_RAW_PX") || tok_eq(t, "IG_STROKE_LOCAL_PX")) {
            if (!line_is_ok(lr, t->line)) {
                add_finding(path, t->line, "VECTOR_RAW_PX_STROKE",
                            "Unscaled raw-pixel IG_NODE_VECTOR stroke mode (IG_STROKE_RAW_PX / IG_STROKE_LOCAL_PX) in app code",
                            k_vec_fix);
            }
        } else if (tok_eq(t, "ig_node_set_vector_viewbox") &&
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
            add_finding(path, t->line, "VECTOR_RAW_PX_STROKE", msg, k_vec_fix);
        }
    }
}

/* ==================== Rule 4: COARSE_REACTIVE_SLOT ==================== */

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
        if (argc > fn_arg_idx && args[fn_arg_idx].s + 1u == args[fn_arg_idx].e &&
            lr->items[args[fn_arg_idx].s].kind == TOK_IDENT && slot_cnt < OFFROAD_MAX_SLOTS) {
            slots[slot_cnt++] = (offroad_slot_ref_t){
                args[fn_arg_idx].s, t->line, lr->items[cp].line
            };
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
    for (size_t f = 0u; f < fn_cnt; f++) {
        offroad_scan_pointer_and_slider_fn(path, lr, &fns[f], has_short_names);
        offroad_scan_vector_stroke_fn(path, lr, &fns[f]);
    }
    offroad_scan_coarse_reactive_slots(path, lr, fns, fn_cnt, has_short_names);
}

#endif /* IGNI_LINT_OFFROAD_H */
