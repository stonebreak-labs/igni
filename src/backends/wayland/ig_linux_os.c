#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "ig_linux_os.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ==================== Minimal ABI-Stable libdbus-1 Definitions ====================
 * Runtime-loaded via dlopen("libdbus-1.so.3"): ZERO hard link dependency, ZERO header
 * dependency on libdbus-1-dev, cleanly degrades in headless/CI containers.
 */

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage    DBusMessage;
typedef uint32_t              ig_dbus_bool_t;

typedef struct {
    uint64_t opaque[16]; /* >= sizeof(DBusMessageIter) on 32-bit & 64-bit */
} ig_dbus_iter_t;

enum {
    IG_DBUS_BUS_SESSION = 0,
    IG_DBUS_TYPE_INVALID     = '\0',
    IG_DBUS_TYPE_BYTE        = 'y',
    IG_DBUS_TYPE_BOOLEAN     = 'b',
    IG_DBUS_TYPE_INT32       = 'i',
    IG_DBUS_TYPE_UINT32      = 'u',
    IG_DBUS_TYPE_STRING      = 's',
    IG_DBUS_TYPE_OBJECT_PATH = 'o',
    IG_DBUS_TYPE_ARRAY       = 'a',
    IG_DBUS_TYPE_VARIANT     = 'v',
    IG_DBUS_TYPE_STRUCT      = 'r',
    IG_DBUS_TYPE_DICT_ENTRY  = 'e',

    IG_DBUS_HANDLER_HANDLED         = 0,
    IG_DBUS_HANDLER_NOT_YET_HANDLED = 1,

    IG_DBUS_DISPATCH_DATA_REMAINS = 0
};

typedef int (*ig_dbus_filter_fn)(DBusConnection *conn, DBusMessage *msg, void *ud);

typedef struct {
    void *dl;
    DBusConnection *(*bus_get_private)(int type, void *err);
    const char     *(*bus_get_unique_name)(DBusConnection *conn);
    void            (*bus_add_match)(DBusConnection *conn, const char *rule, void *err);
    void            (*bus_remove_match)(DBusConnection *conn, const char *rule, void *err);
    void            (*conn_set_exit_on_disconnect)(DBusConnection *conn, ig_dbus_bool_t exit_on_dc);
    ig_dbus_bool_t  (*conn_get_unix_fd)(DBusConnection *conn, int *fd);
    ig_dbus_bool_t  (*conn_add_filter)(DBusConnection *conn, ig_dbus_filter_fn fn, void *ud, void (*free_ud)(void *));
    void            (*conn_remove_filter)(DBusConnection *conn, ig_dbus_filter_fn fn, void *ud);
    ig_dbus_bool_t  (*conn_send)(DBusConnection *conn, DBusMessage *msg, uint32_t *serial);
    void            (*conn_flush)(DBusConnection *conn);
    ig_dbus_bool_t  (*conn_read_write)(DBusConnection *conn, int timeout_ms);
    int             (*conn_dispatch)(DBusConnection *conn);
    void            (*conn_close)(DBusConnection *conn);
    void            (*conn_unref)(DBusConnection *conn);

    DBusMessage    *(*msg_new_method_call)(const char *dest, const char *path,
                                           const char *iface, const char *method);
    DBusMessage    *(*msg_new_method_return)(DBusMessage *call);
    DBusMessage    *(*msg_new_signal)(const char *path, const char *iface, const char *name);
    void            (*msg_unref)(DBusMessage *msg);
    ig_dbus_bool_t  (*msg_is_signal)(DBusMessage *msg, const char *iface, const char *name);
    ig_dbus_bool_t  (*msg_is_method_call)(DBusMessage *msg, const char *iface, const char *name);
    const char     *(*msg_get_path)(DBusMessage *msg);

    void            (*iter_init_append)(DBusMessage *msg, ig_dbus_iter_t *iter);
    ig_dbus_bool_t  (*iter_append_basic)(ig_dbus_iter_t *iter, int type, const void *val);
    ig_dbus_bool_t  (*iter_open_container)(ig_dbus_iter_t *iter, int type,
                                           const char *sig, ig_dbus_iter_t *sub);
    ig_dbus_bool_t  (*iter_close_container)(ig_dbus_iter_t *iter, ig_dbus_iter_t *sub);
    ig_dbus_bool_t  (*iter_append_fixed_array)(ig_dbus_iter_t *iter, int elem_type,
                                               const void *val, int n_elements);

    ig_dbus_bool_t  (*iter_init)(DBusMessage *msg, ig_dbus_iter_t *iter);
    int             (*iter_get_arg_type)(ig_dbus_iter_t *iter);
    void            (*iter_get_basic)(ig_dbus_iter_t *iter, void *val);
    void            (*iter_recurse)(ig_dbus_iter_t *iter, ig_dbus_iter_t *sub);
    ig_dbus_bool_t  (*iter_next)(ig_dbus_iter_t *iter);
} ig_dbus_api_t;

/* ==================== Linux OS State ==================== */

#define IG_LINUX_MAX_FILE_REQS 8u
#define IG_LINUX_MAX_TRAYS     8u
#define IG_LINUX_MAX_TRAY_ITEMS 64u

typedef struct {
    bool              active;
    char              req_path[256];
    char              match_rule[384];
    ig_file_dialog_cb cb;
    void             *ud;
} ig_linux_file_req_t;

typedef struct {
    uint32_t id;
    char     label[128];
    bool     disabled;
    bool     checked;
    bool     is_check;
    bool     separator;
} ig_linux_tray_item_t;

typedef struct {
    bool                 active;
    uint16_t             generation;
    uint32_t             revision;
    char                 obj_path[64];
    char                 menu_path[64];
    char                 id[96];
    char                 title[128];
    char                 tooltip[256];
    char                 icon_name[128];
    uint8_t             *icon_argb; /* network-byte-order ARGB32 */
    uint32_t             icon_w;
    uint32_t             icon_h;
    ig_linux_tray_item_t items[IG_LINUX_MAX_TRAY_ITEMS];
    uint32_t             item_count;
    ig_tray_cb           on_activate;
    void                *ud;
} ig_linux_tray_slot_t;

struct ig_linux_os {
    ig_wl_backend_t     *be;
    char                 app_name[65];
    ig_dbus_api_t        dbus;
    bool                 dbus_probed;
    bool                 dbus_ready;
    DBusConnection      *conn;
    int                  dbus_fd;
    uint32_t             req_seq;
    ig_linux_file_req_t  file_reqs[IG_LINUX_MAX_FILE_REQS];
    ig_linux_tray_slot_t trays[IG_LINUX_MAX_TRAYS];
};

static bool linux_dbus_load_api(ig_dbus_api_t *d) {
    void *dl = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL);
    if (!dl) dl = dlopen("libdbus-1.so", RTLD_LAZY | RTLD_LOCAL);
    if (!dl) return false;

    static const struct { const char *name; size_t off; } k_syms[] = {
        { "dbus_bus_get_private", offsetof(ig_dbus_api_t, bus_get_private) },
        { "dbus_bus_get_unique_name", offsetof(ig_dbus_api_t, bus_get_unique_name) },
        { "dbus_bus_add_match", offsetof(ig_dbus_api_t, bus_add_match) },
        { "dbus_bus_remove_match", offsetof(ig_dbus_api_t, bus_remove_match) },
        { "dbus_connection_set_exit_on_disconnect", offsetof(ig_dbus_api_t, conn_set_exit_on_disconnect) },
        { "dbus_connection_get_unix_fd", offsetof(ig_dbus_api_t, conn_get_unix_fd) },
        { "dbus_connection_add_filter", offsetof(ig_dbus_api_t, conn_add_filter) },
        { "dbus_connection_remove_filter", offsetof(ig_dbus_api_t, conn_remove_filter) },
        { "dbus_connection_send", offsetof(ig_dbus_api_t, conn_send) },
        { "dbus_connection_flush", offsetof(ig_dbus_api_t, conn_flush) },
        { "dbus_connection_read_write", offsetof(ig_dbus_api_t, conn_read_write) },
        { "dbus_connection_dispatch", offsetof(ig_dbus_api_t, conn_dispatch) },
        { "dbus_connection_close", offsetof(ig_dbus_api_t, conn_close) },
        { "dbus_connection_unref", offsetof(ig_dbus_api_t, conn_unref) },
        { "dbus_message_new_method_call", offsetof(ig_dbus_api_t, msg_new_method_call) },
        { "dbus_message_new_method_return", offsetof(ig_dbus_api_t, msg_new_method_return) },
        { "dbus_message_new_signal", offsetof(ig_dbus_api_t, msg_new_signal) },
        { "dbus_message_unref", offsetof(ig_dbus_api_t, msg_unref) },
        { "dbus_message_is_signal", offsetof(ig_dbus_api_t, msg_is_signal) },
        { "dbus_message_is_method_call", offsetof(ig_dbus_api_t, msg_is_method_call) },
        { "dbus_message_get_path", offsetof(ig_dbus_api_t, msg_get_path) },
        { "dbus_message_iter_init_append", offsetof(ig_dbus_api_t, iter_init_append) },
        { "dbus_message_iter_append_basic", offsetof(ig_dbus_api_t, iter_append_basic) },
        { "dbus_message_iter_open_container", offsetof(ig_dbus_api_t, iter_open_container) },
        { "dbus_message_iter_close_container", offsetof(ig_dbus_api_t, iter_close_container) },
        { "dbus_message_iter_append_fixed_array", offsetof(ig_dbus_api_t, iter_append_fixed_array) },
        { "dbus_message_iter_init", offsetof(ig_dbus_api_t, iter_init) },
        { "dbus_message_iter_get_arg_type", offsetof(ig_dbus_api_t, iter_get_arg_type) },
        { "dbus_message_iter_get_basic", offsetof(ig_dbus_api_t, iter_get_basic) },
        { "dbus_message_iter_recurse", offsetof(ig_dbus_api_t, iter_recurse) },
        { "dbus_message_iter_next", offsetof(ig_dbus_api_t, iter_next) },
    };
    for (size_t i = 0u; i < sizeof(k_syms) / sizeof(k_syms[0]); i++) {
        void *sym = dlsym(dl, k_syms[i].name);
        if (!sym) {
            dlclose(dl);
            memset(d, 0, sizeof(*d));
            return false;
        }
        memcpy((uint8_t *)d + k_syms[i].off, &sym, sizeof(sym));
    }
    d->dl = dl;
    return true;
}

/* ==================== D-Bus Dict / Variant Append Helpers ==================== */

static void dbus_append_var_basic(const ig_dbus_api_t *d, ig_dbus_iter_t *iter,
                                  int type, const char *sig, const void *val) {
    ig_dbus_iter_t var;
    if (d->iter_open_container(iter, IG_DBUS_TYPE_VARIANT, sig, &var)) {
        d->iter_append_basic(&var, type, val);
        d->iter_close_container(iter, &var);
    }
}

static void dbus_append_dict_basic(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                   const char *key, int type, const char *sig, const void *val) {
    ig_dbus_iter_t entry;
    if (!d->iter_open_container(dict, IG_DBUS_TYPE_DICT_ENTRY, NULL, &entry)) return;
    d->iter_append_basic(&entry, IG_DBUS_TYPE_STRING, &key);
    dbus_append_var_basic(d, &entry, type, sig, val);
    d->iter_close_container(dict, &entry);
}

static void dbus_append_dict_str(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                 const char *key, const char *val) {
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_STRING, "s", &val);
}

static void dbus_append_dict_bool(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                  const char *key, bool val) {
    ig_dbus_bool_t b = val ? 1u : 0u;
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_BOOLEAN, "b", &b);
}

static void dbus_append_dict_i32(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                 const char *key, int32_t val) {
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_INT32, "i", &val);
}

static void dbus_append_dict_u32(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                 const char *key, uint32_t val) {
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_UINT32, "u", &val);
}

static void dbus_append_dict_byte(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                  const char *key, uint8_t val) {
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_BYTE, "y", &val);
}

static void dbus_append_dict_objpath(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                     const char *key, const char *path) {
    dbus_append_dict_basic(d, dict, key, IG_DBUS_TYPE_OBJECT_PATH, "o", &path);
}

static void dbus_append_icon_pixmap_array(const ig_dbus_api_t *d, ig_dbus_iter_t *iter,
                                          const ig_linux_tray_slot_t *t) {
    ig_dbus_iter_t arr;
    if (!d->iter_open_container(iter, IG_DBUS_TYPE_ARRAY, "(iiay)", &arr)) return;
    if (t && t->icon_argb && t->icon_w > 0u && t->icon_h > 0u) {
        ig_dbus_iter_t st, bytes;
        int32_t w = (int32_t)t->icon_w;
        int32_t h = (int32_t)t->icon_h;
        if (d->iter_open_container(&arr, IG_DBUS_TYPE_STRUCT, NULL, &st)) {
            d->iter_append_basic(&st, IG_DBUS_TYPE_INT32, &w);
            d->iter_append_basic(&st, IG_DBUS_TYPE_INT32, &h);
            if (d->iter_open_container(&st, IG_DBUS_TYPE_ARRAY, "y", &bytes)) {
                const uint8_t *p = t->icon_argb;
                int nbytes = (int)(t->icon_w * t->icon_h * 4u);
                d->iter_append_fixed_array(&bytes, IG_DBUS_TYPE_BYTE, &p, nbytes);
                d->iter_close_container(&st, &bytes);
            }
            d->iter_close_container(&arr, &st);
        }
    }
    d->iter_close_container(iter, &arr);
}

static void dbus_append_tooltip_struct(const ig_dbus_api_t *d, ig_dbus_iter_t *iter,
                                       const ig_linux_tray_slot_t *t) {
    ig_dbus_iter_t st;
    if (!d->iter_open_container(iter, IG_DBUS_TYPE_STRUCT, NULL, &st)) return;
    const char *icon = (t && t->icon_name[0]) ? t->icon_name : "";
    const char *title = (t && t->title[0]) ? t->title : "";
    const char *desc  = (t && t->tooltip[0]) ? t->tooltip : "";
    d->iter_append_basic(&st, IG_DBUS_TYPE_STRING, &icon);
    dbus_append_icon_pixmap_array(d, &st, NULL);
    d->iter_append_basic(&st, IG_DBUS_TYPE_STRING, &title);
    d->iter_append_basic(&st, IG_DBUS_TYPE_STRING, &desc);
    d->iter_close_container(iter, &st);
}

/* ==================== D-Bus Incoming Filter (Portal + Tray + DBusMenu) ==================== */

static void handle_portal_response(ig_linux_os_t *os, DBusMessage *msg) {
    const ig_dbus_api_t *d = &os->dbus;
    const char *path = d->msg_get_path(msg);
    if (!path) return;

    ig_linux_file_req_t *req = NULL;
    for (uint32_t i = 0u; i < IG_LINUX_MAX_FILE_REQS; i++) {
        if (os->file_reqs[i].active && strcmp(os->file_reqs[i].req_path, path) == 0) {
            req = &os->file_reqs[i];
            break;
        }
    }
    if (!req) return;

    ig_file_dialog_cb cb = req->cb;
    void *cb_ud = req->ud;
    if (req->match_rule[0]) {
        d->bus_remove_match(os->conn, req->match_rule, NULL);
    }
    memset(req, 0, sizeof(*req));

    ig_dbus_iter_t it;
    uint32_t response = 1u;
    ig_str_buf_t uri_blob;
    ig_str_buf_init(&uri_blob, ig_alloc_default());

    if (d->iter_init(msg, &it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_UINT32) {
        d->iter_get_basic(&it, &response);
        if (response == 0u && d->iter_next(&it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_ARRAY) {
            ig_dbus_iter_t dict;
            d->iter_recurse(&it, &dict);
            while (d->iter_get_arg_type(&dict) == IG_DBUS_TYPE_DICT_ENTRY) {
                ig_dbus_iter_t entry;
                d->iter_recurse(&dict, &entry);
                if (d->iter_get_arg_type(&entry) == IG_DBUS_TYPE_STRING) {
                    const char *k = NULL;
                    d->iter_get_basic(&entry, &k);
                    if (k && strcmp(k, "uris") == 0 && d->iter_next(&entry) &&
                        d->iter_get_arg_type(&entry) == IG_DBUS_TYPE_VARIANT) {
                        ig_dbus_iter_t var;
                        d->iter_recurse(&entry, &var);
                        if (d->iter_get_arg_type(&var) == IG_DBUS_TYPE_ARRAY) {
                            ig_dbus_iter_t arr;
                            d->iter_recurse(&var, &arr);
                            while (d->iter_get_arg_type(&arr) == IG_DBUS_TYPE_STRING) {
                                const char *u = NULL;
                                d->iter_get_basic(&arr, &u);
                                if (u && u[0]) {
                                    (void)ig_str_buf_append(&uri_blob, u, strlen(u));
                                    (void)ig_str_buf_append(&uri_blob, "\n", 1u);
                                }
                                if (!d->iter_next(&arr)) break;
                            }
                        }
                    }
                }
                if (!d->iter_next(&dict)) break;
            }
        }
    }

    char **paths = NULL;
    uint32_t count = 0u;
    if (response == 0u && uri_blob.data && uri_blob.len > 0u) {
        count = ig_uri_list_parse(uri_blob.data, uri_blob.len, &paths, NULL);
    }

    if (cb && os->be && os->be->ctx) {
        ig_file_dialog_result_t res;
        res.cancelled = (response != 0u) || (count == 0u);
        res.paths     = (const char *const *)paths;
        res.count     = res.cancelled ? 0u : count;
        cb(os->be->ctx, &res, cb_ud);
    }

    ig_uri_list_free(paths, count, NULL);
    ig_str_buf_free(&uri_blob);
}

static ig_linux_tray_slot_t *find_tray_by_path(ig_linux_os_t *os, const char *path, bool *is_menu) {
    if (!path) return NULL;
    for (uint32_t i = 0u; i < IG_LINUX_MAX_TRAYS; i++) {
        if (!os->trays[i].active) continue;
        if (strcmp(os->trays[i].obj_path, path) == 0) {
            if (is_menu) *is_menu = false;
            return &os->trays[i];
        }
        if (strcmp(os->trays[i].menu_path, path) == 0) {
            if (is_menu) *is_menu = true;
            return &os->trays[i];
        }
    }
    return NULL;
}

static void dbus_append_tray_prop(const ig_dbus_api_t *d, ig_dbus_iter_t *iter,
                                  const ig_linux_tray_slot_t *t, const char *prop) {
    ig_dbus_iter_t var;
    const char *sval = NULL;
    if (strcmp(prop, "Category") == 0)      sval = "ApplicationStatus";
    else if (strcmp(prop, "Id") == 0)       sval = t->id;
    else if (strcmp(prop, "Title") == 0)    sval = t->title;
    else if (strcmp(prop, "Status") == 0)   sval = "Active";
    else if (strcmp(prop, "IconName") == 0) sval = t->icon_name;
    if (sval) {
        dbus_append_var_basic(d, iter, IG_DBUS_TYPE_STRING, "s", &sval);
        return;
    }
    if (strcmp(prop, "IconPixmap") == 0) {
        if (d->iter_open_container(iter, IG_DBUS_TYPE_VARIANT, "a(iiay)", &var)) {
            dbus_append_icon_pixmap_array(d, &var, t);
            d->iter_close_container(iter, &var);
        }
    } else if (strcmp(prop, "ToolTip") == 0) {
        if (d->iter_open_container(iter, IG_DBUS_TYPE_VARIANT, "(sa(iiay)ss)", &var)) {
            dbus_append_tooltip_struct(d, &var, t);
            d->iter_close_container(iter, &var);
        }
    } else if (strcmp(prop, "Menu") == 0) {
        const char *v = t->menu_path;
        dbus_append_var_basic(d, iter, IG_DBUS_TYPE_OBJECT_PATH, "o", &v);
    } else if (strcmp(prop, "ItemIsMenu") == 0) {
        ig_dbus_bool_t b = 0u;
        dbus_append_var_basic(d, iter, IG_DBUS_TYPE_BOOLEAN, "b", &b);
    } else if (strcmp(prop, "WindowId") == 0) {
        uint32_t wid = 0u;
        dbus_append_var_basic(d, iter, IG_DBUS_TYPE_UINT32, "u", &wid);
    } else {
        const char *v = "";
        dbus_append_var_basic(d, iter, IG_DBUS_TYPE_STRING, "s", &v);
    }
}

static int handle_tray_message(ig_linux_os_t *os, DBusMessage *msg) {
    const ig_dbus_api_t *d = &os->dbus;
    const char *path = d->msg_get_path(msg);
    bool is_menu = false;
    ig_linux_tray_slot_t *t = find_tray_by_path(os, path, &is_menu);
    if (!t) return IG_DBUS_HANDLER_NOT_YET_HANDLED;

    uint32_t slot_idx = (uint32_t)(t - os->trays);
    ig_tray_t tray_h = { ((uint32_t)t->generation << 20) | (slot_idx + 1u) };

    if (!is_menu && d->msg_is_method_call(msg, "org.kde.StatusNotifierItem", "Activate")) {
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) { d->conn_send(os->conn, rep, NULL); d->msg_unref(rep); }
        if (t->on_activate && os->be && os->be->ctx) {
            t->on_activate(os->be->ctx, tray_h, 0u, t->ud);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (!is_menu && (d->msg_is_method_call(msg, "org.kde.StatusNotifierItem", "SecondaryActivate") ||
                     d->msg_is_method_call(msg, "org.kde.StatusNotifierItem", "ContextMenu") ||
                     d->msg_is_method_call(msg, "org.kde.StatusNotifierItem", "Scroll"))) {
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) { d->conn_send(os->conn, rep, NULL); d->msg_unref(rep); }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (d->msg_is_method_call(msg, "org.freedesktop.DBus.Properties", "Get")) {
        ig_dbus_iter_t it;
        const char *iface = NULL, *prop = NULL;
        if (d->iter_init(msg, &it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_STRING) {
            d->iter_get_basic(&it, &iface);
            if (d->iter_next(&it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_STRING) {
                d->iter_get_basic(&it, &prop);
            }
        }
        DBusMessage *rep = prop ? d->msg_new_method_return(msg) : NULL;
        if (rep) {
            ig_dbus_iter_t out;
            d->iter_init_append(rep, &out);
            if (is_menu) {
                ig_dbus_iter_t var;
                if (strcmp(prop, "Version") == 0) {
                    uint32_t ver = 3u;
                    if (d->iter_open_container(&out, IG_DBUS_TYPE_VARIANT, "u", &var)) {
                        d->iter_append_basic(&var, IG_DBUS_TYPE_UINT32, &ver);
                        d->iter_close_container(&out, &var);
                    }
                } else {
                    const char *s = (strcmp(prop, "Status") == 0) ? "normal" : "ltr";
                    if (d->iter_open_container(&out, IG_DBUS_TYPE_VARIANT, "s", &var)) {
                        d->iter_append_basic(&var, IG_DBUS_TYPE_STRING, &s);
                        d->iter_close_container(&out, &var);
                    }
                }
            } else {
                dbus_append_tray_prop(d, &out, t, prop);
            }
            d->conn_send(os->conn, rep, NULL);
            d->msg_unref(rep);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (d->msg_is_method_call(msg, "org.freedesktop.DBus.Properties", "GetAll")) {
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) {
            ig_dbus_iter_t out, dict;
            d->iter_init_append(rep, &out);
            if (d->iter_open_container(&out, IG_DBUS_TYPE_ARRAY, "{sv}", &dict)) {
                if (is_menu) {
                    dbus_append_dict_u32(d, &dict, "Version", 3u);
                    dbus_append_dict_str(d, &dict, "Status", "normal");
                    dbus_append_dict_str(d, &dict, "TextDirection", "ltr");
                } else {
                    dbus_append_dict_str(d, &dict, "Category", "ApplicationStatus");
                    dbus_append_dict_str(d, &dict, "Id", t->id);
                    dbus_append_dict_str(d, &dict, "Title", t->title);
                    dbus_append_dict_str(d, &dict, "Status", "Active");
                    dbus_append_dict_str(d, &dict, "IconName", t->icon_name);
                    dbus_append_dict_objpath(d, &dict, "Menu", t->menu_path);
                    dbus_append_dict_bool(d, &dict, "ItemIsMenu", false);
                    dbus_append_dict_u32(d, &dict, "WindowId", 0u);
                    /* IconPixmap */
                    ig_dbus_iter_t pe, pv;
                    const char *pk = "IconPixmap";
                    if (d->iter_open_container(&dict, IG_DBUS_TYPE_DICT_ENTRY, NULL, &pe)) {
                        d->iter_append_basic(&pe, IG_DBUS_TYPE_STRING, &pk);
                        if (d->iter_open_container(&pe, IG_DBUS_TYPE_VARIANT, "a(iiay)", &pv)) {
                            dbus_append_icon_pixmap_array(d, &pv, t);
                            d->iter_close_container(&pe, &pv);
                        }
                        d->iter_close_container(&dict, &pe);
                    }
                    /* ToolTip */
                    ig_dbus_iter_t te, tv;
                    const char *tk = "ToolTip";
                    if (d->iter_open_container(&dict, IG_DBUS_TYPE_DICT_ENTRY, NULL, &te)) {
                        d->iter_append_basic(&te, IG_DBUS_TYPE_STRING, &tk);
                        if (d->iter_open_container(&te, IG_DBUS_TYPE_VARIANT, "(sa(iiay)ss)", &tv)) {
                            dbus_append_tooltip_struct(d, &tv, t);
                            d->iter_close_container(&te, &tv);
                        }
                        d->iter_close_container(&dict, &te);
                    }
                }
                d->iter_close_container(&out, &dict);
            }
            d->conn_send(os->conn, rep, NULL);
            d->msg_unref(rep);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (is_menu && d->msg_is_method_call(msg, "com.canonical.dbusmenu", "GetLayout")) {
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) {
            ig_dbus_iter_t out, root_st, root_props, children;
            d->iter_init_append(rep, &out);
            d->iter_append_basic(&out, IG_DBUS_TYPE_UINT32, &t->revision);
            if (d->iter_open_container(&out, IG_DBUS_TYPE_STRUCT, NULL, &root_st)) {
                int32_t root_id = 0;
                d->iter_append_basic(&root_st, IG_DBUS_TYPE_INT32, &root_id);
                if (d->iter_open_container(&root_st, IG_DBUS_TYPE_ARRAY, "{sv}", &root_props)) {
                    dbus_append_dict_str(d, &root_props, "children-display", "submenu");
                    d->iter_close_container(&root_st, &root_props);
                }
                if (d->iter_open_container(&root_st, IG_DBUS_TYPE_ARRAY, "v", &children)) {
                    for (uint32_t i = 0u; i < t->item_count; i++) {
                        const ig_linux_tray_item_t *mi = &t->items[i];
                        ig_dbus_iter_t cv, cst, cprops, csub;
                        if (d->iter_open_container(&children, IG_DBUS_TYPE_VARIANT, "(ia{sv}av)", &cv)) {
                            if (d->iter_open_container(&cv, IG_DBUS_TYPE_STRUCT, NULL, &cst)) {
                                int32_t cid = (int32_t)(mi->id ? mi->id : (10000u + i));
                                d->iter_append_basic(&cst, IG_DBUS_TYPE_INT32, &cid);
                                if (d->iter_open_container(&cst, IG_DBUS_TYPE_ARRAY, "{sv}", &cprops)) {
                                    if (mi->separator) {
                                        dbus_append_dict_str(d, &cprops, "type", "separator");
                                    } else {
                                        dbus_append_dict_str(d, &cprops, "label", mi->label);
                                        dbus_append_dict_bool(d, &cprops, "enabled", !mi->disabled);
                                        if (mi->is_check) {
                                            dbus_append_dict_str(d, &cprops, "toggle-type", "checkmark");
                                            dbus_append_dict_i32(d, &cprops, "toggle-state", mi->checked ? 1 : 0);
                                        }
                                    }
                                    d->iter_close_container(&cst, &cprops);
                                }
                                if (d->iter_open_container(&cst, IG_DBUS_TYPE_ARRAY, "v", &csub)) {
                                    d->iter_close_container(&cst, &csub);
                                }
                                d->iter_close_container(&cv, &cst);
                            }
                            d->iter_close_container(&children, &cv);
                        }
                    }
                    d->iter_close_container(&root_st, &children);
                }
                d->iter_close_container(&out, &root_st);
            }
            d->conn_send(os->conn, rep, NULL);
            d->msg_unref(rep);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (is_menu && d->msg_is_method_call(msg, "com.canonical.dbusmenu", "Event")) {
        ig_dbus_iter_t it;
        int32_t item_id = 0;
        const char *ev_id = NULL;
        if (d->iter_init(msg, &it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_INT32) {
            d->iter_get_basic(&it, &item_id);
            if (d->iter_next(&it) && d->iter_get_arg_type(&it) == IG_DBUS_TYPE_STRING) {
                d->iter_get_basic(&it, &ev_id);
            }
        }
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) { d->conn_send(os->conn, rep, NULL); d->msg_unref(rep); }
        if (ev_id && strcmp(ev_id, "clicked") == 0 && item_id > 0 &&
            t->on_activate && os->be && os->be->ctx) {
            t->on_activate(os->be->ctx, tray_h, (uint32_t)item_id, t->ud);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    if (is_menu && d->msg_is_method_call(msg, "com.canonical.dbusmenu", "AboutToShow")) {
        DBusMessage *rep = d->msg_new_method_return(msg);
        if (rep) {
            ig_dbus_iter_t out;
            ig_dbus_bool_t need = 0u;
            d->iter_init_append(rep, &out);
            d->iter_append_basic(&out, IG_DBUS_TYPE_BOOLEAN, &need);
            d->conn_send(os->conn, rep, NULL);
            d->msg_unref(rep);
        }
        return IG_DBUS_HANDLER_HANDLED;
    }

    return IG_DBUS_HANDLER_NOT_YET_HANDLED;
}

static int linux_dbus_filter(DBusConnection *conn, DBusMessage *msg, void *ud) {
    (void)conn;
    ig_linux_os_t *os = (ig_linux_os_t *)ud;
    if (!os || !msg) return IG_DBUS_HANDLER_NOT_YET_HANDLED;
    if (os->dbus.msg_is_signal(msg, "org.freedesktop.portal.Request", "Response")) {
        handle_portal_response(os, msg);
        return IG_DBUS_HANDLER_HANDLED;
    }
    return handle_tray_message(os, msg);
}

static void linux_dbus_fd_cb(int fd, short revents, void *ud) {
    (void)fd;
    (void)revents;
    ig_linux_os_t *os = (ig_linux_os_t *)ud;
    if (!os || !os->conn || !os->dbus_ready) return;
    os->dbus.conn_read_write(os->conn, 0);
    while (os->dbus.conn_dispatch(os->conn) == IG_DBUS_DISPATCH_DATA_REMAINS) {}
    os->dbus.conn_flush(os->conn);
}

static bool linux_dbus_ensure(ig_linux_os_t *os) {
    if (!os || !os->be || os->be->headless) return false;
    if (os->dbus_ready) return true;
    if (os->dbus_probed) return false;
    os->dbus_probed = true;

    const char *addr = getenv("DBUS_SESSION_BUS_ADDRESS");
    if (!addr || !addr[0]) {
        /* Still check default XDG_RUNTIME_DIR/bus */
        const char *xrd = getenv("XDG_RUNTIME_DIR");
        if (!xrd || !xrd[0]) return false;
        char bus_path[512];
        snprintf(bus_path, sizeof(bus_path), "%s/bus", xrd);
        struct stat st;
        if (stat(bus_path, &st) != 0) return false;
    }

    if (!linux_dbus_load_api(&os->dbus)) return false;

    os->conn = os->dbus.bus_get_private(IG_DBUS_BUS_SESSION, NULL);
    if (!os->conn) {
        dlclose(os->dbus.dl);
        memset(&os->dbus, 0, sizeof(os->dbus));
        return false;
    }
    os->dbus.conn_set_exit_on_disconnect(os->conn, 0u);
    os->dbus.conn_add_filter(os->conn, linux_dbus_filter, os, NULL);

    int fd = -1;
    if (os->dbus.conn_get_unix_fd(os->conn, &fd) && fd >= 0) {
        os->dbus_fd = fd;
        (void)ig_wl_backend_add_fd(os->be, fd, POLLIN, linux_dbus_fd_cb, os);
    }
    os->dbus_ready = true;
    return true;
}

/* ==================== Lifecycle ==================== */

ig_linux_os_t *ig_linux_os_create(ig_wl_backend_t *be, const char *app_name) {
    ig_linux_os_t *os = (ig_linux_os_t *)calloc(1u, sizeof(ig_linux_os_t));
    if (!os) return NULL;
    os->be      = be;
    os->dbus_fd = -1;
    (void)ig_prefs_sanitize_app_id(app_name ? app_name : "igni", os->app_name, sizeof(os->app_name));
    return os;
}

void ig_linux_os_destroy(ig_linux_os_t *os) {
    if (!os) return;
    for (uint32_t i = 0u; i < IG_LINUX_MAX_TRAYS; i++) {
        free(os->trays[i].icon_argb);
        os->trays[i].icon_argb = NULL;
    }
    if (os->dbus_ready && os->conn) {
        if (os->dbus_fd >= 0 && os->be) {
            ig_wl_backend_remove_fd(os->be, os->dbus_fd);
            os->dbus_fd = -1;
        }
        for (uint32_t i = 0u; i < IG_LINUX_MAX_FILE_REQS; i++) {
            if (os->file_reqs[i].active && os->file_reqs[i].match_rule[0]) {
                os->dbus.bus_remove_match(os->conn, os->file_reqs[i].match_rule, NULL);
            }
        }
        os->dbus.conn_remove_filter(os->conn, linux_dbus_filter, os);
        os->dbus.conn_close(os->conn);
        os->dbus.conn_unref(os->conn);
        os->conn = NULL;
    }
    if (os->dbus.dl) {
        dlclose(os->dbus.dl);
        os->dbus.dl = NULL;
    }
    free(os);
}

/* ==================== 1. xdg-desktop-portal FileChooser ==================== */

static void dbus_append_portal_filters(const ig_dbus_api_t *d, ig_dbus_iter_t *dict,
                                       const ig_file_filter_t *filters, uint32_t count) {
    if (!filters || count == 0u) return;
    ig_dbus_iter_t entry, var, farr;
    const char *key = "filters";
    if (!d->iter_open_container(dict, IG_DBUS_TYPE_DICT_ENTRY, NULL, &entry)) return;
    d->iter_append_basic(&entry, IG_DBUS_TYPE_STRING, &key);
    if (d->iter_open_container(&entry, IG_DBUS_TYPE_VARIANT, "a(sa(us))", &var)) {
        if (d->iter_open_container(&var, IG_DBUS_TYPE_ARRAY, "(sa(us))", &farr)) {
            for (uint32_t i = 0u; i < count; i++) {
                const char *label = (filters[i].label && filters[i].label[0]) ? filters[i].label : "Files";
                const char *exts  = filters[i].extensions;
                if (!exts || !exts[0]) continue;
                ig_dbus_iter_t fst, parr;
                if (!d->iter_open_container(&farr, IG_DBUS_TYPE_STRUCT, NULL, &fst)) continue;
                d->iter_append_basic(&fst, IG_DBUS_TYPE_STRING, &label);
                if (d->iter_open_container(&fst, IG_DBUS_TYPE_ARRAY, "(us)", &parr)) {
                    const char *p = exts;
                    while (*p) {
                        while (*p == ',' || *p == ' ' || *p == ';') p++;
                        if (!*p) break;
                        const char *tok_s = p;
                        while (*p && *p != ',' && *p != ';') p++;
                        size_t tlen = (size_t)(p - tok_s);
                        while (tlen > 0u && tok_s[tlen - 1u] == ' ') tlen--;
                        if (tlen == 0u || tlen >= 60u) continue;
                        char pat[72];
                        uint32_t kind = 0u; /* 0 = glob, 1 = MIME */
                        if (memchr(tok_s, '/', tlen) != NULL) {
                            kind = 1u;
                            memcpy(pat, tok_s, tlen);
                            pat[tlen] = '\0';
                        } else if (tok_s[0] == '*') {
                            memcpy(pat, tok_s, tlen);
                            pat[tlen] = '\0';
                        } else if (tok_s[0] == '.') {
                            pat[0] = '*';
                            memcpy(pat + 1u, tok_s, tlen);
                            pat[tlen + 1u] = '\0';
                        } else {
                            pat[0] = '*';
                            pat[1] = '.';
                            memcpy(pat + 2u, tok_s, tlen);
                            pat[tlen + 2u] = '\0';
                        }
                        ig_dbus_iter_t pst;
                        if (d->iter_open_container(&parr, IG_DBUS_TYPE_STRUCT, NULL, &pst)) {
                            const char *pat_p = pat;
                            d->iter_append_basic(&pst, IG_DBUS_TYPE_UINT32, &kind);
                            d->iter_append_basic(&pst, IG_DBUS_TYPE_STRING, &pat_p);
                            d->iter_close_container(&parr, &pst);
                        }
                    }
                    d->iter_close_container(&fst, &parr);
                }
                d->iter_close_container(&farr, &fst);
            }
            d->iter_close_container(&var, &farr);
        }
        d->iter_close_container(&entry, &var);
    }
    d->iter_close_container(dict, &entry);
}

static bool linux_file_dialog_common(void *ud, ig_win_t win, bool is_save,
                                     const ig_file_dialog_opts_t *opts,
                                     ig_file_dialog_cb cb, void *cb_ud) {
    (void)win;
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !be->linux_os || !cb) return false;
    ig_linux_os_t *os = be->linux_os;
    if (!linux_dbus_ensure(os)) return false;

    ig_linux_file_req_t *slot = NULL;
    for (uint32_t i = 0u; i < IG_LINUX_MAX_FILE_REQS; i++) {
        if (!os->file_reqs[i].active) {
            slot = &os->file_reqs[i];
            break;
        }
    }
    if (!slot) return false;

    const ig_dbus_api_t *d = &os->dbus;
    const char *uniq = d->bus_get_unique_name(os->conn);
    if (!uniq || !uniq[0]) return false;

    char sender_clean[96];
    size_t so = 0u;
    for (size_t i = 0u; uniq[i] != '\0' && so + 1u < sizeof(sender_clean); i++) {
        if (uniq[i] == ':') continue;
        sender_clean[so++] = (uniq[i] == '.') ? '_' : uniq[i];
    }
    sender_clean[so] = '\0';

    char token[64];
    char rpath[256];
    snprintf(token, sizeof(token), "igni_%u_%u", (unsigned)getpid(), ++os->req_seq);
    snprintf(rpath, sizeof(rpath),
             "/org/freedesktop/portal/desktop/request/%s/%s", sender_clean, token);
    memcpy(slot->req_path, rpath, sizeof(slot->req_path));
    snprintf(slot->match_rule, sizeof(slot->match_rule),
             "type='signal',interface='org.freedesktop.portal.Request',member='Response',path='%s'",
             rpath);
    slot->cb     = cb;
    slot->ud     = cb_ud;
    slot->active = true;

    d->bus_add_match(os->conn, slot->match_rule, NULL);

    DBusMessage *msg = d->msg_new_method_call(
        "org.freedesktop.portal.Desktop",
        "/org/freedesktop/portal/desktop",
        "org.freedesktop.portal.FileChooser",
        is_save ? "SaveFile" : "OpenFile");
    if (!msg) {
        d->bus_remove_match(os->conn, slot->match_rule, NULL);
        memset(slot, 0, sizeof(*slot));
        return false;
    }

    ig_dbus_iter_t it, dict;
    const char *parent_win = "";
    const char *title = (opts && opts->title && opts->title[0])
                      ? opts->title
                      : (is_save ? "Save File" : "Open File");
    d->iter_init_append(msg, &it);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &parent_win);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &title);
    if (d->iter_open_container(&it, IG_DBUS_TYPE_ARRAY, "{sv}", &dict)) {
        dbus_append_dict_str(d, &dict, "handle_token", token);
        if (!is_save && opts) {
            if (opts->multi_select) dbus_append_dict_bool(d, &dict, "multiple", true);
            if (opts->directories)  dbus_append_dict_bool(d, &dict, "directory", true);
        }
        if (is_save && opts && opts->default_name && opts->default_name[0]) {
            dbus_append_dict_str(d, &dict, "current_name", opts->default_name);
        }
        if (opts && opts->default_dir && opts->default_dir[0]) {
            ig_dbus_iter_t de, dv, da;
            const char *dk = "current_folder";
            if (d->iter_open_container(&dict, IG_DBUS_TYPE_DICT_ENTRY, NULL, &de)) {
                d->iter_append_basic(&de, IG_DBUS_TYPE_STRING, &dk);
                if (d->iter_open_container(&de, IG_DBUS_TYPE_VARIANT, "ay", &dv)) {
                    if (d->iter_open_container(&dv, IG_DBUS_TYPE_ARRAY, "y", &da)) {
                        const uint8_t *bp = (const uint8_t *)opts->default_dir;
                        int blen = (int)strlen(opts->default_dir) + 1;
                        d->iter_append_fixed_array(&da, IG_DBUS_TYPE_BYTE, &bp, blen);
                        d->iter_close_container(&dv, &da);
                    }
                    d->iter_close_container(&de, &dv);
                }
                d->iter_close_container(&dict, &de);
            }
        }
        if (opts && opts->filters && opts->filter_count > 0u) {
            dbus_append_portal_filters(d, &dict, opts->filters, opts->filter_count);
        }
        d->iter_close_container(&it, &dict);
    }

    ig_dbus_bool_t sent = d->conn_send(os->conn, msg, NULL);
    d->conn_flush(os->conn);
    d->msg_unref(msg);
    if (!sent) {
        d->bus_remove_match(os->conn, slot->match_rule, NULL);
        memset(slot, 0, sizeof(*slot));
        return false;
    }
    return true;
}

bool ig_linux_os_file_open(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                           ig_file_dialog_cb cb, void *cb_ud) {
    return linux_file_dialog_common(ud, win, false, opts, cb, cb_ud);
}

bool ig_linux_os_file_save(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                           ig_file_dialog_cb cb, void *cb_ud) {
    return linux_file_dialog_common(ud, win, true, opts, cb, cb_ud);
}

/* ==================== 2. org.freedesktop.Notifications ==================== */

bool ig_linux_os_notify(void *ud, const ig_notify_desc_t *desc) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !be->linux_os || !desc || !desc->title || !desc->title[0]) return false;
    ig_linux_os_t *os = be->linux_os;
    if (!linux_dbus_ensure(os)) return false;

    const ig_dbus_api_t *d = &os->dbus;
    DBusMessage *msg = d->msg_new_method_call(
        "org.freedesktop.Notifications",
        "/org/freedesktop/Notifications",
        "org.freedesktop.Notifications",
        "Notify");
    if (!msg) return false;

    ig_dbus_iter_t it, actions, hints;
    const char *app_name = os->app_name;
    uint32_t replaces_id = desc->replace_id;
    const char *icon     = (desc->icon_name && desc->icon_name[0]) ? desc->icon_name : "";
    const char *summary  = desc->title;
    const char *body     = desc->body ? desc->body : "";
    int32_t timeout_ms   = desc->timeout_ms > 0 ? desc->timeout_ms : -1;

    d->iter_init_append(msg, &it);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &app_name);
    d->iter_append_basic(&it, IG_DBUS_TYPE_UINT32, &replaces_id);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &icon);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &summary);
    d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &body);
    if (d->iter_open_container(&it, IG_DBUS_TYPE_ARRAY, "s", &actions)) {
        d->iter_close_container(&it, &actions);
    }
    if (d->iter_open_container(&it, IG_DBUS_TYPE_ARRAY, "{sv}", &hints)) {
        uint8_t urg = (uint8_t)desc->urgency;
        if (urg > 2u) urg = 1u;
        dbus_append_dict_byte(d, &hints, "urgency", urg);
        if (desc->tag && desc->tag[0]) {
            dbus_append_dict_str(d, &hints, "x-canonical-private-synchronous", desc->tag);
        }
        d->iter_close_container(&it, &hints);
    }
    d->iter_append_basic(&it, IG_DBUS_TYPE_INT32, &timeout_ms);

    ig_dbus_bool_t sent = d->conn_send(os->conn, msg, NULL);
    d->conn_flush(os->conn);
    d->msg_unref(msg);
    return sent != 0u;
}

/* ==================== 3. System Tray (StatusNotifierItem) ==================== */

static void tray_copy_desc(ig_linux_tray_slot_t *t, const ig_tray_desc_t *desc, const char *fallback_id) {
    snprintf(t->id, sizeof(t->id), "%s", (desc->id && desc->id[0]) ? desc->id : fallback_id);
    snprintf(t->title, sizeof(t->title), "%s", (desc->title && desc->title[0]) ? desc->title : t->id);
    snprintf(t->tooltip, sizeof(t->tooltip), "%s", desc->tooltip ? desc->tooltip : "");
    snprintf(t->icon_name, sizeof(t->icon_name), "%s", desc->icon_name ? desc->icon_name : "");

    free(t->icon_argb);
    t->icon_argb = NULL;
    t->icon_w    = 0u;
    t->icon_h    = 0u;
    if (desc->icon_rgba && desc->icon_w > 0u && desc->icon_h > 0u &&
        desc->icon_w <= 256u && desc->icon_h <= 256u) {
        size_t px_count = (size_t)desc->icon_w * (size_t)desc->icon_h;
        uint8_t *argb = (uint8_t *)malloc(px_count * 4u);
        if (argb) {
            for (size_t i = 0u; i < px_count; i++) {
                argb[i * 4u + 0u] = desc->icon_rgba[i * 4u + 3u]; /* A */
                argb[i * 4u + 1u] = desc->icon_rgba[i * 4u + 0u]; /* R */
                argb[i * 4u + 2u] = desc->icon_rgba[i * 4u + 1u]; /* G */
                argb[i * 4u + 3u] = desc->icon_rgba[i * 4u + 2u]; /* B */
            }
            t->icon_argb = argb;
            t->icon_w    = desc->icon_w;
            t->icon_h    = desc->icon_h;
        }
    }

    t->item_count = 0u;
    if (desc->items && desc->item_count > 0u) {
        uint32_t n = desc->item_count < IG_LINUX_MAX_TRAY_ITEMS
                   ? desc->item_count : IG_LINUX_MAX_TRAY_ITEMS;
        for (uint32_t i = 0u; i < n; i++) {
            ig_linux_tray_item_t *dst = &t->items[i];
            dst->id        = desc->items[i].id;
            dst->disabled  = desc->items[i].disabled;
            dst->checked   = desc->items[i].checked;
            dst->is_check  = desc->items[i].is_check;
            dst->separator = desc->items[i].separator || (desc->items[i].label == NULL);
            snprintf(dst->label, sizeof(dst->label), "%s",
                     desc->items[i].label ? desc->items[i].label : "");
        }
        t->item_count = n;
    }
    t->on_activate = desc->on_activate;
    t->ud          = desc->ud;
    t->revision++;
}

static ig_linux_tray_slot_t *resolve_tray_slot(ig_linux_os_t *os, ig_tray_t tray) {
    if (!os || tray.raw == 0u) return NULL;
    uint32_t idx = (tray.raw & 0xFFFFFu);
    uint16_t gen = (uint16_t)(tray.raw >> 20);
    if (idx == 0u || idx > IG_LINUX_MAX_TRAYS) return NULL;
    ig_linux_tray_slot_t *t = &os->trays[idx - 1u];
    if (!t->active || t->generation != gen) return NULL;
    return t;
}

ig_tray_t ig_linux_os_tray_create(void *ud, const ig_tray_desc_t *desc) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !be->linux_os || !desc) return IG_TRAY_NULL;
    ig_linux_os_t *os = be->linux_os;
    if (!linux_dbus_ensure(os)) return IG_TRAY_NULL;

    uint32_t slot_idx = IG_LINUX_MAX_TRAYS;
    for (uint32_t i = 0u; i < IG_LINUX_MAX_TRAYS; i++) {
        if (!os->trays[i].active) { slot_idx = i; break; }
    }
    if (slot_idx >= IG_LINUX_MAX_TRAYS) return IG_TRAY_NULL;

    ig_linux_tray_slot_t *t = &os->trays[slot_idx];
    uint16_t gen = (uint16_t)((t->generation + 1u) & 0x0FFFu);
    if (gen == 0u) gen = 1u;
    memset(t, 0, sizeof(*t));
    t->active     = true;
    t->generation = gen;
    if (slot_idx == 0u) {
        snprintf(t->obj_path, sizeof(t->obj_path), "/StatusNotifierItem");
        snprintf(t->menu_path, sizeof(t->menu_path), "/MenuBar");
    } else {
        snprintf(t->obj_path, sizeof(t->obj_path), "/StatusNotifierItem/%u", slot_idx);
        snprintf(t->menu_path, sizeof(t->menu_path), "/MenuBar/%u", slot_idx);
    }
    tray_copy_desc(t, desc, os->app_name);

    const ig_dbus_api_t *d = &os->dbus;
    DBusMessage *msg = d->msg_new_method_call(
        "org.kde.StatusNotifierWatcher",
        "/StatusNotifierWatcher",
        "org.kde.StatusNotifierWatcher",
        "RegisterStatusNotifierItem");
    if (msg) {
        ig_dbus_iter_t it;
        const char *p = t->obj_path;
        d->iter_init_append(msg, &it);
        d->iter_append_basic(&it, IG_DBUS_TYPE_STRING, &p);
        d->conn_send(os->conn, msg, NULL);
        d->conn_flush(os->conn);
        d->msg_unref(msg);
    }

    ig_tray_t handle = { ((uint32_t)gen << 20) | (slot_idx + 1u) };
    return handle;
}

bool ig_linux_os_tray_update(void *ud, ig_tray_t tray, const ig_tray_desc_t *desc) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !be->linux_os || !desc) return false;
    ig_linux_os_t *os = be->linux_os;
    ig_linux_tray_slot_t *t = resolve_tray_slot(os, tray);
    if (!t || !os->dbus_ready || !os->conn) return false;

    tray_copy_desc(t, desc, os->app_name);

    const ig_dbus_api_t *d = &os->dbus;
    static const char *const k_sigs[3] = { "NewTitle", "NewIcon", "NewToolTip" };
    for (uint32_t i = 0u; i < 3u; i++) {
        DBusMessage *sig = d->msg_new_signal(t->obj_path, "org.kde.StatusNotifierItem", k_sigs[i]);
        if (sig) { d->conn_send(os->conn, sig, NULL); d->msg_unref(sig); }
    }
    DBusMessage *msig = d->msg_new_signal(t->menu_path, "com.canonical.dbusmenu", "LayoutUpdated");
    if (msig) {
        ig_dbus_iter_t it;
        int32_t parent_id = 0;
        d->iter_init_append(msig, &it);
        d->iter_append_basic(&it, IG_DBUS_TYPE_UINT32, &t->revision);
        d->iter_append_basic(&it, IG_DBUS_TYPE_INT32, &parent_id);
        d->conn_send(os->conn, msig, NULL);
        d->msg_unref(msig);
    }
    d->conn_flush(os->conn);
    return true;
}

void ig_linux_os_tray_destroy(void *ud, ig_tray_t tray) {
    ig_wl_backend_t *be = (ig_wl_backend_t *)ud;
    if (!be || !be->linux_os) return;
    ig_linux_os_t *os = be->linux_os;
    ig_linux_tray_slot_t *t = resolve_tray_slot(os, tray);
    if (!t) return;
    uint16_t gen = t->generation;
    free(t->icon_argb);
    memset(t, 0, sizeof(*t));
    t->generation = gen;
}

/* ==================== 4. Atomic XDG_CONFIG_HOME Prefs Persistence ==================== */

static bool linux_prefs_resolve_paths(const char *app_id,
                                      char *base_dir, size_t base_cap,
                                      char *app_dir, size_t app_cap,
                                      char *file_path, size_t file_cap) {
    char clean_id[65];
    if (!ig_prefs_sanitize_app_id(app_id, clean_id, sizeof(clean_id))) return false;

    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && xdg[0] == '/') {
        int n = snprintf(base_dir, base_cap, "%s", xdg);
        if (n <= 0 || (size_t)n >= base_cap) return false;
    } else {
        const char *home = getenv("HOME");
        if (!home || home[0] != '/') return false;
        int n = snprintf(base_dir, base_cap, "%s/.config", home);
        if (n <= 0 || (size_t)n >= base_cap) return false;
    }

    int n1 = snprintf(app_dir, app_cap, "%s/%s", base_dir, clean_id);
    if (n1 <= 0 || (size_t)n1 >= app_cap) return false;
    int n2 = snprintf(file_path, file_cap, "%s/prefs.ini", app_dir);
    if (n2 <= 0 || (size_t)n2 >= file_cap) return false;
    return true;
}

static bool linux_mkdir_p(const char *path) {
    char tmp[1024];
    size_t len = strlen(path);
    if (len == 0u || len >= sizeof(tmp)) return false;
    memcpy(tmp, path, len + 1u);
    for (size_t i = 1u; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = '\0';
            if (mkdir(tmp, 0700) != 0 && errno != EEXIST) return false;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0700) != 0 && errno != EEXIST) return false;
    return true;
}

bool ig_linux_os_prefs_load(void *ud, const char *app_id, ig_str_buf_t *out_data) {
    (void)ud;
    if (!out_data) return false;
    char base_dir[512], app_dir[640], file_path[704];
    if (!linux_prefs_resolve_paths(app_id, base_dir, sizeof(base_dir),
                                   app_dir, sizeof(app_dir), file_path, sizeof(file_path))) {
        return false;
    }
    int fd = open(file_path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return false;
    }

    char buf[4096];
    size_t total = 0u;
    bool ok = true;
    for (;;) {
        ssize_t nr = read(fd, buf, sizeof(buf));
        if (nr > 0) {
            total += (size_t)nr;
            if (total > 4u * 1024u * 1024u) { ok = false; break; }
            if (!ig_str_buf_append(out_data, buf, (size_t)nr)) { ok = false; break; }
        } else if (nr == 0) {
            break;
        } else if (errno == EINTR) {
            continue;
        } else {
            ok = false;
            break;
        }
    }
    close(fd);
    return ok;
}

bool ig_linux_os_prefs_save(void *ud, const char *app_id, const char *data, size_t len) {
    (void)ud;
    if (!data && len > 0u) return false;
    static uint32_t s_tmp_seq = 0u;
    char base_dir[512], app_dir[640], file_path[704], tmp_path[768];
    if (!linux_prefs_resolve_paths(app_id, base_dir, sizeof(base_dir),
                                   app_dir, sizeof(app_dir), file_path, sizeof(file_path))) {
        return false;
    }
    if (!linux_mkdir_p(app_dir)) return false;

    int tn = snprintf(tmp_path, sizeof(tmp_path), "%s/.prefs.ini.tmp.%u.%u",
                      app_dir, (unsigned)getpid(), ++s_tmp_seq);
    if (tn <= 0 || (size_t)tn >= sizeof(tmp_path)) return false;

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return false;

    size_t off = 0u;
    bool ok = true;
    while (off < len) {
        ssize_t nw = write(fd, data + off, len - off);
        if (nw > 0) {
            off += (size_t)nw;
        } else if (nw < 0 && errno == EINTR) {
            continue;
        } else {
            ok = false;
            break;
        }
    }
    if (ok && fsync(fd) != 0) ok = false;
    if (close(fd) != 0) ok = false;

    if (!ok) {
        (void)unlink(tmp_path);
        return false;
    }
    if (rename(tmp_path, file_path) != 0) {
        (void)unlink(tmp_path);
        return false;
    }
    int dfd = open(app_dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dfd >= 0) {
        (void)fsync(dfd);
        close(dfd);
    }
    return true;
}

void ig_linux_os_fill_vtable(ig_backend_vtable_t *vt) {
    if (!vt) return;
    vt->file_open    = ig_linux_os_file_open;
    vt->file_save    = ig_linux_os_file_save;
    vt->os_notify    = ig_linux_os_notify;
    vt->tray_create  = ig_linux_os_tray_create;
    vt->tray_update  = ig_linux_os_tray_update;
    vt->tray_destroy = ig_linux_os_tray_destroy;
    vt->prefs_load   = ig_linux_os_prefs_load;
    vt->prefs_save   = ig_linux_os_prefs_save;
}
