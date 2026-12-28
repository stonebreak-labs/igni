#ifndef IGNI_WAYLAND_H
#define IGNI_WAYLAND_H

#include "../../igni.h"
#include "../vulkan/ig_vk.h"

#include <pthread.h>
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
struct zwlr_layer_shell_v1;
struct zwlr_layer_surface_v1;
struct ext_session_lock_manager_v1;
struct ext_session_lock_v1;
struct ext_session_lock_surface_v1;
struct zxdg_decoration_manager_v1;
struct zxdg_toplevel_decoration_v1;
struct zwp_linux_dmabuf_v1;
struct zwp_linux_dmabuf_feedback_v1;
struct wl_shm;
struct wl_shm_pool;
struct wl_buffer;
struct wl_output;
struct xkb_context;
struct xkb_keymap;
struct xkb_state;

#define IG_WL_MAX_WINDOWS   32u
#define IG_WL_MAX_OUTPUTS   16u
#define IG_WL_MAX_EXTRA_FDS  8u
#define IG_WL_CLIP_CAP      8192u

typedef struct ig_wl_backend          ig_wl_backend_t;
typedef struct ig_wl_dismiss_backdrop ig_wl_dismiss_backdrop_t;
typedef struct ig_wl_layer_ops        ig_wl_layer_ops_t;
typedef struct ig_wl_session_lock_ops ig_wl_session_lock_ops_t;
typedef struct ig_linux_os            ig_linux_os_t;

typedef void (*ig_wl_fd_fn)(int fd, short revents, void *ud);
typedef void (*ig_wl_dismiss_fn)(ig_wl_backend_t *be, ig_wl_dismiss_backdrop_t *bd, void *ud);

/* ==================== Monitor Tracking (wl_output v4) ==================== */

typedef struct {
    bool              active;
    bool              done;
    uint32_t          global_name;
    uint32_t          version;
    struct wl_output *wl_out;
    char              name[64];
    char              description[128];
    int32_t           scale;
    int32_t           width;
    int32_t           height;
    int32_t           refresh_mhz;
    int32_t           phys_width_mm;
    int32_t           phys_height_mm;
    int32_t           logical_w;
    int32_t           logical_h;
    int32_t           x;
    int32_t           y;
    int32_t           transform;
    int32_t           subpixel; /* WL_OUTPUT_SUBPIXEL_* */
    ig_wl_backend_t  *be;
} ig_wl_output_info_t;

typedef void (*ig_wl_output_fn)(ig_wl_backend_t *be, const ig_wl_output_info_t *info, void *ud);

/* ==================== Optional wlr-layer-shell-unstable-v1 ==================== */

typedef enum {
    IG_WL_LAYER_BACKGROUND = 0,
    IG_WL_LAYER_BOTTOM     = 1,
    IG_WL_LAYER_TOP        = 2,
    IG_WL_LAYER_OVERLAY    = 3
} ig_wl_layer_t;

enum {
    IG_WL_ANCHOR_NONE   = 0u,
    IG_WL_ANCHOR_TOP    = 1u << 0,
    IG_WL_ANCHOR_BOTTOM = 1u << 1,
    IG_WL_ANCHOR_LEFT   = 1u << 2,
    IG_WL_ANCHOR_RIGHT  = 1u << 3
};

typedef enum {
    IG_WL_KB_NONE      = 0,
    IG_WL_KB_EXCLUSIVE = 1,
    IG_WL_KB_ON_DEMAND = 2
} ig_wl_kb_mode_t;

typedef struct {
    const char     *output_name;            /* NULL = compositor active monitor */
    ig_wl_layer_t   layer;                  /* BACKGROUND, BOTTOM, TOP, OVERLAY */
    uint32_t        anchor;                 /* bitmask of IG_WL_ANCHOR_* */
    uint32_t        width;                  /* logical px; 0 allowed for stretched axes */
    uint32_t        height;                 /* logical px; 0 allowed for stretched axes */
    int32_t         margin_top;
    int32_t         margin_right;
    int32_t         margin_bottom;
    int32_t         margin_left;
    int32_t         exclusive_zone;         /* -1 allowed */
    ig_wl_kb_mode_t keyboard_interactivity; /* NONE, EXCLUSIVE, ON_DEMAND */
    const char     *namespace_name;         /* optional layer namespace (default "igni") */
    bool            transparent;            /* default false (opaque) */
    void          (*on_closed)(ig_wl_backend_t *be, ig_win_t win, void *ud);
    void           *on_closed_ud;
    bool            fit_content_w;          /* derive logical width from unconstrained root content width */
    bool            fit_content_h;          /* derive logical height from unconstrained root content height */
    uint32_t        min_width;              /* 0 = default floor */
    uint32_t        max_width;              /* 0 = auto clamp to output workarea minus horizontal margins */
    uint32_t        min_height;             /* 0 = default floor */
    uint32_t        max_height;             /* 0 = auto clamp to output workarea minus vertical margins */
} ig_wl_layer_desc_t;

/* ==================== Optional ext-session-lock-v1 ==================== */

typedef struct {
    void (*on_locked)(ig_wl_backend_t *be, void *ud);
    void (*on_finished)(ig_wl_backend_t *be, void *ud);
    void (*on_surface_created)(ig_wl_backend_t *be, ig_win_t win,
                               const ig_wl_output_info_t *output, void *ud);
    void (*on_surface_destroyed)(ig_wl_backend_t *be, ig_win_t win,
                                 const ig_wl_output_info_t *output, void *ud);
    void *ud;
} ig_wl_session_lock_desc_t;

struct ig_wl_dismiss_backdrop {
    bool                           active;
    bool                           configured;
    bool                           creating;
    ig_wl_backend_t               *be;
    struct wl_surface             *wl_surf;
    struct zwlr_layer_surface_v1      *layer_surf;
    struct ext_session_lock_surface_v1 *lock_surf;
    uint32_t                           lock_output_global;
    struct wp_viewport                *viewport;
    struct wl_shm_pool            *shm_pool;
    struct wl_buffer              *shm_buf;
    void                          *shm_map;
    size_t                         shm_size;
    int                            shm_fd;
    uint32_t                       width;
    uint32_t                       height;
    ig_wl_dismiss_fn               on_dismiss;
    void                          *ud;
    struct ig_wl_dismiss_backdrop *next;
};

typedef struct {
    int          fd;
    short        events;
    ig_wl_fd_fn fn;
    void        *ud;
} ig_wl_extra_fd_t;

typedef struct {
    bool                           active;
    bool                           is_popup;
    bool                           is_layer;
    bool                           is_lock;
    bool                           transparent;
    bool                           configured;
    bool                           has_presented;
    bool                           needs_resize;
    bool                           close_requested;
    bool                           is_maximized;
    bool                           is_fullscreen;
    bool                           is_activated;
    bool                           has_ssd;
    ig_win_decoration_t            dec_mode;
    ig_win_t                      handle;
    ig_win_t                      parent_handle;
    ig_wl_backend_t              *be;

    struct wl_surface             *wl_surf;
    struct xdg_surface            *xdg_surf;
    struct xdg_toplevel           *xdg_top;
    struct zxdg_toplevel_decoration_v1 *xdg_dec;
    struct xdg_popup              *xdg_pop;
    struct zwlr_layer_surface_v1      *layer_surf;
    struct ext_session_lock_surface_v1 *lock_surf;
    uint32_t                           lock_output_global;
    struct wp_viewport                *viewport;
    struct wp_fractional_scale_v1 *frac_scale;
    struct wl_callback            *frame_cb;
    uint64_t                       frame_cb_armed_ms;

    uint32_t                       target_output_global;
    uint32_t                       entered_output_mask;
    bool                           fit_content_w;
    bool                           fit_content_h;
    bool                           fit_dirty;
    uint32_t                       fit_min_w;
    uint32_t                       fit_max_w;
    uint32_t                       fit_min_h;
    uint32_t                       fit_max_h;
    uint32_t                       fit_last_req_w;
    uint32_t                       fit_last_req_h;
    uint32_t                       fit_clamp_w;
    uint32_t                       fit_clamp_h;
    bool                           fit_req_pending_w;
    bool                           fit_req_pending_h;
    ig_rect_t                      popup_anchor;
    uint32_t                       popup_reposition_token;
    uint32_t                       popup_repositioned_token;
    bool                           popup_reposition_pending;
    bool                           popup_has_cfg;
    uint32_t                       popup_pending_w;
    uint32_t                       popup_pending_h;
    int32_t                        popup_cfg_w;
    int32_t                        popup_cfg_h;

    uint32_t                       layer_req_w;
    uint32_t                       layer_req_h;
    uint32_t                       layer_anchor;
    int32_t                        layer_margin_top;
    int32_t                        layer_margin_right;
    int32_t                        layer_margin_bottom;
    int32_t                        layer_margin_left;
    int32_t                        layer_exclusive_zone;
    ig_wl_kb_mode_t                layer_kb_mode;
    void                         (*on_layer_closed)(ig_wl_backend_t *be, ig_win_t win, void *ud);
    void                          *on_layer_closed_ud;

    float                          logical_w;
    float                          logical_h;
    float                          dpi_scale;
    uint32_t                       phys_w;
    uint32_t                       phys_h;

    ig_vk_surf_t                  vk_surf;
    ig_render_plan_t              plan;
} ig_wl_win_t;

struct ig_wl_backend {
    ig_ctx_t                             *ctx;
    bool                                   headless;
    bool                                   running;
    bool                                   wl_error_exit;
    bool                                   frame_cb_fired;
    ig_win_t                              primary_win;

    /* Vulkan + System Typography Atlas */
    ig_vk_t                               vk;
    ig_text_atlas_t                       atlas;

    /* Wayland Globals (NULL in headless mode) */
    struct wl_display                     *dpy;
    struct wl_registry                    *reg;
    struct wl_compositor                  *comp;
    struct wl_shm                         *shm;
    struct wl_seat                        *seat;
    struct wl_pointer                     *ptr;
    struct wl_keyboard                    *kbd;
    struct xdg_wm_base                    *xdg_base;
    uint32_t                               xdg_base_ver;
    struct zxdg_decoration_manager_v1     *xdg_dec_mgr;
    uint32_t                               layer_shell_global;
    struct zwlr_layer_shell_v1            *layer_shell;
    uint32_t                               layer_shell_ver;
    const ig_wl_layer_ops_t               *layer_ops;
    uint32_t                               session_lock_mgr_global;
    struct ext_session_lock_manager_v1    *session_lock_mgr;
    struct ext_session_lock_v1            *session_lock;
    const ig_wl_session_lock_ops_t        *session_lock_ops;
    bool                                   session_locked;
    bool                                   session_lock_tearing_down;
    bool                                   session_lock_needs_sync;
    bool                                   in_wl_dispatch;
    ig_wl_session_lock_desc_t              session_lock_desc;
    const ig_wl_output_info_t             *pending_lock_output;
    struct wp_viewporter                  *viewporter;
    struct wp_fractional_scale_manager_v1 *frac_mgr;
    struct wp_cursor_shape_manager_v1     *cursor_mgr;
    struct wp_cursor_shape_device_v1      *cursor_dev;
    struct zwp_linux_dmabuf_v1            *dmabuf;
    struct zwp_linux_dmabuf_feedback_v1   *dmabuf_fb;
    bool                                   has_dmabuf_main_dev;
    int64_t                                dmabuf_dev_major;
    int64_t                                dmabuf_dev_minor;
    bool                                   has_pending_gpu_hotswap;
    uint64_t                               pending_gpu_dev;
    uint32_t                               gpu_hotswap_count;

    /* Tracked wl_output monitors (v4 hotplug support) */
    ig_wl_output_info_t                   outputs[IG_WL_MAX_OUTPUTS];
    uint32_t                               output_count;
    ig_wl_output_fn                        on_output_added;
    ig_wl_output_fn                        on_output_removed;
    void                                  *on_output_ud;

    /* Zero-VRAM 1x1 wl_shm click-outside dismiss backdrops */
    ig_wl_dismiss_backdrop_t              *dismiss_backdrops;
    ig_wl_dismiss_backdrop_t              *ptr_dismiss;

    /* Internal creation handoff for layer-shell & opt-in transparent windows */
    const ig_wl_layer_desc_t              *pending_layer_desc;
    bool                                   pending_win_transparent;
    bool                                   pending_win_create_ok;
    ig_win_decoration_t                    pending_win_decoration;
    void                                 (*measure_win_content_fn)(const ig_ctx_t *ctx, ig_win_t win,
                                                                   float avail_w, float avail_h,
                                                                   bool fit_w, bool fit_h,
                                                                   float *out_w, float *out_h);
    void                                 (*set_win_edge_scroll_fn)(ig_ctx_t *ctx, ig_win_t win, bool enable_y);

    /* Clipboard & External File Drag-and-Drop */
    struct wl_data_device_manager         *data_mgr;
    struct wl_data_device                 *data_dev;
    struct wl_data_offer                  *sel_offer;
    bool                                   sel_has_utf8;
    struct wl_data_offer                  *dnd_offer;
    ig_win_t                               dnd_win;
    float                                  dnd_x;
    float                                  dnd_y;
    uint32_t                               dnd_serial;
    bool                                   dnd_has_uri_list;
    struct wl_data_source                 *copy_src;
    char                                   copy_buf[IG_WL_CLIP_CAP];
    size_t                                 copy_len;
    bool                                   clip_override_active;
    uint32_t                               last_input_serial;

    /* IME (zwp_text_input_v3) */
    struct zwp_text_input_manager_v3      *ti_mgr;
    struct zwp_text_input_v3              *ti;
    struct wl_surface                     *ti_surface;
    ig_win_t                               ime_win;
    ig_node_t                              ime_focus_node;
    bool                                   ime_entered;
    bool                                   ime_enabled;
    uint32_t                               ime_commit_serial;
    bool                                   ime_has_rect;
    int32_t                                ime_rect_x;
    int32_t                                ime_rect_y;
    int32_t                                ime_rect_w;
    int32_t                                ime_rect_h;
    uint32_t                               ime_content_hint;
    uint32_t                               ime_content_purpose;
    char                                   ime_preedit[256];
    uint32_t                               ime_preedit_cursor;
    char                                   ime_commit[512];
    uint32_t                               ime_del_before;
    uint32_t                               ime_del_after;
    bool                                   ime_has_preedit;
    bool                                   ime_has_commit;
    bool                                   ime_has_del_surrounding;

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
    pthread_mutex_t                        async_mu;
    bool                                   async_mu_inited;
    int32_t                                repeat_rate;
    int32_t                                repeat_delay;
    uint32_t                               repeat_keycode;
    bool                                   repeat_active;

    /* Pointer & Keyboard focus tracking across multiple windows/popups */
    ig_win_t                              ptr_win;
    ig_win_t                              kbd_win;
    float                                  ptr_x;
    float                                  ptr_y;
    bool                                   ptr_motion_pending;
    float                                  wheel_dx;
    float                                  wheel_dy;
    int32_t                                wheel_disc_x;
    int32_t                                wheel_disc_y;
    int32_t                                wheel_v120_x;
    int32_t                                wheel_v120_y;
    uint32_t                               wheel_source;
    bool                                   wheel_has_source;
    bool                                   wheel_has_v120;
    bool                                   wheel_has_pending;
    uint32_t                               ptr_pressed_mask;
    ig_win_t                               ptr_press_win;
    uint32_t                               ptr_enter_serial;
    uint32_t                               cur_cursor_shape;

    /* Timing, Vblank-Locked Pacing & Runtime GPU Frame-Time Watchdog */
    uint64_t                               start_ms;
    uint64_t                               last_frame_ms;
    double                                 last_anim_present_ms;
    bool                                   frame_cb_has_time;
    uint32_t                               frame_cb_time_ms;
    uint32_t                               last_vblank_cb_ms;
    bool                                   has_last_vblank_cb_ms;
    double                                 vblank_clock_ms;
    bool                                   vblank_clock_inited;
    double                                 last_step_ms_f64;
    bool                                   last_tick_wants;
    ig_win_t                               pacing_win;
    bool                                   pacing_active;
    bool                                   vk_headless_fallback;
    bool                                   gpu_tier_locked;
    uint32_t                               slow_frame_streak;

    /* Managed windows & escaping popups */
    ig_wl_win_t                           wins[IG_WL_MAX_WINDOWS];
    uint32_t                               win_count;

    /* Optional per-frame animation hook: returns true ONLY if another frame is needed */
    bool (*on_tick)(ig_ctx_t *ctx, float dt_sec, void *ud);
    void *on_tick_ud;

    /* Optional route change callback (invoked by --route and ctl `route <hash>`) */
    void (*on_route)(ig_ctx_t *ctx, const char *hash, void *ud);
    void *on_route_ud;

    /* Optional custom ctl socket command hook (e.g. workbench `reload`, `workbench-status`) */
    bool (*on_ctl_cmd)(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp, void *ud);
    void *on_ctl_cmd_ud;
    void (*on_ctl_done)(void *ud);
    bool  ctl_sock_keep_on_destroy; /* observer owns unlink after writing exit evidence */

    /* Extra poll() file descriptors (e.g. inotify_fd, D-Bus fd, DnD pipe fd for 0% idle CPU) */
    ig_wl_extra_fd_t                      extra_fds[IG_WL_MAX_EXTRA_FDS];
    uint32_t                               extra_fd_count;

    /* Optional Linux OS services (portal FileChooser, Notifications, Tray, XDG prefs) */
    ig_linux_os_t                         *linux_os;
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
    bool        stress_text;
    bool        dump_tree;
    bool        trace_json;
    const char *render_png;
    const char *ctl_sock;
} ig_wl_cli_t;

typedef struct {
    const char *title;
    const char *app_id;
    float       default_w;
    float       default_h;
    bool        transparent;    /* opt-in transparent window background (default false = opaque) */
    uint8_t     decoration;     /* ig_win_decoration_t: 0 = AUTO, 1 = SSD, 2 = CSD, 3 = FRAMELESS */
    void      (*on_mount)(ig_ctx_t *ctx, ig_win_t win, void *ud);
    void      (*on_backend_ready)(ig_wl_backend_t *be, ig_ctx_t *ctx, ig_win_t win, void *ud);
    bool      (*on_tick)(ig_ctx_t *ctx, float dt_sec, void *ud);
    void      (*on_route)(ig_ctx_t *ctx, const char *hash, void *ud);
    bool      (*on_ctl_cmd)(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp, void *ud);
    void       *ud;
} ig_wl_app_desc_t;

void ig_wl_cli_init(ig_wl_cli_t *cli, float default_w, float default_h);
void ig_wl_cli_parse(ig_wl_cli_t *cli, int argc, char **argv);
bool ig_wl_backend_listen_ctl(ig_wl_backend_t *be, const char *sock_path);
int  ig_wl_app_run(const ig_wl_app_desc_t *desc, int argc, char **argv);
const char *ig_wl_last_disconnect_msg(void);
bool        ig_wl_sig_stopped(void);

/* Initialize Wayland+Vulkan (or Headless Vulkan) backend and bind it onto `ctx` */
bool ig_wl_backend_init(ig_wl_backend_t *be, ig_ctx_t *ctx, bool headless, const char *app_name);
bool ig_wl_backend_init_ex(ig_wl_backend_t *be, ig_ctx_t *ctx, bool headless,
                            const char *app_name, int gpu_tier_override);
void ig_wl_backend_destroy(ig_wl_backend_t *be);

/* Register/unregister an extra OS file descriptor in the 0%-idle poll() event loop */
bool ig_wl_backend_add_fd(ig_wl_backend_t *be, int fd, short events, ig_wl_fd_fn fn, void *ud);
void ig_wl_backend_remove_fd(ig_wl_backend_t *be, int fd);

/* Main event loop (Wayland FD + key-repeat timerfd + core timerfd + async eventfd + extra FDs) */
void ig_wl_backend_run(ig_wl_backend_t *be, ig_win_t primary_win);

/* Render one frame for `win` (live or headless) and optionally capture PNG / RGBA8 pixels */
bool ig_wl_backend_render_win(ig_wl_backend_t *be, ig_win_t win, bool force_compile,
                               const char *headless_png_out, uint8_t *out_rgba8_or_null);

/* Query window physical pixel dimensions */
bool ig_wl_backend_win_phys_size(const ig_wl_backend_t *be, ig_win_t win,
                                  uint32_t *out_w, uint32_t *out_h);

/* Query tracked seat modifier bitmask (IG_MOD_SHIFT/CTRL/ALT/SUPER; works on KB_NONE layer bars) */
uint32_t ig_wl_backend_mods(const ig_wl_backend_t *be);

/* Live mid-session Wayland zwp_linux_dmabuf_feedback_v1.main_device GPU hot-swap */
uint32_t ig_wl_backend_gpu_hotswap_count(const ig_wl_backend_t *be);
bool     ig_wl_backend_migrate_to_drm_dev(ig_wl_backend_t *be, uint64_t drm_dev);
bool     ig_wl_backend_migrate_to_phys_device_index(ig_wl_backend_t *be, uint32_t phys_idx);

/* Monitor enumeration & hotplug callbacks (wl_output v4) */
uint32_t                   ig_wl_backend_output_count(const ig_wl_backend_t *be);
const ig_wl_output_info_t *ig_wl_backend_output_get(const ig_wl_backend_t *be, uint32_t index);
const ig_wl_output_info_t *ig_wl_backend_find_output_by_name(const ig_wl_backend_t *be, const char *name);
void                       ig_wl_backend_set_output_callbacks(ig_wl_backend_t *be,
                                                              ig_wl_output_fn on_added,
                                                              ig_wl_output_fn on_removed,
                                                              void *ud);
uint8_t                    ig_wl_output_resolve_subpixel(const ig_wl_output_info_t *o);
uint8_t                    ig_wl_win_resolve_subpixel(const ig_wl_backend_t *be, const ig_wl_win_t *w);

/* Multi-surface wlr-layer-shell-unstable-v1 lifecycle & live updates */
bool     ig_wl_backend_has_layer_shell(const ig_wl_backend_t *be);
ig_win_t ig_wl_layer_create(ig_wl_backend_t *be, const ig_wl_layer_desc_t *desc);
void     ig_wl_win_destroy(ig_wl_backend_t *be, ig_win_t win);
bool     ig_wl_win_set_transparent(ig_wl_backend_t *be, ig_win_t win, bool transparent);

bool ig_wl_layer_set_size(ig_wl_backend_t *be, ig_win_t win, uint32_t width, uint32_t height);
bool ig_wl_layer_set_anchor(ig_wl_backend_t *be, ig_win_t win, uint32_t anchor);
bool ig_wl_layer_set_margin(ig_wl_backend_t *be, ig_win_t win,
                            int32_t top, int32_t right, int32_t bottom, int32_t left);
bool ig_wl_layer_set_exclusive_zone(ig_wl_backend_t *be, ig_win_t win, int32_t zone);
bool ig_wl_layer_set_keyboard_interactivity(ig_wl_backend_t *be, ig_win_t win, ig_wl_kb_mode_t mode);
bool ig_wl_win_set_fit_content(ig_wl_backend_t *be, ig_win_t win,
                               bool fit_w, bool fit_h,
                               uint32_t max_w, uint32_t max_h);

/* Zero-VRAM 1x1 transparent wl_shm click-outside dismiss backdrop (0 B Vulkan/dGPU VRAM) */
ig_wl_dismiss_backdrop_t *ig_wl_dismiss_backdrop_create(ig_wl_backend_t *be,
                                                         const char *output_name,
                                                         ig_wl_layer_t layer,
                                                         ig_wl_dismiss_fn on_dismiss,
                                                         void *ud);
void ig_wl_dismiss_backdrop_destroy(ig_wl_dismiss_backdrop_t *bd);

/* Multi-output ext-session-lock-v1 secure session lock lifecycle */
bool     ig_wl_backend_has_session_lock(const ig_wl_backend_t *be);
bool     ig_wl_session_lock_acquire(ig_wl_backend_t *be, const ig_wl_session_lock_desc_t *desc);
bool     ig_wl_session_lock_is_active(const ig_wl_backend_t *be);
bool     ig_wl_session_lock_is_locked(const ig_wl_backend_t *be);
ig_win_t ig_wl_session_lock_win_for_output(const ig_wl_backend_t *be, uint32_t output_global_name);
void     ig_wl_session_lock_unlock_and_destroy(ig_wl_backend_t *be);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_WAYLAND_H */
