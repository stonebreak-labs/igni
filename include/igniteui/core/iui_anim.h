#ifndef IGNITE_UI_ANIM_H
#define IGNITE_UI_ANIM_H

#include "iui_types.h"
#include "iui_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IUI_ANIM_PROP_NONE = 0,
    IUI_ANIM_PROP_OPACITY,
    IUI_ANIM_PROP_TX,
    IUI_ANIM_PROP_TY,
    IUI_ANIM_PROP_SX,
    IUI_ANIM_PROP_SY,
    IUI_ANIM_PROP_ROT_RAD,
    IUI_ANIM_PROP_BG_COLOR,
    IUI_ANIM_PROP_SIGNAL_F32,
    IUI_ANIM_PROP_SIGNAL_RGBA
} iui_anim_prop_t;

typedef enum {
    IUI_EASE_LINEAR = 0,
    IUI_EASE_OUT_CUBIC,
    IUI_EASE_IN_OUT_CUBIC,
    IUI_EASE_OUT_EXPO
} iui_ease_t;

typedef struct {
    float stiffness;  /* e.g. 280.0f */
    float damping;    /* e.g. 26.0f */
    float mass;       /* e.g. 1.0f */
    float epsilon;    /* settle threshold, e.g. 0.001f */
} iui_spring_cfg_t;

static inline iui_spring_cfg_t iui_spring_snappy(void) {
    iui_spring_cfg_t c = { 340.0f, 30.0f, 1.0f, 0.001f };
    return c;
}

static inline iui_spring_cfg_t iui_spring_gentle(void) {
    iui_spring_cfg_t c = { 180.0f, 24.0f, 1.0f, 0.001f };
    return c;
}

/* Reduced motion (WCAG 2.3.3) */
void iui_set_calm_motion(iui_ctx_t *ctx, bool enabled);
bool iui_calm_motion(const iui_ctx_t *ctx);

/* Start or retarget a 144Hz spring on a node's paint-only property (0 layout work!) */
iui_anim_t iui_spring_node(iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop,
                           float target, iui_spring_cfg_t cfg);

/* Start or retarget a spring driving an f32 signal */
iui_anim_t iui_spring_sig_f32(iui_ctx_t *ctx, iui_sig_t sig, float target, iui_spring_cfg_t cfg);

/* Start or retarget a timed transition on a node's paint-only float property */
iui_anim_t iui_transition_node(iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop,
                               float target, float duration_sec, iui_ease_t ease);

/* Start or retarget a timed color transition on a node's background color (0 layout work!) */
iui_anim_t iui_transition_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t target,
                                   float duration_sec, iui_ease_t ease);

void       iui_anim_cancel(iui_ctx_t *ctx, iui_anim_t anim);
bool       iui_anim_is_active(const iui_ctx_t *ctx, iui_anim_t anim);
uint32_t   iui_anim_active_count(const iui_ctx_t *ctx);

/* Advance all springs/transitions by dt_sec; returns true if any animation remains active */
bool       iui_anim_tick(iui_ctx_t *ctx, float dt_sec);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_ANIM_H */
