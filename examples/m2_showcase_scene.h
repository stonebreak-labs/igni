#ifndef IGNI_M2_SHOWCASE_SCENE_H
#define IGNI_M2_SHOWCASE_SCENE_H

#include <igni/igni.h>
#include <math.h>
#include <string.h>

typedef struct {
    ig_win_t  primary_win;
    ig_win_t  secondary_win;
    ig_win_t  popup_win;
    ig_node_t popup_anchor_btn;
    ig_node_t spring_badge_node;
    ig_node_t blur_stage_node;
    ig_node_t blur_card_node;
    ig_node_t vector_node;
    ig_node_t rich_text_node;

    ig_sig_t  clicks;
    ig_sig_t  status_txt;
    ig_sig_t  animate_spin;
    float      phase_rad;
} m2_showcase_t;

static void m2_compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t c = ig_sig_get_i32(ctx, m->clicks);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_str_fmt(out, "Pure C11 DOD  |  1rem = %.0fpx  |  Clicks: %d",
                tok ? tok->rem_px : 15.0f,
                (int)c);
}

static void m2_on_toggle_theme(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void m2_on_inc(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t v = ig_sig_get_i32(ev->ctx, m->clicks);
    ig_sig_set_i32(ev->ctx, m->clicks, v + 1);
    if (ig_node_is_alive(ev->ctx, m->spring_badge_node)) {
        ig_spring_node(ev->ctx, m->spring_badge_node, IG_ANIM_PROP_ROT_RAD,
                        m->phase_rad + 0.35f, ig_spring_snappy());
    }
}

static void m2_on_toggle_spin(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    bool cur = ig_sig_get_bool(ev->ctx, m->animate_spin);
    ig_sig_set_bool(ev->ctx, m->animate_spin, !cur);
}

static void m2_on_close_secondary(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!ig_win_is_null(m->secondary_win)) {
        ig_win_destroy(ev->ctx, m->secondary_win);
        m->secondary_win = IG_WIN_NULL;
    }
}

static void m2_on_open_secondary(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!ig_win_is_null(m->secondary_win) && ig_win_is_alive(ev->ctx, m->secondary_win)) {
        ig_win_destroy(ev->ctx, m->secondary_win);
        m->secondary_win = IG_WIN_NULL;
        return;
    }
    float dpi = ig_win_dpi_scale(ev->ctx, m->primary_win);
    const ig_tokens_t *tok = ig_ctx_tokens(ev->ctx);
    float sw = ig_rem_px(tok, 30.0f);
    float sh = ig_rem_px(tok, 15.5f);
    m->secondary_win = ig_win_create(ev->ctx, "Igni " IGNI_VERSION_TAG " — Secondary Window", sw, sh, dpi);
    if (ig_win_is_null(m->secondary_win)) return;

    ig_node_t root = ig_win_root(ev->ctx, m->secondary_win);
    IG_MOUNT(ev->ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .pad = ig_pad_rem(1.0f), .gap = ig_rem(0.75f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
        }) {
            IG_CARD(&(ig_card_t){
                .title = "Secondary Window",
                .badge = "Shared Signals",
                .elev  = IG_ELEV_2,
            }) {
                IG_TEXT("Independent xdg_toplevel window sharing one reactive ig_ctx_t, theme signal, and Vulkan device.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_TEXT_BIND(m->status_txt, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f) }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Toggle Theme", .icon = IG_ICON_SUN_MOON,
                        .variant = IG_BTN_SOLID, .on_click = m2_on_toggle_theme,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Close", .icon = IG_ICON_CLOSE,
                        .variant = IG_BTN_SURFACE, .on_click = m2_on_close_secondary, .ud = m,
                    });
                }
            }
        }
    }
}

static void m2_on_popup_action(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t v = ig_sig_get_i32(ev->ctx, m->clicks);
    ig_sig_set_i32(ev->ctx, m->clicks, v + 5);
    if (!ig_win_is_null(m->popup_win)) {
        ig_win_destroy(ev->ctx, m->popup_win);
        m->popup_win = IG_WIN_NULL;
    }
}

static void m2_on_open_popup(ig_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!ig_win_is_null(m->popup_win) && ig_win_is_alive(ev->ctx, m->popup_win)) {
        ig_win_destroy(ev->ctx, m->popup_win);
        m->popup_win = IG_WIN_NULL;
        return;
    }
    ig_rect_t anchor = ig_node_rect(ev->ctx, m->popup_anchor_btn);
    if (anchor.w < 1.0f) anchor = (ig_rect_t){ 24.0f, 56.0f, 120.0f, 36.0f };
    const ig_tokens_t *tok = ig_ctx_tokens(ev->ctx);
    m->popup_win = ig_win_create_popup(ev->ctx, m->primary_win, anchor,
                                        ig_rem_px(tok, 14.5f), ig_rem_px(tok, 9.5f));
    if (ig_win_is_null(m->popup_win)) return;

    ig_node_t root = ig_win_root(ev->ctx, m->popup_win);
    IG_MOUNT(ev->ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.45f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_STRONG,
                        .border_w = 1.0f, .radius_rem = 0.65f, .elev = IG_ELEV_3 },
            .role   = IG_A11Y_ROLE_MENU, .a11y_label = "Native Popup Menu",
        }) {
            IG_TEXT("Compositor xdg_popup", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG });
            IG_BUTTON(&(ig_btn_t){
                .label = "Boost Counter (+5)", .icon = IG_ICON_ZAP,
                .variant = IG_BTN_SOLID, .on_click = m2_on_popup_action, .ud = m,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Flip Dark / Light", .icon = IG_ICON_SUN_MOON,
                .variant = IG_BTN_SURFACE, .on_click = m2_on_toggle_theme,
            });
        }
    }
}

static inline bool m2_showcase_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!ctx || !m || !ig_node_is_alive(ctx, m->spring_badge_node)) return false;
    if (!ig_sig_get_bool(ctx, m->animate_spin)) return false;
    m->phase_rad += dt_sec * 0.9f;
    float s = 1.0f + 0.045f * sinf(m->phase_rad * 2.0f);
    ig_affine2d_t tf = {
        .tx = 0.0f, .ty = 0.0f,
        .sx = s, .sy = s,
        .rot_rad = 0.14f * sinf(m->phase_rad),
        .ox = 0.5f, .oy = 0.5f,
    };
    /* Paint-only mutation -> ZERO layout passes! */
    ig_node_set_transform(ctx, m->spring_badge_node, tf);
    return true;
}

static void m2_sync_glass_effect(ig_ctx_t *ctx, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (ig_node_is_alive(ctx, m->blur_card_node)) {
        const ig_tokens_t *tok = ig_ctx_tokens(ctx);
        ig_node_set_bg_color(ctx, m->blur_card_node, ig_rgba_a(tok->surface_card, 0.76f));
    }
}

static void m2_showcase_mount(ig_ctx_t *ctx, ig_win_t win, m2_showcase_t *m) {
    memset(m, 0, sizeof(*m));
    m->primary_win  = win;
    m->clicks       = ig_sig_i32(ctx, 1);
    m->animate_spin = ig_sig_bool(ctx, false);
    m->status_txt   = ig_memo_str(ctx, m2_compute_status, m);

    ig_node_t root = ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .pad = ig_pad_rem(0.85f), .gap = ig_rem(0.75f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni M2 Showcase",
        }) {
            /* ── Top Header Bar (full-width, snug height — zero vertical stretch!) ── */
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(2.1f), .h = ig_rem(2.1f), .align_x = IG_CENTER, .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.55f, .elev = IG_ELEV_1 },
                    }) {
                        IG_ICON(IG_ICON_SPARKLES, &(ig_icon_spec_t){ .size_rem = 1.2f, .fg_tok = IG_TOK_ACCENT_ON });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.1f) }) {
                        IG_TEXT("Igni " IGNI_VERSION_TAG, &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        IG_TEXT_BIND(m->status_txt, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    }
                }

                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Toggle Theme", .icon = IG_ICON_SUN_MOON,
                        .variant = IG_BTN_SOLID, .on_click = m2_on_toggle_theme,
                    });
                    m->popup_anchor_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Popup", .icon = IG_ICON_LAYERS,
                        .variant = IG_BTN_SURFACE, .on_click = m2_on_open_popup, .ud = m,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "New Window", .icon = IG_ICON_WINDOW,
                        .variant = IG_BTN_OUTLINE, .on_click = m2_on_open_secondary, .ud = m,
                    });
                }
            }

            /* ── Main Responsive 2x2 CSS Grid inside Scroll Container ── */
            IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.0f, 0.85f, 0.5f, 0.0f) }) {
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(22rem, 1fr))",
                .gap  = ig_rem(0.75f),
            }) {
                /* 1. System Typography & Multi-Span Rich Text Card */
                IG_CARD(&(ig_card_t){
                    .title = "System Typography",
                    .badge = "7-Step Scale",
                    .elev  = IG_ELEV_1,
                    .gap   = ig_rem(0.45f),
                }) {
                    IG_TEXT("Display Scale", &(ig_text_t){ .role = IG_TYPE_DISPLAY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.6f), .wrap = true, .align_y = IG_CENTER }) {
                        IG_TEXT("H1 Title",  &(ig_text_t){ .role = IG_TYPE_H1,    .fg_tok = IG_TOK_FG_PRIMARY });
                        IG_TEXT("H2 Head",   &(ig_text_t){ .role = IG_TYPE_H2,    .fg_tok = IG_TOK_FG_PRIMARY });
                        IG_TEXT("H3 Sub",    &(ig_text_t){ .role = IG_TYPE_H3,    .fg_tok = IG_TOK_FG_SECONDARY });
                        IG_TEXT("Small",     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
                    }
                    IG_TEXT("ig_sig_t s = ig_sig_i32(ctx, 144);",
                             &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .selectable = true });

                    /* Multi-span rich text run */
                    m->rich_text_node = IG_TEXT("Linear-light text: bold, monospace, accent.",
                                                 &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                    const ig_text_span_t spans[3] = {
                        { .start = 19u, .len = 4u, .bold = true, .fg_tok = IG_TOK_FG_PRIMARY },
                        { .start = 25u, .len = 9u, .monospace = true, .fg_tok = IG_TOK_SUCCESS_FG },
                        { .start = 36u, .len = 6u, .bold = true, .underline = true, .fg_tok = IG_TOK_ACCENT_FG },
                    };
                    ig_node_set_text_spans(ctx, m->rich_text_node, spans, 3u);
                }

                /* 2. Full Post-FX Optical Stage: Gradients + Analytical erf Shadow + Kawase Blur */
                IG_CARD(&(ig_card_t){
                    .title = "Kawase Frosted Glass",
                    .badge = "RGBA16F Linear",
                    .elev  = IG_ELEV_2,
                    .gap   = ig_rem(0.45f),
                }) {
                    /* Vivid multi-stop gradient backdrop stage */
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(8.5f),
                                    .pad = ig_pad_rem(0.75f), .align_x = IG_CENTER, .align_y = IG_CENTER },
                    }) {
                        m->blur_stage_node = ig_builder_parent(ctx);
                        /* Translucent frosted-glass card floating over vivid linear gradient */
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_pct(88.0f), .pad = ig_pad_xy_rem(0.85f, 0.6f), .gap = ig_rem(0.25f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_STRONG,
                                        .border_w = 1.0f, .radius_rem = 0.65f, .elev = IG_ELEV_3,
                                        .backdrop_blur = 18.0f },
                        }) {
                            m->blur_card_node = ig_builder_parent(ctx);
                            IG_TEXT("Multi-Pass Dual Kawase Blur",
                                     &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            IG_TEXT("Analytical erf shadow + linear pyramid + blue-noise dither",
                                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                    /* Configure 3-stop linear gradient on the optical stage */
                    ig_style_t gst = *ig_node_get_style(ctx, m->blur_stage_node);
                    gst.bg_kind         = IG_BG_LINEAR_GRAD;
                    gst.grad_angle_deg  = 35.0f;
                    gst.grad_stop_count = 3u;
                    gst.grad_stops[0]   = (ig_grad_stop_t){ ig_rgba_hex("#0284c7", 1.0f), 0.0f };
                    gst.grad_stops[1]   = (ig_grad_stop_t){ ig_rgba_hex("#7c3aed", 1.0f), 0.52f };
                    gst.grad_stops[2]   = (ig_grad_stop_t){ ig_rgba_hex("#ec4899", 1.0f), 1.0f };
                    gst.radius          = ig_radii_all(12.0f);
                    ig_node_set_style(ctx, m->blur_stage_node, &gst);

                    /* Reactive frosted-glass tint synchronized atomically with theme signal (0 layout work) */
                    (void)ig_effect_create(ctx, m2_sync_glass_effect, m);
                }

                /* 3. Pure-C11 2D Vector Paths & Built-in Crisp Vector Icon Library */
                IG_CARD(&(ig_card_t){
                    .title = "2D Vectors & Icons",
                    .badge = "Ear-Clip + AA",
                    .elev  = IG_ELEV_1,
                    .gap   = ig_rem(0.45f),
                }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.8f), .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                        /* Custom cubic Bezier vector artwork */
                        m->vector_node = ig_node_create(ctx, IG_NODE_VECTOR);
                        ig_node_append(ctx, ig_builder_parent(ctx), m->vector_node);
                        ig_layout_in_t vli = ig_layout_in_default();
                        vli.width  = ig_rem(4.8f);
                        vli.height = ig_rem(4.8f);
                        ig_node_set_layout(ctx, m->vector_node, &vli);
                        {
                            ig_path_t p;
                            ig_path_init(&p, ig_alloc_default());
                            ig_path_move_to(&p, 44.0f, 6.0f);
                            ig_path_cubic_to(&p, 68.0f, 22.0f, 80.0f, 44.0f, 44.0f, 82.0f);
                            ig_path_cubic_to(&p, 8.0f,  44.0f, 20.0f, 22.0f, 44.0f, 6.0f);
                            ig_path_close(&p);
                            ig_node_set_vector(ctx, m->vector_node, p.cmds, p.count,
                                                ig_rgba_hex("#38bdf8", 0.35f),
                                                ig_rgba_hex("#38bdf8", 1.0f), 2.5f);
                            ig_path_free(&p);
                        }

                        /* Built-in crisp 24x24 vector icon showcase strip */
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .fill = true }) {
                            static const ig_icon_t k_icons[16] = {
                                IG_ICON_PLUS, IG_ICON_MINUS, IG_ICON_CHECK, IG_ICON_CLOSE,
                                IG_ICON_SEARCH, IG_ICON_SUN, IG_ICON_MOON, IG_ICON_SETTINGS,
                                IG_ICON_PLAY, IG_ICON_FOLDER, IG_ICON_FILE, IG_ICON_CODE,
                                IG_ICON_TERMINAL, IG_ICON_SLIDERS, IG_ICON_LAYERS, IG_ICON_ZAP
                            };
                            for (uint32_t k = 0u; k < 16u; k++) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .w = ig_rem(1.85f), .h = ig_rem(1.85f),
                                                .align_x = IG_CENTER, .align_y = IG_CENTER },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.4f },
                                }) {
                                    IG_ICON(k_icons[k], &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IG_TOK_FG_PRIMARY });
                                }
                            }
                        }
                    }
                }

                /* 4. 144Hz GPU Subtree Affine Transform Layer + Reactive Actions */
                IG_CARD(&(ig_card_t){
                    .title = "Affine Transform Layer",
                    .badge = "0 Layout Work",
                    .elev  = IG_ELEV_1,
                    .gap   = ig_rem(0.45f),
                }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.85f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(12.6f), .h = ig_rem(4.6f),
                                        .pad = ig_pad_rem(0.75f), .align_x = IG_CENTER, .align_y = IG_CENTER },
                            .style  = { .border_tok = IG_TOK_BORDER_STRONG, .border_w = 1.5f,
                                        .radius_rem = 0.65f, .elev = IG_ELEV_2 },
                        }) {
                            m->spring_badge_node = ig_builder_parent(ctx);
                            IG_TEXT("Rotated GPU Layer", &(ig_text_t){ .role = IG_TYPE_H3, .fg_color = ig_rgba_hex("#f8fafc", 1.0f) });
                            IG_TEXT("Crisp SDF + Text AA", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_color = ig_rgba_hex("#e2e8f0", 1.0f) });
                        }
                        /* Radial gradient + subtle initial rotation (-4 deg) */
                        ig_style_t rst = *ig_node_get_style(ctx, m->spring_badge_node);
                        rst.bg_kind         = IG_BG_RADIAL_GRAD;
                        rst.grad_stop_count = 2u;
                        rst.grad_stops[0]   = (ig_grad_stop_t){ ig_rgba_hex("#0369a1", 1.0f), 0.0f };
                        rst.grad_stops[1]   = (ig_grad_stop_t){ ig_rgba_hex("#1e3a8a", 1.0f), 1.0f };
                        rst.has_transform   = true;
                        rst.transform       = (ig_affine2d_t){ 0.0f, 0.0f, 1.0f, 1.0f, -0.07f, 0.5f, 0.5f };
                        ig_node_set_style(ctx, m->spring_badge_node, &rst);

                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f) }) {
                            IG_BUTTON(&(ig_btn_t){
                                .label = "Impulse Spring", .icon = IG_ICON_PLUS,
                                .variant = IG_BTN_SOLID, .on_click = m2_on_inc, .ud = m,
                            });
                            IG_BUTTON(&(ig_btn_t){
                                .label = "144Hz Motion", .icon = IG_ICON_PLAY,
                                .variant = IG_BTN_SURFACE, .on_click = m2_on_toggle_spin, .ud = m,
                            });
                        }
                    }
                }
            }
            }
        }
    }
}

#endif /* IGNI_M2_SHOWCASE_SCENE_H */
