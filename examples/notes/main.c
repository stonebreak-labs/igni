/*
 * Igni — Desktop Scratchpad & Notes Editor (examples/notes/main.c)
 *
 * Exemplary v0.5.0 pure-C11 app showcasing:
 *   - <igni/short.h> struct-free declarative syntax
 *   - Keyed FOR_SLICE + LIST_ITEM with hover-reveal Pin/Delete actions & GPU FLIP reorder
 *   - ig_selection_t single-selection controller (zero coarse list_ver teardown)
 *   - INLINE_EDIT click/F2-to-rename note title
 *   - ig_tsig_fmt live word/line/char readouts (0 snprintf/ig_set boilerplate)
 *   - Unified ig_keymap_t shortcuts projecting to hotkeys, tooltips, context menus & Ctrl+K Palette
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/short.h>

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTES_MAX 24u

enum {
    CMD_NEW_NOTE    = 1u,
    CMD_SAVE_NOTE   = 2u,
    CMD_COPY_NOTE   = 3u,
    CMD_PIN_NOTE    = 4u,
    CMD_RENAME_NOTE = 5u,
    CMD_DELETE_NOTE = 6u,
    CMD_TOGGLE_DARK = 7u
};

typedef struct {
    uint64_t      id;
    bool          pinned;
    char          title[96];
    char          pin_a11y[128];
    char          del_a11y[128];
    ig_doc_t      body_doc;
    ig_sig_str_t  title_sig;
    ig_sig_str_t  line_meta;
    ig_sig_i32_t  icon_sig;
} note_item_t;

typedef struct {
    uint64_t     id;
    note_item_t *item;
} note_vis_t;

typedef struct {
    ig_win_t        win;
    ig_keymap_t    *keymap;
    ig_selection_t *sel;
    const char     *file_path;

    note_item_t     items[NOTES_MAX];
    uint32_t        count;
    uint64_t        next_id;

    note_vis_t      vis[NOTES_MAX];
    uint32_t        vis_count;
    ig_sig_i32_t    vis_ver;
    ig_sig_i32_t    vis_count_sig;
    ig_sig_bool_t   vis_empty;

    ig_sig_i32_t    active_id;
    ig_sig_str_t    active_title;
    ig_sig_bool_t   drawer_open;
    ig_sig_str_t    search_str;
    ig_sig_str_t    stats_txt;
    ig_sig_str_t    file_badge;
    ig_doc_t        search_doc;

    ig_node_t       title_edit_node;
    ig_node_t       active_editor_node;
    bool            focus_editor_next;
} notes_state_t;

typedef struct {
    notes_state_t *st;
    uint64_t       note_id;
    ig_node_t      row_node;
    ig_node_t      pin_btn;
    ig_node_t      del_btn;
} note_row_ud_t;

static const char *g_cli_file_path = NULL;

/* ==================== Pure-C11 Helpers ==================== */

static bool str_icontains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static uint32_t count_words(const char *s, size_t len) {
    uint32_t words = 0u;
    bool in_w = false;
    for (size_t i = 0u; i < len; i++) {
        bool sp = isspace((unsigned char)s[i]) != 0;
        if (!sp && !in_w) { words++; in_w = true; }
        else if (sp) { in_w = false; }
    }
    return words;
}

static note_item_t *find_note_by_id(notes_state_t *s, uint64_t id, uint32_t *out_idx) {
    for (uint32_t i = 0u; i < s->count; i++) {
        if (s->items[i].id == id) {
            if (out_idx) *out_idx = i;
            return &s->items[i];
        }
    }
    return NULL;
}

static note_item_t *active_note(ig_ctx_t *ctx, notes_state_t *s, uint32_t *out_idx) {
    int32_t aid = ig_get(ctx, s->active_id);
    if (aid <= 0) return NULL;
    return find_note_by_id(s, (uint64_t)aid, out_idx);
}

static void refresh_row_a11y(note_item_t *it) {
    char ttl[96];
    snprintf(ttl, sizeof(ttl), "%s", it->title);
    snprintf(it->pin_a11y, sizeof(it->pin_a11y), "%s %s",
             it->pinned ? "Unpin" : "Pin", ttl);
    snprintf(it->del_a11y, sizeof(it->del_a11y), "Delete %s", ttl);
}

#ifndef __wasm__
static char *read_disk_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}
#endif

static bool note_matches_query(ig_ctx_t *ctx, const note_item_t *it, const char *q) {
    if (!q || !q[0]) return true;
    if (str_icontains(it->title, q)) return true;
    if (!ig_doc_is_alive(ctx, it->body_doc)) return false;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    bool match = false;
    if (ig_doc_get_text(ctx, it->body_doc, &tmp)) {
        match = str_icontains(ig_str_buf_cstr(&tmp), q);
    }
    ig_str_buf_free(&tmp);
    return match;
}

static void update_stats(ig_ctx_t *ctx, notes_state_t *s) {
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it || !ig_doc_is_alive(ctx, it->body_doc)) {
        ig_tsig_fmt(ctx, s->stats_txt, "0 words  -  0 lines  -  0 chars  -  %u %s",
                    s->count, s->count == 1u ? "note" : "notes");
        return;
    }
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    uint32_t words = 0u;
    if (ig_doc_get_text(ctx, it->body_doc, &tmp)) {
        words = count_words(ig_str_buf_cstr(&tmp), tmp.len);
    }
    ig_str_buf_free(&tmp);
    uint32_t lc = ig_doc_line_count(ctx, it->body_doc);
    uint32_t ch = ig_doc_len(ctx, it->body_doc);
    ig_tsig_fmt(ctx, s->stats_txt, "%u %s  -  %u %s  -  %u %s  -  %u %s",
                words, words == 1u ? "word" : "words",
                lc,    lc    == 1u ? "line" : "lines",
                ch,    ch    == 1u ? "char" : "chars",
                s->count, s->count == 1u ? "note" : "notes");
}

static void sync_visible_notes(ig_ctx_t *ctx, notes_state_t *s) {
    const char *q = ig_get(ctx, s->search_str);
    note_vis_t next[NOTES_MAX];
    uint32_t vn = 0u;
    /* Pinned notes float cleanly to top (GPU FLIP animates reorder) */
    for (int pass = 0; pass < 2; pass++) {
        bool want_pin = (pass == 0);
        for (uint32_t i = 0u; i < s->count; i++) {
            if (s->items[i].pinned != want_pin) continue;
            if (q && q[0] && !note_matches_query(ctx, &s->items[i], q)) continue;
            next[vn].id   = s->items[i].id;
            next[vn].item = &s->items[i];
            vn++;
        }
    }
    bool changed = (vn != s->vis_count);
    for (uint32_t i = 0u; !changed && i < vn; i++) {
        if (next[i].id != s->vis[i].id) changed = true;
    }
    memcpy(s->vis, next, vn * sizeof(note_vis_t));
    s->vis_count = vn;
    if (changed) {
        BATCH(ctx) {
            ig_set(ctx, s->vis_count_sig, (int32_t)vn);
            ig_set(ctx, s->vis_empty, vn == 0u);
            ig_set(ctx, s->vis_ver, ig_get(ctx, s->vis_ver) + 1);
        }
    }
}

static void select_note_by_id(ig_ctx_t *ctx, notes_state_t *s, uint64_t id) {
    note_item_t *it = find_note_by_id(s, id, NULL);
    if (!it) return;
    uint32_t vis_idx = 0u;
    for (uint32_t i = 0u; i < s->vis_count; i++) {
        if (s->vis[i].id == id) { vis_idx = i; break; }
    }
    BATCH(ctx) {
        ig_selection_select_one(s->sel, vis_idx, id);
        ig_set(ctx, s->active_id, (int32_t)id);
        ig_set(ctx, s->active_title, it->title);
        if (ig_get(ctx, s->drawer_open)) ig_set(ctx, s->drawer_open, false);
    }
    update_stats(ctx, s);
}

static note_item_t *add_note(ig_ctx_t *ctx, notes_state_t *s, const char *title, const char *body) {
    if (s->count >= NOTES_MAX) return NULL;
    note_item_t *it = &s->items[s->count++];
    memset(it, 0, sizeof(*it));
    it->id        = ++s->next_id;
    snprintf(it->title, sizeof(it->title), "%s", (title && title[0]) ? title : "Untitled Note");
    refresh_row_a11y(it);
    it->body_doc  = ig_doc_create_in_scope(ctx, body ? body : "");
    it->title_sig = ig_tsig_str(ctx, it->title);
    it->line_meta = ig_tsig_str(ctx, "");
    it->icon_sig  = ig_tsig_i32(ctx, (int32_t)IG_ICON_FILE);
    uint32_t lc   = ig_doc_line_count(ctx, it->body_doc);
    ig_tsig_fmt(ctx, it->line_meta, "%u %s", lc, lc == 1u ? "line" : "lines");
    return it;
}

/* ==================== Actions & Keymap Commands ==================== */

static void do_new_note(ig_ctx_t *ctx, notes_state_t *s) {
    if (s->count >= NOTES_MAX) {
        ig_toast_push(ig_win_toasts(ctx, s->win), "Maximum note limit reached", IG_TONE_WARNING, 1500u);
        return;
    }
    char title[48];
    snprintf(title, sizeof(title), "Note %llu", (unsigned long long)(s->next_id + 1u));
    note_item_t *it = add_note(ctx, s, title, "");
    if (!it) return;
    s->focus_editor_next = true;
    BATCH(ctx) {
        sync_visible_notes(ctx, s);
        select_note_by_id(ctx, s, it->id);
    }
    ig_toast_push(ig_win_toasts(ctx, s->win), "Created new note", IG_TONE_SUCCESS, 1400u);
}

static void do_delete_note_by_id(ig_ctx_t *ctx, notes_state_t *s, uint64_t id) {
    if (s->count <= 1u) {
        ig_toast_push(ig_win_toasts(ctx, s->win), "Keep at least one note", IG_TONE_DEFAULT, 1400u);
        return;
    }
    uint32_t idx = 0u;
    note_item_t *it = find_note_by_id(s, id, &idx);
    if (!it) return;
    bool was_active = ((int32_t)id == ig_get(ctx, s->active_id));
    ig_doc_destroy(ctx, it->body_doc);
    for (uint32_t i = idx; i + 1u < s->count; i++) {
        s->items[i] = s->items[i + 1u];
    }
    s->count--;
    BATCH(ctx) {
        sync_visible_notes(ctx, s);
        if (was_active) {
            uint32_t next_idx = idx < s->count ? idx : (s->count - 1u);
            select_note_by_id(ctx, s, s->items[next_idx].id);
        } else {
            update_stats(ctx, s);
        }
    }
    ig_toast_push(ig_win_toasts(ctx, s->win), "Deleted note", IG_TONE_DEFAULT, 1400u);
}

static void do_toggle_pin_by_id(ig_ctx_t *ctx, notes_state_t *s, uint64_t id) {
    note_item_t *it = find_note_by_id(s, id, NULL);
    if (!it) return;
    it->pinned = !it->pinned;
    refresh_row_a11y(it);
    BATCH(ctx) {
        ig_set(ctx, it->icon_sig, (int32_t)(it->pinned ? IG_ICON_PIN : IG_ICON_FILE));
        sync_visible_notes(ctx, s);
    }
    ig_toast_push(ig_win_toasts(ctx, s->win),
                  it->pinned ? "Pinned note to top" : "Unpinned note",
                  IG_TONE_ACCENT, 1300u);
}

static void do_save_note(ig_ctx_t *ctx, notes_state_t *s) {
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    (void)ig_doc_get_text(ctx, it->body_doc, &tmp);

#ifndef __wasm__
    if (s->file_path && s->file_path[0]) {
        FILE *fp = fopen(s->file_path, "wb");
        if (fp) {
            size_t nw = fwrite(ig_str_buf_cstr(&tmp), 1u, tmp.len, fp);
            bool ok = (nw == tmp.len) && (fclose(fp) == 0);
            if (ok) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Saved %zu bytes to %s", tmp.len, s->file_path);
                ig_toast_push(ig_win_toasts(ctx, s->win), msg, IG_TONE_SUCCESS, 1800u);
            } else {
                ig_toast_push(ig_win_toasts(ctx, s->win), "Failed to write file", IG_TONE_DANGER, 1800u);
            }
        } else {
            ig_toast_push(ig_win_toasts(ctx, s->win), "Failed to write file", IG_TONE_DANGER, 1800u);
        }
    } else
#endif
    {
        ig_toast_push(ig_win_toasts(ctx, s->win),
                      "Note synced (pass --file <path> to persist to disk)", IG_TONE_ACCENT, 2000u);
    }
    ig_str_buf_free(&tmp);
}

static void do_copy_note(ig_ctx_t *ctx, notes_state_t *s) {
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ctx, it->body_doc, &tmp)) {
        ig_clipboard_set(ctx, ig_str_buf_cstr(&tmp), tmp.len);
        ig_toast_push(ig_win_toasts(ctx, s->win), "Copied note to clipboard", IG_TONE_SUCCESS, 1500u);
    }
    ig_str_buf_free(&tmp);
}

static void do_focus_rename(ig_ctx_t *ctx, notes_state_t *s) {
    if (!ig_node_is_alive(ctx, s->title_edit_node)) return;
    ig_node_t disp = ig_node_first_child(ctx, s->title_edit_node);
    if (!ig_node_is_null(disp) && ig_node_is_alive(ctx, disp)) {
        ig_focus_set(ctx, disp);
        ig_ev_t ev = { .type = IG_EV_KEY_DOWN, .win = s->win, .target = disp, .key = IG_KEY_ENTER };
        (void)ig_event_dispatch(ctx, &ev);
    }
}

static void on_keymap_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (id == CMD_NEW_NOTE)        do_new_note(ctx, s);
    else if (id == CMD_SAVE_NOTE)  do_save_note(ctx, s);
    else if (id == CMD_COPY_NOTE)  do_copy_note(ctx, s);
    else if (id == CMD_PIN_NOTE)   do_toggle_pin_by_id(ctx, s, (uint64_t)ig_get(ctx, s->active_id));
    else if (id == CMD_RENAME_NOTE) do_focus_rename(ctx, s);
    else if (id == CMD_DELETE_NOTE) do_delete_note_by_id(ctx, s, (uint64_t)ig_get(ctx, s->active_id));
    else if (id == CMD_TOGGLE_DARK) ig_theme_toggle(ctx);
}

/* ==================== Event & Reactive Callbacks ==================== */

static void on_body_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it) return;
    uint32_t lc = ig_doc_line_count(ctx, doc);
    ig_tsig_fmt(ctx, it->line_meta, "%u %s", lc, lc == 1u ? "line" : "lines");
    update_stats(ctx, s);
    const char *q = ig_get(ctx, s->search_str);
    if (q && q[0]) sync_visible_notes(ctx, s);
}

static void on_title_commit(ig_ctx_t *ctx, const char *new_text, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it) return;
    snprintf(it->title, sizeof(it->title), "%s", (new_text && new_text[0]) ? new_text : "Untitled Note");
    refresh_row_a11y(it);
    BATCH(ctx) {
        ig_set(ctx, it->title_sig, it->title);
        ig_set(ctx, s->active_title, it->title);
        const char *q = ig_get(ctx, s->search_str);
        if (q && q[0]) sync_visible_notes(ctx, s);
    }
}

static void on_new_btn(ig_ev_t *ev, void *ud)   { do_new_note(ev->ctx, (notes_state_t *)ud); }
static void on_save_btn(ig_ev_t *ev, void *ud)  { do_save_note(ev->ctx, (notes_state_t *)ud); }
static void on_copy_btn(ig_ev_t *ev, void *ud)  { do_copy_note(ev->ctx, (notes_state_t *)ud); }
static void on_del_btn(ig_ev_t *ev, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    do_delete_note_by_id(ev->ctx, s, (uint64_t)ig_get(ev->ctx, s->active_id));
}
static void on_theme_btn(ig_ev_t *ev, void *ud) { (void)ud; ig_theme_toggle(ev->ctx); }
static void on_drawer_toggle(ig_ev_t *ev, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (s) ig_set(ev->ctx, s->drawer_open, !ig_get(ev->ctx, s->drawer_open));
}
static void on_undo_btn(ig_ev_t *ev, void *ud) {
    note_item_t *it = active_note(ev->ctx, (notes_state_t *)ud, NULL);
    if (it) (void)ig_doc_undo(ev->ctx, it->body_doc);
}
static void on_redo_btn(ig_ev_t *ev, void *ud) {
    note_item_t *it = active_note(ev->ctx, (notes_state_t *)ud, NULL);
    if (it) (void)ig_doc_redo(ev->ctx, it->body_doc);
}

static void on_bp_sync_drawer(ig_ctx_t *ctx, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (!s) return;
    int32_t bp = ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, s->win));
    if (bp >= (int32_t)IG_BP_MD && ig_get(ctx, s->drawer_open)) {
        UNTRACK(ctx) { ig_set(ctx, s->drawer_open, false); }
    }
}

static void on_search_effect(ig_ctx_t *ctx, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    (void)ig_get(ctx, s->search_str);
    UNTRACK(ctx) { sync_visible_notes(ctx, s); }
}

/* ==================== Keyed FOR_SLICE + LIST_ITEM Sidebar ==================== */

static const void *vis_items_fn(void *ud, uint32_t *out_count) {
    notes_state_t *s = (notes_state_t *)ud;
    if (out_count) *out_count = s->vis_count;
    return s->vis;
}

static uint64_t vis_key_at(uint32_t idx, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    return (idx < s->vis_count) ? s->vis[idx].id : 0u;
}

static void on_pick_note_row(ig_ev_t *ev, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    select_note_by_id(ev->ctx, ru->st, ru->note_id);
}

static void on_row_pin_click(ig_ev_t *ev, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    ev->stop_propagation = true;
    do_toggle_pin_by_id(ev->ctx, ru->st, ru->note_id);
}

static void on_row_del_click(ig_ev_t *ev, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    ev->stop_propagation = true;
    do_delete_note_by_id(ev->ctx, ru->st, ru->note_id);
}

static void on_row_a11y_sync(ig_ctx_t *ctx, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    note_item_t *it = find_note_by_id(ru->st, ru->note_id, NULL);
    if (!it || !ig_node_is_alive(ctx, ru->row_node)) return;
    const char *title = ig_get(ctx, it->title_sig);
    (void)ig_get(ctx, it->icon_sig);
    ig_a11y_set_label(ctx, ru->row_node, (title && title[0]) ? title : "Untitled Note");
    if (ig_node_is_alive(ctx, ru->pin_btn)) ig_a11y_set_label(ctx, ru->pin_btn, it->pin_a11y);
    if (ig_node_is_alive(ctx, ru->del_btn)) ig_a11y_set_label(ctx, ru->del_btn, it->del_a11y);
}

static void on_row_key_nav(ig_ev_t *ev, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    notes_state_t *s  = ru->st;
    if (!s || s->vis_count == 0u) return;

    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        select_note_by_id(ev->ctx, s, ru->note_id);
        ev->prevent_default = true;
        return;
    }
    if (ev->key != IG_KEY_DOWN && ev->key != IG_KEY_UP &&
        ev->key != IG_KEY_HOME && ev->key != IG_KEY_END) {
        return;
    }
    int32_t cur = -1;
    for (uint32_t i = 0u; i < s->vis_count; i++) {
        if (s->vis[i].id == ru->note_id) { cur = (int32_t)i; break; }
    }
    if (cur < 0) return;
    int32_t nxt = cur;
    if (ev->key == IG_KEY_DOWN && nxt + 1 < (int32_t)s->vis_count) nxt++;
    else if (ev->key == IG_KEY_UP && nxt > 0)                      nxt--;
    else if (ev->key == IG_KEY_HOME)                               nxt = 0;
    else if (ev->key == IG_KEY_END)                                nxt = (int32_t)s->vis_count - 1;

    ig_node_t item_wrap = ig_node_parent(ev->ctx, ru->row_node);
    ig_node_t list_host = ig_node_parent(ev->ctx, item_wrap);
    int32_t k = 0;
    for (ig_node_t w = ig_node_first_child(ev->ctx, list_host);
         !ig_node_is_null(w);
         w = ig_node_next_sibling(ev->ctx, w), k++) {
        if (k == nxt) {
            ig_node_t target = ig_node_first_child(ev->ctx, w);
            ig_focus_set(ev->ctx, !ig_node_is_null(target) ? target : w);
            break;
        }
    }
    select_note_by_id(ev->ctx, s, s->vis[nxt].id);
    ev->prevent_default = true;
}

static void mount_note_row_actions(ig_ctx_t *ctx, void *ud) {
    note_row_ud_t *ru = (note_row_ud_t *)ud;
    note_item_t *it = find_note_by_id(ru->st, ru->note_id, NULL);
    if (!it) return;
    ig_ctx_t *_ig_ctx = ctx;
    ru->pin_btn = ICON_BUTTON(.icon = IG_ICON_PIN, .variant = IG_BTN_GHOST, .size_rem = 2.0f, .icon_rem = 0.82f,
                              .a11y_label = it->pin_a11y, .tooltip = "Pin or unpin note",
                              .on_click = on_row_pin_click, .ud = ru);
    ru->del_btn = ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .size_rem = 2.0f, .icon_rem = 0.82f,
                              .a11y_label = it->del_a11y, .tooltip = "Delete note",
                              .on_click = on_row_del_click, .ud = ru);
}

static void mount_note_slice_item(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                                  const ig_for_slice_ctx_t *slice, ig_scope_t row_scope, void *ud) {
    (void)slice; (void)row_scope;
    notes_state_t *s = (notes_state_t *)ud;
    note_item_t *it = find_note_by_id(s, key, NULL);
    if (!it) return;

    note_row_ud_t *ru = STATE(ctx, note_row_ud_t);
    if (!ru) return;
    ru->st      = s;
    ru->note_id = key;

    static const uint32_t k_menu_ids[4] = { CMD_PIN_NOTE, CMD_RENAME_NOTE, CMD_COPY_NOTE, CMD_DELETE_NOTE };
    ig_menu_item_t row_menu[4];
    uint32_t menu_n = ig_keymap_build_menu(s->keymap, k_menu_ids, 4u, row_menu, 4u);

    ig_ctx_t *_ig_ctx = ctx;
    ru->row_node = LIST_ITEM(
        .leading_icon_sig  = it->icon_sig.sig,
        .title_sig         = it->title_sig.sig,
        .subtitle_sig      = it->line_meta.sig,
        .selection         = s->sel,
        .item_key          = key,
        .index_sig         = index_sig,
        .total_count_sig   = s->vis_count_sig.sig,
        .key_at            = vis_key_at,
        .key_at_ud         = s,
        .mount_trailing    = mount_note_row_actions,
        .trailing_on_hover = true,
        .menu_items        = row_menu,
        .menu_count        = menu_n,
        .on_click          = on_pick_note_row,
        .on_right_click    = on_pick_note_row,
        .ud                = ru,
        .a11y_label        = it->title,
    );
    ig_node_on(ctx, ru->row_node, IG_EV_KEY_DOWN, false, on_row_key_nav, ru);
    (void)ig_effect_create(ctx, on_row_a11y_sync, ru);
}

static void mount_no_matches(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        TEXT("No matching notes.", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
    }
}

static void mount_notes_list_pane(ig_ctx_t *ctx, notes_state_t *s, const char *search_a11y) {
    ig_ctx_t *_ig_ctx = ctx;
    TEXTFIELD(.doc = s->search_doc, .value_sig = s->search_str.sig,
              .placeholder = "Search notes...", .a11y_label = search_a11y, .w = pct(100.0f));
    SCROLL(.scroll_y = true, .fill = true, .pad = pad_trbl_rem(0.10f, 0.25f, 0.25f, 0.0f)) {
        FOR_SLICE(
            .list_sig    = s->vis_ver.sig,
            .items_fn    = vis_items_fn,
            .elem_stride = sizeof(note_vis_t),
            .key_offset  = (uint32_t)offsetof(note_vis_t, id),
            .mount_item  = mount_note_slice_item,
            .ud          = s,
            .gap         = rem(0.25f),
            .dir         = IG_DIR_COL,
        );
        SHOW(s->vis_empty.sig, mount_no_matches, NULL, s);
    }
}

static void mount_active_editor(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    note_item_t *it = active_note(ctx, s, NULL);
    if (!it) return;
    MOUNT(ctx, parent) {
        ig_node_t ed = CODE_EDITOR(
            .doc          = it->body_doc,
            .lang         = IG_LANG_NONE,
            .line_numbers = true,
            .fill         = true,
            .w            = pct(100.0f),
            .h            = grow(1.0f),
            .a11y_label   = "Note body editor",
            .on_change    = on_body_change,
            .ud           = s,
        );
        s->active_editor_node = ed;
        if (s->focus_editor_next) {
            s->focus_editor_next = false;
            ig_focus_set(ctx, ed);
        }
    }
}

/* ==================== Keymap & Top-Level Mount ==================== */

static void register_notes_keymap(ig_ctx_t *ctx, notes_state_t *s) {
    ig_keymap_t *km = ig_win_keymap(ctx, s->win);
    s->keymap = km;
    static const struct {
        uint32_t id; const char *cat; const char *lbl; const char *chord; ig_icon_t ic;
    } k_cmds[] = {
        { CMD_NEW_NOTE,    "Notes", "New Note",            "Ctrl+N",       IG_ICON_PLUS     },
        { CMD_SAVE_NOTE,   "Notes", "Save Active Note",    "Ctrl+S",       IG_ICON_CHECK    },
        { CMD_COPY_NOTE,   "Notes", "Copy Active Note",    "Ctrl+Shift+C", IG_ICON_COPY     },
        { CMD_PIN_NOTE,    "Notes", "Pin / Unpin Note",    "Ctrl+P",       IG_ICON_PIN      },
        { CMD_RENAME_NOTE, "Notes", "Rename Active Note",  "F2",           IG_ICON_FILE     },
        { CMD_DELETE_NOTE, "Notes", "Delete Active Note",  "Ctrl+Delete",  IG_ICON_CLOSE    },
        { CMD_TOGGLE_DARK, "Theme", "Toggle Dark / Light", "Ctrl+Shift+T", IG_ICON_SUN_MOON },
    };
    for (size_t i = 0u; i < sizeof(k_cmds) / sizeof(k_cmds[0]); i++) {
        ig_keymap_add(km, &(ig_cmd_spec_t){
            .id       = k_cmds[i].id,
            .category = k_cmds[i].cat,
            .label    = k_cmds[i].lbl,
            .chord    = k_cmds[i].chord,
            .icon     = k_cmds[i].ic,
            .on_exec  = on_keymap_cmd,
            .ud       = s,
        });
    }
    ig_keymap_sync_palette(km);
}

static void mount_toolbar(ig_ctx_t *ctx, notes_state_t *s) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_tooltip_mgr_t *tips = ig_win_tooltips(ctx, s->win);
    char tip_new[96], tip_save[96], tip_copy[96], tip_del[96], tip_theme[96];
    ig_keymap_format_tooltip(s->keymap, CMD_NEW_NOTE,    tip_new,   sizeof(tip_new));
    ig_keymap_format_tooltip(s->keymap, CMD_SAVE_NOTE,   tip_save,  sizeof(tip_save));
    ig_keymap_format_tooltip(s->keymap, CMD_COPY_NOTE,   tip_copy,  sizeof(tip_copy));
    ig_keymap_format_tooltip(s->keymap, CMD_DELETE_NOTE, tip_del,   sizeof(tip_del));
    ig_keymap_format_tooltip(s->keymap, CMD_TOGGLE_DARK, tip_theme, sizeof(tip_theme));

    BOX(.layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .wrap = true, .gap = rem(0.45f), .pad = pad_xy_rem(0.85f, 0.50f),
                    .w = pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED },
        .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Notes toolbar") {
        ROW(.gap = rem(0.50f), .align_y = IG_CENTER, .wrap = true) {
            BUTTON(.label = "Notes", .icon = IG_ICON_MENU, .variant = IG_BTN_TINTED,
                   .a11y_label = "Toggle notes list drawer", .show_until_bp = UNTIL_BP(IG_BP_SM),
                   .on_click = on_drawer_toggle, .ud = s);
            TEXT("Notes", .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .show_from_bp = FROM_BP(IG_BP_MD));
            TEXT_BIND(s->file_badge.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                      .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .show_from_bp = FROM_BP(IG_BP_SM));
        }
        ROW(.gap = rem(0.35f), .align_y = IG_CENTER, .wrap = true) {
            ig_node_t b_new  = BUTTON(.label = "New Note", .icon = IG_ICON_PLUS,  .variant = IG_BTN_SOLID,   .on_click = on_new_btn,  .ud = s);
            ig_node_t b_save = BUTTON(.label = "Save",     .icon = IG_ICON_CHECK, .variant = IG_BTN_TINTED,  .on_click = on_save_btn, .ud = s);
            BUTTON(.label = "Undo", .variant = IG_BTN_SURFACE, .on_click = on_undo_btn, .ud = s);
            BUTTON(.label = "Redo", .variant = IG_BTN_SURFACE, .on_click = on_redo_btn, .ud = s);
            ig_node_t b_copy = BUTTON(.label = "Copy",     .icon = IG_ICON_COPY,  .variant = IG_BTN_GHOST,   .on_click = on_copy_btn, .ud = s);
            ig_node_t b_del  = BUTTON(.label = "Delete",   .icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST,   .on_click = on_del_btn,  .ud = s);
            ICON_BUTTON(.icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle dark or light theme",
                        .tooltip = tip_theme, .variant = IG_BTN_SURFACE, .on_click = on_theme_btn);
            ig_tooltip_attach(tips, b_new,  tip_new);
            ig_tooltip_attach(tips, b_save, tip_save);
            ig_tooltip_attach(tips, b_copy, tip_copy);
            ig_tooltip_attach(tips, b_del,  tip_del);
        }
    }
}

static void mount_notes(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    notes_state_t *s = STATE(ctx, notes_state_t);
    if (!s) return;
    s->win           = win;
    s->file_path     = g_cli_file_path;
    s->sel           = ig_selection_create(ctx, IG_SEL_SINGLE);
    s->vis_ver       = ig_tsig_i32(ctx, 1);
    s->vis_count_sig = ig_tsig_i32(ctx, 0);
    s->vis_empty     = ig_tsig_bool(ctx, false);
    s->active_id     = ig_tsig_i32(ctx, 0);
    s->active_title  = ig_tsig_str(ctx, "");
    s->drawer_open   = ig_tsig_bool(ctx, false);
    s->search_doc    = ig_doc_create_in_scope(ctx, "");
    s->search_str    = ig_tsig_str(ctx, "");
    s->stats_txt     = ig_tsig_str(ctx, "");
    s->file_badge    = ig_tsig_str(ctx, s->file_path ? s->file_path : "In-memory scratchpad");

#ifndef __wasm__
    if (s->file_path && s->file_path[0]) {
        size_t flen = 0u;
        char *content = read_disk_file(s->file_path, &flen);
        const char *slash = strrchr(s->file_path, '/');
        add_note(ctx, s, slash ? (slash + 1) : s->file_path, content ? content : "");
        free(content);
    }
#endif
    add_note(ctx, s, "Quick Scratchpad",
             "Welcome to Igni Notes (" IGNI_VERSION_TAG ").\n"
             "\n"
             "- Keyed FOR_SLICE + LIST_ITEM sidebar with hover-reveal actions & GPU FLIP\n"
             "- Click or press F2 on the title to rename inline (INLINE_EDIT)\n"
             "- Unified ig_keymap_t chords (Ctrl+N, Ctrl+S, Ctrl+P, F2, Ctrl+K)\n");
    add_note(ctx, s, "Checklist",
             "[x] Pure ISO C11 core (zero OS/POSIX headers)\n"
             "[x] Keyed reconciliation & zero coarse list_ver teardown\n"
             "[x] Native Wayland+Vulkan & freestanding WASM parity\n");

    sync_visible_notes(ctx, s);
    if (s->count > 0u) select_note_by_id(ctx, s, s->items[0].id);

    register_notes_keymap(ctx, s);
    (void)ig_effect_create(ctx, on_search_effect, s);
    (void)ig_effect_create(ctx, on_bp_sync_drawer, s);
    (void)ig_win_inspector(ctx, win);

    MOUNT_WIN(ctx, win) {
        BOX(.layout = { .dir = IG_DIR_COL, .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Notes") {
            mount_toolbar(ctx, s);

            BOX(.layout = { .dir = IG_DIR_ROW, .fill = true, .w = pct(100.0f), .h = grow(1.0f),
                            .pad = pad_rem(0.65f), .gap = rem(0.75f) }) {
                /* Docked Desktop Sidebar (>= IG_BP_MD) */
                BOX(.layout = { .dir = IG_DIR_COL, .w = rem(18.5f), .h = pct(100.0f),
                                .pad = pad_rem(0.65f), .gap = rem(0.55f), .no_shrink = true,
                                .show_from_bp = FROM_BP(IG_BP_MD) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.60f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Note list sidebar") {
                    mount_notes_list_pane(ctx, s, "Search notes");
                }

                /* Full-Width Editor Workspace */
                BOX(.layout = { .dir = IG_DIR_COL, .fill = true, .w = grow(1.0f), .min_w = px(0.0f),
                                .h = pct(100.0f), .pad = pad_rem(0.65f), .gap = rem(0.55f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.60f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Note editor workspace") {
                    s->title_edit_node = INLINE_EDIT(
                        .value_sig                = s->active_title.sig,
                        .placeholder              = "Note title...",
                        .a11y_label               = "Active note title",
                        .role                     = IG_TYPE_H3,
                        .w                        = pct(100.0f),
                        .activate_on_single_click = true,
                        .on_commit                = on_title_commit,
                        .ud                       = s,
                    );
                    BOX(.layout = { .dir = IG_DIR_COL, .fill = true, .w = pct(100.0f), .h = grow(1.0f) }) {
                        ig_node_t ed_slot = REACTIVE_SLOT(s->active_id.sig, mount_active_editor, s);
                        if (!ig_node_is_null(ed_slot)) {
                            ig_layout_in_t esli = *ig_node_get_layout(ctx, ed_slot);
                            esli.width     = pct(100.0f);
                            esli.height    = grow(1.0f);
                            esli.flex_grow = 1.0f;
                            ig_node_set_layout(ctx, ed_slot, &esli);
                        }
                    }
                    TEXT_BIND(s->stats_txt.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                              .monospace = true, .wrap = true);
                }
            }

            /* Collapsible Mobile Notes Drawer (<= IG_BP_SM) */
            DRAWER(.title = "Notes", .open = s->drawer_open.sig, .from_left = true, .width = rem(18.5f)) {
                BOX(.layout = { .dir = IG_DIR_COL, .fill = true, .w = pct(100.0f), .h = grow(1.0f),
                                .pad = pad_rem(0.55f), .gap = rem(0.50f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.55f,
                                .elev = IG_ELEV_1, .inner_rim = 0.145f }) {
                    mount_notes_list_pane(ctx, s, "Search notes drawer");
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--file") == 0) g_cli_file_path = argv[i + 1];
    }
    ig_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — Notes",
        .app_id    = "igni-notes",
        .default_w = 1100.0f,
        .default_h = 720.0f,
        .on_mount  = mount_notes,
    };
    return ig_app_run(&desc, argc, argv);
}
