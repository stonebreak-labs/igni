/*
 * tools/igni_index_analyze.h — Real Pure-C11 Static Analysis Engine for `igni index`
 *
 * Subcommands:
 *   igni index refs <symbol> [dir] [--limit <N>] [--json]
 *   igni index callers <fn> [dir] [--depth <N>] [--limit <N>] [--json]
 *   igni index callees <fn> [dir] [--depth <N>] [--limit <N>] [--json]
 *   igni index signals [query] [dir] [--limit <N>] [--json]
 *   igni index includes <file-or-dir> [--depth <N>] [--json]
 *
 * Single-pass C11 tokenizer + FNV-1a symbol table (0 external deps, < 15 ms).
 */
#ifndef IGNI_INDEX_ANALYZE_H
#define IGNI_INDEX_ANALYZE_H

/* ==================== FNV-1a Open-Addressed String Set / Map ==================== */

typedef struct {
    uint32_t *keys; /* arena offsets (0 = empty) */
    uint32_t *vals; /* optional payload (e.g., def idx + 1) */
    size_t    cap;
    size_t    cnt;
} an_map_t;

static uint64_t an_hash_n(const char *s, size_t n) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0u; i < n; i++) {
        h ^= (uint64_t)(unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h ? h : 1u;
}

static bool an_map_grow(an_map_t *m, const idx_arena_t *a, size_t ncap) {
    uint32_t *nk = (uint32_t *)calloc(ncap, sizeof(uint32_t));
    uint32_t *nv = (uint32_t *)calloc(ncap, sizeof(uint32_t));
    if (!nk || !nv) { free(nk); free(nv); return false; }
    size_t mask = ncap - 1u;
    for (size_t i = 0u; i < m->cap; i++) {
        if (!m->keys[i]) continue;
        const char *ks = arena_str(a, m->keys[i]);
        size_t pos = (size_t)an_hash_n(ks, strlen(ks)) & mask;
        while (nk[pos]) pos = (pos + 1u) & mask;
        nk[pos] = m->keys[i];
        nv[pos] = m->vals[i];
    }
    free(m->keys); free(m->vals);
    m->keys = nk; m->vals = nv; m->cap = ncap;
    return true;
}

static uint32_t an_map_get_n(const an_map_t *m, const idx_arena_t *a, const char *s, size_t n) {
    if (!m->cap || n == 0u) return 0u;
    size_t mask = m->cap - 1u;
    size_t pos = (size_t)an_hash_n(s, n) & mask;
    while (m->keys[pos]) {
        const char *ks = arena_str(a, m->keys[pos]);
        if (str_eq_n(s, n, ks)) return m->vals[pos];
        pos = (pos + 1u) & mask;
    }
    return 0u;
}

static void an_map_put(an_map_t *m, const idx_arena_t *a, uint32_t key_off, uint32_t val) {
    if (!key_off) return;
    if ((m->cnt + 1u) * 10u >= m->cap * 7u) {
        if (!an_map_grow(m, a, m->cap ? m->cap * 2u : 1024u)) return;
    }
    const char *ks = arena_str(a, key_off);
    size_t kl = strlen(ks);
    size_t mask = m->cap - 1u;
    size_t pos = (size_t)an_hash_n(ks, kl) & mask;
    while (m->keys[pos]) {
        if (str_eq_n(ks, kl, arena_str(a, m->keys[pos]))) {
            if (val) m->vals[pos] = val;
            return;
        }
        pos = (pos + 1u) & mask;
    }
    m->keys[pos] = key_off;
    m->vals[pos] = val;
    m->cnt++;
}

static void an_map_free(an_map_t *m) {
    free(m->keys); free(m->vals);
    memset(m, 0, sizeof(*m));
}

/* ==================== Static Analysis Records ==================== */

enum {
    AN_ROLE_DEF = 0, AN_ROLE_PROTO, AN_ROLE_CALL, AN_ROLE_CALLBACK,
    AN_ROLE_FIELD_WRITE, AN_ROLE_FIELD_READ, AN_ROLE_TYPE, AN_ROLE_IDENT
};

static const char *an_role_name(uint8_t r) {
    return nth_nul_str("def\0proto\0call\0callback\0field_write\0field_read\0type\0ident\0", r, "ident");
}

enum { AN_SIG_CREATE = 0, AN_SIG_READ, AN_SIG_WRITE, AN_SIG_BIND };

static const char *an_sig_op_name(uint8_t op) {
    return nth_nul_str("create\0read\0write\0bind\0", op, "bind");
}

typedef struct {
    uint8_t  role;
    uint32_t file_off, line, fn_off, snippet_off;
} an_ref_t;

typedef struct {
    uint32_t name_off, file_off, start_line, end_line;
    bool     is_proto, is_static;
} an_fndef_t;

typedef struct {
    uint32_t caller_off, callee_off, file_off, line, snippet_off;
    uint8_t  via; /* 0 = call, 1 = callback_cand */
} an_edge_t;

typedef struct {
    uint32_t sig_off, file_off, fn_off, line, snippet_off;
    uint8_t  op;
} an_sigev_t;

typedef struct {
    uint32_t file_off, target_off, line;
    bool     is_system;
} an_inc_t;

typedef struct {
    idx_arena_t arena;
    char       *io_buf;
    size_t      io_cap;
    an_map_t    fn_defs;   /* fn_name -> fndef idx + 1 */
    an_fndef_t *fndefs;    size_t fndef_cnt, fndef_cap;
    an_ref_t   *refs;      size_t ref_cnt, ref_cap;
    an_edge_t  *edges;     size_t edge_cnt, edge_cap;
    an_sigev_t *sigevs;    size_t sigev_cnt, sigev_cap;
    an_inc_t   *incs;      size_t inc_cnt, inc_cap;
    uint32_t   *files;     size_t file_cnt, file_cap;
    const char *query;
    size_t      query_len;
    bool        query_member_only;
    bool        query_literal;
    uint8_t     want_mode; /* 0=refs, 1=graph, 2=signals, 3=includes */
} an_db_t;

static bool an_db_init(an_db_t *db, uint8_t want_mode) {
    memset(db, 0, sizeof(*db));
    db->want_mode = want_mode;
    return arena_init(&db->arena, 65536u);
}

static void an_db_free(an_db_t *db) {
    free(db->arena.data); free(db->io_buf);
    an_map_free(&db->fn_defs);
    free(db->fndefs); free(db->refs); free(db->edges);
    free(db->sigevs); free(db->incs); free(db->files);
    memset(db, 0, sizeof(*db));
}

static bool an_read_file(an_db_t *db, const char *path, size_t *out_len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { close(fd); return false; }
    size_t sz = (st.st_size > 0) ? (size_t)st.st_size : 0u;
    if (sz + 1u > db->io_cap) {
        size_t nc = db->io_cap ? db->io_cap * 2u : 131072u;
        while (nc < sz + 1u) nc *= 2u;
        char *nb = (char *)realloc(db->io_buf, nc);
        if (!nb) { close(fd); return false; }
        db->io_buf = nb; db->io_cap = nc;
    }
    size_t got = 0u;
    while (got < sz) {
        ssize_t r = read(fd, db->io_buf + got, sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    db->io_buf[got] = '\0';
    *out_len = got;
    return true;
}

static uint32_t an_snippet(an_db_t *db, const char *buf, size_t len, size_t ls) {
    size_t s = ls;
    while (s < len && (buf[s] == ' ' || buf[s] == '\t' || buf[s] == '\r')) s++;
    size_t e = s;
    while (e < len && buf[e] != '\n' && buf[e] != '\r') e++;
    while (e > s && (buf[e - 1u] == ' ' || buf[e - 1u] == '\t')) e--;
    if (e - s > 140u) e = s + 140u;
    return arena_add_n(&db->arena, buf + s, e - s);
}

static void an_add_ref(an_db_t *db, uint8_t role, uint32_t file_off, uint32_t line,
                       uint32_t fn_off, uint32_t snip_off) {
    if (db->ref_cnt >= 16384u) return;
    if (!vec_grow((void **)&db->refs, &db->ref_cap, db->ref_cnt, sizeof(an_ref_t))) return;
    db->refs[db->ref_cnt++] = (an_ref_t){ role, file_off, line, fn_off, snip_off };
}

static void an_add_edge(an_db_t *db, uint32_t caller_off, uint32_t callee_off,
                        uint32_t file_off, uint32_t line, uint32_t snip_off, uint8_t via) {
    if (!caller_off || !callee_off || db->edge_cnt >= 262144u) return;
    if (!vec_grow((void **)&db->edges, &db->edge_cap, db->edge_cnt, sizeof(an_edge_t))) return;
    db->edges[db->edge_cnt++] = (an_edge_t){ caller_off, callee_off, file_off, line, snip_off, via };
}

static void an_add_fndef(an_db_t *db, uint32_t name_off, uint32_t file_off,
                         uint32_t start_line, uint32_t end_line, bool is_proto, bool is_static) {
    if (!name_off) return;
    if (!vec_grow((void **)&db->fndefs, &db->fndef_cap, db->fndef_cnt, sizeof(an_fndef_t))) return;
    uint32_t idx = (uint32_t)db->fndef_cnt;
    db->fndefs[db->fndef_cnt++] = (an_fndef_t){ name_off, file_off, start_line, end_line, is_proto, is_static };
    const char *nm = arena_str(&db->arena, name_off);
    uint32_t prev = an_map_get_n(&db->fn_defs, &db->arena, nm, strlen(nm));
    if (prev == 0u || (!is_proto && db->fndefs[prev - 1u].is_proto)) {
        an_map_put(&db->fn_defs, &db->arena, name_off, idx + 1u);
    }
}

static void an_add_sigev(an_db_t *db, const char *expr, size_t elen, uint8_t op,
                         uint32_t file_off, uint32_t fn_off, uint32_t line, uint32_t snip_off) {
    while (elen > 0u && (*expr == ' ' || *expr == '\t' || *expr == '\n' || *expr == '\r' ||
                         *expr == '&' || *expr == '(')) { expr++; elen--; }
    while (elen > 0u && (expr[elen - 1u] == ' ' || expr[elen - 1u] == '\t' ||
                         expr[elen - 1u] == '\n' || expr[elen - 1u] == '\r' || expr[elen - 1u] == ')')) elen--;
    if (elen == 0u || elen > 96u) return;
    if (!idx_is_id_start((unsigned char)expr[0])) return;
    char norm[104];
    size_t w = 0u;
    for (size_t i = 0u; i < elen && w + 1u < sizeof(norm); i++) {
        if (expr[i] == ' ' || expr[i] == '\t' || expr[i] == '\n' || expr[i] == '\r') continue;
        norm[w++] = expr[i];
    }
    if (w >= 4u && memcmp(norm + w - 4u, ".sig", 4u) == 0) w -= 4u;
    norm[w] = '\0';
    if (w == 0u || str_eq_n(norm, w, "IG_SIG_NULL") || str_eq_n(norm, w, "NULL")) return;
    if (db->query && db->query_len > 0u &&
        !ci_contains_n(norm, w, db->query, db->query_len, ascii_lo((unsigned char)db->query[0]))) return;
    if (db->sigev_cnt >= 32768u) return;
    if (!vec_grow((void **)&db->sigevs, &db->sigev_cap, db->sigev_cnt, sizeof(an_sigev_t))) return;
    db->sigevs[db->sigev_cnt++] = (an_sigev_t){ arena_add_n(&db->arena, norm, w), file_off, fn_off, line, snip_off, op };
}

/* ==================== Signal Expression Extraction Helpers ==================== */

static bool an_extract_arg(const char *buf, size_t len, size_t lparen, int arg_idx,
                           const char **out_s, size_t *out_len) {
    if (lparen >= len || buf[lparen] != '(') return false;
    size_t i = lparen + 1u;
    int depth = 0, cur_arg = 0;
    size_t arg_start = i;
    while (i < len) {
        char c = buf[i];
        if (c == '"' || c == '\'') {
            char q = c; i++;
            while (i < len && buf[i] != q) { if (buf[i] == '\\' && i + 1u < len) i += 2u; else i++; }
            if (i < len) i++;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') depth++;
        else if (c == ')' || c == ']' || c == '}') {
            if (depth == 0) {
                if (cur_arg == arg_idx) { *out_s = buf + arg_start; *out_len = i - arg_start; return true; }
                return false;
            }
            depth--;
        } else if (c == ',' && depth == 0) {
            if (cur_arg == arg_idx) { *out_s = buf + arg_start; *out_len = i - arg_start; return true; }
            cur_arg++;
            arg_start = i + 1u;
        }
        i++;
    }
    return false;
}

static bool an_extract_lhs_before_eq(const char *buf, size_t line_start, size_t call_pos,
                                     const char **out_s, size_t *out_len) {
    size_t p = call_pos;
    while (p > line_start && (buf[p - 1u] == ' ' || buf[p - 1u] == '\t')) p--;
    if (p <= line_start || buf[p - 1u] != '=') return false;
    p--;
    if (p > line_start && (buf[p - 1u] == '=' || buf[p - 1u] == '!' || buf[p - 1u] == '<' || buf[p - 1u] == '>'))
        return false;
    while (p > line_start && (buf[p - 1u] == ' ' || buf[p - 1u] == '\t')) p--;
    size_t end = p;
    while (p > line_start) {
        unsigned char c = (unsigned char)buf[p - 1u];
        if (idx_is_id_cont(c) || c == '.' || c == '>' || c == '-' || c == '[' || c == ']') p--;
        else break;
    }
    if (end <= p) return false;
    *out_s = buf + p; *out_len = end - p;
    return true;
}

static bool an_is_sig_creator(const char *id, size_t n) {
    return (n > 7u && memcmp(id, "ig_sig_", 7u) == 0 && !ci_contains_n(id, n, "get", 3u, 'g') &&
            !ci_contains_n(id, n, "set", 3u, 's') && !ci_contains_n(id, n, "update", 6u, 'u') &&
            !ci_contains_n(id, n, "is_null", 7u, 'i') && !ci_contains_n(id, n, "destroy", 7u, 'd')) ||
           (n > 8u && memcmp(id, "ig_tsig_", 8u) == 0) ||
           (n > 8u && memcmp(id, "ig_memo_", 8u) == 0) ||
           (n > 9u && memcmp(id, "ig_tmemo_", 9u) == 0);
}

static bool an_is_sig_reader(const char *id, size_t n) {
    return str_eq_n(id, n, "ig_get") || (n >= 10u && memcmp(id, "ig_sig_get", 10u) == 0);
}

static bool an_is_sig_writer(const char *id, size_t n) {
    return str_eq_n(id, n, "ig_set") || (n >= 10u && memcmp(id, "ig_sig_set", 10u) == 0) ||
           (n >= 13u && memcmp(id, "ig_sig_update", 13u) == 0);
}

static bool an_is_sig_bind_field(const char *id, size_t n) {
    static const char k_f[] =
        "|open|value|checked|selected|active|visible_sig|label_sig|tone_sig|accent_sig|"
        "animate_sig|image_sig|error_sig|value_sig|suppress_sig|buffered_sig|disabled_sig|";
    return word_in_pipe_list(k_f, id, n);
}

static bool an_is_sig_bind_macro(const char *id, size_t n, int *arg_idx) {
    if (str_eq_n(id, n, "IG_SHOW") || str_eq_n(id, n, "SHOW") ||
        str_eq_n(id, n, "IG_SWITCH") || str_eq_n(id, n, "SWITCH") ||
        str_eq_n(id, n, "IG_TEXT_BIND") || str_eq_n(id, n, "TEXT_BIND") ||
        str_eq_n(id, n, "IG_REACTIVE_SLOT") || str_eq_n(id, n, "REACTIVE_SLOT")) {
        *arg_idx = 0; return true;
    }
    if (str_eq_n(id, n, "ig_show") || str_eq_n(id, n, "ig_build_text_bind")) { *arg_idx = 2; return true; }
    return false;
}

/* ==================== Core Single-Pass C11 Analyzer ==================== */

static bool an_scan_file(an_db_t *db, const char *path) {
    size_t len = 0u;
    if (!an_read_file(db, path, &len)) return false;
    const char *buf = db->io_buf;
    uint32_t file_off = arena_add(&db->arena, path);
    if (vec_grow((void **)&db->files, &db->file_cap, db->file_cnt, sizeof(uint32_t)))
        db->files[db->file_cnt++] = file_off;

    uint32_t line = 1u;
    size_t line_start = 0u;
    bool at_line_start = true;
    int brace_depth = 0, paren_depth = 0, extern_c_depth = 0, pp_stack[32], pp_sp = 0;
    decl_state_t d;
    memset(&d, 0, sizeof(d));
    bool in_type = false, type_closed = false, in_func = false, fn_static = false;
    uint32_t fn_name_off = 0u, fn_start = 0u, top_var_off = 0u;
    char prev_punct = 0; /* '.', '>', '=', ',', '(', etc. */
    bool prev_was_arrow = false;

    for (size_t i = 0u; i < len; ) {
        unsigned char c = (unsigned char)buf[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            i++; while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
            continue;
        }
        if (c == '\n') { line++; i++; line_start = i; at_line_start = true; continue; }

        /* Skip line & block comments completely */
        if (c == '/' && i + 1u < len) {
            if (buf[i + 1u] == '/') {
                i += 2u;
                while (i < len) {
                    const char *nl = (const char *)memchr(buf + i, '\n', len - i);
                    if (!nl) { i = len; break; }
                    size_t pos = (size_t)(nl - buf);
                    if (pos > i && buf[pos - 1u] == '\\') { line++; i = pos + 1u; line_start = i; }
                    else { i = pos; break; }
                }
                continue;
            }
            if (buf[i + 1u] == '*') {
                i += 2u;
                while (i < len) {
                    if (buf[i] == '\n') { line++; i++; line_start = i; }
                    else if (buf[i] == '*' && i + 1u < len && buf[i + 1u] == '/') { i += 2u; break; }
                    else i++;
                }
                continue;
            }
        }

        /* Preprocessor directives: #include, #define, #if/#else/#endif */
        if (c == '#' && at_line_start) {
            at_line_start = false;
            uint32_t pp_line = line; size_t pp_ls = line_start;
            i++; while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
            size_t ds = i; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
            size_t dl = i - ds;

            if (str_eq_n(buf + ds, dl, "if") || str_eq_n(buf + ds, dl, "ifdef") || str_eq_n(buf + ds, dl, "ifndef")) {
                if (pp_sp < 32) pp_stack[pp_sp++] = brace_depth;
            } else if (str_eq_n(buf + ds, dl, "else") || str_eq_n(buf + ds, dl, "elif")) {
                if (pp_sp > 0 && pp_stack[pp_sp - 1] > 0 && brace_depth != pp_stack[pp_sp - 1])
                    brace_depth = pp_stack[pp_sp - 1];
            } else if (str_eq_n(buf + ds, dl, "endif")) {
                if (pp_sp > 0) pp_sp--;
            } else if (db->want_mode == 3u && str_eq_n(buf + ds, dl, "include")) {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
                if (i < len && (buf[i] == '"' || buf[i] == '<')) {
                    bool is_sys = (buf[i] == '<');
                    char endc = is_sys ? '>' : '"';
                    i++; size_t ts = i;
                    while (i < len && buf[i] != endc && buf[i] != '\n') i++;
                    if (i > ts && vec_grow((void **)&db->incs, &db->inc_cap, db->inc_cnt, sizeof(an_inc_t))) {
                        db->incs[db->inc_cnt++] = (an_inc_t){
                            file_off, arena_add_n(&db->arena, buf + ts, i - ts), pp_line, is_sys
                        };
                    }
                }
            } else if (db->want_mode == 0u && !db->query_literal && !db->query_member_only &&
                       str_eq_n(buf + ds, dl, "define")) {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
                size_t ms = i; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
                if (i - ms == db->query_len && memcmp(buf + ms, db->query, db->query_len) == 0) {
                    an_add_ref(db, AN_ROLE_DEF, file_off, pp_line, 0u, an_snippet(db, buf, len, pp_ls));
                }
            }
            while (i < len) {
                if (buf[i] == '\\' && i + 1u < len && buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; }
                else if (buf[i] == '\\' && i + 2u < len && buf[i + 1u] == '\r' && buf[i + 2u] == '\n') { line++; i += 3u; line_start = i; }
                else if (buf[i] == '\n') break;
                else i++;
            }
            continue;
        }
        at_line_start = false;
        if (db->want_mode == 3u) { i++; continue; } /* includes-only fast path */

        /* String literals */
        if (c == '"') {
            uint32_t sline = line; size_t sls = line_start;
            i++; size_t rs = i;
            while (i < len && buf[i] != '"') {
                if (buf[i] == '\\' && i + 1u < len) {
                    if (buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; } else i += 2u;
                } else if (buf[i] == '\n') { line++; i++; line_start = i; }
                else i++;
            }
            size_t rlen = i - rs;
            if (i < len && buf[i] == '"') i++;
            if (brace_depth == 0 && d.is_extern && rlen == 1u && buf[rs] == 'C') d.extern_c = true;
            if (db->want_mode == 0u && db->query_literal && rlen == db->query_len &&
                memcmp(buf + rs, db->query, db->query_len) == 0) {
                an_add_ref(db, AN_ROLE_IDENT, file_off, sline, in_func ? fn_name_off : top_var_off,
                           an_snippet(db, buf, len, sls));
            }
            prev_punct = '"'; prev_was_arrow = false;
            continue;
        }
        if (c == '\'') {
            i++;
            while (i < len && buf[i] != '\'') {
                if (buf[i] == '\\' && i + 1u < len) {
                    if (buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; } else i += 2u;
                } else if (buf[i] == '\n') { line++; i++; line_start = i; break; }
                else i++;
            }
            if (i < len && buf[i] == '\'') i++;
            prev_punct = '\''; prev_was_arrow = false;
            continue;
        }
        if (c >= '0' && c <= '9') {
            i++; while (i < len && (idx_is_id_cont((unsigned char)buf[i]) || buf[i] == '.')) i++;
            prev_punct = '0'; prev_was_arrow = false;
            continue;
        }

        /* Identifiers */
        if (idx_is_id_start(c)) {
            uint32_t iline = line; size_t ils = line_start, ist = i;
            i++; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
            size_t ilen = i - ist; const char *id = buf + ist;
            if (db->want_mode == 0u && brace_depth > 0 &&
                (db->query_literal || ilen != db->query_len || c != (unsigned char)db->query[0])) {
                prev_punct = 'I'; prev_was_arrow = false;
                continue;
            }
            size_t pk = i; while (pk < len && (buf[pk] == ' ' || buf[pk] == '\t')) pk++;
            char nch = (pk < len) ? buf[pk] : '\0';
            char nch2 = (pk + 1u < len) ? buf[pk + 1u] : '\0';
            bool is_member = (prev_punct == '.' || prev_was_arrow);
            bool is_call = (nch == '(' && !is_member && !is_c_non_fn_keyword(id, ilen));

            if (brace_depth == 0) {
                if (d.start_line == 0u) d.start_line = iline;
                if (type_closed && !d.has_eq) {
                    if (db->want_mode == 0u && !db->query_literal && !db->query_member_only &&
                        ilen == db->query_len && memcmp(id, db->query, db->query_len) == 0) {
                        an_add_ref(db, AN_ROLE_DEF, file_off, iline, 0u, an_snippet(db, buf, len, ils));
                    }
                } else if (paren_depth == 0) {
                    if (str_eq_n(id, ilen, "static"))       d.is_static = true;
                    else if (str_eq_n(id, ilen, "typedef")) d.is_typedef = true;
                    else if (str_eq_n(id, ilen, "extern"))  d.is_extern = true;
                    else if (str_eq_n(id, ilen, "struct") && !d.has_eq) { d.tag_kind = KIND_STRUCT; d.expect_tag = true; }
                    else if (str_eq_n(id, ilen, "enum")   && !d.has_eq) { d.tag_kind = KIND_ENUM;   d.expect_tag = true; }
                    else if (str_eq_n(id, ilen, "union")  && !d.has_eq) { d.tag_kind = KIND_UNION;  d.expect_tag = true; }
                    else if (d.expect_tag) {
                        copy_trunc(d.tag_name, sizeof(d.tag_name), id, ilen);
                        d.expect_tag = false;
                        if (db->want_mode == 0u && !db->query_literal && !db->query_member_only &&
                            ilen == db->query_len && memcmp(id, db->query, db->query_len) == 0 && nch == '{') {
                            an_add_ref(db, AN_ROLE_DEF, file_off, iline, 0u, an_snippet(db, buf, len, ils));
                        }
                    }
                    copy_trunc(d.last_id, sizeof(d.last_id), id, ilen);
                    d.last_id_len = strlen(d.last_id); d.last_id_line = iline;
                }
            }

            /* Mode 0: Semantic references */
            if (db->want_mode == 0u && !db->query_literal && ilen == db->query_len &&
                memcmp(id, db->query, db->query_len) == 0) {
                bool skip_top_decl = (brace_depth == 0 && paren_depth == 0 && !d.has_eq &&
                                      (is_call || type_closed || (d.tag_kind && nch == '{')));
                if (!skip_top_decl && (!db->query_member_only || is_member)) {
                    uint8_t role = AN_ROLE_IDENT;
                    if (is_member) {
                        bool wr = (nch == '=' && nch2 != '=') ||
                                  ((nch == '+' || nch == '-' || nch == '|' || nch == '&' || nch == '^') && nch2 == '=') ||
                                  (nch == '+' && nch2 == '+') || (nch == '-' && nch2 == '-');
                        role = wr ? AN_ROLE_FIELD_WRITE : AN_ROLE_FIELD_READ;
                    } else if (is_call) {
                        role = AN_ROLE_CALL;
                    } else if ((prev_punct == ',' || prev_punct == '(' || prev_punct == '=') &&
                               (nch == ',' || nch == ')' || nch == '}' || nch == ';')) {
                        role = AN_ROLE_CALLBACK;
                    } else if (nch == '*' || idx_is_id_start((unsigned char)nch)) {
                        role = AN_ROLE_TYPE;
                    }
                    an_add_ref(db, role, file_off, iline, in_func ? fn_name_off : top_var_off,
                               an_snippet(db, buf, len, ils));
                }
            }

            /* Mode 1: Call graph (direct calls + callback candidates resolved via fn_defs) */
            if (db->want_mode == 1u && brace_depth > 0 && !is_member) {
                uint32_t caller = in_func ? fn_name_off : top_var_off;
                if (caller && is_call) {
                    an_add_edge(db, caller, arena_add_n(&db->arena, id, ilen),
                                file_off, iline, an_snippet(db, buf, len, ils), 0u);
                } else if (caller && !is_c_non_fn_keyword(id, ilen) &&
                           (prev_punct == ',' || prev_punct == '(' || prev_punct == '=' || prev_punct == '&') &&
                           (nch == ',' || nch == ')' || nch == '}' || nch == ';')) {
                    an_add_edge(db, caller, arena_add_n(&db->arena, id, ilen),
                                file_off, iline, an_snippet(db, buf, len, ils), 1u);
                }
            }

            /* Mode 2: Reactive signal dataflow */
            if (db->want_mode == 2u && brace_depth > 0) {
                uint32_t owner_fn = in_func ? fn_name_off : top_var_off;
                int bm_arg = -1;
                if (is_call && an_is_sig_creator(id, ilen)) {
                    const char *lhs = NULL; size_t lhsl = 0u;
                    if (an_extract_lhs_before_eq(buf, ils, ist, &lhs, &lhsl)) {
                        an_add_sigev(db, lhs, lhsl, AN_SIG_CREATE, file_off, owner_fn, iline,
                                     an_snippet(db, buf, len, ils));
                    }
                } else if (is_call && an_is_sig_reader(id, ilen)) {
                    const char *arg = NULL; size_t argl = 0u;
                    if (an_extract_arg(buf, len, pk, 1, &arg, &argl)) {
                        an_add_sigev(db, arg, argl, AN_SIG_READ, file_off, owner_fn, iline,
                                     an_snippet(db, buf, len, ils));
                    }
                } else if (is_call && an_is_sig_writer(id, ilen)) {
                    const char *arg = NULL; size_t argl = 0u;
                    if (an_extract_arg(buf, len, pk, 1, &arg, &argl)) {
                        an_add_sigev(db, arg, argl, AN_SIG_WRITE, file_off, owner_fn, iline,
                                     an_snippet(db, buf, len, ils));
                    }
                } else if (is_call && an_is_sig_bind_macro(id, ilen, &bm_arg)) {
                    const char *arg = NULL; size_t argl = 0u;
                    if (an_extract_arg(buf, len, pk, bm_arg, &arg, &argl)) {
                        an_add_sigev(db, arg, argl, AN_SIG_BIND, file_off, owner_fn, iline,
                                     an_snippet(db, buf, len, ils));
                    }
                } else if (prev_punct == '.' && nch == '=' && nch2 != '=' && an_is_sig_bind_field(id, ilen)) {
                    size_t vs = pk + 1u;
                    while (vs < len && (buf[vs] == ' ' || buf[vs] == '\t')) vs++;
                    size_t ve = vs;
                    while (ve < len && buf[ve] != ',' && buf[ve] != '}' && buf[ve] != ')' && buf[ve] != ';') ve++;
                    if (ve > vs) {
                        an_add_sigev(db, buf + vs, ve - vs, AN_SIG_BIND, file_off, owner_fn, iline,
                                     an_snippet(db, buf, len, ils));
                    }
                }
            }

            prev_punct = 'I'; prev_was_arrow = false;
            continue;
        }

        /* Punctuation & structural braces */
        if (c == '-' && i + 1u < len && buf[i + 1u] == '>') {
            prev_punct = '>'; prev_was_arrow = true; i += 2u; continue;
        }
        prev_was_arrow = false;
        prev_punct = (char)c;

        if (c == '(') {
            if (brace_depth == 0 && paren_depth == 0 && !d.has_eq && !d.is_typedef &&
                d.last_id_len > 0u && !is_c_non_fn_keyword(d.last_id, d.last_id_len)) {
                memcpy(d.cand_fn, d.last_id, d.last_id_len + 1u);
                d.cand_ready = false;
            }
            paren_depth++; d.expect_tag = false;
        } else if (c == ')') {
            if (paren_depth > 0) paren_depth--;
            if (brace_depth == 0 && paren_depth == 0 && d.cand_fn[0]) d.cand_ready = true;
        } else if (c == '{') {
            d.expect_tag = false;
            if (brace_depth == 0 && d.extern_c) { extern_c_depth++; memset(&d, 0, sizeof(d)); i++; continue; }
            if (brace_depth == 0) {
                if (!d.has_eq && !d.is_typedef && d.cand_ready && d.cand_fn[0]) {
                    in_func = true; fn_name_off = arena_add(&db->arena, d.cand_fn);
                    fn_start = d.start_line ? d.start_line : d.last_id_line;
                    fn_static = d.is_static;
                } else if (d.has_eq && d.last_id_len > 0u) {
                    top_var_off = arena_add(&db->arena, d.last_id);
                } else if (!d.has_eq && d.tag_kind != 0u) {
                    in_type = true; type_closed = false;
                }
            }
            brace_depth++;
        } else if (c == '}') {
            if (brace_depth == 0 && extern_c_depth > 0) { extern_c_depth--; i++; continue; }
            if (brace_depth > 0) brace_depth--;
            if (brace_depth == 0) {
                if (in_func) {
                    an_add_fndef(db, fn_name_off, file_off, fn_start, line, false, fn_static);
                    if (db->want_mode == 0u && !db->query_literal && !db->query_member_only) {
                        const char *fn = arena_str(&db->arena, fn_name_off);
                        if (strlen(fn) == db->query_len && memcmp(fn, db->query, db->query_len) == 0) {
                            an_add_ref(db, AN_ROLE_DEF, file_off, fn_start, fn_name_off,
                                       arena_add(&db->arena, fn));
                        }
                    }
                    in_func = false; fn_name_off = 0u; memset(&d, 0, sizeof(d));
                } else if (in_type) {
                    in_type = false; type_closed = true;
                } else {
                    top_var_off = 0u; memset(&d, 0, sizeof(d));
                }
            }
        } else if (c == ';') {
            if (brace_depth == 0) {
                if (!type_closed && !d.has_eq && !d.is_typedef && d.cand_ready && d.cand_fn[0] &&
                    !is_all_caps_macro(d.cand_fn)) {
                    uint32_t pno = arena_add(&db->arena, d.cand_fn);
                    an_add_fndef(db, pno, file_off, d.start_line ? d.start_line : d.last_id_line, line, true, d.is_static);
                    if (db->want_mode == 0u && !db->query_literal && !db->query_member_only &&
                        strlen(d.cand_fn) == db->query_len && memcmp(d.cand_fn, db->query, db->query_len) == 0) {
                        an_add_ref(db, AN_ROLE_PROTO, file_off, line, pno, an_snippet(db, buf, len, line_start));
                    }
                }
                type_closed = false; top_var_off = 0u; memset(&d, 0, sizeof(d));
            }
        } else if (c == '=') {
            if (brace_depth == 0 && paren_depth == 0) d.has_eq = true;
            d.expect_tag = false;
        }
        i++;
    }
    return true;
}

static bool an_collect_and_scan(an_db_t *db, const char *root) {
    struct stat st;
    if (stat(root, &st) != 0) { fprintf(stderr, "igni index: cannot access '%s'\n", root); return false; }
    path_list_t pl = {0};
    if (S_ISDIR(st.st_mode)) {
        walk_dir(root, (root[0] == '.' && root[1] == '\0'), &pl, 0);
        if (pl.cnt > 1u) qsort(pl.items, pl.cnt, sizeof(pl.items[0]), cmp_cstr_ptr);
    } else if (S_ISREG(st.st_mode)) path_list_push(&pl, root);
    for (size_t i = 0u; i < pl.cnt; i++) (void)an_scan_file(db, pl.items[i]);
    path_list_free(&pl);
    return true;
}

/* ==================== Query 1: `igni index refs` ==================== */

static const idx_arena_t *g_an_arena = NULL;

static int cmp_an_ref(const void *a, const void *b) {
    const an_ref_t *ra = (const an_ref_t *)a, *rb = (const an_ref_t *)b;
    if (ra->role != rb->role) return (int)ra->role - (int)rb->role;
    int fc = strcmp(arena_str(g_an_arena, ra->file_off), arena_str(g_an_arena, rb->file_off));
    if (fc != 0) return fc;
    return (ra->line < rb->line) ? -1 : (ra->line > rb->line ? 1 : 0);
}

static int run_refs(const char *raw_query, const char *root, bool json, uint32_t limit) {
    if (!raw_query || !raw_query[0]) { fprintf(stderr, "igni index refs: empty query\n"); return 2; }
    double t0 = idx_now_ms();
    an_db_t db;
    if (!an_db_init(&db, 0u)) return 1;
    const char *q = raw_query;
    size_t ql = strlen(q);
    if (q[0] == '.' && ql > 1u) { db.query_member_only = true; q++; ql--; }
    else if (q[0] == '-' && q[1] == '>' && ql > 2u) { db.query_member_only = true; q += 2; ql -= 2; }
    else if (q[0] == '"' && ql >= 2u && q[ql - 1u] == '"') { db.query_literal = true; q++; ql -= 2; }
    else if (q[0] == '#' && q[1] == '/') { db.query_literal = true; }
    db.query = q; db.query_len = ql;

    if (!an_collect_and_scan(&db, root)) { an_db_free(&db); return 1; }
    if (db.ref_cnt > 1u) {
        g_an_arena = &db.arena;
        qsort(db.refs, db.ref_cnt, sizeof(db.refs[0]), cmp_an_ref);
        g_an_arena = NULL;
    }
    size_t shown = db.ref_cnt < (size_t)limit ? db.ref_cnt : (size_t)limit;
    double scan_ms = idx_now_ms() - t0;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{'); json_kv_s("query", raw_query, false); json_kv_s("root", root, true);
    printf(",\"total\":%zu,\"shown\":%zu,\"scan_ms\":%.2f,\"refs\":[", db.ref_cnt, shown, scan_ms);
    for (size_t i = 0u; i < shown; i++) {
        const an_ref_t *r = &db.refs[i];
        if (i > 0u) putchar(',');
        putchar('{');
        json_kv_s("role", an_role_name(r->role), false);
        json_kv_s("file", arena_str(&db.arena, r->file_off), true);
        printf(",\"line\":%u", r->line);
        json_kv_s("fn", arena_str(&db.arena, r->fn_off), true);
        json_kv_s("snippet", arena_str(&db.arena, r->snippet_off), true);
        putchar('}');
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    an_db_free(&db);
    return 0;
}

/* ==================== Query 2 & 3: `callers` / `callees` ==================== */

typedef struct {
    uint32_t depth;
    uint32_t node_off, file_off, line, snip_off;
    uint8_t  via;
    bool     defined;
} an_cg_row_t;

static int run_callgraph(const char *target, const char *root, bool reverse,
                         uint32_t max_depth, bool json, uint32_t limit) {
    if (!target || !target[0]) { fprintf(stderr, "igni index %s: missing <fn>\n", reverse ? "callers" : "callees"); return 2; }
    if (max_depth < 1u) max_depth = 1u;
    if (max_depth > 6u) max_depth = 6u;
    double t0 = idx_now_ms();
    an_db_t db;
    if (!an_db_init(&db, 1u) || !an_collect_and_scan(&db, root)) { an_db_free(&db); return 1; }

    /* Filter callback candidates to ONLY known functions in fn_defs (or the queried target) */
    size_t keep = 0u;
    for (size_t i = 0u; i < db.edge_cnt; i++) {
        an_edge_t e = db.edges[i];
        if (e.via == 1u) {
            const char *ce = arena_str(&db.arena, e.callee_off);
            if (!an_map_get_n(&db.fn_defs, &db.arena, ce, strlen(ce)) && strcmp(ce, target) != 0) continue;
        }
        db.edges[keep++] = e;
    }
    db.edge_cnt = keep;

    an_map_t visited = {0}, seen_edge = {0};
    uint32_t *frontier = NULL; size_t fcnt = 0u, fcap = 0u;
    uint32_t root_off = arena_add(&db.arena, target);
    an_map_put(&visited, &db.arena, root_off, 1u);
    if (vec_grow((void **)&frontier, &fcap, fcnt, sizeof(uint32_t))) frontier[fcnt++] = root_off;

    an_cg_row_t *rows = NULL; size_t rcnt = 0u, rcap = 0u;
    for (uint32_t depth = 1u; depth <= max_depth && fcnt > 0u; depth++) {
        uint32_t *next_f = NULL; size_t nfcnt = 0u, nfcap = 0u;
        for (size_t fi = 0u; fi < fcnt; fi++) {
            const char *fstr = arena_str(&db.arena, frontier[fi]);
            for (size_t ei = 0u; ei < db.edge_cnt; ei++) {
                const an_edge_t *e = &db.edges[ei];
                const char *src = arena_str(&db.arena, reverse ? e->callee_off : e->caller_off);
                if (strcmp(src, fstr) != 0) continue;
                uint32_t dst_off = reverse ? e->caller_off : e->callee_off;
                const char *dst = arena_str(&db.arena, dst_off);
                char dedup[240];
                int dn = snprintf(dedup, sizeof(dedup), "%s|%s|%u|%u", dst, arena_str(&db.arena, e->file_off), e->line, e->via);
                if (dn > 0 && an_map_get_n(&seen_edge, &db.arena, dedup, (size_t)dn)) continue;
                if (dn > 0) an_map_put(&seen_edge, &db.arena, arena_add_n(&db.arena, dedup, (size_t)dn), 1u);

                bool defd = an_map_get_n(&db.fn_defs, &db.arena, dst, strlen(dst)) != 0u;
                if (rcnt < 4096u && vec_grow((void **)&rows, &rcap, rcnt, sizeof(an_cg_row_t))) {
                    rows[rcnt++] = (an_cg_row_t){ depth, dst_off, e->file_off, e->line, e->snippet_off, e->via, defd };
                }
                if (!an_map_get_n(&visited, &db.arena, dst, strlen(dst))) {
                    an_map_put(&visited, &db.arena, dst_off, 1u);
                    if (vec_grow((void **)&next_f, &nfcap, nfcnt, sizeof(uint32_t))) next_f[nfcnt++] = dst_off;
                }
            }
        }
        free(frontier); frontier = next_f; fcnt = nfcnt; fcap = nfcap;
    }
    free(frontier);
    an_map_free(&visited); an_map_free(&seen_edge);

    uint32_t def_idx = an_map_get_n(&db.fn_defs, &db.arena, target, strlen(target));
    size_t shown = rcnt < (size_t)limit ? rcnt : (size_t)limit;
    double scan_ms = idx_now_ms() - t0;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{');
    json_kv_s("fn", target, false);
    json_kv_s("root", root, true);
    if (def_idx) {
        const an_fndef_t *fd = &db.fndefs[def_idx - 1u];
        json_kv_s("def_file", arena_str(&db.arena, fd->file_off), true);
        printf(",\"def_line\":%u", fd->start_line);
    }
    printf(",\"depth\":%u,\"total\":%zu,\"shown\":%zu,\"scan_ms\":%.2f,\"%s\":[",
           max_depth, rcnt, shown, scan_ms, reverse ? "callers" : "callees");
    for (size_t i = 0u; i < shown; i++) {
        const an_cg_row_t *r = &rows[i];
        if (i > 0u) putchar(',');
        putchar('{');
        printf("\"depth\":%u", r->depth);
        json_kv_s(reverse ? "caller" : "callee", arena_str(&db.arena, r->node_off), true);
        json_kv_s("via", r->via == 0u ? "call" : "callback", true);
        if (!reverse) printf(",\"defined\":%s", r->defined ? "true" : "false");
        json_kv_s("file", arena_str(&db.arena, r->file_off), true);
        printf(",\"line\":%u", r->line);
        json_kv_s("snippet", arena_str(&db.arena, r->snip_off), true);
        putchar('}');
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    free(rows);
    an_db_free(&db);
    return 0;
}

/* ==================== Query 4: `igni index signals` ==================== */

typedef struct {
    uint32_t sig_off, creates, reads, writes, binds, first_file, first_line;
} an_sig_sum_t;

static int cmp_sig_sum(const void *a, const void *b) {
    const an_sig_sum_t *sa = (const an_sig_sum_t *)a, *sb = (const an_sig_sum_t *)b;
    uint32_t ta = sa->creates + sa->reads + sa->writes + sa->binds;
    uint32_t tb = sb->creates + sb->reads + sb->writes + sb->binds;
    if (ta != tb) return (tb > ta) ? 1 : -1;
    return strcmp(arena_str(g_an_arena, sa->sig_off), arena_str(g_an_arena, sb->sig_off));
}

static int run_signals(const char *query, const char *root, bool json, uint32_t limit) {
    double t0 = idx_now_ms();
    an_db_t db;
    if (!an_db_init(&db, 2u)) return 1;
    db.query = query; db.query_len = query ? strlen(query) : 0u;
    if (!an_collect_and_scan(&db, root)) { an_db_free(&db); return 1; }

    an_map_t smap = {0};
    an_sig_sum_t *sums = NULL; size_t scnt = 0u, scap = 0u;
    for (size_t i = 0u; i < db.sigev_cnt; i++) {
        const an_sigev_t *ev = &db.sigevs[i];
        const char *sn = arena_str(&db.arena, ev->sig_off);
        uint32_t idx = an_map_get_n(&smap, &db.arena, sn, strlen(sn));
        if (!idx) {
            if (!vec_grow((void **)&sums, &scap, scnt, sizeof(an_sig_sum_t))) continue;
            idx = (uint32_t)scnt + 1u;
            sums[scnt++] = (an_sig_sum_t){ ev->sig_off, 0u, 0u, 0u, 0u, ev->file_off, ev->line };
            an_map_put(&smap, &db.arena, ev->sig_off, idx);
        }
        an_sig_sum_t *s = &sums[idx - 1u];
        if (ev->op == AN_SIG_CREATE) s->creates++;
        else if (ev->op == AN_SIG_READ) s->reads++;
        else if (ev->op == AN_SIG_WRITE) s->writes++;
        else s->binds++;
    }
    if (scnt > 1u) {
        g_an_arena = &db.arena;
        qsort(sums, scnt, sizeof(sums[0]), cmp_sig_sum);
        g_an_arena = NULL;
    }
    double scan_ms = idx_now_ms() - t0;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{');
    json_kv_s("root", root, false);
    if (query && query[0]) json_kv_s("query", query, true);
    printf(",\"signals_count\":%zu,\"events_count\":%zu,\"scan_ms\":%.2f", scnt, db.sigev_cnt, scan_ms);
    if (query && query[0]) {
        size_t shown = db.sigev_cnt < (size_t)limit ? db.sigev_cnt : (size_t)limit;
        printf(",\"events\":[");
        for (size_t i = 0u; i < shown; i++) {
            const an_sigev_t *ev = &db.sigevs[i];
            if (i > 0u) putchar(',');
            putchar('{');
            json_kv_s("signal", arena_str(&db.arena, ev->sig_off), false);
            json_kv_s("op", an_sig_op_name(ev->op), true);
            json_kv_s("file", arena_str(&db.arena, ev->file_off), true);
            printf(",\"line\":%u", ev->line);
            json_kv_s("fn", arena_str(&db.arena, ev->fn_off), true);
            json_kv_s("snippet", arena_str(&db.arena, ev->snippet_off), true);
            putchar('}');
        }
        putchar(']');
    } else {
        size_t shown = scnt < (size_t)limit ? scnt : (size_t)limit;
        printf(",\"signals\":[");
        for (size_t i = 0u; i < shown; i++) {
            const an_sig_sum_t *s = &sums[i];
            if (i > 0u) putchar(',');
            putchar('{');
            json_kv_s("signal", arena_str(&db.arena, s->sig_off), false);
            printf(",\"creates\":%u,\"reads\":%u,\"writes\":%u,\"binds\":%u",
                   s->creates, s->reads, s->writes, s->binds);
            json_kv_s("file", arena_str(&db.arena, s->first_file), true);
            printf(",\"line\":%u}", s->first_line);
        }
        putchar(']');
    }
    printf("}\n");
    ig_toon_cap_end(&tcap);
    free(sums); an_map_free(&smap); an_db_free(&db);
    return 0;
}

/* ==================== Query 5: `igni index includes` ==================== */

static bool an_resolve_local_inc(const char *from_file, const char *target, char *out, size_t cap) {
    const char *sl = strrchr(from_file, '/');
    if (sl) {
        size_t dlen = (size_t)(sl - from_file);
        snprintf(out, cap, "%.*s/%s", (int)dlen, from_file, target);
        if (access(out, R_OK) == 0) return true;
        const char *p2 = sl;
        while (p2 > from_file && p2[-1] != '/') p2--;
        if (p2 > from_file) {
            snprintf(out, cap, "%.*s/%s", (int)(p2 - from_file - 1), from_file, target);
            if (access(out, R_OK) == 0) return true;
        }
    }
    snprintf(out, cap, "%s", target);
    return access(out, R_OK) == 0;
}

static int run_includes(const char *target, uint32_t max_depth, bool json) {
    if (!target || !target[0]) { fprintf(stderr, "igni index includes: missing <file-or-dir>\n"); return 2; }
    if (max_depth < 1u) max_depth = 1u;
    if (max_depth > 8u) max_depth = 8u;
    struct stat st;
    if (stat(target, &st) != 0) { fprintf(stderr, "igni index includes: cannot access '%s'\n", target); return 1; }
    double t0 = idx_now_ms();
    an_db_t db;
    if (!an_db_init(&db, 3u)) return 1;

    if (S_ISREG(st.st_mode)) {
        an_map_t seen = {0};
        uint32_t *q = NULL; size_t qh = 0u, qt = 0u, qcap = 0u;
        uint32_t *qd = NULL; size_t qdcap = 0u;
        uint32_t r_off = arena_add(&db.arena, target);
        an_map_put(&seen, &db.arena, r_off, 1u);
        if (vec_grow((void **)&q, &qcap, qt, sizeof(uint32_t)) &&
            vec_grow((void **)&qd, &qdcap, qt, sizeof(uint32_t))) {
            q[qt] = r_off; qd[qt++] = 0u;
        }
        while (qh < qt) {
            uint32_t foff = q[qh], dep = qd[qh++];
            const char *fpath = arena_str(&db.arena, foff);
            size_t before = db.inc_cnt;
            (void)an_scan_file(&db, fpath);
            if (dep + 1u >= max_depth) continue;
            for (size_t i = before; i < db.inc_cnt; i++) {
                if (db.incs[i].is_system) continue;
                char resolved[1024];
                if (an_resolve_local_inc(fpath, arena_str(&db.arena, db.incs[i].target_off), resolved, sizeof(resolved))) {
                    if (!an_map_get_n(&seen, &db.arena, resolved, strlen(resolved))) {
                        uint32_t noff = arena_add(&db.arena, resolved);
                        an_map_put(&seen, &db.arena, noff, 1u);
                        if (vec_grow((void **)&q, &qcap, qt, sizeof(uint32_t)) &&
                            vec_grow((void **)&qd, &qdcap, qt, sizeof(uint32_t))) {
                            q[qt] = noff; qd[qt++] = dep + 1u;
                        }
                    }
                }
            }
        }
        free(q); free(qd); an_map_free(&seen);
    } else {
        if (!an_collect_and_scan(&db, target)) { an_db_free(&db); return 1; }
    }
    double scan_ms = idx_now_ms() - t0;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{');
    json_kv_s("target", target, false);
    printf(",\"files\":%zu,\"edges\":%zu,\"scan_ms\":%.2f,\"includes\":[",
           db.file_cnt, db.inc_cnt, scan_ms);
    size_t lim = db.inc_cnt < 256u ? db.inc_cnt : 256u;
    for (size_t i = 0u; i < lim; i++) {
        const an_inc_t *e = &db.incs[i];
        if (i > 0u) putchar(',');
        putchar('{');
        json_kv_s("file", arena_str(&db.arena, e->file_off), false);
        json_kv_s("include", arena_str(&db.arena, e->target_off), true);
        printf(",\"system\":%s,\"line\":%u}", e->is_system ? "true" : "false", e->line);
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    an_db_free(&db);
    return 0;
}

#endif /* IGNI_INDEX_ANALYZE_H */
