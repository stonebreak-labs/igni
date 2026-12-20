#define _GNU_SOURCE
#include "iui_wayland.h"

#include "cursor-shape-v1-client-protocol.h"
#include "fractional-scale-v1-client-protocol.h"
#include "text-input-unstable-v3-client-protocol.h"
#include "viewporter-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/timerfd.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

struct wl_buffer *iui_wl_create_transparent_1x1_shm(struct wl_shm *shm, const char *prefix) {
    if (!shm) return NULL;
    char tmpl[96];
    snprintf(tmpl, sizeof(tmpl), "/tmp/%s-XXXXXX", (prefix && prefix[0]) ? prefix : "ignite-ui-bg");
    int fd = mkstemp(tmpl);
    if (fd < 0) return NULL;
    (void)unlink(tmpl);
    uint32_t zero = 0u;
    if (write(fd, &zero, sizeof(zero)) != (ssize_t)sizeof(zero)) {
        close(fd);
        return NULL;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, 4);
    close(fd);
    if (!pool) return NULL;
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    return buf;
}

uint32_t iui_wl_cursor_to_wp(iui_cursor_t shape) {
    switch (shape) {
        case IUI_CURSOR_DEFAULT:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
        case IUI_CURSOR_POINTER:   return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
        case IUI_CURSOR_EW_RESIZE: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE;
        case IUI_CURSOR_NS_RESIZE: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE;
        case IUI_CURSOR_GRAB:      return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRAB;
        case IUI_CURSOR_GRABBING:  return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_GRABBING;
        case IUI_CURSOR_TEXT:      return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
        case IUI_CURSOR_CROSSHAIR: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR;
        case IUI_CURSOR_NONE:
        default:                   return 0u;
    }
}

static void wl_ensure_cursor_dev(iui_wl_host_t *wl) {
    if (!wl->cursor_dev && wl->cursor_mgr && wl->ptr) {
        wl->cursor_dev = wp_cursor_shape_manager_v1_get_pointer(wl->cursor_mgr, wl->ptr);
    }
}

void iui_wl_host_apply_cursor_wp(iui_wl_host_t *wl, uint32_t wp_shape) {
    if (!wl || !wl->ptr_inside || !wl->cursor_dev ||
        wp_shape == 0u || wp_shape == wl->cur_cursor_wp_shape) {
        return;
    }
    wp_cursor_shape_device_v1_set_shape(wl->cursor_dev, wl->ptr_enter_serial, wp_shape);
    wl->cur_cursor_wp_shape = wp_shape;
}

void iui_wl_host_apply_cursor(iui_wl_host_t *wl, iui_cursor_t shape) {
    iui_wl_host_apply_cursor_wp(wl, iui_wl_cursor_to_wp(shape));
}

struct wl_buffer *iui_wl_host_get_transparent_1x1(iui_wl_host_t *wl) {
    if (!wl || !wl->shm) return NULL;
    if (!wl->transparent_1x1) {
        wl->transparent_1x1 = iui_wl_create_transparent_1x1_shm(wl->shm, "ignite-ui-bg");
    }
    return wl->transparent_1x1;
}

struct wl_output *iui_wl_host_find_output(const iui_wl_host_t *wl, const char *name,
                                          int32_t *out_max_h) {
    if (out_max_h) *out_max_h = 900;
    if (!wl) return NULL;
    if (!name || !name[0]) {
        if (out_max_h) {
            for (int i = 0; i < IUI_WL_MAX_OUTPUTS; i++) {
                if (wl->outputs[i].active && wl->outputs[i].mode_h > 0) {
                    int sc = wl->outputs[i].scale > 0 ? wl->outputs[i].scale : 1;
                    *out_max_h = wl->outputs[i].mode_h / sc;
                    break;
                }
            }
        }
        return NULL;
    }
    for (int i = 0; i < IUI_WL_MAX_OUTPUTS; i++) {
        if (!wl->outputs[i].active) continue;
        if (strcmp(wl->outputs[i].name, name) == 0) {
            if (out_max_h && wl->outputs[i].mode_h > 0) {
                int sc = wl->outputs[i].scale > 0 ? wl->outputs[i].scale : 1;
                *out_max_h = wl->outputs[i].mode_h / sc;
            }
            return wl->outputs[i].wl_out;
        }
    }
    return NULL;
}

/* ==================== Key Repeat Timer ==================== */

static void repeat_disarm(iui_wl_host_t *wl) {
    if (!wl) return;
    wl->repeat_active = false;
    wl->repeat_keycode = 0u;
    if (wl->repeat_fd >= 0) {
        struct itimerspec off = { 0 };
        (void)timerfd_settime(wl->repeat_fd, 0, &off, NULL);
    }
}

static void repeat_arm(iui_wl_host_t *wl, uint32_t keycode) {
    if (!wl || wl->repeat_fd < 0 || wl->repeat_rate <= 0) return;
    if (keycode == KEY_ESC) return;
    if (wl->xkb_keymap && !xkb_keymap_key_repeats(wl->xkb_keymap, keycode + 8u)) {
        return;
    }
    int32_t delay_ms = wl->repeat_delay > 0 ? wl->repeat_delay : 400;
    long interval_ns = 1000000000L / (long)wl->repeat_rate;
    if (interval_ns < 5000000L) interval_ns = 5000000L;
    struct itimerspec its = {
        .it_value    = { .tv_sec = delay_ms / 1000, .tv_nsec = (delay_ms % 1000) * 1000000L },
        .it_interval = { .tv_sec = interval_ns / 1000000000L, .tv_nsec = interval_ns % 1000000000L },
    };
    if (timerfd_settime(wl->repeat_fd, 0, &its, NULL) == 0) {
        wl->repeat_keycode = keycode;
        wl->repeat_active = true;
    }
}

iui_key_t iui_wl_evdev_to_key(uint32_t evdev) {
    switch (evdev) {
        case KEY_ESC:        return IUI_KEY_ESC;
        case KEY_TAB:        return IUI_KEY_TAB;
        case KEY_ENTER:
        case KEY_KPENTER:    return IUI_KEY_ENTER;
        case KEY_SPACE:      return IUI_KEY_SPACE;
        case KEY_BACKSPACE:  return IUI_KEY_BACKSPACE;
        case KEY_DELETE:     return IUI_KEY_DELETE;
        case KEY_INSERT:     return IUI_KEY_INSERT;
        case KEY_LEFT:       return IUI_KEY_LEFT;
        case KEY_RIGHT:      return IUI_KEY_RIGHT;
        case KEY_UP:         return IUI_KEY_UP;
        case KEY_DOWN:       return IUI_KEY_DOWN;
        case KEY_HOME:       return IUI_KEY_HOME;
        case KEY_END:        return IUI_KEY_END;
        case KEY_PAGEUP:     return IUI_KEY_PAGE_UP;
        case KEY_PAGEDOWN:   return IUI_KEY_PAGE_DOWN;
        case KEY_0:          return IUI_KEY_0;
        case KEY_1:          return IUI_KEY_1;
        case KEY_2:          return IUI_KEY_2;
        case KEY_3:          return IUI_KEY_3;
        case KEY_4:          return IUI_KEY_4;
        case KEY_5:          return IUI_KEY_5;
        case KEY_6:          return IUI_KEY_6;
        case KEY_7:          return IUI_KEY_7;
        case KEY_8:          return IUI_KEY_8;
        case KEY_9:          return IUI_KEY_9;
        case KEY_A:          return IUI_KEY_A;
        case KEY_B:          return IUI_KEY_B;
        case KEY_C:          return IUI_KEY_C;
        case KEY_D:          return IUI_KEY_D;
        case KEY_E:          return IUI_KEY_E;
        case KEY_F:          return IUI_KEY_F;
        case KEY_G:          return IUI_KEY_G;
        case KEY_H:          return IUI_KEY_H;
        case KEY_I:          return IUI_KEY_I;
        case KEY_J:          return IUI_KEY_J;
        case KEY_K:          return IUI_KEY_K;
        case KEY_L:          return IUI_KEY_L;
        case KEY_M:          return IUI_KEY_M;
        case KEY_N:          return IUI_KEY_N;
        case KEY_O:          return IUI_KEY_O;
        case KEY_P:          return IUI_KEY_P;
        case KEY_Q:          return IUI_KEY_Q;
        case KEY_R:          return IUI_KEY_R;
        case KEY_S:          return IUI_KEY_S;
        case KEY_T:          return IUI_KEY_T;
        case KEY_U:          return IUI_KEY_U;
        case KEY_V:          return IUI_KEY_V;
        case KEY_W:          return IUI_KEY_W;
        case KEY_X:          return IUI_KEY_X;
        case KEY_Y:          return IUI_KEY_Y;
        case KEY_Z:          return IUI_KEY_Z;
        case KEY_MINUS:      return IUI_KEY_MINUS;
        case KEY_EQUAL:      return IUI_KEY_EQUAL;
        case KEY_LEFTBRACE:  return IUI_KEY_LEFT_BRACKET;
        case KEY_RIGHTBRACE: return IUI_KEY_RIGHT_BRACKET;
        case KEY_BACKSLASH:  return IUI_KEY_BACKSLASH;
        case KEY_SEMICOLON:  return IUI_KEY_SEMICOLON;
        case KEY_APOSTROPHE: return IUI_KEY_APOSTROPHE;
        case KEY_GRAVE:      return IUI_KEY_GRAVE;
        case KEY_COMMA:      return IUI_KEY_COMMA;
        case KEY_DOT:        return IUI_KEY_PERIOD;
        case KEY_SLASH:      return IUI_KEY_SLASH;
        case KEY_F1:         return IUI_KEY_F1;
        case KEY_F2:         return IUI_KEY_F2;
        case KEY_F3:         return IUI_KEY_F3;
        case KEY_F4:         return IUI_KEY_F4;
        case KEY_F5:         return IUI_KEY_F5;
        case KEY_F6:         return IUI_KEY_F6;
        case KEY_F7:         return IUI_KEY_F7;
        case KEY_F8:         return IUI_KEY_F8;
        case KEY_F9:         return IUI_KEY_F9;
        case KEY_F10:        return IUI_KEY_F10;
        case KEY_F11:        return IUI_KEY_F11;
        case KEY_F12:        return IUI_KEY_F12;
        default:             return IUI_KEY_UNKNOWN;
    }
}

static void dispatch_key_event(iui_wl_host_t *wl, uint32_t keycode, bool pressed, bool is_repeat) {
    if (!wl) return;
    iui_key_t pkey = iui_wl_evdev_to_key(keycode);
    if (wl->cbs.on_key_event) {
        iui_key_event_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.key = pkey;
        ev.raw_code = keycode;
        ev.mods = wl->mods;
        ev.pressed = pressed;
        ev.is_repeat = is_repeat;
        if (wl->xkb_state) {
            xkb_keycode_t xk = keycode + 8u;
            if (pressed && (wl->mods & (IUI_MOD_CTRL | IUI_MOD_ALT | IUI_MOD_SUPER)) == 0u) {
                int n = xkb_state_key_get_utf8(wl->xkb_state, xk, ev.text, sizeof(ev.text));
                if (n > 0) {
                    unsigned char c0 = (unsigned char)ev.text[0];
                    if (c0 >= 0x20u && c0 != 0x7Fu) {
                        ev.text_len = n;
                    } else {
                        ev.text[0] = '\0';
                        ev.text_len = 0;
                    }
                }
            }
        }
        wl->cbs.on_key_event(wl->cb_ud, &ev);
    }
    if (wl->cbs.on_key && !is_repeat) {
        wl->cbs.on_key(wl->cb_ud, pkey, pressed);
    }
}

int iui_wl_host_repeat_fd(const iui_wl_host_t *wl) {
    return wl ? wl->repeat_fd : -1;
}

void iui_wl_host_handle_repeat(iui_wl_host_t *wl) {
    if (!wl || wl->repeat_fd < 0) return;
    uint64_t exp = 0;
    ssize_t n = read(wl->repeat_fd, &exp, sizeof(exp));
    if (n != (ssize_t)sizeof(exp) || !wl->repeat_active) return;
    /* Cap burst to 1 event per poll wake to avoid runaway repeats on hiccups */
    dispatch_key_event(wl, wl->repeat_keycode, true, true);
}

void iui_wl_host_cancel_repeat(iui_wl_host_t *wl) {
    repeat_disarm(wl);
}

/* ==================== Clipboard (wl_data_device) ==================== */

static void data_offer_offer(void *data, struct wl_data_offer *offer, const char *mime) {
    (void)offer;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (!mime) return;
    if (strcmp(mime, "text/plain;charset=utf-8") == 0 ||
        strcmp(mime, "text/plain") == 0 ||
        strcmp(mime, "UTF8_STRING") == 0) {
        wl->sel_has_utf8 = true;
    }
}
static void data_offer_src_act(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static void data_offer_act(void *d, struct wl_data_offer *o, uint32_t a) { (void)d; (void)o; (void)a; }
static const struct wl_data_offer_listener k_offer_l = {
    .offer = data_offer_offer, .source_actions = data_offer_src_act, .action = data_offer_act,
};

static void data_dev_offer(void *data, struct wl_data_device *dev, struct wl_data_offer *offer) {
    (void)dev;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (!offer) return;
    wl_data_offer_add_listener(offer, &k_offer_l, wl);
}
static void data_dev_enter(void *d, struct wl_data_device *dev, uint32_t s, struct wl_surface *sf,
                           wl_fixed_t x, wl_fixed_t y, struct wl_data_offer *o) {
    (void)d; (void)dev; (void)s; (void)sf; (void)x; (void)y; (void)o;
}
static void data_dev_leave(void *d, struct wl_data_device *dev) { (void)d; (void)dev; }
static void data_dev_motion(void *d, struct wl_data_device *dev, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)dev; (void)t; (void)x; (void)y;
}
static void data_dev_drop(void *d, struct wl_data_device *dev) { (void)d; (void)dev; }
static void data_dev_selection(void *data, struct wl_data_device *dev, struct wl_data_offer *offer) {
    (void)dev;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->sel_offer && wl->sel_offer != offer) {
        wl_data_offer_destroy(wl->sel_offer);
    }
    wl->sel_offer = offer;
    if (!offer) {
        wl->sel_has_utf8 = false;
    }
}
static const struct wl_data_device_listener k_data_dev_l = {
    .data_offer = data_dev_offer, .enter = data_dev_enter, .leave = data_dev_leave,
    .motion = data_dev_motion, .drop = data_dev_drop, .selection = data_dev_selection,
};

static void data_src_target(void *d, struct wl_data_source *s, const char *m) { (void)d; (void)s; (void)m; }
static void data_src_send(void *data, struct wl_data_source *src, const char *mime, int32_t fd) {
    (void)src; (void)mime;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->copy_len > 0) {
        size_t off = 0;
        while (off < wl->copy_len) {
            ssize_t w = write(fd, wl->copy_buf + off, wl->copy_len - off);
            if (w <= 0) break;
            off += (size_t)w;
        }
    }
    close(fd);
}
static void data_src_cancelled(void *data, struct wl_data_source *src) {
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->copy_src == src) {
        wl->copy_src = NULL;
    }
    wl_data_source_destroy(src);
}
static void data_src_dnd_drop(void *d, struct wl_data_source *s) { (void)d; (void)s; }
static void data_src_dnd_fin(void *d, struct wl_data_source *s) { (void)d; (void)s; }
static void data_src_act(void *d, struct wl_data_source *s, uint32_t a) { (void)d; (void)s; (void)a; }
static const struct wl_data_source_listener k_data_src_l = {
    .target = data_src_target, .send = data_src_send, .cancelled = data_src_cancelled,
    .dnd_drop_performed = data_src_dnd_drop, .dnd_finished = data_src_dnd_fin,
    .action = data_src_act,
};

static void wl_ensure_data_dev(iui_wl_host_t *wl) {
    if (!wl->data_dev && wl->data_mgr && wl->seat) {
        wl->data_dev = wl_data_device_manager_get_data_device(wl->data_mgr, wl->seat);
        if (wl->data_dev) {
            wl_data_device_add_listener(wl->data_dev, &k_data_dev_l, wl);
        }
    }
}

void iui_wl_host_clipboard_set(iui_wl_host_t *wl, const char *utf8) {
    if (!wl || !utf8) return;
    size_t n = strlen(utf8);
    if (n >= IUI_WL_CLIP_CAP) n = IUI_WL_CLIP_CAP - 1u;
    memcpy(wl->copy_buf, utf8, n);
    wl->copy_buf[n] = '\0';
    wl->copy_len = n;

    wl_ensure_data_dev(wl);
    if (!wl->data_mgr || !wl->data_dev) return;
    if (wl->copy_src) {
        wl_data_source_destroy(wl->copy_src);
        wl->copy_src = NULL;
    }
    wl->copy_src = wl_data_device_manager_create_data_source(wl->data_mgr);
    if (!wl->copy_src) return;
    wl_data_source_add_listener(wl->copy_src, &k_data_src_l, wl);
    wl_data_source_offer(wl->copy_src, "text/plain;charset=utf-8");
    wl_data_source_offer(wl->copy_src, "text/plain");
    wl_data_source_offer(wl->copy_src, "UTF8_STRING");
    wl_data_device_set_selection(wl->data_dev, wl->copy_src, wl->last_input_serial);
    wl_display_flush(wl->dpy);
}

int iui_wl_host_clipboard_get(iui_wl_host_t *wl, char *out, size_t cap) {
    if (!wl || !out || cap == 0) return -1;
    out[0] = '\0';
    /* Fast self-paste when we own the active selection */
    if (wl->copy_src && wl->copy_len > 0) {
        size_t n = wl->copy_len < (cap - 1u) ? wl->copy_len : (cap - 1u);
        memcpy(out, wl->copy_buf, n);
        out[n] = '\0';
        return (int)n;
    }
    if (!wl->sel_offer || !wl->sel_has_utf8 || !wl->dpy) return -1;

    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return -1;
    (void)fcntl(fds[0], F_SETFL, O_NONBLOCK);
    wl_data_offer_receive(wl->sel_offer, "text/plain;charset=utf-8", fds[1]);
    wl_display_flush(wl->dpy);
    close(fds[1]);

    size_t total = 0;
    struct pollfd pfd = { .fd = fds[0], .events = POLLIN };
    for (int iter = 0; iter < 8 && total < cap - 1u; iter++) {
        int pr = poll(&pfd, 1, 25);
        if (pr <= 0) break;
        ssize_t r = read(fds[0], out + total, cap - 1u - total);
        if (r > 0) {
            total += (size_t)r;
        } else if (r == 0) {
            break;
        } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
            break;
        }
    }
    close(fds[0]);
    out[total] = '\0';
    return (int)total;
}

static void clip_set_cb(void *ud, const char *utf8) {
    iui_wl_host_clipboard_set((iui_wl_host_t *)ud, utf8);
}
static int clip_get_cb(void *ud, char *out, size_t cap) {
    return iui_wl_host_clipboard_get((iui_wl_host_t *)ud, out, cap);
}

iui_clipboard_ops_t iui_wl_host_clipboard_ops(iui_wl_host_t *wl) {
    return (iui_clipboard_ops_t){
        .ud       = wl,
        .set_text = clip_set_cb,
        .get_text = clip_get_cb,
    };
}

/* ==================== IME (zwp_text_input_v3) ==================== */

static void ti_enter(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surf) {
    (void)ti; (void)surf;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ti_entered = true;
}
static void ti_leave(void *data, struct zwp_text_input_v3 *ti, struct wl_surface *surf) {
    (void)ti; (void)surf;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ti_entered = false;
    wl->ti_active = false;
}
static void ti_preedit(void *data, struct zwp_text_input_v3 *ti, const char *text,
                       int32_t cursor_begin, int32_t cursor_end) {
    (void)ti; (void)cursor_end;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ti_has_preedit = true;
    if (text && text[0]) {
        snprintf(wl->ti_pending_preedit, sizeof(wl->ti_pending_preedit), "%s", text);
        wl->ti_pending_preedit_cursor = cursor_begin > 0 ? (int)cursor_begin : 0;
    } else {
        wl->ti_pending_preedit[0] = '\0';
        wl->ti_pending_preedit_cursor = 0;
    }
}
static void ti_commit(void *data, struct zwp_text_input_v3 *ti, const char *text) {
    (void)ti;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ti_has_commit = true;
    if (text && text[0]) {
        snprintf(wl->ti_pending_commit, sizeof(wl->ti_pending_commit), "%s", text);
    } else {
        wl->ti_pending_commit[0] = '\0';
    }
}
static void ti_delete_surrounding(void *d, struct zwp_text_input_v3 *ti, uint32_t b, uint32_t a) {
    (void)d; (void)ti; (void)b; (void)a;
}
static void ti_done(void *data, struct zwp_text_input_v3 *ti, uint32_t serial) {
    (void)ti; (void)serial;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->ti_has_preedit) {
        wl->ti_has_preedit = false;
        if (wl->cbs.on_ime_preedit) {
            wl->cbs.on_ime_preedit(wl->cb_ud, wl->ti_pending_preedit, wl->ti_pending_preedit_cursor);
        }
    }
    if (wl->ti_has_commit) {
        wl->ti_has_commit = false;
        if (wl->cbs.on_ime_commit && wl->ti_pending_commit[0]) {
            wl->cbs.on_ime_commit(wl->cb_ud, wl->ti_pending_commit);
        }
        wl->ti_pending_commit[0] = '\0';
    }
}
static const struct zwp_text_input_v3_listener k_ti_l = {
    .enter = ti_enter,
    .leave = ti_leave,
    .preedit_string = ti_preedit,
    .commit_string = ti_commit,
    .delete_surrounding_text = ti_delete_surrounding,
    .done = ti_done,
};

static void wl_ensure_text_input(iui_wl_host_t *wl) {
    if (!wl->ti && wl->ti_mgr && wl->seat) {
        wl->ti = zwp_text_input_manager_v3_get_text_input(wl->ti_mgr, wl->seat);
        if (wl->ti) {
            zwp_text_input_v3_add_listener(wl->ti, &k_ti_l, wl);
        }
    }
}

void iui_wl_host_ime_set_active(iui_wl_host_t *wl, bool active,
                                int32_t x, int32_t y, int32_t w, int32_t h) {
    if (!wl) return;
    wl_ensure_text_input(wl);
    if (!wl->ti || !wl->ti_entered) return;
    if (active) {
        bool changed = !wl->ti_active ||
                       wl->ti_rect_x != x || wl->ti_rect_y != y ||
                       wl->ti_rect_w != w || wl->ti_rect_h != h;
        if (!changed) return;
        if (!wl->ti_active) {
            zwp_text_input_v3_enable(wl->ti);
            wl->ti_active = true;
        }
        zwp_text_input_v3_set_content_type(wl->ti,
            ZWP_TEXT_INPUT_V3_CONTENT_HINT_NONE,
            ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_NORMAL);
        if (w > 0 && h > 0) {
            zwp_text_input_v3_set_cursor_rectangle(wl->ti, x, y, w, h);
        }
        wl->ti_rect_x = x;
        wl->ti_rect_y = y;
        wl->ti_rect_w = w;
        wl->ti_rect_h = h;
        zwp_text_input_v3_commit(wl->ti);
    } else if (wl->ti_active) {
        zwp_text_input_v3_disable(wl->ti);
        zwp_text_input_v3_commit(wl->ti);
        wl->ti_active = false;
        wl->ti_rect_w = wl->ti_rect_h = 0;
    }
}

/* ==================== Core Wayland Listeners ==================== */

static void xdg_wm_ping(void *data, struct xdg_wm_base *base, uint32_t serial) {
    (void)data;
    xdg_wm_base_pong(base, serial);
}
static const struct xdg_wm_base_listener k_xdg_wm_l = { .ping = xdg_wm_ping };

static void ptr_enter(void *data, struct wl_pointer *p, uint32_t ser,
                      struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y) {
    (void)p;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ptr_inside = true;
    wl->ptr_enter_serial = ser;
    wl->cur_cursor_wp_shape = 0u;
    wl_ensure_cursor_dev(wl);
    iui_wl_host_apply_cursor_wp(wl, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
    if (wl->cbs.on_ptr_enter) {
        wl->cbs.on_ptr_enter(wl->cb_ud, sf, (float)wl_fixed_to_double(x),
                             (float)wl_fixed_to_double(y));
    }
}

static void ptr_leave(void *data, struct wl_pointer *p, uint32_t ser, struct wl_surface *sf) {
    (void)p; (void)ser;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->ptr_inside = false;
    wl->cur_cursor_wp_shape = 0u;
    if (wl->cbs.on_ptr_leave) {
        wl->cbs.on_ptr_leave(wl->cb_ud, sf);
    }
}

static void ptr_motion(void *data, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)p; (void)t;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->cbs.on_ptr_motion) {
        wl->cbs.on_ptr_motion(wl->cb_ud, (float)wl_fixed_to_double(x),
                              (float)wl_fixed_to_double(y));
    }
}

static void ptr_button(void *data, struct wl_pointer *p, uint32_t ser, uint32_t t,
                       uint32_t btn, uint32_t state) {
    (void)p; (void)t;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->last_input_serial = ser;
    if (wl->cbs.on_ptr_button) {
        wl->cbs.on_ptr_button(wl->cb_ud, btn, state == WL_POINTER_BUTTON_STATE_PRESSED);
    }
}

static void ptr_axis(void *data, struct wl_pointer *p, uint32_t t, uint32_t axis, wl_fixed_t val) {
    (void)p; (void)t;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->cbs.on_ptr_axis) {
        wl->cbs.on_ptr_axis(wl->cb_ud, axis, (float)wl_fixed_to_double(val));
    }
}

static void ptr_frame(void *d, struct wl_pointer *p) { (void)d; (void)p; }
static void ptr_axis_src(void *d, struct wl_pointer *p, uint32_t s) { (void)d; (void)p; (void)s; }
static void ptr_axis_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) { (void)d; (void)p; (void)t; (void)a; }
static void ptr_axis_disc(void *d, struct wl_pointer *p, uint32_t a, int32_t v) { (void)d; (void)p; (void)a; (void)v; }

static const struct wl_pointer_listener k_ptr_l = {
    .enter = ptr_enter, .leave = ptr_leave, .motion = ptr_motion, .button = ptr_button,
    .axis = ptr_axis, .frame = ptr_frame, .axis_source = ptr_axis_src,
    .axis_stop = ptr_axis_stop, .axis_discrete = ptr_axis_disc,
};

static void kbd_keymap(void *data, struct wl_keyboard *k, uint32_t fmt, int32_t fd, uint32_t size) {
    (void)k;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (fmt != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || size == 0u) {
        close(fd);
        return;
    }
    char *map = (char *)mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) return;

    if (!wl->xkb_ctx) {
        wl->xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    }
    if (wl->xkb_ctx) {
        struct xkb_keymap *km = xkb_keymap_new_from_string(
            wl->xkb_ctx, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
        if (km) {
            if (wl->xkb_state) xkb_state_unref(wl->xkb_state);
            if (wl->xkb_keymap) xkb_keymap_unref(wl->xkb_keymap);
            wl->xkb_keymap = km;
            wl->xkb_state = xkb_state_new(km);
        }
    }
    munmap(map, size);
}

static void kbd_enter(void *data, struct wl_keyboard *k, uint32_t ser,
                      struct wl_surface *sf, struct wl_array *keys) {
    (void)k; (void)sf; (void)keys;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->last_input_serial = ser;
}

static void kbd_leave(void *data, struct wl_keyboard *k, uint32_t ser, struct wl_surface *sf) {
    (void)k; (void)ser; (void)sf;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    repeat_disarm(wl);
}

static void kbd_key(void *data, struct wl_keyboard *k, uint32_t ser, uint32_t t,
                    uint32_t key, uint32_t state) {
    (void)k; (void)t;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->last_input_serial = ser;
    bool pressed = (state == WL_KEYBOARD_KEY_STATE_PRESSED);
    if (pressed) {
        repeat_arm(wl, key);
    } else if (wl->repeat_active && wl->repeat_keycode == key) {
        repeat_disarm(wl);
    }
    dispatch_key_event(wl, key, pressed, false);
}

static void kbd_mods(void *data, struct wl_keyboard *k, uint32_t ser,
                     uint32_t dep, uint32_t lat, uint32_t lck, uint32_t grp) {
    (void)k; (void)ser;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (wl->xkb_state) {
        xkb_state_update_mask(wl->xkb_state, dep, lat, lck, 0, 0, grp);
        uint32_t m = 0u;
        if (xkb_state_mod_name_is_active(wl->xkb_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0)
            m |= IUI_MOD_SHIFT;
        if (xkb_state_mod_name_is_active(wl->xkb_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0)
            m |= IUI_MOD_CTRL;
        if (xkb_state_mod_name_is_active(wl->xkb_state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0)
            m |= IUI_MOD_ALT;
        if (xkb_state_mod_name_is_active(wl->xkb_state, XKB_MOD_NAME_LOGO, XKB_STATE_MODS_EFFECTIVE) > 0)
            m |= IUI_MOD_SUPER;
        wl->mods = m;
    }
}

static void kbd_rep(void *data, struct wl_keyboard *k, int32_t rate, int32_t delay) {
    (void)k;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    wl->repeat_rate = rate;
    wl->repeat_delay = delay;
}

static const struct wl_keyboard_listener k_kbd_l = {
    .keymap = kbd_keymap, .enter = kbd_enter, .leave = kbd_leave,
    .key = kbd_key, .modifiers = kbd_mods, .repeat_info = kbd_rep,
};

static void seat_caps(void *data, struct wl_seat *seat, uint32_t caps) {
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !wl->ptr) {
        wl->ptr = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(wl->ptr, &k_ptr_l, wl);
        wl_ensure_cursor_dev(wl);
    }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !wl->kbd) {
        wl->kbd = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(wl->kbd, &k_kbd_l, wl);
    }
    wl_ensure_data_dev(wl);
    wl_ensure_text_input(wl);
}
static void seat_name(void *d, struct wl_seat *s, const char *n) { (void)d; (void)s; (void)n; }
static const struct wl_seat_listener k_seat_l = { .capabilities = seat_caps, .name = seat_name };

static void out_geom(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
                     int32_t sub, const char *mk, const char *md, int32_t tr) {
    (void)d; (void)o; (void)x; (void)y; (void)pw; (void)ph; (void)sub; (void)mk; (void)md; (void)tr;
}
static void out_mode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t r) {
    (void)o; (void)r;
    iui_wl_out_cb_t *cb = (iui_wl_out_cb_t *)data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        cb->host->outputs[cb->idx].mode_w = w;
        cb->host->outputs[cb->idx].mode_h = h;
    }
}
static void out_done(void *data, struct wl_output *o) {
    (void)o;
    iui_wl_out_cb_t *cb = (iui_wl_out_cb_t *)data;
    if (cb->host->cbs.on_output_change) {
        cb->host->cbs.on_output_change(cb->host->cb_ud);
    }
}
static void out_scale(void *data, struct wl_output *o, int32_t factor) {
    (void)o;
    iui_wl_out_cb_t *cb = (iui_wl_out_cb_t *)data;
    cb->host->outputs[cb->idx].scale = factor > 0 ? factor : 1;
}
static void out_name(void *data, struct wl_output *o, const char *name) {
    (void)o;
    iui_wl_out_cb_t *cb = (iui_wl_out_cb_t *)data;
    if (name) {
        snprintf(cb->host->outputs[cb->idx].name,
                 sizeof(cb->host->outputs[cb->idx].name), "%s", name);
    }
}
static void out_desc(void *d, struct wl_output *o, const char *desc) { (void)d; (void)o; (void)desc; }
static const struct wl_output_listener k_out_l = {
    .geometry = out_geom, .mode = out_mode, .done = out_done,
    .scale = out_scale, .name = out_name, .description = out_desc,
};

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
                       const char *iface, uint32_t ver) {
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    if (strcmp(iface, wl_compositor_interface.name) == 0) {
        wl->comp = wl_registry_bind(reg, name, &wl_compositor_interface, ver < 6 ? ver : 6);
    } else if (strcmp(iface, wl_shm_interface.name) == 0) {
        wl->shm = wl_registry_bind(reg, name, &wl_shm_interface, 1);
    } else if (strcmp(iface, wl_seat_interface.name) == 0) {
        wl->seat = wl_registry_bind(reg, name, &wl_seat_interface, ver < 7 ? ver : 7);
        wl_seat_add_listener(wl->seat, &k_seat_l, wl);
        wl_ensure_data_dev(wl);
        wl_ensure_text_input(wl);
    } else if (strcmp(iface, wl_data_device_manager_interface.name) == 0) {
        wl->data_mgr = wl_registry_bind(reg, name, &wl_data_device_manager_interface, ver < 3 ? ver : 3);
        wl_ensure_data_dev(wl);
    } else if (strcmp(iface, zwp_text_input_manager_v3_interface.name) == 0) {
        wl->ti_mgr = wl_registry_bind(reg, name, &zwp_text_input_manager_v3_interface, 1);
        wl_ensure_text_input(wl);
    } else if (strcmp(iface, xdg_wm_base_interface.name) == 0) {
        wl->xdg_base = wl_registry_bind(reg, name, &xdg_wm_base_interface, ver < 2 ? ver : 2);
        xdg_wm_base_add_listener(wl->xdg_base, &k_xdg_wm_l, wl);
    } else if (strcmp(iface, zwlr_layer_shell_v1_interface.name) == 0) {
        wl->layer_shell = wl_registry_bind(reg, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
    } else if (strcmp(iface, wp_viewporter_interface.name) == 0) {
        wl->viewporter = wl_registry_bind(reg, name, &wp_viewporter_interface, 1);
    } else if (strcmp(iface, wp_fractional_scale_manager_v1_interface.name) == 0) {
        wl->frac_mgr = wl_registry_bind(reg, name, &wp_fractional_scale_manager_v1_interface, 1);
    } else if (strcmp(iface, wp_cursor_shape_manager_v1_interface.name) == 0) {
        wl->cursor_mgr = wl_registry_bind(reg, name, &wp_cursor_shape_manager_v1_interface, 1);
        wl_ensure_cursor_dev(wl);
    } else if (strcmp(iface, wl_output_interface.name) == 0) {
        int idx = -1;
        for (int i = 0; i < IUI_WL_MAX_OUTPUTS; i++) {
            if (!wl->outputs[i].active) { idx = i; break; }
        }
        if (idx >= 0) {
            memset(&wl->outputs[idx], 0, sizeof(wl->outputs[idx]));
            wl->outputs[idx].active = true;
            wl->outputs[idx].global_name = name;
            wl->outputs[idx].scale = 1;
            wl->outputs[idx].wl_out = wl_registry_bind(reg, name, &wl_output_interface, ver < 4 ? ver : 4);
            wl->out_cbs[idx].host = wl;
            wl->out_cbs[idx].idx = idx;
            wl_output_add_listener(wl->outputs[idx].wl_out, &k_out_l, &wl->out_cbs[idx]);
            wl->output_count++;
        }
    } else if (wl->cbs.on_registry_global) {
        wl->cbs.on_registry_global(wl->cb_ud, reg, name, iface, ver);
    }
}

static void reg_remove(void *data, struct wl_registry *reg, uint32_t name) {
    (void)reg;
    iui_wl_host_t *wl = (iui_wl_host_t *)data;
    for (int i = 0; i < IUI_WL_MAX_OUTPUTS; i++) {
        if (wl->outputs[i].active && wl->outputs[i].global_name == name) {
            if (wl->outputs[i].wl_out) wl_output_destroy(wl->outputs[i].wl_out);
            memset(&wl->outputs[i], 0, sizeof(wl->outputs[i]));
            if (wl->output_count > 0) wl->output_count--;
            if (wl->cbs.on_output_change) {
                wl->cbs.on_output_change(wl->cb_ud);
            }
            break;
        }
    }
}

static const struct wl_registry_listener k_reg_l = {
    .global = reg_global, .global_remove = reg_remove,
};

bool iui_wl_host_connect(iui_wl_host_t *wl, const iui_wl_callbacks_t *cbs, void *cb_ud) {
    if (!wl) return false;
    memset(wl, 0, sizeof(*wl));
    wl->repeat_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    wl->repeat_rate = 25;
    wl->repeat_delay = 400;
    if (cbs) wl->cbs = *cbs;
    wl->cb_ud = cb_ud;

    wl->dpy = wl_display_connect(NULL);
    if (!wl->dpy) {
        if (wl->repeat_fd >= 0) { close(wl->repeat_fd); wl->repeat_fd = -1; }
        return false;
    }

    wl->reg = wl_display_get_registry(wl->dpy);
    if (!wl->reg) {
        wl_display_disconnect(wl->dpy);
        wl->dpy = NULL;
        if (wl->repeat_fd >= 0) { close(wl->repeat_fd); wl->repeat_fd = -1; }
        return false;
    }
    wl_registry_add_listener(wl->reg, &k_reg_l, wl);
    wl_display_roundtrip(wl->dpy);
    wl_display_roundtrip(wl->dpy);
    return (wl->comp != NULL);
}

void iui_wl_host_destroy(iui_wl_host_t *wl) {
    if (!wl) return;
    repeat_disarm(wl);
    if (wl->repeat_fd >= 0) { close(wl->repeat_fd); wl->repeat_fd = -1; }
    if (wl->xkb_state)   { xkb_state_unref(wl->xkb_state); wl->xkb_state = NULL; }
    if (wl->xkb_keymap)  { xkb_keymap_unref(wl->xkb_keymap); wl->xkb_keymap = NULL; }
    if (wl->xkb_ctx)     { xkb_context_unref(wl->xkb_ctx); wl->xkb_ctx = NULL; }
    if (wl->ti)          { zwp_text_input_v3_destroy(wl->ti); wl->ti = NULL; }
    if (wl->ti_mgr)      { zwp_text_input_manager_v3_destroy(wl->ti_mgr); wl->ti_mgr = NULL; }
    if (wl->copy_src)    { wl_data_source_destroy(wl->copy_src); wl->copy_src = NULL; }
    if (wl->sel_offer)   { wl_data_offer_destroy(wl->sel_offer); wl->sel_offer = NULL; }
    if (wl->data_dev)    { wl_data_device_destroy(wl->data_dev); wl->data_dev = NULL; }
    if (wl->data_mgr)    { wl_data_device_manager_destroy(wl->data_mgr); wl->data_mgr = NULL; }
    if (wl->transparent_1x1) { wl_buffer_destroy(wl->transparent_1x1); wl->transparent_1x1 = NULL; }
    for (int i = 0; i < IUI_WL_MAX_OUTPUTS; i++) {
        if (wl->outputs[i].active && wl->outputs[i].wl_out) {
            wl_output_destroy(wl->outputs[i].wl_out);
        }
        wl->outputs[i].active = false;
        wl->outputs[i].wl_out = NULL;
    }
    wl->output_count = 0;
    if (wl->cursor_dev)  { wp_cursor_shape_device_v1_destroy(wl->cursor_dev); wl->cursor_dev = NULL; }
    if (wl->cursor_mgr)  { wp_cursor_shape_manager_v1_destroy(wl->cursor_mgr); wl->cursor_mgr = NULL; }
    if (wl->frac_mgr)    { wp_fractional_scale_manager_v1_destroy(wl->frac_mgr); wl->frac_mgr = NULL; }
    if (wl->viewporter)  { wp_viewporter_destroy(wl->viewporter); wl->viewporter = NULL; }
    if (wl->layer_shell) { zwlr_layer_shell_v1_destroy(wl->layer_shell); wl->layer_shell = NULL; }
    if (wl->xdg_base)    { xdg_wm_base_destroy(wl->xdg_base); wl->xdg_base = NULL; }
    if (wl->kbd)         { wl_keyboard_destroy(wl->kbd); wl->kbd = NULL; }
    if (wl->ptr)         { wl_pointer_destroy(wl->ptr); wl->ptr = NULL; }
    if (wl->seat)        { wl_seat_destroy(wl->seat); wl->seat = NULL; }
    if (wl->shm)         { wl_shm_destroy(wl->shm); wl->shm = NULL; }
    if (wl->comp)        { wl_compositor_destroy(wl->comp); wl->comp = NULL; }
    if (wl->reg)         { wl_registry_destroy(wl->reg); wl->reg = NULL; }
    if (wl->dpy)         { wl_display_disconnect(wl->dpy); wl->dpy = NULL; }
}
