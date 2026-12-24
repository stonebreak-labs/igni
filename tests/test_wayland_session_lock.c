/*
 * Igni Linux Wayland ext-session-lock-v1 Wire-Protocol Verification Suite
 *
 * Tests against an in-process libwayland-server mock compositor (zero external
 * compositor locking, zero PAM/fprintd/Ogreland coupling):
 *   1. Manager global binding (has_session_lock true when advertised, false when absent)
 *   2. Multi-output acquire -> per-output ext_session_lock_surface_v1 creation ->
 *      strict zero-commit-before-ack_configure -> configure + ack_configure ->
 *      window logical resize -> locked event -> fractional scale (1.5x) ->
 *      XKB keyboard (key + Shift modifier + UTF-8 text) + pointer click routing ->
 *      live wl_output v4 hotplug add -> repeat wl_output.done dedup (0 duplicates) ->
 *      live wl_output hotplug remove -> unlock_and_destroy (opcode 2, never destroy)
 *   3. Early unlock_and_destroy BEFORE locked -> sends destroy (opcode 0, NEVER unlock_and_destroy)
 *   4. Compositor finished rejection (no locked) -> tears down lock surfaces,
 *      sends destroy (NEVER unlock_and_destroy), clears state, fires on_finished
 *      (including re-entrancy test where on_finished destroys backend)
 *   5. Lock-only event loop (ig_wl_backend_run(be, IG_WIN_NULL)) + shutdown while locked
 *   6. Live compositor read-only registry probe (NEVER locks live session!)
 */
#define _GNU_SOURCE
#include <igni/igni.h>
#include <igni/backends/wayland/ig_wayland.h>

#include <linux/input-event-codes.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>
#include <xkbcommon/xkbcommon.h>

extern const struct wl_interface ext_session_lock_manager_v1_interface;
extern const struct wl_interface ext_session_lock_v1_interface;
extern const struct wl_interface ext_session_lock_surface_v1_interface;
extern const struct wl_interface wp_viewporter_interface;
extern const struct wl_interface wp_viewport_interface;
extern const struct wl_interface wp_fractional_scale_manager_v1_interface;
extern const struct wl_interface wp_fractional_scale_v1_interface;

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do {                                                 \
    if (cond) { g_pass++; }                                                   \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

/* ==================== Mock Wayland Server (ext-session-lock-v1) ==================== */

#define MOCK_MAX_OUTPUTS 8
#define MOCK_MAX_SURFS   16

typedef struct mock_srv mock_srv_t;

typedef struct {
    bool                active;
    const char         *name;
    const char         *desc;
    int32_t             width;
    int32_t             height;
    int32_t             scale;
    struct wl_global   *global;
    struct wl_resource *res;
    mock_srv_t         *srv;
} mock_out_t;

typedef struct {
    bool                active;
    struct wl_resource *wl_surf;
    struct wl_resource *lock_surf;
    struct wl_resource *frac_scale;
    struct wl_resource *out_res;
    mock_out_t         *out;
    uint32_t            cfg_serial;
    uint32_t            cfg_w;
    uint32_t            cfg_h;
    bool                acked;
    uint32_t            acked_serial;
    int                 commits_before_ack;
} mock_surf_t;

struct mock_srv {
    struct wl_display  *dpy;
    int                 ctrl_fds[2];
    pthread_mutex_t     mu;

    bool                advertise_lock_mgr;
    bool                auto_configure;
    bool                auto_send_locked;
    bool                reject_with_finished;
    uint32_t            next_serial;

    struct wl_global   *g_comp;
    struct wl_global   *g_seat;
    struct wl_global   *g_vp;
    struct wl_global   *g_frac;
    struct wl_global   *g_lock_mgr;

    struct wl_resource *kbd_res;
    struct wl_resource *ptr_res;
    struct wl_resource *lock_res;

    mock_out_t          outs[MOCK_MAX_OUTPUTS];
    mock_surf_t         surfs[MOCK_MAX_SURFS];

    /* Protocol assertions recorded on the server wire */
    int                 lock_req_count;
    int                 lock_destroy_count;
    int                 lock_unlock_and_destroy_count;
    int                 lock_surf_created_count;
    int                 lock_surf_destroyed_count;
    int                 lock_surf_ack_count;
    int                 duplicate_output_errors;
    int                 commits_before_ack_total;
    int                 protocol_errors;
    bool                locked_sent;
};

static mock_surf_t *mock_find_surf_by_wl(mock_srv_t *s, struct wl_resource *wl_surf) {
    for (int i = 0; i < MOCK_MAX_SURFS; i++) {
        if (s->surfs[i].active && s->surfs[i].wl_surf == wl_surf) return &s->surfs[i];
    }
    return NULL;
}

static mock_surf_t *mock_find_surf_by_lock(mock_srv_t *s, struct wl_resource *lock_surf) {
    for (int i = 0; i < MOCK_MAX_SURFS; i++) {
        if (s->surfs[i].active && s->surfs[i].lock_surf == lock_surf) return &s->surfs[i];
    }
    return NULL;
}

static mock_surf_t *mock_find_surf_by_out_name(mock_srv_t *s, const char *name) {
    for (int i = 0; i < MOCK_MAX_SURFS; i++) {
        if (s->surfs[i].active && s->surfs[i].lock_surf &&
            s->surfs[i].out && s->surfs[i].out->name &&
            strcmp(s->surfs[i].out->name, name) == 0) {
            return &s->surfs[i];
        }
    }
    return NULL;
}

/* --- wl_output v4 --- */

static void mock_out_release(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    wl_resource_destroy(res);
}

static const struct wl_output_interface k_mock_out_impl = {
    .release = mock_out_release,
};

static void mock_out_destroy_cb(struct wl_resource *res) {
    mock_out_t *o = (mock_out_t *)wl_resource_get_user_data(res);
    if (o && o->res == res) o->res = NULL;
}

static void mock_out_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    mock_out_t *o = (mock_out_t *)data;
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *res = wl_resource_create(cli, &wl_output_interface, (int)bv, id);
    if (!res) return;
    wl_resource_set_implementation(res, &k_mock_out_impl, o, mock_out_destroy_cb);
    o->res = res;
    wl_output_send_geometry(res, 0, 0, 600, 340, WL_OUTPUT_SUBPIXEL_UNKNOWN,
                            "IgniMock", o->name, WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(res, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED,
                        o->width, o->height, 144000);
    if (bv >= 2u) wl_output_send_scale(res, o->scale > 0 ? o->scale : 1);
    if (bv >= 4u) {
        wl_output_send_name(res, o->name);
        wl_output_send_description(res, o->desc ? o->desc : o->name);
    }
    if (bv >= 2u) wl_output_send_done(res);
}

static mock_out_t *mock_add_output(mock_srv_t *s, const char *name, const char *desc,
                                   int32_t w, int32_t h, int32_t scale) {
    for (int i = 0; i < MOCK_MAX_OUTPUTS; i++) {
        if (!s->outs[i].active) {
            mock_out_t *o = &s->outs[i];
            memset(o, 0, sizeof(*o));
            o->active = true;
            o->name   = name;
            o->desc   = desc;
            o->width  = w;
            o->height = h;
            o->scale  = scale;
            o->srv    = s;
            o->global = wl_global_create(s->dpy, &wl_output_interface, 4, o, mock_out_bind);
            return o;
        }
    }
    return NULL;
}

/* --- wl_compositor / wl_surface --- */

static void mock_surf_destroy(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    wl_resource_destroy(res);
}
static void mock_surf_attach(struct wl_client *cli, struct wl_resource *res,
                             struct wl_resource *buf, int32_t x, int32_t y) {
    (void)cli; (void)res; (void)buf; (void)x; (void)y;
}
static void mock_surf_damage(struct wl_client *cli, struct wl_resource *res,
                             int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)cli; (void)res; (void)x; (void)y; (void)w; (void)h;
}
static void mock_surf_frame(struct wl_client *cli, struct wl_resource *res, uint32_t cb) {
    (void)res;
    struct wl_resource *cr = wl_resource_create(cli, &wl_callback_interface, 1, cb);
    if (cr) {
        wl_callback_send_done(cr, 1u);
        wl_resource_destroy(cr);
    }
}
static void mock_surf_set_opaque(struct wl_client *cli, struct wl_resource *res, struct wl_resource *reg) {
    (void)cli; (void)res; (void)reg;
}
static void mock_surf_set_input(struct wl_client *cli, struct wl_resource *res, struct wl_resource *reg) {
    (void)cli; (void)res; (void)reg;
}
static void mock_surf_commit(struct wl_client *cli, struct wl_resource *res) {
    (void)cli;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    mock_surf_t *ms = mock_find_surf_by_wl(s, res);
    if (ms && ms->lock_surf && !ms->acked) {
        ms->commits_before_ack++;
        s->commits_before_ack_total++;
    }
    pthread_mutex_unlock(&s->mu);
}

static const struct wl_surface_interface k_mock_surf_impl = {
    .destroy           = mock_surf_destroy,
    .attach            = mock_surf_attach,
    .damage            = mock_surf_damage,
    .frame             = mock_surf_frame,
    .set_opaque_region = mock_surf_set_opaque,
    .set_input_region  = mock_surf_set_input,
    .commit            = mock_surf_commit,
};

static void mock_wl_surf_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    mock_surf_t *ms = mock_find_surf_by_wl(s, res);
    if (ms) {
        ms->wl_surf = NULL;
        if (!ms->lock_surf && !ms->frac_scale) ms->active = false;
    }
    pthread_mutex_unlock(&s->mu);
}

static void mock_comp_create_surface(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    struct wl_resource *sr = wl_resource_create(cli, &wl_surface_interface, 4, id);
    if (!sr) return;
    wl_resource_set_implementation(sr, &k_mock_surf_impl, s, mock_wl_surf_destroy_cb);
    pthread_mutex_lock(&s->mu);
    for (int i = 0; i < MOCK_MAX_SURFS; i++) {
        if (!s->surfs[i].active) {
            memset(&s->surfs[i], 0, sizeof(s->surfs[i]));
            s->surfs[i].active  = true;
            s->surfs[i].wl_surf = sr;
            break;
        }
    }
    pthread_mutex_unlock(&s->mu);
}

static void mock_comp_create_region(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    (void)res;
    (void)wl_resource_create(cli, &wl_region_interface, 1, id);
}

static const struct wl_compositor_interface k_mock_comp_impl = {
    .create_surface = mock_comp_create_surface,
    .create_region  = mock_comp_create_region,
};

static void mock_comp_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    uint32_t bv = ver > 4u ? 4u : ver;
    struct wl_resource *res = wl_resource_create(cli, &wl_compositor_interface, (int)bv, id);
    if (res) wl_resource_set_implementation(res, &k_mock_comp_impl, data, NULL);
}

/* --- wl_seat / wl_keyboard / wl_pointer --- */

static void mock_send_xkb_keymap(struct wl_resource *kbd_res) {
    struct xkb_context *xctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!xctx) return;
    struct xkb_rule_names names = { .rules = "evdev", .model = "pc105", .layout = "us" };
    struct xkb_keymap *km = xkb_keymap_new_from_names(xctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (km) {
        char *str = xkb_keymap_get_as_string(km, XKB_KEYMAP_FORMAT_TEXT_V1);
        if (str) {
            size_t sz = strlen(str) + 1u;
            int fd = memfd_create("igni-test-keymap", MFD_CLOEXEC);
            if (fd >= 0 && ftruncate(fd, (off_t)sz) == 0) {
                void *map = mmap(NULL, sz, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (map != MAP_FAILED) {
                    memcpy(map, str, sz);
                    munmap(map, sz);
                    wl_keyboard_send_keymap(kbd_res, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t)sz);
                }
            }
            if (fd >= 0) close(fd);
            free(str);
        }
        xkb_keymap_unref(km);
    }
    xkb_context_unref(xctx);
}

static void mock_kbd_release(struct wl_client *cli, struct wl_resource *res) {
    (void)cli; wl_resource_destroy(res);
}
static const struct wl_keyboard_interface k_mock_kbd_impl = { .release = mock_kbd_release };

static void mock_kbd_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (s && s->kbd_res == res) s->kbd_res = NULL;
}

static void mock_ptr_set_cursor(struct wl_client *cli, struct wl_resource *res,
                                uint32_t serial, struct wl_resource *surf, int32_t hx, int32_t hy) {
    (void)cli; (void)res; (void)serial; (void)surf; (void)hx; (void)hy;
}
static void mock_ptr_release(struct wl_client *cli, struct wl_resource *res) {
    (void)cli; wl_resource_destroy(res);
}
static const struct wl_pointer_interface k_mock_ptr_impl = {
    .set_cursor = mock_ptr_set_cursor,
    .release    = mock_ptr_release,
};

static void mock_ptr_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (s && s->ptr_res == res) s->ptr_res = NULL;
}

static void mock_seat_get_pointer(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    struct wl_resource *pr = wl_resource_create(cli, &wl_pointer_interface, wl_resource_get_version(res), id);
    if (!pr) return;
    wl_resource_set_implementation(pr, &k_mock_ptr_impl, s, mock_ptr_destroy_cb);
    pthread_mutex_lock(&s->mu);
    s->ptr_res = pr;
    pthread_mutex_unlock(&s->mu);
}

static void mock_seat_get_keyboard(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    struct wl_resource *kr = wl_resource_create(cli, &wl_keyboard_interface, wl_resource_get_version(res), id);
    if (!kr) return;
    wl_resource_set_implementation(kr, &k_mock_kbd_impl, s, mock_kbd_destroy_cb);
    pthread_mutex_lock(&s->mu);
    s->kbd_res = kr;
    pthread_mutex_unlock(&s->mu);
    mock_send_xkb_keymap(kr);
    if (wl_resource_get_version(kr) >= 4) {
        wl_keyboard_send_repeat_info(kr, 25, 300);
    }
}

static void mock_seat_get_touch(struct wl_client *cli, struct wl_resource *res, uint32_t id) {
    (void)cli; (void)res; (void)id;
}
static void mock_seat_release(struct wl_client *cli, struct wl_resource *res) {
    (void)cli; wl_resource_destroy(res);
}

static const struct wl_seat_interface k_mock_seat_impl = {
    .get_pointer  = mock_seat_get_pointer,
    .get_keyboard = mock_seat_get_keyboard,
    .get_touch    = mock_seat_get_touch,
    .release      = mock_seat_release,
};

static void mock_seat_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    uint32_t bv = ver > 5u ? 5u : ver;
    struct wl_resource *res = wl_resource_create(cli, &wl_seat_interface, (int)bv, id);
    if (!res) return;
    wl_resource_set_implementation(res, &k_mock_seat_impl, data, NULL);
    wl_seat_send_capabilities(res, WL_SEAT_CAPABILITY_KEYBOARD | WL_SEAT_CAPABILITY_POINTER);
    if (bv >= 2u) wl_seat_send_name(res, "seat0");
}

/* --- wp_viewporter / wp_viewport --- */

static int mock_viewport_dispatch(const void *impl, void *target, uint32_t opcode,
                                  const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg; (void)args;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 0u) wl_resource_destroy(res);
    return 0;
}

static int mock_viewporter_dispatch(const void *impl, void *target, uint32_t opcode,
                                    const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 0u) {
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        struct wl_resource *vp = wl_resource_create(
            wl_resource_get_client(res), &wp_viewport_interface, 1, args[0].n);
        if (vp) wl_resource_set_dispatcher(vp, mock_viewport_dispatch, NULL, NULL, NULL);
    }
    return 0;
}

static void mock_viewporter_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    (void)data;
    struct wl_resource *res = wl_resource_create(cli, &wp_viewporter_interface, (int)ver, id);
    if (res) wl_resource_set_dispatcher(res, mock_viewporter_dispatch, NULL, NULL, NULL);
}

/* --- wp_fractional_scale_manager_v1 / wp_fractional_scale_v1 --- */

static void mock_frac_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    for (int i = 0; i < MOCK_MAX_SURFS; i++) {
        if (s->surfs[i].active && s->surfs[i].frac_scale == res) {
            s->surfs[i].frac_scale = NULL;
            if (!s->surfs[i].wl_surf && !s->surfs[i].lock_surf) s->surfs[i].active = false;
            break;
        }
    }
    pthread_mutex_unlock(&s->mu);
}

static int mock_frac_dispatch(const void *impl, void *target, uint32_t opcode,
                              const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg; (void)args;
    struct wl_resource *res = (struct wl_resource *)target;
    if (opcode == 0u) wl_resource_destroy(res);
    return 0;
}

static int mock_frac_mgr_dispatch(const void *impl, void *target, uint32_t opcode,
                                  const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (opcode == 0u) {
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        /* get_fractional_scale(new_id id, object surface) */
        struct wl_resource *fs = wl_resource_create(
            wl_resource_get_client(res), &wp_fractional_scale_v1_interface, 1, args[0].n);
        if (fs) {
            wl_resource_set_dispatcher(fs, mock_frac_dispatch, NULL, s, mock_frac_destroy_cb);
            struct wl_resource *wl_surf = (struct wl_resource *)args[1].o;
            pthread_mutex_lock(&s->mu);
            mock_surf_t *ms = mock_find_surf_by_wl(s, wl_surf);
            if (ms) ms->frac_scale = fs;
            pthread_mutex_unlock(&s->mu);
        }
    }
    return 0;
}

static void mock_frac_mgr_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *res = wl_resource_create(cli, &wp_fractional_scale_manager_v1_interface, (int)ver, id);
    if (res) wl_resource_set_dispatcher(res, mock_frac_mgr_dispatch, NULL, data, NULL);
}

/* --- ext_session_lock_manager_v1 / ext_session_lock_v1 / ext_session_lock_surface_v1 --- */

static void mock_lock_surf_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    mock_surf_t *ms = mock_find_surf_by_lock(s, res);
    if (ms) {
        ms->lock_surf = NULL;
        if (!ms->wl_surf && !ms->frac_scale) ms->active = false;
    }
    pthread_mutex_unlock(&s->mu);
}

static int mock_lock_surf_dispatch(const void *impl, void *target, uint32_t opcode,
                                   const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (opcode == 0u) {
        /* destroy */
        pthread_mutex_lock(&s->mu);
        s->lock_surf_destroyed_count++;
        pthread_mutex_unlock(&s->mu);
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        /* ack_configure(uint serial) */
        uint32_t serial = args[0].u;
        pthread_mutex_lock(&s->mu);
        mock_surf_t *ms = mock_find_surf_by_lock(s, res);
        if (ms) {
            if (serial == ms->cfg_serial) {
                ms->acked = true;
                ms->acked_serial = serial;
                s->lock_surf_ack_count++;
            } else {
                s->protocol_errors++;
            }
        }
        pthread_mutex_unlock(&s->mu);
    }
    return 0;
}

static void mock_lock_destroy_cb(struct wl_resource *res) {
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (!s) return;
    pthread_mutex_lock(&s->mu);
    if (s->lock_res == res) s->lock_res = NULL;
    pthread_mutex_unlock(&s->mu);
}

static int mock_lock_dispatch(const void *impl, void *target, uint32_t opcode,
                              const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (opcode == 0u) {
        /* destroy */
        pthread_mutex_lock(&s->mu);
        s->lock_destroy_count++;
        if (s->locked_sent) s->protocol_errors++; /* invalid_destroy while locked */
        pthread_mutex_unlock(&s->mu);
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        /* get_lock_surface(new_id id, object surface, object output) */
        struct wl_resource *wl_surf = (struct wl_resource *)args[1].o;
        struct wl_resource *wl_out  = (struct wl_resource *)args[2].o;
        struct wl_resource *ls = wl_resource_create(
            wl_resource_get_client(res), &ext_session_lock_surface_v1_interface, 1, args[0].n);
        if (!ls) return 0;
        wl_resource_set_dispatcher(ls, mock_lock_surf_dispatch, NULL, s, mock_lock_surf_destroy_cb);

        uint32_t cfg_serial = 0u, cfg_w = 0u, cfg_h = 0u;
        bool do_cfg = false;

        pthread_mutex_lock(&s->mu);
        /* Check duplicate_output */
        for (int i = 0; i < MOCK_MAX_SURFS; i++) {
            if (s->surfs[i].active && s->surfs[i].lock_surf && s->surfs[i].out_res == wl_out) {
                s->duplicate_output_errors++;
                s->protocol_errors++;
            }
        }
        mock_out_t *mo = wl_out ? (mock_out_t *)wl_resource_get_user_data(wl_out) : NULL;
        mock_surf_t *ms = mock_find_surf_by_wl(s, wl_surf);
        if (ms) {
            ms->lock_surf = ls;
            ms->out_res   = wl_out;
            ms->out       = mo;
            if (s->auto_configure && mo) {
                int32_t sc = mo->scale > 0 ? mo->scale : 1;
                cfg_serial = ++s->next_serial;
                cfg_w      = (uint32_t)(mo->width / sc);
                cfg_h      = (uint32_t)(mo->height / sc);
                ms->cfg_serial = cfg_serial;
                ms->cfg_w      = cfg_w;
                ms->cfg_h      = cfg_h;
                do_cfg = true;
            }
        }
        s->lock_surf_created_count++;
        pthread_mutex_unlock(&s->mu);

        if (do_cfg) {
            /* Opcode 0 on ext_session_lock_surface_v1 = configure(serial, width, height) */
            wl_resource_post_event(ls, 0u, cfg_serial, cfg_w, cfg_h);
        }
    } else if (opcode == 2u) {
        /* unlock_and_destroy */
        pthread_mutex_lock(&s->mu);
        s->lock_unlock_and_destroy_count++;
        if (!s->locked_sent) s->protocol_errors++; /* invalid_unlock before locked */
        pthread_mutex_unlock(&s->mu);
        wl_resource_destroy(res);
    }
    return 0;
}

static int mock_lock_mgr_dispatch(const void *impl, void *target, uint32_t opcode,
                                  const struct wl_message *msg, union wl_argument *args) {
    (void)impl; (void)msg;
    struct wl_resource *res = (struct wl_resource *)target;
    mock_srv_t *s = (mock_srv_t *)wl_resource_get_user_data(res);
    if (opcode == 0u) {
        wl_resource_destroy(res);
    } else if (opcode == 1u) {
        /* lock(new_id id) */
        struct wl_resource *lr = wl_resource_create(
            wl_resource_get_client(res), &ext_session_lock_v1_interface, 1, args[0].n);
        if (!lr) return 0;
        wl_resource_set_dispatcher(lr, mock_lock_dispatch, NULL, s, mock_lock_destroy_cb);

        bool send_locked = false;
        bool send_finished = false;
        pthread_mutex_lock(&s->mu);
        s->lock_res = lr;
        s->lock_req_count++;
        s->locked_sent = false;
        if (s->reject_with_finished) {
            send_finished = true;
        } else if (s->auto_send_locked) {
            s->locked_sent = true;
            send_locked = true;
        }
        pthread_mutex_unlock(&s->mu);

        if (send_finished) {
            /* Opcode 1 on ext_session_lock_v1 = finished() */
            wl_resource_post_event(lr, 1u);
        } else if (send_locked) {
            /* Opcode 0 on ext_session_lock_v1 = locked() */
            wl_resource_post_event(lr, 0u);
        }
    }
    return 0;
}

static void mock_lock_mgr_bind(struct wl_client *cli, void *data, uint32_t ver, uint32_t id) {
    struct wl_resource *res = wl_resource_create(cli, &ext_session_lock_manager_v1_interface, (int)ver, id);
    if (res) wl_resource_set_dispatcher(res, mock_lock_mgr_dispatch, NULL, data, NULL);
}

/* --- Mock Server Thread & Control Commands --- */

static void *mock_srv_thread(void *arg) {
    mock_srv_t *s = (mock_srv_t *)arg;
    struct wl_event_loop *loop = wl_display_get_event_loop(s->dpy);
    int loop_fd = wl_event_loop_get_fd(loop);

    for (;;) {
        wl_display_flush_clients(s->dpy);
        struct pollfd pfds[2] = {
            { .fd = loop_fd,        .events = POLLIN },
            { .fd = s->ctrl_fds[0], .events = POLLIN },
        };
        int pr = poll(pfds, 2, 50);
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            wl_event_loop_dispatch(loop, 0);
        }
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            char cmd = 0;
            ssize_t nr = read(s->ctrl_fds[0], &cmd, 1);
            if (nr <= 0 || cmd == 'Q') break;

            if (cmd == 'L') {
                /* Send ext_session_lock_v1.locked */
                pthread_mutex_lock(&s->mu);
                struct wl_resource *lr = s->lock_res;
                if (lr) s->locked_sent = true;
                pthread_mutex_unlock(&s->mu);
                if (lr) wl_resource_post_event(lr, 0u);
            } else if (cmd == 'F') {
                /* Send ext_session_lock_v1.finished */
                pthread_mutex_lock(&s->mu);
                struct wl_resource *lr = s->lock_res;
                pthread_mutex_unlock(&s->mu);
                if (lr) wl_resource_post_event(lr, 1u);
            } else if (cmd == 'S') {
                /* Send wp_fractional_scale_v1.preferred_scale(180 = 1.5x) on DP-1 lock surface */
                pthread_mutex_lock(&s->mu);
                mock_surf_t *ms = mock_find_surf_by_out_name(s, "DP-1");
                struct wl_resource *fs = ms ? ms->frac_scale : NULL;
                pthread_mutex_unlock(&s->mu);
                if (fs) wl_resource_post_event(fs, 0u, 180u);
            } else if (cmd == 'I') {
                /* Send keyboard enter + Shift mod + KEY_A press/release + pointer enter/motion/click on DP-1 */
                pthread_mutex_lock(&s->mu);
                mock_surf_t *ms = mock_find_surf_by_out_name(s, "DP-1");
                struct wl_resource *ws  = ms ? ms->wl_surf : NULL;
                struct wl_resource *kr  = s->kbd_res;
                struct wl_resource *prr = s->ptr_res;
                uint32_t s1 = ++s->next_serial;
                uint32_t s2 = ++s->next_serial;
                uint32_t s3 = ++s->next_serial;
                uint32_t s4 = ++s->next_serial;
                uint32_t s5 = ++s->next_serial;
                uint32_t s6 = ++s->next_serial;
                uint32_t s7 = ++s->next_serial;
                pthread_mutex_unlock(&s->mu);

                if (ws && kr) {
                    struct wl_array keys;
                    wl_array_init(&keys);
                    wl_keyboard_send_enter(kr, s1, ws, &keys);
                    wl_array_release(&keys);
                    /* Shift depressed (bit 0 in standard us evdev keymap) */
                    wl_keyboard_send_modifiers(kr, s2, 1u, 0u, 0u, 0u);
                    wl_keyboard_send_key(kr, s3, 100u, KEY_A, WL_KEYBOARD_KEY_STATE_PRESSED);
                    wl_keyboard_send_key(kr, s4, 110u, KEY_A, WL_KEYBOARD_KEY_STATE_RELEASED);
                }
                if (ws && prr) {
                    wl_pointer_send_enter(prr, s5, ws, wl_fixed_from_int(72), wl_fixed_from_int(44));
                    wl_pointer_send_motion(prr, 120u, wl_fixed_from_int(72), wl_fixed_from_int(44));
                    wl_pointer_send_button(prr, s6, 121u, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
                    wl_pointer_send_button(prr, s7, 130u, BTN_LEFT, WL_POINTER_BUTTON_STATE_RELEASED);
                    wl_pointer_send_frame(prr);
                }
            } else if (cmd == 'A') {
                /* Hotplug ADD HDMI-A-1 (3840x2160 @ scale 2 -> 1920x1080 logical) */
                mock_add_output(s, "HDMI-A-1", "Hotplug 4K Display", 3840, 2160, 2);
            } else if (cmd == 'U') {
                /* Repeat wl_output.done on HDMI-A-1 (scale update -> must NOT duplicate lock surface!) */
                for (int i = 0; i < MOCK_MAX_OUTPUTS; i++) {
                    if (s->outs[i].active && s->outs[i].res &&
                        strcmp(s->outs[i].name, "HDMI-A-1") == 0) {
                        s->outs[i].scale = 1;
                        wl_output_send_scale(s->outs[i].res, 1);
                        wl_output_send_done(s->outs[i].res);
                        break;
                    }
                }
            } else if (cmd == 'R') {
                /* Hotplug REMOVE DP-2 */
                for (int i = 0; i < MOCK_MAX_OUTPUTS; i++) {
                    if (s->outs[i].active && s->outs[i].global &&
                        strcmp(s->outs[i].name, "DP-2") == 0) {
                        wl_global_destroy(s->outs[i].global);
                        s->outs[i].global = NULL;
                        s->outs[i].active = false;
                        break;
                    }
                }
            }
        }
    }
    return NULL;
}

typedef struct {
    mock_srv_t srv;
    pthread_t  th;
    int        sv[2];
    char       saved_dpy[256];
} mock_harness_t;

static bool harness_start(mock_harness_t *h, bool advertise_lock_mgr, bool auto_cfg,
                          bool auto_locked, bool reject_finished, int initial_outputs) {
    memset(h, 0, sizeof(*h));
    h->sv[0] = h->sv[1] = -1;
    h->srv.ctrl_fds[0] = h->srv.ctrl_fds[1] = -1;
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, h->sv) != 0) return false;
    if (pipe(h->srv.ctrl_fds) != 0) { close(h->sv[0]); close(h->sv[1]); return false; }
    pthread_mutex_init(&h->srv.mu, NULL);

    h->srv.advertise_lock_mgr   = advertise_lock_mgr;
    h->srv.auto_configure       = auto_cfg;
    h->srv.auto_send_locked     = auto_locked;
    h->srv.reject_with_finished = reject_finished;
    h->srv.next_serial          = 100u;

    h->srv.dpy = wl_display_create();
    h->srv.g_comp = wl_global_create(h->srv.dpy, &wl_compositor_interface, 4, &h->srv, mock_comp_bind);
    h->srv.g_seat = wl_global_create(h->srv.dpy, &wl_seat_interface, 5, &h->srv, mock_seat_bind);
    h->srv.g_vp   = wl_global_create(h->srv.dpy, &wp_viewporter_interface, 1, &h->srv, mock_viewporter_bind);
    h->srv.g_frac = wl_global_create(h->srv.dpy, &wp_fractional_scale_manager_v1_interface, 1, &h->srv, mock_frac_mgr_bind);
    if (advertise_lock_mgr) {
        h->srv.g_lock_mgr = wl_global_create(h->srv.dpy, &ext_session_lock_manager_v1_interface, 1, &h->srv, mock_lock_mgr_bind);
    }
    if (initial_outputs >= 1) mock_add_output(&h->srv, "DP-1", "Primary QHD", 2560, 1440, 1);
    if (initial_outputs >= 2) mock_add_output(&h->srv, "DP-2", "Secondary FHD", 1920, 1080, 1);

    if (!wl_client_create(h->srv.dpy, h->sv[0])) return false;
    pthread_create(&h->th, NULL, mock_srv_thread, &h->srv);

    const char *old_dpy = getenv("WAYLAND_DISPLAY");
    if (old_dpy) snprintf(h->saved_dpy, sizeof(h->saved_dpy), "%s", old_dpy);
    char sock_str[32];
    snprintf(sock_str, sizeof(sock_str), "%d", h->sv[1]);
    setenv("WAYLAND_SOCKET", sock_str, 1);
    unsetenv("WAYLAND_DISPLAY");
    return true;
}

static void harness_restore_env(mock_harness_t *h) {
    unsetenv("WAYLAND_SOCKET");
    if (h->saved_dpy[0]) setenv("WAYLAND_DISPLAY", h->saved_dpy, 1);
}

static void harness_cmd(mock_harness_t *h, char c) {
    ssize_t nw = write(h->srv.ctrl_fds[1], &c, 1);
    (void)nw;
}

static void harness_stop(mock_harness_t *h) {
    harness_cmd(h, 'Q');
    pthread_join(h->th, NULL);
    for (int i = 0; i < MOCK_MAX_OUTPUTS; i++) {
        if (h->srv.outs[i].global) wl_global_destroy(h->srv.outs[i].global);
    }
    if (h->srv.g_lock_mgr) wl_global_destroy(h->srv.g_lock_mgr);
    if (h->srv.g_frac)     wl_global_destroy(h->srv.g_frac);
    if (h->srv.g_vp)       wl_global_destroy(h->srv.g_vp);
    if (h->srv.g_seat)     wl_global_destroy(h->srv.g_seat);
    if (h->srv.g_comp)     wl_global_destroy(h->srv.g_comp);
    if (h->srv.dpy)        wl_display_destroy(h->srv.dpy);
    if (h->srv.ctrl_fds[0] >= 0) close(h->srv.ctrl_fds[0]);
    if (h->srv.ctrl_fds[1] >= 0) close(h->srv.ctrl_fds[1]);
    pthread_mutex_destroy(&h->srv.mu);
}

/* ==================== Client Callback Loggers ==================== */

typedef struct {
    int       locked_cnt;
    int       finished_cnt;
    int       created_cnt;
    int       destroyed_cnt;
    bool      reentrant_unlock_on_finished;
    bool      stop_loop_on_locked;
    bool      stop_loop_on_finished;
    bool      finished_saw_inactive;
    char      created_names[8][64];
    char      destroyed_names[8][64];
    ig_win_t  created_wins[8];
    ig_win_t  destroyed_wins[8];
    bool      destroyed_win_was_alive[8];

    /* Input verification */
    int       key_down_cnt;
    uint32_t  last_key;
    uint32_t  last_mods;
    char      text_buf[32];
    int       click_cnt;
} lock_log_t;

static void on_lock_key_evt(ig_ev_t *ev, void *ud) {
    lock_log_t *log = (lock_log_t *)ud;
    if (ev->type == IG_EV_KEY_DOWN) {
        log->key_down_cnt++;
        log->last_key  = ev->key;
        log->last_mods = ev->mods;
    } else if (ev->type == IG_EV_TEXT_INPUT) {
        size_t cur = strlen(log->text_buf);
        if (cur + strlen(ev->text) + 1u < sizeof(log->text_buf)) {
            strcat(log->text_buf, ev->text);
        }
    }
}

static void on_lock_btn_click(ig_ev_t *ev, void *ud) {
    (void)ev;
    lock_log_t *log = (lock_log_t *)ud;
    log->click_cnt++;
}

static void mount_lock_surface_ui(ig_ctx_t *ctx, ig_win_t win, lock_log_t *log) {
    ig_node_t root = ig_win_root(ctx, win);
    if (ig_node_is_null(root)) return;
    ig_node_on(ctx, root, IG_EV_KEY_DOWN,   true, on_lock_key_evt, log);
    ig_node_on(ctx, root, IG_EV_TEXT_INPUT, true, on_lock_key_evt, log);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = {
                .w   = ig_pct(100.0f),
                .h   = ig_pct(100.0f),
                .pad = ig_pad_rem(2.0f),
            },
        }) {
            IG_BUTTON(&(ig_btn_t){
                .label    = "Unlock Session",
                .on_click = on_lock_btn_click,
                .ud       = log,
            });
        }
    }
    ig_layout_solve(ctx, win);
}

static void cb_on_locked(ig_wl_backend_t *be, void *ud) {
    lock_log_t *log = (lock_log_t *)ud;
    log->locked_cnt++;
    if (log->stop_loop_on_locked) be->running = false;
}

static void cb_on_finished(ig_wl_backend_t *be, void *ud) {
    lock_log_t *log = (lock_log_t *)ud;
    log->finished_cnt++;
    log->finished_saw_inactive = (!ig_wl_session_lock_is_active(be) && !ig_wl_session_lock_is_locked(be));
    if (log->reentrant_unlock_on_finished) {
        /* Calling unlock_and_destroy re-entrantly from on_finished must be a safe no-op */
        ig_wl_session_lock_unlock_and_destroy(be);
    }
    if (log->stop_loop_on_finished) {
        be->running = false;
    }
}

static void cb_on_surface_created(ig_wl_backend_t *be, ig_win_t win,
                                  const ig_wl_output_info_t *output, void *ud) {
    lock_log_t *log = (lock_log_t *)ud;
    if (log->created_cnt < 8) {
        log->created_wins[log->created_cnt] = win;
        snprintf(log->created_names[log->created_cnt], 64, "%s",
                 (output && output->name[0]) ? output->name : "");
    }
    log->created_cnt++;
    if (be && be->ctx && output && strcmp(output->name, "DP-1") == 0) {
        mount_lock_surface_ui(be->ctx, win, log);
    }
}

static void cb_on_surface_destroyed(ig_wl_backend_t *be, ig_win_t win,
                                    const ig_wl_output_info_t *output, void *ud) {
    lock_log_t *log = (lock_log_t *)ud;
    if (log->destroyed_cnt < 8) {
        log->destroyed_wins[log->destroyed_cnt] = win;
        log->destroyed_win_was_alive[log->destroyed_cnt] =
            (be && be->ctx && ig_win_is_alive(be->ctx, win));
        snprintf(log->destroyed_names[log->destroyed_cnt], 64, "%s",
                 (output && output->name[0]) ? output->name : "");
    }
    log->destroyed_cnt++;
}

/* ==================== Test 1: Manager Absent vs Present ==================== */

static void test_manager_binding_absent(void) {
    mock_harness_t h;
    CHECK(harness_start(&h, false, true, false, false, 1), "mock server (no lock mgr) started");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-lock-absent");
    harness_restore_env(&h);

    CHECK(ok, "backend initialized without ext_session_lock_manager_v1");
    if (ok) {
        CHECK(!ig_wl_backend_has_session_lock(&be),
              "has_session_lock == false when ext_session_lock_manager_v1 is absent");
        CHECK(!ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be),
              "is_active and is_locked == false when absent");
        ig_wl_session_lock_desc_t desc = { 0 };
        CHECK(!ig_wl_session_lock_acquire(&be, &desc),
              "acquire() returns false cleanly when manager is absent");
        ig_wl_session_lock_unlock_and_destroy(&be); /* no-op safe */
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        close(h.sv[1]);
        ig_ctx_destroy(ctx);
    }
    harness_stop(&h);
}

/* ==================== Test 2: Full Multi-Output Lifecycle + Input + Hotplug ==================== */

static void test_full_lifecycle_input_and_hotplug(void) {
    mock_harness_t h;
    CHECK(harness_start(&h, true, true, false, false, 2), "mock server (2 outputs + lock mgr) started");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-lock-full");
    harness_restore_env(&h);

    CHECK(ok, "backend initialized with ext_session_lock_manager_v1");
    if (!ok) {
        close(h.sv[1]);
        ig_ctx_destroy(ctx);
        harness_stop(&h);
        return;
    }

    CHECK(ig_wl_backend_has_session_lock(&be), "has_session_lock == true when advertised");
    CHECK(ig_wl_backend_output_count(&be) == 2u, "2 initial wl_outputs bound (DP-1, DP-2)");

    const ig_wl_output_info_t *out_dp1 = ig_wl_backend_find_output_by_name(&be, "DP-1");
    const ig_wl_output_info_t *out_dp2 = ig_wl_backend_find_output_by_name(&be, "DP-2");
    CHECK(out_dp1 != NULL && out_dp2 != NULL, "DP-1 and DP-2 found by name");
    uint32_t dp1_global = out_dp1 ? out_dp1->global_name : 0u;
    uint32_t dp2_global = out_dp2 ? out_dp2->global_name : 0u;

    lock_log_t log;
    memset(&log, 0, sizeof(log));
    ig_wl_session_lock_desc_t desc = {
        .on_locked            = cb_on_locked,
        .on_finished          = cb_on_finished,
        .on_surface_created   = cb_on_surface_created,
        .on_surface_destroyed = cb_on_surface_destroyed,
        .ud                   = &log,
    };

    CHECK(ig_wl_session_lock_acquire(&be, &desc), "acquire() succeeds");
    CHECK(ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be),
          "lock is active but not yet locked before compositor locked event");
    CHECK(!ig_wl_session_lock_acquire(&be, &desc),
          "second acquire() while already active fails cleanly");
    CHECK(log.created_cnt == 2, "acquire() created 2 lock surfaces (1 per existing output)");

    ig_win_t win_dp1 = ig_wl_session_lock_win_for_output(&be, dp1_global);
    ig_win_t win_dp2 = ig_wl_session_lock_win_for_output(&be, dp2_global);
    CHECK(!ig_win_is_null(win_dp1) && !ig_win_is_null(win_dp2) && !ig_win_eq(win_dp1, win_dp2),
          "ig_wl_session_lock_win_for_output resolves distinct ig_win_t for DP-1 and DP-2");

    /* Roundtrip 1: server receives lock + 2x get_lock_surface -> sends configure; client acks */
    wl_display_roundtrip(be.dpy);
    wl_display_roundtrip(be.dpy);

    float w1 = 0.0f, h1 = 0.0f, w2 = 0.0f, h2 = 0.0f;
    ig_win_size(ctx, win_dp1, &w1, &h1);
    ig_win_size(ctx, win_dp2, &w2, &h2);
    CHECK(fabsf(w1 - 2560.0f) < 0.5f && fabsf(h1 - 1440.0f) < 0.5f &&
          fabsf(w2 - 1920.0f) < 0.5f && fabsf(h2 - 1080.0f) < 0.5f,
          "configure updated DP-1 (2560x1440) and DP-2 (1920x1080) logical dimensions");

    pthread_mutex_lock(&h.srv.mu);
    int srv_lock_reqs   = h.srv.lock_req_count;
    int srv_surfs       = h.srv.lock_surf_created_count;
    int srv_acks        = h.srv.lock_surf_ack_count;
    int srv_pre_commits = h.srv.commits_before_ack_total;
    pthread_mutex_unlock(&h.srv.mu);
    CHECK(srv_lock_reqs == 1 && srv_surfs == 2 && srv_acks == 2,
          "server received 1 lock, 2 get_lock_surface, and 2 valid ack_configure requests");
    CHECK(srv_pre_commits == 0,
          "ZERO wl_surface.commit sent before ack_configure (strict ext-session-lock-v1 compliance)");

    /* Compositor sends ext_session_lock_v1.locked */
    harness_cmd(&h, 'L');
    wl_display_roundtrip(be.dpy);
    CHECK(ig_wl_session_lock_is_locked(&be) && log.locked_cnt == 1,
          "on_locked fired and is_locked == true");

    /* Fractional scale 1.5x (180/120) on DP-1 lock surface */
    harness_cmd(&h, 'S');
    wl_display_roundtrip(be.dpy);
    uint32_t pw1 = 0u, ph1 = 0u;
    bool got_phys = ig_wl_backend_win_phys_size(&be, win_dp1, &pw1, &ph1);
    CHECK(got_phys && fabsf(ig_win_dpi_scale(ctx, win_dp1) - 1.5f) < 0.01f &&
          pw1 == 3840u && ph1 == 2160u,
          "wp_fractional_scale_v1 (1.5x) updated DP-1 lock surface DPI & physical size (3840x2160)");

    /* Keyboard (XKB + Shift + 'A') & Pointer click routed into DP-1 lock window's ig_ctx_t */
    ig_layout_solve(ctx, win_dp1);
    harness_cmd(&h, 'I');
    wl_display_roundtrip(be.dpy);
    CHECK(log.key_down_cnt == 1 && log.last_key == (IG_KEY_CHAR + (uint32_t)'A') &&
          (log.last_mods & IG_MOD_SHIFT) != 0u && strcmp(log.text_buf, "A") == 0,
          "XKB keyboard key press + Shift modifier + UTF-8 'A' routed cleanly into lock ig_ctx_t");
    CHECK(log.click_cnt == 1,
          "pointer motion + left-click routed cleanly into lock window IG_BUTTON");

    /* Hotplug ADD HDMI-A-1 while locked */
    harness_cmd(&h, 'A');
    wl_display_roundtrip(be.dpy);
    wl_display_roundtrip(be.dpy);
    wl_display_roundtrip(be.dpy);
    const ig_wl_output_info_t *out_hdmi = ig_wl_backend_find_output_by_name(&be, "HDMI-A-1");
    CHECK(out_hdmi != NULL && log.created_cnt == 3 && strcmp(log.created_names[2], "HDMI-A-1") == 0,
          "hotplug ADD while locked automatically created lock surface + fired on_surface_created (HDMI-A-1)");
    ig_win_t win_hdmi = out_hdmi ? ig_wl_session_lock_win_for_output(&be, out_hdmi->global_name) : IG_WIN_NULL;
    float wh = 0.0f, hh = 0.0f;
    if (!ig_win_is_null(win_hdmi)) ig_win_size(ctx, win_hdmi, &wh, &hh);
    CHECK(!ig_win_is_null(win_hdmi) && fabsf(wh - 1920.0f) < 0.5f && fabsf(hh - 1080.0f) < 0.5f,
          "hotplugged HDMI-A-1 lock surface configured & acked to 1920x1080 logical");

    /* Repeat wl_output.done on HDMI-A-1 (runtime scale change) must NOT duplicate lock surface */
    harness_cmd(&h, 'U');
    wl_display_roundtrip(be.dpy);
    wl_display_roundtrip(be.dpy);
    pthread_mutex_lock(&h.srv.mu);
    int srv_surfs_after_dup = h.srv.lock_surf_created_count;
    int srv_dup_errs        = h.srv.duplicate_output_errors;
    pthread_mutex_unlock(&h.srv.mu);
    CHECK(log.created_cnt == 3 && srv_surfs_after_dup == 3 && srv_dup_errs == 0,
          "repeat wl_output.done while locked does NOT create duplicate lock surface");

    /* Hotplug REMOVE DP-2 while locked */
    harness_cmd(&h, 'R');
    wl_display_roundtrip(be.dpy);
    wl_display_roundtrip(be.dpy);
    CHECK(log.destroyed_cnt == 1 && strcmp(log.destroyed_names[0], "DP-2") == 0 &&
          log.destroyed_win_was_alive[0],
          "hotplug REMOVE fired on_surface_destroyed (DP-2) BEFORE destroying window");
    CHECK(ig_win_is_null(ig_wl_session_lock_win_for_output(&be, dp2_global)) &&
          !ig_win_is_alive(ctx, win_dp2),
          "removed DP-2 lock window destroyed cleanly");
    CHECK(ig_win_is_alive(ctx, win_dp1) && ig_win_is_alive(ctx, win_hdmi),
          "remaining DP-1 and HDMI-A-1 lock windows remain alive after DP-2 hot-unplug");

    /* unlock_and_destroy() while locked */
    ig_wl_session_lock_unlock_and_destroy(&be);
    wl_display_roundtrip(be.dpy);
    CHECK(!ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be),
          "unlock_and_destroy cleared active & locked state");
    CHECK(log.destroyed_cnt == 3 && !ig_win_is_alive(ctx, win_dp1) && !ig_win_is_alive(ctx, win_hdmi),
          "unlock_and_destroy destroyed remaining 2 lock surfaces + fired on_surface_destroyed");

    pthread_mutex_lock(&h.srv.mu);
    int uad_cnt  = h.srv.lock_unlock_and_destroy_count;
    int dst_cnt  = h.srv.lock_destroy_count;
    int sdst_cnt = h.srv.lock_surf_destroyed_count;
    int perrs    = h.srv.protocol_errors;
    pthread_mutex_unlock(&h.srv.mu);
    CHECK(uad_cnt == 1 && dst_cnt == 0 && sdst_cnt == 3 && perrs == 0,
          "wire sent unlock_and_destroy (1), destroy (0), 3 surface destroys, 0 protocol errors");

    ig_ctx_destroy(ctx);
    ig_wl_backend_destroy(&be);
    harness_stop(&h);
}

/* ==================== Test 3: Cancel Before Locked ==================== */

static void test_cancel_before_locked_sends_destroy(void) {
    mock_harness_t h;
    CHECK(harness_start(&h, true, true, false, false, 1), "mock server (cancel before locked) started");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-lock-cancel");
    harness_restore_env(&h);

    if (ok) {
        lock_log_t log;
        memset(&log, 0, sizeof(log));
        ig_wl_session_lock_desc_t desc = {
            .on_locked            = cb_on_locked,
            .on_finished          = cb_on_finished,
            .on_surface_created   = cb_on_surface_created,
            .on_surface_destroyed = cb_on_surface_destroyed,
            .ud                   = &log,
        };
        CHECK(ig_wl_session_lock_acquire(&be, &desc), "acquire() before locked succeeded");
        wl_display_roundtrip(be.dpy);
        CHECK(ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be),
              "lock is active and NOT locked yet");

        /* Call unlock_and_destroy BEFORE locked arrived -> MUST send destroy (NOT unlock_and_destroy!) */
        ig_wl_session_lock_unlock_and_destroy(&be);
        wl_display_roundtrip(be.dpy);

        pthread_mutex_lock(&h.srv.mu);
        int uad_cnt = h.srv.lock_unlock_and_destroy_count;
        int dst_cnt = h.srv.lock_destroy_count;
        int perrs   = h.srv.protocol_errors;
        pthread_mutex_unlock(&h.srv.mu);
        CHECK(dst_cnt == 1 && uad_cnt == 0 && perrs == 0 && log.destroyed_cnt == 1,
              "cancel before locked sent ext_session_lock_v1.destroy (NEVER unlock_and_destroy)");

        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        close(h.sv[1]);
        ig_ctx_destroy(ctx);
    }
    harness_stop(&h);
}

/* ==================== Test 4: Compositor Finished Rejection (+ Re-entrant Destroy) ==================== */

static void run_finished_rejection_case(bool via_run_loop) {
    mock_harness_t h;
    CHECK(harness_start(&h, true, false, false, true, 2), "mock server (finished rejection) started");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-lock-finished");
    harness_restore_env(&h);

    if (ok) {
        lock_log_t log;
        memset(&log, 0, sizeof(log));
        log.reentrant_unlock_on_finished = true;
        log.stop_loop_on_finished        = via_run_loop;

        ig_wl_session_lock_desc_t desc = {
            .on_locked            = cb_on_locked,
            .on_finished          = cb_on_finished,
            .on_surface_created   = cb_on_surface_created,
            .on_surface_destroyed = cb_on_surface_destroyed,
            .ud                   = &log,
        };
        CHECK(ig_wl_session_lock_acquire(&be, &desc), "acquire() for rejection test succeeded");
        if (via_run_loop) {
            ig_wl_backend_run(&be, IG_WIN_NULL);
            wl_display_roundtrip(be.dpy);
        } else {
            wl_display_roundtrip(be.dpy);
            wl_display_roundtrip(be.dpy);
        }
        CHECK(!ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be) &&
              log.finished_saw_inactive,
              "finished cleared active & locked state before invoking on_finished");
        CHECK(log.finished_cnt == 1 && log.locked_cnt == 0 && log.destroyed_cnt == 2,
              "finished destroyed both lock surfaces and fired on_finished");

        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);

        pthread_mutex_lock(&h.srv.mu);
        int uad_cnt = h.srv.lock_unlock_and_destroy_count;
        int dst_cnt = h.srv.lock_destroy_count;
        int perrs   = h.srv.protocol_errors;
        pthread_mutex_unlock(&h.srv.mu);
        CHECK(dst_cnt == 1 && uad_cnt == 0 && perrs == 0,
              "compositor finished rejection sent destroy (1) and NEVER unlock_and_destroy (0)");
    } else {
        close(h.sv[1]);
        ig_ctx_destroy(ctx);
    }
    harness_stop(&h);
}

/* ==================== Test 5: Lock-Only Event Loop + Shutdown While Locked ==================== */

static void test_lock_only_event_loop_and_shutdown(void) {
    mock_harness_t h;
    CHECK(harness_start(&h, true, true, true, false, 1), "mock server (lock-only run loop) started");
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-lock-run");
    harness_restore_env(&h);

    if (ok) {
        lock_log_t log;
        memset(&log, 0, sizeof(log));
        log.stop_loop_on_locked = true;

        ig_wl_session_lock_desc_t desc = {
            .on_locked            = cb_on_locked,
            .on_finished          = cb_on_finished,
            .on_surface_created   = cb_on_surface_created,
            .on_surface_destroyed = cb_on_surface_destroyed,
            .ud                   = &log,
        };
        CHECK(ig_wl_session_lock_acquire(&be, &desc), "acquire() before ig_wl_backend_run(IG_WIN_NULL)");

        /* Lock-only run loop with NO xdg_toplevel primary window! */
        ig_wl_backend_run(&be, IG_WIN_NULL);

        CHECK(log.locked_cnt == 1 && ig_wl_session_lock_is_locked(&be),
              "ig_wl_backend_run(be, IG_WIN_NULL) dispatched locked & exited cleanly");

        /* Intentionally destroy backend WITHOUT explicit unlock_and_destroy -> must tear down cleanly */
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);

        pthread_mutex_lock(&h.srv.mu);
        int uad_cnt = h.srv.lock_unlock_and_destroy_count;
        int perrs   = h.srv.protocol_errors;
        pthread_mutex_unlock(&h.srv.mu);
        CHECK(uad_cnt == 1 && perrs == 0,
              "ig_wl_backend_destroy while locked tore down cleanly and sent unlock_and_destroy");
    } else {
        close(h.sv[1]);
        ig_ctx_destroy(ctx);
    }
    harness_stop(&h);
}

/* ==================== Test 6: Live Compositor Read-Only Registry Probe ==================== */

static void test_live_compositor_readonly_probe(void) {
    const char *wd = getenv("WAYLAND_DISPLAY");
    if (!wd || !wd[0]) {
        printf("[Live Session-Lock Probe] WAYLAND_DISPLAY not set — skipping.\n");
        return;
    }
    ig_ctx_t *ctx = ig_ctx_create();
    ig_wl_backend_t be;
    bool ok = ig_wl_backend_init(&be, ctx, false, "test-session-lock-probe");
    CHECK(ok, "live compositor read-only probe connected");
    if (ok) {
        /* Read-only registry check ONLY — NEVER call ig_wl_session_lock_acquire on a live desktop! */
        bool has_lock = ig_wl_backend_has_session_lock(&be);
        printf("[Live Session-Lock Probe] ext_session_lock_manager_v1=%s\n",
               has_lock ? "supported" : "not advertised");
        CHECK(!ig_wl_session_lock_is_active(&be) && !ig_wl_session_lock_is_locked(&be),
              "live probe remained strictly read-only (never acquired lock)");
        CHECK(wl_display_get_error(be.dpy) == 0,
              "live compositor probe finished with 0 protocol errors");
        ig_ctx_destroy(ctx);
        ig_wl_backend_destroy(&be);
    } else {
        ig_ctx_destroy(ctx);
    }
}

int main(void) {
    test_manager_binding_absent();
    test_full_lifecycle_input_and_hotplug();
    test_cancel_before_locked_sends_destroy();
    run_finished_rejection_case(false);
    run_finished_rejection_case(true);
    test_lock_only_event_loop_and_shutdown();
    test_live_compositor_readonly_probe();

    printf("test_wayland_session_lock: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
