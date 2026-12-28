/*
 * tools/igni_build_diag.h — Structured Compiler/Linker Diagnostic Parser & Igni-Aware Hints
 *
 * Collapses verbose GCC/Clang macro-expansion cascades (e.g., <igni/short.h> / ig_builder.h)
 * into compact, deduplicated TOON/JSON diagnostics with actionable Igni hints.
 */
#ifndef IGNI_BUILD_DIAG_H
#define IGNI_BUILD_DIAG_H

static bool bld_diag_is_macro_noise(const char *file, const char *sev, const char *msg) {
    if (strcmp(sev, "note") == 0) return true;
    if (strstr(file, "/igni/short.h") != NULL || strstr(file, "/igni/core/ig_builder.h") != NULL) {
        if (strstr(msg, "expected statement before") != NULL ||
            strstr(msg, "expected expression before ','") != NULL) {
            return true;
        }
    }
    return false;
}

static bool bld_diag_extract_ident(const char *msg, const char *prefix, char *out, size_t cap) {
    const char *p = strstr(msg, prefix);
    if (!p) return false;
    size_t n = 0u;
    while (p[n] && (isalnum((unsigned char)p[n]) || p[n] == '_') && n + 1u < cap) {
        out[n] = p[n];
        n++;
    }
    out[n] = '\0';
    return n > strlen(prefix);
}

static void bld_diag_make_hint(const char *msg, char *hint, size_t cap) {
    static const struct { const char *a, *b, *h; } k_h[] = {
        { "IG_ROLE_",     "undeclared", "Use IG_A11Y_ROLE_* (`igni doc ig_a11y_role_t`)" },
        { "IG_J_",        "undeclared", "Use IG_JSON_* (`igni doc ig_jtype_t`)" },
        { "IG_TOK_",      "undeclared", "Use IG_TOK_*_FG (`igni doc ig_color_tok_t`)" },
        { "expected expression", "for", "Scoped container: use `BOX(...) { ... }` + `ig_builder_parent(ctx)`" },
        { "comma expression", NULL,     "Scoped container needs `{}` body instead of `;`" },
        { "min_w",        "ig_col_t",   "Use `BOX(.dir = IG_DIR_COL, .min_w = ...)`" },
        { "min_w",        "ig_row_t",   "Use `BOX(.dir = IG_DIR_ROW, .min_w = ...)`" },
        { "font_size_base", NULL,       "Use `tok->rem_px` (`igni doc ig_tokens_t`)" },
        { "undefined ",   NULL,         "Pass `-I <dir>` or `-l<lib>` to `igni build`" },
    };
    hint[0] = '\0';
    for (size_t i = 0u; i < sizeof(k_h) / sizeof(k_h[0]); i++) {
        if (strstr(msg, k_h[i].a) && (!k_h[i].b || strstr(msg, k_h[i].b))) {
            snprintf(hint, cap, "%s", k_h[i].h);
            return;
        }
    }
    char sym[80];
    if (bld_diag_extract_ident(msg, "ig_", sym, sizeof(sym)) ||
        bld_diag_extract_ident(msg, "IG_", sym, sizeof(sym))) {
        snprintf(hint, cap, "Run `igni doc %s`", sym);
    }
}

static void bld_diag_clean_line(const char *src, size_t len, char *out, size_t cap) {
    size_t j = 0u;
    for (size_t i = 0u; i < len && j + 1u < cap; i++) {
        if ((unsigned char)src[i] == 0x1bu && i + 1u < len && src[i + 1u] == '[') {
            i += 2u;
            while (i < len && !isalpha((unsigned char)src[i])) i++;
            continue;
        }
        if (src[i] == '\r') continue;
        out[j++] = src[i];
    }
    while (j > 0u && (out[j - 1u] == ' ' || out[j - 1u] == '\t')) j--;
    out[j] = '\0';
}

static void bld_diag_push(bld_result_t *res, const char *file, uint32_t line, uint32_t col,
                          const char *sev, const char *msg) {
    if (!res || res->diag_count >= BLD_MAX_DIAGS) return;
    for (uint32_t i = 0u; i < res->diag_count; i++) {
        if (res->diags[i].line == line && res->diags[i].col == col &&
            strcmp(res->diags[i].file, file) == 0 &&
            strcmp(res->diags[i].message, msg) == 0) {
            return;
        }
    }
    bld_diag_t *d = &res->diags[res->diag_count++];
    memset(d, 0, sizeof(*d));
    snprintf(d->file, sizeof(d->file), "%s", file);
    d->line = line;
    d->col  = col;
    snprintf(d->severity, sizeof(d->severity), "%s", sev);
    snprintf(d->message, sizeof(d->message), "%s", msg);
    bld_diag_make_hint(msg, d->hint, sizeof(d->hint));
}

static void bld_parse_compiler_diags(const char *raw, bld_result_t *res) {
    if (!raw || !raw[0] || !res) return;
    res->diag_count = 0u;
    const char *p = raw;
    char line_buf[1024];
    while (*p && res->diag_count < BLD_MAX_DIAGS) {
        const char *nl = strchr(p, '\n');
        size_t ll = nl ? (size_t)(nl - p) : strlen(p);
        bld_diag_clean_line(p, ll, line_buf, sizeof(line_buf));
        p = nl ? (nl + 1) : (p + ll);
        if (!line_buf[0]) continue;

        /* Match linker undefined symbol lines */
        if (strstr(line_buf, "undefined reference to") != NULL ||
            strstr(line_buf, "undefined symbol:") != NULL) {
            bld_diag_push(res, "linker", 0u, 0u, "error", line_buf);
            continue;
        }

        /* Match GCC/Clang `file:line:col: severity: message` */
        const char *sev_p = strstr(line_buf, ": error: ");
        const char *sev_nm = "error";
        size_t sev_len = 9u;
        if (!sev_p) { sev_p = strstr(line_buf, ": fatal error: "); sev_nm = "error"; sev_len = 15u; }
        if (!sev_p) { sev_p = strstr(line_buf, ": warning: ");     sev_nm = "warning"; sev_len = 11u; }
        if (!sev_p) continue;

        const char *msg = sev_p + sev_len;
        /* Walk backwards from sev_p to parse [:col] and :line */
        const char *c2 = sev_p;
        while (c2 > line_buf && isdigit((unsigned char)c2[-1])) c2--;
        if (c2 == sev_p || c2 <= line_buf || c2[-1] != ':') continue;
        uint32_t num2 = (uint32_t)strtoul(c2, NULL, 10);
        const char *end1 = c2 - 1;
        const char *c1 = end1;
        while (c1 > line_buf && isdigit((unsigned char)c1[-1])) c1--;

        char fpath[256];
        uint32_t lnum = num2, cnum = 0u;
        if (c1 < end1 && c1 > line_buf && c1[-1] == ':') {
            lnum = (uint32_t)strtoul(c1, NULL, 10);
            cnum = num2;
            size_t fl = (size_t)((c1 - 1) - line_buf);
            if (fl >= sizeof(fpath)) fl = sizeof(fpath) - 1u;
            memcpy(fpath, line_buf, fl);
            fpath[fl] = '\0';
        } else {
            size_t fl = (size_t)(end1 - line_buf);
            if (fl >= sizeof(fpath)) fl = sizeof(fpath) - 1u;
            memcpy(fpath, line_buf, fl);
            fpath[fl] = '\0';
        }

        if (bld_diag_is_macro_noise(fpath, sev_nm, msg)) continue;
        bld_diag_push(res, fpath, lnum, cnum, sev_nm, msg);
    }
}

#endif /* IGNI_BUILD_DIAG_H */
