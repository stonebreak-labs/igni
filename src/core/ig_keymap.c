/*
 * src/core/ig_keymap.c — Unified Scoped Keymap & Command Registry (Pure ISO C11)
 *
 * Scope-owned command table with portable chord parsing, automatic text-input
 * bare-mnemonic suppression, and UAF/hijack-proof single-source-of-truth
 * projections to the Ctrl+K Command Palette, tooltips, and context menus.
 * Isolated unit: dead-code-stripped to 0 B when unused.
 */
#include "ig_internal.h"
#include "ig_keymap.h"

#include <stdio.h>
#include <string.h>

#define IG_KM_SLAB_CAP 32u

typedef struct ig_km_entry {
    ig_keymap_t    *owner;
    uint32_t        id;
    uint32_t        token; /* Monotonic non-zero token preventing UAF & slot-reuse hijack */
    char           *category;
    char           *label;
    char           *chord;
    ig_icon_t       icon;
    ig_sig_t        disabled_sig;
    bool            disabled;
    bool            alive;
    bool            has_chord;
    bool            is_char_mnemonic;
    bool            is_shifted_punct;
    uint32_t        key;
    uint32_t        mods;
    ig_cmd_exec_fn  on_exec;
    void           *ud;
} ig_km_entry_t;

typedef struct ig_km_slab {
    struct ig_km_slab *next;
    uint32_t           used;
    ig_km_entry_t      items[IG_KM_SLAB_CAP];
} ig_km_slab_t;

struct ig_keymap {
    ig_alloc_t        alloc;
    ig_ctx_t         *ctx;
    ig_win_t          win;
    ig_node_t         win_root;
    uint32_t          listener_id;
    bool              is_win_service;
    ig_km_slab_t     *slabs;
    ig_km_slab_t     *tail_slab;
    uint32_t          alive_count;
    struct ig_keymap *next_km;
};

/* Forward declaration needed by cleanup & sync */
static void ig_keymap_palette_thunk(ig_ctx_t *ctx, uint32_t cmd_id, void *ud);

/* ==================== Pure ISO C11 Case-Insensitive Helpers ==================== */

static char km_tolower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool km_eq_ci(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (km_tolower(*a) != km_tolower(*b)) return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool km_starts_ci(const char *s, const char *prefix, size_t n) {
    for (size_t i = 0u; i < n; i++) {
        if (s[i] == '\0' || km_tolower(s[i]) != km_tolower(prefix[i])) return false;
    }
    return true;
}

static bool km_is_shifted_punct_ch(uint32_t ch) {
    switch (ch) {
        case '?': case '!': case '@': case '#': case '$': case '%': case '^':
        case '&': case '*': case '(': case ')': case '_': case '+': case '{':
        case '}': case '|': case ':': case '"': case '<': case '>': case '~':
            return true;
        default:
            return false;
    }
}

static uint32_t km_canon_key(uint32_t key) {
    if (key == IG_KEY_0)     return IG_KEY_CHAR + (uint32_t)'0';
    if (key == IG_KEY_PLUS)  return IG_KEY_CHAR + (uint32_t)'+';
    if (key == IG_KEY_MINUS) return IG_KEY_CHAR + (uint32_t)'-';
    if (key >= IG_KEY_CHAR) {
        uint32_t ch = key - IG_KEY_CHAR;
        if (ch == '=') return IG_KEY_CHAR + (uint32_t)'+';
        if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';
        return IG_KEY_CHAR + ch;
    }
    return key;
}

static bool km_key_is_char_mnemonic(uint32_t key) {
    if (key >= IG_KEY_CHAR) return true;
    if (key == IG_KEY_SPACE || key == IG_KEY_PLUS || key == IG_KEY_MINUS || key == IG_KEY_0) {
        return true;
    }
    return false;
}

/* ==================== Portable Chord Parser ==================== */

static bool km_parse_chord_ex(const char *chord, uint32_t *out_key, uint32_t *out_mods,
                              bool *out_shifted_punct) {
    if (!chord || !chord[0]) return false;
    const char *p = chord;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p) return false;

    uint32_t mods = 0u;
    for (;;) {
        if (km_starts_ci(p, "Ctrl+", 5u))         { mods |= IG_MOD_CTRL;  p += 5u; }
        else if (km_starts_ci(p, "Control+", 8u)) { mods |= IG_MOD_CTRL;  p += 8u; }
        else if (km_starts_ci(p, "Shift+", 6u))   { mods |= IG_MOD_SHIFT; p += 6u; }
        else if (km_starts_ci(p, "Alt+", 4u))     { mods |= IG_MOD_ALT;   p += 4u; }
        else if (km_starts_ci(p, "Option+", 7u))  { mods |= IG_MOD_ALT;   p += 7u; }
        else if (km_starts_ci(p, "Super+", 6u))   { mods |= IG_MOD_SUPER; p += 6u; }
        else if (km_starts_ci(p, "Cmd+", 4u))     { mods |= IG_MOD_SUPER; p += 4u; }
        else if (km_starts_ci(p, "Meta+", 5u))    { mods |= IG_MOD_SUPER; p += 5u; }
        else break;
        while (*p == ' ' || *p == '\t') p++;
    }

    size_t len = strlen(p);
    while (len > 0u && (p[len - 1u] == ' ' || p[len - 1u] == '\t')) len--;
    if (len == 0u || len >= 32u) return false;

    char tok[32];
    memcpy(tok, p, len);
    tok[len] = '\0';

    uint32_t key = IG_KEY_NONE;
    bool shifted_punct = false;
    if (km_eq_ci(tok, "Enter") || km_eq_ci(tok, "Return"))        key = IG_KEY_ENTER;
    else if (km_eq_ci(tok, "Escape") || km_eq_ci(tok, "Esc"))     key = IG_KEY_ESCAPE;
    else if (km_eq_ci(tok, "Space"))                              key = IG_KEY_SPACE;
    else if (km_eq_ci(tok, "Tab"))                                key = IG_KEY_TAB;
    else if (km_eq_ci(tok, "Backspace"))                          key = IG_KEY_BACKSPACE;
    else if (km_eq_ci(tok, "Delete") || km_eq_ci(tok, "Del"))     key = IG_KEY_DELETE;
    else if (km_eq_ci(tok, "Up") || km_eq_ci(tok, "ArrowUp"))     key = IG_KEY_UP;
    else if (km_eq_ci(tok, "Down") || km_eq_ci(tok, "ArrowDown")) key = IG_KEY_DOWN;
    else if (km_eq_ci(tok, "Left") || km_eq_ci(tok, "ArrowLeft")) key = IG_KEY_LEFT;
    else if (km_eq_ci(tok, "Right") || km_eq_ci(tok, "ArrowRight")) key = IG_KEY_RIGHT;
    else if (km_eq_ci(tok, "Home"))                               key = IG_KEY_HOME;
    else if (km_eq_ci(tok, "End"))                                key = IG_KEY_END;
    else if (km_eq_ci(tok, "PageUp") || km_eq_ci(tok, "PgUp"))    key = IG_KEY_PAGE_UP;
    else if (km_eq_ci(tok, "PageDown") || km_eq_ci(tok, "PgDn"))  key = IG_KEY_PAGE_DOWN;
    else if (km_eq_ci(tok, "F2"))                                 key = IG_KEY_F2;
    else if (km_eq_ci(tok, "F3"))                                 key = IG_KEY_F3;
    else if (km_eq_ci(tok, "F10"))                                key = IG_KEY_F10;
    else if (km_eq_ci(tok, "Plus") || strcmp(tok, "+") == 0) {
        key = IG_KEY_PLUS;
        shifted_punct = true;
    } else if (km_eq_ci(tok, "Equal") || strcmp(tok, "=") == 0) {
        key = IG_KEY_PLUS;
        shifted_punct = false;
    } else if (km_eq_ci(tok, "Minus") || strcmp(tok, "-") == 0) {
        key = IG_KEY_MINUS;
    } else if (km_eq_ci(tok, "Slash")) {
        key = IG_KEY_CHAR + (uint32_t)'/';
    } else if (km_eq_ci(tok, "Backslash")) {
        key = IG_KEY_CHAR + (uint32_t)'\\';
    } else if (km_eq_ci(tok, "Comma")) {
        key = IG_KEY_CHAR + (uint32_t)',';
    } else if (km_eq_ci(tok, "Period")) {
        key = IG_KEY_CHAR + (uint32_t)'.';
    } else if (km_eq_ci(tok, "BracketLeft")) {
        key = IG_KEY_CHAR + (uint32_t)'[';
    } else if (km_eq_ci(tok, "BracketRight")) {
        key = IG_KEY_CHAR + (uint32_t)']';
    } else if (len == 1u) {
        unsigned char c = (unsigned char)tok[0];
        if (c < 0x21u || c > 0x7Eu) return false;
        if (c == '0') {
            key = IG_KEY_0;
        } else {
            if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
            key = IG_KEY_CHAR + (uint32_t)c;
            shifted_punct = km_is_shifted_punct_ch((uint32_t)c);
        }
    }

    if (key == IG_KEY_NONE) return false;
    if (out_key)           *out_key           = key;
    if (out_mods)          *out_mods          = mods;
    if (out_shifted_punct) *out_shifted_punct = shifted_punct;
    return true;
}

bool ig_keymap_parse_chord(const char *chord, uint32_t *out_key, uint32_t *out_mods) {
    return km_parse_chord_ex(chord, out_key, out_mods, NULL);
}

/* ==================== Internal Storage & Lookup ==================== */

static bool km_is_live(const ig_ctx_t *ctx, const ig_keymap_t *km) {
    if (!ctx || !km) return false;
    for (const ig_keymap_t *it = (const ig_keymap_t *)ctx->keymap_head; it; it = it->next_km) {
        if (it == km) return true;
    }
    return false;
}

static uint32_t km_next_token(ig_ctx_t *ctx) {
    if (!ctx) return 0u;
    uint32_t tok = ++ctx->keymap_next_token;
    if (tok == 0u) tok = ++ctx->keymap_next_token;
    return tok;
}

static bool km_entry_disabled(const ig_keymap_t *km, const ig_km_entry_t *e) {
    if (!km || !e || !e->alive) return true;
    if (e->disabled) return true;
    if (!ig_sig_is_null(e->disabled_sig) && ig_sig_get_bool(km->ctx, e->disabled_sig)) {
        return true;
    }
    return false;
}

static ig_km_entry_t *km_find(const ig_keymap_t *km, uint32_t cmd_id) {
    if (!km || cmd_id == 0u) return NULL;
    for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
        for (uint32_t i = 0u; i < sl->used; i++) {
            if (sl->items[i].alive && sl->items[i].id == cmd_id) {
                return &sl->items[i];
            }
        }
    }
    return NULL;
}

static ig_km_entry_t *km_find_by_token(const ig_ctx_t *ctx, uint32_t token) {
    if (!ctx || token == 0u) return NULL;
    for (ig_keymap_t *km = (ig_keymap_t *)ctx->keymap_head; km; km = km->next_km) {
        for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
            for (uint32_t i = 0u; i < sl->used; i++) {
                if (sl->items[i].alive && sl->items[i].token == token) {
                    return &sl->items[i];
                }
            }
        }
    }
    return NULL;
}

static void km_entry_free_strings(ig_keymap_t *km, ig_km_entry_t *e) {
    ig_mem_free(&km->alloc, e->category);
    ig_mem_free(&km->alloc, e->label);
    ig_mem_free(&km->alloc, e->chord);
    e->category = NULL;
    e->label    = NULL;
    e->chord    = NULL;
}

static ig_km_entry_t *km_alloc_slot(ig_keymap_t *km) {
    for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
        for (uint32_t i = 0u; i < sl->used; i++) {
            if (!sl->items[i].alive) {
                memset(&sl->items[i], 0, sizeof(ig_km_entry_t));
                return &sl->items[i];
            }
        }
    }
    if (!km->tail_slab || km->tail_slab->used >= IG_KM_SLAB_CAP) {
        ig_km_slab_t *ns = (ig_km_slab_t *)ig_mem_calloc(&km->alloc, 1u, sizeof(ig_km_slab_t));
        if (!ns) return NULL;
        if (km->tail_slab) km->tail_slab->next = ns;
        else               km->slabs = ns;
        km->tail_slab = ns;
    }
    ig_km_entry_t *slot = &km->tail_slab->items[km->tail_slab->used++];
    memset(slot, 0, sizeof(ig_km_entry_t));
    return slot;
}

/* ==================== Event Listener & Cleanup ==================== */

static bool km_event_matches(const ig_km_entry_t *e, uint32_t ev_canon_key, uint32_t ev_mods) {
    if (!e->has_chord) return false;
    uint32_t want_key = km_canon_key(e->key);
    if (ev_canon_key != want_key) return false;

    uint32_t norm_mods = ev_mods & (IG_MOD_CTRL | IG_MOD_SHIFT | IG_MOD_ALT | IG_MOD_SUPER);
    if (norm_mods == e->mods) return true;
    /* Shifted punctuation chords like "?" or "Ctrl+?" also match with IG_MOD_SHIFT held */
    if ((e->mods & IG_MOD_SHIFT) == 0u && e->is_shifted_punct &&
        norm_mods == (e->mods | IG_MOD_SHIFT)) {
        return true;
    }
    return false;
}

static void ig_keymap_on_key(ig_ev_t *ev, void *ud) {
    ig_keymap_t *km = (ig_keymap_t *)ud;
    if (!km || !ev || !ev->ctx) return;
    if (ev->prevent_default || ev->stop_propagation) return;

    uint32_t ev_key = ev->key;
    if (ev_key == IG_KEY_NONE && ev->text[0] >= 0x21 && ev->text[0] <= 0x7E && ev->text[1] == '\0') {
        ev_key = IG_KEY_CHAR + (uint32_t)(unsigned char)ev->text[0];
    }
    if (ev_key == IG_KEY_NONE) return;
    uint32_t ev_canon = km_canon_key(ev_key);
    bool in_text = ig_focus_is_text_input(ev->ctx);

    for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
        for (uint32_t i = 0u; i < sl->used; i++) {
            ig_km_entry_t *e = &sl->items[i];
            if (!e->alive || !e->has_chord) continue;
            if (!km_event_matches(e, ev_canon, ev->mods)) continue;
            bool bare = ((e->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u);
            if (in_text && bare && e->is_char_mnemonic) continue;
            if (km_entry_disabled(km, e)) continue;
            ev->prevent_default  = true;
            ev->stop_propagation = true;
            if (e->on_exec) e->on_exec(ev->ctx, e->id, e->ud);
            return;
        }
    }
}

static void ig_keymap_cleanup(void *ud) {
    ig_keymap_t *km = (ig_keymap_t *)ud;
    if (!km) return;
    if (km->ctx) {
        /* Prune any window-palette entries pointing at this dying keymap */
        uint32_t widx = 0u;
        if (ig_win_resolve(km->ctx, km->win, &widx) && km->ctx->wins.svc_palette[widx]) {
            ig_palette_remove_by_ud((ig_palette_t *)km->ctx->wins.svc_palette[widx],
                                    ig_keymap_palette_thunk, km);
        }
        ig_keymap_t **pp = (ig_keymap_t **)&km->ctx->keymap_head;
        while (*pp) {
            if (*pp == km) {
                *pp = km->next_km;
                break;
            }
            pp = &(*pp)->next_km;
        }
        if (km->listener_id != 0u && ig_node_is_alive(km->ctx, km->win_root)) {
            ig_node_off(km->ctx, km->win_root, km->listener_id);
        }
    }
    ig_alloc_t a = km->alloc;
    ig_km_slab_t *sl = km->slabs;
    while (sl) {
        ig_km_slab_t *next = sl->next;
        for (uint32_t i = 0u; i < sl->used; i++) {
            km_entry_free_strings(km, &sl->items[i]);
        }
        ig_mem_free(&a, sl);
        sl = next;
    }
    ig_mem_free(&a, km);
}

/* ==================== Lifecycle & Public API ==================== */

ig_keymap_t *ig_keymap_create(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx || !ig_win_resolve(ctx, win, NULL)) return NULL;
    ig_node_t root = ig_win_root(ctx, win);
    if (ig_node_is_null(root)) return NULL;

    ig_keymap_t *km = (ig_keymap_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_keymap_t));
    if (!km) return NULL;
    km->alloc    = ctx->alloc;
    km->ctx      = ctx;
    km->win      = win;
    km->win_root = root;
    km->next_km  = (ig_keymap_t *)ctx->keymap_head;
    ctx->keymap_head = km;

    ig_on_cleanup(ctx, ig_keymap_cleanup, km);
    km->listener_id = ig_node_on(ctx, root, IG_EV_KEY_DOWN, false, ig_keymap_on_key, km);
    return km;
}

ig_keymap_t *ig_win_keymap(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return NULL;
    for (ig_keymap_t *it = (ig_keymap_t *)ctx->keymap_head; it; it = it->next_km) {
        if (it->is_win_service && it->win.raw == win.raw) return it;
    }
    if (ig_scope_is_null(ctx->wins.svc_scope[widx]) ||
        !ig_scope_is_alive(ctx, ctx->wins.svc_scope[widx])) {
        ctx->wins.svc_scope[widx] = ig_scope_create(ctx, ctx->root_scope);
    }
    ig_scope_push(ctx, ctx->wins.svc_scope[widx]);
    ig_keymap_t *km = ig_keymap_create(ctx, win);
    ig_scope_pop(ctx);
    if (km) km->is_win_service = true;
    return km;
}

bool ig_keymap_add(ig_keymap_t *km, const ig_cmd_spec_t *spec) {
    if (!km || !spec || spec->id == 0u || !spec->label || !spec->label[0]) return false;

    uint32_t key = IG_KEY_NONE;
    uint32_t mods = 0u;
    bool has_chord = false;
    bool shifted_punct = false;
    if (spec->chord && spec->chord[0]) {
        if (!km_parse_chord_ex(spec->chord, &key, &mods, &shifted_punct)) return false;
        has_chord = true;
    }

    ig_km_entry_t *e = km_find(km, spec->id);
    bool is_new = (e == NULL);
    if (is_new) {
        e = km_alloc_slot(km);
        if (!e) return false;
    } else {
        km_entry_free_strings(km, e);
    }

    char *lbl = ig_strdup_alloc(&km->alloc, spec->label);
    char *cat = (spec->category && spec->category[0]) ? ig_strdup_alloc(&km->alloc, spec->category) : NULL;
    char *chd = (spec->chord && spec->chord[0]) ? ig_strdup_alloc(&km->alloc, spec->chord) : NULL;
    if (!lbl || (spec->category && spec->category[0] && !cat) || (spec->chord && spec->chord[0] && !chd)) {
        ig_mem_free(&km->alloc, lbl);
        ig_mem_free(&km->alloc, cat);
        ig_mem_free(&km->alloc, chd);
        if (!is_new) {
            e->alive = false;
            e->token = 0u;
            if (km->alive_count > 0u) km->alive_count--;
        }
        return false;
    }

    e->owner            = km;
    e->id               = spec->id;
    e->token            = km_next_token(km->ctx);
    e->category         = cat;
    e->label            = lbl;
    e->chord            = chd;
    e->icon             = spec->icon;
    e->disabled_sig     = spec->disabled_sig;
    e->disabled         = spec->disabled;
    e->alive            = true;
    e->has_chord        = has_chord;
    e->key              = key;
    e->mods             = mods;
    e->is_char_mnemonic = has_chord && km_key_is_char_mnemonic(key);
    e->is_shifted_punct = has_chord && shifted_punct;
    e->on_exec          = spec->on_exec;
    e->ud               = spec->ud;
    if (is_new) km->alive_count++;
    return true;
}

bool ig_keymap_remove(ig_keymap_t *km, uint32_t cmd_id) {
    ig_km_entry_t *e = km_find(km, cmd_id);
    if (!e) return false;
    km_entry_free_strings(km, e);
    e->alive = false;
    e->token = 0u;
    if (km->alive_count > 0u) km->alive_count--;
    return true;
}

void ig_keymap_clear(ig_keymap_t *km) {
    if (!km) return;
    for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
        for (uint32_t i = 0u; i < sl->used; i++) {
            km_entry_free_strings(km, &sl->items[i]);
            sl->items[i].alive = false;
            sl->items[i].token = 0u;
        }
    }
    km->alive_count = 0u;
}

uint32_t ig_keymap_count(const ig_keymap_t *km) {
    return km ? km->alive_count : 0u;
}

bool ig_keymap_exec(ig_keymap_t *km, uint32_t cmd_id) {
    ig_km_entry_t *e = km_find(km, cmd_id);
    if (!e || km_entry_disabled(km, e)) return false;
    if (e->on_exec) e->on_exec(km->ctx, e->id, e->ud);
    return true;
}

/* ==================== Single-Source-of-Truth Projections ==================== */

static void ig_keymap_palette_thunk(ig_ctx_t *ctx, uint32_t cmd_id, void *ud) {
    ig_keymap_t *km = (ig_keymap_t *)ud;
    if (!km_is_live(ctx, km)) return;
    (void)ig_keymap_exec(km, cmd_id);
}

void ig_keymap_sync_palette(ig_keymap_t *km) {
    if (!km || !km->ctx) return;
    ig_palette_t *pal = ig_win_palette(km->ctx, km->win);
    if (!pal) return;
    ig_palette_remove_by_ud(pal, ig_keymap_palette_thunk, km);
    for (ig_km_slab_t *sl = km->slabs; sl; sl = sl->next) {
        for (uint32_t i = 0u; i < sl->used; i++) {
            ig_km_entry_t *e = &sl->items[i];
            if (!e->alive || km_entry_disabled(km, e)) continue;
            ig_palette_add_cmd(pal, e->id,
                               e->category ? e->category : "Commands",
                               e->label,
                               e->chord,
                               ig_keymap_palette_thunk, km);
        }
    }
    if (ig_palette_is_open(pal)) {
        ig_palette_set_query(pal, "");
    }
}

const char *ig_keymap_format_tooltip(const ig_keymap_t *km, uint32_t cmd_id,
                                     char *out, size_t cap) {
    if (!out || cap == 0u) return "";
    out[0] = '\0';
    ig_km_entry_t *e = km_find(km, cmd_id);
    if (!e || !e->label) return out;
    if (e->chord && e->chord[0]) {
        snprintf(out, cap, "%s (%s)", e->label, e->chord);
    } else {
        snprintf(out, cap, "%s", e->label);
    }
    return out;
}

static void ig_keymap_menu_thunk(ig_ctx_t *ctx, void *ud) {
    uint32_t token = (uint32_t)(uintptr_t)ud;
    ig_km_entry_t *e = km_find_by_token(ctx, token);
    if (!e || !e->owner || km_entry_disabled(e->owner, e)) return;
    if (e->on_exec) e->on_exec(ctx, e->id, e->ud);
}

uint32_t ig_keymap_build_menu(ig_keymap_t *km, const uint32_t *cmd_ids, uint32_t count,
                              ig_menu_item_t *out_items, uint32_t cap) {
    if (!km || !cmd_ids || !out_items || cap == 0u) return 0u;
    uint32_t written = 0u;
    for (uint32_t i = 0u; i < count && written < cap; i++) {
        uint32_t cid = cmd_ids[i];
        if (cid == 0u) {
            memset(&out_items[written], 0, sizeof(ig_menu_item_t));
            out_items[written].separator = true;
            written++;
            continue;
        }
        ig_km_entry_t *e = km_find(km, cid);
        if (!e) continue;
        memset(&out_items[written], 0, sizeof(ig_menu_item_t));
        out_items[written].label     = e->label;
        out_items[written].shortcut  = e->chord;
        out_items[written].icon      = e->icon;
        out_items[written].disabled  = km_entry_disabled(km, e);
        out_items[written].on_select = ig_keymap_menu_thunk;
        out_items[written].ud        = (void *)(uintptr_t)e->token;
        written++;
    }
    return written;
}
