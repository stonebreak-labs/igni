/*
 * tools/igni_lint_state.h — SolidJS State-Hygiene Lint Rules (v0.5.0)
 *
 * Included by tools/igni_lint_antislop.h:
 *   1. SYNC_ADAPTER_MONOLITH:        Flags imperative `sync_*` functions writing >= 15 distinct
 *                                    signals from plain mirror structs; directs to single-source
 *                                    signals + MEMO_* combinators + ig_sig_sync_* (`igni doc show state-management`).
 *   2. ASYNC_LOAD_IN_TRANSIENT_SCOPE: Flags `ig_image_load_url_async()` called inside transient
 *                                    IG_SHOW / IG_SWITCH / IG_REACTIVE_SLOT mount callbacks;
 *                                    directs to declarative `IMAGE(0u, .url_sig = ..., .placeholder_skeleton = true)`
 *                                    or `ig_image_load_url_async_ex()` with explicit `owner_scope`.
 *   3. CUSTOM_VEC_FOR_BUILTIN_ICON:  Flags `.on_paint_vec = <fn>` whose name matches a built-in
 *                                    paired icon (heart / pin / thumb / star); directs to
 *                                    `igni doc show ig_icon_t` (70 built-in icons).
 */
#ifndef IGNI_LINT_STATE_H
#define IGNI_LINT_STATE_H

static bool state_lint_ci_contains(const char *hay, size_t hlen, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0u || nlen > hlen) return false;
    for (size_t i = 0u; i + nlen <= hlen; i++) {
        size_t k = 0u;
        while (k < nlen) {
            char a = hay[i + k];
            char b = needle[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            k++;
        }
        if (k == nlen) return true;
    }
    return false;
}

/* 1. SYNC_ADAPTER_MONOLITH */
static void state_scan_sync_monolith(const char *path, const lex_result_t *lr,
                                     const offroad_fn_t *fns, size_t fn_cnt) {
    static const char k_fix[] =
        "Store state directly in typed signals (SIG_*) and derive icons/tones/flags with 1-line "
        "MEMO_SELECT_I32 / MEMO_EQ_STR / MEMO_NOT combinators + ig_sig_sync_* at the wire boundary. "
        "Run `igni doc show state-management` for the idiomatic pattern.";

    for (size_t f = 0u; f < fn_cnt; f++) {
        const offroad_fn_t *fn = &fns[f];
        if (offroad_fn_header_ok(lr, fn)) continue;
        const token_t *nt = &lr->items[fn->name_idx];
        if (!state_lint_ci_contains(nt->start, nt->len, "sync")) continue;

        char seen[32][PERF_SIG_KEY_LEN];
        int  seen_cnt = 0;
        for (size_t i = fn->brace_open + 1u; i + 1u < fn->brace_close; i++) {
            const token_t *ti = &lr->items[i];
            if (!perf_is_sig_write(ti) || !tok_eq(&lr->items[i + 1u], "(")) continue;
            if (line_is_ok(lr, ti->line)) continue;
            size_t cp = find_matching_paren(lr, i + 1u);
            if (cp >= lr->count) continue;
            /* 2nd argument is the target signal */
            int depth = 0, arg = 0;
            size_t a1_s = 0u, a1_e = 0u;
            for (size_t j = i + 2u; j < cp; j++) {
                if (tok_eq(&lr->items[j], "(")) depth++;
                else if (tok_eq(&lr->items[j], ")")) depth--;
                else if (depth == 0 && tok_eq(&lr->items[j], ",")) {
                    if (arg == 0) a1_s = j + 1u;
                    else if (arg == 1) { a1_e = j; break; }
                    arg++;
                }
            }
            if (a1_s > 0u && a1_e > a1_s) {
                char key[PERF_SIG_KEY_LEN];
                perf_format_expr_key(lr, a1_s, a1_e, key, sizeof(key));
                perf_add_sig_key(seen, NULL, &seen_cnt, key, ti->line);
            }
        }
        if (seen_cnt >= 15) {
            char msg[224];
            snprintf(msg, sizeof(msg),
                     "Function '%.*s' imperatively syncs %d+ signals (dual-truth sync adapter monolith)",
                     (int)(nt->len < 48u ? nt->len : 48u), nt->start, seen_cnt);
            add_finding(path, nt->line, "SYNC_ADAPTER_MONOLITH", msg, k_fix);
        }
    }
}

/* 2. ASYNC_LOAD_IN_TRANSIENT_SCOPE */
static bool state_fn_calls_bare_img_async(const lex_result_t *lr, const offroad_fn_t *fns,
                                          size_t fn_cnt, size_t fn_idx, int hop,
                                          bool *visited, const token_t **out_tok) {
    if (fn_idx >= fn_cnt || visited[fn_idx]) return false;
    visited[fn_idx] = true;
    const offroad_fn_t *fn = &fns[fn_idx];
    for (size_t i = fn->brace_open + 1u; i + 1u < fn->brace_close; i++) {
        const token_t *ti = &lr->items[i];
        if (ti->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        if (antislop_is_member_access(lr, i, fn->brace_open + 1u)) continue;
        if (tok_eq(ti, "ig_image_load_url_async") && !line_is_ok(lr, ti->line)) {
            if (out_tok) *out_tok = ti;
            return true;
        }
        if (hop < 2) {
            int callee = antislop_find_fn(lr, fns, fn_cnt, ti);
            if (callee >= 0 && (size_t)callee != fn_idx &&
                !offroad_fn_header_ok(lr, &fns[callee]) &&
                state_fn_calls_bare_img_async(lr, fns, fn_cnt, (size_t)callee, hop + 1, visited, out_tok)) {
                return true;
            }
        }
    }
    return false;
}

static void state_scan_transient_async_img(const char *path, const lex_result_t *lr,
                                           const offroad_fn_t *fns, size_t fn_cnt,
                                           bool has_short_names) {
    static const char k_fix[] =
        "Use declarative IMAGE(0u, .url_sig = ..., .placeholder_skeleton = true) (context-owned LRU) "
        "or ig_image_load_url_async_ex() with .owner_scope = ig_scope_root(ctx) + .on_cancel so "
        "tab/view unmounts never silently cancel shared image loads. See `igni doc show state-management`.";

    for (size_t i = 0u; i + 1u < lr->count; i++) {
        const token_t *t = &lr->items[i];
        if (t->kind != TOK_IDENT || !tok_eq(&lr->items[i + 1u], "(")) continue;
        bool is_transient = tok_in_list(t, "IG_SHOW ig_show IG_MATCH IG_MATCH_DEFAULT "
                                           "IG_REACTIVE_SLOT ig_reactive_slot");
        if (!is_transient && has_short_names) {
            is_transient = tok_in_list(t, "SHOW MATCH MATCH_DEFAULT REACTIVE_SLOT");
        }
        if (!is_transient) continue;
        size_t cp = find_matching_paren(lr, i + 1u);
        if (cp >= lr->count || range_has_ok(lr, t->line, lr->items[cp].line)) continue;

        /* Inspect identifier arguments that resolve to local mount functions */
        for (size_t j = i + 2u; j < cp; j++) {
            const token_t *arg = &lr->items[j];
            if (arg->kind != TOK_IDENT) continue;
            int cb_idx = antislop_find_fn(lr, fns, fn_cnt, arg);
            if (cb_idx < 0 || offroad_fn_header_ok(lr, &fns[cb_idx])) continue;
            bool visited[OFFROAD_MAX_FNS];
            memset(visited, 0, sizeof(visited));
            const token_t *call_tok = NULL;
            if (state_fn_calls_bare_img_async(lr, fns, fn_cnt, (size_t)cb_idx, 0, visited, &call_tok)) {
                char msg[224];
                snprintf(msg, sizeof(msg),
                         "Transient mount '%.*s' calls ig_image_load_url_async() without explicit owner_scope",
                         (int)(arg->len < 48u ? arg->len : 48u), arg->start);
                add_finding(path, call_tok ? call_tok->line : t->line,
                            "ASYNC_LOAD_IN_TRANSIENT_SCOPE", msg, k_fix);
                break;
            }
        }
    }
}

/* 3. CUSTOM_VEC_FOR_BUILTIN_ICON */
static void state_scan_custom_vec_builtin_icon(const char *path, const lex_result_t *lr) {
    static const char k_fix[] =
        "Igni ships 70 built-in paired icons (IG_ICON_HEART/HEART_FILL, IG_ICON_PIN/PIN_FILL, "
        "IG_ICON_THUMB_UP/UP_FILL, IG_ICON_THUMB_DOWN/DOWN_FILL, IG_ICON_STAR/STAR_FILL). "
        "Bind .icon_sig = MEMO_SELECT_I32(ctx, flag, IG_ICON_*_FILL, IG_ICON_*) instead of custom "
        "vector painters. Run `igni doc show ig_icon_t`.";

    for (size_t i = 0u; i + 3u < lr->count; i++) {
        if (!tok_eq(&lr->items[i], ".")) continue;
        if (!tok_eq(&lr->items[i + 1u], "on_paint_vec")) continue;
        if (!tok_eq(&lr->items[i + 2u], "=")) continue;
        const token_t *fn_tok = &lr->items[i + 3u];
        if (fn_tok->kind != TOK_IDENT || tok_eq(fn_tok, "NULL")) continue;
        if (line_is_ok(lr, fn_tok->line)) continue;

        if (state_lint_ci_contains(fn_tok->start, fn_tok->len, "heart") ||
            state_lint_ci_contains(fn_tok->start, fn_tok->len, "thumb") ||
            state_lint_ci_contains(fn_tok->start, fn_tok->len, "star")  ||
            state_lint_ci_contains(fn_tok->start, fn_tok->len, "pin")) {
            char msg[224];
            snprintf(msg, sizeof(msg),
                     ".on_paint_vec = '%.*s' hand-draws a standard feedback icon already built into Igni",
                     (int)(fn_tok->len < 48u ? fn_tok->len : 48u), fn_tok->start);
            add_finding(path, fn_tok->line, "CUSTOM_VEC_FOR_BUILTIN_ICON", msg, k_fix);
        }
    }
}

static void check_state_hygiene_rules(const char *path, const lex_result_t *lr,
                                      const offroad_fn_t *fns, size_t fn_cnt,
                                      bool has_short_names) {
    state_scan_sync_monolith(path, lr, fns, fn_cnt);
    state_scan_transient_async_img(path, lr, fns, fn_cnt, has_short_names);
    state_scan_custom_vec_builtin_icon(path, lr);
}

#endif /* IGNI_LINT_STATE_H */
