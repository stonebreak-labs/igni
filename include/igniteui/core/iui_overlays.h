#ifndef IGNITE_UI_OVERLAYS_H
#define IGNITE_UI_OVERLAYS_H

#include "iui_containers.h"
#include "iui_tokens.h"
#include "iui_widgets.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI Design System — Layer 1 Focus-Trapped Overlays (Modal & Slide-Over Drawer)
 *
 * Automatically enforces Clay's safe floating-vs-clip separation (outer fixed-height
 * .floating frame, inner .clip scroll child with inline Clay_GetScrollOffset()),
 * dimmed backdrop scrim, Esc/scrim-click dismissal, accessible close button, and
 * IUI_FOCUS_SCOPE_MODAL focus trap + balanced scope auditing.
 */

typedef struct {
    const char *title;
    const char *subtitle;
    float       win_w;
    float       win_h;
    float       max_w_rem;     /* 0 = default (30 rem) */
    float       max_h_frac;    /* 0 = default (0.82 of win_h) */
    bool        no_scrim_close;/* Disable click-outside dismissal */
} iui_modal_opts_t;

typedef enum {
    IUI_DRAWER_RIGHT = 0,
    IUI_DRAWER_LEFT,
    IUI_DRAWER_BOTTOM,
} iui_drawer_side_t;

typedef struct {
    const char       *title;
    const char       *subtitle;
    iui_drawer_side_t side;
    float             win_w;
    float             win_h;
    float             size_rem;      /* Width (left/right) or height (bottom); 0 = default (24 rem) */
    bool              no_scrim_close;
} iui_drawer_opts_t;

typedef struct {
    iui_ctx_t *ctx;
    uint8_t    prev_scope;
    uint32_t   prev_scroll_id;
    bool       open;
} iui_overlay_guard_t;

iui_overlay_guard_t iui_modal_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                    bool *is_open, const iui_modal_opts_t *opts);
void                iui_modal_end(iui_overlay_guard_t *g);

iui_overlay_guard_t iui_drawer_begin(iui_ctx_t *ctx, Clay_ElementId id,
                                     bool *is_open, const iui_drawer_opts_t *opts);
void                iui_drawer_end(iui_overlay_guard_t *g);

#define IUI_MODAL(ctx, id, is_open_ptr, ...) \
    for (iui_overlay_guard_t IUI_CAT_(_iui_mod_, __LINE__) = iui_modal_begin((ctx), (id), (is_open_ptr), (__VA_ARGS__)); \
         IUI_CAT_(_iui_mod_, __LINE__).open; \
         iui_modal_end(&IUI_CAT_(_iui_mod_, __LINE__)))

#define IUI_DRAWER(ctx, id, is_open_ptr, ...) \
    for (iui_overlay_guard_t IUI_CAT_(_iui_drw_, __LINE__) = iui_drawer_begin((ctx), (id), (is_open_ptr), (__VA_ARGS__)); \
         IUI_CAT_(_iui_drw_, __LINE__).open; \
         iui_drawer_end(&IUI_CAT_(_iui_drw_, __LINE__)))

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_OVERLAYS_H */
