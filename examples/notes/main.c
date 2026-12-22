/*
 * Ignite UI — Desktop Scratchpad & Notes Editor (examples/notes/main.c)
 *
 * Practical multi-note desktop scratchpad using M9 ergonomics: iui_app_run,
 * iui_scope_alloc, _Generic typed signals, growable iui_doc_t gap buffers,
 * IUI_CODE_EDITOR, IUI_TEXT_ELLIPSIS, lazy iui_win_palette, and real --file load/save.
 */
#define _POSIX_C_SOURCE 200809L

#include <igniteui/igniteui.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NOTES_MAX 24u

typedef struct {
    uint64_t      id;
    char          title[96];
    iui_doc_t     title_doc;
    iui_doc_t     body_doc;
    iui_sig_str_t line_meta;
} note_item_t;

typedef struct {
    iui_win_t      win;
    const char    *file_path;

    note_item_t    items[NOTES_MAX];
    uint32_t       count;
    uint64_t       next_id;

    iui_sig_i32_t  active_idx;
    iui_sig_i32_t  list_ver;
    iui_sig_bool_t drawer_open;
    iui_sig_str_t  search_str;
    iui_sig_str_t  stats_txt;
    iui_sig_str_t  file_badge;
    iui_doc_t      search_doc;
    iui_node_t     active_editor_node;
    bool           focus_editor_next;
    int32_t        focus_row_idx;
} notes_state_t;

typedef struct {
    notes_state_t *st;
    int32_t        idx;
} note_pick_ud_t;

static const char *g_cli_file_path = NULL;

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

static void format_line_meta(uint32_t lines, char *out, size_t cap) {
    snprintf(out, cap, "%u %s", lines, lines == 1u ? "line" : "lines");
}

static void add_note(iui_ctx_t *ctx, notes_state_t *s, const char *title, const char *body) {
    if (s->count >= NOTES_MAX) return;
    note_item_t *it = &s->items[s->count++];
    it->id        = ++s->next_id;
    snprintf(it->title, sizeof(it->title), "%s", (title && title[0]) ? title : "Untitled Note");
    it->title_doc = iui_doc_create(ctx, it->title);
    it->body_doc  = iui_doc_create(ctx, body ? body : "");
    char m[32];
    format_line_meta(iui_doc_line_count(ctx, it->body_doc), m, sizeof(m));
    it->line_meta = iui_tsig_str(ctx, m);
}

static void on_body_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ctx, s->active_idx);
    if (idx < 0 || (uint32_t)idx >= s->count) return;
    char m[32];
    format_line_meta(iui_doc_line_count(ctx, doc), m, sizeof(m));
    iui_set(ctx, s->items[idx].line_meta, m);
    const char *q = iui_get(ctx, s->search_str);
    if (q && q[0]) {
        iui_set(ctx, s->list_ver, iui_get(ctx, s->list_ver) + 1);
    }
}

static void compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ctx, s->active_idx);
    if (s->count == 0u || idx < 0 || (uint32_t)idx >= s->count) {
        iui_str_buf_set_cstr(out, "0 words  -  0 lines  -  0 chars");
        return;
    }
    iui_doc_t doc = s->items[idx].body_doc;
    if (!iui_doc_is_alive(ctx, doc)) {
        iui_str_buf_set_cstr(out, "0 words  -  0 lines  -  0 chars");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, doc));
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    uint32_t words = 0u;
    if (iui_doc_get_text(ctx, doc, &tmp)) {
        words = count_words(iui_str_buf_cstr(&tmp), tmp.len);
    }
    iui_str_buf_free(&tmp);
    uint32_t lc = iui_doc_line_count(ctx, doc);
    uint32_t ch = iui_doc_len(ctx, doc);
    iui_str_fmt(out, "%u %s  -  %u %s  -  %u %s  -  %u %s",
                words, words == 1u ? "word" : "words",
                lc,    lc    == 1u ? "line" : "lines",
                ch,    ch    == 1u ? "char" : "chars",
                s->count, s->count == 1u ? "note" : "notes");
}

static void on_title_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ctx, s->active_idx);
    if (idx < 0 || (uint32_t)idx >= s->count) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, doc, &tmp)) {
        const char *t = iui_str_buf_cstr(&tmp);
        snprintf(s->items[idx].title, sizeof(s->items[idx].title), "%s", (t && t[0]) ? t : "Untitled Note");
    }
    iui_str_buf_free(&tmp);
    iui_set(ctx, s->list_ver, iui_get(ctx, s->list_ver) + 1);
}

static void do_new_note(iui_ctx_t *ctx, notes_state_t *s) {
    if (s->count >= NOTES_MAX) {
        iui_toast_push(iui_win_toasts(ctx, s->win), "Maximum note limit reached", IUI_TONE_WARNING, 1500u);
        return;
    }
    char title[48];
    snprintf(title, sizeof(title), "Note %llu", (unsigned long long)(s->next_id + 1u));
    add_note(ctx, s, title, "");
    s->focus_editor_next = true;
    IUI_BATCH(ctx) {
        iui_set(ctx, s->active_idx, (int32_t)(s->count - 1u));
        iui_set(ctx, s->list_ver, iui_get(ctx, s->list_ver) + 1);
    }
    iui_toast_push(iui_win_toasts(ctx, s->win), "Created new note", IUI_TONE_SUCCESS, 1400u);
}

static void do_delete_note(iui_ctx_t *ctx, notes_state_t *s) {
    if (s->count <= 1u) {
        iui_toast_push(iui_win_toasts(ctx, s->win), "Keep at least one note", IUI_TONE_DEFAULT, 1400u);
        return;
    }
    int32_t idx = iui_get(ctx, s->active_idx);
    if (idx < 0 || (uint32_t)idx >= s->count) return;
    iui_doc_destroy(ctx, s->items[idx].title_doc);
    iui_doc_destroy(ctx, s->items[idx].body_doc);
    for (uint32_t i = (uint32_t)idx; i + 1u < s->count; i++) {
        s->items[i] = s->items[i + 1u];
    }
    s->count--;
    int32_t next_idx = idx;
    if (next_idx >= (int32_t)s->count) next_idx = (int32_t)s->count - 1;
    IUI_BATCH(ctx) {
        iui_set(ctx, s->active_idx, next_idx);
        iui_set(ctx, s->list_ver, iui_get(ctx, s->list_ver) + 1);
    }
    iui_toast_push(iui_win_toasts(ctx, s->win), "Deleted note", IUI_TONE_DEFAULT, 1400u);
}

static void do_save_note(iui_ctx_t *ctx, notes_state_t *s) {
    int32_t idx = iui_get(ctx, s->active_idx);
    if (idx < 0 || (uint32_t)idx >= s->count) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    (void)iui_doc_get_text(ctx, s->items[idx].body_doc, &tmp);

    if (s->file_path && s->file_path[0]) {
        FILE *fp = fopen(s->file_path, "wb");
        if (fp) {
            size_t nw = fwrite(iui_str_buf_cstr(&tmp), 1u, tmp.len, fp);
            bool ok = (nw == tmp.len) && (fclose(fp) == 0);
            if (ok) {
                char msg[128];
                snprintf(msg, sizeof(msg), "Saved %zu bytes to %s", tmp.len, s->file_path);
                iui_toast_push(iui_win_toasts(ctx, s->win), msg, IUI_TONE_SUCCESS, 1800u);
            } else {
                iui_toast_push(iui_win_toasts(ctx, s->win), "Failed to write file", IUI_TONE_DANGER, 1800u);
            }
        } else {
            iui_toast_push(iui_win_toasts(ctx, s->win), "Failed to write file", IUI_TONE_DANGER, 1800u);
        }
    } else {
        iui_toast_push(iui_win_toasts(ctx, s->win), "Note synced (pass --file <path> to persist to disk)", IUI_TONE_ACCENT, 2000u);
    }
    iui_str_buf_free(&tmp);
}

static void do_copy_note(iui_ctx_t *ctx, notes_state_t *s) {
    int32_t idx = iui_get(ctx, s->active_idx);
    if (idx < 0 || (uint32_t)idx >= s->count) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, s->items[idx].body_doc, &tmp)) {
        iui_clipboard_set(ctx, iui_str_buf_cstr(&tmp), tmp.len);
        iui_toast_push(iui_win_toasts(ctx, s->win), "Copied note to clipboard", IUI_TONE_SUCCESS, 1500u);
    }
    iui_str_buf_free(&tmp);
}

static void on_new_btn(iui_ev_t *ev, void *ud)    { do_new_note(ev->ctx, (notes_state_t *)ud); }
static void on_del_btn(iui_ev_t *ev, void *ud)    { do_delete_note(ev->ctx, (notes_state_t *)ud); }
static void on_save_btn(iui_ev_t *ev, void *ud)   { do_save_note(ev->ctx, (notes_state_t *)ud); }
static void on_copy_btn(iui_ev_t *ev, void *ud)   { do_copy_note(ev->ctx, (notes_state_t *)ud); }
static void on_theme_btn(iui_ev_t *ev, void *ud)  { (void)ud; iui_theme_toggle(ev->ctx); }
static void on_drawer_toggle(iui_ev_t *ev, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (!s) return;
    iui_set(ev->ctx, s->drawer_open, !iui_get(ev->ctx, s->drawer_open));
}
static void on_bp_sync_drawer(iui_ctx_t *ctx, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (!s) return;
    int32_t bp = iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, s->win));
    if (bp >= (int32_t)IUI_BP_MD && iui_get(ctx, s->drawer_open)) {
        IUI_UNTRACK(ctx) { iui_set(ctx, s->drawer_open, false); }
    }
}
static void on_undo_btn(iui_ev_t *ev, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ev->ctx, s->active_idx);
    if (idx >= 0 && (uint32_t)idx < s->count) (void)iui_doc_undo(ev->ctx, s->items[idx].body_doc);
}
static void on_redo_btn(iui_ev_t *ev, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ev->ctx, s->active_idx);
    if (idx >= 0 && (uint32_t)idx < s->count) (void)iui_doc_redo(ev->ctx, s->items[idx].body_doc);
}
static bool note_matches_query(iui_ctx_t *ctx, const note_item_t *it, const char *q);

static void on_pick_note(iui_ev_t *ev, void *ud) {
    note_pick_ud_t *pu = (note_pick_ud_t *)ud;
    pu->st->focus_row_idx = pu->idx;
    IUI_BATCH(ev->ctx) {
        iui_set(ev->ctx, pu->st->active_idx, pu->idx);
        iui_set(ev->ctx, pu->st->list_ver, iui_get(ev->ctx, pu->st->list_ver) + 1);
        if (iui_get(ev->ctx, pu->st->drawer_open)) {
            iui_set(ev->ctx, pu->st->drawer_open, false);
        }
    }
}

static void on_note_row_key(iui_ev_t *ev, void *ud) {
    note_pick_ud_t *pu = (note_pick_ud_t *)ud;
    notes_state_t *s = pu->st;
    if (!s || s->count == 0u) return;

    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        s->focus_row_idx = pu->idx;
        IUI_BATCH(ev->ctx) {
            iui_set(ev->ctx, s->active_idx, pu->idx);
            iui_set(ev->ctx, s->list_ver, iui_get(ev->ctx, s->list_ver) + 1);
        }
        ev->prevent_default = true;
        return;
    }

    if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_UP ||
        ev->key == IUI_KEY_HOME || ev->key == IUI_KEY_END) {
        const char *q = iui_get(ev->ctx, s->search_str);
        int32_t vis[NOTES_MAX];
        uint32_t vn = 0u;
        int32_t cur_pos = -1;
        for (uint32_t i = 0u; i < s->count; i++) {
            if (q && q[0] && !note_matches_query(ev->ctx, &s->items[i], q)) continue;
            if ((int32_t)i == pu->idx) cur_pos = (int32_t)vn;
            vis[vn++] = (int32_t)i;
        }
        if (vn == 0u) return;
        int32_t nxt_pos = cur_pos < 0 ? 0 : cur_pos;
        if (ev->key == IUI_KEY_DOWN && nxt_pos + 1 < (int32_t)vn) nxt_pos++;
        else if (ev->key == IUI_KEY_UP && nxt_pos > 0) nxt_pos--;
        else if (ev->key == IUI_KEY_HOME) nxt_pos = 0;
        else if (ev->key == IUI_KEY_END)  nxt_pos = (int32_t)vn - 1;

        int32_t target_idx = vis[nxt_pos];
        s->focus_row_idx = target_idx;
        IUI_BATCH(ev->ctx) {
            iui_set(ev->ctx, s->active_idx, target_idx);
            iui_set(ev->ctx, s->list_ver, iui_get(ev->ctx, s->list_ver) + 1);
        }
        ev->prevent_default = true;
    }
}
static void on_search_effect(iui_ctx_t *ctx, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    (void)iui_get(ctx, s->search_str);
    IUI_UNTRACK(ctx) { iui_set(ctx, s->list_ver, iui_get(ctx, s->list_ver) + 1); }
}

static void on_palette_cmd(iui_ctx_t *ctx, uint32_t id, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    if (id == 1u) do_new_note(ctx, s);
    else if (id == 2u) do_save_note(ctx, s);
    else if (id == 3u) do_copy_note(ctx, s);
    else if (id == 4u) do_delete_note(ctx, s);
    else if (id == 5u) iui_theme_toggle(ctx);
}

static bool note_matches_query(iui_ctx_t *ctx, const note_item_t *it, const char *q) {
    if (!q || !q[0]) return true;
    if (str_icontains(it->title, q)) return true;
    if (!iui_doc_is_alive(ctx, it->body_doc)) return false;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    bool match = false;
    if (iui_doc_get_text(ctx, it->body_doc, &tmp)) {
        match = str_icontains(iui_str_buf_cstr(&tmp), q);
    }
    iui_str_buf_free(&tmp);
    return match;
}

static void mount_sidebar_list(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    const char *q = iui_get(ctx, s->search_str);
    int32_t active = iui_get(ctx, s->active_idx);
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
            uint32_t shown = 0u;
            for (uint32_t i = 0u; i < s->count; i++) {
                if (q && q[0] && !note_matches_query(ctx, &s->items[i], q)) continue;
                shown++;
                note_pick_ud_t *pu = (note_pick_ud_t *)iui_scope_alloc(ctx, sizeof(note_pick_ud_t));
                if (!pu) continue;
                pu->st  = s;
                pu->idx = (int32_t)i;
                bool is_sel = ((int32_t)i == active);

                iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.10f),
                                .pad = iui_pad_xy_rem(0.65f, 0.45f), .w = iui_pct(100.0f),
                                .min_h = iui_rem(2.6f), .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = is_sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED,
                                .border_tok = is_sel ? IUI_TOK_BORDER_STRONG : IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                    .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = s->items[i].title,
                });
                IUI_INTO(row) {
                    IUI_TEXT(s->items[i].title, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                    });
                    IUI_TEXT_BIND(s->items[i].line_meta.sig, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .fixed_box = true,
                    });
                }
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_SELECTED, is_sel);
                iui_node_on(ctx, row, IUI_EV_CLICK,    false, on_pick_note,    pu);
                iui_node_on(ctx, row, IUI_EV_KEY_DOWN, false, on_note_row_key, pu);
                if (s->focus_row_idx == (int32_t)i && iui_node_is_visible(ctx, parent)) {
                    s->focus_row_idx = -1;
                    iui_focus_set(ctx, row);
                }
            }
            if (shown == 0u) {
                IUI_TEXT("No matching notes.", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
            }
        }
    }
}

static void mount_active_editor(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    notes_state_t *s = (notes_state_t *)ud;
    int32_t idx = iui_get(ctx, s->active_idx);
    if (s->count == 0u || idx < 0 || (uint32_t)idx >= s->count) return;
    note_item_t *it = &s->items[idx];

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .fill = true, .w = iui_pct(100.0f),
                              .h = iui_pct(100.0f) }) {
            IUI_TEXTFIELD(&(iui_textfield_t){
                .doc         = it->title_doc,
                .placeholder = "Note title...",
                .a11y_label  = "Active note title",
                .w           = iui_pct(100.0f),
                .on_change   = on_title_change,
                .ud          = s,
            });
            iui_node_t ed = IUI_CODE_EDITOR(&(iui_editor_t){
                .doc          = it->body_doc,
                .lang         = IUI_LANG_NONE,
                .line_numbers = true,
                .fill         = true,
                .w            = iui_pct(100.0f),
                .h            = iui_grow(1.0f),
                .a11y_label   = "Note body editor",
                .on_change    = on_body_change,
                .ud           = s,
            });
            s->active_editor_node = ed;
            if (s->focus_editor_next) {
                s->focus_editor_next = false;
                iui_focus_set(ctx, ed);
            }
        }
    }
}

static void mount_notes(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    notes_state_t *s = (notes_state_t *)iui_scope_alloc(ctx, sizeof(notes_state_t));
    if (!s) return;
    s->win           = win;
    s->file_path     = g_cli_file_path;
    s->focus_row_idx = -1;
    s->active_idx  = iui_tsig_i32(ctx, 0);
    s->list_ver    = iui_tsig_i32(ctx, 1);
    s->drawer_open = iui_tsig_bool(ctx, false);
    s->search_doc  = iui_doc_create(ctx, "");
    s->search_str = iui_tsig_str(ctx, "");
    s->stats_txt  = iui_tmemo_str(ctx, compute_stats, s);
    s->file_badge = iui_tsig_str(ctx, s->file_path ? s->file_path : "In-memory scratchpad");

    if (s->file_path && s->file_path[0]) {
        size_t flen = 0u;
        char *content = read_disk_file(s->file_path, &flen);
        const char *slash = strrchr(s->file_path, '/');
        const char *fname = slash ? (slash + 1) : s->file_path;
        add_note(ctx, s, fname, content ? content : "");
        free(content);
    }
    add_note(ctx, s, "Quick Scratchpad",
             "Welcome to Ignite UI Notes (" IGNITE_UI_VERSION_TAG ").\n"
             "\n"
             "- Uses growable UTF-8 gap buffers (iui_doc_t)\n"
             "- Supports Undo/Redo, drag selection, clipboard, and Ctrl+K palette\n"
             "- Pass --file <path> to load and save directly on disk\n");
    add_note(ctx, s, "Checklist",
             "[x] Pure ISO C11 core (zero OS/POSIX headers)\n"
             "[x] 10 compiled zero-Python CLI tools\n"
             "[x] Native Wayland+Vulkan & freestanding WASM parity\n");

    (void)iui_effect_create(ctx, on_search_effect, s);
    (void)iui_effect_create(ctx, on_bp_sync_drawer, s);

    iui_palette_t *pal = iui_win_palette(ctx, win);
    iui_palette_add_cmd(pal, 1u, "Notes", "New Note",            "N", on_palette_cmd, s);
    iui_palette_add_cmd(pal, 2u, "Notes", "Save Active Note",    "S", on_palette_cmd, s);
    iui_palette_add_cmd(pal, 3u, "Notes", "Copy Active Note",    "C", on_palette_cmd, s);
    iui_palette_add_cmd(pal, 4u, "Notes", "Delete Active Note",  "D", on_palette_cmd, s);
    iui_palette_add_cmd(pal, 5u, "Theme", "Toggle Dark / Light", "T", on_palette_cmd, s);
    (void)iui_win_inspector(ctx, win);

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Notes",
        }) {
            /* Top Action Bar */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.45f), .pad = iui_pad_xy_rem(0.85f, 0.50f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Notes toolbar",
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Notes", .icon = IUI_ICON_MENU, .variant = IUI_BTN_TINTED,
                        .a11y_label = "Toggle notes list drawer",
                        .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM),
                        .on_click = on_drawer_toggle, .ud = s,
                    });
                    IUI_TEXT("Notes", &(iui_text_t){
                        .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY,
                        .show_from_bp = IUI_FROM_BP(IUI_BP_MD),
                    });
                    IUI_TEXT_BIND(s->file_badge.sig, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                        .monospace = true, .overflow = IUI_TEXT_ELLIPSIS,
                        .show_from_bp = IUI_FROM_BP(IUI_BP_SM),
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "New Note", .icon = IUI_ICON_PLUS, .variant = IUI_BTN_SOLID, .on_click = on_new_btn, .ud = s });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Save", .icon = IUI_ICON_CHECK, .variant = IUI_BTN_TINTED, .on_click = on_save_btn, .ud = s });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Undo", .variant = IUI_BTN_SURFACE, .on_click = on_undo_btn, .ud = s });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Redo", .variant = IUI_BTN_SURFACE, .on_click = on_redo_btn, .ud = s });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Copy", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST, .on_click = on_copy_btn, .ud = s });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Delete", .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_GHOST, .on_click = on_del_btn, .ud = s });
                    IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_SUN_MOON, .a11y_label = "Toggle dark or light theme",
                        .tooltip = "Toggle Dark / Light Theme", .variant = IUI_BTN_SURFACE, .on_click = on_theme_btn,
                    });
                }
            }

            /* Unified Live-Responsive Workspace (docked sidebar >= MD, full-width editor + drawer <= SM) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                            .pad = iui_pad_rem(0.65f), .gap = iui_rem(0.75f) },
            }) {
                /* Docked Desktop Left Sidebar (>= IUI_BP_MD) */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .w = iui_rem(16.0f), .h = iui_pct(100.0f),
                                .pad = iui_pad_rem(0.65f), .gap = iui_rem(0.55f), .no_shrink = true,
                                .show_from_bp = IUI_FROM_BP(IUI_BP_MD) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.60f },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Note list sidebar",
                }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc = s->search_doc, .value_sig = s->search_str.sig,
                        .placeholder = "Search notes...", .a11y_label = "Search notes", .w = iui_pct(100.0f),
                    });
                    IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.10f, 0.90f, 0.25f, 0.0f) }) {
                        IUI_REACTIVE_SLOT(s->list_ver.sig, mount_sidebar_list, s);
                    }
                }

                /* Full-Width Editor Workspace (100% usable width at 360x720 & 310x620!) */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_grow(1.0f), .min_w = iui_px(0.0f),
                                .h = iui_pct(100.0f), .pad = iui_pad_rem(0.65f), .gap = iui_rem(0.55f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.60f },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Note editor workspace",
                }) {
                    IUI_BOX(&(iui_box_t){ .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) } }) {
                        iui_node_t ed_slot = IUI_REACTIVE_SLOT(s->active_idx.sig, mount_active_editor, s);
                        if (!iui_node_is_null(ed_slot)) {
                            iui_layout_in_t esli = *iui_node_get_layout(ctx, ed_slot);
                            esli.width     = iui_pct(100.0f);
                            esli.height    = iui_grow(1.0f);
                            esli.flex_grow = 1.0f;
                            iui_node_set_layout(ctx, ed_slot, &esli);
                        }
                    }
                    IUI_TEXT_BIND(s->stats_txt.sig, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });
                }
            }

            /* Collapsible Mobile Notes Drawer (<= IUI_BP_SM, Esc or scrim dismisses) */
            IUI_DRAWER(&(iui_drawer_t){
                .title     = "Notes",
                .open      = s->drawer_open.sig,
                .from_left = true,
                .width     = iui_rem(18.0f),
            }) {
                IUI_TEXTFIELD(&(iui_textfield_t){
                    .doc = s->search_doc, .value_sig = s->search_str.sig,
                    .placeholder = "Search notes...", .a11y_label = "Search notes drawer", .w = iui_pct(100.0f),
                });
                IUI_REACTIVE_SLOT(s->list_ver.sig, mount_sidebar_list, s);
            }
        }
    }
}

int main(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--file") == 0) g_cli_file_path = argv[i + 1];
    }
    iui_app_desc_t desc = {
        .title     = "Ignite UI " IGNITE_UI_VERSION_TAG " — Notes",
        .app_id    = "ignite-ui-notes",
        .default_w = 1100.0f,
        .default_h = 720.0f,
        .on_mount  = mount_notes,
    };
    return iui_app_run(&desc, argc, argv);
}
