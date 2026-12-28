/*
 * tools/igni_lint_perf.h — Build-Time Render-Loop & Reactivity Perf-Smell Rules
 *
 * Included by tools/igni_lint_antislop.h:
 *   1. SIGNAL_EFFECT_CYCLE:         1-hop or 2-hop unconditional signal -> effect -> signal cycle.
 *   2. TICK_OR_FRAME_REMOUNT:       ig_on_frame() callback creating nodes/scopes, mutating layout,
 *                                   or writing signals feeding IG_REACTIVE_SLOT / IG_SHOW / IG_SWITCH.
 *   3. ALLOC_IN_HOT_CALLBACK:       malloc/calloc/realloc/strdup/ig_node_create/ig_scope_create
 *                                   inside ig_on_frame() or .on_paint/.paint callbacks.
 *   4. OPAQUE_HOVER_ALPHA_MISMATCH: opaque surface token (SURFACE_CARD / SURFACE_ELEVATED /
 *                                   SURFACE_BASE) paired with translucent IG_TOK_SURFACE_HOVER.
 */
#ifndef IGNI_LINT_PERF_H
#define IGNI_LINT_PERF_H

#define PERF_MAX_REFS     64
#define PERF_MAX_SIGS     32
#define PERF_SIG_KEY_LEN  64

typedef struct {
    size_t fn_idx;
    int    reg_line;
    char   reads[PERF_MAX_SIGS][PERF_SIG_KEY_LEN];
    int    read_cnt;
    char   writes[PERF_MAX_SIGS][PERF_SIG_KEY_LEN];
    int    write_lines[PERF_MAX_SIGS];
    int    write_cnt;
} perf_eff_info_t;

static bool perf_is_sig_read(const token_t *t) {
    return t && t->kind == TOK_IDENT &&
           tok_in_list(t, "ig_sig_get_bool ig_sig_get_i32 ig_sig_get_f32 ig_sig_get_rgba "
                          "ig_sig_get_str ig_sig_get_ptr ig_get");
}

static bool perf_is_sig_write(const token_t *t) {
    return t && t->kind == TOK_IDENT &&
           tok_in_list(t, "ig_sig_set_bool ig_sig_set_i32 ig_sig_set_f32 ig_sig_set_rgba "
                          "ig_sig_set_str ig_sig_set_ptr ig_set");
}

static bool perf_is_hot_alloc(const token_t *t) {
    return t && t->kind == TOK_IDENT &&
           tok_in_list(t, "malloc calloc realloc strdup strndup ig_node_create ig_scope_create");
}

static bool perf_is_frame_layout_mut(const token_t *t, bool has_short_names) {
    if (!t || t->kind != TOK_IDENT) return false;
    if (tok_in_list(t, "ig_node_set_layout ig_node_set_display ig_node_create ig_scope_create "
                       "ig_build_box ig_build_row ig_build_col ig_build_button ig_build_card "
                       "IG_BOX IG_ROW IG_COL IG_BUTTON IG_CARD")) {
        return true;
    }
    if (has_short_names && tok_in_list(t, "BOX ROW COL BUTTON CARD")) return true;
    return false;
}

static void perf_format_expr_key(const lex_result_t *lr, size_t s, size_t e, char *out, size_t cap) {
    size_t pos = 0u;
    out[0] = '\0';
    /* Trim outer parens and leading & */
    while (s + 2u <= e && tok_eq(&lr->items[s], "(") && tok_eq(&lr->items[e - 1u], ")")) {
        if (find_matching_paren(lr, s) == e - 1u) { s++; e--; }
        else break;
    }
    if (s < e && tok_eq(&lr->items[s], "&")) s++;
    for (size_t i = s; i < e && pos + 1u < cap; i++) {
        const token_t *t = &lr->items[i];
        /* Normalize trailing .sig on typed signals so ig_get(ctx, app->x) matches ig_sig_set_i32(ctx, app->x.sig, ...) */
        if (i + 1u < e && tok_eq(t, ".") && tok_eq(&lr->items[i + 1u], "sig") && i + 2u == e) {
            break;
        }
        size_t n = t->len;
        if (pos + n >= cap) n = cap - 1u - pos;
        memcpy(out + pos, t->start, n);
        pos += n;
    }
    out[pos] = '\0';
}

static void perf_add_sig_key(char list[][PERF_SIG_KEY_LEN], int *lines, int *cnt,
                             const char *key, int line) {
    if (!key || !key[0] || *cnt >= PERF_MAX_SIGS) return;
    for (int i = 0; i < *cnt; i++) {
        if (strcmp(list[i], key) == 0) return;
    }
    snprintf(list[*cnt], PERF_SIG_KEY_LEN, "%s", key);
    if (lines) lines[*cnt] = line;
    (*cnt)++;
}

static bool perf_list_has_key(char list[][PERF_SIG_KEY_LEN], int cnt, const char *key) {
    for (int i = 0; i < cnt; i++) {
        if (strcmp(list[i], key) == 0) return true;
    }
    return false;
}

static void perf_collect_fn_sig_rw(const lex_result_t *lr, size_t s, size_t e,
                                   bool in_cond, bool in_untrack, perf_eff_info_t *info) {
    for (size_t i = s; i < e; i++) {
        const token_t *ti = &lr->items[i];

        /* Track IG_UNTRACK(ctx) { ... } blocks */
        if (ti->kind == TOK_IDENT && tok_eq(ti, "IG_UNTRACK") &&
            i + 1u < e && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < e && cp + 1u < e) {
                size_t bs = 0u, be = 0u, after = e;
                antislop_stmt_body(lr, cp + 1u, e, &bs, &be, &after);
                perf_collect_fn_sig_rw(lr, bs, be, in_cond, true, info);
                i = (after > i) ? (after - 1u) : i;
                continue;
            }
        }
        if (ti->kind == TOK_IDENT && tok_eq(ti, "ig_untrack_begin")) {
            in_untrack = true;
            continue;
        }
        if (ti->kind == TOK_IDENT && tok_eq(ti, "ig_untrack_end")) {
            in_untrack = false;
            continue;
        }

        /* Conditional branches (if / switch / while / for): reads inside condition still count,
         * writes inside body are guarded (not unconditional top-level cycle writes). */
        if (ti->kind == TOK_IDENT &&
            (tok_eq(ti, "if") || tok_eq(ti, "switch") || tok_eq(ti, "while") || tok_eq(ti, "for")) &&
            i + 1u < e && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < e) {
                /* Collect reads inside the condition itself */
                perf_collect_fn_sig_rw(lr, i + 2u, cp, true, in_untrack, info);
                if (cp + 1u < e) {
                    size_t bs = 0u, be = 0u, after = e;
                    antislop_stmt_body(lr, cp + 1u, e, &bs, &be, &after);
                    perf_collect_fn_sig_rw(lr, bs, be, true, in_untrack, info);
                    i = (after > i) ? (after - 1u) : i;
                    continue;
                }
            }
        }

        if (ti->kind != TOK_IDENT || i + 1u >= e || !tok_eq(&lr->items[i + 1u], "(")) continue;
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= e) continue;

        bool is_rd = perf_is_sig_read(ti);
        bool is_wr = perf_is_sig_write(ti);
        if (!is_rd && !is_wr) continue;
        if (range_has_ok(lr, ti->line, lr->items[cp].line)) continue;

        offroad_span_t args[4];
        size_t argc = offroad_split_args(lr, i + 1u, cp, args, 4u);
        if (argc >= 2u) {
            char key[PERF_SIG_KEY_LEN];
            perf_format_expr_key(lr, args[1].s, args[1].e, key, sizeof(key));
            if (is_rd && !in_untrack) {
                perf_add_sig_key(info->reads, NULL, &info->read_cnt, key, ti->line);
            } else if (is_wr && !in_cond && !in_untrack) {
                perf_add_sig_key(info->writes, info->write_lines, &info->write_cnt, key, ti->line);
            }
        }
    }
}

static void perf_scan_signal_effect_cycles(const char *path, const lex_result_t *lr,
                                           const offroad_fn_t *fns, size_t fn_cnt,
                                           bool has_short_names) {
    static const char k_cyc_fix[] =
        "Break the reactive cycle: compute derived values with ig_memo_* instead of writing "
        "back to subscribed signals in an effect, or wrap deliberate one-way updates in IG_UNTRACK(ctx).";

    perf_eff_info_t effs[PERF_MAX_REFS];
    int eff_cnt = 0;

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        size_t fn_arg = 99u;
        if (tok_eq(t, "ig_effect_create")) fn_arg = 1u;
        else if (tok_eq(t, "IG_EFFECT") || (has_short_names && tok_eq(t, "EFFECT"))) fn_arg = 0u;
        else continue;

        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= lr->count || range_has_ok(lr, t->line, lr->items[cp].line)) continue;
        offroad_span_t args[4];
        size_t argc = offroad_split_args(lr, i + 1u, cp, args, 4u);
        if (argc <= fn_arg || eff_cnt >= PERF_MAX_REFS) continue;

        size_t fs = args[fn_arg].s, fe = args[fn_arg].e;
        if (fs < fe && tok_eq(&lr->items[fs], "&")) fs++;
        if (fs + 1u != fe || lr->items[fs].kind != TOK_IDENT) continue;
        int fidx = antislop_find_fn(lr, fns, fn_cnt, &lr->items[fs]);
        if (fidx < 0 || offroad_fn_header_ok(lr, &fns[fidx])) continue;

        /* Skip duplicate registration of same effect callback */
        bool dup = false;
        for (int k = 0; k < eff_cnt; k++) {
            if (effs[k].fn_idx == (size_t)fidx) { dup = true; break; }
        }
        if (dup) continue;

        perf_eff_info_t *ei = &effs[eff_cnt++];
        memset(ei, 0, sizeof(*ei));
        ei->fn_idx   = (size_t)fidx;
        ei->reg_line = t->line;
        perf_collect_fn_sig_rw(lr, fns[fidx].brace_open + 1u, fns[fidx].brace_close,
                               false, false, ei);
    }

    /* 1-hop self-cycles */
    for (int a = 0; a < eff_cnt; a++) {
        const token_t *fn_a = &lr->items[fns[effs[a].fn_idx].name_idx];
        for (int w = 0; w < effs[a].write_cnt; w++) {
            if (perf_list_has_key(effs[a].reads, effs[a].read_cnt, effs[a].writes[w])) {
                char msg[240];
                snprintf(msg, sizeof(msg),
                         "Effect '%.*s' unconditionally writes signal '%s' that it also subscribes to (1-hop reactive cycle)",
                         (int)(fn_a->len < 40u ? fn_a->len : 40u), fn_a->start, effs[a].writes[w]);
                add_finding(path, effs[a].write_lines[w], "SIGNAL_EFFECT_CYCLE", msg, k_cyc_fix);
            }
        }
    }

    /* 2-hop ping-pong cycles (A reads X & writes Y, B reads Y & writes X) */
    for (int a = 0; a < eff_cnt; a++) {
        for (int b = a + 1; b < eff_cnt; b++) {
            for (int wa = 0; wa < effs[a].write_cnt; wa++) {
                const char *sig_y = effs[a].writes[wa];
                if (!perf_list_has_key(effs[b].reads, effs[b].read_cnt, sig_y)) continue;
                for (int wb = 0; wb < effs[b].write_cnt; wb++) {
                    const char *sig_x = effs[b].writes[wb];
                    if (perf_list_has_key(effs[a].reads, effs[a].read_cnt, sig_x)) {
                        const token_t *fn_a = &lr->items[fns[effs[a].fn_idx].name_idx];
                        const token_t *fn_b = &lr->items[fns[effs[b].fn_idx].name_idx];
                        char msg[256];
                        snprintf(msg, sizeof(msg),
                                 "2-hop reactive cycle between '%.*s' (%s -> %s) and '%.*s' (%s -> %s)",
                                 (int)(fn_a->len < 32u ? fn_a->len : 32u), fn_a->start, sig_x, sig_y,
                                 (int)(fn_b->len < 32u ? fn_b->len : 32u), fn_b->start, sig_y, sig_x);
                        add_finding(path, effs[a].write_lines[wa], "SIGNAL_EFFECT_CYCLE", msg, k_cyc_fix);
                        goto next_pair;
                    }
                }
            }
next_pair:;
        }
    }
}

/* ==================== 2 & 3. TICK_OR_FRAME_REMOUNT + ALLOC_IN_HOT_CALLBACK ==================== */

static bool perf_walk_hot_fn(const lex_result_t *lr, const offroad_fn_t *fns, size_t fn_cnt,
                             size_t fn_idx, int hop, bool *visited, bool check_layout,
                             bool has_short_names, const token_t **out_tok, int *out_line) {
    if (fn_idx >= fn_cnt || visited[fn_idx]) return false;
    visited[fn_idx] = true;
    const offroad_fn_t *fn = &fns[fn_idx];
    for (size_t i = fn->brace_open + 1u; i + 1u < fn->brace_close; i++) {
        const token_t *ti = &lr->items[i];
        if (ti->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        if (antislop_is_member_access(lr, i, fn->brace_open + 1u)) continue;
        if (line_is_ok(lr, ti->line)) continue;

        bool hit = check_layout ? perf_is_frame_layout_mut(ti, has_short_names)
                                : perf_is_hot_alloc(ti);
        if (hit) {
            if (out_tok) *out_tok = ti;
            if (out_line) *out_line = ti->line;
            return true;
        }
        if (hop < 2) {
            int callee = antislop_find_fn(lr, fns, fn_cnt, ti);
            if (callee >= 0 && (size_t)callee != fn_idx &&
                !offroad_fn_header_ok(lr, &fns[callee]) &&
                perf_walk_hot_fn(lr, fns, fn_cnt, (size_t)callee, hop + 1, visited,
                                 check_layout, has_short_names, out_tok, out_line)) {
                return true;
            }
        }
    }
    return false;
}

static void perf_scan_hot_callbacks(const char *path, const lex_result_t *lr,
                                    const offroad_fn_t *fns, size_t fn_cnt,
                                    bool has_short_names) {
    static const char k_alloc_fix[] =
        "Eliminate heap/node/scope allocations inside ig_on_frame() and .on_paint callbacks; "
        "pre-allocate fixed buffers or nodes once on mount and update paint/GPU transform properties.";
    static const char k_frame_fix[] =
        "Do not create widgets/nodes or mutate layout inside ig_on_frame(); drive smooth motion "
        "via GPU-only ig_node_set_transform / ig_node_set_opacity / ig_node_set_shader_time.";

    size_t frame_fns[PERF_MAX_REFS];
    int    frame_cnt = 0;
    size_t paint_fns[PERF_MAX_REFS];
    int    paint_cnt = 0;

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];

        /* ig_on_frame(ctx, active_sig, fn, ud) -> arg 2 */
        if (t->kind == TOK_IDENT && tok_eq(t, "ig_on_frame") && tok_eq(&lr->items[i + 1u], "(")) {
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp < lr->count && !range_has_ok(lr, t->line, lr->items[cp].line)) {
                offroad_span_t args[5];
                size_t argc = offroad_split_args(lr, i + 1u, cp, args, 5u);
                if (argc >= 3u && frame_cnt < PERF_MAX_REFS) {
                    size_t fs = args[2].s, fe = args[2].e;
                    if (fs < fe && tok_eq(&lr->items[fs], "&")) fs++;
                    if (fs + 1u == fe && lr->items[fs].kind == TOK_IDENT) {
                        int fi = antislop_find_fn(lr, fns, fn_cnt, &lr->items[fs]);
                        if (fi >= 0 && !offroad_fn_header_ok(lr, &fns[fi])) {
                            frame_fns[frame_cnt++] = (size_t)fi;
                        }
                    }
                }
            }
        }

        /* .on_paint = fn / .paint = fn */
        if (tok_eq(t, ".") && i + 3u < lr->count &&
            (tok_eq(&lr->items[i + 1u], "on_paint") || tok_eq(&lr->items[i + 1u], "paint")) &&
            tok_eq(&lr->items[i + 2u], "=")) {
            size_t v = i + 3u;
            if (v < lr->count && tok_eq(&lr->items[v], "&")) v++;
            if (v < lr->count && lr->items[v].kind == TOK_IDENT &&
                !tok_eq(&lr->items[v], "NULL") && !line_is_ok(lr, t->line) &&
                paint_cnt < PERF_MAX_REFS) {
                int fi = antislop_find_fn(lr, fns, fn_cnt, &lr->items[v]);
                if (fi >= 0 && !offroad_fn_header_ok(lr, &fns[fi])) {
                    paint_fns[paint_cnt++] = (size_t)fi;
                }
            }
        }
    }

    for (int k = 0; k < frame_cnt; k++) {
        size_t fi = frame_fns[k];
        const token_t *fname = &lr->items[fns[fi].name_idx];
        bool visited[OFFROAD_MAX_FNS];
        const token_t *hit = NULL;
        int hit_line = fname->line;

        memset(visited, 0, sizeof(visited));
        if (perf_walk_hot_fn(lr, fns, fn_cnt, fi, 0, visited, false, has_short_names, &hit, &hit_line)) {
            char msg[240];
            snprintf(msg, sizeof(msg),
                     "Hot ig_on_frame callback '%.*s' invokes allocating/structural '%.*s()' every frame",
                     (int)(fname->len < 40u ? fname->len : 40u), fname->start,
                     (int)(hit->len < 32u ? hit->len : 32u), hit->start);
            add_finding(path, hit_line, "ALLOC_IN_HOT_CALLBACK", msg, k_alloc_fix);
        } else {
            memset(visited, 0, sizeof(visited));
            if (perf_walk_hot_fn(lr, fns, fn_cnt, fi, 0, visited, true, has_short_names, &hit, &hit_line)) {
                char msg[240];
                snprintf(msg, sizeof(msg),
                         "Hot ig_on_frame callback '%.*s' mutates layout/mounts via '%.*s()' every frame",
                         (int)(fname->len < 40u ? fname->len : 40u), fname->start,
                         (int)(hit->len < 32u ? hit->len : 32u), hit->start);
                add_finding(path, hit_line, "TICK_OR_FRAME_REMOUNT", msg, k_frame_fix);
            }
        }
        /* Track signals written in ig_on_frame that directly drive IG_SHOW / IG_SWITCH / IG_REACTIVE_SLOT */
        if (!hit) {
            char slot_sigs[PERF_MAX_SIGS][PERF_SIG_KEY_LEN];
            int  slot_sig_cnt = 0;
            for (size_t j = 0u; j + 1u < lr->count; j++) {
                const token_t *st = &lr->items[j];
                if (st->kind != TOK_IDENT || !tok_eq(&lr->items[j + 1u], "(")) continue;
                bool is_struct = tok_in_list(st, "IG_SHOW IG_SHOW_T IG_SWITCH IG_SWITCH_T IG_REACTIVE_SLOT") ||
                                 (has_short_names && tok_in_list(st, "SHOW SWITCH REACTIVE_SLOT"));
                if (!is_struct) continue;
                size_t scp = find_matching_paren(lr, j + 1u);
                if (scp >= lr->count) continue;
                offroad_span_t sargs[4];
                size_t sargc = offroad_split_args(lr, j + 1u, scp, sargs, 4u);
                if (sargc >= 1u) {
                    char key[PERF_SIG_KEY_LEN];
                    perf_format_expr_key(lr, sargs[0].s, sargs[0].e, key, sizeof(key));
                    perf_add_sig_key(slot_sigs, NULL, &slot_sig_cnt, key, st->line);
                }
            }
            if (slot_sig_cnt > 0) {
                perf_eff_info_t finfo;
                memset(&finfo, 0, sizeof(finfo));
                perf_collect_fn_sig_rw(lr, fns[fi].brace_open + 1u, fns[fi].brace_close,
                                       false, false, &finfo);
                for (int w = 0; w < finfo.write_cnt; w++) {
                    if (perf_list_has_key(slot_sigs, slot_sig_cnt, finfo.writes[w])) {
                        char msg[240];
                        snprintf(msg, sizeof(msg),
                                 "Hot ig_on_frame callback '%.*s' writes structural signal '%s' feeding SHOW/SWITCH/REACTIVE_SLOT",
                                 (int)(fname->len < 40u ? fname->len : 40u), fname->start, finfo.writes[w]);
                        add_finding(path, finfo.write_lines[w], "TICK_OR_FRAME_REMOUNT", msg, k_frame_fix);
                        break;
                    }
                }
            }
        }
    }

    for (int k = 0; k < paint_cnt; k++) {
        size_t fi = paint_fns[k];
        const token_t *fname = &lr->items[fns[fi].name_idx];
        bool visited[OFFROAD_MAX_FNS];
        const token_t *hit = NULL;
        int hit_line = fname->line;
        memset(visited, 0, sizeof(visited));
        if (perf_walk_hot_fn(lr, fns, fn_cnt, fi, 0, visited, false, has_short_names, &hit, &hit_line)) {
            char msg[240];
            snprintf(msg, sizeof(msg),
                     "Hot paint callback '%.*s' invokes allocating/structural '%.*s()' during render",
                     (int)(fname->len < 40u ? fname->len : 40u), fname->start,
                     (int)(hit->len < 32u ? hit->len : 32u), hit->start);
            add_finding(path, hit_line, "ALLOC_IN_HOT_CALLBACK", msg, k_alloc_fix);
        }
    }
}

/* ==================== 4. OPAQUE_HOVER_ALPHA_MISMATCH ==================== */

static void perf_scan_opaque_hover_mismatch(const char *path, const lex_result_t *lr,
                                            bool has_short_names) {
    static const char k_hov_fix[] =
        "Use .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER on opaque cards/surfaces instead of "
        "translucent IG_TOK_SURFACE_HOVER to prevent alpha-drop and mid-transition grey flashes.";

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        if (!antislop_is_container_for_interactive(t, has_short_names)) continue;
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= lr->count || range_has_ok(lr, t->line, lr->items[cp].line)) continue;

        bool opaque_bg = false;
        int  hov_line  = 0;
        for (size_t j = i + 2u; j + 3u < cp; j++) {
            if (!tok_eq(&lr->items[j], ".")) continue;
            const token_t *fld = &lr->items[j + 1u];
            if (fld->kind != TOK_IDENT || !tok_eq(&lr->items[j + 2u], "=")) continue;
            const token_t *val = &lr->items[j + 3u];
            if (tok_eq(fld, "bg_tok") &&
                tok_in_list(val, "IG_TOK_SURFACE_CARD IG_TOK_SURFACE_ELEVATED IG_TOK_SURFACE_BASE")) {
                opaque_bg = true;
            } else if (tok_eq(fld, "hover_bg_tok") && tok_eq(val, "IG_TOK_SURFACE_HOVER")) {
                hov_line = val->line;
            }
        }
        if (opaque_bg && hov_line > 0) {
            char msg[224];
            snprintf(msg, sizeof(msg),
                     "%.*s pairs opaque surface bg_tok with translucent IG_TOK_SURFACE_HOVER; use IG_TOK_SURFACE_CARD_HOVER",
                     (int)(t->len < 24u ? t->len : 24u), t->start);
            add_finding_ex(path, hov_line, "OPAQUE_HOVER_ALPHA_MISMATCH", msg, k_hov_fix, !g_strict_hygiene);
        }
    }
}

static void check_perf_smell_rules(const char *path, const lex_result_t *lr,
                                   const offroad_fn_t *fns, size_t fn_cnt,
                                   bool has_short_names) {
    perf_scan_signal_effect_cycles(path, lr, fns, fn_cnt, has_short_names);
    perf_scan_hot_callbacks(path, lr, fns, fn_cnt, has_short_names);
    perf_scan_opaque_hover_mismatch(path, lr, has_short_names);
}

#endif /* IGNI_LINT_PERF_H */
