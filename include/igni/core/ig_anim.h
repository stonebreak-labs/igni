#ifndef IGNI_ANIM_H
#define IGNI_ANIM_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    IG_ANIM_PROP_NONE = 0,
    IG_ANIM_PROP_OPACITY,
    IG_ANIM_PROP_TX,
    IG_ANIM_PROP_TY,
    IG_ANIM_PROP_SX,
    IG_ANIM_PROP_SY,
    IG_ANIM_PROP_ROT_RAD,
    IG_ANIM_PROP_BG_COLOR,
    IG_ANIM_PROP_SIGNAL_F32,
    IG_ANIM_PROP_SIGNAL_RGBA
} ig_anim_prop_t;

typedef enum {
    IG_EASE_LINEAR = 0,
    IG_EASE_OUT_CUBIC,
    IG_EASE_IN_OUT_CUBIC,
    IG_EASE_OUT_EXPO
} ig_ease_t;

typedef struct {
    float stiffness;  /* e.g. 280.0f */
    float damping;    /* e.g. 26.0f */
    float mass;       /* e.g. 1.0f */
    float epsilon;    /* settle threshold, e.g. 0.001f */
} ig_spring_cfg_t;

static inline ig_spring_cfg_t ig_spring_snappy(void) {
    ig_spring_cfg_t c = { 340.0f, 30.0f, 1.0f, 0.001f };
    return c;
}

static inline ig_spring_cfg_t ig_spring_gentle(void) {
    ig_spring_cfg_t c = { 180.0f, 24.0f, 1.0f, 0.001f };
    return c;
}

/* Reduced motion (WCAG 2.3.3) */
void ig_set_calm_motion(ig_ctx_t *ctx, bool enabled);
bool ig_calm_motion(const ig_ctx_t *ctx);

/* Start or retarget a 144Hz spring on a node's paint-only property (0 layout work!) */
ig_anim_t ig_spring_node(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop,
                           float target, ig_spring_cfg_t cfg);

/* Start or retarget a spring driving an f32 signal */
ig_anim_t ig_spring_sig_f32(ig_ctx_t *ctx, ig_sig_t sig, float target, ig_spring_cfg_t cfg);

/* Start or retarget a timed transition on a node's paint-only float property */
ig_anim_t ig_transition_node(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop,
                               float target, float duration_sec, ig_ease_t ease);

/* Start or retarget a timed color transition on a node's background color (0 layout work!) */
ig_anim_t ig_transition_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t target,
                                   float duration_sec, ig_ease_t ease);

/* Declarative GPU enter transition (opacity + transform, reduced-motion safe, 0 layout work!) */
void      ig_node_enter(ig_ctx_t *ctx, ig_node_t node, ig_transition_kind_t trans,
                        uint16_t duration_ms);

void       ig_anim_cancel(ig_ctx_t *ctx, ig_anim_t anim);
bool       ig_anim_is_active(const ig_ctx_t *ctx, ig_anim_t anim);
uint32_t   ig_anim_active_count(const ig_ctx_t *ctx);
bool       ig_anim_has_active(const ig_ctx_t *ctx);

/* Advance all springs/transitions by dt_sec; returns true if any animation remains active */
bool       ig_anim_tick(ig_ctx_t *ctx, float dt_sec);

/* First-class FLIP (First, Last, Invert, Play) layout transitions (0 layout passes during glide).
 * Call ig_anim_flip_record() before reordering/inserting children under `parent`,
 * then ig_anim_flip_play() after reordering (runs immediately if clean or right after next layout). */
void       ig_anim_flip_record(ig_ctx_t *ctx, ig_node_t parent);
void       ig_anim_flip_play(ig_ctx_t *ctx, ig_node_t parent, float duration_sec, ig_ease_t ease);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_ANIM_H */
