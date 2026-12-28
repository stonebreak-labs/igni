#ifndef IGNI_TYPES_H
#define IGNI_TYPES_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== 32-Bit Generational Handles ====================
 * Layout: [ 12-bit generation (1..4095) | 20-bit slot index (0..1048575) ]
 * Raw value 0 is always the canonical NULL / invalid handle.
 */
#define IG_HANDLE_IDX_BITS  20u
#define IG_HANDLE_IDX_MASK  ((1u << IG_HANDLE_IDX_BITS) - 1u)
#define IG_HANDLE_GEN_MASK  0xFFFu
#define IG_HANDLE_MAX_SLOTS (1u << IG_HANDLE_IDX_BITS)

typedef struct { uint32_t raw; } ig_node_t;
typedef struct { uint32_t raw; } ig_scope_t;
typedef struct { uint32_t raw; } ig_sig_t;
typedef struct { uint32_t raw; } ig_effect_t;
typedef struct { uint32_t raw; } ig_win_t;
typedef struct { uint32_t raw; } ig_doc_t;
typedef struct { uint32_t raw; } ig_timer_t;
typedef struct { uint32_t raw; } ig_anim_t;
typedef struct { uint32_t raw; } ig_shader_t;
typedef struct { uint32_t raw; } ig_frame_sub_t;

typedef struct ig_ctx ig_ctx_t;

#define IG_NODE_NULL   ((ig_node_t){ 0u })
#define IG_SCOPE_NULL  ((ig_scope_t){ 0u })
#define IG_SIG_NULL    ((ig_sig_t){ 0u })
#define IG_EFFECT_NULL ((ig_effect_t){ 0u })
#define IG_WIN_NULL    ((ig_win_t){ 0u })
#define IG_DOC_NULL    ((ig_doc_t){ 0u })
#define IG_TIMER_NULL     ((ig_timer_t){ 0u })
#define IG_ANIM_NULL      ((ig_anim_t){ 0u })
#define IG_SHADER_NULL    ((ig_shader_t){ 0u })
#define IG_FRAME_SUB_NULL ((ig_frame_sub_t){ 0u })

static inline uint32_t ig_handle_make(uint32_t idx, uint16_t gen) {
    uint32_t g = (uint32_t)(gen & IG_HANDLE_GEN_MASK);
    if (g == 0u) g = 1u;
    return (g << IG_HANDLE_IDX_BITS) | (idx & IG_HANDLE_IDX_MASK);
}

static inline uint32_t ig_handle_idx(uint32_t raw) {
    return raw & IG_HANDLE_IDX_MASK;
}

static inline uint16_t ig_handle_gen(uint32_t raw) {
    return (uint16_t)((raw >> IG_HANDLE_IDX_BITS) & IG_HANDLE_GEN_MASK);
}

static inline uint16_t ig_gen_next(uint16_t gen) {
    uint16_t n = (uint16_t)((gen + 1u) & IG_HANDLE_GEN_MASK);
    return n == 0u ? 1u : n;
}

static inline bool ig_node_is_null(ig_node_t h)     { return h.raw == 0u; }
static inline bool ig_scope_is_null(ig_scope_t h)   { return h.raw == 0u; }
static inline bool ig_sig_is_null(ig_sig_t h)       { return h.raw == 0u; }
static inline bool ig_effect_is_null(ig_effect_t h) { return h.raw == 0u; }
static inline bool ig_win_is_null(ig_win_t h)       { return h.raw == 0u; }
static inline bool ig_doc_is_null(ig_doc_t h)       { return h.raw == 0u; }
static inline bool ig_timer_is_null(ig_timer_t h)         { return h.raw == 0u; }
static inline bool ig_anim_is_null(ig_anim_t h)           { return h.raw == 0u; }
static inline bool ig_shader_is_null(ig_shader_t h)       { return h.raw == 0u; }
static inline bool ig_frame_sub_is_null(ig_frame_sub_t h) { return h.raw == 0u; }

static inline bool ig_node_eq(ig_node_t a, ig_node_t b)       { return a.raw == b.raw; }
static inline bool ig_scope_eq(ig_scope_t a, ig_scope_t b)    { return a.raw == b.raw; }
static inline bool ig_sig_eq(ig_sig_t a, ig_sig_t b)          { return a.raw == b.raw; }
static inline bool ig_win_eq(ig_win_t a, ig_win_t b)          { return a.raw == b.raw; }
static inline bool ig_doc_eq(ig_doc_t a, ig_doc_t b)          { return a.raw == b.raw; }
static inline bool ig_shader_eq(ig_shader_t a, ig_shader_t b) { return a.raw == b.raw; }

/* ==================== Pluggable Allocator ==================== */

typedef void *(*ig_realloc_fn)(void *ptr, size_t new_size, void *ud);
typedef void  (*ig_free_fn)(void *ptr, void *ud);

typedef struct {
    ig_realloc_fn realloc_fn;
    ig_free_fn    free_fn;
    void          *ud;
} ig_alloc_t;

ig_alloc_t ig_alloc_default(void);
void       *ig_mem_realloc(const ig_alloc_t *a, void *ptr, size_t new_size);
void       *ig_mem_calloc(const ig_alloc_t *a, size_t count, size_t elem_size);
void        ig_mem_free(const ig_alloc_t *a, void *ptr);

/* ==================== Geometry, Color & 2D Affine Math ==================== */

typedef struct { float x, y; }             ig_vec2_t;
typedef struct { float x, y, w, h; }       ig_rect_t;
typedef struct { float r, g, b, a; }       ig_rgba_t;
typedef struct { float tl, tr, br, bl; }   ig_radii_t;

typedef struct {
    float tx, ty;
    float sx, sy;       /* defaults to 1.0f when has_transform is false */
    float rot_rad;      /* rotation around (ox, oy) in radians */
    float ox, oy;       /* normalized origin in [0..1] (0.5, 0.5 = center) */
} ig_affine2d_t;

static inline ig_affine2d_t ig_affine_identity(void) {
    ig_affine2d_t t = { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.5f, 0.5f };
    return t;
}

/* Forward and inverse 2D affine point transforms around box rect */
ig_vec2_t ig_affine_apply_rect(ig_affine2d_t tf, ig_rect_t rect, ig_vec2_t local_pt);
bool       ig_affine_invert_rect(ig_affine2d_t tf, ig_rect_t rect, ig_vec2_t world_pt, ig_vec2_t *out_local);

static inline float ig_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline ig_rgba_t ig_rgba(float r, float g, float b, float a) {
    ig_rgba_t c = { r, g, b, a };
    return c;
}

static inline ig_rgba_t ig_rgba_a(ig_rgba_t c, float a) {
    c.a = ig_clampf(a, 0.0f, 1.0f);
    return c;
}

static inline ig_rgba_t ig_rgba_mix(ig_rgba_t a, ig_rgba_t b, float t) {
    t = ig_clampf(t, 0.0f, 1.0f);
    ig_rgba_t out = {
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t
    };
    return out;
}

static inline ig_rgba_t ig_rgba_mix_premul(ig_rgba_t a, ig_rgba_t b, float t) {
    t = ig_clampf(t, 0.0f, 1.0f);
    float oa = a.a + (b.a - a.a) * t;
    if (oa <= 1e-5f) {
        ig_rgba_t zero = { 0.0f, 0.0f, 0.0f, 0.0f };
        return zero;
    }
    float ar = a.r * a.a, ag = a.g * a.a, ab = a.b * a.a;
    float br = b.r * b.a, bg = b.g * b.a, bb = b.b * b.a;
    float inv = 1.0f / oa;
    ig_rgba_t out = {
        ig_clampf((ar + (br - ar) * t) * inv, 0.0f, 1.0f),
        ig_clampf((ag + (bg - ag) * t) * inv, 0.0f, 1.0f),
        ig_clampf((ab + (bb - ab) * t) * inv, 0.0f, 1.0f),
        ig_clampf(oa, 0.0f, 1.0f)
    };
    return out;
}

static inline bool ig_rgba_eq(ig_rgba_t a, ig_rgba_t b) {
    const float eps = 1e-5f;
    float dr = a.r - b.r; if (dr < 0.0f) dr = -dr;
    float dg = a.g - b.g; if (dg < 0.0f) dg = -dg;
    float db = a.b - b.b; if (db < 0.0f) db = -db;
    float da = a.a - b.a; if (da < 0.0f) da = -da;
    return dr <= eps && dg <= eps && db <= eps && da <= eps;
}

ig_rgba_t ig_rgba_hex(const char *hex, float alpha);

static inline ig_radii_t ig_radii_all(float r) {
    ig_radii_t out = { r, r, r, r };
    return out;
}

static inline ig_radii_t ig_radius_pill(void) {
    return ig_radii_all(9999.0f);
}

static inline bool ig_rect_contains(ig_rect_t r, float px, float py) {
    return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

static inline ig_rect_t ig_rect_intersect(ig_rect_t a, ig_rect_t b) {
    float x0 = a.x > b.x ? a.x : b.x;
    float y0 = a.y > b.y ? a.y : b.y;
    float x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    float y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    ig_rect_t out = { x0, y0, x1 > x0 ? (x1 - x0) : 0.0f, y1 > y0 ? (y1 - y0) : 0.0f };
    return out;
}

/* ==================== First-Class CSS Lengths & Units ==================== */

enum {
    IG_LEN_AUTO = 0,
    IG_LEN_PX,
    IG_LEN_REM,
    IG_LEN_PCT,
    IG_LEN_FR,
    IG_LEN_GROW,
    IG_LEN_FIT,
    IG_LEN_MINMAX_PX,
    IG_LEN_MINMAX_REM
};
typedef uint8_t ig_len_unit_t;

/* Deterministic 4-byte zero-bitfield CSS length:
 * - Low 4 bits: ig_len_unit_t (0 = IG_LEN_AUTO, so { 0 } zero-init is always auto 0.0f)
 * - Upper 28 bits: signed Q10 fixed-point value (1/1024 resolution, [-131071..+131071])
 * Plain int32_t storage guarantees bit-exact ABI parity across gcc, clang, musl, and cc.wasm.
 */
typedef struct {
    int32_t raw;
} ig_len_t;

typedef struct {
    ig_len_t top;
    ig_len_t right;
    ig_len_t bottom;
    ig_len_t left;
} ig_edges_t;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__cplusplus)
_Static_assert(sizeof(ig_len_t) == 4u, "ig_len_t must remain 4 bytes");
_Static_assert(sizeof(ig_edges_t) == 16u, "ig_edges_t must remain 16 bytes");
#endif

#ifndef IG_ALWAYS_INLINE_
#if defined(__GNUC__) || defined(__clang__)
#define IG_ALWAYS_INLINE_ static inline __attribute__((always_inline))
#else
#define IG_ALWAYS_INLINE_ static inline
#endif
#endif

IG_ALWAYS_INLINE_ ig_len_unit_t ig_len_unit(ig_len_t l) {
    return (ig_len_unit_t)((uint32_t)l.raw & 0xFu);
}

IG_ALWAYS_INLINE_ float ig_len_val(ig_len_t l) {
    uint32_t u = (uint32_t)l.raw;
    int32_t  q = (int32_t)((u >> 4) | ((u & 0x80000000u) ? 0xF0000000u : 0u));
    return (float)q * (1.0f / 1024.0f);
}

static inline ig_len_t ig_len_make_rt_(ig_len_unit_t u, float v) {
    float c;
    if (v >= -131071.0f) {
        c = (v <= 131071.0f) ? v : 131071.0f;
    } else {
        c = (v < -131071.0f) ? -131071.0f : 0.0f; /* NaN -> 0 */
    }
    int32_t q = (int32_t)(c >= 0.0f ? (c * 1024.0f + 0.5f) : (c * 1024.0f - 0.5f));
    ig_len_t l = { (int32_t)(((uint32_t)q << 4) | ((uint32_t)u & 0xFu)) };
    return l;
}

/* Pure ISO C11 §6.7.9 brace-initializer constant macros for file-scope / static const tables
 * (zero compound-literal casts, -std=c11 -Wpedantic clean across gcc, clang, musl, and cc.wasm).
 * Pass compile-time numeric constants only; for runtime expressions use static inline ig_px/ig_rem/ig_pad_*. */
#define IG_LEN_Q10_CONST_(v) \
    ((int32_t)(((float)(v) >= -131071.0f) \
        ? (((float)(v) <= 131071.0f) \
            ? ((float)(v) * 1024.0f + ((float)(v) >= 0.0f ? 0.5f : -0.5f)) \
            : 134216704.0f) \
        : (((float)(v) < -131071.0f) ? -134216704.0f : 0.0f)))
#define IG_LEN_RAW_CONST_(u, v) \
    ((int32_t)(((uint32_t)IG_LEN_Q10_CONST_(v) << 4) | ((uint32_t)(u) & 0xFu)))
#define IG_LEN_CONST_(u, v)         { .raw = IG_LEN_RAW_CONST_(u, v) }

#define IG_AUTO_CONST               { .raw = 0 }
#define IG_FIT_CONST                IG_LEN_CONST_(IG_LEN_FIT,  0.0f)
#define IG_PX_CONST(v)              IG_LEN_CONST_(IG_LEN_PX,   v)
#define IG_REM_CONST(v)             IG_LEN_CONST_(IG_LEN_REM,  v)
#define IG_PCT_CONST(v)             IG_LEN_CONST_(IG_LEN_PCT,  v)
#define IG_FR_CONST(v)              IG_LEN_CONST_(IG_LEN_FR,   v)
#define IG_GROW_CONST(w)            IG_LEN_CONST_(IG_LEN_GROW, ((float)(w) > 0.0f ? (float)(w) : 1.0f))

#define IG_PAD_REM_CONST(all) \
    { .top = IG_REM_CONST(all), .right = IG_REM_CONST(all), \
      .bottom = IG_REM_CONST(all), .left = IG_REM_CONST(all) }
#define IG_PAD_XY_REM_CONST(x, y) \
    { .top = IG_REM_CONST(y), .right = IG_REM_CONST(x), \
      .bottom = IG_REM_CONST(y), .left = IG_REM_CONST(x) }
#define IG_PAD_TRBL_REM_CONST(t, r, b, l) \
    { .top = IG_REM_CONST(t), .right = IG_REM_CONST(r), \
      .bottom = IG_REM_CONST(b), .left = IG_REM_CONST(l) }
#define IG_PAD_PX_CONST(all) \
    { .top = IG_PX_CONST(all), .right = IG_PX_CONST(all), \
      .bottom = IG_PX_CONST(all), .left = IG_PX_CONST(all) }

IG_ALWAYS_INLINE_ ig_len_t ig_len_make(ig_len_unit_t u, float v) {
#if defined(__GNUC__) || defined(__clang__)
    if (__builtin_constant_p(u) && __builtin_constant_p(v)) {
        ig_len_t l = IG_LEN_CONST_(u, v);
        return l;
    }
#endif
    return ig_len_make_rt_(u, v);
}

/* Single-evaluation static inline runtime length & edge builders (constant-fold to i32 at -Oz) */
IG_ALWAYS_INLINE_ ig_len_t ig_auto(void) {
    ig_len_t l = { 0 };
    return l;
}

IG_ALWAYS_INLINE_ ig_len_t ig_fit(void) {
    return ig_len_make(IG_LEN_FIT, 0.0f);
}

IG_ALWAYS_INLINE_ ig_len_t ig_px(float v) {
    return ig_len_make(IG_LEN_PX, v);
}

IG_ALWAYS_INLINE_ ig_len_t ig_rem(float v) {
    return ig_len_make(IG_LEN_REM, v);
}

IG_ALWAYS_INLINE_ ig_len_t ig_pct(float v) {
    return ig_len_make(IG_LEN_PCT, v);
}

IG_ALWAYS_INLINE_ ig_len_t ig_fr(float v) {
    return ig_len_make(IG_LEN_FR, v);
}

IG_ALWAYS_INLINE_ ig_len_t ig_grow(float w) {
    return ig_len_make(IG_LEN_GROW, w > 0.0f ? w : 1.0f);
}

IG_ALWAYS_INLINE_ ig_len_t ig_minmax(ig_len_t mn, ig_len_t mx) {
    (void)mx;
    float mv = ig_len_val(mn);
    float v = mv > 0.0f ? mv : 0.0f;
    return ig_len_make(ig_len_unit(mn) == IG_LEN_REM ? IG_LEN_MINMAX_REM : IG_LEN_MINMAX_PX, v);
}

IG_ALWAYS_INLINE_ ig_edges_t ig_pad_rem(float all) {
    ig_len_t v = ig_len_make(IG_LEN_REM, all);
    ig_edges_t e = { v, v, v, v };
    return e;
}

IG_ALWAYS_INLINE_ ig_edges_t ig_pad_xy_rem(float x, float y) {
    ig_len_t vx = ig_len_make(IG_LEN_REM, x);
    ig_len_t vy = ig_len_make(IG_LEN_REM, y);
    ig_edges_t e = { vy, vx, vy, vx };
    return e;
}

IG_ALWAYS_INLINE_ ig_edges_t ig_pad_trbl_rem(float t, float r, float b, float l) {
    ig_edges_t e = {
        ig_len_make(IG_LEN_REM, t),
        ig_len_make(IG_LEN_REM, r),
        ig_len_make(IG_LEN_REM, b),
        ig_len_make(IG_LEN_REM, l)
    };
    return e;
}

IG_ALWAYS_INLINE_ ig_edges_t ig_pad_px(float all) {
    ig_len_t v = ig_len_make(IG_LEN_PX, all);
    ig_edges_t e = { v, v, v, v };
    return e;
}

/* 5-regime responsive viewport breakpoints (strictly in rem) */
enum {
    IG_BP_XS = 0,  /* < 24rem (narrow / compact tile) */
    IG_BP_SM,      /* < 34rem (snug popout / floating) */
    IG_BP_MD,      /* < 48rem (half-screen / tall tile) */
    IG_BP_LG,      /* < 64rem (standard desktop) */
    IG_BP_XL       /* >= 64rem (wide / maximized tile) */
};
typedef uint8_t ig_bp_t;

/* Declarative breakpoint rule encoding (0 = unset/any; 1..5 = 1 + IG_BP_XS..IG_BP_XL).
 * Zero-initialized designated initializers always mean "always visible, never stack". */
typedef uint8_t ig_bp_rule_t;

#define IG_BP_ANY       ((ig_bp_rule_t)0u)
#define IG_FROM_BP(bp)  ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp >= bp */
#define IG_UNTIL_BP(bp) ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp <= bp */
#define IG_BELOW_BP(bp) ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* stack ROW->COL when cur_bp < bp */

/* ==================== Semantic Design-System Enums ==================== */

enum {
    IG_TONE_DEFAULT = 0,
    IG_TONE_ACCENT,
    IG_TONE_SUCCESS,
    IG_TONE_WARNING,
    IG_TONE_DANGER,
    IG_TONE_MUTED
};
typedef uint8_t ig_tone_t;

/* 8-step typographic scale */
enum {
    IG_TYPE_BODY = 0,
    IG_TYPE_DISPLAY,
    IG_TYPE_H1,
    IG_TYPE_H2,
    IG_TYPE_H3,
    IG_TYPE_SMALL,
    IG_TYPE_CODE,
    IG_TYPE_CODE_SM
};
typedef uint8_t ig_type_role_t;

static inline bool ig_type_role_is_mono(ig_type_role_t r) {
    return r == IG_TYPE_CODE || r == IG_TYPE_CODE_SM;
}

enum {
    IG_TOK_NONE = 0,
    IG_TOK_SURFACE_BASE,
    IG_TOK_SURFACE_CARD,
    IG_TOK_SURFACE_ELEVATED,
    IG_TOK_SURFACE_HIGHEST,
    IG_TOK_SURFACE_POPOVER,
    IG_TOK_SURFACE_HOVER,
    IG_TOK_SURFACE_CARD_HOVER,
    IG_TOK_SURFACE_TINTED,
    IG_TOK_SURFACE_SCRIM,
    IG_TOK_SURFACE_CODE,
    IG_TOK_FG_PRIMARY,
    IG_TOK_FG_SECONDARY,
    IG_TOK_FG_TERTIARY,
    IG_TOK_ACCENT,
    IG_TOK_ACCENT_FG,
    IG_TOK_ACCENT_ON,
    IG_TOK_BORDER_SUBTLE,
    IG_TOK_BORDER_STRONG,
    IG_TOK_SUCCESS_FG,
    IG_TOK_WARNING_FG,
    IG_TOK_WARNING_BG,
    IG_TOK_WARNING_ON,
    IG_TOK_DANGER_FG,
    IG_TOK_DANGER_BG,
    IG_TOK_DANGER_ON,
    IG_TOK_FOCUS_RING
};
typedef uint8_t ig_color_tok_t;

enum {
    IG_ELEV_0 = 0,
    IG_ELEV_1,
    IG_ELEV_2,
    IG_ELEV_3
};
typedef uint8_t ig_elev_t;

enum {
    IG_TRANS_NONE = 0,
    IG_TRANS_FADE,
    IG_TRANS_FADE_UP,
    IG_TRANS_FADE_DOWN,
    IG_TRANS_SLIDE_LEFT,
    IG_TRANS_SLIDE_RIGHT,
    IG_TRANS_SCALE_FADE
};
typedef uint8_t ig_transition_kind_t;

/* Runtime GPU capability tier (auto-detected by backend or overridden via CLI/query) */
enum {
    IG_GPU_TIER_SOFTWARE  = 0, /* CPU software renderer (SwiftShader, llvmpipe, Lavapipe, fallback) */
    IG_GPU_TIER_LOW_POWER = 1, /* Low-power / struggling iGPU or sustained slow frame times */
    IG_GPU_TIER_FULL      = 2  /* Hardware GPU meeting frame budget (default) */
};
typedef uint8_t ig_gpu_tier_t;

enum {
    IG_CURSOR_INHERIT = 0,
    IG_CURSOR_DEFAULT,
    IG_CURSOR_POINTER,
    IG_CURSOR_TEXT,
    IG_CURSOR_MOVE,
    IG_CURSOR_EW_RESIZE,
    IG_CURSOR_NS_RESIZE,
    IG_CURSOR_GRAB,
    IG_CURSOR_GRABBING,
    IG_CURSOR_NOT_ALLOWED,
    IG_CURSOR_CROSSHAIR
};
typedef uint8_t ig_cursor_t;

const char *ig_cursor_name(ig_cursor_t cursor);

enum {
    IG_ICON_NONE = 0,
    IG_ICON_PLUS,
    IG_ICON_MINUS,
    IG_ICON_CLOSE,
    IG_ICON_CHECK,
    IG_ICON_CHEVRON_RIGHT,
    IG_ICON_CHEVRON_DOWN,
    IG_ICON_SEARCH,
    IG_ICON_SETTINGS,
    IG_ICON_SUN_MOON,
    IG_ICON_PLAY,
    IG_ICON_PAUSE,
    IG_ICON_FOLDER,
    IG_ICON_FILE,
    IG_ICON_CODE,
    IG_ICON_INFO,
    IG_ICON_WARNING,
    IG_ICON_ERROR,
    IG_ICON_SUN,
    IG_ICON_MOON,
    IG_ICON_TERMINAL,
    IG_ICON_SLIDERS,
    IG_ICON_LAYERS,
    IG_ICON_SPARKLES,
    IG_ICON_COPY,
    IG_ICON_WINDOW,
    IG_ICON_MENU,
    IG_ICON_CHEVRON_UP,
    IG_ICON_CHEVRON_LEFT,
    IG_ICON_ARROW_RIGHT,
    IG_ICON_EXTERNAL_LINK,
    IG_ICON_EYE,
    IG_ICON_ZAP,
    IG_ICON_MESSAGE,
    /* Media & Audio (v0.5.0-M2) */
    IG_ICON_STOP,
    IG_ICON_SKIP_PREV,
    IG_ICON_SKIP_NEXT,
    IG_ICON_SHUFFLE,
    IG_ICON_REPEAT,
    IG_ICON_REPEAT_ONE,
    IG_ICON_VOLUME,
    IG_ICON_VOLUME_LOW,
    IG_ICON_VOLUME_MUTE,
    IG_ICON_RADIO,
    IG_ICON_QUEUE,
    IG_ICON_LYRICS,
    IG_ICON_EQUALIZER,
    IG_ICON_MIC,
    IG_ICON_MIC_OFF,
    /* Actions & Feedback (v0.5.0-M2) */
    IG_ICON_HEART,
    IG_ICON_HEART_FILL,
    IG_ICON_THUMB_UP,
    IG_ICON_STAR,
    IG_ICON_PIN,
    IG_ICON_MORE_HORIZ,
    IG_ICON_MORE_VERT,
    IG_ICON_MAXIMIZE,
    IG_ICON_MINIMIZE,
    /* Desktop, Time & System (v0.5.0-M2) */
    IG_ICON_GLOBE,
    IG_ICON_CALENDAR,
    IG_ICON_CLOCK,
    IG_ICON_CLOUD,
    IG_ICON_WIFI,
    IG_ICON_BLUETOOTH,
    IG_ICON_BATTERY,
    IG_ICON_CPU,
    /* Paired Filled Feedback Icons (v0.5.0) */
    IG_ICON_THUMB_UP_FILL,
    IG_ICON_THUMB_DOWN,
    IG_ICON_THUMB_DOWN_FILL,
    IG_ICON_STAR_FILL,
    IG_ICON_PIN_FILL,
    IG_ICON_USER_BASE = 1000,
    IG_ICON_COUNT = IG_ICON_PIN_FILL + 1
};
typedef uint16_t ig_icon_t;

typedef ig_icon_t ig_icon_id_t;

/* ==================== Growable String Buffer ==================== */

typedef struct {
    char        *data;
    size_t       len;
    size_t       cap;
    ig_alloc_t  alloc;
} ig_str_buf_t;

void        ig_str_buf_init(ig_str_buf_t *b, ig_alloc_t alloc);
void        ig_str_buf_free(ig_str_buf_t *b);
void        ig_str_buf_clear(ig_str_buf_t *b);
bool        ig_str_buf_reserve(ig_str_buf_t *b, size_t need);
bool        ig_str_buf_set(ig_str_buf_t *b, const char *s, size_t len);
bool        ig_str_buf_set_cstr(ig_str_buf_t *b, const char *s);
bool        ig_str_buf_append(ig_str_buf_t *b, const char *s, size_t len);
bool        ig_str_buf_append_cstr(ig_str_buf_t *b, const char *s);
bool        ig_str_fmt(ig_str_buf_t *b, const char *fmt, ...);
bool        ig_str_vfmt(ig_str_buf_t *b, const char *fmt, va_list ap);
const char *ig_str_buf_cstr(const ig_str_buf_t *b);

/* FNV-1a 64-bit stable hash helper */
uint64_t    ig_hash_bytes(const void *data, size_t len);
uint64_t    ig_hash_str(const char *s);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_TYPES_H */
