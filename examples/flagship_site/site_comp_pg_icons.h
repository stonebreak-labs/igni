#ifndef IGNI_FLAGSHIP_SITE_COMP_PG_ICONS_H
#define IGNI_FLAGSHIP_SITE_COMP_PG_ICONS_H

/* ==================== Page 1 Add-On: Circular & Custom-Vector Buttons + 65-Icon Gallery ==================== */

typedef struct {
    ig_icon_t   icon;
    const char *name;
} cw_icon_entry_t;

static const cw_icon_entry_t k_cw_all_icons[65] = {
    { IG_ICON_PLUS,          "IG_ICON_PLUS"          },
    { IG_ICON_MINUS,         "IG_ICON_MINUS"         },
    { IG_ICON_CLOSE,         "IG_ICON_CLOSE"         },
    { IG_ICON_CHECK,         "IG_ICON_CHECK"         },
    { IG_ICON_CHEVRON_RIGHT, "IG_ICON_CHEVRON_RIGHT" },
    { IG_ICON_CHEVRON_DOWN,  "IG_ICON_CHEVRON_DOWN"  },
    { IG_ICON_SEARCH,        "IG_ICON_SEARCH"        },
    { IG_ICON_SETTINGS,      "IG_ICON_SETTINGS"      },
    { IG_ICON_SUN_MOON,      "IG_ICON_SUN_MOON"      },
    { IG_ICON_PLAY,          "IG_ICON_PLAY"          },
    { IG_ICON_PAUSE,         "IG_ICON_PAUSE"         },
    { IG_ICON_FOLDER,        "IG_ICON_FOLDER"        },
    { IG_ICON_FILE,          "IG_ICON_FILE"          },
    { IG_ICON_CODE,          "IG_ICON_CODE"          },
    { IG_ICON_INFO,          "IG_ICON_INFO"          },
    { IG_ICON_WARNING,       "IG_ICON_WARNING"       },
    { IG_ICON_ERROR,         "IG_ICON_ERROR"         },
    { IG_ICON_SUN,           "IG_ICON_SUN"           },
    { IG_ICON_MOON,          "IG_ICON_MOON"          },
    { IG_ICON_TERMINAL,      "IG_ICON_TERMINAL"      },
    { IG_ICON_SLIDERS,       "IG_ICON_SLIDERS"       },
    { IG_ICON_LAYERS,        "IG_ICON_LAYERS"        },
    { IG_ICON_SPARKLES,      "IG_ICON_SPARKLES"      },
    { IG_ICON_COPY,          "IG_ICON_COPY"          },
    { IG_ICON_WINDOW,        "IG_ICON_WINDOW"        },
    { IG_ICON_MENU,          "IG_ICON_MENU"          },
    { IG_ICON_CHEVRON_UP,    "IG_ICON_CHEVRON_UP"    },
    { IG_ICON_CHEVRON_LEFT,  "IG_ICON_CHEVRON_LEFT"  },
    { IG_ICON_ARROW_RIGHT,   "IG_ICON_ARROW_RIGHT"   },
    { IG_ICON_EXTERNAL_LINK, "IG_ICON_EXTERNAL_LINK" },
    { IG_ICON_EYE,           "IG_ICON_EYE"           },
    { IG_ICON_ZAP,           "IG_ICON_ZAP"           },
    { IG_ICON_MESSAGE,       "IG_ICON_MESSAGE"       },
    { IG_ICON_STOP,          "IG_ICON_STOP"          },
    { IG_ICON_SKIP_PREV,     "IG_ICON_SKIP_PREV"     },
    { IG_ICON_SKIP_NEXT,     "IG_ICON_SKIP_NEXT"     },
    { IG_ICON_SHUFFLE,       "IG_ICON_SHUFFLE"       },
    { IG_ICON_REPEAT,        "IG_ICON_REPEAT"        },
    { IG_ICON_REPEAT_ONE,    "IG_ICON_REPEAT_ONE"    },
    { IG_ICON_VOLUME,        "IG_ICON_VOLUME"        },
    { IG_ICON_VOLUME_LOW,    "IG_ICON_VOLUME_LOW"    },
    { IG_ICON_VOLUME_MUTE,   "IG_ICON_VOLUME_MUTE"   },
    { IG_ICON_RADIO,         "IG_ICON_RADIO"         },
    { IG_ICON_QUEUE,         "IG_ICON_QUEUE"         },
    { IG_ICON_LYRICS,        "IG_ICON_LYRICS"        },
    { IG_ICON_EQUALIZER,     "IG_ICON_EQUALIZER"     },
    { IG_ICON_MIC,           "IG_ICON_MIC"           },
    { IG_ICON_MIC_OFF,       "IG_ICON_MIC_OFF"       },
    { IG_ICON_HEART,         "IG_ICON_HEART"         },
    { IG_ICON_HEART_FILL,    "IG_ICON_HEART_FILL"    },
    { IG_ICON_THUMB_UP,      "IG_ICON_THUMB_UP"      },
    { IG_ICON_STAR,          "IG_ICON_STAR"          },
    { IG_ICON_PIN,           "IG_ICON_PIN"           },
    { IG_ICON_MORE_HORIZ,    "IG_ICON_MORE_HORIZ"    },
    { IG_ICON_MORE_VERT,     "IG_ICON_MORE_VERT"     },
    { IG_ICON_MAXIMIZE,      "IG_ICON_MAXIMIZE"      },
    { IG_ICON_MINIMIZE,      "IG_ICON_MINIMIZE"      },
    { IG_ICON_GLOBE,         "IG_ICON_GLOBE"         },
    { IG_ICON_CALENDAR,      "IG_ICON_CALENDAR"      },
    { IG_ICON_CLOCK,         "IG_ICON_CLOCK"         },
    { IG_ICON_CLOUD,         "IG_ICON_CLOUD"         },
    { IG_ICON_WIFI,          "IG_ICON_WIFI"          },
    { IG_ICON_BLUETOOTH,     "IG_ICON_BLUETOOTH"     },
    { IG_ICON_BATTERY,       "IG_ICON_BATTERY"       },
    { IG_ICON_CPU,           "IG_ICON_CPU"           },
};

typedef struct {
    site_app_t *app;
    ig_sig_t    playing_sig;
    ig_sig_t    play_icon_sig;
    ig_sig_t    shuffle_sig;
    ig_sig_t    liked_sig;
    ig_sig_t    like_icon_sig;
    ig_sig_t    transport_status;
    ig_sig_t    gallery_status;
    int32_t     track_idx;
} cw_btn_m2_rt_t;

typedef struct {
    cw_btn_m2_rt_t *rt;
    uint32_t        icon_idx;
} cw_icon_cell_ud_t;

static void cw_paint_crystal_vec(ig_path_t *out_fill, ig_path_t *out_stroke,
                                 float *io_stroke_w, ig_rgba_t fg, void *ud) {
    (void)out_fill; (void)fg; (void)ud;
    if (io_stroke_w) *io_stroke_w = 1.85f;
    if (!out_stroke) return;
    ig_path_move_to(out_stroke, 12.0f, 2.5f);
    ig_path_line_to(out_stroke, 21.0f, 12.0f);
    ig_path_line_to(out_stroke, 12.0f, 21.5f);
    ig_path_line_to(out_stroke, 3.0f, 12.0f);
    ig_path_close(out_stroke);
    ig_path_move_to(out_stroke, 7.0f, 12.0f);
    ig_path_line_to(out_stroke, 9.8f, 12.0f);
    ig_path_line_to(out_stroke, 11.4f, 8.2f);
    ig_path_line_to(out_stroke, 13.0f, 15.8f);
    ig_path_line_to(out_stroke, 14.5f, 12.0f);
    ig_path_line_to(out_stroke, 17.0f, 12.0f);
}

static void cw_btn_m2_update_status(ig_ctx_t *ctx, cw_btn_m2_rt_t *rt, const char *action) {
    bool playing = ig_sig_get_bool(ctx, rt->playing_sig);
    bool shuf    = ig_sig_get_bool(ctx, rt->shuffle_sig);
    bool liked   = ig_sig_get_bool(ctx, rt->liked_sig);
    ig_sig_fmt(ctx, rt->transport_status,
               "%s  |  Track #%d  |  %s  |  Shuffle: %s  |  Favorite: %s",
               action, (int)(rt->track_idx + 1),
               playing ? "Playing" : "Paused",
               shuf ? "ON" : "OFF",
               liked ? "YES" : "NO");
}

static void cw_btn_m2_play(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    bool next = !ig_sig_get_bool(ev->ctx, rt->playing_sig);
    IG_BATCH(ev->ctx) {
        ig_sig_set_bool(ev->ctx, rt->playing_sig, next);
        ig_sig_set_i32(ev->ctx, rt->play_icon_sig, (int32_t)(next ? IG_ICON_PAUSE : IG_ICON_PLAY));
    }
    cw_btn_m2_update_status(ev->ctx, rt, next ? "Play toggled" : "Pause toggled");
}

static void cw_btn_m2_prev(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    rt->track_idx = (rt->track_idx + 4) % 5;
    cw_btn_m2_update_status(ev->ctx, rt, "Skipped previous");
}

static void cw_btn_m2_next(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    rt->track_idx = (rt->track_idx + 1) % 5;
    cw_btn_m2_update_status(ev->ctx, rt, "Skipped next");
}

static void cw_btn_m2_shuffle(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->shuffle_sig, !ig_sig_get_bool(ev->ctx, rt->shuffle_sig));
    cw_btn_m2_update_status(ev->ctx, rt, "Toggled shuffle");
}

static void cw_btn_m2_like(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    bool next = !ig_sig_get_bool(ev->ctx, rt->liked_sig);
    IG_BATCH(ev->ctx) {
        ig_sig_set_bool(ev->ctx, rt->liked_sig, next);
        ig_sig_set_i32(ev->ctx, rt->like_icon_sig, (int32_t)(next ? IG_ICON_HEART_FILL : IG_ICON_HEART));
    }
    cw_btn_m2_update_status(ev->ctx, rt, next ? "Marked favorite" : "Cleared favorite");
}

static void cw_btn_m2_custom_vec(ig_ev_t *ev, void *ud) {
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ud;
    cw_btn_m2_update_status(ev->ctx, rt, "Custom IG_STROKE_VIEWBOX vector button clicked");
    if (rt->app && rt->app->toasts) {
        ig_toast_push(rt->app->toasts, "Custom 24x24 vector button activated", IG_TONE_ACCENT, 1400u);
    }
}

static void cw_btn_m2_pick_icon(ig_ev_t *ev, void *ud) {
    cw_icon_cell_ud_t *cu = (cw_icon_cell_ud_t *)ud;
    if (!cu || !cu->rt || cu->icon_idx >= 65u) return;
    const cw_icon_entry_t *e = &k_cw_all_icons[cu->icon_idx];
    ig_clipboard_set(ev->ctx, e->name, strlen(e->name));
    ig_sig_fmt(ev->ctx, cu->rt->gallery_status, "Selected #%02u / 65: %s (copied to clipboard)",
               (unsigned)(cu->icon_idx + 1u), e->name);
}

static void cw_mount_pg_buttons_m2(ig_ctx_t *ctx, site_app_t *app) {
    ig_ctx_t *_ig_ctx = ctx;
    cw_btn_m2_rt_t *rt = (cw_btn_m2_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_btn_m2_rt_t));
    if (!rt) return;
    rt->app              = app;
    rt->playing_sig      = ig_sig_bool(ctx, false);
    rt->play_icon_sig    = ig_sig_i32(ctx, (int32_t)IG_ICON_PLAY);
    rt->shuffle_sig      = ig_sig_bool(ctx, true);
    rt->liked_sig        = ig_sig_bool(ctx, false);
    rt->like_icon_sig    = ig_sig_i32(ctx, (int32_t)IG_ICON_HEART);
    rt->transport_status = ig_sig_str(ctx, "Ready  |  Track #1  |  Paused  |  Shuffle: ON  |  Favorite: NO");
    rt->gallery_status   = ig_sig_str(ctx, "Hover any of the 65 built-in 24x24 vector icons for its enum name; click to copy.");

    IG_CARD(&(ig_card_t){
        .title    = "Circular & Custom-Vector Icon Buttons (IG_BTN_CIRCLE)",
        .subtitle = "Pill-circle transport controls with reactive icon_sig / active_sig plus a custom 24x24 .on_paint_vec prism scaled cleanly via IG_STROKE_VIEWBOX.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.70f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SHUFFLE, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                .variant = IG_BTN_GHOST, .active_sig = rt->shuffle_sig,
                .a11y_label = "Toggle shuffle", .tooltip = "Toggle Shuffle",
                .on_click = cw_btn_m2_shuffle, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SKIP_PREV, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .a11y_label = "Previous track", .tooltip = "Previous Track",
                .on_click = cw_btn_m2_prev, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon_sig = rt->play_icon_sig, .shape = IG_BTN_CIRCLE, .size_rem = 2.75f,
                .variant = IG_BTN_SOLID, .a11y_label = "Play or pause track", .tooltip = "Play / Pause",
                .on_click = cw_btn_m2_play, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SKIP_NEXT, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .a11y_label = "Next track", .tooltip = "Next Track",
                .on_click = cw_btn_m2_next, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon_sig = rt->like_icon_sig, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                .variant = IG_BTN_GHOST, .active_sig = rt->liked_sig,
                .a11y_label = "Toggle favorite track", .tooltip = "Toggle Favorite",
                .on_click = cw_btn_m2_like, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .on_paint_vec = cw_paint_crystal_vec, .shape = IG_BTN_CIRCLE, .size_rem = 1.90f,
                .variant = IG_BTN_OUTLINE, .a11y_label = "Small custom vector prism",
                .tooltip = "Custom .on_paint_vec (1.90rem, IG_STROKE_VIEWBOX)",
                .on_click = cw_btn_m2_custom_vec, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .on_paint_vec = cw_paint_crystal_vec, .shape = IG_BTN_CIRCLE, .size_rem = 2.60f,
                .variant = IG_BTN_TINTED, .a11y_label = "Large custom vector prism",
                .tooltip = "Custom .on_paint_vec (2.60rem, IG_STROKE_VIEWBOX)",
                .on_click = cw_btn_m2_custom_vec, .ud = rt,
            });
        }
        IG_TEXT_BIND(rt->transport_status, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });
    }

    IG_CARD(&(ig_card_t){
        .title    = "65 Built-In 24x24 Vector Icons Gallery",
        .subtitle = "Pure-math 4x MSAA vector paths cached into GPU triangle batches with zero icon-font or texture bloat.",
        .elev     = IG_ELEV_1,
        .gap      = ig_rem(0.65f),
    }) {
        IG_TEXT_BIND(rt->gallery_status, &(ig_text_t){
            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true,
        });
        cw_icon_cell_ud_t *cells = (cw_icon_cell_ud_t *)ig_scope_calloc(ctx, 65u, sizeof(cw_icon_cell_ud_t));
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(2.75rem, 1fr))",
            .gap  = ig_rem(0.40f),
        }) {
            for (uint32_t i = 0u; i < 65u; i++) {
                if (cells) { cells[i].rt = rt; cells[i].icon_idx = i; }
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon       = k_cw_all_icons[i].icon,
                    .variant    = IG_BTN_SURFACE,
                    .size_rem   = 2.50f,
                    .a11y_label = k_cw_all_icons[i].name,
                    .tooltip    = k_cw_all_icons[i].name,
                    .on_click   = cw_btn_m2_pick_icon,
                    .ud         = cells ? &cells[i] : NULL,
                });
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_PG_ICONS_H */
