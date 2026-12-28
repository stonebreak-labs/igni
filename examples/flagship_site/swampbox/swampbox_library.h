#ifndef OGRE_SWAMPBOX_LIBRARY_H
#define OGRE_SWAMPBOX_LIBRARY_H

#include "swampbox_client.h"
#include "swampbox_drawers.h"
#include "swampbox_menus.h"
#include "swampbox_offline.h"
#include "swampbox_settings.h"
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

typedef struct { sb_client_t *c; sb_media_item_t item; } sb_item_ud_t;
typedef struct { sb_client_t *c; char id[64]; char title[96]; } sb_str_ud_t;
typedef struct { sb_client_t *c; char cid[64]; char kind[20]; char title[128]; char playlist_id[64]; int track_count; } sb_pl_off_ud_t;
typedef struct { sb_client_t *c; char playlist_id[64]; char vid[32]; char params[96]; char title[96]; } sb_pl_shuf_ud_t;

static const char *const k_sb_studio_tabs[7]   = { "Home", "Library", "Search", "Queue", "Lyrics", "History", "Settings" };
static const char *const k_sb_lib_tabs[5]      = { "Playlists", "Songs", "Albums", "Artists", "Offline" };
static const char *const k_sb_search_tabs[5]   = { "All", "Songs", "Albums", "Artists", "Playlists" };

/* ==================== Callbacks ==================== */

static void sb_lib_tab_cb(ig_ctx_t *ctx, int32_t idx, void *ud)  { (void)ctx; sb_client_set_studio_tab((sb_client_t *)ud, (int)idx); }
static void sb_lib_sec_cb(ig_ctx_t *ctx, int32_t idx, void *ud)  { (void)ctx; sb_client_set_lib_section((sb_client_t *)ud, (int)idx); }
static void sb_lib_sflt_cb(ig_ctx_t *ctx, int32_t idx, void *ud) { (void)ctx; sb_client_set_search_filter((sb_client_t *)ud, (int)idx); }
static void sb_lib_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    ig_resource_refetch(ctx, ((sb_client_t *)ud)->res_search);
}
static void sb_lib_back_mini(ig_ev_t *ev, void *ud) { (void)ev; sb_client_close_studio((sb_client_t *)ud); }
static void sb_lib_browse_back(ig_ev_t *ev, void *ud) { (void)ev; (void)sb_client_browse_pop((sb_client_t *)ud); }
static void sb_lib_item_click(ig_ev_t *ev, void *ud) { (void)ev; sb_item_ud_t *x = (sb_item_ud_t *)ud; if (x && x->c) sb_client_play_item(x->c, &x->item); }
static void sb_lib_item_next(ig_ev_t *ev, void *ud)  { (void)ev; sb_item_ud_t *x = (sb_item_ud_t *)ud; if (x && x->c && x->item.video_id[0]) sb_client_queue_play_next(x->c, x->item.video_id, x->item.title); }
static void sb_lib_item_queue(ig_ev_t *ev, void *ud) { (void)ev; sb_item_ud_t *x = (sb_item_ud_t *)ud; if (x && x->c) sb_client_queue_add(x->c, x->item.video_id, x->item.title); }
static void sb_lib_item_radio(ig_ev_t *ev, void *ud) { (void)ev; sb_item_ud_t *x = (sb_item_ud_t *)ud; if (x && x->c) { if (x->item.video_id[0]) sb_client_radio_video(x->c, x->item.video_id, x->item.title); else sb_client_radio(x->c); } }
static void sb_lib_pin_pl_ctx(ig_ev_t *ev, void *ud) {
    (void)ev; sb_pl_off_ud_t *x = (sb_pl_off_ud_t *)ud;
    if (!x || !x->c || !x->cid[0]) return;
    sb_client_pin_collection(x->c, x->cid, x->kind, x->title, x->playlist_id);
}
static void sb_lib_resync_pl_ctx(ig_ev_t *ev, void *ud) {
    (void)ev; sb_pl_off_ud_t *x = (sb_pl_off_ud_t *)ud;
    if (!x || !x->c || !x->cid[0]) return;
    const sb_offline_col_t *col = sb_client_find_offline_col(x->c, x->cid, x->playlist_id);
    if (col) sb_client_resync_collection(x->c, col->id, col->kind, col->title, col->playlist_id);
    else sb_client_resync_collection(x->c, x->cid, x->kind, x->title, x->playlist_id);
}
static void sb_lib_unpin_pl_ctx(ig_ev_t *ev, void *ud) {
    (void)ev; sb_pl_off_ud_t *x = (sb_pl_off_ud_t *)ud;
    if (!x || !x->c || !x->cid[0]) return;
    const sb_offline_col_t *col = sb_client_find_offline_col(x->c, x->cid, x->playlist_id);
    sb_client_unpin_collection(x->c, col ? col->id : x->cid, x->title);
}
static void sb_lib_shuf_pl_cb(ig_ev_t *ev, void *ud) {
    (void)ev; sb_pl_shuf_ud_t *x = (sb_pl_shuf_ud_t *)ud;
    if (x && x->c && x->playlist_id[0]) sb_client_shuffle_playlist(x->c, x->playlist_id, x->vid, x->params, x->title);
}
static void sb_lib_refresh_cb(ig_ev_t *ev, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (!ev || !c) return;
    if (c->lib_section == SB_LIB_OFFLINE) sb_client_refresh_offline(c);
    else if (c->res_library) ig_resource_refetch(ev->ctx, c->res_library);
}
static void sb_lib_hist_ref_cb(ig_ev_t *ev, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (ev && c && c->res_history) ig_resource_refetch(ev->ctx, c->res_history);
}
static void sb_lib_play_pl(ig_ev_t *ev, void *ud) { (void)ev; sb_str_ud_t *x = (sb_str_ud_t *)ud; if (x && x->c) { sb_client_play_video(x->c, NULL, x->id); sb_client_toast(x->c, x->title, IG_TONE_ACCENT); } }
static void sb_lib_prev_cb(ig_ev_t *ev, void *ud) { (void)ev; sb_client_transport((sb_client_t *)ud, "previous"); }
static void sb_lib_next_cb(ig_ev_t *ev, void *ud) { (void)ev; sb_client_transport((sb_client_t *)ud, "next"); }
static void sb_lib_seek_in(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_seek_ratio((sb_client_t *)u, v, false); }
static void sb_lib_seek_cm(ig_ctx_t *x, float v, void *u) { (void)x; sb_client_seek_ratio((sb_client_t *)u, v, true); }
static void sb_lib_search_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    sb_client_t *c = (sb_client_t *)ud;
    if (!c) return;
    const char *q = ig_get(ctx, c->sig_search_query);
    ig_set(ctx, c->sig_search_has_text, q && q[0] != '\0');
}
static void sb_lib_search_clear(ig_ev_t *ev, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    if (!ev || !ev->ctx || !c) return;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, c->sig_search_query, "");
        ig_set(ev->ctx, c->sig_search_has_text, false);
    }
}
static void sb_lib_chip_cb(ig_ev_t *ev, void *ud) {
    sb_str_ud_t *x = ud;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, x->c->sig_search_query, x->id);
        ig_set(ev->ctx, x->c->sig_search_has_text, true);
    }
    ig_resource_refetch(ev->ctx, x->c->res_search);
}

/* ==================== Layout-Matched Studio Loading Skeletons ==================== */

static void sb_mount_grid_loading(ig_ctx_t *ctx, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_resource_t *res = (c->studio_tab == SB_TAB_LIBRARY) ? c->res_library
                       : (c->studio_tab == SB_TAB_SEARCH ? c->res_search : c->res_home);
    ig_sig_t lsig = res ? ig_resource_loading_sig(res) : IG_SIG_NULL;
    bool list_mode = (c->studio_tab == SB_TAB_LIBRARY && c->lib_section == 1) ||
                     (c->studio_tab == SB_TAB_HISTORY);
    VIEW(ctx) {
        if (list_mode) {
            COL(.w = pct(100.0f), .gap = rem(0.35f), .pad = pad_xy_rem(0.15f, 0.25f)) {
                for (int i = 0; i < 6; i++) {
                    ROW(.w = pct(100.0f), .gap = rem(0.55f), .align_y = IG_CENTER, .pad = pad_xy_rem(0.45f, 0.26f)) {
                        SKELETON(.kind = IG_SKELETON_RECT, .w = rem(2.1f), .h = rem(2.1f), .radius_rem = 0.35f, .active_sig = lsig, .decorative = true);
                        COL(.w = grow(1.0f), .gap = rem(0.2f)) {
                            SKELETON(.kind = IG_SKELETON_RECT, .w = pct(i % 2 ? 58.0f : 74.0f), .h = rem(0.75f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                            SKELETON(.kind = IG_SKELETON_RECT, .w = pct(38.0f), .h = rem(0.6f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                        }
                    }
                }
            }
        } else {
            COL(.w = pct(100.0f), .gap = rem(0.65f), .pad = pad_xy_rem(0.15f, 0.25f)) {
                SKELETON(.kind = IG_SKELETON_RECT, .w = rem(9.5f), .h = rem(1.0f), .radius_rem = 0.3f, .active_sig = lsig, .decorative = true);
                GRID(.cols = "1fr 1fr 1fr 1fr", .gap = rem(0.55f)) {
                    for (int i = 0; i < 8; i++) {
                        BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.45f), .gap = rem(0.42f),
                            .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.08f) {
                            BOX(.w = pct(100.0f), .aspect_ratio = 1.0f, .radius_rem = 0.5f, .clip_overflow = true) {
                                SKELETON(.kind = IG_SKELETON_RECT, .w = pct(100.0f), .h = pct(100.0f), .radius_rem = 0.5f, .active_sig = lsig, .decorative = true);
                            }
                            SKELETON(.kind = IG_SKELETON_RECT, .w = pct(78.0f), .h = rem(0.75f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                            SKELETON(.kind = IG_SKELETON_RECT, .w = pct(52.0f), .h = rem(0.6f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                        }
                    }
                }
            }
        }
    }
}

static void sb_mount_detail_loading(ig_ctx_t *ctx, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = (c && c->res_browse) ? ig_resource_loading_sig(c->res_browse) : IG_SIG_NULL;
    VIEW(ctx) {
        COL(.w = pct(100.0f), .gap = rem(0.65f)) {
            BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_rem(0.65f), .gap = rem(0.85f),
                .align_y = IG_CENTER, .radius_rem = 0.65f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                SKELETON(.kind = IG_SKELETON_RECT, .w = rem(4.5f), .h = rem(4.5f), .radius_rem = 0.5f, .active_sig = lsig, .decorative = true);
                COL(.w = grow(1.0f), .gap = rem(0.35f)) {
                    SKELETON(.kind = IG_SKELETON_RECT, .w = pct(58.0f), .h = rem(1.1f), .radius_rem = 0.3f, .active_sig = lsig, .decorative = true);
                    SKELETON(.kind = IG_SKELETON_RECT, .w = pct(36.0f), .h = rem(0.75f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                }
            }
            for (int i = 0; i < 5; i++) {
                ROW(.w = pct(100.0f), .gap = rem(0.55f), .align_y = IG_CENTER, .pad = pad_xy_rem(0.45f, 0.28f)) {
                    SKELETON(.kind = IG_SKELETON_RECT, .w = rem(2.1f), .h = rem(2.1f), .radius_rem = 0.35f, .active_sig = lsig, .decorative = true);
                    COL(.w = grow(1.0f), .gap = rem(0.2f)) {
                        SKELETON(.kind = IG_SKELETON_RECT, .w = pct(i % 2 ? 62.0f : 76.0f), .h = rem(0.75f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                        SKELETON(.kind = IG_SKELETON_RECT, .w = pct(40.0f), .h = rem(0.6f), .radius_rem = 0.25f, .active_sig = lsig, .decorative = true);
                    }
                }
            }
        }
    }
}

/* ==================== Reusable 1:1 Square Media Card & Track Row ==================== */

static void sb_mount_media_card(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_media_item_t *it) {
    sb_item_ud_t *iu = (sb_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*iu));
    iu->c = c; iu->item = *it;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*mu));
    mu->c = c; mu->item = *it;
    sb_now_row_t *nr = sb_now_row_make(_ig_ctx, c, it->video_id);
    const char *sub = it->subtitle[0] ? it->subtitle : (it->video_id[0] ? "Track" : "Collection");
    BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.45f), .gap = rem(0.42f),
        .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,
        .active_sig = nr ? nr->sig_active.sig : IG_SIG_NULL,
        .hover_lift_px = 2.0f, .press_scale = 0.985f, .inner_rim = 0.11f, .elev = IG_ELEV_1,
        .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
        .a11y_label = it->title[0] ? it->title : "Media item", .on_click = sb_lib_item_click, .ud = iu) {
        sb_attach_media_menu(_ig_ctx, ig_builder_parent(_ig_ctx), c, it);
        BOX(.w = pct(100.0f), .aspect_ratio = 1.0f, .radius_rem = 0.5f, .clip_overflow = true) {
            sb_mount_art_box(_ig_ctx, c, it->thumb, pct(100.0f), pct(100.0f), 0.5f, true);
            if (nr) {
                BOX(.pos = IG_POS_ABSOLUTE, .inset = { .top = rem(0.35f), .left = rem(0.35f) },
                    .w = rem(1.35f), .h = rem(1.35f), .radius_rem = 0.675f,
                    .bg_sig = c->sig_accent.sig, .elev = IG_ELEV_2,
                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .visible_sig = nr->sig_active.sig, .pointer_events = IG_PE_NONE) {
                    ICON(IG_ICON_VOLUME, .size_rem = 0.72f, .fg_tok = IG_TOK_ACCENT_ON);
                }
            }
            /* Floating Hover Play + Queue + Menu Overlay */
            BOX(.pos = IG_POS_ABSOLUTE, .inset = { .right = rem(0.35f), .bottom = rem(0.35f) },
                .dir = IG_DIR_ROW, .gap = rem(0.22f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
                ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_SURFACE, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "More options",
                            .tooltip = "More Options", .stop_click_propagation = true,
                            .on_click = sb_open_media_menu_cb, .ud = mu);
                if (it->video_id[0]) {
                    ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_TINTED, .shape = IG_BTN_CIRCLE,
                                .size_rem = 1.75f, .icon_rem = 0.85f, .a11y_label = "Add to queue",
                                .tooltip = "Add to Queue", .stop_click_propagation = true,
                                .on_click = sb_lib_item_queue, .ud = iu);
                }
                BOX(.w = rem(2.05f), .h = rem(2.05f), .radius_rem = 1.025f, .bg_sig = c->sig_accent.sig,
                    .elev = IG_ELEV_2, .align_x = IG_CENTER, .align_y = IG_CENTER, .pointer_events = IG_PE_NONE) {
                    ICON(IG_ICON_PLAY, .size_rem = 0.92f, .fg_tok = IG_TOK_ACCENT_ON);
                }
            }
        }
        COL(.w = pct(100.0f), .gap = rem(0.1f), .pointer_events = IG_PE_NONE) {
            TEXT(it->title[0] ? it->title : "Untitled", .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                 .fg_sig = nr ? nr->sig_title_fg.sig : IG_SIG_NULL, .overflow = IG_TEXT_ELLIPSIS);
            TEXT(sub, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
        }
    }
}

static void sb_mount_quick_pick(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_media_item_t *it) {
    sb_item_ud_t *iu = (sb_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*iu));
    iu->c = c; iu->item = *it;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*mu));
    mu->c = c; mu->item = *it;
    sb_now_row_t *nr = sb_now_row_make(_ig_ctx, c, it->video_id);
    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.42f, 0.35f), .gap = rem(0.55f),
        .align_y = IG_CENTER, .radius_rem = 0.55f,
        .bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,
        .active_sig = nr ? nr->sig_active.sig : IG_SIG_NULL,
        .hover_lift_px = 1.5f, .press_scale = 0.985f, .inner_rim = 0.10f, .elev = IG_ELEV_1,
        .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
        .a11y_label = it->title[0] ? it->title : "Quick pick", .on_click = sb_lib_item_click, .ud = iu) {
        sb_attach_media_menu(_ig_ctx, ig_builder_parent(_ig_ctx), c, it);
        sb_mount_active_bar(_ig_ctx, nr);
        sb_mount_art_box(_ig_ctx, c, it->thumb, rem(2.65f), rem(2.65f), 0.42f, false);
        COL(.w = grow(1.0f), .gap = rem(0.06f), .pointer_events = IG_PE_NONE) {
            TEXT(it->title[0] ? it->title : "Untitled", .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                 .fg_sig = nr ? nr->sig_title_fg.sig : IG_SIG_NULL, .overflow = IG_TEXT_ELLIPSIS);
            if (it->subtitle[0]) TEXT(it->subtitle, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
        }
        BOX(.dir = IG_DIR_ROW, .gap = rem(0.12f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
            if (it->video_id[0]) {
                ICON_BUTTON(.icon = IG_ICON_QUEUE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.62f, .icon_rem = 0.8f, .a11y_label = "Play next",
                            .tooltip = "Play Next", .stop_click_propagation = true,
                            .on_click = sb_lib_item_next, .ud = iu);
                ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.62f, .icon_rem = 0.82f, .a11y_label = "Add to queue",
                            .tooltip = "Add to Queue", .stop_click_propagation = true,
                            .on_click = sb_lib_item_queue, .ud = iu);
            }
            ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.62f, .icon_rem = 0.82f, .a11y_label = "More options",
                        .tooltip = "More Options", .stop_click_propagation = true,
                        .on_click = sb_open_media_menu_cb, .ud = mu);
        }
    }
}

static void sb_mount_track_row(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_media_item_t *it, int num) {
    sb_item_ud_t *iu = (sb_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*iu));
    iu->c = c; iu->item = *it;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*mu));
    mu->c = c; mu->item = *it;
    sb_now_row_t *nr = sb_now_row_make(_ig_ctx, c, it->video_id);
    char nbuf[12], dbuf[20] = "";
    snprintf(nbuf, sizeof(nbuf), "%d", num);
    if (it->duration > 0.5) {
        int s = (int)(it->duration + 0.5);
        snprintf(dbuf, sizeof(dbuf), "%d:%02d", s / 60, s % 60);
    }
    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.45f, 0.32f), .gap = rem(0.55f),
        .align_y = IG_CENTER, .radius_rem = 0.45f,
        .active_sig = nr ? nr->sig_active.sig : IG_SIG_NULL,
        .press_bg_tok = IG_TOK_SURFACE_ELEVATED, .inner_rim = 0.08f,
        .hover_bg_tok = IG_TOK_SURFACE_HOVER, .interactive = true, .role = IG_A11Y_ROLE_GROUP,
        .cursor = IG_CURSOR_POINTER, .a11y_label = it->title, .on_click = sb_lib_item_click, .ud = iu) {
        sb_attach_media_menu(_ig_ctx, ig_builder_parent(_ig_ctx), c, it);
        sb_mount_active_bar(_ig_ctx, nr);
        BOX(.w = rem(1.35f), .align_x = IG_CENTER, .pointer_events = IG_PE_NONE) {
            TEXT(nbuf, .role = IG_TYPE_SMALL, .fg_sig = nr ? nr->sig_num_fg.sig : IG_SIG_NULL,
                 .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
        }
        sb_mount_art_box(_ig_ctx, c, it->thumb, rem(2.1f), rem(2.1f), 0.35f, false);
        COL(.w = grow(1.0f), .gap = rem(0.06f), .pointer_events = IG_PE_NONE) {
            TEXT(it->title[0] ? it->title : "Untitled", .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                 .fg_sig = nr ? nr->sig_title_fg.sig : IG_SIG_NULL, .overflow = IG_TEXT_ELLIPSIS);
            if (it->subtitle[0]) TEXT(it->subtitle, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
        }
        /* Wide-screen progressive disclosure: inline high-frequency actions + visible menu button */
        if (it->video_id[0]) {
            BOX(.dir = IG_DIR_ROW, .gap = rem(0.12f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
                ICON_BUTTON(.icon = IG_ICON_QUEUE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Play next",
                            .tooltip = "Play Next", .stop_click_propagation = true,
                            .on_click = sb_lib_item_next, .ud = iu);
                ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Add to queue",
                            .tooltip = "Add to Queue", .stop_click_propagation = true,
                            .on_click = sb_lib_item_queue, .ud = iu);
                ICON_BUTTON(.icon = IG_ICON_RADIO, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Start radio",
                            .tooltip = "Start Radio", .stop_click_propagation = true,
                            .on_click = sb_lib_item_radio, .ud = iu);
            }
        }
        if (dbuf[0]) TEXT(dbuf, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
        ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                    .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "More track options",
                    .tooltip = "More Options", .stop_click_propagation = true,
                    .on_click = sb_open_media_menu_cb, .ud = mu);
    }
}

/* ==================== Contextual Reactive Playlist / Album Offline Controls ==================== */

/* ig-lint-ok: contextual playlist offline status (updates only on offline.status/pin/unpin events, never on tick) */
static void sb_mount_pl_offline_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_pl_off_ud_t *x = (sb_pl_off_ud_t *)ud;
    if (!x || !x->c) return;
    sb_client_t *c = x->c;
    const sb_offline_col_t *col = sb_client_find_offline_col(c, x->cid, x->playlist_id);
    MOUNT(ctx, parent) {
        ROW(.gap = rem(0.32f), .align_y = IG_CENTER, .wrap = true) {
            if (!col) {
                BUTTON("Save Offline", .icon = IG_ICON_STAR, .variant = IG_BTN_OUTLINE,
                       .size_rem = 1.85f, .on_click = sb_lib_pin_pl_ctx, .ud = x);
            } else {
                bool partial = (col->total_count > 0 && col->cached_count < col->total_count);
                bool stale   = (!partial && x->track_count > col->total_count && col->total_count > 0);
                char status[72], sz[24];
                sb_off_fmt_bytes(col->size_bytes, sz, sizeof(sz));
                if (partial && c->offline_downloading) {
                    snprintf(status, sizeof(status), "Syncing %d/%d...", col->cached_count, col->total_count);
                } else if (partial) {
                    snprintf(status, sizeof(status), "%d/%d Cached", col->cached_count, col->total_count);
                } else if (col->total_count > 0) {
                    snprintf(status, sizeof(status), "Offline · %d/%d (%s)", col->cached_count, col->total_count, sz);
                } else {
                    snprintf(status, sizeof(status), "Saved Offline");
                }
                BADGE(status, .tone = (partial && c->offline_downloading) ? IG_TONE_ACCENT
                                    : (partial ? IG_TONE_WARNING : IG_TONE_SUCCESS));
                BUTTON(partial ? "Resume Sync" : (stale ? "Sync New Tracks" : "Resync"),
                       .icon = IG_ICON_REPEAT, .variant = (partial || stale) ? IG_BTN_TINTED : IG_BTN_OUTLINE,
                       .tone = (partial || stale) ? IG_TONE_ACCENT : IG_TONE_DEFAULT,
                       .size_rem = 1.85f, .on_click = sb_lib_resync_pl_ctx, .ud = x);
                ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.85f, .icon_rem = 0.85f, .tone = IG_TONE_DANGER,
                            .a11y_label = "Remove playlist from offline", .tooltip = "Remove Offline",
                            .on_click = sb_lib_unpin_pl_ctx, .ud = x);
            }
        }
    }
}

/* ==================== Shared Page Renderer (Home, Library, Search, Browse) ==================== */

static void sb_mount_page_body(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_page_data_t *pg) {
    COL(.w = pct(100.0f), .gap = rem(0.75f), .pad = pad_xy_rem(0.15f, 0.25f)) {
        if (pg->is_playlist && pg->track_count > 0) {
            /* Playlist / Album hero header */
            BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_rem(0.65f), .gap = rem(0.85f),
                .align_y = IG_CENTER, .radius_rem = 0.65f, .bg_tok = IG_TOK_SURFACE_ELEVATED,
                .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE) {
                sb_mount_art_box(_ig_ctx, c, pg->thumb, rem(4.5f), rem(4.5f), 0.5f, false);
                COL(.w = grow(1.0f), .gap = rem(0.28f)) {
                    TEXT(pg->title[0] ? pg->title : "Playlist", .role = IG_TYPE_H3, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
                    if (pg->subtitle[0]) TEXT(pg->subtitle, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                    ROW(.gap = rem(0.38f), .wrap = true, .align_y = IG_CENTER) {
                        if (pg->playlist_id[0]) {
                            sb_str_ud_t *pu = (sb_str_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*pu));
                            pu->c = c; snprintf(pu->id, sizeof(pu->id), "%s", pg->playlist_id); snprintf(pu->title, sizeof(pu->title), "Playing %.80s", pg->title);
                            BUTTON("Play All", .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT, .size_rem = 1.85f, .on_click = sb_lib_play_pl, .ud = pu);
                        }
                        if (pg->shuffle_pl[0] || pg->playlist_id[0]) {
                            sb_pl_shuf_ud_t *su = (sb_pl_shuf_ud_t *)ig_scope_calloc(_ig_ctx, 1u, sizeof(*su));
                            su->c = c;
                            snprintf(su->playlist_id, sizeof(su->playlist_id), "%s", pg->shuffle_pl[0] ? pg->shuffle_pl : pg->playlist_id);
                            snprintf(su->vid, sizeof(su->vid), "%s", pg->shuffle_vid);
                            snprintf(su->params, sizeof(su->params), "%s", pg->shuffle_params);
                            snprintf(su->title, sizeof(su->title), "%.95s", pg->title[0] ? pg->title : "Playlist");
                            BUTTON("Shuffle", .icon = IG_ICON_SHUFFLE, .variant = IG_BTN_OUTLINE, .size_rem = 1.85f, .on_click = sb_lib_shuf_pl_cb, .ud = su);
                        }
                        if (pg->radio_pl[0]) {
                            sb_str_ud_t *ru = (sb_str_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*ru));
                            ru->c = c; snprintf(ru->id, sizeof(ru->id), "%s", pg->radio_pl); snprintf(ru->title, sizeof(ru->title), "Radio: %.80s", pg->title);
                            BUTTON("Radio", .icon = IG_ICON_RADIO, .variant = IG_BTN_OUTLINE, .size_rem = 1.85f, .on_click = sb_lib_play_pl, .ud = ru);
                        }
                        if (pg->browse_id[0] || pg->playlist_id[0]) {
                            sb_pl_off_ud_t *ou = (sb_pl_off_ud_t *)ig_scope_calloc(_ig_ctx, 1u, sizeof(*ou));
                            ou->c = c;
                            ou->track_count = pg->track_count;
                            bool is_lm = (strcmp(pg->playlist_id, "LM") == 0 || strcmp(pg->browse_id, "liked") == 0);
                            if (is_lm) {
                                snprintf(ou->cid, sizeof(ou->cid), "liked");
                                snprintf(ou->kind, sizeof(ou->kind), "liked");
                                snprintf(ou->playlist_id, sizeof(ou->playlist_id), "LM");
                            } else {
                                snprintf(ou->cid, sizeof(ou->cid), "%s", pg->browse_id[0] ? pg->browse_id : pg->playlist_id);
                                snprintf(ou->kind, sizeof(ou->kind), "%s", pg->kind[0] ? pg->kind : "playlist");
                                snprintf(ou->playlist_id, sizeof(ou->playlist_id), "%s", pg->playlist_id);
                            }
                            snprintf(ou->title, sizeof(ou->title), "%.120s", pg->title[0] ? pg->title : ou->cid);
                            REACTIVE_SLOT(c->sig_offline_ver.sig, sb_mount_pl_offline_slot, ou);
                        }
                    }
                }
            }
            COL(.w = pct(100.0f), .gap = rem(0.18f)) {
                for (int i = 0; i < pg->track_count; i++) sb_mount_track_row(_ig_ctx, c, &pg->tracks[i], i + 1);
            }
        }
        for (int s = 0; s < pg->shelf_count; s++) {
            const sb_shelf_t *sh = &pg->shelves[s];
            int song_cnt = 0;
            for (int i = 0; i < sh->count; i++) if (sh->items[i].video_id[0]) song_cnt++;
            bool compact_grid = (s == 1 && song_cnt * 2 >= sh->count && sh->count >= 4);
            COL(.w = pct(100.0f), .gap = rem(0.45f)) {
                if (sh->title[0]) TEXT(sh->title, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
                if (sh->count == 1) {
                    sb_mount_quick_pick(_ig_ctx, c, &sh->items[0]);
                } else if (compact_grid) {
                    GRID(.cols = "1fr 1fr", .gap = rem(0.42f)) {
                        for (int i = 0; i < sh->count; i++) sb_mount_quick_pick(_ig_ctx, c, &sh->items[i]);
                    }
                } else {
                    GRID(.cols = "1fr 1fr 1fr 1fr", .gap = rem(0.55f)) {
                        for (int i = 0; i < sh->count; i++) sb_mount_media_card(_ig_ctx, c, &sh->items[i]);
                    }
                }
            }
        }
        if (!pg->is_playlist && pg->track_count) {
            COL(.w = pct(100.0f), .gap = rem(0.18f)) {
                for (int i = 0; i < pg->track_count; i++) sb_mount_track_row(_ig_ctx, c, &pg->tracks[i], i + 1);
            }
        }
    }
}

static void sb_mount_page_ready(ig_ctx_t *ctx, void *data, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_page_data_t *pg = (const sb_page_data_t *)data;
    if (!c || !pg) return;
    VIEW(ctx) {
        SCROLL(.w = pct(100.0f), .h = rem(21.5f), .scroll_y = true) {
            sb_mount_page_body(ctx, c, pg);
        }
    }
}

/* ==================== Studio Tabs ==================== */

static void sb_mount_tab_home(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        RESOURCE_VIEW(.resource = c->res_home, .mount_ready = sb_mount_page_ready,
                      .mount_loading = sb_mount_grid_loading,
                      .empty_title = "Home feed is empty", .empty_desc = "Start playing music to build personalized shelves.",
                      .error_title = "Could not load Home", .skeleton_lines = 5u, .empty_icon = IG_ICON_RADIO,
                      .transition = IG_TRANS_FADE_UP, .ud = c);
    }
}

static void sb_mount_library_remote_view(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        RESOURCE_VIEW(.resource = c->res_library, .mount_ready = sb_mount_page_ready,
                      .mount_loading = sb_mount_grid_loading,
                      .empty_title = "Nothing in this section", .empty_desc = "Like songs or create playlists to populate your library.",
                      .error_title = "Could not load Library", .skeleton_lines = 5u, .empty_icon = IG_ICON_MENU,
                      .transition = IG_TRANS_NONE, .ud = c);
    }
}

static void sb_mount_tab_library(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.55f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {
                SEGMENTED(.labels = k_sb_lib_tabs, .count = 5u, .active = c->sig_lib_section.sig,
                          .a11y_label = "Library category", .on_change = sb_lib_sec_cb, .ud = c);
                ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Refresh library",
                            .tooltip = "Refresh Library", .on_click = sb_lib_refresh_cb, .ud = c);
            }
            IG_SHOW(c->sig_lib_is_offline.sig, sb_mount_offline_view, sb_mount_library_remote_view, c);
        }
    }
}

static void sb_mount_search_clear_btn(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE,
                    .size_rem = 1.7f, .icon_rem = 0.8f, .a11y_label = "Clear search",
                    .on_click = sb_lib_search_clear, .ud = c);
    }
}

static void sb_mount_tab_search(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    ig_sig_t lsig = c && c->res_search ? ig_resource_loading_sig(c->res_search) : IG_SIG_NULL;
    static const char *const k_chips[6] = { "Breakcore", "Synthwave", "Ambient", "Drum & Bass", "Soundtracks", "Lo-Fi" };
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.52f)) {
            ROW(.w = pct(100.0f), .gap = rem(0.38f), .align_y = IG_CENTER) {
                ig_node_t input = TEXTFIELD(.value_sig = c->sig_search_query.sig, .placeholder = "Search songs, albums, artists, playlists...",
                          .w = grow(1.0f), .on_change = sb_lib_search_change, .on_submit = sb_lib_submit,
                          .a11y_label = "Search Swampbox", .ud = c);
                ig_focus_set(ctx, input);
                BOX(.visible_sig = lsig) {
                    SPINNER(.size_rem = 0.9f, .stroke_px = 1.8f, .active_sig = lsig, .a11y_label = "Searching");
                }
                IG_SHOW(c->sig_search_has_text.sig, sb_mount_search_clear_btn, NULL, c);
            }
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {
                SEGMENTED(.labels = k_sb_search_tabs, .count = 5u, .active = c->sig_search_filter.sig,
                          .a11y_label = "Search filter", .on_change = sb_lib_sflt_cb, .ud = c);
                ROW(.gap = rem(0.28f), .wrap = true, .align_y = IG_CENTER) {
                    for (int i = 0; i < 6; i++) {
                        sb_str_ud_t *su = (sb_str_ud_t *)ig_scope_alloc(ctx, sizeof(*su));
                        su->c = c; snprintf(su->id, sizeof(su->id), "%s", k_chips[i]);
                        BUTTON(k_chips[i], .size_rem = 1.68f, .variant = IG_BTN_GHOST, .on_click = sb_lib_chip_cb, .ud = su);
                    }
                }
            }
            RESOURCE_VIEW(.resource = c->res_search, .mount_ready = sb_mount_page_ready,
                          .mount_loading = sb_mount_grid_loading,
                          .empty_title = "Search your music universe", .empty_desc = "Type a song, album, artist, or tap a vibe above.",
                          .error_title = "Search failed", .skeleton_lines = 4u, .empty_icon = IG_ICON_SEARCH,
                          .transition = IG_TRANS_FADE_UP, .ud = c);
        }
    }
}

typedef struct { sb_client_t *c; ig_store_row_t row; } sb_store_ud_t;

static void sb_lib_qs_jump(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    int idx = (ev && x && x->c) ? ig_store_row_index(ev->ctx, &x->row) : -1;
    if (idx >= 0) sb_client_jump_queue(x->c, idx);
}
static void sb_lib_qs_up(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    int idx = (ev && x && x->c) ? ig_store_row_index(ev->ctx, &x->row) : -1;
    if (idx > 0) sb_client_move_queue(x->c, idx, idx - 1);
}
static void sb_lib_qs_dn(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    int idx = (ev && x && x->c) ? ig_store_row_index(ev->ctx, &x->row) : -1;
    if (idx >= 0 && idx + 1 < x->c->queue_count) sb_client_move_queue(x->c, idx, idx + 1);
}
static void sb_lib_qs_rem(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    int idx = (ev && x && x->c) ? ig_store_row_index(ev->ctx, &x->row) : -1;
    if (idx >= 0) sb_client_remove_queue(x->c, idx);
}
static void sb_lib_qs_rad(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (it && it->video_id[0]) sb_client_radio_video(x->c, it->video_id, it->title);
}
static void sb_lib_qs_pin(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (!it || !it->video_id[0]) return;
    if (sb_client_is_track_pinned(x->c, it->video_id)) sb_client_unpin_track(x->c, it->video_id, it->title);
    else sb_client_pin_track(x->c, it->video_id, it->title);
}
static void sb_lib_qs_menu(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    if (!ev || !ev->ctx || !x || !x->c) return;
    int idx = ig_store_row_index(ev->ctx, &x->row);
    if (idx < 0 || idx >= x->c->queue_count) return;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, x->c->win);
    if (!menu) return;
    sb_menu_q_ud_t *qu = (sb_menu_q_ud_t *)ig_scope_alloc(ev->ctx, sizeof(*qu));
    if (!qu) return;
    qu->c = x->c; qu->qidx = idx;
    ig_menu_item_t items[9];
    uint32_t n = sb_build_queue_menu_items(items, qu);
    ig_context_menu_open(menu, ev->x, ev->y, items, n);
    ev->stop_propagation = true;
}
static void sb_lib_hs_play(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (it && it->video_id[0]) sb_client_play_video(x->c, it->video_id, NULL);
}
static void sb_lib_hs_next(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (it && it->video_id[0]) sb_client_queue_play_next(x->c, it->video_id, it->title);
}
static void sb_lib_hs_add(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (it && it->video_id[0]) sb_client_queue_add(x->c, it->video_id, it->title);
}
static void sb_lib_hs_menu(ig_ev_t *ev, void *ud) {
    sb_store_ud_t *x = (sb_store_ud_t *)ud;
    const sb_queue_item_t *it = (ev && x && x->c) ? ROW_AT(ev->ctx, &x->row, sb_queue_item_t) : NULL;
    if (!it || !x->c) return;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, x->c->win);
    if (!menu) return;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(ev->ctx, sizeof(*mu));
    if (!mu) return;
    memset(mu, 0, sizeof(*mu));
    mu->c = x->c;
    snprintf(mu->item.video_id, sizeof(mu->item.video_id), "%.*s", (int)(sizeof(mu->item.video_id) - 1u), it->video_id);
    snprintf(mu->item.title, sizeof(mu->item.title), "%.*s", (int)(sizeof(mu->item.title) - 1u), it->title);
    snprintf(mu->item.subtitle, sizeof(mu->item.subtitle), "%.*s", (int)(sizeof(mu->item.subtitle) - 1u), it->artist);
    snprintf(mu->item.thumb, sizeof(mu->item.thumb), "%.*s", (int)(sizeof(mu->item.thumb) - 1u), it->thumb);
    ig_menu_item_t items[8];
    uint32_t n = sb_build_media_menu_items(items, mu);
    ig_context_menu_open(menu, ev->x, ev->y, items, n);
    ev->stop_propagation = true;
}

static void sb_mount_queue_empty(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        EMPTY_STATE(.title = "Queue is empty", .description = "Play any track or start radio to build a queue.", .icon = IG_ICON_QUEUE);
    }
}

static void sb_mount_queue_store_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_queue_item_t *it = (c && row) ? ROW_AT(ctx, row, sb_queue_item_t) : NULL;
    if (!it) return;
    sb_store_ud_t *qu = (sb_store_ud_t *)ig_scope_alloc(ctx, sizeof(*qu));
    qu->c = c; qu->row = *row;

    ig_sig_t title_s  = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, title));
    ig_sig_t artist_s = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, artist));
    ig_sig_t thumb_s  = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, thumb));
    ig_sig_t is_act   = MEMO_EQ_SIG_I32(ctx, row->index_sig, c->sig_queue_index);
    ig_sig_t title_fg = MEMO_SELECT_RGBA(ctx, is_act, sb_now_accent_fg(ig_ctx_tokens(ctx), ig_get(ctx, c->sig_accent)), ig_ctx_tokens(ctx)->fg_primary);
    sb_pin_row_t *pr  = sb_pin_row_make(ctx, c, it->video_id);
    char dbuf[20] = "";
    if (it->duration > 0.5) { int s = (int)(it->duration + 0.5); snprintf(dbuf, sizeof(dbuf), "%d:%02d", s / 60, s % 60); }

    VIEW(ctx) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.45f, 0.3f), .gap = rem(0.5f),
            .align_y = IG_CENTER, .radius_rem = 0.45f, .active_sig = is_act,
            .press_bg_tok = IG_TOK_SURFACE_ELEVATED, .inner_rim = 0.14f,
            .hover_bg_tok = IG_TOK_SURFACE_HOVER, .interactive = true, .role = IG_A11Y_ROLE_GROUP,
            .cursor = IG_CURSOR_POINTER, .a11y_label = it->title,
            .on_click = sb_lib_qs_jump, .on_right_click = sb_lib_qs_menu, .ud = qu) {
            BOX(.w = px(3.0f), .h = rem(1.3f), .radius_rem = 0.15f, .no_shrink = true,
                .bg_sig = title_fg, .visible_sig = is_act, .pointer_events = IG_PE_NONE) {}
            sb_mount_art_box_sig(ctx, thumb_s, rem(2.0f), rem(2.0f), 0.35f, false);
            COL(.w = grow(1.0f), .gap = rem(0.05f), .pointer_events = IG_PE_NONE) {
                TEXT_BIND(title_s, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                          .fg_sig = title_fg, .overflow = IG_TEXT_ELLIPSIS);
                TEXT_BIND(artist_s, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
            }
            BOX(.dir = IG_DIR_ROW, .gap = rem(0.1f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
                ICON_BUTTON(.icon = IG_ICON_PIN, .icon_sig = pr ? pr->sig_icon : IG_SIG_NULL, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.8f,
                            .tone_sig = pr ? pr->sig_tone : IG_SIG_NULL, .active_sig = pr ? pr->sig_pinned.sig : IG_SIG_NULL,
                            .a11y_label = "Save offline", .tooltip = "Save / Remove Offline", .stop_click_propagation = true, .on_click = sb_lib_qs_pin, .ud = qu);
                ICON_BUTTON(.icon = IG_ICON_RADIO, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Start radio", .tooltip = "Start Radio", .stop_click_propagation = true, .on_click = sb_lib_qs_rad, .ud = qu);
                ICON_BUTTON(.icon = IG_ICON_CHEVRON_UP, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.78f, .a11y_label = "Move up", .tooltip = "Move Up", .stop_click_propagation = true, .on_click = sb_lib_qs_up, .ud = qu);
                ICON_BUTTON(.icon = IG_ICON_CHEVRON_DOWN, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.78f, .a11y_label = "Move down", .tooltip = "Move Down", .stop_click_propagation = true, .on_click = sb_lib_qs_dn, .ud = qu);
                ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.78f, .a11y_label = "Remove track", .tooltip = "Remove from Queue", .stop_click_propagation = true, .on_click = sb_lib_qs_rem, .ud = qu);
            }
            if (dbuf[0]) TEXT(dbuf, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
            ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "More queue options",
                        .tooltip = "More Options", .stop_click_propagation = true,
                        .on_click = sb_lib_qs_menu, .ud = qu);
        }
    }
}

static void sb_mount_tab_queue(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.45f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                ROW(.gap = rem(0.45f), .align_y = IG_CENTER) {
                    TEXT("Active Queue", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    BADGE("", .label_sig = c->sig_queue_count_str.sig, .tone = IG_TONE_ACCENT);
                }
                ROW(.gap = rem(0.35f)) {
                    BUTTON("Start Radio", .icon = IG_ICON_RADIO, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE, .action = c->act_radio);
                    BUTTON("Load More", .size_rem = 1.75f, .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT, .action = c->act_queue_more);
                }
            }
            SCROLL(.w = pct(100.0f), .h = rem(21.5f), .scroll_y = true) {
                COL(.w = pct(100.0f), .gap = rem(0.2f)) {
                    IG_SHOW(ig_list_store_empty_sig(c->queue_store), sb_mount_queue_empty, NULL, c);
                    FOR_STORE(.store = c->queue_store, .mount_row = sb_mount_queue_store_row, .ud = c, .gap = rem(0.2f));
                }
            }
        }
    }
}

static void sb_mount_tab_lyrics(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        RESOURCE_VIEW(.resource = c->res_lyrics, .mount_ready = sb_mount_lyrics_content,
                      .mount_loading = sb_mount_lyrics_loading,
                      .empty_title = "No lyrics for this track", .empty_desc = "Instrumental track or no lyrics found.",
                      .error_title = "Could not load lyrics", .skeleton_lines = 6u, .empty_icon = IG_ICON_LYRICS,
                      .transition = IG_TRANS_FADE_UP, .ud = c);
    }
}

static void sb_mount_history_empty(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    MOUNT(ctx, parent) {
        EMPTY_STATE(.title = "No listening history yet", .description = "Tracks you play appear here for quick replay.", .icon = IG_ICON_CLOCK);
    }
}

static void sb_mount_history_store_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_queue_item_t *it = (c && row) ? ROW_AT(ctx, row, sb_queue_item_t) : NULL;
    if (!it) return;
    sb_store_ud_t *hu = (sb_store_ud_t *)ig_scope_alloc(ctx, sizeof(*hu));
    hu->c = c; hu->row = *row;

    ig_sig_t vid_s    = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, video_id));
    ig_sig_t title_s  = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, title));
    ig_sig_t artist_s = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, artist));
    ig_sig_t thumb_s  = ig_store_row_str(ctx, row, offsetof(sb_queue_item_t, thumb));
    ig_sig_t is_act   = MEMO_EQ_SIG_STR(ctx, vid_s, c->sig_video_id);
    ig_sig_t title_fg = MEMO_SELECT_RGBA(ctx, is_act, sb_now_accent_fg(ig_ctx_tokens(ctx), ig_get(ctx, c->sig_accent)), ig_ctx_tokens(ctx)->fg_primary);

    VIEW(ctx) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.45f, 0.32f), .gap = rem(0.55f),
            .align_y = IG_CENTER, .radius_rem = 0.45f, .active_sig = is_act,
            .press_bg_tok = IG_TOK_SURFACE_ELEVATED, .inner_rim = 0.08f,
            .hover_bg_tok = IG_TOK_SURFACE_HOVER, .interactive = true, .role = IG_A11Y_ROLE_GROUP,
            .cursor = IG_CURSOR_POINTER, .a11y_label = it->title,
            .on_click = sb_lib_hs_play, .on_right_click = sb_lib_hs_menu, .ud = hu) {
            BOX(.w = px(3.0f), .h = rem(1.3f), .radius_rem = 0.15f, .no_shrink = true,
                .bg_sig = title_fg, .visible_sig = is_act, .pointer_events = IG_PE_NONE) {}
            sb_mount_art_box_sig(ctx, thumb_s, rem(2.1f), rem(2.1f), 0.35f, false);
            COL(.w = grow(1.0f), .gap = rem(0.05f), .pointer_events = IG_PE_NONE) {
                TEXT_BIND(title_s, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                          .fg_sig = title_fg, .overflow = IG_TEXT_ELLIPSIS);
                TEXT_BIND(artist_s, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
            }
            BOX(.dir = IG_DIR_ROW, .gap = rem(0.12f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
                ICON_BUTTON(.icon = IG_ICON_QUEUE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Play next",
                            .tooltip = "Play Next", .stop_click_propagation = true,
                            .on_click = sb_lib_hs_next, .ud = hu);
                ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Add to queue",
                            .tooltip = "Add to Queue", .stop_click_propagation = true,
                            .on_click = sb_lib_hs_add, .ud = hu);
            }
            ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "More history options",
                        .tooltip = "More Options", .stop_click_propagation = true,
                        .on_click = sb_lib_hs_menu, .ud = hu);
        }
    }
}

static void sb_mount_history_remote_ready(ig_ctx_t *ctx, void *data, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_page_data_t *pg = (const sb_page_data_t *)data;
    if (!c || !pg) return;
    VIEW(ctx) {
        SCROLL(.w = pct(100.0f), .h = rem(21.2f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.65f), .pad = pad_xy_rem(0.15f, 0.2f)) {
                for (int s = 0; s < pg->shelf_count; s++) {
                    const sb_shelf_t *sh = &pg->shelves[s];
                    COL(.w = pct(100.0f), .gap = rem(0.2f)) {
                        if (sh->title[0]) TEXT(sh->title, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
                        for (int i = 0; i < sh->count; i++) sb_mount_track_row(ctx, c, &sh->items[i], i + 1);
                    }
                }
                if (pg->track_count > 0) {
                    for (int i = 0; i < pg->track_count; i++) sb_mount_track_row(ctx, c, &pg->tracks[i], i + 1);
                }
            }
        }
    }
}

static void sb_mount_history_remote(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        RESOURCE_VIEW(.resource = c->res_history, .mount_ready = sb_mount_history_remote_ready,
                      .mount_loading = sb_mount_grid_loading,
                      .empty_title = "No account history yet", .empty_desc = "Tracks you listen to will appear here.",
                      .error_title = "Could not load History", .skeleton_lines = 5u, .empty_icon = IG_ICON_CLOCK,
                      .transition = IG_TRANS_NONE, .ud = c);
    }
}

static void sb_mount_history_local(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        SCROLL(.w = pct(100.0f), .h = rem(21.2f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.22f)) {
                IG_SHOW(ig_list_store_empty_sig(c->history_store), sb_mount_history_empty, NULL, c);
                FOR_STORE(.store = c->history_store, .mount_row = sb_mount_history_store_row, .ud = c, .gap = rem(0.22f));
            }
        }
    }
}

static void sb_mount_tab_history(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.45f)) {
            ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                TEXT("Listening History", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                BOX(.visible_sig = c->sig_signed_in.sig) {
                    ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                                .size_rem = 1.72f, .icon_rem = 0.85f, .a11y_label = "Refresh history",
                                .tooltip = "Refresh History", .on_click = sb_lib_hist_ref_cb, .ud = c);
                }
            }
            IG_SHOW(c->sig_signed_in.sig, sb_mount_history_remote, sb_mount_history_local, c);
        }
    }
}

static void sb_mount_browse_detail(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.5f)) {
            ROW(.w = pct(100.0f), .gap = rem(0.45f), .align_y = IG_CENTER) {
                BUTTON("Back", .icon = IG_ICON_CHEVRON_LEFT, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE, .on_click = sb_lib_browse_back, .ud = c);
                TEXT_BIND(c->sig_browse_title.sig, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
            }
            RESOURCE_VIEW(.resource = c->res_browse, .mount_ready = sb_mount_page_ready,
                          .mount_loading = sb_mount_detail_loading,
                          .empty_title = "Nothing found here", .error_title = "Could not load details",
                          .skeleton_lines = 5u, .empty_icon = IG_ICON_RADIO,
                          .transition = IG_TRANS_FADE_UP, .ud = c);
        }
    }
}

static void sb_mount_studio_tabs_content(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        IG_SWITCH(c->sig_studio_tab.sig) {
            IG_MATCH(SB_TAB_HOME,     sb_mount_tab_home, c);
            IG_MATCH(SB_TAB_LIBRARY,  sb_mount_tab_library, c);
            IG_MATCH(SB_TAB_SEARCH,   sb_mount_tab_search, c);
            IG_MATCH(SB_TAB_QUEUE,    sb_mount_tab_queue, c);
            IG_MATCH(SB_TAB_LYRICS,   sb_mount_tab_lyrics, c);
            IG_MATCH(SB_TAB_HISTORY,  sb_mount_tab_history, c);
            IG_MATCH(SB_TAB_SETTINGS, sb_mount_tab_settings, c);
        }
    }
}

/* ==================== Studio Panel Root ==================== */

static void sb_mount_studio_panel(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .gap = rem(0.62f), .enter_trans = IG_TRANS_FADE_UP) {
            IG_SHOW(c->sig_disconnected.sig, sb_mount_offline_banner, NULL, c);
            /* Top Header */
            ROW(.w = pct(100.0f), .gap = rem(0.45f), .align_y = IG_CENTER) {
                BUTTON("Mini", .icon = IG_ICON_CHEVRON_LEFT, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE,
                       .on_click = sb_lib_back_mini, .ud = c);
                BOX(.w = grow(1.0f)) {
                    TABS(.labels = k_sb_studio_tabs, .count = 7u, .active = c->sig_studio_tab.sig,
                         .a11y_label = "Studio navigation", .on_change = sb_lib_tab_cb, .ud = c);
                }
            }
            /* Main Content or Browse Drill-Down */
            IG_SHOW(c->sig_browse_active.sig, sb_mount_browse_detail, sb_mount_studio_tabs_content, c);

            /* Persistent Interactive Now-Playing Strip */
            BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_xy_rem(0.68f, 0.5f), .gap = rem(0.32f),
                .radius_rem = 0.7f, .bg_tok = IG_TOK_SURFACE_ELEVATED, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                SLIDER(.value = c->sig_progress.sig, .min_val = 0.0f, .max_val = 1.0f, .step = 0.002f,
                       .w = pct(100.0f), .variant = IG_SLIDER_SLIM, .a11y_label = "Playback position",
                       .on_input = sb_lib_seek_in, .on_commit = sb_lib_seek_cm, .ud = c);
                ROW(.w = pct(100.0f), .gap = rem(0.55f), .align_y = IG_CENTER) {
                    BOX(.dir = IG_DIR_ROW, .w = grow(1.0f), .gap = rem(0.55f), .align_y = IG_CENTER,
                        .radius_rem = 0.45f, .hover_bg_tok = IG_TOK_SURFACE_HOVER, .pad = pad_xy_rem(0.2f, 0.15f),
                        .interactive = true, .role = IG_A11Y_ROLE_BUTTON, .cursor = IG_CURSOR_POINTER,
                        .a11y_label = "Return to Mini-Player", .on_click = sb_lib_back_mini, .ud = c) {
                        BOX(.w = rem(2.35f), .h = rem(2.35f), .radius_rem = 0.42f, .bg_tok = IG_TOK_SURFACE_BASE,
                            .no_shrink = true, .pointer_events = IG_PE_NONE) {
                            IMAGE(0u, .image_sig = c->sig_art_img.sig, .w = rem(2.35f), .h = rem(2.35f), .radius_rem = 0.42f, .fit = IG_FIT_COVER, .decorative = true, .pointer_events = IG_PE_NONE);
                        }
                        COL(.w = grow(1.0f), .gap = rem(0.05f), .pointer_events = IG_PE_NONE) {
                            TEXT_BIND(c->sig_title.sig,    .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                            TEXT_BIND(c->sig_subtitle.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                        }
                    }
                    ROW(.gap = rem(0.22f), .align_y = IG_CENTER) {
                        TEXT_BIND(c->sig_pos.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                        TEXT("/", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
                        TEXT_BIND(c->sig_dur.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .tabular_nums = true, .overflow = IG_TEXT_ELLIPSIS);
                    }
                    ICON_BUTTON(.icon = IG_ICON_SKIP_PREV, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.88f, .a11y_label = "Previous", .on_click = sb_lib_prev_cb, .ud = c);
                    ICON_BUTTON(.icon = IG_ICON_PLAY, .icon_sig = c->sig_play_icon.sig, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f, .icon_rem = 0.98f, .a11y_label = "Play or pause", .action = c->act_play);
                    ICON_BUTTON(.icon = IG_ICON_SKIP_NEXT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.88f, .a11y_label = "Next", .on_click = sb_lib_next_cb, .ud = c);
                    ICON_BUTTON(.icon = IG_ICON_VOLUME, .icon_sig = c->sig_vol_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.85f,
                                .active_sig = c->sig_muted.sig, .a11y_label = "Mute", .action = c->act_mute);
                    ICON_BUTTON(.icon = IG_ICON_HEART, .icon_sig = c->sig_like_icon.sig, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.88f,
                                .tone_sig = c->sig_like_tone.sig, .active_sig = c->sig_liked.sig, .a11y_label = "Like", .tooltip = "Like (L)", .action = c->act_like);
                }
            }
        }
    }
}

#endif /* OGRE_SWAMPBOX_LIBRARY_H */
