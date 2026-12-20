#ifndef IGNITE_UI_STATE_H
#define IGNITE_UI_STATE_H

#include "iui_draw.h"
#include "iui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI — Retained Component State Hooks, Critically/Under-Damped
 * 144Hz Spring Physics, Drag-and-Drop, Context Menu Ownership, and
 * Live Element Inspector State.
 *
 * 100% Pure ISO C11, zero heap allocations, zero globals (instance-owned).
 */

#define IUI_STATE_SLOTS  128u
#define IUI_SPRING_SLOTS 64u

typedef struct {
    uint32_t id;
    int32_t  i_val;
    float    f_val;
    bool     b_val;
    bool     used;
} iui_state_slot_t;

typedef struct {
    uint32_t id;
    float    pos;
    float    vel;
    uint32_t last_frame;
} iui_spring_slot_t;

/* Fixed-capacity retained key-value store (React-like hooks keyed by Clay_ElementId.id) */
typedef struct {
    iui_state_slot_t  slots[IUI_STATE_SLOTS];
    iui_spring_slot_t springs[IUI_SPRING_SLOTS];
} iui_store_t;

/* Drag-and-Drop transient state (6 px activation threshold so clicks stay crisp) */
typedef struct {
    bool     pressing;      /* Pointer went down on a draggable source */
    bool     dragging;      /* Moved past threshold; active drag in flight */
    bool     dropped;       /* Released this frame (consumed by matching drop target) */
    uint32_t source_id;
    uint32_t kind;          /* App-defined payload category tag (non-zero) */
    int32_t  payload_idx;
    float    start_x;
    float    start_y;
    uint32_t hover_target_id;
    char     label[64];
} iui_dnd_t;

/* Context menu & submenu transient ownership */
typedef struct {
    bool     open;
    bool     just_opened;
    uint32_t menu_id;
    float    anchor_x;
    float    anchor_y;
    int32_t  highlight;
    int32_t  sub_open_idx;  /* Index of parent item whose submenu is open (-1 = none) */
    int32_t  sub_highlight;
} iui_menu_state_t;

/* Built-in Interactive Element Picker / Inspector (Ctrl+Shift+I) */
typedef struct {
    bool     enabled;       /* Inspector overlay active */
    bool     pinned;        /* User clicked an element to lock inspection */
    uint32_t elem_id;
    float    x, y, w, h;
    float    contrast;      /* Estimated foreground/background contrast */
    char     role[32];
    char     label[96];
    char     value[96];
    char     token_hint[128];
} iui_inspector_t;

void iui_store_init(iui_store_t *s);
bool *iui_store_bool(iui_store_t *s, uint32_t id, bool initial);
int32_t *iui_store_int(iui_store_t *s, uint32_t id, int32_t initial);
float *iui_store_float(iui_store_t *s, uint32_t id, float initial);

/*
 * Critically/under-damped spring physics step.
 * Respects calm_motion (snaps directly to target when true).
 * Returns current interpolated position; sets *out_active = true while settling.
 */
float iui_store_spring(iui_store_t *s, uint32_t id, float target,
                       float stiffness, float damping, float dt,
                       uint32_t frame_seq, bool calm_motion, bool *out_active);

/* Drag-and-Drop lifecycle */
void iui_dnd_frame_begin(iui_dnd_t *d, const iui_input_state_t *in);
void iui_dnd_frame_end(iui_dnd_t *d);
bool iui_dnd_source(iui_dnd_t *d, const iui_input_state_t *in,
                    uint32_t source_id, bool hovered,
                    uint32_t kind, int32_t payload_idx, const char *preview_label);
bool iui_dnd_target(iui_dnd_t *d, uint32_t target_id, bool hovered,
                    uint32_t kind, int32_t *out_payload_idx, bool *out_hovering);
void iui_dnd_emit_ghost(const iui_dnd_t *d, const iui_input_state_t *in,
                        const iui_renderer_t *r, const iui_text_measurer_t *m,
                        float scale, float font_px,
                        iui_rgba_t bg, iui_rgba_t fg, iui_rgba_t border);

/* Context menu helpers */
void iui_menu_open(iui_menu_state_t *m, uint32_t menu_id, float x, float y);
void iui_menu_close(iui_menu_state_t *m);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_STATE_H */
