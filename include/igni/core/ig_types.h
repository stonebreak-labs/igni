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

typedef enum {
    IG_LEN_AUTO = 0,
    IG_LEN_PX,
    IG_LEN_REM,
    IG_LEN_PCT,
    IG_LEN_FR,
    IG_LEN_GROW,
    IG_LEN_FIT,
    IG_LEN_MINMAX_PX,
    IG_LEN_MINMAX_REM
} ig_len_unit_t;

typedef struct {
    ig_len_unit_t unit;
    float          val;
} ig_len_t;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__cplusplus)
_Static_assert(sizeof(ig_len_t) == 8u, "ig_len_t must remain 8 bytes");
#endif

typedef struct {
    ig_len_t top;
    ig_len_t right;
    ig_len_t bottom;
    ig_len_t left;
} ig_edges_t;

/* Pure ISO C11 compile-time constant length & padding builders */
#define IG_LEN_INIT_(u, v)          { .unit = (u), .val = (float)(v) }
#define ig_auto()                   ((ig_len_t)IG_LEN_INIT_(IG_LEN_AUTO, 0.0f))
#define ig_px(v)                    ((ig_len_t)IG_LEN_INIT_(IG_LEN_PX,   v))
#define ig_rem(v)                   ((ig_len_t)IG_LEN_INIT_(IG_LEN_REM,  v))
#define ig_pct(v)                   ((ig_len_t)IG_LEN_INIT_(IG_LEN_PCT,  v))
#define ig_fr(v)                    ((ig_len_t)IG_LEN_INIT_(IG_LEN_FR,   v))
#define IG_GROW_CONST(w)            ((ig_len_t)IG_LEN_INIT_(IG_LEN_GROW, ((float)(w) > 0.0f ? (float)(w) : 1.0f)))
#define ig_fit()                    ((ig_len_t)IG_LEN_INIT_(IG_LEN_FIT,  0.0f))

static inline ig_len_t ig_grow(float w) {
    ig_len_t l = { IG_LEN_GROW, w > 0.0f ? w : 1.0f };
    return l;
}

static inline ig_len_t ig_minmax(ig_len_t mn, ig_len_t mx) {
    (void)mx;
    float v = mn.val > 0.0f ? mn.val : 0.0f;
    ig_len_t l = { mn.unit == IG_LEN_REM ? IG_LEN_MINMAX_REM : IG_LEN_MINMAX_PX, v };
    return l;
}

#define ig_pad_rem(all) \
    ((ig_edges_t){ .top = IG_LEN_INIT_(IG_LEN_REM, all), .right = IG_LEN_INIT_(IG_LEN_REM, all), \
                   .bottom = IG_LEN_INIT_(IG_LEN_REM, all), .left = IG_LEN_INIT_(IG_LEN_REM, all) })
#define ig_pad_xy_rem(x, y) \
    ((ig_edges_t){ .top = IG_LEN_INIT_(IG_LEN_REM, y), .right = IG_LEN_INIT_(IG_LEN_REM, x), \
                   .bottom = IG_LEN_INIT_(IG_LEN_REM, y), .left = IG_LEN_INIT_(IG_LEN_REM, x) })
#define ig_pad_trbl_rem(t, r, b, l) \
    ((ig_edges_t){ .top = IG_LEN_INIT_(IG_LEN_REM, t), .right = IG_LEN_INIT_(IG_LEN_REM, r), \
                   .bottom = IG_LEN_INIT_(IG_LEN_REM, b), .left = IG_LEN_INIT_(IG_LEN_REM, l) })
#define ig_pad_px(all) \
    ((ig_edges_t){ .top = IG_LEN_INIT_(IG_LEN_PX, all), .right = IG_LEN_INIT_(IG_LEN_PX, all), \
                   .bottom = IG_LEN_INIT_(IG_LEN_PX, all), .left = IG_LEN_INIT_(IG_LEN_PX, all) })

/* 5-regime responsive viewport breakpoints (strictly in rem) */
typedef enum {
    IG_BP_XS = 0,  /* < 24rem (narrow / compact tile) */
    IG_BP_SM,      /* < 34rem (snug popout / floating) */
    IG_BP_MD,      /* < 48rem (half-screen / tall tile) */
    IG_BP_LG,      /* < 64rem (standard desktop) */
    IG_BP_XL       /* >= 64rem (wide / maximized tile) */
} ig_bp_t;

/* Declarative breakpoint rule encoding (0 = unset/any; 1..5 = 1 + IG_BP_XS..IG_BP_XL).
 * Zero-initialized designated initializers always mean "always visible, never stack". */
typedef uint8_t ig_bp_rule_t;

#define IG_BP_ANY       ((ig_bp_rule_t)0u)
#define IG_FROM_BP(bp)  ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp >= bp */
#define IG_UNTIL_BP(bp) ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp <= bp */
#define IG_BELOW_BP(bp) ((ig_bp_rule_t)((uint32_t)(bp) + 1u)) /* stack ROW->COL when cur_bp < bp */

/* ==================== Semantic Design-System Enums ==================== */

typedef enum {
    IG_TONE_DEFAULT = 0,
    IG_TONE_ACCENT,
    IG_TONE_SUCCESS,
    IG_TONE_WARNING,
    IG_TONE_DANGER,
    IG_TONE_MUTED
} ig_tone_t;

/* 8-step typographic scale */
typedef enum {
    IG_TYPE_BODY = 0,
    IG_TYPE_DISPLAY,
    IG_TYPE_H1,
    IG_TYPE_H2,
    IG_TYPE_H3,
    IG_TYPE_SMALL,
    IG_TYPE_CODE,
    IG_TYPE_CODE_SM
} ig_type_role_t;

static inline bool ig_type_role_is_mono(ig_type_role_t r) {
    return r == IG_TYPE_CODE || r == IG_TYPE_CODE_SM;
}

typedef enum {
    IG_TOK_NONE = 0,
    IG_TOK_SURFACE_BASE,
    IG_TOK_SURFACE_CARD,
    IG_TOK_SURFACE_ELEVATED,
    IG_TOK_SURFACE_HIGHEST,
    IG_TOK_SURFACE_POPOVER,
    IG_TOK_SURFACE_HOVER,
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
} ig_color_tok_t;

typedef enum {
    IG_ELEV_0 = 0,
    IG_ELEV_1,
    IG_ELEV_2,
    IG_ELEV_3
} ig_elev_t;

/* Runtime GPU capability tier (auto-detected by backend or overridden via CLI/query) */
typedef enum {
    IG_GPU_TIER_SOFTWARE  = 0, /* CPU software renderer (SwiftShader, llvmpipe, Lavapipe, fallback) */
    IG_GPU_TIER_LOW_POWER = 1, /* Low-power / struggling iGPU or sustained slow frame times */
    IG_GPU_TIER_FULL      = 2  /* Hardware GPU meeting frame budget (default) */
} ig_gpu_tier_t;

typedef enum {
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
} ig_cursor_t;

const char *ig_cursor_name(ig_cursor_t cursor);

typedef enum {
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
    IG_ICON_USER_BASE = 1000,
    IG_ICON_COUNT = IG_ICON_CPU + 1
} ig_icon_t;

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
