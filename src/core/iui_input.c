#include "iui_input.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

int iui_utf8_prev_cp(const char *s, int byte_pos) {
    if (!s || byte_pos <= 0) return 0;
    int p = byte_pos - 1;
    while (p > 0 && (((unsigned char)s[p] & 0xC0u) == 0x80u)) {
        p--;
    }
    return p;
}

int iui_utf8_next_cp(const char *s, int len, int byte_pos) {
    if (!s || byte_pos >= len) return len;
    if (byte_pos < 0) byte_pos = 0;
    size_t cl = iui_utf8_char_len((const unsigned char *)(s + byte_pos));
    int next = byte_pos + (int)(cl > 0 ? cl : 1u);
    if (next > len) next = len;
    return next;
}

static bool is_word_byte(unsigned char c) {
    return isalnum(c) || c == '_' || c >= 0x80u;
}

static int word_prev(const char *s, int pos) {
    int p = pos;
    while (p > 0) {
        int np = iui_utf8_prev_cp(s, p);
        if (is_word_byte((unsigned char)s[np])) break;
        p = np;
    }
    while (p > 0) {
        int np = iui_utf8_prev_cp(s, p);
        if (!is_word_byte((unsigned char)s[np])) break;
        p = np;
    }
    return p;
}

static int word_next(const char *s, int len, int pos) {
    int p = pos;
    while (p < len && !is_word_byte((unsigned char)s[p])) {
        p = iui_utf8_next_cp(s, len, p);
    }
    while (p < len && is_word_byte((unsigned char)s[p])) {
        p = iui_utf8_next_cp(s, len, p);
    }
    return p;
}

void iui_textfield_init(iui_textfield_t *tf, const char *placeholder) {
    if (!tf) return;
    memset(tf, 0, sizeof(*tf));
    tf->sel_anchor = -1;
    if (placeholder && placeholder[0]) {
        snprintf(tf->placeholder, sizeof(tf->placeholder), "%s", placeholder);
    }
}

void iui_textfield_set_text(iui_textfield_t *tf, const char *utf8) {
    if (!tf) return;
    tf->buf[0] = '\0';
    tf->len = 0;
    if (utf8 && utf8[0]) {
        size_t n = strlen(utf8);
        if (n >= IUI_TEXTFIELD_CAP) n = IUI_TEXTFIELD_CAP - 1u;
        while (n > 0 && (((unsigned char)utf8[n] & 0xC0u) == 0x80u)) {
            n--;
        }
        memcpy(tf->buf, utf8, n);
        tf->buf[n] = '\0';
        tf->len = (int)n;
    }
    tf->cursor = tf->len;
    tf->sel_anchor = -1;
    tf->preedit[0] = '\0';
    tf->preedit_len = 0;
    tf->preedit_cursor = 0;
}

void iui_textfield_clear(iui_textfield_t *tf) {
    if (!tf) return;
    tf->buf[0] = '\0';
    tf->len = 0;
    tf->cursor = 0;
    tf->sel_anchor = -1;
    tf->preedit[0] = '\0';
    tf->preedit_len = 0;
    tf->preedit_cursor = 0;
}

void iui_textfield_select_all(iui_textfield_t *tf) {
    if (!tf) return;
    if (tf->len > 0) {
        tf->sel_anchor = 0;
        tf->cursor = tf->len;
    } else {
        tf->sel_anchor = -1;
        tf->cursor = 0;
    }
}

bool iui_textfield_has_selection(const iui_textfield_t *tf) {
    return tf && tf->sel_anchor >= 0 && tf->sel_anchor != tf->cursor;
}

void iui_textfield_selection_range(const iui_textfield_t *tf, int *out_start, int *out_end) {
    int s = 0, e = 0;
    if (tf) {
        if (tf->sel_anchor >= 0 && tf->sel_anchor != tf->cursor) {
            s = tf->sel_anchor < tf->cursor ? tf->sel_anchor : tf->cursor;
            e = tf->sel_anchor < tf->cursor ? tf->cursor : tf->sel_anchor;
        } else {
            s = tf->cursor;
            e = tf->cursor;
        }
        if (s < 0) s = 0;
        if (e > tf->len) e = tf->len;
    }
    if (out_start) *out_start = s;
    if (out_end) *out_end = e;
}

int iui_textfield_copy_selection(const iui_textfield_t *tf, char *out, size_t cap) {
    if (!tf || !out || cap == 0) return 0;
    out[0] = '\0';
    if (!iui_textfield_has_selection(tf)) return 0;
    int s = 0, e = 0;
    iui_textfield_selection_range(tf, &s, &e);
    int n = e - s;
    if (n <= 0) return 0;
    if ((size_t)n >= cap) n = (int)cap - 1;
    memcpy(out, tf->buf + s, (size_t)n);
    out[n] = '\0';
    return n;
}

bool iui_textfield_delete_selection(iui_textfield_t *tf) {
    if (!iui_textfield_has_selection(tf)) return false;
    int s = 0, e = 0;
    iui_textfield_selection_range(tf, &s, &e);
    if (e > s) {
        memmove(tf->buf + s, tf->buf + e, (size_t)(tf->len - e) + 1u);
        tf->len -= (e - s);
        tf->cursor = s;
    }
    tf->sel_anchor = -1;
    return true;
}

bool iui_textfield_insert_utf8(iui_textfield_t *tf, const char *utf8, int nbytes) {
    if (!tf || !utf8 || nbytes <= 0) return false;
    char clean[IUI_TEXTFIELD_CAP];
    int clen = 0;
    for (int i = 0; i < nbytes && clen < (int)IUI_TEXTFIELD_CAP - 1; i++) {
        unsigned char ch = (unsigned char)utf8[i];
        if (ch == '\0' || ch == '\r' || ch == '\n') continue;
        if (ch < 0x20u && ch != '\t') continue;
        clean[clen++] = (ch == '\t') ? ' ' : (char)ch;
    }
    if (clen <= 0) return false;

    (void)iui_textfield_delete_selection(tf);

    int avail = (int)IUI_TEXTFIELD_CAP - 1 - tf->len;
    if (avail <= 0) return false;
    if (clen > avail) {
        clen = avail;
        while (clen > 0 && (((unsigned char)clean[clen] & 0xC0u) == 0x80u)) {
            clen--;
        }
    }
    if (clen <= 0) return false;

    memmove(tf->buf + tf->cursor + clen, tf->buf + tf->cursor,
            (size_t)(tf->len - tf->cursor) + 1u);
    memcpy(tf->buf + tf->cursor, clean, (size_t)clen);
    tf->len += clen;
    tf->cursor += clen;
    tf->sel_anchor = -1;
    return true;
}

void iui_textfield_set_preedit(iui_textfield_t *tf, const char *utf8, int cursor_byte) {
    if (!tf) return;
    if (!utf8 || !utf8[0]) {
        tf->preedit[0] = '\0';
        tf->preedit_len = 0;
        tf->preedit_cursor = 0;
        return;
    }
    size_t n = strlen(utf8);
    if (n >= IUI_TEXTFIELD_PRE_CAP) n = IUI_TEXTFIELD_PRE_CAP - 1u;
    memcpy(tf->preedit, utf8, n);
    tf->preedit[n] = '\0';
    tf->preedit_len = (int)n;
    if (cursor_byte < 0) cursor_byte = 0;
    if (cursor_byte > tf->preedit_len) cursor_byte = tf->preedit_len;
    tf->preedit_cursor = cursor_byte;
}

bool iui_textfield_commit_ime(iui_textfield_t *tf, const char *utf8, double now_ms) {
    if (!tf) return false;
    tf->preedit[0] = '\0';
    tf->preedit_len = 0;
    tf->preedit_cursor = 0;
    if (!utf8 || !utf8[0]) return false;
    bool ok = iui_textfield_insert_utf8(tf, utf8, (int)strlen(utf8));
    if (ok) {
        tf->changed = true;
        tf->last_edit_ms = now_ms;
    }
    return ok;
}

static void move_cursor(iui_textfield_t *tf, int new_pos, bool extend_sel) {
    if (extend_sel) {
        if (tf->sel_anchor < 0) tf->sel_anchor = tf->cursor;
    } else {
        tf->sel_anchor = -1;
    }
    if (new_pos < 0) new_pos = 0;
    if (new_pos > tf->len) new_pos = tf->len;
    tf->cursor = new_pos;
    if (tf->sel_anchor == tf->cursor) tf->sel_anchor = -1;
}

bool iui_textfield_handle_key(iui_textfield_t *tf, const iui_key_event_t *ev,
                              const iui_clipboard_ops_t *clip, double now_ms) {
    if (!tf || !ev || !ev->pressed) return false;
    tf->changed = false;
    tf->submitted = false;
    tf->cancelled = false;

    const bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    const bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    const bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;
    const bool super = (ev->mods & IUI_MOD_SUPER) != 0u;

    if (ctrl && !alt && !super) {
        switch (ev->key) {
            case IUI_KEY_A:
                iui_textfield_select_all(tf);
                tf->last_edit_ms = now_ms;
                return true;
            case IUI_KEY_C:
                if (clip && clip->set_text && iui_textfield_has_selection(tf)) {
                    char tmp[IUI_TEXTFIELD_CAP];
                    if (iui_textfield_copy_selection(tf, tmp, sizeof(tmp)) > 0) {
                        clip->set_text(clip->ud, tmp);
                    }
                }
                return true;
            case IUI_KEY_X:
                if (iui_textfield_has_selection(tf)) {
                    if (clip && clip->set_text) {
                        char tmp[IUI_TEXTFIELD_CAP];
                        if (iui_textfield_copy_selection(tf, tmp, sizeof(tmp)) > 0) {
                            clip->set_text(clip->ud, tmp);
                        }
                    }
                    if (iui_textfield_delete_selection(tf)) {
                        tf->changed = true;
                        tf->last_edit_ms = now_ms;
                    }
                }
                return true;
            case IUI_KEY_V:
                if (clip && clip->get_text) {
                    char tmp[IUI_TEXTFIELD_CAP];
                    int n = clip->get_text(clip->ud, tmp, sizeof(tmp));
                    if (n > 0 && iui_textfield_insert_utf8(tf, tmp, n)) {
                        tf->changed = true;
                        tf->last_edit_ms = now_ms;
                    }
                }
                return true;
            case IUI_KEY_U:
                if (tf->cursor > 0) {
                    memmove(tf->buf, tf->buf + tf->cursor, (size_t)(tf->len - tf->cursor) + 1u);
                    tf->len -= tf->cursor;
                    tf->cursor = 0;
                    tf->sel_anchor = -1;
                    tf->changed = true;
                    tf->last_edit_ms = now_ms;
                }
                return true;
            case IUI_KEY_W:
            case IUI_KEY_BACKSPACE:
                if (iui_textfield_has_selection(tf)) {
                    iui_textfield_delete_selection(tf);
                    tf->changed = true;
                    tf->last_edit_ms = now_ms;
                } else if (tf->cursor > 0) {
                    int np = word_prev(tf->buf, tf->cursor);
                    memmove(tf->buf + np, tf->buf + tf->cursor,
                            (size_t)(tf->len - tf->cursor) + 1u);
                    tf->len -= (tf->cursor - np);
                    tf->cursor = np;
                    tf->changed = true;
                    tf->last_edit_ms = now_ms;
                }
                return true;
            case IUI_KEY_DELETE:
                if (iui_textfield_has_selection(tf)) {
                    iui_textfield_delete_selection(tf);
                    tf->changed = true;
                    tf->last_edit_ms = now_ms;
                } else if (tf->cursor < tf->len) {
                    int np = word_next(tf->buf, tf->len, tf->cursor);
                    memmove(tf->buf + tf->cursor, tf->buf + np,
                            (size_t)(tf->len - np) + 1u);
                    tf->len -= (np - tf->cursor);
                    tf->changed = true;
                    tf->last_edit_ms = now_ms;
                }
                return true;
            case IUI_KEY_LEFT:
                move_cursor(tf, word_prev(tf->buf, tf->cursor), shift);
                tf->last_edit_ms = now_ms;
                return true;
            case IUI_KEY_RIGHT:
                move_cursor(tf, word_next(tf->buf, tf->len, tf->cursor), shift);
                tf->last_edit_ms = now_ms;
                return true;
            default:
                return false;
        }
    }

    if (alt || super) return false;

    switch (ev->key) {
        case IUI_KEY_ENTER:
            tf->submitted = true;
            return true;
        case IUI_KEY_ESC:
            tf->cancelled = true;
            return true;
        case IUI_KEY_TAB:
            return false; /* Never trap Tab in a single-line text field (WCAG 2.1.2) */
        case IUI_KEY_LEFT:
            if (!shift && iui_textfield_has_selection(tf)) {
                int s = 0, e = 0;
                iui_textfield_selection_range(tf, &s, &e);
                move_cursor(tf, s, false);
            } else {
                move_cursor(tf, iui_utf8_prev_cp(tf->buf, tf->cursor), shift);
            }
            tf->last_edit_ms = now_ms;
            return true;
        case IUI_KEY_RIGHT:
            if (!shift && iui_textfield_has_selection(tf)) {
                int s = 0, e = 0;
                iui_textfield_selection_range(tf, &s, &e);
                move_cursor(tf, e, false);
            } else {
                move_cursor(tf, iui_utf8_next_cp(tf->buf, tf->len, tf->cursor), shift);
            }
            tf->last_edit_ms = now_ms;
            return true;
        case IUI_KEY_HOME:
            move_cursor(tf, 0, shift);
            tf->last_edit_ms = now_ms;
            return true;
        case IUI_KEY_END:
            move_cursor(tf, tf->len, shift);
            tf->last_edit_ms = now_ms;
            return true;
        case IUI_KEY_BACKSPACE:
            if (iui_textfield_has_selection(tf)) {
                iui_textfield_delete_selection(tf);
                tf->changed = true;
                tf->last_edit_ms = now_ms;
            } else if (tf->cursor > 0) {
                int prev = iui_utf8_prev_cp(tf->buf, tf->cursor);
                memmove(tf->buf + prev, tf->buf + tf->cursor,
                        (size_t)(tf->len - tf->cursor) + 1u);
                tf->len -= (tf->cursor - prev);
                tf->cursor = prev;
                tf->changed = true;
                tf->last_edit_ms = now_ms;
            }
            return true;
        case IUI_KEY_DELETE:
            if (iui_textfield_has_selection(tf)) {
                iui_textfield_delete_selection(tf);
                tf->changed = true;
                tf->last_edit_ms = now_ms;
            } else if (tf->cursor < tf->len) {
                int next = iui_utf8_next_cp(tf->buf, tf->len, tf->cursor);
                memmove(tf->buf + tf->cursor, tf->buf + next,
                        (size_t)(tf->len - next) + 1u);
                tf->len -= (next - tf->cursor);
                tf->changed = true;
                tf->last_edit_ms = now_ms;
            }
            return true;
        default:
            break;
    }

    if (ev->text_len > 0) {
        if (iui_textfield_insert_utf8(tf, ev->text, ev->text_len)) {
            tf->changed = true;
            tf->last_edit_ms = now_ms;
        }
        return true;
    }
    return false;
}
