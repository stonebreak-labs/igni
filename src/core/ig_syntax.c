#include "ig_internal.h"

#include <ctype.h>
#include <string.h>

/* ==================== Built-In Pure-C11 Syntax Highlighter ==================== */

static bool syn_match_word_list(const char *list, const char *s, uint32_t len) {
    if (len == 0u) return false;
    const char *p = list;
    while (*p) {
        size_t wlen = strlen(p);
        if (wlen == len && memcmp(p, s, len) == 0) return true;
        p += wlen + 1u;
    }
    return false;
}

static bool c11_is_keyword(const char *s, uint32_t len) {
    static const char k_kw[] =
        "auto\0break\0case\0const\0continue\0default\0do\0else\0"
        "enum\0extern\0for\0goto\0if\0inline\0register\0restrict\0"
        "return\0sizeof\0static\0struct\0switch\0typedef\0union\0"
        "volatile\0while\0_Alignas\0_Alignof\0_Atomic\0_Bool\0"
        "_Complex\0_Generic\0_Imaginary\0_Noreturn\0_Static_assert\0"
        "_Thread_local\0true\0false\0NULL\0";
    return syn_match_word_list(k_kw, s, len);
}

static bool c11_is_type(const char *s, uint32_t len) {
    static const char k_ty[] =
        "void\0bool\0char\0short\0int\0long\0float\0double\0"
        "signed\0unsigned\0size_t\0ssize_t\0ptrdiff_t\0intptr_t\0"
        "uintptr_t\0int8_t\0int16_t\0int32_t\0int64_t\0"
        "uint8_t\0uint16_t\0uint32_t\0uint64_t\0";
    if (syn_match_word_list(k_ty, s, len)) return true;
    if (len >= 3u && s[len - 2u] == '_' && s[len - 1u] == 't') return true;
    return false;
}

typedef struct {
    ig_rgba_t amber_warm;    /* #e89d72 / #b45309 @ 5.0 */
    ig_rgba_t amber_deep;    /* #e89d72 / #9a3412 @ 5.0 */
    ig_rgba_t orange_bright; /* #f2a879 / #b45309 @ 5.0 */
    ig_rgba_t orange_gold;   /* #f5bc89 / #9a3412 @ 5.0 */
    ig_rgba_t cyan_key;      /* #5cc8f5 / #0369a1 @ 5.0 */
    ig_rgba_t sky_str;       /* #7dd3fc / #0284c7 @ 5.0 */
    ig_rgba_t slate_op;      /* #cbd5e1 / #334155 @ 5.0 */
    ig_rgba_t muted_cmt;     /* #7a8699 / #64748b @ 4.8 */
    ig_rgba_t punc;
    ig_rgba_t prompt;
} ig_syn_pal_t;

static ig_rgba_t syn_rgb24(uint32_t rgb) {
    return ig_rgba((float)((rgb >> 16) & 0xFFu) / 255.0f,
                   (float)((rgb >> 8) & 0xFFu) / 255.0f,
                   (float)(rgb & 0xFFu) / 255.0f, 1.0f);
}

static bool syn_rgba_eq(ig_rgba_t a, ig_rgba_t b) {
    return memcmp(&a, &b, sizeof(a)) == 0;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static const ig_syn_pal_t *syn_get_palette(const ig_tokens_t *tok) {
    static bool         s_valid    = false;
    static bool         s_has_tok  = false;
    static bool         s_dark     = false;
    static ig_rgba_t    s_bg;
    static ig_rgba_t    s_fg_sec;
    static ig_rgba_t    s_fg_ter;
    static ig_syn_pal_t s_pal;

    bool has_tok = (tok != NULL);
    bool dark    = tok ? tok->is_dark : true;
    ig_rgba_t bg = tok ? (dark ? tok->surface_card : tok->surface_popover) : syn_rgb24(0x151a24u);
    bg.a = 1.0f;
    ig_rgba_t fg_sec = tok ? tok->fg_secondary : syn_rgb24(0xcbd5e1u);
    ig_rgba_t fg_ter = tok ? tok->fg_tertiary  : syn_rgb24(0x000000u);

    if (s_valid && s_has_tok == has_tok && s_dark == dark &&
        syn_rgba_eq(s_bg, bg) && syn_rgba_eq(s_fg_sec, fg_sec) && syn_rgba_eq(s_fg_ter, fg_ter)) {
        return &s_pal;
    }

    static const struct { uint32_t dark_rgb; uint32_t light_rgb; float ratio; } k_defs[8] = {
        { 0xe89d72u, 0xb45309u, 5.0f },
        { 0xe89d72u, 0x9a3412u, 5.0f },
        { 0xf2a879u, 0xb45309u, 5.0f },
        { 0xf5bc89u, 0x9a3412u, 5.0f },
        { 0x5cc8f5u, 0x0369a1u, 5.0f },
        { 0x7dd3fcu, 0x0284c7u, 5.0f },
        { 0xcbd5e1u, 0x334155u, 5.0f },
        { 0x7a8699u, 0x64748bu, 4.8f },
    };
    ig_rgba_t *slots = &s_pal.amber_warm;
    for (uint32_t i = 0u; i < 8u; i++) {
        slots[i] = ig_wcag_adapt_fg(syn_rgb24(dark ? k_defs[i].dark_rgb : k_defs[i].light_rgb),
                                    bg, NULL, k_defs[i].ratio);
    }
    s_pal.punc   = fg_sec;
    s_pal.prompt = tok ? tok->fg_tertiary : s_pal.muted_cmt;

    s_has_tok = has_tok;
    s_dark    = dark;
    s_bg      = bg;
    s_fg_sec  = fg_sec;
    s_fg_ter  = fg_ter;
    s_valid   = true;
    return &s_pal;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static void push_syn_span(ig_text_span_t *out, uint32_t *cnt, uint32_t max_spans,
                          uint32_t start, uint32_t len, ig_rgba_t color, bool bold, bool italic) {
    if (!out || !cnt || *cnt >= max_spans || len == 0u) return;
    ig_text_span_t *sp = &out[(*cnt)++];
    memset(sp, 0, sizeof(*sp));
    sp->start     = start;
    sp->len       = len;
    sp->fg_tok    = IG_TOK_NONE;
    sp->fg_color  = color;
    sp->bold      = bold;
    sp->italic    = italic;
    sp->monospace = true;
}

static uint32_t syn_scan_quoted(const char *line, uint32_t i, uint32_t len,
                                char quote, bool allow_escape, bool *out_closed) {
    bool closed = false;
    while (i < len) {
        if (allow_escape && line[i] == '\\' && i + 1u < len) { i += 2u; continue; }
        if (line[i] == quote) { i++; closed = true; break; }
        i++;
    }
    if (out_closed) *out_closed = closed;
    return i;
}

static uint32_t syn_skip_hspace(const char *line, uint32_t i, uint32_t len) {
    while (i < len && (line[i] == ' ' || line[i] == '\t')) i++;
    return i;
}

static uint32_t ig_syntax_c11_line(const ig_tokens_t *tok,
                                    const char *line, uint32_t len,
                                    bool in_block_comment, bool *out_in_block_comment,
                                    ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    const ig_syn_pal_t *pal = syn_get_palette(tok);
    ig_rgba_t c_kw   = pal->amber_warm;
    ig_rgba_t c_ty   = pal->cyan_key;
    ig_rgba_t c_pp   = pal->orange_bright;
    ig_rgba_t c_str  = pal->sky_str;
    ig_rgba_t c_num  = pal->orange_gold;
    ig_rgba_t c_cmt  = pal->muted_cmt;
    ig_rgba_t c_punc = pal->punc;

    uint32_t cnt = 0u;
    uint32_t i   = 0u;

    /* Continue active multi-line block comment */
    if (in_block_comment) {
        uint32_t s = 0u;
        while (i + 1u < len && !(line[i] == '*' && line[i + 1u] == '/')) i++;
        if (i + 1u < len && line[i] == '*' && line[i + 1u] == '/') {
            i += 2u;
            in_block_comment = false;
        } else {
            i = len;
        }
        push_syn_span(out_spans, &cnt, max_spans, s, i - s, c_cmt, false, true);
    }

    /* Check leading preprocessor directive */
    uint32_t first_nb = syn_skip_hspace(line, i, len);
    if (!in_block_comment && first_nb < len && line[first_nb] == '#' && i == 0u) {
        i = first_nb;
        uint32_t ps = i++;
        while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_pp, true, false);
        /* Highlight <header.h> on #include lines */
        i = syn_skip_hspace(line, i, len);
        if (i < len && line[i] == '<') {
            uint32_t hs = i++;
            while (i < len && line[i] != '>') i++;
            if (i < len) i++;
            push_syn_span(out_spans, &cnt, max_spans, hs, i - hs, c_str, false, false);
        }
    }

    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        /* Line comment */
        if (ch == '/' && i + 1u < len && line[i + 1u] == '/') {
            push_syn_span(out_spans, &cnt, max_spans, i, len - i, c_cmt, false, true);
            break;
        }

        /* Block comment */
        if (ch == '/' && i + 1u < len && line[i + 1u] == '*') {
            uint32_t cs = i;
            i += 2u;
            bool closed = false;
            while (i + 1u < len) {
                if (line[i] == '*' && line[i + 1u] == '/') { i += 2u; closed = true; break; }
                i++;
            }
            if (!closed) { i = len; in_block_comment = true; }
            push_syn_span(out_spans, &cnt, max_spans, cs, i - cs, c_cmt, false, true);
            continue;
        }

        /* String or char literal */
        if (ch == '"' || ch == '\'') {
            uint32_t ss = i;
            i = syn_scan_quoted(line, i + 1u, len, ch, true, NULL);
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
            continue;
        }

        /* Number literal */
        if (isdigit((unsigned char)ch) || (ch == '.' && i + 1u < len && isdigit((unsigned char)line[i + 1u]))) {
            uint32_t ns = i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '.' || line[i] == '_')) i++;
            push_syn_span(out_spans, &cnt, max_spans, ns, i - ns, c_num, false, false);
            continue;
        }

        /* Identifier / Keyword / Type */
        if (isalpha((unsigned char)ch) || ch == '_') {
            uint32_t is = i++;
            while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
            uint32_t ilen = i - is;
            if (c11_is_keyword(line + is, ilen)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_kw, true, false);
            } else if (c11_is_type(line + is, ilen)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_ty, false, false);
            }
            continue;
        }

        /* Punctuation / Operator */
        uint32_t ps = i++;
        while (i < len && !isalnum((unsigned char)line[i]) && line[i] != '_' &&
               line[i] != ' ' && line[i] != '\t' && line[i] != '"' && line[i] != '\'' &&
               !(line[i] == '/' && i + 1u < len && (line[i + 1u] == '/' || line[i + 1u] == '*'))) {
            i++;
        }
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_punc, false, false);
    }

    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    return cnt;
}

/* Built-in WCAG 2.2 AA+ JSON Syntax Highlighter */
static uint32_t ig_syntax_json_line(const ig_tokens_t *tok,
                                     const char *line, uint32_t len,
                                     bool in_block_state, bool *out_in_block_state,
                                     ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    const ig_syn_pal_t *pal = syn_get_palette(tok);
    ig_rgba_t c_key  = pal->cyan_key;
    ig_rgba_t c_str  = pal->sky_str;
    ig_rgba_t c_num  = pal->orange_bright;
    ig_rgba_t c_kw   = pal->amber_deep;
    ig_rgba_t c_punc = pal->punc;

    uint32_t cnt = 0u;
    uint32_t i   = 0u;
    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        if (ch == '"') {
            uint32_t ss = i;
            i = syn_scan_quoted(line, i + 1u, len, '"', true, NULL);
            /* Look ahead past whitespace for ':' -> JSON property key */
            uint32_t la = syn_skip_hspace(line, i, len);
            bool is_key = (la < len && line[la] == ':');
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, is_key ? c_key : c_str, is_key, false);
            continue;
        }

        if (isdigit((unsigned char)ch) || (ch == '-' && i + 1u < len && isdigit((unsigned char)line[i + 1u]))) {
            uint32_t ns = i++;
            while (i < len && (isdigit((unsigned char)line[i]) || line[i] == '.' ||
                               line[i] == 'e' || line[i] == 'E' || line[i] == '+' || line[i] == '-')) {
                i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, ns, i - ns, c_num, false, false);
            continue;
        }

        if (isalpha((unsigned char)ch)) {
            uint32_t is = i++;
            while (i < len && isalpha((unsigned char)line[i])) i++;
            uint32_t ilen = i - is;
            if ((ilen == 4u && (memcmp(line + is, "true", 4u) == 0 || memcmp(line + is, "null", 4u) == 0)) ||
                (ilen == 5u && memcmp(line + is, "false", 5u) == 0)) {
                push_syn_span(out_spans, &cnt, max_spans, is, ilen, c_kw, true, false);
            }
            continue;
        }

        uint32_t ps = i++;
        while (i < len && (line[i] == '{' || line[i] == '}' || line[i] == '[' ||
                           line[i] == ']' || line[i] == ':' || line[i] == ',')) {
            i++;
        }
        push_syn_span(out_spans, &cnt, max_spans, ps, i - ps, c_punc, false, false);
    }
    return cnt;
}

/* Built-in WCAG 2.2 AA+ Shell / Bash Syntax Highlighter ("sh", "bash", "shell", "zsh") */
static bool sh_is_op_char(char ch) {
    return ch == '&' || ch == '|' || ch == ';' || ch == '>' || ch == '<' ||
           ch == '\\' || ch == '=';
}

static uint32_t ig_syntax_sh_line(const ig_tokens_t *tok,
                                   const char *line, uint32_t len,
                                   bool in_block_state, bool *out_in_block_state,
                                   ig_text_span_t *out_spans, uint32_t max_spans, void *ud) {
    (void)ud;
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!line || len == 0u || !out_spans || max_spans == 0u) return 0u;

    const ig_syn_pal_t *pal = syn_get_palette(tok);
    ig_rgba_t c_cmd    = pal->orange_bright;
    ig_rgba_t c_flag   = pal->cyan_key;
    ig_rgba_t c_str    = pal->sky_str;
    ig_rgba_t c_op     = pal->slate_op;
    ig_rgba_t c_var    = pal->orange_gold;
    ig_rgba_t c_cmt    = pal->muted_cmt;
    ig_rgba_t c_prompt = pal->prompt;

    uint32_t cnt = 0u;
    uint32_t i   = 0u;

    /* Continue open multi-line single-quoted string from previous line */
    if (in_block_state) {
        uint32_t ss = 0u;
        while (i < len && line[i] != '\'') i++;
        if (i < len && line[i] == '\'') {
            i++;
            in_block_state = false;
        }
        push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
    }

    bool expect_cmd = !in_block_state;

    /* Leading shell prompt '$' followed by whitespace */
    if (!in_block_state) {
        uint32_t nb = syn_skip_hspace(line, i, len);
        if (nb < len && line[nb] == '$' &&
            (nb + 1u == len || line[nb + 1u] == ' ' || line[nb + 1u] == '\t')) {
            push_syn_span(out_spans, &cnt, max_spans, nb, 1u, c_prompt, false, false);
            i = nb + 1u;
        }
    }

    while (i < len && cnt < max_spans) {
        char ch = line[i];
        if (ch == ' ' || ch == '\t' || ch == '\r') { i++; continue; }

        /* Comment (# at start of token / line) */
        if (ch == '#') {
            push_syn_span(out_spans, &cnt, max_spans, i, len - i, c_cmt, false, true);
            break;
        }

        /* Double-quoted or single-quoted string */
        if (ch == '"' || ch == '\'') {
            uint32_t ss = i;
            bool closed = false;
            i = syn_scan_quoted(line, i + 1u, len, ch, ch == '"', &closed);
            if (!closed && ch == '\'') in_block_state = true;
            push_syn_span(out_spans, &cnt, max_spans, ss, i - ss, c_str, false, false);
            expect_cmd = false;
            continue;
        }

        /* Variable expansion ($VAR, ${VAR}) */
        if (ch == '$' && i + 1u < len &&
            (isalpha((unsigned char)line[i + 1u]) || line[i + 1u] == '_' || line[i + 1u] == '{')) {
            uint32_t vs = i++;
            if (line[i] == '{') {
                while (i < len && line[i] != '}') i++;
                if (i < len) i++;
            } else {
                while (i < len && (isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, vs, i - vs, c_var, false, false);
            expect_cmd = false;
            continue;
        }

        /* Shell operators (&&, ||, |, ;, >>, >, <, \, &, =) */
        if (sh_is_op_char(ch)) {
            uint32_t os = i;
            bool next_is_cmd = false;
            if ((ch == '&' || ch == '|') && i + 1u < len && line[i + 1u] == ch) {
                i += 2u;
                next_is_cmd = true;
            } else if ((ch == '>' || ch == '<') && i + 1u < len && line[i + 1u] == ch) {
                i += 2u;
            } else {
                i++;
                if (ch == '|' || ch == ';') next_is_cmd = true;
            }
            push_syn_span(out_spans, &cnt, max_spans, os, i - os, c_op, false, false);
            if (next_is_cmd) expect_cmd = true;
            continue;
        }

        /* Command-line flags (--foo, -j, -C) */
        if (ch == '-' && i + 1u < len && line[i + 1u] != ' ' && line[i + 1u] != '\t') {
            uint32_t fs = i++;
            while (i < len && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' &&
                   !sh_is_op_char(line[i]) && line[i] != '"' && line[i] != '\'') {
                i++;
            }
            push_syn_span(out_spans, &cnt, max_spans, fs, i - fs, c_flag, false, false);
            expect_cmd = false;
            continue;
        }

        /* Regular word (binary/command name, env assignment, or argument) */
        uint32_t ws = i;
        while (i < len && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' &&
               !sh_is_op_char(line[i]) && line[i] != '"' && line[i] != '\'') {
            i++;
        }
        if (i == ws) { i++; continue; }

        if (i < len && line[i] == '=' && expect_cmd) {
            /* Environment variable prefix: VAR=value cmd */
            push_syn_span(out_spans, &cnt, max_spans, ws, i - ws, c_var, false, false);
        } else if (expect_cmd) {
            push_syn_span(out_spans, &cnt, max_spans, ws, i - ws, c_cmd, true, false);
            expect_cmd = false;
        }
    }

    if (out_in_block_state) *out_in_block_state = in_block_state;
    return cnt;
}

#define IG_SYNTAX_MAX_LANGS 64u

typedef struct {
    char          name[32];
    ig_syntax_fn fn;
    void         *ud;
} ig_syntax_entry_t;

static ig_syntax_entry_t g_syntax_langs[IG_SYNTAX_MAX_LANGS];
static uint32_t           g_syntax_lang_count = 0u;

static bool syn_name_eq_ci(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

bool ig_syntax_register_lang(const char *name, ig_syntax_fn fn, void *ud) {
    if (!name || !name[0] || !fn) return false;
    for (uint32_t i = 0u; i < g_syntax_lang_count; i++) {
        if (syn_name_eq_ci(g_syntax_langs[i].name, name)) {
            g_syntax_langs[i].fn = fn;
            g_syntax_langs[i].ud = ud;
            return true;
        }
    }
    if (g_syntax_lang_count >= IG_SYNTAX_MAX_LANGS) return false;
    ig_syntax_entry_t *e = &g_syntax_langs[g_syntax_lang_count++];
    size_t n = strlen(name);
    if (n >= sizeof(e->name)) n = sizeof(e->name) - 1u;
    memcpy(e->name, name, n);
    e->name[n] = '\0';
    e->fn = fn;
    e->ud = ud;
    return true;
}

uint32_t ig_syntax_highlight_line_by_name(const ig_tokens_t *tok, const char *lang_name,
                                           const char *line, uint32_t len,
                                           bool in_block_state, bool *out_in_block_state,
                                           ig_text_span_t *out_spans, uint32_t max_spans) {
    if (out_in_block_state) *out_in_block_state = in_block_state;
    if (!lang_name || !lang_name[0] || !line || len == 0u || !out_spans || max_spans == 0u) return 0u;
    for (uint32_t i = 0u; i < g_syntax_lang_count; i++) {
        if (syn_name_eq_ci(g_syntax_langs[i].name, lang_name) && g_syntax_langs[i].fn) {
            return g_syntax_langs[i].fn(tok, line, len, in_block_state, out_in_block_state,
                                        out_spans, max_spans, g_syntax_langs[i].ud);
        }
    }
    if (syn_name_eq_ci(lang_name, "c11") || syn_name_eq_ci(lang_name, "c")) {
        return ig_syntax_c11_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    if (syn_name_eq_ci(lang_name, "json")) {
        return ig_syntax_json_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    if (syn_name_eq_ci(lang_name, "sh") || syn_name_eq_ci(lang_name, "bash") ||
        syn_name_eq_ci(lang_name, "shell") || syn_name_eq_ci(lang_name, "zsh")) {
        return ig_syntax_sh_line(tok, line, len, in_block_state, out_in_block_state, out_spans, max_spans, NULL);
    }
    return 0u;
}

uint32_t ig_syntax_highlight_line(const ig_tokens_t *tok, ig_lang_t lang,
                                   const char *line, uint32_t len,
                                   bool in_block_comment, bool *out_in_block_comment,
                                   ig_text_span_t *out_spans, uint32_t max_spans) {
    if (out_in_block_comment) *out_in_block_comment = in_block_comment;
    if (lang == IG_LANG_C11) {
        return ig_syntax_highlight_line_by_name(tok, "c11", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    if (lang == IG_LANG_JSON) {
        return ig_syntax_highlight_line_by_name(tok, "json", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    if (lang == IG_LANG_SH) {
        return ig_syntax_highlight_line_by_name(tok, "sh", line, len,
                                                 in_block_comment, out_in_block_comment, out_spans, max_spans);
    }
    return 0u;
}

