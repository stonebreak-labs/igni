#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ig_wayland.h"
#include "ig_linux_os.h"
#ifndef IG_NO_CTL
#include "ig_wayland_chaos.h"
#endif

#ifdef IG_OPTIN_LINUX_OS
/* Weak declarations so stripped `make release` binaries that never call OS plumbing
 * APIs dead-code-strip libigni_rel_os.a to 0 bytes, while apps that call any OS API
 * automatically pull in both ig_os.c and ig_linux_os.c. */
__attribute__((weak)) ig_linux_os_t *ig_linux_os_create(ig_wl_backend_t *be, const char *app_name);
__attribute__((weak)) void           ig_linux_os_destroy(ig_linux_os_t *os);
__attribute__((weak)) void           ig_linux_os_fill_vtable(ig_backend_vtable_t *vt);
__attribute__((weak)) void           ig_win_sync_os_state(ig_ctx_t *ctx, ig_win_t win, uint32_t state_mask);
__attribute__((weak)) uint32_t       ig_uri_list_parse(const char *uri_list, size_t len,
                                                       char ***out_paths, const ig_alloc_t *alloc);
__attribute__((weak)) void           ig_uri_list_free(char **paths, uint32_t count, const ig_alloc_t *alloc);
__attribute__((weak)) bool           ig_input_file_drop(ig_ctx_t *ctx, ig_win_t win, float x, float y,
                                                        const char *const *paths, uint32_t count, uint64_t time_ms);
__attribute__((weak)) void           ig_doc_set_preedit(ig_ctx_t *ctx, ig_doc_t doc, const char *utf8, uint32_t cursor_byte);
#define IG_WL_HAS_FN(fn) ((fn) != NULL)
#else
#define IG_WL_HAS_FN(fn) (1)
#endif

extern uint32_t g_ig_image_hooks_registered;
extern uint32_t g_ig_runtime_glsl_registered;

#include "cursor-shape-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "text-input-unstable-v3-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "xdg-shell-client-protocol.h"
#include "xdg-decoration-unstable-v1-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "ext-session-lock-v1-client-protocol.h"
#include "linux-dmabuf-v1-client-protocol.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#ifndef IG_NO_CTL
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#endif
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

/* ==================== Monotonic Clock & Helpers ==================== */

static uint64_t wl_now_ms(void *ud) {
    const ig_wl_backend_t *be = (const ig_wl_backend_t *)ud;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t base = (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
    return base + (be ? be->sim_clock_offset_ms : 0u);
}

static double wl_now_ms_f64(void *ud) {
    const ig_wl_backend_t *be = (const ig_wl_backend_t *)ud;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double base = (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
    return base + (be ? (double)be->sim_clock_offset_ms : 0.0);
}

static bool wl_now_wall_clock(void *ud, int64_t *out_epoch_ms, int32_t *out_utc_offset_min) {
    (void)ud;
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return false;
    if (out_epoch_ms) {
        *out_epoch_ms = (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
    }
    if (out_utc_offset_min) {
        time_t sec = ts.tv_sec;
        struct tm lt, gt;
        if (localtime_r(&sec, &lt) && gmtime_r(&sec, &gt)) {
            int32_t day_diff = (int32_t)(lt.tm_yday - gt.tm_yday);
            if (lt.tm_year > gt.tm_year) day_diff = 1;
            else if (lt.tm_year < gt.tm_year) day_diff = -1;
            *out_utc_offset_min = day_diff * 1440 + (lt.tm_hour - gt.tm_hour) * 60 + (lt.tm_min - gt.tm_min);
        } else {
            *out_utc_offset_min = 0;
        }
    }
    return true;
}

static ig_wl_win_t *find_win_by_handle(ig_wl_backend_t *be, ig_win_t h) {
    if (!be || ig_win_is_null(h)) return NULL;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && ig_win_eq(be->wins[i].handle, h)) {
            return &be->wins[i];
        }
    }
    return NULL;
}

static ig_wl_win_t *find_win_by_surface(ig_wl_backend_t *be, struct wl_surface *surf) {
    if (!be || !surf) return NULL;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].wl_surf == surf) {
            return &be->wins[i];
        }
    }
    return NULL;
}

static ig_wl_dismiss_backdrop_t *find_dismiss_by_surface(ig_wl_backend_t *be, struct wl_surface *surf) {
    if (!be || !surf) return NULL;
    for (ig_wl_dismiss_backdrop_t *cur = be->dismiss_backdrops; cur; cur = cur->next) {
        if (cur->active && cur->wl_surf == surf) return cur;
    }
    return NULL;
}

static uint32_t wl_kb_mode_for_protocol(const ig_wl_backend_t *be, ig_wl_kb_mode_t mode) {
    switch (mode) {
        case IG_WL_KB_EXCLUSIVE:
            return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
        case IG_WL_KB_ON_DEMAND:
            if (be && be->layer_shell_ver >= 4u) {
                return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND;
            }
            return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
        case IG_WL_KB_NONE:
        default:
            return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
    }
}

static void wl_copy_cstr(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static uint32_t cursor_to_wp_shape(ig_cursor_t c) {
    switch (c) {
        case IG_CURSOR_POINTER:     return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
        case IG_CURSOR_TEXT:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
        case IG_CURSOR_MOVE:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE;
        case IG_CURSOR_EW_RESIZE:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE;
        case IG_CURSOR_NS_RESIZE:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE;
        case IG_CURSOR_GRAB:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB;
        case IG_CURSOR_GRABBING:    return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING;
        case IG_CURSOR_NOT_ALLOWED: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED;
        case IG_CURSOR_CROSSHAIR:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR;
        case IG_CURSOR_INHERIT:
        case IG_CURSOR_DEFAULT:
        default:                     return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
    }
}

static void wl_sync_cursor(ig_wl_backend_t *be) {
    if (!be || !be->cursor_dev || !be->ctx || ig_win_is_null(be->ptr_win) || be->ptr_enter_serial == 0u) return;
    ig_cursor_t cur = ig_effective_cursor(be->ctx);
    uint32_t want = cursor_to_wp_shape(cur);
    if (want != be->cur_cursor_shape) {
        wp_cursor_shape_device_v1_set_shape(be->cursor_dev, be->ptr_enter_serial, want);
        be->cur_cursor_shape = want;
    }
}

static uint32_t evdev_to_ig_key(const ig_wl_backend_t *be, uint32_t evdev) {
    switch (evdev) {
        case KEY_TAB:       return IG_KEY_TAB;
        case KEY_ENTER:
        case KEY_KPENTER:   return IG_KEY_ENTER;
        case KEY_ESC:       return IG_KEY_ESCAPE;
        case KEY_SPACE:     return IG_KEY_SPACE;
        case KEY_BACKSPACE: return IG_KEY_BACKSPACE;
        case KEY_DELETE:    return IG_KEY_DELETE;
        case KEY_LEFT:      return IG_KEY_LEFT;
        case KEY_RIGHT:     return IG_KEY_RIGHT;
        case KEY_UP:        return IG_KEY_UP;
        case KEY_DOWN:      return IG_KEY_DOWN;
        case KEY_HOME:      return IG_KEY_HOME;
        case KEY_END:       return IG_KEY_END;
        case KEY_PAGEUP:    return IG_KEY_PAGE_UP;
        case KEY_PAGEDOWN:  return IG_KEY_PAGE_DOWN;
        case KEY_KPPLUS:    return IG_KEY_PLUS;
        case KEY_KPMINUS:   return IG_KEY_MINUS;
        case KEY_KP0:       return IG_KEY_0;
        case KEY_F2:        return IG_KEY_F2;
        case KEY_F3:        return IG_KEY_F3;
        case KEY_F10:       return IG_KEY_F10;
        default: break;
    }
    if (be && be->xkb_state) {
        xkb_keysym_t sym = xkb_state_key_get_one_sym(be->xkb_state, evdev + 8u);
        uint32_t cp = xkb_keysym_to_utf32(sym);
        if (cp >= 0x20u && cp != 0x7Fu) {
            if (cp == '+' || cp == '=') return IG_KEY_PLUS;
            if (cp == '-')              return IG_KEY_MINUS;
            if (cp == '0')              return IG_KEY_0;
            return IG_KEY_CHAR + cp;
        }
        /* When Ctrl is held, recover base layout keysym for portable Ctrl+A/C/V/Z/K/J/I chords */
        if (be->xkb_keymap) {
            const xkb_keysym_t *syms = NULL;
            int n = xkb_keymap_key_get_syms_by_level(be->xkb_keymap, evdev + 8u, 0u, 0u, &syms);
            if (n > 0 && syms) {
                uint32_t bcp = xkb_keysym_to_utf32(syms[0]);
                if (bcp >= 0x20u && bcp != 0x7Fu) {
                    if (bcp == '+' || bcp == '=') return IG_KEY_PLUS;
                    if (bcp == '-')               return IG_KEY_MINUS;
                    if (bcp == '0')               return IG_KEY_0;
                    return IG_KEY_CHAR + bcp;
                }
            }
        }
    }
    if (evdev == KEY_EQUAL) return IG_KEY_PLUS;
    if (evdev == KEY_MINUS) return IG_KEY_MINUS;
    if (evdev == KEY_0)     return IG_KEY_0;
    return IG_KEY_NONE;
}

/* ==================== Key Repeat Timer ==================== */

static void repeat_disarm(ig_wl_backend_t *be) {
    if (!be) return;
    be->repeat_active = false;
    be->repeat_keycode = 0u;
    if (be->repeat_fd >= 0) {
        struct itimerspec off = { 0 };
        (void)timerfd_settime(be->repeat_fd, 0, &off, NULL);
    }
}

static void repeat_arm(ig_wl_backend_t *be, uint32_t keycode) {
    if (!be || be->repeat_fd < 0 || be->repeat_rate <= 0 || keycode == KEY_ESC) return;
    if (be->xkb_keymap && !xkb_keymap_key_repeats(be->xkb_keymap, keycode + 8u)) return;
    int32_t delay_ms = be->repeat_delay > 0 ? be->repeat_delay : 400;
    long interval_ns = 1000000000L / (long)be->repeat_rate;
    if (interval_ns < 5000000L) interval_ns = 5000000L;
    struct itimerspec its = {
        .it_value    = { .tv_sec = delay_ms / 1000, .tv_nsec = (delay_ms % 1000) * 1000000L },
        .it_interval = { .tv_sec = interval_ns / 1000000000L, .tv_nsec = interval_ns % 1000000000L },
    };
    if (timerfd_settime(be->repeat_fd, 0, &its, NULL) == 0) {
        be->repeat_keycode = keycode;
        be->repeat_active = true;
    }
}

static void dispatch_key_to_ctx(ig_wl_backend_t *be, uint32_t keycode, bool pressed) {
    if (!be || !be->ctx) return;
    ig_win_t win = !ig_win_is_null(be->kbd_win) ? be->kbd_win : be->primary_win;
    uint32_t key = evdev_to_ig_key(be, keycode);
    uint64_t now = wl_now_ms(be);

    /* Built-in runtime zoom shortcuts (Ctrl++, Ctrl+-, Ctrl+0) — resolves ISS-001 */
    if (pressed && (be->mods & IG_MOD_CTRL) != 0u) {
        const ig_theme_t *th = ig_ctx_theme(be->ctx);
        float z = th ? th->zoom : 1.0f;
        if (key == IG_KEY_PLUS) {
            ig_theme_set_zoom(be->ctx, ig_clampf(z + 0.10f, 0.6f, 2.2f));
            return;
        } else if (key == IG_KEY_MINUS) {
            ig_theme_set_zoom(be->ctx, ig_clampf(z - 0.10f, 0.6f, 2.2f));
            return;
        } else if (key == IG_KEY_0) {
            ig_theme_set_zoom(be->ctx, 1.0f);
            return;
        }
    }

    char utf8[32] = { 0 };
    bool has_utf8 = false;
    if (be->xkb_state) {
        int n = xkb_state_key_get_utf8(be->xkb_state, keycode + 8u, utf8, sizeof(utf8));
        if (n > 0 && (unsigned char)utf8[0] >= 0x20u && (unsigned char)utf8[0] != 0x7Fu) {
            has_utf8 = true;
        } else {
            utf8[0] = '\0';
        }
    }
    ig_input_key_ex(be->ctx, win, key, be->mods, pressed, has_utf8 ? utf8 : NULL, now);
    if (pressed && has_utf8 && (be->mods & (IG_MOD_CTRL | IG_MOD_ALT | IG_MOD_SUPER)) == 0u) {
        ig_input_text(be->ctx, win, utf8, now);
    }
}

/* ==================== Wayland Input, Clipboard & IME Listeners ==================== */

static void wl_reset_wheel_frame(ig_wl_backend_t *be) {
    if (!be) return;
    be->wheel_dx          = 0.0f;
    be->wheel_dy          = 0.0f;
    be->wheel_disc_x      = 0;
    be->wheel_disc_y      = 0;
    be->wheel_v120_x      = 0;
    be->wheel_v120_y      = 0;
    be->wheel_source      = 0u;
    be->wheel_has_source  = false;
    be->wheel_has_v120    = false;
    be->wheel_has_pending = false;
}

static bool wl_win_has_active_child_popup(const ig_wl_backend_t *be, ig_win_t parent_win) {
    if (!be || ig_win_is_null(parent_win)) return false;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].is_popup && !be->wins[i].close_requested &&
            ig_win_eq(be->wins[i].parent_handle, parent_win)) {
            return true;
        }
    }
    return false;
}

static void wl_cancel_pointer_for_win(ig_wl_backend_t *be, ig_win_t win) {
    if (!be || !be->ctx || ig_win_is_null(win)) return;
    bool owns_press = (be->ptr_pressed_mask != 0u && ig_win_eq(be->ptr_press_win, win));
    ig_node_t cap = ig_pointer_captured_node(be->ctx);
    bool owns_cap = (!ig_node_is_null(cap) && ig_win_eq(ig_node_window(be->ctx, cap), win));
    bool may_own_drag = ig_is_dragging(be->ctx) &&
                        (owns_press || owns_cap || ig_win_eq(be->ptr_win, win) || ig_win_is_null(be->ptr_press_win));
    if (!owns_press && !owns_cap && !may_own_drag) return;
    if (owns_press) {
        be->ptr_pressed_mask = 0u;
        be->ptr_press_win    = IG_WIN_NULL;
    }
    ig_input_pointer_cancel(be->ctx, win);
}

static void wl_flush_pending_motion(ig_wl_backend_t *be) {
    if (!be || !be->ptr_motion_pending) return;
    be->ptr_motion_pending = false;
    if (!ig_win_is_null(be->ptr_win) && be->ctx) {
        ig_input_pointer_move(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, wl_now_ms(be));
        wl_sync_cursor(be);
    }
}

static void ptr_enter(void *data, struct wl_pointer *p, uint32_t serial,
                      struct wl_surface *surf, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    be->ptr_enter_serial = serial;
    be->last_input_serial = serial;
    be->cur_cursor_shape = 0u;
    be->ptr_motion_pending = false;
    be->ptr_dismiss = NULL;
    ig_wl_win_t *w = find_win_by_surface(be, surf);
    if (!w) {
        be->ptr_win = IG_WIN_NULL;
        be->ptr_dismiss = find_dismiss_by_surface(be, surf);
        if (be->ptr_dismiss && be->cursor_dev) {
            wp_cursor_shape_device_v1_set_shape(be->cursor_dev, serial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
            be->cur_cursor_shape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
        }
        return;
    }
    be->ptr_win = w->handle;
    be->ptr_x = (float)wl_fixed_to_double(sx);
    be->ptr_y = (float)wl_fixed_to_double(sy);
    ig_input_pointer_move(be->ctx, w->handle, be->ptr_x, be->ptr_y, wl_now_ms(be));
    wl_sync_cursor(be);
}

static void ptr_leave(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *surf) {
    (void)p; (void)serial;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    ig_win_t prev_win = be->ptr_win;
    be->ptr_motion_pending = false;
    be->ptr_win = IG_WIN_NULL;
    wl_reset_wheel_frame(be);
    if (be->ptr_dismiss && (!surf || be->ptr_dismiss->wl_surf == surf)) {
        be->ptr_dismiss = NULL;
    }
    be->cur_cursor_shape = 0u;
    if (be->ctx && !ig_win_is_null(prev_win)) {
        ig_input_pointer_leave(be->ctx, prev_win, wl_now_ms(be));
    }
}

static void ptr_motion(void *data, struct wl_pointer *p, uint32_t t, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    be->ptr_x = (float)wl_fixed_to_double(sx);
    be->ptr_y = (float)wl_fixed_to_double(sy);
    if (!ig_win_is_null(be->ptr_win)) {
        /* Coalesce 1000Hz pointer bursts; flushed before button/wheel/key or end of dispatch batch */
        be->ptr_motion_pending = true;
    }
}

static void ptr_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t t,
                       uint32_t btn, uint32_t state) {
    (void)p; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    wl_flush_pending_motion(be);
    be->last_input_serial = serial;
    if (be->ptr_dismiss) {
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
            ig_wl_dismiss_backdrop_t *bd = be->ptr_dismiss;
            if (bd->creating) {
                bd->active = false;
                return;
            }
            ig_wl_dismiss_fn fn = bd->on_dismiss;
            void *ud = bd->ud;
            if (fn) fn(be, bd, ud);
        }
        return;
    }
    if (ig_win_is_null(be->ptr_win)) return;
    uint8_t b = IG_MOUSE_LEFT;
    if (btn == BTN_MIDDLE)                              b = IG_MOUSE_MIDDLE;
    else if (btn == BTN_RIGHT)                          b = IG_MOUSE_RIGHT;
    else if (btn == BTN_SIDE  || btn == BTN_BACK)       b = IG_MOUSE_BACK;
    else if (btn == BTN_EXTRA || btn == BTN_FORWARD)    b = IG_MOUSE_FORWARD;
    uint64_t now = wl_now_ms(be);
    ig_input_set_mods(be->ctx, be->mods);
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        if (be->ptr_pressed_mask == 0u || ig_win_is_null(be->ptr_press_win)) {
            be->ptr_press_win = be->ptr_win;
        }
        be->ptr_pressed_mask |= (1u << b);
        ig_input_pointer_down(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, b, now);
        if (b == IG_MOUSE_RIGHT) {
            (void)ig_input_context_menu(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, be->mods, now);
        }
    } else {
        be->ptr_pressed_mask &= ~(1u << b);
        if (be->ptr_pressed_mask == 0u) {
            be->ptr_press_win = IG_WIN_NULL;
        }
        ig_input_pointer_up(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, b, now);
    }
    wl_sync_cursor(be);
}

static void ptr_axis(void *data, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t val) {
    (void)p; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (ig_win_is_null(be->ptr_win)) return;
    float v = (float)wl_fixed_to_double(val);
    if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) be->wheel_dx += v;
    else if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) be->wheel_dy += v;
    be->wheel_has_pending = true;
}

static void ptr_axis_src(void *data, struct wl_pointer *p, uint32_t s) {
    (void)p;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (ig_win_is_null(be->ptr_win)) return;
    be->wheel_source = s;
    be->wheel_has_source = true;
}

static void ptr_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {
    (void)d; (void)p; (void)t; (void)a;
}

static void ptr_axis_disc(void *data, struct wl_pointer *p, uint32_t axis, int32_t steps) {
    (void)p;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (ig_win_is_null(be->ptr_win)) return;
    if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) be->wheel_disc_x += steps;
    else if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) be->wheel_disc_y += steps;
    be->wheel_has_pending = true;
}

#ifdef WL_POINTER_AXIS_VALUE120_SINCE_VERSION
static void ptr_axis_value120(void *data, struct wl_pointer *p, uint32_t axis, int32_t value120) {
    (void)p;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (ig_win_is_null(be->ptr_win)) return;
    if (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) be->wheel_v120_x += value120;
    else if (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) be->wheel_v120_y += value120;
    be->wheel_has_v120 = true;
    be->wheel_has_pending = true;
}
#endif

static void ptr_frame(void *data, struct wl_pointer *p) {
    (void)p;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be->wheel_has_pending || ig_win_is_null(be->ptr_win)) {
        wl_reset_wheel_frame(be);
        return;
    }
    wl_flush_pending_motion(be);

    const ig_tokens_t *tok = ig_ctx_tokens(be->ctx);
    float rem_scale = (tok && tok->rem_px > 1.0f) ? (tok->rem_px / 14.0f) : 1.0f;

    int32_t v120_x = be->wheel_has_v120 ? be->wheel_v120_x : (be->wheel_disc_x * 120);
    int32_t v120_y = be->wheel_has_v120 ? be->wheel_v120_y : (be->wheel_disc_y * 120);

    ig_wheel_source_t src = IG_WHEEL_CONTINUOUS;
    if (be->wheel_has_source) {
        if (be->wheel_source == WL_POINTER_AXIS_SOURCE_WHEEL
#ifdef WL_POINTER_AXIS_SOURCE_WHEEL_TILT
            || be->wheel_source == WL_POINTER_AXIS_SOURCE_WHEEL_TILT
#endif
        ) {
            src = IG_WHEEL_MOUSE;
        } else if (be->wheel_source == WL_POINTER_AXIS_SOURCE_FINGER) {
            src = IG_WHEEL_TOUCHPAD;
        } else {
            src = IG_WHEEL_CONTINUOUS;
        }
    } else if (v120_x != 0 || v120_y != 0) {
        src = IG_WHEEL_MOUSE;
    }

    bool is_discrete = (v120_x != 0 || v120_y != 0) || (src == IG_WHEEL_MOUSE);

    float wx = 0.0f, wy = 0.0f;
    if (is_discrete) {
        /* Natural desktop mouse-wheel speed (~90px per notch scaled by rem) + 144Hz smooth easing */
        wx = (v120_x != 0) ? (((float)v120_x / 120.0f) * 90.0f * rem_scale)
                           : (be->wheel_dx * 6.0f * rem_scale);
        wy = (v120_y != 0) ? (((float)v120_y / 120.0f) * 90.0f * rem_scale)
                           : (be->wheel_dy * 6.0f * rem_scale);
    } else {
        /* Touchpad / continuous: 1:1 immediate responsive tracking with zero smoothing lag */
        wx = be->wheel_dx;
        wy = be->wheel_dy;
    }

    /* Shift + vertical wheel maps seamlessly to horizontal scroll */
    if ((be->mods & IG_MOD_SHIFT) != 0u && fabsf(wy) > 0.01f && fabsf(wx) < 0.01f) {
        wx = wy;
        wy = 0.0f;
        v120_x = v120_y;
        v120_y = 0;
    }

    wl_reset_wheel_frame(be);

    if (fabsf(wx) > 1e-4f || fabsf(wy) > 1e-4f || v120_x != 0 || v120_y != 0) {
        ig_input_wheel_v120(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y,
                            wx, wy, v120_x, v120_y, src, is_discrete, wl_now_ms(be));
    }
}

static const struct wl_pointer_listener k_ptr_l = {
    .enter = ptr_enter, .leave = ptr_leave, .motion = ptr_motion, .button = ptr_button,
    .axis = ptr_axis, .frame = ptr_frame, .axis_source = ptr_axis_src,
    .axis_stop = ptr_axis_stop, .axis_discrete = ptr_axis_disc,
#ifdef WL_POINTER_AXIS_VALUE120_SINCE_VERSION
    .axis_value120 = ptr_axis_value120,
#endif
};

static void kbd_keymap(void *data, struct wl_keyboard *k, uint32_t fmt, int32_t fd, uint32_t sz) {
    (void)k;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (fmt != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || sz == 0u) { close(fd); return; }
    char *map = (char *)mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) return;
    if (!be->xkb_ctx) be->xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (be->xkb_state)  { xkb_state_unref(be->xkb_state);   be->xkb_state = NULL; }
    if (be->xkb_keymap) { xkb_keymap_unref(be->xkb_keymap); be->xkb_keymap = NULL; }
    if (be->xkb_ctx) {
        be->xkb_keymap = xkb_keymap_new_from_string(be->xkb_ctx, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
        if (be->xkb_keymap) be->xkb_state = xkb_state_new(be->xkb_keymap);
    }
    munmap(map, sz);
}

static void wl_ime_sync(ig_wl_backend_t *be);
static void wl_ime_on_kbd_leave(ig_wl_backend_t *be, ig_win_t prev_kbd_win);
static void wl_ime_on_win_destroy(ig_wl_backend_t *be, ig_win_t win);

static void kbd_enter(void *data, struct wl_keyboard *k, uint32_t serial,
                      struct wl_surface *surf, struct wl_array *keys) {
    (void)k; (void)keys;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    be->last_input_serial = serial;
    ig_wl_win_t *w = find_win_by_surface(be, surf);
    be->kbd_win = w ? w->handle : IG_WIN_NULL;
    wl_ime_sync(be);
}

static void kbd_leave(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *surf) {
    (void)k; (void)serial;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    ig_wl_win_t *sw = find_win_by_surface(be, surf);
    ig_win_t prev_win = sw ? sw->handle : be->kbd_win;
    ig_win_t prev_kbd = be->kbd_win;
    repeat_disarm(be);
    be->kbd_win = IG_WIN_NULL;
    be->mods = 0u;
    wl_ime_on_kbd_leave(be, prev_kbd);
    if (be->ctx) {
        ig_input_set_mods(be->ctx, 0u);
        if (!ig_win_is_null(prev_win) && !wl_win_has_active_child_popup(be, prev_win)) {
            wl_cancel_pointer_for_win(be, prev_win);
        }
    }
}

static void kbd_key(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t t,
                    uint32_t key, uint32_t state) {
    (void)k; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    wl_flush_pending_motion(be);
    be->last_input_serial = serial;
    bool pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
    if (pressed) repeat_arm(be, key);
    else if (be->repeat_active && be->repeat_keycode == key) repeat_disarm(be);
    dispatch_key_to_ctx(be, key, pressed);
    wl_sync_cursor(be);
}

static void kbd_mods(void *data, struct wl_keyboard *k, uint32_t serial,
                     uint32_t dep, uint32_t lat, uint32_t lck, uint32_t grp) {
    (void)k; (void)serial;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be->xkb_state) return;
    xkb_state_update_mask(be->xkb_state, dep, lat, lck, 0u, 0u, grp);
    uint32_t m = 0u;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) m |= IG_MOD_SHIFT;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_CTRL,  XKB_STATE_MODS_EFFECTIVE) > 0) m |= IG_MOD_CTRL;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_ALT,   XKB_STATE_MODS_EFFECTIVE) > 0) m |= IG_MOD_ALT;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_LOGO,  XKB_STATE_MODS_EFFECTIVE) > 0) m |= IG_MOD_SUPER;
    be->mods = m;
    if (be->ctx) ig_input_set_mods(be->ctx, m);
}

static void kbd_repeat_info(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay) {
    (void)k;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    be->repeat_rate  = rate;
    be->repeat_delay = delay;
}

static const struct wl_keyboard_listener k_kbd_l = {
    .keymap = kbd_keymap, .enter = kbd_enter, .leave = kbd_leave,
    .key = kbd_key, .modifiers = kbd_mods, .repeat_info = kbd_repeat_info,
};

#define IG_WL_MAX_TOUCH_POINTS 16u

typedef struct {
    bool      active;
    int32_t   id;
    ig_win_t win;
    float     x;
    float     y;
} wl_touch_pt_t;

typedef struct wl_touch_state {
    ig_wl_backend_t      *be;
    struct wl_touch       *touch;
    wl_touch_pt_t          pts[IG_WL_MAX_TOUCH_POINTS];
    struct wl_touch_state *next;
} wl_touch_state_t;

static wl_touch_state_t *g_wl_touch_states = NULL;

static wl_touch_state_t *wl_touch_state_find(ig_wl_backend_t *be) {
    for (wl_touch_state_t *cur = g_wl_touch_states; cur; cur = cur->next) {
        if (cur->be == be) return cur;
    }
    return NULL;
}

static wl_touch_state_t *wl_touch_state_get_or_create(ig_wl_backend_t *be) {
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (st) return st;
    st = (wl_touch_state_t *)calloc(1u, sizeof(wl_touch_state_t));
    if (!st) return NULL;
    st->be = be;
    st->next = g_wl_touch_states;
    g_wl_touch_states = st;
    return st;
}

static void wl_touch_state_clear_win(ig_wl_backend_t *be, ig_win_t win) {
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (!st) return;
    for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
        if (st->pts[i].active && ig_win_eq(st->pts[i].win, win)) {
            st->pts[i].active = false;
            st->pts[i].win = IG_WIN_NULL;
        }
    }
}

static void wl_touch_state_release_device(ig_wl_backend_t *be) {
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (!st) return;
    uint64_t now = wl_now_ms(be);
    for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
        if (st->pts[i].active) {
            ig_win_t tw = st->pts[i].win;
            int32_t tid = st->pts[i].id;
            st->pts[i].active = false;
            st->pts[i].win = IG_WIN_NULL;
            if (be && be->ctx && !ig_win_is_null(tw)) {
                ig_input_touch_cancel(be->ctx, tw, tid, now);
            }
        }
    }
    if (st->touch) {
        wl_touch_destroy(st->touch);
        st->touch = NULL;
    }
}

static void wl_touch_state_destroy_for(ig_wl_backend_t *be) {
    wl_touch_state_t **pp = &g_wl_touch_states;
    while (*pp) {
        wl_touch_state_t *cur = *pp;
        if (cur->be == be) {
            *pp = cur->next;
            if (cur->touch) wl_touch_destroy(cur->touch);
            free(cur);
            return;
        }
        pp = &cur->next;
    }
}

static void touch_down(void *data, struct wl_touch *touch, uint32_t serial, uint32_t t,
                       struct wl_surface *surf, int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
    (void)touch; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->ctx) return;
    wl_flush_pending_motion(be);
    be->last_input_serial = serial;
    ig_wl_win_t *w = find_win_by_surface(be, surf);
    if (!w) {
        ig_wl_dismiss_backdrop_t *bd = find_dismiss_by_surface(be, surf);
        if (bd && bd->on_dismiss) {
            ig_wl_dismiss_fn fn = bd->on_dismiss;
            void *ud = bd->ud;
            fn(be, bd, ud);
        }
        return;
    }
    float x = (float)wl_fixed_to_double(sx);
    float y = (float)wl_fixed_to_double(sy);
    wl_touch_state_t *st = wl_touch_state_get_or_create(be);
    if (st) {
        wl_touch_pt_t *slot = NULL;
        for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
            if (st->pts[i].active && st->pts[i].id == id) { slot = &st->pts[i]; break; }
            if (!st->pts[i].active && !slot) slot = &st->pts[i];
        }
        if (slot) {
            slot->active = true;
            slot->id = id;
            slot->win = w->handle;
            slot->x = x;
            slot->y = y;
        }
    }
    ig_input_touch_down(be->ctx, w->handle, id, x, y, wl_now_ms(be));
}

static void touch_up(void *data, struct wl_touch *touch, uint32_t serial, uint32_t t, int32_t id) {
    (void)touch; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->ctx) return;
    be->last_input_serial = serial;
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (!st) return;
    for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
        if (st->pts[i].active && st->pts[i].id == id) {
            ig_win_t tw = st->pts[i].win;
            float x = st->pts[i].x;
            float y = st->pts[i].y;
            st->pts[i].active = false;
            st->pts[i].win = IG_WIN_NULL;
            if (!ig_win_is_null(tw)) {
                ig_input_touch_up(be->ctx, tw, id, x, y, wl_now_ms(be));
            }
            return;
        }
    }
}

static void touch_motion(void *data, struct wl_touch *touch, uint32_t t,
                         int32_t id, wl_fixed_t sx, wl_fixed_t sy) {
    (void)touch; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->ctx) return;
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (!st) return;
    float x = (float)wl_fixed_to_double(sx);
    float y = (float)wl_fixed_to_double(sy);
    for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
        if (st->pts[i].active && st->pts[i].id == id) {
            st->pts[i].x = x;
            st->pts[i].y = y;
            if (!ig_win_is_null(st->pts[i].win)) {
                ig_input_touch_move(be->ctx, st->pts[i].win, id, x, y, wl_now_ms(be));
            }
            return;
        }
    }
}

static void touch_frame(void *data, struct wl_touch *touch) { (void)data; (void)touch; }

static void touch_cancel(void *data, struct wl_touch *touch) {
    (void)touch;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->ctx) return;
    wl_touch_state_t *st = wl_touch_state_find(be);
    if (!st) return;
    uint64_t now = wl_now_ms(be);
    for (uint32_t i = 0u; i < IG_WL_MAX_TOUCH_POINTS; i++) {
        if (st->pts[i].active) {
            ig_win_t tw = st->pts[i].win;
            int32_t tid = st->pts[i].id;
            st->pts[i].active = false;
            st->pts[i].win = IG_WIN_NULL;
            if (!ig_win_is_null(tw)) {
                ig_input_touch_cancel(be->ctx, tw, tid, now);
            }
        }
    }
}

static void touch_shape(void *d, struct wl_touch *touch, int32_t id, wl_fixed_t maj, wl_fixed_t min) {
    (void)d; (void)touch; (void)id; (void)maj; (void)min;
}
static void touch_orientation(void *d, struct wl_touch *touch, int32_t id, wl_fixed_t ori) {
    (void)d; (void)touch; (void)id; (void)ori;
}

static const struct wl_touch_listener k_touch_l = {
    .down = touch_down, .up = touch_up, .motion = touch_motion,
    .frame = touch_frame, .cancel = touch_cancel,
    .shape = touch_shape, .orientation = touch_orientation,
};

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !be->ptr) {
        be->ptr = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(be->ptr, &k_ptr_l, be);
        if (be->cursor_mgr && !be->cursor_dev) {
            be->cursor_dev = wp_cursor_shape_manager_v1_get_pointer(be->cursor_mgr, be->ptr);
        }
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && be->ptr) {
        wl_reset_wheel_frame(be);
        be->ptr_pressed_mask = 0u;
        be->ptr_press_win    = IG_WIN_NULL;
        if (be->ctx) {
            ig_input_pointer_cancel(be->ctx, IG_WIN_NULL);
        }
        if (be->cursor_dev) {
            wp_cursor_shape_device_v1_destroy(be->cursor_dev);
            be->cursor_dev = NULL;
        }
        wl_pointer_destroy(be->ptr);
        be->ptr = NULL;
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !be->kbd) {
        be->kbd = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(be->kbd, &k_kbd_l, be);
    }
    if (caps & WL_SEAT_CAPABILITY_TOUCH) {
        wl_touch_state_t *tst = wl_touch_state_get_or_create(be);
        if (tst && !tst->touch) {
            tst->touch = wl_seat_get_touch(seat);
            if (tst->touch) wl_touch_add_listener(tst->touch, &k_touch_l, be);
        }
    } else {
        wl_touch_state_release_device(be);
    }
}
static void seat_name(void *d, struct wl_seat *s, const char *n) { (void)d; (void)s; (void)n; }
static const struct wl_seat_listener k_seat_l = { .capabilities = seat_caps, .name = seat_name };

static void xdg_wm_ping(void *d, struct xdg_wm_base *wm, uint32_t serial) {
    (void)d;
    xdg_wm_base_pong(wm, serial);
}
static const struct xdg_wm_base_listener k_xdg_wm_l = { .ping = xdg_wm_ping };

/* Clipboard & DnD Data Offers (per-offer MIME tracking + zero proxy leaks) */
typedef struct wl_offer_node {
    struct wl_data_offer *offer;
    ig_wl_backend_t     *be;
    bool                  has_utf8;
    bool                  has_plain;
    bool                  has_uri_list;
    bool                  is_dnd;
    bool                  in_transfer;
    struct wl_offer_node *next;
} wl_offer_node_t;

typedef struct wl_dnd_xfer {
    ig_wl_backend_t      *be;
    struct wl_data_offer *offer;
    ig_win_t              win;
    float                 x;
    float                 y;
    int                   fd;
    char                 *buf;
    size_t                len;
    size_t                cap;
    struct wl_dnd_xfer   *next;
} wl_dnd_xfer_t;

static wl_offer_node_t *g_wl_offers = NULL;
static wl_dnd_xfer_t   *g_wl_dnd_xfers = NULL;

static wl_offer_node_t *wl_offer_find(struct wl_data_offer *o) {
    for (wl_offer_node_t *cur = g_wl_offers; cur; cur = cur->next) {
        if (cur->offer == o) return cur;
    }
    return NULL;
}

static void wl_offer_destroy_tracked(struct wl_data_offer *o) {
    if (!o) return;
    wl_offer_node_t **pp = &g_wl_offers;
    while (*pp) {
        if ((*pp)->offer == o) {
            wl_offer_node_t *dead = *pp;
            *pp = dead->next;
            free(dead);
            break;
        }
        pp = &(*pp)->next;
    }
    wl_data_offer_destroy(o);
}

static void wl_offers_destroy_dnd_for(ig_wl_backend_t *be, struct wl_data_offer *keep) {
    wl_offer_node_t **pp = &g_wl_offers;
    while (*pp) {
        wl_offer_node_t *cur = *pp;
        if (cur->be == be && cur->is_dnd && !cur->in_transfer && cur->offer != keep) {
            *pp = cur->next;
            wl_data_offer_destroy(cur->offer);
            free(cur);
        } else {
            pp = &cur->next;
        }
    }
}

static void wl_dnd_xfers_destroy_for(ig_wl_backend_t *be) {
    wl_dnd_xfer_t **pp = &g_wl_dnd_xfers;
    while (*pp) {
        wl_dnd_xfer_t *cur = *pp;
        if (cur->be == be) {
            *pp = cur->next;
            if (cur->fd >= 0) {
                ig_wl_backend_remove_fd(be, cur->fd);
                close(cur->fd);
            }
            free(cur->buf);
            free(cur);
        } else {
            pp = &cur->next;
        }
    }
}

static void wl_dnd_xfer_finish(wl_dnd_xfer_t *x, bool dispatch_drop) {
    if (!x) return;
    ig_wl_backend_t *be = x->be;
    if (x->fd >= 0) {
        ig_wl_backend_remove_fd(be, x->fd);
        close(x->fd);
        x->fd = -1;
    }
    wl_dnd_xfer_t **pp = &g_wl_dnd_xfers;
    while (*pp) {
        if (*pp == x) { *pp = x->next; break; }
        pp = &(*pp)->next;
    }
    if (x->offer) {
        if (wl_data_offer_get_version(x->offer) >= 3u) {
            wl_data_offer_finish(x->offer);
        }
        wl_offer_destroy_tracked(x->offer);
        x->offer = NULL;
    }
    if (dispatch_drop && be && be->ctx && x->buf && x->len > 0u &&
        IG_WL_HAS_FN(ig_uri_list_parse) && IG_WL_HAS_FN(ig_uri_list_free) && IG_WL_HAS_FN(ig_input_file_drop)) {
        char **paths = NULL;
        uint32_t count = ig_uri_list_parse(x->buf, x->len, &paths, NULL);
        if (count > 0u && paths) {
            (void)ig_input_file_drop(be->ctx, x->win, x->x, x->y,
                                     (const char *const *)paths, count, wl_now_ms(be));
        }
        ig_uri_list_free(paths, count, NULL);
    }
    free(x->buf);
    free(x);
}

static void wl_dnd_pipe_cb(int fd, short revents, void *ud) {
    (void)fd;
    wl_dnd_xfer_t *x = (wl_dnd_xfer_t *)ud;
    if (!x) return;
    if ((revents & (POLLERR | POLLNVAL)) != 0) {
        wl_dnd_xfer_finish(x, false);
        return;
    }
    for (;;) {
        char chunk[4096];
        ssize_t nr = read(x->fd, chunk, sizeof(chunk));
        if (nr > 0) {
            if (x->len + (size_t)nr > 1024u * 1024u) {
                wl_dnd_xfer_finish(x, false);
                return;
            }
            if (x->len + (size_t)nr + 1u > x->cap) {
                size_t ncap = x->cap ? x->cap * 2u : 4096u;
                while (ncap < x->len + (size_t)nr + 1u) ncap *= 2u;
                char *nb = (char *)realloc(x->buf, ncap);
                if (!nb) {
                    wl_dnd_xfer_finish(x, false);
                    return;
                }
                x->buf = nb;
                x->cap = ncap;
            }
            memcpy(x->buf + x->len, chunk, (size_t)nr);
            x->len += (size_t)nr;
            x->buf[x->len] = '\0';
        } else if (nr == 0) {
            wl_dnd_xfer_finish(x, true);
            return;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        } else if (errno == EINTR) {
            continue;
        } else {
            wl_dnd_xfer_finish(x, false);
            return;
        }
    }
}

static void wl_offers_destroy_all_for(ig_wl_backend_t *be) {
    wl_offer_node_t **pp = &g_wl_offers;
    while (*pp) {
        wl_offer_node_t *cur = *pp;
        if (cur->be == be) {
            *pp = cur->next;
            wl_data_offer_destroy(cur->offer);
            free(cur);
        } else {
            pp = &cur->next;
        }
    }
    if (be) be->sel_offer = NULL;
}

static void offer_offer(void *d, struct wl_data_offer *o, const char *mime) {
    (void)o;
    wl_offer_node_t *st = (wl_offer_node_t *)d;
    if (!st || !mime) return;
    if (strcmp(mime, "text/plain;charset=utf-8") == 0) st->has_utf8     = true;
    else if (strcmp(mime, "text/plain") == 0)          st->has_plain    = true;
    else if (strcmp(mime, "text/uri-list") == 0)       st->has_uri_list = true;
}
static void offer_sa(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static void offer_a(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static const struct wl_data_offer_listener k_offer_l = { .offer = offer_offer, .source_actions = offer_sa, .action = offer_a };

static void ddev_offer(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)dd;
    if (!o) return;
    wl_offer_node_t *st = (wl_offer_node_t *)calloc(1u, sizeof(wl_offer_node_t));
    if (!st) {
        wl_data_offer_destroy(o);
        return;
    }
    st->offer = o;
    st->be    = (ig_wl_backend_t *)d;
    st->next  = g_wl_offers;
    g_wl_offers = st;
    wl_data_offer_add_listener(o, &k_offer_l, st);
}
static void ddev_enter(void *d, struct wl_data_device *dd, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *o) {
    (void)dd;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    wl_offers_destroy_dnd_for(be, o);
    be->dnd_offer        = o;
    be->dnd_serial       = s;
    be->dnd_x            = (float)wl_fixed_to_double(x);
    be->dnd_y            = (float)wl_fixed_to_double(y);
    be->dnd_has_uri_list = false;
    ig_wl_win_t *w = find_win_by_surface(be, sf);
    be->dnd_win = w ? w->handle : IG_WIN_NULL;
    if (o) {
        wl_offer_node_t *st = wl_offer_find(o);
        if (st) {
            st->is_dnd = true;
            be->dnd_has_uri_list = st->has_uri_list;
        }
        if (be->dnd_has_uri_list && !ig_win_is_null(be->dnd_win)) {
            wl_data_offer_accept(o, s, "text/uri-list");
            if (wl_data_offer_get_version(o) >= 3u) {
                wl_data_offer_set_actions(o, WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY,
                                          WL_DATA_DEVICE_MANAGER_DND_ACTION_COPY);
            }
        } else {
            wl_data_offer_accept(o, s, NULL);
        }
    }
}
static void ddev_leave(void *d, struct wl_data_device *dd) {
    (void)dd;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    be->dnd_offer        = NULL;
    be->dnd_win          = IG_WIN_NULL;
    be->dnd_has_uri_list = false;
    wl_offers_destroy_dnd_for(be, NULL);
}
static void ddev_motion(void *d, struct wl_data_device *dd, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)dd; (void)t;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    be->dnd_x = (float)wl_fixed_to_double(x);
    be->dnd_y = (float)wl_fixed_to_double(y);
    if (be->dnd_offer && be->dnd_has_uri_list && !ig_win_is_null(be->dnd_win)) {
        wl_data_offer_accept(be->dnd_offer, be->dnd_serial, "text/uri-list");
    }
}
static void ddev_drop(void *d, struct wl_data_device *dd) {
    (void)dd;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    struct wl_data_offer *o = be->dnd_offer;
    ig_win_t win = be->dnd_win;
    float dx = be->dnd_x;
    float dy = be->dnd_y;
    bool has_uris = be->dnd_has_uri_list;
    be->dnd_offer        = NULL;
    be->dnd_win          = IG_WIN_NULL;
    be->dnd_has_uri_list = false;

    if (!o || !has_uris || ig_win_is_null(win)) {
        wl_offers_destroy_dnd_for(be, NULL);
        return;
    }

    int pfd[2] = { -1, -1 };
    if (pipe(pfd) != 0) {
        wl_offers_destroy_dnd_for(be, NULL);
        return;
    }
    int fl0 = fcntl(pfd[0], F_GETFL, 0);
    if (fl0 >= 0) (void)fcntl(pfd[0], F_SETFL, fl0 | O_NONBLOCK);
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);

    wl_dnd_xfer_t *x = (wl_dnd_xfer_t *)calloc(1u, sizeof(wl_dnd_xfer_t));
    if (!x) {
        close(pfd[0]);
        close(pfd[1]);
        wl_offers_destroy_dnd_for(be, NULL);
        return;
    }
    x->be    = be;
    x->offer = o;
    x->win   = win;
    x->x     = dx;
    x->y     = dy;
    x->fd    = pfd[0];
    x->next  = g_wl_dnd_xfers;
    g_wl_dnd_xfers = x;

    wl_offer_node_t *st = wl_offer_find(o);
    if (st) st->in_transfer = true;

    wl_data_offer_receive(o, "text/uri-list", pfd[1]);
    close(pfd[1]);
    if (be->dpy) wl_display_flush(be->dpy);

    if (!ig_wl_backend_add_fd(be, x->fd, POLLIN, wl_dnd_pipe_cb, x)) {
        wl_dnd_xfer_finish(x, false);
    }
}
static void ddev_sel(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)dd;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    if (be->sel_offer && be->sel_offer != o) {
        wl_offer_destroy_tracked(be->sel_offer);
    }
    be->sel_offer = o;
    if (!o) {
        be->sel_has_utf8 = false;
    } else {
        wl_offer_node_t *st = wl_offer_find(o);
        be->sel_has_utf8 = st ? (st->has_utf8 || st->has_plain) : false;
        be->clip_override_active = false;
    }
}
static const struct wl_data_device_listener k_ddev_l = {
    .data_offer = ddev_offer, .enter = ddev_enter, .leave = ddev_leave,
    .motion = ddev_motion, .drop = ddev_drop, .selection = ddev_sel,
};

static void dsrc_target(void *d, struct wl_data_source *s, const char *m) { (void)d; (void)s; (void)m; }
static void dsrc_send(void *d, struct wl_data_source *s, const char *m, int32_t fd) {
    (void)s; (void)m;
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    size_t off = 0u;
    while (off < be->copy_len) {
        ssize_t nw = write(fd, be->copy_buf + off, be->copy_len - off);
        if (nw > 0) {
            off += (size_t)nw;
        } else if (nw < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(fd);
}
static void dsrc_cancel(void *d, struct wl_data_source *s) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)d;
    if (be->copy_src == s) be->copy_src = NULL;
    wl_data_source_destroy(s);
}
static const struct wl_data_source_listener k_dsrc_l = {
    .target = dsrc_target, .send = dsrc_send, .cancelled = dsrc_cancel,
};

/* ==================== wl_output v4 Monitor Tracking & Hotplug ==================== */

#include "ig_wayland_subpixel.h"

static void wl_output_recompute_logical(ig_wl_output_info_t *o) {
    if (!o) return;
    int32_t sc = o->scale > 0 ? o->scale : 1;
    bool rot = (o->transform == WL_OUTPUT_TRANSFORM_90 ||
                o->transform == WL_OUTPUT_TRANSFORM_270 ||
                o->transform == WL_OUTPUT_TRANSFORM_FLIPPED_90 ||
                o->transform == WL_OUTPUT_TRANSFORM_FLIPPED_270);
    int32_t rw = rot ? o->height : o->width;
    int32_t rh = rot ? o->width  : o->height;
    o->logical_w = rw > 0 ? (rw + sc - 1) / sc : 0;
    o->logical_h = rh > 0 ? (rh + sc - 1) / sc : 0;
}

struct ig_wl_session_lock_ops {
    void (*on_output_done)(ig_wl_backend_t *be, const ig_wl_output_info_t *out);
    void (*on_output_removed)(ig_wl_backend_t *be, uint32_t global_name, const ig_wl_output_info_t *snap);
    bool (*on_win_create)(ig_wl_backend_t *be, ig_wl_win_t *slot, const ig_wl_output_info_t *lock_out);
    void (*on_win_destroy)(ig_wl_backend_t *be, ig_wl_win_t *w);
    void (*on_backend_destroy)(ig_wl_backend_t *be);
};

struct ig_wl_layer_ops {
    bool (*on_win_create)(ig_wl_backend_t *be, ig_wl_win_t *slot, const ig_wl_layer_desc_t *ld);
    void (*on_popup_parent)(ig_wl_win_t *parent, struct xdg_popup *pop);
    void (*on_set_size)(ig_wl_win_t *w, uint32_t req_w, uint32_t req_h);
    void (*on_win_destroy)(ig_wl_backend_t *be, ig_wl_win_t *w);
    void (*on_backend_destroy)(ig_wl_backend_t *be, bool pre_windows);
};

static void wl_output_commit_done(ig_wl_output_info_t *o) {
    if (!o || !o->active) return;
    bool was_done = o->done;
    wl_output_recompute_logical(o);
    o->done = true;
    ig_wl_backend_t *be = o->be;
    if (!was_done && be && be->on_output_added) {
        be->on_output_added(be, o, be->on_output_ud);
    }
    if (be && be->session_lock_ops && be->session_lock_ops->on_output_done) {
        be->session_lock_ops->on_output_done(be, o);
    }
    if (be) {
        for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
            ig_wl_win_t *w = &be->wins[i];
            if (w->active && (w->fit_content_w || w->fit_content_h)) {
                w->fit_clamp_w = 0u;
                w->fit_clamp_h = 0u;
                w->fit_dirty   = true;
            }
        }
        wl_sync_all_win_subpixel(be);
    }
}

static void output_geometry(void *data, struct wl_output *wo,
                            int32_t x, int32_t y,
                            int32_t phys_w, int32_t phys_h,
                            int32_t subpixel, const char *make, const char *model,
                            int32_t transform) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    if (!o || !o->active) return;
    o->x = x;
    o->y = y;
    o->phys_width_mm  = phys_w;
    o->phys_height_mm = phys_h;
    o->subpixel       = subpixel;
    o->transform      = transform;
    if (o->description[0] == '\0' && ((make && make[0]) || (model && model[0]))) {
        snprintf(o->description, sizeof(o->description), "%s%s%s",
                 make ? make : "", (make && make[0] && model && model[0]) ? " " : "",
                 model ? model : "");
    }
}

static void output_mode(void *data, struct wl_output *wo,
                        uint32_t flags, int32_t width, int32_t height, int32_t refresh) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    if (!o || !o->active) return;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        o->width       = width;
        o->height      = height;
        o->refresh_mhz = refresh;
        if (o->version < 2u) {
            wl_output_commit_done(o);
        }
    }
}

static void output_done(void *data, struct wl_output *wo) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    wl_output_commit_done(o);
}

static void output_scale(void *data, struct wl_output *wo, int32_t factor) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    if (!o || !o->active) return;
    o->scale = factor > 0 ? factor : 1;
}

#ifdef WL_OUTPUT_NAME_SINCE_VERSION
static void output_name(void *data, struct wl_output *wo, const char *name) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    if (!o || !o->active) return;
    wl_copy_cstr(o->name, sizeof(o->name), name);
}
#endif

#ifdef WL_OUTPUT_DESCRIPTION_SINCE_VERSION
static void output_description(void *data, struct wl_output *wo, const char *desc) {
    (void)wo;
    ig_wl_output_info_t *o = (ig_wl_output_info_t *)data;
    if (!o || !o->active) return;
    wl_copy_cstr(o->description, sizeof(o->description), desc);
}
#endif

static const struct wl_output_listener k_output_l = {
    .geometry    = output_geometry,
    .mode        = output_mode,
    .done        = output_done,
    .scale       = output_scale,
#ifdef WL_OUTPUT_NAME_SINCE_VERSION
    .name        = output_name,
#endif
#ifdef WL_OUTPUT_DESCRIPTION_SINCE_VERSION
    .description = output_description,
#endif
};

static void wl_output_release_proxy(ig_wl_output_info_t *o) {
    if (!o || !o->wl_out) return;
#ifdef WL_OUTPUT_RELEASE_SINCE_VERSION
    if (o->version >= WL_OUTPUT_RELEASE_SINCE_VERSION) {
        wl_output_release(o->wl_out);
    } else
#endif
    {
        wl_output_destroy(o->wl_out);
    }
    o->wl_out = NULL;
}

static void dmabuf_fb_done(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb) {
    (void)fb;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !be->has_dmabuf_main_dev || be->vk.device == VK_NULL_HANDLE) return;

    /* Respect explicit user GPU pin overrides */
    const char *ig_dev   = getenv("IG_VK_DEVICE");
    const char *mesa_sel = getenv("MESA_VK_DEVICE_SELECT");
    if ((ig_dev && ig_dev[0]) || (mesa_sel && mesa_sel[0])) return;

    if (ig_vk_matches_drm_dev(&be->vk, be->dmabuf_dev_major, be->dmabuf_dev_minor)) {
        be->has_pending_gpu_hotswap = false;
        return;
    }
    if (ig_vk_can_migrate_to_drm_dev(&be->vk, be->dmabuf_dev_major, be->dmabuf_dev_minor)) {
        be->pending_gpu_dev = (uint64_t)makedev((unsigned int)be->dmabuf_dev_major,
                                                (unsigned int)be->dmabuf_dev_minor);
        be->has_pending_gpu_hotswap = true;
    }
}

static void dmabuf_fb_format_table(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb,
                                   int32_t fd, uint32_t size) {
    (void)data; (void)fb; (void)size;
    if (fd >= 0) close(fd);
}

static void dmabuf_fb_main_device(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb,
                                  struct wl_array *device) {
    (void)fb;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || !device || device->size < sizeof(dev_t)) return;
    dev_t dmabuf_dev = 0;
    memcpy(&dmabuf_dev, device->data, sizeof(dev_t));
    be->has_dmabuf_main_dev = true;
    be->dmabuf_dev_major    = (int64_t)major(dmabuf_dev);
    be->dmabuf_dev_minor    = (int64_t)minor(dmabuf_dev);
}

static void dmabuf_fb_tranche_done(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb) {
    (void)data; (void)fb;
}

static void dmabuf_fb_tranche_target_device(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb,
                                            struct wl_array *device) {
    (void)data; (void)fb; (void)device;
}

static void dmabuf_fb_tranche_formats(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb,
                                      struct wl_array *indices) {
    (void)data; (void)fb; (void)indices;
}

static void dmabuf_fb_tranche_flags(void *data, struct zwp_linux_dmabuf_feedback_v1 *fb,
                                    uint32_t flags) {
    (void)data; (void)fb; (void)flags;
}

static const struct zwp_linux_dmabuf_feedback_v1_listener k_dmabuf_fb_l = {
    .done                  = dmabuf_fb_done,
    .format_table          = dmabuf_fb_format_table,
    .main_device           = dmabuf_fb_main_device,
    .tranche_done          = dmabuf_fb_tranche_done,
    .tranche_target_device = dmabuf_fb_tranche_target_device,
    .tranche_formats       = dmabuf_fb_tranche_formats,
    .tranche_flags         = dmabuf_fb_tranche_flags,
};

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
                       const char *iface, uint32_t ver) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        be->comp = (struct wl_compositor *)wl_registry_bind(reg, name, &wl_compositor_interface, ver < 4u ? ver : 4u);
    } else if (strcmp(iface, wl_shm_interface.name) == 0) {
        be->shm = (struct wl_shm *)wl_registry_bind(reg, name, &wl_shm_interface, 1u);
    } else if (strcmp(iface, wl_seat_interface.name) == 0) {
        uint32_t max_seat_ver = 5u;
#ifdef WL_POINTER_AXIS_VALUE120_SINCE_VERSION
        max_seat_ver = WL_POINTER_AXIS_VALUE120_SINCE_VERSION;
#endif
        be->seat = (struct wl_seat *)wl_registry_bind(reg, name, &wl_seat_interface,
                                                      ver < max_seat_ver ? ver : max_seat_ver);
        wl_seat_add_listener(be->seat, &k_seat_l, be);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        uint32_t max_xdg_ver = 2u;
#ifdef XDG_POPUP_REPOSITION_SINCE_VERSION
        max_xdg_ver = XDG_POPUP_REPOSITION_SINCE_VERSION;
#endif
        uint32_t bind_ver = ver < max_xdg_ver ? ver : max_xdg_ver;
        if (bind_ver < 1u) bind_ver = 1u;
        be->xdg_base = (struct xdg_wm_base *)wl_registry_bind(reg, name, &xdg_wm_base_interface, bind_ver);
        be->xdg_base_ver = bind_ver;
        xdg_wm_base_add_listener(be->xdg_base, &k_xdg_wm_l, be);
    } else if (strcmp(iface, zxdg_decoration_manager_v1_interface.name) == 0) {
        be->xdg_dec_mgr = (struct zxdg_decoration_manager_v1 *)wl_registry_bind(
            reg, name, &zxdg_decoration_manager_v1_interface, 1u);
    } else if (strcmp(iface, "zwlr_layer_shell_v1") == 0) {
        /* Record global ID + version; bind lazily on ig_wl_layer_create / ig_wl_dismiss_backdrop_create
         * so standard desktop xdg_toplevel apps strip wlr-layer-shell-unstable-v1 to 0 bytes under LTO. */
        uint32_t bind_ver = ver < 5u ? ver : 5u;
        be->layer_shell_global = name;
        be->layer_shell_ver    = bind_ver < 1u ? 1u : bind_ver;
    } else if (strcmp(iface, "ext_session_lock_manager_v1") == 0) {
        /* Record global ID; bind lazily on ig_wl_session_lock_acquire() so non-lock apps
         * neither bind privileged lock globals nor pull ext-session-lock-v1 into stripped LTO builds. */
        be->session_lock_mgr_global = name;
    } else if (strcmp(iface, wp_viewporter_interface.name) == 0) {
        be->viewporter = (struct wp_viewporter *)wl_registry_bind(reg, name, &wp_viewporter_interface, 1u);
    } else if (strcmp(iface, wp_fractional_scale_manager_v1_interface.name) == 0) {
        be->frac_mgr = (struct wp_fractional_scale_manager_v1 *)wl_registry_bind(reg, name, &wp_fractional_scale_manager_v1_interface, 1u);
    } else if (strcmp(iface, wp_cursor_shape_manager_v1_interface.name) == 0) {
        be->cursor_mgr = (struct wp_cursor_shape_manager_v1 *)wl_registry_bind(reg, name, &wp_cursor_shape_manager_v1_interface, 1u);
    } else if (strcmp(iface, wl_data_device_manager_interface.name) == 0) {
        be->data_mgr = (struct wl_data_device_manager *)wl_registry_bind(reg, name, &wl_data_device_manager_interface, ver < 3u ? ver : 3u);
    } else if (IG_WL_HAS_FN(ig_doc_set_preedit) && strcmp(iface, zwp_text_input_manager_v3_interface.name) == 0) {
        be->ti_mgr = (struct zwp_text_input_manager_v3 *)wl_registry_bind(reg, name, &zwp_text_input_manager_v3_interface, 1u);
    } else if (strcmp(iface, zwp_linux_dmabuf_v1_interface.name) == 0 && ver >= 4u && !be->dmabuf) {
        be->dmabuf = (struct zwp_linux_dmabuf_v1 *)wl_registry_bind(
            reg, name, &zwp_linux_dmabuf_v1_interface, 4u);
        if (be->dmabuf) {
            be->dmabuf_fb = zwp_linux_dmabuf_v1_get_default_feedback(be->dmabuf);
            if (be->dmabuf_fb) {
                zwp_linux_dmabuf_feedback_v1_add_listener(be->dmabuf_fb, &k_dmabuf_fb_l, be);
            }
        }
    } else if (strcmp(iface, wl_output_interface.name) == 0) {
        for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
            if (!be->outputs[i].active) {
                uint32_t max_ver = 3u;
#ifdef WL_OUTPUT_NAME_SINCE_VERSION
                max_ver = 4u;
#endif
                uint32_t bind_ver = ver < max_ver ? ver : max_ver;
                if (bind_ver < 1u) bind_ver = 1u;
                ig_wl_output_info_t *o = &be->outputs[i];
                memset(o, 0, sizeof(*o));
                o->active      = true;
                o->done        = false;
                o->global_name = name;
                o->version     = bind_ver;
                o->scale       = 1;
                o->subpixel    = WL_OUTPUT_SUBPIXEL_UNKNOWN;
                o->be          = be;
                o->wl_out      = (struct wl_output *)wl_registry_bind(reg, name, &wl_output_interface, bind_ver);
                if (o->wl_out) {
                    wl_output_add_listener(o->wl_out, &k_output_l, o);
                    be->output_count++;
                } else {
                    memset(o, 0, sizeof(*o));
                }
                break;
            }
        }
    }
}

static void reg_remove(void *data, struct wl_registry *r, uint32_t name) {
    (void)r;
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be) return;
    if (be->layer_shell_global == name) {
        be->layer_shell_global = 0u;
    }
    if (be->session_lock_mgr_global == name) {
        be->session_lock_mgr_global = 0u;
    }
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active && be->outputs[i].global_name == name) {
            ig_wl_output_info_t snap = be->outputs[i];
            if (be->session_lock_ops && be->session_lock_ops->on_output_removed) {
                be->session_lock_ops->on_output_removed(be, name, &snap);
            }
            if (be->outputs[i].active && be->outputs[i].global_name == name) {
                wl_output_release_proxy(&be->outputs[i]);
                snap.wl_out = NULL;
                memset(&be->outputs[i], 0, sizeof(be->outputs[i]));
                if (be->output_count > 0u) be->output_count--;
                for (uint32_t wi = 0u; wi < IG_WL_MAX_WINDOWS; wi++) {
                    if (be->wins[wi].active) {
                        be->wins[wi].entered_output_mask &= ~(1u << i);
                    }
                }
                wl_sync_all_win_subpixel(be);
                if (be->on_output_removed) {
                    be->on_output_removed(be, &snap, be->on_output_ud);
                }
            }
            break;
        }
    }
}
static const struct wl_registry_listener k_reg_l = { .global = reg_global, .global_remove = reg_remove };

/* ==================== Window & Popup Surface Listeners ==================== */

static void sync_win_surface_scale(ig_wl_win_t *w) {
    if (!w || !w->active) return;
    uint32_t pw = (uint32_t)lroundf(w->logical_w * w->dpi_scale);
    uint32_t ph = (uint32_t)lroundf(w->logical_h * w->dpi_scale);
    if (pw < 1u) pw = 1u;
    if (ph < 1u) ph = 1u;
    if (w->viewport) {
        wp_viewport_set_destination(w->viewport, (int32_t)lroundf(w->logical_w), (int32_t)lroundf(w->logical_h));
    }
    if (pw != w->phys_w || ph != w->phys_h) {
        w->phys_w = pw;
        w->phys_h = ph;
        w->needs_resize = true;
    }
    w->vk_surf.minimized = false;
    w->be->atlas.measure_dpi_scale = w->dpi_scale;
    float cur_lw = 0.0f, cur_lh = 0.0f;
    ig_win_size(w->be->ctx, w->handle, &cur_lw, &cur_lh);
    float cur_dpi = ig_win_dpi_scale(w->be->ctx, w->handle);
    if (fabsf(cur_lw - w->logical_w) > 0.25f ||
        fabsf(cur_lh - w->logical_h) > 0.25f ||
        fabsf(cur_dpi - w->dpi_scale) > 0.005f) {
        ig_win_resize(w->be->ctx, w->handle, w->logical_w, w->logical_h, w->dpi_scale);
    }
}

static void frac_preferred_scale(void *data, struct wp_fractional_scale_v1 *fs, uint32_t scale120) {
    (void)fs;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active || scale120 == 0u) return;
    w->dpi_scale = (float)scale120 / 120.0f;
    sync_win_surface_scale(w);
}
static const struct wp_fractional_scale_v1_listener k_frac_l = { .preferred_scale = frac_preferred_scale };

static void xdg_surf_configure(void *data, struct xdg_surface *xs, uint32_t serial) {
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    xdg_surface_ack_configure(xs, serial);
    if (!w || !w->active) return;
    if (w->is_popup && w->popup_has_cfg) {
        if (w->popup_cfg_w > 0) w->logical_w = (float)w->popup_cfg_w;
        if (w->popup_cfg_h > 0) w->logical_h = (float)w->popup_cfg_h;
        if (w->fit_content_w && w->popup_cfg_w > 0) {
            if (w->fit_req_pending_w) {
                w->fit_clamp_w       = ((uint32_t)w->popup_cfg_w < w->fit_last_req_w) ? (uint32_t)w->popup_cfg_w : 0u;
                w->fit_req_pending_w = false;
            } else if (w->fit_last_req_w > 0u && (uint32_t)w->popup_cfg_w < w->fit_last_req_w) {
                w->fit_clamp_w = (uint32_t)w->popup_cfg_w;
            }
        }
        if (w->fit_content_h && w->popup_cfg_h > 0) {
            if (w->fit_req_pending_h) {
                w->fit_clamp_h       = ((uint32_t)w->popup_cfg_h < w->fit_last_req_h) ? (uint32_t)w->popup_cfg_h : 0u;
                w->fit_req_pending_h = false;
            } else if (w->fit_last_req_h > 0u && (uint32_t)w->popup_cfg_h < w->fit_last_req_h) {
                w->fit_clamp_h = (uint32_t)w->popup_cfg_h;
            }
        }
        w->popup_has_cfg = false;
        if (w->popup_reposition_pending &&
            (w->popup_repositioned_token == w->popup_reposition_token || !w->xdg_pop)) {
            w->popup_reposition_pending = false;
            w->needs_resize             = true;
        }
        if (w->xdg_surf) {
            xdg_surface_set_window_geometry(w->xdg_surf, 0, 0,
                                            (int32_t)lroundf(w->logical_w),
                                            (int32_t)lroundf(w->logical_h));
        }
    }
    w->configured = true;
    sync_win_surface_scale(w);
}
static const struct xdg_surface_listener k_xdg_surf_l = { .configure = xdg_surf_configure };

static uint32_t wl_win_state_mask(const ig_wl_win_t *w) {
    if (!w || !w->active) return 0u;
    uint32_t m = 0u;
    if (w->is_maximized)    m |= IG_WIN_STATE_MAXIMIZED;
    if (w->is_fullscreen)   m |= IG_WIN_STATE_FULLSCREEN;
    if (w->has_ssd)         m |= IG_WIN_STATE_HAS_SSD;
    if (w->close_requested) m |= IG_WIN_STATE_CLOSE_REQ;
    return m;
}

static void wl_win_sync_state(ig_wl_win_t *w) {
    if (!w || !w->active || !w->be || !w->be->ctx) return;
    if (IG_WL_HAS_FN(ig_win_sync_os_state)) ig_win_sync_os_state(w->be->ctx, w->handle, wl_win_state_mask(w));
}

static void xdg_dec_configure(void *data, struct zxdg_toplevel_decoration_v1 *dec, uint32_t mode) {
    (void)dec;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active) return;
    w->has_ssd = (mode == ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    wl_win_sync_state(w);
}
static const struct zxdg_toplevel_decoration_v1_listener k_xdg_dec_l = {
    .configure = xdg_dec_configure,
};

static void wl_win_apply_decoration_mode(ig_wl_win_t *w, ig_win_decoration_t mode) {
    if (!w || !w->active) return;
    w->dec_mode = mode;
    if (w->be && w->be->headless) {
        w->has_ssd = (mode == IG_WIN_DECORATION_AUTO || mode == IG_WIN_DECORATION_SSD);
        wl_win_sync_state(w);
        return;
    }
    if (!w->xdg_dec) {
        w->has_ssd = false;
        wl_win_sync_state(w);
        return;
    }
    if (mode == IG_WIN_DECORATION_AUTO) {
        zxdg_toplevel_decoration_v1_unset_mode(w->xdg_dec);
    } else if (mode == IG_WIN_DECORATION_SSD) {
        zxdg_toplevel_decoration_v1_set_mode(w->xdg_dec, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    } else {
        zxdg_toplevel_decoration_v1_set_mode(w->xdg_dec, ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
    }
    if (w->wl_surf) wl_surface_commit(w->wl_surf);
}

static void xdg_top_configure(void *data, struct xdg_toplevel *xt, int32_t width, int32_t height,
                              struct wl_array *states) {
    (void)xt;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active) return;
    if (width > 0 && height > 0) {
        w->logical_w = (float)width;
        w->logical_h = (float)height;
    }
    bool maxd = false;
    bool full = false;
    bool actv = false;
    if (states && states->data) {
        uint32_t *st;
        wl_array_for_each(st, states) {
            if (*st == XDG_TOPLEVEL_STATE_MAXIMIZED)  maxd = true;
            if (*st == XDG_TOPLEVEL_STATE_FULLSCREEN) full = true;
            if (*st == XDG_TOPLEVEL_STATE_ACTIVATED)  actv = true;
        }
    }
    bool lost_active = (w->is_activated && !actv);
    w->is_maximized  = maxd;
    w->is_fullscreen = full;
    w->is_activated  = actv;
    if (lost_active && w->be && w->be->ctx &&
        !wl_win_has_active_child_popup(w->be, w->handle)) {
        wl_cancel_pointer_for_win(w->be, w->handle);
    }
    wl_win_sync_state(w);
}

static void xdg_top_close(void *data, struct xdg_toplevel *xt) {
    (void)xt;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    w->close_requested = true;
    wl_win_sync_state(w);
}
static const struct xdg_toplevel_listener k_xdg_top_l = { .configure = xdg_top_configure, .close = xdg_top_close };

static void xdg_pop_configure(void *data, struct xdg_popup *xp, int32_t x, int32_t y,
                              int32_t width, int32_t height) {
    (void)xp; (void)x; (void)y;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (!w || !w->active) return;
    if (width > 0 && height > 0) {
        w->popup_cfg_w   = width;
        w->popup_cfg_h   = height;
        w->popup_has_cfg = true;
    }
}

static void xdg_pop_done(void *data, struct xdg_popup *xp) {
    (void)xp;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (w && w->be && w->be->ctx) {
        wl_cancel_pointer_for_win(w->be, w->handle);
    }
    if (w) w->close_requested = true;
}
#ifdef XDG_POPUP_REPOSITION_SINCE_VERSION
static void xdg_pop_repositioned(void *data, struct xdg_popup *xp, uint32_t token) {
    (void)xp;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (w && w->active) {
        w->popup_repositioned_token = token;
    }
}
#endif
static const struct xdg_popup_listener k_xdg_pop_l = {
    .configure    = xdg_pop_configure,
    .popup_done   = xdg_pop_done,
#ifdef XDG_POPUP_REPOSITION_SINCE_VERSION
    .repositioned = xdg_pop_repositioned,
#endif
};

static void layer_surf_configure(void *data, struct zwlr_layer_surface_v1 *ls,
                                 uint32_t serial, uint32_t width, uint32_t height) {
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    if (!w || !w->active) return;
    if (w->fit_content_w && width > 0u) {
        if (w->fit_req_pending_w) {
            w->fit_clamp_w       = (width < w->fit_last_req_w) ? width : 0u;
            w->fit_req_pending_w = false;
        } else if (w->fit_last_req_w > 0u && width < w->fit_last_req_w) {
            w->fit_clamp_w = width;
        }
    }
    if (w->fit_content_h && height > 0u) {
        if (w->fit_req_pending_h) {
            w->fit_clamp_h       = (height < w->fit_last_req_h) ? height : 0u;
            w->fit_req_pending_h = false;
        } else if (w->fit_last_req_h > 0u && height < w->fit_last_req_h) {
            w->fit_clamp_h = height;
        }
    }
    if (width > 0u)                 w->logical_w = (float)width;
    else if (w->layer_req_w > 0u)   w->logical_w = (float)w->layer_req_w;
    if (height > 0u)                w->logical_h = (float)height;
    else if (w->layer_req_h > 0u)   w->logical_h = (float)w->layer_req_h;
    if (w->logical_w < 1.0f) w->logical_w = 1.0f;
    if (w->logical_h < 1.0f) w->logical_h = 1.0f;
    w->configured = true;
    sync_win_surface_scale(w);
}

static void layer_surf_closed(void *data, struct zwlr_layer_surface_v1 *ls) {
    (void)ls;
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    if (w && w->active) w->close_requested = true;
}

static const struct zwlr_layer_surface_v1_listener k_layer_surf_l = {
    .configure = layer_surf_configure,
    .closed    = layer_surf_closed,
};

static void lock_surf_configure(void *data, struct ext_session_lock_surface_v1 *ls,
                                uint32_t serial, uint32_t width, uint32_t height) {
    ig_wl_win_t *w = (ig_wl_win_t *)data;
    ext_session_lock_surface_v1_ack_configure(ls, serial);
    if (!w || !w->active) return;
    if (width > 0u)  w->logical_w = (float)width;
    if (height > 0u) w->logical_h = (float)height;
    if (w->logical_w < 1.0f) w->logical_w = 1.0f;
    if (w->logical_h < 1.0f) w->logical_h = 1.0f;
    w->configured   = true;
    w->needs_resize = true;
    sync_win_surface_scale(w);
    if (w->be && w->be->ctx) {
        ig_node_t root = ig_win_root(w->be->ctx, w->handle);
        if (!ig_node_is_null(root)) {
            ig_node_mark_dirty(w->be->ctx, root, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        }
    }
}

static const struct ext_session_lock_surface_v1_listener k_lock_surf_l = {
    .configure = lock_surf_configure,
};

/* ==================== v1.0 Backend Vtable Callbacks ==================== */

static void wl_wake(void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be && be->wake_fd >= 0) {
        uint64_t one = 1u;
        ssize_t nw = write(be->wake_fd, &one, sizeof(one));
        (void)nw;
    }
}

static void wl_async_lock(void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be && be->async_mu_inited) (void)pthread_mutex_lock(&be->async_mu);
}

static void wl_async_unlock(void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be && be->async_mu_inited) (void)pthread_mutex_unlock(&be->async_mu);
}

static ig_wl_win_t *alloc_win_slot(ig_wl_backend_t *be) {
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (!be->wins[i].active) {
            memset(&be->wins[i], 0, sizeof(be->wins[i]));
            be->wins[i].active = true;
            be->wins[i].be = be;
            be->win_count++;
            return &be->wins[i];
        }
    }
    return NULL;
}

static void wl_vtable_win_destroy(void *ud, ig_win_t win);

static bool wl_vtable_win_create(void *ud, ig_win_t win, const char *title, float w, float h, float dpi) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    const ig_wl_layer_desc_t  *ld       = be->pending_layer_desc;
    const ig_wl_output_info_t *lock_out = be->pending_lock_output;
    be->pending_win_create_ok = false;

    ig_wl_win_t *slot = alloc_win_slot(be);
    if (!slot) return false;

    slot->handle             = win;
    slot->is_popup           = false;
    slot->is_layer           = (ld != NULL);
    slot->is_lock            = (lock_out != NULL);
    slot->lock_output_global = lock_out ? lock_out->global_name : 0u;
    slot->transparent        = lock_out ? false : (ld ? ld->transparent : be->pending_win_transparent);
    slot->logical_w          = w > 1.0f ? w : (ld ? 1.0f : 640.0f);
    slot->logical_h          = h > 1.0f ? h : (ld ? 1.0f : 480.0f);
    slot->dpi_scale          = dpi > 0.25f ? dpi : 1.0f;
    slot->phys_w             = (uint32_t)lroundf(slot->logical_w * slot->dpi_scale);
    slot->phys_h             = (uint32_t)lroundf(slot->logical_h * slot->dpi_scale);
    if (slot->phys_w < 1u) slot->phys_w = 1u;
    if (slot->phys_h < 1u) slot->phys_h = 1u;
    if (ld) {
        slot->layer_req_w          = ld->width;
        slot->layer_req_h          = ld->height;
        slot->layer_anchor         = ld->anchor;
        slot->layer_margin_top     = ld->margin_top;
        slot->layer_margin_right   = ld->margin_right;
        slot->layer_margin_bottom  = ld->margin_bottom;
        slot->layer_margin_left    = ld->margin_left;
        slot->layer_exclusive_zone = ld->exclusive_zone;
        slot->layer_kb_mode        = ld->keyboard_interactivity;
        slot->on_layer_closed      = ld->on_closed;
        slot->on_layer_closed_ud   = ld->on_closed_ud;
        slot->fit_content_w        = ld->fit_content_w;
        slot->fit_content_h        = ld->fit_content_h;
        slot->fit_min_w            = ld->min_width;
        slot->fit_max_w            = ld->max_width;
        slot->fit_min_h            = ld->min_height;
        slot->fit_max_h            = ld->max_height;
        slot->fit_dirty            = (ld->fit_content_w || ld->fit_content_h);
        if (ld->output_name && ld->output_name[0]) {
            const ig_wl_output_info_t *oi = ig_wl_backend_find_output_by_name(be, ld->output_name);
            if (oi) slot->target_output_global = oi->global_name;
        }
    }
    ig_render_plan_init(&slot->plan, ig_alloc_default());

    if (be->headless) {
        slot->configured = true;
        slot->dec_mode   = be->pending_win_decoration;
        slot->has_ssd    = !slot->is_layer && !slot->is_lock &&
                           (slot->dec_mode == IG_WIN_DECORATION_AUTO ||
                            slot->dec_mode == IG_WIN_DECORATION_SSD);
        wl_win_sync_state(slot);
        be->atlas.measure_dpi_scale = slot->dpi_scale;
        if (!ig_vk_surf_init_headless_ex(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h, slot->transparent)) {
            wl_vtable_win_destroy(be, win);
            return false;
        }
        be->pending_win_create_ok = true;
        return true;
    }

    if (lock_out) {
        if (!be->session_lock_ops || !be->session_lock_ops->on_win_create ||
            !be->session_lock_ops->on_win_create(be, slot, lock_out)) {
            wl_vtable_win_destroy(be, win);
            return false;
        }
        be->pending_win_create_ok = true;
        return true;
    }

    if (ld) {
        if (!be->layer_ops || !be->layer_ops->on_win_create ||
            !be->layer_ops->on_win_create(be, slot, ld)) {
            wl_vtable_win_destroy(be, win);
            return false;
        }
        be->pending_win_create_ok = true;
        return true;
    }

    if (!be->comp || !be->xdg_base) {
        wl_vtable_win_destroy(be, win);
        return false;
    }
    slot->wl_surf = wl_compositor_create_surface(be->comp);
    if (!slot->wl_surf) { wl_vtable_win_destroy(be, win); return false; }
    wl_surface_add_listener(slot->wl_surf, &k_wl_surf_l, slot);
    if (slot->transparent) {
        wl_surface_set_opaque_region(slot->wl_surf, NULL);
    }
    slot->xdg_surf = xdg_wm_base_get_xdg_surface(be->xdg_base, slot->wl_surf);
    if (!slot->xdg_surf) { wl_vtable_win_destroy(be, win); return false; }
    xdg_surface_add_listener(slot->xdg_surf, &k_xdg_surf_l, slot);
    slot->xdg_top = xdg_surface_get_toplevel(slot->xdg_surf);
    if (!slot->xdg_top) { wl_vtable_win_destroy(be, win); return false; }
    xdg_toplevel_add_listener(slot->xdg_top, &k_xdg_top_l, slot);
    xdg_toplevel_set_title(slot->xdg_top, (title && title[0]) ? title : "Igni");
    xdg_toplevel_set_app_id(slot->xdg_top, "igni");
    xdg_toplevel_set_min_size(slot->xdg_top, 300, 240);

    slot->dec_mode = be->pending_win_decoration;
    if (be->xdg_dec_mgr) {
        slot->xdg_dec = zxdg_decoration_manager_v1_get_toplevel_decoration(be->xdg_dec_mgr, slot->xdg_top);
        if (slot->xdg_dec) {
            zxdg_toplevel_decoration_v1_add_listener(slot->xdg_dec, &k_xdg_dec_l, slot);
            if (slot->dec_mode == IG_WIN_DECORATION_SSD) {
                zxdg_toplevel_decoration_v1_set_mode(slot->xdg_dec, ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
            } else if (slot->dec_mode == IG_WIN_DECORATION_CSD || slot->dec_mode == IG_WIN_DECORATION_FRAMELESS) {
                zxdg_toplevel_decoration_v1_set_mode(slot->xdg_dec, ZXDG_TOPLEVEL_DECORATION_V1_MODE_CLIENT_SIDE);
            } else {
                zxdg_toplevel_decoration_v1_unset_mode(slot->xdg_dec);
            }
        }
    }

    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
        if (slot->viewport) {
            wp_viewport_set_destination(slot->viewport, (int32_t)lroundf(slot->logical_w), (int32_t)lroundf(slot->logical_h));
        }
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        if (slot->frac_scale) wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }

    wl_surface_commit(slot->wl_surf);
    wl_display_roundtrip(be->dpy);
    sync_win_surface_scale(slot);
    slot->needs_resize = false;
    bool top_vk_ok = be->vk_headless_fallback
        ? ig_vk_surf_init_headless_ex(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h, slot->transparent)
        : ig_vk_surf_init_wayland_ex(&be->vk, &slot->vk_surf, be->dpy, slot->wl_surf,
                                     slot->phys_w, slot->phys_h, slot->transparent);
    if (!top_vk_ok) {
        wl_vtable_win_destroy(be, win);
        return false;
    }
    wl_win_sync_output_subpixel(be, slot);
    be->pending_win_create_ok = true;
    return true;
}

static bool wl_vtable_popup_create(void *ud, ig_win_t win, ig_win_t parent_win,
                                   ig_rect_t anchor, float w, float h) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *parent = find_win_by_handle(be, parent_win);
    ig_wl_win_t *slot = alloc_win_slot(be);
    if (!slot) return false;

    slot->handle        = win;
    slot->parent_handle = parent_win;
    slot->is_popup      = true;
    slot->popup_anchor  = anchor;
    slot->logical_w     = w > 1.0f ? w : 240.0f;
    slot->logical_h     = h > 1.0f ? h : 160.0f;
    slot->dpi_scale     = parent ? parent->dpi_scale : 1.0f;
    slot->phys_w        = (uint32_t)lroundf(slot->logical_w * slot->dpi_scale);
    slot->phys_h        = (uint32_t)lroundf(slot->logical_h * slot->dpi_scale);
    ig_render_plan_init(&slot->plan, ig_alloc_default());

    if (be->headless) {
        slot->configured = true;
        be->atlas.measure_dpi_scale = slot->dpi_scale;
        if (!ig_vk_surf_init_headless(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h)) {
            wl_vtable_win_destroy(be, win);
            return false;
        }
        return true;
    }

    if (!be->comp || !be->xdg_base || !parent || (!parent->xdg_surf && !parent->layer_surf)) {
        wl_vtable_win_destroy(be, win);
        return false;
    }
    struct xdg_positioner *pos = xdg_wm_base_create_positioner(be->xdg_base);
    if (!pos) { wl_vtable_win_destroy(be, win); return false; }
    xdg_positioner_set_size(pos, (int32_t)lroundf(slot->logical_w), (int32_t)lroundf(slot->logical_h));
    int32_t aw = (int32_t)lroundf(anchor.w); if (aw < 1) aw = 1;
    int32_t ah = (int32_t)lroundf(anchor.h); if (ah < 1) ah = 1;
    xdg_positioner_set_anchor_rect(pos, (int32_t)lroundf(anchor.x), (int32_t)lroundf(anchor.y), aw, ah);
    xdg_positioner_set_anchor(pos, XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
    xdg_positioner_set_gravity(pos, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
    xdg_positioner_set_offset(pos, 0, 6);
    xdg_positioner_set_constraint_adjustment(pos,
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X |
        XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y);

    slot->wl_surf = wl_compositor_create_surface(be->comp);
    if (!slot->wl_surf) { xdg_positioner_destroy(pos); wl_vtable_win_destroy(be, win); return false; }
    wl_surface_add_listener(slot->wl_surf, &k_wl_surf_l, slot);
    slot->xdg_surf = xdg_wm_base_get_xdg_surface(be->xdg_base, slot->wl_surf);
    if (!slot->xdg_surf) { xdg_positioner_destroy(pos); wl_vtable_win_destroy(be, win); return false; }
    xdg_surface_add_listener(slot->xdg_surf, &k_xdg_surf_l, slot);
    slot->xdg_pop = xdg_surface_get_popup(slot->xdg_surf, parent->xdg_surf, pos);
    xdg_positioner_destroy(pos);
    if (!slot->xdg_pop) { wl_vtable_win_destroy(be, win); return false; }
    if (!parent->xdg_surf && parent->layer_surf && be->layer_ops && be->layer_ops->on_popup_parent) {
        be->layer_ops->on_popup_parent(parent, slot->xdg_pop);
    }
    xdg_popup_add_listener(slot->xdg_pop, &k_xdg_pop_l, slot);

    if (be->seat && be->last_input_serial != 0u) {
        xdg_popup_grab(slot->xdg_pop, be->seat, be->last_input_serial);
    }
    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
        if (slot->viewport) {
            wp_viewport_set_destination(slot->viewport, (int32_t)lroundf(slot->logical_w), (int32_t)lroundf(slot->logical_h));
        }
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        if (slot->frac_scale) wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }

    wl_surface_commit(slot->wl_surf);
    wl_display_roundtrip(be->dpy);
    sync_win_surface_scale(slot);
    slot->needs_resize = false;
    bool pop_vk_ok = be->vk_headless_fallback
        ? ig_vk_surf_init_headless(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h)
        : ig_vk_surf_init_wayland(&be->vk, &slot->vk_surf, be->dpy, slot->wl_surf, slot->phys_w, slot->phys_h);
    if (!pop_vk_ok) {
        wl_vtable_win_destroy(be, win);
        return false;
    }
    wl_win_sync_output_subpixel(be, slot);
    return true;
}

static void wl_vtable_win_destroy(void *ud, ig_win_t win) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w) return;
    /* Wayland xdg-shell protocol: destroy child xdg_popups BEFORE destroying their parent xdg_toplevel */
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].is_popup &&
            ig_win_eq(be->wins[i].parent_handle, win) &&
            !ig_win_eq(be->wins[i].handle, win)) {
            wl_vtable_win_destroy(be, be->wins[i].handle);
        }
    }
    w = find_win_by_handle(be, win);
    if (!w) return;
    if (w->frame_cb) { wl_callback_destroy(w->frame_cb); w->frame_cb = NULL; }
    ig_vk_surf_destroy(&be->vk, &w->vk_surf);
    ig_render_plan_free(&w->plan);
    if (w->frac_scale) wp_fractional_scale_v1_destroy(w->frac_scale);
    if (w->viewport)   wp_viewport_destroy(w->viewport);
    if (w->lock_surf && be->session_lock_ops && be->session_lock_ops->on_win_destroy) {
        be->session_lock_ops->on_win_destroy(be, w);
    }
    if (w->layer_surf && be->layer_ops && be->layer_ops->on_win_destroy) {
        be->layer_ops->on_win_destroy(be, w);
    }
    if (w->xdg_pop)    xdg_popup_destroy(w->xdg_pop);
    if (w->xdg_dec)    zxdg_toplevel_decoration_v1_destroy(w->xdg_dec);
    if (w->xdg_top)    xdg_toplevel_destroy(w->xdg_top);
    if (w->xdg_surf)   xdg_surface_destroy(w->xdg_surf);
    if (w->wl_surf)    wl_surface_destroy(w->wl_surf);
    if (ig_win_eq(be->ptr_win, win)) {
        be->ptr_win = IG_WIN_NULL;
        wl_reset_wheel_frame(be);
    }
    if (ig_win_eq(be->ptr_press_win, win)) {
        be->ptr_pressed_mask = 0u;
        be->ptr_press_win    = IG_WIN_NULL;
    }
    if (ig_win_eq(be->pacing_win, win)) {
        be->pacing_win            = IG_WIN_NULL;
        be->frame_cb_fired        = false;
        be->frame_cb_has_time     = false;
        be->has_last_vblank_cb_ms = false;
    }
    if (ig_win_eq(be->kbd_win, win)) {
        repeat_disarm(be);
        be->kbd_win = IG_WIN_NULL;
    }
    wl_ime_on_win_destroy(be, win);
    wl_touch_state_clear_win(be, win);
    memset(w, 0, sizeof(*w));
    if (be->win_count > 0u) be->win_count--;
}

static void wl_vtable_win_set_title(void *ud, ig_win_t win, const char *title) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (w && w->xdg_top && title) xdg_toplevel_set_title(w->xdg_top, title);
}

static bool wl_vtable_win_set_decoration(void *ud, ig_win_t win, ig_win_decoration_t mode) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock) return false;
    wl_win_apply_decoration_mode(w, mode);
    if (be->dpy) wl_display_flush(be->dpy);
    return be->headless || (w->xdg_dec != NULL) ||
           (mode == IG_WIN_DECORATION_CSD || mode == IG_WIN_DECORATION_FRAMELESS);
}

static bool wl_vtable_win_begin_move(void *ud, ig_win_t win) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock) return false;
    if (be->headless) return true;
    if (!w->xdg_top || !be->seat || be->last_input_serial == 0u) return false;
    xdg_toplevel_move(w->xdg_top, be->seat, be->last_input_serial);
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

static bool wl_vtable_win_begin_resize(void *ud, ig_win_t win, ig_win_resize_edge_t edge) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock || edge == IG_WIN_RESIZE_NONE) return false;
    if (be->headless) return true;
    if (!w->xdg_top || !be->seat || be->last_input_serial == 0u) return false;
    xdg_toplevel_resize(w->xdg_top, be->seat, be->last_input_serial, (uint32_t)edge);
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

static bool wl_vtable_win_minimize(void *ud, ig_win_t win) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock) return false;
    if (be->headless) return true;
    if (!w->xdg_top) return false;
    xdg_toplevel_set_minimized(w->xdg_top);
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

static bool wl_vtable_win_set_maximized(void *ud, ig_win_t win, bool maximized) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock) return false;
    if (be->headless) {
        w->is_maximized = maximized;
        wl_win_sync_state(w);
        return true;
    }
    if (!w->xdg_top) return false;
    if (maximized) xdg_toplevel_set_maximized(w->xdg_top);
    else           xdg_toplevel_unset_maximized(w->xdg_top);
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

static bool wl_vtable_win_set_fullscreen(void *ud, ig_win_t win, bool fullscreen) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_popup || w->is_layer || w->is_lock) return false;
    if (be->headless) {
        w->is_fullscreen = fullscreen;
        wl_win_sync_state(w);
        return true;
    }
    if (!w->xdg_top) return false;
    if (fullscreen) xdg_toplevel_set_fullscreen(w->xdg_top, NULL);
    else            xdg_toplevel_unset_fullscreen(w->xdg_top);
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

static bool wl_vtable_win_request_close(void *ud, ig_win_t win) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w) return false;
    w->close_requested = true;
    wl_win_sync_state(w);
    if (ig_win_eq(win, be->primary_win)) be->running = false;
    wl_wake(be);
    return true;
}

static uint32_t wl_vtable_win_get_state(void *ud, ig_win_t win) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    return wl_win_state_mask(find_win_by_handle(be, win));
}

static void wl_vtable_win_set_size(void *ud, ig_win_t win, float lw, float lh) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || w->is_lock) return;
    w->logical_w = lw > 1.0f ? lw : 1.0f;
    w->logical_h = lh > 1.0f ? lh : 1.0f;
    uint32_t pw = (uint32_t)lroundf(w->logical_w * w->dpi_scale);
    uint32_t ph = (uint32_t)lroundf(w->logical_h * w->dpi_scale);
    if (pw < 1u) pw = 1u;
    if (ph < 1u) ph = 1u;
    if (pw != w->phys_w || ph != w->phys_h) {
        w->phys_w = pw;
        w->phys_h = ph;
        (void)ig_vk_surf_resize(&be->vk, &w->vk_surf, pw, ph);
    }
}

static ig_vec2_t wl_vtable_measure_text(const char *text, size_t len, float font_px,
                                         bool monospace, bool wrap, float max_w, void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    return ig_text_atlas_measure_v1(text, len, font_px, monospace, wrap, max_w, &be->atlas);
}

static ig_vec2_t wl_vtable_measure_text_w(const char *text, size_t len, float font_px,
                                           bool monospace, uint8_t weight, bool wrap,
                                           float max_w, void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    return ig_text_atlas_measure_v1_w(text, len, font_px, monospace, weight, wrap, max_w, &be->atlas);
}

static ig_vec2_t wl_vtable_measure_text_ex(const char *text, size_t len, float font_px,
                                            const ig_text_meas_opts_t *opts, float max_w, void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    return ig_text_atlas_measure_v1_ex(text, len, font_px, opts, max_w, &be->atlas);
}

static float wl_vtable_measure_advance(const char *text, size_t len, float font_px,
                                       bool monospace, void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !text || len == 0u) return 0.0f;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    uint16_t slot = ig_text_atlas_slot(monospace, 0u);
    float sc = be->atlas.measure_dpi_scale >= 0.5f ? be->atlas.measure_dpi_scale : 1.0f;
    return ig_text_atlas_measure_run(&be->atlas, slot, fpx, sc, text, len);
}

static bool wl_vtable_submit_plan(void *ud, ig_win_t win, const ig_render_plan_t *plan) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !plan) return false;
    const ig_tokens_t *tok = ig_ctx_tokens(be->ctx);
    float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!w->transparent) {
        clear[0] = tok->surface_base.r;
        clear[1] = tok->surface_base.g;
        clear[2] = tok->surface_base.b;
        clear[3] = 1.0f;
    }
    float t_sec = (float)(wl_now_ms(be) - be->start_ms) * 0.001f;
    return ig_vk_render_plan(&be->vk, &w->vk_surf, plan, w->dpi_scale, tok->is_dark, t_sec, clear, NULL, NULL);
}

static void wl_vtable_present(void *ud, ig_win_t win) { (void)ud; (void)win; }

static bool wl_vtable_clip_get(void *ud, ig_str_buf_t *out) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !out) return false;
    if (be->clip_override_active || be->headless || !be->dpy) {
        if (be->copy_len > 0u) {
            return ig_str_buf_set(out, be->copy_buf, be->copy_len);
        }
        return false;
    }
    if (!be->sel_offer) return false;
    wl_offer_node_t *st = wl_offer_find(be->sel_offer);
    const char *mime = NULL;
    if (st && st->has_utf8)       mime = "text/plain;charset=utf-8";
    else if (st && st->has_plain) mime = "text/plain";
    else if (be->sel_has_utf8)    mime = "text/plain;charset=utf-8";
    if (!mime) return false;

    int fds[2];
    if (pipe(fds) != 0) return false;
    (void)fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    wl_data_offer_receive(be->sel_offer, mime, fds[1]);
    close(fds[1]);
    wl_display_flush(be->dpy);
    ig_str_buf_clear(out);

    static const size_t k_clip_max_bytes = 16u * 1024u * 1024u;
    uint64_t deadline = wl_now_ms(be) + 250u;
    char buf[4096];
    for (;;) {
        uint64_t now = wl_now_ms(be);
        if (now >= deadline || out->len >= k_clip_max_bytes) break;
        int rem_ms = (int)(deadline - now);
        struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
        int pr = poll(&pfd, 1, rem_ms);
        if (pr < 0 && errno == EINTR) continue;
        if (pr <= 0 || !(pfd.revents & POLLIN)) break;
        size_t want = sizeof(buf);
        if (k_clip_max_bytes - out->len < want) want = k_clip_max_bytes - out->len;
        ssize_t n = read(fds[0], buf, want);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        if (!ig_str_buf_append(out, buf, (size_t)n)) break;
    }
    close(fds[0]);
    return out->len > 0u;
}

static bool wl_vtable_clip_set(void *ud, const char *utf8, size_t len) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !utf8) return false;
    if (len >= IG_WL_CLIP_CAP) len = IG_WL_CLIP_CAP - 1u;
    memcpy(be->copy_buf, utf8, len);
    be->copy_buf[len] = '\0';
    be->copy_len = len;
    be->clip_override_active = true;
    if (be->data_mgr && be->data_dev) {
        if (be->copy_src) wl_data_source_destroy(be->copy_src);
        be->copy_src = wl_data_device_manager_create_data_source(be->data_mgr);
        wl_data_source_add_listener(be->copy_src, &k_dsrc_l, be);
        wl_data_source_offer(be->copy_src, "text/plain;charset=utf-8");
        wl_data_source_offer(be->copy_src, "text/plain");
        wl_data_device_set_selection(be->data_dev, be->copy_src, be->last_input_serial);
    }
    return true;
}

static bool wl_vtable_open_url(void *ud, const char *url) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    /* Strict external allowlist: http://, https://, and mailto: ONLY (never #/ or / paths to xdg-open) */
    if (!be || !ig_url_is_safe(url)) return false;
    if (be->headless) return true; /* safe no-op for CI / headless tests */

    char ubuf[2049];
    size_t ulen = strlen(url);
    if (ulen == 0u || ulen >= sizeof(ubuf)) return false;
    memcpy(ubuf, url, ulen + 1u);

    pid_t p1 = fork();
    if (p1 < 0) return false;
    if (p1 == 0) {
        pid_t p2 = fork();
        if (p2 < 0) _exit(127);
        if (p2 > 0) _exit(0);
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) {
            (void)dup2(dn, STDIN_FILENO);
            (void)dup2(dn, STDOUT_FILENO);
            (void)dup2(dn, STDERR_FILENO);
            if (dn > 2) close(dn);
        }
        char prog[] = "xdg-open";
        char sep[]  = "--";
        char *argv[4];
        argv[0] = prog;
        argv[1] = sep;
        argv[2] = ubuf;
        argv[3] = NULL;
        execvp(prog, argv);
        _exit(127);
    }
    int st = 0;
    while (waitpid(p1, &st, 0) < 0 && errno == EINTR) {}
    return true;
}

static bool wl_vtable_image_create_rgba8(void *ud, ig_image_t img, const uint8_t *pixels,
                                         uint32_t w, uint32_t h, uint32_t flags) {
    if (!g_ig_image_hooks_registered) return false;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be) return false;
    return ig_vk_image_create_rgba8(&be->vk, img, pixels, w, h, flags);
}

static bool wl_vtable_image_update_rgba8(void *ud, ig_image_t img, const uint8_t *pixels,
                                         uint32_t w, uint32_t h) {
    if (!g_ig_image_hooks_registered) return false;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be) return false;
    return ig_vk_image_update_rgba8(&be->vk, img, pixels, w, h);
}

static bool wl_vtable_image_create_external(void *ud, ig_image_t img,
                                            const ig_external_image_desc_t *desc) {
    if (!g_ig_image_hooks_registered) return false;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be) return false;
    return ig_vk_image_create_external(&be->vk, img, desc);
}

static void wl_vtable_image_destroy(void *ud, ig_image_t img) {
    if (!g_ig_image_hooks_registered) return;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be) return;
    ig_vk_image_destroy(&be->vk, img);
}

static bool wl_vtable_compile_glsl_spv(void *ud, const char *glsl_src, size_t glsl_len,
                                       uint32_t **out_words, uint32_t *out_word_count,
                                       char *err_buf, size_t err_cap) {
    (void)ud;
    if (out_words) *out_words = NULL;
    if (out_word_count) *out_word_count = 0u;
    if (err_buf && err_cap > 0u) err_buf[0] = '\0';
#ifdef IG_NO_CTL
    if (!g_ig_runtime_glsl_registered) return false;
#endif
    if (!glsl_src || glsl_len == 0u || !out_words || !out_word_count) {
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "empty GLSL source");
        return false;
    }

    char tmp_in[]  = "/tmp/igni-live-in-XXXXXX";
    char tmp_spv[] = "/tmp/igni-live-spv-XXXXXX";
    int in_fd = mkstemp(tmp_in);
    if (in_fd < 0) {
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "mkstemp failed for GLSL input");
        return false;
    }
    size_t written = 0u;
    while (written < glsl_len) {
        ssize_t w = write(in_fd, glsl_src + written, glsl_len - written);
        if (w < 0) {
            if (errno == EINTR) continue;
            close(in_fd);
            unlink(tmp_in);
            if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "failed to write temp GLSL input");
            return false;
        }
        written += (size_t)w;
    }
    close(in_fd);

    int spv_fd = mkstemp(tmp_spv);
    if (spv_fd < 0) {
        unlink(tmp_in);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "mkstemp failed for SPIR-V output");
        return false;
    }
    close(spv_fd);

    int err_pipe[2] = { -1, -1 };
    if (pipe(err_pipe) != 0) {
        unlink(tmp_in);
        unlink(tmp_spv);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "pipe failed for glslc");
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(err_pipe[0]); close(err_pipe[1]);
        unlink(tmp_in);
        unlink(tmp_spv);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "fork failed for glslc");
        return false;
    }
    if (pid == 0) {
        close(err_pipe[0]);
        (void)dup2(err_pipe[1], STDERR_FILENO);
        (void)dup2(err_pipe[1], STDOUT_FILENO);
        close(err_pipe[1]);
        const char *glslc = getenv("GLSLC");
        if (!glslc || !glslc[0]) glslc = "glslc";
        char *const argv_exec[] = {
            (char *)glslc, "-fshader-stage=frag", "-Os", tmp_in, "-o", tmp_spv, NULL
        };
        execvp(glslc, argv_exec);
        _exit(127);
    }

    close(err_pipe[1]);
    size_t elen = 0u;
    char rbuf[256];
    for (;;) {
        ssize_t r = read(err_pipe[0], rbuf, sizeof(rbuf));
        if (r > 0) {
            if (err_buf && err_cap > 1u && elen + 1u < err_cap) {
                size_t cp = (size_t)r;
                if (cp > err_cap - 1u - elen) cp = err_cap - 1u - elen;
                memcpy(err_buf + elen, rbuf, cp);
                elen += cp;
                err_buf[elen] = '\0';
            }
        } else if (r == 0 || errno != EINTR) {
            break;
        }
    }
    close(err_pipe[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    unlink(tmp_in);

    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    if (code != 0) {
        unlink(tmp_spv);
        if (err_buf && err_cap > 0u) {
            if (code == 127) {
                snprintf(err_buf, err_cap, "glslc not found in PATH");
            } else if (elen == 0u) {
                snprintf(err_buf, err_cap, "glslc failed with exit code %d", code);
            } else {
                for (char *q = err_buf; *q; q++) {
                    if (*q == '\n' || *q == '\r') *q = ' ';
                }
            }
        }
        return false;
    }

    FILE *fp = fopen(tmp_spv, "rb");
    if (!fp) {
        unlink(tmp_spv);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "failed to open compiled SPIR-V");
        return false;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp); unlink(tmp_spv);
        return false;
    }
    long sz = ftell(fp);
    if (sz < 20L || (sz & 3L) != 0L || sz > 8L * 1024L * 1024L) {
        fclose(fp); unlink(tmp_spv);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "invalid SPIR-V output size");
        return false;
    }
    rewind(fp);
    uint8_t *raw = (uint8_t *)malloc((size_t)sz);
    if (!raw) {
        fclose(fp); unlink(tmp_spv);
        return false;
    }
    size_t rd = fread(raw, 1u, (size_t)sz, fp);
    fclose(fp);
    unlink(tmp_spv);
    if (rd != (size_t)sz) {
        free(raw);
        if (err_buf && err_cap > 0u) snprintf(err_buf, err_cap, "short read on SPIR-V output");
        return false;
    }

    uint32_t wcnt = (uint32_t)((size_t)sz / 4u);
    uint32_t *words = (uint32_t *)malloc((size_t)wcnt * sizeof(uint32_t));
    if (!words) {
        free(raw);
        return false;
    }
    for (uint32_t i = 0u; i < wcnt; i++) {
        const uint8_t *p = raw + (size_t)i * 4u;
        words[i] = (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                   ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    }
    free(raw);
    *out_words      = words;
    *out_word_count = wcnt;
    return true;
}

static void wl_vtable_load_system_theme(ig_theme_t *theme, void *ud) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be && theme && be->atlas.desktop_base_font_px >= 10.0f) {
        theme->base_font_px = be->atlas.desktop_base_font_px;
    }
}

#include "ig_wayland_ime.h"

static void wl_vtable_win_set_route(void *ud, ig_win_t win, const char *hash, const char *title) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (be && hash) {
        snprintf(be->current_route, sizeof(be->current_route), "%s", hash);
    }
    if (title && title[0]) wl_vtable_win_set_title(ud, win, title);
}

static void wl_vtable_sync_a11y(void *ud, const ig_a11y_change_t *changes, uint32_t count) {
    (void)ud; (void)changes; (void)count;
}

/* ==================== Lifecycle & Event Loop ==================== */

bool ig_wl_backend_init(ig_wl_backend_t *be, ig_ctx_t *ctx, bool headless, const char *app_name) {
    return ig_wl_backend_init_ex(be, ctx, headless, app_name, -1);
}

bool ig_wl_backend_init_ex(ig_wl_backend_t *be, ig_ctx_t *ctx, bool headless,
                            const char *app_name, int gpu_tier_override) {
    if (!be || !ctx) return false;
    signal(SIGPIPE, SIG_IGN); /* Prevent dropped ctl/clipboard pipes from killing the app */
    memset(be, 0, sizeof(*be));
    be->ctx       = ctx;
    be->headless  = headless;
    be->repeat_fd = -1;
    be->timer_fd  = -1;
    be->wake_fd   = -1;
    be->ctl_fd    = -1;
    be->start_ms          = wl_now_ms(be);
    be->last_frame_ms     = be->start_ms;
    be->last_step_ms_f64  = wl_now_ms_f64(be);
    be->sim_time_ms       = 1000u;

    if (!ig_text_atlas_init(&be->atlas)) return false;

    if (!headless) {
        be->dpy = wl_display_connect(NULL);
        if (!be->dpy) {
            ig_text_atlas_destroy(&be->atlas);
            return false;
        }
        be->reg = wl_display_get_registry(be->dpy);
        wl_registry_add_listener(be->reg, &k_reg_l, be);
        wl_display_roundtrip(be->dpy);
        wl_display_roundtrip(be->dpy);
        /* Keep be->dmabuf and be->dmabuf_fb alive for mid-session main_device GPU hot-swaps;
         * ig_wl_backend_destroy() cleans up both proxies on shutdown. */
        if (be->data_mgr && be->seat) {
            be->data_dev = wl_data_device_manager_get_data_device(be->data_mgr, be->seat);
            wl_data_device_add_listener(be->data_dev, &k_ddev_l, be);
        }
        if (IG_WL_HAS_FN(ig_doc_set_preedit) && be->ti_mgr && be->seat) {
            be->ti = zwp_text_input_manager_v3_get_text_input(be->ti_mgr, be->seat);
            if (be->ti) zwp_text_input_v3_add_listener(be->ti, &k_ti_l, be);
        }
        be->repeat_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        be->timer_fd  = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        be->wake_fd   = eventfd(0u, EFD_NONBLOCK | EFD_CLOEXEC);
    } else {
        be->timer_fd  = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        be->wake_fd   = eventfd(0u, EFD_NONBLOCK | EFD_CLOEXEC);
    }

    bool prefer_1x = (gpu_tier_override == (int)IG_GPU_TIER_SOFTWARE);
    if (!ig_vk_init_device_drm(&be->vk, !headless, app_name, prefer_1x,
                               be->has_dmabuf_main_dev, be->dmabuf_dev_major, be->dmabuf_dev_minor)) {
        ig_wl_backend_destroy(be);
        return false;
    }
    ig_vk_set_text_atlas(&be->vk, &be->atlas);

    /* Detect Vulkan hardware GPU capability tier (or apply explicit --gpu-tier override) */
    ig_gpu_tier_t resolved_tier = ig_vk_detect_gpu_tier(&be->vk);
    if (gpu_tier_override >= (int)IG_GPU_TIER_SOFTWARE && gpu_tier_override <= (int)IG_GPU_TIER_FULL) {
        resolved_tier = (ig_gpu_tier_t)gpu_tier_override;
        be->gpu_tier_locked = true;
    }
    ig_ctx_set_gpu_tier(ctx, resolved_tier);

    if (IG_WL_HAS_FN(ig_linux_os_create)) be->linux_os = ig_linux_os_create(be, app_name);

    ig_backend_vtable_t vt = {
        .name               = headless ? "vulkan-headless" : "wayland-vulkan",
        .ud                 = be,
        .now_ms             = wl_now_ms,
        .now_ms_f64         = wl_now_ms_f64,
        .now_wall_clock     = wl_now_wall_clock,
        .wake               = wl_wake,
        .win_create         = wl_vtable_win_create,
        .popup_create       = wl_vtable_popup_create,
        .win_destroy        = wl_vtable_win_destroy,
        .win_set_title      = wl_vtable_win_set_title,
        .win_set_size       = wl_vtable_win_set_size,
        .win_set_route      = wl_vtable_win_set_route,
        .measure_text       = wl_vtable_measure_text,
        .measure_text_w     = wl_vtable_measure_text_w,
        .measure_text_ex    = wl_vtable_measure_text_ex,
        .measure_advance    = wl_vtable_measure_advance,
        .sans_ascent_em     = be->atlas.sans_ascent_em,
        .sans_descent_em    = be->atlas.sans_descent_em,
        .mono_ascent_em     = be->atlas.mono_ascent_em,
        .mono_descent_em    = be->atlas.mono_descent_em,
        .submit_render_plan = wl_vtable_submit_plan,
        .present            = wl_vtable_present,
        .clipboard_get      = wl_vtable_clip_get,
        .clipboard_set      = wl_vtable_clip_set,
        .open_url           = wl_vtable_open_url,
        .load_system_theme  = wl_vtable_load_system_theme,
        .sync_a11y_changes  = wl_vtable_sync_a11y,
        .compile_glsl_spv   = wl_vtable_compile_glsl_spv,
        .win_set_decoration = wl_vtable_win_set_decoration,
        .win_begin_move     = wl_vtable_win_begin_move,
        .win_begin_resize   = wl_vtable_win_begin_resize,
        .win_minimize       = wl_vtable_win_minimize,
        .win_set_maximized  = wl_vtable_win_set_maximized,
        .win_set_fullscreen = wl_vtable_win_set_fullscreen,
        .win_request_close  = wl_vtable_win_request_close,
        .win_get_state      = wl_vtable_win_get_state,
        .image_create_rgba8    = wl_vtable_image_create_rgba8,
        .image_update_rgba8    = wl_vtable_image_update_rgba8,
        .image_create_external = wl_vtable_image_create_external,
        .image_destroy         = wl_vtable_image_destroy,
    };
    if (IG_WL_HAS_FN(ig_linux_os_fill_vtable)) ig_linux_os_fill_vtable(&vt);
    ig_ctx_set_backend(ctx, &vt);
    if (pthread_mutex_init(&be->async_mu, NULL) == 0) {
        be->async_mu_inited = true;
        ig_async_set_hooks(ctx, wl_wake, be, wl_async_lock, wl_async_unlock, be);
    }
    return true;
}

void ig_wl_backend_destroy(ig_wl_backend_t *be) {
    if (!be) return;
    /* Callers destroy core ctx before backend so win_destroy/image_destroy run
     * while Vulkan/Wayland are alive; ig_ctx_destroy() clears async hooks on ctx
     * before freeing it, so never dereference a potentially-freed be->ctx here. */
    be->ctx = NULL;
    if (be->layer_ops && be->layer_ops->on_backend_destroy) {
        be->layer_ops->on_backend_destroy(be, true);
    }
    if (be->session_lock_ops && be->session_lock_ops->on_backend_destroy) {
        be->session_lock_ops->on_backend_destroy(be);
    }
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active) {
            wl_vtable_win_destroy(be, be->wins[i].handle);
        }
    }
    ig_vk_destroy(&be->vk);
    ig_text_atlas_destroy(&be->atlas);
    if (be->repeat_fd >= 0) close(be->repeat_fd);
    if (be->timer_fd  >= 0) close(be->timer_fd);
    if (be->wake_fd   >= 0) close(be->wake_fd);
    if (be->ctl_fd    >= 0) close(be->ctl_fd);
    if (be->ctl_sock_path[0] && !be->ctl_sock_keep_on_destroy) unlink(be->ctl_sock_path);
    if (be->xkb_state)  xkb_state_unref(be->xkb_state);
    if (be->xkb_keymap) xkb_keymap_unref(be->xkb_keymap);
    if (be->xkb_ctx)    xkb_context_unref(be->xkb_ctx);
    if (be->linux_os) {
        if (IG_WL_HAS_FN(ig_linux_os_destroy)) ig_linux_os_destroy(be->linux_os);
        be->linux_os = NULL;
    }
    wl_dnd_xfers_destroy_for(be);
    if (be->copy_src)   wl_data_source_destroy(be->copy_src);
    wl_offers_destroy_all_for(be);
    if (be->data_dev)   wl_data_device_destroy(be->data_dev);
    if (be->data_mgr)   wl_data_device_manager_destroy(be->data_mgr);
    if (IG_WL_HAS_FN(ig_doc_set_preedit)) {
        if (be->ti)     zwp_text_input_v3_destroy(be->ti);
        if (be->ti_mgr) zwp_text_input_manager_v3_destroy(be->ti_mgr);
    }
    if (be->dmabuf_fb)  zwp_linux_dmabuf_feedback_v1_destroy(be->dmabuf_fb);
    if (be->dmabuf)     zwp_linux_dmabuf_v1_destroy(be->dmabuf);
    if (be->cursor_dev) wp_cursor_shape_device_v1_destroy(be->cursor_dev);
    if (be->cursor_mgr) wp_cursor_shape_manager_v1_destroy(be->cursor_mgr);
    if (be->frac_mgr)   wp_fractional_scale_manager_v1_destroy(be->frac_mgr);
    if (be->viewporter) wp_viewporter_destroy(be->viewporter);
    if (be->layer_ops && be->layer_ops->on_backend_destroy) {
        be->layer_ops->on_backend_destroy(be, false);
    }
    if (be->xdg_dec_mgr) zxdg_decoration_manager_v1_destroy(be->xdg_dec_mgr);
    if (be->xdg_base)   xdg_wm_base_destroy(be->xdg_base);
    if (be->ptr)        wl_pointer_destroy(be->ptr);
    if (be->kbd)        wl_keyboard_destroy(be->kbd);
    wl_touch_state_destroy_for(be);
    if (be->seat)       wl_seat_destroy(be->seat);
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active) {
            wl_output_release_proxy(&be->outputs[i]);
            memset(&be->outputs[i], 0, sizeof(be->outputs[i]));
        }
    }
    if (be->shm)        wl_shm_destroy(be->shm);
    if (be->comp)       wl_compositor_destroy(be->comp);
    if (be->reg)        wl_registry_destroy(be->reg);
    if (be->dpy) {
        if (be->session_lock_needs_sync && !be->in_wl_dispatch && wl_display_get_error(be->dpy) == 0) {
            wl_display_roundtrip(be->dpy);
        }
        wl_display_disconnect(be->dpy);
    }
    if (be->async_mu_inited) {
        (void)pthread_mutex_destroy(&be->async_mu);
        be->async_mu_inited = false;
    }
    memset(be, 0, sizeof(*be));
}

#include "ig_wayland_fit.h"

static bool wl_backend_render_win_ex(ig_wl_backend_t *be, ig_win_t win, bool force_compile,
                                     const char *headless_png_out, uint8_t *out_rgba8_or_null,
                                     bool *out_presented) {
    if (out_presented) *out_presented = false;
    if (!be || !be->ctx) return false;
    if (be->has_pending_gpu_hotswap) {
        uint64_t target_dev = be->pending_gpu_dev;
        be->has_pending_gpu_hotswap = false;
        (void)ig_wl_backend_migrate_to_drm_dev(be, target_dev);
        force_compile = true;
    }
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->configured) return false;

    float dpi = ig_win_dpi_scale(be->ctx, win);
    if (dpi < 0.25f) dpi = w->dpi_scale > 0.25f ? w->dpi_scale : 1.0f;
    if (fabsf(be->atlas.measure_dpi_scale - dpi) > 0.005f) {
        be->atlas.measure_dpi_scale = dpi;
        ig_win_resize(be->ctx, win, w->logical_w, w->logical_h, dpi);
        /* Multi-window mixed-DPI safety: invalidate stale cached text metrics from another window's scale */
        ig_node_t r = ig_win_root(be->ctx, win);
        if (!ig_node_is_null(r)) {
            ig_node_mark_dirty(be->ctx, r, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
        }
    }

    if ((w->fit_content_w || w->fit_content_h) && (w->is_layer || w->is_popup)) {
        ig_wl_fit_status_t fstat = wl_fit_apply_before_render(be, w, force_compile);
        if (fstat == IG_WL_FIT_WAIT_CONFIGURE) {
            return true;
        }
        if (fstat == IG_WL_FIT_RESIZED) {
            force_compile = true;
        }
    }

    /* Sync logical/DPI changes from ctx->wins into physical surface if needed */
    float lw = 0.0f, lh = 0.0f;
    ig_win_size(be->ctx, win, &lw, &lh);
    dpi = ig_win_dpi_scale(be->ctx, win);
    uint32_t pw = (uint32_t)lroundf(lw * dpi); if (pw < 1u) pw = 1u;
    uint32_t ph = (uint32_t)lroundf(lh * dpi); if (ph < 1u) ph = 1u;
    if (!be->headless && w->is_lock && w->wl_surf && w->vk_surf.surface == VK_NULL_HANDLE) {
        w->logical_w = lw; w->logical_h = lh; w->dpi_scale = dpi;
        w->phys_w = pw; w->phys_h = ph;
        w->needs_resize = false;
        if (!ig_vk_surf_init_wayland_ex(&be->vk, &w->vk_surf, be->dpy, w->wl_surf,
                                        pw, ph, w->transparent)) {
            w->needs_resize = true;
            return false;
        }
        wl_win_sync_output_subpixel(be, w);
        force_compile = true;
    } else if (!be->headless && !w->vk_surf.headless && w->wl_surf &&
               w->vk_surf.surface == VK_NULL_HANDLE) {
        w->logical_w = lw; w->logical_h = lh; w->dpi_scale = dpi;
        w->phys_w = pw; w->phys_h = ph;
        w->needs_resize = false;
        if (!ig_vk_surf_recreate_after_hotswap(&be->vk, &w->vk_surf, be->dpy, w->wl_surf, pw, ph)) {
            w->needs_resize = true;
            return false;
        }
        wl_win_sync_output_subpixel(be, w);
        force_compile = true;
    } else if (pw != w->phys_w || ph != w->phys_h || w->needs_resize) {
        w->logical_w = lw; w->logical_h = lh; w->dpi_scale = dpi;
        w->phys_w = pw; w->phys_h = ph;
        w->needs_resize = false;
        if (!ig_vk_surf_resize(&be->vk, &w->vk_surf, pw, ph)) {
            w->needs_resize = true;
            return false;
        }
        force_compile = true;
    }

    ig_frame_begin(be->ctx);
    ig_layout_solve(be->ctx, win);
    if (!be->headless) wl_ime_sync(be);
    bool compiled = ig_render_plan_compile(be->ctx, win, &w->plan, force_compile);
    ig_frame_end(be->ctx);

    if (!compiled && !force_compile) {
        /* Skipped clean frames (e.g. 30 Hz throttled backdrops) must not inflate DRS wall_dt. */
        if (w == &be->wins[0]) be->last_anim_present_ms = 0.0;
        return true;
    }

    const ig_tokens_t *tok = ig_ctx_tokens(be->ctx);
    float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (!w->transparent) {
        clear[0] = tok->surface_base.r;
        clear[1] = tok->surface_base.g;
        clear[2] = tok->surface_base.b;
        clear[3] = 1.0f;
    }
    float t_sec = (float)(wl_now_ms(be) - be->start_ms) * 0.001f;
    double rt0 = wl_now_ms_f64(be);
    bool ok = ig_vk_render_plan(&be->vk, &w->vk_surf, &w->plan, w->dpi_scale, tok->is_dark, t_sec,
                                 clear, headless_png_out, out_rgba8_or_null);
    if (ok && !be->headless && w->vk_surf.headless && w->wl_surf && w->configured) {
        wl_surface_commit(w->wl_surf);
    }
    double rt1 = wl_now_ms_f64(be);
    double render_ms = rt1 - rt0;
    if (ok && !be->headless) {
        double sample_ms = render_ms;
        if (w == &be->wins[0] && ig_ctx_has_active_frame_cbs(be->ctx)) {
            if (be->last_anim_present_ms > 0.0) {
                double wall_dt = rt1 - be->last_anim_present_ms;
                if (wall_dt > sample_ms && wall_dt < 1000.0) sample_ms = wall_dt;
            }
            be->last_anim_present_ms = rt1;
            ig_ctx_report_frame_ms(be->ctx, (float)sample_ms);
        }
        if (!be->gpu_tier_locked && ig_ctx_gpu_tier(be->ctx) == IG_GPU_TIER_FULL) {
            if (ig_shader_dynamic_scale_can_step_down(be->ctx)) {
                be->slow_frame_streak = 0u;
            } else if (render_ms > 28.0) {
                be->slow_frame_streak++;
                if (be->slow_frame_streak >= 20u) {
                    ig_ctx_set_gpu_tier(be->ctx, IG_GPU_TIER_LOW_POWER);
                    be->slow_frame_streak = 0u;
                }
            } else {
                be->slow_frame_streak = 0u;
            }
        }
    }
    if (w->vk_surf.swapchain_out_of_date) {
        w->needs_resize = true;
    }
    if (ok) {
        w->has_presented = true;
        if (out_presented) *out_presented = true;
    }
    return ok;
}

bool ig_wl_backend_render_win(ig_wl_backend_t *be, ig_win_t win, bool force_compile,
                               const char *headless_png_out, uint8_t *out_rgba8_or_null) {
    return wl_backend_render_win_ex(be, win, force_compile, headless_png_out, out_rgba8_or_null, NULL);
}

bool ig_wl_backend_win_phys_size(const ig_wl_backend_t *be, ig_win_t win,
                                  uint32_t *out_w, uint32_t *out_h) {
    if (!be) return false;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && ig_win_eq(be->wins[i].handle, win)) {
            if (out_w) *out_w = be->wins[i].phys_w;
            if (out_h) *out_h = be->wins[i].phys_h;
            return true;
        }
    }
    return false;
}

uint32_t ig_wl_backend_mods(const ig_wl_backend_t *be) {
    return be ? be->mods : 0u;
}

/* ==================== Monitor Enumeration & Hotplug API ==================== */

uint32_t ig_wl_backend_output_count(const ig_wl_backend_t *be) {
    if (!be) return 0u;
    uint32_t n = 0u;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active) n++;
    }
    return n;
}

const ig_wl_output_info_t *ig_wl_backend_output_get(const ig_wl_backend_t *be, uint32_t index) {
    if (!be) return NULL;
    uint32_t seen = 0u;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (!be->outputs[i].active) continue;
        if (seen == index) return &be->outputs[i];
        seen++;
    }
    return NULL;
}

const ig_wl_output_info_t *ig_wl_backend_find_output_by_name(const ig_wl_backend_t *be, const char *name) {
    if (!be || !name || !name[0]) return NULL;
    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (be->outputs[i].active && strcmp(be->outputs[i].name, name) == 0) {
            return &be->outputs[i];
        }
    }
    return NULL;
}

void ig_wl_backend_set_output_callbacks(ig_wl_backend_t *be,
                                        ig_wl_output_fn on_added,
                                        ig_wl_output_fn on_removed,
                                        void *ud) {
    if (!be) return;
    be->on_output_added   = on_added;
    be->on_output_removed = on_removed;
    be->on_output_ud      = ud;
}

/* ==================== Multi-Surface wlr-layer-shell API ==================== */

static bool wl_layer_op_win_create(ig_wl_backend_t *be, ig_wl_win_t *slot,
                                   const ig_wl_layer_desc_t *ld) {
    if (!be->comp || !be->layer_shell) return false;
    struct wl_output *target_out = NULL;
    if (ld->output_name && ld->output_name[0]) {
        const ig_wl_output_info_t *oi = ig_wl_backend_find_output_by_name(be, ld->output_name);
        if (!oi || !oi->wl_out) return false;
        target_out = oi->wl_out;
    }
    slot->wl_surf = wl_compositor_create_surface(be->comp);
    if (!slot->wl_surf) return false;
    wl_surface_add_listener(slot->wl_surf, &k_wl_surf_l, slot);
    if (slot->transparent) {
        wl_surface_set_opaque_region(slot->wl_surf, NULL);
    }
    const char *ns = (ld->namespace_name && ld->namespace_name[0]) ? ld->namespace_name : "igni";
    slot->layer_surf = zwlr_layer_shell_v1_get_layer_surface(
        be->layer_shell, slot->wl_surf, target_out, (uint32_t)ld->layer, ns);
    if (!slot->layer_surf) return false;
    zwlr_layer_surface_v1_add_listener(slot->layer_surf, &k_layer_surf_l, slot);
    bool stretch_x = ((ld->anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) ==
                      (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT));
    bool stretch_y = ((ld->anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) ==
                      (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM));
    uint32_t init_req_w = ld->width;
    uint32_t init_req_h = ld->height;
    if (!stretch_x && init_req_w == 0u && ld->fit_content_w) {
        init_req_w = ld->min_width > 0u ? ld->min_width : 64u;
    }
    if (!stretch_y && init_req_h == 0u && ld->fit_content_h) {
        init_req_h = ld->min_height > 0u ? ld->min_height : 64u;
    }
    slot->layer_req_w = init_req_w;
    slot->layer_req_h = init_req_h;
    zwlr_layer_surface_v1_set_size(slot->layer_surf, init_req_w, init_req_h);
    zwlr_layer_surface_v1_set_anchor(slot->layer_surf, ld->anchor);
    zwlr_layer_surface_v1_set_margin(slot->layer_surf, ld->margin_top, ld->margin_right,
                                     ld->margin_bottom, ld->margin_left);
    zwlr_layer_surface_v1_set_exclusive_zone(slot->layer_surf, ld->exclusive_zone);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        slot->layer_surf, wl_kb_mode_for_protocol(be, ld->keyboard_interactivity));

    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        if (slot->frac_scale) wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }

    wl_surface_commit(slot->wl_surf);
    wl_display_roundtrip(be->dpy);
    if (slot->close_requested) return false;
    sync_win_surface_scale(slot);
    slot->needs_resize = false;
    bool vk_ok = be->vk_headless_fallback
        ? ig_vk_surf_init_headless_ex(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h, slot->transparent)
        : ig_vk_surf_init_wayland_ex(&be->vk, &slot->vk_surf, be->dpy, slot->wl_surf,
                                     slot->phys_w, slot->phys_h, slot->transparent);
    if (!vk_ok) return false;
    wl_win_sync_output_subpixel(be, slot);
    return true;
}

static void wl_layer_op_popup_parent(ig_wl_win_t *parent, struct xdg_popup *pop) {
    if (parent && parent->layer_surf && pop) {
        zwlr_layer_surface_v1_get_popup(parent->layer_surf, pop);
    }
}

static void wl_layer_op_set_size(ig_wl_win_t *w, uint32_t req_w, uint32_t req_h) {
    if (w && w->layer_surf) {
        zwlr_layer_surface_v1_set_size(w->layer_surf, req_w, req_h);
    }
}

static void wl_layer_op_win_destroy(ig_wl_backend_t *be, ig_wl_win_t *w) {
    (void)be;
    if (w && w->layer_surf) {
        zwlr_layer_surface_v1_destroy(w->layer_surf);
        w->layer_surf = NULL;
    }
}

static void wl_layer_op_backend_destroy(ig_wl_backend_t *be, bool pre_windows) {
    if (!be) return;
    if (pre_windows) {
        while (be->dismiss_backdrops) {
            ig_wl_dismiss_backdrop_destroy(be->dismiss_backdrops);
        }
        return;
    }
    if (be->layer_shell) {
        if (be->layer_shell_ver >= 3u) zwlr_layer_shell_v1_destroy(be->layer_shell);
        else                           wl_proxy_destroy((struct wl_proxy *)be->layer_shell);
        be->layer_shell = NULL;
    }
    be->layer_ops = NULL;
}

static const ig_wl_layer_ops_t k_layer_ops = {
    .on_win_create      = wl_layer_op_win_create,
    .on_popup_parent    = wl_layer_op_popup_parent,
    .on_set_size        = wl_layer_op_set_size,
    .on_win_destroy     = wl_layer_op_win_destroy,
    .on_backend_destroy = wl_layer_op_backend_destroy,
};

static bool wl_ensure_layer_shell(ig_wl_backend_t *be) {
    if (!be) return false;
    be->layer_ops = &k_layer_ops;
    if (be->headless || be->layer_shell != NULL) return true;
    if (!be->reg || be->layer_shell_global == 0u) return false;
    uint32_t ver = be->layer_shell_ver > 0u ? be->layer_shell_ver : 1u;
    be->layer_shell = (struct zwlr_layer_shell_v1 *)wl_registry_bind(
        be->reg, be->layer_shell_global, &zwlr_layer_shell_v1_interface, ver);
    return be->layer_shell != NULL;
}

bool ig_wl_backend_has_layer_shell(const ig_wl_backend_t *be) {
    if (!be) return false;
    return be->headless || (be->layer_shell != NULL) || (be->layer_shell_global != 0u);
}

ig_win_t ig_wl_layer_create(ig_wl_backend_t *be, const ig_wl_layer_desc_t *desc) {
    if (!be || !be->ctx || !desc) return IG_WIN_NULL;
    if (!wl_ensure_layer_shell(be)) return IG_WIN_NULL;
    if (!be->headless && (!be->comp || !be->layer_shell)) return IG_WIN_NULL;

    const ig_wl_output_info_t *out = NULL;
    if (desc->output_name && desc->output_name[0]) {
        out = ig_wl_backend_find_output_by_name(be, desc->output_name);
        if (!be->headless && (!out || !out->wl_out)) return IG_WIN_NULL;
    }

    float init_dpi = (out && out->scale > 0) ? (float)out->scale : 1.0f;
    float init_w   = desc->width > 0u ? (float)desc->width : 1.0f;
    float init_h   = desc->height > 0u ? (float)desc->height : 1.0f;
    if (be->headless) {
        bool stretch_x = ((desc->anchor & (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT)) ==
                          (IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT));
        bool stretch_y = ((desc->anchor & (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM)) ==
                          (IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM));
        if (desc->width == 0u) {
            if (out && out->logical_w > 0) init_w = (float)out->logical_w;
            else init_w = stretch_x ? 1920.0f : 320.0f;
        }
        if (desc->height == 0u) {
            if (out && out->logical_h > 0) init_h = (float)out->logical_h;
            else init_h = stretch_y ? 1080.0f : 40.0f;
        }
    }

    const char *title = (desc->namespace_name && desc->namespace_name[0]) ? desc->namespace_name : "igni-layer";
    if (desc->fit_content_w || desc->fit_content_h) {
        be->measure_win_content_fn = ig_layout_measure_win_content;
        be->set_win_edge_scroll_fn = ig_layout_set_win_edge_scroll;
    }
    be->pending_layer_desc    = desc;
    be->pending_win_create_ok = false;
    ig_win_t win = ig_win_create(be->ctx, title, init_w, init_h, init_dpi);
    be->pending_layer_desc    = NULL;

    if (ig_win_is_null(win) || !be->pending_win_create_ok) {
        if (!ig_win_is_null(win) && ig_win_is_alive(be->ctx, win)) {
            ig_win_destroy(be->ctx, win);
        }
        return IG_WIN_NULL;
    }
    return win;
}

void ig_wl_win_destroy(ig_wl_backend_t *be, ig_win_t win) {
    if (!be || ig_win_is_null(win)) return;
    if (be->ctx && ig_win_is_alive(be->ctx, win)) {
        ig_win_destroy(be->ctx, win);
    } else {
        wl_vtable_win_destroy(be, win);
    }
}

bool ig_wl_win_set_transparent(ig_wl_backend_t *be, ig_win_t win, bool transparent) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active) return false;
    if (w->is_lock && transparent) return false;
    if (w->transparent == transparent && w->vk_surf.transparent == transparent) return true;
    w->transparent = transparent;
    w->vk_surf.transparent = transparent;
    wl_win_sync_output_subpixel(be, w);
    if (w->wl_surf && transparent) {
        wl_surface_set_opaque_region(w->wl_surf, NULL);
    }
    w->needs_resize = true;
    if (be->headless) {
        (void)ig_vk_surf_resize(&be->vk, &w->vk_surf, w->phys_w, w->phys_h);
        w->needs_resize = false;
    }
    return true;
}

bool ig_wl_layer_set_size(ig_wl_backend_t *be, ig_win_t win, uint32_t width, uint32_t height) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || !w->is_layer) return false;
    w->layer_req_w = width;
    w->layer_req_h = height;
    if (w->layer_surf && w->wl_surf) {
        zwlr_layer_surface_v1_set_size(w->layer_surf, width, height);
        wl_surface_commit(w->wl_surf);
    } else if (be->headless) {
        if (width > 0u)  w->logical_w = (float)width;
        if (height > 0u) w->logical_h = (float)height;
        sync_win_surface_scale(w);
        if (w->needs_resize) {
            (void)ig_vk_surf_resize(&be->vk, &w->vk_surf, w->phys_w, w->phys_h);
            w->needs_resize = false;
        }
    }
    return true;
}

bool ig_wl_layer_set_anchor(ig_wl_backend_t *be, ig_win_t win, uint32_t anchor) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || !w->is_layer) return false;
    w->layer_anchor = anchor;
    if (w->fit_content_w || w->fit_content_h) {
        w->fit_clamp_w = 0u;
        w->fit_clamp_h = 0u;
        w->fit_dirty   = true;
    }
    if (w->layer_surf && w->wl_surf) {
        zwlr_layer_surface_v1_set_anchor(w->layer_surf, anchor);
        wl_surface_commit(w->wl_surf);
    }
    return true;
}

bool ig_wl_layer_set_margin(ig_wl_backend_t *be, ig_win_t win,
                            int32_t top, int32_t right, int32_t bottom, int32_t left) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || !w->is_layer) return false;
    w->layer_margin_top    = top;
    w->layer_margin_right  = right;
    w->layer_margin_bottom = bottom;
    w->layer_margin_left   = left;
    if (w->fit_content_w || w->fit_content_h) {
        w->fit_clamp_w = 0u;
        w->fit_clamp_h = 0u;
        w->fit_dirty   = true;
    }
    if (w->layer_surf && w->wl_surf) {
        zwlr_layer_surface_v1_set_margin(w->layer_surf, top, right, bottom, left);
        wl_surface_commit(w->wl_surf);
    }
    return true;
}

bool ig_wl_layer_set_exclusive_zone(ig_wl_backend_t *be, ig_win_t win, int32_t zone) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || !w->is_layer) return false;
    w->layer_exclusive_zone = zone;
    if (w->fit_content_w || w->fit_content_h) {
        w->fit_clamp_w = 0u;
        w->fit_clamp_h = 0u;
        w->fit_dirty   = true;
    }
    if (w->layer_surf && w->wl_surf) {
        zwlr_layer_surface_v1_set_exclusive_zone(w->layer_surf, zone);
        wl_surface_commit(w->wl_surf);
    }
    return true;
}

bool ig_wl_layer_set_keyboard_interactivity(ig_wl_backend_t *be, ig_win_t win, ig_wl_kb_mode_t mode) {
    ig_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->active || !w->is_layer) return false;
    w->layer_kb_mode = mode;
    if (w->layer_surf && w->wl_surf) {
        zwlr_layer_surface_v1_set_keyboard_interactivity(w->layer_surf, wl_kb_mode_for_protocol(be, mode));
        wl_surface_commit(w->wl_surf);
    }
    return true;
}

/* ==================== Zero-VRAM 1x1 wl_shm Dismiss Backdrop ==================== */

static int wl_create_anon_shm_fd(size_t sz) {
    int fd = memfd_create("igni-dismiss", MFD_CLOEXEC);
    if (fd < 0) {
        char tmpl[] = "/tmp/igni-shm-XXXXXX";
        fd = mkstemp(tmpl);
        if (fd >= 0) {
            (void)unlink(tmpl);
            (void)fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
    }
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t)sz) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void dismiss_layer_configure(void *data, struct zwlr_layer_surface_v1 *ls,
                                    uint32_t serial, uint32_t width, uint32_t height) {
    ig_wl_dismiss_backdrop_t *bd = (ig_wl_dismiss_backdrop_t *)data;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
    if (!bd || !bd->active) return;
    bd->width      = width > 0u ? width : 1u;
    bd->height     = height > 0u ? height : 1u;
    bd->configured = true;
    if (bd->viewport) {
        wp_viewport_set_destination(bd->viewport, (int32_t)bd->width, (int32_t)bd->height);
    }
    if (bd->wl_surf && bd->shm_buf) {
        wl_surface_attach(bd->wl_surf, bd->shm_buf, 0, 0);
        wl_surface_damage(bd->wl_surf, 0, 0, INT32_MAX, INT32_MAX);
        wl_surface_commit(bd->wl_surf);
    }
}

static void dismiss_layer_closed(void *data, struct zwlr_layer_surface_v1 *ls) {
    (void)ls;
    ig_wl_dismiss_backdrop_t *bd = (ig_wl_dismiss_backdrop_t *)data;
    if (!bd || !bd->active) return;
    bd->active = false;
    ig_wl_backend_t *be = bd->be;
    if (be && be->ptr_dismiss == bd) be->ptr_dismiss = NULL;
    if (bd->creating) return;
    ig_wl_dismiss_fn fn = bd->on_dismiss;
    void *ud = bd->ud;
    if (fn) fn(be, bd, ud);
}

static const struct zwlr_layer_surface_v1_listener k_dismiss_layer_l = {
    .configure = dismiss_layer_configure,
    .closed    = dismiss_layer_closed,
};

ig_wl_dismiss_backdrop_t *ig_wl_dismiss_backdrop_create(ig_wl_backend_t *be,
                                                         const char *output_name,
                                                         ig_wl_layer_t layer,
                                                         ig_wl_dismiss_fn on_dismiss,
                                                         void *ud) {
    if (!be || !wl_ensure_layer_shell(be)) return NULL;
    if (!be->headless && (!be->comp || !be->layer_shell || !be->shm || !be->viewporter)) return NULL;

    struct wl_output *target_out = NULL;
    if (output_name && output_name[0]) {
        const ig_wl_output_info_t *oi = ig_wl_backend_find_output_by_name(be, output_name);
        if (!be->headless && (!oi || !oi->wl_out)) return NULL;
        if (oi) target_out = oi->wl_out;
    }

    ig_wl_dismiss_backdrop_t *bd = (ig_wl_dismiss_backdrop_t *)calloc(1u, sizeof(*bd));
    if (!bd) return NULL;
    bd->active     = true;
    bd->be         = be;
    bd->shm_fd     = -1;
    bd->on_dismiss = on_dismiss;
    bd->ud         = ud;

    bd->next = be->dismiss_backdrops;
    be->dismiss_backdrops = bd;

    if (be->headless) {
        bd->configured = true;
        bd->width      = 1920u;
        bd->height     = 1080u;
        return bd;
    }

    /* 1x1 transparent ARGB8888 pixel = 4 bytes CPU shm, 0 B Vulkan/dGPU VRAM */
    bd->shm_size = 4u;
    bd->shm_fd   = wl_create_anon_shm_fd(bd->shm_size);
    if (bd->shm_fd < 0) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }
    bd->shm_map = mmap(NULL, bd->shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, bd->shm_fd, 0);
    if (bd->shm_map == MAP_FAILED) {
        bd->shm_map = NULL;
        ig_wl_dismiss_backdrop_destroy(bd);
        return NULL;
    }
    memset(bd->shm_map, 0, bd->shm_size);

    bd->shm_pool = wl_shm_create_pool(be->shm, bd->shm_fd, (int32_t)bd->shm_size);
    if (!bd->shm_pool) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }
    bd->shm_buf = wl_shm_pool_create_buffer(bd->shm_pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    if (!bd->shm_buf) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }

    bd->wl_surf = wl_compositor_create_surface(be->comp);
    if (!bd->wl_surf) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }
    wl_surface_set_opaque_region(bd->wl_surf, NULL);

    bd->layer_surf = zwlr_layer_shell_v1_get_layer_surface(
        be->layer_shell, bd->wl_surf, target_out, (uint32_t)layer, "igni-dismiss");
    if (!bd->layer_surf) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }
    zwlr_layer_surface_v1_add_listener(bd->layer_surf, &k_dismiss_layer_l, bd);
    zwlr_layer_surface_v1_set_anchor(bd->layer_surf,
        IG_WL_ANCHOR_TOP | IG_WL_ANCHOR_BOTTOM | IG_WL_ANCHOR_LEFT | IG_WL_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(bd->layer_surf, 0u, 0u);
    zwlr_layer_surface_v1_set_exclusive_zone(bd->layer_surf, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(
        bd->layer_surf, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);

    bd->viewport = wp_viewporter_get_viewport(be->viewporter, bd->wl_surf);
    if (!bd->viewport) { ig_wl_dismiss_backdrop_destroy(bd); return NULL; }

    bd->creating = true;
    wl_surface_commit(bd->wl_surf);
    wl_display_roundtrip(be->dpy);
    bd->creating = false;
    if (!bd->active) {
        ig_wl_dismiss_backdrop_destroy(bd);
        return NULL;
    }
    return bd;
}

void ig_wl_dismiss_backdrop_destroy(ig_wl_dismiss_backdrop_t *bd) {
    if (!bd) return;
    ig_wl_backend_t *be = bd->be;
    if (be) {
        if (be->ptr_dismiss == bd) be->ptr_dismiss = NULL;
        ig_wl_dismiss_backdrop_t **pp = &be->dismiss_backdrops;
        while (*pp) {
            if (*pp == bd) {
                *pp = bd->next;
                break;
            }
            pp = &(*pp)->next;
        }
    }
    bd->active = false;
    if (bd->viewport)   wp_viewport_destroy(bd->viewport);
    if (bd->layer_surf) zwlr_layer_surface_v1_destroy(bd->layer_surf);
    if (bd->wl_surf)    wl_surface_destroy(bd->wl_surf);
    if (bd->shm_buf)    wl_buffer_destroy(bd->shm_buf);
    if (bd->shm_pool)   wl_shm_pool_destroy(bd->shm_pool);
    if (bd->shm_map && bd->shm_size > 0u) munmap(bd->shm_map, bd->shm_size);
    if (bd->shm_fd >= 0) close(bd->shm_fd);
    free(bd);
}

/* ==================== Multi-Output ext-session-lock-v1 API ==================== */

static void wl_session_lock_destroy_all_surfaces(ig_wl_backend_t *be, bool invoke_callbacks) {
    if (!be) return;
    void (*on_dest)(ig_wl_backend_t *, ig_win_t, const ig_wl_output_info_t *, void *) =
        invoke_callbacks ? be->session_lock_desc.on_surface_destroyed : NULL;
    void *ud = be->session_lock_desc.ud;

    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (!be->wins[i].active || !be->wins[i].is_lock) continue;
        ig_win_t h = be->wins[i].handle;
        uint32_t out_global = be->wins[i].lock_output_global;
        if (on_dest) {
            const ig_wl_output_info_t *oi = NULL;
            for (uint32_t j = 0u; j < IG_WL_MAX_OUTPUTS; j++) {
                if (be->outputs[j].active && be->outputs[j].global_name == out_global) {
                    oi = &be->outputs[j];
                    break;
                }
            }
            on_dest(be, h, oi, ud);
        }
        ig_wl_win_destroy(be, h);
    }
}

static void session_lock_on_locked(void *data, struct ext_session_lock_v1 *lock) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || be->session_lock != lock) return;
    be->session_locked = true;
    void (*cb)(ig_wl_backend_t *, void *) = be->session_lock_desc.on_locked;
    void *ud = be->session_lock_desc.ud;
    if (cb) cb(be, ud);
}

static void session_lock_on_finished(void *data, struct ext_session_lock_v1 *lock) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)data;
    if (!be || be->session_lock != lock || be->session_lock_tearing_down) return;
    be->session_lock_tearing_down = true;
    bool was_locked = be->session_locked;
    void (*on_fin)(ig_wl_backend_t *, void *) = be->session_lock_desc.on_finished;
    void *ud = be->session_lock_desc.ud;

    wl_session_lock_destroy_all_surfaces(be, true);

    be->session_lock   = NULL;
    be->session_locked = false;
    memset(&be->session_lock_desc, 0, sizeof(be->session_lock_desc));

    /* Per ext-session-lock-v1: unlock_and_destroy ONLY if locked was received;
     * otherwise destroy (never unlock_and_destroy on compositor rejection). */
    if (was_locked) {
        ext_session_lock_v1_unlock_and_destroy(lock);
    } else {
        ext_session_lock_v1_destroy(lock);
    }
    if (be->dpy) wl_display_flush(be->dpy);
    be->session_lock_tearing_down = false;

    if (on_fin) on_fin(be, ud);
    /* Do NOT touch `be` after on_fin — caller may have destroyed the backend! */
}

static const struct ext_session_lock_v1_listener k_session_lock_l = {
    .locked   = session_lock_on_locked,
    .finished = session_lock_on_finished,
};

bool ig_wl_backend_has_session_lock(const ig_wl_backend_t *be) {
    return be != NULL && (be->session_lock_mgr != NULL || be->session_lock_mgr_global != 0u);
}

bool ig_wl_session_lock_is_active(const ig_wl_backend_t *be) {
    return be != NULL && be->session_lock != NULL;
}

bool ig_wl_session_lock_is_locked(const ig_wl_backend_t *be) {
    return be != NULL && be->session_lock != NULL && be->session_locked;
}

ig_win_t ig_wl_session_lock_win_for_output(const ig_wl_backend_t *be, uint32_t output_global_name) {
    if (!be || output_global_name == 0u) return IG_WIN_NULL;
    for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].is_lock &&
            be->wins[i].lock_output_global == output_global_name) {
            return be->wins[i].handle;
        }
    }
    return IG_WIN_NULL;
}

static ig_win_t wl_session_lock_ensure_surface(ig_wl_backend_t *be, const ig_wl_output_info_t *out) {
    if (!be || !be->ctx || !be->session_lock || be->session_lock_tearing_down) return IG_WIN_NULL;
    if (!out || !out->active || !out->wl_out || out->global_name == 0u) return IG_WIN_NULL;

    ig_win_t existing = ig_wl_session_lock_win_for_output(be, out->global_name);
    if (!ig_win_is_null(existing)) return existing;

    float init_w = out->logical_w > 0 ? (float)out->logical_w : (out->width > 0 ? (float)out->width : 1920.0f);
    float init_h = out->logical_h > 0 ? (float)out->logical_h : (out->height > 0 ? (float)out->height : 1080.0f);
    float init_dpi = (be->viewporter && out->scale > 0) ? (float)out->scale : 1.0f;
    const char *title = out->name[0] ? out->name : "igni-session-lock";

    be->pending_lock_output   = out;
    be->pending_win_create_ok = false;
    ig_win_t win = ig_win_create(be->ctx, title, init_w, init_h, init_dpi);
    be->pending_lock_output   = NULL;

    if (ig_win_is_null(win) || !be->pending_win_create_ok) {
        if (!ig_win_is_null(win) && ig_win_is_alive(be->ctx, win)) {
            ig_win_destroy(be->ctx, win);
        }
        return IG_WIN_NULL;
    }

    if (be->dpy) wl_display_flush(be->dpy);
    void (*on_created)(ig_wl_backend_t *, ig_win_t, const ig_wl_output_info_t *, void *) =
        be->session_lock_desc.on_surface_created;
    void *ud = be->session_lock_desc.ud;
    if (on_created) on_created(be, win, out, ud);
    return win;
}

static void wl_session_lock_op_output_done(ig_wl_backend_t *be, const ig_wl_output_info_t *out) {
    if (be && be->session_lock && !be->session_lock_tearing_down) {
        (void)wl_session_lock_ensure_surface(be, out);
    }
}

static void wl_session_lock_op_output_removed(ig_wl_backend_t *be, uint32_t global_name,
                                              const ig_wl_output_info_t *snap) {
    if (!be || !be->session_lock || be->session_lock_tearing_down) return;
    ig_win_t lwin = ig_wl_session_lock_win_for_output(be, global_name);
    if (ig_win_is_null(lwin)) return;
    void (*on_dest)(ig_wl_backend_t *, ig_win_t, const ig_wl_output_info_t *, void *) =
        be->session_lock_desc.on_surface_destroyed;
    void *lock_ud = be->session_lock_desc.ud;
    if (on_dest) on_dest(be, lwin, snap, lock_ud);
    ig_wl_win_destroy(be, lwin);
    if (be->dpy) wl_display_flush(be->dpy);
}

static bool wl_session_lock_op_win_create(ig_wl_backend_t *be, ig_wl_win_t *slot,
                                          const ig_wl_output_info_t *lock_out) {
    if (!be->comp || !be->session_lock || !lock_out->wl_out) return false;
    slot->wl_surf = wl_compositor_create_surface(be->comp);
    if (!slot->wl_surf) return false;
    wl_surface_add_listener(slot->wl_surf, &k_wl_surf_l, slot);
    slot->lock_surf = ext_session_lock_v1_get_lock_surface(
        be->session_lock, slot->wl_surf, lock_out->wl_out);
    if (!slot->lock_surf) return false;
    ext_session_lock_surface_v1_add_listener(slot->lock_surf, &k_lock_surf_l, slot);
    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        if (slot->frac_scale) wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }
    /* Per ext-session-lock-v1: DO NOT commit wl_surface before first ack_configure!
     * Vulkan swapchain creation is deferred until the first render after configure. */
    slot->configured   = false;
    slot->needs_resize = true;
    return true;
}

static void wl_session_lock_op_win_destroy(ig_wl_backend_t *be, ig_wl_win_t *w) {
    (void)be;
    if (w && w->lock_surf) {
        ext_session_lock_surface_v1_destroy(w->lock_surf);
        w->lock_surf = NULL;
    }
}

static void wl_session_lock_op_backend_destroy(ig_wl_backend_t *be) {
    if (!be) return;
    if (be->session_lock) {
        struct ext_session_lock_v1 *lock = be->session_lock;
        bool was_locked = be->session_locked;
        be->session_lock = NULL;
        be->session_locked = false;
        memset(&be->session_lock_desc, 0, sizeof(be->session_lock_desc));
        for (uint32_t i = 0u; i < IG_WL_MAX_WINDOWS; i++) {
            if (be->wins[i].active && be->wins[i].is_lock) {
                wl_vtable_win_destroy(be, be->wins[i].handle);
            }
        }
        if (was_locked) {
            ext_session_lock_v1_unlock_and_destroy(lock);
            be->session_lock_needs_sync = true;
        } else {
            ext_session_lock_v1_destroy(lock);
        }
        if (be->dpy) wl_display_flush(be->dpy);
    }
    if (be->session_lock_mgr) {
        ext_session_lock_manager_v1_destroy(be->session_lock_mgr);
        be->session_lock_mgr = NULL;
    }
    be->session_lock_ops = NULL;
}

static const ig_wl_session_lock_ops_t k_session_lock_ops = {
    .on_output_done     = wl_session_lock_op_output_done,
    .on_output_removed  = wl_session_lock_op_output_removed,
    .on_win_create      = wl_session_lock_op_win_create,
    .on_win_destroy     = wl_session_lock_op_win_destroy,
    .on_backend_destroy = wl_session_lock_op_backend_destroy,
};

bool ig_wl_session_lock_acquire(ig_wl_backend_t *be, const ig_wl_session_lock_desc_t *desc) {
    if (!be || !be->ctx || !be->comp || be->session_lock != NULL) {
        return false;
    }
    if (!be->session_lock_mgr) {
        if (!be->reg || be->session_lock_mgr_global == 0u) return false;
        be->session_lock_mgr = (struct ext_session_lock_manager_v1 *)wl_registry_bind(
            be->reg, be->session_lock_mgr_global, &ext_session_lock_manager_v1_interface, 1u);
        if (!be->session_lock_mgr) return false;
    }
    be->session_lock_ops          = &k_session_lock_ops;
    be->session_lock_desc         = desc ? *desc : (ig_wl_session_lock_desc_t){ 0 };
    be->session_locked            = false;
    be->session_lock_tearing_down = false;
    be->session_lock_needs_sync   = false;

    be->session_lock = ext_session_lock_manager_v1_lock(be->session_lock_mgr);
    if (!be->session_lock) {
        memset(&be->session_lock_desc, 0, sizeof(be->session_lock_desc));
        return false;
    }
    ext_session_lock_v1_add_listener(be->session_lock, &k_session_lock_l, be);

    for (uint32_t i = 0u; i < IG_WL_MAX_OUTPUTS; i++) {
        if (!be->session_lock) break;
        if (be->outputs[i].active && be->outputs[i].wl_out) {
            (void)wl_session_lock_ensure_surface(be, &be->outputs[i]);
        }
    }
    if (be->dpy) wl_display_flush(be->dpy);
    return true;
}

void ig_wl_session_lock_unlock_and_destroy(ig_wl_backend_t *be) {
    if (!be || !be->session_lock || be->session_lock_tearing_down) return;
    be->session_lock_tearing_down = true;

    struct ext_session_lock_v1 *lock = be->session_lock;
    bool was_locked = be->session_locked;

    wl_session_lock_destroy_all_surfaces(be, true);

    be->session_lock   = NULL;
    be->session_locked = false;
    memset(&be->session_lock_desc, 0, sizeof(be->session_lock_desc));

    if (was_locked) {
        ext_session_lock_v1_unlock_and_destroy(lock);
        be->session_lock_needs_sync = true;
    } else {
        ext_session_lock_v1_destroy(lock);
    }
    if (be->dpy) wl_display_flush(be->dpy);
    be->session_lock_tearing_down = false;
}

/* ==================== Agent-Native Control Socket (--ctl-sock) ==================== */

static volatile sig_atomic_t g_wl_sig_stop    = 0;
static volatile int          g_wl_sig_wake_fd = -1;
static char g_wl_last_disconnect[256] = "";
static void wl_sig_handler(int sig) {
    (void)sig;
    g_wl_sig_stop = 1;
    int fd = g_wl_sig_wake_fd;
    if (fd >= 0) {
        uint64_t one = 1u;
        ssize_t w = write(fd, &one, sizeof(one));
        (void)w;
    }
}

const char *ig_wl_last_disconnect_msg(void) {
    return g_wl_last_disconnect;
}

bool ig_wl_sig_stopped(void) {
    return g_wl_sig_stop != 0;
}

static void wl_report_disconnect(ig_wl_backend_t *be, const char *where, int saved_errno, short revents);
static int  wl_dispatch_pending_guarded(ig_wl_backend_t *be);

static void wl_drain_nonblock(ig_wl_backend_t *be) {
    if (!be || be->headless || !be->dpy || !be->running || be->wl_error_exit || be->in_wl_dispatch) return;
    if (wl_display_get_error(be->dpy) != 0) {
        wl_report_disconnect(be, "display error", errno, 0);
        return;
    }
    int wl_fd = wl_display_get_fd(be->dpy);
    if (wl_fd < 0) return;
    for (int pass = 0; pass < 64 && be->running; pass++) {
        while (wl_display_prepare_read(be->dpy) != 0) {
            if (wl_dispatch_pending_guarded(be) < 0) {
                wl_report_disconnect(be, "dispatch_pending", errno, 0);
                return;
            }
            if (!be->running) return;
        }
        struct pollfd p = { .fd = wl_fd, .events = POLLIN, .revents = 0 };
        int pr = poll(&p, 1, 0);
        if (pr > 0 && (p.revents & POLLIN)) {
            if (wl_display_read_events(be->dpy) < 0) {
                wl_report_disconnect(be, "read_events", errno, p.revents);
                return;
            }
            if (wl_dispatch_pending_guarded(be) < 0) {
                wl_report_disconnect(be, "dispatch_pending", errno, p.revents);
                return;
            }
            wl_flush_pending_motion(be);
            continue;
        }
        wl_display_cancel_read(be->dpy);
        if (pr > 0 && (p.revents & (POLLHUP | POLLERR | POLLNVAL))) {
            wl_report_disconnect(be, "poll", 0, p.revents);
        }
        break;
    }
    (void)wl_display_flush(be->dpy);
}

static void ctl_settle_frame(ig_wl_backend_t *be) {
    if (!be || !be->ctx) return;
    wl_drain_nonblock(be);
    ig_win_t win = be->primary_win;
    (void)ig_async_drain(be->ctx);
    (void)ig_timers_tick(be->ctx, wl_now_ms(be));
    for (int i = 0; i < 32; i++) {
        bool had_anim = ig_anim_active_count(be->ctx) > 0u;
        bool still_anim = ig_anim_tick(be->ctx, 0.016f);
        ig_frame_begin(be->ctx);
        ig_layout_solve(be->ctx, win);
        ig_frame_end(be->ctx);
        if (i >= 3 && !had_anim && !still_anim) break;
    }
    wl_sync_cursor(be);
    wl_drain_nonblock(be);
}

#ifndef IG_NO_CTL
bool ig_wl_backend_listen_ctl(ig_wl_backend_t *be, const char *sock_path) {
    if (!be || !sock_path || !sock_path[0]) return false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return false;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);
    unlink(sock_path);
    mode_t old_umask = umask(0077);
    int bind_rc = bind(fd, (struct sockaddr *)&addr, sizeof(addr));
    (void)umask(old_umask);
    if (bind_rc != 0 || chmod(sock_path, 0600) != 0 || listen(fd, 8) != 0) {
        if (bind_rc == 0) unlink(sock_path);
        close(fd);
        return false;
    }
    be->ctl_fd = fd;
    snprintf(be->ctl_sock_path, sizeof(be->ctl_sock_path), "%s", sock_path);
    return true;
}

static void ctl_write_all(int fd, const char *s, size_t len) {
    size_t off = 0u;
    while (off < len) {
        ssize_t n = send(fd, s + off, len - off, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        off += (size_t)n;
    }
}

static void ctl_json_append_escaped(ig_str_buf_t *out, const char *s) {
    ig_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char esc[2] = { '\\', (char)*p };
            ig_str_buf_append(out, esc, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char ubuf[8];
            snprintf(ubuf, sizeof(ubuf), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, ubuf);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"");
}

static void ctl_unquote_copy(const char *src, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!src) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0u && isspace((unsigned char)src[len - 1u])) len--;
    if (len >= 2u && ((src[0] == '"' && src[len - 1u] == '"') ||
                      (src[0] == '\'' && src[len - 1u] == '\''))) {
        src++;
        len -= 2u;
    }
    size_t oi = 0u;
    for (size_t i = 0u; i < len && oi + 1u < cap; i++) {
        if (src[i] == '\\' && i + 1u < len && (src[i + 1u] == '"' || src[i + 1u] == '\\')) {
            out[oi++] = src[++i];
        } else {
            out[oi++] = src[i];
        }
    }
    out[oi] = '\0';
}

static bool ctl_parse_token(const char **pp, char *out, size_t cap) {
    if (!pp || !*pp || !out || cap == 0u) return false;
    const char *p = *pp;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) { *pp = p; out[0] = '\0'; return false; }
    size_t oi = 0u;
    if (*p == '"' || *p == '\'') {
        char q = *p++;
        while (*p && *p != q) {
            if (*p == '\\' && p[1] && (p[1] == q || p[1] == '\\')) p++;
            if (oi + 1u < cap) out[oi++] = *p;
            p++;
        }
        if (*p == q) p++;
    } else {
        while (*p && !isspace((unsigned char)*p)) {
            if (oi + 1u < cap) out[oi++] = *p;
            p++;
        }
    }
    out[oi] = '\0';
    *pp = p;
    return true;
}

static bool ctl_is_num_token(const char *s, size_t len, bool int_only) {
    if (!s || len == 0u) return false;
    size_t i = 0u;
    if (s[i] == '+' || s[i] == '-') i++;
    if (i >= len) return false;
    bool has_digit = false, has_dot = false;
    for (; i < len; i++) {
        if (isdigit((unsigned char)s[i])) has_digit = true;
        else if (!int_only && s[i] == '.' && !has_dot) has_dot = true;
        else return false;
    }
    return has_digit;
}

static void ctl_strip_exact_flag(const char *args, char *clean_out, size_t clean_cap, bool *out_exact) {
    *out_exact = false;
    clean_out[0] = '\0';
    if (!args) return;
    while (*args && isspace((unsigned char)*args)) args++;
    if (strncmp(args, "--exact", 7) == 0 && (args[7] == '\0' || isspace((unsigned char)args[7]))) {
        *out_exact = true;
        args += 7;
        while (*args && isspace((unsigned char)*args)) args++;
    }
    size_t len = strlen(args);
    while (len > 0u && isspace((unsigned char)args[len - 1u])) len--;
    if (!*out_exact && len >= 8u &&
        isspace((unsigned char)args[len - 8u]) &&
        memcmp(args + len - 7u, "--exact", 7u) == 0) {
        *out_exact = true;
        len -= 8u;
        while (len > 0u && isspace((unsigned char)args[len - 1u])) len--;
    }
    if (len >= clean_cap) len = clean_cap - 1u;
    memcpy(clean_out, args, len);
    clean_out[len] = '\0';
}

static ig_node_t ctl_find_label(const ig_ctx_t *ctx, ig_win_t win, const char *lbl, bool exact) {
    return exact ? ig_a11y_find_by_label_exact(ctx, win, lbl)
                 : ig_a11y_find_by_label(ctx, win, lbl);
}

static bool ctl_parse_drag_label_args(const char *args, char *label_out, size_t label_cap,
                                      float *from_f, float *to_f, int *steps_out) {
    const char *p = args;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return false;
    *steps_out = 12;
    if (*p == '"' || *p == '\'') {
        if (!ctl_parse_token(&p, label_out, label_cap)) return false;
        int st = 12;
        int n = sscanf(p, "%f %f %d", from_f, to_f, &st);
        if (n < 2) return false;
        if (n >= 3) *steps_out = st;
        return true;
    }
    /* Unquoted: parse 2 or 3 numeric tokens from the right */
    const char *toks[64];
    size_t tlens[64];
    int nt = 0;
    while (*p && nt < 64) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        toks[nt] = st;
        tlens[nt] = (size_t)(p - st);
        nt++;
    }
    if (nt < 3) return false;
    int num_tail = 0;
    if (nt >= 4 && ctl_is_num_token(toks[nt - 1], tlens[nt - 1], true) &&
        ctl_is_num_token(toks[nt - 2], tlens[nt - 2], false) &&
        ctl_is_num_token(toks[nt - 3], tlens[nt - 3], false)) {
        num_tail = 3;
        *from_f    = strtof(toks[nt - 3], NULL);
        *to_f      = strtof(toks[nt - 2], NULL);
        *steps_out = (int)strtol(toks[nt - 1], NULL, 10);
    } else if (ctl_is_num_token(toks[nt - 1], tlens[nt - 1], false) &&
               ctl_is_num_token(toks[nt - 2], tlens[nt - 2], false)) {
        num_tail = 2;
        *from_f = strtof(toks[nt - 2], NULL);
        *to_f   = strtof(toks[nt - 1], NULL);
    } else {
        return false;
    }
    const char *lstart = toks[0];
    const char *lend   = toks[nt - num_tail - 1] + tlens[nt - num_tail - 1];
    size_t llen = (size_t)(lend - lstart);
    if (llen >= label_cap) llen = label_cap - 1u;
    memcpy(label_out, lstart, llen);
    label_out[llen] = '\0';
    return label_out[0] != '\0';
}

static bool ctl_parse_scroll_label_args(const char *args, char *label_out, size_t label_cap,
                                        float *dx, float *dy) {
    const char *p = args;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return false;
    if (*p == '"' || *p == '\'') {
        if (!ctl_parse_token(&p, label_out, label_cap)) return false;
        return sscanf(p, "%f %f", dx, dy) == 2;
    }
    const char *toks[64];
    size_t tlens[64];
    int nt = 0;
    while (*p && nt < 64) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        toks[nt] = st;
        tlens[nt] = (size_t)(p - st);
        nt++;
    }
    if (nt < 3 || !ctl_is_num_token(toks[nt - 1], tlens[nt - 1], false) ||
        !ctl_is_num_token(toks[nt - 2], tlens[nt - 2], false)) {
        return false;
    }
    *dx = strtof(toks[nt - 2], NULL);
    *dy = strtof(toks[nt - 1], NULL);
    const char *lstart = toks[0];
    const char *lend   = toks[nt - 3] + tlens[nt - 3];
    size_t llen = (size_t)(lend - lstart);
    if (llen >= label_cap) llen = label_cap - 1u;
    memcpy(label_out, lstart, llen);
    label_out[llen] = '\0';
    return label_out[0] != '\0';
}

static bool ctl_parse_screenshot_node_args(const char *args, char *label_out, size_t label_cap,
                                           char *path_out, size_t path_cap, int *pad_out) {
    const char *p = args;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return false;
    *pad_out = 12;
    if (*p == '"' || *p == '\'') {
        if (!ctl_parse_token(&p, label_out, label_cap)) return false;
        if (!ctl_parse_token(&p, path_out, path_cap)) return false;
        int pad = 12;
        if (sscanf(p, "%d", &pad) == 1) *pad_out = pad;
        return true;
    }
    const char *toks[64];
    size_t tlens[64];
    int nt = 0;
    while (*p && nt < 64) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *st = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        toks[nt] = st;
        tlens[nt] = (size_t)(p - st);
        nt++;
    }
    if (nt < 2) return false;
    int path_idx = nt - 1;
    if (nt >= 3 && ctl_is_num_token(toks[nt - 1], tlens[nt - 1], true)) {
        *pad_out = (int)strtol(toks[nt - 1], NULL, 10);
        path_idx = nt - 2;
    }
    if (path_idx < 1) return false;
    size_t plen = tlens[path_idx];
    if (plen >= path_cap) plen = path_cap - 1u;
    memcpy(path_out, toks[path_idx], plen);
    path_out[plen] = '\0';

    const char *lstart = toks[0];
    const char *lend   = toks[path_idx - 1] + tlens[path_idx - 1];
    size_t llen = (size_t)(lend - lstart);
    if (llen >= label_cap) llen = label_cap - 1u;
    memcpy(label_out, lstart, llen);
    label_out[llen] = '\0';
    return label_out[0] != '\0' && path_out[0] != '\0';
}

static bool parse_key_spec(const char *spec, uint32_t *out_key, uint32_t *out_mods) {
    if (!spec || !spec[0]) return false;
    uint32_t mods = 0u;
    const char *p = spec;
    for (;;) {
        if (strncasecmp(p, "Ctrl+", 5) == 0)          { mods |= IG_MOD_CTRL;  p += 5; }
        else if (strncasecmp(p, "Control+", 8) == 0)  { mods |= IG_MOD_CTRL;  p += 8; }
        else if (strncasecmp(p, "Shift+", 6) == 0)    { mods |= IG_MOD_SHIFT; p += 6; }
        else if (strncasecmp(p, "Alt+", 4) == 0)      { mods |= IG_MOD_ALT;   p += 4; }
        else if (strncasecmp(p, "Option+", 7) == 0)   { mods |= IG_MOD_ALT;   p += 7; }
        else if (strncasecmp(p, "Super+", 6) == 0)    { mods |= IG_MOD_SUPER; p += 6; }
        else if (strncasecmp(p, "Cmd+", 4) == 0)      { mods |= IG_MOD_SUPER; p += 4; }
        else if (strncasecmp(p, "Meta+", 5) == 0)     { mods |= IG_MOD_SUPER; p += 5; }
        else break;
    }
    uint32_t key = IG_KEY_NONE;
    if (strcasecmp(p, "Tab") == 0)                          key = IG_KEY_TAB;
    else if (strcasecmp(p, "Enter") == 0 || strcasecmp(p, "Return") == 0) key = IG_KEY_ENTER;
    else if (strcasecmp(p, "Escape") == 0 || strcasecmp(p, "Esc") == 0)   key = IG_KEY_ESCAPE;
    else if (strcasecmp(p, "Space") == 0)                   key = IG_KEY_SPACE;
    else if (strcasecmp(p, "Backspace") == 0)               key = IG_KEY_BACKSPACE;
    else if (strcasecmp(p, "Delete") == 0 || strcasecmp(p, "Del") == 0)   key = IG_KEY_DELETE;
    else if (strcasecmp(p, "Left") == 0  || strcasecmp(p, "ArrowLeft") == 0)  key = IG_KEY_LEFT;
    else if (strcasecmp(p, "Right") == 0 || strcasecmp(p, "ArrowRight") == 0) key = IG_KEY_RIGHT;
    else if (strcasecmp(p, "Up") == 0    || strcasecmp(p, "ArrowUp") == 0)    key = IG_KEY_UP;
    else if (strcasecmp(p, "Down") == 0  || strcasecmp(p, "ArrowDown") == 0)  key = IG_KEY_DOWN;
    else if (strcasecmp(p, "Home") == 0)                    key = IG_KEY_HOME;
    else if (strcasecmp(p, "End") == 0)                     key = IG_KEY_END;
    else if (strcasecmp(p, "PageUp") == 0 || strcasecmp(p, "PgUp") == 0)   key = IG_KEY_PAGE_UP;
    else if (strcasecmp(p, "PageDown") == 0 || strcasecmp(p, "PgDn") == 0) key = IG_KEY_PAGE_DOWN;
    else if (strcmp(p, "+") == 0 || strcmp(p, "=") == 0 ||
             strcasecmp(p, "Plus") == 0 || strcasecmp(p, "Equal") == 0)    key = IG_KEY_PLUS;
    else if (strcmp(p, "-") == 0 || strcasecmp(p, "Minus") == 0)           key = IG_KEY_MINUS;
    else if (strcasecmp(p, "Slash") == 0)                   key = IG_KEY_CHAR + (uint32_t)'/';
    else if (strcasecmp(p, "Backslash") == 0)               key = IG_KEY_CHAR + (uint32_t)'\\';
    else if (strcasecmp(p, "Comma") == 0)                   key = IG_KEY_CHAR + (uint32_t)',';
    else if (strcasecmp(p, "Period") == 0)                  key = IG_KEY_CHAR + (uint32_t)'.';
    else if (strcasecmp(p, "BracketLeft") == 0)             key = IG_KEY_CHAR + (uint32_t)'[';
    else if (strcasecmp(p, "BracketRight") == 0)            key = IG_KEY_CHAR + (uint32_t)']';
    else if (strcasecmp(p, "F2") == 0)                      key = IG_KEY_F2;
    else if (strcasecmp(p, "F3") == 0)                      key = IG_KEY_F3;
    else if (strcasecmp(p, "F10") == 0)                     key = IG_KEY_F10;
    else if (strlen(p) == 1u) {
        unsigned char c = (unsigned char)p[0];
        if (c == ' ')      key = IG_KEY_SPACE;
        else if (c == '0') key = IG_KEY_0;
        else if (c >= 0x20u && c != 0x7Fu) key = IG_KEY_CHAR + (uint32_t)c;
    }
    if (key == IG_KEY_NONE) return false;
    *out_key  = key;
    *out_mods = mods;
    return true;
}

static uint32_t ctl_advance_sim(ig_wl_backend_t *be, uint64_t total_ms, uint64_t step_ms) {
    if (!be || !be->ctx) return 0u;
    if (step_ms == 0u) step_ms = 16u;
    if (step_ms > 1000u) step_ms = 1000u;
    ig_win_t win = be->primary_win;
    uint64_t rem = total_ms;
    uint32_t steps = 0u;
    while (rem > 0u) {
        uint64_t dt_ms = rem < step_ms ? rem : step_ms;
        rem -= dt_ms;
        be->sim_clock_offset_ms += dt_ms;
        be->sim_time_ms         += dt_ms;
        float dt_sec = (float)dt_ms * 0.001f;
        (void)ig_async_drain(be->ctx);
        (void)ig_timers_tick(be->ctx, wl_now_ms(be));
        (void)ig_anim_tick(be->ctx, dt_sec);
        if (ig_ctx_has_active_frame_cbs(be->ctx)) {
            ig_ctx_tick_frames(be->ctx, (double)be->sim_time_ms);
        }
        if (be->on_tick) (void)be->on_tick(be->ctx, dt_sec, be->on_tick_ud);
        ig_frame_begin(be->ctx);
        ig_layout_solve(be->ctx, win);
        ig_frame_end(be->ctx);
        steps++;
        if ((steps & 3u) == 0u) wl_drain_nonblock(be);
    }
    if (steps == 0u) ctl_settle_frame(be);
    else wl_drain_nonblock(be);
    return steps;
}

static bool ctl_tooltip_snapshot(const ig_wl_backend_t *be, bool *vis, const char **txt,
                                 ig_rect_t *rect, ig_node_t *target) {
    const ig_tooltip_mgr_t *tmgr = ig_win_tooltips_peek(be->ctx, be->primary_win);
    bool v = tmgr ? ig_tooltip_is_visible(tmgr) : false;
    if (vis)    *vis    = v;
    if (txt)    *txt    = v ? ig_tooltip_active_text(tmgr) : "";
    if (rect)   *rect   = v ? ig_tooltip_active_rect(tmgr) : (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    if (target) *target = v ? ig_tooltip_active_target(tmgr) : IG_NODE_NULL;
    return v;
}

static void wl_handle_ctl_client(ig_wl_backend_t *be, int cfd) {
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    (void)setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    char line[4096];
    size_t total = 0u;
    while (total + 1u < sizeof(line)) {
        ssize_t r = recv(cfd, line + total, sizeof(line) - 1u - total, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        total += (size_t)r;
        if (memchr(line + total - (size_t)r, '\n', (size_t)r) != NULL) break;
    }
    if (total == 0u) { close(cfd); return; }
    line[total] = '\0';
    char *nl = strchr(line, '\n');
    if (nl) *nl = '\0';
    size_t n = strlen(line);
    while (n > 0u && (line[n - 1u] == '\n' || line[n - 1u] == '\r')) line[--n] = '\0';

    ig_ctx_t *ctx = be->ctx;
    ig_win_t  win = be->primary_win;
    ig_str_buf_t resp;
    ig_str_buf_init(&resp, ig_alloc_default());

    if (be->on_ctl_cmd && be->on_ctl_cmd(ctx, line, &resp, be->on_ctl_cmd_ud)) {
        if (resp.len == 0u || resp.data[resp.len - 1u] != '\n') {
            ig_str_buf_append_cstr(&resp, "\n");
        }
        ctl_write_all(cfd, ig_str_buf_cstr(&resp), resp.len);
        ig_str_buf_free(&resp);
        close(cfd);
        return;
    }

    if (strcmp(line, "ping") == 0) {
        ig_str_fmt(&resp, "{\"ok\":true,\"backend\":\"%s\"}\n",
                    be->headless ? "vulkan-headless" : "wayland-vulkan");
    } else if (strcmp(line, "state") == 0) {
        ctl_settle_frame(be);
        float w = 0.0f, h = 0.0f;
        ig_win_size(ctx, win, &w, &h);
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_layout_stats_t ls = ig_layout_stats(ctx);
        ig_cursor_t cur = ig_effective_cursor(ctx);
        ig_str_fmt(&resp,
                    "{\"ok\":true,\"w\":%.1f,\"h\":%.1f,\"dpi\":%.3f,\"dark\":%s,\"preset\":%u,\"font_px\":%.1f,"
                    "\"nodes\":%u,\"focused\":%u,\"pressed\":%u,\"cursor\":%u,\"cursor_name\":\"%s\",\"route\":",
                    (double)w, (double)h, (double)ig_win_dpi_scale(ctx, win),
                    tok->is_dark ? "true" : "false",
                    (unsigned)ig_theme_get_preset(ctx), (double)tok->rem_px,
                    ig_node_alive_count(ctx), ig_focus_get(ctx).raw, ig_pressed_node(ctx).raw,
                    (unsigned)cur, ig_cursor_name(cur));
        ctl_json_append_escaped(&resp, be->current_route);
        {
            ig_inspector_t *insp = ig_ctx_inspector(ctx);
            if (insp) {
                ig_node_t pinned = ig_inspector_pinned(insp);
                if (ig_node_is_alive(ctx, pinned)) {
                    ig_rect_t pr = ig_node_rect(ctx, pinned);
                    ig_a11y_info_t pi;
                    memset(&pi, 0, sizeof(pi));
                    (void)ig_a11y_get_info(ctx, pinned, &pi);
                    static const char *const k_kinds[] = {
                        "box", "text", "icon", "image", "vector", "custom", "shader"
                    };
                    ig_node_kind_t pk = ig_node_kind(ctx, pinned);
                    const char *kname = ((unsigned)pk < sizeof(k_kinds) / sizeof(k_kinds[0]))
                                      ? k_kinds[(unsigned)pk] : "box";
                    char pbuf[192];
                    snprintf(pbuf, sizeof(pbuf),
                             ",\"pinned\":{\"node\":%u,\"kind\":\"%s\",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"label\":",
                             pinned.raw, kname,
                             (double)pr.x, (double)pr.y, (double)pr.w, (double)pr.h);
                    ig_str_buf_append_cstr(&resp, pbuf);
                    ctl_json_append_escaped(&resp, pi.label ? pi.label : "");
                    ig_str_buf_append_cstr(&resp, "}");
                }
            }
        }
        ig_perf_stats_t ps = ig_ctx_perf_stats(ctx);
        char tail[256];
        snprintf(tail, sizeof(tail),
                 ",\"layout_passes\":%llu,\"alive_signals\":%u,\"alive_effects\":%u,"
                 "\"active_list_stores\":%u,\"active_actions_pending\":%u,"
                 "\"slot_remounts_total\":%u,\"slot_remounts_recent\":%u}\n",
                 (unsigned long long)ls.layout_pass_count,
                 ps.alive_signals, ps.alive_effects,
                 ps.active_list_stores, ps.active_actions_pending,
                 ps.slot_remounts_total, ps.slot_remounts_recent);
        ig_str_buf_append_cstr(&resp, tail);
    } else if (strcmp(line, "tree") == 0) {
        ctl_settle_frame(be);
        ig_a11y_dump_json(ctx, win, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "locators") == 0 || strncmp(line, "locators ", 9) == 0) {
        ctl_settle_frame(be);
        char filter[64] = "";
        if (strncmp(line, "locators ", 9) == 0) ctl_unquote_copy(line + 9, filter, sizeof(filter));
        ig_layout_stats_t ls = ig_layout_stats(ctx);
        ig_a11y_dump_locators_json(ctx, win, filter[0] ? filter : NULL, ls.layout_pass_count, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "tooltip") == 0) {
        ctl_settle_frame(be);
        bool vis = false;
        const char *txt = "";
        ig_rect_t r = { 0 };
        ig_node_t tgt = IG_NODE_NULL;
        ctl_tooltip_snapshot(be, &vis, &txt, &r, &tgt);
        ig_str_fmt(&resp, "{\"ok\":true,\"visible\":%s,\"text\":", vis ? "true" : "false");
        ctl_json_append_escaped(&resp, txt);
        char tail[128];
        snprintf(tail, sizeof(tail), ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"target_id\":%u}\n",
                 (double)r.x, (double)r.y, (double)r.w, (double)r.h, tgt.raw);
        ig_str_buf_append_cstr(&resp, tail);
    } else if (strcmp(line, "focus") == 0) {
        ctl_settle_frame(be);
        ig_node_t f = ig_focus_get(ctx);
        ig_a11y_info_t info;
        memset(&info, 0, sizeof(info));
        bool alive = ig_a11y_get_info(ctx, f, &info);
        ig_rect_t r = alive ? ig_node_rect(ctx, f) : (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
        ig_str_buf_t flbl;
        ig_str_buf_init(&flbl, ig_alloc_default());
        if (alive) (void)ig_a11y_effective_label(ctx, f, &flbl);
        ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"role\":\"%s\",\"label\":",
                    f.raw, alive ? ig_a11y_role_name(info.role) : "none");
        ctl_json_append_escaped(&resp, alive ? ig_str_buf_cstr(&flbl) : "");
        ig_str_buf_free(&flbl);
        ig_node_t trap = ig_focus_trap_current(ctx);
        ig_a11y_info_t tinfo;
        memset(&tinfo, 0, sizeof(tinfo));
        bool is_modal = !ig_node_is_null(trap) && ig_a11y_get_info(ctx, trap, &tinfo) &&
                        ((tinfo.states & IG_A11Y_STATE_MODAL) != 0u);
        char tail[224];
        snprintf(tail, sizeof(tail),
                 ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"keyboard_mode\":%s,\"focus_trap_root\":%u,\"is_modal\":%s}\n",
                 (double)r.x, (double)r.y, (double)r.w, (double)r.h,
                 ig_focus_is_keyboard_mode(ctx) ? "true" : "false",
                 trap.raw, is_modal ? "true" : "false");
        ig_str_buf_append_cstr(&resp, tail);
    } else if (strcmp(line, "scroll-info") == 0) {
        ctl_settle_frame(be);
        ig_a11y_dump_scroll_info_json(ctx, win, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "diagnose") == 0) {
        ctl_settle_frame(be);
        ig_layout_stats_t ls = ig_layout_stats(ctx);
        ig_a11y_dump_diagnose_json(ctx, win, be->current_route, ls.layout_pass_count, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "perf") == 0) {
        ctl_settle_frame(be);
        ig_perf_stats_t ps = ig_ctx_perf_stats(ctx);
        ig_str_fmt(&resp,
                   "{\"ok\":true,\"signal_writes\":%llu,\"effect_runs\":%llu,"
                   "\"effect_max_flush_depth\":%u,\"effect_cycle_trips\":%u,"
                   "\"nodes_created\":%llu,\"nodes_destroyed\":%llu,"
                   "\"scopes_created\":%llu,\"scopes_disposed\":%llu,"
                   "\"layout_passes\":%llu,\"layout_nodes_visited\":%llu,"
                   "\"paint_dirty_frames\":%llu,\"render_plan_rebuilds\":%llu,"
                   "\"active_frame_cbs\":%u,\"active_anims\":%u,"
                   "\"alive_nodes\":%u,\"alive_scopes\":%u,"
                   "\"alive_signals\":%u,\"alive_effects\":%u,"
                   "\"active_list_stores\":%u,\"active_actions_pending\":%u,"
                   "\"slot_remounts_total\":%u,\"slot_remounts_recent\":%u}\n",
                   (unsigned long long)ps.signal_writes, (unsigned long long)ps.effect_runs,
                   ps.effect_max_flush_depth, ps.effect_cycle_trips,
                   (unsigned long long)ps.nodes_created, (unsigned long long)ps.nodes_destroyed,
                   (unsigned long long)ps.scopes_created, (unsigned long long)ps.scopes_disposed,
                   (unsigned long long)ps.layout_passes, (unsigned long long)ps.layout_nodes_visited,
                   (unsigned long long)ps.paint_dirty_frames, (unsigned long long)ps.render_plan_rebuilds,
                   ps.active_frame_cbs, ps.active_anims, ps.alive_nodes, ps.alive_scopes,
                   ps.alive_signals, ps.alive_effects, ps.active_list_stores, ps.active_actions_pending,
                   ps.slot_remounts_total, ps.slot_remounts_recent);
    } else if (strcmp(line, "perf reset") == 0) {
        ig_ctx_perf_stats_reset(ctx);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
    } else if (strncmp(line, "node-bg ", 8) == 0) {
        unsigned nid = 0u;
        if (sscanf(line + 8, "%u", &nid) == 1 && nid != 0u) {
            ig_node_t nh = { (uint32_t)nid };
            if (ig_node_is_alive(ctx, nh)) {
                const ig_style_t *st = ig_node_get_style(ctx, nh);
                ig_rgba_t bg = st ? st->bg_color : ig_rgba(0, 0, 0, 0);
                float op = st ? st->opacity : 1.0f;
                float luma = 0.2126f * bg.r + 0.7152f * bg.g + 0.0722f * bg.b;
                ig_str_fmt(&resp,
                           "{\"ok\":true,\"id\":%u,\"r\":%.4f,\"g\":%.4f,\"b\":%.4f,\"a\":%.4f,"
                           "\"luma\":%.4f,\"opacity\":%.4f}\n",
                           nid, (double)bg.r, (double)bg.g, (double)bg.b, (double)bg.a,
                           (double)luma, (double)op);
            } else {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"node not alive\"}\n");
            }
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad node-bg args\"}\n");
        }
    } else if (strcmp(line, "clipboard") == 0) {
        ig_str_buf_t cb;
        ig_str_buf_init(&cb, ig_alloc_default());
        (void)ig_clipboard_get(ctx, &cb);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"text\":");
        ctl_json_append_escaped(&resp, ig_str_buf_cstr(&cb));
        ig_str_buf_append_cstr(&resp, "}\n");
        ig_str_buf_free(&cb);
    } else if (strcmp(line, "clipboard-set") == 0 || strncmp(line, "clipboard-set ", 14) == 0) {
        char clip_txt[4096];
        clip_txt[0] = '\0';
        if (strncmp(line, "clipboard-set ", 14) == 0) {
            ctl_unquote_copy(line + 14, clip_txt, sizeof(clip_txt));
        }
        size_t tlen = strlen(clip_txt);
        ig_clipboard_set(ctx, clip_txt, tlen);
        ig_str_fmt(&resp, "{\"ok\":true,\"len\":%zu}\n", tlen);
    } else if (strcmp(line, "route") == 0) {
        ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"route\":");
        ctl_json_append_escaped(&resp, be->current_route);
        ig_str_buf_append_cstr(&resp, "}\n");
    } else if (strncmp(line, "route ", 6) == 0) {
        char hash[256];
        ctl_unquote_copy(line + 6, hash, sizeof(hash));
        if (!be->on_route && !ig_ctx_has_router(ctx)) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"app does not register on_route\"}\n");
        } else {
            snprintf(be->current_route, sizeof(be->current_route), "%s", hash);
            if (be->on_route) be->on_route(ctx, hash, be->on_route_ud);
            else              ig_ctx_router_dispatch_external(ctx, hash);
            ctl_settle_frame(be);
            ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"route\":");
            ctl_json_append_escaped(&resp, be->current_route);
            ig_str_buf_append_cstr(&resp, "}\n");
        }
    } else if (strcmp(line, "audit") == 0 || strcmp(line, "audit-stress") == 0 ||
               strcmp(line, "audit --stress-text") == 0) {
        ctl_settle_frame(be);
        ig_audit_report_t rep;
        ig_audit_report_init(&rep, ig_alloc_default());
        if (strcmp(line, "audit") == 0) (void)ig_audit_window(ctx, win, &rep);
        else                            (void)ig_audit_stress_text_window(ctx, win, &rep);
        ig_audit_write_json(&rep, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
        ig_audit_report_free(&rep);
    } else if (strcmp(line, "inspect") == 0) {
        ctl_settle_frame(be);
        ig_inspector_dump_json(ctx, ig_ctx_inspector(ctx), &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "trace") == 0 || strcmp(line, "trace dump") == 0) {
        ctl_settle_frame(be);
        ig_trace_write_json(ctx, &resp);
        ig_str_buf_append_cstr(&resp, "\n");
    } else if (strcmp(line, "trace on") == 0) {
        ig_trace_set_enabled(ctx, true);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"enabled\":true}\n");
    } else if (strcmp(line, "trace off") == 0) {
        ig_trace_set_enabled(ctx, false);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"enabled\":false}\n");
    } else if (strcmp(line, "trace clear") == 0) {
        ig_trace_clear(ctx);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"cleared\":true}\n");
    } else if (strncmp(line, "hover ", 6) == 0) {
        float x = 0.0f, y = 0.0f;
        if (sscanf(line + 6, "%f %f", &x, &y) == 2) {
            be->sim_time_ms += 25u;
            ig_input_pointer_move(ctx, win, x, y, be->sim_time_ms);
            ctl_settle_frame(be);
            ig_cursor_t cur = ig_effective_cursor(ctx);
            bool tvis = ctl_tooltip_snapshot(be, NULL, NULL, NULL, NULL);
            ig_str_fmt(&resp, "{\"ok\":true,\"hovered\":%u,\"cursor\":%u,\"cursor_name\":\"%s\",\"tooltip_visible\":%s}\n",
                        ig_hovered_node(ctx).raw, (unsigned)cur, ig_cursor_name(cur),
                        tvis ? "true" : "false");
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad hover args\"}\n");
        }
    } else if (strncmp(line, "hover-label ", 12) == 0) {
        ctl_settle_frame(be);
        char clean[512], lbl[256];
        bool exact = false;
        ctl_strip_exact_flag(line + 12, clean, sizeof(clean), &exact);
        ctl_unquote_copy(clean, lbl, sizeof(lbl));
        ig_node_t tgt = ctl_find_label(ctx, win, lbl, exact);
        if (!ig_node_is_null(tgt)) {
            (void)ig_node_scroll_into_view(ctx, tgt, NULL);
            ctl_settle_frame(be);
            ig_rect_t r = ig_node_rect(ctx, tgt);
            float cx = r.x + r.w * 0.5f;
            float cy = r.y + r.h * 0.5f;
            be->sim_time_ms += 25u;
            ig_input_pointer_move(ctx, win, cx, cy, be->sim_time_ms);
            ctl_settle_frame(be);
            ig_a11y_info_t info;
            memset(&info, 0, sizeof(info));
            (void)ig_a11y_get_info(ctx, tgt, &info);
            ig_cursor_t cur = ig_effective_cursor(ctx);
            bool tvis = ctl_tooltip_snapshot(be, NULL, NULL, NULL, NULL);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"label\":", tgt.raw);
            ctl_json_append_escaped(&resp, info.label ? info.label : "");
            char tail[192];
            snprintf(tail, sizeof(tail),
                     ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"cursor\":\"%s\",\"tooltip_visible\":%s}\n",
                     (double)r.x, (double)r.y, (double)r.w, (double)r.h,
                     ig_cursor_name(cur), tvis ? "true" : "false");
            ig_str_buf_append_cstr(&resp, tail);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
        }
    } else if (strncmp(line, "move-sweep ", 11) == 0) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        int steps = 10, step_ms = 16;
        if (sscanf(line + 11, "%f %f %f %f %d %d", &x0, &y0, &x1, &y1, &steps, &step_ms) >= 4) {
            if (steps < 1) steps = 1;
            if (steps > 200) steps = 200;
            if (step_ms < 1) step_ms = 1;
            if (step_ms > 500) step_ms = 500;
            ig_str_buf_t cur_ch, tip_ch;
            ig_str_buf_init(&cur_ch, ig_alloc_default());
            ig_str_buf_init(&tip_ch, ig_alloc_default());
            uint32_t cc_n = 0u, tc_n = 0u;
            const char *prev_cur = "";
            bool prev_tvis = false;
            char prev_ttxt[256] = "";
            for (int s = 0; s <= steps; s++) {
                float u = (float)s / (float)steps;
                float px = x0 + (x1 - x0) * u;
                float py = y0 + (y1 - y0) * u;
                if (s > 0) (void)ctl_advance_sim(be, (uint64_t)step_ms, (uint64_t)step_ms);
                ig_input_pointer_move(ctx, win, px, py, be->sim_time_ms);
                ig_frame_begin(ctx);
                ig_layout_solve(ctx, win);
                ig_frame_end(ctx);
                const char *cname = ig_cursor_name(ig_effective_cursor(ctx));
                if (s == 0 || strcmp(cname, prev_cur) != 0) {
                    if (cc_n > 0u) ig_str_buf_append_cstr(&cur_ch, ",");
                    char item[96];
                    snprintf(item, sizeof(item), "{\"step\":%d,\"x\":%.1f,\"y\":%.1f,\"cursor\":\"%s\"}",
                             s, (double)px, (double)py, cname);
                    ig_str_buf_append_cstr(&cur_ch, item);
                    cc_n++;
                    prev_cur = cname;
                }
                bool tvis = false;
                const char *ttxt = "";
                ctl_tooltip_snapshot(be, &tvis, &ttxt, NULL, NULL);
                if (s == 0 ? tvis : (tvis != prev_tvis || (tvis && strcmp(ttxt, prev_ttxt) != 0))) {
                    if (tc_n > 0u) ig_str_buf_append_cstr(&tip_ch, ",");
                    char item[96];
                    snprintf(item, sizeof(item), "{\"step\":%d,\"visible\":%s,\"text\":",
                             s, tvis ? "true" : "false");
                    ig_str_buf_append_cstr(&tip_ch, item);
                    ctl_json_append_escaped(&tip_ch, ttxt);
                    ig_str_buf_append_cstr(&tip_ch, "}");
                    tc_n++;
                    prev_tvis = tvis;
                    snprintf(prev_ttxt, sizeof(prev_ttxt), "%s", ttxt);
                }
            }
            bool final_tvis = false;
            const char *final_ttxt = "";
            ctl_tooltip_snapshot(be, &final_tvis, &final_ttxt, NULL, NULL);
            ig_str_fmt(&resp,
                        "{\"ok\":true,\"steps\":%d,\"step_ms\":%d,\"final_cursor\":\"%s\","
                        "\"tooltip_visible\":%s,\"tooltip_text\":",
                        steps, step_ms, ig_cursor_name(ig_effective_cursor(ctx)),
                        final_tvis ? "true" : "false");
            ctl_json_append_escaped(&resp, final_ttxt);
            ig_str_buf_append_cstr(&resp, ",\"cursor_changes\":[");
            if (cur_ch.len > 0u) ig_str_buf_append(&resp, cur_ch.data, cur_ch.len);
            ig_str_buf_append_cstr(&resp, "],\"tooltip_changes\":[");
            if (tip_ch.len > 0u) ig_str_buf_append(&resp, tip_ch.data, tip_ch.len);
            ig_str_buf_append_cstr(&resp, "]}\n");
            ig_str_buf_free(&cur_ch);
            ig_str_buf_free(&tip_ch);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad move-sweep args\"}\n");
        }
    } else if (strncmp(line, "mouse-down ", 11) == 0 || strncmp(line, "mouse-up ", 9) == 0 ||
               strncmp(line, "pointer-down ", 13) == 0 || strncmp(line, "pointer-up ", 11) == 0) {
        bool down = (strncmp(line, "mouse-down ", 11) == 0 || strncmp(line, "pointer-down ", 13) == 0);
        const char *args = (strncmp(line, "pointer-down ", 13) == 0) ? (line + 13)
                         : (strncmp(line, "pointer-up ", 11) == 0)   ? (line + 11)
                         : (down ? (line + 11) : (line + 9));
        float x = 0.0f, y = 0.0f;
        int btn = 0;
        if (sscanf(args, "%f %f %d", &x, &y, &btn) >= 2) {
            if (btn < 0 || btn > 2) btn = 0;
            be->sim_time_ms += 20u;
            ig_input_pointer_move(ctx, win, x, y, be->sim_time_ms);
            if (down) {
                ig_input_pointer_down(ctx, win, x, y, (uint8_t)btn, be->sim_time_ms);
                ctl_settle_frame(be);
                ig_str_fmt(&resp, "{\"ok\":true,\"focused\":%u,\"pressed\":%u}\n",
                            ig_focus_get(ctx).raw, ig_pressed_node(ctx).raw);
            } else {
                ig_node_t pre = ig_pressed_node(ctx);
                bool pre_alive = !ig_node_is_null(pre) && ig_node_is_alive(ctx, pre);
                ig_input_pointer_up(ctx, win, x, y, (uint8_t)btn, be->sim_time_ms);
                ctl_settle_frame(be);
                ig_str_fmt(&resp, "{\"ok\":true,\"focused\":%u,\"pressed_before_up\":%u,\"pressed_alive\":%s}\n",
                            ig_focus_get(ctx).raw, pre.raw, pre_alive ? "true" : "false");
            }
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad pointer-down/up args\"}\n");
        }
    } else if (strncmp(line, "touch-down ", 11) == 0) {
        int tid = 0;
        float tx = 0.0f, ty = 0.0f;
        if (sscanf(line + 11, "%d %f %f", &tid, &tx, &ty) == 3) {
            be->sim_time_ms += 16u;
            ig_input_touch_down(ctx, win, (int32_t)tid, tx, ty, be->sim_time_ms);
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, win);
            ig_frame_end(ctx);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%d,\"focused\":%u}\n", tid, ig_focus_get(ctx).raw);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-down args\"}\n");
        }
    } else if (strncmp(line, "touch-move ", 11) == 0) {
        int tid = 0;
        float tx = 0.0f, ty = 0.0f;
        if (sscanf(line + 11, "%d %f %f", &tid, &tx, &ty) == 3) {
            be->sim_time_ms += 16u;
            ig_input_touch_move(ctx, win, (int32_t)tid, tx, ty, be->sim_time_ms);
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, win);
            ig_frame_end(ctx);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%d}\n", tid);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-move args\"}\n");
        }
    } else if (strncmp(line, "touch-up ", 9) == 0) {
        int tid = 0;
        float tx = 0.0f, ty = 0.0f;
        if (sscanf(line + 9, "%d %f %f", &tid, &tx, &ty) == 3) {
            be->sim_time_ms += 16u;
            ig_input_touch_up(ctx, win, (int32_t)tid, tx, ty, be->sim_time_ms);
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, win);
            ig_frame_end(ctx);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%d,\"focused\":%u}\n", tid, ig_focus_get(ctx).raw);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-up args\"}\n");
        }
    } else if (strcmp(line, "touch-cancel") == 0 || strncmp(line, "touch-cancel ", 13) == 0) {
        int tid = 0;
        bool parsed = (strcmp(line, "touch-cancel") == 0) || (sscanf(line + 13, "%d", &tid) == 1);
        if (parsed) {
            be->sim_time_ms += 16u;
            ig_input_touch_cancel(ctx, win, (int32_t)tid, be->sim_time_ms);
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%d}\n", tid);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-cancel args\"}\n");
        }
    } else if (strncmp(line, "touch-tap ", 10) == 0) {
        float tx = 0.0f, ty = 0.0f;
        if (sscanf(line + 10, "%f %f", &tx, &ty) == 2) {
            be->sim_time_ms += 450u;
            ig_input_touch_down(ctx, win, 0, tx, ty, be->sim_time_ms);
            be->sim_time_ms += 32u;
            ig_input_touch_up(ctx, win, 0, tx, ty, be->sim_time_ms);
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"focused\":%u}\n", ig_focus_get(ctx).raw);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-tap args\"}\n");
        }
    } else if (strncmp(line, "touch-swipe ", 12) == 0) {
        float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
        int steps = 10, step_ms = 16;
        if (sscanf(line + 12, "%f %f %f %f %d %d", &sx0, &sy0, &sx1, &sy1, &steps, &step_ms) >= 4) {
            if (steps < 2) steps = 2;
            if (steps > 200) steps = 200;
            if (step_ms < 1) step_ms = 1;
            if (step_ms > 500) step_ms = 500;
            be->sim_time_ms += 450u;
            ig_input_touch_down(ctx, win, 0, sx0, sy0, be->sim_time_ms);
            for (int s = 1; s <= steps; s++) {
                float u = (float)s / (float)steps;
                be->sim_time_ms += (uint64_t)step_ms;
                ig_input_touch_move(ctx, win, 0, sx0 + (sx1 - sx0) * u, sy0 + (sy1 - sy0) * u, be->sim_time_ms);
                ig_frame_begin(ctx);
                ig_layout_solve(ctx, win);
                ig_frame_end(ctx);
            }
            be->sim_time_ms += 1u;
            ig_input_touch_up(ctx, win, 0, sx1, sy1, be->sim_time_ms);
            (void)ig_async_drain(ctx);
            (void)ig_timers_tick(ctx, wl_now_ms(be));
            ig_frame_begin(ctx);
            ig_layout_solve(ctx, win);
            ig_frame_end(ctx);
            wl_sync_cursor(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"steps\":%d,\"step_ms\":%d}\n", steps, step_ms);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad touch-swipe args\"}\n");
        }
    } else if (strcmp(line, "pointer-cancel") == 0) {
        be->sim_time_ms += 16u;
        if (ig_win_eq(be->ptr_press_win, win)) {
            be->ptr_pressed_mask = 0u;
            be->ptr_press_win    = IG_WIN_NULL;
        }
        ig_input_pointer_cancel(ctx, win);
        ctl_settle_frame(be);
        ig_str_fmt(&resp, "{\"ok\":true,\"captured\":%u,\"dragging\":%s}\n",
                    ig_pointer_captured_node(ctx).raw, ig_is_dragging(ctx) ? "true" : "false");
    } else if (strncmp(line, "click ", 6) == 0 || strncmp(line, "rclick ", 7) == 0 ||
               strncmp(line, "mclick ", 7) == 0 ||
               strncmp(line, "dblclick ", 9) == 0 || strncmp(line, "double-click ", 13) == 0 ||
               strncmp(line, "tripleclick ", 12) == 0 || strncmp(line, "triple-click ", 13) == 0) {
        uint8_t btn = 0u;
        int clicks = 1;
        const char *args = line + 6;
        if (strncmp(line, "rclick ", 7) == 0)             { btn = 2u; args = line + 7; }
        else if (strncmp(line, "mclick ", 7) == 0)        { btn = 1u; args = line + 7; }
        else if (strncmp(line, "dblclick ", 9) == 0)      { clicks = 2; args = line + 9; }
        else if (strncmp(line, "double-click ", 13) == 0) { clicks = 2; args = line + 13; }
        else if (strncmp(line, "tripleclick ", 12) == 0)  { clicks = 3; args = line + 12; }
        else if (strncmp(line, "triple-click ", 13) == 0) { clicks = 3; args = line + 13; }
        float x = 0.0f, y = 0.0f;
        if (sscanf(args, "%f %f", &x, &y) == 2) {
            be->sim_time_ms += 450u; /* break prior streak cleanly */
            for (int c = 0; c < clicks; c++) {
                be->sim_time_ms += 40u;
                ig_input_pointer_move(ctx, win, x, y, be->sim_time_ms);
                ig_input_pointer_down(ctx, win, x, y, btn, be->sim_time_ms);
                if (btn == IG_MOUSE_RIGHT) {
                    (void)ig_input_context_menu(ctx, win, x, y, be->mods, be->sim_time_ms);
                }
                be->sim_time_ms += 20u;
                ig_input_pointer_up(ctx, win, x, y, btn, be->sim_time_ms);
            }
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"focused\":%u,\"click_count\":%d}\n",
                        ig_focus_get(ctx).raw, clicks);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad click args\"}\n");
        }
    } else if (strncmp(line, "click-id ", 9) == 0) {
        ctl_settle_frame(be);
        unsigned long raw_id = 0ul;
        if (sscanf(line + 9, "%lu", &raw_id) == 1 && raw_id != 0ul) {
            ig_node_t tgt = { (uint32_t)raw_id };
            if (ig_node_is_alive(ctx, tgt)) {
                (void)ig_node_scroll_into_view(ctx, tgt, NULL);
                ctl_settle_frame(be);
                ig_rect_t r = ig_node_rect(ctx, tgt);
                float cx = r.x + r.w * 0.5f;
                float cy = r.y + r.h * 0.5f;
                be->sim_time_ms += 490u;
                ig_input_pointer_move(ctx, win, cx, cy, be->sim_time_ms);
                ig_input_pointer_down(ctx, win, cx, cy, 0u, be->sim_time_ms);
                be->sim_time_ms += 20u;
                ig_input_pointer_up(ctx, win, cx, cy, 0u, be->sim_time_ms);
                ctl_settle_frame(be);
                ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"x\":%.1f,\"y\":%.1f,\"focused\":%u}\n",
                            tgt.raw, (double)cx, (double)cy, ig_focus_get(ctx).raw);
            } else {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"node id not alive\"}\n");
            }
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad click-id args\"}\n");
        }
    } else if (strncmp(line, "click-label ", 12) == 0 || strncmp(line, "rclick-label ", 13) == 0 ||
               strncmp(line, "dblclick-label ", 15) == 0 || strncmp(line, "double-click-label ", 19) == 0 ||
               strncmp(line, "tripleclick-label ", 18) == 0 || strncmp(line, "triple-click-label ", 19) == 0) {
        uint8_t btn = 0u;
        int clicks = 1;
        const char *args = line + 12;
        if (strncmp(line, "rclick-label ", 13) == 0)              { btn = 2u; args = line + 13; }
        else if (strncmp(line, "dblclick-label ", 15) == 0)       { clicks = 2; args = line + 15; }
        else if (strncmp(line, "double-click-label ", 19) == 0)   { clicks = 2; args = line + 19; }
        else if (strncmp(line, "tripleclick-label ", 18) == 0)    { clicks = 3; args = line + 18; }
        else if (strncmp(line, "triple-click-label ", 19) == 0)   { clicks = 3; args = line + 19; }
        ctl_settle_frame(be);
        char clean[512], lbl[256];
        bool exact = false;
        ctl_strip_exact_flag(args, clean, sizeof(clean), &exact);
        ctl_unquote_copy(clean, lbl, sizeof(lbl));
        ig_node_t tgt = ctl_find_label(ctx, win, lbl, exact);
        if (!ig_node_is_null(tgt)) {
            ig_str_buf_t matched_lbl;
            ig_str_buf_init(&matched_lbl, ig_alloc_default());
            (void)ig_a11y_effective_label(ctx, tgt, &matched_lbl);
            (void)ig_node_scroll_into_view(ctx, tgt, NULL);
            ctl_settle_frame(be);
            ig_rect_t r = ig_node_rect(ctx, tgt);
            float cx = r.x + r.w * 0.5f;
            float cy = r.y + r.h * 0.5f;
            be->sim_time_ms += 450u;
            for (int c = 0; c < clicks; c++) {
                be->sim_time_ms += 40u;
                ig_input_pointer_move(ctx, win, cx, cy, be->sim_time_ms);
                ig_input_pointer_down(ctx, win, cx, cy, btn, be->sim_time_ms);
                if (btn == IG_MOUSE_RIGHT) {
                    (void)ig_input_context_menu(ctx, win, cx, cy, be->mods, be->sim_time_ms);
                }
                be->sim_time_ms += 20u;
                ig_input_pointer_up(ctx, win, cx, cy, btn, be->sim_time_ms);
            }
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"node\":%u,\"label\":", tgt.raw, tgt.raw);
            ctl_json_append_escaped(&resp, ig_str_buf_cstr(&matched_lbl));
            char tail[128];
            snprintf(tail, sizeof(tail), ",\"x\":%.1f,\"y\":%.1f,\"focused\":%u,\"click_count\":%d}\n",
                     (double)cx, (double)cy, ig_focus_get(ctx).raw, clicks);
            ig_str_buf_append_cstr(&resp, tail);
            ig_str_buf_free(&matched_lbl);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
        }
    } else if (strncmp(line, "drag ", 5) == 0) {
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        int steps = 10;
        if (sscanf(line + 5, "%f %f %f %f %d", &x0, &y0, &x1, &y1, &steps) >= 4) {
            if (steps < 2) steps = 2;
            if (steps > 64) steps = 64;
            be->sim_time_ms += 450u;
            ig_input_pointer_move(ctx, win, x0, y0, be->sim_time_ms);
            ig_input_pointer_down(ctx, win, x0, y0, 0u, be->sim_time_ms);
            for (int s = 1; s <= steps; s++) {
                float u = (float)s / (float)steps;
                be->sim_time_ms += 16u;
                ig_input_pointer_move(ctx, win, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, be->sim_time_ms);
                ig_layout_solve(ctx, win);
            }
            be->sim_time_ms += 16u;
            ig_input_pointer_up(ctx, win, x1, y1, 0u, be->sim_time_ms);
            ctl_settle_frame(be);
            ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad drag args\"}\n");
        }
    } else if (strncmp(line, "drag-label ", 11) == 0) {
        ctl_settle_frame(be);
        char clean[512], lbl[256];
        bool exact = false;
        ctl_strip_exact_flag(line + 11, clean, sizeof(clean), &exact);
        float from_f = 0.0f, to_f = 1.0f;
        int steps = 12;
        if (!ctl_parse_drag_label_args(clean, lbl, sizeof(lbl), &from_f, &to_f, &steps)) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad drag-label args\"}\n");
        } else {
            if (steps < 2) steps = 2;
            if (steps > 64) steps = 64;
            from_f = ig_clampf(from_f, 0.0f, 1.0f);
            to_f   = ig_clampf(to_f, 0.0f, 1.0f);
            ig_node_t tgt = ctl_find_label(ctx, win, lbl, exact);
            if (ig_node_is_null(tgt)) {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
            } else {
                (void)ig_node_scroll_into_view(ctx, tgt, NULL);
                ctl_settle_frame(be);
                ig_a11y_info_t info0, info1;
                memset(&info0, 0, sizeof(info0));
                memset(&info1, 0, sizeof(info1));
                (void)ig_a11y_get_info(ctx, tgt, &info0);
                uint64_t lp_before = ig_layout_stats(ctx).layout_pass_count;
                ig_rect_t r = ig_node_rect(ctx, tgt);
                float x0, y0, x1, y1;
                if (r.w >= r.h) {
                    float pad = r.w > 8.0f ? 2.0f : 0.0f;
                    float span = r.w - 2.0f * pad;
                    x0 = r.x + pad + span * from_f;
                    x1 = r.x + pad + span * to_f;
                    y0 = y1 = r.y + r.h * 0.5f;
                } else {
                    float pad = r.h > 8.0f ? 2.0f : 0.0f;
                    float span = r.h - 2.0f * pad;
                    x0 = x1 = r.x + r.w * 0.5f;
                    if (info0.role == IG_A11Y_ROLE_SLIDER) {
                        /* Value-oriented vertical slider: 0.0 = bottom (min), 1.0 = top (max) */
                        y0 = r.y + pad + span * (1.0f - from_f);
                        y1 = r.y + pad + span * (1.0f - to_f);
                    } else {
                        y0 = r.y + pad + span * from_f;
                        y1 = r.y + pad + span * to_f;
                    }
                }
                be->sim_time_ms += 450u;
                ig_input_pointer_move(ctx, win, x0, y0, be->sim_time_ms);
                ig_input_pointer_down(ctx, win, x0, y0, 0u, be->sim_time_ms);
                for (int s = 1; s <= steps; s++) {
                    float u = (float)s / (float)steps;
                    be->sim_time_ms += 16u;
                    ig_input_pointer_move(ctx, win, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, be->sim_time_ms);
                    ig_layout_solve(ctx, win);
                }
                be->sim_time_ms += 16u;
                ig_input_pointer_up(ctx, win, x1, y1, 0u, be->sim_time_ms);
                ctl_settle_frame(be);
                (void)ig_a11y_get_info(ctx, tgt, &info1);
                uint64_t lp_after = ig_layout_stats(ctx).layout_pass_count;
                uint64_t lp_delta = lp_after >= lp_before ? (lp_after - lp_before) : 0u;
                ig_str_fmt(&resp,
                            "{\"ok\":true,\"id\":%u,\"value_before\":%.4f,\"value_after\":%.4f,\"layout_passes_delta\":%llu}\n",
                            tgt.raw, (double)info0.value_num, (double)info1.value_num,
                            (unsigned long long)lp_delta);
            }
        }
    } else if (strncmp(line, "drag-between ", 13) == 0) {
        ctl_settle_frame(be);
        const char *p = line + 13;
        char src_lbl[256], dst_lbl[256];
        int steps = 12;
        if (!ctl_parse_token(&p, src_lbl, sizeof(src_lbl)) ||
            !ctl_parse_token(&p, dst_lbl, sizeof(dst_lbl))) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad drag-between args\"}\n");
        } else {
            (void)sscanf(p, "%d", &steps);
            if (steps < 2) steps = 2;
            if (steps > 64) steps = 64;
            ig_node_t src = ig_a11y_find_by_label(ctx, win, src_lbl);
            ig_node_t dst = ig_a11y_find_by_label(ctx, win, dst_lbl);
            if (ig_node_is_null(src) || ig_node_is_null(dst)) {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"src or dst label not found\"}\n");
            } else {
                (void)ig_node_scroll_into_view(ctx, src, NULL);
                ctl_settle_frame(be);
                ig_rect_t sr = ig_node_rect(ctx, src);
                ig_rect_t dr = ig_node_rect(ctx, dst);
                float x0 = sr.x + sr.w * 0.5f, y0 = sr.y + sr.h * 0.5f;
                float x1 = dr.x + dr.w * 0.5f, y1 = dr.y + dr.h * 0.5f;
                be->sim_time_ms += 450u;
                ig_input_pointer_move(ctx, win, x0, y0, be->sim_time_ms);
                ig_input_pointer_down(ctx, win, x0, y0, 0u, be->sim_time_ms);
                for (int s = 1; s <= steps; s++) {
                    float u = (float)s / (float)steps;
                    be->sim_time_ms += 16u;
                    ig_input_pointer_move(ctx, win, x0 + (x1 - x0) * u, y0 + (y1 - y0) * u, be->sim_time_ms);
                    ig_layout_solve(ctx, win);
                }
                be->sim_time_ms += 16u;
                ig_input_pointer_up(ctx, win, x1, y1, 0u, be->sim_time_ms);
                ctl_settle_frame(be);
                ig_str_fmt(&resp, "{\"ok\":true,\"src_id\":%u,\"dst_id\":%u}\n", src.raw, dst.raw);
            }
        }
    } else if (strncmp(line, "scroll-to-label ", 16) == 0) {
        ctl_settle_frame(be);
        char clean[512], lbl[256];
        bool exact = false;
        ctl_strip_exact_flag(line + 16, clean, sizeof(clean), &exact);
        ctl_unquote_copy(clean, lbl, sizeof(lbl));
        ig_node_t tgt = ctl_find_label(ctx, win, lbl, exact);
        if (!ig_node_is_null(tgt)) {
            float sy = 0.0f;
            (void)ig_node_scroll_into_view(ctx, tgt, &sy);
            ctl_settle_frame(be);
            ig_rect_t r = ig_node_rect(ctx, tgt);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"rect\":[%.1f,%.1f,%.1f,%.1f],\"scroll_y\":%.1f}\n",
                        tgt.raw, (double)r.x, (double)r.y, (double)r.w, (double)r.h, (double)sy);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
        }
    } else if (strncmp(line, "scroll-label ", 13) == 0) {
        ctl_settle_frame(be);
        char lbl[256];
        float dx = 0.0f, dy = 0.0f;
        if (!ctl_parse_scroll_label_args(line + 13, lbl, sizeof(lbl), &dx, &dy)) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad scroll-label args\"}\n");
        } else {
            ig_node_t tgt = ig_a11y_find_by_label(ctx, win, lbl);
            if (ig_node_is_null(tgt)) {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
            } else {
                ig_node_t sc = tgt;
                while (!ig_node_is_null(sc)) {
                    const ig_layout_in_t *li = ig_node_get_layout(ctx, sc);
                    if (li && (li->scroll_x || li->scroll_y)) break;
                    sc = ig_node_parent(ctx, sc);
                }
                if (ig_node_is_null(sc)) sc = ig_find_primary_scroll_y(ctx, win);
                if (!ig_node_is_null(sc)) {
                    (void)ig_scroll_by(ctx, sc, dx, dy);
                    ctl_settle_frame(be);
                    const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, sc);
                    ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"scroll_x\":%.1f,\"scroll_y\":%.1f}\n",
                                sc.raw, lo ? (double)lo->scroll_x : 0.0, lo ? (double)lo->scroll_y : 0.0);
                } else {
                    ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"no scrollable container found\"}\n");
                }
            }
        }
    } else if (strcmp(line, "scroll-top") == 0 || strcmp(line, "scroll-bottom") == 0) {
        ctl_settle_frame(be);
        bool to_bottom = (strcmp(line, "scroll-bottom") == 0);
        ig_node_t sc = ig_find_primary_scroll_y(ctx, win);
        if (!ig_node_is_null(sc)) {
            const ig_layout_out_t *lo = ig_node_get_rect_out(ctx, sc);
            float max_y = (lo && lo->content_h > lo->rect.h) ? (lo->content_h - lo->rect.h) : 0.0f;
            float sx = lo ? lo->scroll_x : 0.0f;
            ig_node_set_scroll(ctx, sc, sx, to_bottom ? max_y : 0.0f);
            ctl_settle_frame(be);
            lo = ig_node_get_rect_out(ctx, sc);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"scroll_y\":%.1f,\"max_y\":%.1f}\n",
                        sc.raw, lo ? (double)lo->scroll_y : 0.0, (double)max_y);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":true,\"id\":0,\"scroll_y\":0.0,\"max_y\":0.0}\n");
        }
    } else if (strncmp(line, "scroll ", 7) == 0) {
        float x = 0, y = 0, dx = 0, dy = 0;
        int v120_x = 0, v120_y = 0;
        char src_tok[32] = "";
        int np = sscanf(line + 7, "%f %f %f %f %d %d %31s", &x, &y, &dx, &dy, &v120_x, &v120_y, src_tok);
        if (np >= 4) {
            be->sim_time_ms += 16u;
            ig_input_pointer_move(ctx, win, x, y, be->sim_time_ms);
            if (np >= 6) {
                ig_wheel_source_t src = (v120_x != 0 || v120_y != 0) ? IG_WHEEL_MOUSE : IG_WHEEL_TOUCHPAD;
                if (np >= 7) {
                    if (strcasecmp(src_tok, "mouse") == 0)           src = IG_WHEEL_MOUSE;
                    else if (strcasecmp(src_tok, "touchpad") == 0)   src = IG_WHEEL_TOUCHPAD;
                    else if (strcasecmp(src_tok, "continuous") == 0) src = IG_WHEEL_CONTINUOUS;
                }
                bool smooth = (src == IG_WHEEL_MOUSE);
                ig_input_wheel_v120(ctx, win, x, y, dx, dy, v120_x, v120_y, src, smooth, be->sim_time_ms);
            } else {
                ig_input_wheel(ctx, win, x, y, dx, dy, be->sim_time_ms);
            }
            ctl_settle_frame(be);
            ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad scroll args\"}\n");
        }
    } else if (strncmp(line, "focus-label ", 12) == 0) {
        ctl_settle_frame(be);
        char clean[512], lbl[256];
        bool exact = false;
        ctl_strip_exact_flag(line + 12, clean, sizeof(clean), &exact);
        ctl_unquote_copy(clean, lbl, sizeof(lbl));
        ig_node_t tgt = ig_a11y_find_focusable_by_label(ctx, win, lbl, exact);
        if (!ig_node_is_null(tgt)) {
            (void)ig_node_scroll_into_view(ctx, tgt, NULL);
            ig_focus_set(ctx, tgt);
            ctl_settle_frame(be);
            ig_rect_t r = ig_node_rect(ctx, tgt);
            ig_str_buf_t flbl;
            ig_str_buf_init(&flbl, ig_alloc_default());
            (void)ig_a11y_effective_label(ctx, tgt, &flbl);
            ig_str_fmt(&resp, "{\"ok\":true,\"id\":%u,\"label\":", tgt.raw);
            ctl_json_append_escaped(&resp, ig_str_buf_cstr(&flbl));
            ig_str_buf_free(&flbl);
            char tail[128];
            snprintf(tail, sizeof(tail), ",\"rect\":[%.1f,%.1f,%.1f,%.1f]}\n",
                     (double)r.x, (double)r.y, (double)r.w, (double)r.h);
            ig_str_buf_append_cstr(&resp, tail);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
        }
    } else if (strncmp(line, "key ", 4) == 0) {
        char key_spec[128];
        ctl_unquote_copy(line + 4, key_spec, sizeof(key_spec));
        uint32_t k = 0u, m = 0u;
        if (parse_key_spec(key_spec, &k, &m)) {
            if ((m & IG_MOD_CTRL) != 0u &&
                (k == IG_KEY_PLUS || k == IG_KEY_MINUS || k == IG_KEY_0)) {
                const ig_theme_t *th = ig_ctx_theme(ctx);
                float z = th ? th->zoom : 1.0f;
                if (k == IG_KEY_PLUS)       ig_theme_set_zoom(ctx, ig_clampf(z + 0.10f, 0.6f, 2.2f));
                else if (k == IG_KEY_MINUS) ig_theme_set_zoom(ctx, ig_clampf(z - 0.10f, 0.6f, 2.2f));
                else                         ig_theme_set_zoom(ctx, 1.0f);
            } else {
                be->sim_time_ms += 16u;
                ig_input_key(ctx, win, k, m, true, be->sim_time_ms);
                be->sim_time_ms += 10u;
                ig_input_key(ctx, win, k, m, false, be->sim_time_ms);
            }
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"focused\":%u}\n", ig_focus_get(ctx).raw);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"unknown key\"}\n");
        }
    } else if (strncmp(line, "type ", 5) == 0) {
        char txt[2048];
        ctl_unquote_copy(line + 5, txt, sizeof(txt));
        for (const char *p = txt; *p; p++) {
            char ch[2] = { *p, '\0' };
            be->sim_time_ms += 20u;
            ig_input_text(ctx, win, ch, be->sim_time_ms);
        }
        ctl_settle_frame(be);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
    } else if (strncmp(line, "ime-preedit ", 12) == 0) {
        be->sim_time_ms += 20u;
        ig_input_ime_preedit(ctx, win, line + 12, (uint32_t)strlen(line + 12), be->sim_time_ms);
        ctl_settle_frame(be);
        ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
    } else if (strncmp(line, "wait ", 5) == 0 || strncmp(line, "tick ", 5) == 0) {
        unsigned long long ms = 0u, step_ms = 16u;
        if (sscanf(line + 5, "%llu %llu", &ms, &step_ms) >= 1) {
            if (ms > 60000u) ms = 60000u;
            if (step_ms < 1u) step_ms = 16u;
            uint64_t lp0 = ig_layout_stats(ctx).layout_pass_count;
            ig_perf_stats_t ps0 = ig_ctx_perf_stats(ctx);
            uint32_t steps = ctl_advance_sim(be, (uint64_t)ms, (uint64_t)step_ms);
            uint64_t lp1 = ig_layout_stats(ctx).layout_pass_count;
            ig_perf_stats_t ps1 = ig_ctx_perf_stats(ctx);
            uint64_t lp_delta = (lp1 >= lp0) ? (lp1 - lp0) : 0u;
            uint64_t sw_delta = (ps1.signal_writes >= ps0.signal_writes) ? (ps1.signal_writes - ps0.signal_writes) : 0u;
            uint64_t ef_delta = (ps1.effect_runs >= ps0.effect_runs) ? (ps1.effect_runs - ps0.effect_runs) : 0u;
            uint64_t nc_delta = (ps1.nodes_created >= ps0.nodes_created) ? (ps1.nodes_created - ps0.nodes_created) : 0u;
            uint64_t sd_delta = (ps1.scopes_disposed >= ps0.scopes_disposed) ? (ps1.scopes_disposed - ps0.scopes_disposed) : 0u;
            bool tvis = ctl_tooltip_snapshot(be, NULL, NULL, NULL, NULL);
            ig_str_fmt(&resp,
                        "{\"ok\":true,\"elapsed_ms\":%llu,\"steps\":%u,\"sim_time_ms\":%llu,"
                        "\"layout_passes\":%llu,\"layout_passes_delta\":%llu,"
                        "\"signal_writes_delta\":%llu,\"effect_runs_delta\":%llu,"
                        "\"nodes_created_delta\":%llu,\"scopes_disposed_delta\":%llu,"
                        "\"effect_cycle_trips\":%u,\"pressed\":%u,\"tooltip_visible\":%s}\n",
                        ms, steps, (unsigned long long)wl_now_ms(be),
                        (unsigned long long)lp1, (unsigned long long)lp_delta,
                        (unsigned long long)sw_delta, (unsigned long long)ef_delta,
                        (unsigned long long)nc_delta, (unsigned long long)sd_delta,
                        ps1.effect_cycle_trips,
                        ig_pressed_node(ctx).raw, tvis ? "true" : "false");
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad wait args\"}\n");
        }
    } else if (strncmp(line, "resize ", 7) == 0) {
        float w = 0, h = 0;
        if (sscanf(line + 7, "%f %f", &w, &h) == 2 && w >= 100.0f && h >= 100.0f) {
            ig_win_resize(ctx, win, w, h, ig_win_dpi_scale(ctx, win));
            ctl_settle_frame(be);
            ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad resize args\"}\n");
        }
    } else if (strcmp(line, "dpi") == 0) {
        ig_str_fmt(&resp, "{\"ok\":true,\"dpi\":%.3f}\n", (double)ig_win_dpi_scale(ctx, win));
    } else if (strncmp(line, "dpi ", 4) == 0) {
        float sc = 0.0f;
        if (sscanf(line + 4, "%f", &sc) == 1 && isfinite(sc) && sc > 0.0f) {
            sc = ig_clampf(sc, 0.5f, 4.0f);
            float lw = 0.0f, lh = 0.0f;
            ig_win_size(ctx, win, &lw, &lh);
            be->atlas.measure_dpi_scale = sc;
            ig_wl_win_t *wlw = find_win_by_handle(be, win);
            if (wlw) {
                if (lw >= 1.0f) wlw->logical_w = lw;
                if (lh >= 1.0f) wlw->logical_h = lh;
                wlw->dpi_scale = sc;
                sync_win_surface_scale(wlw);
            } else {
                ig_win_resize(ctx, win, lw, lh, sc);
            }
            ig_node_t root = ig_win_root(ctx, win);
            if (!ig_node_is_null(root)) {
                ig_node_mark_dirty(ctx, root, IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE | IG_DIRTY_PAINT);
            }
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"dpi\":%.3f}\n", (double)ig_win_dpi_scale(ctx, win));
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad dpi args\"}\n");
        }
    } else if (strncmp(line, "theme ", 6) == 0) {
        const char *m = line + 6;
        if (strncmp(m, "preset ", 7) == 0) {
            int pr = atoi(m + 7);
            if (pr >= 0 && pr <= 3) {
                ig_theme_apply_preset(ctx, (ig_theme_preset_t)pr);
                ctl_settle_frame(be);
                ig_str_fmt(&resp, "{\"ok\":true,\"dark\":%s,\"preset\":%u}\n",
                            ig_ctx_tokens(ctx)->is_dark ? "true" : "false",
                            (unsigned)ig_theme_get_preset(ctx));
            } else {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"preset out of 0..3 range\"}\n");
            }
        } else {
            if (strcmp(m, "dark") == 0)       ig_theme_set_dark(ctx, true);
            else if (strcmp(m, "light") == 0) ig_theme_set_dark(ctx, false);
            else                              ig_theme_toggle(ctx);
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"dark\":%s,\"preset\":%u}\n",
                        ig_ctx_tokens(ctx)->is_dark ? "true" : "false",
                        (unsigned)ig_theme_get_preset(ctx));
        }
    } else if (strncmp(line, "font ", 5) == 0) {
        float px = (float)atof(line + 5);
        if (px >= 10.0f && px <= 36.0f) {
            ig_theme_set_base_font(ctx, px);
            ctl_settle_frame(be);
            ig_str_fmt(&resp, "{\"ok\":true,\"font_px\":%.1f}\n", (double)ig_ctx_tokens(ctx)->rem_px);
        } else {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"font out of 10..36 range\"}\n");
        }
    } else if (strncmp(line, "screenshot-node ", 16) == 0) {
        ctl_settle_frame(be);
        char clean[1024], lbl[256], out_path[512];
        bool exact = false;
        ctl_strip_exact_flag(line + 16, clean, sizeof(clean), &exact);
        int pad = 12;
        if (!ctl_parse_screenshot_node_args(clean, lbl, sizeof(lbl), out_path, sizeof(out_path), &pad)) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad screenshot-node args\"}\n");
        } else {
            if (pad < 0) pad = 0;
            if (pad > 256) pad = 256;
            ig_node_t tgt = ctl_find_label(ctx, win, lbl, exact);
            if (ig_node_is_null(tgt)) {
                ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"label not found\"}\n");
            } else {
                (void)ig_node_scroll_into_view(ctx, tgt, NULL);
                ctl_settle_frame(be);
                ig_rect_t r = ig_node_rect(ctx, tgt);
                uint32_t pw = 0u, ph = 0u;
                ig_wl_backend_win_phys_size(be, win, &pw, &ph);
                float dpi = ig_win_dpi_scale(ctx, win);
                uint8_t *px = (pw > 0u && ph > 0u) ? (uint8_t *)malloc((size_t)pw * (size_t)ph * 4u) : NULL;
                bool ok = px && ig_wl_backend_render_win(be, win, true, NULL, px);
                wl_drain_nonblock(be);
                int cx0 = (int)floorf((r.x - (float)pad) * dpi);
                int cy0 = (int)floorf((r.y - (float)pad) * dpi);
                int cx1 = (int)ceilf((r.x + r.w + (float)pad) * dpi);
                int cy1 = (int)ceilf((r.y + r.h + (float)pad) * dpi);
                if (cx0 < 0) cx0 = 0;
                if (cy0 < 0) cy0 = 0;
                if (cx1 > (int)pw) cx1 = (int)pw;
                if (cy1 > (int)ph) cy1 = (int)ph;
                uint32_t cw = (cx1 > cx0) ? (uint32_t)(cx1 - cx0) : 0u;
                uint32_t ch = (cy1 > cy0) ? (uint32_t)(cy1 - cy0) : 0u;
                if (ok && cw > 0u && ch > 0u) {
                    uint8_t *crop = (uint8_t *)malloc((size_t)cw * (size_t)ch * 4u);
                    if (crop) {
                        for (uint32_t y = 0u; y < ch; y++) {
                            memcpy(crop + (size_t)y * cw * 4u,
                                   px + ((size_t)((uint32_t)cy0 + y) * pw + (uint32_t)cx0) * 4u,
                                   (size_t)cw * 4u);
                        }
                        ok = ig_vk_write_png(out_path, crop, cw, ch);
                        free(crop);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
                free(px);
                ig_str_fmt(&resp, "{\"ok\":%s,\"id\":%u,\"path\":", ok ? "true" : "false", tgt.raw);
                ctl_json_append_escaped(&resp, out_path);
                char tail[192];
                snprintf(tail, sizeof(tail),
                         ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"crop\":[%d,%d,%u,%u]}\n",
                         (double)r.x, (double)r.y, (double)r.w, (double)r.h, cx0, cy0, cw, ch);
                ig_str_buf_append_cstr(&resp, tail);
            }
        }
    } else if (strncmp(line, "screenshot-page ", 16) == 0) {
        ctl_settle_frame(be);
        const char *p = line + 16;
        char prefix[384], tok[256], scroll_lbl[256] = "";
        int max_folds = 12;
        if (!ctl_parse_token(&p, prefix, sizeof(prefix))) {
            ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"bad screenshot-page args\"}\n");
        } else {
            while (ctl_parse_token(&p, tok, sizeof(tok))) {
                if (strcmp(tok, "--scroll-label") == 0) {
                    (void)ctl_parse_token(&p, scroll_lbl, sizeof(scroll_lbl));
                } else if (ctl_is_num_token(tok, strlen(tok), true)) {
                    max_folds = atoi(tok);
                }
            }
            if (max_folds < 1) max_folds = 1;
            if (max_folds > 32) max_folds = 32;
            float win_w = 0.0f, win_h = 0.0f;
            ig_win_size(ctx, win, &win_w, &win_h);
            float dpi = ig_win_dpi_scale(ctx, win);
            ig_node_t sc = IG_NODE_NULL;
            if (scroll_lbl[0]) {
                ig_node_t tgt = ig_a11y_find_by_label(ctx, win, scroll_lbl);
                ig_node_t cur = tgt;
                while (!ig_node_is_null(cur)) {
                    const ig_layout_in_t *cli = ig_node_get_layout(ctx, cur);
                    if (cli && cli->scroll_y) { sc = cur; break; }
                    cur = ig_node_parent(ctx, cur);
                }
            }
            if (ig_node_is_null(sc)) sc = ig_find_primary_scroll_y(ctx, win);
            const ig_layout_out_t *lo = !ig_node_is_null(sc) ? ig_node_get_rect_out(ctx, sc) : NULL;
            float orig_sx = lo ? lo->scroll_x : 0.0f;
            float orig_sy = lo ? lo->scroll_y : 0.0f;
            ig_rect_t sr = lo ? lo->rect : (ig_rect_t){ 0.0f, 0.0f, win_w, win_h };
            float content_h = (lo && lo->content_h > sr.h) ? lo->content_h : sr.h;
            float max_y = (content_h > sr.h) ? (content_h - sr.h) : 0.0f;
            float step_h = sr.h > 40.0f ? sr.h : (win_h > 40.0f ? win_h : 400.0f);
            float sb_gutter_px = (max_y > 0.5f) ? 14.0f : 0.0f;

            ig_str_buf_t folds_arr;
            ig_str_buf_init(&folds_arr, ig_alloc_default());
            int fold_count = 0;
            bool all_ok = true;
            float prev_y = 0.0f;
            for (int f = 0; f < max_folds; f++) {
                float target_y = (f == 0) ? 0.0f : (prev_y + step_h);
                if (target_y > max_y) target_y = max_y;
                if (!ig_node_is_null(sc)) {
                    ig_node_set_scroll(ctx, sc, orig_sx, target_y);
                    ctl_settle_frame(be);
                }
                const ig_layout_out_t *cur_lo = !ig_node_is_null(sc) ? ig_node_get_rect_out(ctx, sc) : NULL;
                float cur_y = cur_lo ? cur_lo->scroll_y : 0.0f;
                char fpath[512];
                snprintf(fpath, sizeof(fpath), "%s_fold%d.png", prefix, f);
                if (!ig_wl_backend_render_win(be, win, true, fpath, NULL)) {
                    all_ok = false;
                    break;
                }
                wl_drain_nonblock(be);
                if (fold_count > 0) ig_str_buf_append_cstr(&folds_arr, ",");
                ig_str_buf_append_cstr(&folds_arr, "{\"path\":");
                ctl_json_append_escaped(&folds_arr, fpath);
                char sybuf[64];
                snprintf(sybuf, sizeof(sybuf), ",\"scroll_y\":%.1f}", (double)cur_y);
                ig_str_buf_append_cstr(&folds_arr, sybuf);
                fold_count++;
                prev_y = cur_y;
                if (max_y <= 0.5f || cur_y >= max_y - 0.5f) break;
            }
            if (!ig_node_is_null(sc)) {
                ig_node_set_scroll(ctx, sc, orig_sx, orig_sy);
                ctl_settle_frame(be);
            }
            ig_str_fmt(&resp,
                        "{\"ok\":%s,\"fold_count\":%d,\"total_scroll_h\":%.1f,\"viewport_h\":%.1f,"
                        "\"dpi_scale\":%.3f,\"sb_gutter_px\":%.1f,\"scroll_rect\":[%.1f,%.1f,%.1f,%.1f],\"folds\":[",
                        all_ok ? "true" : "false", fold_count, (double)content_h, (double)sr.h,
                        (double)dpi, (double)sb_gutter_px,
                        (double)sr.x, (double)sr.y, (double)sr.w, (double)sr.h);
            if (folds_arr.len > 0u) ig_str_buf_append(&resp, folds_arr.data, folds_arr.len);
            ig_str_buf_append_cstr(&resp, "]}\n");
            ig_str_buf_free(&folds_arr);
        }
    } else if (strncmp(line, "screenshot ", 11) == 0) {
        ctl_settle_frame(be);
        char out_path[512];
        ctl_unquote_copy(line + 11, out_path, sizeof(out_path));
        bool ok = ig_wl_backend_render_win(be, win, true, out_path, NULL);
        wl_drain_nonblock(be);
        ig_str_fmt(&resp, "{\"ok\":%s,\"path\":", ok ? "true" : "false");
        ctl_json_append_escaped(&resp, out_path);
        ig_str_buf_append_cstr(&resp, "}\n");
    } else if (strcmp(line, "frame-hash") == 0) {
        ctl_settle_frame(be);
        uint32_t pw = 0u, ph = 0u;
        ig_wl_backend_win_phys_size(be, win, &pw, &ph);
        uint8_t *px = (pw > 0u && ph > 0u) ? (uint8_t *)malloc((size_t)pw * (size_t)ph * 4u) : NULL;
        bool ok = px && ig_wl_backend_render_win(be, win, true, NULL, px);
        wl_drain_nonblock(be);
        uint64_t h = ok ? ig_hash_bytes(px, (size_t)pw * (size_t)ph * 4u) : 0u;
        free(px);
        ig_str_fmt(&resp, "{\"ok\":%s,\"hash\":\"%016llx\",\"w\":%u,\"h\":%u}\n",
                    ok ? "true" : "false", (unsigned long long)h, pw, ph);
    } else if (wl_ctl_handle_chaos(ctx, line, &resp)) {
        /* handled by ig_wayland_chaos.h */
    } else if (strcmp(line, "quit") == 0) {
        be->running = false;
        ig_str_buf_set_cstr(&resp, "{\"ok\":true}\n");
    } else {
        ig_str_buf_set_cstr(&resp, "{\"ok\":false,\"error\":\"unknown command\"}\n");
    }

    ctl_write_all(cfd, ig_str_buf_cstr(&resp), resp.len);
    ig_str_buf_free(&resp);
    close(cfd);
}
#else
bool ig_wl_backend_listen_ctl(ig_wl_backend_t *be, const char *sock_path) {
    (void)be; (void)sock_path;
    return false;
}
#endif

bool ig_wl_backend_add_fd(ig_wl_backend_t *be, int fd, short events, ig_wl_fd_fn fn, void *ud) {
    if (!be || fd < 0 || !fn) return false;
    for (uint32_t i = 0u; i < be->extra_fd_count; i++) {
        if (be->extra_fds[i].fd == fd) {
            be->extra_fds[i].events = events ? events : POLLIN;
            be->extra_fds[i].fn     = fn;
            be->extra_fds[i].ud     = ud;
            return true;
        }
    }
    if (be->extra_fd_count >= IG_WL_MAX_EXTRA_FDS) return false;
    be->extra_fds[be->extra_fd_count++] = (ig_wl_extra_fd_t){
        .fd     = fd,
        .events = events ? events : POLLIN,
        .fn     = fn,
        .ud     = ud,
    };
    return true;
}

void ig_wl_backend_remove_fd(ig_wl_backend_t *be, int fd) {
    if (!be || fd < 0) return;
    for (uint32_t i = 0u; i < be->extra_fd_count; i++) {
        if (be->extra_fds[i].fd == fd) {
            for (uint32_t j = i + 1u; j < be->extra_fd_count; j++) {
                be->extra_fds[j - 1u] = be->extra_fds[j];
            }
            be->extra_fd_count--;
            return;
        }
    }
}

static void wl_report_disconnect(ig_wl_backend_t *be, const char *where, int saved_errno, short revents) {
    if (!be || be->wl_error_exit) return;
    be->wl_error_exit = true;
    be->running = false;
    int wl_err = be->dpy ? wl_display_get_error(be->dpy) : 0;
    if (wl_err == EPROTO && be->dpy) {
        const struct wl_interface *iface = NULL;
        uint32_t obj_id = 0u;
        uint32_t proto_code = wl_display_get_protocol_error(be->dpy, &iface, &obj_id);
        snprintf(g_wl_last_disconnect, sizeof(g_wl_last_disconnect),
                 "compositor disconnected (wl_err=%d, errno=%d): %s — protocol error %u on %s@%u",
                 wl_err, saved_errno, where ? where : "event loop",
                 proto_code, (iface && iface->name) ? iface->name : "unknown", obj_id);
    } else {
        int err_code = wl_err ? wl_err : saved_errno;
        const char *reason = err_code ? strerror(err_code)
                           : ((revents & POLLHUP) ? "compositor hung up (POLLHUP)"
                           : ((revents & POLLERR) ? "socket error (POLLERR)"
                           : ((revents & POLLNVAL) ? "invalid fd (POLLNVAL)"
                           : "unexpected socket disconnect")));
        snprintf(g_wl_last_disconnect, sizeof(g_wl_last_disconnect),
                 "compositor disconnected (wl_err=%d, errno=%d): %s — %s",
                 wl_err, saved_errno, where ? where : "event loop", reason);
    }
    fprintf(stderr, "[igni wayland] %s\n", g_wl_last_disconnect);
    fflush(stderr);
}

static int wl_dispatch_pending_guarded(ig_wl_backend_t *be) {
    be->in_wl_dispatch = true;
    int rc = wl_display_dispatch_pending(be->dpy);
    be->in_wl_dispatch = false;
    return rc;
}

#include "ig_wayland_pacing.h"

void ig_wl_backend_run(ig_wl_backend_t *be, ig_win_t primary_win) {
    if (!be || !be->ctx) return;
    if (!be->headless && !be->dpy) return;
    if (be->headless && be->ctl_fd < 0 && be->extra_fd_count == 0u) return;

    be->primary_win = primary_win;
    be->wl_error_exit = false;
    g_wl_last_disconnect[0] = '\0';
    be->running = true;
    g_wl_sig_stop = 0;
    g_wl_sig_wake_fd = be->wake_fd;
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = wl_sig_handler;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        (void)sigaction(SIGINT,  &sa, NULL);
        (void)sigaction(SIGTERM, &sa, NULL);
    }

    int wl_fd = (!be->headless && be->dpy) ? wl_display_get_fd(be->dpy) : -1;
    bool first_frame = true;
    bool has_primary = !ig_win_is_null(primary_win);

    while (be->running && !g_wl_sig_stop && (!has_primary || ig_win_is_alive(be->ctx, primary_win))) {
        double frame_t0 = wl_now_ms(be);
        wl_pacing_step_out_t pst = wl_pacing_step_and_render(be, primary_win, has_primary, first_frame);
        double frame_dt = wl_now_ms(be) - frame_t0;
        if (!first_frame && !be->headless && frame_dt > 25.0) {
            fprintf(stderr, "[igni wayland] main-thread stall: %.1f ms (render/tick)\n", frame_dt);
            fflush(stderr);
        }
        first_frame = false;
        if (!be->running) break;
        wl_drain_nonblock(be);
        if (!be->running) break;

        arm_core_timerfd(be, wl_now_ms(be));

        bool wl_need_pollout = false;
        if (!be->headless && be->dpy) {
            if (wl_display_get_error(be->dpy) != 0) {
                wl_report_disconnect(be, "display error", errno, 0);
                break;
            }
            bool dispatched = false;
            while (wl_display_prepare_read(be->dpy) != 0) {
                if (wl_dispatch_pending_guarded(be) < 0) {
                    wl_report_disconnect(be, "dispatch_pending", errno, 0);
                    break;
                }
                dispatched = true;
                if (!be->running) break;
            }
            if (!be->running) break;
            if (wl_display_flush(be->dpy) < 0) {
                if (errno == EAGAIN) {
                    wl_need_pollout = true;
                } else {
                    int se = errno;
                    wl_display_cancel_read(be->dpy);
                    wl_report_disconnect(be, "display_flush", se, 0);
                    break;
                }
            }
            if (dispatched) {
                /* Drain any queued high-Hz pointer bursts from wl_fd before looping back
                 * to render so compositor-side 4 KiB wire buffers cannot overflow. */
                struct pollfd wlp = { .fd = wl_fd, .events = POLLIN, .revents = 0 };
                if (wl_fd >= 0 && poll(&wlp, 1, 0) > 0 && (wlp.revents & POLLIN)) {
                    if (wl_display_read_events(be->dpy) < 0) {
                        wl_report_disconnect(be, "read_events", errno, wlp.revents);
                        break;
                    }
                    if (wl_dispatch_pending_guarded(be) < 0) {
                        wl_report_disconnect(be, "dispatch_pending", errno, wlp.revents);
                        break;
                    }
                } else {
                    wl_display_cancel_read(be->dpy);
                    if (wlp.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                        wl_report_disconnect(be, "poll", 0, wlp.revents);
                        break;
                    }
                }
                wl_flush_pending_motion(be);
                continue;
            }
        }

        struct pollfd pfds[5u + IG_WL_MAX_EXTRA_FDS];
        pfds[0] = (struct pollfd){
            .fd = wl_fd,
            .events = (short)(POLLIN | (wl_need_pollout ? POLLOUT : 0)),
            .revents = 0,
        };
        pfds[1] = (struct pollfd){ .fd = be->repeat_fd, .events = POLLIN, .revents = 0 };
        pfds[2] = (struct pollfd){ .fd = be->timer_fd,  .events = POLLIN, .revents = 0 };
        pfds[3] = (struct pollfd){ .fd = be->wake_fd,   .events = POLLIN, .revents = 0 };
        pfds[4] = (struct pollfd){ .fd = be->ctl_fd,    .events = POLLIN, .revents = 0 };
        uint32_t n_extra = be->extra_fd_count;
        if (n_extra > IG_WL_MAX_EXTRA_FDS) n_extra = IG_WL_MAX_EXTRA_FDS;
        ig_wl_extra_fd_t extra_snap[IG_WL_MAX_EXTRA_FDS];
        for (uint32_t i = 0u; i < n_extra; i++) {
            extra_snap[i] = be->extra_fds[i];
            pfds[5u + i] = (struct pollfd){
                .fd = extra_snap[i].fd,
                .events = extra_snap[i].events,
                .revents = 0,
            };
        }
        /* Sleep at 0% idle CPU when idle; lock to compositor vblank (with 100ms occlusion guard) when active! */
        int timeout_ms = wl_pacing_poll_timeout_ms(be, &pst);
        int pr = poll(pfds, 5u + n_extra, timeout_ms);
        if (!be->headless && be->dpy) {
            if (pr > 0 && (pfds[0].revents & POLLIN)) {
                if (wl_display_read_events(be->dpy) < 0) {
                    wl_report_disconnect(be, "read_events", errno, pfds[0].revents);
                    break;
                }
                if (wl_dispatch_pending_guarded(be) < 0) {
                    wl_report_disconnect(be, "dispatch_pending", errno, pfds[0].revents);
                    break;
                }
                if (wl_display_get_error(be->dpy) != 0) {
                    wl_report_disconnect(be, "display error", errno, pfds[0].revents);
                    break;
                }
                if (pfds[0].revents & (POLLHUP | POLLERR | POLLNVAL)) {
                    wl_report_disconnect(be, "poll", 0, pfds[0].revents);
                    break;
                }
                /* Coalesce any burst Wayland events already queued in socket buffer before presenting */
                for (int drain = 0; drain < 8; drain++) {
                    if (wl_display_prepare_read(be->dpy) != 0) {
                        if (wl_dispatch_pending_guarded(be) < 0) {
                            wl_report_disconnect(be, "dispatch_pending", errno, 0);
                            break;
                        }
                        continue;
                    }
                    struct pollfd wlp = { .fd = wl_fd, .events = POLLIN, .revents = 0 };
                    int wpr = poll(&wlp, 1, 0);
                    if (wpr > 0 && (wlp.revents & POLLIN)) {
                        if (wl_display_read_events(be->dpy) < 0) {
                            wl_report_disconnect(be, "read_events", errno, wlp.revents);
                            break;
                        }
                        if (wl_dispatch_pending_guarded(be) < 0) {
                            wl_report_disconnect(be, "dispatch_pending", errno, wlp.revents);
                            break;
                        }
                        if (wl_display_get_error(be->dpy) != 0) {
                            wl_report_disconnect(be, "display error", errno, wlp.revents);
                            break;
                        }
                        if (wlp.revents & (POLLHUP | POLLERR | POLLNVAL)) {
                            wl_report_disconnect(be, "poll", 0, wlp.revents);
                            break;
                        }
                    } else {
                        wl_display_cancel_read(be->dpy);
                        if (wpr > 0 && (wlp.revents & (POLLHUP | POLLERR | POLLNVAL))) {
                            wl_report_disconnect(be, "poll", 0, wlp.revents);
                        }
                        break;
                    }
                }
                if (!be->running) break;
                wl_flush_pending_motion(be);
            } else {
                wl_display_cancel_read(be->dpy);
                if (pr > 0 && (pfds[0].revents & (POLLHUP | POLLERR | POLLNVAL))) {
                    wl_report_disconnect(be, "poll", 0, pfds[0].revents);
                    break;
                }
            }
            if (pr > 0 && (pfds[0].revents & POLLOUT)) {
                if (wl_display_flush(be->dpy) < 0 && errno != EAGAIN) {
                    wl_report_disconnect(be, "display_flush", errno, pfds[0].revents);
                    break;
                }
            }
            if (wl_display_get_error(be->dpy) != 0) {
                wl_report_disconnect(be, "display error", errno, pfds[0].revents);
                break;
            }
        }
        if (pr > 0 && be->repeat_fd >= 0 && (pfds[1].revents & POLLIN)) {
            uint64_t exp = 0u;
            if (read(be->repeat_fd, &exp, sizeof(exp)) == (ssize_t)sizeof(exp) && be->repeat_active) {
                dispatch_key_to_ctx(be, be->repeat_keycode, true);
            }
        }
        if (pr > 0 && be->timer_fd >= 0 && (pfds[2].revents & POLLIN)) {
            uint64_t exp = 0u;
            ssize_t nr = read(be->timer_fd, &exp, sizeof(exp));
            (void)nr;
        }
        if (pr > 0 && be->wake_fd >= 0 && (pfds[3].revents & POLLIN)) {
            uint64_t exp = 0u;
            ssize_t nr = read(be->wake_fd, &exp, sizeof(exp));
            (void)nr;
        }
#ifndef IG_NO_CTL
        if (pr > 0 && be->ctl_fd >= 0 && (pfds[4].revents & POLLIN)) {
            for (;;) {
                int cfd = accept4(be->ctl_fd, NULL, NULL, SOCK_CLOEXEC);
                if (cfd < 0) break;
                struct ucred cred;
                socklen_t cred_len = (socklen_t)sizeof(cred);
                if (getsockopt(cfd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) != 0 ||
                    cred_len != (socklen_t)sizeof(cred) ||
                    cred.uid != geteuid()) {
                    close(cfd);
                    continue;
                }
                wl_handle_ctl_client(be, cfd);
                if (be->on_ctl_done) be->on_ctl_done(be->on_ctl_cmd_ud);
                wl_drain_nonblock(be);
                if (!be->running) break;
            }
        }
#endif
        if (pr > 0 && be->running) {
            bool synced_time = false;
            for (uint32_t i = 0u; i < n_extra && be->running; i++) {
                if (pfds[5u + i].revents == 0 || !extra_snap[i].fn) continue;
                /* Re-verify entry is still registered: a prior ctl reload or extra_fd callback
                 * may have unregistered this fd and unloaded its .so! */
                bool still_registered = false;
                for (uint32_t k = 0u; k < be->extra_fd_count; k++) {
                    if (be->extra_fds[k].fd == extra_snap[i].fd &&
                        be->extra_fds[k].fn == extra_snap[i].fn &&
                        be->extra_fds[k].ud == extra_snap[i].ud) {
                        still_registered = true;
                        break;
                    }
                }
                if (!still_registered) continue;
                if (!synced_time) {
                    (void)ig_timers_tick(be->ctx, wl_now_ms(be));
                    synced_time = true;
                }
                double e_t0 = wl_now_ms(be);
                extra_snap[i].fn(extra_snap[i].fd, pfds[5u + i].revents, extra_snap[i].ud);
                double e_dt = wl_now_ms(be) - e_t0;
                if (!be->headless && e_dt > 25.0) {
                    fprintf(stderr, "[igni wayland] main-thread stall: %.1f ms (extra_fd=%d)\n",
                            e_dt, extra_snap[i].fd);
                    fflush(stderr);
                }
                wl_drain_nonblock(be);
            }
        }
    }
    g_wl_sig_wake_fd = -1;
}

/* ==================== Standard Agent-Native CLI & App Runner ==================== */

void ig_wl_cli_init(ig_wl_cli_t *cli, float default_w, float default_h) {
    if (!cli) return;
    memset(cli, 0, sizeof(*cli));
    cli->width         = default_w > 100.0f ? default_w : 1040.0f;
    cli->height        = default_h > 100.0f ? default_h : 700.0f;
    cli->dpi           = 1.0f;
    cli->font_size         = 0.0f;
    cli->dark_override     = -1;
    cli->gpu_tier_override = -1;
}

void ig_wl_cli_parse(ig_wl_cli_t *cli, int argc, char **argv) {
    if (!cli || !argv) return;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            float w = 0.0f, h = 0.0f;
            if (sscanf(argv[++i], "%fx%f", &w, &h) == 2 && w >= 100.0f && h >= 100.0f) {
                cli->width = w; cli->height = h;
            }
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            float w = (float)atof(argv[++i]);
            if (w >= 100.0f) cli->width = w;
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            float h = (float)atof(argv[++i]);
            if (h >= 100.0f) cli->height = h;
        } else if (strcmp(argv[i], "--dpi") == 0 && i + 1 < argc) {
            float d = (float)atof(argv[++i]);
            if (isfinite(d) && d > 0.0f) cli->dpi = ig_clampf(d, 0.5f, 4.0f);
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            float f = (float)atof(argv[++i]);
            if (f >= 10.0f && f <= 36.0f) cli->font_size = f;
        } else if (strcmp(argv[i], "--zoom") == 0 && i + 1 < argc) {
            float z = (float)atof(argv[++i]);
            if (z >= 0.5f && z <= 2.5f) cli->zoom = z;
        } else if (strcmp(argv[i], "--reduced-motion") == 0) {
            cli->reduced_motion = true;
        } else if (strcmp(argv[i], "--dark") == 0) {
            cli->dark_override = 1;
        } else if (strcmp(argv[i], "--light") == 0) {
            cli->dark_override = 0;
        } else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
            const char *t = argv[++i];
            cli->dark_override = (strcmp(t, "light") == 0) ? 0 : 1;
        } else if (strcmp(argv[i], "--gpu-tier") == 0 && i + 1 < argc) {
            const char *g = argv[++i];
            if (strcmp(g, "software") == 0 || strcmp(g, "sw") == 0)       cli->gpu_tier_override = (int)IG_GPU_TIER_SOFTWARE;
            else if (strcmp(g, "low") == 0 || strcmp(g, "low-power") == 0) cli->gpu_tier_override = (int)IG_GPU_TIER_LOW_POWER;
            else if (strcmp(g, "full") == 0)                              cli->gpu_tier_override = (int)IG_GPU_TIER_FULL;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            cli->show_help = true;
        } else if (strcmp(argv[i], "--headless") == 0) {
            cli->headless = true;
        } else if (strcmp(argv[i], "--audit-json") == 0) {
            cli->audit_json = true;
            cli->headless   = true;
        } else if (strcmp(argv[i], "--stress-text") == 0) {
            cli->stress_text = true;
            cli->audit_json  = true;
            cli->headless    = true;
        } else if (strcmp(argv[i], "--dump-tree") == 0) {
            cli->dump_tree = true;
            cli->headless  = true;
        } else if (strcmp(argv[i], "--trace-json") == 0) {
            cli->trace_json = true;
            cli->headless   = true;
        } else if ((strcmp(argv[i], "--render-png") == 0 || strcmp(argv[i], "--screenshot") == 0) && i + 1 < argc) {
            cli->render_png = argv[++i];
            cli->headless   = true;
        } else if (strcmp(argv[i], "--ctl-sock") == 0 && i + 1 < argc) {
            cli->ctl_sock = argv[++i];
        }
    }
}

int ig_wl_app_run(const ig_wl_app_desc_t *desc, int argc, char **argv) {
    if (!desc) return 2;
    ig_wl_cli_t cli;
    ig_wl_cli_init(&cli, desc->default_w, desc->default_h);
    ig_wl_cli_parse(&cli, argc, argv);
    if (cli.show_help) {
        const char *prog = (argc > 0 && argv && argv[0]) ? argv[0] : (desc->app_id ? desc->app_id : "igni");
        printf("Usage: %s [options]\n"
               "  --size WxH         Initial window size (default %.0fx%.0f)\n"
               "  --dpi SCALE        Display DPI scale factor (0.5..4.0)\n"
               "  --font-size PX     Base font size in px (10..36)\n"
               "  --dark | --light   Force dark or light theme\n"
               "  --gpu-tier MODE    GPU capability tier: full | low | software\n"
#ifndef IG_NO_CTL
               "  --headless         Run headless Vulkan mode\n"
               "  --audit-json       Run WCAG/layout audit and print JSON\n"
               "  --stress-text      Substitute hostile dynamic text & audit overflow/caps\n"
               "  --dump-tree        Dump accessibility tree JSON\n"
               "  --trace-json       Dump causal signal/layout trace JSON\n"
               "  --render-png PATH  Render frame to PNG\n"
               "  --ctl-sock PATH    Listen for `igni ctl` automation\n"
#endif
               "  -h, --help         Show this help and exit\n",
               prog, (double)cli.width, (double)cli.height);
        return 0;
    }

    ig_ctx_t *ctx = ig_ctx_create();
    if (!ctx) return 1;

    ig_wl_backend_t be;
    if (!ig_wl_backend_init_ex(&be, ctx, cli.headless, desc->app_id ? desc->app_id : "igni",
                                cli.gpu_tier_override)) {
        fprintf(stderr, "Failed to initialize Igni backend\n");
        ig_ctx_destroy(ctx);
        return 1;
    }

    if (cli.dark_override == 0) ig_theme_set_dark(ctx, false);
    else if (cli.dark_override == 1) ig_theme_set_dark(ctx, true);
    if (cli.font_size >= 10.0f) ig_theme_set_base_font(ctx, cli.font_size);
    if (cli.zoom >= 0.5f) ig_theme_set_zoom(ctx, cli.zoom);
    if (cli.reduced_motion) ig_theme_set_reduced_motion(ctx, true);
    if (cli.audit_json || cli.dump_tree || cli.trace_json || (cli.render_png && !cli.ctl_sock)) {
        ig_set_calm_motion(ctx, true);
    }

    be.pending_win_transparent = desc->transparent;
    be.pending_win_decoration  = (ig_win_decoration_t)(desc->decoration & 3u);
    ig_win_t win = ig_win_create(ctx, desc->title ? desc->title : "Igni",
                                   cli.width, cli.height, cli.dpi);
    be.pending_win_transparent = false;
    be.pending_win_decoration  = IG_WIN_DECORATION_AUTO;
    be.atlas.measure_dpi_scale = ig_win_dpi_scale(ctx, win);
    be.primary_win   = win;
    be.on_tick       = desc->on_tick;
    be.on_tick_ud    = desc->ud;
    be.on_route      = desc->on_route;
    be.on_route_ud   = desc->ud;
    be.on_ctl_cmd    = desc->on_ctl_cmd;
    be.on_ctl_cmd_ud = desc->ud;

#ifndef IG_NO_CTL
    if (cli.trace_json || (cli.ctl_sock && cli.ctl_sock[0])) {
        ig_trace_set_enabled(ctx, true);
    }
#endif

    /* Seed monotonic timer clock before on_mount so scope-owned timers start from now_ms, not 0 */
    (void)ig_timers_tick(ctx, wl_now_ms(&be));

    if (desc->on_mount) desc->on_mount(ctx, win, desc->ud);
    if (desc->on_backend_ready) desc->on_backend_ready(&be, ctx, win, desc->ud);
    ctl_settle_frame(&be);

#ifndef IG_NO_CTL
    if (cli.ctl_sock && cli.ctl_sock[0]) {
        if (!ig_wl_backend_listen_ctl(&be, cli.ctl_sock)) {
            fprintf(stderr, "Failed to bind --ctl-sock %s\n", cli.ctl_sock);
            be.ctx = NULL;
            ig_ctx_destroy(ctx);
            ig_wl_backend_destroy(&be);
            return 1;
        }
    }

    int rc = 0;
    if (cli.audit_json || cli.dump_tree || cli.trace_json || (cli.render_png && !cli.ctl_sock)) {
        if (cli.render_png) {
            if (!ig_wl_backend_render_win(&be, win, true, cli.render_png, NULL)) rc = 1;
        } else if (cli.trace_json) {
            /* Compile one render plan so render_compile appears in causal trace */
            ig_render_plan_t tmp_plan;
            ig_render_plan_init(&tmp_plan, ig_alloc_default());
            (void)ig_render_plan_compile(ctx, win, &tmp_plan, true);
            ig_render_plan_free(&tmp_plan);
        }
        if (cli.dump_tree) {
            ig_str_buf_t out;
            ig_str_buf_init(&out, ig_alloc_default());
            ig_a11y_dump_json(ctx, win, &out);
            printf("%s\n", ig_str_buf_cstr(&out));
            ig_str_buf_free(&out);
        }
        if (cli.trace_json) {
            ig_str_buf_t out;
            ig_str_buf_init(&out, ig_alloc_default());
            ig_trace_write_json(ctx, &out);
            printf("%s\n", ig_str_buf_cstr(&out));
            ig_str_buf_free(&out);
        }
        if (cli.audit_json) {
            ig_audit_report_t rep;
            ig_audit_report_init(&rep, ig_alloc_default());
            bool ok = cli.stress_text
                    ? ig_audit_stress_text_window(ctx, win, &rep)
                    : ig_audit_window(ctx, win, &rep);
            ig_str_buf_t out;
            ig_str_buf_init(&out, ig_alloc_default());
            ig_audit_write_json(&rep, &out);
            printf("%s\n", ig_str_buf_cstr(&out));
            ig_str_buf_free(&out);
            ig_audit_report_free(&rep);
            if (!ok) rc = 1;
        }
    } else {
        ig_wl_backend_run(&be, win);
        if (be.wl_error_exit) rc = 1;
    }
#else
    int rc = 0;
    ig_wl_backend_run(&be, win);
    if (be.wl_error_exit) rc = 1;
#endif

    /* Destroy core context BEFORE backend so win_destroy callbacks run while Vulkan/Wayland are alive */
    be.ctx = NULL;
    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
    return rc;
}

typedef struct {
    const ig_app_desc_t *desc;
    const char           *initial_route;
} ig_app_wl_wrap_t;

static void ig_app_wl_on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    ig_app_wl_wrap_t *w = (ig_app_wl_wrap_t *)ud;
    if (!w || !w->desc) return;
    if (w->desc->on_mount) w->desc->on_mount(ctx, win, w->desc->ud);
    if (w->initial_route) {
        if (w->desc->on_route) w->desc->on_route(ctx, w->initial_route, w->desc->ud);
        else                   ig_ctx_router_dispatch_external(ctx, w->initial_route);
    }
}

static bool ig_app_wl_on_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    ig_app_wl_wrap_t *w = (ig_app_wl_wrap_t *)ud;
    if (w && w->desc && w->desc->on_tick) {
        return w->desc->on_tick(ctx, dt_sec, w->desc->ud);
    }
    return false;
}

static void ig_app_wl_on_route(ig_ctx_t *ctx, const char *hash, void *ud) {
    ig_app_wl_wrap_t *w = (ig_app_wl_wrap_t *)ud;
    if (w && w->desc && w->desc->on_route) {
        w->desc->on_route(ctx, hash, w->desc->ud);
    }
}

int ig_app_run(const ig_app_desc_t *desc, int argc, char **argv) {
    if (!desc) return 2;
    const char *initial_route = NULL;
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--route") == 0) initial_route = argv[i + 1];
    }
    ig_app_wl_wrap_t wrap = {
        .desc          = desc,
        .initial_route = initial_route,
    };
    ig_wl_app_desc_t wl_desc = {
        .title      = desc->title,
        .app_id     = desc->app_id,
        .default_w  = desc->default_w,
        .default_h  = desc->default_h,
        .decoration = desc->decoration,
        .on_mount   = ig_app_wl_on_mount,
        .on_tick    = desc->on_tick ? ig_app_wl_on_tick : NULL,
        .on_route   = desc->on_route ? ig_app_wl_on_route : NULL,
        .ud         = &wrap,
    };
    return ig_wl_app_run(&wl_desc, argc, argv);
}
