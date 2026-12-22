#ifndef IGNITE_M2_SHOWCASE_SCENE_H
#define IGNITE_M2_SHOWCASE_SCENE_H

#include <igniteui/igniteui.h>
#include <math.h>
#include <string.h>

typedef struct {
    iui_win_t  primary_win;
    iui_win_t  secondary_win;
    iui_win_t  popup_win;
    iui_node_t popup_anchor_btn;
    iui_node_t spring_badge_node;
    iui_node_t blur_stage_node;
    iui_node_t blur_card_node;
    iui_node_t vector_node;
    iui_node_t rich_text_node;

    iui_sig_t  clicks;
    iui_sig_t  status_txt;
    iui_sig_t  animate_spin;
    float      phase_rad;
} m2_showcase_t;

static void m2_compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t c = iui_sig_get_i32(ctx, m->clicks);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_str_fmt(out, "Pure C11 DOD  |  1rem = %.0fpx  |  Clicks: %d",
                tok ? tok->rem_px : 15.0f,
                (int)c);
}

static void m2_on_toggle_theme(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void m2_on_inc(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t v = iui_sig_get_i32(ev->ctx, m->clicks);
    iui_sig_set_i32(ev->ctx, m->clicks, v + 1);
    if (iui_node_is_alive(ev->ctx, m->spring_badge_node)) {
        iui_spring_node(ev->ctx, m->spring_badge_node, IUI_ANIM_PROP_ROT_RAD,
                        m->phase_rad + 0.35f, iui_spring_snappy());
    }
}

static void m2_on_toggle_spin(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    bool cur = iui_sig_get_bool(ev->ctx, m->animate_spin);
    iui_sig_set_bool(ev->ctx, m->animate_spin, !cur);
}

static void m2_on_close_secondary(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!iui_win_is_null(m->secondary_win)) {
        iui_win_destroy(ev->ctx, m->secondary_win);
        m->secondary_win = IUI_WIN_NULL;
    }
}

static void m2_on_open_secondary(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!iui_win_is_null(m->secondary_win) && iui_win_is_alive(ev->ctx, m->secondary_win)) {
        iui_win_destroy(ev->ctx, m->secondary_win);
        m->secondary_win = IUI_WIN_NULL;
        return;
    }
    float dpi = iui_win_dpi_scale(ev->ctx, m->primary_win);
    const iui_tokens_t *tok = iui_ctx_tokens(ev->ctx);
    float sw = iui_rem_px(tok, 30.0f);
    float sh = iui_rem_px(tok, 15.5f);
    m->secondary_win = iui_win_create(ev->ctx, "Ignite UI " IGNITE_UI_VERSION_TAG " — Secondary Window", sw, sh, dpi);
    if (iui_win_is_null(m->secondary_win)) return;

    iui_node_t root = iui_win_root(ev->ctx, m->secondary_win);
    IUI_MOUNT(ev->ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .pad = iui_pad_rem(1.0f), .gap = iui_rem(0.75f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
        }) {
            IUI_CARD(&(iui_card_t){
                .title = "Secondary Window",
                .badge = "Shared Signals",
                .elev  = IUI_ELEV_2,
            }) {
                IUI_TEXT("Independent xdg_toplevel window sharing one reactive iui_ctx_t, theme signal, and Vulkan device.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_TEXT_BIND(m->status_txt, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f) }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Toggle Theme", .icon = IUI_ICON_SUN_MOON,
                        .variant = IUI_BTN_SOLID, .on_click = m2_on_toggle_theme,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Close", .icon = IUI_ICON_CLOSE,
                        .variant = IUI_BTN_SURFACE, .on_click = m2_on_close_secondary, .ud = m,
                    });
                }
            }
        }
    }
}

static void m2_on_popup_action(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    int32_t v = iui_sig_get_i32(ev->ctx, m->clicks);
    iui_sig_set_i32(ev->ctx, m->clicks, v + 5);
    if (!iui_win_is_null(m->popup_win)) {
        iui_win_destroy(ev->ctx, m->popup_win);
        m->popup_win = IUI_WIN_NULL;
    }
}

static void m2_on_open_popup(iui_ev_t *ev, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!iui_win_is_null(m->popup_win) && iui_win_is_alive(ev->ctx, m->popup_win)) {
        iui_win_destroy(ev->ctx, m->popup_win);
        m->popup_win = IUI_WIN_NULL;
        return;
    }
    iui_rect_t anchor = iui_node_rect(ev->ctx, m->popup_anchor_btn);
    if (anchor.w < 1.0f) anchor = (iui_rect_t){ 24.0f, 56.0f, 120.0f, 36.0f };
    const iui_tokens_t *tok = iui_ctx_tokens(ev->ctx);
    m->popup_win = iui_win_create_popup(ev->ctx, m->primary_win, anchor,
                                        iui_rem_px(tok, 14.5f), iui_rem_px(tok, 9.5f));
    if (iui_win_is_null(m->popup_win)) return;

    iui_node_t root = iui_win_root(ev->ctx, m->popup_win);
    IUI_MOUNT(ev->ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.45f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_STRONG,
                        .border_w = 1.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_3 },
            .role   = IUI_A11Y_ROLE_MENU, .a11y_label = "Native Popup Menu",
        }) {
            IUI_TEXT("Compositor xdg_popup", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG });
            IUI_BUTTON(&(iui_btn_t){
                .label = "Boost Counter (+5)", .icon = IUI_ICON_ZAP,
                .variant = IUI_BTN_SOLID, .on_click = m2_on_popup_action, .ud = m,
            });
            IUI_BUTTON(&(iui_btn_t){
                .label = "Flip Dark / Light", .icon = IUI_ICON_SUN_MOON,
                .variant = IUI_BTN_SURFACE, .on_click = m2_on_toggle_theme,
            });
        }
    }
}

static inline bool m2_showcase_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    if (!ctx || !m || !iui_node_is_alive(ctx, m->spring_badge_node)) return false;
    if (!iui_sig_get_bool(ctx, m->animate_spin)) return false;
    m->phase_rad += dt_sec * 0.9f;
    float s = 1.0f + 0.045f * sinf(m->phase_rad * 2.0f);
    iui_affine2d_t tf = {
        .tx = 0.0f, .ty = 0.0f,
        .sx = s, .sy = s,
        .rot_rad = 0.14f * sinf(m->phase_rad),
        .ox = 0.5f, .oy = 0.5f,
    };
    /* Paint-only mutation -> ZERO layout passes! */
    iui_node_set_transform(ctx, m->spring_badge_node, tf);
    return true;
}

static void m2_sync_glass_effect(iui_ctx_t *ctx, void *ud) {
    m2_showcase_t *m = (m2_showcase_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (iui_node_is_alive(ctx, m->blur_card_node)) {
        const iui_tokens_t *tok = iui_ctx_tokens(ctx);
        iui_node_set_bg_color(ctx, m->blur_card_node, iui_rgba_a(tok->surface_card, 0.76f));
    }
}

static void m2_showcase_mount(iui_ctx_t *ctx, iui_win_t win, m2_showcase_t *m) {
    memset(m, 0, sizeof(*m));
    m->primary_win  = win;
    m->clicks       = iui_sig_i32(ctx, 1);
    m->animate_spin = iui_sig_bool(ctx, false);
    m->status_txt   = iui_memo_str(ctx, m2_compute_status, m);

    iui_node_t root = iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .pad = iui_pad_rem(0.85f), .gap = iui_rem(0.75f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI M2 Showcase",
        }) {
            /* ── Top Header Bar (full-width, snug height — zero vertical stretch!) ── */
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(2.1f), .h = iui_rem(2.1f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },
                    }) {
                        IUI_ICON(IUI_ICON_SPARKLES, &(iui_icon_spec_t){ .size_rem = 1.2f, .fg_tok = IUI_TOK_ACCENT_ON });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.1f) }) {
                        IUI_TEXT("Ignite UI " IGNITE_UI_VERSION_TAG, &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        IUI_TEXT_BIND(m->status_txt, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    }
                }

                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Toggle Theme", .icon = IUI_ICON_SUN_MOON,
                        .variant = IUI_BTN_SOLID, .on_click = m2_on_toggle_theme,
                    });
                    m->popup_anchor_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Popup", .icon = IUI_ICON_LAYERS,
                        .variant = IUI_BTN_SURFACE, .on_click = m2_on_open_popup, .ud = m,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "New Window", .icon = IUI_ICON_WINDOW,
                        .variant = IUI_BTN_OUTLINE, .on_click = m2_on_open_secondary, .ud = m,
                    });
                }
            }

            /* ── Main Responsive 2x2 CSS Grid inside Scroll Container ── */
            IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.0f, 0.85f, 0.5f, 0.0f) }) {
            IUI_GRID(&(iui_grid_t){
                .cols = "repeat(auto-fit, minmax(22rem, 1fr))",
                .gap  = iui_rem(0.75f),
            }) {
                /* 1. System Typography & Multi-Span Rich Text Card */
                IUI_CARD(&(iui_card_t){
                    .title = "System Typography",
                    .badge = "7-Step Scale",
                    .elev  = IUI_ELEV_1,
                    .gap   = iui_rem(0.45f),
                }) {
                    IUI_TEXT("Display Scale", &(iui_text_t){ .role = IUI_TYPE_DISPLAY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.6f), .wrap = true, .align_y = IUI_CENTER }) {
                        IUI_TEXT("H1 Title",  &(iui_text_t){ .role = IUI_TYPE_H1,    .fg_tok = IUI_TOK_FG_PRIMARY });
                        IUI_TEXT("H2 Head",   &(iui_text_t){ .role = IUI_TYPE_H2,    .fg_tok = IUI_TOK_FG_PRIMARY });
                        IUI_TEXT("H3 Sub",    &(iui_text_t){ .role = IUI_TYPE_H3,    .fg_tok = IUI_TOK_FG_SECONDARY });
                        IUI_TEXT("Small",     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                    }
                    IUI_TEXT("iui_sig_t s = iui_sig_i32(ctx, 144);",
                             &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true, .selectable = true });

                    /* Multi-span rich text run */
                    m->rich_text_node = IUI_TEXT("Linear-light text: bold, monospace, accent.",
                                                 &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true });
                    const iui_text_span_t spans[3] = {
                        { .start = 19u, .len = 4u, .bold = true, .fg_tok = IUI_TOK_FG_PRIMARY },
                        { .start = 25u, .len = 9u, .monospace = true, .fg_tok = IUI_TOK_SUCCESS_FG },
                        { .start = 36u, .len = 6u, .bold = true, .underline = true, .fg_tok = IUI_TOK_ACCENT_FG },
                    };
                    iui_node_set_text_spans(ctx, m->rich_text_node, spans, 3u);
                }

                /* 2. Full Post-FX Optical Stage: Gradients + Analytical erf Shadow + Kawase Blur */
                IUI_CARD(&(iui_card_t){
                    .title = "Kawase Frosted Glass",
                    .badge = "RGBA16F Linear",
                    .elev  = IUI_ELEV_2,
                    .gap   = iui_rem(0.45f),
                }) {
                    /* Vivid multi-stop gradient backdrop stage */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_pct(100.0f), .min_h = iui_rem(8.5f),
                                    .pad = iui_pad_rem(0.75f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                    }) {
                        m->blur_stage_node = iui_builder_parent(ctx);
                        /* Translucent frosted-glass card floating over vivid linear gradient */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_pct(88.0f), .pad = iui_pad_xy_rem(0.85f, 0.6f), .gap = iui_rem(0.25f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                        .border_w = 1.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_3,
                                        .backdrop_blur = 18.0f },
                        }) {
                            m->blur_card_node = iui_builder_parent(ctx);
                            IUI_TEXT("Multi-Pass Dual Kawase Blur",
                                     &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            IUI_TEXT("Analytical erf shadow + linear pyramid + blue-noise dither",
                                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                    /* Configure 3-stop linear gradient on the optical stage */
                    iui_style_t gst = *iui_node_get_style(ctx, m->blur_stage_node);
                    gst.bg_kind         = IUI_BG_LINEAR_GRAD;
                    gst.grad_angle_deg  = 35.0f;
                    gst.grad_stop_count = 3u;
                    gst.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_hex("#0284c7", 1.0f), 0.0f };
                    gst.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_hex("#7c3aed", 1.0f), 0.52f };
                    gst.grad_stops[2]   = (iui_grad_stop_t){ iui_rgba_hex("#ec4899", 1.0f), 1.0f };
                    gst.radius          = iui_radii_all(12.0f);
                    iui_node_set_style(ctx, m->blur_stage_node, &gst);

                    /* Reactive frosted-glass tint synchronized atomically with theme signal (0 layout work) */
                    (void)iui_effect_create(ctx, m2_sync_glass_effect, m);
                }

                /* 3. Pure-C11 2D Vector Paths & Built-in Crisp Vector Icon Library */
                IUI_CARD(&(iui_card_t){
                    .title = "2D Vectors & Icons",
                    .badge = "Ear-Clip + AA",
                    .elev  = IUI_ELEV_1,
                    .gap   = iui_rem(0.45f),
                }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.8f), .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                        /* Custom cubic Bezier vector artwork */
                        m->vector_node = iui_node_create(ctx, IUI_NODE_VECTOR);
                        iui_node_append(ctx, iui_builder_parent(ctx), m->vector_node);
                        iui_layout_in_t vli = iui_layout_in_default();
                        vli.width  = iui_rem(4.8f);
                        vli.height = iui_rem(4.8f);
                        iui_node_set_layout(ctx, m->vector_node, &vli);
                        {
                            iui_path_t p;
                            iui_path_init(&p, iui_alloc_default());
                            iui_path_move_to(&p, 44.0f, 6.0f);
                            iui_path_cubic_to(&p, 68.0f, 22.0f, 80.0f, 44.0f, 44.0f, 82.0f);
                            iui_path_cubic_to(&p, 8.0f,  44.0f, 20.0f, 22.0f, 44.0f, 6.0f);
                            iui_path_close(&p);
                            iui_node_set_vector(ctx, m->vector_node, p.cmds, p.count,
                                                iui_rgba_hex("#38bdf8", 0.35f),
                                                iui_rgba_hex("#38bdf8", 1.0f), 2.5f);
                            iui_path_free(&p);
                        }

                        /* Built-in crisp 24x24 vector icon showcase strip */
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true, .fill = true }) {
                            static const iui_icon_t k_icons[16] = {
                                IUI_ICON_PLUS, IUI_ICON_MINUS, IUI_ICON_CHECK, IUI_ICON_CLOSE,
                                IUI_ICON_SEARCH, IUI_ICON_SUN, IUI_ICON_MOON, IUI_ICON_SETTINGS,
                                IUI_ICON_PLAY, IUI_ICON_FOLDER, IUI_ICON_FILE, IUI_ICON_CODE,
                                IUI_ICON_TERMINAL, IUI_ICON_SLIDERS, IUI_ICON_LAYERS, IUI_ICON_ZAP
                            };
                            for (uint32_t k = 0u; k < 16u; k++) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .w = iui_rem(1.85f), .h = iui_rem(1.85f),
                                                .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.4f },
                                }) {
                                    IUI_ICON(k_icons[k], &(iui_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IUI_TOK_FG_PRIMARY });
                                }
                            }
                        }
                    }
                }

                /* 4. 144Hz GPU Subtree Affine Transform Layer + Reactive Actions */
                IUI_CARD(&(iui_card_t){
                    .title = "Affine Transform Layer",
                    .badge = "0 Layout Work",
                    .elev  = IUI_ELEV_1,
                    .gap   = iui_rem(0.45f),
                }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.85f), .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_rem(12.6f), .h = iui_rem(4.6f),
                                        .pad = iui_pad_rem(0.75f), .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                            .style  = { .border_tok = IUI_TOK_BORDER_STRONG, .border_w = 1.5f,
                                        .radius_rem = 0.65f, .elev = IUI_ELEV_2 },
                        }) {
                            m->spring_badge_node = iui_builder_parent(ctx);
                            IUI_TEXT("Rotated GPU Layer", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_color = iui_rgba_hex("#f8fafc", 1.0f) });
                            IUI_TEXT("Crisp SDF + Text AA", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_color = iui_rgba_hex("#e2e8f0", 1.0f) });
                        }
                        /* Radial gradient + subtle initial rotation (-4 deg) */
                        iui_style_t rst = *iui_node_get_style(ctx, m->spring_badge_node);
                        rst.bg_kind         = IUI_BG_RADIAL_GRAD;
                        rst.grad_stop_count = 2u;
                        rst.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_hex("#0369a1", 1.0f), 0.0f };
                        rst.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_hex("#1e3a8a", 1.0f), 1.0f };
                        rst.has_transform   = true;
                        rst.transform       = (iui_affine2d_t){ 0.0f, 0.0f, 1.0f, 1.0f, -0.07f, 0.5f, 0.5f };
                        iui_node_set_style(ctx, m->spring_badge_node, &rst);

                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f) }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Impulse Spring", .icon = IUI_ICON_PLUS,
                                .variant = IUI_BTN_SOLID, .on_click = m2_on_inc, .ud = m,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "144Hz Motion", .icon = IUI_ICON_PLAY,
                                .variant = IUI_BTN_SURFACE, .on_click = m2_on_toggle_spin, .ud = m,
                            });
                        }
                    }
                }
            }
            }
        }
    }
}

#endif /* IGNITE_M2_SHOWCASE_SCENE_H */
