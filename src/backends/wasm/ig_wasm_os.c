/*
 * Igni v0.4.0 — Opt-In Freestanding WebAssembly OS Plumbing Bundle
 * Archived into build/wasm/libigni_wasm_os.a: ONLY extracted by wasm-ld when the app
 * calls ig_os_* / ig_prefs_* / ig_win_* chrome APIs, guaranteeing 0 B overhead in
 * minimal apps such as site/igni_hello.wasm.
 */

#include "../../core/ig_os.c"

#include <stdlib.h>

/* Internal accessors provided by src/backends/wasm/ig_wasm.c */
extern ig_ctx_t *ig_wasm_internal_ctx(void);
extern ig_win_t  ig_wasm_internal_primary_win(void);
extern void      ig_wasm_internal_mark_dirty(void);

/* Imported JS Host OS Plumbing Functions (site/igni_host.js) */
extern uint32_t ig_wasm_js_file_open(uint32_t req_id, const char *accept_ptr, uint32_t accept_len,
                                     uint32_t multi, uint32_t directories);
extern uint32_t ig_wasm_js_file_save(uint32_t req_id, const char *name_ptr, uint32_t name_len,
                                     const char *accept_ptr, uint32_t accept_len);
extern uint32_t ig_wasm_js_set_fullscreen(uint32_t enabled);
extern uint32_t ig_wasm_js_is_fullscreen(void);
extern uint32_t ig_wasm_js_notify(const char *title_ptr, uint32_t title_len,
                                  const char *body_ptr, uint32_t body_len,
                                  const char *tag_ptr, uint32_t tag_len);
extern uint32_t ig_wasm_js_prefs_load(const char *app_ptr, uint32_t app_len,
                                      char *out_ptr, uint32_t out_cap);
extern uint32_t ig_wasm_js_prefs_save(const char *app_ptr, uint32_t app_len,
                                      const char *data_ptr, uint32_t data_len);

#define WASM_MAX_FILE_REQS 8u

typedef struct {
    bool              active;
    uint32_t          req_id;
    ig_file_dialog_cb cb;
    void             *ud;
} wasm_file_req_t;

static wasm_file_req_t g_wasm_file_reqs[WASM_MAX_FILE_REQS];
static uint32_t        g_wasm_file_req_seq = 0u;
static char           *g_wasm_os_xfer_buf  = NULL;
static uint32_t        g_wasm_os_xfer_cap  = 0u;

static void wasm_build_accept(const ig_file_dialog_opts_t *opts, char *buf, size_t cap) {
    if (!buf || cap == 0u) return;
    buf[0] = '\0';
    if (!opts || !opts->filters || opts->filter_count == 0u) return;
    size_t pos = 0u;
    for (uint32_t i = 0u; i < opts->filter_count; i++) {
        const char *exts = opts->filters[i].extensions;
        if (!exts || !exts[0]) continue;
        const char *p = exts;
        while (*p && pos + 4u < cap) {
            while (*p == ',' || *p == ' ' || *p == ';') p++;
            if (!*p) break;
            const char *s = p;
            while (*p && *p != ',' && *p != ';') p++;
            size_t n = (size_t)(p - s);
            while (n > 0u && s[n - 1u] == ' ') n--;
            if (n == 0u) continue;
            if (pos > 0u && pos + 1u < cap) buf[pos++] = ',';
            bool is_mime = (memchr(s, '/', n) != NULL);
            if (!is_mime && s[0] == '*' && n > 1u && s[1] == '.') {
                s++;
                n--;
            }
            if (!is_mime && s[0] != '.' && pos + 1u < cap) buf[pos++] = '.';
            if (pos + n >= cap) n = cap - 1u - pos;
            memcpy(buf + pos, s, n);
            pos += n;
        }
    }
    buf[pos] = '\0';
}

static bool wasm_os_file_open(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                              ig_file_dialog_cb cb, void *cb_ud) {
    (void)ud; (void)win;
    if (!cb) return false;
    wasm_file_req_t *slot = NULL;
    for (uint32_t i = 0u; i < WASM_MAX_FILE_REQS; i++) {
        if (!g_wasm_file_reqs[i].active) { slot = &g_wasm_file_reqs[i]; break; }
    }
    if (!slot) return false;

    char accept[256];
    wasm_build_accept(opts, accept, sizeof(accept));
    uint32_t req_id = ++g_wasm_file_req_seq;
    if (req_id == 0u) req_id = ++g_wasm_file_req_seq;
    slot->active = true;
    slot->req_id = req_id;
    slot->cb     = cb;
    slot->ud     = cb_ud;

    uint32_t ok = ig_wasm_js_file_open(
        req_id, accept, (uint32_t)strlen(accept),
        (opts && opts->multi_select) ? 1u : 0u,
        (opts && opts->directories) ? 1u : 0u);
    if (!ok) {
        slot->active = false;
        return false;
    }
    return true;
}

static bool wasm_os_file_save(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                              ig_file_dialog_cb cb, void *cb_ud) {
    (void)ud; (void)win;
    if (!cb) return false;
    wasm_file_req_t *slot = NULL;
    for (uint32_t i = 0u; i < WASM_MAX_FILE_REQS; i++) {
        if (!g_wasm_file_reqs[i].active) { slot = &g_wasm_file_reqs[i]; break; }
    }
    if (!slot) return false;

    char accept[256];
    wasm_build_accept(opts, accept, sizeof(accept));
    const char *name = (opts && opts->default_name && opts->default_name[0])
                     ? opts->default_name : "untitled.txt";
    uint32_t req_id = ++g_wasm_file_req_seq;
    if (req_id == 0u) req_id = ++g_wasm_file_req_seq;
    slot->active = true;
    slot->req_id = req_id;
    slot->cb     = cb;
    slot->ud     = cb_ud;

    uint32_t ok = ig_wasm_js_file_save(
        req_id, name, (uint32_t)strlen(name),
        accept, (uint32_t)strlen(accept));
    if (!ok) {
        slot->active = false;
        return false;
    }
    return true;
}

static bool wasm_os_win_set_fullscreen(void *ud, ig_win_t win, bool fullscreen) {
    (void)ud; (void)win;
    return ig_wasm_js_set_fullscreen(fullscreen ? 1u : 0u) != 0u;
}

static uint32_t wasm_os_win_get_state(void *ud, ig_win_t win) {
    (void)ud; (void)win;
    return ig_wasm_js_is_fullscreen() ? IG_WIN_STATE_FULLSCREEN : 0u;
}

static bool wasm_os_notify(void *ud, const ig_notify_desc_t *desc) {
    (void)ud;
    if (!desc || !desc->title || !desc->title[0]) return false;
    const char *body = desc->body ? desc->body : "";
    const char *tag  = desc->tag  ? desc->tag  : "";
    return ig_wasm_js_notify(desc->title, (uint32_t)strlen(desc->title),
                             body, (uint32_t)strlen(body),
                             tag, (uint32_t)strlen(tag)) != 0u;
}

static bool wasm_os_prefs_load(void *ud, const char *app_id, ig_str_buf_t *out_data) {
    (void)ud;
    if (!app_id || !out_data) return false;
    uint32_t alen = (uint32_t)strlen(app_id);
    uint32_t need = ig_wasm_js_prefs_load(app_id, alen, NULL, 0u);
    if (need == 0u) return false;
    if (need > 2u * 1024u * 1024u) return false;
    char *tmp = (char *)malloc((size_t)need + 1u);
    if (!tmp) return false;
    uint32_t got = ig_wasm_js_prefs_load(app_id, alen, tmp, need);
    bool ok = (got > 0u && got <= need) && ig_str_buf_set(out_data, tmp, (size_t)got);
    free(tmp);
    return ok;
}

static bool wasm_os_prefs_save(void *ud, const char *app_id, const char *data, size_t len) {
    (void)ud;
    if (!app_id) return false;
    return ig_wasm_js_prefs_save(app_id, (uint32_t)strlen(app_id),
                                 data ? data : "", (uint32_t)len) != 0u;
}

/* Strong definition overriding weak declaration in src/backends/wasm/ig_wasm.c */
void ig_wasm_os_attach(ig_backend_vtable_t *vt) {
    if (!vt) return;
    vt->file_open          = wasm_os_file_open;
    vt->file_save          = wasm_os_file_save;
    vt->win_set_fullscreen = wasm_os_win_set_fullscreen;
    vt->win_get_state      = wasm_os_win_get_state;
    vt->os_notify          = wasm_os_notify;
    vt->prefs_load         = wasm_os_prefs_load;
    vt->prefs_save         = wasm_os_prefs_save;
}

/* ==================== Exported JS -> WASM OS Callbacks ==================== */

__attribute__((export_name("ig_wasm_os_alloc")))
char *ig_wasm_os_alloc(uint32_t len) {
    if (len > 1024u * 1024u) return NULL;
    uint32_t need = len + 1u;
    if (need > g_wasm_os_xfer_cap) {
        char *nb = (char *)realloc(g_wasm_os_xfer_buf, (size_t)need);
        if (!nb) return NULL;
        g_wasm_os_xfer_buf = nb;
        g_wasm_os_xfer_cap = need;
    }
    return g_wasm_os_xfer_buf;
}

static uint32_t wasm_split_lines(char *buf, uint32_t len, const char **out_ptrs, uint32_t max_ptrs) {
    uint32_t count = 0u;
    uint32_t pos = 0u;
    while (pos < len && count < max_ptrs) {
        uint32_t s = pos;
        while (pos < len && buf[pos] != '\n') pos++;
        uint32_t e = pos;
        if (pos < len && buf[pos] == '\n') pos++;
        while (e > s && buf[e - 1u] == '\r') e--;
        if (e > s) {
            buf[e] = '\0';
            out_ptrs[count++] = buf + s;
        }
    }
    return count;
}

__attribute__((export_name("ig_wasm_on_file_dialog")))
void ig_wasm_on_file_dialog(uint32_t req_id, uint32_t cancelled, char *names_ptr, uint32_t names_len) {
    wasm_file_req_t *slot = NULL;
    for (uint32_t i = 0u; i < WASM_MAX_FILE_REQS; i++) {
        if (g_wasm_file_reqs[i].active && g_wasm_file_reqs[i].req_id == req_id) {
            slot = &g_wasm_file_reqs[i];
            break;
        }
    }
    if (!slot) return;
    ig_file_dialog_cb cb = slot->cb;
    void *cb_ud = slot->ud;
    slot->active = false;

    ig_ctx_t *ctx = ig_wasm_internal_ctx();
    if (!ctx || !cb) return;

    const char *ptrs[256];
    uint32_t count = 0u;
    if (!cancelled && names_ptr && names_len > 0u) {
        names_ptr[names_len] = '\0';
        count = wasm_split_lines(names_ptr, names_len, ptrs, 256u);
    }

    ig_file_dialog_result_t res;
    res.cancelled = (cancelled != 0u) || (count == 0u);
    res.paths     = res.cancelled ? NULL : ptrs;
    res.count     = res.cancelled ? 0u : count;
    cb(ctx, &res, cb_ud);
    ig_wasm_internal_mark_dirty();
}

__attribute__((export_name("ig_wasm_file_drop")))
void ig_wasm_file_drop(float x, float y, char *names_ptr, uint32_t names_len, double time_ms) {
    ig_ctx_t *ctx = ig_wasm_internal_ctx();
    ig_win_t  win = ig_wasm_internal_primary_win();
    if (!ctx || ig_win_is_null(win) || !names_ptr || names_len == 0u) return;

    const char *ptrs[256];
    names_ptr[names_len] = '\0';
    uint32_t count = wasm_split_lines(names_ptr, names_len, ptrs, 256u);
    if (count == 0u) return;

    (void)ig_input_file_drop(ctx, win, x, y, ptrs, count, (uint64_t)time_ms);
    ig_wasm_internal_mark_dirty();
}
