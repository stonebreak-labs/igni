#ifndef IGNI_AGENT_PARSE_H
#define IGNI_AGENT_PARSE_H

/* ==================== Pure-C11 String & JSON Utilities ==================== */

static char ag_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static bool ag_ieq_n(const char *a, const char *b, size_t n) {
    for (size_t i = 0u; i < n; i++) {
        if (ag_lower(a[i]) != ag_lower(b[i])) return false;
    }
    return true;
}

static int ag_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static void ag_append_utf8(ig_str_buf_t *out, uint32_t cp) {
    char u[4];
    if (cp <= 0x7Fu) {
        u[0] = (char)cp;
        ig_str_buf_append(out, u, 1u);
    } else if (cp <= 0x7FFu) {
        u[0] = (char)(0xC0u | (cp >> 6));
        u[1] = (char)(0x80u | (cp & 0x3Fu));
        ig_str_buf_append(out, u, 2u);
    } else if (cp <= 0xFFFFu) {
        u[0] = (char)(0xE0u | (cp >> 12));
        u[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        u[2] = (char)(0x80u | (cp & 0x3Fu));
        ig_str_buf_append(out, u, 3u);
    } else if (cp <= 0x10FFFFu) {
        u[0] = (char)(0xF0u | (cp >> 18));
        u[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        u[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        u[3] = (char)(0x80u | (cp & 0x3Fu));
        ig_str_buf_append(out, u, 4u);
    }
}

static size_t ag_skip_ws(const char *s, size_t len, size_t pos) {
    while (pos < len && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n')) {
        pos++;
    }
    return pos;
}

static bool ag_parse_hex4(const char *s, size_t len, size_t pos, uint32_t *out) {
    if (pos + 4u > len) return false;
    uint32_t v = 0u;
    for (size_t i = 0u; i < 4u; i++) {
        int d = ag_hex_val(s[pos + i]);
        if (d < 0) return false;
        v = (v << 4) | (uint32_t)d;
    }
    *out = v;
    return true;
}

static bool ag_parse_json_str(const char *s, size_t len, size_t *pos,
                              ig_str_buf_t *out, bool loose) {
    size_t p = *pos;
    if (p >= len || s[p] != '"') return false;
    p++;
    if (out) ig_str_buf_clear(out);
    while (p < len) {
        unsigned char c = (unsigned char)s[p++];
        if (c == '"') {
            *pos = p;
            return true;
        }
        if (c == '\\') {
            if (p >= len) return false;
            char esc = s[p++];
            char lit = 0;
            switch (esc) {
                case '"':  lit = '"';  break;
                case '\\': lit = '\\'; break;
                case '/':  lit = '/';  break;
                case 'b':  lit = '\b'; break;
                case 'f':  lit = '\f'; break;
                case 'n':  lit = '\n'; break;
                case 'r':  lit = '\r'; break;
                case 't':  lit = '\t'; break;
                case 'u': {
                    uint32_t cp = 0u;
                    if (!ag_parse_hex4(s, len, p, &cp)) return false;
                    p += 4u;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && p + 6u <= len &&
                        s[p] == '\\' && s[p + 1u] == 'u') {
                        uint32_t lo = 0u;
                        if (ag_parse_hex4(s, len, p + 2u, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                            p += 6u;
                        }
                    }
                    if (out) ag_append_utf8(out, cp);
                    continue;
                }
                default:
                    if (!loose) return false;
                    lit = esc;
                    break;
            }
            if (out) ig_str_buf_append(out, &lit, 1u);
            continue;
        }
        if (c < 0x20u && !loose) return false;
        if (out) {
            char ch = (char)c;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    return false;
}

static bool ag_skip_json_val(const char *s, size_t len, size_t *pos, bool loose, uint32_t depth) {
    if (depth > 64u) return false;
    size_t p = ag_skip_ws(s, len, *pos);
    if (p >= len) return false;
    char c = s[p];
    if (c == '"') {
        if (!ag_parse_json_str(s, len, &p, NULL, loose)) return false;
        *pos = p;
        return true;
    }
    if (c == '{') {
        p = ag_skip_ws(s, len, p + 1u);
        if (p < len && s[p] == '}') { *pos = p + 1u; return true; }
        for (;;) {
            if (!ag_parse_json_str(s, len, &p, NULL, loose)) return false;
            p = ag_skip_ws(s, len, p);
            if (p >= len || s[p] != ':') return false;
            p++;
            if (!ag_skip_json_val(s, len, &p, loose, depth + 1u)) return false;
            p = ag_skip_ws(s, len, p);
            if (p >= len) return false;
            if (s[p] == '}') { *pos = p + 1u; return true; }
            if (s[p] != ',') return false;
            p = ag_skip_ws(s, len, p + 1u);
        }
    }
    if (c == '[') {
        p = ag_skip_ws(s, len, p + 1u);
        if (p < len && s[p] == ']') { *pos = p + 1u; return true; }
        for (;;) {
            if (!ag_skip_json_val(s, len, &p, loose, depth + 1u)) return false;
            p = ag_skip_ws(s, len, p);
            if (p >= len) return false;
            if (s[p] == ']') { *pos = p + 1u; return true; }
            if (s[p] != ',') return false;
            p = ag_skip_ws(s, len, p + 1u);
        }
    }
    if (c == 't' && p + 4u <= len && memcmp(s + p, "true", 4u) == 0)  { *pos = p + 4u; return true; }
    if (c == 'f' && p + 5u <= len && memcmp(s + p, "false", 5u) == 0) { *pos = p + 5u; return true; }
    if (c == 'n' && p + 4u <= len && memcmp(s + p, "null", 4u) == 0)  { *pos = p + 4u; return true; }
    if (c == '-' || isdigit((unsigned char)c)) {
        if (s[p] == '-') p++;
        if (p >= len || !isdigit((unsigned char)s[p])) return false;
        while (p < len && isdigit((unsigned char)s[p])) p++;
        if (p < len && s[p] == '.') {
            p++;
            if (p >= len || !isdigit((unsigned char)s[p])) return false;
            while (p < len && isdigit((unsigned char)s[p])) p++;
        }
        if (p < len && (s[p] == 'e' || s[p] == 'E')) {
            p++;
            if (p < len && (s[p] == '+' || s[p] == '-')) p++;
            if (p >= len || !isdigit((unsigned char)s[p])) return false;
            while (p < len && isdigit((unsigned char)s[p])) p++;
        }
        *pos = p;
        return true;
    }
    return false;
}

static bool ag_json_find_key(const char *s, size_t len, const char *key,
                             size_t *out_vs, size_t *out_ve, bool loose, ig_alloc_t alloc) {
    if (!s || !key) return false;
    size_t p = ag_skip_ws(s, len, 0u);
    if (p >= len || s[p] != '{') return false;
    p = ag_skip_ws(s, len, p + 1u);
    if (p < len && s[p] == '}') return false;

    ig_str_buf_t kbuf;
    ig_str_buf_init(&kbuf, alloc);
    bool found = false;
    while (p < len) {
        if (!ag_parse_json_str(s, len, &p, &kbuf, loose)) break;
        p = ag_skip_ws(s, len, p);
        if (p >= len || s[p] != ':') break;
        p = ag_skip_ws(s, len, p + 1u);
        size_t vs = p;
        if (!ag_skip_json_val(s, len, &p, loose, 0u)) break;
        size_t ve = p;
        if (strcmp(ig_str_buf_cstr(&kbuf), key) == 0) {
            *out_vs = vs;
            *out_ve = ve;
            found = true;
            break;
        }
        p = ag_skip_ws(s, len, p);
        if (p >= len || s[p] == '}') break;
        if (s[p] != ',') break;
        p = ag_skip_ws(s, len, p + 1u);
    }
    ig_str_buf_free(&kbuf);
    return found;
}

static bool ag_json_arr_next(const char *s, size_t len, size_t *cursor,
                             size_t *el_s, size_t *el_e, bool loose) {
    size_t p = ag_skip_ws(s, len, *cursor);
    if (p >= len || s[p] == ']') return false;
    size_t vs = p;
    if (!ag_skip_json_val(s, len, &p, loose, 0u)) return false;
    *el_s = vs;
    *el_e = p;
    p = ag_skip_ws(s, len, p);
    if (p < len && s[p] == ',') p++;
    *cursor = p;
    return true;
}

static void ag_normalize_loose_json(const char *src, size_t len, ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    bool in_str = false;
    bool esc = false;
    for (size_t i = 0u; i < len; i++) {
        char c = src[i];
        if (in_str) {
            if (esc) {
                ig_str_buf_append(out, &c, 1u);
                esc = false;
            } else if (c == '\\') {
                ig_str_buf_append(out, &c, 1u);
                esc = true;
            } else if (c == '"') {
                ig_str_buf_append(out, &c, 1u);
                in_str = false;
            } else if (c == '\n') {
                ig_str_buf_append_cstr(out, "\\n");
            } else if (c == '\r') {
                ig_str_buf_append_cstr(out, "\\r");
            } else if (c == '\t') {
                ig_str_buf_append_cstr(out, "\\t");
            } else {
                ig_str_buf_append(out, &c, 1u);
            }
        } else {
            if (c == '"') in_str = true;
            ig_str_buf_append(out, &c, 1u);
        }
    }
}

bool ig_agent_json_append_escaped(ig_str_buf_t *out_buf, const char *str) {
    if (!out_buf) return false;
    if (!ig_str_buf_append(out_buf, "\"", 1u)) return false;
    for (const unsigned char *p = (const unsigned char *)(str ? str : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            ig_str_buf_append(out_buf, esc, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out_buf, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out_buf, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out_buf, "\\t");
        } else if (*p == '\b') {
            ig_str_buf_append_cstr(out_buf, "\\b");
        } else if (*p == '\f') {
            ig_str_buf_append_cstr(out_buf, "\\f");
        } else if (*p < 0x20u) {
            char ubuf[8];
            snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out_buf, ubuf);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out_buf, &ch, 1u);
        }
    }
    return ig_str_buf_append(out_buf, "\"", 1u);
}

bool ig_agent_json_get_str(const char *json, const char *key, ig_str_buf_t *out_buf) {
    if (!json || !key || !out_buf) return false;
    size_t len = strlen(json);
    size_t vs = 0u, ve = 0u;
    ig_alloc_t alloc = out_buf->alloc.realloc_fn ? out_buf->alloc : ig_alloc_default();
    if (!ag_json_find_key(json, len, key, &vs, &ve, true, alloc)) return false;
    size_t p = vs;
    return ag_parse_json_str(json, ve, &p, out_buf, true);
}

static bool ag_parse_i32_slice(const char *s, size_t len, int32_t *out_val) {
    size_t p = ag_skip_ws(s, len, 0u);
    if (p >= len) return false;
    bool neg = false;
    if (s[p] == '-') { neg = true; p++; }
    else if (s[p] == '+') { p++; }
    if (p >= len || !isdigit((unsigned char)s[p])) return false;
    int64_t acc = 0;
    while (p < len && isdigit((unsigned char)s[p])) {
        acc = acc * 10 + (int64_t)(s[p] - '0');
        if (acc > 2147483648LL) acc = 2147483648LL;
        p++;
    }
    int64_t res = neg ? -acc : acc;
    if (res > 2147483647LL) res = 2147483647LL;
    if (res < -2147483647LL - 1LL) res = -2147483647LL - 1LL;
    *out_val = (int32_t)res;
    return true;
}

bool ig_agent_json_get_i32(const char *json, const char *key, int32_t *out_val) {
    if (!json || !key || !out_val) return false;
    size_t len = strlen(json);
    size_t vs = 0u, ve = 0u;
    if (!ag_json_find_key(json, len, key, &vs, &ve, true, ig_alloc_default())) return false;
    if (vs < ve && json[vs] == '"') {
        ig_str_buf_t tmp;
        ig_str_buf_init(&tmp, ig_alloc_default());
        size_t p = vs;
        bool ok = ag_parse_json_str(json, ve, &p, &tmp, true) &&
                  ag_parse_i32_slice(ig_str_buf_cstr(&tmp), tmp.len, out_val);
        ig_str_buf_free(&tmp);
        return ok;
    }
    return ag_parse_i32_slice(json + vs, ve - vs, out_val);
}

/* ==================== Control Tag Matching & Stripping ==================== */

typedef struct {
    const char *open;
    const char *close1;
    const char *close2;
    bool        is_think;
} ag_ctrl_tag_t;

static const ag_ctrl_tag_t k_ag_ctrl_tags[4] = {
    { "<tool_response>",   "</tool_response>",   NULL,                 false },
    { "<|tool_response|>", "<|/tool_response|>", "</|tool_response|>", false },
    { "<think>",           "</think>",           NULL,                 true  },
    { "<|thought|>",       "<|/thought|>",       "</|thought|>",       true  },
};

static uint8_t ag_match_ctrl_open(const char *s, size_t len, size_t *out_olen) {
    if (!s || len == 0u || s[0] != '<') return 0u;
    for (uint8_t i = 0u; i < 4u; i++) {
        size_t ol = strlen(k_ag_ctrl_tags[i].open);
        if (len >= ol && ag_ieq_n(s, k_ag_ctrl_tags[i].open, ol)) {
            if (out_olen) *out_olen = ol;
            return (uint8_t)(i + 1u);
        }
    }
    return 0u;
}

static bool ag_find_ctrl_close(const char *s, size_t len, size_t start,
                               uint8_t tag_kind, size_t *out_close_end) {
    if (!s || tag_kind == 0u || tag_kind > 4u || start >= len) return false;
    const ag_ctrl_tag_t *t = &k_ag_ctrl_tags[tag_kind - 1u];
    const char *cs[2] = { t->close1, t->close2 };
    for (size_t j = start; j < len; j++) {
        if (s[j] != '<') continue;
        for (uint8_t k = 0u; k < 2u; k++) {
            if (!cs[k]) continue;
            size_t cl = strlen(cs[k]);
            if (j + cl <= len && ag_ieq_n(s + j, cs[k], cl)) {
                if (out_close_end) *out_close_end = j + cl;
                return true;
            }
        }
    }
    return false;
}

static bool ag_match_ctrl_close_at(const char *s, size_t len, size_t pos, size_t *out_clen) {
    for (uint8_t ti = 0u; ti < 4u; ti++) {
        const char *cs[2] = { k_ag_ctrl_tags[ti].close1, k_ag_ctrl_tags[ti].close2 };
        for (uint8_t k = 0u; k < 2u; k++) {
            if (!cs[k]) continue;
            size_t cl = strlen(cs[k]);
            if (pos + cl <= len && ag_ieq_n(s + pos, cs[k], cl)) {
                if (out_clen) *out_clen = cl;
                return true;
            }
        }
    }
    return false;
}

static void ag_strip_control_tags(const char *src, size_t len, ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    if (!src || len == 0u) return;
    size_t i = 0u;
    uint32_t nl_run = 0u;
    while (i < len) {
        if (src[i] == '<') {
            size_t olen = 0u, clen = 0u;
            uint8_t kind = ag_match_ctrl_open(src + i, len - i, &olen);
            if (kind != 0u) {
                size_t close_end = len;
                i = ag_find_ctrl_close(src, len, i + olen, kind, &close_end) ? close_end : len;
                continue;
            }
            if (ag_match_ctrl_close_at(src, len, i, &clen)) { i += clen; continue; }
        }
        char ch = src[i++];
        if (ch == '\n') {
            if (++nl_run <= 2u) ig_str_buf_append(out, &ch, 1u);
        } else {
            nl_run = 0u;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    if (out->data && out->len > 0u) {
        size_t s = 0u, e = out->len;
        while (s < e && isspace((unsigned char)out->data[s])) s++;
        while (e > s && isspace((unsigned char)out->data[e - 1u])) e--;
        if (s > 0u && e > s) memmove(out->data, out->data + s, e - s);
        out->len = e - s;
        out->data[out->len] = '\0';
    }
}

/* ==================== Mid-Stream Envelope Suppression & Inline Extraction ==================== */

static ag_env_match_t ag_match_prefix_list(const char *s, size_t len,
                                           const char *const *list, uint32_t count) {
    for (uint32_t i = 0u; i < count; i++) {
        size_t tl = strlen(list[i]);
        if (len >= tl && ag_ieq_n(s, list[i], tl)) return AG_ENV_MATCH;
        if (len < tl && ag_ieq_n(s, list[i], len)) return AG_ENV_PREFIX;
    }
    return AG_ENV_NO;
}

static ag_env_match_t ag_match_stream_envelope(const char *s, size_t len, bool include_code_fence) {
    if (!s || len == 0u) return AG_ENV_NO;
    char c0 = s[0];
    if (c0 == '<') {
        static const char *const k_tags[] = {
            "<tool_call>", "<|tool_call|>",
            "<tool_response>", "<|tool_response|>",
            "<think>", "<|thought|>"
        };
        return ag_match_prefix_list(s, len, k_tags, 6u);
    }
    if (c0 == '`') {
        if (len < 3u) return (len == 1u || s[1] == '`') ? AG_ENV_PREFIX : AG_ENV_NO;
        if (s[1] != '`' || s[2] != '`') return AG_ENV_NO;
        const char *after = s + 3u;
        size_t alen = len - 3u;
        if (alen == 0u) return AG_ENV_PREFIX;

        /* Check ```json / ```tool_call */
        static const char *const k_jlangs[] = { "json", "tool_call" };
        for (uint32_t i = 0u; i < 2u; i++) {
            size_t ll = strlen(k_jlangs[i]);
            if (alen >= ll && ag_ieq_n(after, k_jlangs[i], ll)) {
                if (alen == ll) return AG_ENV_PREFIX;
                char nx = after[ll];
                if (isspace((unsigned char)nx) || nx == '{' || nx == '[') return AG_ENV_MATCH;
            } else if (alen < ll && ag_ieq_n(after, k_jlangs[i], alen)) {
                return AG_ENV_PREFIX;
            }
        }
        /* Check ```[c|c11|cpp|h]?[ \t]*\r?\n when tools are enabled */
        if (include_code_fence) {
            size_t p = 0u;
            while (p < alen && (isalnum((unsigned char)after[p]) || after[p] == '_' || after[p] == '-')) p++;
            bool lang_ok = (p == 0u) ||
                           (p == 1u && (ag_lower(after[0]) == 'c' || ag_lower(after[0]) == 'h')) ||
                           (p == 3u && (ag_ieq_n(after, "c11", 3u) || ag_ieq_n(after, "cpp", 3u)));
            if (lang_ok) {
                size_t q = p;
                while (q < alen && (after[q] == ' ' || after[q] == '\t')) q++;
                if (q < alen && (after[q] == '\n' || after[q] == '\r')) return AG_ENV_MATCH;
                if (q == alen && len < 16u) return AG_ENV_PREFIX;
            } else if (p == alen && p < 3u &&
                       (ag_ieq_n(after, "c11", p) || ag_ieq_n(after, "cpp", p))) {
                return AG_ENV_PREFIX;
            }
        }
        return AG_ENV_NO;
    }
    if (c0 == '{' || c0 == '[') {
        size_t p = 0u;
        if (s[p] == '[') {
            p = ag_skip_ws(s, len, p + 1u);
            if (p >= len) return len < 24u ? AG_ENV_PREFIX : AG_ENV_NO;
            if (s[p] != '{') return AG_ENV_NO;
        }
        p = ag_skip_ws(s, len, p + 1u);
        if (p >= len) return len < 24u ? AG_ENV_PREFIX : AG_ENV_NO;
        if (s[p] != '"') return AG_ENV_NO;
        p++;
        static const char *const k_keys[] = { "name\"", "function\"", "tool\"" };
        ag_env_match_t km = ag_match_prefix_list(s + p, len - p, k_keys, 3u);
        if (km == AG_ENV_PREFIX && len >= 32u) return AG_ENV_NO;
        return km;
    }
    return AG_ENV_NO;
}

static uint8_t ag_match_tc_tag_open(const char *s, size_t len, size_t *out_olen) {
    if (!s || len == 0u || s[0] != '<') return 0u;
    static const char *const k_tc_open[2] = { "<tool_call>", "<|tool_call|>" };
    for (uint8_t i = 0u; i < 2u; i++) {
        size_t ol = strlen(k_tc_open[i]);
        if (len >= ol && ag_ieq_n(s, k_tc_open[i], ol)) {
            if (out_olen) *out_olen = ol;
            return (uint8_t)(i + 1u);
        }
    }
    return 0u;
}

static bool ag_find_tc_tag_close(const char *s, size_t len, size_t start, uint8_t kind,
                                 size_t *out_close_start, size_t *out_close_end) {
    if (!s || kind == 0u || kind > 2u || start >= len) return false;
    const char *cs[2] = {
        (kind == 1u) ? "</tool_call>" : "</|tool_call|>",
        (kind == 1u) ? NULL           : "<|/tool_call|>"
    };
    for (size_t j = start; j < len; j++) {
        if (s[j] != '<') continue;
        for (uint8_t k = 0u; k < 2u; k++) {
            if (!cs[k]) continue;
            size_t cl = strlen(cs[k]);
            if (j + cl <= len && ag_ieq_n(s + j, cs[k], cl)) {
                if (out_close_start) *out_close_start = j;
                if (out_close_end)   *out_close_end   = j + cl;
                return true;
            }
        }
    }
    return false;
}

static bool ag_classify_fence_open(const char *s, size_t len,
                                   bool *out_is_tool_fence, size_t *out_body_off,
                                   bool *out_has_nl) {
    if (!s || len < 3u || s[0] != '`' || s[1] != '`' || s[2] != '`') return false;
    size_t p = 3u;
    while (p < len && (isalnum((unsigned char)s[p]) || s[p] == '_' || s[p] == '-')) p++;
    size_t ll = p - 3u;
    bool is_tool = (ll == 4u && ag_ieq_n(s + 3u, "json", 4u)) ||
                   (ll == 9u && ag_ieq_n(s + 3u, "tool_call", 9u));
    size_t q = p;
    while (q < len && (s[q] == ' ' || s[q] == '\t')) q++;
    bool has_nl = false;
    if (q < len && s[q] == '\r') {
        has_nl = true;
        q++;
        if (q < len && s[q] == '\n') q++;
    } else if (q < len && s[q] == '\n') {
        has_nl = true;
        q++;
    }
    if (out_is_tool_fence) *out_is_tool_fence = is_tool;
    if (out_body_off)      *out_body_off      = q;
    if (out_has_nl)        *out_has_nl        = has_nl;
    return true;
}

static bool ag_find_fence_close(const char *s, size_t len, size_t body_start,
                                bool has_open_nl, size_t *out_close_start,
                                size_t *out_close_end) {
    if (!s || body_start >= len) return false;
    if (has_open_nl) {
        size_t ls = body_start;
        while (ls < len) {
            size_t k = ls;
            while (k < len && (s[k] == ' ' || s[k] == '\t')) k++;
            if (k + 3u <= len && s[k] == '`' && s[k + 1u] == '`' && s[k + 2u] == '`') {
                size_t q = k + 3u;
                while (q < len && s[q] == '`') q++;
                while (q < len && (s[q] == ' ' || s[q] == '\t')) q++;
                if (q < len && s[q] == '\n') {
                    if (out_close_start) *out_close_start = k;
                    if (out_close_end)   *out_close_end   = q + 1u;
                    return true;
                }
                if (q < len && s[q] == '\r') {
                    if (q + 1u >= len) return false;
                    if (out_close_start) *out_close_start = k;
                    if (out_close_end)   *out_close_end   = (s[q + 1u] == '\n') ? (q + 2u) : (q + 1u);
                    return true;
                }
            }
            const char *nl = (const char *)memchr(s + ls, '\n', len - ls);
            if (!nl) return false;
            ls = (size_t)(nl - s) + 1u;
        }
        return false;
    }

    bool in_str = false, esc = false;
    for (size_t j = body_start; j < len; j++) {
        char c = s[j];
        if (in_str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') { in_str = true; continue; }
        if (j + 3u <= len && s[j] == '`' && s[j + 1u] == '`' && s[j + 2u] == '`') {
            size_t q = j + 3u;
            while (q < len && s[q] == '`') q++;
            if (q < len && (s[q] == ' ' || s[q] == '\t' || s[q] == '\n' || s[q] == '\r')) {
                if (s[q] == '\r') {
                    if (q + 1u >= len) return false;
                    q += (s[q + 1u] == '\n') ? 2u : 1u;
                } else if (s[q] == '\n') {
                    q += 1u;
                }
                if (out_close_start) *out_close_start = j;
                if (out_close_end)   *out_close_end   = q;
                return true;
            }
        }
    }
    return false;
}

static bool ag_is_known_tool(const ig_agent_t *ag, const char *name) {
    if (!ag || !name || !name[0]) return false;
    for (uint32_t i = 0u; i < ag->tool_count; i++) {
        if (strcmp(ig_str_buf_cstr(&ag->tools[i].name), name) == 0) return true;
    }
    return false;
}

static bool ag_tc_push(ig_alloc_t alloc, ag_tc_t **arr, uint32_t *count, uint32_t *cap,
                       int32_t index, const char *id, const char *name, const char *args) {
    if (*count >= *cap) {
        uint32_t ncap = (*cap == 0u) ? 4u : (*cap * 2u);
        ag_tc_t *na = (ag_tc_t *)ig_mem_realloc(&alloc, *arr, (size_t)ncap * sizeof(ag_tc_t));
        if (!na) return false;
        *arr = na;
        *cap = ncap;
    }
    ag_tc_t *tc = &(*arr)[(*count)++];
    tc->index = index;
    ig_str_buf_init(&tc->id, alloc);
    ig_str_buf_init(&tc->name, alloc);
    ig_str_buf_init(&tc->arguments, alloc);
    ig_str_buf_set_cstr(&tc->id, id ? id : "");
    ig_str_buf_set_cstr(&tc->name, name ? name : "");
    ig_str_buf_set_cstr(&tc->arguments, (args && args[0]) ? args : "{}");
    return true;
}

static void ag_tc_list_free(ig_alloc_t alloc, ag_tc_t **arr, uint32_t *count, uint32_t *cap) {
    if (*arr) {
        for (uint32_t i = 0u; i < *count; i++) {
            ig_str_buf_free(&(*arr)[i].id);
            ig_str_buf_free(&(*arr)[i].name);
            ig_str_buf_free(&(*arr)[i].arguments);
        }
        ig_mem_free(&alloc, *arr);
        *arr = NULL;
    }
    *count = 0u;
    if (cap) *cap = 0u;
}

static bool ag_collect_inline_tc(const ig_agent_t *ag, const char *s, size_t len,
                                 ag_tc_t **out, uint32_t *out_n, uint32_t *out_cap, uint32_t depth) {
    if (!s || len == 0u || depth > 8u) return false;
    size_t p = ag_skip_ws(s, len, 0u);
    if (p >= len) return false;

    if (s[p] == '[') {
        size_t cur = p + 1u;
        size_t es = 0u, ee = 0u;
        bool any = false;
        while (ag_json_arr_next(s, len, &cur, &es, &ee, true)) {
            if (ag_collect_inline_tc(ag, s + es, ee - es, out, out_n, out_cap, depth + 1u)) {
                any = true;
            }
        }
        return any;
    }
    if (s[p] != '{') return false;

    const char *fn_s = s + p;
    size_t fn_len = len - p;
    size_t fs = 0u, fe = 0u;
    if (ag_json_find_key(fn_s, fn_len, "function", &fs, &fe, true, ag->alloc) &&
        fs < fe && fn_s[fs] == '{') {
        fn_s += fs;
        fn_len = fe - fs;
    }

    size_t ns = 0u, ne = 0u;
    if (!ag_json_find_key(fn_s, fn_len, "name", &ns, &ne, true, ag->alloc) &&
        !ag_json_find_key(fn_s, fn_len, "tool", &ns, &ne, true, ag->alloc)) {
        return false;
    }
    ig_str_buf_t name_b;
    ig_str_buf_init(&name_b, ag->alloc);
    size_t np = ns;
    bool name_ok = ag_parse_json_str(fn_s, ne, &np, &name_b, true);
    if (!name_ok || !ag_is_known_tool(ag, ig_str_buf_cstr(&name_b))) {
        ig_str_buf_free(&name_b);
        return false;
    }

    /* Extract arguments / parameters from fn_s or outer object */
    size_t as = 0u, ae = 0u;
    const char *asrc = fn_s;
    bool has_args = ag_json_find_key(fn_s, fn_len, "arguments", &as, &ae, true, ag->alloc) ||
                    ag_json_find_key(fn_s, fn_len, "parameters", &as, &ae, true, ag->alloc);
    if (!has_args && fn_s != s + p) {
        asrc = s + p;
        has_args = ag_json_find_key(asrc, len - p, "arguments", &as, &ae, true, ag->alloc) ||
                   ag_json_find_key(asrc, len - p, "parameters", &as, &ae, true, ag->alloc);
    }

    ig_str_buf_t args_b;
    ig_str_buf_init(&args_b, ag->alloc);
    if (has_args && as < ae) {
        if (asrc[as] == '"') {
            size_t ap = as;
            ig_str_buf_t raw_str;
            ig_str_buf_init(&raw_str, ag->alloc);
            if (ag_parse_json_str(asrc, ae, &ap, &raw_str, true)) {
                ag_normalize_loose_json(ig_str_buf_cstr(&raw_str), raw_str.len, &args_b);
            }
            ig_str_buf_free(&raw_str);
        } else if (asrc[as] == '{' || asrc[as] == '[') {
            ag_normalize_loose_json(asrc + as, ae - as, &args_b);
        }
    }
    if (args_b.len == 0u) ig_str_buf_set_cstr(&args_b, "{}");

    /* Optional id */
    ig_str_buf_t id_b;
    ig_str_buf_init(&id_b, ag->alloc);
    size_t is = 0u, ie = 0u;
    if (ag_json_find_key(s + p, len - p, "id", &is, &ie, true, ag->alloc)) {
        size_t ip = is;
        (void)ag_parse_json_str(s + p, ie, &ip, &id_b, true);
    }
    if (id_b.len == 0u) {
        ig_str_fmt(&id_b, "call_inline_%u_%u", (unsigned)ag->step_idx, (unsigned)(*out_n));
    }

    bool pushed = ag_tc_push(ag->alloc, out, out_n, out_cap, (int32_t)(*out_n),
                             ig_str_buf_cstr(&id_b), ig_str_buf_cstr(&name_b),
                             ig_str_buf_cstr(&args_b));
    ig_str_buf_free(&name_b);
    ig_str_buf_free(&args_b);
    ig_str_buf_free(&id_b);
    return pushed;
}

static bool ag_span_overlaps(const ag_span_t *spans, uint32_t count, size_t a, size_t b) {
    for (uint32_t i = 0u; i < count; i++) {
        if (a < spans[i].end && b > spans[i].start) return true;
    }
    return false;
}

static void ag_push_span(ig_alloc_t alloc, ag_span_t **spans, uint32_t *count, uint32_t *cap,
                         size_t a, size_t b) {
    if (*count >= *cap) {
        uint32_t ncap = (*cap == 0u) ? 8u : (*cap * 2u);
        ag_span_t *ns = (ag_span_t *)ig_mem_realloc(&alloc, *spans, (size_t)ncap * sizeof(ag_span_t));
        if (!ns) return;
        *spans = ns;
        *cap = ncap;
    }
    (*spans)[(*count)++] = (ag_span_t){ a, b };
}

static bool ag_find_balanced_span(const char *s, size_t len, size_t start, size_t *out_end) {
    if (start >= len || (s[start] != '{' && s[start] != '[')) return false;
    char open_ch = s[start];
    char close_ch = (open_ch == '{') ? '}' : ']';
    int depth = 0;
    bool in_str = false;
    bool esc = false;
    for (size_t j = start; j < len; j++) {
        char c = s[j];
        if (in_str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
        } else {
            if (c == '"') in_str = true;
            else if (c == open_ch) depth++;
            else if (c == close_ch) {
                depth--;
                if (depth == 0) {
                    *out_end = j + 1u;
                    return true;
                }
            }
        }
    }
    return false;
}

static bool ag_collect_balanced_in_slice(const ig_agent_t *ag, const char *s, size_t len,
                                         ag_tc_t **out, uint32_t *out_n, uint32_t *out_cap) {
    if (ag_collect_inline_tc(ag, s, len, out, out_n, out_cap, 0u)) return true;
    bool any = false;
    size_t i = 0u;
    while (i < len) {
        if (s[i] != '{' && s[i] != '[') { i++; continue; }
        size_t e = 0u;
        if (ag_find_balanced_span(s, len, i, &e)) {
            if (ag_collect_inline_tc(ag, s + i, e - i, out, out_n, out_cap, 0u)) any = true;
            i = e;
        } else {
            i++;
        }
    }
    return any;
}

static void ag_trim_buf(ig_str_buf_t *b) {
    if (!b || !b->data || b->len == 0u) return;
    size_t s = 0u;
    while (s < b->len && isspace((unsigned char)b->data[s])) s++;
    size_t e = b->len;
    while (e > s && isspace((unsigned char)b->data[e - 1u])) e--;
    if (s > 0u && e > s) memmove(b->data, b->data + s, e - s);
    b->len = e - s;
    b->data[b->len] = '\0';
}

static void ag_extract_inline_tool_calls(const ig_agent_t *ag, const char *src, size_t len,
                                         ag_tc_t **out_tcs, uint32_t *out_n, uint32_t *out_cap,
                                         ig_str_buf_t *cleaned_out) {
    ag_span_t *spans = NULL;
    uint32_t span_n = 0u, span_cap = 0u;

    /* 1. <tool_call>...</tool_call> or <|tool_call|>...</|tool_call|> */
    static const char *const k_open[2]  = { "<tool_call>",   "<|tool_call|>" };
    static const char *const k_close[2] = { "</tool_call>",  "</|tool_call|>" };
    for (uint32_t ti = 0u; ti < 2u; ti++) {
        size_t olen = strlen(k_open[ti]), clen = strlen(k_close[ti]);
        size_t i = 0u;
        while (i + olen <= len) {
            if (src[i] == '<' && ag_ieq_n(src + i, k_open[ti], olen)) {
                size_t inner_s = i + olen;
                size_t j = inner_s;
                bool found_end = false;
                while (j + clen <= len) {
                    if (src[j] == '<' && ag_ieq_n(src + j, k_close[ti], clen)) {
                        found_end = true;
                        break;
                    }
                    j++;
                }
                if (found_end) {
                    if (ag_collect_balanced_in_slice(ag, src + inner_s, j - inner_s,
                                                     out_tcs, out_n, out_cap)) {
                        ag_push_span(ag->alloc, &spans, &span_n, &span_cap, i, j + clen);
                    }
                    i = j + clen;
                    continue;
                }
            }
            i++;
        }
    }

    /* 2. Fenced ```[lang]\n...``` blocks containing tool-call JSON */
    for (size_t i = 0u; i + 3u <= len; ) {
        if (src[i] == '`' && src[i + 1u] == '`' && src[i + 2u] == '`') {
            size_t p = i + 3u;
            while (p < len && (isalnum((unsigned char)src[p]) || src[p] == '_' || src[p] == '-')) p++;
            while (p < len && (src[p] == ' ' || src[p] == '\t')) p++;
            if (p < len && src[p] == '\r') p++;
            if (p < len && src[p] == '\n') {
                size_t inner_s = p + 1u;
                size_t j = inner_s;
                bool found_end = false;
                while (j + 3u <= len) {
                    if (src[j] == '`' && src[j + 1u] == '`' && src[j + 2u] == '`') {
                        found_end = true;
                        break;
                    }
                    j++;
                }
                if (found_end) {
                    size_t e0 = j + 3u;
                    if (!ag_span_overlaps(spans, span_n, i, e0)) {
                        size_t trim_s = ag_skip_ws(src, j, inner_s);
                        if (trim_s < j && (src[trim_s] == '{' || src[trim_s] == '[') &&
                            ag_collect_balanced_in_slice(ag, src + trim_s, j - trim_s,
                                                         out_tcs, out_n, out_cap)) {
                            ag_push_span(ag->alloc, &spans, &span_n, &span_cap, i, e0);
                        }
                    }
                    i = e0;
                    continue;
                }
            }
        }
        i++;
    }

    /* 3. Bare brace/bracket-balanced JSON objects/arrays in remaining text */
    for (size_t i = 0u; i < len; ) {
        if (src[i] != '{' && src[i] != '[') { i++; continue; }
        size_t e = 0u;
        if (ag_find_balanced_span(src, len, i, &e)) {
            if (!ag_span_overlaps(spans, span_n, i, e) &&
                ag_collect_inline_tc(ag, src + i, e - i, out_tcs, out_n, out_cap, 0u)) {
                ag_push_span(ag->alloc, &spans, &span_n, &span_cap, i, e);
            }
            i = e;
        } else {
            i++;
        }
    }

    /* Strip matched spans in ascending order */
    ig_str_buf_clear(cleaned_out);
    if (span_n == 0u) {
        ig_str_buf_append(cleaned_out, src, len);
    } else {
        for (uint32_t a = 1u; a < span_n; a++) {
            ag_span_t key = spans[a];
            uint32_t b = a;
            while (b > 0u && spans[b - 1u].start > key.start) {
                spans[b] = spans[b - 1u];
                b--;
            }
            spans[b] = key;
        }
        size_t cur = 0u;
        for (uint32_t a = 0u; a < span_n; a++) {
            if (spans[a].start > cur) {
                ig_str_buf_append(cleaned_out, src + cur, spans[a].start - cur);
            }
            if (spans[a].end > cur) cur = spans[a].end;
        }
        if (cur < len) ig_str_buf_append(cleaned_out, src + cur, len - cur);
        ag_trim_buf(cleaned_out);
    }
    ig_mem_free(&ag->alloc, spans);
}

static void ag_strip_redundant_fences(const char *src, size_t len, ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    size_t i = 0u;
    uint32_t nl_run = 0u;
    while (i < len) {
        /* Strip fenced code blocks ```...``` (and unclosed or bare trailing ```) */
        if (i + 3u <= len && src[i] == '`' && src[i + 1u] == '`' && src[i + 2u] == '`') {
            size_t p = i + 3u;
            while (p < len && (isalnum((unsigned char)src[p]) || src[p] == '_' || src[p] == '-')) p++;
            while (p < len && (src[p] == ' ' || src[p] == '\t')) p++;
            if (p < len && src[p] == '\r') p++;
            if (p >= len) { i = len; break; }
            if (src[p] == '\n') {
                size_t j = p + 1u;
                bool closed = false;
                while (j + 3u <= len) {
                    if (src[j] == '`' && src[j + 1u] == '`' && src[j + 2u] == '`') {
                        i = j + 3u;
                        closed = true;
                        break;
                    }
                    j++;
                }
                if (!closed) break;
                continue;
            }
        }
        /* Strip residual <tool_call> / <|tool_call|> tags */
        if (src[i] == '<') {
            static const char *const k_o[2] = { "<tool_call>", "<|tool_call|>" };
            static const char *const k_c[2] = { "</tool_call>", "</|tool_call|>" };
            bool stripped = false;
            for (uint32_t ti = 0u; ti < 2u; ti++) {
                size_t ol = strlen(k_o[ti]), cl = strlen(k_c[ti]);
                if (i + ol <= len && ag_ieq_n(src + i, k_o[ti], ol)) {
                    size_t j = i + ol;
                    while (j + cl <= len && !ag_ieq_n(src + j, k_c[ti], cl)) j++;
                    i = (j + cl <= len) ? (j + cl) : len;
                    stripped = true;
                    break;
                }
            }
            if (stripped) continue;
        }
        char ch = src[i++];
        if (ch == '\n') {
            nl_run++;
            if (nl_run <= 2u) ig_str_buf_append(out, &ch, 1u);
        } else {
            nl_run = 0u;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ag_trim_buf(out);
}

/* ==================== Partial Streaming Tool-Call Extraction ==================== */

static bool ag_parse_partial_json_str(const char *s, size_t len, size_t *pos,
                                      ig_str_buf_t *out, bool *out_closed) {
    size_t p = *pos;
    if (out_closed) *out_closed = false;
    if (p >= len || s[p] != '"') return false;
    p++;
    if (out) ig_str_buf_clear(out);
    while (p < len) {
        unsigned char c = (unsigned char)s[p];
        if (c == '"') {
            *pos = p + 1u;
            if (out_closed) *out_closed = true;
            return true;
        }
        if (c == '\\') {
            if (p + 1u >= len) break; /* stop cleanly before incomplete trailing escape */
            char esc = s[p + 1u];
            if (esc == 'u') {
                uint32_t cp = 0u;
                if (p + 6u > len) break; /* stop cleanly before incomplete \uXXXX */
                if (!ag_parse_hex4(s, len, p + 2u, &cp)) { p += 2u; continue; }
                p += 6u;
                if (cp >= 0xD800u && cp <= 0xDBFFu && p < len && s[p] == '\\') {
                    if (p + 6u > len) { p -= 6u; break; }
                    uint32_t lo = 0u;
                    if (s[p + 1u] == 'u' && ag_parse_hex4(s, len, p + 2u, &lo) &&
                        lo >= 0xDC00u && lo <= 0xDFFFu) {
                        cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                        p += 6u;
                    }
                }
                if (out) ag_append_utf8(out, cp);
                continue;
            }
            char lit = esc;
            switch (esc) {
                case '"':  lit = '"';  break;
                case '\\': lit = '\\'; break;
                case '/':  lit = '/';  break;
                case 'b':  lit = '\b'; break;
                case 'f':  lit = '\f'; break;
                case 'n':  lit = '\n'; break;
                case 'r':  lit = '\r'; break;
                case 't':  lit = '\t'; break;
                default:   lit = esc;  break;
            }
            p += 2u;
            if (out) ig_str_buf_append(out, &lit, 1u);
            continue;
        }
        if (out) {
            char ch = (char)c;
            ig_str_buf_append(out, &ch, 1u);
        }
        p++;
    }
    *pos = p;
    return true;
}

static bool ag_extract_partial_arg(const char *s, size_t len, const char **out_key,
                                   ig_str_buf_t *out_val, ig_alloc_t alloc) {
    if (out_key) *out_key = "";
    if (out_val) ig_str_buf_clear(out_val);
    if (!s || len == 0u) return false;
    size_t p = ag_skip_ws(s, len, 0u);
    if (p >= len || s[p] != '{') return false;
    p = ag_skip_ws(s, len, p + 1u);

    ig_str_buf_t kbuf;
    ig_str_buf_init(&kbuf, alloc);
    bool found = false;
    while (p < len && s[p] != '}') {
        if (s[p] != '"') break;
        bool kclosed = false;
        if (!ag_parse_partial_json_str(s, len, &p, &kbuf, &kclosed) || !kclosed) break;
        p = ag_skip_ws(s, len, p);
        if (p >= len || s[p] != ':') break;
        p = ag_skip_ws(s, len, p + 1u);
        if (p >= len) break;

        const char *k = ig_str_buf_cstr(&kbuf);
        if (strcmp(k, "code") == 0 || strcmp(k, "replace") == 0) {
            if (s[p] == '"') {
                (void)ag_parse_partial_json_str(s, len, &p, out_val, NULL);
                if (out_key) *out_key = (k[0] == 'c') ? "code" : "replace";
                found = true;
            }
            break;
        }
        if (!ag_skip_json_val(s, len, &p, true, 0u)) break;
        p = ag_skip_ws(s, len, p);
        if (p < len && s[p] == ',') p = ag_skip_ws(s, len, p + 1u);
    }
    ig_str_buf_free(&kbuf);
    return found;
}

#endif /* IGNI_AGENT_PARSE_H */
