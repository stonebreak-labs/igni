#ifndef IGNITE_UI_WAYLAND_H
#define IGNITE_UI_WAYLAND_H

#include "../../igniteui.h"
#include "../vulkan/iui_vk.h"

#include <wayland-client.h>

#ifdef __cplusplus
extern "C" {
#endif

struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;
struct xdg_popup;
struct xdg_positioner;
struct wp_viewporter;
struct wp_viewport;
struct wp_fractional_scale_manager_v1;
struct wp_fractional_scale_v1;
struct wp_cursor_shape_manager_v1;
struct wp_cursor_shape_device_v1;
struct zwp_text_input_manager_v3;
struct zwp_text_input_v3;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

#define IUI_WL_MAX_WINDOWS   32u
#define IUI_WL_MAX_EXTRA_FDS  8u
#define IUI_WL_CLIP_CAP      8192u

typedef struct iui_wl_backend iui_wl_backend_t;

typedef void (*iui_wl_fd_fn)(int fd, short revents, void *ud);

typedef struct {
    int          fd;
    short        events;
    iui_wl_fd_fn fn;
    void        *ud;
} iui_wl_extra_fd_t;

typedef struct {
    bool                           active;
    bool                           is_popup;
    bool                           configured;
    bool                           needs_resize;
    bool                           close_requested;
    iui_win_t                      handle;
    iui_win_t                      parent_handle;
    iui_wl_backend_t              *be;

    struct wl_surface             *wl_surf;
    struct xdg_surface            *xdg_surf;
    struct xdg_toplevel           *xdg_top;
    struct xdg_popup              *xdg_pop;
    struct wp_viewport            *viewport;
    struct wp_fractional_scale_v1 *frac_scale;
    struct wl_callback            *frame_cb;

    float                          logical_w;
    float                          logical_h;
    float                          dpi_scale;
    uint32_t                       phys_w;
    uint32_t                       phys_h;

    iui_vk_surf_t                  vk_surf;
    iui_render_plan_t              plan;
} iui_wl_win_t;

struct iui_wl_backend {
    iui_ctx_t                             *ctx;
    bool                                   headless;
    bool                                   running;
    bool                                   frame_cb_fired;
    iui_win_t                              primary_win;

    /* Vulkan + System Typography Atlas */
    iui_vk_t                               vk;
    iui_text_atlas_t                       atlas;

    /* Wayland Globals (NULL in headless mode) */
    struct wl_display                     *dpy;
    struct wl_registry                    *reg;
    struct wl_compositor                  *comp;
    struct wl_seat                        *seat;
    struct wl_pointer                     *ptr;
    struct wl_keyboard                    *kbd;
    struct xdg_wm_base                    *xdg_base;
    struct wp_viewporter                  *viewporter;
    struct wp_fractional_scale_manager_v1 *frac_mgr;
    struct wp_cursor_shape_manager_v1     *cursor_mgr;
    struct wp_cursor_shape_device_v1      *cursor_dev;

    /* Clipboard */
    struct wl_data_device_manager         *data_mgr;
    struct wl_data_device                 *data_dev;
    struct wl_data_offer                  *sel_offer;
    bool                                   sel_has_utf8;
    struct wl_data_source                 *copy_src;
    char                                   copy_buf[IUI_WL_CLIP_CAP];
    size_t                                 copy_len;
    bool                                   clip_override_active;
    uint32_t                               last_input_serial;

    /* IME (zwp_text_input_v3) */
    struct zwp_text_input_manager_v3      *ti_mgr;
    struct zwp_text_input_v3              *ti;
    char                                   ime_preedit[128];
    uint32_t                               ime_preedit_cursor;
    char                                   ime_commit[128];
    bool                                   ime_has_preedit;
    bool                                   ime_has_commit;

    /* Control socket (--ctl-sock) */
    int                                    ctl_fd;
    char                                   ctl_sock_path[256];
    uint64_t                               sim_time_ms;
    uint64_t                               sim_clock_offset_ms;
    char                                   current_route[256];

    /* XKB + Event Loop FDs (0% idle CPU poll()) */
    struct xkb_context                    *xkb_ctx;
    struct xkb_keymap                     *xkb_keymap;
    struct xkb_state                      *xkb_state;
    uint32_t                               mods;
    int                                    repeat_fd;
    int                                    timer_fd;
    int                                    wake_fd;
    int32_t                                repeat_rate;
    int32_t                                repeat_delay;
    uint32_t                               repeat_keycode;
    bool                                   repeat_active;

    /* Pointer & Keyboard focus tracking across multiple windows/popups */
    iui_win_t                              ptr_win;
    iui_win_t                              kbd_win;
    float                                  ptr_x;
    float                                  ptr_y;
    bool                                   ptr_motion_pending;
    float                                  wheel_dx;
    float                                  wheel_dy;
    int32_t                                wheel_disc_x;
    int32_t                                wheel_disc_y;
    uint32_t                               wheel_source;
    bool                                   wheel_has_source;
    bool                                   wheel_has_pending;
    uint32_t                               ptr_enter_serial;
    uint32_t                               cur_cursor_shape;

    /* Timing & Runtime GPU Frame-Time Watchdog */
    uint64_t                               start_ms;
    uint64_t                               last_frame_ms;
    double                                 last_anim_present_ms;
    bool                                   gpu_tier_locked;
    uint32_t                               slow_frame_streak;

    /* Managed windows & escaping popups */
    iui_wl_win_t                           wins[IUI_WL_MAX_WINDOWS];
    uint32_t                               win_count;

    /* Optional per-frame animation hook: returns true ONLY if another frame is needed */
    bool (*on_tick)(iui_ctx_t *ctx, float dt_sec, void *ud);
    void *on_tick_ud;

    /* Optional route change callback (invoked by --route and ctl `route <hash>`) */
    void (*on_route)(iui_ctx_t *ctx, const char *hash, void *ud);
    void *on_route_ud;

    /* Optional custom ctl socket command hook (e.g. workbench `reload`, `workbench-status`) */
    bool (*on_ctl_cmd)(iui_ctx_t *ctx, const char *line, iui_str_buf_t *resp, void *ud);
    void *on_ctl_cmd_ud;

    /* Extra poll() file descriptors (e.g. inotify_fd for 0% idle CPU hot-reload) */
    iui_wl_extra_fd_t                      extra_fds[IUI_WL_MAX_EXTRA_FDS];
    uint32_t                               extra_fd_count;
};

/* ==================== Standard Agent-Native CLI & App Runner ==================== */

typedef struct {
    float       width;
    float       height;
    float       dpi;
    float       font_size;      /* 0 = keep desktop discovery */
    float       zoom;           /* 0 = default 1.0f */
    int         dark_override;     /* -1 = default dark, 0 = light, 1 = dark */
    int         gpu_tier_override; /* -1 = auto, 0 = software, 1 = low, 2 = full */
    bool        reduced_motion;
    bool        headless;
    bool        show_help;
    bool        audit_json;
    bool        dump_tree;
    bool        trace_json;
    const char *render_png;
    const char *ctl_sock;
} iui_wl_cli_t;

typedef struct {
    const char *title;
    const char *app_id;
    float       default_w;
    float       default_h;
    void      (*on_mount)(iui_ctx_t *ctx, iui_win_t win, void *ud);
    void      (*on_backend_ready)(iui_wl_backend_t *be, iui_ctx_t *ctx, iui_win_t win, void *ud);
    bool      (*on_tick)(iui_ctx_t *ctx, float dt_sec, void *ud);
    void      (*on_route)(iui_ctx_t *ctx, const char *hash, void *ud);
    bool      (*on_ctl_cmd)(iui_ctx_t *ctx, const char *line, iui_str_buf_t *resp, void *ud);
    void       *ud;
} iui_wl_app_desc_t;

void iui_wl_cli_init(iui_wl_cli_t *cli, float default_w, float default_h);
void iui_wl_cli_parse(iui_wl_cli_t *cli, int argc, char **argv);
bool iui_wl_backend_listen_ctl(iui_wl_backend_t *be, const char *sock_path);
int  iui_wl_app_run(const iui_wl_app_desc_t *desc, int argc, char **argv);

/* Initialize Wayland+Vulkan (or Headless Vulkan) backend and bind it onto `ctx` */
bool iui_wl_backend_init(iui_wl_backend_t *be, iui_ctx_t *ctx, bool headless, const char *app_name);
bool iui_wl_backend_init_ex(iui_wl_backend_t *be, iui_ctx_t *ctx, bool headless,
                            const char *app_name, int gpu_tier_override);
void iui_wl_backend_destroy(iui_wl_backend_t *be);

/* Register/unregister an extra OS file descriptor in the 0%-idle poll() event loop */
bool iui_wl_backend_add_fd(iui_wl_backend_t *be, int fd, short events, iui_wl_fd_fn fn, void *ud);
void iui_wl_backend_remove_fd(iui_wl_backend_t *be, int fd);

/* Main event loop (Wayland FD + key-repeat timerfd + core timerfd + async eventfd + extra FDs) */
void iui_wl_backend_run(iui_wl_backend_t *be, iui_win_t primary_win);

/* Render one frame for `win` (live or headless) and optionally capture PNG / RGBA8 pixels */
bool iui_wl_backend_render_win(iui_wl_backend_t *be, iui_win_t win, bool force_compile,
                               const char *headless_png_out, uint8_t *out_rgba8_or_null);

/* Query window physical pixel dimensions */
bool iui_wl_backend_win_phys_size(const iui_wl_backend_t *be, iui_win_t win,
                                  uint32_t *out_w, uint32_t *out_h);

#ifdef __cplusplus
}
#endif

#endif /* IGNITE_UI_WAYLAND_H */
