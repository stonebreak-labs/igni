#ifndef IGNI_CANVAS_INTERNAL_H
#define IGNI_CANVAS_INTERNAL_H

#include "ig_internal.h"
#include "ig_canvas.h"

#define IG_CANVAS_TOUCH_DOWN   0u
#define IG_CANVAS_TOUCH_MOVE   1u
#define IG_CANVAS_TOUCH_UP     2u
#define IG_CANVAS_TOUCH_CANCEL 3u

#define IG_CANVAS_HIT_RECT     0u
#define IG_CANVAS_HIT_CIRCLE   1u
#define IG_CANVAS_TIP_MAX      256u

typedef struct {
    uint64_t    hit_id;
    uint8_t     kind;       /* IG_CANVAS_HIT_RECT | IG_CANVAS_HIT_CIRCLE */
    ig_cursor_t cursor;
    float       x, y, w, h; /* rect: screen (x,y,w,h); circle: screen (cx,cy,rx,ry) */
    ig_rect_t   clip;       /* active screen clip rect when registered */
    uint32_t    tip_off;    /* offset into rt->tip_arena, or UINT32_MAX */
    uint32_t    tip_len;
} ig_canvas_hit_t;

typedef struct {
    bool    active;
    int32_t id;
    float   x, y;
} ig_canvas_finger_t;

typedef struct ig_canvas_rt {
    struct ig_canvas_rt *next;
    ig_alloc_t           alloc;
    ig_ctx_t            *ctx;
    ig_node_t            node;
    uint32_t             node_idx;

    ig_canvas_paint_fn   on_paint;
    ig_canvas_hit_fn     on_hit;
    ig_ev_fn             on_pointer;
    void                *ud;
    ig_viewport_2d_t    *viewport;
    ig_sig_t             watch_sig;
    ig_sig_t             vp_change_sig;
    ig_frame_sub_t       frame_sub;

    /* Reusable hit-region + tooltip arena (grown once, 0 steady-state allocs) */
    ig_canvas_hit_t     *hits;
    uint32_t             hit_count;
    uint32_t             hit_cap;
    char                *tip_arena;
    uint32_t             tip_len;
    uint32_t             tip_cap;

    /* Reusable vector tessellation scratch buffers (grown once, 0 steady-state allocs) */
    ig_vec2_t           *scratch_pts;
    uint32_t             scratch_pts_cap;
    ig_vec2_t           *scratch_dash_pts;
    uint32_t             scratch_dash_cap;
    uint32_t            *scratch_ring;
    uint32_t             scratch_ring_cap;

    /* Interactive hover, press, tooltip & viewport pan/pinch state */
    uint64_t             hover_hit_id;
    uint64_t             press_hit_id;
    uint8_t              press_button;
    ig_cursor_t          last_cursor;
    ig_timer_t           tip_timer;
    ig_win_t             tip_win;
    bool                 tip_shown;
    char                 active_tip[IG_CANVAS_TIP_MAX];

    bool                 panning;
    bool                 panned_moved;
    uint8_t              pan_button;
    float                pan_last_x;
    float                pan_last_y;

    ig_canvas_finger_t   fingers[2];
    bool                 pinch_active;
    float                pinch_mid_x;
    float                pinch_mid_y;
    float                pinch_dist;
} ig_canvas_rt_t;

bool ig_canvas_viewport_touch_hook_(ig_ctx_t *ctx, ig_win_t win, uint8_t kind,
                                    int32_t touch_id, float x, float y, uint64_t time_ms);
void ig_canvas_viewport_on_wheel_(ig_canvas_rt_t *rt, ig_ev_t *ev);
bool ig_canvas_viewport_begin_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev, bool on_empty_bg);
bool ig_canvas_viewport_move_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev);
bool ig_canvas_viewport_end_pan_(ig_canvas_rt_t *rt, ig_ev_t *ev);
void ig_canvas_viewport_cancel_pan_(ig_canvas_rt_t *rt);

static inline void ig_canvas_set_node_cursor_(ig_ctx_t *ctx, ig_node_t node, ig_cursor_t cur) {
    uint32_t idx = 0u;
    if (ctx && ig_node_resolve(ctx, node, &idx)) {
        ctx->nodes.style_hot[idx].cursor = (uint8_t)cur;
    }
}

#endif /* IGNI_CANVAS_INTERNAL_H */
