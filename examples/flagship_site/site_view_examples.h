#ifndef IGNI_FLAGSHIP_SITE_VIEW_EXAMPLES_H
#define IGNI_FLAGSHIP_SITE_VIEW_EXAMPLES_H

#include "site_state.h"
#include "site_music_viz.h"
#include "site_art_gen.h"

#include "site_ex_topo_state.h"
#include "site_ex_topo_graph.h"
#include "site_ex_topo_views.h"
#include "site_ex_topo_mount.h"
#include "site_ex_music_core.h"
#include "site_ex_music_drawers.h"
#include "site_ex_music_mount.h"

/* ============================================================================================
 * SECTION STATE INITIALIZER & ULTRA-SLIM FULL-BLEED APP SWITCHER SHELL
 * ============================================================================================ */

static void ex_init_state(ig_ctx_t *ctx, site_app_t *app) {
    /* 0. Multicast Hardware Topology */
    app->ex_mc_filter         = ig_sig_i32(ctx, 0);
    app->ex_mc_selected       = ig_sig_i32(ctx, 0);
    app->ex_mc_sel_kind       = ig_sig_i32(ctx, 0);
    app->ex_mc_sel_hw_idx     = ig_sig_i32(ctx, 0);
    app->ex_mc_direct_bypass  = ig_sig_bool(ctx, true);
    app->ex_mc_rev            = ig_sig_i32(ctx, 1);
    app->ex_mc_gpu_sel        = ig_sig_i32(ctx, 0);
    app->ex_mc_ccd_sel        = ig_sig_i32(ctx, 0);
    app->ex_mc_app_gpu[0]     = 0; /* Counter-Strike: Source -> Gaming GPU */
    app->ex_mc_app_gpu[1]     = 1; /* Zen Browser -> Integrated (Cross-GPU) */
    app->ex_mc_app_gpu[2]     = 1; /* Discord -> Integrated (Cross-GPU) */
    app->ex_mc_app_gpu[3]     = 1; /* Terminal -> Integrated */
    app->ex_mc_app_gpu[4]     = 1; /* Steam -> Integrated */
    app->ex_mc_app_ccd[0]     = 0; /* CS:S -> Group 1 */
    app->ex_mc_app_ccd[1]     = 1; /* Zen Browser -> Group 2 */
    app->ex_mc_app_ccd[2]     = 1; /* Discord -> Group 2 */
    app->ex_mc_app_ccd[3]     = 1; /* Terminal -> Group 2 */
    app->ex_mc_app_ccd[4]     = 2; /* Steam -> Auto */
    app->ex_mc_bypass_pill    = ig_sig_str(ctx, "Direct Bypass: On");
    app->ex_mc_open_lbl       = ig_sig_str(ctx, "5 open");
    app->ex_mc_bypass_title   = ig_sig_str(ctx, "Direct Bypass Active");
    app->ex_mc_bypass_desc    = ig_sig_str(ctx, "Your fullscreen game is talking straight to the monitor for lowest lag.");
    app->ex_mc_saving_title   = ig_sig_str(ctx, "2 Apps Saving Gaming GPU");
    app->ex_mc_saving_desc    = ig_sig_str(ctx, "Running on integrated graphics to keep gaming memory free and fans quiet.");
    app->ex_mc_insp_kicker    = ig_sig_str(ctx, "APP ROUTING");
    app->ex_mc_insp_name      = ig_sig_str(ctx, "Counter-Strike: Source");
    app->ex_mc_insp_meta      = ig_sig_str(ctx, "1.8 GiB  -  DISP-EXT-1");
    app->ex_mc_insp_body      = ig_sig_str(ctx, "Choose GPU and CPU core group affinity below.");
    app->ex_mc_rtx_vram       = ig_sig_str(ctx, "2.4 GiB / 8.0 GiB");
    app->ex_mc_rtx_stats      = ig_sig_str(ctx, "38 W  -  54%");
    app->ex_mc_apu_vram       = ig_sig_str(ctx, "348 MiB / 512 MiB");
    app->ex_mc_apu_stats      = ig_sig_str(ctx, "5 W  -  18%");
    app->ex_mc_ccd1_pct       = ig_sig_str(ctx, "46%");
    app->ex_mc_ccd2_pct       = ig_sig_str(ctx, "14%");
    app->ex_mc_smooth_stats   = ig_sig_str(ctx, "DISP-EXT-1  144 FPS  6.9ms");
    app->ex_mc_rtx_frac       = ig_sig_f32(ctx, 0.30f);
    app->ex_mc_apu_frac       = ig_sig_f32(ctx, 0.68f);
    app->ex_mc_ccd1_frac      = ig_sig_f32(ctx, 0.46f);
    app->ex_mc_ccd2_frac      = ig_sig_f32(ctx, 0.14f);

    /* 1. Swampbox Full-Bleed Mini-Player */
    app->ex_swamp_track      = ig_sig_i32(ctx, 0);
    app->ex_swamp_playing    = ig_sig_bool(ctx, false);
    app->ex_swamp_pos_sec    = ig_sig_f32(ctx, 114.0f); /* 1:54 */
    app->ex_swamp_vol        = ig_sig_f32(ctx, 0.72f);  /* 72% */
    app->ex_swamp_shuffle    = ig_sig_bool(ctx, false);
    app->ex_swamp_repeat     = ig_sig_bool(ctx, false);
    app->ex_swamp_liked      = ig_sig_i32(ctx, 1);
    app->ex_swamp_viz_mode   = ig_sig_i32(ctx, 0);
    app->ex_swamp_stage_mode = ig_sig_i32(ctx, 0);
    app->ex_swamp_coverflow  = ig_sig_bool(ctx, false);
    app->ex_swamp_drawer     = ig_sig_i32(ctx, 0);
    app->ex_swamp_eq_bass    = ig_sig_f32(ctx, 2.0f);
    app->ex_swamp_eq_mid     = ig_sig_f32(ctx, 0.5f);
    app->ex_swamp_eq_treble  = ig_sig_f32(ctx, 1.5f);
    app->ex_swamp_sleep_idx  = ig_sig_i32(ctx, 0);
    app->ex_swamp_output_idx = ig_sig_i32(ctx, 0);
    app->ex_swamp_crossfade  = ig_sig_bool(ctx, true);
    app->ex_swamp_loudness   = ig_sig_bool(ctx, true);
    app->ex_swamp_anim_phase = ig_sig_f32(ctx, 0.0f);
    app->ex_swamp_title_txt  = ig_memo_str(ctx, ex_swamp_compute_title, app);
    app->ex_swamp_artist_txt = ig_memo_str(ctx, ex_swamp_compute_artist, app);
    app->ex_swamp_codec_txt  = ig_memo_str(ctx, ex_swamp_compute_codec, app);
    app->ex_swamp_cur_txt    = ig_memo_str(ctx, ex_swamp_compute_cur_time, app);
    app->ex_swamp_dur_txt    = ig_memo_str(ctx, ex_swamp_compute_dur_time, app);
    app->ex_swamp_vol_txt    = ig_memo_str(ctx, ex_swamp_compute_vol_txt, app);
    app->ex_swamp_viz_txt    = ig_memo_str(ctx, ex_swamp_compute_viz_txt, app);
    app->ex_swamp_sleep_txt  = ig_memo_str(ctx, ex_swamp_compute_sleep_txt, app);
    app->ex_swamp_timer      = IG_TIMER_NULL;
}

static void ex_on_switch_app(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    site_navigate_example((site_app_t *)ud, idx);
}

static void ex_wire_switcher_hrefs(ig_ctx_t *ctx, ig_node_t seg) {
    uint32_t ti = 0u;
    for (ig_node_t ch = ig_node_first_child(ctx, seg);
         !ig_node_is_null(ch) && ti < SITE_EX_COUNT;
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, ch, &info) && info.role == IG_A11Y_ROLE_TAB) {
            char ex_href[48];
            snprintf(ex_href, sizeof(ex_href), "#/examples/%s", k_site_ex_meta[ti++].slug);
            ig_a11y_set_href(ctx, ch, ex_href);
        }
    }
}

static void examples_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app->examples_inited) {
        ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
        ig_scope_push(ctx, sc);
        ex_init_state(ctx, app);
        ig_scope_pop(ctx);
        app->examples_inited = true;
    }
    ig_on_cleanup(ctx, ex_cleanup_all_timers, app);

    static const char *const k_app_labels_wide[SITE_EX_COUNT] = {
        "Hardware Topology",
        "Music Player",
    };
    static const char *const k_app_labels_compact[SITE_EX_COUNT] = {
        "Topology",
        "Music",
    };

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Real App Examples Showcase",
        }) {
            /* Ultra-Slim App Switcher Bar directly below site navbar (live breakpoint labels, 0 mount-only checks!) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                            .pad = ig_pad_xy_rem(0.75f, 0.28f),
                            .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Example application switcher",
            }) {
                IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                    ig_node_t seg_wide = IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_app_labels_wide,
                        .count      = SITE_EX_COUNT,
                        .active     = app->ex_idx_sig,
                        .a11y_label = "Switch between Hardware Topology and Music Player desktop apps",
                        .on_change  = ex_on_switch_app,
                        .ud         = app,
                    });
                    ex_wire_switcher_hrefs(ctx, seg_wide);
                }
                IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                    ig_node_t seg_compact = IG_SEGMENTED(&(ig_segmented_t){
                        .labels     = k_app_labels_compact,
                        .count      = SITE_EX_COUNT,
                        .active     = app->ex_idx_sig,
                        .a11y_label = "Switch example app compact",
                        .on_change  = ex_on_switch_app,
                        .ud         = app,
                    });
                    ex_wire_switcher_hrefs(ctx, seg_compact);
                }
            }

            /* Dedicated Full-Bleed App Viewport (entire remaining viewport height!) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f) },
            }) {
                IG_SWITCH(app->ex_idx_sig) {
                    IG_MATCH(0, ex_mount_multicast, app);
                    IG_MATCH(1, ex_mount_swampbox,  app);
                    IG_MATCH_DEFAULT(ex_mount_multicast, app);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_EXAMPLES_H */
