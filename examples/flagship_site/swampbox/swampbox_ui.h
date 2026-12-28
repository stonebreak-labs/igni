#ifndef OGRE_SWAMPBOX_UI_H
#define OGRE_SWAMPBOX_UI_H

#include "swampbox_client.h"
#include <igni/igni.h>

typedef void (*sb_ui_cb_t)(void *ud);
typedef void (*sb_ui_hover_cb_t)(bool entered, void *ud);

void sb_ui_mount_bar(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent,
                     sb_client_t *c, sb_ui_cb_t on_toggle, sb_ui_hover_cb_t on_hover, void *on_ud);
void sb_ui_mount_hover(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent,
                       sb_client_t *c);
void sb_ui_mount_mini(ig_ctx_t *ctx, ig_win_t win, ig_node_t parent,
                      sb_client_t *c, sb_ui_cb_t on_close, void *on_ud);

#endif /* OGRE_SWAMPBOX_UI_H */
