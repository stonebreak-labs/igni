#ifndef IGNI_FLAGSHIP_SITE_HOME_CRAFT_H
#define IGNI_FLAGSHIP_SITE_HOME_CRAFT_H
/* ==================== Section 1: Flagship Landing Page (#/) ==================== */

typedef struct {
    ig_node_t stage;
    ig_node_t vec_grid;
    ig_node_t vec_accent;
    ig_node_t vec_chroma;
    ig_node_t glass;
} home_glass_demo_rt_t;

static void home_glass_demo_sync(ig_ctx_t *ctx, void *ud) {
    home_glass_demo_rt_t *rt = (home_glass_demo_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!rt) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (ig_node_is_alive(ctx, rt->vec_grid)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        for (int s = 1; s <= 7; s++) {
            float x0 = (float)s * 45.0f;
            ig_path_move_to(&p, x0, 0.0f);
            ig_path_line_to(&p, x0, 180.0f);
        }
        ig_path_move_to(&p, 0.0f, 60.0f);  ig_path_line_to(&p, 360.0f, 60.0f);
        ig_path_move_to(&p, 0.0f, 120.0f); ig_path_line_to(&p, 360.0f, 120.0f);
        ig_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.10f : 0.08f), 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_grid, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_accent)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 84.0f, 76.0f, 48.0f);
        ig_path_rounded_rect(&p, 214.0f, 24.0f, 96.0f, 52.0f, 26.0f);
        ig_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            ig_rgba_a(th->accent, th->is_dark ? 0.72f : 0.42f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_accent, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->vec_chroma)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 274.0f, 114.0f, 44.0f);
        ig_path_rounded_rect(&p, 48.0f, 118.0f, 116.0f, 22.0f, 11.0f);
        ig_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            ig_rgba_a(th->amber, th->is_dark ? 0.72f : 0.44f),
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->vec_chroma, 360.0f, 180.0f);
        ig_path_free(&p);
    }

    if (ig_node_is_alive(ctx, rt->stage)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->stage);
        st.bg_kind         = IG_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.54f : 0.28f), 0.0f
        };
        st.grad_stops[1]   = (ig_grad_stop_t){
            ig_rgba_mix(th->bg_card, th->amber, th->is_dark ? 0.34f : 0.16f), 0.58f
        };
        st.grad_stops[2]   = (ig_grad_stop_t){
            ig_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.72f), 1.0f
        };
        ig_node_set_style(ctx, rt->stage, &st);
    }
    if (ig_node_is_alive(ctx, rt->glass)) {
        ig_style_t cs = *ig_node_get_style(ctx, rt->glass);
        cs.bg_kind          = IG_BG_SOLID;
        cs.bg_tok           = IG_TOK_NONE;
        cs.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.64f : 0.80f);
        cs.border_tok       = IG_TOK_NONE;
        cs.border_w         = 0.0f;
        cs.elev             = IG_ELEV_2;
        cs.inner_rim        = 0.16f;
        cs.backdrop_blur_px = 20.0f;
        ig_node_set_style(ctx, rt->glass, &cs);
    }
}

static void home_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    site_studio_detach_target(app->ctx, app, app->home_play_preview_root);
    app->home_play_editor_node  = IG_NODE_NULL;
    app->home_play_preview_root = IG_NODE_NULL;
    app->home_play_status_dot   = IG_NODE_NULL;
    app->home_play_host_scope   = IG_SCOPE_NULL;
}

typedef struct {
    site_app_t *app;
    ig_node_t  hero_glass;
    ig_node_t  motion_btn;
} home_hero_rt_t;

static void home_bg_on_toggle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    bool cur = ig_sig_get_bool(ev->ctx, app->bg_anim_sig);
    ig_sig_set_bool(ev->ctx, app->bg_anim_sig, !cur);
}

static void home_hero_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_hero_rt_t *rt = (home_hero_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool anim_on = ig_sig_get_bool(ctx, rt->app->bg_anim_sig);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    if (!tok) return;

    if (ig_node_is_alive(ctx, rt->hero_glass)) {
        ig_rgba_t base = th ? th->bg_card : tok->surface_card;
        ig_node_set_bg_color(ctx, rt->hero_glass,
                              ig_rgba_a(base, tok->is_dark ? 0.52f : 0.80f));
    }
    if (ig_node_is_alive(ctx, rt->motion_btn)) {
        bool running = anim_on && !ig_calm_motion(ctx);
        ig_a11y_set_label(ctx, rt->motion_btn,
                           running ? "Pause ambient backdrop drift" : "Enable gentle ambient backdrop drift");
        ig_node_t ic = ig_node_first_child(ctx, rt->motion_btn);
        if (ig_node_is_alive(ctx, ic) && ig_node_kind(ctx, ic) == IG_NODE_ICON) {
            ig_node_set_icon(ctx, ic, running ? IG_ICON_PAUSE : IG_ICON_PLAY,
                              0.75f, IG_TOK_FG_SECONDARY, ig_rgba(0, 0, 0, 0));
        }
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t   scroll_node;
    ig_node_t   outer_col;
    ig_node_t   top_pad_col;
    ig_node_t   bottom_pad_col;
    ig_node_t   hero_glass;
    ig_node_t   eyebrow_pill;
    ig_node_t   sb_link;
    ig_node_t   hero_title_col;
    ig_node_t   editorial_col;
    ig_node_t   cli_card;
    ig_node_t   agents_card;
    ig_node_t   cta_card;
    ig_node_t   footer_row;
    ig_node_t   section_h2[4];
    bool        is_compact;
} home_bp_rt_t;

static void home_set_pad_gap(ig_ctx_t *ctx, ig_node_t n, bool set_pad, ig_edges_t pad, float gap_rem) {
    if (!ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    if (set_pad) li.pad = pad;
    if (gap_rem >= 0.0f) {
        li.gap_x = ig_rem(gap_rem);
        li.gap_y = li.gap_x;
    }
    ig_node_set_layout(ctx, n, &li);
}

static void home_bp_sync_effect(ig_ctx_t *ctx, void *ud) {
    home_bp_rt_t *rt = (home_bp_rt_t *)ud;
    if (!ctx || !rt || !rt->app || !ig_node_is_alive(ctx, rt->scroll_node)) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool compact = (ig_node_breakpoint(ctx, rt->scroll_node) <= IG_BP_SM);
    if (compact == rt->is_compact) return;
    rt->is_compact = compact;

    ig_edges_t zpad = ig_pad_rem(0.0f);
    home_set_pad_gap(ctx, rt->scroll_node,    true,  ig_pad_trbl_rem(0.0f, 0.0f, compact ? 2.0f : 3.25f, 0.0f), -1.0f);
    home_set_pad_gap(ctx, rt->outer_col,      false, zpad, compact ? 1.85f : 2.85f);
    home_set_pad_gap(ctx, rt->top_pad_col,    true,  compact ? ig_pad_trbl_rem(1.0f, 0.55f, 0.0f, 0.55f)
                                                             : ig_pad_trbl_rem(2.0f, 1.50f, 0.0f, 1.50f),
                     compact ? 2.0f : 3.25f);
    home_set_pad_gap(ctx, rt->bottom_pad_col, true,  compact ? ig_pad_xy_rem(0.55f, 0.0f) : ig_pad_xy_rem(1.50f, 0.0f), -1.0f);
    home_set_pad_gap(ctx, rt->hero_glass,     true,  compact ? ig_pad_xy_rem(1.10f, 1.45f)
                                                             : ig_pad_trbl_rem(2.30f, 3.00f, 1.85f, 3.00f),
                     compact ? 0.95f : 1.25f);
    home_set_pad_gap(ctx, rt->eyebrow_pill,   true,  compact ? ig_pad_trbl_rem(0.18f, 0.25f, 0.18f, 0.52f)
                                                             : ig_pad_trbl_rem(0.22f, 0.35f, 0.22f, 0.72f),
                     compact ? 0.26f : 0.40f);
    home_set_pad_gap(ctx, rt->sb_link,        true,  ig_pad_xy_rem(compact ? 0.30f : 0.42f, 0.12f), -1.0f);
    home_set_pad_gap(ctx, rt->hero_title_col, false, zpad, compact ? 0.35f : 0.50f);
    home_set_pad_gap(ctx, rt->editorial_col,  false, zpad, compact ? 2.0f : 3.25f);
    home_set_pad_gap(ctx, rt->cli_card,       true,  ig_pad_rem(compact ? 1.0f : 1.35f), -1.0f);
    home_set_pad_gap(ctx, rt->agents_card,    true,  ig_pad_xy_rem(compact ? 0.65f : 1.05f, compact ? 0.75f : 0.95f), -1.0f);
    home_set_pad_gap(ctx, rt->cta_card,       true,  ig_pad_rem(compact ? 1.10f : 1.65f), -1.0f);
    home_set_pad_gap(ctx, rt->footer_row,     false, zpad, compact ? 0.55f : 0.90f);
    for (uint32_t i = 0u; i < 4u; i++) {
        if (ig_node_is_alive(ctx, rt->section_h2[i])) {
            ig_node_set_text_style(ctx, rt->section_h2[i],
                                   compact ? IG_TYPE_H2 : IG_TYPE_H1,
                                   IG_TOK_FG_PRIMARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), true);
        }
    }
}

static void home_on_link_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx && ig_node_is_alive(ev->ctx, ev->current_target)) {
        ig_node_set_bg_tok(ev->ctx, ev->current_target, IG_TOK_SURFACE_ELEVATED);
    }
}

static void home_on_link_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx && ig_node_is_alive(ev->ctx, ev->current_target)) {
        ig_node_set_bg_tok(ev->ctx, ev->current_target, IG_TOK_NONE);
    }
}

static void home_on_pill_enter(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx && ig_node_is_alive(ev->ctx, ev->current_target)) {
        ig_node_set_bg_tok(ev->ctx, ev->current_target, IG_TOK_SURFACE_TINTED);
    }
}

static void home_on_pill_leave(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx && ig_node_is_alive(ev->ctx, ev->current_target)) {
        ig_node_set_bg_tok(ev->ctx, ev->current_target, IG_TOK_SURFACE_ELEVATED);
    }
}

static void home_on_go_docs(ig_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, 0); }
static void home_on_go_studio(ig_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void home_on_go_manifesto(ig_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void home_on_go_manifesto_agents(ig_ev_t *ev, void *ud) {
    (void)ud;
    if (ev && ev->ctx) ig_router_go(ev->ctx, "/manifesto#agent-tooling");
}
static void home_on_go_docs_cli(ig_ev_t *ev, void *ud)   { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, (int32_t)site_find_doc_slug("igni-cli")); }

static const char k_home_hero_h1[] = "Modern UI. Native speed. Zero deps.";
static const char k_home_hero_body[] =
    "Everything a modern UI stack needs in one pure-C11 library and static CLI: "
    "reactive components, Flexbox & Grid, GPU shaders, live hot-reload, automated verification, "
    "and WCAG 2.2 AA auditing \xE2\x80\x94 shipping native desktop and WebAssembly with zero runtime.";

static void home_mount_craft_section(ig_ctx_t *ctx, home_bp_rt_t *bp_rt, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.10f),
                    .w = ig_pct(100.0f), .max_w = ig_rem(66.0f) },
    }) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.28f), .w = ig_pct(100.0f) }) {
            IG_TEXT("CRAFT & ARCHITECTURE", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
            });
            ig_node_t h2 = IG_TEXT("Native Optical Craft, Down to the Pixel", &(ig_text_t){
                .role = compact ? IG_TYPE_H2 : IG_TYPE_H1,
                .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
            if (bp_rt) bp_rt->section_h2[1] = h2;
            ig_a11y_set_role(ctx, h2, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, h2, 2u);
            IG_TEXT(
                "Every surface, glyph, and signal update is built from first principles for 144 Hz clarity on desktop and browser GPUs alike.",
                &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        }

        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(18rem, 1fr))",
            .gap  = ig_rem(1.10f),
        }) {
            /* Craft Card 1: Layered Surfaces & Frosted Glass */
            IG_CARD(&(ig_card_t){
                .title = "Layered Surfaces",
                .elev  = IG_ELEV_1,
                .gap   = ig_rem(0.70f),
            }) {
                ig_node_t stg = IG_NODE_NULL, gls = IG_NODE_NULL;
                ig_node_t vgrid = IG_NODE_NULL, vacc = IG_NODE_NULL, vchr = IG_NODE_NULL;
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .min_h = ig_rem(10.5f),
                                .pad = ig_pad_xy_rem(1.05f, 1.40f),
                                .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .clip_overflow = true },
                    .style  = { .border_tok = IG_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.55f },
                }) {
                    stg   = ig_builder_parent(ctx);
                    vgrid = site_bh_add_vec_layer(ctx, stg);
                    vacc  = site_bh_add_vec_layer(ctx, stg);
                    vchr  = site_bh_add_vec_layer(ctx, stg);

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .w = ig_pct(86.0f),
                                    .pad = ig_pad_xy_rem(0.95f, 0.72f),
                                    .gap = ig_rem(0.22f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.60f, .elev = IG_ELEV_2,
                                    .inner_rim = 0.16f,
                                    .backdrop_blur = 20.0f },
                    }) {
                        gls = ig_builder_parent(ctx);
                        IG_TEXT("Frosted Glass",
                                 &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        IG_TEXT("Single-pass shadows and live blur over vector geometry.",
                                 &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    }
                }
                {
                    home_glass_demo_rt_t *grt = (home_glass_demo_rt_t *)ig_scope_calloc(
                        ctx, 1u, sizeof(home_glass_demo_rt_t));
                    if (grt) {
                        grt->stage      = stg;
                        grt->vec_grid   = vgrid;
                        grt->vec_accent = vacc;
                        grt->vec_chroma = vchr;
                        grt->glass      = gls;
                        ig_effect_create(ctx, home_glass_demo_sync, grt);
                    }
                }
                IG_TEXT(
                    "Stepped tonal tiers, curved top specular rims, analytical drop shadows, and frosted blur composite in linear light so overlays stay crisp over live scrolling content.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }

            /* Craft Card 2: OLED 4-Phase Typography */
            IG_CARD(&(ig_card_t){
                .title = "OLED 4-Phase Typography",
                .elev  = IG_ELEV_1,
                .gap   = ig_rem(0.70f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.90f, 0.75f),
                                .gap = ig_rem(0.28f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    IG_TEXT("The quick brown fox jumps over 0123456789.",
                             &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    IG_TEXT("ig_set(ctx, state->opacity, 0.85f);",
                             &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER }) {
                        IG_BADGE(&(ig_badge_t){ .text = "0 RGB fringing", .tone = IG_TONE_ACCENT });
                        IG_BADGE(&(ig_badge_t){ .text = "1.0x / 1.25x / 1.5x", .tone = IG_TONE_MUTED });
                    }
                }
                IG_TEXT(
                    "Spacing-locked four-phase glyphs automatically choose 3x linear-light RGB/BGR subpixel AA on standard-DPI LCDs and pure 0-LSB grayscale on OLED, HiDPI, and translucent surfaces with identical wrapping and stroke weight.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }

            /* Craft Card 3: Fine-Grained Signals & Zero-Layout Updates */
            IG_CARD(&(ig_card_t){
                .title = "Fine-Grained Signals",
                .elev  = IG_ELEV_1,
                .gap   = ig_rem(0.70f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.90f, 0.75f),
                                .gap = ig_rem(0.50f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE,
                                .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    IG_ROW(&(ig_row_t){
                        .gap = ig_rem(0.24f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f),
                    }) {
                        static const struct {
                            const char *txt; ig_color_tok_t bg; ig_color_tok_t fg;
                        } k_sig_steps[3] = {
                            { "ig_set",   IG_TOK_SURFACE_ELEVATED, IG_TOK_ACCENT_FG  },
                            { "Leaf",     IG_TOK_SURFACE_ELEVATED, IG_TOK_FG_PRIMARY },
                            { "0 Layout", IG_TOK_SURFACE_TINTED,   IG_TOK_SUCCESS_FG },
                        };
                        for (uint32_t si = 0u; si < 3u; si++) {
                            if (si > 0u) {
                                IG_ICON(IG_ICON_ARROW_RIGHT, &(ig_icon_spec_t){
                                    .size_rem = 0.68f, .fg_tok = IG_TOK_FG_TERTIARY,
                                });
                            }
                            IG_BOX(&(ig_box_t){
                                .layout = { .pad = ig_pad_xy_rem(0.38f, 0.22f) },
                                .style  = { .bg_tok = k_sig_steps[si].bg, .radius_rem = 0.35f,
                                            .elev = IG_ELEV_1, .inner_rim = 0.14f },
                            }) {
                                IG_TEXT(k_sig_steps[si].txt, &(ig_text_t){
                                    .role = IG_TYPE_CODE_SM, .fg_tok = k_sig_steps[si].fg,
                                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS,
                                });
                            }
                        }
                    }
                    IG_ROW(&(ig_row_t){
                        .gap = ig_rem(0.55f), .wrap = true, .align_x = IG_SPACE_BETWEEN,
                        .align_y = IG_CENTER, .w = ig_pct(100.0f),
                    }) {
                        IG_TEXT(IG_BENCH_PAINT_NS_STR " / paint update", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .wrap = true,
                        });
                        IG_TEXT("0 Virtual DOM diffs", &(ig_text_t){
                            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                        });
                    }
                }
                IG_TEXT(
                    "Views mount once into flat C arrays. Updating a color, slider, opacity, or theme touches only the bound leaf node and skips layout completely, while closing a view frees its entire scope in one sweep.",
                    &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}

typedef struct {
    site_app_t *app;
    const char *path;
} home_dest_ud_t;

static void home_on_dest_click(ig_ev_t *ev, void *ud) {
    home_dest_ud_t *du = (home_dest_ud_t *)ud;
    if (!ev || !ev->ctx || !du || !du->path) return;
    ig_router_go(ev->ctx, du->path);
}

static void home_open_ext_url(ig_ctx_t *ctx, site_app_t *app, const char *url, const char *toast) {
    if (!ctx || !url) return;
    if (!ig_open_url(ctx, url)) {
        ig_clipboard_set(ctx, url, strlen(url));
        if (app && app->toasts) ig_toast_push(app->toasts, toast, IG_TONE_ACCENT, 1800u);
    }
}

static void home_on_open_stonebreak(ig_ev_t *ev, void *ud) {
    if (ev) home_open_ext_url(ev->ctx, (site_app_t *)ud, "https://stonebreak.dev", "Copied stonebreak.dev URL to clipboard");
}

static void home_on_open_github(ig_ev_t *ev, void *ud) {
    if (ev) home_open_ext_url(ev->ctx, (site_app_t *)ud, "https://github.com/stonebreak-labs/igni", "Copied GitHub URL to clipboard");
}

static void home_on_inspect_live(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ev || !ev->ctx || !app) return;
    ig_inspector_t *insp = ig_win_inspector(ev->ctx, app->win);
    if (!insp) return;
    ig_inspector_toggle(insp);
}

static void home_on_inspect_key(ig_ev_t *ev, void *ud) {
    if (!ev || !ev->ctx) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        home_on_inspect_live(ev, ud);
        ev->stop_propagation = true;
        ev->prevent_default  = true;
    }
}

static void home_mount_ext_link(ig_ctx_t *ctx, site_app_t *app, const char *label,
                                const char *a11y_label, const char *href, ig_ev_fn on_click) {
    (void)site_home_mount_ext_link(ctx, label, a11y_label, href, IG_BTN_GHOST, false, on_click, app);
}

#endif /* IGNI_FLAGSHIP_SITE_HOME_CRAFT_H */
