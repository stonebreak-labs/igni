#ifndef IGNI_FLAGSHIP_SITE_STUDIO_DIAG_H
#define IGNI_FLAGSHIP_SITE_STUDIO_DIAG_H

/* ==================== Studio C11 Compiler Diagnostics & Source Context ==================== */

static bool studio_mem_has(const char *hay, size_t hlen, const char *needle) {
    size_t nlen = strlen(needle);
    for (size_t i = 0u; i + nlen <= hlen; i++) {
        if (memcmp(hay + i, needle, nlen) == 0) return true;
    }
    return false;
}

static bool studio_diag_is_ident_ch(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

static bool studio_diag_has_word(const char *hay, size_t hlen, const char *word) {
    size_t wlen = strlen(word);
    for (size_t i = 0u; i + wlen <= hlen; i++) {
        if (memcmp(hay + i, word, wlen) == 0) {
            bool left_ok  = (i == 0u || !studio_diag_is_ident_ch(hay[i - 1u]));
            bool right_ok = (i + wlen == hlen || !studio_diag_is_ident_ch(hay[i + wlen]));
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

static void studio_diag_push(char *out, size_t cap, size_t *pos, const char *s, size_t len) {
    while (len > 0u && (s[len - 1u] == '\r' || s[len - 1u] == ' ' || s[len - 1u] == '\t')) len--;
    if (len > 0u && s[0] == '/') {
        const char *col = (const char *)memchr(s, ':', len);
        if (col) {
            const char *sl = col;
            while (sl > s && sl[-1] != '/') sl--;
            if (sl > s && sl < col) { len -= (size_t)(sl - s); s = sl; }
        }
    }
    if (len == 0u || *pos + 2u >= cap) return;
    if (*pos > 0u) out[(*pos)++] = '\n';
    size_t avail = cap - 1u - *pos;
    if (len > avail) len = avail;
    memcpy(out + *pos, s, len);
    *pos += len;
    out[*pos] = '\0';
}

/* Matches xcc / cc.wasm error lines like "studio.c(43): ..." (excluding warnings). */
static bool studio_diag_is_xcc_err(const char *s, size_t len) {
    if (studio_mem_has(s, len, "warning:")) return false;
    for (size_t i = 0u; i + 11u <= len; i++) {
        if (memcmp(s + i, "studio.c(", 9u) != 0) continue;
        size_t j = i + 9u;
        if (j >= len || s[j] < '0' || s[j] > '9') continue;
        while (j < len && s[j] >= '0' && s[j] <= '9') j++;
        if (j < len && s[j] == ',') {
            j++;
            while (j < len && s[j] >= '0' && s[j] <= '9') j++;
        }
        if (j + 1u < len && s[j] == ')' && s[j + 1u] == ':') return true;
    }
    return false;
}

static void studio_compact_compile_errors(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!diag || !diag[0]) { snprintf(out, cap, "C11 compilation failed"); return; }

    size_t pos = 0u, fn_len = 0u;
    const char *fn_line = NULL;
    bool fn_emitted = false, want_src = false, any_err = false;
    size_t dlen = strlen(diag);
    bool is_member_err = studio_mem_has(diag, dlen, "not member") ||
                         studio_mem_has(diag, dlen, "no member") ||
                         studio_mem_has(diag, dlen, "field designator");
    if (studio_mem_has(diag, dlen, "_Generic") ||
        (studio_mem_has(diag, dlen, "ig_sig_t") && is_member_err)) {
        static const char k_ghint[] =
            "Hint: use plain ig_sig_t with ig_sig_f32/i32/bool/str and ig_sig_get_*/ig_sig_set_*; pass s->x directly to widgets (no .sig).";
        studio_diag_push(out, cap, &pos, k_ghint, sizeof(k_ghint) - 1u);
    }
    if (is_member_err && studio_diag_has_word(diag, dlen, "on_click")) {
        static const char k_oc_hint[] =
            "Hint: only BUTTON has .on_click; SLIDER/TOGGLE/CHECKBOX/SEGMENTED update their ig_sig_t automatically.";
        studio_diag_push(out, cap, &pos, k_oc_hint, sizeof(k_oc_hint) - 1u);
    }
    if (is_member_err &&
        (studio_diag_has_word(diag, dlen, "min") || studio_diag_has_word(diag, dlen, "max"))) {
        static const char k_mm_hint[] =
            "Hint: SLIDER uses .min_val/.max_val; PROGRESS_BAR takes [0..1] .value with no .max.";
        studio_diag_push(out, cap, &pos, k_mm_hint, sizeof(k_mm_hint) - 1u);
    }
    for (const char *p = diag; *p && pos + 20u < cap; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (studio_mem_has(p, len, "In function ")) {
            fn_line = p; fn_len = len; fn_emitted = false; want_src = false;
        } else if (studio_mem_has(p, len, "error:") || studio_diag_is_xcc_err(p, len)) {
            if (fn_line && !fn_emitted && fn_len <= 96u) {
                studio_diag_push(out, cap, &pos, fn_line, fn_len);
                fn_emitted = true;
            }
            studio_diag_push(out, cap, &pos, p, len);
            any_err = true;
            want_src = true;
        } else if (studio_mem_has(p, len, "in expansion of macro") &&
                   !studio_mem_has(p, len, "include/igni/")) {
            studio_diag_push(out, cap, &pos, p, len);
            want_src = true;
        } else if (want_src) {
            const char *bar = (len <= 96u) ? (const char *)memchr(p, '|', len) : NULL;
            if (bar && !studio_mem_has(p, len, "note:") && !studio_mem_has(p, len, "#define")) {
                bool has_alnum = false;
                for (const char *q = bar + 1; q < p + len; q++) {
                    if ((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')) { has_alnum = true; break; }
                }
                if (has_alnum) studio_diag_push(out, cap, &pos, p, len);
            }
            want_src = false;
        }
        p = nl ? (nl + 1) : (p + len);
    }
    if (!any_err) {
        for (const char *p = diag; *p && pos + 16u < cap; ) {
            const char *nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            if (!studio_mem_has(p, len, "In file included from ") &&
                !studio_mem_has(p, len, "                 from ")) {
                studio_diag_push(out, cap, &pos, p, len);
            }
            p = nl ? (nl + 1) : (p + len);
        }
    }
    if (pos == 0u) snprintf(out, cap, "C11 compilation failed");
}

#if STUDIO_HAS_LOCAL_AI
/* Parse studio.c line number from xcc ("studio.c(43):") or gcc/clang ("studio.c:43:"). */
static uint32_t studio_diag_parse_line_span(const char *s, size_t len) {
    for (size_t i = 0u; i + 10u <= len; i++) {
        if (memcmp(s + i, "studio.c", 8u) != 0) continue;
        char sep = s[i + 8u];
        if (sep != '(' && sep != ':') continue;
        size_t j = i + 9u;
        if (j >= len || s[j] < '0' || s[j] > '9') continue;
        uint32_t val = 0u;
        while (j < len && s[j] >= '0' && s[j] <= '9') {
            if (val < 100000u) val = val * 10u + (uint32_t)(s[j] - '0');
            j++;
        }
        bool ok_end = (sep == '(')
                    ? (j < len && (s[j] == ')' || s[j] == ','))
                    : (j == len || s[j] == ':' || s[j] == ' ' || s[j] == '\r');
        if (ok_end && val > 0u) return val;
    }
    return 0u;
}

static uint32_t studio_diag_first_line_no(const char *diag) {
    if (!diag || !diag[0]) return 0u;
    for (int pass = 0; pass < 2; pass++) {
        for (const char *p = diag; *p; ) {
            const char *nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            bool is_err = (pass == 1) ||
                          studio_mem_has(p, len, "error:") ||
                          studio_diag_is_xcc_err(p, len);
            if (is_err) {
                uint32_t ln = studio_diag_parse_line_span(p, len);
                if (ln > 0u) return ln;
            }
            p = nl ? (nl + 1) : (p + len);
        }
    }
    return 0u;
}

static void studio_append_source_context(const char *src, uint32_t err_line,
                                         char *out, size_t cap) {
    if (!src || !src[0] || err_line == 0u || !out || cap == 0u) return;
    size_t pos = strlen(out);
    if (pos + 24u >= cap) return;

    uint32_t lo = (err_line > 3u) ? (err_line - 3u) : 1u;
    uint32_t hi = err_line + 3u;
    uint32_t line_no = 1u;
    bool header_emitted = false;

    for (const char *p = src; *p && line_no <= hi && pos + 16u < cap; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        while (len > 0u && p[len - 1u] == '\r') len--;
        if (line_no >= lo && line_no <= hi) {
            if (!header_emitted) {
                char hdr[40];
                int hn = snprintf(hdr, sizeof(hdr), "Source (line %u):", (unsigned)err_line);
                if (hn > 0) studio_diag_push(out, cap, &pos, hdr, (size_t)hn);
                header_emitted = true;
            }
            char lbuf[256];
            const char *mark = (line_no == err_line) ? "> " : "  ";
            size_t max_txt = 220u;
            bool trunc = (len > max_txt);
            size_t copy_len = trunc ? max_txt : len;
            int ln = snprintf(lbuf, sizeof(lbuf), "%s%u: %.*s%s",
                              mark, (unsigned)line_no, (int)copy_len, p, trunc ? "..." : "");
            if (ln > 0) {
                size_t lsz = (size_t)ln;
                if (lsz >= sizeof(lbuf)) lsz = sizeof(lbuf) - 1u;
                studio_diag_push(out, cap, &pos, lbuf, lsz);
            }
        }
        if (!nl) break;
        p = nl + 1;
        line_no++;
    }
}

static void studio_format_compile_error(const char *diag, const char *src,
                                        char *out, size_t cap) {
    if (!out || cap == 0u) return;
    uint32_t err_line = studio_diag_first_line_no(diag);
    bool has_ctx = (err_line > 0u && src && src[0]);
    size_t diag_cap = (has_ctx && cap > 800u) ? (cap - 680u)
                    : ((has_ctx && cap > 520u) ? (cap - 400u) : cap);
    studio_compact_compile_errors(diag, out, diag_cap);
    if (has_ctx) {
        studio_append_source_context(src, err_line, out, cap);
    }
}

/* ==================== 3-Tier Pure-C11 Patch Matcher ==================== */

typedef enum {
    STUDIO_PATCH_OK        = 0,
    STUDIO_PATCH_NOOP      = 1,
    STUDIO_PATCH_MISS      = 2,
    STUDIO_PATCH_AMBIGUOUS = 3
} studio_patch_status_t;

typedef struct {
    size_t off;
    size_t len;
    size_t full_len;
    size_t trim_off;
    size_t trim_len;
} studio_line_span_t;

static uint32_t studio_count_lines(const char *s) {
    if (!s || !s[0]) return 0u;
    uint32_t n = 1u;
    for (const char *p = s; *p; p++) {
        if (*p == '\n' && p[1] != '\0') n++;
    }
    return n;
}

/* Matches optional ws + optional '>' + optional ws + 1..4 digits + (':' or optional ws + '|') + optional single space. */
static size_t studio_line_prefix_len(const char *s, size_t len) {
    size_t i = 0u;
    while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i < len && s[i] == '>') {
        i++;
        while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
    }
    size_t dstart = i;
    while (i < len && s[i] >= '0' && s[i] <= '9') i++;
    size_t digits = i - dstart;
    if (digits < 1u || digits > 4u || i >= len) return 0u;
    if (s[i] == ':') {
        i++;
    } else {
        while (i < len && (s[i] == ' ' || s[i] == '\t')) i++;
        if (i >= len || s[i] != '|') return 0u;
        i++;
    }
    if (i < len && s[i] == ' ') i++;
    return i;
}

/* Normalize CRLF -> LF and strip copied line-number prefixes when every non-empty line has one. */
static void studio_strip_line_prefixes(ig_str_buf_t *buf) {
    if (!buf || buf->len == 0u) return;
    ig_str_buf_t norm;
    ig_str_buf_init(&norm, ig_alloc_default());
    const char *raw = ig_str_buf_cstr(buf);
    for (size_t i = 0u; i < buf->len; i++) {
        if (raw[i] == '\r' && i + 1u < buf->len && raw[i + 1u] == '\n') continue;
        ig_str_buf_append(&norm, raw + i, 1u);
    }

    const char *ns = ig_str_buf_cstr(&norm);
    size_t nlen = norm.len;
    size_t non_empty = 0u;
    bool all_prefixed = true;
    for (size_t off = 0u; off < nlen; ) {
        const char *nl = (const char *)memchr(ns + off, '\n', nlen - off);
        size_t llen = nl ? (size_t)(nl - (ns + off)) : (nlen - off);
        bool ws_only = true;
        for (size_t k = 0u; k < llen; k++) {
            if (ns[off + k] != ' ' && ns[off + k] != '\t') { ws_only = false; break; }
        }
        if (!ws_only) {
            non_empty++;
            if (studio_line_prefix_len(ns + off, llen) == 0u) {
                all_prefixed = false;
                break;
            }
        }
        off += llen + (nl ? 1u : 0u);
    }

    ig_str_buf_clear(buf);
    if (non_empty > 0u && all_prefixed) {
        for (size_t off = 0u; off < nlen; ) {
            const char *nl = (const char *)memchr(ns + off, '\n', nlen - off);
            size_t llen = nl ? (size_t)(nl - (ns + off)) : (nlen - off);
            size_t pfx = studio_line_prefix_len(ns + off, llen);
            if (pfx <= llen) {
                ig_str_buf_append(buf, ns + off + pfx, llen - pfx);
            }
            if (nl) ig_str_buf_append(buf, "\n", 1u);
            off += llen + (nl ? 1u : 0u);
        }
    } else {
        ig_str_buf_append(buf, ns, nlen);
    }
    ig_str_buf_free(&norm);
}

static bool studio_split_lines(const char *s, size_t len,
                               studio_line_span_t **out_lines, size_t *out_count) {
    *out_lines = NULL;
    *out_count = 0u;
    if (!s || len == 0u) return true;
    size_t cap = 1u;
    for (size_t i = 0u; i < len; i++) {
        if (s[i] == '\n') cap++;
    }
    ig_alloc_t a = ig_alloc_default();
    studio_line_span_t *lines = (studio_line_span_t *)ig_mem_realloc(&a, NULL, cap * sizeof(*lines));
    if (!lines) return false;
    size_t n = 0u;
    for (size_t off = 0u; off < len; ) {
        const char *nl = (const char *)memchr(s + off, '\n', len - off);
        size_t raw_len = nl ? (size_t)(nl - (s + off)) : (len - off);
        size_t full_len = raw_len + (nl ? 1u : 0u);
        size_t clen = raw_len;
        if (clen > 0u && s[off + clen - 1u] == '\r') clen--;
        size_t ts = off;
        size_t te = off + clen;
        while (ts < te && (s[ts] == ' ' || s[ts] == '\t')) ts++;
        while (te > ts && (s[te - 1u] == ' ' || s[te - 1u] == '\t')) te--;
        lines[n].off      = off;
        lines[n].len      = clen;
        lines[n].full_len = full_len;
        lines[n].trim_off = ts;
        lines[n].trim_len = te - ts;
        n++;
        off += full_len;
    }
    *out_lines = lines;
    *out_count = n;
    return true;
}

static void studio_reindent_block(const char *cur, const studio_line_span_t *matched,
                                  size_t match_n, const char *repl, size_t repl_len,
                                  ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    if (!repl || repl_len == 0u) return;

    size_t cur_ind_off = 0u, cur_ind_len = 0u;
    bool have_cur = false;
    for (size_t i = 0u; i < match_n; i++) {
        if (matched[i].trim_len == 0u) continue;
        size_t ind = matched[i].trim_off - matched[i].off;
        if (!have_cur || ind < cur_ind_len) {
            cur_ind_off = matched[i].off;
            cur_ind_len = ind;
            have_cur = true;
        }
    }

    studio_line_span_t *rlines = NULL;
    size_t rcount = 0u;
    if (!studio_split_lines(repl, repl_len, &rlines, &rcount) || rcount == 0u) {
        ig_str_buf_append(out, repl, repl_len);
        return;
    }

    size_t min_rind = 0u;
    bool have_r = false;
    for (size_t i = 0u; i < rcount; i++) {
        if (rlines[i].trim_len == 0u) continue;
        size_t ind = rlines[i].trim_off - rlines[i].off;
        if (!have_r || ind < min_rind) {
            min_rind = ind;
            have_r = true;
        }
    }

    for (size_t i = 0u; i < rcount; i++) {
        if (i > 0u) ig_str_buf_append(out, "\n", 1u);
        if (rlines[i].trim_len == 0u) continue;
        if (have_cur && cur_ind_len > 0u) {
            ig_str_buf_append(out, cur + cur_ind_off, cur_ind_len);
        }
        size_t extra_off = rlines[i].off + (have_r ? min_rind : 0u);
        size_t line_end  = rlines[i].off + rlines[i].len;
        if (extra_off < line_end) {
            ig_str_buf_append(out, repl + extra_off, line_end - extra_off);
        }
    }
    ig_alloc_t a = ig_alloc_default();
    ig_mem_free(&a, rlines);
}

static const char *studio_exact_find(const char *cur, const char *from, const char *srch) {
    bool srch_ws = (srch[0] == ' ' || srch[0] == '\t');
    const char *p = from;
    while ((p = strstr(p, srch)) != NULL) {
        if (srch_ws && p > cur && (p[-1] == ' ' || p[-1] == '\t')) {
            const char *q = p;
            while (q > cur && (q[-1] == ' ' || q[-1] == '\t')) q--;
            if (q == cur || q[-1] == '\n') {
                p++;
                continue;
            }
        }
        return p;
    }
    return NULL;
}

static studio_patch_status_t studio_apply_patch(const char *cur,
                                                const char *raw_search,
                                                const char *raw_replace,
                                                ig_str_buf_t *out_patched,
                                                uint32_t *out_matches) {
    if (out_matches) *out_matches = 0u;
    if (out_patched) ig_str_buf_clear(out_patched);
    if (!cur) cur = "";
    if (!raw_search || !raw_replace) return STUDIO_PATCH_MISS;

    ig_str_buf_t sb, rb;
    ig_str_buf_init(&sb, ig_alloc_default());
    ig_str_buf_init(&rb, ig_alloc_default());
    ig_str_buf_set_cstr(&sb, raw_search);
    ig_str_buf_set_cstr(&rb, raw_replace);
    studio_strip_line_prefixes(&sb);
    studio_strip_line_prefixes(&rb);

    const char *srch = ig_str_buf_cstr(&sb);
    const char *repl = ig_str_buf_cstr(&rb);
    studio_patch_status_t status = STUDIO_PATCH_MISS;

    if (sb.len == 0u) {
        status = STUDIO_PATCH_MISS;
    } else if (sb.len == rb.len && memcmp(srch, repl, sb.len) == 0) {
        status = STUDIO_PATCH_NOOP;
    } else {
        /* Tier 1: Exact substring match (ignoring false mid-indent hits). */
        const char *hit = studio_exact_find(cur, cur, srch);
        if (hit) {
            const char *dup = studio_exact_find(cur, hit + 1, srch);
            if (dup) {
                uint32_t cnt = 1u;
                const char *scan = dup;
                while (scan) {
                    cnt++;
                    scan = studio_exact_find(cur, scan + 1, srch);
                }
                if (out_matches) *out_matches = cnt;
                status = STUDIO_PATCH_AMBIGUOUS;
            } else {
                if (out_patched) {
                    ig_str_buf_append(out_patched, cur, (size_t)(hit - cur));
                    ig_str_buf_append(out_patched, repl, rb.len);
                    ig_str_buf_append_cstr(out_patched, hit + sb.len);
                }
                if (out_matches) *out_matches = 1u;
                status = STUDIO_PATCH_OK;
            }
        } else {
            /* Tier 2: Whitespace-trimmed line-block match with indentation preservation. */
            studio_line_span_t *slines = NULL, *clines = NULL;
            size_t sn = 0u, cn = 0u;
            size_t cur_len = strlen(cur);
            bool ok_split = studio_split_lines(srch, sb.len, &slines, &sn) &&
                            studio_split_lines(cur, cur_len, &clines, &cn);
            bool has_nonempty = false;
            for (size_t k = 0u; ok_split && k < sn; k++) {
                if (slines[k].trim_len > 0u) { has_nonempty = true; break; }
            }
            if (ok_split && has_nonempty && sn > 0u && sn <= cn) {
                size_t match_cnt = 0u, first_idx = 0u;
                for (size_t i = 0u; i + sn <= cn; i++) {
                    bool eq = true;
                    for (size_t k = 0u; k < sn; k++) {
                        if (clines[i + k].trim_len != slines[k].trim_len ||
                            (slines[k].trim_len > 0u &&
                             memcmp(cur + clines[i + k].trim_off,
                                    srch + slines[k].trim_off,
                                    slines[k].trim_len) != 0)) {
                            eq = false;
                            break;
                        }
                    }
                    if (eq) {
                        if (match_cnt == 0u) first_idx = i;
                        match_cnt++;
                    }
                }
                if (match_cnt > 1u) {
                    if (out_matches) *out_matches = (uint32_t)match_cnt;
                    status = STUDIO_PATCH_AMBIGUOUS;
                } else if (match_cnt == 1u) {
                    size_t m_start = clines[first_idx].off;
                    const studio_line_span_t *mlast = &clines[first_idx + sn - 1u];
                    size_t m_end = (rb.len == 0u)
                                 ? (mlast->off + mlast->full_len)
                                 : (mlast->off + mlast->len);
                    ig_str_buf_t reind;
                    ig_str_buf_init(&reind, ig_alloc_default());
                    studio_reindent_block(cur, &clines[first_idx], sn, repl, rb.len, &reind);
                    size_t m_len = m_end - m_start;
                    if (reind.len == m_len &&
                        (m_len == 0u || memcmp(ig_str_buf_cstr(&reind), cur + m_start, m_len) == 0)) {
                        status = STUDIO_PATCH_NOOP;
                    } else {
                        if (out_patched) {
                            ig_str_buf_append(out_patched, cur, m_start);
                            ig_str_buf_append(out_patched, ig_str_buf_cstr(&reind), reind.len);
                            ig_str_buf_append(out_patched, cur + m_end, cur_len - m_end);
                        }
                        if (out_matches) *out_matches = 1u;
                        status = STUDIO_PATCH_OK;
                    }
                    ig_str_buf_free(&reind);
                }
            }
            ig_alloc_t a = ig_alloc_default();
            ig_mem_free(&a, slines);
            ig_mem_free(&a, clines);
        }
    }

    ig_str_buf_free(&sb);
    ig_str_buf_free(&rb);
    return status;
}
#endif /* STUDIO_HAS_LOCAL_AI */

static void studio_first_diag_line(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    for (const char *p = diag ? diag : ""; *p; ) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (studio_mem_has(p, len, "error:") || studio_diag_is_xcc_err(p, len)) {
            size_t pos = 0u;
            studio_diag_push(out, cap, &pos, p, len);
            if (out[0]) return;
        }
        p = nl ? (nl + 1) : (p + len);
    }
    studio_compact_compile_errors(diag, out, cap);
    char *nl = strchr(out, '\n');
    if (nl) *nl = '\0';
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_DIAG_H */
