/*
 * tools/igni_lint_antislop.h — v0.5.0-M5 Item 37 Deep Call-Graph & Anti-Slop Lint Rules
 *
 * Included by tools/igni_lint.c right after tools/igni_lint_offroad.h:
 *   1. COARSE_REACTIVE_SLOT (upgraded): walks local helper call graph up to 3 hops from
 *      IG_REACTIVE_SLOT / REACTIVE_SLOT callbacks, flagging for/while/do loops mounting
 *      interactive widgets (including IG_ROW(.interactive...) and ig_context_menu_open*),
 *      >= 8 interactive widgets across hops, heavy view widgets, or > 60-line callbacks.
 *   2. DEMO_BRANCH_BYPASS: flags in-app demo_mode / is_demo conditional branches and
 *      member accesses that fork away from single-codepath ig_channel_t replay.
 *   3. UNDEBOUNCED_INPUT_RPC: flags IG_TEXTFIELD / TEXTFIELD wiring .on_change without
 *      non-zero .debounce_ms when the callback (within 2 local helper hops) invokes
 *      ig_channel_request / ig_channel_send / ig_resource_refetch.
 */
#ifndef IGNI_LINT_ANTISLOP_H
#define IGNI_LINT_ANTISLOP_H

#define ANTISLOP_MAX_LOOP_DEPTH 32

static int antislop_find_fn(const lex_result_t *lr, const offroad_fn_t *fns,
                            size_t fn_cnt, const token_t *name) {
    if (!name || name->kind != TOK_IDENT) return -1;
    for (size_t f = 0u; f < fn_cnt; f++) {
        const token_t *fn_tok = &lr->items[fns[f].name_idx];
        if (fn_tok->len == name->len && memcmp(fn_tok->start, name->start, name->len) == 0) {
            return (int)f;
        }
    }
    return -1;
}

static bool antislop_is_member_access(const lex_result_t *lr, size_t idx, size_t min_idx) {
    if (idx <= min_idx) return false;
    const token_t *prev = &lr->items[idx - 1u];
    return prev->kind == TOK_PUNCT && (tok_eq(prev, ".") || tok_eq(prev, "->"));
}

static bool antislop_is_context_menu_call(const token_t *t) {
    return tok_eq(t, "ig_context_menu_open") || tok_eq(t, "ig_context_menu_open_at_node");
}

static bool antislop_is_container_for_interactive(const token_t *t, bool has_short_names) {
    if (tok_in_list(t, "IG_BOX IG_ROW IG_COL IG_CARD ig_build_box ig_build_row ig_build_col ig_build_card")) {
        return true;
    }
    if (has_short_names && tok_in_list(t, "BOX ROW COL CARD")) return true;
    return false;
}

static bool antislop_container_spec_is_interactive(const lex_result_t *lr, size_t open_p,
                                                   size_t close_p) {
    for (size_t j = open_p + 1u; j + 3u < close_p; j++) {
        if (!tok_eq(&lr->items[j], ".")) continue;
        const token_t *fld = &lr->items[j + 1u];
        if (fld->kind != TOK_IDENT || !tok_eq(&lr->items[j + 2u], "=")) continue;
        const token_t *val = &lr->items[j + 3u];
        if (tok_eq(fld, "interactive")) {
            if (!(tok_eq(val, "false") || tok_eq(val, "0"))) return true;
        } else if (tok_eq(fld, "menu_items")) {
            if (!(tok_eq(val, "NULL") || tok_eq(val, "0"))) return true;
        }
    }
    return false;
}

static size_t antislop_find_stmt_end(const lex_result_t *lr, size_t start, size_t limit) {
    int pdepth = 0, bdepth = 0;
    for (size_t j = start; j < limit; j++) {
        const token_t *t = &lr->items[j];
        if (t->kind != TOK_PUNCT || t->len != 1u) continue;
        char c = t->start[0];
        if (c == '(') pdepth++;
        else if (c == ')' && pdepth > 0) pdepth--;
        else if (c == '{') bdepth++;
        else if (c == '}') {
            if (bdepth > 0) {
                bdepth--;
                if (bdepth == 0 && pdepth == 0) return j;
            }
        } else if (c == ';' && pdepth == 0 && bdepth == 0) {
            return j;
        }
    }
    return limit > start ? (limit - 1u) : start;
}

/* ==================== 1. Upgraded 3-Hop COARSE_REACTIVE_SLOT ==================== */

typedef struct {
    const lex_result_t *lr;
    const offroad_fn_t *fns;
    size_t              fn_cnt;
    bool                has_short_names;
    uint8_t             on_stack[OFFROAD_MAX_FNS];
    uint8_t             memo_mask[OFFROAD_MAX_FNS]; /* bit0: non-loop, bit1: in-loop */
    int                 memo_inter[OFFROAD_MAX_FNS];
    int                 total_interactive;
    const token_t      *heavy_tok;
    const token_t      *heavy_via_fn;
    int                 heavy_hop;
    const token_t      *loop_tok;
    const token_t      *loop_via_fn;
    int                 loop_hop;
} antislop_slot_walk_t;

static int antislop_walk_slot_fn(antislop_slot_walk_t *w, size_t fn_idx, int hop, bool in_loop);

static void antislop_stmt_body(const lex_result_t *lr, size_t pos, size_t limit,
                               size_t *out_s, size_t *out_e, size_t *out_after) {
    if (pos < limit && tok_eq(&lr->items[pos], "{")) {
        size_t cb = find_matching_brace(lr, pos);
        if (cb < limit) {
            *out_s = pos + 1u;
            *out_e = cb;
            *out_after = cb + 1u;
            return;
        }
    }
    size_t se = antislop_find_stmt_end(lr, pos, limit);
    *out_s = pos;
    *out_e = (se < limit) ? (se + 1u) : limit;
    *out_after = *out_e;
}

static int antislop_walk_range(antislop_slot_walk_t *w, size_t fn_idx, size_t start, size_t end,
                               int hop, bool in_loop) {
    const lex_result_t *lr = w->lr;
    const offroad_fn_t *fn = &w->fns[fn_idx];
    const token_t *fname   = &lr->items[fn->name_idx];
    int count = 0;

    for (size_t i = start; i < end; i++) {
        const token_t *ti = &lr->items[i];

        /* Mutually exclusive if / else if / else chain: take max interactive count across branches */
        if (ti->kind == TOK_IDENT && tok_eq(ti, "if") && i + 1u < end &&
            tok_eq(&lr->items[i + 1u], "(")) {
            int branch_max = 0;
            size_t cur = i;
            size_t after = i + 1u;
            while (cur < end && tok_eq(&lr->items[cur], "if") && cur + 1u < end &&
                   tok_eq(&lr->items[cur + 1u], "(")) {
                size_t cp = find_matching_paren(lr, cur + 1u);
                if (cp >= end || cp + 1u >= end) { after = end; break; }
                size_t bs = 0u, be = 0u;
                antislop_stmt_body(lr, cp + 1u, end, &bs, &be, &after);
                int bc = antislop_walk_range(w, fn_idx, bs, be, hop, in_loop);
                if (bc > branch_max) branch_max = bc;
                if (after < end && tok_eq(&lr->items[after], "else")) {
                    if (after + 2u < end && tok_eq(&lr->items[after + 1u], "if") &&
                        tok_eq(&lr->items[after + 2u], "(")) {
                        cur = after + 1u;
                        continue;
                    }
                    size_t es = 0u, ee = 0u, eafter = after + 1u;
                    antislop_stmt_body(lr, after + 1u, end, &es, &ee, &eafter);
                    int ec = antislop_walk_range(w, fn_idx, es, ee, hop, in_loop);
                    if (ec > branch_max) branch_max = ec;
                    after = eafter;
                }
                break;
            }
            count += branch_max;
            i = (after > i) ? (after - 1u) : i;
            continue;
        }

        /* Loop scopes: for (...) / while (...) / do { ... } */
        if (ti->kind == TOK_IDENT && i + 1u < end) {
            if ((tok_eq(ti, "for") || tok_eq(ti, "while")) && tok_eq(&lr->items[i + 1u], "(")) {
                size_t cp = find_matching_paren(lr, i + 1u);
                if (cp < end && cp + 1u < end) {
                    size_t ls = 0u, le = 0u, after = end;
                    antislop_stmt_body(lr, cp + 1u, end, &ls, &le, &after);
                    count += antislop_walk_range(w, fn_idx, ls, le, hop, true);
                    i = (after > i) ? (after - 1u) : i;
                }
                continue;
            }
            if (tok_eq(ti, "do") && tok_eq(&lr->items[i + 1u], "{")) {
                size_t cb = find_matching_brace(lr, i + 1u);
                if (cb < end) {
                    count += antislop_walk_range(w, fn_idx, i + 2u, cb, hop, true);
                    i = cb;
                }
                continue;
            }
        }

        if (ti->kind != TOK_IDENT || i + 1u >= end || !tok_eq(&lr->items[i + 1u], "(")) continue;
        size_t cp = find_matching_paren(lr, i + 1u);
        int end_line = (cp < lr->count) ? lr->items[cp].line : ti->line;
        bool suppressed = range_has_ok(lr, ti->line, end_line);

        bool is_inter = offroad_is_interactive_widget(ti, w->has_short_names) ||
                        antislop_is_context_menu_call(ti);
        if (!is_inter && cp < end && antislop_is_container_for_interactive(ti, w->has_short_names)) {
            is_inter = antislop_container_spec_is_interactive(lr, i + 1u, cp);
        }

        if (is_inter && !suppressed) {
            count++;
            if (in_loop && !w->loop_tok) {
                w->loop_tok    = ti;
                w->loop_via_fn = (hop > 0) ? fname : NULL;
                w->loop_hop    = hop;
            }
        }

        if (!w->heavy_tok && !suppressed && offroad_is_heavy_view_widget(ti, w->has_short_names)) {
            w->heavy_tok    = ti;
            w->heavy_via_fn = (hop > 0) ? fname : NULL;
            w->heavy_hop    = hop;
        }

        if (hop < 3 && !antislop_is_member_access(lr, i, fn->brace_open + 1u)) {
            int callee = antislop_find_fn(lr, w->fns, w->fn_cnt, ti);
            if (callee >= 0 && (size_t)callee != fn_idx &&
                !offroad_fn_header_ok(lr, &w->fns[callee])) {
                count += antislop_walk_slot_fn(w, (size_t)callee, hop + 1, in_loop);
            }
        }
    }
    return count;
}

static int antislop_walk_slot_fn(antislop_slot_walk_t *w, size_t fn_idx, int hop, bool in_loop) {
    if (fn_idx >= w->fn_cnt || w->on_stack[fn_idx]) return 0;
    uint8_t bit = in_loop ? 2u : 1u;
    if ((w->memo_mask[fn_idx] & bit) != 0u) return w->memo_inter[fn_idx];

    w->on_stack[fn_idx] = 1u;
    const offroad_fn_t *fn = &w->fns[fn_idx];
    int n = antislop_walk_range(w, fn_idx, fn->brace_open + 1u, fn->brace_close, hop, in_loop);
    w->on_stack[fn_idx] = 0u;
    w->memo_mask[fn_idx] |= bit;
    w->memo_inter[fn_idx] = n;
    return n;
}

static void antislop_scan_coarse_reactive_slots(const char *path, const lex_result_t *lr,
                                                const offroad_fn_t *fns, size_t fn_cnt,
                                                bool has_short_names) {
    static const char k_slot_fix[] =
        "Mount subtree once and bind fine-grained signals (.label_sig, .bg_sig, .visible_sig, "
        "IG_SHOW, IG_FOR_SLICE) instead of remounting a whole panel or interactive loop inside "
        "IG_REACTIVE_SLOT (or add /* ig-lint-ok: <reason> */ for static non-streaming slots).";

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
                slots[slot_cnt++] = (offroad_slot_ref_t){ fs, t->line, lr->items[cp].line };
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
        antislop_slot_walk_t w;
        memset(&w, 0, sizeof(w));
        w.lr              = lr;
        w.fns             = fns;
        w.fn_cnt          = fn_cnt;
        w.has_short_names = has_short_names;
        w.total_interactive = antislop_walk_slot_fn(&w, f, 0, false);

        if (body_lines > 60 || w.total_interactive >= 8 || w.heavy_tok != NULL || w.loop_tok != NULL) {
            char msg[256];
            int flen = (int)(fname->len < 40u ? fname->len : 40u);
            if (w.loop_tok != NULL) {
                int wlen = (int)(w.loop_tok->len < 28u ? w.loop_tok->len : 28u);
                if (w.loop_via_fn != NULL) {
                    int vlen = (int)(w.loop_via_fn->len < 32u ? w.loop_via_fn->len : 32u);
                    snprintf(msg, sizeof(msg),
                             "Coarse IG_REACTIVE_SLOT callback '%.*s' mounts '%.*s' in a loop via helper '%.*s' (hop %d); cancels clicks & thrashes layout",
                             flen, fname->start, wlen, w.loop_tok->start,
                             vlen, w.loop_via_fn->start, w.loop_hop);
                } else {
                    snprintf(msg, sizeof(msg),
                             "Coarse IG_REACTIVE_SLOT callback '%.*s' mounts interactive '%.*s' inside a loop; use keyed IG_FOR_SLICE instead",
                             flen, fname->start, wlen, w.loop_tok->start);
                }
            } else if (w.heavy_tok != NULL) {
                int hlen = (int)(w.heavy_tok->len < 28u ? w.heavy_tok->len : 28u);
                if (w.heavy_via_fn != NULL) {
                    int vlen = (int)(w.heavy_via_fn->len < 32u ? w.heavy_via_fn->len : 32u);
                    snprintf(msg, sizeof(msg),
                             "Coarse IG_REACTIVE_SLOT callback '%.*s' mounts heavy view '%.*s' via helper '%.*s' (hop %d)",
                             flen, fname->start, hlen, w.heavy_tok->start,
                             vlen, w.heavy_via_fn->start, w.heavy_hop);
                } else {
                    snprintf(msg, sizeof(msg),
                             "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines, mounts %.*s) cancels in-flight clicks and thrashes layout",
                             flen, fname->start, body_lines, hlen, w.heavy_tok->start);
                }
            } else if (w.total_interactive >= 8) {
                snprintf(msg, sizeof(msg),
                         "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines, %d interactive widgets across call graph) cancels in-flight clicks and thrashes layout",
                         flen, fname->start, body_lines, w.total_interactive);
            } else {
                snprintf(msg, sizeof(msg),
                         "Coarse IG_REACTIVE_SLOT callback '%.*s' (%d lines > 60) cancels in-flight clicks and thrashes layout",
                         flen, fname->start, body_lines);
            }
            add_finding_ex(path, fname->line, "COARSE_REACTIVE_SLOT", msg, k_slot_fix, !g_strict_hygiene);
        }
    }
}

/* ==================== 2. DEMO_BRANCH_BYPASS ==================== */

static bool antislop_is_demo_ident(const token_t *t) {
    return t && t->kind == TOK_IDENT &&
           tok_in_list(t, "demo_mode is_demo g_demo_mode in_demo in_demo_mode "
                          "use_demo use_demo_mode is_demo_mode");
}

static void antislop_scan_demo_branch_bypass(const char *path, const lex_result_t *lr,
                                             const offroad_fn_t *fns, size_t fn_cnt) {
    static const char k_demo_fix[] =
        "Eliminate dual-codepath demo_mode branches; route live sockets and recorded traces "
        "through one production ig_channel_t via ig_channel_posix_connect_or_replay() / "
        "ig_channel_attach_replay_mem() (or add /* ig-lint-ok: <reason> */).";

    for (size_t f = 0u; f < fn_cnt; f++) {
        const offroad_fn_t *fn = &fns[f];
        if (offroad_fn_header_ok(lr, fn)) continue;
        int last_line = -1;

        for (size_t i = fn->brace_open + 1u; i < fn->brace_close; i++) {
            const token_t *ti = &lr->items[i];

            /* Pattern A: if (... demo_mode / is_demo ...) */
            if (ti->kind == TOK_IDENT && tok_eq(ti, "if") &&
                i + 1u < fn->brace_close && tok_eq(&lr->items[i + 1u], "(")) {
                size_t cp = find_matching_paren(lr, i + 1u);
                if (cp < fn->brace_close) {
                    if (!range_has_ok(lr, ti->line, lr->items[cp].line)) {
                        for (size_t j = i + 2u; j < cp; j++) {
                            if (antislop_is_demo_ident(&lr->items[j])) {
                                if (ti->line != last_line) {
                                    char msg[192];
                                    snprintf(msg, sizeof(msg),
                                             "In-app demo_mode branch ('%.*s') bypasses single production ig_channel_t codepath",
                                             (int)(lr->items[j].len < 32u ? lr->items[j].len : 32u),
                                             lr->items[j].start);
                                    add_finding(path, ti->line, "DEMO_BRANCH_BYPASS", msg, k_demo_fix);
                                    last_line = ti->line;
                                }
                                break;
                            }
                        }
                    }
                    i = cp;
                    continue;
                }
            }

            /* Pattern B: ->demo_mode / .demo_mode / ->is_demo / .is_demo outside if-cond */
            if (ti->kind == TOK_PUNCT && (tok_eq(ti, "->") || tok_eq(ti, ".")) &&
                i + 1u < fn->brace_close && antislop_is_demo_ident(&lr->items[i + 1u])) {
                const token_t *fld = &lr->items[i + 1u];
                if (!line_is_ok(lr, fld->line) && fld->line != last_line) {
                    char msg[192];
                    snprintf(msg, sizeof(msg),
                             "In-app '%.*s%.*s' access forks demo behavior off the production ig_channel_t codepath",
                             (int)ti->len, ti->start,
                             (int)(fld->len < 32u ? fld->len : 32u), fld->start);
                    add_finding(path, fld->line, "DEMO_BRANCH_BYPASS", msg, k_demo_fix);
                    last_line = fld->line;
                }
            }
        }
    }
}

/* ==================== 3. UNDEBOUNCED_INPUT_RPC ==================== */

static bool antislop_is_rpc_call(const token_t *t) {
    return t && t->kind == TOK_IDENT &&
           tok_in_list(t, "ig_channel_request ig_channel_request_raw "
                          "ig_channel_send ig_resource_refetch");
}

static bool antislop_fn_calls_rpc(const lex_result_t *lr, const offroad_fn_t *fns,
                                  size_t fn_cnt, size_t fn_idx, int hop,
                                  bool *visited, const token_t **out_rpc) {
    if (fn_idx >= fn_cnt || visited[fn_idx]) return false;
    visited[fn_idx] = true;
    const offroad_fn_t *fn = &fns[fn_idx];

    for (size_t i = fn->brace_open + 1u; i + 1u < fn->brace_close; i++) {
        const token_t *ti = &lr->items[i];
        if (ti->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        if (antislop_is_member_access(lr, i, fn->brace_open + 1u)) continue;

        if (antislop_is_rpc_call(ti) && !line_is_ok(lr, ti->line)) {
            if (out_rpc) *out_rpc = ti;
            return true;
        }
        if (hop < 2) {
            int callee = antislop_find_fn(lr, fns, fn_cnt, ti);
            if (callee >= 0 && (size_t)callee != fn_idx &&
                !offroad_fn_header_ok(lr, &fns[callee]) &&
                antislop_fn_calls_rpc(lr, fns, fn_cnt, (size_t)callee, hop + 1, visited, out_rpc)) {
                return true;
            }
        }
    }
    return false;
}

static void antislop_scan_undebounced_input_rpc(const char *path, const lex_result_t *lr,
                                                const offroad_fn_t *fns, size_t fn_cnt,
                                                bool has_short_names) {
    static const char k_rpc_fix[] =
        "Set .debounce_ms = 250 (e.g. 150..350) on IG_TEXTFIELD / TEXTFIELD so typing "
        "does not spam ig_channel_request / ig_channel_send / ig_resource_refetch per keystroke.";

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        if (!(tok_eq(t, "IG_TEXTFIELD") || tok_eq(t, "ig_build_textfield") ||
              (has_short_names && tok_eq(t, "TEXTFIELD")))) {
            continue;
        }
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= lr->count || range_has_ok(lr, t->line, lr->items[cp].line)) continue;

        bool has_debounce = false;
        const token_t *on_change_tok = NULL;

        for (size_t j = i + 2u; j + 3u < cp; j++) {
            if (!tok_eq(&lr->items[j], ".")) continue;
            const token_t *fld = &lr->items[j + 1u];
            if (fld->kind != TOK_IDENT || !tok_eq(&lr->items[j + 2u], "=")) continue;
            size_t v = j + 3u;
            if (tok_eq(fld, "debounce_ms")) {
                if (lr->items[v].kind == TOK_NUMBER) {
                    if (parse_tok_double(&lr->items[v]) > 0.0) has_debounce = true;
                } else if (lr->items[v].kind == TOK_IDENT && !tok_eq(&lr->items[v], "NULL")) {
                    has_debounce = true;
                }
            } else if (tok_eq(fld, "on_change")) {
                while (v < cp && (tok_eq(&lr->items[v], "&") || tok_eq(&lr->items[v], "("))) v++;
                if (v < cp && lr->items[v].kind == TOK_IDENT && !tok_eq(&lr->items[v], "NULL")) {
                    on_change_tok = &lr->items[v];
                }
            }
        }

        if (!on_change_tok || has_debounce) continue;
        int cb_idx = antislop_find_fn(lr, fns, fn_cnt, on_change_tok);
        if (cb_idx < 0 || offroad_fn_header_ok(lr, &fns[cb_idx])) continue;

        bool visited[OFFROAD_MAX_FNS];
        memset(visited, 0, sizeof(visited));
        const token_t *rpc_tok = NULL;
        if (antislop_fn_calls_rpc(lr, fns, fn_cnt, (size_t)cb_idx, 0, visited, &rpc_tok)) {
            char msg[224];
            snprintf(msg, sizeof(msg),
                     "%.*s wires .on_change = '%.*s' without .debounce_ms while invoking %.*s()",
                     (int)(t->len < 24u ? t->len : 24u), t->start,
                     (int)(on_change_tok->len < 40u ? on_change_tok->len : 40u), on_change_tok->start,
                     (int)(rpc_tok && rpc_tok->len < 32u ? rpc_tok->len : 32u),
                     rpc_tok ? rpc_tok->start : "RPC");
            add_finding(path, t->line, "UNDEBOUNCED_INPUT_RPC", msg, k_rpc_fix);
        }
    }
}

#include "igni_lint_perf.h"
#include "igni_lint_state.h"

static void check_antislop_rules(const char *path, const lex_result_t *lr, bool has_short_names) {
    offroad_fn_t fns[OFFROAD_MAX_FNS];
    size_t fn_cnt = offroad_collect_fns(lr, fns, OFFROAD_MAX_FNS);
    antislop_scan_coarse_reactive_slots(path, lr, fns, fn_cnt, has_short_names);
    antislop_scan_demo_branch_bypass(path, lr, fns, fn_cnt);
    antislop_scan_undebounced_input_rpc(path, lr, fns, fn_cnt, has_short_names);
    check_perf_smell_rules(path, lr, fns, fn_cnt, has_short_names);
    check_state_hygiene_rules(path, lr, fns, fn_cnt, has_short_names);
}

#endif /* IGNI_LINT_ANTISLOP_H */
