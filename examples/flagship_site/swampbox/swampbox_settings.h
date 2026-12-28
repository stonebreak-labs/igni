#ifndef OGRE_SWAMPBOX_SETTINGS_H
#define OGRE_SWAMPBOX_SETTINGS_H

#include "swampbox_client.h"
#include "swampbox_drawers.h"
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

/* ==================== Studio Settings (Playback & Sound, Offline & Storage, Account & Engine) ==================== */

static const char *const k_sb_sett_secs[3]    = { "Playback & Sound", "Offline & Storage", "Account & Engine" };
static const char *const k_sb_xfade_lbls[6]   = { "Off", "2s", "4s", "6s", "8s", "12s" };
static const int         k_sb_xfade_vals[6]   = { 0, 2, 4, 6, 8, 12 };
static const char *const k_sb_offlim_lbls[5]  = { "500 MB", "1 GB", "2 GB", "5 GB", "Unlimited" };
static const uint32_t    k_sb_offlim_mbs[5]   = { 500u, 1024u, 2048u, 5120u, 0u };
static const char *const k_sb_viz_lbls[4]     = { "Spectrum", "Waveform", "Radial", "Off" };

typedef struct { sb_client_t *c; char id[64]; } sb_sett_ch_ud_t;
typedef struct { sb_client_t *c; ig_sig_bool_t armed; ig_sig_str_t label; const char *idle; const char *confirm; void (*run)(sb_client_t *); } sb_confirm_ud_t;

static void sb_sett_sec_cb(ig_ctx_t *ctx, int32_t idx, void *ud)  { (void)ctx; sb_client_set_settings_section((sb_client_t *)ud, (int)idx); }
static void sb_sett_xfade_cb(ig_ctx_t *ctx, int32_t idx, void *ud) { (void)ctx; if (idx >= 0 && idx < 6) sb_client_set_crossfade((sb_client_t *)ud, k_sb_xfade_vals[idx]); }
static void sb_sett_lim_cb(ig_ctx_t *ctx, int32_t idx, void *ud)   { (void)ctx; if (idx >= 0 && idx < 5) sb_client_set_offline_max_mb((sb_client_t *)ud, k_sb_offlim_mbs[idx]); }
static void sb_sett_viz_cb(ig_ctx_t *ctx, int32_t idx, void *ud)   { (void)ctx; if (idx >= 0 && idx < 4) sb_client_set_viz_mode((sb_client_t *)ud, (int)idx); }
static void sb_sett_norm_cb(ig_ctx_t *x, bool v, void *u) { (void)x; sb_client_set_normalize((sb_client_t *)u, v); }
static void sb_sett_trim_cb(ig_ctx_t *x, bool v, void *u) { (void)x; sb_client_set_trim_silence((sb_client_t *)u, v); }
static void sb_sett_spau_cb(ig_ctx_t *x, bool v, void *u) { (void)x; sb_client_set_start_paused((sb_client_t *)u, v); }
static void sb_sett_calm_cb(ig_ctx_t *x, bool v, void *u) { (void)x; sb_client_t *c = (sb_client_t *)u; if (c && c->calm_motion != v) sb_client_toggle_calm_motion(c); }
static void sb_sett_open_off(ig_ev_t *ev, void *ud)    { (void)ev; sb_client_open_offline_library((sb_client_t *)ud); }
static void sb_sett_resync_all(ig_ev_t *ev, void *ud)  { (void)ev; sb_client_resync_all_offline((sb_client_t *)ud); }
static void sb_sett_reconn(ig_ev_t *ev, void *ud)      { (void)ev; sb_client_reconnect((sb_client_t *)ud); }
static void sb_sett_eng_tog(ig_ev_t *ev, void *ud)     { (void)ev; sb_client_engine_toggle((sb_client_t *)ud); }
static void sb_sett_signin(ig_ev_t *ev, void *ud)      { (void)ev; sb_client_signin_begin((sb_client_t *)ud); }
static void sb_sett_signin_x(ig_ev_t *ev, void *ud)    { (void)ev; sb_client_signin_cancel((sb_client_t *)ud); }
static void sb_sett_acct_ref(ig_ev_t *ev, void *ud)    { (void)ev; sb_client_refresh_account((sb_client_t *)ud); }
static void sb_sett_ch_sel(ig_ev_t *ev, void *ud)      { (void)ev; sb_sett_ch_ud_t *x = (sb_sett_ch_ud_t *)ud; if (x && x->c) sb_client_select_channel(x->c, x->id); }

static void sb_confirm_disarm(ig_ctx_t *ctx, void *ud) {
    sb_confirm_ud_t *cf = (sb_confirm_ud_t *)ud;
    if (!cf || !ig_sig_is_alive(ctx, cf->armed.sig)) return;
    IG_BATCH(ctx) {
        ig_set(ctx, cf->armed, false);
        ig_set(ctx, cf->label, cf->idle);
    }
}
static void sb_confirm_click(ig_ev_t *ev, void *ud) {
    sb_confirm_ud_t *cf = (sb_confirm_ud_t *)ud;
    if (!ev || !ev->ctx || !cf || !cf->c) return;
    if (!ig_get(ev->ctx, cf->armed)) {
        IG_BATCH(ev->ctx) {
            ig_set(ev->ctx, cf->armed, true);
            ig_set(ev->ctx, cf->label, cf->confirm);
        }
        (void)ig_timer_after(ev->ctx, 5000u, sb_confirm_disarm, cf);
        return;
    }
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, cf->armed, false);
        ig_set(ev->ctx, cf->label, cf->idle);
    }
    if (cf->run) cf->run(cf->c);
}

static void sb_mount_confirm_btn(ig_ctx_t *_ig_ctx, sb_client_t *c, const char *idle,
                                 const char *confirm, void (*run)(sb_client_t *)) {
    sb_confirm_ud_t *cf = (sb_confirm_ud_t *)ig_scope_calloc(_ig_ctx, 1u, sizeof(*cf));
    cf->c = c; cf->idle = idle; cf->confirm = confirm; cf->run = run;
    cf->armed = ig_tsig_bool(_ig_ctx, false);
    cf->label = ig_tsig_str(_ig_ctx, idle);
    BUTTON("", .label_sig = cf->label.sig, .size_rem = 1.75f, .variant = IG_BTN_OUTLINE,
           .active_sig = cf->armed.sig, .tone = IG_TONE_DANGER, .on_click = sb_confirm_click, .ud = cf);
}

static void sb_mount_sett_channel_row(ig_ctx_t *ctx, const ig_store_row_t *row, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    const sb_channel_acct_t *ch = (c && row) ? ROW_AT(ctx, row, sb_channel_acct_t) : NULL;
    if (!ch) return;
    sb_sett_ch_ud_t *cu = (sb_sett_ch_ud_t *)ig_scope_alloc(ctx, sizeof(*cu));
    cu->c = c; snprintf(cu->id, sizeof(cu->id), "%s", ch->page_id);
    ig_sig_t name_s = ig_store_row_str(ctx, row, offsetof(sb_channel_acct_t, name));
    ig_sig_t sel_s  = ig_store_row_bool(ctx, row, offsetof(sb_channel_acct_t, selected));
    ig_sig_t tone_s = MEMO_SELECT_I32(ctx, sel_s, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT);
    VIEW(ctx) {
        BUTTON("", .label_sig = name_s, .size_rem = 1.65f, .variant = IG_BTN_OUTLINE,
               .tone_sig = tone_s, .active_sig = sel_s, .on_click = sb_sett_ch_sel, .ud = cu);
    }
}

static void sb_mount_sett_channels_row(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.32f), .align_y = IG_CENTER) {
            TEXT("Channel:", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
            FOR_STORE(.store = c->channels_store, .dir = IG_DIR_ROW, .wrap = true, .gap = rem(0.32f),
                      .mount_row = sb_mount_sett_channel_row, .ud = c);
        }
    }
}

static void sb_mount_sett_playback(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        SCROLL(.w = pct(100.0f), .h = rem(20.5f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.6f), .pad = pad_xy_rem(0.1f, 0.1f)) {
                /* Playback Processing */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.48f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    TEXT("Playback", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    TOGGLE(.label = "Normalize loudness", .checked = c->sig_cfg_normalize.sig, .on_change = sb_sett_norm_cb, .ud = c);
                    TOGGLE(.label = "Trim silence between tracks", .checked = c->sig_cfg_trim_silence.sig, .on_change = sb_sett_trim_cb, .ud = c);
                    TOGGLE(.label = "Start paused on launch", .checked = c->sig_cfg_start_paused.sig, .on_change = sb_sett_spau_cb, .ud = c);
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.5f), .wrap = true) {
                        TEXT("Crossfade", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                        SEGMENTED(.labels = k_sb_xfade_lbls, .count = 6u, .active = c->sig_crossfade_idx.sig,
                                  .a11y_label = "Crossfade duration", .on_change = sb_sett_xfade_cb, .ud = c);
                    }
                }
                /* Equalizer & Visualizer */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.48f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.5f)) {
                        BOX(.w = grow(1.0f), .min_w = px(0.0f)) {
                            TOGGLE(.label = "10-Band Equalizer", .checked = c->sig_eq_enabled.sig, .on_change = sb_dr_eq_toggle_cb, .ud = c);
                        }
                        BUTTON("Loudness", .size_rem = 1.65f, .variant = IG_BTN_OUTLINE,
                               .active_sig = c->sig_eq_loudness.sig, .on_click = sb_dr_eq_loud_cb, .ud = c);
                    }
                    ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.28f)) {
                        for (int i = 0; i < SB_EQ_PRESETS; i++) {
                            sb_idx_ud_t *pu = (sb_idx_ud_t *)ig_scope_alloc(ctx, sizeof(*pu));
                            pu->c = c; pu->val = i;
                            BUTTON(k_sb_preset_labels[i], .size_rem = 1.68f, .variant = IG_BTN_OUTLINE,
                                   .active_sig = c->sig_eq_preset_on[i].sig, .on_click = sb_dr_eq_preset_cb, .ud = pu);
                        }
                    }
                    DIVIDER();
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {
                        TEXT("Visualizer", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                        SEGMENTED(.labels = k_sb_viz_lbls, .count = 4u, .active = c->sig_viz_mode.sig,
                                  .a11y_label = "Visualizer style", .on_change = sb_sett_viz_cb, .ud = c);
                    }
                    TOGGLE(.label = "Calm visualizer motion", .checked = c->sig_calm_motion.sig, .on_change = sb_sett_calm_cb, .ud = c);
                }
                /* PipeWire Audio Output */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.42f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                        ROW(.gap = rem(0.4f), .align_y = IG_CENTER) {
                            TEXT("Audio Output", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                            BADGE("", .label_sig = c->sig_sink_count_str.sig, .tone = IG_TONE_MUTED);
                        }
                        ICON_BUTTON(.icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST, .flat = true, .shape = IG_BTN_CIRCLE,
                                    .size_rem = 1.65f, .icon_rem = 0.8f, .a11y_label = "Refresh audio outputs",
                                    .on_click = sb_dr_sink_ref_cb, .ud = c);
                    }
                    RESOURCE_VIEW(.resource = c->res_sinks, .mount_ready = sb_mount_sinks_ready,
                                  .mount_loading = sb_mount_sinks_loading,
                                  .empty_title = "No PipeWire outputs found", .error_title = "Output scan failed",
                                  .skeleton_lines = 2u, .empty_icon = IG_ICON_VOLUME, .ud = c);
                }
            }
        }
    }
}

static void sb_mount_sett_offline(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        SCROLL(.w = pct(100.0f), .h = rem(20.5f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.6f), .pad = pad_xy_rem(0.1f, 0.1f)) {
                /* Storage Overview & Limit */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.5f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                        ROW(.gap = rem(0.4f), .align_y = IG_CENTER) {
                            TEXT("Offline Audio Cache", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                            BADGE("", .label_sig = c->sig_offline_count_str.sig, .tone = IG_TONE_SUCCESS);
                        }
                        BUTTON("Open Offline", .size_rem = 1.7f, .variant = IG_BTN_OUTLINE, .on_click = sb_sett_open_off, .ud = c);
                    }
                    TEXT_BIND(c->sig_offline_storage_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
                    BOX(.w = pct(100.0f), .visible_sig = c->sig_offline_has_limit.sig) {
                        PROGRESS_BAR(.value = c->sig_offline_usage_ratio.sig, .w = pct(100.0f), .tone = IG_TONE_ACCENT);
                    }
                    BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .gap = rem(0.24f), .visible_sig = c->sig_offline_downloading.sig) {
                        ROW(.gap = rem(0.38f), .align_y = IG_CENTER) {
                            SPINNER(.size_rem = 0.8f, .stroke_px = 1.7f, .active_sig = c->sig_offline_downloading.sig, .a11y_label = "Syncing offline");
                            TEXT_BIND(c->sig_offline_dl_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .overflow = IG_TEXT_ELLIPSIS);
                        }
                        PROGRESS_BAR(.value = c->sig_offline_dl_ratio.sig, .w = pct(100.0f), .tone = IG_TONE_ACCENT);
                    }
                    BOX(.dir = IG_DIR_ROW, .w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .visible_sig = c->sig_offline_has_error.sig) {
                        TEXT_BIND(c->sig_offline_error_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_DANGER_FG, .overflow = IG_TEXT_ELLIPSIS);
                        BUTTON("Retry", .size_rem = 1.6f, .variant = IG_BTN_OUTLINE, .tone = IG_TONE_WARNING, .on_click = sb_sett_resync_all, .ud = c);
                    }
                    DIVIDER();
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.45f), .wrap = true) {
                        TEXT("Cache Size Limit", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
                        SEGMENTED(.labels = k_sb_offlim_lbls, .count = 5u, .active = c->sig_offline_limit_idx.sig,
                                  .a11y_label = "Offline storage limit", .on_change = sb_sett_lim_cb, .ud = c);
                    }
                }
                /* Cache Management Actions */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.45f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    TEXT("Manage Offline Cache", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.38f), .align_y = IG_CENTER) {
                        BOX(.visible_sig = c->sig_offline_has_cols.sig) {
                            BUTTON("Resync All Playlists", .icon = IG_ICON_REPEAT, .size_rem = 1.75f,
                                   .variant = IG_BTN_TINTED, .tone = IG_TONE_ACCENT, .on_click = sb_sett_resync_all, .ud = c);
                        }
                        BUTTON("Save Current Track", .icon = IG_ICON_STAR, .size_rem = 1.75f,
                               .variant = IG_BTN_OUTLINE, .action = c->act_pin);
                        BOX(.visible_sig = c->sig_offline_has_tracks.sig) {
                            sb_mount_confirm_btn(ctx, c, "Clear Offline Audio", "Confirm Clear Offline?", sb_client_offline_clear);
                        }
                    }
                }
            }
        }
    }
}

static void sb_mount_sett_account(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        SCROLL(.w = pct(100.0f), .h = rem(20.5f), .scroll_y = true) {
            COL(.w = pct(100.0f), .gap = rem(0.6f), .pad = pad_xy_rem(0.1f, 0.1f)) {
                /* Account & Channels */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.52f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    ROW(.w = pct(100.0f), .gap = rem(0.65f), .align_y = IG_CENTER) {
                        BOX(.w = rem(2.6f), .h = rem(2.6f), .radius_rem = 1.3f, .bg_tok = IG_TOK_SURFACE_BASE,
                            .align_x = IG_CENTER, .align_y = IG_CENTER) {
                            IMAGE(0u, .image_sig = c->sig_acct_avatar.sig, .w = rem(2.6f), .h = rem(2.6f), .radius_rem = 1.3f, .fit = IG_FIT_COVER, .decorative = true);
                        }
                        COL(.w = grow(1.0f), .gap = rem(0.1f)) {
                            TEXT_BIND(c->sig_acct_name.sig,   .role = IG_TYPE_BODY, .weight = IG_WEIGHT_BOLD, .overflow = IG_TEXT_ELLIPSIS);
                            TEXT_BIND(c->sig_acct_handle.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .overflow = IG_TEXT_ELLIPSIS);
                        }
                        BADGE("", .label_sig = c->sig_conn_label.sig, .tone = IG_TONE_ACCENT);
                    }
                    ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.35f), .align_y = IG_CENTER) {
                        BOX(.visible_sig = c->sig_signing_in.sig) {
                            BUTTON("Cancel Sign-In", .size_rem = 1.72f, .variant = IG_BTN_OUTLINE, .tone = IG_TONE_DANGER, .on_click = sb_sett_signin_x, .ud = c);
                        }
                        BOX(.visible_sig = c->sig_signed_in.sig) {
                            ROW(.gap = rem(0.35f)) {
                                BUTTON("Refresh Account", .size_rem = 1.72f, .variant = IG_BTN_OUTLINE, .on_click = sb_sett_acct_ref, .ud = c);
                                sb_mount_confirm_btn(ctx, c, "Sign Out", "Confirm Sign Out?", sb_client_signout);
                            }
                        }
                        if (!c->signed_in) {
                            BUTTON("Sign In", .size_rem = 1.72f, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT, .on_click = sb_sett_signin, .ud = c);
                        }
                    }
                    IG_SHOW(c->sig_has_multi_channels.sig, sb_mount_sett_channels_row, NULL, c);
                }
                /* Engine & Artwork Cache */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.45f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    ROW(.w = pct(100.0f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER) {
                        TEXT("Engine", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                        TEXT_BIND(c->sig_engine_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS);
                    }
                    ROW(.w = pct(100.0f), .wrap = true, .gap = rem(0.35f)) {
                        BUTTON("Reconnect", .size_rem = 1.7f, .variant = IG_BTN_OUTLINE, .on_click = sb_sett_reconn, .ud = c);
                        BUTTON("Restart Engine", .size_rem = 1.7f, .variant = IG_BTN_TINTED, .tone = IG_TONE_WARNING, .action = c->act_engine_restart);
                        BUTTON("Start / Stop", .size_rem = 1.7f, .variant = IG_BTN_OUTLINE, .on_click = sb_sett_eng_tog, .ud = c);
                        BUTTON("Clear Artwork Cache", .size_rem = 1.7f, .variant = IG_BTN_OUTLINE, .action = c->act_cache_clear);
                    }
                }
                /* Keyboard Shortcuts */
                BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .pad = pad_rem(0.75f), .gap = rem(0.3f),
                    .radius_rem = 0.68f, .bg_tok = IG_TOK_SURFACE_CARD, .inner_rim = 0.12f, .elev = IG_ELEV_1) {
                    TEXT("Keyboard Shortcuts", .role = IG_TYPE_BODY, .weight = IG_WEIGHT_SEMIBOLD);
                    TEXT("Space Play/Pause  ·  ←/→ Seek 5s  ·  ↑/↓ Volume  ·  M Mute  ·  S Shuffle  ·  R Repeat  ·  Shift+R Radio  ·  L Like", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    TEXT("Ctrl+K / : Palette  ·  F / Ctrl+J Hints  ·  / Search  ·  E EQ  ·  T Sleep  ·  O Output  ·  Q Queue  ·  Y Lyrics  ·  1-7 Tabs  ·  Esc Back", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
                }
            }
        }
    }
}

static void sb_mount_tab_settings(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sb_client_t *c = (sb_client_t *)ud;
    MOUNT(ctx, parent) {
        COL(.w = pct(100.0f), .gap = rem(0.55f)) {
            SEGMENTED(.labels = k_sb_sett_secs, .count = 3u, .active = c->sig_settings_sec.sig,
                      .a11y_label = "Settings section", .on_change = sb_sett_sec_cb, .ud = c);
            IG_SWITCH(c->sig_settings_sec.sig) {
                IG_MATCH(SB_SETT_PLAYBACK, sb_mount_sett_playback, c);
                IG_MATCH(SB_SETT_OFFLINE,  sb_mount_sett_offline,  c);
                IG_MATCH(SB_SETT_ACCOUNT,  sb_mount_sett_account,  c);
            }
        }
    }
}

#endif /* OGRE_SWAMPBOX_SETTINGS_H */
