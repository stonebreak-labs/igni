#ifndef IGNITE_UI_APP_H
#define IGNITE_UI_APP_H

#include "iui_audit.h"
#include "iui_clay.h"
#include "iui_input.h"
#include "iui_layer3.h"
#include "iui_nav.h"
#include "iui_theme.h"
#include "iui_tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Ignite UI — Unified Cross-Platform Application Shell (iui_app_t)
 *
 * Write one ~30-line C11 app using iui_app_desc_t and run it identically on:
 *   - Linux Wayland + Vulkan SDF (144Hz, fractional scale, IME, clipboard, --audit-json, --render-png)
 *   - Live Hot-Reload Workbench (.so reload preserving app state + CLI driver socket)
 *   - Freestanding WebAssembly (WebGPU with automatic WebGL2 fallback)
 *
 * Core logic in iui_app.{h,c} is 100% pure ISO C11 (zero OS/GPU headers).
 */

typedef struct iui_app iui_app_t;

typedef struct {
    const char *title;
    const char *app_id;
    uint32_t    width;        /* Default 960 */
    uint32_t    height;       /* Default 640 */
    uint32_t    min_width;    /* Default 300 */
    uint32_t    min_height;   /* Default 240 */
    bool        transparent;  /* Translucent glass window surface */
    void       *user_data;

    void (*on_init)(iui_app_t *app);
    void (*on_frame)(iui_app_t *app, iui_ctx_t *ctx, float w, float h);
    bool (*on_key)(iui_app_t *app, const iui_key_event_t *ev);
    void (*on_palette_cmd)(iui_app_t *app, uint32_t cmd_id);
    void (*on_destroy)(iui_app_t *app);
} iui_app_desc_t;

struct iui_app {
    iui_app_desc_t            desc;
    iui_theme_t               theme;
    iui_tokens_t              tok;
    iui_clay_surface_t        clay;
    iui_measure_ctx_t         mctx;
    iui_input_state_t         in;
    iui_focus_t               focus;
    iui_hints_t               hints;
    iui_palette_t             palette;
    iui_ui_state_t            ui;
    iui_str_arena_t           arena;
    iui_draw_pool_t           draw;
    iui_tooltip_state_t       tip;
    iui_toast_state_t         toast;
    iui_cli_opts_t            cli;
    iui_clipboard_ops_t       clip;

    const iui_text_measurer_t *measurer;
    double                    last_frame_ms;
    bool                      running;
    bool                      theme_dirty;
    bool                      custom_accent;
    iui_rgba_t                accent_override;
    uint32_t                  last_cmd_count;
    uint32_t                  last_quad_count;
    Clay_RenderCommandArray   last_cmds;
};

/* Core OS-agnostic lifecycle (used by Wayland runner, Workbench host, and WASM backend) */
bool iui_app_core_init(iui_app_t *app, const iui_app_desc_t *desc,
                       const iui_text_measurer_t *measurer,
                       float init_w, float init_h, float scale);
void iui_app_core_destroy(iui_app_t *app);

void iui_app_set_dark(iui_app_t *app, bool is_dark);
void iui_app_set_font_size(iui_app_t *app, uint16_t px);
void iui_app_set_accent(iui_app_t *app, iui_rgba_t accent);
void iui_app_toast(iui_app_t *app, const char *msg, double duration_ms);

/* Unified input dispatch (feeds native Wayland, WASM, and live CLI driver identically) */
void iui_app_on_resize(iui_app_t *app, float w, float h, float scale);
void iui_app_on_pointer_motion(iui_app_t *app, float x, float y);
void iui_app_on_pointer_button(iui_app_t *app, uint32_t button_idx, bool pressed, double now_ms);
void iui_app_on_scroll(iui_app_t *app, float dx, float dy);
bool iui_app_on_key(iui_app_t *app, const iui_key_event_t *ev, double now_ms);

/*
 * Builds one full frame (Clay layout + overlays + Inspector + focus ring + hints + DnD)
 * and emits all draw primitives into renderer `r`.
 * Returns true if animations are active and another frame should be scheduled.
 */
bool iui_app_step_frame(iui_app_t *app, const iui_renderer_t *r, double now_ms);

/* Run runtime layout/a11y audit on the most recently built frame */
void iui_app_audit_last_frame(const iui_app_t *app, iui_audit_report_t *out);

/* Serialize currently inspected element (Ctrl+Shift+I) as JSON for agent reporting */
int iui_app_inspector_json(const iui_app_t *app, char *buf, size_t cap);

/* Platform entry point (implemented by Wayland+Vulkan backend on Linux, WASM host on web) */
int iui_app_run(const iui_app_desc_t *desc, int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_APP_H */
