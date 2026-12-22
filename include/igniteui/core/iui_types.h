#ifndef IGNITE_UI_TYPES_H
#define IGNITE_UI_TYPES_H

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
#define IUI_HANDLE_IDX_BITS  20u
#define IUI_HANDLE_IDX_MASK  ((1u << IUI_HANDLE_IDX_BITS) - 1u)
#define IUI_HANDLE_GEN_MASK  0xFFFu
#define IUI_HANDLE_MAX_SLOTS (1u << IUI_HANDLE_IDX_BITS)

typedef struct { uint32_t raw; } iui_node_t;
typedef struct { uint32_t raw; } iui_scope_t;
typedef struct { uint32_t raw; } iui_sig_t;
typedef struct { uint32_t raw; } iui_effect_t;
typedef struct { uint32_t raw; } iui_win_t;
typedef struct { uint32_t raw; } iui_doc_t;
typedef struct { uint32_t raw; } iui_timer_t;
typedef struct { uint32_t raw; } iui_anim_t;
typedef struct { uint32_t raw; } iui_shader_t;
typedef struct { uint32_t raw; } iui_frame_sub_t;

typedef struct iui_ctx iui_ctx_t;

#define IUI_NODE_NULL   ((iui_node_t){ 0u })
#define IUI_SCOPE_NULL  ((iui_scope_t){ 0u })
#define IUI_SIG_NULL    ((iui_sig_t){ 0u })
#define IUI_EFFECT_NULL ((iui_effect_t){ 0u })
#define IUI_WIN_NULL    ((iui_win_t){ 0u })
#define IUI_DOC_NULL    ((iui_doc_t){ 0u })
#define IUI_TIMER_NULL     ((iui_timer_t){ 0u })
#define IUI_ANIM_NULL      ((iui_anim_t){ 0u })
#define IUI_SHADER_NULL    ((iui_shader_t){ 0u })
#define IUI_FRAME_SUB_NULL ((iui_frame_sub_t){ 0u })

static inline uint32_t iui_handle_make(uint32_t idx, uint16_t gen) {
    uint32_t g = (uint32_t)(gen & IUI_HANDLE_GEN_MASK);
    if (g == 0u) g = 1u;
    return (g << IUI_HANDLE_IDX_BITS) | (idx & IUI_HANDLE_IDX_MASK);
}

static inline uint32_t iui_handle_idx(uint32_t raw) {
    return raw & IUI_HANDLE_IDX_MASK;
}

static inline uint16_t iui_handle_gen(uint32_t raw) {
    return (uint16_t)((raw >> IUI_HANDLE_IDX_BITS) & IUI_HANDLE_GEN_MASK);
}

static inline uint16_t iui_gen_next(uint16_t gen) {
    uint16_t n = (uint16_t)((gen + 1u) & IUI_HANDLE_GEN_MASK);
    return n == 0u ? 1u : n;
}

static inline bool iui_node_is_null(iui_node_t h)     { return h.raw == 0u; }
static inline bool iui_scope_is_null(iui_scope_t h)   { return h.raw == 0u; }
static inline bool iui_sig_is_null(iui_sig_t h)       { return h.raw == 0u; }
static inline bool iui_effect_is_null(iui_effect_t h) { return h.raw == 0u; }
static inline bool iui_win_is_null(iui_win_t h)       { return h.raw == 0u; }
static inline bool iui_doc_is_null(iui_doc_t h)       { return h.raw == 0u; }
static inline bool iui_timer_is_null(iui_timer_t h)         { return h.raw == 0u; }
static inline bool iui_anim_is_null(iui_anim_t h)           { return h.raw == 0u; }
static inline bool iui_shader_is_null(iui_shader_t h)       { return h.raw == 0u; }
static inline bool iui_frame_sub_is_null(iui_frame_sub_t h) { return h.raw == 0u; }

static inline bool iui_node_eq(iui_node_t a, iui_node_t b)       { return a.raw == b.raw; }
static inline bool iui_scope_eq(iui_scope_t a, iui_scope_t b)    { return a.raw == b.raw; }
static inline bool iui_sig_eq(iui_sig_t a, iui_sig_t b)          { return a.raw == b.raw; }
static inline bool iui_win_eq(iui_win_t a, iui_win_t b)          { return a.raw == b.raw; }
static inline bool iui_doc_eq(iui_doc_t a, iui_doc_t b)          { return a.raw == b.raw; }
static inline bool iui_shader_eq(iui_shader_t a, iui_shader_t b) { return a.raw == b.raw; }

/* ==================== Pluggable Allocator ==================== */

typedef void *(*iui_realloc_fn)(void *ptr, size_t new_size, void *ud);
typedef void  (*iui_free_fn)(void *ptr, void *ud);

typedef struct {
    iui_realloc_fn realloc_fn;
    iui_free_fn    free_fn;
    void          *ud;
} iui_alloc_t;

iui_alloc_t iui_alloc_default(void);
void       *iui_mem_realloc(const iui_alloc_t *a, void *ptr, size_t new_size);
void       *iui_mem_calloc(const iui_alloc_t *a, size_t count, size_t elem_size);
void        iui_mem_free(const iui_alloc_t *a, void *ptr);

/* ==================== Geometry, Color & 2D Affine Math ==================== */

typedef struct { float x, y; }             iui_vec2_t;
typedef struct { float x, y, w, h; }       iui_rect_t;
typedef struct { float r, g, b, a; }       iui_rgba_t;
typedef struct { float tl, tr, br, bl; }   iui_radii_t;

typedef struct {
    float tx, ty;
    float sx, sy;       /* defaults to 1.0f when has_transform is false */
    float rot_rad;      /* rotation around (ox, oy) in radians */
    float ox, oy;       /* normalized origin in [0..1] (0.5, 0.5 = center) */
} iui_affine2d_t;

static inline iui_affine2d_t iui_affine_identity(void) {
    iui_affine2d_t t = { 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.5f, 0.5f };
    return t;
}

/* Forward and inverse 2D affine point transforms around box rect */
iui_vec2_t iui_affine_apply_rect(iui_affine2d_t tf, iui_rect_t rect, iui_vec2_t local_pt);
bool       iui_affine_invert_rect(iui_affine2d_t tf, iui_rect_t rect, iui_vec2_t world_pt, iui_vec2_t *out_local);

static inline float iui_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline iui_rgba_t iui_rgba(float r, float g, float b, float a) {
    iui_rgba_t c = { r, g, b, a };
    return c;
}

static inline iui_rgba_t iui_rgba_a(iui_rgba_t c, float a) {
    c.a = iui_clampf(a, 0.0f, 1.0f);
    return c;
}

static inline iui_rgba_t iui_rgba_mix(iui_rgba_t a, iui_rgba_t b, float t) {
    t = iui_clampf(t, 0.0f, 1.0f);
    iui_rgba_t out = {
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t
    };
    return out;
}

static inline bool iui_rgba_eq(iui_rgba_t a, iui_rgba_t b) {
    const float eps = 1e-5f;
    float dr = a.r - b.r; if (dr < 0.0f) dr = -dr;
    float dg = a.g - b.g; if (dg < 0.0f) dg = -dg;
    float db = a.b - b.b; if (db < 0.0f) db = -db;
    float da = a.a - b.a; if (da < 0.0f) da = -da;
    return dr <= eps && dg <= eps && db <= eps && da <= eps;
}

iui_rgba_t iui_rgba_hex(const char *hex, float alpha);

static inline iui_radii_t iui_radii_all(float r) {
    iui_radii_t out = { r, r, r, r };
    return out;
}

static inline bool iui_rect_contains(iui_rect_t r, float px, float py) {
    return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
}

static inline iui_rect_t iui_rect_intersect(iui_rect_t a, iui_rect_t b) {
    float x0 = a.x > b.x ? a.x : b.x;
    float y0 = a.y > b.y ? a.y : b.y;
    float x1 = (a.x + a.w) < (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    float y1 = (a.y + a.h) < (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    iui_rect_t out = { x0, y0, x1 > x0 ? (x1 - x0) : 0.0f, y1 > y0 ? (y1 - y0) : 0.0f };
    return out;
}

/* ==================== First-Class CSS Lengths & Units ==================== */

typedef enum {
    IUI_LEN_AUTO = 0,
    IUI_LEN_PX,
    IUI_LEN_REM,
    IUI_LEN_PCT,
    IUI_LEN_FR,
    IUI_LEN_GROW,
    IUI_LEN_FIT,
    IUI_LEN_MINMAX
} iui_len_unit_t;

typedef struct {
    iui_len_unit_t unit;
    float          val;
    float          max_val;     /* used by IUI_LEN_MINMAX */
    uint8_t        max_unit;    /* iui_len_unit_t for upper bound of MINMAX */
} iui_len_t;

typedef struct {
    iui_len_t top;
    iui_len_t right;
    iui_len_t bottom;
    iui_len_t left;
} iui_edges_t;

static inline iui_len_t iui_auto(void)         { iui_len_t l = { IUI_LEN_AUTO, 0.0f, 0.0f, 0u }; return l; }
static inline iui_len_t iui_px(float v)        { iui_len_t l = { IUI_LEN_PX, v, 0.0f, 0u }; return l; }
static inline iui_len_t iui_rem(float v)       { iui_len_t l = { IUI_LEN_REM, v, 0.0f, 0u }; return l; }
static inline iui_len_t iui_pct(float v)       { iui_len_t l = { IUI_LEN_PCT, v, 0.0f, 0u }; return l; }
static inline iui_len_t iui_fr(float v)        { iui_len_t l = { IUI_LEN_FR, v, 0.0f, 0u }; return l; }
static inline iui_len_t iui_grow(float w)      { iui_len_t l = { IUI_LEN_GROW, w > 0.0f ? w : 1.0f, 0.0f, 0u }; return l; }
static inline iui_len_t iui_fit(void)          { iui_len_t l = { IUI_LEN_FIT, 0.0f, 0.0f, 0u }; return l; }
static inline iui_len_t iui_minmax(iui_len_t mn, iui_len_t mx) {
    iui_len_t l = { IUI_LEN_MINMAX, mn.val, mx.val, (uint8_t)mx.unit };
    if (mn.unit == IUI_LEN_REM) l.val = -mn.val; /* negative encodes rem min vs positive px min; see iui_minmax_rem */
    return l;
}

static inline iui_edges_t iui_pad_rem(float all) {
    iui_len_t v = iui_rem(all);
    iui_edges_t e = { v, v, v, v };
    return e;
}

static inline iui_edges_t iui_pad_xy_rem(float x, float y) {
    iui_len_t vx = iui_rem(x), vy = iui_rem(y);
    iui_edges_t e = { vy, vx, vy, vx };
    return e;
}

static inline iui_edges_t iui_pad_trbl_rem(float t, float r, float b, float l) {
    iui_edges_t e = { iui_rem(t), iui_rem(r), iui_rem(b), iui_rem(l) };
    return e;
}

static inline iui_edges_t iui_pad_px(float all) {
    iui_len_t v = iui_px(all);
    iui_edges_t e = { v, v, v, v };
    return e;
}

/* 5-regime responsive viewport breakpoints (strictly in rem) */
typedef enum {
    IUI_BP_XS = 0,  /* < 24rem (narrow / compact tile) */
    IUI_BP_SM,      /* < 34rem (snug popout / floating) */
    IUI_BP_MD,      /* < 48rem (half-screen / tall tile) */
    IUI_BP_LG,      /* < 64rem (standard desktop) */
    IUI_BP_XL       /* >= 64rem (wide / maximized tile) */
} iui_bp_t;

/* Declarative breakpoint rule encoding (0 = unset/any; 1..5 = 1 + IUI_BP_XS..IUI_BP_XL).
 * Zero-initialized designated initializers always mean "always visible, never stack". */
typedef uint8_t iui_bp_rule_t;

#define IUI_BP_ANY       ((iui_bp_rule_t)0u)
#define IUI_FROM_BP(bp)  ((iui_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp >= bp */
#define IUI_UNTIL_BP(bp) ((iui_bp_rule_t)((uint32_t)(bp) + 1u)) /* visible when cur_bp <= bp */
#define IUI_BELOW_BP(bp) ((iui_bp_rule_t)((uint32_t)(bp) + 1u)) /* stack ROW->COL when cur_bp < bp */

/* ==================== Semantic Design-System Enums ==================== */

typedef enum {
    IUI_TONE_DEFAULT = 0,
    IUI_TONE_ACCENT,
    IUI_TONE_SUCCESS,
    IUI_TONE_WARNING,
    IUI_TONE_DANGER,
    IUI_TONE_MUTED
} iui_tone_t;

/* 8-step typographic scale */
typedef enum {
    IUI_TYPE_BODY = 0,
    IUI_TYPE_DISPLAY,
    IUI_TYPE_H1,
    IUI_TYPE_H2,
    IUI_TYPE_H3,
    IUI_TYPE_SMALL,
    IUI_TYPE_CODE,
    IUI_TYPE_CODE_SM
} iui_type_role_t;

static inline bool iui_type_role_is_mono(iui_type_role_t r) {
    return r == IUI_TYPE_CODE || r == IUI_TYPE_CODE_SM;
}

typedef enum {
    IUI_TOK_NONE = 0,
    IUI_TOK_SURFACE_BASE,
    IUI_TOK_SURFACE_CARD,
    IUI_TOK_SURFACE_ELEVATED,
    IUI_TOK_SURFACE_POPOVER,
    IUI_TOK_SURFACE_HOVER,
    IUI_TOK_SURFACE_TINTED,
    IUI_TOK_SURFACE_SCRIM,
    IUI_TOK_FG_PRIMARY,
    IUI_TOK_FG_SECONDARY,
    IUI_TOK_FG_TERTIARY,
    IUI_TOK_ACCENT,
    IUI_TOK_ACCENT_FG,
    IUI_TOK_ACCENT_ON,
    IUI_TOK_BORDER_SUBTLE,
    IUI_TOK_BORDER_STRONG,
    IUI_TOK_SUCCESS_FG,
    IUI_TOK_WARNING_FG,
    IUI_TOK_WARNING_BG,
    IUI_TOK_WARNING_ON,
    IUI_TOK_DANGER_FG,
    IUI_TOK_DANGER_BG,
    IUI_TOK_DANGER_ON,
    IUI_TOK_FOCUS_RING
} iui_color_tok_t;

typedef enum {
    IUI_ELEV_0 = 0,
    IUI_ELEV_1,
    IUI_ELEV_2,
    IUI_ELEV_3
} iui_elev_t;

/* Runtime GPU capability tier (auto-detected by backend or overridden via CLI/query) */
typedef enum {
    IUI_GPU_TIER_SOFTWARE  = 0, /* CPU software renderer (SwiftShader, llvmpipe, Lavapipe, fallback) */
    IUI_GPU_TIER_LOW_POWER = 1, /* Low-power / struggling iGPU or sustained slow frame times */
    IUI_GPU_TIER_FULL      = 2  /* Hardware GPU meeting frame budget (default) */
} iui_gpu_tier_t;

typedef enum {
    IUI_CURSOR_INHERIT = 0,
    IUI_CURSOR_DEFAULT,
    IUI_CURSOR_POINTER,
    IUI_CURSOR_TEXT,
    IUI_CURSOR_MOVE,
    IUI_CURSOR_EW_RESIZE,
    IUI_CURSOR_NS_RESIZE,
    IUI_CURSOR_GRAB,
    IUI_CURSOR_GRABBING,
    IUI_CURSOR_NOT_ALLOWED,
    IUI_CURSOR_CROSSHAIR
} iui_cursor_t;

const char *iui_cursor_name(iui_cursor_t cursor);

typedef enum {
    IUI_ICON_NONE = 0,
    IUI_ICON_PLUS,
    IUI_ICON_MINUS,
    IUI_ICON_CLOSE,
    IUI_ICON_CHECK,
    IUI_ICON_CHEVRON_RIGHT,
    IUI_ICON_CHEVRON_DOWN,
    IUI_ICON_SEARCH,
    IUI_ICON_SETTINGS,
    IUI_ICON_SUN_MOON,
    IUI_ICON_PLAY,
    IUI_ICON_PAUSE,
    IUI_ICON_FOLDER,
    IUI_ICON_FILE,
    IUI_ICON_CODE,
    IUI_ICON_INFO,
    IUI_ICON_WARNING,
    IUI_ICON_ERROR,
    IUI_ICON_SUN,
    IUI_ICON_MOON,
    IUI_ICON_TERMINAL,
    IUI_ICON_SLIDERS,
    IUI_ICON_LAYERS,
    IUI_ICON_SPARKLES,
    IUI_ICON_COPY,
    IUI_ICON_WINDOW,
    IUI_ICON_MENU,
    IUI_ICON_CHEVRON_UP,
    IUI_ICON_CHEVRON_LEFT,
    IUI_ICON_ARROW_RIGHT,
    IUI_ICON_EXTERNAL_LINK,
    IUI_ICON_EYE,
    IUI_ICON_ZAP,
    IUI_ICON_MESSAGE,
    IUI_ICON_USER_BASE = 1000
} iui_icon_t;

/* ==================== Growable String Buffer ==================== */

typedef struct {
    char        *data;
    size_t       len;
    size_t       cap;
    iui_alloc_t  alloc;
} iui_str_buf_t;

void        iui_str_buf_init(iui_str_buf_t *b, iui_alloc_t alloc);
void        iui_str_buf_free(iui_str_buf_t *b);
void        iui_str_buf_clear(iui_str_buf_t *b);
bool        iui_str_buf_reserve(iui_str_buf_t *b, size_t need);
bool        iui_str_buf_set(iui_str_buf_t *b, const char *s, size_t len);
bool        iui_str_buf_set_cstr(iui_str_buf_t *b, const char *s);
bool        iui_str_buf_append(iui_str_buf_t *b, const char *s, size_t len);
bool        iui_str_buf_append_cstr(iui_str_buf_t *b, const char *s);
bool        iui_str_fmt(iui_str_buf_t *b, const char *fmt, ...);
bool        iui_str_vfmt(iui_str_buf_t *b, const char *fmt, va_list ap);
const char *iui_str_buf_cstr(const iui_str_buf_t *b);

/* FNV-1a 64-bit stable hash helper */
uint64_t    iui_hash_bytes(const void *data, size_t len);
uint64_t    iui_hash_str(const char *s);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_TYPES_H */
