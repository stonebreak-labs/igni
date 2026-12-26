#ifndef IGNI_CHANNEL_JSON_H
#define IGNI_CHANNEL_JSON_H

/* Pure freestanding ISO C11 integer & top-level JSON helpers for ig_channel.c (0 OS/stdio deps). */

static bool ch_is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static uint32_t ch_xorshift32(uint32_t *state) {
    uint32_t x = *state;
    if (x == 0u) x = 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static bool ch_parse_u64(const char *s, size_t len, uint64_t *out) {
    if (!s || len == 0u || !out) return false;
    uint64_t v = 0u;
    for (size_t i = 0u; i < len; i++) {
        char c = s[i];
        if (c < '0' || c > '9') return false;
        uint64_t d = (uint64_t)(c - '0');
        if (v > (UINT64_MAX - d) / 10u) return false;
        v = v * 10u + d;
    }
    *out = v;
    return true;
}

static bool ch_append_u64(ig_str_buf_t *b, uint64_t v) {
    char tmp[24];
    size_t n = 0u;
    if (v == 0u) {
        tmp[n++] = '0';
    } else {
        while (v > 0u && n < sizeof(tmp)) {
            tmp[n++] = (char)('0' + (v % 10u));
            v /= 10u;
        }
        for (size_t i = 0u; i < n / 2u; i++) {
            char t = tmp[i];
            tmp[i] = tmp[n - 1u - i];
            tmp[n - 1u - i] = t;
        }
    }
    return ig_str_buf_append(b, tmp, n);
}

static bool ch_json_append_escaped(ig_str_buf_t *b, const char *s, size_t len) {
    if (!ig_str_buf_append(b, "\"", 1u)) return false;
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        const char *esc = NULL;
        switch (c) {
            case '"':  esc = "\\\""; break;
            case '\\': esc = "\\\\"; break;
            case '\n': esc = "\\n";  break;
            case '\r': esc = "\\r";  break;
            case '\t': esc = "\\t";  break;
            case '\b': esc = "\\b";  break;
            case '\f': esc = "\\f";  break;
            default: break;
        }
        if (esc) {
            if (!ig_str_buf_append(b, esc, 2u)) return false;
        } else if (c >= 0x20u) {
            char ch = (char)c;
            if (!ig_str_buf_append(b, &ch, 1u)) return false;
        }
    }
    return ig_str_buf_append(b, "\"", 1u);
}

static size_t ch_json_scan_string(const char *s, size_t len, size_t pos) {
    if (pos >= len || s[pos] != '"') return pos;
    pos++;
    while (pos < len) {
        char c = s[pos++];
        if (c == '\\') {
            if (pos < len) pos++;
        } else if (c == '"') {
            return pos;
        }
    }
    return len;
}

static size_t ch_json_scan_value(const char *s, size_t len, size_t pos) {
    if (pos >= len) return len;
    char c = s[pos];
    if (c == '"') return ch_json_scan_string(s, len, pos);
    if (c == '{' || c == '[') {
        int depth = 0;
        while (pos < len) {
            char k = s[pos];
            if (k == '"') {
                pos = ch_json_scan_string(s, len, pos);
                continue;
            }
            if (k == '{' || k == '[') depth++;
            else if (k == '}' || k == ']') {
                depth--;
                pos++;
                if (depth <= 0) return pos;
                continue;
            }
            pos++;
        }
        return len;
    }
    while (pos < len && !ch_is_ws(s[pos]) && s[pos] != ',' && s[pos] != '}' && s[pos] != ']') {
        pos++;
    }
    return pos;
}

static bool ch_json_unescape(const char *s, size_t len, ig_str_buf_t *out) {
    ig_str_buf_clear(out);
    if (!s || len < 2u || s[0] != '"' || s[len - 1u] != '"') return false;
    for (size_t i = 1u; i + 1u < len; i++) {
        char c = s[i];
        if (c == '\\' && i + 2u < len) {
            char n = s[++i];
            switch (n) {
                case '"':  c = '"';  break;
                case '\\': c = '\\'; break;
                case '/':  c = '/';  break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                default:   c = n;    break;
            }
        }
        if (!ig_str_buf_append(out, &c, 1u)) return false;
    }
    return true;
}

/* Exact depth-1 (top-level object) JSON key lookup; ignores nested objects with the same key. */
static bool ch_json_find_top(const char *json, size_t len, const char *key,
                             size_t *out_start, size_t *out_end) {
    if (!json || !key || len == 0u) return false;
    size_t klen = strlen(key);
    size_t pos = 0u;
    while (pos < len && ch_is_ws(json[pos])) pos++;
    if (pos >= len || json[pos] != '{') return false;
    pos++;
    while (pos < len) {
        while (pos < len && (ch_is_ws(json[pos]) || json[pos] == ',')) pos++;
        if (pos >= len || json[pos] == '}') return false;
        if (json[pos] != '"') return false;
        size_t ks = pos + 1u;
        size_t ke = ch_json_scan_string(json, len, pos);
        if (ke <= ks || ke > len) return false;
        size_t raw_klen = (ke - 1u) - ks;
        pos = ke;
        while (pos < len && ch_is_ws(json[pos])) pos++;
        if (pos >= len || json[pos] != ':') return false;
        pos++;
        while (pos < len && ch_is_ws(json[pos])) pos++;
        if (pos >= len) return false;
        size_t vs = pos;
        size_t ve = ch_json_scan_value(json, len, vs);
        if (raw_klen == klen && memcmp(json + ks, key, klen) == 0) {
            if (out_start) *out_start = vs;
            if (out_end) *out_end = ve;
            return true;
        }
        pos = ve;
    }
    return false;
}

#endif /* IGNI_CHANNEL_JSON_H */
