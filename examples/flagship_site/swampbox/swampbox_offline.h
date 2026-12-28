#ifndef OGRE_SWAMPBOX_OFFLINE_H
#define OGRE_SWAMPBOX_OFFLINE_H

#include "swampbox_client.h"
#include "swampbox_menus.h"
#include <ctype.h>
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

/* ==================== Offline Library View (Works Signed-Out, Instant Filter & Resync) ==================== */

typedef struct { sb_client_t *c; char id[64]; char kind[20]; char title[128]; char playlist_id[64]; } sb_off_col_ud_t;
typedef struct { sb_client_t *c; char vid[32]; char title[144]; } sb_off_trk_ud_t;

static void sb_off_fmt_bytes(uint64_t bytes, char *out, size_t cap) {
    if (bytes >= 1073741824ull) snprintf(out, cap, "%.1f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1048576ull) snprintf(out, cap, "%.1f MB", (double)bytes / 1048576.0);
    else if (bytes >= 1024ull) snprintf(out, cap, "%.0f KB", (double)bytes / 1024.0);
    else snprintf(out, cap, "%llu B", (unsigned long long)bytes);
}

static bool sb_off_str_has(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return true;
    }
    return false;
}

static void sb_off_play_all_cb(ig_ev_t *ev, void *ud)    { (void)ev; sb_client_play_offline((sb_client_t *)ud, NULL, NULL, false); }
static void sb_off_shuffle_cb(ig_ev_t *ev, void *ud)     { (void)ev; sb_client_play_offline((sb_client_t *)ud, NULL, NULL, true); }
static void sb_off_resync_all_cb(ig_ev_t *ev, void *ud)  { (void)ev; sb_client_resync_all_offline((sb_client_t *)ud); }
static void sb_off_col_play_cb(ig_ev_t *ev, void *ud)    { (void)ev; sb_off_col_ud_t *x = (sb_off_col_ud_t *)ud; if (x && x->c) sb_client_play_offline(x->c, x->id, NULL, false); }
static void sb_off_col_shuf_cb(ig_ev_t *ev, void *ud)    { (void)ev; sb_off_col_ud_t *x = (sb_off_col_ud_t *)ud; if (x && x->c) sb_client_play_offline(x->c, x->id, NULL, true); }
static void sb_off_col_resync_cb(ig_ev_t *ev, void *ud)  { (void)ev; sb_off_col_ud_t *x = (sb_off_col_ud_t *)ud; if (x && x->c) sb_client_resync_collection(x->c, x->id, x->kind, x->title, x->playlist_id); }
static void sb_off_col_open_cb(ig_ev_t *ev, void *ud) {
    (void)ev; sb_off_col_ud_t *x = (sb_off_col_ud_t *)ud;
    if (!x || !x->c) return;
    if (strcmp(x->id, "liked") == 0 || strcmp(x->playlist_id, "LM") == 0) sb_client_set_lib_section(x->c, 1);
    else sb_client_browse_push(x->c, x->id, x->title);
}
static void sb_off_col_unpin_cb(ig_ev_t *ev, void *ud)   { (void)ev; sb_off_col_ud_t *x = (sb_off_col_ud_t *)ud; if (x && x->c) sb_client_unpin_collection(x->c, x->id, x->title); }
static void sb_off_trk_play_cb(ig_ev_t *ev, void *ud)    { (void)ev; sb_off_trk_ud_t *x = (sb_off_trk_ud_t *)ud; if (x && x->c) sb_client_play_offline(x->c, NULL, x->vid, false); }
static void sb_off_trk_next_cb(ig_ev_t *ev, void *ud)    { (void)ev; sb_off_trk_ud_t *x = (sb_off_trk_ud_t *)ud; if (x && x->c) sb_client_queue_play_next(x->c, x->vid, x->title); }
static void sb_off_trk_add_cb(ig_ev_t *ev, void *ud)     { (void)ev; sb_off_trk_ud_t *x = (sb_off_trk_ud_t *)ud; if (x && x->c) sb_client_queue_add(x->c, x->vid, x->title); }
static void sb_off_trk_rad_cb(ig_ev_t *ev, void *ud)     { (void)ev; sb_off_trk_ud_t *x = (sb_off_trk_ud_t *)ud; if (x && x->c) sb_client_radio_video(x->c, x->vid, x->title); }
static void sb_off_trk_unpin_cb(ig_ev_t *ev, void *ud)   { (void)ev; sb_off_trk_ud_t *x = (sb_off_trk_ud_t *)ud; if (x && x->c) sb_client_unpin_track(x->c, x->vid, x->title); }
static void sb_off_filter_change(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc; sb_client_t *c = (sb_client_t *)ud;
    if (c) sb_client_set_offline_filter(c, ig_get(ctx, c->sig_offline_filter));
}
static void sb_off_filter_clear(ig_ev_t *ev, void *ud) { (void)ev; sb_client_set_offline_filter((sb_client_t *)ud, ""); }

static void sb_mount_offline_col_row(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_offline_col_t *col) {
    sb_off_col_ud_t *cu = (sb_off_col_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*cu));
    cu->c = c;
    snprintf(cu->id, sizeof(cu->id), "%s", col->id);
    snprintf(cu->kind, sizeof(cu->kind), "%s", col->kind[0] ? col->kind : "playlist");
    snprintf(cu->title, sizeof(cu->title), "%s", col->title[0] ? col->title : col->id);
    snprintf(cu->playlist_id, sizeof(cu->playlist_id), "%s", col->playlist_id);
    char sz[24], sub[160];
    sb_off_fmt_bytes(col->size_bytes, sz, sizeof(sz));
    snprintf(sub, sizeof(sub), "%d/%d cached  ·  %s", col->cached_count, col->total_count, sz);
    bool partial = (col->total_count > 0 && col->cached_count < col->total_count);
    float ratio = (col->total_count > 0) ? ((float)col->cached_count / (float)col->total_count) : 1.0f;
    if (ratio > 1.0f) ratio = 1.0f;
    ig_sig_f32_t prog_sig = ig_tsig_f32(_ig_ctx, ratio);

    BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_xy_rem(0.55f, 0.42f), .gap = rem(0.35f),
        .radius_rem = 0.58f, .bg_tok = IG_TOK_SURFACE_CARD, .hover_bg_tok = IG_TOK_SURFACE_CARD_HOVER,
        .hover_lift_px = 1.5f, .press_scale = 0.985f, .inner_rim = 0.10f, .elev = IG_ELEV_1,
        .interactive = true, .role = IG_A11Y_ROLE_GROUP, .cursor = IG_CURSOR_POINTER,
        .a11y_label = cu->title, .on_click = sb_off_col_play_cb, .ud = cu) {
        ROW(.w = pct(100.0f), .gap = rem(0.55f), .align_y = IG_CENTER) {
            sb_mount_art_box(_ig_ctx, c, col->thumb, rem(2.5f), rem(2.5f), 0.42f, false);
            COL(.w = grow(1.0f), .gap = rem(0.08f), .pointer_events = IG_PE_NONE) {
                ROW(.gap = rem(0.38f), .align_y = IG_CENTER) {
                    TEXT(cu->title, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                    if (partial) {
                        BADGE(c->offline_downloading ? "Syncing" : "Partial",
                              .tone = c->offline_downloading ? IG_TONE_ACCENT : IG_TONE_WARNING);
                    } else if (col->total_count > 0) {
                        BADGE("Synced", .tone = IG_TONE_SUCCESS);
                    }
                }
                TEXT(sub, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
            }
            ROW(.gap = rem(0.18f), .align_y = IG_CENTER) {
                ICON_BUTTON(.icon = IG_ICON_SHUFFLE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.72f, .icon_rem = 0.82f, .a11y_label = "Shuffle offline collection",
                            .tooltip = "Shuffle", .stop_click_propagation = true,
                            .on_click = sb_off_col_shuf_cb, .ud = cu);
                ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.72f, .icon_rem = 0.82f, .a11y_label = "Resync offline collection",
                            .tooltip = partial ? "Resume Sync" : "Resync Playlist", .stop_click_propagation = true,
                            .on_click = sb_off_col_resync_cb, .ud = cu);
                if (c->signed_in) {
                    ICON_BUTTON(.icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                                .size_rem = 1.72f, .icon_rem = 0.84f, .a11y_label = "Open collection",
                                .tooltip = "Open Playlist", .stop_click_propagation = true,
                                .on_click = sb_off_col_open_cb, .ud = cu);
                }
                ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                            .size_rem = 1.72f, .icon_rem = 0.8f, .tone = IG_TONE_DANGER,
                            .a11y_label = "Remove offline collection", .tooltip = "Remove Offline",
                            .stop_click_propagation = true, .on_click = sb_off_col_unpin_cb, .ud = cu);
            }
        }
        if (partial) {
            PROGRESS_BAR(.value = prog_sig.sig, .w = pct(100.0f),
                         .tone = c->offline_downloading ? IG_TONE_ACCENT : IG_TONE_WARNING);
        }
    }
}

static void sb_mount_offline_trk_row(ig_ctx_t *_ig_ctx, sb_client_t *c, const sb_offline_track_t *tr, int num) {
    sb_off_trk_ud_t *tu = (sb_off_trk_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*tu));
    tu->c = c;
    snprintf(tu->vid, sizeof(tu->vid), "%s", tr->video_id);
    snprintf(tu->title, sizeof(tu->title), "%s", tr->title[0] ? tr->title : "Untitled");

    sb_media_item_t mi;
    memset(&mi, 0, sizeof(mi));
    snprintf(mi.video_id, sizeof(mi.video_id), "%s", tr->video_id);
    snprintf(mi.title, sizeof(mi.title), "%s", tr->title);
    snprintf(mi.subtitle, sizeof(mi.subtitle), "%s", tr->artist);
    snprintf(mi.thumb, sizeof(mi.thumb), "%s", tr->thumb);
    mi.duration = tr->duration;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(_ig_ctx, sizeof(*mu));
    mu->c = c; mu->item = mi;

    sb_now_row_t *nr = sb_now_row_make(_ig_ctx, c, tr->video_id);
    char nbuf[12], dbuf[36] = "", sz[20];
    snprintf(nbuf, sizeof(nbuf), "%d", num);
    sb_off_fmt_bytes(tr->size_bytes, sz, sizeof(sz));
    if (tr->duration > 0.5) {
        int s = (int)(tr->duration + 0.5);
        if (tr->size_bytes > 0u) snprintf(dbuf, sizeof(dbuf), "%s · %d:%02d", sz, s / 60, s % 60);
        else snprintf(dbuf, sizeof(dbuf), "%d:%02d", s / 60, s % 60);
    } else if (tr->size_bytes > 0u) {
        snprintf(dbuf, sizeof(dbuf), "%s", sz);
    }

    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.45f, 0.32f), .gap = rem(0.55f),
        .align_y = IG_CENTER, .radius_rem = 0.45f,
        .active_sig = nr ? nr->sig_active.sig : IG_SIG_NULL,
        .press_bg_tok = IG_TOK_SURFACE_ELEVATED, .inner_rim = 0.08f,
        .hover_bg_tok = IG_TOK_SURFACE_HOVER, .interactive = true, .role = IG_A11Y_ROLE_GROUP,
        .cursor = IG_CURSOR_POINTER, .a11y_label = tu->title, .on_click = sb_off_trk_play_cb, .ud = tu) {
        sb_attach_media_menu(_ig_ctx, ig_builder_parent(_ig_ctx), c, &mi);
        sb_mount_active_bar(_ig_ctx, nr);
        BOX(.w = rem(1.35f), .align_x = IG_CENTER, .pointer_events = IG_PE_NONE) {
            TEXT(nbuf, .role = IG_TYPE_SMALL, .fg_sig = nr ? nr->sig_num_fg.sig : IG_SIG_NULL,
                 .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
        }
        sb_mount_art_box(_ig_ctx, c, tr->thumb, rem(2.1f), rem(2.1f), 0.35f, false);
        COL(.w = grow(1.0f), .gap = rem(0.06f), .pointer_events = IG_PE_NONE) {
            TEXT(tu->title, .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                 .fg_sig = nr ? nr->sig_title_fg.sig : IG_SIG_NULL, .overflow = IG_TEXT_ELLIPSIS);
            if (tr->artist[0]) TEXT(tr->artist, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
        }
        BOX(.dir = IG_DIR_ROW, .gap = rem(0.12f), .align_y = IG_CENTER, .show_on_parent_hover = true) {
            ICON_BUTTON(.icon = IG_ICON_QUEUE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Play next",
                        .tooltip = "Play Next", .stop_click_propagation = true,
                        .on_click = sb_off_trk_next_cb, .ud = tu);
            ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Add to queue",
                        .tooltip = "Add to Queue", .stop_click_propagation = true,
                        .on_click = sb_off_trk_add_cb, .ud = tu);
            ICON_BUTTON(.icon = IG_ICON_RADIO, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Start radio",
                        .tooltip = "Start Radio", .stop_click_propagation = true,
                        .on_click = sb_off_trk_rad_cb, .ud = tu);
            ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                        .size_rem = 1.65f, .icon_rem = 0.78f, .tone = IG_TONE_DANGER,
                        .a11y_label = "Remove from offline", .tooltip = "Remove from Offline",
                        .stop_click_propagation = true, .on_click = sb_off_trk_unpin_cb, .ud = tu);
        }
        if (dbuf[0]) TEXT(dbuf, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
        ICON_BUTTON(.icon = IG_ICON_MORE_HORIZ, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                    .size_rem = 1.65f, .icon_rem = 0.82f, .a11y_label = "More offline track options",
                    .tooltip = "More Options", .stop_click_propagation = true,
                    .on_click = sb_open_media_menu_cb, .ud = mu);
    }
}

/* ig-lint-ok: offline library list (updates only on offline.status/pin/unpin/filter, never on tick) */
static void sb_mount_offline_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const char *flt = c->offline_filter;
    int shown_cols = 0, shown_trks = 0;
    for (int i = 0; i < c->offline_col_count; i++) {
        if (sb_off_str_has(c->offline_cols[i].title, flt) || sb_off_str_has(c->offline_cols[i].subtitle, flt))
            shown_cols++;
    }
    for (int i = 0; i < c->offline_track_count; i++) {
        if (sb_off_str_has(c->offline_tracks[i].title, flt) ||
            sb_off_str_has(c->offline_tracks[i].artist, flt) ||
            sb_off_str_has(c->offline_tracks[i].album, flt))
            shown_trks++;
    }
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.65f), .pad = pad_xy_rem(0.15f, 0.2f)) {
            if (c->offline_col_count == 0 && c->offline_track_count == 0) {
                EMPTY_STATE(.title = "No offline tracks yet",
                            .description = "Save playlists, albums, or tracks to listen without an internet connection.",
                            .icon = IG_ICON_STAR);
            } else if (shown_cols == 0 && shown_trks == 0) {
                EMPTY_STATE(.title = "No matching offline items",
                            .description = "Try a different filter term or clear the filter.",
                            .icon = IG_ICON_SEARCH);
            }
            if (shown_cols > 0) {
                COL(.w = pct(100.0f), .gap = rem(0.35f)) {
                    TEXT("Pinned Collections", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD);
                    for (int i = 0; i < c->offline_col_count; i++) {
                        if (sb_off_str_has(c->offline_cols[i].title, flt) || sb_off_str_has(c->offline_cols[i].subtitle, flt))
                            sb_mount_offline_col_row(ctx, c, &c->offline_cols[i]);
                    }
                }
            }
            if (shown_trks > 0) {
                COL(.w = pct(100.0f), .gap = rem(0.18f)) {
                    char hdr[48];
                    snprintf(hdr, sizeof(hdr), flt[0] ? "Cached Tracks (%d matching)" : "Cached Tracks (%d)", shown_trks);
                    TEXT(hdr, .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
                    int num = 1;
                    for (int i = 0; i < c->offline_track_count; i++) {
                        if (sb_off_str_has(c->offline_tracks[i].title, flt) ||
                            sb_off_str_has(c->offline_tracks[i].artist, flt) ||
                            sb_off_str_has(c->offline_tracks[i].album, flt)) {
                            sb_mount_offline_trk_row(ctx, c, &c->offline_tracks[i], num++);
                        }
                    }
                }
            }
        }
    }
}

static void sb_mount_offline_view(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.45f)) {
            /* Summary, Playback & Storage Bar */
            BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_xy_rem(0.65f, 0.45f), .gap = rem(0.38f),
                .radius_rem = 0.62f, .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE) {
                ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {
                    ROW(.gap = rem(0.34f), .align_y = IG_CENTER) {
                        BOX(.visible_sig = c->sig_offline_has_tracks.sig) {
                            BUTTON("Play All", .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT,
                                   .size_rem = 1.75f, .on_click = sb_off_play_all_cb, .ud = c);
                        }
                        BOX(.visible_sig = c->sig_offline_can_shuffle.sig) {
                            BUTTON("Shuffle", .icon = IG_ICON_SHUFFLE, .variant = IG_BTN_OUTLINE,
                                   .size_rem = 1.75f, .on_click = sb_off_shuffle_cb, .ud = c);
                        }
                        BOX(.visible_sig = c->sig_offline_has_cols.sig) {
                            BUTTON("Resync All", .icon = IG_ICON_REPEAT, .variant = IG_BTN_OUTLINE,
                                   .size_rem = 1.75f, .on_click = sb_off_resync_all_cb, .ud = c);
                        }
                    }
                    COL(.align_x = IG_END, .gap = rem(0.18f)) {
                        TEXT_BIND(c->sig_offline_storage_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
                        BOX(.w = rem(9.0f), .visible_sig = c->sig_offline_has_limit.sig) {
                            PROGRESS_BAR(.value = c->sig_offline_usage_ratio.sig, .w = pct(100.0f), .tone = IG_TONE_ACCENT);
                        }
                    }
                }
                /* Live Download Progress Strip */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .gap = rem(0.24f), .visible_sig = c->sig_offline_downloading.sig) {
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                        ROW(.gap = rem(0.38f), .align_y = IG_CENTER) {
                            SPINNER(.size_rem = 0.8f, .stroke_px = 1.7f, .active_sig = c->sig_offline_downloading.sig, .a11y_label = "Syncing offline");
                            TEXT_BIND(c->sig_offline_dl_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .weight = IG_WEIGHT_MEDIUM, .overflow = IG_TEXT_ELLIPSIS);
                        }
                    }
                    PROGRESS_BAR(.value = c->sig_offline_dl_ratio.sig, .w = pct(100.0f), .tone = IG_TONE_ACCENT);
                }
                /* Offline Error Recovery Strip */
                BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                    .gap = rem(0.45f), .visible_sig = c->sig_offline_has_error.sig) {
                    TEXT_BIND(c->sig_offline_error_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_DANGER_FG, .overflow = IG_TEXT_ELLIPSIS);
                    BUTTON("Retry Sync", .icon = IG_ICON_REPEAT, .size_rem = 1.6f, .variant = IG_BTN_OUTLINE,
                           .tone = IG_TONE_WARNING, .on_click = sb_off_resync_all_cb, .ud = c);
                }
            }
            /* Instant Local Filter Input */
            BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .gap = rem(0.35f), .align_y = IG_CENTER,
                .visible_sig = c->sig_offline_has_tracks.sig) {
                TEXTFIELD(.value_sig = c->sig_offline_filter.sig, .placeholder = "Filter offline collections and tracks...",
                          .w = grow(1.0f), .on_change = sb_off_filter_change,
                          .a11y_label = "Filter offline library", .ud = c);
                BOX(.visible_sig = c->sig_offline_filter_active.sig) {
                    ICON_BUTTON(.icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                                .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Clear offline filter",
                                .on_click = sb_off_filter_clear, .ud = c);
                }
            }
            SCROLL(.w = pct(100.0f), .h = rem(16.8f), .scroll_y = true) {
                REACTIVE_SLOT(c->sig_offline_ver.sig, sb_mount_offline_slot, c);
            }
        }
    }
}

#endif /* OGRE_SWAMPBOX_OFFLINE_H */
