/*
 * tools/igni_index.c — Sub-15ms Pure-C11 Codebase, Symbol, Route & UI-Label Indexer
 *
 * Zero external dependencies, zero daemon, single-pass C11 lexer/scanner.
 *   igni index [dir] [--json] [--max-lines <N>]
 *   igni index outline <file> [--json]
 *   igni index find <query> [dir] [--json] [--limit <N>]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "igni_cmds.h"
#include "igni_toon.h"
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ==================== Timing, Vector & String Arena ==================== */

static double idx_now_ms(void) { return ig_tool_now_ms(); }

static bool vec_grow(void **arr, size_t *cap, size_t cnt, size_t esz) {
    if (cnt < *cap) return true;
    size_t nc = *cap ? (*cap * 2u) : 32u;
    void *na = realloc(*arr, nc * esz);
    if (!na) return false;
    *arr = na;
    *cap = nc;
    return true;
}

typedef struct { char *data; size_t len, cap; } idx_arena_t;

static bool arena_init(idx_arena_t *a, size_t cap) {
    a->data = (char *)malloc(cap);
    if (!a->data) { a->len = a->cap = 0u; return false; }
    a->data[0] = '\0'; a->len = 1u; a->cap = cap;
    return true;
}

static uint32_t arena_add_n(idx_arena_t *a, const char *s, size_t n) {
    if (!s || n == 0u) return 0u;
    size_t need = a->len + n + 1u;
    if (need > a->cap) {
        size_t nc = a->cap ? a->cap * 2u : 4096u;
        while (nc < need) nc *= 2u;
        char *nd = (char *)realloc(a->data, nc);
        if (!nd) return 0u;
        a->data = nd; a->cap = nc;
    }
    uint32_t off = (uint32_t)a->len;
    for (size_t i = 0u; i < n; i++) a->data[off + i] = s[i] ? s[i] : ' ';
    a->data[off + n] = '\0';
    a->len += n + 1u;
    return off;
}

static uint32_t arena_add(idx_arena_t *a, const char *s) {
    return s ? arena_add_n(a, s, strlen(s)) : 0u;
}

static const char *arena_str(const idx_arena_t *a, uint32_t off) {
    return (a && a->data && off < a->len) ? (a->data + off) : "";
}

/* ==================== Safe RFC 8259 JSON Helpers ==================== */


static void json_kv_s(const char *k, const char *v, bool comma) {
    if (comma) putchar(',');
    printf("\"%s\":", k);
    json_str(v);
}

/* ==================== Fast Character & Classification Helpers ==================== */

static inline bool idx_is_id_start(unsigned char c) { return ((unsigned)(c | 0x20u) - (unsigned)'a') < 26u || c == '_'; }
static inline bool idx_is_id_cont(unsigned char c)  { return idx_is_id_start(c) || ((unsigned)c - (unsigned)'0') < 10u; }
static inline unsigned char ascii_lo(unsigned char c) { return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + 32u) : c; }
static inline bool str_eq_n(const char *s, size_t n, const char *lit) { return strlen(lit) == n && memcmp(s, lit, n) == 0; }

static bool ci_eq_n(const char *a, size_t an, const char *b, size_t bn) {
    if (an != bn) return false;
    for (size_t i = 0u; i < an; i++) if (ascii_lo((unsigned char)a[i]) != ascii_lo((unsigned char)b[i])) return false;
    return true;
}

static bool ci_contains_n(const char *hay, size_t hn, const char *ndl, size_t nn, unsigned char f_lo) {
    if (nn == 0u || nn > hn) return false;
    for (size_t i = 0u, lim = hn - nn; i <= lim; i++) {
        if (ascii_lo((unsigned char)hay[i]) == f_lo) {
            size_t j = 1u;
            while (j < nn && ascii_lo((unsigned char)hay[i + j]) == ascii_lo((unsigned char)ndl[j])) j++;
            if (j == nn) return true;
        }
    }
    return false;
}

static bool word_in_pipe_list(const char *list, const char *s, size_t n) {
    if (n == 0u || n > 34u) return false;
    char pat[40];
    pat[0] = '|'; memcpy(pat + 1u, s, n); pat[n + 1u] = '|'; pat[n + 2u] = '\0';
    return strstr(list, pat) != NULL;
}

static bool is_c_non_fn_keyword(const char *s, size_t n) {
    static const char k_kw[] =
        "|if|for|while|switch|return|sizeof|typeof|_Alignof|alignof|_Alignas|alignas|"
        "_Static_assert|static_assert|_Generic|__attribute__|__typeof__|__asm__|asm|"
        "__declspec|else|do|case|goto|typedef|struct|enum|union|defined|";
    return word_in_pipe_list(k_kw, s, n);
}

static bool is_widget_macro(const char *s, size_t n) {
    if (n < 3u || n > 32u || s[0] < 'A' || s[0] > 'Z') return false;
    if (n > 3u && s[0] == 'I' && s[1] == 'G' && s[2] == '_') {
        if (s[n - 1u] == '_' || (n >= 6u && memcmp(s, "IG_SH_", 6u) == 0)) return false;
        for (size_t i = 3u; i < n; i++) {
            unsigned char c = (unsigned char)s[i];
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
        }
        static const char k_non_w[] =
            "|IG_BATCH|IG_UNTRACK|IG_MOUNT|IG_INTO|IG_VIEW|IG_COMPONENT|IG_CALL_COMPONENT|"
            "IG_CONTAINER|IG_CALL_CONTAINER|IG_FROM_BP|IG_BELOW_BP|IG_UNTIL_BP|"
            "IG_CONTEXT_KEY|IG_AUTO_CONST|IG_FIT_CONST|IG_PX_CONST|IG_REM_CONST|"
            "IG_PCT_CONST|IG_FR_CONST|IG_GROW_CONST|IG_PAD_REM_CONST|"
            "IG_PAD_XY_REM_CONST|IG_PAD_TRBL_REM_CONST|IG_PAD_PX_CONST|"
            "IG_PP_CAT|IG_VER_STR|IG_STATIC_ASSERT|";
        return !word_in_pipe_list(k_non_w, s, n);
    }
    static const char k_short[] =
        "|ACCORDION|ACTION|ALERT|ARC_TEXT|AVATAR|BADGE|BOX|BREADCRUMBS|BUTTON|"
        "CANVAS_2D|CARD|CHART|CHAT_COMPOSER|CHAT_THREAD|CHECKBOX|CHIP_FLOW|"
        "CODE_BLOCK|CODE_EDITOR|COL|COLOR_PICKER|COMBOBOX|DATA_GRID|DATE_PICKER|"
        "DIVIDER|DND_LIST|DRAWER|EMPTY_STATE|FOR|FOR_SLICE|FORM_FIELD|GRID|"
        "HOVER_CARD|ICON|ICON_BUTTON|IMAGE|INLINE_EDIT|KV_ROW|LIST_ITEM|MATCH|"
        "MATCH_DEFAULT|MENU_BAR|MODAL|NAV_MENU|NUMBER_INPUT|POPOVER|PROGRESS_BAR|"
        "PROGRESS_RING|PROSE|RADIO_GROUP|REACTIVE_SLOT|RESOURCE_VIEW|ROUTER|ROW|"
        "SCROLL|SEGMENTED|SELECT|SHADER_CANVAS|SHADER_CANVAS_IN|SHADER_PLAYGROUND|"
        "SHADER_PLAYGROUND_EDITOR|SHADER_PLAYGROUND_EDITOR_IN|SHADER_PLAYGROUND_IN|"
        "SHELL_CMD|SHOW|SKELETON|SLIDER|SLIDER_V|SPACER|SPARKLINE|SPINNER|"
        "SPLIT_PANE|SWITCH|TABLE|TABS|TEXT|TEXTAREA|TEXT_BIND|TEXTFIELD|TEXT_SIG|"
        "TOGGLE|TOGGLE_SWITCH|TOOL_STEP|TREE|VGRID|VLIST|";
    return word_in_pipe_list(k_short, s, n);
}

static bool looks_like_hash_route(const char *s, size_t n) {
    if (n < 2u || n >= 96u || s[0] != '#' || s[1] != '/') return false;
    for (size_t i = 0u; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c <= ' ' || c == '%' || c == '"' || c == '\\' || c == '\'' || c == ',') return false;
    }
    return true;
}

/* ==================== Data Structures ==================== */

typedef enum { IDX_MODE_MAP = 0, IDX_MODE_OUTLINE, IDX_MODE_FIND } idx_mode_t;
enum {
    KIND_FUNCTION = 0, KIND_STRUCT, KIND_ENUM, KIND_UNION, KIND_TYPEDEF,
    KIND_MACRO, KIND_ROUTE, KIND_UI_LABEL, KIND_CALL, KIND_REFERENCE, KIND_PROTO
};

static const char *nth_nul_str(const char *tab, uint8_t idx, const char *fb) {
    const char *p = tab;
    for (uint8_t i = 0u; i < idx && *p; i++) p += strlen(p) + 1u;
    return *p ? p : fb;
}
static const char *kind_name(uint8_t k) {
    return nth_nul_str("function\0struct\0enum\0union\0typedef\0macro\0route\0ui_label\0call\0reference\0prototype\0", k, "symbol");
}

static bool is_all_caps_macro(const char *s) {
    bool has_alpha = false;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p >= 'a' && *p <= 'z') return false;
        if (*p >= 'A' && *p <= 'Z') has_alpha = true;
    }
    return has_alpha;
}
static const char *cat_name(uint8_t c) {
    return nth_nul_str("definition\0route\0ui_label\0reference\0", c, "reference");
}

typedef struct { uint32_t path_off, lines, functions, structs, widgets, routes; } idx_file_t;
typedef struct { uint8_t kind; uint32_t name_off, start_line, end_line; } idx_type_t;
typedef struct { uint32_t name_off, start_line, end_line, widget_start, widget_count; bool is_static, is_proto; } idx_fn_t;
typedef struct { uint32_t route_off, file_off, fn_off, line; } idx_route_t;
typedef struct { uint8_t kind; uint32_t name_off, file_off, fn_off, line; } idx_shader_t;
typedef struct {
    uint8_t  tier, category, kind;
    bool     is_static;
    uint32_t name_off, file_off, line, end_line, fn_off, fn_start, fn_end, widget_off, snippet_off;
} idx_match_t;

typedef struct {
    idx_mode_t    mode;
    idx_arena_t   arena;
    char         *io_buf;     size_t io_cap;
    idx_file_t   *files;      size_t file_cnt, file_cap;
    idx_type_t   *types;      size_t type_cnt, type_cap;
    idx_fn_t     *fns;        size_t fn_cnt, fn_cap;
    uint32_t     *fn_w_offs;  size_t fn_w_cnt, fn_w_cap;
    idx_route_t  *routes;     size_t route_cnt, route_cap;
    idx_shader_t *shaders;    size_t shader_cnt, shader_cap;
    const char   *query;      size_t query_len; unsigned char q0_lo;
    idx_match_t  *matches;    size_t match_cnt, match_cap;
    size_t        total_matches;
} idx_db_t;

static bool db_init(idx_db_t *db, idx_mode_t mode) {
    memset(db, 0, sizeof(*db));
    db->mode = mode;
    return arena_init(&db->arena, 32768u);
}

static void db_free(idx_db_t *db) {
    free(db->arena.data); free(db->io_buf); free(db->files); free(db->types);
    free(db->fns); free(db->fn_w_offs); free(db->routes); free(db->shaders); free(db->matches);
    memset(db, 0, sizeof(*db));
}

static void db_add_route(idx_db_t *db, const char *route, size_t rlen, uint32_t file_off, uint32_t line, uint32_t fn_off) {
    for (size_t i = db->route_cnt; i > 0u; i--) {
        const idx_route_t *prev = &db->routes[i - 1u];
        if (prev->file_off != file_off) break;
        if (prev->line == line && str_eq_n(route, rlen, arena_str(&db->arena, prev->route_off))) return;
    }
    if (!vec_grow((void **)&db->routes, &db->route_cap, db->route_cnt, sizeof(idx_route_t))) return;
    db->routes[db->route_cnt++] = (idx_route_t){ arena_add_n(&db->arena, route, rlen), file_off, fn_off, line };
}

static void db_add_shader(idx_db_t *db, uint8_t kind, const char *name, size_t nlen, uint32_t file_off, uint32_t line, uint32_t fn_off) {
    if (!vec_grow((void **)&db->shaders, &db->shader_cap, db->shader_cnt, sizeof(idx_shader_t))) return;
    db->shaders[db->shader_cnt++] = (idx_shader_t){ kind, arena_add_n(&db->arena, name, nlen), file_off, fn_off, line };
}

static void db_add_match(idx_db_t *db, const idx_match_t *m) {
    db->total_matches++;
    if ((db->match_cnt >= 8192u && m->tier >= 4u) || db->match_cnt >= 16384u) return;
    if (!vec_grow((void **)&db->matches, &db->match_cap, db->match_cnt, sizeof(idx_match_t))) return;
    db->matches[db->match_cnt++] = *m;
}

/* ==================== File Collector & Fast POSIX Reader ==================== */

typedef struct { char **items; size_t cnt, cap; } path_list_t;

static void path_list_free(path_list_t *pl) {
    for (size_t i = 0u; i < pl->cnt; i++) free(pl->items[i]);
    free(pl->items); memset(pl, 0, sizeof(*pl));
}

static void path_list_push(path_list_t *pl, const char *p) {
    if (!vec_grow((void **)&pl->items, &pl->cap, pl->cnt, sizeof(char *))) return;
    size_t n = strlen(p);
    char *copy = (char *)malloc(n + 1u);
    if (!copy) return;
    memcpy(copy, p, n + 1u);
    pl->items[pl->cnt++] = copy;
}

static bool should_skip_dir(const char *rel, const char *name) {
    if (strcmp(name, ".git") == 0 || strcmp(name, "build") == 0 ||
        strcmp(name, "bin") == 0  || strcmp(name, "node_modules") == 0) return true;
    size_t rl = strlen(rel);
    return (rl == 11u && (strcmp(rel, "site/chunks") == 0 || strcmp(rel, "site/studio") == 0)) ||
           (rl > 12u && (strcmp(rel + rl - 12u, "/site/chunks") == 0 || strcmp(rel + rl - 12u, "/site/studio") == 0));
}

static void walk_dir(const char *dir, bool strip_dot, path_list_t *out, int depth) {
    if (depth > 32) return;
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *de;
    char child[1024];
    size_t dl = strlen(dir);
    while ((de = readdir(dp)) != NULL) {
        const char *name = de->d_name;
        if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) continue;
        int n = (strip_dot && dl == 1u && dir[0] == '.')
                ? snprintf(child, sizeof(child), "%s", name)
                : snprintf(child, sizeof(child), (dl > 0u && dir[dl - 1u] == '/') ? "%s%s" : "%s/%s", dir, name);
        if (n <= 0 || (size_t)n >= sizeof(child)) continue;
        struct stat st;
        if (lstat(child, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!should_skip_dir(child, name)) walk_dir(child, false, out, depth + 1);
        } else if (S_ISREG(st.st_mode)) {
            const char *dot = strrchr(name, '.');
            if (dot && (strcmp(dot, ".c") == 0 || strcmp(dot, ".h") == 0 || strcmp(dot, ".frag") == 0))
                path_list_push(out, child);
        }
    }
    closedir(dp);
}

static int cmp_cstr_ptr(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

static bool read_file_reusable(idx_db_t *db, const char *path, size_t *out_len) {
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

/* ==================== Single-Pass C11 Lexer & Scanner ==================== */

typedef struct { char name[36]; int paren_depth, brace_depth; bool pending_block, in_block; } wstack_ent_t;
typedef struct { char name[36]; uint32_t count; } local_wcnt_t;
typedef struct {
    uint32_t start_line, last_id_line;
    bool     is_static, is_typedef, is_extern, extern_c, has_eq, expect_tag, cand_ready;
    uint8_t  tag_kind;
    char     tag_name[96], last_id[96], cand_fn[96];
    size_t   last_id_len;
} decl_state_t;

static void copy_trunc(char *dst, size_t cap, const char *src, size_t n) {
    size_t cp = n < cap - 1u ? n : cap - 1u;
    memcpy(dst, src, cp); dst[cp] = '\0';
}

static int cmp_wcnt_desc(const void *a, const void *b) {
    const local_wcnt_t *wa = (const local_wcnt_t *)a, *wb = (const local_wcnt_t *)b;
    return (wb->count != wa->count) ? ((wb->count > wa->count) ? 1 : -1) : strcmp(wa->name, wb->name);
}

static uint32_t make_snippet(idx_db_t *db, const char *buf, size_t len, size_t ls) {
    size_t s = ls;
    while (s < len && (buf[s] == ' ' || buf[s] == '\t' || buf[s] == '\r')) s++;
    size_t e = s;
    while (e < len && buf[e] != '\n' && buf[e] != '\r') e++;
    while (e > s && (buf[e - 1u] == ' ' || buf[e - 1u] == '\t')) e--;
    if (e - s > 140u) e = s + 140u;
    return arena_add_n(&db->arena, buf + s, e - s);
}

static size_t decode_c_string(const char *raw, size_t raw_len, char *out, size_t cap) {
    size_t w = 0u;
    for (size_t i = 0u; i < raw_len && w + 1u < cap; i++) {
        if (raw[i] == '\\' && i + 1u < raw_len) {
            char c = raw[++i];
            out[w++] = (c == 'n') ? '\n' : (c == 't') ? '\t' : (c == 'r') ? '\r' : c;
        } else out[w++] = raw[i];
    }
    out[w] = '\0';
    return w;
}

static bool scan_file(idx_db_t *db, const char *path) {
    size_t len = 0u;
    if (!read_file_reusable(db, path, &len)) return false;

    const char *buf = db->io_buf;
    uint32_t file_off = arena_add(&db->arena, path);
    size_t plen = strlen(path);
    bool is_frag = (plen >= 5u && strcmp(path + plen - 5u, ".frag") == 0);
    bool is_find = (db->mode == IDX_MODE_FIND), is_outline = (db->mode == IDX_MODE_OUTLINE);

    idx_file_t fstat = { .path_off = file_off };
    if (is_frag && db->mode == IDX_MODE_MAP) db_add_shader(db, 0u, path, plen, file_off, 1u, 0u);

    uint32_t line = 1u;
    size_t line_start = 0u;
    bool at_line_start = true;
    int brace_depth = 0, paren_depth = 0, extern_c_depth = 0, pp_depth_stack[32], pp_sp = 0;

    decl_state_t d;
    memset(&d, 0, sizeof(d));
    bool in_type = false, type_closed = false, in_func = false, fn_static = false;
    uint8_t type_kind = 0u;
    uint32_t type_start = 0u, type_end = 0u, fn_name_off = 0u, fn_start = 0u;
    char type_tag[96] = {0}, type_alias[96] = {0};
    size_t fn_match_begin = db->match_cnt, fn_w_n = 0u;
    local_wcnt_t fn_w[64];
    wstack_ent_t wstack[32];
    int wsp = 0, router_add_paren = -1, route_tbl_brace = -1;
    bool saw_ig_route_t = false, route_tbl_first_str = false;

    for (size_t i = 0u; i < len; ) {
        unsigned char c = (unsigned char)buf[i];
        if (c == ' ' || c == '\t' || c == '\r') {
            i++; while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
            continue;
        }
        if (c == '\n') { line++; i++; line_start = i; at_line_start = true; continue; }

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

        if (c == '#' && at_line_start) {
            at_line_start = false;
            uint32_t pp_line = line; size_t pp_ls = line_start;
            i++; while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
            size_t ds = i; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
            size_t dl = i - ds;

            if (str_eq_n(buf + ds, dl, "if") || str_eq_n(buf + ds, dl, "ifdef") || str_eq_n(buf + ds, dl, "ifndef")) {
                if (pp_sp < 32) pp_depth_stack[pp_sp++] = brace_depth;
            } else if (str_eq_n(buf + ds, dl, "else") || str_eq_n(buf + ds, dl, "elif")) {
                if (pp_sp > 0 && pp_depth_stack[pp_sp - 1] > 0 && brace_depth != pp_depth_stack[pp_sp - 1])
                    brace_depth = pp_depth_stack[pp_sp - 1];
            } else if (str_eq_n(buf + ds, dl, "endif")) {
                if (pp_sp > 0) pp_sp--;
            } else if (is_find && str_eq_n(buf + ds, dl, "define")) {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t')) i++;
                size_t ms = i; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
                size_t ml = i - ms;
                if (ml >= db->query_len && ci_contains_n(buf + ms, ml, db->query, db->query_len, db->q0_lo)) {
                    idx_match_t m = {
                        .tier = ci_eq_n(buf + ms, ml, db->query, db->query_len) ? 0u : 1u,
                        .category = 0u, .kind = KIND_MACRO, .name_off = arena_add_n(&db->arena, buf + ms, ml),
                        .file_off = file_off, .line = pp_line, .end_line = pp_line,
                        .snippet_off = make_snippet(db, buf, len, pp_ls),
                    };
                    db_add_match(db, &m);
                }
            }
            while (i < len) {
                if (buf[i] == '\\' && i + 1u < len && buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; }
                else if (buf[i] == '\\' && i + 2u < len && buf[i + 1u] == '\r' && buf[i + 2u] == '\n') { line++; i += 3u; line_start = i; }
                else if (buf[i] == '/' && i + 1u < len && buf[i + 1u] == '*') {
                    i += 2u;
                    while (i < len) {
                        if (buf[i] == '\n') { line++; i++; line_start = i; }
                        else if (buf[i] == '*' && i + 1u < len && buf[i + 1u] == '/') { i += 2u; break; }
                        else i++;
                    }
                } else if (buf[i] == '\n') break;
                else i++;
            }
            continue;
        }

        at_line_start = false;
        if (wsp > 0 && wstack[wsp - 1].pending_block && c != '{') wsp--;

        /* Identifiers are the most frequent tokens — check first */
        if (idx_is_id_start(c)) {
            uint32_t iline = line; size_t ils = line_start, ist = i;
            i++; while (i < len && idx_is_id_cont((unsigned char)buf[i])) i++;
            if (brace_depth > 0 && !is_find && !(c >= 'A' && c <= 'Z') && c != 'i') continue;
            size_t ilen = i - ist; const char *id = buf + ist;

            if (brace_depth == 0) {
                if (d.start_line == 0u) d.start_line = iline;
                if (type_closed && !d.has_eq) {
                    copy_trunc(type_alias, sizeof(type_alias), id, ilen);
                } else if (paren_depth == 0) {
                    if (str_eq_n(id, ilen, "static"))       d.is_static = true;
                    else if (str_eq_n(id, ilen, "typedef")) d.is_typedef = true;
                    else if (str_eq_n(id, ilen, "extern"))  d.is_extern = true;
                    else if (str_eq_n(id, ilen, "struct") && !d.has_eq) { d.tag_kind = KIND_STRUCT; d.expect_tag = true; }
                    else if (str_eq_n(id, ilen, "enum")   && !d.has_eq) { d.tag_kind = KIND_ENUM;   d.expect_tag = true; }
                    else if (str_eq_n(id, ilen, "union")  && !d.has_eq) { d.tag_kind = KIND_UNION;  d.expect_tag = true; }
                    else if (d.expect_tag) { copy_trunc(d.tag_name, sizeof(d.tag_name), id, ilen); d.expect_tag = false; }
                    copy_trunc(d.last_id, sizeof(d.last_id), id, ilen);
                    d.last_id_len = strlen(d.last_id); d.last_id_line = iline;
                }
            }

            bool upper_id = (c >= 'A' && c <= 'Z');
            bool ig_pfx = (c == 'i' && ilen >= 10u && id[1] == 'g' && id[2] == '_');
            bool followed_lparen = false;
            if (upper_id || ig_pfx || is_find) {
                size_t pk = i; while (pk < len && (buf[pk] == ' ' || buf[pk] == '\t')) pk++;
                followed_lparen = (pk < len && buf[pk] == '(');
            }

            if (ig_pfx) {
                if (str_eq_n(id, ilen, "ig_route_t")) saw_ig_route_t = true;
                else if (followed_lparen) {
                    if (str_eq_n(id, ilen, "ig_router_add")) router_add_paren = paren_depth;
                    else if (brace_depth > 0 && ilen >= 18u && memcmp(id, "ig_shader_register", 18u) == 0 &&
                             db->mode == IDX_MODE_MAP)
                        db_add_shader(db, 1u, id, ilen, file_off, iline, in_func ? fn_name_off : 0u);
                }
            }

            if (upper_id && followed_lparen && brace_depth > 0 && is_widget_macro(id, ilen)) {
                fstat.widgets++;
                if (in_func && is_outline) {
                    size_t wi = 0u;
                    while (wi < fn_w_n && !str_eq_n(id, ilen, fn_w[wi].name)) wi++;
                    if (wi < fn_w_n) fn_w[wi].count++;
                    else if (fn_w_n < 64u) { copy_trunc(fn_w[fn_w_n].name, sizeof(fn_w[0].name), id, ilen); fn_w[fn_w_n++].count = 1u; }
                }
                if (is_find && wsp < 32) {
                    wstack_ent_t *we = &wstack[wsp++];
                    copy_trunc(we->name, sizeof(we->name), id, ilen);
                    we->paren_depth = paren_depth; we->brace_depth = brace_depth;
                    we->pending_block = false; we->in_block = false;
                }
            }

            if (is_find && ilen >= db->query_len && ci_contains_n(id, ilen, db->query, db->query_len, db->q0_lo)) {
                bool is_top_decl = (brace_depth == 0 && paren_depth == 0 && !d.has_eq &&
                                    (followed_lparen || type_closed || d.expect_tag));
                if (!is_top_decl) {
                    bool exact = ci_eq_n(id, ilen, db->query, db->query_len);
                    const char *wn = (wsp > 0) ? wstack[wsp - 1].name : "";
                    idx_match_t m = {
                        .tier = exact ? (followed_lparen ? 4u : 5u) : 6u,
                        .category = 3u, .kind = followed_lparen ? KIND_CALL : KIND_REFERENCE,
                        .name_off = arena_add_n(&db->arena, id, ilen),
                        .file_off = file_off, .line = iline, .end_line = iline,
                        .fn_off = in_func ? fn_name_off : 0u, .fn_start = in_func ? fn_start : 0u,
                        .widget_off = wn[0] ? arena_add(&db->arena, wn) : 0u,
                        .snippet_off = make_snippet(db, buf, len, ils),
                    };
                    db_add_match(db, &m);
                }
            }
            continue;
        }

        if (c == '"') {
            uint32_t sline = line; size_t sls = line_start;
            i++; size_t rs = i; bool has_esc = false;
            while (i < len) {
                while (i < len && buf[i] != '"' && buf[i] != '\\' && buf[i] != '\n') i++;
                if (i >= len || buf[i] == '"') break;
                if (buf[i] == '\\' && i + 1u < len) {
                    has_esc = true;
                    if (buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; } else i += 2u;
                } else { line++; i++; line_start = i; }
            }
            size_t rlen = i - rs;
            if (i < len && buf[i] == '"') i++;
            if (brace_depth == 0 && d.is_extern && rlen == 1u && buf[rs] == 'C') d.extern_c = true;

            bool maybe_route = (rlen >= 1u && (buf[rs] == '#' || buf[rs] == '/'));
            bool maybe_find  = (is_find && rlen >= db->query_len);
            if (maybe_route || maybe_find) {
                char dec_buf[256];
                const char *sp = buf + rs;
                size_t slen = has_esc ? decode_c_string(buf + rs, rlen, dec_buf, sizeof(dec_buf)) : rlen;
                if (has_esc) sp = dec_buf;
                bool is_route = looks_like_hash_route(sp, slen) ||
                                (router_add_paren >= 0 && slen >= 1u && sp[0] == '/') ||
                                (route_tbl_brace >= 0 && route_tbl_first_str && slen >= 1u && sp[0] == '/' && slen < 96u);
                if (route_tbl_brace >= 0 && route_tbl_first_str && slen >= 1u && sp[0] == '/') route_tbl_first_str = false;
                if (is_route) {
                    fstat.routes++;
                    if (db->mode == IDX_MODE_MAP) db_add_route(db, sp, slen, file_off, sline, in_func ? fn_name_off : 0u);
                }
                if (maybe_find && slen >= db->query_len && ci_contains_n(sp, slen, db->query, db->query_len, db->q0_lo)) {
                    const char *wn = (wsp > 0) ? wstack[wsp - 1].name : "";
                    idx_match_t m = {
                        .tier = ci_eq_n(sp, slen, db->query, db->query_len) ? 2u : 3u,
                        .category = is_route ? 1u : 2u, .kind = is_route ? KIND_ROUTE : KIND_UI_LABEL,
                        .name_off = arena_add_n(&db->arena, sp, slen < 240u ? slen : 240u),
                        .file_off = file_off, .line = sline, .end_line = sline,
                        .fn_off = in_func ? fn_name_off : 0u, .fn_start = in_func ? fn_start : 0u,
                        .widget_off = wn[0] ? arena_add(&db->arena, wn) : 0u,
                        .snippet_off = make_snippet(db, buf, len, sls),
                    };
                    db_add_match(db, &m);
                }
            }
            continue;
        }

        if (c == '\'') {
            i++;
            while (i < len) {
                if (buf[i] == '\\' && i + 1u < len) {
                    if (buf[i + 1u] == '\n') { line++; i += 2u; line_start = i; } else i += 2u;
                } else if (buf[i] == '\'') { i++; break; }
                else if (buf[i] == '\n') { line++; i++; line_start = i; break; }
                else i++;
            }
            continue;
        }

        if (c >= '0' && c <= '9') {
            i++; while (i < len && (idx_is_id_cont((unsigned char)buf[i]) || buf[i] == '.')) i++;
            continue;
        }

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
            if (router_add_paren >= 0 && paren_depth <= router_add_paren) router_add_paren = -1;
            if (wsp > 0 && !wstack[wsp - 1].in_block && !wstack[wsp - 1].pending_block &&
                paren_depth <= wstack[wsp - 1].paren_depth) wstack[wsp - 1].pending_block = true;
        } else if (c == '{') {
            d.expect_tag = false;
            if (brace_depth == 0 && d.extern_c) { extern_c_depth++; memset(&d, 0, sizeof(d)); i++; continue; }
            if (wsp > 0 && wstack[wsp - 1].pending_block) {
                wstack[wsp - 1].pending_block = false; wstack[wsp - 1].in_block = true;
                wstack[wsp - 1].brace_depth = brace_depth;
            }
            if (saw_ig_route_t && route_tbl_brace < 0) { route_tbl_brace = brace_depth; saw_ig_route_t = false; }
            else if (route_tbl_brace >= 0 && brace_depth == route_tbl_brace + 1) route_tbl_first_str = true;
            if (brace_depth == 0) {
                if (!d.has_eq && !d.is_typedef && d.cand_ready && d.cand_fn[0]) {
                    in_func = true; fn_name_off = arena_add(&db->arena, d.cand_fn);
                    fn_start = d.start_line ? d.start_line : d.last_id_line;
                    fn_static = d.is_static; fn_match_begin = db->match_cnt;
                    fn_w_n = 0u; wsp = 0; fstat.functions++;
                } else if (!d.has_eq && d.tag_kind != 0u) {
                    in_type = true; type_closed = false; type_kind = d.tag_kind;
                    type_start = d.start_line ? d.start_line : line;
                    memcpy(type_tag, d.tag_name, sizeof(type_tag)); type_alias[0] = '\0';
                }
            }
            brace_depth++;
        } else if (c == '}') {
            if (brace_depth == 0 && extern_c_depth > 0) { extern_c_depth--; i++; continue; }
            if (brace_depth > 0) brace_depth--;
            while (wsp > 0 && wstack[wsp - 1].in_block && brace_depth <= wstack[wsp - 1].brace_depth) wsp--;
            if (route_tbl_brace >= 0 && brace_depth <= route_tbl_brace) { route_tbl_brace = -1; route_tbl_first_str = false; }
            if (brace_depth == 0) {
                if (in_func) {
                    uint32_t fn_end = line;
                    if (is_outline) {
                        if (fn_w_n > 1u) qsort(fn_w, fn_w_n, sizeof(fn_w[0]), cmp_wcnt_desc);
                        uint32_t ws = (uint32_t)db->fn_w_cnt;
                        size_t top = fn_w_n < 8u ? fn_w_n : 8u;
                        for (size_t k = 0u; k < top; k++)
                            if (vec_grow((void **)&db->fn_w_offs, &db->fn_w_cap, db->fn_w_cnt, sizeof(uint32_t)))
                                db->fn_w_offs[db->fn_w_cnt++] = arena_add(&db->arena, fn_w[k].name);
                        if (vec_grow((void **)&db->fns, &db->fn_cap, db->fn_cnt, sizeof(idx_fn_t)))
                            db->fns[db->fn_cnt++] = (idx_fn_t){ fn_name_off, fn_start, fn_end, ws, (uint32_t)top, fn_static, false };
                    } else if (is_find) {
                        for (size_t k = fn_match_begin; k < db->match_cnt; k++)
                            if (db->matches[k].fn_off == fn_name_off && db->matches[k].fn_end == 0u) db->matches[k].fn_end = fn_end;
                        const char *fn = arena_str(&db->arena, fn_name_off);
                        size_t fl = strlen(fn);
                        if (fl >= db->query_len && ci_contains_n(fn, fl, db->query, db->query_len, db->q0_lo)) {
                            idx_match_t m = {
                                .tier = ci_eq_n(fn, fl, db->query, db->query_len) ? 0u : 1u,
                                .category = 0u, .kind = KIND_FUNCTION, .is_static = fn_static,
                                .name_off = fn_name_off, .file_off = file_off, .line = fn_start, .end_line = fn_end,
                            };
                            db_add_match(db, &m);
                        }
                    }
                    in_func = false; fn_name_off = 0u; wsp = 0; memset(&d, 0, sizeof(d));
                } else if (in_type) {
                    in_type = false; type_closed = true; type_end = line;
                } else memset(&d, 0, sizeof(d));
            }
        } else if (c == ';') {
            saw_ig_route_t = false;
            if (brace_depth == 0) {
                if (type_closed) {
                    const char *tn = type_alias[0] ? type_alias : type_tag;
                    if (tn[0]) {
                        fstat.structs++;
                        uint32_t tno = arena_add(&db->arena, tn);
                        if (is_outline) {
                            if (vec_grow((void **)&db->types, &db->type_cap, db->type_cnt, sizeof(idx_type_t)))
                                db->types[db->type_cnt++] = (idx_type_t){ type_kind, tno, type_start, type_end };
                        } else if (is_find) {
                            size_t tl = strlen(tn);
                            if (tl >= db->query_len && ci_contains_n(tn, tl, db->query, db->query_len, db->q0_lo)) {
                                idx_match_t m = {
                                    .tier = ci_eq_n(tn, tl, db->query, db->query_len) ? 0u : 1u,
                                    .category = 0u, .kind = type_kind, .name_off = tno,
                                    .file_off = file_off, .line = type_start, .end_line = type_end,
                                };
                                db_add_match(db, &m);
                            }
                        }
                    }
                    type_closed = false;
                } else if (!d.has_eq && !d.is_typedef && d.cand_ready && d.cand_fn[0] &&
                           !is_all_caps_macro(d.cand_fn)) {
                    uint32_t pstart = d.start_line ? d.start_line : d.last_id_line;
                    uint32_t pno = arena_add(&db->arena, d.cand_fn);
                    fstat.functions++;
                    if (is_outline) {
                        if (vec_grow((void **)&db->fns, &db->fn_cap, db->fn_cnt, sizeof(idx_fn_t)))
                            db->fns[db->fn_cnt++] = (idx_fn_t){ pno, pstart, line, 0u, 0u, d.is_static, true };
                    } else if (is_find) {
                        size_t fl = strlen(d.cand_fn);
                        if (fl >= db->query_len && ci_contains_n(d.cand_fn, fl, db->query, db->query_len, db->q0_lo)) {
                            idx_match_t m = {
                                .tier = ci_eq_n(d.cand_fn, fl, db->query, db->query_len) ? 1u : 2u,
                                .category = 0u, .kind = KIND_PROTO, .is_static = d.is_static,
                                .name_off = pno, .file_off = file_off, .line = pstart, .end_line = line,
                                .snippet_off = make_snippet(db, buf, len, line_start),
                            };
                            db_add_match(db, &m);
                        }
                    }
                }
                memset(&d, 0, sizeof(d));
            }
        } else if (c == '=') {
            if (brace_depth == 0 && paren_depth == 0) d.has_eq = true;
            d.expect_tag = false;
        }
        i++;
    }

    fstat.lines = (len == 0u) ? 0u : ((buf[len - 1u] == '\n') ? (line - 1u) : line);
    if (vec_grow((void **)&db->files, &db->file_cap, db->file_cnt, sizeof(idx_file_t)))
        db->files[db->file_cnt++] = fstat;
    return true;
}

static bool collect_and_scan(idx_db_t *db, const char *root) {
    struct stat st;
    if (stat(root, &st) != 0) { fprintf(stderr, "igni index: cannot access '%s'\n", root); return false; }
    path_list_t pl = {0};
    if (S_ISDIR(st.st_mode)) {
        walk_dir(root, (root[0] == '.' && root[1] == '\0'), &pl, 0);
        if (pl.cnt > 1u) qsort(pl.items, pl.cnt, sizeof(pl.items[0]), cmp_cstr_ptr);
    } else if (S_ISREG(st.st_mode)) path_list_push(&pl, root);
    for (size_t i = 0u; i < pl.cnt; i++) (void)scan_file(db, pl.items[i]);
    path_list_free(&pl);
    return true;
}

/* ==================== Subcommands: Map, Outline, Find ==================== */

static int run_map(const char *root, bool json, uint32_t max_lines) {
    double t0 = idx_now_ms();
    idx_db_t db;
    if (!db_init(&db, IDX_MODE_MAP) || !collect_and_scan(&db, root)) { db_free(&db); return 1; }
    double scan_ms = idx_now_ms() - t0;

    uint64_t t_lines = 0u, t_fns = 0u, t_structs = 0u, oversize = 0u;
    for (size_t i = 0u; i < db.file_cnt; i++) {
        t_lines += db.files[i].lines; t_fns += db.files[i].functions; t_structs += db.files[i].structs;
        if (db.files[i].lines > max_lines) oversize++;
    }

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{'); json_kv_s("root", root, false);
    printf(",\"summary\":{\"files\":%zu,\"total_lines\":%llu,\"functions\":%llu,"
           "\"structs\":%llu,\"routes\":%zu,\"shaders\":%zu,\"oversize_files\":%llu,"
           "\"max_lines\":%u,\"scan_ms\":%.2f},\"files\":[",
           db.file_cnt, (unsigned long long)t_lines, (unsigned long long)t_fns,
           (unsigned long long)t_structs, db.route_cnt, db.shader_cnt,
           (unsigned long long)oversize, max_lines, scan_ms);
    for (size_t i = 0u; i < db.file_cnt; i++) {
        const idx_file_t *f = &db.files[i];
        if (i > 0u) putchar(',');
        putchar('{'); json_kv_s("path", arena_str(&db.arena, f->path_off), false);
        printf(",\"lines\":%u,\"functions\":%u,\"structs\":%u,\"widgets\":%u,\"routes\":%u,\"oversize\":%s}",
               f->lines, f->functions, f->structs, f->widgets, f->routes,
               (f->lines > max_lines) ? "true" : "false");
    }
    printf("],\"routes\":[");
    for (size_t i = 0u; i < db.route_cnt; i++) {
        const idx_route_t *r = &db.routes[i];
        if (i > 0u) putchar(',');
        putchar('{'); json_kv_s("route", arena_str(&db.arena, r->route_off), false);
        json_kv_s("file", arena_str(&db.arena, r->file_off), true);
        printf(",\"line\":%u", r->line);
        json_kv_s("enclosing_fn", arena_str(&db.arena, r->fn_off), true);
        putchar('}');
    }
    printf("],\"shaders\":[");
    for (size_t i = 0u; i < db.shader_cnt; i++) {
        const idx_shader_t *sh = &db.shaders[i];
        if (i > 0u) putchar(',');
        putchar('{'); json_kv_s("kind", sh->kind == 0u ? "file" : "register", false);
        json_kv_s("name", arena_str(&db.arena, sh->name_off), true);
        json_kv_s("file", arena_str(&db.arena, sh->file_off), true);
        printf(",\"line\":%u", sh->line);
        json_kv_s("enclosing_fn", arena_str(&db.arena, sh->fn_off), true);
        putchar('}');
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    db_free(&db);
    return 0;
}

static int run_outline(const char *file, bool json) {
    double t0 = idx_now_ms();
    idx_db_t db;
    if (!db_init(&db, IDX_MODE_OUTLINE) || !scan_file(&db, file)) {
        fprintf(stderr, "igni index outline: cannot read '%s'\n", file);
        db_free(&db);
        return 1;
    }
    double scan_ms = idx_now_ms() - t0;
    uint32_t lines = db.file_cnt > 0u ? db.files[0].lines : 0u;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{'); json_kv_s("file", file, false);
    printf(",\"lines\":%u,\"scan_ms\":%.2f,\"types\":[", lines, scan_ms);
    for (size_t i = 0u; i < db.type_cnt; i++) {
        const idx_type_t *t = &db.types[i];
        uint32_t tl = (t->end_line >= t->start_line) ? (t->end_line - t->start_line + 1u) : 1u;
        if (i > 0u) putchar(',');
        putchar('{'); json_kv_s("kind", kind_name(t->kind), false);
        json_kv_s("name", arena_str(&db.arena, t->name_off), true);
        printf(",\"start_line\":%u,\"end_line\":%u,\"lines\":%u}", t->start_line, t->end_line, tl);
    }
    printf("],\"functions\":[");
    for (size_t i = 0u; i < db.fn_cnt; i++) {
        const idx_fn_t *fn = &db.fns[i];
        uint32_t fl = (fn->end_line >= fn->start_line) ? (fn->end_line - fn->start_line + 1u) : 1u;
        if (i > 0u) putchar(',');
        putchar('{'); json_kv_s("name", arena_str(&db.arena, fn->name_off), false);
        printf(",\"start_line\":%u,\"end_line\":%u,\"lines\":%u,\"static\":%s,\"proto\":%s,\"widgets\":",
               fn->start_line, fn->end_line, fl, fn->is_static ? "true" : "false",
               fn->is_proto ? "true" : "false");
        if (json) {
            putchar('[');
            for (uint32_t w = 0u; w < fn->widget_count; w++) {
                if (w > 0u) putchar(',');
                json_str(arena_str(&db.arena, db.fn_w_offs[fn->widget_start + w]));
            }
            putchar(']');
        } else {
            char wbuf[256] = "";
            size_t wp = 0u;
            for (uint32_t w = 0u; w < fn->widget_count && wp + 2u < sizeof(wbuf); w++) {
                wp += (size_t)snprintf(wbuf + wp, sizeof(wbuf) - wp, "%s%s",
                                       w > 0u ? "|" : "", arena_str(&db.arena, db.fn_w_offs[fn->widget_start + w]));
            }
            json_str(wbuf);
        }
        putchar('}');
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    db_free(&db);
    return 0;
}

static const idx_arena_t *g_sort_arena = NULL;

static int cmp_match_prio(const void *a, const void *b) {
    const idx_match_t *ma = (const idx_match_t *)a, *mb = (const idx_match_t *)b;
    if (ma->tier != mb->tier) return (int)ma->tier - (int)mb->tier;
    if (ma->category != mb->category) return (int)ma->category - (int)mb->category;
    int fc = strcmp(arena_str(g_sort_arena, ma->file_off), arena_str(g_sort_arena, mb->file_off));
    if (fc != 0) return fc;
    if (ma->line != mb->line) return (ma->line < mb->line) ? -1 : 1;
    return (int)ma->kind - (int)mb->kind;
}

static int run_find(const char *query, const char *root, bool json, uint32_t limit) {
    if (!query || !query[0]) { fprintf(stderr, "igni index find: empty query\n"); return 1; }
    double t0 = idx_now_ms();
    idx_db_t db;
    if (!db_init(&db, IDX_MODE_FIND)) return 1;
    db.query = query; db.query_len = strlen(query); db.q0_lo = ascii_lo((unsigned char)query[0]);
    if (!collect_and_scan(&db, root)) { db_free(&db); return 1; }

    if (db.match_cnt > 1u) {
        g_sort_arena = &db.arena;
        qsort(db.matches, db.match_cnt, sizeof(db.matches[0]), cmp_match_prio);
        g_sort_arena = NULL;
    }
    size_t shown = db.match_cnt < (size_t)limit ? db.match_cnt : (size_t)limit;
    double scan_ms = idx_now_ms() - t0;

    ig_toon_cap_t tcap;
    ig_toon_cap_begin(&tcap, !json);
    putchar('{'); json_kv_s("query", query, false); json_kv_s("root", root, true);
    printf(",\"total_matches\":%zu,\"shown\":%zu,\"limit\":%u,\"scan_ms\":%.2f,\"matches\":[",
           db.total_matches, shown, limit, scan_ms);
    for (size_t i = 0u; i < shown; i++) {
        const idx_match_t *m = &db.matches[i];
        if (i > 0u) putchar(',');
        putchar('{');
        json_kv_s("category", cat_name(m->category), false);
        json_kv_s("kind", kind_name(m->kind), true);
        json_kv_s("name", arena_str(&db.arena, m->name_off), true);
        json_kv_s("file", arena_str(&db.arena, m->file_off), true);
        if (json) {
            if (m->category == 0u) {
                printf(",\"start_line\":%u,\"end_line\":%u", m->line, m->end_line);
                if (m->kind == KIND_FUNCTION) printf(",\"static\":%s", m->is_static ? "true" : "false");
            } else {
                printf(",\"line\":%u", m->line);
                json_kv_s("enclosing_fn", arena_str(&db.arena, m->fn_off), true);
                printf(",\"enclosing_fn_start\":%u,\"enclosing_fn_end\":%u", m->fn_start, m->fn_end);
                json_kv_s("enclosing_widget", arena_str(&db.arena, m->widget_off), true);
                json_kv_s("snippet", arena_str(&db.arena, m->snippet_off), true);
            }
        } else {
            printf(",\"line\":%u,\"end\":%u", m->line, m->end_line);
            json_kv_s("fn", arena_str(&db.arena, m->fn_off), true);
            json_kv_s("widget", arena_str(&db.arena, m->widget_off), true);
            json_kv_s("snippet", arena_str(&db.arena, m->snippet_off), true);
        }
        putchar('}');
    }
    printf("]}\n");
    ig_toon_cap_end(&tcap);
    db_free(&db);
    return 0;
}

#include "igni_index_analyze.h"

/* ==================== CLI Entrypoint ==================== */

int igni_cmd_index(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  igni index [dir] [--json] [--max-lines <N>]                    Project map, routes & shaders\n"
                   "  igni index outline <file> [--json]                             File TOC (types, fns, widgets)\n"
                   "  igni index find <query> [dir] [--json] [--limit <N>]           Symbol, route & UI-label lookup\n"
                   "  igni index refs <sym|.field|\"str\"> [dir] [--limit <N>] [--json] Semantic cross-references\n"
                   "  igni index callers <fn> [dir] [--depth <N>] [--limit <N>] [--json] Direct & callback callers\n"
                   "  igni index callees <fn> [dir] [--depth <N>] [--limit <N>] [--json] Direct & callback callees\n"
                   "  igni index signals [query] [dir] [--limit <N>] [--json]        Reactive signal dataflow\n"
                   "  igni index includes <file|dir> [--depth <N>] [--json]          #include dependency graph\n");
            return 0;
        }
    }
    int mode = 0, arg_i = 1;
    if (argc >= 2) {
        if (strcmp(argv[1], "outline") == 0)       { mode = 1; arg_i = 2; }
        else if (strcmp(argv[1], "find") == 0)     { mode = 2; arg_i = 2; }
        else if (strcmp(argv[1], "refs") == 0)     { mode = 3; arg_i = 2; }
        else if (strcmp(argv[1], "callers") == 0)  { mode = 4; arg_i = 2; }
        else if (strcmp(argv[1], "callees") == 0)  { mode = 5; arg_i = 2; }
        else if (strcmp(argv[1], "signals") == 0)  { mode = 6; arg_i = 2; }
        else if (strcmp(argv[1], "includes") == 0) { mode = 7; arg_i = 2; }
    }
    const char *p1 = NULL, *p2 = NULL;
    bool json = false;
    uint32_t max_lines = 1000u, limit = 60u, depth = 1u;
    if (mode == 2) limit = 40u;
    if (mode == 7) depth = 4u;
    for (int i = arg_i; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json = true;
        else if (mode == 0 && strcmp(argv[i], "--max-lines") == 0 && i + 1 < argc) {
            long v = strtol(argv[++i], NULL, 10); max_lines = (v > 0) ? (uint32_t)v : 1000u;
        } else if (strcmp(argv[i], "--limit") == 0 && i + 1 < argc) {
            long v = strtol(argv[++i], NULL, 10); limit = (v > 0) ? (uint32_t)v : 1u;
        } else if (strcmp(argv[i], "--depth") == 0 && i + 1 < argc) {
            long v = strtol(argv[++i], NULL, 10); depth = (v > 0) ? (uint32_t)v : 1u;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "igni index: unknown option '%s'\n", argv[i]); return 2;
        } else if (!p1) p1 = argv[i];
        else if (!p2) p2 = argv[i];
    }
    if (mode == 1) { if (!p1) { fprintf(stderr, "igni index outline: missing <file>\n"); return 2; } return run_outline(p1, json); }
    if (mode == 2) { if (!p1) { fprintf(stderr, "igni index find: missing <query>\n"); return 2; } return run_find(p1, p2 ? p2 : ".", json, limit); }
    if (mode == 3) return run_refs(p1, p2 ? p2 : ".", json, limit);
    if (mode == 4) return run_callgraph(p1, p2 ? p2 : ".", true, depth, json, limit);
    if (mode == 5) return run_callgraph(p1, p2 ? p2 : ".", false, depth, json, limit);
    if (mode == 6) {
        struct stat st;
        if (p1 && !p2 && stat(p1, &st) == 0 && S_ISDIR(st.st_mode)) return run_signals(NULL, p1, json, limit);
        return run_signals(p1, p2 ? p2 : ".", json, limit);
    }
    if (mode == 7) return run_includes(p1 ? p1 : ".", depth, json);
    return run_map(p1 ? p1 : ".", json, max_lines);
}
