#ifndef IGNI_LINUX_OS_H
#define IGNI_LINUX_OS_H

#include "../../igni.h"
#include "ig_wayland.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ig_linux_os ig_linux_os_t;

/* Lifecycle owned by ig_wl_backend_t (lazy D-Bus: 0 fds / 0 dlopen until OS service called) */
ig_linux_os_t *ig_linux_os_create(ig_wl_backend_t *be, const char *app_name);
void           ig_linux_os_destroy(ig_linux_os_t *os);

/* Attach Linux OS vtable callbacks onto ig_backend_vtable_t */
void ig_linux_os_fill_vtable(ig_backend_vtable_t *vt);

/* Standalone POSIX XDG_CONFIG_HOME atomic prefs backend helpers (also directly testable) */
bool ig_linux_os_prefs_load(void *ud, const char *app_id, ig_str_buf_t *out_data);
bool ig_linux_os_prefs_save(void *ud, const char *app_id, const char *data, size_t len);

/* Vtable callbacks routed from ig_wl_backend_t (ud = ig_wl_backend_t *) */
bool      ig_linux_os_file_open(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                                ig_file_dialog_cb cb, void *cb_ud);
bool      ig_linux_os_file_save(void *ud, ig_win_t win, const ig_file_dialog_opts_t *opts,
                                ig_file_dialog_cb cb, void *cb_ud);
bool      ig_linux_os_notify(void *ud, const ig_notify_desc_t *desc);
ig_tray_t ig_linux_os_tray_create(void *ud, const ig_tray_desc_t *desc);
bool      ig_linux_os_tray_update(void *ud, ig_tray_t tray, const ig_tray_desc_t *desc);
void      ig_linux_os_tray_destroy(void *ud, ig_tray_t tray);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_LINUX_OS_H */
