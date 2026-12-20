#ifndef IGNITE_UI_WAYLAND_H
#define IGNITE_UI_WAYLAND_H

#include "../../core/iui_input.h"
#include "../../core/iui_types.h"

#include <wayland-client.h>

#ifdef __cplusplus
extern "C" {
#endif

struct xdg_wm_base;
struct zwlr_layer_shell_v1;
struct wp_viewporter;
struct wp_fractional_scale_manager_v1;
struct wp_cursor_shape_manager_v1;
struct wp_cursor_shape_device_v1;
struct zwp_text_input_manager_v3;
struct zwp_text_input_v3;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

#define IUI_WL_MAX_OUTPUTS 16
#define IUI_WL_CLIP_CAP    4096

typedef struct {
    bool              active;
    uint32_t          global_name;
    struct wl_output *wl_out;
    char              name[64];
    int32_t           mode_w;
    int32_t           mode_h;
    int32_t           scale;
} iui_wl_output_t;

typedef struct iui_wl_host iui_wl_host_t;

typedef struct {
    void (*on_ptr_enter)(void *ud, struct wl_surface *surf, float x, float y);
    void (*on_ptr_leave)(void *ud, struct wl_surface *surf);
    void (*on_ptr_motion)(void *ud, float x, float y);
    void (*on_ptr_button)(void *ud, uint32_t btn, bool pressed);
    void (*on_ptr_axis)(void *ud, uint32_t axis, float value);
    /* Simple portable key callback (non-repeat press/release) */
    void (*on_key)(void *ud, iui_key_t key, bool pressed);
    /* Rich XKB + UTF-8 + modifier + key-repeat event callback */
    void (*on_key_event)(void *ud, const iui_key_event_t *ev);
    /* zwp_text_input_v3 IME preedit and commit callbacks */
    void (*on_ime_preedit)(void *ud, const char *utf8, int cursor_byte);
    void (*on_ime_commit)(void *ud, const char *utf8);
    void (*on_output_change)(void *ud);
    /* Optional hook for compositor-specific Wayland registry globals */
    void (*on_registry_global)(void *ud, struct wl_registry *reg, uint32_t name,
                               const char *iface, uint32_t ver);
} iui_wl_callbacks_t;

typedef struct {
    iui_wl_host_t *host;
    int            idx;
} iui_wl_out_cb_t;

struct iui_wl_host {
    struct wl_display                     *dpy;
    struct wl_registry                    *reg;
    struct wl_compositor                  *comp;
    struct wl_shm                         *shm;
    struct wl_seat                        *seat;
    struct wl_pointer                     *ptr;
    struct wl_keyboard                    *kbd;
    struct xdg_wm_base                    *xdg_base;
    struct zwlr_layer_shell_v1            *layer_shell;
    struct wp_viewporter                  *viewporter;
    struct wp_fractional_scale_manager_v1 *frac_mgr;
    struct wp_cursor_shape_manager_v1     *cursor_mgr;
    struct wp_cursor_shape_device_v1      *cursor_dev;

    /* Clipboard (wl_data_device) */
    struct wl_data_device_manager         *data_mgr;
    struct wl_data_device                 *data_dev;
    struct wl_data_offer                  *sel_offer;
    bool                                   sel_has_utf8;
    struct wl_data_source                 *copy_src;
    char                                   copy_buf[IUI_WL_CLIP_CAP];
    size_t                                 copy_len;
    uint32_t                               last_input_serial;

    /* IME (zwp_text_input_v3) */
    struct zwp_text_input_manager_v3      *ti_mgr;
    struct zwp_text_input_v3              *ti;
    bool                                   ti_entered;
    bool                                   ti_active;
    int32_t                                ti_rect_x, ti_rect_y, ti_rect_w, ti_rect_h;
    bool                                   ti_has_preedit;
    bool                                   ti_has_commit;
    char                                   ti_pending_preedit[IUI_TEXTFIELD_PRE_CAP];
    int                                    ti_pending_preedit_cursor;
    char                                   ti_pending_commit[IUI_TEXTFIELD_CAP];

    /* XKB keyboard state & timerfd key repeat */
    struct xkb_context                    *xkb_ctx;
    struct xkb_keymap                     *xkb_keymap;
    struct xkb_state                      *xkb_state;
    uint32_t                               mods;
    int                                    repeat_fd;
    int32_t                                repeat_rate;
    int32_t                                repeat_delay;
    uint32_t                               repeat_keycode;
    bool                                   repeat_active;

    struct wl_buffer                      *transparent_1x1;

    iui_wl_output_t                        outputs[IUI_WL_MAX_OUTPUTS];
    iui_wl_out_cb_t                        out_cbs[IUI_WL_MAX_OUTPUTS];
    int                                    output_count;

    bool                                   ptr_inside;
    uint32_t                               ptr_enter_serial;
    uint32_t                               cur_cursor_wp_shape;

    iui_wl_callbacks_t                     cbs;
    void                                  *cb_ud;
};

struct wl_buffer *iui_wl_create_transparent_1x1_shm(struct wl_shm *shm, const char *prefix);
uint32_t          iui_wl_cursor_to_wp(iui_cursor_t shape);
iui_key_t         iui_wl_evdev_to_key(uint32_t evdev);

bool              iui_wl_host_connect(iui_wl_host_t *wl, const iui_wl_callbacks_t *cbs, void *cb_ud);
void              iui_wl_host_destroy(iui_wl_host_t *wl);
void              iui_wl_host_apply_cursor_wp(iui_wl_host_t *wl, uint32_t wp_shape);
void              iui_wl_host_apply_cursor(iui_wl_host_t *wl, iui_cursor_t shape);
struct wl_buffer *iui_wl_host_get_transparent_1x1(iui_wl_host_t *wl);
struct wl_output *iui_wl_host_find_output(const iui_wl_host_t *wl, const char *name,
                                          int32_t *out_max_h);

/* Pollable key-repeat timerfd (0% idle CPU); call handle_repeat() when POLLIN fires */
int               iui_wl_host_repeat_fd(const iui_wl_host_t *wl);
void              iui_wl_host_handle_repeat(iui_wl_host_t *wl);
void              iui_wl_host_cancel_repeat(iui_wl_host_t *wl);

/* UTF-8 clipboard read/write via wl_data_device */
void              iui_wl_host_clipboard_set(iui_wl_host_t *wl, const char *utf8);
int               iui_wl_host_clipboard_get(iui_wl_host_t *wl, char *out, size_t cap);
iui_clipboard_ops_t iui_wl_host_clipboard_ops(iui_wl_host_t *wl);

/* Enable/disable zwp_text_input_v3 IME and publish logical cursor rectangle */
void              iui_wl_host_ime_set_active(iui_wl_host_t *wl, bool active,
                                             int32_t x, int32_t y, int32_t w, int32_t h);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WAYLAND_H */
