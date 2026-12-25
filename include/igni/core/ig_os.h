#ifndef IGNI_OS_H
#define IGNI_OS_H

#include "ig_types.h"
#include "ig_event.h"
#include "ig_signal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Everyday Native OS Plumbing (Pure ISO C11) ====================
 * Opt-in cross-platform OS services living in `src/core/ig_os.c`, wired through optional
 * function pointers on `ig_backend_vtable_t`. Zero OS/POSIX/Wayland/D-Bus headers in core;
 * apps that never call these APIs dead-code-strip this entire subsystem to 0 bytes.
 */

/* Runtime capability bitmask returned by ig_os_capabilities() */
#define IG_OS_CAP_FILE_DIALOG (1u << 0)
#define IG_OS_CAP_FILE_DROP   (1u << 1)
#define IG_OS_CAP_WIN_CHROME  (1u << 2)
#define IG_OS_CAP_NOTIFY      (1u << 3)
#define IG_OS_CAP_TRAY        (1u << 4)
#define IG_OS_CAP_PREFS       (1u << 5)
#define IG_OS_CAP_OPEN_URL    (1u << 6)

uint32_t ig_os_capabilities(const ig_ctx_t *ctx);

/* ==================== 1. Async File Open / Save Dialogs ==================== */

typedef struct {
    const char *label;      /* Human-readable filter label, e.g. "C Source Files" */
    const char *extensions; /* Comma-separated extensions or MIME, e.g. "c,h" or ".png,.jpg" */
} ig_file_filter_t;

typedef struct {
    const char             *title;        /* Optional dialog title */
    const char             *default_name; /* Optional suggested filename (save) */
    const char             *default_dir;  /* Optional starting directory */
    const ig_file_filter_t *filters;      /* Optional filter array */
    uint32_t                filter_count;
    bool                    multi_select; /* Allow selecting multiple files (open) */
    bool                    directories;  /* Select directories instead of files (open) */
} ig_file_dialog_opts_t;

typedef struct {
    bool               cancelled; /* true when user cancelled or dismissed */
    const char *const *paths;     /* UTF-8 paths (or filenames on WASM); valid during callback */
    uint32_t           count;     /* 0 when cancelled */
} ig_file_dialog_result_t;

typedef void (*ig_file_dialog_cb)(ig_ctx_t *ctx, const ig_file_dialog_result_t *result, void *ud);

bool ig_os_file_open(ig_ctx_t *ctx, ig_win_t win, const ig_file_dialog_opts_t *opts,
                     ig_file_dialog_cb cb, void *ud);
bool ig_os_file_save(ig_ctx_t *ctx, ig_win_t win, const ig_file_dialog_opts_t *opts,
                     ig_file_dialog_cb cb, void *ud);

/* ==================== 2. External File Drag-and-Drop Helpers ==================== */

/* Convenience helper registering an IG_EV_FILE_DROP listener on `node` */
uint32_t ig_os_on_file_drop(ig_ctx_t *ctx, ig_node_t node, ig_ev_fn fn, void *ud);

/* Parse RFC 2483 `text/uri-list` payload (`file://` URIs with `%XX` decoding, `#` comments, CRLF).
 * Allocates an array of NUL-terminated UTF-8 paths via `alloc` (NULL = default allocator).
 * Free with ig_uri_list_free(). */
uint32_t ig_uri_list_parse(const char *uri_list, size_t len,
                           char ***out_paths, const ig_alloc_t *alloc);
void     ig_uri_list_free(char **paths, uint32_t count, const ig_alloc_t *alloc);

/* ==================== 3. Native SSD / Frameless CSD Window Chrome & State ==================== */

typedef enum {
    IG_WIN_DECORATION_AUTO      = 0, /* Compositor preference (SSD if supported, else CSD) */
    IG_WIN_DECORATION_SSD       = 1, /* Request server-side compositor decorations */
    IG_WIN_DECORATION_CSD       = 2, /* Request client-side decorations (custom titlebar) */
    IG_WIN_DECORATION_FRAMELESS = 3  /* Frameless / borderless window */
} ig_win_decoration_t;

/* Values intentionally match xdg_toplevel_resize_edge (1/2/4/5/6/8/9/10) */
typedef enum {
    IG_WIN_RESIZE_NONE         = 0,
    IG_WIN_RESIZE_TOP          = 1,
    IG_WIN_RESIZE_BOTTOM       = 2,
    IG_WIN_RESIZE_LEFT         = 4,
    IG_WIN_RESIZE_TOP_LEFT     = 5,
    IG_WIN_RESIZE_BOTTOM_LEFT  = 6,
    IG_WIN_RESIZE_RIGHT        = 8,
    IG_WIN_RESIZE_TOP_RIGHT    = 9,
    IG_WIN_RESIZE_BOTTOM_RIGHT = 10
} ig_win_resize_edge_t;

/* Bitmask synced between platform backend and core window state */
#define IG_WIN_STATE_MAXIMIZED  (1u << 0)
#define IG_WIN_STATE_FULLSCREEN (1u << 1)
#define IG_WIN_STATE_HAS_SSD    (1u << 2)
#define IG_WIN_STATE_CLOSE_REQ  (1u << 3)

bool                ig_win_set_decoration(ig_ctx_t *ctx, ig_win_t win, ig_win_decoration_t mode);
ig_win_decoration_t ig_win_get_decoration(const ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_begin_move(ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_begin_resize(ig_ctx_t *ctx, ig_win_t win, ig_win_resize_edge_t edge);
bool                ig_win_minimize(ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_set_maximized(ig_ctx_t *ctx, ig_win_t win, bool maximized);
bool                ig_win_toggle_maximize(ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_set_fullscreen(ig_ctx_t *ctx, ig_win_t win, bool fullscreen);
bool                ig_win_request_close(ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_is_maximized(const ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_is_fullscreen(const ig_ctx_t *ctx, ig_win_t win);
bool                ig_win_has_ssd(const ig_ctx_t *ctx, ig_win_t win);

/* Platform backend hook to mirror compositor/browser window state back into core */
void                ig_win_sync_os_state(ig_ctx_t *ctx, ig_win_t win, uint32_t state_mask);

/* ==================== 4. Desktop Notifications ==================== */

typedef enum {
    IG_NOTIFY_LOW      = 0,
    IG_NOTIFY_NORMAL   = 1,
    IG_NOTIFY_CRITICAL = 2
} ig_notify_urgency_t;

typedef struct {
    const char         *title;      /* Required summary / heading */
    const char         *body;       /* Optional body message */
    const char         *tag;        /* Optional tag for deduplication / replacement */
    const char         *icon_name;  /* Optional XDG icon name */
    ig_notify_urgency_t urgency;    /* LOW / NORMAL / CRITICAL */
    int32_t             timeout_ms; /* <= 0 = OS default, > 0 = expiry in ms */
    uint32_t            replace_id; /* Optional notification ID to replace */
} ig_notify_desc_t;

bool ig_os_notify(ig_ctx_t *ctx, const ig_notify_desc_t *desc);

/* ==================== 5. System Tray (StatusNotifierItem) ==================== */

typedef struct { uint32_t raw; } ig_tray_t;
#define IG_TRAY_NULL ((ig_tray_t){ 0u })

static inline bool ig_tray_is_null(ig_tray_t t) { return t.raw == 0u; }

typedef struct {
    uint32_t    id;        /* Non-zero item ID passed to callback (0 for separators) */
    const char *label;     /* UTF-8 menu label (NULL for separator) */
    bool        disabled;  /* false = enabled (zero-init default) */
    bool        checked;   /* Checkmark state when is_check == true */
    bool        is_check;  /* Toggleable check item */
    bool        separator; /* Visual separator row */
} ig_tray_item_t;

/* item_id == 0 means primary tray icon click/activate; > 0 means menu item clicked */
typedef void (*ig_tray_cb)(ig_ctx_t *ctx, ig_tray_t tray, uint32_t item_id, void *ud);

typedef struct {
    const char           *id;          /* Unique item ID, e.g. "com.stonebreak.app" */
    const char           *title;       /* Accessible title */
    const char           *tooltip;     /* Hover tooltip text */
    const char           *icon_name;   /* Freedesktop theme icon name (optional) */
    const uint8_t        *icon_rgba;   /* Optional RGBA8 pixel data (icon_w * icon_h * 4) */
    uint32_t              icon_w;
    uint32_t              icon_h;
    const ig_tray_item_t *items;       /* Optional popup menu items */
    uint32_t              item_count;
    ig_tray_cb            on_activate; /* Invoked on icon activate (0) or menu click (id) */
    void                 *ud;
} ig_tray_desc_t;

ig_tray_t ig_os_tray_create(ig_ctx_t *ctx, const ig_tray_desc_t *desc);
bool      ig_os_tray_update(ig_ctx_t *ctx, ig_tray_t tray, const ig_tray_desc_t *desc);
void      ig_os_tray_destroy(ig_ctx_t *ctx, ig_tray_t tray);

/* ==================== 6. Cross-Platform Persistent App Settings ==================== */

typedef struct ig_prefs ig_prefs_t;

ig_prefs_t *ig_prefs_open(ig_ctx_t *ctx, const char *app_id);
void        ig_prefs_close(ig_prefs_t *prefs);
bool        ig_prefs_flush(ig_prefs_t *prefs);

bool        ig_prefs_has(const ig_prefs_t *prefs, const char *key);
bool        ig_prefs_remove(ig_prefs_t *prefs, const char *key);
void        ig_prefs_clear(ig_prefs_t *prefs);
uint32_t    ig_prefs_count(const ig_prefs_t *prefs);

const char *ig_prefs_get_str(const ig_prefs_t *prefs, const char *key, const char *fallback);
int32_t     ig_prefs_get_i32(const ig_prefs_t *prefs, const char *key, int32_t fallback);
float       ig_prefs_get_f32(const ig_prefs_t *prefs, const char *key, float fallback);
bool        ig_prefs_get_bool(const ig_prefs_t *prefs, const char *key, bool fallback);

bool        ig_prefs_set_str(ig_prefs_t *prefs, const char *key, const char *val);
bool        ig_prefs_set_i32(ig_prefs_t *prefs, const char *key, int32_t val);
bool        ig_prefs_set_f32(ig_prefs_t *prefs, const char *key, float val);
bool        ig_prefs_set_bool(ig_prefs_t *prefs, const char *key, bool val);

/* Sanitize app_id for filesystem/localStorage namespaces (pure C11, strips traversal) */
bool        ig_prefs_sanitize_app_id(const char *app_id, char *out_buf, size_t out_cap);

/* 1-line bidirectional persistent preference signals (src/core/ig_psig.c; 0 B when unused).
 * Reads stored value from `prefs` if present (else `default_val`) and flushes updates ONLY
 * when the signal value actually changes from what is stored (zero redundant mount flush). */
ig_sig_bool_t ig_psig_bool(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, bool default_val);
ig_sig_i32_t  ig_psig_i32(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, int32_t default_val);
ig_sig_f32_t  ig_psig_f32(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, float default_val);
ig_sig_str_t  ig_psig_str(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, const char *default_val);

/* ==================== 7. External URL Open ==================== */

/* Strict external URL launch: validates http://, https://, or mailto: via ig_url_is_safe() */
bool ig_os_open_url(ig_ctx_t *ctx, const char *url);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_OS_H */
