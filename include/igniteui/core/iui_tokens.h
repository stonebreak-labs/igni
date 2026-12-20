#ifndef IGNITE_UI_TOKENS_H
#define IGNITE_UI_TOKENS_H

#include "iui_anim.h"
#include "iui_clay.h"
#include "iui_input.h"
#include "iui_nav.h"
#include "iui_state.h"
#include "iui_theme.h"
#include "iui_types.h"

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Semantic WCAG 2.2 AA+ Tokens, Shared Tones,
 * Instance-Owned Transient UI State (Zero Globals / Zero Heap Churn), and
 * One-Call Frame Lifecycle.
 */

/* Unified semantic tone shared across buttons, badges, cards, progress, sparklines, rows */
typedef enum {
    IUI_TONE_DEFAULT = 0,
    IUI_TONE_ACCENT,
    IUI_TONE_SUCCESS,
    IUI_TONE_WARNING,
    IUI_TONE_DANGER,
    IUI_TONE_MUTED,
} iui_tone_t;

typedef struct {
    /* Semantic Color Tokens (WCAG 2.2 AA+ enforced) */
    iui_rgba_t fg_primary;
    iui_rgba_t fg_secondary;
    iui_rgba_t fg_tertiary;

    iui_rgba_t surface_base;
    iui_rgba_t surface_card;
    iui_rgba_t surface_elevated;
    iui_rgba_t surface_popover;
    iui_rgba_t surface_hover;
    iui_rgba_t surface_tinted;
    iui_rgba_t surface_scrim;

    iui_rgba_t border_subtle;
    iui_rgba_t border_strong;

    iui_rgba_t accent;
    iui_rgba_t accent_fg;   /* >= 5.2:1 vs card glass */
    iui_rgba_t accent_on;   /* Optimal dark vs light ink on solid accent */

    iui_rgba_t success_fg;
    iui_rgba_t warning_fg;
    iui_rgba_t danger_fg;

    iui_rgba_t focus_ring;
    iui_rgba_t focus_halo;

    /* True CSS rem Relative Unit System (1rem = base_font_px across full 10-28px / 200% WCAG 1.4.4) */
    float      rem;         /* Live root font size in logical px (10..28) */
    float      fs;          /* rem / 12.0f (uncapped) */
    float      ctl_scale;   /* rem / 14.0f (smooth control ratio) */

    /* Semantic Spacing & Radius Scale (derived from rem) */
    float      space_2xs;   /* 0.25 rem */
    float      space_xs;    /* 0.375 rem */
    float      space_sm;    /* 0.50 rem */
    float      space_md;    /* 0.75 rem */
    float      space_lg;    /* 1.00 rem */
    float      space_xl;    /* 1.50 rem */
    float      rad_sm;      /* clamped 0.375 rem (4..8 px) */
    float      rad_md;      /* clamped 0.55 rem  (6..12 px) */
    float      rad_lg;      /* clamped 0.75 rem  (9..16 px) */
    float      gutter_sb;   /* dedicated right scrollbar gutter (12..18 px) */

    /* Font-Scaled Control & Layout Tokens (WCAG 2.5.8 >= 24px floor) */
    float      btn_sm;      /* max(24, 1.85 rem) */
    float      btn_md;      /* max(32, 2.35 rem) */
    float      btn_lg;      /* max(42, 2.95 rem) */
    float      pill_h;      /* max(26, 2.00 rem) */
    float      input_h;     /* max(32, 2.40 rem) */
    float      row_sm;      /* max(28, 2.15 rem) */
    float      row_md;      /* max(36, 2.75 rem) */
    float      max_col_w;   /* 42 rem readable column cap */
    float      icon_only_w; /* 24 rem compact collapse width */
} iui_tokens_t;

/* Container-Query Breakpoint Classes (derived strictly in rem, never raw pixels) */
typedef enum {
    IUI_BP_XS = 0, /* < 24 rem */
    IUI_BP_SM,     /* 24 .. < 34 rem */
    IUI_BP_MD,     /* 34 .. < 48 rem */
    IUI_BP_LG,     /* 48 .. < 64 rem */
    IUI_BP_XL,     /* >= 64 rem */
} iui_bp_t;

static inline float iui_rem(const iui_tokens_t *tok, float n) {
    float r = (tok && tok->rem >= 8.0f) ? tok->rem : 14.0f;
    return roundf(r * n);
}

static inline float iui_em(uint16_t font_px, float n) {
    return roundf((float)(font_px > 0 ? font_px : 14u) * n);
}

static inline float iui_clamp_rem(const iui_tokens_t *tok, float min_px, float n, float max_px) {
    float v = iui_rem(tok, n);
    if (v < min_px) v = min_px;
    if (v > max_px) v = max_px;
    return v;
}

static inline float iui_pct(float avail, float frac) {
    return floorf(avail * frac);
}

static inline iui_bp_t iui_breakpoint(const iui_tokens_t *tok, float avail_w) {
    float r = (tok && tok->rem >= 8.0f) ? tok->rem : 14.0f;
    float w_rem = avail_w / r;
    if (w_rem < 24.0f) return IUI_BP_XS;
    if (w_rem < 34.0f) return IUI_BP_SM;
    if (w_rem < 48.0f) return IUI_BP_MD;
    if (w_rem < 64.0f) return IUI_BP_LG;
    return IUI_BP_XL;
}

/* Responsive grid column/card-width solver in rem (zero hardcoded pixel card widths) */
void iui_grid_layout(const iui_tokens_t *tok, float avail_w, float min_card_rem,
                     float gap, uint32_t min_cols, uint32_t max_cols,
                     uint32_t *out_cols, float *out_card_w);

/* Compute WCAG-verified Design System tokens from theme + optional accent override */
void iui_tokens_build(iui_tokens_t *tok, const iui_theme_t *th,
                      const iui_rgba_t *accent_override_or_null);

/* Helper to build tinted surface from any semantic accent (e.g. success/warning/danger) */
iui_rgba_t iui_surface_tinted(const iui_theme_t *th, iui_rgba_t tint);

/* Semantic tone color resolvers (guaranteed WCAG 2.2 AA+ contrast, zero raw RGB math at call sites) */
iui_rgba_t iui_tone_fg(const iui_tokens_t *tok, iui_tone_t tone);
iui_rgba_t iui_tone_solid(const iui_theme_t *th, const iui_tokens_t *tok, iui_tone_t tone);
iui_rgba_t iui_tone_bg(const iui_theme_t *th, const iui_tokens_t *tok, iui_tone_t tone);
iui_rgba_t iui_tone_border(const iui_tokens_t *tok, iui_tone_t tone);

/* ==================== Instance-Owned Transient UI State (DOD, Zero Globals) ==================== */

#define IUI_UI_ANIM_SLOTS 64u

typedef struct {
    uint32_t id;
    float    value;
    uint32_t last_frame;
} iui_ui_anim_slot_t;

typedef struct {
    uint32_t           frame_seq;
    float              dt;
    bool               any_animating;

    /* Active pointer drag ownership (only one slider/control can drag at once) */
    uint32_t           active_drag_id;

    /* Single-open popup/dropdown ownership (opening one closes any prior popup) */
    uint32_t           open_popup_id;
    int                popup_highlight;
    bool               popup_just_opened;
    float              popup_anchor_x, popup_anchor_y, popup_anchor_w, popup_anchor_h;

    /* Balanced modal/drawer scope depth tracking (checked by iui_audit_frame) */
    int                scope_depth;
    bool               scope_unbalanced;

    /* Fixed-capacity LRU micro-animation table (hover/toggle/accordion/progress damping) */
    iui_ui_anim_slot_t anims[IUI_UI_ANIM_SLOTS];

    /* Retained component hooks, 144Hz spring physics, DnD, context menu & inspector */
    iui_store_t        store;
    iui_dnd_t          dnd;
    iui_menu_state_t   menu;
    iui_inspector_t    inspector;
    bool               calm_motion;
} iui_ui_state_t;

void  iui_ui_state_init(iui_ui_state_t *st);
float iui_ui_state_anim(iui_ui_state_t *st, uint32_t id, float target, float speed);
float iui_ui_state_spring(iui_ui_state_t *st, uint32_t id, float target,
                          float stiffness, float damping);
void  iui_ui_state_close_popup(iui_ui_state_t *st);

typedef struct {
    bool  visible;
    char  title[256];
    char  sub[256];
    bool  from_keyboard;
    float anchor_x, anchor_y, anchor_w, anchor_h;
} iui_tooltip_state_t;

typedef struct {
    bool   visible;
    char   message[192];
    double shown_until_ms;
} iui_toast_state_t;

typedef struct {
    const iui_theme_t         *theme;
    const iui_tokens_t        *tok;
    iui_input_state_t         *in;
    iui_focus_t               *focus;
    const iui_text_measurer_t *measurer;
    iui_str_arena_t           *arena;
    iui_tooltip_state_t       *tip;
    iui_draw_pool_t           *draw;      /* Built-in portable draw pool for artwork/sliders/sparklines */
    iui_ui_state_t            *ui;        /* Optional instance-owned transient UI state (drag/popup/anim) */
    uint32_t                   scroll_id; /* Active scroll container ID (0 if sticky/non-scrolling) */
    uint8_t                    scope;     /* Active focus scope (IUI_FOCUS_SCOPE_MAIN etc.) */
} iui_ctx_t;

/* One-call per-frame lifecycle (resets arena/draw/focus/tip/ui in guaranteed safe order) */
void iui_frame_begin(iui_ctx_t *ctx, float dt);
bool iui_frame_end(iui_ctx_t *ctx);

/* Ergonomic React/GPUI-style retained component hooks on ctx->ui->store */
bool    *iui_use_bool(iui_ctx_t *ctx, uint32_t id, bool initial);
int32_t *iui_use_int(iui_ctx_t *ctx, uint32_t id, int32_t initial);
float   *iui_use_float(iui_ctx_t *ctx, uint32_t id, float initial);
float    iui_use_spring(iui_ctx_t *ctx, uint32_t id, float target,
                        float stiffness, float damping);

void iui_tooltip_reset(iui_tooltip_state_t *tip);
void iui_tip_set(iui_ctx_t *ctx, const char *title, const char *sub);
void iui_tip_set_focused(iui_ctx_t *ctx, uint32_t elem_id, const char *title, const char *sub);

void iui_toast_show(iui_toast_state_t *toast, const char *msg, double now_ms, double duration_ms);
bool iui_toast_is_visible(const iui_toast_state_t *toast, double now_ms);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_TOKENS_H */
