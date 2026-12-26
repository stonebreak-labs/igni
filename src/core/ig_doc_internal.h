#ifndef IG_DOC_INTERNAL_H
#define IG_DOC_INTERNAL_H

#include "ig_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static inline bool is_utf8_cont(uint8_t b) {
    return (b & 0xC0u) == 0x80u;
}

static inline float doc_measure_prefix(ig_ctx_t *ctx, const char *s, size_t len, float font_px, bool mono) {
    return ig_measure_advance_px(ctx, s, len, font_px, mono);
}

static inline uint32_t doc_x_to_line_offset(ig_ctx_t *ctx, const char *line, uint32_t line_len,
                                     float local_x, float font_px, bool mono) {
    if (local_x <= 0.0f || line_len == 0u) return 0u;
    uint32_t best_off = 0u;
    float best_dist = local_x;
    uint32_t i = 0u;
    while (i < line_len) {
        i++;
        while (i < line_len && is_utf8_cont((uint8_t)line[i])) i++;
        float w = doc_measure_prefix(ctx, line, i, font_px, mono);
        float d = fabsf(w - local_x);
        if (d < best_dist) {
            best_dist = d;
            best_off  = i;
        }
        if (w > local_x + font_px) break;
    }
    return best_off;
}

/* Common key-chord dispatcher shared by TextField and Code Editor */
static inline bool doc_handle_key_chord(ig_ctx_t *ctx, ig_doc_t doc, const ig_ev_t *ev,
                                 bool multiline, bool read_only, bool *out_mutated) {
    if (out_mutated) *out_mutated = false;
    bool shift   = (ev->mods & IG_MOD_SHIFT) != 0u;
    bool ctrl    = (ev->mods & IG_MOD_CTRL)  != 0u;
    bool alt     = (ev->mods & IG_MOD_ALT)   != 0u;
    bool super   = (ev->mods & IG_MOD_SUPER) != 0u;
    bool primary = ctrl || super;
    uint32_t k = ev->key;
    uint32_t ch = (k >= IG_KEY_CHAR) ? (k - IG_KEY_CHAR) : 0u;
    if (ch >= 'A' && ch <= 'Z') ch = ch - 'A' + 'a';

    if (primary && !alt) {
        if (ch == 'a') { ig_doc_select_all(ctx, doc); return true; }
        if (ch == 'c') { (void)ig_doc_copy(ctx, doc); return true; }
        if (ch == 'x' && !read_only) {
            if (ig_doc_cut(ctx, doc, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'v' && !read_only) {
            if (ig_doc_paste(ctx, doc, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'z' && !read_only) {
            bool ok = shift ? ig_doc_redo(ctx, doc) : ig_doc_undo(ctx, doc);
            if (ok && out_mutated) *out_mutated = true;
            return true;
        }
        if (ch == 'y' && !read_only) {
            if (ig_doc_redo(ctx, doc) && out_mutated) *out_mutated = true;
            return true;
        }
        if (multiline && !read_only && ch == ']') {
            uint32_t cur = ig_doc_cursor(ctx, doc);
            ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, cur);
            uint32_t ls = 0u, le = 0u;
            if (ig_doc_line_range(ctx, doc, loc.line, &ls, &le)) {
                if (ig_doc_insert(ctx, doc, ls, "    ", 4u, ev->time_ms) && out_mutated) *out_mutated = true;
            }
            return true;
        }
        if (multiline && !read_only && ch == '[') {
            uint32_t cur = ig_doc_cursor(ctx, doc);
            ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, doc, cur);
            uint32_t ls = 0u, le = 0u;
            if (ig_doc_line_range(ctx, doc, loc.line, &ls, &le) && le > ls) {
                char lead[5];
                uint32_t max_rm = (le - ls) < 4u ? (le - ls) : 4u;
                uint32_t got = ig_doc_copy_range(ctx, doc, ls, max_rm, lead, sizeof(lead));
                uint32_t rm = 0u;
                if (got > 0u && lead[0] == '\t') {
                    rm = 1u;
                } else {
                    while (rm < got && lead[rm] == ' ') rm++;
                }
                if (rm > 0u && ig_doc_delete(ctx, doc, ls, rm, ev->time_ms) && out_mutated) *out_mutated = true;
            }
            return true;
        }
    }

    switch (k) {
        case IG_KEY_LEFT:
            if (super && !ctrl && !alt) ig_doc_move_home(ctx, doc, false, shift);
            else                        ig_doc_move_left(ctx, doc, ctrl || alt, shift);
            return true;
        case IG_KEY_RIGHT:
            if (super && !ctrl && !alt) ig_doc_move_end(ctx, doc, false, shift);
            else                        ig_doc_move_right(ctx, doc, ctrl || alt, shift);
            return true;
        case IG_KEY_HOME:
            ig_doc_move_home(ctx, doc, primary, shift);
            return true;
        case IG_KEY_END:
            ig_doc_move_end(ctx, doc, primary, shift);
            return true;
        case IG_KEY_UP:
            if (super && !ctrl && !alt) { ig_doc_move_home(ctx, doc, true, shift); return true; }
            if (multiline) { ig_doc_move_up(ctx, doc, shift); return true; }
            return false;
        case IG_KEY_DOWN:
            if (super && !ctrl && !alt) { ig_doc_move_end(ctx, doc, true, shift); return true; }
            if (multiline) { ig_doc_move_down(ctx, doc, shift); return true; }
            return false;
        case IG_KEY_PAGE_UP:
            if (multiline) {
                for (int i = 0; i < 12; i++) ig_doc_move_up(ctx, doc, shift);
                return true;
            }
            return false;
        case IG_KEY_PAGE_DOWN:
            if (multiline) {
                for (int i = 0; i < 12; i++) ig_doc_move_down(ctx, doc, shift);
                return true;
            }
            return false;
        case IG_KEY_BACKSPACE:
            if (!read_only && ig_doc_backspace(ctx, doc, ctrl || alt, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        case IG_KEY_DELETE:
            if (!read_only && ig_doc_delete_forward(ctx, doc, ctrl || alt, ev->time_ms) && out_mutated) *out_mutated = true;
            return true;
        case IG_KEY_ENTER:
            if (multiline && !read_only) {
                if (ig_doc_insert_at_cursor(ctx, doc, "\n", 1u, ev->time_ms) && out_mutated) *out_mutated = true;
                return true;
            }
            return false;
        case IG_KEY_TAB:
            if (multiline && !read_only && !primary && !shift) {
                if (ig_doc_insert_at_cursor(ctx, doc, "    ", 4u, ev->time_ms) && out_mutated) *out_mutated = true;
                return true;
            }
            return false;
        default:
            return false;
    }
}

#endif /* IG_DOC_INTERNAL_H */
