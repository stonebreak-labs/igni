#ifndef OGRE_SWAMPBOX_PALETTE_H
#define OGRE_SWAMPBOX_PALETTE_H

#include "swampbox_client.h"
#include "swampbox_drawers.h"
#include "swampbox_library.h"
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

/* ==================== Complete Command Palette (Ctrl+K / :) ==================== */

enum {
    SB_CMD_PLAY = 1, SB_CMD_NEXT, SB_CMD_PREV, SB_CMD_RADIO, SB_CMD_SHUFFLE, SB_CMD_REPEAT,
    SB_CMD_LIKE, SB_CMD_DISLIKE, SB_CMD_SEEK_FWD, SB_CMD_SEEK_BACK,
    SB_CMD_MUTE, SB_CMD_VOL_UP, SB_CMD_VOL_DN,
    SB_CMD_EQ_DRAWER, SB_CMD_EQ_TOGGLE, SB_CMD_EQ_LOUDNESS,
    SB_CMD_OUTPUT_DRAWER, SB_CMD_LYRICS_DRAWER, SB_CMD_QUEUE_DRAWER,
    SB_CMD_PIN, SB_CMD_MINI, SB_CMD_HINTS, SB_CMD_COMPACT, SB_CMD_CALM,
    SB_CMD_OPEN_OFFLINE, SB_CMD_PLAY_OFFLINE, SB_CMD_SHUFFLE_OFFLINE,
    SB_CMD_RESYNC_OFFLINE, SB_CMD_PIN_LIKED, SB_CMD_CLEAR_OFFLINE,
    SB_CMD_NORM_TOGGLE, SB_CMD_TRIM_TOGGLE,
    SB_CMD_CLEAR_ART, SB_CMD_RESTART_ENG, SB_CMD_RECONNECT,
    SB_CMD_SHOWCASE = 60,     /* 60..62: CD Wheel, Cover Flow, Visualizer */
    SB_CMD_VIZ_MODE = 70,     /* 70..73: Spectrum, Waveform, Radial, Off */
    SB_CMD_EQ_PRESET = 80,    /* 80..84 */
    SB_CMD_SLEEP_OPT = 90,    /* 90..95 */
    SB_CMD_XFADE = 100,       /* 100..105 */
    SB_CMD_SETT_SEC = 110,    /* 110..112 */
    SB_CMD_LIB_SEC = 120,     /* 120..124 */
    SB_CMD_TAB = 130,         /* 130..136 */
    SB_CMD_SINK = 150,        /* 150..157 */
    SB_CMD_PLAYLIST = 180,    /* 180..211 */
    SB_CMD_TRACK = 256        /* 256.. */
};

static void sb_execute_command(ig_ctx_t *ctx, uint32_t id, void *ud) {
    sb_ui_ctx_t *u = (sb_ui_ctx_t *)ud;
    sb_client_t *c = u->c;
    if (id >= SB_CMD_TRACK) {
        if (u->palette_queue_ver == ig_get(ctx, c->sig_queue_ver))
            sb_client_jump_queue(c, (int)(id - SB_CMD_TRACK));
        else sb_client_toast(c, "Queue changed — choose the track again", IG_TONE_WARNING);
        return;
    }
    if (id >= SB_CMD_PLAYLIST && id < SB_CMD_PLAYLIST + SB_MAX_CACHED_PLS) {
        int pi = (int)(id - SB_CMD_PLAYLIST);
        if (pi < c->cached_pl_count) {
            sb_client_open_studio(c, SB_TAB_LIBRARY);
            sb_client_browse_push(c, c->cached_pls[pi].browse_id, c->cached_pls[pi].title);
        }
        return;
    }
    if (id >= SB_CMD_SINK && id < SB_CMD_SINK + SB_MAX_SINKS) { sb_client_select_sink(c, (int)(id - SB_CMD_SINK)); return; }
    if (id >= SB_CMD_TAB && id <= SB_CMD_TAB + SB_TAB_SETTINGS) { sb_client_open_studio(c, (int)(id - SB_CMD_TAB)); return; }
    if (id >= SB_CMD_LIB_SEC && id <= SB_CMD_LIB_SEC + SB_LIB_OFFLINE) { sb_client_open_studio_lib_section(c, (int)(id - SB_CMD_LIB_SEC)); return; }
    if (id >= SB_CMD_SETT_SEC && id <= SB_CMD_SETT_SEC + SB_SETT_ACCOUNT) { sb_client_open_studio_settings(c, (int)(id - SB_CMD_SETT_SEC)); return; }
    if (id >= SB_CMD_XFADE && id < SB_CMD_XFADE + 6u) { sb_client_set_crossfade(c, k_sb_xfade_vals[id - SB_CMD_XFADE]); return; }
    if (id >= SB_CMD_SLEEP_OPT && id < SB_CMD_SLEEP_OPT + SB_SLEEP_OPTS) { sb_client_sleep_set(c, k_sb_sleep_vals[id - SB_CMD_SLEEP_OPT]); return; }
    if (id >= SB_CMD_EQ_PRESET && id < SB_CMD_EQ_PRESET + SB_EQ_PRESETS) { sb_client_eq_preset(c, (int)(id - SB_CMD_EQ_PRESET)); return; }
    if (id >= SB_CMD_VIZ_MODE && id < SB_CMD_VIZ_MODE + 4u) { sb_client_set_viz_mode(c, (int)(id - SB_CMD_VIZ_MODE)); return; }
    if (id >= SB_CMD_SHOWCASE && id < SB_CMD_SHOWCASE + 3u) { sb_client_set_showcase(c, (int)(id - SB_CMD_SHOWCASE)); return; }

    switch (id) {
        case SB_CMD_PLAY:            sb_client_toggle_play(c); break;
        case SB_CMD_NEXT:            sb_client_transport(c, "next"); break;
        case SB_CMD_PREV:            sb_client_transport(c, "previous"); break;
        case SB_CMD_RADIO:           sb_client_radio(c); break;
        case SB_CMD_SHUFFLE:         sb_client_toggle_shuffle(c); break;
        case SB_CMD_REPEAT:          sb_client_cycle_repeat(c); break;
        case SB_CMD_LIKE:            sb_client_toggle_like(c); break;
        case SB_CMD_DISLIKE:         sb_client_toggle_dislike(c); break;
        case SB_CMD_SEEK_FWD:        sb_client_seek_delta(c, 10.0); break;
        case SB_CMD_SEEK_BACK:       sb_client_seek_delta(c, -10.0); break;
        case SB_CMD_MUTE:            sb_client_toggle_mute(c); break;
        case SB_CMD_VOL_UP:          sb_client_step_volume(c, 5); break;
        case SB_CMD_VOL_DN:          sb_client_step_volume(c, -5); break;
        case SB_CMD_EQ_DRAWER:       sb_client_toggle_drawer(c, SB_DRAWER_EQ); break;
        case SB_CMD_EQ_TOGGLE:       sb_client_eq_toggle(c); break;
        case SB_CMD_EQ_LOUDNESS:     sb_client_eq_toggle_loudness(c); break;
        case SB_CMD_OUTPUT_DRAWER:   sb_client_toggle_drawer(c, SB_DRAWER_OUTPUT); break;
        case SB_CMD_LYRICS_DRAWER:   sb_client_toggle_drawer(c, SB_DRAWER_LYRICS); break;
        case SB_CMD_QUEUE_DRAWER:    sb_client_toggle_drawer(c, SB_DRAWER_QUEUE); break;
        case SB_CMD_PIN:             sb_client_toggle_pin(c); break;
        case SB_CMD_MINI:            sb_client_close_studio(c); break;
        case SB_CMD_HINTS:           ig_hints_open(u->hints); break;
        case SB_CMD_COMPACT:         sb_client_toggle_compact(c); break;
        case SB_CMD_CALM:            sb_client_toggle_calm_motion(c); break;
        case SB_CMD_OPEN_OFFLINE:    sb_client_open_offline_library(c); break;
        case SB_CMD_PLAY_OFFLINE:    sb_client_play_offline(c, NULL, NULL, false); break;
        case SB_CMD_SHUFFLE_OFFLINE: sb_client_play_offline(c, NULL, NULL, true); break;
        case SB_CMD_RESYNC_OFFLINE:  sb_client_resync_all_offline(c); break;
        case SB_CMD_CLEAR_OFFLINE:   sb_client_offline_clear(c); break;
        case SB_CMD_PIN_LIKED:
            if (sb_client_is_collection_pinned(c, "liked")) sb_client_unpin_collection(c, "liked", "Liked Songs");
            else sb_client_pin_collection(c, "liked", "liked", "Liked Songs", "LM");
            break;
        case SB_CMD_NORM_TOGGLE:     sb_client_set_normalize(c, !c->cfg_normalize); break;
        case SB_CMD_TRIM_TOGGLE:     sb_client_set_trim_silence(c, !c->cfg_trim_silence); break;
        case SB_CMD_CLEAR_ART:       sb_client_cache_clear(c); break;
        case SB_CMD_RESTART_ENG:     sb_client_engine_restart(c); break;
        case SB_CMD_RECONNECT:       sb_client_reconnect(c); break;
    }
}

static void sb_prepare_palette(sb_ui_ctx_t *u) {
    sb_client_t *c = u->c;
    u->palette_queue_ver   = ig_get(c->ctx, c->sig_queue_ver);
    u->palette_offline_ver = ig_get(c->ctx, c->sig_offline_ver);
    ig_palette_clear_cmds(u->palette);

    /* ---- Playback ---- */
    ig_palette_add_cmd(u->palette, SB_CMD_PLAY, "Playback", c->playing ? "Pause" : "Play", "Space", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_NEXT, "Playback", "Next Track", "N", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_PREV, "Playback", "Previous Track", "P", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_SHUFFLE, "Playback", "Shuffle Queue", "S", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_REPEAT, "Playback", "Cycle Repeat Mode", c->repeat_mode, sb_execute_command, u);
    if (c->video_id[0]) {
        bool liked = ig_get(c->ctx, c->sig_liked);
        ig_palette_add_cmd(u->palette, SB_CMD_LIKE, "Playback", liked ? "Remove Like" : "Like Current Track", "L", sb_execute_command, u);
        ig_palette_add_cmd(u->palette, SB_CMD_DISLIKE, "Playback", "Dislike Current Track", "", sb_execute_command, u);
        ig_palette_add_cmd(u->palette, SB_CMD_RADIO, "Playback", "Start Radio Mix", "Shift+R", sb_execute_command, u);
        if (c->duration_sec > 0.5) {
            ig_palette_add_cmd(u->palette, SB_CMD_SEEK_FWD,  "Playback", "Seek Forward 10s", "", sb_execute_command, u);
            ig_palette_add_cmd(u->palette, SB_CMD_SEEK_BACK, "Playback", "Seek Back 10s", "", sb_execute_command, u);
        }
    }
    ig_palette_add_cmd(u->palette, SB_CMD_MUTE,   "Playback", c->muted ? "Unmute" : "Mute", "M", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_VOL_UP, "Playback", "Volume Up (+5%)", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_VOL_DN, "Playback", "Volume Down (-5%)", "", sb_execute_command, u);

    /* ---- Offline ---- */
    const char *off_hint = ig_get(c->ctx, c->sig_offline_summary);
    ig_palette_add_cmd(u->palette, SB_CMD_OPEN_OFFLINE, "Offline", "Open Offline Library", off_hint, sb_execute_command, u);
    if (c->offline_count > 0 || c->offline_track_count > 0) {
        ig_palette_add_cmd(u->palette, SB_CMD_PLAY_OFFLINE,    "Offline", "Play Offline Library",    off_hint, sb_execute_command, u);
        ig_palette_add_cmd(u->palette, SB_CMD_SHUFFLE_OFFLINE, "Offline", "Shuffle Offline Library", off_hint, sb_execute_command, u);
    }
    if (c->offline_col_count > 0) {
        ig_palette_add_cmd(u->palette, SB_CMD_RESYNC_OFFLINE, "Offline", "Resync All Offline Playlists", "", sb_execute_command, u);
    }
    if (c->video_id[0]) {
        bool cur_pin = c->offline || sb_client_is_track_pinned(c, c->video_id);
        ig_palette_add_cmd(u->palette, SB_CMD_PIN, "Offline",
            cur_pin ? "Remove Current Track from Offline" : "Save Current Track Offline", "", sb_execute_command, u);
    }
    if (c->signed_in) {
        bool lp = sb_client_is_collection_pinned(c, "liked");
        ig_palette_add_cmd(u->palette, SB_CMD_PIN_LIKED, "Offline",
            lp ? "Remove Liked Songs from Offline" : "Save Liked Songs Offline", "", sb_execute_command, u);
    }
    if (c->offline_count > 0 || c->offline_track_count > 0) {
        ig_palette_add_cmd(u->palette, SB_CMD_CLEAR_OFFLINE, "Offline", "Clear Offline Audio Cache", "", sb_execute_command, u);
    }

    /* ---- Navigation ---- */
    for (uint32_t i = 0; i <= SB_TAB_SETTINGS; i++) {
        ig_palette_add_cmd(u->palette, SB_CMD_TAB + i, "Navigate",
            i == SB_TAB_SEARCH ? "Search Music" : k_sb_studio_tabs[i],
            i == SB_TAB_SEARCH ? "/" : "", sb_execute_command, u);
    }
    static const char *const k_lib_cmds[4] = { "Library: Playlists", "Library: Liked Songs", "Library: Albums", "Library: Artists" };
    for (uint32_t i = 0; i < 4u; i++)
        ig_palette_add_cmd(u->palette, SB_CMD_LIB_SEC + i, "Navigate", k_lib_cmds[i], "", sb_execute_command, u);
    static const char *const k_sett_cmds[3] = { "Settings: Playback & Sound", "Settings: Offline & Storage", "Settings: Account & Engine" };
    for (uint32_t i = 0; i < 3u; i++)
        ig_palette_add_cmd(u->palette, SB_CMD_SETT_SEC + i, "Navigate", k_sett_cmds[i], "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_MINI,          "Navigate", "Mini-Player", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_QUEUE_DRAWER,  "Navigate", "Quick Queue Drawer", "Q", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_EQ_DRAWER,     "Navigate", "Equalizer Drawer", "E", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_OUTPUT_DRAWER, "Navigate", "Audio Output Drawer", "O", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_LYRICS_DRAWER, "Navigate", "Lyrics Drawer", "Y", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_HINTS,         "Navigate", "Jump Hints", "Ctrl+J", sb_execute_command, u);

    /* ---- Playlists ---- */
    for (int i = 0; i < c->cached_pl_count; i++) {
        ig_palette_add_cmd(u->palette, SB_CMD_PLAYLIST + (uint32_t)i, "Playlist",
                           c->cached_pls[i].title, c->cached_pls[i].subtitle, sb_execute_command, u);
    }

    /* ---- Equalizer ---- */
    ig_palette_add_cmd(u->palette, SB_CMD_EQ_TOGGLE,   "Equalizer", c->eq_enabled ? "Disable Equalizer" : "Enable Equalizer", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_EQ_LOUDNESS, "Equalizer", "Toggle Loudness Compensation", c->eq_loudness ? "On" : "Off", sb_execute_command, u);
    for (uint32_t i = 0; i < SB_EQ_PRESETS; i++) {
        char lbl[48]; snprintf(lbl, sizeof(lbl), "EQ Preset: %s", k_sb_preset_labels[i]);
        ig_palette_add_cmd(u->palette, SB_CMD_EQ_PRESET + i, "Equalizer", lbl,
                           (c->eq_enabled && c->eq_preset == (int)i) ? "Active" : "", sb_execute_command, u);
    }

    /* ---- PipeWire Outputs ---- */
    for (int i = 0; i < c->sink_count; i++) {
        ig_palette_add_cmd(u->palette, SB_CMD_SINK + (uint32_t)i, "Output",
                           c->sinks[i].label, c->sinks[i].chosen ? "Active" : "", sb_execute_command, u);
    }

    /* ---- Sleep Timer ---- */
    for (uint32_t i = 0; i < SB_SLEEP_OPTS; i++) {
        char lbl[48]; snprintf(lbl, sizeof(lbl), "Sleep Timer: %s", k_sb_sleep_labels[i]);
        ig_palette_add_cmd(u->palette, SB_CMD_SLEEP_OPT + i, "Sleep", lbl, "", sb_execute_command, u);
    }

    /* ---- Visualizer & View ---- */
    static const char *const k_viz_cmds[4] = { "Visualizer: Spectrum", "Visualizer: Waveform", "Visualizer: Radial", "Visualizer: Off" };
    int32_t cur_vm = ig_get(c->ctx, c->sig_viz_mode);
    for (uint32_t i = 0; i < 4u; i++)
        ig_palette_add_cmd(u->palette, SB_CMD_VIZ_MODE + i, "View", k_viz_cmds[i], (cur_vm == (int32_t)i) ? "Active" : "", sb_execute_command, u);
    static const char *const k_sh_cmds[3] = { "Stage: CD Wheel", "Stage: Cover Flow", "Stage: Visualizer Showcase" };
    int32_t cur_sh = ig_get(c->ctx, c->sig_showcase);
    for (uint32_t i = 0; i < 3u; i++)
        ig_palette_add_cmd(u->palette, SB_CMD_SHOWCASE + i, "View", k_sh_cmds[i], (cur_sh == (int32_t)i) ? "Active" : "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_COMPACT, "View", "Toggle Compact Mini-Player", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_CALM,    "View", "Toggle Calm Motion", c->calm_motion ? "On" : "Off", sb_execute_command, u);

    /* ---- Sound & Engine ---- */
    ig_palette_add_cmd(u->palette, SB_CMD_NORM_TOGGLE, "Settings", "Toggle Normalize Loudness", c->cfg_normalize ? "On" : "Off", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_TRIM_TOGGLE, "Settings", "Toggle Trim Silence", c->cfg_trim_silence ? "On" : "Off", sb_execute_command, u);
    for (uint32_t i = 0; i < 6u; i++) {
        char lbl[40]; snprintf(lbl, sizeof(lbl), "Crossfade: %s", k_sb_xfade_lbls[i]);
        ig_palette_add_cmd(u->palette, SB_CMD_XFADE + i, "Settings", lbl,
                           (c->cfg_crossfade_secs == k_sb_xfade_vals[i]) ? "Active" : "", sb_execute_command, u);
    }
    ig_palette_add_cmd(u->palette, SB_CMD_CLEAR_ART,   "Engine", "Clear Artwork Cache", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_RESTART_ENG, "Engine", "Restart Engine", "", sb_execute_command, u);
    ig_palette_add_cmd(u->palette, SB_CMD_RECONNECT,   "Engine", "Reconnect Daemon", "", sb_execute_command, u);

    /* ---- Queue Tracks ---- */
    for (int i = 0; i < c->queue_count; i++) {
        char label[304];
        snprintf(label, sizeof(label), "%s — %s", c->queue[i].title, c->queue[i].artist);
        ig_palette_add_cmd(u->palette, SB_CMD_TRACK + (uint32_t)i, "Queue", label,
                           (i == c->queue_index) ? "Playing" : "", sb_execute_command, u);
    }
}

#endif /* OGRE_SWAMPBOX_PALETTE_H */
