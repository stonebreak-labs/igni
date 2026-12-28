#ifndef IGNI_SITE_SWAMPBOX_MOCK_H
#define IGNI_SITE_SWAMPBOX_MOCK_H

/* ============================================================================================
 * Pure ISO C11 In-Memory Backend for Verbatim Swampbox UI (Native Vulkan + Browser WASM)
 * Implements the full `swampbox_client.h` contract with zero POSIX, sockets, or threads:
 *   - Reuses verbatim `swampbox_signals.h` (derived memos, 70 icons, keyed FOR_STORE lists)
 *   - Deterministic procedural GPU artwork registered via `ig_image_register_url_alias()`
 *   - Real `ig_action_t` optimistic leases + popout-scoped toasts
 *   - Real `ig_resource_t` keyed SWR resources with brief simulated fetch shimmer
 *   - Animated offline collection download/resync progress + storage quota tracking
 *   - Zero idle timers when paused (0% idle CPU/GPU, 0.0000% Dark<->Light roundtrip)
 * ============================================================================================ */

#include "swampbox_client.h"
#include "site_swampbox_catalog.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sb_mock_ext {
    ig_image_t art_imgs[SB_DEMO_ART_COUNT];
    ig_rgba_t  art_accents[SB_DEMO_ART_COUNT];
    int8_t     likes[SB_DEMO_TRACK_COUNT]; /* -1=dislike, 0=none, 1=like */
    bool       pinned[SB_DEMO_TRACK_COUNT];
    ig_timer_t tick_timer;
    ig_timer_t dl_timer;
    int        dl_col_idx;
    int        dl_done;
    int        dl_total;
    char       dl_title[96];
    float      viz_phase;
    float      bar_cur[SB_VIZ_BARS];
    float      wave_cur[SB_VIZ_WAVE];
    bool       signing_in;
    bool       engine_stopped;
    uint32_t   rng;
} sb_mock_ext_t;

static const struct { const char *key; int bands[SB_EQ_BANDS]; int preamp; } k_sb_eq_presets[SB_EQ_PRESETS] = {
    { "flat",     {  0,  0,  0,  0,  0,  0,  0,  0,  0,  0 },  0 },
    { "bass",     {  6,  5,  3,  1,  0,  0,  0,  1,  2,  2 }, -2 },
    { "treble",   {  0,  0,  0,  0,  1,  2,  3,  4,  5,  5 }, -1 },
    { "vocal",    { -2, -1,  0,  2,  4,  4,  3,  1,  0, -1 }, -1 },
    { "loudness", {  5,  4,  1,  0, -1,  0,  1,  2,  4,  5 }, -2 },
};
static const int k_sb_sleep_mins[SB_SLEEP_OPTS] = { 0, 15, 30, 45, 60, -1 };

static void sb_fmt_time(double sec, char *out, size_t cap) {
    int s = (sec > 0.0) ? (int)(sec + 0.5) : 0;
    if (s >= 3600) snprintf(out, cap, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
    else           snprintf(out, cap, "%d:%02d", s / 60, s % 60);
}

static void sb_fmt_bytes(uint64_t bytes, char *out, size_t cap) {
    if (bytes >= 1073741824ull) snprintf(out, cap, "%.1f GB", (double)bytes / 1073741824.0);
    else if (bytes >= 1048576ull) snprintf(out, cap, "%.1f MB", (double)bytes / 1048576.0);
    else if (bytes >= 1024ull) snprintf(out, cap, "%.0f KB", (double)bytes / 1024.0);
    else snprintf(out, cap, "%u B", (unsigned)bytes);
}

static bool sb_ci_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static bool sb_ci_has(const char *hay, const char *needle) {
    if (!hay || !needle || !needle[0]) return true;
    size_t nl = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return true;
    }
    return false;
}

static inline sb_mock_ext_t *sb_ext(const sb_client_t *c) {
    return c ? (sb_mock_ext_t *)(void *)c->alive : NULL;
}

static int sb_demo_find_track_idx(const char *video_id) {
    if (!video_id || !video_id[0]) return -1;
    for (int i = 0; i < SB_DEMO_TRACK_COUNT; i++) {
        if (strcmp(k_sb_demo_tracks[i].video_id, video_id) == 0) return i;
    }
    return -1;
}

static int sb_demo_art_idx_for_uri(const char *uri) {
    if (!uri || strncmp(uri, "art://", 6) != 0) return 0;
    int v = atoi(uri + 6);
    return ((v % SB_DEMO_ART_COUNT) + SB_DEMO_ART_COUNT) % SB_DEMO_ART_COUNT;
}

static void sb_mock_sync_player(sb_client_t *c);
static void sb_mock_sync_queue(sb_client_t *c);
static void sb_mock_sync_offline(sb_client_t *c);
static void sb_mock_sync_nav(sb_client_t *c);
static void sb_mock_sync_config(sb_client_t *c);
static void sb_mock_sync_account(sb_client_t *c);
static void sb_mock_update_tick_timer(sb_client_t *c);

#include "swampbox_signals.h"

/* ==================== Resource Cleanup & Synced Lyrics ==================== */

static void sb_mock_res_free(void *data, void *ud) { (void)ud; free(data); }

void sb_client_refresh_lyric_colors(sb_client_t *c) {
    if (!c || !c->ctx) return;
    const ig_tokens_t *tok = ig_ctx_tokens(c->ctx);
    ig_rgba_t acc = ig_get(c->ctx, c->sig_accent);
    ig_rgba_t act_bg = { acc.r, acc.g, acc.b, 0.16f };
    ig_rgba_t clear  = { 0.0f, 0.0f, 0.0f, 0.0f };
    int32_t act = ig_get(c->ctx, c->sig_lyric_active);
    IG_BATCH(c->ctx) {
        for (int i = 0; i < SB_MAX_LYRIC_LN; i++) {
            bool on = (i == act);
            ig_set(c->ctx, c->sig_lyric_bg[i], on ? act_bg : clear);
            ig_set(c->ctx, c->sig_lyric_fg[i], on ? tok->fg_primary : tok->fg_secondary);
        }
    }
    c->prev_lyric_active = act;
}

static void sb_mock_update_active_lyric(sb_client_t *c) {
    if (!c || !c->ctx || !c->res_lyrics) return;
    const sb_lyrics_data_t *ly = (const sb_lyrics_data_t *)ig_resource_data(c->ctx, c->res_lyrics);
    int32_t act = -1;
    if (ly && ly->synced && ly->line_count > 0) {
        for (int i = 0; i < ly->line_count; i++) {
            if (ly->lines[i].time_sec <= c->position_sec + 0.25) act = i;
            else break;
        }
    }
    if (act == c->prev_lyric_active) return;
    const ig_tokens_t *tok = ig_ctx_tokens(c->ctx);
    ig_rgba_t acc = ig_get(c->ctx, c->sig_accent);
    ig_rgba_t act_bg = { acc.r, acc.g, acc.b, 0.16f };
    ig_rgba_t clear  = { 0.0f, 0.0f, 0.0f, 0.0f };
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_lyric_active, act);
        if (c->prev_lyric_active >= 0 && c->prev_lyric_active < SB_MAX_LYRIC_LN) {
            ig_set(c->ctx, c->sig_lyric_bg[c->prev_lyric_active], clear);
            ig_set(c->ctx, c->sig_lyric_fg[c->prev_lyric_active], tok->fg_secondary);
        }
        if (act >= 0 && act < SB_MAX_LYRIC_LN) {
            ig_set(c->ctx, c->sig_lyric_bg[act], act_bg);
            ig_set(c->ctx, c->sig_lyric_fg[act], tok->fg_primary);
        }
    }
    c->prev_lyric_active = act;
}

static void sb_mock_sync_time(sb_client_t *c) {
    if (!c || !c->ctx) return;
    float prog = (c->duration_sec > 0.5) ? (float)(c->position_sec / c->duration_sec) : 0.0f;
    if (c->seeking) prog = c->seek_preview;
    if (prog < 0.0f) prog = 0.0f; else if (prog > 1.0f) prog = 1.0f;
    char pos[24];
    sb_fmt_time(c->seeking ? (double)prog * c->duration_sec : c->position_sec, pos, sizeof(pos));
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_progress, prog);
        ig_set(c->ctx, c->sig_pos, pos);
    }
    sb_mock_update_active_lyric(c);
}

static void sb_mock_record_history(sb_client_t *c) {
    if (!c || !c->video_id[0] || !c->title[0]) return;
    if (c->history_count > 0 && strcmp(c->history[0].video_id, c->video_id) == 0) return;
    int existing = -1;
    for (int i = 0; i < c->history_count; i++) {
        if (strcmp(c->history[i].video_id, c->video_id) == 0) { existing = i; break; }
    }
    int end = (existing >= 0) ? existing : (c->history_count < SB_MAX_HISTORY ? c->history_count++ : SB_MAX_HISTORY - 1);
    for (int i = end; i > 0; i--) c->history[i] = c->history[i - 1];
    sb_queue_item_t *h = &c->history[0];
    memset(h, 0, sizeof(*h));
    snprintf(h->video_id, sizeof(h->video_id), "%s", c->video_id);
    snprintf(h->title, sizeof(h->title), "%s", c->title);
    snprintf(h->artist, sizeof(h->artist), "%s", c->artist);
    snprintf(h->album, sizeof(h->album), "%s", c->album);
    snprintf(h->thumb, sizeof(h->thumb), "%s", c->thumb);
    h->duration = c->duration_sec;
    h->row_key  = ig_hash_str(h->video_id);
    if (c->ctx) {
        if (c->history_store) ig_list_store_reconcile(c->ctx, c->history_store, c->history, (uint32_t)c->history_count);
        ig_set(c->ctx, c->sig_history_ver, ig_get(c->ctx, c->sig_history_ver) + 1);
    }
}

static void sb_mock_assign_queue_keys(sb_client_t *c) {
    for (int i = 0; i < c->queue_count; i++) {
        uint32_t occ = 0u;
        for (int j = 0; j < i; j++) {
            if (strcmp(c->queue[j].video_id, c->queue[i].video_id) == 0) occ++;
        }
        uint64_t base = ig_hash_str(c->queue[i].video_id[0] ? c->queue[i].video_id : c->queue[i].title);
        c->queue[i].row_key = base ^ ((uint64_t)occ * 0x9e3779b97f4a7c15ull);
        if (c->queue[i].row_key == 0u) c->queue[i].row_key = (uint64_t)(i + 1);
    }
}

static void sb_mock_fill_qitem(sb_queue_item_t *dst, int ti) {
    memset(dst, 0, sizeof(*dst));
    const sb_demo_track_t *t = &k_sb_demo_tracks[((ti % SB_DEMO_TRACK_COUNT) + SB_DEMO_TRACK_COUNT) % SB_DEMO_TRACK_COUNT];
    snprintf(dst->video_id, sizeof(dst->video_id), "%s", t->video_id);
    snprintf(dst->title, sizeof(dst->title), "%s", t->title);
    snprintf(dst->artist, sizeof(dst->artist), "%s", t->artist);
    snprintf(dst->album, sizeof(dst->album), "%s", t->album);
    snprintf(dst->thumb, sizeof(dst->thumb), "%s", t->art_uri);
    dst->duration = t->duration_sec;
}

static void sb_mock_rebuild_offline_tracks(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!e) return;
    c->offline_count = 0;
    c->offline_track_count = 0;
    c->offline_total_bytes = 0u;
    bool cached[SB_DEMO_TRACK_COUNT] = { 0 };
    for (int i = 0; i < SB_DEMO_TRACK_COUNT; i++) if (e->pinned[i]) cached[i] = true;
    for (int ci = 0; ci < c->offline_col_count; ci++) {
        const sb_offline_col_t *col = &c->offline_cols[ci];
        int synced = 0;
        for (int pi = 0; pi < SB_DEMO_PL_COUNT; pi++) {
            if (strcmp(k_sb_demo_playlists[pi].id, col->id) == 0) {
                for (int k = 0; k < k_sb_demo_playlists[pi].track_count; k++) {
                    cached[k_sb_demo_playlists[pi].track_indices[k]] = true;
                    synced++;
                }
            }
        }
        for (int ai = 0; ai < SB_DEMO_ALBUM_COUNT; ai++) {
            if (strcmp(k_sb_demo_albums[ai].id, col->id) == 0) {
                for (int k = 0; k < k_sb_demo_albums[ai].track_count; k++) {
                    cached[k_sb_demo_albums[ai].track_indices[k]] = true;
                    synced++;
                }
            }
        }
        if (synced > 0) { c->offline_cols[ci].total_count = synced; c->offline_cols[ci].cached_count = synced; }
    }
    for (int i = 0; i < SB_DEMO_TRACK_COUNT; i++) {
        if (!cached[i]) continue;
        const sb_demo_track_t *t = &k_sb_demo_tracks[i];
        snprintf(c->offline_ids[c->offline_count++], sizeof(c->offline_ids[0]), "%s", t->video_id);
        sb_offline_track_t *ot = &c->offline_tracks[c->offline_track_count++];
        memset(ot, 0, sizeof(*ot));
        snprintf(ot->video_id, sizeof(ot->video_id), "%s", t->video_id);
        snprintf(ot->title, sizeof(ot->title), "%s", t->title);
        snprintf(ot->artist, sizeof(ot->artist), "%s", t->artist);
        snprintf(ot->album, sizeof(ot->album), "%s", t->album);
        snprintf(ot->thumb, sizeof(ot->thumb), "%s", t->art_uri);
        ot->duration = t->duration_sec;
        ot->size_bytes = t->size_bytes;
        ot->pinned_direct = e->pinned[i];
        c->offline_total_bytes += t->size_bytes;
    }
}

static void sb_mock_sync_offline(sb_client_t *c) {
    if (!c || !c->ctx) return;
    sb_mock_rebuild_offline_tracks(c);
    char off_str[64], off_stor[96], sz[24], max_sz[24], sum[64], dl[96];
    int off_n = c->offline_track_count;
    sb_fmt_bytes(c->offline_total_bytes, sz, sizeof(sz));
    snprintf(off_str, sizeof(off_str), "%d cached · %s", off_n, sz);
    snprintf(sum, sizeof(sum), "%d %s  ·  %s", off_n, off_n == 1 ? "track" : "tracks", sz);
    float usage = 0.0f;
    if (c->offline_max_bytes > 0u) {
        sb_fmt_bytes(c->offline_max_bytes, max_sz, sizeof(max_sz));
        snprintf(off_stor, sizeof(off_stor), "%s / %s  ·  %d %s", sz, max_sz, off_n, off_n == 1 ? "track" : "tracks");
        usage = (float)((double)c->offline_total_bytes / (double)c->offline_max_bytes);
        if (usage > 1.0f) usage = 1.0f;
    } else {
        snprintf(off_stor, sizeof(off_stor), "%s used  ·  %d %s  ·  Unlimited", sz, off_n, off_n == 1 ? "track" : "tracks");
    }
    bool liked_pin = sb_client_is_collection_pinned(c, "liked");
    bool cur_pin   = sb_client_is_track_pinned(c, c->video_id);
    c->offline = cur_pin;
    sb_mock_ext_t *e = sb_ext(c);
    float dl_ratio = (c->offline_total_queued > 0) ? ((float)c->offline_completed / (float)c->offline_total_queued) : 0.0f;
    if (c->offline_downloading) {
        const char *dlt = (e && e->dl_title[0]) ? e->dl_title : "offline";
        snprintf(dl, sizeof(dl), "Syncing %s (%d/%d)...", dlt,
                 c->offline_completed, c->offline_total_queued > 0 ? c->offline_total_queued : 1);
    } else dl[0] = '\0';
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_offline_count_str, off_str);
        ig_set(c->ctx, c->sig_offline_summary, sum);
        ig_set(c->ctx, c->sig_offline_storage_str, off_stor);
        ig_set(c->ctx, c->sig_offline_has_tracks, off_n > 0);
        ig_set(c->ctx, c->sig_offline_can_shuffle, off_n > 1);
        ig_set(c->ctx, c->sig_offline_has_cols, c->offline_col_count > 0);
        ig_set(c->ctx, c->sig_offline_has_limit, c->offline_max_bytes > 0u);
        ig_set(c->ctx, c->sig_offline_usage_ratio, usage);
        ig_set(c->ctx, c->sig_offline_downloading, c->offline_downloading);
        ig_set(c->ctx, c->sig_offline_dl_ratio, dl_ratio);
        ig_set(c->ctx, c->sig_offline_dl_str, dl);
        ig_set(c->ctx, c->sig_offline_error_str, c->offline_last_error);
        ig_set(c->ctx, c->sig_liked_pinned, liked_pin);
        ig_set(c->ctx, c->sig_liked_pin_label, liked_pin ? "Liked Saved Offline" : "Save Liked Offline");
        ig_set(c->ctx, c->sig_track_pinned, cur_pin);
        ig_set(c->ctx, c->sig_offline_ver, ig_get(c->ctx, c->sig_offline_ver) + 1);
        for (int s = 0; s < SB_UPNEXT_MAX; s++) {
            int qi = c->upnext_qidx[s];
            ig_set(c->ctx, c->sig_upnext_pinned[s], (qi >= 0 && qi < c->queue_count) && sb_client_is_track_pinned(c, c->queue[qi].video_id));
        }
    }
}

static void sb_mock_sync_queue(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    sb_mock_assign_queue_keys(c);
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_queue_index, c->queue_index);
        for (int i = 0; i < SB_DISC_SLOTS; i++) {
            int qi = c->queue_index + (i - 2);
            ig_image_t img = IG_IMAGE_NULL;
            if (qi >= 0 && qi < c->queue_count) img = e->art_imgs[sb_demo_art_idx_for_uri(c->queue[qi].thumb)];
            ig_set(c->ctx, c->sig_disc_img[i], (int32_t)img);
        }
        int base = (c->queue_index >= 0) ? (c->queue_index + 1) : 0;
        int shown = 0;
        for (int s = 0; s < SB_UPNEXT_MAX; s++) {
            int qi = base + s;
            bool vis = (qi >= 0 && qi < c->queue_count);
            c->upnext_qidx[s] = vis ? qi : -1;
            ig_set(c->ctx, c->sig_upnext_vis[s], vis);
            if (vis) {
                shown++;
                ig_set(c->ctx, c->sig_upnext_title[s], c->queue[qi].title);
                char sub[192], dur[24];
                sb_fmt_time(c->queue[qi].duration, dur, sizeof(dur));
                snprintf(sub, sizeof(sub), "%s  ·  %s", c->queue[qi].artist, dur);
                ig_set(c->ctx, c->sig_upnext_sub[s], sub);
                ig_set(c->ctx, c->sig_upnext_pinned[s], sb_client_is_track_pinned(c, c->queue[qi].video_id));
                ig_set(c->ctx, c->sig_upnext_img[s], (int32_t)e->art_imgs[sb_demo_art_idx_for_uri(c->queue[qi].thumb)]);
            } else {
                ig_set(c->ctx, c->sig_upnext_pinned[s], false);
                ig_set(c->ctx, c->sig_upnext_img[s], 0);
            }
        }
        int rem_q = (c->queue_count > base) ? (c->queue_count - base) : 0;
        char qstr[32]; snprintf(qstr, sizeof(qstr), "%d queued", rem_q);
        ig_set(c->ctx, c->sig_queue_count_str, qstr);
        ig_set(c->ctx, c->sig_has_upnext, shown > 0);
        if (c->queue_store) ig_list_store_reconcile(c->ctx, c->queue_store, c->queue, (uint32_t)c->queue_count);
        ig_set(c->ctx, c->sig_queue_ver, ig_get(c->ctx, c->sig_queue_ver) + 1);
    }
}

static void sb_mock_sync_player(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    const ig_tokens_t *tok = ig_ctx_tokens(c->ctx);
    int ai = sb_demo_art_idx_for_uri(c->thumb);
    c->art_img = e->art_imgs[ai];
    char dur[24], vol[16], sub[280];
    sb_fmt_time(c->duration_sec, dur, sizeof(dur));
    snprintf(vol, sizeof(vol), "%d%%", c->muted ? 0 : c->volume);
    bool distinct_album = c->album[0] && (!c->title[0] || !sb_ci_eq(c->album, c->title));
    if (c->artist[0] && distinct_album) snprintf(sub, sizeof(sub), "%s  ·  %s", c->artist, c->album);
    else if (c->artist[0]) snprintf(sub, sizeof(sub), "%s", c->artist);
    else snprintf(sub, sizeof(sub), "Ready to play");

    bool is_one = (strcmp(c->repeat_mode, "ONE") == 0);
    bool rep_on = (strcmp(c->repeat_mode, "NONE") != 0);
    bool liked = (strcmp(c->like_status, "LIKE") == 0);
    bool disliked = (strcmp(c->like_status, "DISLIKE") == 0);
    bool pinned = sb_client_is_track_pinned(c, c->video_id);
    c->offline = pinned;

    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_video_id, c->video_id);
        ig_set(c->ctx, c->sig_title, c->title[0] ? c->title : "Swampbox");
        ig_set(c->ctx, c->sig_artist, c->artist);
        ig_set(c->ctx, c->sig_album, distinct_album ? c->album : "");
        ig_set(c->ctx, c->sig_subtitle, sub);
        ig_set(c->ctx, c->sig_dur, dur);
        ig_set(c->ctx, c->sig_vol_str, vol);
        ig_set(c->ctx, c->sig_codec, c->codec[0] ? c->codec : "Opus 256k");
        ig_set(c->ctx, c->sig_has_album, distinct_album);
        ig_set(c->ctx, c->sig_no_art, ig_image_is_null(c->art_img));
        ig_set(c->ctx, c->sig_art_img, (int32_t)c->art_img);
        ig_set(c->ctx, c->sig_accent, e->art_accents[ai]);
        ig_set(c->ctx, c->sig_vol, (float)(c->muted ? 0 : c->volume));
        ig_set(c->ctx, c->sig_playing, c->playing);
        ig_set(c->ctx, c->sig_muted, c->muted);
        ig_set(c->ctx, c->sig_shuffle, c->shuffle);
        ig_set(c->ctx, c->sig_liked, liked);
        ig_set(c->ctx, c->sig_disliked, disliked);
        ig_set(c->ctx, c->sig_bar_art_op, c->playing ? 1.0f : 0.45f);
        ig_set(c->ctx, c->sig_track_pinned, pinned);
        ig_set(c->ctx, c->sig_repeat_on, rep_on);
        ig_set(c->ctx, c->sig_repeat_icon, (int32_t)(is_one ? IG_ICON_REPEAT_ONE : IG_ICON_REPEAT));
        ig_set(c->ctx, c->sig_vol_icon, (int32_t)((c->muted || c->volume == 0) ? IG_ICON_VOLUME_MUTE : IG_ICON_VOLUME));
        ig_set(c->ctx, c->sig_status_bg, c->playing ? tok->success_fg : tok->accent_fg);
        ig_set(c->ctx, c->sig_connected, true);
        ig_set(c->ctx, c->sig_disconnected, false);
        ig_set(c->ctx, c->sig_reconnecting, false);
        ig_set(c->ctx, c->sig_conn_label, "LIVE DEMO");
    }
    sb_mock_sync_time(c);
    sb_client_refresh_lyric_colors(c);
}

static void sb_mock_sync_nav(sb_client_t *c) {
    if (!c || !c->ctx) return;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_studio_open, c->studio_open);
        ig_set(c->ctx, c->sig_studio_tab, c->studio_tab);
        ig_set(c->ctx, c->sig_browse_active, c->browse_depth > 0);
        ig_set(c->ctx, c->sig_browse_title, c->browse_depth > 0 ? c->browse_stack[c->browse_depth - 1].title : "");
    }
}

static void sb_mock_sync_config(sb_client_t *c) {
    if (!c || !c->ctx) return;
    static const int k_cf[4] = { 0, 2, 4, 6 };
    static const uint32_t k_mb[5] = { 512u, 1024u, 2048u, 5120u, 0u };
    int cfi = 0, mbi = 2;
    for (int i = 0; i < 4; i++) if (k_cf[i] == c->cfg_crossfade_secs) cfi = i;
    for (int i = 0; i < 5; i++) if (k_mb[i] == c->offline_max_mb) mbi = i;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_cfg_normalize, c->cfg_normalize);
        ig_set(c->ctx, c->sig_cfg_trim_silence, c->cfg_trim_silence);
        ig_set(c->ctx, c->sig_cfg_start_paused, c->cfg_start_paused);
        ig_set(c->ctx, c->sig_crossfade_idx, cfi);
        ig_set(c->ctx, c->sig_offline_limit_idx, mbi);
        ig_set(c->ctx, c->sig_settings_sec, c->settings_section);
    }
}

static void sb_mock_sync_account(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx) return;
    bool stopped = e ? e->engine_stopped : false;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_signed_in, c->signed_in);
        ig_set(c->ctx, c->sig_signing_in, e ? e->signing_in : false);
        ig_set(c->ctx, c->sig_acct_name, c->acct_name);
        ig_set(c->ctx, c->sig_acct_handle, c->acct_handle);
        ig_set(c->ctx, c->sig_engine_stopped, stopped);
        ig_set(c->ctx, c->sig_engine_str, stopped ? "Swampbox paused" : "Swampbox v0.5.0 · In-Memory Demo");
        ig_set(c->ctx, c->sig_has_multi_channels, c->channel_count > 1);
        if (c->channels_store) ig_list_store_reconcile(c->ctx, c->channels_store, c->channels, (uint32_t)c->channel_count);
        ig_set(c->ctx, c->sig_channels_ver, ig_get(c->ctx, c->sig_channels_ver) + 1);
    }
}

static void sb_mock_load_current_from_queue(sb_client_t *c, bool start_playing) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !e || c->queue_count <= 0) return;
    if (c->queue_index < 0) c->queue_index = 0;
    if (c->queue_index >= c->queue_count) c->queue_index = c->queue_count - 1;
    const sb_queue_item_t *q = &c->queue[c->queue_index];
    int ti = sb_demo_find_track_idx(q->video_id);
    if (ti < 0) ti = 0;
    const sb_demo_track_t *t = &k_sb_demo_tracks[ti];
    snprintf(c->video_id, sizeof(c->video_id), "%s", t->video_id);
    snprintf(c->title, sizeof(c->title), "%s", t->title);
    snprintf(c->artist, sizeof(c->artist), "%s", t->artist);
    snprintf(c->album, sizeof(c->album), "%s", t->album);
    snprintf(c->thumb, sizeof(c->thumb), "%s", t->art_uri);
    snprintf(c->codec, sizeof(c->codec), "%s", t->codec);
    c->duration_sec = t->duration_sec;
    c->position_sec = 0.0;
    c->playing = start_playing;
    snprintf(c->like_status, sizeof(c->like_status), "%s",
             e->likes[ti] > 0 ? "LIKE" : (e->likes[ti] < 0 ? "DISLIKE" : "INDIFFERENT"));
    if (c->act_like) ig_action_clear_lease(c->ctx, c->act_like);
    if (c->act_dislike) ig_action_clear_lease(c->ctx, c->act_dislike);
    sb_mock_record_history(c);
    sb_mock_sync_player(c);
    sb_mock_sync_queue(c);
    sb_mock_update_tick_timer(c);
    if (c->res_lyrics) ig_resource_refetch(c->ctx, c->res_lyrics);
}

/* ==================== Simulated Async Resources (Real SWR + Shimmer) ==================== */

static void sb_mock_fill_track_item(sb_media_item_t *it, int ti) {
    memset(it, 0, sizeof(*it));
    const sb_demo_track_t *t = &k_sb_demo_tracks[((ti % SB_DEMO_TRACK_COUNT) + SB_DEMO_TRACK_COUNT) % SB_DEMO_TRACK_COUNT];
    snprintf(it->video_id, sizeof(it->video_id), "%s", t->video_id);
    snprintf(it->title, sizeof(it->title), "%s", t->title);
    snprintf(it->subtitle, sizeof(it->subtitle), "%s", t->artist);
    snprintf(it->thumb, sizeof(it->thumb), "%s", t->art_uri);
    snprintf(it->kind, sizeof(it->kind), "song");
    it->duration = t->duration_sec;
}

static void sb_mock_fill_col_item(sb_media_item_t *it, const sb_demo_collection_t *col) {
    memset(it, 0, sizeof(*it));
    snprintf(it->browse_id, sizeof(it->browse_id), "%s", col->id);
    snprintf(it->playlist_id, sizeof(it->playlist_id), "%s", col->playlist_id);
    snprintf(it->title, sizeof(it->title), "%s", col->title);
    snprintf(it->subtitle, sizeof(it->subtitle), "%s", col->subtitle);
    snprintf(it->thumb, sizeof(it->thumb), "art://%d", col->art_idx);
    snprintf(it->kind, sizeof(it->kind), "%s", col->kind);
}

static void sb_mock_fetch_home(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx; (void)ud;
    sb_page_data_t *pg = (sb_page_data_t *)calloc(1u, sizeof(*pg));
    if (!pg) { ig_resource_reject(req, "Out of memory"); return; }
    pg->shelf_count = 2;
    snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Quick Picks");
    pg->shelves[0].count = 6;
    for (int i = 0; i < 6; i++) sb_mock_fill_track_item(&pg->shelves[0].items[i], i);
    snprintf(pg->shelves[1].title, sizeof(pg->shelves[1].title), "Featured Mixes & Albums");
    pg->shelves[1].count = SB_DEMO_PL_COUNT + 2;
    for (int i = 0; i < SB_DEMO_PL_COUNT; i++) sb_mock_fill_col_item(&pg->shelves[1].items[i], &k_sb_demo_playlists[i]);
    for (int i = 0; i < 2; i++) sb_mock_fill_col_item(&pg->shelves[1].items[SB_DEMO_PL_COUNT + i], &k_sb_demo_albums[i]);
    ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
}

static void sb_mock_fetch_library(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    int sec = (c && ctx) ? (int)ig_get(ctx, c->sig_lib_remote_sec) : 0;
    sb_page_data_t *pg = (sb_page_data_t *)calloc(1u, sizeof(*pg));
    if (!pg) { ig_resource_reject(req, "Out of memory"); return; }
    pg->shelf_count = 1;
    if (sec == 0) {
        snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Your Playlists");
        pg->shelves[0].count = SB_DEMO_PL_COUNT;
        for (int i = 0; i < SB_DEMO_PL_COUNT; i++) sb_mock_fill_col_item(&pg->shelves[0].items[i], &k_sb_demo_playlists[i]);
    } else if (sec == 1) {
        snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Liked Songs");
        sb_mock_ext_t *e = sb_ext(c);
        for (int i = 0; i < SB_DEMO_TRACK_COUNT; i++) {
            if (!e || e->likes[i] > 0) sb_mock_fill_track_item(&pg->shelves[0].items[pg->shelves[0].count++], i);
        }
    } else if (sec == 2) {
        snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Saved Albums");
        pg->shelves[0].count = SB_DEMO_ALBUM_COUNT;
        for (int i = 0; i < SB_DEMO_ALBUM_COUNT; i++) sb_mock_fill_col_item(&pg->shelves[0].items[i], &k_sb_demo_albums[i]);
    } else {
        snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Subscribed Artists");
        pg->shelves[0].count = SB_DEMO_ARTIST_COUNT;
        for (int i = 0; i < SB_DEMO_ARTIST_COUNT; i++) sb_mock_fill_col_item(&pg->shelves[0].items[i], &k_sb_demo_artists[i]);
    }
    ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
}

static void sb_mock_fetch_search(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const char *q = (c && ctx) ? ig_get(ctx, c->sig_search_query) : "";
    if (!q) q = "";
    int flt = c ? c->search_filter : 0;
    sb_page_data_t *pg = (sb_page_data_t *)calloc(1u, sizeof(*pg));
    if (!pg) { ig_resource_reject(req, "Out of memory"); return; }
    if (!q[0]) {
        pg->shelf_count = 1;
        snprintf(pg->shelves[0].title, sizeof(pg->shelves[0].title), "Suggested Tracks");
        pg->shelves[0].count = 6;
        for (int i = 0; i < 6; i++) sb_mock_fill_track_item(&pg->shelves[0].items[i], i);
        ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
        return;
    }
    if (flt == 0 || flt == 1) {
        sb_shelf_t *sh = &pg->shelves[pg->shelf_count];
        snprintf(sh->title, sizeof(sh->title), "Songs");
        for (int i = 0; i < SB_DEMO_TRACK_COUNT && sh->count < SB_MAX_SHELF_IT; i++) {
            const sb_demo_track_t *t = &k_sb_demo_tracks[i];
            if (sb_ci_has(t->title, q) || sb_ci_has(t->artist, q) || sb_ci_has(t->album, q)) {
                sb_mock_fill_track_item(&sh->items[sh->count++], i);
            }
        }
        if (sh->count > 0) pg->shelf_count++;
    }
    if (flt == 0 || flt == 2 || flt == 4) {
        sb_shelf_t *sh = &pg->shelves[pg->shelf_count];
        snprintf(sh->title, sizeof(sh->title), "Playlists & Albums");
        for (int i = 0; i < SB_DEMO_PL_COUNT && sh->count < SB_MAX_SHELF_IT; i++) {
            if (sb_ci_has(k_sb_demo_playlists[i].title, q) || sb_ci_has(k_sb_demo_playlists[i].subtitle, q))
                sb_mock_fill_col_item(&sh->items[sh->count++], &k_sb_demo_playlists[i]);
        }
        for (int i = 0; i < SB_DEMO_ALBUM_COUNT && sh->count < SB_MAX_SHELF_IT; i++) {
            if (sb_ci_has(k_sb_demo_albums[i].title, q) || sb_ci_has(k_sb_demo_albums[i].subtitle, q))
                sb_mock_fill_col_item(&sh->items[sh->count++], &k_sb_demo_albums[i]);
        }
        if (sh->count > 0) pg->shelf_count++;
    }
    if (flt == 0 || flt == 3) {
        sb_shelf_t *sh = &pg->shelves[pg->shelf_count];
        snprintf(sh->title, sizeof(sh->title), "Artists");
        for (int i = 0; i < SB_DEMO_ARTIST_COUNT && sh->count < SB_MAX_SHELF_IT; i++) {
            if (sb_ci_has(k_sb_demo_artists[i].title, q)) sb_mock_fill_col_item(&sh->items[sh->count++], &k_sb_demo_artists[i]);
        }
        if (sh->count > 0) pg->shelf_count++;
    }
    ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
}

static const sb_demo_collection_t *sb_mock_find_col(const char *id) {
    if (!id || !id[0]) return NULL;
    for (int i = 0; i < SB_DEMO_PL_COUNT; i++) if (strcmp(k_sb_demo_playlists[i].id, id) == 0 || strcmp(k_sb_demo_playlists[i].playlist_id, id) == 0) return &k_sb_demo_playlists[i];
    for (int i = 0; i < SB_DEMO_ALBUM_COUNT; i++) if (strcmp(k_sb_demo_albums[i].id, id) == 0 || strcmp(k_sb_demo_albums[i].playlist_id, id) == 0) return &k_sb_demo_albums[i];
    for (int i = 0; i < SB_DEMO_ARTIST_COUNT; i++) if (strcmp(k_sb_demo_artists[i].id, id) == 0 || strcmp(k_sb_demo_artists[i].playlist_id, id) == 0) return &k_sb_demo_artists[i];
    return NULL;
}

static void sb_mock_fetch_browse(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const char *bid = (c && ctx) ? ig_get(ctx, c->sig_browse_id) : "";
    const sb_demo_collection_t *col = sb_mock_find_col(bid);
    if (!col) col = &k_sb_demo_playlists[0];
    sb_page_data_t *pg = (sb_page_data_t *)calloc(1u, sizeof(*pg));
    if (!pg) { ig_resource_reject(req, "Out of memory"); return; }
    snprintf(pg->browse_id, sizeof(pg->browse_id), "%s", col->id);
    snprintf(pg->kind, sizeof(pg->kind), "%s", col->kind);
    snprintf(pg->title, sizeof(pg->title), "%s", col->title);
    snprintf(pg->subtitle, sizeof(pg->subtitle), "%s", col->subtitle);
    snprintf(pg->thumb, sizeof(pg->thumb), "art://%d", col->art_idx);
    snprintf(pg->playlist_id, sizeof(pg->playlist_id), "%s", col->playlist_id);
    pg->is_playlist = (strcmp(col->kind, "playlist") == 0);
    pg->track_count = col->track_count;
    for (int i = 0; i < col->track_count; i++) sb_mock_fill_track_item(&pg->tracks[i], col->track_indices[i]);
    ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
}

static void sb_mock_fetch_lyrics(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx;
    sb_client_t *c = (sb_client_t *)ud;
    sb_lyrics_data_t *ly = (sb_lyrics_data_t *)calloc(1u, sizeof(*ly));
    if (!ly) { ig_resource_reject(req, "Out of memory"); return; }
    ly->synced = true;
    int n = (int)(sizeof(k_sb_demo_lyrics) / sizeof(k_sb_demo_lyrics[0]));
    ly->line_count = n;
    for (int i = 0; i < n; i++) {
        ly->lines[i].time_sec = k_sb_demo_lyrics[i].time_sec;
        snprintf(ly->lines[i].text, sizeof(ly->lines[i].text), "%s", k_sb_demo_lyrics[i].text);
    }
    ig_resource_resolve(req, ly, sb_mock_res_free, NULL);
    if (c) { c->prev_lyric_active = -2; sb_mock_update_active_lyric(c); }
}

static void sb_mock_fetch_history(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx; (void)ud;
    sb_page_data_t *pg = (sb_page_data_t *)calloc(1u, sizeof(*pg));
    if (!pg) { ig_resource_reject(req, "Out of memory"); return; }
    pg->track_count = 6;
    for (int i = 0; i < 6; i++) sb_mock_fill_track_item(&pg->tracks[i], i);
    ig_resource_resolve(req, pg, sb_mock_res_free, NULL);
}

static void sb_mock_fetch_sinks(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    (void)ctx;
    sb_client_t *c = (sb_client_t *)ud;
    sb_sink_list_t *sl = (sb_sink_list_t *)calloc(1u, sizeof(*sl));
    if (!sl) { ig_resource_reject(req, "Out of memory"); return; }
    sl->count = c ? c->sink_count : 0;
    if (c && c->sink_count > 0) memcpy(sl->items, c->sinks, sizeof(sb_sink_t) * (size_t)c->sink_count);
    ig_resource_resolve(req, sl, sb_mock_res_free, NULL);
}

/* ==================== Active-Only Playback, Sleep & Download Timers ==================== */

static void sb_mock_on_tick(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    sb_client_t *c = (sb_client_t *)ud;
    if (!c) return;
    bool changed = false;
    if (c->playing && !c->seeking) {
        c->position_sec += 0.25;
        if (c->duration_sec > 0.5 && c->position_sec >= c->duration_sec) {
            if (c->sleep_end_of_track) {
                c->sleep_end_of_track = false;
                c->playing = false;
                c->position_sec = 0.0;
                sb_sync_sleep_state(c);
                sb_mock_sync_player(c);
                sb_client_toast(c, "Sleep timer paused playback", IG_TONE_ACCENT);
            } else if (strcmp(c->repeat_mode, "ONE") == 0) {
                c->position_sec = 0.0;
            } else {
                sb_client_transport(c, "next");
            }
        }
        changed = true;
    }
    if (c->sleep_remaining_sec > 0.5) {
        c->sleep_remaining_sec -= 0.25;
        c->sleep_fading = (c->sleep_remaining_sec <= 15.0);
        if (c->sleep_remaining_sec <= 0.5) {
            c->sleep_remaining_sec = 0.0;
            c->sleep_minutes = 0;
            c->sleep_fading = false;
            c->playing = false;
            sb_mock_sync_player(c);
            sb_client_toast(c, "Sleep timer paused playback", IG_TONE_ACCENT);
        }
        sb_sync_sleep_state(c);
    }
    if (changed) sb_mock_sync_time(c);
    sb_mock_update_tick_timer(c);
}

static void sb_mock_update_tick_timer(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    bool need = c->playing || (c->sleep_remaining_sec > 0.5);
    if (need && ig_timer_is_null(e->tick_timer)) {
        ig_scope_push(c->ctx, c->client_scope);
        e->tick_timer = ig_timer_every(c->ctx, 250u, sb_mock_on_tick, c);
        ig_scope_pop(c->ctx);
    } else if (!need && !ig_timer_is_null(e->tick_timer)) {
        ig_timer_cancel(c->ctx, e->tick_timer);
        e->tick_timer = IG_TIMER_NULL;
    }
}

static void sb_mock_on_dl_step(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    sb_client_t *c = (sb_client_t *)ud;
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !e) return;
    e->dl_done++;
    c->offline_completed = e->dl_done;
    c->offline_total_queued = e->dl_total;
    if (e->dl_done >= e->dl_total) {
        c->offline_downloading = false;
        if (!ig_timer_is_null(e->dl_timer)) { ig_timer_cancel(c->ctx, e->dl_timer); e->dl_timer = IG_TIMER_NULL; }
        char msg[128]; snprintf(msg, sizeof(msg), "Synced %s offline", e->dl_title[0] ? e->dl_title : "collection");
        sb_client_toast(c, msg, IG_TONE_SUCCESS);
    }
    sb_mock_sync_offline(c);
}

static void sb_mock_start_dl_anim(sb_client_t *c, const char *title, int total) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    if (!ig_timer_is_null(e->dl_timer)) { ig_timer_cancel(c->ctx, e->dl_timer); e->dl_timer = IG_TIMER_NULL; }
    c->offline_downloading = true;
    c->offline_last_error[0] = '\0';
    e->dl_done = 0;
    e->dl_total = total > 0 ? total : 3;
    snprintf(e->dl_title, sizeof(e->dl_title), "%s", (title && title[0]) ? title : "Offline");
    c->offline_completed = 0;
    c->offline_total_queued = e->dl_total;
    sb_mock_sync_offline(c);
    ig_scope_push(c->ctx, c->client_scope);
    e->dl_timer = ig_timer_every(c->ctx, 260u, sb_mock_on_dl_step, c);
    ig_scope_pop(c->ctx);
}

/* ==================== Optimistic Igni Actions ==================== */

static void sb_act_run_play(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    c->playing = !c->playing;
    sb_mock_sync_player(c);
    sb_mock_update_tick_timer(c);
    ig_action_resolve(req);
}
static void sb_act_run_mute(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    c->muted = !c->muted;
    sb_mock_sync_player(c);
    ig_action_resolve(req);
}
static void sb_act_run_shuffle(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    c->shuffle = !c->shuffle;
    sb_mock_sync_player(c);
    sb_client_toast(c, c->shuffle ? "Shuffle on" : "Shuffle off", IG_TONE_ACCENT);
    ig_action_resolve(req);
}
static void sb_act_run_repeat(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    if (strcmp(c->repeat_mode, "NONE") == 0) snprintf(c->repeat_mode, sizeof(c->repeat_mode), "ALL");
    else if (strcmp(c->repeat_mode, "ALL") == 0) snprintf(c->repeat_mode, sizeof(c->repeat_mode), "ONE");
    else snprintf(c->repeat_mode, sizeof(c->repeat_mode), "NONE");
    sb_mock_sync_player(c);
    ig_action_resolve(req);
}
static void sb_act_run_like(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud; sb_mock_ext_t *e = sb_ext(c);
    int ti = sb_demo_find_track_idx(c->video_id);
    bool was = (strcmp(c->like_status, "LIKE") == 0);
    snprintf(c->like_status, sizeof(c->like_status), "%s", was ? "INDIFFERENT" : "LIKE");
    if (e && ti >= 0) e->likes[ti] = was ? 0 : 1;
    sb_mock_sync_player(c);
    sb_client_toast(c, was ? "Removed from Liked Music" : "Saved to Liked Music", IG_TONE_ACCENT);
    ig_action_resolve(req);
}
static void sb_act_run_dislike(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud; sb_mock_ext_t *e = sb_ext(c);
    int ti = sb_demo_find_track_idx(c->video_id);
    bool was = (strcmp(c->like_status, "DISLIKE") == 0);
    snprintf(c->like_status, sizeof(c->like_status), "%s", was ? "INDIFFERENT" : "DISLIKE");
    if (e && ti >= 0) e->likes[ti] = was ? 0 : -1;
    sb_mock_sync_player(c);
    sb_client_toast(c, was ? "Cleared dislike" : "Marked disliked", IG_TONE_WARNING);
    ig_action_resolve(req);
}
static void sb_act_run_radio(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    sb_client_radio_video(c, c->video_id, c->title);
    ig_action_resolve(req);
}
static void sb_act_run_qmore(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    int added = 0;
    for (int i = 0; i < 3 && c->queue_count < SB_MAX_QUEUE; i++) {
        sb_mock_fill_qitem(&c->queue[c->queue_count++], (c->queue_count + i * 3) % SB_DEMO_TRACK_COUNT);
        added++;
    }
    sb_mock_sync_queue(c);
    sb_client_toast(c, added > 0 ? "Loaded 3 more radio tracks" : "Queue at capacity", IG_TONE_ACCENT);
    ig_action_resolve(req);
}
static void sb_act_run_pin(ig_ctx_t *ctx, ig_act_req_t req, const void *arg, void *ud) {
    (void)ctx; (void)arg; sb_client_t *c = (sb_client_t *)ud;
    if (sb_client_is_track_pinned(c, c->video_id)) sb_client_unpin_track(c, c->video_id, c->title);
    else sb_client_pin_track(c, c->video_id, c->title);
    ig_action_resolve(req);
}

/* ==================== Lifecycle Init & Shutdown ==================== */

bool sb_client_init(sb_client_t *c, ig_ctx_t *ctx, const char *sock_override) {
    (void)sock_override;
    if (!c || !ctx) return false;
    memset(c, 0, sizeof(*c));
    c->ctx = ctx;
    c->client_scope = ig_scope_current(ctx);
    sb_mock_ext_t *e = (sb_mock_ext_t *)ig_scope_calloc(ctx, 1u, sizeof(*e));
    if (!e) return false;
    c->alive = (sb_alive_t *)(void *)e;
    e->rng = 0x5A17C0DEu;
    e->tick_timer = IG_TIMER_NULL;
    e->dl_timer = IG_TIMER_NULL;

    /* Generate and register 10 deterministic procedural covers via URL aliases */
    for (int i = 0; i < SB_DEMO_ART_COUNT; i++) {
        e->art_imgs[i] = sb_demo_create_cover(ctx, i);
        e->art_accents[i] = sb_demo_art_accent(i);
        char uri[24]; snprintf(uri, sizeof(uri), "art://%d", i);
        ig_image_register_url_alias(ctx, uri, e->art_imgs[i], e->art_accents[i], true);
        e->likes[i] = k_sb_demo_tracks[i].initial_liked ? 1 : 0;
        e->pinned[i] = k_sb_demo_tracks[i].initial_offline;
    }

    c->connected = true;
    c->signed_in = true;
    c->volume = 72;
    c->cfg_normalize = true;
    c->cfg_crossfade_secs = 2;
    c->offline_max_mb = 2048u;
    c->offline_max_bytes = 2048ull * 1048576ull;
    snprintf(c->repeat_mode, sizeof(c->repeat_mode), "NONE");
    snprintf(c->acct_name, sizeof(c->acct_name), "Stonebreak Studio");
    snprintf(c->acct_handle, sizeof(c->acct_handle), "@stonebreak");
    snprintf(c->engine_version, sizeof(c->engine_version), "v0.5.0");
    snprintf(c->engine_status, sizeof(c->engine_status), "in-memory demo");

    /* Seed account channels */
    c->channel_count = 2;
    snprintf(c->channels[0].page_id, sizeof(c->channels[0].page_id), "ch_studio");
    snprintf(c->channels[0].name, sizeof(c->channels[0].name), "Stonebreak Studio");
    snprintf(c->channels[0].handle, sizeof(c->channels[0].handle), "@stonebreak");
    c->channels[0].selected = true;
    snprintf(c->channels[1].page_id, sizeof(c->channels[1].page_id), "ch_crates");
    snprintf(c->channels[1].name, sizeof(c->channels[1].name), "Late Night Crates");
    snprintf(c->channels[1].handle, sizeof(c->channels[1].handle), "@crates");

    /* Seed virtual audio outputs */
    c->sink_count = 3;
    snprintf(c->sinks[0].name, sizeof(c->sinks[0].name), "usb_dac");
    snprintf(c->sinks[0].label, sizeof(c->sinks[0].label), "Studio Monitor USB-C DAC");
    snprintf(c->sinks[0].sublabel, sizeof(c->sinks[0].sublabel), "24-bit / 96 kHz · Active");
    c->sinks[0].chosen = true; c->sinks[0].is_default = true;
    snprintf(c->sinks[1].name, sizeof(c->sinks[1].name), "dp_audio");
    snprintf(c->sinks[1].label, sizeof(c->sinks[1].label), "OLED DisplayPort Audio");
    snprintf(c->sinks[1].sublabel, sizeof(c->sinks[1].sublabel), "48 kHz Stereo");
    snprintf(c->sinks[2].name, sizeof(c->sinks[2].name), "speakers");
    snprintf(c->sinks[2].label, sizeof(c->sinks[2].label), "Built-in Stereo Speakers");
    snprintf(c->sinks[2].sublabel, sizeof(c->sinks[2].sublabel), "48 kHz Internal");

    /* Seed 2 offline collections */
    c->offline_col_count = 2;
    snprintf(c->offline_cols[0].id, sizeof(c->offline_cols[0].id), "liked");
    snprintf(c->offline_cols[0].playlist_id, sizeof(c->offline_cols[0].playlist_id), "LM");
    snprintf(c->offline_cols[0].kind, sizeof(c->offline_cols[0].kind), "playlist");
    snprintf(c->offline_cols[0].title, sizeof(c->offline_cols[0].title), "Liked Music");
    snprintf(c->offline_cols[1].id, sizeof(c->offline_cols[1].id), "MPRE_MOMENT");
    snprintf(c->offline_cols[1].playlist_id, sizeof(c->offline_cols[1].playlist_id), "OLAK_MOM");
    snprintf(c->offline_cols[1].kind, sizeof(c->offline_cols[1].kind), "album");
    snprintf(c->offline_cols[1].title, sizeof(c->offline_cols[1].title), "Moment");

    /* Initialize verbatim Swampbox signal graph & keyed stores */
    sb_init_signals(c, ctx);

    /* Create single-flight optimistic actions */
    c->act_play       = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_play,    .ud = c });
    c->act_mute       = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_mute,    .ud = c });
    c->act_shuffle    = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_shuffle, .ud = c });
    c->act_repeat     = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_repeat,  .ud = c });
    c->act_like       = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_like,    .ud = c });
    c->act_dislike    = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_dislike, .ud = c });
    c->act_radio      = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_radio,   .ud = c });
    c->act_queue_more = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_qmore,   .ud = c });
    c->act_pin        = ig_action_create(ctx, &(ig_action_desc_t){ .run = sb_act_run_pin,     .ud = c });

    /* Create keyed SWR resources */
    c->res_home    = ig_resource_create(ctx, &(ig_resource_desc_t){ .fetch = sb_mock_fetch_home,    .ud = c, .cache_cap = 2u });
    c->res_library = ig_resource_create(ctx, &(ig_resource_desc_t){ .source_sig = c->sig_lib_remote_sec.sig, .fetch = sb_mock_fetch_library, .ud = c, .cache_cap = 4u });
    c->res_search  = ig_resource_create(ctx, &(ig_resource_desc_t){ .source_sig = c->sig_search_query.sig,   .fetch = sb_mock_fetch_search,  .ud = c, .cache_cap = 8u });
    c->res_browse  = ig_resource_create(ctx, &(ig_resource_desc_t){ .source_sig = c->sig_browse_id.sig,      .fetch = sb_mock_fetch_browse,  .ud = c, .cache_cap = 6u });
    c->res_lyrics  = ig_resource_create(ctx, &(ig_resource_desc_t){ .fetch = sb_mock_fetch_lyrics,  .ud = c, .cache_cap = 2u });
    c->res_history = ig_resource_create(ctx, &(ig_resource_desc_t){ .fetch = sb_mock_fetch_history, .ud = c, .cache_cap = 2u });
    c->res_sinks   = ig_resource_create(ctx, &(ig_resource_desc_t){ .fetch = sb_mock_fetch_sinks,   .ud = c, .cache_cap = 2u });

    /* Seed initial queue (8 tracks) & active track (paused on load for 0% idle!) */
    c->queue_count = 8;
    for (int i = 0; i < 8; i++) sb_mock_fill_qitem(&c->queue[i], i);
    c->queue_index = 0;
    sb_mock_load_current_from_queue(c, false);
    c->position_sec = 74.0; /* 1:14 into Phantom Days */

    /* Seed 3 prior history entries */
    for (int i = 3; i >= 1; i--) {
        sb_queue_item_t *h = &c->history[c->history_count++];
        sb_mock_fill_qitem(h, i);
        h->row_key = ig_hash_str(h->video_id);
    }
    if (c->history_store) ig_list_store_reconcile(ctx, c->history_store, c->history, (uint32_t)c->history_count);

    /* Sync initial signals */
    ig_set(ctx, c->sig_sink_count, c->sink_count);
    ig_set(ctx, c->sig_sink_count_str, "3 devices");
    sb_mock_sync_player(c);
    sb_mock_sync_queue(c);
    sb_mock_sync_offline(c);
    sb_mock_sync_nav(c);
    sb_mock_sync_config(c);
    sb_mock_sync_account(c);
    sb_sync_eq_state(c, false);
    sb_sync_sleep_state(c);
    return true;
}

void sb_client_shutdown(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    if (!ig_timer_is_null(e->tick_timer)) { ig_timer_cancel(c->ctx, e->tick_timer); e->tick_timer = IG_TIMER_NULL; }
    if (!ig_timer_is_null(e->dl_timer))   { ig_timer_cancel(c->ctx, e->dl_timer);   e->dl_timer   = IG_TIMER_NULL; }
}

void sb_client_set_popout_open(sb_client_t *c, bool open) { if (c) c->popout_open = open; }
void sb_client_set_win(sb_client_t *c, ig_win_t win)      { if (c) c->win = win; }
void sb_client_toast(sb_client_t *c, const char *msg, ig_tone_t tone) {
    if (!c || !c->ctx || !msg || !msg[0]) return;
    ig_toast_mgr_t *tm = c->toasts ? c->toasts : (!ig_win_is_null(c->win) ? ig_win_toasts(c->ctx, c->win) : NULL);
    if (tm) ig_toast_push(tm, msg, tone, 2200u);
}
void sb_client_reconnect(sb_client_t *c) { sb_client_toast(c, "In-memory demo backend connected", IG_TONE_SUCCESS); }

/* ==================== Playback, Queue & Transport ==================== */

void sb_client_toggle_play(sb_client_t *c) { if (c && c->ctx && c->act_play) ig_action_trigger(c->ctx, c->act_play, NULL); }
void sb_client_toggle_mute(sb_client_t *c) { if (c && c->ctx && c->act_mute) ig_action_trigger(c->ctx, c->act_mute, NULL); }
void sb_client_toggle_shuffle(sb_client_t *c) { if (c && c->ctx && c->act_shuffle) ig_action_trigger(c->ctx, c->act_shuffle, NULL); }
void sb_client_cycle_repeat(sb_client_t *c) { if (c && c->ctx && c->act_repeat) ig_action_trigger(c->ctx, c->act_repeat, NULL); }
void sb_client_toggle_like(sb_client_t *c) { if (c && c->ctx && c->act_like) ig_action_trigger(c->ctx, c->act_like, NULL); }
void sb_client_toggle_dislike(sb_client_t *c) { if (c && c->ctx && c->act_dislike) ig_action_trigger(c->ctx, c->act_dislike, NULL); }
void sb_client_radio(sb_client_t *c) { if (c && c->ctx && c->act_radio) ig_action_trigger(c->ctx, c->act_radio, NULL); }
void sb_client_toggle_pin(sb_client_t *c) { if (c && c->ctx && c->act_pin) ig_action_trigger(c->ctx, c->act_pin, NULL); }
void sb_client_queue_more(sb_client_t *c) { if (c && c->ctx && c->act_queue_more) ig_action_trigger(c->ctx, c->act_queue_more, NULL); }

void sb_client_transport(sb_client_t *c, const char *action) {
    if (!c || !action || c->queue_count <= 0) return;
    if (strcmp(action, "next") == 0) {
        c->queue_index = (c->queue_index + 1) % c->queue_count;
        sb_mock_load_current_from_queue(c, true);
    } else if (strcmp(action, "previous") == 0) {
        if (c->position_sec > 4.0) { c->position_sec = 0.0; sb_mock_sync_time(c); }
        else { c->queue_index = (c->queue_index - 1 + c->queue_count) % c->queue_count; sb_mock_load_current_from_queue(c, true); }
    }
}

void sb_client_seek_ratio(sb_client_t *c, float ratio, bool commit) {
    if (!c) return;
    if (ratio < 0.0f) ratio = 0.0f; else if (ratio > 1.0f) ratio = 1.0f;
    c->seeking = !commit; c->seek_preview = ratio;
    if (commit) c->position_sec = (double)ratio * c->duration_sec;
    sb_mock_sync_time(c);
}
void sb_client_seek_abs(sb_client_t *c, double sec) {
    if (!c) return;
    if (sec < 0.0) sec = 0.0; else if (sec > c->duration_sec) sec = c->duration_sec;
    c->position_sec = sec; c->seeking = false;
    sb_mock_sync_time(c);
}
void sb_client_seek_delta(sb_client_t *c, double delta_sec) { if (c) sb_client_seek_abs(c, c->position_sec + delta_sec); }

void sb_client_set_volume(sb_client_t *c, int vol, bool commit) {
    (void)commit;
    if (!c) return;
    c->volume = vol < 0 ? 0 : (vol > 100 ? 100 : vol);
    if (c->volume > 0) c->muted = false;
    sb_mock_sync_player(c);
}
void sb_client_step_volume(sb_client_t *c, int delta) { if (c) sb_client_set_volume(c, (c->muted ? 0 : c->volume) + delta, true); }

void sb_client_radio_video(sb_client_t *c, const char *video_id, const char *title) {
    if (!c) return;
    int seed = sb_demo_find_track_idx(video_id);
    if (seed < 0) seed = 0;
    c->queue_count = 0;
    for (int i = 0; i < 7; i++) sb_mock_fill_qitem(&c->queue[c->queue_count++], (seed + i * 3) % SB_DEMO_TRACK_COUNT);
    c->queue_index = 0;
    sb_mock_load_current_from_queue(c, true);
    char msg[128]; snprintf(msg, sizeof(msg), "Started radio from %s", (title && title[0]) ? title : k_sb_demo_tracks[seed].title);
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}

void sb_client_jump_queue(sb_client_t *c, int index) {
    if (!c || index < 0 || index >= c->queue_count) return;
    c->queue_index = index;
    sb_mock_load_current_from_queue(c, true);
}
void sb_client_remove_queue(sb_client_t *c, int index) {
    if (!c || index < 0 || index >= c->queue_count || c->queue_count <= 1) return;
    for (int i = index; i + 1 < c->queue_count; i++) c->queue[i] = c->queue[i + 1];
    c->queue_count--;
    if (c->queue_index > index) c->queue_index--;
    else if (c->queue_index >= c->queue_count) c->queue_index = c->queue_count - 1;
    sb_mock_sync_queue(c);
    sb_client_toast(c, "Removed from queue", IG_TONE_ACCENT);
}
void sb_client_move_queue(sb_client_t *c, int from_idx, int to_idx) {
    if (!c || from_idx < 0 || from_idx >= c->queue_count || to_idx < 0 || to_idx >= c->queue_count || from_idx == to_idx) return;
    sb_queue_item_t tmp = c->queue[from_idx];
    if (from_idx < to_idx) { for (int i = from_idx; i < to_idx; i++) c->queue[i] = c->queue[i + 1]; }
    else { for (int i = from_idx; i > to_idx; i--) c->queue[i] = c->queue[i - 1]; }
    c->queue[to_idx] = tmp;
    if (c->queue_index == from_idx) c->queue_index = to_idx;
    else if (from_idx < c->queue_index && c->queue_index <= to_idx) c->queue_index--;
    else if (to_idx <= c->queue_index && c->queue_index < from_idx) c->queue_index++;
    sb_mock_sync_queue(c);
}
void sb_client_queue_add(sb_client_t *c, const char *video_id, const char *title) {
    if (!c || c->queue_count >= SB_MAX_QUEUE) return;
    int ti = sb_demo_find_track_idx(video_id);
    if (ti < 0) ti = 0;
    sb_mock_fill_qitem(&c->queue[c->queue_count++], ti);
    sb_mock_sync_queue(c);
    char msg[128]; snprintf(msg, sizeof(msg), "Queued %s", (title && title[0]) ? title : k_sb_demo_tracks[ti].title);
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}
void sb_client_queue_play_next(sb_client_t *c, const char *video_id, const char *title) {
    if (!c || c->queue_count >= SB_MAX_QUEUE) return;
    int ti = sb_demo_find_track_idx(video_id);
    if (ti < 0) ti = 0;
    int ins = (c->queue_index >= 0 && c->queue_index + 1 <= c->queue_count) ? (c->queue_index + 1) : c->queue_count;
    for (int i = c->queue_count; i > ins; i--) c->queue[i] = c->queue[i - 1];
    sb_mock_fill_qitem(&c->queue[ins], ti);
    c->queue_count++;
    sb_mock_sync_queue(c);
    char msg[128]; snprintf(msg, sizeof(msg), "Playing next: %s", (title && title[0]) ? title : k_sb_demo_tracks[ti].title);
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}
void sb_client_play_video(sb_client_t *c, const char *video_id, const char *playlist_id) {
    if (!c) return;
    if (playlist_id && playlist_id[0]) {
        const sb_demo_collection_t *col = sb_mock_find_col(playlist_id);
        if (col && col->track_count > 0) {
            c->queue_count = 0;
            for (int i = 0; i < col->track_count; i++) sb_mock_fill_qitem(&c->queue[c->queue_count++], col->track_indices[i]);
            c->queue_index = 0;
            if (video_id && video_id[0]) {
                for (int i = 0; i < c->queue_count; i++) if (strcmp(c->queue[i].video_id, video_id) == 0) { c->queue_index = i; break; }
            }
            sb_mock_load_current_from_queue(c, true);
            return;
        }
    }
    int ti = sb_demo_find_track_idx(video_id);
    if (ti < 0) return;
    for (int i = 0; i < c->queue_count; i++) {
        if (strcmp(c->queue[i].video_id, video_id) == 0) { c->queue_index = i; sb_mock_load_current_from_queue(c, true); return; }
    }
    if (c->queue_count < SB_MAX_QUEUE) {
        sb_mock_fill_qitem(&c->queue[c->queue_count], ti);
        c->queue_index = c->queue_count++;
        sb_mock_load_current_from_queue(c, true);
    }
}
void sb_client_play_item(sb_client_t *c, const sb_media_item_t *it) {
    if (!c || !it) return;
    if (it->video_id[0]) { sb_client_play_video(c, it->video_id, it->playlist_id); sb_client_toast(c, it->title, IG_TONE_ACCENT); }
    else if (it->browse_id[0]) sb_client_browse_push(c, it->browse_id, it->title);
    else if (it->playlist_id[0]) { sb_client_play_video(c, NULL, it->playlist_id); sb_client_toast(c, it->title, IG_TONE_ACCENT); }
}
void sb_client_shuffle_playlist(sb_client_t *c, const char *playlist_id, const char *vid, const char *params, const char *title) {
    (void)vid; (void)params;
    if (!c) return;
    c->shuffle = true;
    sb_client_play_video(c, NULL, playlist_id);
    char msg[128]; snprintf(msg, sizeof(msg), "Shuffling %s", (title && title[0]) ? title : "playlist");
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}
void sb_client_copy_text(sb_client_t *c, const char *text, const char *toast_msg) {
    (void)text;
    sb_client_toast(c, (toast_msg && toast_msg[0]) ? toast_msg : "Copied to clipboard", IG_TONE_ACCENT);
}

/* ==================== Offline Management ==================== */

bool sb_client_is_track_pinned(const sb_client_t *c, const char *video_id) {
    if (!c || !video_id || !video_id[0]) return false;
    for (int i = 0; i < c->offline_track_count; i++) if (strcmp(c->offline_tracks[i].video_id, video_id) == 0) return true;
    return false;
}
const sb_offline_col_t *sb_client_find_offline_col(const sb_client_t *c, const char *browse_id, const char *playlist_id) {
    if (!c) return NULL;
    for (int i = 0; i < c->offline_col_count; i++) {
        if ((browse_id && browse_id[0] && strcmp(c->offline_cols[i].id, browse_id) == 0) ||
            (playlist_id && playlist_id[0] && strcmp(c->offline_cols[i].playlist_id, playlist_id) == 0))
            return &c->offline_cols[i];
    }
    return NULL;
}
bool sb_client_is_collection_pinned(const sb_client_t *c, const char *collection_id) {
    return sb_client_find_offline_col(c, collection_id, collection_id) != NULL;
}
void sb_client_refresh_offline(sb_client_t *c) { sb_mock_sync_offline(c); }
void sb_client_play_offline(sb_client_t *c, const char *collection_id, const char *video_id, bool shuffle) {
    if (!c) return;
    if (shuffle) c->shuffle = true;
    if (collection_id && collection_id[0]) { sb_client_play_video(c, video_id, collection_id); return; }
    if (c->offline_track_count <= 0) { sb_client_toast(c, "No offline tracks cached", IG_TONE_WARNING); return; }
    c->queue_count = 0;
    for (int i = 0; i < c->offline_track_count && c->queue_count < SB_MAX_QUEUE; i++) {
        int ti = sb_demo_find_track_idx(c->offline_tracks[i].video_id);
        if (ti >= 0) sb_mock_fill_qitem(&c->queue[c->queue_count++], ti);
    }
    c->queue_index = 0;
    if (video_id && video_id[0]) {
        for (int i = 0; i < c->queue_count; i++) if (strcmp(c->queue[i].video_id, video_id) == 0) { c->queue_index = i; break; }
    }
    sb_mock_load_current_from_queue(c, true);
    sb_client_toast(c, shuffle ? "Shuffling offline library" : "Playing offline library", IG_TONE_SUCCESS);
}
void sb_client_pin_track(sb_client_t *c, const char *video_id, const char *title) {
    sb_mock_ext_t *e = sb_ext(c);
    int ti = sb_demo_find_track_idx(video_id);
    if (!e || ti < 0) return;
    e->pinned[ti] = true;
    sb_mock_sync_offline(c);
    char msg[128]; snprintf(msg, sizeof(msg), "Saved offline: %s", (title && title[0]) ? title : k_sb_demo_tracks[ti].title);
    sb_client_toast(c, msg, IG_TONE_SUCCESS);
}
void sb_client_unpin_track(sb_client_t *c, const char *video_id, const char *title) {
    sb_mock_ext_t *e = sb_ext(c);
    int ti = sb_demo_find_track_idx(video_id);
    if (!e || ti < 0) return;
    e->pinned[ti] = false;
    sb_mock_sync_offline(c);
    char msg[128]; snprintf(msg, sizeof(msg), "Removed offline pin: %s", (title && title[0]) ? title : k_sb_demo_tracks[ti].title);
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}
void sb_client_pin_collection(sb_client_t *c, const char *collection_id, const char *kind, const char *title, const char *playlist_id) {
    if (!c || !collection_id || !collection_id[0] || c->offline_col_count >= SB_MAX_OFFLINE_COLS) return;
    if (!sb_client_find_offline_col(c, collection_id, playlist_id)) {
        sb_offline_col_t *col = &c->offline_cols[c->offline_col_count++];
        memset(col, 0, sizeof(*col));
        snprintf(col->id, sizeof(col->id), "%s", collection_id);
        snprintf(col->playlist_id, sizeof(col->playlist_id), "%s", playlist_id ? playlist_id : "");
        snprintf(col->kind, sizeof(col->kind), "%s", (kind && kind[0]) ? kind : "playlist");
        snprintf(col->title, sizeof(col->title), "%s", (title && title[0]) ? title : collection_id);
    }
    sb_mock_start_dl_anim(c, title, 4);
}
void sb_client_resync_collection(sb_client_t *c, const char *collection_id, const char *kind, const char *title, const char *playlist_id) {
    (void)collection_id; (void)kind; (void)playlist_id;
    sb_mock_start_dl_anim(c, title, 3);
}
void sb_client_resync_all_offline(sb_client_t *c) {
    if (!c || c->offline_col_count <= 0) { sb_client_toast(c, "No offline collections to resync", IG_TONE_WARNING); return; }
    sb_mock_start_dl_anim(c, "All offline collections", 5);
}
void sb_client_unpin_collection(sb_client_t *c, const char *collection_id, const char *title) {
    if (!c || !collection_id) return;
    for (int i = 0; i < c->offline_col_count; i++) {
        if (strcmp(c->offline_cols[i].id, collection_id) == 0) {
            for (int j = i; j + 1 < c->offline_col_count; j++) c->offline_cols[j] = c->offline_cols[j + 1];
            c->offline_col_count--;
            break;
        }
    }
    sb_mock_sync_offline(c);
    char msg[128]; snprintf(msg, sizeof(msg), "Removed %s from offline", (title && title[0]) ? title : "collection");
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}
void sb_client_offline_clear(sb_client_t *c) {
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !e) return;
    c->offline_col_count = 0;
    for (int i = 0; i < SB_DEMO_TRACK_COUNT; i++) e->pinned[i] = false;
    sb_mock_sync_offline(c);
    sb_client_toast(c, "Cleared offline cache", IG_TONE_WARNING);
}
void sb_client_open_offline_library(sb_client_t *c) {
    if (!c) return;
    c->lib_section = SB_LIB_OFFLINE;
    ig_set(c->ctx, c->sig_lib_section, SB_LIB_OFFLINE);
    sb_client_open_studio(c, SB_TAB_LIBRARY);
}
void sb_client_set_offline_filter(sb_client_t *c, const char *query) {
    if (!c || !c->ctx) return;
    snprintf(c->offline_filter, sizeof(c->offline_filter), "%s", query ? query : "");
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_offline_filter, c->offline_filter);
        ig_set(c->ctx, c->sig_offline_filter_active, c->offline_filter[0] != '\0');
        ig_set(c->ctx, c->sig_offline_ver, ig_get(c->ctx, c->sig_offline_ver) + 1);
    }
}
void sb_client_set_offline_max_mb(sb_client_t *c, uint32_t max_mb) {
    if (!c) return;
    c->offline_max_mb = max_mb;
    c->offline_max_bytes = (uint64_t)max_mb * 1048576ull;
    sb_mock_sync_config(c);
    sb_mock_sync_offline(c);
}

/* ==================== Settings, Drawers, EQ, Sleep, Outputs & Viz ==================== */

void sb_client_set_normalize(sb_client_t *c, bool on) { if (c) { c->cfg_normalize = on; sb_mock_sync_config(c); } }
void sb_client_set_trim_silence(sb_client_t *c, bool on) { if (c) { c->cfg_trim_silence = on; sb_mock_sync_config(c); } }
void sb_client_set_start_paused(sb_client_t *c, bool on) { if (c) { c->cfg_start_paused = on; sb_mock_sync_config(c); } }
void sb_client_set_crossfade(sb_client_t *c, int secs) { if (c) { c->cfg_crossfade_secs = secs; sb_mock_sync_config(c); } }
void sb_client_set_settings_section(sb_client_t *c, int section) { if (c) { c->settings_section = section; sb_mock_sync_config(c); } }
void sb_client_signin_begin(sb_client_t *c) { sb_mock_ext_t *e = sb_ext(c); if (c && e) { c->signed_in = true; e->signing_in = false; sb_mock_sync_account(c); sb_client_toast(c, "Signed in to demo studio account", IG_TONE_SUCCESS); } }
void sb_client_signin_cancel(sb_client_t *c) { sb_mock_ext_t *e = sb_ext(c); if (c && e) { e->signing_in = false; sb_mock_sync_account(c); } }
void sb_client_signout(sb_client_t *c) { if (c) { c->signed_in = false; sb_mock_sync_account(c); sb_client_toast(c, "Signed out (click Sign In to restore)", IG_TONE_ACCENT); } }
void sb_client_refresh_account(sb_client_t *c) { sb_mock_sync_account(c); }
void sb_client_engine_toggle(sb_client_t *c) { sb_mock_ext_t *e = sb_ext(c); if (c && e) { e->engine_stopped = !e->engine_stopped; if (e->engine_stopped) { c->playing = false; sb_mock_sync_player(c); sb_mock_update_tick_timer(c); } sb_mock_sync_account(c); } }
void sb_client_engine_restart(sb_client_t *c) { sb_mock_ext_t *e = sb_ext(c); if (c && e) { e->engine_stopped = false; sb_mock_sync_account(c); sb_client_toast(c, "Restarted demo audio engine", IG_TONE_SUCCESS); } }
void sb_client_cache_clear(sb_client_t *c) { sb_client_toast(c, "Cleared browse cache", IG_TONE_ACCENT); }

void sb_client_set_showcase(sb_client_t *c, int mode) {
    if (!c || !c->ctx) return;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_compact, false);
        ig_set(c->ctx, c->sig_showcase, mode % 3);
    }
}
void sb_client_set_viz_mode(sb_client_t *c, int mode) {
    static const char *const k_nm[4] = { "Spectrum", "Waveform", "Radial", "Off" };
    if (!c || !c->ctx || mode < 0 || mode > 3) return;
    IG_BATCH(c->ctx) { ig_set(c->ctx, c->sig_viz_mode, mode); ig_set(c->ctx, c->sig_viz_label, k_nm[mode]); }
}
void sb_client_cycle_showcase(sb_client_t *c) {
    if (!c || !c->ctx) return;
    bool was_cmp = ig_get(c->ctx, c->sig_compact);
    int32_t n = was_cmp ? ig_get(c->ctx, c->sig_showcase) : ((ig_get(c->ctx, c->sig_showcase) + 1) % 3);
    IG_BATCH(c->ctx) {
        if (was_cmp) ig_set(c->ctx, c->sig_compact, false);
        ig_set(c->ctx, c->sig_showcase, n);
        if (n == 2 && ig_get(c->ctx, c->sig_viz_mode) == 3) { ig_set(c->ctx, c->sig_viz_mode, 0); ig_set(c->ctx, c->sig_viz_label, "Spectrum"); }
    }
}
void sb_client_cycle_viz_mode(sb_client_t *c, bool allow_off) {
    static const char *const k_nm[4] = { "Spectrum", "Waveform", "Radial", "Off" };
    if (!c || !c->ctx) return;
    bool in_viz = (!ig_get(c->ctx, c->sig_compact) && ig_get(c->ctx, c->sig_showcase) == 2);
    int32_t n = (ig_get(c->ctx, c->sig_viz_mode) + 1) % ((allow_off && !in_viz) ? 4 : 3);
    IG_BATCH(c->ctx) { ig_set(c->ctx, c->sig_viz_mode, n); ig_set(c->ctx, c->sig_viz_label, k_nm[n]); }
}
void sb_client_toggle_compact(sb_client_t *c) {
    if (!c || !c->ctx) return;
    bool next = !ig_get(c->ctx, c->sig_compact);
    IG_BATCH(c->ctx) { ig_set(c->ctx, c->sig_compact, next); if (next) ig_set(c->ctx, c->sig_drawer, SB_DRAWER_NONE); }
}
void sb_client_toggle_calm_motion(sb_client_t *c) {
    if (!c || !c->ctx) return;
    c->calm_motion = !c->calm_motion;
    ig_set(c->ctx, c->sig_calm_motion, c->calm_motion);
    sb_client_toast(c, c->calm_motion ? "Visualizer: Calm liquid motion" : "Visualizer: Dynamic studio motion", IG_TONE_ACCENT);
}

void sb_client_toggle_drawer(sb_client_t *c, int drawer) {
    if (!c || !c->ctx || drawer < SB_DRAWER_NONE || drawer > SB_DRAWER_LYRICS) return;
    int32_t nxt = (ig_get(c->ctx, c->sig_drawer) == drawer) ? SB_DRAWER_NONE : drawer;
    IG_BATCH(c->ctx) {
        if (nxt != SB_DRAWER_NONE && ig_get(c->ctx, c->sig_compact)) ig_set(c->ctx, c->sig_compact, false);
        if (nxt != SB_DRAWER_NONE && c->studio_open) { c->studio_open = false; sb_mock_sync_nav(c); }
        ig_set(c->ctx, c->sig_drawer, nxt);
    }
    if (nxt == SB_DRAWER_OUTPUT && c->res_sinks && !ig_resource_has_data(c->res_sinks)) sb_client_refresh_sinks(c);
    if (nxt == SB_DRAWER_LYRICS && c->res_lyrics && !ig_resource_has_data(c->res_lyrics)) ig_resource_refetch(c->ctx, c->res_lyrics);
}
void sb_client_close_drawer(sb_client_t *c) { if (c && c->ctx) ig_set(c->ctx, c->sig_drawer, SB_DRAWER_NONE); }

void sb_client_eq_toggle(sb_client_t *c) { if (c) { c->eq_enabled = !c->eq_enabled; sb_sync_eq_state(c, true); } }
void sb_client_eq_reset(sb_client_t *c) { if (c) { c->eq_preset = 0; c->eq_preamp = 0; memset(c->eq_bands, 0, sizeof(c->eq_bands)); sb_sync_eq_state(c, true); } }
void sb_client_eq_preset(sb_client_t *c, int idx) {
    if (!c || idx < 0 || idx >= SB_EQ_PRESETS) return;
    c->eq_enabled = true; c->eq_preset = idx; c->eq_preamp = k_sb_eq_presets[idx].preamp;
    for (int b = 0; b < SB_EQ_BANDS; b++) c->eq_bands[b] = k_sb_eq_presets[idx].bands[b];
    sb_sync_eq_state(c, true);
}
void sb_client_eq_set_band(sb_client_t *c, int band, int db, bool commit) {
    (void)commit;
    if (!c || band < 0 || band >= SB_EQ_BANDS) return;
    c->eq_enabled = true; c->eq_preset = -1;
    c->eq_bands[band] = db < -12 ? -12 : (db > 12 ? 12 : db);
    sb_sync_eq_state(c, true);
}
void sb_client_eq_set_preamp(sb_client_t *c, int db, bool commit) {
    (void)commit;
    if (!c) return;
    c->eq_preamp = db < -12 ? -12 : (db > 12 ? 12 : db);
    sb_sync_eq_state(c, true);
}
void sb_client_eq_toggle_loudness(sb_client_t *c) { if (c) { c->eq_loudness = !c->eq_loudness; sb_sync_eq_state(c, true); } }

void sb_client_sleep_set(sb_client_t *c, int minutes) {
    if (!c) return;
    c->sleep_fading = false;
    if (minutes < 0) { c->sleep_end_of_track = true; c->sleep_minutes = -1; c->sleep_remaining_sec = 0.0; c->sleep_total_sec = 0; }
    else if (minutes == 0) { c->sleep_end_of_track = false; c->sleep_minutes = 0; c->sleep_remaining_sec = 0.0; c->sleep_total_sec = 0; }
    else { c->sleep_end_of_track = false; c->sleep_minutes = minutes; c->sleep_total_sec = minutes * 60; c->sleep_remaining_sec = (double)c->sleep_total_sec; }
    sb_sync_sleep_state(c);
    sb_mock_update_tick_timer(c);
}
void sb_client_sleep_add5(sb_client_t *c) {
    if (!c || c->sleep_end_of_track || c->sleep_remaining_sec <= 0.5) return;
    c->sleep_remaining_sec += 300.0; c->sleep_total_sec += 300;
    sb_sync_sleep_state(c);
}

void sb_client_refresh_sinks(sb_client_t *c) { if (c && c->ctx && c->res_sinks) ig_resource_refetch(c->ctx, c->res_sinks); }
void sb_client_select_sink(sb_client_t *c, int idx) {
    if (!c || idx < 0 || idx >= c->sink_count) return;
    for (int i = 0; i < c->sink_count; i++) c->sinks[i].chosen = (i == idx);
    sb_sink_list_t *copy = (sb_sink_list_t *)calloc(1u, sizeof(*copy));
    if (copy) { copy->count = c->sink_count; memcpy(copy->items, c->sinks, sizeof(sb_sink_t) * (size_t)c->sink_count); ig_resource_mutate(c->ctx, c->res_sinks, copy, sb_mock_res_free, NULL); }
    char msg[160]; snprintf(msg, sizeof(msg), "Output: %s", c->sinks[idx].label);
    sb_client_toast(c, msg, IG_TONE_ACCENT);
}

void sb_client_step_viz(sb_client_t *c, float dt, bool ambient, float *out96) {
    memset(out96, 0, sizeof(float) * 96u);
    sb_mock_ext_t *e = sb_ext(c);
    if (!c || !c->ctx || !e) return;
    int ti = sb_demo_find_track_idx(c->video_id);
    float bpm = (ti >= 0) ? k_sb_demo_tracks[ti].bpm : 120.0f;
    float rate = c->calm_motion ? 0.55f : 1.0f;
    if (c->playing && dt > 0.0f) e->viz_phase += dt * (bpm / 60.0f) * rate;
    float ph = e->viz_phase;
    float vol_k = c->muted ? 0.08f : (0.30f + 0.70f * ((float)c->volume / 100.0f));
    float energy = c->playing ? vol_k : 0.22f;
    int32_t mode = ig_get(c->ctx, c->sig_viz_mode);

    /* Exact uniform layout matching swampbox_viz.frag:
     *   u_params[0]      = (mode, phase, energy, ambient)
     *   u_params[1..6]   = 24 bars (floats 4..27)
     *   u_params[7..12]  = 24 peaks (floats 28..51)
     *   u_params[13..20] = 32 waveform samples (floats 52..83)
     *   u_params[21].x   = bass energy (float 84)
     */
    out96[0] = (float)mode;
    out96[1] = ph;
    out96[2] = energy;
    out96[3] = ambient ? 1.0f : 0.0f;

    float bass = 0.0f;
    for (int i = 0; i < SB_VIZ_BARS; i++) {
        float fi = (float)i / (float)(SB_VIZ_BARS - 1);
        int eq_b = (i * SB_EQ_BANDS) / SB_VIZ_BARS;
        float eq_gain = c->eq_enabled ? (1.0f + (float)c->eq_bands[eq_b] * 0.045f) : 1.0f;
        float beat = 0.5f + 0.5f * sinf(ph * 3.14159f + fi * 5.2f);
        float harm = 0.5f + 0.5f * cosf(ph * 6.28318f * 0.75f - fi * 9.5f);
        float env  = (1.0f - 0.50f * fi) * (0.28f + 0.72f * (beat * 0.65f + harm * 0.35f));
        float tgt  = env * energy * eq_gain;
        if (tgt > 1.0f) tgt = 1.0f;
        e->bar_cur[i] = c->playing ? (e->bar_cur[i] * 0.72f + tgt * 0.28f) : tgt;
        out96[4 + i]  = e->bar_cur[i];
        out96[28 + i] = e->bar_cur[i] * 1.08f > 1.0f ? 1.0f : e->bar_cur[i] * 1.08f;
        if (i < 4) bass += e->bar_cur[i] * 0.25f;
    }
    for (int i = 0; i < SB_VIZ_WAVE; i++) {
        float fi = (float)i / (float)(SB_VIZ_WAVE - 1);
        float wv = (0.45f + 0.35f * sinf(fi * 12.566f + ph * 4.2f) + 0.20f * cosf(fi * 25.132f - ph * 2.7f)) * energy;
        e->wave_cur[i] = c->playing ? (e->wave_cur[i] * 0.65f + wv * 0.35f) : wv;
        out96[52 + i] = e->wave_cur[i];
    }
    out96[84] = bass;
}

/* ==================== Studio Navigation & Channels ==================== */

void sb_client_open_studio(sb_client_t *c, int tab) {
    if (!c || !c->ctx) return;
    c->studio_open = true;
    if (tab >= SB_TAB_HOME && tab <= SB_TAB_SETTINGS) c->studio_tab = tab;
    ig_set(c->ctx, c->sig_drawer, SB_DRAWER_NONE);
    sb_client_set_studio_tab(c, c->studio_tab);
}
void sb_client_close_studio(sb_client_t *c) {
    if (!c || !c->ctx) return;
    c->studio_open = false; c->browse_depth = 0;
    sb_mock_sync_nav(c);
}
void sb_client_open_studio_settings(sb_client_t *c, int section) {
    if (!c) return;
    sb_client_set_settings_section(c, section);
    sb_client_open_studio(c, SB_TAB_SETTINGS);
}
void sb_client_open_studio_lib_section(sb_client_t *c, int lib_sec) {
    if (!c) return;
    sb_client_set_lib_section(c, lib_sec);
    sb_client_open_studio(c, SB_TAB_LIBRARY);
}
void sb_client_set_studio_tab(sb_client_t *c, int tab) {
    if (!c || !c->ctx || tab < SB_TAB_HOME || tab > SB_TAB_SETTINGS) return;
    c->studio_tab = tab; c->browse_depth = 0;
    if (tab == SB_TAB_HOME && c->res_home && !ig_resource_has_data(c->res_home)) ig_resource_refetch(c->ctx, c->res_home);
    if (tab == SB_TAB_LIBRARY && c->lib_section != SB_LIB_OFFLINE && c->res_library && !ig_resource_has_data(c->res_library)) ig_resource_refetch(c->ctx, c->res_library);
    if (tab == SB_TAB_SEARCH && c->res_search && !ig_resource_has_data(c->res_search)) ig_resource_refetch(c->ctx, c->res_search);
    if (tab == SB_TAB_LYRICS && c->res_lyrics && !ig_resource_has_data(c->res_lyrics)) ig_resource_refetch(c->ctx, c->res_lyrics);
    if (tab == SB_TAB_HISTORY && c->signed_in && c->res_history && !ig_resource_has_data(c->res_history)) ig_resource_refetch(c->ctx, c->res_history);
    if (tab == SB_TAB_SETTINGS && c->res_sinks && !ig_resource_has_data(c->res_sinks)) sb_client_refresh_sinks(c);
    sb_mock_sync_nav(c);
}
void sb_client_set_lib_section(sb_client_t *c, int sec) {
    if (!c || !c->ctx || sec < 0 || sec > SB_LIB_OFFLINE) return;
    int prev = (int)ig_get(c->ctx, c->sig_lib_remote_sec);
    c->lib_section = sec; c->browse_depth = 0;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_lib_section, sec);
        if (sec < SB_LIB_OFFLINE) ig_set(c->ctx, c->sig_lib_remote_sec, sec);
    }
    if (sec < SB_LIB_OFFLINE && prev == sec && c->res_library && !ig_resource_has_data(c->res_library)) ig_resource_refetch(c->ctx, c->res_library);
    sb_mock_sync_nav(c);
}
void sb_client_set_search_filter(sb_client_t *c, int flt) {
    if (!c || !c->ctx || flt < 0 || flt >= 5) return;
    c->search_filter = flt;
    ig_set(c->ctx, c->sig_search_filter, flt);
    if (c->res_search) ig_resource_refetch(c->ctx, c->res_search);
}
void sb_client_browse_push(sb_client_t *c, const char *browse_id, const char *title) {
    if (!c || !c->ctx || !browse_id || !browse_id[0]) return;
    if (c->browse_depth >= SB_BROWSE_STACK) c->browse_depth = SB_BROWSE_STACK - 1;
    snprintf(c->browse_stack[c->browse_depth].id, sizeof(c->browse_stack[0].id), "%s", browse_id);
    snprintf(c->browse_stack[c->browse_depth].title, sizeof(c->browse_stack[0].title), "%s", (title && title[0]) ? title : "Details");
    c->browse_depth++;
    bool same = (strcmp(ig_get(c->ctx, c->sig_browse_id), browse_id) == 0);
    ig_set(c->ctx, c->sig_browse_id, browse_id);
    if (same && c->res_browse && !ig_resource_has_data(c->res_browse)) ig_resource_refetch(c->ctx, c->res_browse);
    sb_mock_sync_nav(c);
}
bool sb_client_browse_pop(sb_client_t *c) {
    if (!c || !c->ctx || c->browse_depth <= 0) return false;
    c->browse_depth--;
    ig_set(c->ctx, c->sig_browse_id, c->browse_depth > 0 ? c->browse_stack[c->browse_depth - 1].id : "");
    sb_mock_sync_nav(c);
    return true;
}
void sb_client_select_channel(sb_client_t *c, const char *page_id) {
    if (!c || !page_id) return;
    for (int i = 0; i < c->channel_count; i++) {
        bool sel = (strcmp(c->channels[i].page_id, page_id) == 0);
        c->channels[i].selected = sel;
        if (sel) {
            snprintf(c->acct_name, sizeof(c->acct_name), "%s", c->channels[i].name);
            snprintf(c->acct_handle, sizeof(c->acct_handle), "%s", c->channels[i].handle);
        }
    }
    sb_mock_sync_account(c);
    sb_client_toast(c, "Switched studio channel", IG_TONE_ACCENT);
}

#endif /* IGNI_SITE_SWAMPBOX_MOCK_H */
