#define _GNU_SOURCE
#include "iui_wayland.h"

#include "cursor-shape-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "text-input-unstable-v3-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

/* ==================== Monotonic Clock & Helpers ==================== */

static uint64_t wl_now_ms(void *ud) {
    (void)ud;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
}

static iui_wl_win_t *find_win_by_handle(iui_wl_backend_t *be, iui_win_t h) {
    if (!be || iui_win_is_null(h)) return NULL;
    for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && iui_win_eq(be->wins[i].handle, h)) {
            return &be->wins[i];
        }
    }
    return NULL;
}

static iui_wl_win_t *find_win_by_surface(iui_wl_backend_t *be, struct wl_surface *surf) {
    if (!be || !surf) return NULL;
    for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && be->wins[i].wl_surf == surf) {
            return &be->wins[i];
        }
    }
    return NULL;
}

static uint32_t cursor_to_wp_shape(iui_cursor_t c) {
    switch (c) {
        case IUI_CURSOR_POINTER:     return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
        case IUI_CURSOR_TEXT:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
        case IUI_CURSOR_MOVE:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE;
        case IUI_CURSOR_EW_RESIZE:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE;
        case IUI_CURSOR_NS_RESIZE:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE;
        case IUI_CURSOR_GRAB:        return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB;
        case IUI_CURSOR_GRABBING:    return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING;
        case IUI_CURSOR_NOT_ALLOWED: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED;
        case IUI_CURSOR_DEFAULT:
        default:                     return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
    }
}

static uint32_t evdev_to_iui_key(uint32_t evdev) {
    switch (evdev) {
        case KEY_TAB:       return IUI_KEY_TAB;
        case KEY_ENTER:
        case KEY_KPENTER:   return IUI_KEY_ENTER;
        case KEY_ESC:       return IUI_KEY_ESCAPE;
        case KEY_SPACE:     return IUI_KEY_SPACE;
        case KEY_BACKSPACE: return IUI_KEY_BACKSPACE;
        case KEY_DELETE:    return IUI_KEY_DELETE;
        case KEY_LEFT:      return IUI_KEY_LEFT;
        case KEY_RIGHT:     return IUI_KEY_RIGHT;
        case KEY_UP:        return IUI_KEY_UP;
        case KEY_DOWN:      return IUI_KEY_DOWN;
        case KEY_HOME:      return IUI_KEY_HOME;
        case KEY_END:       return IUI_KEY_END;
        case KEY_PAGEUP:    return IUI_KEY_PAGE_UP;
        case KEY_PAGEDOWN:  return IUI_KEY_PAGE_DOWN;
        case KEY_EQUAL:
        case KEY_KPPLUS:    return IUI_KEY_PLUS;
        case KEY_MINUS:
        case KEY_KPMINUS:   return IUI_KEY_MINUS;
        case KEY_0:
        case KEY_KP0:       return IUI_KEY_0;
        default:            return IUI_KEY_CHAR + evdev;
    }
}

/* ==================== Key Repeat Timer ==================== */

static void repeat_disarm(iui_wl_backend_t *be) {
    if (!be) return;
    be->repeat_active = false;
    be->repeat_keycode = 0u;
    if (be->repeat_fd >= 0) {
        struct itimerspec off = { 0 };
        (void)timerfd_settime(be->repeat_fd, 0, &off, NULL);
    }
}

static void repeat_arm(iui_wl_backend_t *be, uint32_t keycode) {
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

static void dispatch_key_to_ctx(iui_wl_backend_t *be, uint32_t keycode, bool pressed) {
    if (!be || !be->ctx) return;
    iui_win_t win = !iui_win_is_null(be->kbd_win) ? be->kbd_win : be->primary_win;
    uint32_t key = evdev_to_iui_key(keycode);
    uint64_t now = wl_now_ms(be);

    /* Built-in runtime zoom shortcuts (Ctrl++, Ctrl+-, Ctrl+0) — resolves ISS-001 */
    if (pressed && (be->mods & IUI_MOD_CTRL) != 0u) {
        const iui_theme_t *th = iui_ctx_theme(be->ctx);
        float z = th ? th->zoom : 1.0f;
        if (key == IUI_KEY_PLUS) {
            iui_theme_set_zoom(be->ctx, iui_clampf(z + 0.10f, 0.6f, 2.2f));
            return;
        } else if (key == IUI_KEY_MINUS) {
            iui_theme_set_zoom(be->ctx, iui_clampf(z - 0.10f, 0.6f, 2.2f));
            return;
        } else if (key == IUI_KEY_0) {
            iui_theme_set_zoom(be->ctx, 1.0f);
            return;
        }
    }

    iui_input_key(be->ctx, win, key, be->mods, pressed, now);
    if (pressed && be->xkb_state && (be->mods & (IUI_MOD_CTRL | IUI_MOD_ALT | IUI_MOD_SUPER)) == 0u) {
        char utf8[32] = { 0 };
        int n = xkb_state_key_get_utf8(be->xkb_state, keycode + 8u, utf8, sizeof(utf8));
        if (n > 0 && (unsigned char)utf8[0] >= 0x20u && (unsigned char)utf8[0] != 0x7Fu) {
            iui_input_text(be->ctx, win, utf8, now);
        }
    }
}

/* ==================== Wayland Input, Clipboard & IME Listeners ==================== */

static void ptr_enter(void *data, struct wl_pointer *p, uint32_t serial,
                      struct wl_surface *surf, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->ptr_enter_serial = serial;
    be->last_input_serial = serial;
    be->cur_cursor_shape = 0u;
    iui_wl_win_t *w = find_win_by_surface(be, surf);
    if (!w) return;
    be->ptr_win = w->handle;
    be->ptr_x = (float)wl_fixed_to_double(sx);
    be->ptr_y = (float)wl_fixed_to_double(sy);
    iui_input_pointer_move(be->ctx, w->handle, be->ptr_x, be->ptr_y, wl_now_ms(be));
}

static void ptr_leave(void *data, struct wl_pointer *p, uint32_t serial, struct wl_surface *surf) {
    (void)p; (void)serial; (void)surf;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->ptr_win = IUI_WIN_NULL;
    be->cur_cursor_shape = 0u;
}

static void ptr_motion(void *data, struct wl_pointer *p, uint32_t t, wl_fixed_t sx, wl_fixed_t sy) {
    (void)p; (void)t;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->ptr_x = (float)wl_fixed_to_double(sx);
    be->ptr_y = (float)wl_fixed_to_double(sy);
    if (!iui_win_is_null(be->ptr_win)) {
        iui_input_pointer_move(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, wl_now_ms(be));
        if (be->cursor_dev) {
            iui_node_t hov = iui_hovered_node(be->ctx);
            const iui_style_t *st = iui_node_get_style(be->ctx, hov);
            uint32_t want = cursor_to_wp_shape(st ? st->cursor : IUI_CURSOR_DEFAULT);
            if (want != be->cur_cursor_shape) {
                wp_cursor_shape_device_v1_set_shape(be->cursor_dev, be->ptr_enter_serial, want);
                be->cur_cursor_shape = want;
            }
        }
    }
}

static void ptr_button(void *data, struct wl_pointer *p, uint32_t serial, uint32_t t,
                       uint32_t btn, uint32_t state) {
    (void)p; (void)t;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->last_input_serial = serial;
    if (iui_win_is_null(be->ptr_win)) return;
    uint8_t b = 0u;
    if (btn == BTN_MIDDLE) b = 1u;
    else if (btn == BTN_RIGHT) b = 2u;
    uint64_t now = wl_now_ms(be);
    if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
        iui_input_pointer_down(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, b, now);
    } else {
        iui_input_pointer_up(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, b, now);
    }
}

static void ptr_axis(void *data, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t val) {
    (void)p; (void)t;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    if (iui_win_is_null(be->ptr_win)) return;
    float v = (float)wl_fixed_to_double(val);
    float wx = (axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL) ? v : 0.0f;
    float wy = (axis == WL_POINTER_AXIS_VERTICAL_SCROLL) ? v : 0.0f;
    iui_input_wheel(be->ctx, be->ptr_win, be->ptr_x, be->ptr_y, wx, wy, wl_now_ms(be));
}

static void ptr_frame(void *d, struct wl_pointer *p) { (void)d; (void)p; }
static void ptr_axis_src(void *d, struct wl_pointer *p, uint32_t s) { (void)d; (void)p; (void)s; }
static void ptr_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) { (void)d; (void)p; (void)t; (void)a; }
static void ptr_axis_disc(void *d, struct wl_pointer *p, uint32_t a, int32_t s) { (void)d; (void)p; (void)a; (void)s; }

static const struct wl_pointer_listener k_ptr_l = {
    .enter = ptr_enter, .leave = ptr_leave, .motion = ptr_motion, .button = ptr_button,
    .axis = ptr_axis, .frame = ptr_frame, .axis_source = ptr_axis_src,
    .axis_stop = ptr_axis_stop, .axis_discrete = ptr_axis_disc,
};

static void kbd_keymap(void *data, struct wl_keyboard *k, uint32_t fmt, int32_t fd, uint32_t sz) {
    (void)k;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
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

static void kbd_enter(void *data, struct wl_keyboard *k, uint32_t serial,
                      struct wl_surface *surf, struct wl_array *keys) {
    (void)k; (void)keys;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->last_input_serial = serial;
    iui_wl_win_t *w = find_win_by_surface(be, surf);
    be->kbd_win = w ? w->handle : IUI_WIN_NULL;
}

static void kbd_leave(void *data, struct wl_keyboard *k, uint32_t serial, struct wl_surface *surf) {
    (void)k; (void)serial; (void)surf;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    repeat_disarm(be);
    be->kbd_win = IUI_WIN_NULL;
}

static void kbd_key(void *data, struct wl_keyboard *k, uint32_t serial, uint32_t t,
                    uint32_t key, uint32_t state) {
    (void)k; (void)t;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->last_input_serial = serial;
    bool pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
    if (pressed) repeat_arm(be, key);
    else if (be->repeat_active && be->repeat_keycode == key) repeat_disarm(be);
    dispatch_key_to_ctx(be, key, pressed);
}

static void kbd_mods(void *data, struct wl_keyboard *k, uint32_t serial,
                     uint32_t dep, uint32_t lat, uint32_t lck, uint32_t grp) {
    (void)k; (void)serial;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    if (!be->xkb_state) return;
    xkb_state_update_mask(be->xkb_state, dep, lat, lck, 0u, 0u, grp);
    uint32_t m = 0u;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0) m |= IUI_MOD_SHIFT;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_CTRL,  XKB_STATE_MODS_EFFECTIVE) > 0) m |= IUI_MOD_CTRL;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_ALT,   XKB_STATE_MODS_EFFECTIVE) > 0) m |= IUI_MOD_ALT;
    if (xkb_state_mod_name_is_active(be->xkb_state, XKB_MOD_NAME_LOGO,  XKB_STATE_MODS_EFFECTIVE) > 0) m |= IUI_MOD_SUPER;
    be->mods = m;
}

static void kbd_repeat_info(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay) {
    (void)k;
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    be->repeat_rate  = rate;
    be->repeat_delay = delay;
}

static const struct wl_keyboard_listener k_kbd_l = {
    .keymap = kbd_keymap, .enter = kbd_enter, .leave = kbd_leave,
    .key = kbd_key, .modifiers = kbd_mods, .repeat_info = kbd_repeat_info,
};

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !be->ptr) {
        be->ptr = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(be->ptr, &k_ptr_l, be);
        if (be->cursor_mgr && !be->cursor_dev) {
            be->cursor_dev = wp_cursor_shape_manager_v1_get_pointer(be->cursor_mgr, be->ptr);
        }
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !be->kbd) {
        be->kbd = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(be->kbd, &k_kbd_l, be);
    }
}
static void seat_name(void *d, struct wl_seat *s, const char *n) { (void)d; (void)s; (void)n; }
static const struct wl_seat_listener k_seat_l = { .capabilities = seat_caps, .name = seat_name };

static void xdg_wm_ping(void *d, struct xdg_wm_base *wm, uint32_t serial) {
    (void)d;
    xdg_wm_base_pong(wm, serial);
}
static const struct xdg_wm_base_listener k_xdg_wm_l = { .ping = xdg_wm_ping };

/* Clipboard */
static void offer_offer(void *d, struct wl_data_offer *o, const char *mime) {
    (void)o;
    iui_wl_backend_t *be = (iui_wl_backend_t *)d;
    if (mime && (strcmp(mime, "text/plain;charset=utf-8") == 0 || strcmp(mime, "text/plain") == 0)) {
        be->sel_has_utf8 = true;
    }
}
static void offer_sa(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static void offer_a(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static const struct wl_data_offer_listener k_offer_l = { .offer = offer_offer, .source_actions = offer_sa, .action = offer_a };

static void ddev_offer(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)dd;
    if (o) wl_data_offer_add_listener(o, &k_offer_l, d);
}
static void ddev_enter(void *d, struct wl_data_device *dd, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *o) { (void)d; (void)dd; (void)s; (void)sf; (void)x; (void)y; (void)o; }
static void ddev_leave(void *d, struct wl_data_device *dd) { (void)d; (void)dd; }
static void ddev_motion(void *d, struct wl_data_device *dd, uint32_t t, wl_fixed_t x, wl_fixed_t y) { (void)d; (void)dd; (void)t; (void)x; (void)y; }
static void ddev_drop(void *d, struct wl_data_device *dd) { (void)d; (void)dd; }
static void ddev_sel(void *d, struct wl_data_device *dd, struct wl_data_offer *o) {
    (void)dd;
    iui_wl_backend_t *be = (iui_wl_backend_t *)d;
    if (be->sel_offer && be->sel_offer != o) wl_data_offer_destroy(be->sel_offer);
    be->sel_offer = o;
    if (!o) be->sel_has_utf8 = false;
}
static const struct wl_data_device_listener k_ddev_l = {
    .data_offer = ddev_offer, .enter = ddev_enter, .leave = ddev_leave,
    .motion = ddev_motion, .drop = ddev_drop, .selection = ddev_sel,
};

static void dsrc_target(void *d, struct wl_data_source *s, const char *m) { (void)d; (void)s; (void)m; }
static void dsrc_send(void *d, struct wl_data_source *s, const char *m, int32_t fd) {
    (void)s; (void)m;
    iui_wl_backend_t *be = (iui_wl_backend_t *)d;
    if (be->copy_len > 0u) (void)write(fd, be->copy_buf, be->copy_len);
    close(fd);
}
static void dsrc_cancel(void *d, struct wl_data_source *s) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)d;
    if (be->copy_src == s) be->copy_src = NULL;
    wl_data_source_destroy(s);
}
static const struct wl_data_source_listener k_dsrc_l = {
    .target = dsrc_target, .send = dsrc_send, .cancelled = dsrc_cancel,
};

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
                       const char *iface, uint32_t ver) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)data;
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        be->comp = (struct wl_compositor *)wl_registry_bind(reg, name, &wl_compositor_interface, ver < 4u ? ver : 4u);
    } else if (strcmp(iface, wl_seat_interface.name) == 0) {
        be->seat = (struct wl_seat *)wl_registry_bind(reg, name, &wl_seat_interface, ver < 5u ? ver : 5u);
        wl_seat_add_listener(be->seat, &k_seat_l, be);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        be->xdg_base = (struct xdg_wm_base *)wl_registry_bind(reg, name, &xdg_wm_base_interface, ver < 2u ? ver : 2u);
        xdg_wm_base_add_listener(be->xdg_base, &k_xdg_wm_l, be);
    } else if (strcmp(iface, wp_viewporter_interface.name) == 0) {
        be->viewporter = (struct wp_viewporter *)wl_registry_bind(reg, name, &wp_viewporter_interface, 1u);
    } else if (strcmp(iface, wp_fractional_scale_manager_v1_interface.name) == 0) {
        be->frac_mgr = (struct wp_fractional_scale_manager_v1 *)wl_registry_bind(reg, name, &wp_fractional_scale_manager_v1_interface, 1u);
    } else if (strcmp(iface, wp_cursor_shape_manager_v1_interface.name) == 0) {
        be->cursor_mgr = (struct wp_cursor_shape_manager_v1 *)wl_registry_bind(reg, name, &wp_cursor_shape_manager_v1_interface, 1u);
    } else if (strcmp(iface, wl_data_device_manager_interface.name) == 0) {
        be->data_mgr = (struct wl_data_device_manager *)wl_registry_bind(reg, name, &wl_data_device_manager_interface, ver < 3u ? ver : 3u);
    } else if (strcmp(iface, zwp_text_input_manager_v3_interface.name) == 0) {
        be->ti_mgr = (struct zwp_text_input_manager_v3 *)wl_registry_bind(reg, name, &zwp_text_input_manager_v3_interface, 1u);
    }
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t n) { (void)d; (void)r; (void)n; }
static const struct wl_registry_listener k_reg_l = { .global = reg_global, .global_remove = reg_remove };

/* ==================== Window & Popup Surface Listeners ==================== */

static void sync_win_surface_scale(iui_wl_win_t *w) {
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
    iui_win_resize(w->be->ctx, w->handle, w->logical_w, w->logical_h, w->dpi_scale);
}

static void frac_preferred_scale(void *data, struct wp_fractional_scale_v1 *fs, uint32_t scale120) {
    (void)fs;
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    if (!w || !w->active || scale120 == 0u) return;
    w->dpi_scale = (float)scale120 / 120.0f;
    sync_win_surface_scale(w);
}
static const struct wp_fractional_scale_v1_listener k_frac_l = { .preferred_scale = frac_preferred_scale };

static void xdg_surf_configure(void *data, struct xdg_surface *xs, uint32_t serial) {
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    xdg_surface_ack_configure(xs, serial);
    w->configured = true;
    sync_win_surface_scale(w);
}
static const struct xdg_surface_listener k_xdg_surf_l = { .configure = xdg_surf_configure };

static void xdg_top_configure(void *data, struct xdg_toplevel *xt, int32_t width, int32_t height,
                              struct wl_array *states) {
    (void)xt; (void)states;
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    if (width > 0 && height > 0) {
        w->logical_w = (float)width;
        w->logical_h = (float)height;
    }
}

static void xdg_top_close(void *data, struct xdg_toplevel *xt) {
    (void)xt;
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    w->close_requested = true;
}
static const struct xdg_toplevel_listener k_xdg_top_l = { .configure = xdg_top_configure, .close = xdg_top_close };

static void xdg_pop_configure(void *data, struct xdg_popup *xp, int32_t x, int32_t y,
                              int32_t width, int32_t height) {
    (void)xp; (void)x; (void)y;
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    if (width > 0 && height > 0) {
        w->logical_w = (float)width;
        w->logical_h = (float)height;
    }
}

static void xdg_pop_done(void *data, struct xdg_popup *xp) {
    (void)xp;
    iui_wl_win_t *w = (iui_wl_win_t *)data;
    w->close_requested = true;
}
static const struct xdg_popup_listener k_xdg_pop_l = { .configure = xdg_pop_configure, .popup_done = xdg_pop_done };

/* ==================== v1.0 Backend Vtable Callbacks ==================== */

static void wl_wake(void *ud) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    if (be && be->wake_fd >= 0) {
        uint64_t one = 1u;
        (void)write(be->wake_fd, &one, sizeof(one));
    }
}

static iui_wl_win_t *alloc_win_slot(iui_wl_backend_t *be) {
    for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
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

static bool wl_vtable_win_create(void *ud, iui_win_t win, const char *title, float w, float h, float dpi) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *slot = alloc_win_slot(be);
    if (!slot) return false;

    slot->handle    = win;
    slot->is_popup  = false;
    slot->logical_w = w > 1.0f ? w : 640.0f;
    slot->logical_h = h > 1.0f ? h : 480.0f;
    slot->dpi_scale = dpi > 0.25f ? dpi : 1.0f;
    slot->phys_w    = (uint32_t)lroundf(slot->logical_w * slot->dpi_scale);
    slot->phys_h    = (uint32_t)lroundf(slot->logical_h * slot->dpi_scale);
    iui_render_plan_init(&slot->plan, iui_alloc_default());

    if (be->headless) {
        slot->configured = true;
        return iui_vk_surf_init_headless(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h);
    }

    if (!be->comp || !be->xdg_base) return false;
    slot->wl_surf = wl_compositor_create_surface(be->comp);
    slot->xdg_surf = xdg_wm_base_get_xdg_surface(be->xdg_base, slot->wl_surf);
    xdg_surface_add_listener(slot->xdg_surf, &k_xdg_surf_l, slot);
    slot->xdg_top = xdg_surface_get_toplevel(slot->xdg_surf);
    xdg_toplevel_add_listener(slot->xdg_top, &k_xdg_top_l, slot);
    xdg_toplevel_set_title(slot->xdg_top, (title && title[0]) ? title : "Ignite UI");
    xdg_toplevel_set_app_id(slot->xdg_top, "ignite-ui");
    xdg_toplevel_set_min_size(slot->xdg_top, 300, 240);

    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
        wp_viewport_set_destination(slot->viewport, (int32_t)lroundf(slot->logical_w), (int32_t)lroundf(slot->logical_h));
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }

    wl_surface_commit(slot->wl_surf);
    wl_display_roundtrip(be->dpy);
    sync_win_surface_scale(slot);
    slot->needs_resize = false;
    return iui_vk_surf_init_wayland(&be->vk, &slot->vk_surf, be->dpy, slot->wl_surf, slot->phys_w, slot->phys_h);
}

static bool wl_vtable_popup_create(void *ud, iui_win_t win, iui_win_t parent_win,
                                   iui_rect_t anchor, float w, float h) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *parent = find_win_by_handle(be, parent_win);
    iui_wl_win_t *slot = alloc_win_slot(be);
    if (!slot) return false;

    slot->handle        = win;
    slot->parent_handle = parent_win;
    slot->is_popup      = true;
    slot->logical_w     = w > 1.0f ? w : 240.0f;
    slot->logical_h     = h > 1.0f ? h : 160.0f;
    slot->dpi_scale     = parent ? parent->dpi_scale : 1.0f;
    slot->phys_w        = (uint32_t)lroundf(slot->logical_w * slot->dpi_scale);
    slot->phys_h        = (uint32_t)lroundf(slot->logical_h * slot->dpi_scale);
    iui_render_plan_init(&slot->plan, iui_alloc_default());

    if (be->headless) {
        slot->configured = true;
        return iui_vk_surf_init_headless(&be->vk, &slot->vk_surf, slot->phys_w, slot->phys_h);
    }

    if (!be->comp || !be->xdg_base || !parent || !parent->xdg_surf) return false;
    struct xdg_positioner *pos = xdg_wm_base_create_positioner(be->xdg_base);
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
    slot->xdg_surf = xdg_wm_base_get_xdg_surface(be->xdg_base, slot->wl_surf);
    xdg_surface_add_listener(slot->xdg_surf, &k_xdg_surf_l, slot);
    slot->xdg_pop = xdg_surface_get_popup(slot->xdg_surf, parent->xdg_surf, pos);
    xdg_popup_add_listener(slot->xdg_pop, &k_xdg_pop_l, slot);
    xdg_positioner_destroy(pos);

    if (be->seat && be->last_input_serial != 0u) {
        xdg_popup_grab(slot->xdg_pop, be->seat, be->last_input_serial);
    }
    if (be->viewporter) {
        slot->viewport = wp_viewporter_get_viewport(be->viewporter, slot->wl_surf);
        wp_viewport_set_destination(slot->viewport, (int32_t)lroundf(slot->logical_w), (int32_t)lroundf(slot->logical_h));
    }
    if (be->frac_mgr) {
        slot->frac_scale = wp_fractional_scale_manager_v1_get_fractional_scale(be->frac_mgr, slot->wl_surf);
        wp_fractional_scale_v1_add_listener(slot->frac_scale, &k_frac_l, slot);
    }

    wl_surface_commit(slot->wl_surf);
    wl_display_roundtrip(be->dpy);
    sync_win_surface_scale(slot);
    slot->needs_resize = false;
    return iui_vk_surf_init_wayland(&be->vk, &slot->vk_surf, be->dpy, slot->wl_surf, slot->phys_w, slot->phys_h);
}

static void wl_vtable_win_destroy(void *ud, iui_win_t win) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *w = find_win_by_handle(be, win);
    if (!w) return;
    iui_vk_surf_destroy(&be->vk, &w->vk_surf);
    iui_render_plan_free(&w->plan);
    if (w->frac_scale) wp_fractional_scale_v1_destroy(w->frac_scale);
    if (w->viewport)   wp_viewport_destroy(w->viewport);
    if (w->xdg_pop)    xdg_popup_destroy(w->xdg_pop);
    if (w->xdg_top)    xdg_toplevel_destroy(w->xdg_top);
    if (w->xdg_surf)   xdg_surface_destroy(w->xdg_surf);
    if (w->wl_surf)    wl_surface_destroy(w->wl_surf);
    if (iui_win_eq(be->ptr_win, win)) be->ptr_win = IUI_WIN_NULL;
    if (iui_win_eq(be->kbd_win, win)) be->kbd_win = IUI_WIN_NULL;
    memset(w, 0, sizeof(*w));
    if (be->win_count > 0u) be->win_count--;
}

static void wl_vtable_win_set_title(void *ud, iui_win_t win, const char *title) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *w = find_win_by_handle(be, win);
    if (w && w->xdg_top && title) xdg_toplevel_set_title(w->xdg_top, title);
}

static void wl_vtable_win_set_size(void *ud, iui_win_t win, float lw, float lh) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *w = find_win_by_handle(be, win);
    if (!w) return;
    w->logical_w = lw > 1.0f ? lw : 1.0f;
    w->logical_h = lh > 1.0f ? lh : 1.0f;
    uint32_t pw = (uint32_t)lroundf(w->logical_w * w->dpi_scale);
    uint32_t ph = (uint32_t)lroundf(w->logical_h * w->dpi_scale);
    if (pw < 1u) pw = 1u;
    if (ph < 1u) ph = 1u;
    if (pw != w->phys_w || ph != w->phys_h) {
        w->phys_w = pw;
        w->phys_h = ph;
        (void)iui_vk_surf_resize(&be->vk, &w->vk_surf, pw, ph);
    }
}

static iui_vec2_t wl_vtable_measure_text(const char *text, size_t len, float font_px,
                                         bool monospace, bool wrap, float max_w, void *ud) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    return iui_text_atlas_measure_v1(text, len, font_px, monospace, wrap, max_w, &be->atlas);
}

static bool wl_vtable_submit_plan(void *ud, iui_win_t win, const iui_render_plan_t *plan) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    iui_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !plan) return false;
    const iui_tokens_t *tok = iui_ctx_tokens(be->ctx);
    float clear[4] = { tok->surface_base.r, tok->surface_base.g, tok->surface_base.b, 1.0f };
    float t_sec = (float)(wl_now_ms(be) - be->start_ms) * 0.001f;
    return iui_vk_render_plan(&be->vk, &w->vk_surf, plan, w->dpi_scale, tok->is_dark, t_sec, clear, NULL, NULL);
}

static void wl_vtable_present(void *ud, iui_win_t win) { (void)ud; (void)win; }

static bool wl_vtable_clip_get(void *ud, iui_str_buf_t *out) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    if (!be || !out || !be->sel_offer || !be->sel_has_utf8 || !be->dpy) return false;
    int fds[2];
    if (pipe(fds) != 0) return false;
    wl_data_offer_receive(be->sel_offer, "text/plain;charset=utf-8", fds[1]);
    close(fds[1]);
    wl_display_flush(be->dpy);
    iui_str_buf_clear(out);
    char buf[512];
    struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
    while (poll(&pfd, 1, 150) > 0 && (pfd.revents & POLLIN)) {
        ssize_t n = read(fds[0], buf, sizeof(buf));
        if (n <= 0) break;
        iui_str_buf_append(out, buf, (size_t)n);
    }
    close(fds[0]);
    return out->len > 0u;
}

static bool wl_vtable_clip_set(void *ud, const char *utf8, size_t len) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    if (!be || !utf8 || !be->data_mgr || !be->data_dev) return false;
    if (len >= IUI_WL_CLIP_CAP) len = IUI_WL_CLIP_CAP - 1u;
    memcpy(be->copy_buf, utf8, len);
    be->copy_buf[len] = '\0';
    be->copy_len = len;
    if (be->copy_src) wl_data_source_destroy(be->copy_src);
    be->copy_src = wl_data_device_manager_create_data_source(be->data_mgr);
    wl_data_source_add_listener(be->copy_src, &k_dsrc_l, be);
    wl_data_source_offer(be->copy_src, "text/plain;charset=utf-8");
    wl_data_source_offer(be->copy_src, "text/plain");
    wl_data_device_set_selection(be->data_dev, be->copy_src, be->last_input_serial);
    return true;
}

static void wl_vtable_load_system_theme(iui_theme_t *theme, void *ud) {
    iui_wl_backend_t *be = (iui_wl_backend_t *)ud;
    if (be && theme && be->atlas.desktop_base_font_px >= 10.0f) {
        theme->base_font_px = be->atlas.desktop_base_font_px;
    }
}

static void wl_vtable_sync_a11y(void *ud, const iui_a11y_change_t *changes, uint32_t count) {
    (void)ud; (void)changes; (void)count;
}

/* ==================== Lifecycle & Event Loop ==================== */

bool iui_wl_backend_init(iui_wl_backend_t *be, iui_ctx_t *ctx, bool headless, const char *app_name) {
    if (!be || !ctx) return false;
    memset(be, 0, sizeof(*be));
    be->ctx       = ctx;
    be->headless  = headless;
    be->repeat_fd = -1;
    be->timer_fd  = -1;
    be->wake_fd   = -1;
    be->start_ms  = wl_now_ms(be);
    be->last_frame_ms = be->start_ms;

    if (!iui_text_atlas_init(&be->atlas)) return false;

    if (!headless) {
        be->dpy = wl_display_connect(NULL);
        if (!be->dpy) {
            iui_text_atlas_destroy(&be->atlas);
            return false;
        }
        be->reg = wl_display_get_registry(be->dpy);
        wl_registry_add_listener(be->reg, &k_reg_l, be);
        wl_display_roundtrip(be->dpy);
        wl_display_roundtrip(be->dpy);
        if (be->data_mgr && be->seat) {
            be->data_dev = wl_data_device_manager_get_data_device(be->data_mgr, be->seat);
            wl_data_device_add_listener(be->data_dev, &k_ddev_l, be);
        }
        if (be->ti_mgr && be->seat) {
            be->ti = zwp_text_input_manager_v3_get_text_input(be->ti_mgr, be->seat);
        }
        be->repeat_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        be->timer_fd  = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        be->wake_fd   = eventfd(0u, EFD_NONBLOCK | EFD_CLOEXEC);
    }

    if (!iui_vk_init_device(&be->vk, !headless, app_name)) {
        iui_wl_backend_destroy(be);
        return false;
    }
    iui_vk_set_text_atlas(&be->vk, &be->atlas);

    iui_backend_vtable_t vt = {
        .name              = headless ? "vulkan-headless" : "wayland-vulkan",
        .ud                = be,
        .now_ms            = wl_now_ms,
        .wake              = wl_wake,
        .win_create        = wl_vtable_win_create,
        .popup_create      = wl_vtable_popup_create,
        .win_destroy       = wl_vtable_win_destroy,
        .win_set_title     = wl_vtable_win_set_title,
        .win_set_size      = wl_vtable_win_set_size,
        .measure_text      = wl_vtable_measure_text,
        .submit_render_plan = wl_vtable_submit_plan,
        .present           = wl_vtable_present,
        .clipboard_get     = wl_vtable_clip_get,
        .clipboard_set     = wl_vtable_clip_set,
        .load_system_theme = wl_vtable_load_system_theme,
        .sync_a11y_changes = wl_vtable_sync_a11y,
    };
    iui_ctx_set_backend(ctx, &vt);
    return true;
}

void iui_wl_backend_destroy(iui_wl_backend_t *be) {
    if (!be) return;
    for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active) {
            wl_vtable_win_destroy(be, be->wins[i].handle);
        }
    }
    iui_vk_destroy(&be->vk);
    iui_text_atlas_destroy(&be->atlas);
    if (be->repeat_fd >= 0) close(be->repeat_fd);
    if (be->timer_fd  >= 0) close(be->timer_fd);
    if (be->wake_fd   >= 0) close(be->wake_fd);
    if (be->xkb_state)  xkb_state_unref(be->xkb_state);
    if (be->xkb_keymap) xkb_keymap_unref(be->xkb_keymap);
    if (be->xkb_ctx)    xkb_context_unref(be->xkb_ctx);
    if (be->copy_src)   wl_data_source_destroy(be->copy_src);
    if (be->sel_offer)  wl_data_offer_destroy(be->sel_offer);
    if (be->data_dev)   wl_data_device_destroy(be->data_dev);
    if (be->data_mgr)   wl_data_device_manager_destroy(be->data_mgr);
    if (be->ti)         zwp_text_input_v3_destroy(be->ti);
    if (be->ti_mgr)     zwp_text_input_manager_v3_destroy(be->ti_mgr);
    if (be->cursor_dev) wp_cursor_shape_device_v1_destroy(be->cursor_dev);
    if (be->cursor_mgr) wp_cursor_shape_manager_v1_destroy(be->cursor_mgr);
    if (be->frac_mgr)   wp_fractional_scale_manager_v1_destroy(be->frac_mgr);
    if (be->viewporter) wp_viewporter_destroy(be->viewporter);
    if (be->xdg_base)   xdg_wm_base_destroy(be->xdg_base);
    if (be->ptr)        wl_pointer_destroy(be->ptr);
    if (be->kbd)        wl_keyboard_destroy(be->kbd);
    if (be->seat)       wl_seat_destroy(be->seat);
    if (be->comp)       wl_compositor_destroy(be->comp);
    if (be->reg)        wl_registry_destroy(be->reg);
    if (be->dpy)        wl_display_disconnect(be->dpy);
    memset(be, 0, sizeof(*be));
}

bool iui_wl_backend_render_win(iui_wl_backend_t *be, iui_win_t win, bool force_compile,
                               const char *headless_png_out, uint8_t *out_rgba8_or_null) {
    if (!be || !be->ctx) return false;
    iui_wl_win_t *w = find_win_by_handle(be, win);
    if (!w || !w->configured) return false;

    /* Sync logical/DPI changes from ctx->wins into physical surface if needed */
    float lw = 0.0f, lh = 0.0f;
    iui_win_size(be->ctx, win, &lw, &lh);
    float dpi = iui_win_dpi_scale(be->ctx, win);
    uint32_t pw = (uint32_t)lroundf(lw * dpi); if (pw < 1u) pw = 1u;
    uint32_t ph = (uint32_t)lroundf(lh * dpi); if (ph < 1u) ph = 1u;
    if (pw != w->phys_w || ph != w->phys_h || w->needs_resize) {
        w->logical_w = lw; w->logical_h = lh; w->dpi_scale = dpi;
        w->phys_w = pw; w->phys_h = ph;
        w->needs_resize = false;
        if (!iui_vk_surf_resize(&be->vk, &w->vk_surf, pw, ph)) return false;
        force_compile = true;
    }

    be->atlas.measure_dpi_scale = w->dpi_scale;
    iui_frame_begin(be->ctx);
    iui_layout_solve(be->ctx, win);
    bool compiled = iui_render_plan_compile(be->ctx, win, &w->plan, force_compile);
    iui_frame_end(be->ctx);

    if (!compiled && !force_compile) return true;

    const iui_tokens_t *tok = iui_ctx_tokens(be->ctx);
    float clear[4] = { tok->surface_base.r, tok->surface_base.g, tok->surface_base.b, 1.0f };
    float t_sec = (float)(wl_now_ms(be) - be->start_ms) * 0.001f;
    return iui_vk_render_plan(&be->vk, &w->vk_surf, &w->plan, w->dpi_scale, tok->is_dark, t_sec,
                              clear, headless_png_out, out_rgba8_or_null);
}

bool iui_wl_backend_win_phys_size(const iui_wl_backend_t *be, iui_win_t win,
                                  uint32_t *out_w, uint32_t *out_h) {
    if (!be) return false;
    for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
        if (be->wins[i].active && iui_win_eq(be->wins[i].handle, win)) {
            if (out_w) *out_w = be->wins[i].phys_w;
            if (out_h) *out_h = be->wins[i].phys_h;
            return true;
        }
    }
    return false;
}

static void arm_core_timerfd(iui_wl_backend_t *be, uint64_t now_ms) {
    if (!be || be->timer_fd < 0) return;
    uint64_t next = iui_timers_next_wake_ms(be->ctx);
    struct itimerspec its = { 0 };
    if (next != UINT64_MAX) {
        uint64_t diff = next > now_ms ? (next - now_ms) : 1u;
        its.it_value.tv_sec  = (time_t)(diff / 1000u);
        its.it_value.tv_nsec = (long)((diff % 1000u) * 1000000u);
    }
    (void)timerfd_settime(be->timer_fd, 0, &its, NULL);
}

void iui_wl_backend_run(iui_wl_backend_t *be, iui_win_t primary_win) {
    if (!be || !be->ctx || be->headless || !be->dpy) return;
    be->primary_win = primary_win;
    be->running = true;

    int wl_fd = wl_display_get_fd(be->dpy);
    bool first_frame = true;

    while (be->running && iui_win_is_alive(be->ctx, primary_win)) {
        uint64_t now = wl_now_ms(be);
        float dt = (float)(now - be->last_frame_ms) * 0.001f;
        if (dt < 0.0f) dt = 0.0f;
        if (dt > 0.05f) dt = 0.05f;
        be->last_frame_ms = now;

        (void)iui_async_drain(be->ctx);
        (void)iui_timers_tick(be->ctx, now);
        bool anim_active = iui_anim_tick(be->ctx, dt);
        if (be->on_tick) be->on_tick(be->ctx, dt, be->on_tick_ud);

        /* Handle closed secondary windows / dismissed popups */
        for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
            if (!be->wins[i].active || !be->wins[i].close_requested) continue;
            iui_win_t h = be->wins[i].handle;
            if (iui_win_eq(h, primary_win)) {
                be->running = false;
                break;
            }
            iui_win_destroy(be->ctx, h);
        }
        if (!be->running) break;

        /* Render every active dirty window & popup */
        for (uint32_t i = 0u; i < IUI_WL_MAX_WINDOWS; i++) {
            if (!be->wins[i].active) continue;
            (void)iui_wl_backend_render_win(be, be->wins[i].handle, first_frame, NULL, NULL);
        }
        first_frame = false;

        arm_core_timerfd(be, wl_now_ms(be));

        while (wl_display_prepare_read(be->dpy) != 0) {
            wl_display_dispatch_pending(be->dpy);
        }
        wl_display_flush(be->dpy);

        struct pollfd pfds[4] = {
            { .fd = wl_fd,         .events = POLLIN },
            { .fd = be->repeat_fd, .events = POLLIN },
            { .fd = be->timer_fd,  .events = POLLIN },
            { .fd = be->wake_fd,   .events = POLLIN },
        };
        /* Sleep at 0% idle CPU when no animation is running, else pace smoothly (~144Hz / 7ms) */
        int timeout_ms = (anim_active || be->on_tick != NULL) ? 7 : -1;
        int pr = poll(pfds, 4u, timeout_ms);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_display_read_events(be->dpy);
            wl_display_dispatch_pending(be->dpy);
        } else {
            wl_display_cancel_read(be->dpy);
        }
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            uint64_t exp = 0u;
            if (read(be->repeat_fd, &exp, sizeof(exp)) == (ssize_t)sizeof(exp) && be->repeat_active) {
                dispatch_key_to_ctx(be, be->repeat_keycode, true);
            }
        }
        if (pr > 0 && (pfds[2].revents & POLLIN)) {
            uint64_t exp = 0u;
            (void)read(be->timer_fd, &exp, sizeof(exp));
        }
        if (pr > 0 && (pfds[3].revents & POLLIN)) {
            uint64_t exp = 0u;
            (void)read(be->wake_fd, &exp, sizeof(exp));
        }
    }
}
