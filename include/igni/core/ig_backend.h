#ifndef IGNI_BACKEND_H
#define IGNI_BACKEND_H

#include "ig_types.h"
#include "ig_theme.h"
#include "ig_layout.h"
#include "ig_a11y.h"
#include "ig_image.h"
#include "ig_render_plan.h"
#include "ig_os.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Clean v1.0 Platform & GPU Backend ABI ====================
 * Pure ISO C11 vtable separating src/core/ from Wayland+Vulkan, WASM WebGPU/WebGL2,
 * and future macOS/Windows/SDL3 backends.
 */
typedef struct ig_backend_vtable {
    const char *name;
    void       *ud;

    /* Monotonic clock in milliseconds (u64 + optional high-precision f64) */
    uint64_t (*now_ms)(void *ud);
    double   (*now_ms_f64)(void *ud);

    /* Wake sleeping event loop from async worker thread */
    void (*wake)(void *ud);

    /* Native window / compositor-positioned popup lifecycle */
    bool (*win_create)(void *ud, ig_win_t win, const char *title, float w, float h, float dpi);
    bool (*popup_create)(void *ud, ig_win_t win, ig_win_t parent_win, ig_rect_t anchor, float w, float h);
    void (*win_destroy)(void *ud, ig_win_t win);
    void (*win_set_title)(void *ud, ig_win_t win, const char *title);
    void (*win_set_size)(void *ud, ig_win_t win, float w, float h);
    void (*win_set_route)(void *ud, ig_win_t win, const char *hash, const char *title);

    /* Text measurement (FreeType/HarfBuzz on Linux, Canvas/FontMetrics on WASM) */
    ig_measure_text_fn    measure_text;
    ig_measure_text_w_fn  measure_text_w;  /* Optional exact-weight measurer (0=400..3=700) */
    ig_measure_advance_fn measure_advance; /* Optional exact unpadded advance for carets/selection */
    ig_measure_text_ex_fn measure_text_ex; /* Optional extended measurer (weight + tnum + letter-spacing) */
    float                 sans_ascent_em;  /* Optional cached sans ascender/em (0 = default 0.80) */
    float                 sans_descent_em; /* Optional cached sans descender/em (0 = default 0.20) */
    float                 mono_ascent_em;  /* Optional cached mono ascender/em (0 = default 0.80) */
    float                 mono_descent_em; /* Optional cached mono descender/em (0 = default 0.20) */

    /* GPU render plan submission & presentation */
    bool (*submit_render_plan)(void *ud, ig_win_t win, const ig_render_plan_t *plan);
    void (*present)(void *ud, ig_win_t win);

    /* System clipboard */
    bool (*clipboard_get)(void *ud, ig_str_buf_t *out);
    bool (*clipboard_set)(void *ud, const char *utf8, size_t len);

    /* Open validated external http/https URL in OS browser or new tab */
    bool (*open_url)(void *ud, const char *url);

    /* Optional canonical URL resolver (e.g. browser resolves "#/docs" -> "https://host/#/docs") */
    bool (*resolve_url)(void *ud, const char *url, char *out_buf, uint32_t out_cap);

    /* System font & theme discovery */
    ig_theme_loader_fn load_system_theme;

    /* Incremental OS accessibility mirror (AT-SPI2 on Linux, ARIA on WASM) */
    void (*sync_a11y_changes)(void *ud, const ig_a11y_change_t *changes, uint32_t count);

    /* Optional router URL sync (Hash or History mode) & lazy WASM route chunk loader */
    void (*router_sync_url)(void *ud, ig_win_t win, const char *url_path,
                            const char *title, uint8_t mode, bool replace);
    void (*chunk_prefetch)(void *ud, const char *chunk, const char *entry);
    bool (*chunk_request)(void *ud, const char *chunk, const char *entry, ig_mount_fn *out_fn);

    /* Optional native GLSL 450 -> SPIR-V compiler hook (e.g. direct glslc fork/exec on Wayland+Vulkan) */
    bool (*compile_glsl_spv)(void *ud, const char *glsl_src, size_t glsl_len,
                             uint32_t **out_words, uint32_t *out_word_count,
                             char *err_buf, size_t err_cap);

    /* Optional Everyday Native OS Plumbing hooks (NULL when unsupported/unused) */
    bool (*file_open)(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                      ig_file_dialog_cb cb, void *cb_ud);
    bool (*file_save)(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                      ig_file_dialog_cb cb, void *cb_ud);

    bool     (*win_set_decoration)(void *ud, ig_win_t win, ig_win_decoration_t mode);
    bool     (*win_begin_move)(void *ud, ig_win_t win);
    bool     (*win_begin_resize)(void *ud, ig_win_t win, ig_win_resize_edge_t edge);
    bool     (*win_minimize)(void *ud, ig_win_t win);
    bool     (*win_set_maximized)(void *ud, ig_win_t win, bool maximized);
    bool     (*win_set_fullscreen)(void *ud, ig_win_t win, bool fullscreen);
    bool     (*win_request_close)(void *ud, ig_win_t win);
    uint32_t (*win_get_state)(void *ud, ig_win_t win);

    bool      (*os_notify)(void *ud, const ig_notify_desc_t *desc);
    ig_tray_t (*tray_create)(void *ud, const ig_tray_desc_t *desc);
    bool      (*tray_update)(void *ud, ig_tray_t tray, const ig_tray_desc_t *desc);
    void      (*tray_destroy)(void *ud, ig_tray_t tray);

    bool (*prefs_load)(void *ud, const char *app_id, ig_str_buf_t *out_data);
    bool (*prefs_save)(void *ud, const char *app_id, const char *data, size_t len);

    /* Optional direct GPU image & zero-copy external surface hooks */
    bool (*image_create_rgba8)(void *ud, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h, uint32_t flags);
    bool (*image_update_rgba8)(void *ud, ig_image_t img, const uint8_t *pixels,
                               uint32_t w, uint32_t h);
    bool (*image_create_external)(void *ud, ig_image_t img, const ig_external_image_desc_t *desc);
    void (*image_destroy)(void *ud, ig_image_t img);

    /* Optional wall-clock epoch milliseconds (UTC) & local UTC offset in minutes (ig_temporal.h) */
    bool (*now_wall_clock)(void *ud, int64_t *out_epoch_ms, int32_t *out_utc_offset_min);
} ig_backend_vtable_t;

void                        ig_ctx_set_backend(ig_ctx_t *ctx, const ig_backend_vtable_t *backend);
const ig_backend_vtable_t *ig_ctx_backend(const ig_ctx_t *ctx);

/* Cross-platform backend convenience helpers (work seamlessly on Native + WASM) */
double                      ig_now_ms_f64(ig_ctx_t *ctx);
void                        ig_win_set_route(ig_ctx_t *ctx, ig_win_t win, const char *hash, const char *title);

/* Zero-cost backend->router dispatch hooks (dead-code strips ig_router.c when unused) */
bool                        ig_ctx_has_router(const ig_ctx_t *ctx);
void                        ig_ctx_router_dispatch_external(ig_ctx_t *ctx, const char *raw);
void                        ig_ctx_router_dispatch_chunk_ready(ig_ctx_t *ctx, const char *chunk, ig_mount_fn fn);
void                        ig_ctx_router_dispatch_chunk_error(ig_ctx_t *ctx, const char *chunk, const char *err);
const char                 *ig_ctx_router_chunk_at(const ig_ctx_t *ctx, uint32_t idx);

/* Zero-cost backend->find queries (dead-code strips ig_find.c when unused) */
bool                        ig_ctx_has_find_win(const ig_ctx_t *ctx, ig_win_t win);
bool                        ig_ctx_find_is_open(const ig_ctx_t *ctx, ig_win_t win);

/* Zero-cost backend->image query (dead-code strips ig_image.c + WASM image bridge when unused) */
bool                        ig_ctx_has_images(const ig_ctx_t *ctx);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_BACKEND_H */
