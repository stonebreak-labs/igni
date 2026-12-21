#ifndef IGNITE_UI_BACKEND_H
#define IGNITE_UI_BACKEND_H

#include "iui_types.h"
#include "iui_theme.h"
#include "iui_layout.h"
#include "iui_a11y.h"
#include "iui_render_plan.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Clean v1.0 Platform & GPU Backend ABI ====================
 * Pure ISO C11 vtable separating src/core/ from Wayland+Vulkan, WASM WebGPU/WebGL2,
 * and future macOS/Windows/SDL3 backends.
 */
typedef struct iui_backend_vtable {
    const char *name;
    void       *ud;

    /* Monotonic clock in milliseconds (u64 + optional high-precision f64) */
    uint64_t (*now_ms)(void *ud);
    double   (*now_ms_f64)(void *ud);

    /* Wake sleeping event loop from async worker thread */
    void (*wake)(void *ud);

    /* Native window / compositor-positioned popup lifecycle */
    bool (*win_create)(void *ud, iui_win_t win, const char *title, float w, float h, float dpi);
    bool (*popup_create)(void *ud, iui_win_t win, iui_win_t parent_win, iui_rect_t anchor, float w, float h);
    void (*win_destroy)(void *ud, iui_win_t win);
    void (*win_set_title)(void *ud, iui_win_t win, const char *title);
    void (*win_set_size)(void *ud, iui_win_t win, float w, float h);
    void (*win_set_route)(void *ud, iui_win_t win, const char *hash, const char *title);

    /* Text measurement (FreeType/HarfBuzz on Linux, Canvas/FontMetrics on WASM) */
    iui_measure_text_fn    measure_text;
    iui_measure_text_w_fn  measure_text_w;  /* Optional exact-weight measurer (0=400..3=700) */
    iui_measure_advance_fn measure_advance; /* Optional exact unpadded advance for carets/selection */

    /* GPU render plan submission & presentation */
    bool (*submit_render_plan)(void *ud, iui_win_t win, const iui_render_plan_t *plan);
    void (*present)(void *ud, iui_win_t win);

    /* System clipboard */
    bool (*clipboard_get)(void *ud, iui_str_buf_t *out);
    bool (*clipboard_set)(void *ud, const char *utf8, size_t len);

    /* Open validated external http/https URL in OS browser or new tab */
    bool (*open_url)(void *ud, const char *url);

    /* System font & theme discovery */
    iui_theme_loader_fn load_system_theme;

    /* Incremental OS accessibility mirror (AT-SPI2 on Linux, ARIA on WASM) */
    void (*sync_a11y_changes)(void *ud, const iui_a11y_change_t *changes, uint32_t count);
} iui_backend_vtable_t;

void                        iui_ctx_set_backend(iui_ctx_t *ctx, const iui_backend_vtable_t *backend);
const iui_backend_vtable_t *iui_ctx_backend(const iui_ctx_t *ctx);

/* Cross-platform backend convenience helpers (work seamlessly on Native + WASM) */
double                      iui_now_ms_f64(iui_ctx_t *ctx);
void                        iui_win_set_route(iui_ctx_t *ctx, iui_win_t win, const char *hash, const char *title);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_BACKEND_H */
