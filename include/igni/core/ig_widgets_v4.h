#ifndef IGNI_WIDGETS_V4_H
#define IGNI_WIDGETS_V4_H

#include "ig_types.h"
#include "ig_scene.h"
#include "ig_signal.h"
#include "ig_event.h"
#include "ig_image.h"
#include "ig_temporal.h"
#include "ig_builder.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Igni v0.4.0 Retained Widget Suite ====================
 * Pure ISO C11 (zero OS/POSIX/GPU/font/image-decoder headers), Stonebreak Core
 * stepped tonal surfaces, CSS rem responsive sizing, WCAG 2.2 AA+ accessibility,
 * Universal Portal-Root Containment, and 0 B dead-code-strip cost when unused.
 */

/* -------------------- 1. FormField (Accessible Input Wrapper) -------------------- */

typedef struct {
    const char *label;        /* visible bound label text (also bound to child form controls) */
    const char *helper;       /* optional helper text shown when no validation error active */
    const char *error;        /* optional static inline validation error message */
    ig_sig_t    error_sig;    /* optional reactive str signal for live inline validation error */
    ig_sig_t    required_sig; /* optional reactive bool signal for required state */
    bool        required;     /* renders required asterisk '*' & sets IG_A11Y_STATE_REQUIRED */
    ig_len_t    w;            /* default 100% */
    const char *a11y_label;   /* optional override (defaults to label) */
} ig_form_field_t;

/* Mounts FormField wrapper and pushes child slot onto builder stack; call ig_build_form_field_end()
 * after mounting children (automated by the IG_FORM_FIELD(...) { ... } macro). */
ig_node_t ig_build_form_field_begin(ig_ctx_t *ctx, const ig_form_field_t *spec);
void      ig_build_form_field_end(ig_ctx_t *ctx, ig_node_t slot);
ig_node_t ig_build_form_field(ig_ctx_t *ctx, const ig_form_field_t *spec);

/* -------------------- 2. Combobox (Searchable Single & Multi-Select) -------------------- */

typedef struct {
    const char        *label;          /* optional visible label above control */
    const char        *placeholder;    /* placeholder when empty (default "Search...") */
    const char        *empty_text;     /* shown when live filter matches 0 items */
    const char        *a11y_label;     /* accessible name (defaults to label) */
    const char *const *options;        /* option labels */
    uint32_t           count;          /* number of options */
    ig_sig_t           selected;       /* single-select: i32 reactive signal (-1 = none) */
    bool               multi;          /* true = multi-select with removable chips */
    uint64_t           initial_mask;   /* multi-select initial selection bitmask (items 0..63) */
    bool              *selected_flags; /* optional caller-owned bool[count] synced live in multi mode */
    ig_sig_t           version_sig;    /* optional i32 signal bumped on multi-select changes */
    ig_len_t           w;              /* default 100% */
    void             (*on_change)(ig_ctx_t *ctx, int32_t index, void *ud);
    void             (*on_multi_change)(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud);
    void              *ud;
} ig_combobox_t;

ig_node_t ig_build_combobox(ig_ctx_t *ctx, const ig_combobox_t *spec);

/* -------------------- 3. NumberInput (Units, Steppers & Drag-to-Scrub) -------------------- */

typedef struct {
    const char *label;         /* optional visible label (horizontal drag-to-scrub handle!) */
    const char *unit;          /* optional suffix badge e.g. "px", "rem", "ms", "%" (also scrub handle!) */
    const char *a11y_label;    /* accessible name (defaults to label) */
    ig_sig_t    value;         /* f32 reactive signal (used when value_i32 is IG_SIG_NULL) */
    ig_sig_t    value_i32;     /* optional i32 reactive signal for integer binding */
    float       min_val;       /* lower bound (enforced when max_val > min_val) */
    float       max_val;       /* upper bound (enforced when max_val > min_val) */
    float       step;          /* increment step (default 1.0f; Shift = 10x step) */
    int32_t     precision;     /* decimal places (0..6); 0 auto-detects unless has_precision == true */
    bool        has_precision; /* set true to force precision == 0 on f32 signals */
    bool        disabled;
    ig_len_t    w;             /* default 100% */
    void      (*on_change)(ig_ctx_t *ctx, float value, void *ud);
    void       *ud;
} ig_number_input_t;

ig_node_t ig_build_number_input(ig_ctx_t *ctx, const ig_number_input_t *spec);

/* -------------------- 4. DatePicker (Temporal Calendar Popover) -------------------- */

typedef struct {
    const char      *label;             /* optional visible label */
    const char      *a11y_label;        /* accessible name (defaults to label) */
    const char      *placeholder;       /* default "YYYY-MM-DD" */
    ig_sig_t         date_sig;          /* optional i32 signal storing packed YYYYMMDD (ig_date_pack) */
    ig_sig_t         end_date_sig;      /* optional i32 signal for range_mode end date (YYYYMMDD) */
    ig_sig_t         iso_sig;           /* optional str signal storing ISO "YYYY-MM-DD" / range / datetime */
    ig_plain_date_t  initial;           /* initial date when signals unset (default ig_temporal_today) */
    ig_plain_date_t  initial_end;       /* initial range end date when range_mode == true */
    ig_plain_date_t  today;             /* optional today override (invalid/zero -> ig_temporal_today(ctx)) */
    ig_plain_date_t  min_date;          /* optional inclusive minimum selectable date */
    ig_plain_date_t  max_date;          /* optional inclusive maximum selectable date */
    uint8_t          first_day_of_week; /* 0 = Sunday (default), 1 = Monday */
    bool             range_mode;        /* true = select inclusive ig_date_range_t (start..end) */
    bool             show_time;         /* true = show HH:MM time selector bound to initial_time */
    ig_plain_time_t  initial_time;      /* initial time when show_time == true */
    ig_len_t         w;                 /* default 100% */
    void           (*on_change)(ig_ctx_t *ctx, ig_plain_date_t date, void *ud);
    void           (*on_range_change)(ig_ctx_t *ctx, ig_date_range_t range, void *ud);
    void           (*on_datetime_change)(ig_ctx_t *ctx, ig_plain_datetime_t dt, void *ud);
    void            *ud;
} ig_date_picker_t;

ig_node_t ig_build_date_picker(ig_ctx_t *ctx, const ig_date_picker_t *spec);

/* -------------------- 5. MenuBar (Desktop / IDE Horizontal Menu Bar) -------------------- */

typedef struct {
    const char *label;
    const char *shortcut;    /* optional right-aligned shortcut hint (e.g. "Ctrl+S") */
    ig_icon_t   icon;
    bool        separator;   /* horizontal divider */
    bool        disabled;
    bool        checkable;   /* toggleable checkmark item */
    bool        checked;     /* initial checked state when checked_sig is NULL */
    ig_sig_t    checked_sig; /* optional reactive bool signal for checkable item */
    void      (*on_select)(ig_ctx_t *ctx, void *ud);
    void      (*on_toggle)(ig_ctx_t *ctx, bool checked, void *ud);
    void       *ud;
} ig_menubar_item_t;

typedef struct {
    const char              *label;      /* e.g. "File", "Edit", "View" */
    const ig_menubar_item_t *items;
    uint32_t                 item_count;
} ig_menubar_menu_t;

typedef struct {
    const ig_menubar_menu_t *menus;
    uint32_t                 menu_count;
    const char              *a11y_label; /* default "Application menu bar" */
    ig_len_t                 w;          /* default 100% */
} ig_menubar_t;

ig_node_t ig_build_menu_bar(ig_ctx_t *ctx, const ig_menubar_t *spec);

/* -------------------- 6. ColorPicker (HSV Plane, Sliders, Hex & Swatches) -------------------- */

/* Pure-C11 HSV / RGB / Hex color conversion utilities */
void      ig_color_rgb_to_hsv(ig_rgba_t rgb, float *out_h, float *out_s, float *out_v);
ig_rgba_t ig_color_hsv_to_rgb(float h, float s, float v, float a);
void      ig_color_format_hex(ig_rgba_t c, bool include_alpha, char *out, size_t cap);
bool      ig_color_parse_hex(const char *hex, ig_rgba_t *out);

typedef struct {
    const char      *label;        /* optional heading label */
    const char      *a11y_label;   /* accessible name (default "Color picker") */
    ig_sig_t         color;        /* ig_rgba_t reactive signal (bidirectional) */
    bool             show_alpha;   /* show optional Alpha slider & #RRGGBBAA hex editing */
    const ig_rgba_t *swatches;     /* optional custom swatches (NULL = curated 8-swatch palette) */
    uint32_t         swatch_count; /* 0 = default 8 swatches */
    ig_len_t         w;            /* default 100% */
    void           (*on_change)(ig_ctx_t *ctx, ig_rgba_t color, void *ud);
    void            *ud;
} ig_color_picker_t;

ig_node_t ig_build_color_picker(ig_ctx_t *ctx, const ig_color_picker_t *spec);

/* -------------------- 7. Avatar (GPU Image + WCAG Initials/Icon + Status Dot) -------------------- */

enum {
    IG_AVATAR_SM = 0, /* 2.0rem */
    IG_AVATAR_MD = 1, /* 2.75rem (default) */
    IG_AVATAR_LG = 2  /* 3.75rem */
};
typedef uint8_t ig_avatar_size_t;

enum {
    IG_AVATAR_STATUS_NONE = 0,
    IG_AVATAR_STATUS_ONLINE,
    IG_AVATAR_STATUS_BUSY,
    IG_AVATAR_STATUS_AWAY,
    IG_AVATAR_STATUS_OFFLINE
};
typedef uint8_t ig_avatar_status_t;

typedef struct {
    const char        *name;          /* full name -> auto-extracts 1-2 uppercase initials */
    const char        *initials;      /* optional explicit initials override */
    const char        *alt;           /* accessible alt text (takes precedence over a11y_label/name) */
    const char        *a11y_label;    /* defaults to alt, name, or "Avatar" */
    ig_image_t         image;         /* optional GPU image handle (IG_IMAGE_NULL -> fallback) */
    ig_sig_t           image_sig;     /* optional reactive i32 signal holding an ig_image_t handle */
    float              size_rem;      /* optional custom diameter in rem */
    ig_sig_t           status_sig;    /* optional reactive i32 signal (ig_avatar_status_t) */
    ig_icon_t          fallback_icon; /* optional vector icon fallback when no image & no name */
    ig_avatar_size_t   size;          /* SM / MD / LG (default MD unless size_rem > 0) */
    ig_tone_t          tone;          /* fallback badge tone (default IG_TONE_ACCENT) */
    ig_avatar_status_t status;        /* optional online/busy/away/offline status dot */
    bool               rounded_rect;  /* false = circle (default), true = rounded square */
    bool               decorative;    /* true = purely decorative (aria-hidden, exempt from WCAG 1.1.1) */
} ig_avatar_t;

ig_node_t ig_build_avatar(ig_ctx_t *ctx, const ig_avatar_t *spec);

/* -------------------- 8. Chart (Multi-Series 4x MSAA Vector Chart) -------------------- */

enum {
    IG_CHART_LINE = 0,
    IG_CHART_AREA,
    IG_CHART_BAR
};
typedef uint8_t ig_chart_mode_t;

typedef struct {
    const char  *label;     /* legend & tooltip series name */
    const float *values;    /* array of `count` samples */
    uint32_t     count;     /* sample count */
    ig_tone_t    tone;      /* optional semantic tone (IG_TONE_DEFAULT -> distinct auto palette) */
    ig_rgba_t    color;     /* optional explicit color (used when has_color || color.a > 0.01f) */
    bool         has_color;
} ig_chart_series_t;

typedef struct {
    const char               *title;         /* optional chart title */
    const ig_chart_series_t  *series;        /* array of 1..8 series */
    const char *const        *x_labels;      /* optional X-axis labels */
    const char               *y_unit;        /* optional unit suffix for Y ticks & tooltip */
    const char               *a11y_label;    /* defaults to title or "Chart" */
    uint32_t                  series_count;
    uint32_t                  x_label_count;
    ig_sig_t                  version_sig;   /* optional i32 signal bumped on in-place sample updates */
    float                     y_min;
    float                     y_max;
    uint32_t                  y_ticks;       /* desired Y ticks (default 4, clamped 2..6) */
    ig_len_t                  w;             /* default 100% */
    ig_len_t                  h;             /* default 14rem */
    ig_chart_mode_t           mode;          /* LINE / AREA / BAR */
    bool                      fixed_range;   /* scale Y-axis to [y_min, y_max] */
    bool                      hide_legend;
    bool                      hide_grid;
} ig_chart_t;

ig_node_t ig_build_chart(ig_ctx_t *ctx, const ig_chart_t *spec);

/* ==================== Declarative Pure-C11 Macros ==================== */

#define IG_FORM_FIELD(...) \
    for (ig_node_t IG_PP_CAT(_ig_ff_, __LINE__) = ig_build_form_field_begin(_ig_ctx, (__VA_ARGS__)); \
         !ig_node_is_null(IG_PP_CAT(_ig_ff_, __LINE__)); \
         ig_build_form_field_end(_ig_ctx, IG_PP_CAT(_ig_ff_, __LINE__)), \
         IG_PP_CAT(_ig_ff_, __LINE__) = IG_NODE_NULL)

#define IG_COMBOBOX(...)     ig_build_combobox(_ig_ctx, (__VA_ARGS__))
#define IG_NUMBER_INPUT(...) ig_build_number_input(_ig_ctx, (__VA_ARGS__))
#define IG_DATE_PICKER(...)  ig_build_date_picker(_ig_ctx, (__VA_ARGS__))
#define IG_MENU_BAR(...)     ig_build_menu_bar(_ig_ctx, (__VA_ARGS__))
#define IG_COLOR_PICKER(...) ig_build_color_picker(_ig_ctx, (__VA_ARGS__))
#define IG_AVATAR(...)       ig_build_avatar(_ig_ctx, (__VA_ARGS__))
#define IG_CHART(...)        ig_build_chart(_ig_ctx, (__VA_ARGS__))

#ifdef __cplusplus
}
#endif

#endif /* IGNI_WIDGETS_V4_H */
