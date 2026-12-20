#include "iui_state.h"
#include "iui_clay.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void iui_store_init(iui_store_t *s) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
}

static iui_state_slot_t *store_slot_find_or_alloc(iui_store_t *s, uint32_t id, bool *is_new) {
    *is_new = false;
    if (!s || id == 0u) return NULL;
    uint32_t h = (id * 2654435761u) % IUI_STATE_SLOTS;
    for (uint32_t i = 0; i < IUI_STATE_SLOTS; i++) {
        uint32_t idx = (h + i) % IUI_STATE_SLOTS;
        iui_state_slot_t *sl = &s->slots[idx];
        if (sl->used && sl->id == id) return sl;
        if (!sl->used) {
            sl->used = true;
            sl->id = id;
            *is_new = true;
            return sl;
        }
    }
    /* Table full: overwrite hashed bucket */
    iui_state_slot_t *ev = &s->slots[h];
    ev->used = true;
    ev->id = id;
    *is_new = true;
    return ev;
}

bool *iui_store_bool(iui_store_t *s, uint32_t id, bool initial) {
    bool is_new = false;
    iui_state_slot_t *sl = store_slot_find_or_alloc(s, id, &is_new);
    if (!sl) return NULL;
    if (is_new) sl->b_val = initial;
    return &sl->b_val;
}

int32_t *iui_store_int(iui_store_t *s, uint32_t id, int32_t initial) {
    bool is_new = false;
    iui_state_slot_t *sl = store_slot_find_or_alloc(s, id, &is_new);
    if (!sl) return NULL;
    if (is_new) sl->i_val = initial;
    return &sl->i_val;
}

float *iui_store_float(iui_store_t *s, uint32_t id, float initial) {
    bool is_new = false;
    iui_state_slot_t *sl = store_slot_find_or_alloc(s, id, &is_new);
    if (!sl) return NULL;
    if (is_new) sl->f_val = initial;
    return &sl->f_val;
}

float iui_store_spring(iui_store_t *s, uint32_t id, float target,
                       float stiffness, float damping, float dt,
                       uint32_t frame_seq, bool calm_motion, bool *out_active) {
    if (!s || id == 0u || calm_motion) return target;
    if (stiffness <= 1.0f) stiffness = 260.0f;
    if (damping <= 0.5f) damping = 26.0f;
    if (dt <= 0.0f) dt = 1.0f / 60.0f;
    if (dt > 0.05f) dt = 0.05f;

    iui_spring_slot_t *slot = NULL;
    iui_spring_slot_t *oldest = &s->springs[0];
    for (uint32_t i = 0; i < IUI_SPRING_SLOTS; i++) {
        if (s->springs[i].id == id) {
            slot = &s->springs[i];
            break;
        }
        if (s->springs[i].id == 0u && !slot) {
            slot = &s->springs[i];
        }
        if (s->springs[i].last_frame < oldest->last_frame) {
            oldest = &s->springs[i];
        }
    }
    if (!slot) slot = oldest;
    if (slot->id != id) {
        slot->id = id;
        slot->pos = target;
        slot->vel = 0.0f;
        slot->last_frame = frame_seq;
        return target;
    }

    slot->last_frame = frame_seq;
    /* Semi-implicit Euler in two substeps for rock-solid stability up to 60–240Hz */
    float sub_dt = dt * 0.5f;
    for (int step = 0; step < 2; step++) {
        float force = (target - slot->pos) * stiffness - slot->vel * damping;
        slot->vel += force * sub_dt;
        slot->pos += slot->vel * sub_dt;
    }
    if (fabsf(target - slot->pos) < 0.002f && fabsf(slot->vel) < 0.01f) {
        slot->pos = target;
        slot->vel = 0.0f;
    } else if (out_active) {
        *out_active = true;
    }
    return slot->pos;
}

void iui_dnd_frame_begin(iui_dnd_t *d, const iui_input_state_t *in) {
    if (!d || !in) return;
    d->dropped = false;
    d->hover_target_id = 0u;
    if (d->pressing && !d->dragging) {
        float dx = in->ptr_x - d->start_x;
        float dy = in->ptr_y - d->start_y;
        if (dx * dx + dy * dy >= 36.0f) { /* 6 px drag threshold */
            d->dragging = true;
        }
    }
    if (d->dragging && !in->ptr_down) {
        d->dropped = true;
    } else if (d->pressing && !d->dragging && !in->ptr_down) {
        d->pressing = false;
        d->source_id = 0u;
    }
}

void iui_dnd_frame_end(iui_dnd_t *d) {
    if (!d) return;
    if (d->dropped) {
        d->pressing = false;
        d->dragging = false;
        d->dropped = false;
        d->source_id = 0u;
        d->kind = 0u;
        d->hover_target_id = 0u;
    }
}

bool iui_dnd_source(iui_dnd_t *d, const iui_input_state_t *in,
                    uint32_t source_id, bool hovered,
                    uint32_t kind, int32_t payload_idx, const char *preview_label) {
    if (!d || !in || source_id == 0u || kind == 0u) return false;
    if (hovered && in->ptr_pressed && !d->pressing && !d->dragging) {
        d->pressing = true;
        d->dragging = false;
        d->dropped = false;
        d->source_id = source_id;
        d->kind = kind;
        d->payload_idx = payload_idx;
        d->start_x = in->ptr_x;
        d->start_y = in->ptr_y;
        snprintf(d->label, sizeof(d->label), "%s", preview_label ? preview_label : "");
    }
    return d->dragging && d->source_id == source_id;
}

bool iui_dnd_target(iui_dnd_t *d, uint32_t target_id, bool hovered,
                    uint32_t kind, int32_t *out_payload_idx, bool *out_hovering) {
    if (out_hovering) *out_hovering = false;
    if (!d || !d->dragging || d->kind != kind) return false;
    if (hovered) {
        d->hover_target_id = target_id;
        if (out_hovering) *out_hovering = true;
        if (d->dropped) {
            if (out_payload_idx) *out_payload_idx = d->payload_idx;
            return true;
        }
    }
    return false;
}

void iui_dnd_emit_ghost(const iui_dnd_t *d, const iui_input_state_t *in,
                        const iui_renderer_t *r, const iui_text_measurer_t *m,
                        float scale, float font_px,
                        iui_rgba_t bg, iui_rgba_t fg, iui_rgba_t border) {
    if (!d || !d->dragging || !in || !r) return;
    const char *txt = d->label[0] ? d->label : "Moving item";
    float tw = 0.0f, th = 0.0f;
    iui_measure_text_px(m, IUI_FONT_SEMIBOLD, (uint16_t)roundf(font_px), scale, txt, &tw, &th);
    float pad_x = roundf(font_px * 0.75f);
    float pad_y = roundf(font_px * 0.42f);
    float bw = tw + pad_x * 2.0f;
    float bh = th + pad_y * 2.0f;
    float bx = in->ptr_x + 12.0f;
    float by = in->ptr_y + 10.0f;
    if (bx + bw > in->width - 8.0f) bx = in->width - bw - 8.0f;
    if (by + bh > in->height - 8.0f) by = in->height - bh - 8.0f;
    if (bx < 4.0f) bx = 4.0f;
    if (by < 4.0f) by = 4.0f;

    float full_clip[4] = { 0.0f, 0.0f, (float)r->width, (float)r->height };
    iui_renderer_begin_top_layer(r);
    iui_emit_rounded_rect(r, true, scale, bx, by, bw, bh,
                          roundf(font_px * 0.5f), 1.5f, bg, border, full_clip);
    iui_emit_text_quads(r, scale, bx + pad_x, by + pad_y, tw, th,
                        IUI_FONT_SEMIBOLD, font_px, fg, full_clip, txt, (int32_t)strlen(txt));
}

void iui_menu_open(iui_menu_state_t *m, uint32_t menu_id, float x, float y) {
    if (!m) return;
    m->open = true;
    m->just_opened = true;
    m->menu_id = menu_id;
    m->anchor_x = x;
    m->anchor_y = y;
    m->highlight = 0;
    m->sub_open_idx = -1;
    m->sub_highlight = 0;
}

void iui_menu_close(iui_menu_state_t *m) {
    if (!m) return;
    m->open = false;
    m->just_opened = false;
    m->menu_id = 0u;
    m->highlight = 0;
    m->sub_open_idx = -1;
    m->sub_highlight = 0;
}
