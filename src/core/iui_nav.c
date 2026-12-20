#include "iui_nav.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================== Focus Manager (WCAG 2.2 AA+) ==================== */

void iui_focus_init(iui_focus_t *f) {
    if (!f) return;
    memset(f, 0, sizeof(*f));
}

void iui_focus_begin_frame(iui_focus_t *f) {
    if (!f) return;
    f->item_count = 0u;
    f->dup_count = 0u;
}

void iui_focus_register(iui_focus_t *f, uint32_t elem_id, iui_focus_role_t role,
                        uint32_t scroll_id, uint8_t scope, float radius, const char *label) {
    if (!f || elem_id == 0u || f->item_count >= IUI_FOCUS_MAX_ITEMS) return;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].id == elem_id) {
            if (f->dup_count < 16u) f->dup_ids[f->dup_count] = elem_id;
            f->dup_count++;
            return;
        }
    }
    iui_focus_item_t *it = &f->items[f->item_count++];
    memset(it, 0, sizeof(*it));
    it->id = elem_id;
    it->scroll_id = scroll_id;
    it->role = role;
    it->scope = scope;
    it->radius = radius;
    if (label && label[0]) {
        snprintf(it->label, sizeof(it->label), "%s", label);
    }
}

void iui_focus_mark_primary(iui_focus_t *f, uint32_t elem_id) {
    if (!f || elem_id == 0u) return;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].id == elem_id) {
            f->items[i].is_primary = true;
            return;
        }
    }
}

void iui_focus_set_value(iui_focus_t *f, uint32_t elem_id, const char *value_str) {
    if (!f || elem_id == 0u) return;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].id == elem_id) {
            if (value_str && value_str[0]) {
                snprintf(f->items[i].value, sizeof(f->items[i].value), "%s", value_str);
            } else {
                f->items[i].value[0] = '\0';
            }
            return;
        }
    }
}

const iui_focus_item_t *iui_focus_find(const iui_focus_t *f, uint32_t elem_id) {
    if (!f || elem_id == 0u) return NULL;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].id == elem_id) return &f->items[i];
    }
    return NULL;
}

static int find_first_in_scope(const iui_focus_t *f, uint8_t scope) {
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].scope == scope) return (int)i;
    }
    return -1;
}

bool iui_focus_end_frame(iui_focus_t *f) {
    if (!f) return false;
    bool scrolled = false;
    f->has_focused_box = false;
    f->has_focus_clip = false;

    for (uint32_t i = 0; i < f->item_count; i++) {
        Clay_ElementData ed = Clay_GetElementData((Clay_ElementId){ .id = f->items[i].id });
        if (ed.found) {
            f->items[i].x = ed.boundingBox.x;
            f->items[i].y = ed.boundingBox.y;
            f->items[i].w = ed.boundingBox.width;
            f->items[i].h = ed.boundingBox.height;
        }
    }

    int cur_idx = -1;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].id == f->focused_id && f->items[i].scope == f->active_scope) {
            cur_idx = (int)i;
            break;
        }
    }

    if (f->want_focus_first || (f->focused_id != 0u && cur_idx < 0)) {
        int first = find_first_in_scope(f, f->active_scope);
        if (first >= 0 && (f->want_focus_first || f->keyboard_mode)) {
            f->focused_id = f->items[first].id;
            cur_idx = first;
            f->want_scroll_visible = true;
        } else if (cur_idx < 0) {
            f->focused_id = 0u;
        }
        f->want_focus_first = false;
    }

    if (cur_idx >= 0) {
        const iui_focus_item_t *it = &f->items[cur_idx];
        if (it->w > 1.0f && it->h > 1.0f) {
            f->has_focused_box = true;
            f->focus_x = it->x;
            f->focus_y = it->y;
            f->focus_w = it->w;
            f->focus_h = it->h;
            f->focus_r = it->radius;
        }

        if (it->scroll_id != 0u) {
            Clay_ElementData sed = Clay_GetElementData((Clay_ElementId){ .id = it->scroll_id });
            Clay_ScrollContainerData sc = Clay_GetScrollContainerData((Clay_ElementId){ .id = it->scroll_id });
            if (sed.found) {
                f->has_focus_clip = true;
                f->focus_clip[0] = sed.boundingBox.x;
                f->focus_clip[1] = sed.boundingBox.y;
                f->focus_clip[2] = sed.boundingBox.x + sed.boundingBox.width;
                f->focus_clip[3] = sed.boundingBox.y + sed.boundingBox.height;
            }
            if (f->want_scroll_visible && sed.found && sc.found && sc.scrollPosition &&
                sc.contentDimensions.height > sc.scrollContainerDimensions.height + 2.0f) {
                float view_top = sed.boundingBox.y;
                float view_bot = sed.boundingBox.y + sed.boundingBox.height;
                float margin = 16.0f;
                float max_scroll = sc.contentDimensions.height - sc.scrollContainerDimensions.height;
                float delta = 0.0f;
                if (it->y < view_top + margin) {
                    delta = (view_top + margin) - it->y;
                } else if (it->y + it->h > view_bot - margin) {
                    delta = (view_bot - margin) - (it->y + it->h);
                }
                if (fabsf(delta) > 0.5f) {
                    float ny = sc.scrollPosition->y + delta;
                    if (ny > 0.0f) ny = 0.0f;
                    if (ny < -max_scroll) ny = -max_scroll;
                    if (fabsf(ny - sc.scrollPosition->y) > 0.5f) {
                        sc.scrollPosition->y = ny;
                        scrolled = true;
                    }
                }
            }
        }
        f->want_scroll_visible = false;
    }

    f->pending_activate_id = 0u;
    f->pending_step_id = 0u;
    f->pending_step_x = 0;
    f->pending_step_y = 0;
    return scrolled;
}

void iui_focus_on_pointer_down(iui_focus_t *f) {
    if (!f) return;
    f->keyboard_mode = false;
}

void iui_focus_set_focused(iui_focus_t *f, uint32_t elem_id, bool keyboard_mode) {
    if (!f) return;
    f->focused_id = elem_id;
    f->keyboard_mode = keyboard_mode;
    if (keyboard_mode) f->want_scroll_visible = true;
}

void iui_focus_push_scope(iui_focus_t *f, uint8_t scope) {
    if (!f) return;
    if (f->active_scope != scope) {
        f->prev_scope = f->active_scope;
        f->saved_focus_id = f->focused_id;
        f->active_scope = scope;
        f->focused_id = 0u;
        f->want_focus_first = true;
    }
}

void iui_focus_pop_scope(iui_focus_t *f) {
    if (!f) return;
    f->active_scope = f->prev_scope;
    f->prev_scope = IUI_FOCUS_SCOPE_MAIN;
    f->focused_id = f->saved_focus_id;
    f->saved_focus_id = 0u;
    f->want_focus_first = false;
    f->want_scroll_visible = true;
}

bool iui_focus_is_focused(const iui_focus_t *f, uint32_t elem_id) {
    return f && elem_id != 0u && f->focused_id == elem_id;
}

bool iui_focus_is_focused_visible(const iui_focus_t *f, uint32_t elem_id) {
    return f && elem_id != 0u && f->keyboard_mode && f->focused_id == elem_id;
}

bool iui_focus_consume_activate(iui_focus_t *f, uint32_t elem_id) {
    if (!f || elem_id == 0u || f->pending_activate_id != elem_id) return false;
    f->pending_activate_id = 0u;
    return true;
}

int iui_focus_consume_step_x(iui_focus_t *f, uint32_t elem_id) {
    if (!f || elem_id == 0u || f->pending_step_id != elem_id || f->pending_step_x == 0) return 0;
    int s = f->pending_step_x;
    f->pending_step_x = 0;
    if (f->pending_step_y == 0) f->pending_step_id = 0u;
    return s;
}

int iui_focus_consume_step_y(iui_focus_t *f, uint32_t elem_id) {
    if (!f || elem_id == 0u || f->pending_step_id != elem_id || f->pending_step_y == 0) return 0;
    int s = f->pending_step_y;
    f->pending_step_y = 0;
    if (f->pending_step_x == 0) f->pending_step_id = 0u;
    return s;
}

bool iui_focus_active_is_textfield(const iui_focus_t *f) {
    if (!f || f->focused_id == 0u) return false;
    const iui_focus_item_t *it = iui_focus_find(f, f->focused_id);
    return it && (it->role == IUI_ROLE_TEXTFIELD || it->role == IUI_ROLE_TEXTAREA);
}

static bool advance_focus_role(iui_focus_t *f, int dir, bool filter_role, iui_focus_role_t target_role) {
    if (!f || f->item_count == 0u) return false;
    uint32_t scope_ids[IUI_FOCUS_MAX_ITEMS];
    uint32_t n = 0u;
    int cur = -1;
    for (uint32_t i = 0; i < f->item_count; i++) {
        if (f->items[i].scope != f->active_scope) continue;
        if (filter_role && f->items[i].role != target_role) continue;
        if (f->items[i].id == f->focused_id) cur = (int)n;
        scope_ids[n++] = f->items[i].id;
    }
    if (n == 0u) return false;

    uint32_t next_idx = 0u;
    if (cur < 0) {
        next_idx = (dir > 0) ? 0u : (n - 1u);
    } else {
        int ni = (cur + dir) % (int)n;
        if (ni < 0) ni += (int)n;
        next_idx = (uint32_t)ni;
    }
    f->focused_id = scope_ids[next_idx];
    f->keyboard_mode = true;
    f->want_scroll_visible = true;
    return true;
}

bool iui_focus_handle_key(iui_focus_t *f, const iui_key_event_t *ev) {
    if (!f || !ev || !ev->pressed) return false;
    const bool shift = (ev->mods & IUI_MOD_SHIFT) != 0u;
    const bool ctrl  = (ev->mods & IUI_MOD_CTRL) != 0u;
    const bool alt   = (ev->mods & IUI_MOD_ALT) != 0u;
    const bool super = (ev->mods & IUI_MOD_SUPER) != 0u;

    if (ctrl || alt || super) return false;

    if (ev->key == IUI_KEY_TAB) {
        return advance_focus_role(f, shift ? -1 : 1, false, IUI_ROLE_BUTTON);
    }

    if (!f->keyboard_mode || f->focused_id == 0u) return false;
    const iui_focus_item_t *cur = iui_focus_find(f, f->focused_id);
    if (!cur) return false;

    if (cur->role == IUI_ROLE_TEXTFIELD || cur->role == IUI_ROLE_TEXTAREA) {
        return false;
    }

    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        if (cur->role == IUI_ROLE_BUTTON || cur->role == IUI_ROLE_TOGGLE ||
            cur->role == IUI_ROLE_TAB || cur->role == IUI_ROLE_LIST_ROW ||
            cur->role == IUI_ROLE_ACCORDION || cur->role == IUI_ROLE_SELECT ||
            cur->role == IUI_ROLE_TABLE_ROW || cur->role == IUI_ROLE_CHECKBOX ||
            cur->role == IUI_ROLE_RADIO || cur->role == IUI_ROLE_SWITCH ||
            cur->role == IUI_ROLE_TREE_ROW || cur->role == IUI_ROLE_MENU_ITEM) {
            f->pending_activate_id = cur->id;
            return true;
        }
    }

    if (cur->role == IUI_ROLE_SLIDER_H) {
        if (ev->key == IUI_KEY_LEFT)  { f->pending_step_id = cur->id; f->pending_step_x = -1; return true; }
        if (ev->key == IUI_KEY_RIGHT) { f->pending_step_id = cur->id; f->pending_step_x =  1; return true; }
        if (ev->key == IUI_KEY_HOME)  { f->pending_step_id = cur->id; f->pending_step_x = -999; return true; }
        if (ev->key == IUI_KEY_END)   { f->pending_step_id = cur->id; f->pending_step_x =  999; return true; }
    } else if (cur->role == IUI_ROLE_SLIDER_V) {
        if (ev->key == IUI_KEY_UP)    { f->pending_step_id = cur->id; f->pending_step_y =  1; return true; }
        if (ev->key == IUI_KEY_DOWN)  { f->pending_step_id = cur->id; f->pending_step_y = -1; return true; }
        if (ev->key == IUI_KEY_HOME)  { f->pending_step_id = cur->id; f->pending_step_y = -999; return true; }
        if (ev->key == IUI_KEY_END)   { f->pending_step_id = cur->id; f->pending_step_y =  999; return true; }
    } else if (cur->role == IUI_ROLE_SPLITTER) {
        if (ev->key == IUI_KEY_LEFT)  { f->pending_step_id = cur->id; f->pending_step_x = -1; return true; }
        if (ev->key == IUI_KEY_RIGHT) { f->pending_step_id = cur->id; f->pending_step_x =  1; return true; }
        if (ev->key == IUI_KEY_UP)    { f->pending_step_id = cur->id; f->pending_step_y = -1; return true; }
        if (ev->key == IUI_KEY_DOWN)  { f->pending_step_id = cur->id; f->pending_step_y =  1; return true; }
        if (ev->key == IUI_KEY_HOME)  { f->pending_step_id = cur->id; f->pending_step_x = -999; f->pending_step_y = -999; return true; }
        if (ev->key == IUI_KEY_END)   { f->pending_step_id = cur->id; f->pending_step_x =  999; f->pending_step_y =  999; return true; }
    } else if (cur->role == IUI_ROLE_TREE_ROW) {
        if (ev->key == IUI_KEY_UP)    return advance_focus_role(f, -1, true, IUI_ROLE_TREE_ROW);
        if (ev->key == IUI_KEY_DOWN)  return advance_focus_role(f,  1, true, IUI_ROLE_TREE_ROW);
        if (ev->key == IUI_KEY_LEFT)  { f->pending_step_id = cur->id; f->pending_step_x = -1; return true; }
        if (ev->key == IUI_KEY_RIGHT) { f->pending_step_id = cur->id; f->pending_step_x =  1; return true; }
    } else if (cur->role == IUI_ROLE_LIST_ROW || cur->role == IUI_ROLE_TABLE_ROW ||
               cur->role == IUI_ROLE_MENU_ITEM) {
        if (ev->key == IUI_KEY_UP)    return advance_focus_role(f, -1, true, cur->role);
        if (ev->key == IUI_KEY_DOWN)  return advance_focus_role(f,  1, true, cur->role);
    } else if (cur->role == IUI_ROLE_RADIO) {
        if (ev->key == IUI_KEY_UP || ev->key == IUI_KEY_LEFT)   return advance_focus_role(f, -1, true, IUI_ROLE_RADIO);
        if (ev->key == IUI_KEY_DOWN || ev->key == IUI_KEY_RIGHT) return advance_focus_role(f,  1, true, IUI_ROLE_RADIO);
    } else if (cur->role == IUI_ROLE_TAB) {
        if (ev->key == IUI_KEY_LEFT)  return advance_focus_role(f, -1, true, IUI_ROLE_TAB);
        if (ev->key == IUI_KEY_RIGHT) return advance_focus_role(f,  1, true, IUI_ROLE_TAB);
    }

    return false;
}

void iui_focus_emit_ring(const iui_focus_t *f, const iui_renderer_t *r, float scale,
                         iui_rgba_t ring_col, iui_rgba_t halo_col) {
    if (!f || !r || !f->keyboard_mode || !f->has_focused_box) return;

    float clip[4] = { 0.0f, 0.0f, 1e6f, 1e6f };
    if (f->has_focus_clip) {
        clip[0] = (f->focus_clip[0] - 4.0f) * scale;
        clip[1] = (f->focus_clip[1] - 4.0f) * scale;
        clip[2] = (f->focus_clip[2] + 4.0f) * scale;
        clip[3] = (f->focus_clip[3] + 4.0f) * scale;
    }

    float rad = f->focus_r > 0.0f ? f->focus_r : 8.0f;
    iui_rgba_t zero = { 0, 0, 0, 0 };

    iui_emit_rounded_rect(r, true, scale,
                          f->focus_x - 2.0f, f->focus_y - 2.0f,
                          f->focus_w + 4.0f, f->focus_h + 4.0f,
                          rad + 2.0f, 2.0f, zero, halo_col, clip);

    iui_emit_rounded_rect(r, true, scale,
                          f->focus_x - 4.0f, f->focus_y - 4.0f,
                          f->focus_w + 8.0f, f->focus_h + 8.0f,
                          rad + 4.0f, 2.25f, zero, ring_col, clip);
}

/* ==================== Vimium-Style Hint Overlay ==================== */

static const char k_hint_chars_home[] = "asdfjklghqweruio";
static const char k_hint_chars_full[] = "asdfjklghqweruioptyzxcvbnm";

void iui_hints_init(iui_hints_t *h) {
    if (!h) return;
    memset(h, 0, sizeof(*h));
}

void iui_hints_set_summary(iui_hints_t *h, const char *summary) {
    if (!h) return;
    if (summary && summary[0]) {
        snprintf(h->shortcut_bar, sizeof(h->shortcut_bar), "%s", summary);
    } else {
        h->shortcut_bar[0] = '\0';
    }
}

bool iui_hints_open(iui_hints_t *h, const iui_focus_t *f) {
    if (!h || !f) return false;
    char saved_bar[sizeof(h->shortcut_bar)];
    memcpy(saved_bar, h->shortcut_bar, sizeof(saved_bar));
    memset(h, 0, sizeof(*h));
    memcpy(h->shortcut_bar, saved_bar, sizeof(saved_bar));

    uint32_t count = 0u;
    for (uint32_t i = 0; i < f->item_count && count < IUI_FOCUS_MAX_ITEMS; i++) {
        const iui_focus_item_t *it = &f->items[i];
        if (it->scope != f->active_scope) continue;
        if (it->role == IUI_ROLE_SLIDER_H || it->role == IUI_ROLE_SLIDER_V ||
            it->role == IUI_ROLE_SPLITTER) continue;
        if (it->w < 12.0f || it->h < 12.0f) continue;

        float vx = it->x, vy = it->y, vw = it->w, vh = it->h;
        if (it->scroll_id != 0u) {
            Clay_ElementData sed = Clay_GetElementData((Clay_ElementId){ .id = it->scroll_id });
            if (sed.found) {
                float vl = fmaxf(it->x, sed.boundingBox.x);
                float vt = fmaxf(it->y, sed.boundingBox.y);
                float vr = fminf(it->x + it->w, sed.boundingBox.x + sed.boundingBox.width);
                float vb = fminf(it->y + it->h, sed.boundingBox.y + sed.boundingBox.height);
                vw = vr - vl;
                vh = vb - vt;
                if (vw < fminf(14.0f, it->w * 0.5f) || vh < fminf(14.0f, it->h * 0.5f)) {
                    continue;
                }
                vx = vl;
                vy = vt;
            }
        }

        bool dup = false;
        for (uint32_t d = 0; d < count; d++) {
            if (fabsf(h->targets[d].x - vx) < 6.0f && fabsf(h->targets[d].y - vy) < 6.0f) {
                dup = true;
                break;
            }
        }
        if (dup) continue;

        iui_hint_target_t *t = &h->targets[count++];
        t->elem_id = it->id;
        t->is_primary = it->is_primary;
        t->x = vx;
        t->y = vy;
        t->w = vw;
        t->h = vh;
    }
    if (count == 0u) return false;

    for (uint32_t i = 1; i < count; i++) {
        iui_hint_target_t key = h->targets[i];
        int key_band = (int)floorf((key.y + key.h * 0.5f) / 24.0f);
        uint32_t j = i;
        while (j > 0) {
            const iui_hint_target_t *prev = &h->targets[j - 1];
            int prev_band = (int)floorf((prev->y + prev->h * 0.5f) / 24.0f);
            bool prev_before = (prev_band < key_band) ||
                               (prev_band == key_band && (prev->is_primary && !key.is_primary)) ||
                               (prev_band == key_band && (prev->is_primary == key.is_primary) && prev->x <= key.x);
            if (prev_before) break;
            h->targets[j] = h->targets[j - 1];
            j--;
        }
        h->targets[j] = key;
    }

    const char *chars = (count <= 16u * 16u) ? k_hint_chars_home : k_hint_chars_full;
    uint32_t a = (uint32_t)strlen(chars);
    uint32_t p = 0u;
    while ((a - p) + p * a < count && p < a) p++;
    uint32_t singles = a - p;

    uint32_t assigned = 0u;
    for (uint32_t i = 0; i < singles && assigned < count; i++) {
        h->targets[assigned].code[0] = chars[i];
        h->targets[assigned].code[1] = '\0';
        assigned++;
    }
    for (uint32_t pi = singles; pi < a && assigned < count; pi++) {
        for (uint32_t j = 0; j < a && assigned < count; j++) {
            h->targets[assigned].code[0] = chars[pi];
            h->targets[assigned].code[1] = chars[j];
            h->targets[assigned].code[2] = '\0';
            assigned++;
        }
    }

    h->target_count = count;
    h->active = true;
    return true;
}

void iui_hints_close(iui_hints_t *h) {
    if (!h) return;
    h->active = false;
    h->prefix[0] = '\0';
    h->prefix_len = 0;
}

static char key_alpha_fallback(iui_key_t k) {
    if (k >= IUI_KEY_A && k <= IUI_KEY_Z) {
        return (char)('a' + (k - IUI_KEY_A));
    }
    return '\0';
}

bool iui_hints_handle_key(iui_hints_t *h, iui_focus_t *f, const iui_key_event_t *ev) {
    if (!h || !h->active || !ev || !ev->pressed || ev->is_repeat) return false;

    const bool ctrl = (ev->mods & IUI_MOD_CTRL) != 0u;
    if (ev->key == IUI_KEY_ESC || (ctrl && ev->key == IUI_KEY_J)) {
        iui_hints_close(h);
        return true;
    }
    if (ev->key == IUI_KEY_BACKSPACE) {
        if (h->prefix_len > 0) {
            h->prefix[--h->prefix_len] = '\0';
        } else {
            iui_hints_close(h);
        }
        return true;
    }

    char ch = '\0';
    if (ev->text_len == 1 && isalpha((unsigned char)ev->text[0])) {
        ch = (char)tolower((unsigned char)ev->text[0]);
    } else {
        ch = key_alpha_fallback(ev->key);
    }

    if (ch == '\0') {
        return true;
    }
    if (h->prefix_len >= 3) return true;

    char next[4];
    memcpy(next, h->prefix, (size_t)h->prefix_len);
    next[h->prefix_len] = ch;
    next[h->prefix_len + 1] = '\0';

    int matches = 0;
    uint32_t exact_id = 0u;
    for (uint32_t i = 0; i < h->target_count; i++) {
        if (strncmp(h->targets[i].code, next, (size_t)(h->prefix_len + 1)) == 0) {
            matches++;
            if (strcmp(h->targets[i].code, next) == 0) {
                exact_id = h->targets[i].elem_id;
            }
        }
    }

    if (exact_id != 0u) {
        if (f) {
            f->focused_id = exact_id;
            f->keyboard_mode = true;
            f->pending_activate_id = exact_id;
        }
        iui_hints_close(h);
    } else if (matches > 0) {
        memcpy(h->prefix, next, sizeof(h->prefix));
        h->prefix_len++;
    }
    return true;
}

void iui_hints_emit_overlay(const iui_hints_t *h, const iui_renderer_t *r,
                            const iui_text_measurer_t *measurer, float scale,
                            float win_w, float win_h,
                            iui_rgba_t bg_col, iui_rgba_t fg_col,
                            iui_rgba_t card_bg, iui_rgba_t card_fg,
                            iui_rgba_t border_col) {
    if (!h || !h->active || !r || !measurer) return;
    float full_clip[4] = { 0.0f, 0.0f, 1e6f, 1e6f };
    float font_px = 11.0f;

    if (win_w > 10.0f && win_h > 10.0f) {
        iui_emit_rounded_rect(r, true, scale, 0.0f, 0.0f, win_w, win_h, 12.0f, 0.0f,
                              (iui_rgba_t){ 0.0f, 0.0f, 0.0f, 0.22f },
                              (iui_rgba_t){ 0, 0, 0, 0 }, full_clip);
    }

    float max_badge_y = (win_h > 64.0f) ? (win_h - 36.0f) : 1e5f;

    for (uint32_t i = 0; i < h->target_count; i++) {
        const iui_hint_target_t *t = &h->targets[i];
        if (h->prefix_len > 0 &&
            strncmp(t->code, h->prefix, (size_t)h->prefix_len) != 0) {
            continue;
        }
        char upper[4];
        size_t len = strlen(t->code);
        for (size_t k = 0; k < len && k < 3u; k++) {
            upper[k] = (char)toupper((unsigned char)t->code[k]);
        }
        upper[len] = '\0';

        float tw = 0.0f, th = 0.0f;
        iui_measure_text_px(measurer, IUI_FONT_BOLD, (uint16_t)font_px, scale, upper, &tw, &th);
        float bw = fmaxf(20.0f, tw + 10.0f);
        float bh = fmaxf(19.0f, th + 4.0f);
        float bx = iui_clampf(t->x - 2.0f, 4.0f, (win_w > bw + 8.0f) ? (win_w - bw - 4.0f) : 4.0f);
        float by = iui_clampf(t->y - 3.0f, 4.0f, fmaxf(4.0f, max_badge_y - bh));

        iui_emit_rounded_rect(r, true, scale, bx, by, bw, bh, 5.0f, 1.0f, bg_col, border_col, full_clip);

        float tx = bx + (bw - tw) * 0.5f;
        float ty = by + (bh - th) * 0.5f - 1.0f;
        if (h->prefix_len > 0 && (size_t)h->prefix_len < len) {
            float pw = 0.0f, ph = 0.0f;
            char pbuf[4];
            memcpy(pbuf, upper, (size_t)h->prefix_len);
            pbuf[h->prefix_len] = '\0';
            iui_measure_text_px(measurer, IUI_FONT_BOLD, (uint16_t)font_px, scale, pbuf, &pw, &ph);
            iui_emit_text_quads(r, scale, tx, ty, pw, th,
                                IUI_FONT_BOLD, font_px, iui_rgba_a(fg_col, 0.42f),
                                full_clip, pbuf, h->prefix_len);
            iui_emit_text_quads(r, scale, tx + pw, ty, tw - pw, th,
                                IUI_FONT_BOLD, font_px, fg_col,
                                full_clip, upper + h->prefix_len, (int32_t)(len - (size_t)h->prefix_len));
        } else {
            iui_emit_text_quads(r, scale, tx, ty, tw, th,
                                IUI_FONT_BOLD, font_px, fg_col, full_clip,
                                upper, (int32_t)len);
        }
    }

    if (h->shortcut_bar[0] && win_w > 120.0f && win_h > 80.0f) { /* iui-lint-ok: viewport sanity floor */
        char bar_txt[200];
        if (h->prefix_len > 0) {
            char up[4];
            for (int k = 0; k < h->prefix_len && k < 3; k++) {
                up[k] = (char)toupper((unsigned char)h->prefix[k]);
            }
            up[h->prefix_len] = '\0';
            snprintf(bar_txt, sizeof(bar_txt), "[%s]  %s", up, h->shortcut_bar);
        } else {
            snprintf(bar_txt, sizeof(bar_txt), "%s", h->shortcut_bar);
        }
        char el_bar[200];
        iui_ellipsize_px(el_bar, sizeof(el_bar), bar_txt, measurer,
                         IUI_FONT_REGULAR, 10, scale, win_w - 36.0f);
        float bw_txt = 0.0f, bh_txt = 0.0f;
        iui_measure_text_px(measurer, IUI_FONT_REGULAR, 10, scale, el_bar, &bw_txt, &bh_txt);
        float strip_w = fminf(win_w - 16.0f, bw_txt + 18.0f);
        float strip_h = 20.0f;
        float sx = floorf((win_w - strip_w) * 0.5f);
        float sy = win_h - strip_h - 3.0f;
        iui_emit_rounded_rect(r, true, scale, sx, sy, strip_w, strip_h, 7.0f, 1.0f,
                              card_bg, iui_rgba_a(bg_col, 0.45f), full_clip);
        iui_emit_text_quads(r, scale,
                            sx + (strip_w - bw_txt) * 0.5f, sy + (strip_h - bh_txt) * 0.5f - 1.0f,
                            bw_txt, bh_txt, IUI_FONT_REGULAR, 10.0f, card_fg, full_clip,
                            el_bar, (int32_t)strlen(el_bar));
    }
}

/* ==================== Fuzzy Command Palette ==================== */

int iui_fuzzy_score(const char *query, const char *text) {
    if (!text) return -1;
    if (!query || !query[0]) return 100;

    int score = 0;
    int qi = 0;
    int consecutive = 0;
    int prev_match = -2;

    for (int ti = 0; text[ti] && query[qi]; ti++) {
        char qc = (char)tolower((unsigned char)query[qi]);
        char tc = (char)tolower((unsigned char)text[ti]);
        if (qc == tc) {
            score += 10;
            if (ti == 0) {
                score += 25;
            } else if (!isalnum((unsigned char)text[ti - 1])) {
                score += 18;
            }
            if (ti == prev_match + 1) {
                consecutive++;
                score += 12 * consecutive;
            } else {
                consecutive = 0;
            }
            prev_match = ti;
            qi++;
        }
    }
    if (query[qi] != '\0') return -1;
    int len = (int)strlen(text);
    score -= len / 4;
    return score < 0 ? 0 : score;
}

void iui_palette_init(iui_palette_t *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    iui_textfield_init(&p->query, "Type a command...");
}

void iui_palette_clear_cmds(iui_palette_t *p) {
    if (!p) return;
    p->cmd_count = 0u;
    p->filtered_count = 0u;
    p->selected = 0;
}

void iui_palette_add_cmd(iui_palette_t *p, uint32_t cmd_id, const char *category,
                         const char *label, const char *shortcut, bool active) {
    if (!p || p->cmd_count >= IUI_PALETTE_MAX_CMDS || !label || !label[0]) return;
    iui_palette_cmd_t *c = &p->cmds[p->cmd_count++];
    memset(c, 0, sizeof(*c));
    c->cmd_id = cmd_id;
    c->active = active;
    if (category && category[0]) snprintf(c->category, sizeof(c->category), "%s", category);
    snprintf(c->label, sizeof(c->label), "%s", label);
    if (shortcut && shortcut[0]) snprintf(c->shortcut, sizeof(c->shortcut), "%s", shortcut);
}

void iui_palette_refilter(iui_palette_t *p) {
    if (!p) return;
    p->filtered_count = 0u;
    for (uint32_t i = 0; i < p->cmd_count; i++) {
        char hay[128];
        if (p->cmds[i].category[0]) {
            snprintf(hay, sizeof(hay), "%s %s", p->cmds[i].category, p->cmds[i].label);
        } else {
            snprintf(hay, sizeof(hay), "%s", p->cmds[i].label);
        }
        int sc = iui_fuzzy_score(p->query.buf, hay);
        int sc_lbl = iui_fuzzy_score(p->query.buf, p->cmds[i].label);
        if (sc_lbl > sc) sc = sc_lbl + 15;
        if (sc < 0) continue;

        uint32_t pos = p->filtered_count;
        while (pos > 0 && p->scores[pos - 1] < sc) {
            p->filtered[pos] = p->filtered[pos - 1];
            p->scores[pos] = p->scores[pos - 1];
            pos--;
        }
        p->filtered[pos] = i;
        p->scores[pos] = sc;
        p->filtered_count++;
    }
    if (p->filtered_count == 0u) {
        p->selected = 0;
    } else if (p->selected >= (int)p->filtered_count) {
        p->selected = (int)p->filtered_count - 1;
    } else if (p->selected < 0) {
        p->selected = 0;
    }
}

void iui_palette_open(iui_palette_t *p, iui_focus_t *f) {
    if (!p) return;
    p->open = true;
    iui_textfield_clear(&p->query);
    p->query.focused = true;
    p->selected = 0;
    p->last_ptr_x = -9999.0f;
    p->last_ptr_y = -9999.0f;
    iui_palette_refilter(p);
    if (f) {
        iui_focus_push_scope(f, IUI_FOCUS_SCOPE_PALETTE);
        f->keyboard_mode = true;
    }
}

void iui_palette_close(iui_palette_t *p, iui_focus_t *f) {
    if (!p || !p->open) return;
    p->open = false;
    p->query.focused = false;
    if (f) {
        iui_focus_pop_scope(f);
    }
}

bool iui_palette_handle_key(iui_palette_t *p, iui_focus_t *f, const iui_key_event_t *ev,
                            const iui_clipboard_ops_t *clip, double now_ms,
                            uint32_t *out_exec_cmd) {
    if (out_exec_cmd) *out_exec_cmd = 0u;
    if (!p || !p->open || !ev || !ev->pressed) return false;

    const bool ctrl = (ev->mods & IUI_MOD_CTRL) != 0u;

    if (ev->key == IUI_KEY_ESC || (ctrl && ev->key == IUI_KEY_K)) {
        iui_palette_close(p, f);
        return true;
    }
    if (ev->key == IUI_KEY_DOWN || (ctrl && ev->key == IUI_KEY_N) ||
        (ev->key == IUI_KEY_TAB && (ev->mods & IUI_MOD_SHIFT) == 0u)) {
        if (p->filtered_count > 0u) {
            p->selected = (p->selected + 1) % (int)p->filtered_count;
        }
        return true;
    }
    if (ev->key == IUI_KEY_UP || (ctrl && ev->key == IUI_KEY_P) ||
        (ev->key == IUI_KEY_TAB && (ev->mods & IUI_MOD_SHIFT) != 0u)) {
        if (p->filtered_count > 0u) {
            p->selected = (p->selected - 1 + (int)p->filtered_count) % (int)p->filtered_count;
        }
        return true;
    }
    if (ev->key == IUI_KEY_ENTER) {
        if (p->filtered_count > 0u && p->selected >= 0 &&
            (uint32_t)p->selected < p->filtered_count) {
            uint32_t idx = p->filtered[p->selected];
            if (out_exec_cmd) *out_exec_cmd = p->cmds[idx].cmd_id;
        }
        iui_palette_close(p, f);
        return true;
    }

    if (iui_textfield_handle_key(&p->query, ev, clip, now_ms)) {
        if (p->query.changed) {
            p->selected = 0;
            iui_palette_refilter(p);
        }
        return true;
    }
    return true;
}
