#ifndef OGRE_SWAMPBOX_MENUS_H
#define OGRE_SWAMPBOX_MENUS_H

#include "swampbox_client.h"
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

/* ==================== Zero-Layout Reactive Active Track Binding ==================== */

typedef struct {
    sb_client_t  *c;
    char          video_id[32];
    int           qidx;
    ig_sig_bool_t sig_active;
    ig_sig_rgba_t sig_title_fg;
    ig_sig_rgba_t sig_num_fg;
} sb_now_row_t;

static float sb_srgb_lin(float c) { return (c <= 0.04045f) ? (c / 12.92f) : ((c + 0.055f) / 1.055f) * ((c + 0.055f) / 1.055f); }
static float sb_rel_lum(ig_rgba_t c) { return 0.2126f * sb_srgb_lin(c.r) + 0.7152f * sb_srgb_lin(c.g) + 0.0722f * sb_srgb_lin(c.b); }
static float sb_contrast(ig_rgba_t a, ig_rgba_t b) {
    float la = sb_rel_lum(a), lb = sb_rel_lum(b);
    return (la > lb) ? ((la + 0.05f) / (lb + 0.05f)) : ((lb + 0.05f) / (la + 0.05f));
}
static ig_rgba_t sb_now_accent_fg(const ig_tokens_t *tok, ig_rgba_t acc) {
    ig_rgba_t fg = (acc.a > 0.5f) ? acc : tok->accent_fg;
    ig_rgba_t bg = tok->surface_elevated;
    for (int step = 0; step < 6 && sb_contrast(fg, bg) < 5.2f; step++) {
        fg.r = fg.r + (tok->fg_primary.r - fg.r) * 0.35f;
        fg.g = fg.g + (tok->fg_primary.g - fg.g) * 0.35f;
        fg.b = fg.b + (tok->fg_primary.b - fg.b) * 0.35f;
        fg.a = 1.0f;
    }
    return fg;
}

static void sb_now_row_fx(ig_ctx_t *ctx, void *ud) {
    sb_now_row_t *r = (sb_now_row_t *)ud;
    if (!r || !r->c) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool on = false;
    if (r->qidx >= 0) {
        on = (ig_get(ctx, r->c->sig_queue_index) == r->qidx);
    } else {
        const char *cur = ig_get(ctx, r->c->sig_video_id);
        on = (r->video_id[0] && cur && cur[0] && strcmp(r->video_id, cur) == 0);
    }
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_rgba_t act_fg = sb_now_accent_fg(tok, ig_get(ctx, r->c->sig_accent));
    IG_BATCH(ctx) {
        ig_set(ctx, r->sig_active, on);
        ig_set(ctx, r->sig_title_fg, on ? act_fg : tok->fg_primary);
        ig_set(ctx, r->sig_num_fg,   on ? act_fg : tok->fg_tertiary);
    }
}

static sb_now_row_t *sb_now_row_make(ig_ctx_t *ctx, sb_client_t *c, const char *video_id) {
    if (!ctx || !c || !video_id || !video_id[0]) return NULL;
    sb_now_row_t *r = (sb_now_row_t *)ig_scope_calloc(ctx, 1u, sizeof(*r));
    if (!r) return NULL;
    r->c = c; r->qidx = -1;
    snprintf(r->video_id, sizeof(r->video_id), "%s", video_id);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    bool on = (c->video_id[0] && strcmp(c->video_id, video_id) == 0);
    ig_rgba_t act_fg = sb_now_accent_fg(tok, ig_get(ctx, c->sig_accent));
    r->sig_active   = ig_tsig_bool(ctx, on);
    r->sig_title_fg = ig_tsig_rgba(ctx, on ? act_fg : tok->fg_primary);
    r->sig_num_fg   = ig_tsig_rgba(ctx, on ? act_fg : tok->fg_tertiary);
    ig_effect_create(ctx, sb_now_row_fx, r);
    return r;
}

typedef struct {
    sb_client_t  *c;
    char          video_id[32];
    ig_sig_bool_t sig_pinned;
    ig_sig_t      sig_tone;
    ig_sig_t      sig_icon;
} sb_pin_row_t;

static void sb_pin_row_fx(ig_ctx_t *ctx, void *ud) {
    sb_pin_row_t *r = (sb_pin_row_t *)ud;
    if (!r || !r->c) return;
    (void)ig_get(ctx, r->c->sig_offline_ver);
    ig_set(ctx, r->sig_pinned, sb_client_is_track_pinned(r->c, r->video_id));
}

static sb_pin_row_t *sb_pin_row_make(ig_ctx_t *ctx, sb_client_t *c, const char *video_id) {
    if (!ctx || !c || !video_id || !video_id[0]) return NULL;
    sb_pin_row_t *r = (sb_pin_row_t *)ig_scope_calloc(ctx, 1u, sizeof(*r));
    if (!r) return NULL;
    r->c = c;
    snprintf(r->video_id, sizeof(r->video_id), "%s", video_id);
    r->sig_pinned = ig_tsig_bool(ctx, sb_client_is_track_pinned(c, video_id));
    r->sig_tone   = ig_memo_select_i32(ctx, r->sig_pinned.sig, (int32_t)IG_TONE_SUCCESS, (int32_t)IG_TONE_DEFAULT);
    r->sig_icon   = ig_memo_select_i32(ctx, r->sig_pinned.sig, (int32_t)IG_ICON_PIN_FILL, (int32_t)IG_ICON_PIN);
    ig_effect_create(ctx, sb_pin_row_fx, r);
    return r;
}

static void sb_mount_active_bar(ig_ctx_t *_ig_ctx, sb_now_row_t *nr) {
    if (!nr) return;
    BOX(.w = px(3.0f), .h = rem(1.3f), .radius_rem = 0.15f, .no_shrink = true,
        .bg_sig = nr->sig_title_fg.sig, .visible_sig = nr->sig_active.sig,
        .pointer_events = IG_PE_NONE) {}
}

/* ==================== Reusable Native Context Menus ==================== */

typedef struct { sb_client_t *c; sb_media_item_t item; } sb_menu_item_ud_t;
typedef struct { sb_client_t *c; int qidx; } sb_menu_q_ud_t;

static void sb_mn_play_now(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (m && m->c) sb_client_play_item(m->c, &m->item);
}
static void sb_mn_play_next(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (m && m->c && m->item.video_id[0]) sb_client_queue_play_next(m->c, m->item.video_id, m->item.title);
}
static void sb_mn_queue_add(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (m && m->c && m->item.video_id[0]) sb_client_queue_add(m->c, m->item.video_id, m->item.title);
}
static void sb_mn_play_pl(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (m && m->c && m->item.playlist_id[0]) {
        sb_client_play_video(m->c, NULL, m->item.playlist_id);
        sb_client_toast(m->c, m->item.title[0] ? m->item.title : "Playing collection", IG_TONE_ACCENT);
    }
}
static void sb_mn_item_radio(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (!m || !m->c) return;
    if (m->item.video_id[0]) sb_client_radio_video(m->c, m->item.video_id, m->item.title);
    else sb_client_radio(m->c);
}
static void sb_mn_item_offline(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (!m || !m->c || !m->item.video_id[0]) return;
    if (sb_client_is_track_pinned(m->c, m->item.video_id)) sb_client_unpin_track(m->c, m->item.video_id, m->item.title);
    else sb_client_pin_track(m->c, m->item.video_id, m->item.title);
}
static void sb_mn_copy_item(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (!m || !m->c) return;
    char buf[320];
    if (m->item.title[0] && m->item.subtitle[0]) snprintf(buf, sizeof(buf), "%s — %s", m->item.title, m->item.subtitle);
    else snprintf(buf, sizeof(buf), "%s", m->item.title[0] ? m->item.title : "Swampbox");
    sb_client_copy_text(m->c, buf, "Copied track info");
}

static void sb_mn_col_offline(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (!m || !m->c) return;
    const char *cid = m->item.browse_id[0] ? m->item.browse_id : m->item.playlist_id;
    if (!cid || !cid[0]) return;
    if (strcmp(m->item.playlist_id, "LM") == 0 || strcmp(cid, "VLLM") == 0) cid = "liked";
    const sb_offline_col_t *col = sb_client_find_offline_col(m->c, cid, m->item.playlist_id);
    if (col) sb_client_unpin_collection(m->c, col->id, m->item.title);
    else sb_client_pin_collection(m->c, cid, m->item.kind[0] ? m->item.kind : "playlist", m->item.title, m->item.playlist_id);
}
static void sb_mn_col_resync(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_item_ud_t *m = (sb_menu_item_ud_t *)ud;
    if (!m || !m->c) return;
    const char *cid = m->item.browse_id[0] ? m->item.browse_id : m->item.playlist_id;
    const sb_offline_col_t *col = sb_client_find_offline_col(m->c, cid, m->item.playlist_id);
    if (col) sb_client_resync_collection(m->c, col->id, col->kind, col->title, col->playlist_id);
}

static uint32_t sb_build_media_menu_items(ig_menu_item_t items[8], sb_menu_item_ud_t *mu) {
    const sb_media_item_t *it = &mu->item;
    uint32_t n = 0u;
    if (it->video_id[0]) {
        bool pinned = sb_client_is_track_pinned(mu->c, it->video_id);
        items[n++] = (ig_menu_item_t){ .label = "Play Now",        .icon = IG_ICON_PLAY,  .on_select = sb_mn_play_now,   .ud = mu };
        items[n++] = (ig_menu_item_t){ .label = "Play Next",       .icon = IG_ICON_QUEUE, .on_select = sb_mn_play_next,  .ud = mu };
        items[n++] = (ig_menu_item_t){ .label = "Add to Queue",    .icon = IG_ICON_PLUS,  .on_select = sb_mn_queue_add,  .ud = mu };
        items[n++] = (ig_menu_item_t){ .label = "Start Radio",     .icon = IG_ICON_RADIO, .on_select = sb_mn_item_radio, .ud = mu };
        items[n++] = (ig_menu_item_t){ .label = pinned ? "Remove from Offline" : "Save Offline",
                                       .icon = pinned ? IG_ICON_CHECK : IG_ICON_STAR, .on_select = sb_mn_item_offline, .ud = mu };
        items[n++] = (ig_menu_item_t){ .separator = true };
        items[n++] = (ig_menu_item_t){ .label = "Copy Track Info", .icon = IG_ICON_COPY,  .on_select = sb_mn_copy_item,  .ud = mu };
    } else {
        items[n++] = (ig_menu_item_t){ .label = "Open",            .icon = IG_ICON_MENU,  .on_select = sb_mn_play_now,   .ud = mu };
        if (it->playlist_id[0]) {
            items[n++] = (ig_menu_item_t){ .label = "Play All",    .icon = IG_ICON_PLAY,  .on_select = sb_mn_play_pl,    .ud = mu };
        }
        if (it->browse_id[0] || it->playlist_id[0]) {
            const sb_offline_col_t *col = sb_client_find_offline_col(mu->c, it->browse_id, it->playlist_id);
            if (col) {
                items[n++] = (ig_menu_item_t){ .label = "Resync Offline",      .icon = IG_ICON_REPEAT, .on_select = sb_mn_col_resync,  .ud = mu };
                items[n++] = (ig_menu_item_t){ .label = "Remove from Offline", .icon = IG_ICON_CLOSE,  .on_select = sb_mn_col_offline, .ud = mu };
            } else if (it->playlist_id[0] || strncmp(it->browse_id, "VL", 2) == 0 || strncmp(it->browse_id, "MPRE", 4) == 0) {
                items[n++] = (ig_menu_item_t){ .label = "Save Offline",        .icon = IG_ICON_STAR,   .on_select = sb_mn_col_offline, .ud = mu };
            }
        }
        items[n++] = (ig_menu_item_t){ .separator = true };
        items[n++] = (ig_menu_item_t){ .label = "Copy Title",      .icon = IG_ICON_COPY,  .on_select = sb_mn_copy_item,  .ud = mu };
    }
    return n;
}

static void sb_attach_media_menu(ig_ctx_t *ctx, ig_node_t node, sb_client_t *c, const sb_media_item_t *it) {
    if (!ctx || !c || !it || ig_node_is_null(node)) return;
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ig_scope_alloc(ctx, sizeof(*mu));
    if (!mu) return;
    mu->c = c; mu->item = *it;
    ig_menu_item_t items[8];
    uint32_t n = sb_build_media_menu_items(items, mu);
    ig_node_set_menu(ctx, node, items, n);
}

static void sb_open_media_menu_cb(ig_ev_t *ev, void *ud) {
    sb_menu_item_ud_t *mu = (sb_menu_item_ud_t *)ud;
    if (!ev || !ev->ctx || !mu || !mu->c) return;
    ig_context_menu_t *menu = ig_win_menu(ev->ctx, mu->c->win);
    if (!menu) return;
    ig_menu_item_t items[8];
    uint32_t n = sb_build_media_menu_items(items, mu);
    ig_context_menu_open_at_node(menu, ev->current_target, items, n);
}

static void sb_mn_q_jump(ig_ctx_t *ctx, void *ud) { (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud; if (q && q->c) sb_client_jump_queue(q->c, q->qidx); }
static void sb_mn_q_up(ig_ctx_t *ctx, void *ud)   { (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud; if (q && q->c && q->qidx > 0) sb_client_move_queue(q->c, q->qidx, q->qidx - 1); }
static void sb_mn_q_dn(ig_ctx_t *ctx, void *ud)   { (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud; if (q && q->c && q->qidx + 1 < q->c->queue_count) sb_client_move_queue(q->c, q->qidx, q->qidx + 1); }
static void sb_mn_q_rem(ig_ctx_t *ctx, void *ud)  { (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud; if (q && q->c) sb_client_remove_queue(q->c, q->qidx); }
static void sb_mn_q_radio(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud;
    if (!q || !q->c || q->qidx < 0 || q->qidx >= q->c->queue_count) return;
    const sb_queue_item_t *it = &q->c->queue[q->qidx];
    if (it->video_id[0]) sb_client_radio_video(q->c, it->video_id, it->title);
}
static void sb_mn_q_pin(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud;
    if (!q || !q->c || q->qidx < 0 || q->qidx >= q->c->queue_count) return;
    const sb_queue_item_t *it = &q->c->queue[q->qidx];
    if (!it->video_id[0]) return;
    if (sb_client_is_track_pinned(q->c, it->video_id)) sb_client_unpin_track(q->c, it->video_id, it->title);
    else sb_client_pin_track(q->c, it->video_id, it->title);
}
static void sb_mn_q_copy(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_menu_q_ud_t *q = (sb_menu_q_ud_t *)ud;
    if (!q || !q->c || q->qidx < 0 || q->qidx >= q->c->queue_count) return;
    const sb_queue_item_t *it = &q->c->queue[q->qidx];
    char buf[320];
    if (it->title[0] && it->artist[0]) snprintf(buf, sizeof(buf), "%s — %s", it->title, it->artist);
    else snprintf(buf, sizeof(buf), "%s", it->title[0] ? it->title : "Swampbox");
    sb_client_copy_text(q->c, buf, "Copied track info");
}

static uint32_t sb_build_queue_menu_items(ig_menu_item_t items[9], sb_menu_q_ud_t *qu) {
    uint32_t n = 0u;
    int qidx = qu->qidx;
    const sb_queue_item_t *it = (qidx >= 0 && qidx < qu->c->queue_count) ? &qu->c->queue[qidx] : NULL;
    items[n++] = (ig_menu_item_t){ .label = "Play Now",          .icon = IG_ICON_PLAY,         .on_select = sb_mn_q_jump,  .ud = qu };
    if (it && it->video_id[0]) {
        bool pinned = sb_client_is_track_pinned(qu->c, it->video_id);
        items[n++] = (ig_menu_item_t){ .label = "Start Radio",    .icon = IG_ICON_RADIO,        .on_select = sb_mn_q_radio, .ud = qu };
        items[n++] = (ig_menu_item_t){ .label = pinned ? "Remove from Offline" : "Save Offline", .icon = IG_ICON_STAR, .on_select = sb_mn_q_pin, .ud = qu };
    }
    if (qidx > 0)
        items[n++] = (ig_menu_item_t){ .label = "Move Up",       .icon = IG_ICON_CHEVRON_UP,   .on_select = sb_mn_q_up,    .ud = qu };
    if (qidx + 1 < qu->c->queue_count)
        items[n++] = (ig_menu_item_t){ .label = "Move Down",     .icon = IG_ICON_CHEVRON_DOWN, .on_select = sb_mn_q_dn,    .ud = qu };
    items[n++] = (ig_menu_item_t){ .label = "Copy Track Info",   .icon = IG_ICON_COPY,         .on_select = sb_mn_q_copy,  .ud = qu };
    items[n++] = (ig_menu_item_t){ .separator = true };
    items[n++] = (ig_menu_item_t){ .label = "Remove from Queue", .icon = IG_ICON_CLOSE,        .on_select = sb_mn_q_rem,   .ud = qu };
    return n;
}

static void sb_mn_now_prev(ig_ctx_t *ctx, void *ud)   { (void)ctx; sb_client_transport((sb_client_t *)ud, "previous"); }
static void sb_mn_now_next(ig_ctx_t *ctx, void *ud)   { (void)ctx; sb_client_transport((sb_client_t *)ud, "next"); }
static void sb_mn_now_eq(ig_ctx_t *ctx, void *ud)     { (void)ctx; sb_client_toggle_drawer((sb_client_t *)ud, SB_DRAWER_EQ); }
static void sb_mn_now_lib(ig_ctx_t *ctx, void *ud)    { (void)ctx; sb_client_open_studio((sb_client_t *)ud, SB_TAB_LIBRARY); }
static void sb_mn_now_copy(ig_ctx_t *ctx, void *ud) {
    (void)ctx; sb_client_t *c = (sb_client_t *)ud;
    if (!c) return;
    char buf[320];
    if (c->title[0] && c->artist[0]) snprintf(buf, sizeof(buf), "%s — %s", c->title, c->artist);
    else snprintf(buf, sizeof(buf), "%s", c->title[0] ? c->title : "Swampbox");
    sb_client_copy_text(c, buf, "Copied now playing");
}

static void sb_attach_player_menu(ig_ctx_t *ctx, ig_node_t node, sb_client_t *c) {
    if (!ctx || !c || ig_node_is_null(node)) return;
    const ig_menu_item_t items[] = {
        { .label = "Play / Pause",       .shortcut = "Space",   .icon = IG_ICON_PLAY,      .action = c->act_play },
        { .label = "Next Track",         .shortcut = "N",       .icon = IG_ICON_SKIP_NEXT, .on_select = sb_mn_now_next, .ud = c },
        { .label = "Previous Track",     .shortcut = "P",       .icon = IG_ICON_SKIP_PREV, .on_select = sb_mn_now_prev, .ud = c },
        { .separator = true },
        { .label = "Start Radio Mix",    .shortcut = "Shift+R", .icon = IG_ICON_RADIO,     .action = c->act_radio },
        { .label = "Pin Track Offline",  .icon = IG_ICON_STAR,                             .action = c->act_pin },
        { .label = "10-Band Equalizer",  .shortcut = "E",       .icon = IG_ICON_EQUALIZER, .on_select = sb_mn_now_eq,   .ud = c },
        { .label = "Studio Library",     .icon = IG_ICON_MENU,                             .on_select = sb_mn_now_lib,  .ud = c },
        { .separator = true },
        { .label = "Copy Now Playing",   .icon = IG_ICON_COPY,                             .on_select = sb_mn_now_copy, .ud = c },
    };
    ig_node_set_menu(ctx, node, items, (uint32_t)(sizeof(items) / sizeof(items[0])));
}

/* ==================== Reusable Declarative Artwork Box (Built-in Context LRU + Shimmer) ==================== */

static void sb_mount_art_box_sig(ig_ctx_t *_ig_ctx, ig_sig_t url_sig,
                                 ig_len_t w, ig_len_t h, float radius_rem, bool square_aspect) {
    BOX(.w = w, .h = h, .aspect_ratio = square_aspect ? 1.0f : 0.0f, .radius_rem = radius_rem,
        .bg_tok = IG_TOK_SURFACE_BASE, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE,
        .align_x = IG_CENTER, .align_y = IG_CENTER, .clip_overflow = true,
        .no_shrink = !square_aspect, .pointer_events = IG_PE_NONE) {
        IMAGE(0u, .url_sig = url_sig, .w = pct(100.0f), .h = pct(100.0f),
              .radius_rem = radius_rem, .fit = IG_FIT_COVER,
              .placeholder_skeleton = true, .fallback_icon = IG_ICON_RADIO,
              .decorative = true, .pointer_events = IG_PE_NONE);
    }
}

static void sb_mount_art_box(ig_ctx_t *_ig_ctx, sb_client_t *c, const char *uri,
                             ig_len_t w, ig_len_t h, float radius_rem, bool square_aspect) {
    (void)c;
    const char *safe_url = NULL;
    if (uri && uri[0]) {
        size_t ulen = strlen(uri);
        bool is_abs = (uri[0] == '/');
        char *copy = (char *)ig_scope_alloc(_ig_ctx, ulen + (is_abs ? 8u : 1u));
        if (copy) {
            if (is_abs) snprintf(copy, ulen + 8u, "file://%s", uri);
            else        memcpy(copy, uri, ulen + 1u);
            safe_url = copy;
        }
    }
    BOX(.w = w, .h = h, .aspect_ratio = square_aspect ? 1.0f : 0.0f, .radius_rem = radius_rem,
        .bg_tok = IG_TOK_SURFACE_BASE, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE,
        .align_x = IG_CENTER, .align_y = IG_CENTER, .clip_overflow = true,
        .no_shrink = !square_aspect, .pointer_events = IG_PE_NONE) {
        if (safe_url) {
            IMAGE(0u, .url = safe_url, .w = pct(100.0f), .h = pct(100.0f),
                  .radius_rem = radius_rem, .fit = IG_FIT_COVER,
                  .placeholder_skeleton = true, .fallback_icon = IG_ICON_RADIO,
                  .decorative = true, .pointer_events = IG_PE_NONE);
        } else {
            ICON(IG_ICON_RADIO, .size_rem = 1.05f, .fg_tok = IG_TOK_FG_TERTIARY);
        }
    }
}

/* ==================== Disconnected / Reconnecting Inline Recovery Banner ==================== */

static void sb_banner_reconn_cb(ig_ev_t *ev, void *ud) { (void)ev; sb_client_reconnect((sb_client_t *)ud); }

static void sb_mount_offline_banner(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .pad = pad_xy_rem(0.6f, 0.38f), .gap = rem(0.45f),
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .radius_rem = 0.55f,
            .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE) {
            ROW(.gap = rem(0.42f), .align_y = IG_CENTER, .w = grow(1.0f)) {
                SPINNER(.size_rem = 0.85f, .stroke_px = 1.7f, .active_sig = c->sig_disconnected.sig, .tone = IG_TONE_WARNING, .a11y_label = "Reconnecting");
                TEXT("Daemon offline — reconnecting...", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
            }
            BUTTON("Reconnect", .size_rem = 1.55f, .variant = IG_BTN_TINTED, .tone = IG_TONE_WARNING, .on_click = sb_banner_reconn_cb, .ud = c);
        }
    }
}

#endif /* OGRE_SWAMPBOX_MENUS_H */
