#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== 0. Capabilities Query ==================== */

uint32_t ig_os_capabilities(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->has_backend) return 0u;
    const ig_backend_vtable_t *vt = &ctx->backend;
    uint32_t caps = 0u;
    if (vt->file_open || vt->file_save) caps |= IG_OS_CAP_FILE_DIALOG;
    if (vt->win_create)                 caps |= IG_OS_CAP_FILE_DROP;
    if (vt->win_set_decoration || vt->win_begin_move || vt->win_begin_resize ||
        vt->win_minimize || vt->win_set_maximized || vt->win_set_fullscreen ||
        vt->win_request_close) {
        caps |= IG_OS_CAP_WIN_CHROME;
    }
    if (vt->os_notify)                  caps |= IG_OS_CAP_NOTIFY;
    if (vt->tray_create)                caps |= IG_OS_CAP_TRAY;
    if (vt->prefs_load || vt->prefs_save) caps |= IG_OS_CAP_PREFS;
    if (vt->open_url)                   caps |= IG_OS_CAP_OPEN_URL;
    return caps;
}

/* ==================== 1. Async File Open / Save Dialogs ==================== */

bool ig_os_file_open(ig_ctx_t *ctx, ig_win_t win, const ig_file_dialog_opts_t *opts,
                     ig_file_dialog_cb cb, void *ud) {
    if (!ctx || !cb) return false;
    if (!ctx->has_backend || !ctx->backend.file_open) return false;
    return ctx->backend.file_open(ctx->backend.ud, win, opts, cb, ud);
}

bool ig_os_file_save(ig_ctx_t *ctx, ig_win_t win, const ig_file_dialog_opts_t *opts,
                     ig_file_dialog_cb cb, void *ud) {
    if (!ctx || !cb) return false;
    if (!ctx->has_backend || !ctx->backend.file_save) return false;
    return ctx->backend.file_save(ctx->backend.ud, win, opts, cb, ud);
}

/* ==================== 2. External File Drag-and-Drop ==================== */

uint32_t ig_os_on_file_drop(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud) {
    if (!ctx || ig_node_is_null(node) || !fn) return 0u;
    return ig_node_on(ctx, node, IG_EV_FILE_DROP, false, fn, ud);
}

bool ig_input_file_drop(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                        const char *const *paths, uint32_t count, uint64_t time_ms) {
    if (!ctx || !paths || count == 0u) return false;
    if (!ig_win_resolve(ctx, win, NULL)) return false;

    ig_vec2_t local = { x, y };
    ig_node_t target = ig_hit_test(ctx, win, x, y, &local);
    if (ig_node_is_null(target)) {
        target = ig_win_root(ctx, win);
        if (ig_node_is_null(target)) return false;
        local.x = x;
        local.y = y;
    }

    ig_file_drop_t payload;
    payload.x     = x;
    payload.y     = y;
    payload.paths = paths;
    payload.count = count;

    ig_ev_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.ctx       = ctx;
    ev.win       = win;
    ev.type      = IG_EV_FILE_DROP;
    ev.target    = target;
    ev.x         = x;
    ev.y         = y;
    ev.local_x   = local.x;
    ev.local_y   = local.y;
    ev.time_ms   = time_ms;
    ev.file_drop = &payload;

    (void)ig_event_dispatch(ctx, &ev);
    return ev.drop_accepted || ev.prevent_default;
}

static int ig_os_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool ig_os_starts_with_ci(const char *s, size_t len, const char *lit) {
    size_t n = strlen(lit);
    if (len < n) return false;
    for (size_t i = 0u; i < n; i++) {
        unsigned char a = (unsigned char)s[i];
        unsigned char b = (unsigned char)lit[i];
        if (tolower(a) != tolower(b)) return false;
    }
    return true;
}

uint32_t ig_uri_list_parse(const char *uri_list, size_t len,
                           char ***out_paths, const ig_alloc_t *alloc) {
    if (out_paths) *out_paths = NULL;
    if (!uri_list || len == 0u || !out_paths) return 0u;

    ig_alloc_t a = alloc ? *alloc : ig_alloc_default();
    if (!a.realloc_fn) a = ig_alloc_default();

    char **list = NULL;
    uint32_t count = 0u;
    uint32_t cap = 0u;

    size_t pos = 0u;
    while (pos < len && count < 4096u) {
        size_t line_start = pos;
        while (pos < len && uri_list[pos] != '\n') pos++;
        size_t line_end = pos;
        if (pos < len && uri_list[pos] == '\n') pos++;
        while (line_end > line_start && uri_list[line_end - 1u] == '\r') line_end--;
        while (line_start < line_end && (uri_list[line_start] == ' ' || uri_list[line_start] == '\t')) {
            line_start++;
        }
        if (line_start >= line_end) continue;
        if (uri_list[line_start] == '#') continue; /* RFC 2483 comment */

        const char *line = uri_list + line_start;
        size_t llen = line_end - line_start;
        if (!ig_os_starts_with_ci(line, llen, "file://")) continue;

        const char *rest = line + 7u;
        size_t rlen = llen - 7u;
        /* Accept file:///path or file://localhost/path; reject remote hosts */
        if (rlen > 0u && rest[0] == '/') {
            /* already starts at path root */
        } else if (ig_os_starts_with_ci(rest, rlen, "localhost/")) {
            rest += 9u;
            rlen -= 9u;
        } else {
            continue;
        }
        if (rlen == 0u || rlen > 4096u) continue;

        char *decoded = (char *)ig_mem_realloc(&a, NULL, rlen + 1u);
        if (!decoded) break;
        size_t dlen = 0u;
        bool bad = false;
        for (size_t i = 0u; i < rlen; i++) {
            if (rest[i] == '\0') {
                bad = true;
                break;
            }
            if (rest[i] == '%' && i + 2u < rlen) {
                int hi = ig_os_hex_val(rest[i + 1u]);
                int lo = ig_os_hex_val(rest[i + 2u]);
                if (hi >= 0 && lo >= 0) {
                    unsigned char byte = (unsigned char)((hi << 4) | lo);
                    if (byte == 0u) {
                        bad = true; /* reject embedded NUL injection */
                        break;
                    }
                    decoded[dlen++] = (char)byte;
                    i += 2u;
                    continue;
                }
            }
            decoded[dlen++] = rest[i];
        }
        if (bad || dlen == 0u) {
            ig_mem_free(&a, decoded);
            continue;
        }
        decoded[dlen] = '\0';

        if (count >= cap) {
            uint32_t ncap = cap ? cap * 2u : 8u;
            char **nl = (char **)ig_mem_realloc(&a, list, (size_t)ncap * sizeof(char *));
            if (!nl) {
                ig_mem_free(&a, decoded);
                break;
            }
            list = nl;
            cap = ncap;
        }
        list[count++] = decoded;
    }

    if (count == 0u && list) {
        ig_mem_free(&a, list);
        list = NULL;
    }
    *out_paths = list;
    return count;
}

void ig_uri_list_free(char **paths, uint32_t count, const ig_alloc_t *alloc) {
    if (!paths) return;
    ig_alloc_t a = alloc ? *alloc : ig_alloc_default();
    if (!a.realloc_fn) a = ig_alloc_default();
    for (uint32_t i = 0u; i < count; i++) {
        ig_mem_free(&a, paths[i]);
    }
    ig_mem_free(&a, paths);
}

/* ==================== 3. Window Chrome, Decoration & State ==================== */

static void ig_win_apply_state_bits(ig_ctx_t *ctx, uint32_t idx, uint32_t state_mask) {
    uint8_t f = ctx->wins.is_popup[idx];
    f &= (uint8_t)~(IG_WIN_F_MAXIMIZED | IG_WIN_F_FULLSCREEN | IG_WIN_F_HAS_SSD | IG_WIN_F_CLOSE_REQ);
    if (state_mask & IG_WIN_STATE_MAXIMIZED)  f |= IG_WIN_F_MAXIMIZED;
    if (state_mask & IG_WIN_STATE_FULLSCREEN) f |= IG_WIN_F_FULLSCREEN;
    if (state_mask & IG_WIN_STATE_HAS_SSD)    f |= IG_WIN_F_HAS_SSD;
    if (state_mask & IG_WIN_STATE_CLOSE_REQ)  f |= IG_WIN_F_CLOSE_REQ;
    ctx->wins.is_popup[idx] = f;
}

void ig_win_sync_os_state(ig_ctx_t *ctx, ig_win_t win, uint32_t state_mask) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return;
    ig_win_apply_state_bits(ctx, idx, state_mask);
}

static uint32_t ig_win_query_state(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return 0u;
    if (ctx->has_backend && ctx->backend.win_get_state) {
        return ctx->backend.win_get_state(ctx->backend.ud, win);
    }
    uint8_t f = ctx->wins.is_popup[idx];
    uint32_t m = 0u;
    if (f & IG_WIN_F_MAXIMIZED)  m |= IG_WIN_STATE_MAXIMIZED;
    if (f & IG_WIN_F_FULLSCREEN) m |= IG_WIN_STATE_FULLSCREEN;
    if (f & IG_WIN_F_HAS_SSD)    m |= IG_WIN_STATE_HAS_SSD;
    if (f & IG_WIN_F_CLOSE_REQ)  m |= IG_WIN_STATE_CLOSE_REQ;
    return m;
}

bool ig_win_set_decoration(ig_ctx_t *ctx, ig_win_t win, ig_win_decoration_t mode) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return false;
    uint8_t m = ((uint8_t)mode) & 3u;
    ctx->wins.is_popup[idx] = (uint8_t)((ctx->wins.is_popup[idx] & ~IG_WIN_F_DEC_MASK) |
                                        (m << IG_WIN_F_DEC_SHIFT));
    if (ctx->has_backend && ctx->backend.win_set_decoration) {
        return ctx->backend.win_set_decoration(ctx->backend.ud, win, (ig_win_decoration_t)m);
    }
    return false;
}

ig_win_decoration_t ig_win_get_decoration(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return IG_WIN_DECORATION_AUTO;
    return (ig_win_decoration_t)((ctx->wins.is_popup[idx] & IG_WIN_F_DEC_MASK) >> IG_WIN_F_DEC_SHIFT);
}

bool ig_win_begin_move(ig_ctx_t *ctx, ig_win_t win) {
    if (!ig_win_resolve(ctx, win, NULL)) return false;
    if (ctx->has_backend && ctx->backend.win_begin_move) {
        return ctx->backend.win_begin_move(ctx->backend.ud, win);
    }
    return false;
}

bool ig_win_begin_resize(ig_ctx_t *ctx, ig_win_t win, ig_win_resize_edge_t edge) {
    if (!ig_win_resolve(ctx, win, NULL)) return false;
    if (edge == IG_WIN_RESIZE_NONE) return false;
    if (ctx->has_backend && ctx->backend.win_begin_resize) {
        return ctx->backend.win_begin_resize(ctx->backend.ud, win, edge);
    }
    return false;
}

bool ig_win_minimize(ig_ctx_t *ctx, ig_win_t win) {
    if (!ig_win_resolve(ctx, win, NULL)) return false;
    if (ctx->has_backend && ctx->backend.win_minimize) {
        return ctx->backend.win_minimize(ctx->backend.ud, win);
    }
    return false;
}

bool ig_win_set_maximized(ig_ctx_t *ctx, ig_win_t win, bool maximized) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return false;
    if (ctx->has_backend && ctx->backend.win_set_maximized) {
        bool ok = ctx->backend.win_set_maximized(ctx->backend.ud, win, maximized);
        if (ok) {
            if (maximized) ctx->wins.is_popup[idx] |= IG_WIN_F_MAXIMIZED;
            else           ctx->wins.is_popup[idx] &= (uint8_t)~IG_WIN_F_MAXIMIZED;
        }
        return ok;
    }
    return false;
}

bool ig_win_toggle_maximize(ig_ctx_t *ctx, ig_win_t win) {
    if (!ig_win_resolve(ctx, win, NULL)) return false;
    return ig_win_set_maximized(ctx, win, !ig_win_is_maximized(ctx, win));
}

bool ig_win_set_fullscreen(ig_ctx_t *ctx, ig_win_t win, bool fullscreen) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return false;
    if (ctx->has_backend && ctx->backend.win_set_fullscreen) {
        bool ok = ctx->backend.win_set_fullscreen(ctx->backend.ud, win, fullscreen);
        if (ok) {
            if (fullscreen) ctx->wins.is_popup[idx] |= IG_WIN_F_FULLSCREEN;
            else            ctx->wins.is_popup[idx] &= (uint8_t)~IG_WIN_F_FULLSCREEN;
        }
        return ok;
    }
    return false;
}

bool ig_win_request_close(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t idx = 0u;
    if (!ig_win_resolve(ctx, win, &idx)) return false;
    ctx->wins.is_popup[idx] |= IG_WIN_F_CLOSE_REQ;
    if (ctx->has_backend && ctx->backend.win_request_close) {
        return ctx->backend.win_request_close(ctx->backend.ud, win);
    }
    return false;
}

bool ig_win_is_maximized(const ig_ctx_t *ctx, ig_win_t win) {
    return (ig_win_query_state(ctx, win) & IG_WIN_STATE_MAXIMIZED) != 0u;
}

bool ig_win_is_fullscreen(const ig_ctx_t *ctx, ig_win_t win) {
    return (ig_win_query_state(ctx, win) & IG_WIN_STATE_FULLSCREEN) != 0u;
}

bool ig_win_has_ssd(const ig_ctx_t *ctx, ig_win_t win) {
    return (ig_win_query_state(ctx, win) & IG_WIN_STATE_HAS_SSD) != 0u;
}

/* ==================== 4. Desktop Notifications ==================== */

bool ig_os_notify(ig_ctx_t *ctx, const ig_notify_desc_t *desc) {
    if (!ctx || !desc || !desc->title || desc->title[0] == '\0') return false;
    if (!ctx->has_backend || !ctx->backend.os_notify) return false;
    return ctx->backend.os_notify(ctx->backend.ud, desc);
}

/* ==================== 5. System Tray (StatusNotifierItem) ==================== */

ig_tray_t ig_os_tray_create(ig_ctx_t *ctx, const ig_tray_desc_t *desc) {
    if (!ctx || !desc) return IG_TRAY_NULL;
    if (!ctx->has_backend || !ctx->backend.tray_create) return IG_TRAY_NULL;
    return ctx->backend.tray_create(ctx->backend.ud, desc);
}

bool ig_os_tray_update(ig_ctx_t *ctx, ig_tray_t tray, const ig_tray_desc_t *desc) {
    if (!ctx || ig_tray_is_null(tray) || !desc) return false;
    if (!ctx->has_backend || !ctx->backend.tray_update) return false;
    return ctx->backend.tray_update(ctx->backend.ud, tray, desc);
}

void ig_os_tray_destroy(ig_ctx_t *ctx, ig_tray_t tray) {
    if (!ctx || ig_tray_is_null(tray)) return;
    if (!ctx->has_backend || !ctx->backend.tray_destroy) return;
    ctx->backend.tray_destroy(ctx->backend.ud, tray);
}

/* ==================== 6. Cross-Platform Persistent App Settings ==================== */

typedef struct {
    char *key;
    char *val;
} ig_pref_entry_t;

struct ig_prefs {
    ig_ctx_t         *ctx;
    ig_alloc_t        alloc;
    char              app_id[65];
    ig_pref_entry_t  *entries;
    uint32_t          count;
    uint32_t          cap;
    ig_prefs_watch_t *watch_head;
};

void ig_prefs_watch_add(ig_prefs_t *prefs, ig_prefs_watch_t *w, ig_prefs_t **owner_ptr) {
    if (!prefs || !w) return;
    w->owner_ptr = owner_ptr;
    w->prev      = NULL;
    w->next      = prefs->watch_head;
    if (prefs->watch_head) prefs->watch_head->prev = w;
    prefs->watch_head = w;
}

void ig_prefs_watch_remove(ig_prefs_t *prefs, ig_prefs_watch_t *w) {
    if (!prefs || !w) return;
    if (w->prev) {
        w->prev->next = w->next;
    } else if (prefs->watch_head == w) {
        prefs->watch_head = w->next;
    }
    if (w->next) w->next->prev = w->prev;
    w->prev = NULL;
    w->next = NULL;
}

bool ig_prefs_sanitize_app_id(const char *app_id, char *out_buf, size_t out_cap) {
    if (!out_buf || out_cap < 2u) return false;
    size_t o = 0u;
    if (app_id) {
        for (size_t i = 0u; app_id[i] != '\0' && o + 1u < out_cap && o < 64u; i++) {
            unsigned char c = (unsigned char)app_id[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '-') {
                out_buf[o++] = (char)c;
            } else if (c == '.') {
                /* Forbid leading '.' and consecutive ".." traversal */
                if (o > 0u && out_buf[o - 1u] != '.') {
                    out_buf[o++] = '.';
                }
            }
        }
    }
    while (o > 0u && out_buf[o - 1u] == '.') o--;
    if (o == 0u) {
        const char *fb = "igni";
        size_t fl = strlen(fb);
        if (fl + 1u > out_cap) {
            out_buf[0] = '\0';
            return false;
        }
        memcpy(out_buf, fb, fl + 1u);
        return true;
    }
    out_buf[o] = '\0';
    return true;
}

static bool ig_prefs_key_valid(const char *key) {
    if (!key || key[0] == '\0') return false;
    size_t len = 0u;
    for (const unsigned char *p = (const unsigned char *)key; *p; p++) {
        if (*p < 0x20u || *p == '=' || *p == 0x7Fu) return false;
        len++;
        if (len > 255u) return false;
    }
    return true;
}

static int32_t ig_prefs_find(const ig_prefs_t *prefs, const char *key) {
    if (!prefs || !key) return -1;
    for (uint32_t i = 0u; i < prefs->count; i++) {
        if (strcmp(prefs->entries[i].key, key) == 0) return (int32_t)i;
    }
    return -1;
}

static bool ig_prefs_parse_buf(ig_prefs_t *prefs, const char *data, size_t len) {
    if (!prefs || !data || len == 0u) return true;
    size_t pos = 0u;
    ig_str_buf_t val_buf;
    ig_str_buf_init(&val_buf, prefs->alloc);

    while (pos < len) {
        size_t lstart = pos;
        while (pos < len && data[pos] != '\n') pos++;
        size_t lend = pos;
        if (pos < len && data[pos] == '\n') pos++;
        while (lend > lstart && data[lend - 1u] == '\r') lend--;
        if (lstart >= lend) continue;
        if (data[lstart] == '#' || data[lstart] == ';') continue;

        size_t eq = lstart;
        while (eq < lend && data[eq] != '=') eq++;
        if (eq == lstart || eq >= lend) continue;

        size_t klen = eq - lstart;
        if (klen > 255u || memchr(data + lstart, '\0', klen) != NULL) continue;
        char kbuf[256];
        memcpy(kbuf, data + lstart, klen);
        kbuf[klen] = '\0';
        if (!ig_prefs_key_valid(kbuf)) continue;

        ig_str_buf_clear(&val_buf);
        for (size_t i = eq + 1u; i < lend; i++) {
            char ch = data[i];
            if (ch == '\\' && i + 1u < lend) {
                char nx = data[++i];
                if (nx == 'n')      ch = '\n';
                else if (nx == 'r') ch = '\r';
                else if (nx == 't') ch = '\t';
                else if (nx == '\\') ch = '\\';
                else                ch = nx;
            }
            (void)ig_str_buf_append(&val_buf, &ch, 1u);
        }
        (void)ig_prefs_set_str(prefs, kbuf, val_buf.data ? val_buf.data : "");
    }

    ig_str_buf_free(&val_buf);
    return true;
}

ig_prefs_t *ig_prefs_open(ig_ctx_t *ctx, const char *app_id) {
    ig_alloc_t a = ctx ? ctx->alloc : ig_alloc_default();
    if (!a.realloc_fn) a = ig_alloc_default();

    ig_prefs_t *p = (ig_prefs_t *)ig_mem_calloc(&a, 1u, sizeof(ig_prefs_t));
    if (!p) return NULL;
    p->ctx   = ctx;
    p->alloc = a;
    (void)ig_prefs_sanitize_app_id(app_id, p->app_id, sizeof(p->app_id));

    if (ctx && ctx->has_backend && ctx->backend.prefs_load) {
        ig_str_buf_t raw;
        ig_str_buf_init(&raw, a);
        if (ctx->backend.prefs_load(ctx->backend.ud, p->app_id, &raw) && raw.data && raw.len > 0u) {
            (void)ig_prefs_parse_buf(p, raw.data, raw.len);
        }
        ig_str_buf_free(&raw);
    }
    return p;
}

void ig_prefs_close(ig_prefs_t *prefs) {
    if (!prefs) return;
    ig_prefs_watch_t *w = prefs->watch_head;
    prefs->watch_head = NULL;
    while (w) {
        ig_prefs_watch_t *nx = w->next;
        if (w->owner_ptr) *w->owner_ptr = NULL;
        w->prev = NULL;
        w->next = NULL;
        w = nx;
    }
    ig_alloc_t a = prefs->alloc;
    for (uint32_t i = 0u; i < prefs->count; i++) {
        ig_mem_free(&a, prefs->entries[i].key);
        ig_mem_free(&a, prefs->entries[i].val);
    }
    ig_mem_free(&a, prefs->entries);
    ig_mem_free(&a, prefs);
}

bool ig_prefs_flush(ig_prefs_t *prefs) {
    if (!prefs || !prefs->ctx || !prefs->ctx->has_backend || !prefs->ctx->backend.prefs_save) {
        return false;
    }
    ig_str_buf_t out;
    ig_str_buf_init(&out, prefs->alloc);
    bool ok = true;
    for (uint32_t i = 0u; i < prefs->count && ok; i++) {
        const char *k = prefs->entries[i].key;
        const char *v = prefs->entries[i].val ? prefs->entries[i].val : "";
        ok = ig_str_buf_append(&out, k, strlen(k)) &&
             ig_str_buf_append(&out, "=", 1u);
        for (size_t j = 0u; ok && v[j] != '\0'; j++) {
            char c = v[j];
            if (c == '\\')      ok = ig_str_buf_append(&out, "\\\\", 2u);
            else if (c == '\n') ok = ig_str_buf_append(&out, "\\n", 2u);
            else if (c == '\r') ok = ig_str_buf_append(&out, "\\r", 2u);
            else if (c == '\t') ok = ig_str_buf_append(&out, "\\t", 2u);
            else                ok = ig_str_buf_append(&out, &c, 1u);
        }
        if (ok) ok = ig_str_buf_append(&out, "\n", 1u);
    }
    bool saved = false;
    if (ok) {
        saved = prefs->ctx->backend.prefs_save(
            prefs->ctx->backend.ud, prefs->app_id,
            out.data ? out.data : "", out.len);
    }
    ig_str_buf_free(&out);
    return saved;
}

bool ig_prefs_has(const ig_prefs_t *prefs, const char *key) {
    return ig_prefs_find(prefs, key) >= 0;
}

bool ig_prefs_remove(ig_prefs_t *prefs, const char *key) {
    int32_t idx = ig_prefs_find(prefs, key);
    if (idx < 0) return false;
    uint32_t u = (uint32_t)idx;
    ig_mem_free(&prefs->alloc, prefs->entries[u].key);
    ig_mem_free(&prefs->alloc, prefs->entries[u].val);
    for (uint32_t i = u + 1u; i < prefs->count; i++) {
        prefs->entries[i - 1u] = prefs->entries[i];
    }
    prefs->count--;
    return true;
}

void ig_prefs_clear(ig_prefs_t *prefs) {
    if (!prefs) return;
    for (uint32_t i = 0u; i < prefs->count; i++) {
        ig_mem_free(&prefs->alloc, prefs->entries[i].key);
        ig_mem_free(&prefs->alloc, prefs->entries[i].val);
    }
    prefs->count = 0u;
}

uint32_t ig_prefs_count(const ig_prefs_t *prefs) {
    return prefs ? prefs->count : 0u;
}

const char *ig_prefs_get_str(const ig_prefs_t *prefs, const char *key, const char *fallback) {
    int32_t idx = ig_prefs_find(prefs, key);
    if (idx < 0) return fallback;
    return prefs->entries[idx].val ? prefs->entries[idx].val : "";
}

static bool ig_os_parse_i32_exact(const char *s, int32_t *out) {
    if (!s || !s[0] || !out) return false;
    size_t i = 0u;
    bool neg = false;
    if (s[i] == '-') { neg = true; i++; }
    else if (s[i] == '+') { i++; }
    if (s[i] < '0' || s[i] > '9') return false;
    uint64_t acc = 0u;
    uint64_t limit = neg ? 2147483648ULL : 2147483647ULL;
    while (s[i] >= '0' && s[i] <= '9') {
        acc = acc * 10ULL + (uint64_t)(s[i] - '0');
        if (acc > limit) return false;
        i++;
    }
    if (s[i] != '\0') return false;
    *out = neg ? (acc == 2147483648ULL ? (int32_t)(-2147483647 - 1) : -(int32_t)acc)
               : (int32_t)acc;
    return true;
}

static bool ig_os_parse_f32_exact(const char *s, float *out) {
    if (!s || !s[0] || !out) return false;
    size_t i = 0u;
    bool neg = false;
    if (s[i] == '-') { neg = true; i++; }
    else if (s[i] == '+') { i++; }
    bool any_digit = false;
    double val = 0.0;
    while (s[i] >= '0' && s[i] <= '9') {
        any_digit = true;
        val = val * 10.0 + (double)(s[i] - '0');
        i++;
    }
    if (s[i] == '.') {
        i++;
        double frac = 0.1;
        while (s[i] >= '0' && s[i] <= '9') {
            any_digit = true;
            val += (double)(s[i] - '0') * frac;
            frac *= 0.1;
            i++;
        }
    }
    if (!any_digit) return false;
    if (s[i] == 'e' || s[i] == 'E') {
        i++;
        bool eneg = false;
        if (s[i] == '-') { eneg = true; i++; }
        else if (s[i] == '+') { i++; }
        if (s[i] < '0' || s[i] > '9') return false;
        int exp = 0;
        while (s[i] >= '0' && s[i] <= '9') {
            if (exp < 1000) exp = exp * 10 + (s[i] - '0');
            i++;
        }
        if (exp > 45) return false;
        double p = 1.0;
        for (int k = 0; k < exp; k++) p *= 10.0;
        val = eneg ? (val / p) : (val * p);
    }
    if (s[i] != '\0') return false;
    if (neg) val = -val;
    float f = (float)val;
    if (!isfinite(f)) return false;
    *out = f;
    return true;
}

int32_t ig_prefs_get_i32(const ig_prefs_t *prefs, const char *key, int32_t fallback) {
    const char *s = ig_prefs_get_str(prefs, key, NULL);
    int32_t v = 0;
    return (s && ig_os_parse_i32_exact(s, &v)) ? v : fallback;
}

float ig_prefs_get_f32(const ig_prefs_t *prefs, const char *key, float fallback) {
    const char *s = ig_prefs_get_str(prefs, key, NULL);
    float v = 0.0f;
    return (s && ig_os_parse_f32_exact(s, &v)) ? v : fallback;
}

bool ig_prefs_get_bool(const ig_prefs_t *prefs, const char *key, bool fallback) {
    const char *s = ig_prefs_get_str(prefs, key, NULL);
    if (!s) return fallback;
    size_t sl = strlen(s);
    if (strcmp(s, "1") == 0 || (sl == 4u && ig_os_starts_with_ci(s, sl, "true"))) return true;
    if (strcmp(s, "0") == 0 || (sl == 5u && ig_os_starts_with_ci(s, sl, "false"))) return false;
    if (sl == 3u && ig_os_starts_with_ci(s, sl, "yes")) return true;
    if (sl == 2u && ig_os_starts_with_ci(s, sl, "no")) return false;
    return fallback;
}

bool ig_prefs_set_str(ig_prefs_t *prefs, const char *key, const char *val) {
    if (!prefs || !ig_prefs_key_valid(key)) return false;
    const char *v = val ? val : "";
    int32_t idx = ig_prefs_find(prefs, key);
    if (idx >= 0) {
        char *nv = ig_strdup_alloc(&prefs->alloc, v);
        if (!nv) return false;
        ig_mem_free(&prefs->alloc, prefs->entries[idx].val);
        prefs->entries[idx].val = nv;
        return true;
    }
    if (prefs->count >= prefs->cap) {
        uint32_t ncap = prefs->cap ? prefs->cap * 2u : 16u;
        ig_pref_entry_t *ne = (ig_pref_entry_t *)ig_mem_realloc(
            &prefs->alloc, prefs->entries, (size_t)ncap * sizeof(ig_pref_entry_t));
        if (!ne) return false;
        prefs->entries = ne;
        prefs->cap = ncap;
    }
    char *nk = ig_strdup_alloc(&prefs->alloc, key);
    char *nv = ig_strdup_alloc(&prefs->alloc, v);
    if (!nk || !nv) {
        ig_mem_free(&prefs->alloc, nk);
        ig_mem_free(&prefs->alloc, nv);
        return false;
    }
    prefs->entries[prefs->count].key = nk;
    prefs->entries[prefs->count].val = nv;
    prefs->count++;
    return true;
}

bool ig_prefs_set_i32(ig_prefs_t *prefs, const char *key, int32_t val) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", (int)val);
    return ig_prefs_set_str(prefs, key, buf);
}

bool ig_prefs_set_f32(ig_prefs_t *prefs, const char *key, float val) {
    if (!isfinite(val)) return false;
    /* Locale-independent fixed-point / decimal formatting (never emits locale commas) */
    char buf[64];
    double d = (double)val;
    bool neg = d < 0.0;
    if (neg) d = -d;
    if (d == 0.0) {
        return ig_prefs_set_str(prefs, key, "0");
    }
    if (d >= 1e9 || d < 1e-6) {
        /* Fallback scientific notation for extreme magnitudes */
        int exp = 0;
        while (d >= 10.0) { d /= 10.0; exp++; }
        while (d < 1.0)   { d *= 10.0; exp--; }
        uint64_t scaled = (uint64_t)(d * 1000000.0 + 0.5);
        uint64_t whole = scaled / 1000000ULL;
        uint64_t frac  = scaled % 1000000ULL;
        if (whole >= 10ULL) { whole = 1ULL; frac = 0ULL; exp++; }
        snprintf(buf, sizeof(buf), "%s%u.%06ue%s%d",
                 neg ? "-" : "", (unsigned)whole, (unsigned)frac,
                 exp >= 0 ? "+" : "", exp);
        return ig_prefs_set_str(prefs, key, buf);
    }
    uint64_t scaled = (uint64_t)(d * 1000000.0 + 0.5);
    uint64_t whole  = scaled / 1000000ULL;
    uint64_t frac   = scaled % 1000000ULL;
    char fbuf[8];
    snprintf(fbuf, sizeof(fbuf), "%06u", (unsigned)frac);
    size_t fl = 6u;
    while (fl > 0u && fbuf[fl - 1u] == '0') fl--;
    fbuf[fl] = '\0';
    if (fl == 0u) {
        snprintf(buf, sizeof(buf), "%s%llu", neg ? "-" : "", (unsigned long long)whole);
    } else {
        snprintf(buf, sizeof(buf), "%s%llu.%s", neg ? "-" : "", (unsigned long long)whole, fbuf);
    }
    return ig_prefs_set_str(prefs, key, buf);
}

bool ig_prefs_set_bool(ig_prefs_t *prefs, const char *key, bool val) {
    return ig_prefs_set_str(prefs, key, val ? "true" : "false");
}

/* ==================== 7. External URL Open ==================== */

bool ig_os_open_url(ig_ctx_t *ctx, const char *url) {
    if (!ctx || !ig_url_is_safe(url)) return false;
    if (ctx->has_backend && ctx->backend.open_url) {
        return ctx->backend.open_url(ctx->backend.ud, url);
    }
    return false;
}
