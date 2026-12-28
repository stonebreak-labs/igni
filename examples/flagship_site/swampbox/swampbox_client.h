#ifndef OGRE_SWAMPBOX_CLIENT_H
#define OGRE_SWAMPBOX_CLIENT_H

#include <igni/igni.h>
#include <stdbool.h>
#include <stdint.h>

#define SB_VIZ_BARS       24
#define SB_VIZ_WAVE       32
#define SB_MAX_QUEUE      64
#define SB_DISC_SLOTS     5
#define SB_EQ_BANDS       10
#define SB_EQ_PRESETS     5
#define SB_SLEEP_OPTS     6
#define SB_MAX_SINKS      8
#define SB_UPNEXT_MAX     6
#define SB_MAX_LYRIC_LN   96
#define SB_MAX_SHELVES    5
#define SB_MAX_SHELF_IT   12
#define SB_MAX_TRACKS     48
#define SB_MAX_HISTORY    24
#define SB_MAX_OFFLINE    256
#define SB_MAX_OFFLINE_COLS 24
#define SB_MAX_OFFLINE_TRKS 128
#define SB_MAX_CHANNELS   6
#define SB_MAX_CACHED_PLS 32
#define SB_BROWSE_STACK   8
#define SB_LIB_OFFLINE    4

enum {
    SB_SETT_PLAYBACK = 0,
    SB_SETT_OFFLINE  = 1,
    SB_SETT_ACCOUNT  = 2
};

enum {
    SB_DRAWER_NONE   = 0,
    SB_DRAWER_EQ     = 1,
    SB_DRAWER_SLEEP  = 2,
    SB_DRAWER_OUTPUT = 3,
    SB_DRAWER_QUEUE  = 4,
    SB_DRAWER_LYRICS = 5
};

enum {
    SB_TAB_HOME     = 0,
    SB_TAB_LIBRARY  = 1,
    SB_TAB_SEARCH   = 2,
    SB_TAB_QUEUE    = 3,
    SB_TAB_LYRICS   = 4,
    SB_TAB_HISTORY  = 5,
    SB_TAB_SETTINGS = 6
};

enum {
    SB_SINK_ANALOG = 0,
    SB_SINK_HEADSET,
    SB_SINK_BLUETOOTH,
    SB_SINK_HDMI
};

typedef struct {
    uint64_t row_key;
    char     video_id[32];
    char     title[160];
    char     artist[128];
    char     album[128];
    char     thumb[320];
    double   duration;
} sb_queue_item_t;

typedef struct {
    char    name[128];
    char    label[128];
    char    sublabel[96];
    uint8_t kind;
    bool    is_default;
    bool    chosen;
} sb_sink_t;

typedef struct {
    sb_sink_t items[SB_MAX_SINKS];
    int       count;
} sb_sink_list_t;

typedef struct {
    double time_sec;
    char   text[192];
} sb_lyric_line_t;

typedef struct {
    bool            synced;
    int             line_count;
    sb_lyric_line_t lines[SB_MAX_LYRIC_LN];
    char            plain[4096];
    char            source[96];
    char            video_id[32];
} sb_lyrics_data_t;

typedef struct {
    char   kind[20];
    char   video_id[32];
    char   browse_id[64];
    char   playlist_id[64];
    char   title[144];
    char   subtitle[144];
    char   thumb[320];
    double duration;
} sb_media_item_t;

typedef struct {
    char            title[96];
    int             count;
    sb_media_item_t items[SB_MAX_SHELF_IT];
} sb_shelf_t;

typedef struct {
    char       kind[20];
    char       browse_id[64];
    char       title[128];
    char       subtitle[128];
    char       author[96];
    char       thumb[320];
    char       playlist_id[64];
    char       radio_pl[64];
    char       shuffle_pl[64];
    char       shuffle_vid[32];
    char       shuffle_params[96];
    bool       is_playlist;
    int        shelf_count;
    sb_shelf_t shelves[SB_MAX_SHELVES];
    int        track_count;
    sb_media_item_t tracks[SB_MAX_TRACKS];
} sb_page_data_t;

typedef struct {
    char title[128];
    char subtitle[128];
    char browse_id[64];
    char playlist_id[64];
} sb_cached_pl_t;

typedef struct {
    char name[96];
    char handle[96];
    char page_id[64];
    bool selected;
} sb_channel_acct_t;

typedef struct {
    char     id[64];
    char     kind[20];
    char     title[128];
    char     subtitle[128];
    char     thumb[320];
    char     playlist_id[64];
    int      cached_count;
    int      total_count;
    uint64_t size_bytes;
} sb_offline_col_t;

typedef struct {
    char     video_id[32];
    char     title[144];
    char     artist[128];
    char     album[128];
    char     thumb[320];
    double   duration;
    uint64_t size_bytes;
    bool     pinned_direct;
} sb_offline_track_t;

typedef struct {
    char       id[64];
    char       title[96];
} sb_browse_crumb_t;

struct sb_client;
typedef struct sb_alive sb_alive_t;

typedef struct sb_client {
    ig_ctx_t       *ctx;
    ig_scope_t      client_scope;
    ig_win_t        win;
    ig_toast_mgr_t *toasts;
    ig_channel_t   *chan;
    sb_alive_t   *alive;
    char          sock_override[256];
    bool          using_replay;
    float         reconn_probe_rem;

    /* Single-flight optimistic Igni actions */
    ig_action_t  *act_play;
    ig_action_t  *act_mute;
    ig_action_t  *act_shuffle;
    ig_action_t  *act_repeat;
    ig_action_t  *act_like;
    ig_action_t  *act_dislike;
    ig_action_t  *act_radio;
    ig_action_t  *act_pin;
    ig_action_t  *act_cache_clear;
    ig_action_t  *act_offline_clear;
    ig_action_t  *act_engine_restart;
    ig_action_t  *act_queue_more;

    /* Stale-while-revalidate Igni async resources */
    ig_resource_t *res_sinks;
    ig_resource_t *res_lyrics;
    ig_resource_t *res_home;
    ig_resource_t *res_library;
    ig_resource_t *res_search;
    ig_resource_t *res_browse;
    ig_resource_t *res_history;

    bool   connected, playing, muted, shuffle, offline, popout_open, viz_subscribed, seeking, calm_motion;
    int    volume, queue_index, queue_count;
    double position_sec, duration_sec;
    float  seek_preview, pos_accum;
    float  vol_lease_rem, seek_lease_rem, eq_lease_rem;
    float  vol_flush_rem, eq_flush_rem;
    bool   vol_dirty, eq_dirty;
    char   video_id[32], title[160], artist[128], album[128], thumb[320], repeat_mode[16], like_status[16], like_prev[16], codec[32];

    /* Engine / Account / Offline metadata */
    char              engine_version[32], engine_status[32];
    bool              signed_in;
    char              acct_name[96], acct_handle[96], acct_avatar_uri[320];
    ig_image_t        acct_avatar_img;
    sb_channel_acct_t channels[SB_MAX_CHANNELS];
    int               channel_count;
    char               offline_ids[SB_MAX_OFFLINE][20];
    int                offline_count;
    sb_offline_col_t   offline_cols[SB_MAX_OFFLINE_COLS];
    int                offline_col_count;
    sb_offline_track_t offline_tracks[SB_MAX_OFFLINE_TRKS];
    int                offline_track_count;
    uint64_t           offline_total_bytes;
    uint64_t           offline_max_bytes;
    uint64_t           offline_state_hash;
    uint32_t           offline_max_mb;
    bool               offline_downloading;
    int                offline_completed, offline_pending, offline_total_queued, offline_failed;
    char               offline_active_vid[32];
    char               offline_last_error[128];
    char               offline_filter[96];
    char               pin_intent_vid[32];
    int8_t             pin_intent_want;
    uint64_t           pin_intent_until_ms;
    bool               cfg_normalize, cfg_trim_silence, cfg_start_paused;
    int                cfg_crossfade_secs;
    int                settings_section;
    sb_cached_pl_t     cached_pls[SB_MAX_CACHED_PLS];
    int                cached_pl_count;

    /* Queue, History & Keyed Reactive List Stores */
    sb_queue_item_t     queue[SB_MAX_QUEUE];
    sb_queue_item_t     history[SB_MAX_HISTORY];
    int                 history_count;
    ig_list_store_t    *queue_store;
    ig_list_store_t    *history_store;
    ig_list_store_t    *channels_store;
    uint32_t            art_gen;
    ig_image_t          art_img;
    char                art_loaded_uri[320];
    ig_image_t          disc_imgs[SB_DISC_SLOTS];
    char                disc_uris[SB_DISC_SLOTS][320];
    uint32_t            disc_gen[SB_DISC_SLOTS];
    ig_image_t          upnext_imgs[SB_UPNEXT_MAX];
    char                upnext_uris[SB_UPNEXT_MAX][320];
    uint32_t            upnext_gen[SB_UPNEXT_MAX];
    int                 upnext_qidx[SB_UPNEXT_MAX];

    /* Drawers: EQ, Sleep Timer, Output Sinks, Lyrics */
    bool     eq_enabled, eq_loudness, eq_drag;
    int      eq_preamp, eq_preset, eq_hover_band;
    int      eq_bands[SB_EQ_BANDS];
    int      sleep_minutes, sleep_total_sec, sleep_pre_fade_vol;
    double   sleep_remaining_sec;
    float    sleep_accum;
    bool     sleep_end_of_track, sleep_fading;
    char     sleep_track_id[32];
    sb_sink_t sinks[SB_MAX_SINKS];
    int      sink_count;
    char     selected_sink[128];

    /* Full Library, Search, Browse stack & Command Palette */
    bool              studio_open;
    int               studio_tab, lib_section, search_filter;
    sb_browse_crumb_t browse_stack[SB_BROWSE_STACK];
    int               browse_depth;

    /* DSP Visualizer state */
    ig_smooth_bank_t bars_bank, wave_bank;
    ig_peak_hold_t   bars_peaks[SB_VIZ_BARS];
    ig_smooth_val_t  energy_sm;
    ig_phase_accum_t phase_acc;
    float            bars_out[SB_VIZ_BARS], peaks_out[SB_VIZ_BARS], wave_out[SB_VIZ_WAVE];
    uint32_t         toast_seq;
    bool             destroyed;

    /* Core reactive signals */
    ig_sig_str_t  sig_video_id, sig_title, sig_artist, sig_album, sig_subtitle, sig_pos, sig_dur, sig_vol_str, sig_codec, sig_viz_label;
    ig_sig_str_t  sig_conn_label, sig_queue_count_str, sig_offline_count_str, sig_engine_str, sig_acct_name, sig_acct_handle;
    ig_sig_f32_t  sig_progress, sig_vol, sig_bar_art_op, sig_sleep_ratio;
    ig_sig_bool_t sig_playing, sig_connected, sig_disconnected, sig_reconnecting, sig_muted, sig_shuffle, sig_liked, sig_disliked, sig_offline, sig_track_pinned;
    ig_sig_bool_t sig_has_album, sig_no_art, sig_compact, sig_repeat_on, sig_viz_on;
    ig_sig_bool_t sig_style_active, sig_ambient_active, sig_stage_viz_active, sig_viz_radial;
    ig_sig_i32_t  sig_showcase, sig_viz_mode, sig_play_icon, sig_repeat_icon, sig_vol_icon, sig_size_icon, sig_art_img, sig_acct_avatar;
    ig_sig_i32_t  sig_like_icon, sig_dislike_icon, sig_pin_icon;
    ig_sig_i32_t  sig_disc_img[SB_DISC_SLOTS];
    ig_sig_i32_t  sig_like_tone, sig_dislike_tone, sig_shuffle_tone, sig_repeat_tone, sig_viz_tone, sig_style_tone, sig_pin_tone;
    ig_sig_rgba_t sig_accent, sig_status_bg;
    ig_sig_bool_t sig_calm_motion;

    /* Drawer signals (0 tick remounts) */
    ig_sig_i32_t  sig_drawer, sig_eq_ver, sig_lyric_active, sig_queue_ver, sig_queue_index, sig_history_ver, sig_sink_count, sig_channels_ver;
    int32_t       prev_lyric_active;
    ig_sig_rgba_t sig_lyric_bg[SB_MAX_LYRIC_LN], sig_lyric_fg[SB_MAX_LYRIC_LN];
    ig_sig_bool_t sig_drawer_open, sig_dr_eq, sig_dr_sleep, sig_dr_output, sig_dr_queue, sig_dr_lyrics;
    ig_sig_bool_t sig_pill_eq, sig_pill_sleep, sig_pill_output, sig_pill_queue, sig_pill_lyrics, sig_pill_library;
    ig_sig_bool_t sig_eq_enabled, sig_eq_loudness, sig_eq_preset_on[SB_EQ_PRESETS];
    ig_sig_f32_t  sig_eq_preamp, sig_eq_band[SB_EQ_BANDS];
    ig_sig_str_t  sig_eq_preamp_str, sig_eq_band_str[SB_EQ_BANDS];
    ig_sig_str_t  sig_sleep_status, sig_sleep_big, sig_sleep_sub, sig_sink_count_str;
    ig_sig_bool_t sig_sleep_active, sig_sleep_can_add5, sig_sleep_opt_on[SB_SLEEP_OPTS];
    ig_sig_bool_t sig_has_upnext, sig_upnext_vis[SB_UPNEXT_MAX], sig_upnext_pinned[SB_UPNEXT_MAX];
    ig_sig_str_t  sig_upnext_title[SB_UPNEXT_MAX], sig_upnext_sub[SB_UPNEXT_MAX];
    ig_sig_i32_t  sig_upnext_img[SB_UPNEXT_MAX], sig_upnext_pin_icon[SB_UPNEXT_MAX], sig_upnext_pin_tone[SB_UPNEXT_MAX];

    /* Studio Library & Command Palette signals */
    ig_sig_bool_t sig_studio_open, sig_mini_vis, sig_browse_active, sig_search_has_text;
    ig_sig_bool_t sig_lib_is_offline, sig_lib_is_songs, sig_liked_pinned;
    ig_sig_bool_t sig_offline_downloading, sig_offline_has_tracks, sig_offline_can_shuffle;
    ig_sig_bool_t sig_offline_has_cols, sig_offline_has_error, sig_offline_has_limit, sig_offline_filter_active;
    ig_sig_bool_t sig_cfg_normalize, sig_cfg_trim_silence, sig_cfg_start_paused;
    ig_sig_bool_t sig_signed_in, sig_signing_in, sig_engine_stopped, sig_has_multi_channels;
    ig_sig_f32_t  sig_offline_usage_ratio, sig_offline_dl_ratio;
    ig_sig_i32_t  sig_studio_tab, sig_lib_section, sig_lib_remote_sec, sig_search_filter;
    ig_sig_i32_t  sig_settings_sec, sig_crossfade_idx, sig_offline_limit_idx;
    ig_sig_i32_t  sig_palette_seq, sig_offline_ver, sig_cached_pls_ver;
    ig_sig_str_t  sig_search_query, sig_browse_id, sig_browse_title, sig_offline_summary, sig_liked_pin_label;
    ig_sig_str_t  sig_offline_storage_str, sig_offline_dl_str, sig_offline_error_str, sig_offline_filter;
} sb_client_t;

bool sb_client_init(sb_client_t *c, ig_ctx_t *ctx, const char *sock_override);
void sb_client_destroy(sb_client_t *c);
int  sb_client_fd(const sb_client_t *c);
bool sb_client_pump(sb_client_t *c);
bool sb_client_tick(sb_client_t *c, float dt);
void sb_client_set_popout_open(sb_client_t *c, bool open);
void sb_client_set_win(sb_client_t *c, ig_win_t win);
void sb_client_toast(sb_client_t *c, const char *msg, ig_tone_t tone);
void sb_client_reconnect(sb_client_t *c);

/* Playback & Queue */
void sb_client_toggle_play(sb_client_t *c);
void sb_client_transport(sb_client_t *c, const char *action);
void sb_client_seek_ratio(sb_client_t *c, float ratio, bool commit);
void sb_client_seek_delta(sb_client_t *c, double delta_sec);
void sb_client_seek_abs(sb_client_t *c, double sec);
void sb_client_set_volume(sb_client_t *c, int vol, bool commit);
void sb_client_step_volume(sb_client_t *c, int delta);
void sb_client_toggle_mute(sb_client_t *c);
void sb_client_toggle_shuffle(sb_client_t *c);
void sb_client_cycle_repeat(sb_client_t *c);
void sb_client_toggle_like(sb_client_t *c);
void sb_client_toggle_dislike(sb_client_t *c);
void sb_client_radio(sb_client_t *c);
void sb_client_radio_video(sb_client_t *c, const char *video_id, const char *title);
void sb_client_toggle_pin(sb_client_t *c);
bool sb_client_is_track_pinned(const sb_client_t *c, const char *video_id);
bool sb_client_is_collection_pinned(const sb_client_t *c, const char *collection_id);
const sb_offline_col_t *sb_client_find_offline_col(const sb_client_t *c, const char *browse_id, const char *playlist_id);
void sb_client_refresh_offline(sb_client_t *c);
void sb_client_play_offline(sb_client_t *c, const char *collection_id, const char *video_id, bool shuffle);
void sb_client_pin_track(sb_client_t *c, const char *video_id, const char *title);
void sb_client_unpin_track(sb_client_t *c, const char *video_id, const char *title);
void sb_client_pin_collection(sb_client_t *c, const char *collection_id, const char *kind, const char *title, const char *playlist_id);
void sb_client_resync_collection(sb_client_t *c, const char *collection_id, const char *kind, const char *title, const char *playlist_id);
void sb_client_resync_all_offline(sb_client_t *c);
void sb_client_unpin_collection(sb_client_t *c, const char *collection_id, const char *title);
void sb_client_offline_clear(sb_client_t *c);
void sb_client_open_offline_library(sb_client_t *c);
void sb_client_set_offline_filter(sb_client_t *c, const char *query);
void sb_client_set_offline_max_mb(sb_client_t *c, uint32_t max_mb);
void sb_client_set_normalize(sb_client_t *c, bool on);
void sb_client_set_trim_silence(sb_client_t *c, bool on);
void sb_client_set_start_paused(sb_client_t *c, bool on);
void sb_client_set_crossfade(sb_client_t *c, int secs);
void sb_client_set_settings_section(sb_client_t *c, int section);
void sb_client_signin_begin(sb_client_t *c);
void sb_client_signin_cancel(sb_client_t *c);
void sb_client_signout(sb_client_t *c);
void sb_client_refresh_account(sb_client_t *c);
void sb_client_engine_toggle(sb_client_t *c);
void sb_client_shuffle_playlist(sb_client_t *c, const char *playlist_id, const char *vid, const char *params, const char *title);
void sb_client_open_studio_settings(sb_client_t *c, int section);
void sb_client_open_studio_lib_section(sb_client_t *c, int lib_sec);
void sb_client_set_showcase(sb_client_t *c, int mode);
void sb_client_set_viz_mode(sb_client_t *c, int mode);
void sb_client_jump_queue(sb_client_t *c, int index);
void sb_client_remove_queue(sb_client_t *c, int index);
void sb_client_move_queue(sb_client_t *c, int from_idx, int to_idx);
void sb_client_queue_add(sb_client_t *c, const char *video_id, const char *title);
void sb_client_queue_play_next(sb_client_t *c, const char *video_id, const char *title);
void sb_client_queue_more(sb_client_t *c);
void sb_client_copy_text(sb_client_t *c, const char *text, const char *toast_msg);
void sb_client_play_item(sb_client_t *c, const sb_media_item_t *it);
void sb_client_play_video(sb_client_t *c, const char *video_id, const char *playlist_id);
void sb_client_cycle_showcase(sb_client_t *c);
void sb_client_cycle_viz_mode(sb_client_t *c, bool allow_off);
void sb_client_toggle_compact(sb_client_t *c);
void sb_client_toggle_calm_motion(sb_client_t *c);
void sb_client_refresh_lyric_colors(sb_client_t *c);

/* Drawers: EQ, Sleep, Output, Queue, Lyrics */
void sb_client_toggle_drawer(sb_client_t *c, int drawer);
void sb_client_close_drawer(sb_client_t *c);
void sb_client_eq_toggle(sb_client_t *c);
void sb_client_eq_preset(sb_client_t *c, int preset_idx);
void sb_client_eq_reset(sb_client_t *c);
void sb_client_eq_set_band(sb_client_t *c, int band, int db, bool commit);
void sb_client_eq_set_preamp(sb_client_t *c, int db, bool commit);
void sb_client_eq_toggle_loudness(sb_client_t *c);
void sb_client_sleep_set(sb_client_t *c, int minutes);
void sb_client_sleep_add5(sb_client_t *c);
void sb_client_refresh_sinks(sb_client_t *c);
void sb_client_select_sink(sb_client_t *c, int sink_idx);
void sb_client_step_viz(sb_client_t *c, float dt, bool ambient, float *out96);

/* Studio Library, Search, Browse, Settings & Command Palette */
void sb_client_open_studio(sb_client_t *c, int tab);
void sb_client_close_studio(sb_client_t *c);
void sb_client_set_studio_tab(sb_client_t *c, int tab);
void sb_client_set_lib_section(sb_client_t *c, int section);
void sb_client_set_search_filter(sb_client_t *c, int filter);
void sb_client_browse_push(sb_client_t *c, const char *browse_id, const char *title);
bool sb_client_browse_pop(sb_client_t *c);
void sb_client_select_channel(sb_client_t *c, const char *page_id);
void sb_client_cache_clear(sb_client_t *c);
void sb_client_engine_restart(sb_client_t *c);

#endif /* OGRE_SWAMPBOX_CLIENT_H */
