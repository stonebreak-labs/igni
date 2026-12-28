#ifndef IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H
#define IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H

#include "site_state.h"
#include "site_benchmarks_data.h"

#include "site_manifesto_widgets.h"

/* ── Breakout Visual (Ch 06): Sleek 5-Row Monospace `igni` Command Strip (56rem) ── */
static SITE_NOINLINE void manifesto_build_igni_strip(ig_ctx_t *ctx) {
    VIEW(ctx) {
    const site_man_igni_row_t *k_rows = SC_GET_ARR(man_igni_rows);

    BOX(
        .dir = IG_DIR_COL, .w = pct(100.0f), .clip_overflow = true,
        .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                    .inner_rim = 0.14f, .backdrop_blur = 20.0f
    ) {
        /* Header strip */
        BOX(
            .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = rem(0.50f), .wrap = true, .w = pct(100.0f),
                        .pad = pad_xy_rem(0.95f, 0.65f),
            .bg_tok = IG_TOK_SURFACE_ELEVATED
        ) {
            TEXT("IGNI CLI",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
            );
            TEXT(IG_BENCH_IGNI_MUSL_STR " static musl \xC2\xB7 " IG_BENCH_TOOL_COUNT_STR " subcommands \xC2\xB7 doc/schema " IG_BENCH_DOC_MS_STR, .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true);
        }

        for (uint32_t r = 0u; r < MANIFESTO_IGNI_ROW_COUNT; r++) {
            manifesto_build_divider(ctx);
            /* Desktop & tablet (>= MD): sleek 3-column single row */
            ROW(.align_y = IG_CENTER, .gap = rem(0.85f), .pad = pad_xy_rem(0.95f, 0.65f), .w = pct(100.0f), .show_from_bp = IG_FROM_BP(IG_BP_MD)) {
                BOX(
                    .w = rem(9.6f), .no_shrink = true
                ) {
                    TEXT(k_rows[r].cmd,
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true
                    );
                }
                COL(.w = grow(1.0f)) {
                    TEXT(k_rows[r].desc,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true
                    );
                }
                BOX(
                    .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .min_w = rem(4.8f), .pad = pad_xy_rem(0.50f, 0.16f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f
                ) {
                    TEXT(k_rows[r].timing,
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true
                    );
                }
            }
            /* Compact & mobile (<= SM): 2-line stacked row, live on font zoom & resize */
            COL(.gap = rem(0.28f), .pad = pad_xy_rem(0.85f, 0.65f), .w = pct(100.0f), .show_until_bp = IG_UNTIL_BP(IG_BP_SM)) {
                ROW( .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                      .gap = rem(0.45f), .wrap = true, .w = pct(100.0f) ) {
                    TEXT(k_rows[r].cmd,
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .selectable = true
                    );
                    BOX(
                        .pad = pad_xy_rem(0.45f, 0.14f), .no_shrink = true,
                        .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f
                    ) {
                        TEXT(k_rows[r].timing,
                            .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true
                        );
                    }
                }
                TEXT(k_rows[r].desc,
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .wrap = true, .selectable = true
                );
            }
        }
    }
    }
}

/* ── Breakout Visual (Ch 07): Shipping in current release vs. Next in v0.4.0+ Strip (56rem) ── */
static SITE_NOINLINE void manifesto_build_status_strip(ig_ctx_t *ctx, ig_bp_t bp) {
    VIEW(ctx) {
    const char *const *k_shipped = SC_GET_ARR(man_shipped);
    const char *const *k_next    = SC_GET_ARR(man_next);

    GRID(
        .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
        .gap  = rem(0.75f)
    ) {
        /* Left card: Shipping in current release */
        BOX(
            .dir = IG_DIR_ROW, .pad = pad_xy_rem(1.00f, 0.90f),
                        .gap = rem(0.75f), .w = pct(100.0f), .align_y = IG_STRETCH,
            .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f
        ) {
            BOX(
                .w = px(3.0f), .no_shrink = true,
                .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f
            ) {}
            COL(.gap = rem(0.50f), .w = grow(1.0f)) {
                TEXT("Shipping in " IGNI_VERSION_TAG,
                    .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                );
                for (int si = 0; si < 5; si++) {
                    ROW(.gap = rem(0.45f), .align_y = IG_START, .w = pct(100.0f)) {
                        ICON(IG_ICON_CHECK,
                            .size_rem = 0.82f, .fg_tok = IG_TOK_SUCCESS_FG
                        );
                        COL(.w = grow(1.0f)) {
                            TEXT(k_shipped[si],
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .wrap = true, .selectable = true
                            );
                        }
                    }
                }
            }
        }

        /* Right card: Next release status */
        BOX(
            .dir = IG_DIR_COL, .pad = pad_xy_rem(1.00f, 0.90f),
                        .gap = rem(0.50f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f
        ) {
            TEXT("Next in v0.6.0+",
                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
            );
            for (int ni = 0; ni < 4; ni++) {
                ROW(.gap = rem(0.45f), .align_y = IG_START, .w = pct(100.0f)) {
                    ICON(IG_ICON_ARROW_RIGHT,
                        .size_rem = 0.82f, .fg_tok = IG_TOK_FG_TERTIARY
                    );
                    COL(.w = grow(1.0f)) {
                        TEXT(k_next[ni],
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .wrap = true, .selectable = true
                        );
                    }
                }
            }
        }
    }
    }
}

/* ── Compact Responsive 2-Column Sources Cited Grid (56rem, collapses to 1-col on narrow mobile) ── */
static SITE_NOINLINE void manifesto_build_sources_grid(ig_ctx_t *ctx, site_app_t *app,
                                         manifesto_cite_rt_t *cite_rt, ig_bp_t bp) {
    VIEW(ctx) {
    COL(.gap = rem(0.85f), .w = pct(100.0f)) {
        COL(.gap = rem(0.30f), .w = pct(100.0f)) {
            TEXT("REFERENCES \xC2\xB7 CITATIONS",
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
            );
            ig_node_t pa_h = TEXT("Sources Cited in This Essay",
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
            );
            ig_a11y_set_role(ctx, pa_h, IG_A11Y_ROLE_HEADING);
            ig_a11y_set_heading_level(ctx, pa_h, 2u);
        }

        manifesto_src_ud_t *src_uds = (manifesto_src_ud_t *)ig_scope_calloc(
            ctx, MANIFESTO_REF_COUNT, sizeof(manifesto_src_ud_t));

        GRID(
            .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(22rem, 1fr))",
            .gap  = rem(0.65f)
        ) {
            for (uint32_t r = 0u; r < MANIFESTO_REF_COUNT; r++) {
                manifesto_src_ud_t *su = src_uds ? &src_uds[r] : NULL;
                if (su) {
                    su->app   = app;
                    su->label = k_manifesto_refs[r].title;
                    su->url   = k_manifesto_refs[r].url;
                }
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(0.40f),
                                .pad = pad_xy_rem(0.85f, 0.72f), .w = pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f
                ) {
                    if (cite_rt) cite_rt->ref_cards[r] = ig_builder_parent(ctx);

                    ROW( .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                          .gap = rem(0.40f), .wrap = true, .w = pct(100.0f) ) {
                        BOX(
                            .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .pad = pad_xy_rem(0.44f, 0.14f), .no_shrink = true,
                            .bg_tok = IG_TOK_SURFACE_TINTED,
                                        .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.75f
                        ) {
                            if (cite_rt) cite_rt->ref_badges[r] = ig_builder_parent(ctx);
                            ig_node_t bt = TEXT(k_manifesto_refs[r].sym,
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true
                            );
                            if (cite_rt) cite_rt->ref_badge_txts[r] = bt;
                            {
                                ig_text_span_t bsp;
                                memset(&bsp, 0, sizeof(bsp));
                                bsp.start  = 0u;
                                bsp.len    = (uint32_t)strlen(k_manifesto_refs[r].sym);
                                bsp.fg_tok = IG_TOK_ACCENT_FG;
                                bsp.bold   = true;
                                ig_node_set_text_spans(ctx, bt, &bsp, 1u);
                            }
                        }
                        ROW(.gap = rem(0.30f), .align_y = IG_CENTER, .wrap = true) {
                            char open_a11y[128];
                            char copy_a11y[128];
                            snprintf(open_a11y, sizeof(open_a11y), "Open %s", k_manifesto_refs[r].title);
                            snprintf(copy_a11y, sizeof(copy_a11y), "Copy URL for %s", k_manifesto_refs[r].title);
                            ig_node_t obtn = BUTTON(
                                .label      = "Open",
                                .a11y_label = open_a11y,
                                .href       = k_manifesto_refs[r].url,
                                .icon       = IG_ICON_ARROW_RIGHT,
                                .variant    = IG_BTN_TINTED,
                                .on_click   = manifesto_on_open_source,
                                .ud         = su
                            );
                            if (cite_rt) cite_rt->ref_open_btns[r] = obtn;
                            ICON_BUTTON(
                                .icon       = IG_ICON_COPY,
                                .a11y_label = copy_a11y,
                                .tooltip    = "Copy URL",
                                .variant    = IG_BTN_GHOST,
                                .on_click   = manifesto_on_copy_source,
                                .ud         = su
                            );
                        }
                    }

                    TEXT(k_manifesto_refs[r].title,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                        .wrap = true, .selectable = true
                    );
                    TEXT(k_manifesto_refs[r].note,
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                        .wrap = true, .selectable = true
                    );
                }
            }
        }

        if (cite_rt) {
            ig_effect_create(ctx, manifesto_cite_sync, cite_rt);
        }
    }
    }
}

static void manifesto_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->manifesto_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);
    app->man_pipe_mode       = ig_sig_i32(ctx, 0);
    app->man_audit_runs      = ig_sig_i32(ctx, 0);
    app->man_audit_nodes     = ig_sig_str(ctx, "--");
    app->man_audit_overflows = ig_sig_str(ctx, "--");
    app->man_audit_text_ov   = ig_sig_str(ctx, "--");
    app->man_audit_overlaps  = ig_sig_str(ctx, "--");
    app->man_audit_contrast  = ig_sig_str(ctx, "--");
    app->man_audit_targets   = ig_sig_str(ctx, "--");
    app->man_audit_summary   = ig_sig_str(ctx, "Click Run Live Audit to inspect every node on this page.");
    app->man_audit_json      = ig_sig_str(ctx, "{\"status\":\"ready\",\"hint\":\"Click Run Live Audit above\"}");
    ig_scope_pop(ctx);
    app->manifesto_inited = true;
}

static SITE_NOINLINE void manifesto_mount_hero_and_ch1(ig_ctx_t *ctx, site_app_t *app, manifesto_cite_rt_t *cite_rt) {
    VIEW(ctx) {
    /* ── HERO & STONEBREAK LABS PULL-QUOTE (44rem editorial track) ── */
    BOX(
        .dir = IG_DIR_COL, .gap = rem(0.95f),
                    .w = pct(100.0f), .max_w = rem(44.0f)
    ) {
        TEXT("MANIFESTO \xC2\xB7 STONEBREAK LABS", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
        ig_node_t title = TEXT("Why We Built a UI Framework in Plain C11", .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
        ig_a11y_set_role(ctx, title, IG_A11Y_ROLE_HEADING);
        ig_a11y_set_heading_level(ctx, title, 1u);

        (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[0]);

        /* Crisp Pull-Quote Callout with 3px left accent stripe */
        BOX(
            .dir = IG_DIR_ROW, .w = pct(100.0f), .gap = rem(0.95f),
                        .pad = pad_xy_rem(1.05f, 0.95f), .align_y = IG_STRETCH,
            .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f, .backdrop_blur = 20.0f
        ) {
            BOX(
                .w = px(3.0f), .no_shrink = true,
                .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f
            ) {}
            COL(.gap = rem(0.35f), .w = grow(1.0f)) {
                TEXT(SC_GET_ARR(man_prose)[1], .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true);
                TEXT(SC_GET_ARR(man_prose)[2], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
            }
        }
    }

    manifesto_build_divider(ctx);

    /* ── CHAPTER 01: STACK COLLAPSE & WHY NATIVE WINS ── */
    BOX(
        .dir = IG_DIR_COL, .gap = rem(0.75f),
                    .w = pct(100.0f), .max_w = rem(44.0f)
    ) {
        manifesto_build_chapter_head(ctx, app, "stack-collapse",
            "01 \xC2\xB7 STACK COLLAPSE & WHY NATIVE WINS",
            "Native is going to eat the stack again");
        (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[3]);

        /* 4-row evidence card with uniform IG_TOK_ACCENT_FG left bars */
        const char *const *k_sc_titles = SC_GET_ARR(man_sc_titles);
        const char *const *k_sc_bodies = SC_GET_ARR(man_sc_bodies);
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.60f),
                        .pad = pad_xy_rem(0.95f, 0.85f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                        .inner_rim = 0.14f
        ) {
            for (int bi = 0; bi < 4; bi++) {
                ROW(.align_y = IG_STRETCH, .gap = rem(0.65f), .w = pct(100.0f)) {
                    BOX(
                        .w = px(2.0f), .min_h = rem(1.1f), .no_shrink = true,
                        .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f
                    ) {}
                    COL(.gap = rem(0.14f), .w = grow(1.0f)) {
                        TEXT(k_sc_titles[bi],
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                        );
                        (void)manifesto_build_cited_text_ex(ctx, cite_rt, k_sc_bodies[bi],
                                                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                    }
                }
            }
        }

        (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[4]);
    }
    }
}

static SITE_NOINLINE void manifesto_mount_ch2_ch3(ig_ctx_t *ctx, site_app_t *app, manifesto_pipe_rt_t *pipe_rt,
                                    manifesto_cite_rt_t *cite_rt, ig_bp_t bp, bool compact) {
    VIEW(ctx) {
    /* ── CHAPTER 02: REACTIVITY & MEMORY (+ Interactive Pipeline Diagram Breakout) ── */
    COL(.gap = rem(1.25f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.65f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "reactivity-memory",
                "02 \xC2\xB7 REACTIVITY & MEMORY",
                "Fine-grained signals fit flat C memory naturally");
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[5]);
        }

        manifesto_build_pipeline_card(ctx, app, pipe_rt, bp, compact);
    }

    manifesto_build_divider(ctx);

    /* ── CHAPTER 03: C11 VS. RUST & GPUI (+ 2-Col Comparison Breakout) ── */
    COL(.gap = rem(1.15f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.65f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "c11-vs-rust-gpui",
                "03 \xC2\xB7 C11 VS. RUST & GPUI",
                "Why C11 instead of Rust and GPUI?");
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[6]);
        }

        COL(.gap = rem(0.65f), .w = pct(100.0f)) {
            GRID(
                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                .gap  = rem(0.75f)
            ) {
                BOX(
                    .dir = IG_DIR_COL, .pad = pad_xy_rem(1.00f, 0.85f),
                                .gap = rem(0.35f), .w = pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f
                ) {
                    TEXT("Where GPUI leads today",
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                    );
                    TEXT(SC_GET_ARR(man_prose)[7], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
                BOX(
                    .dir = IG_DIR_ROW, .pad = pad_xy_rem(1.00f, 0.85f),
                                .gap = rem(0.75f), .w = pct(100.0f), .align_y = IG_STRETCH,
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f
                ) {
                    BOX(
                        .w = px(3.0f), .no_shrink = true,
                        .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.15f
                    ) {}
                    COL(.gap = rem(0.35f), .w = grow(1.0f)) {
                        TEXT("Why Igni bets on C11",
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                        );
                        TEXT(SC_GET_ARR(man_prose)[8], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                    }
                }
            }
            {
                const site_title_body_t *k_c11_xp = SC_GET_ARR(man_c11_xp);
                GRID(
                    .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                    .gap  = rem(0.75f)
                ) {
                    for (uint32_t xi = 0u; xi < 3u; xi++) {
                        BOX(
                            .dir = IG_DIR_COL, .pad = pad_xy_rem(1.00f, 0.85f),
                                        .gap = rem(0.35f), .w = pct(100.0f),
                            .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                        .inner_rim = 0.14f
                        ) {
                            TEXT(k_c11_xp[xi].title,
                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                            );
                            TEXT(k_c11_xp[xi].body,
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true
                            );
                        }
                    }
                }
            }
            ROW(.align_x = IG_START, .w = pct(100.0f)) {
                BUTTON(
                    .label      = "Inspect full codebase breakdown",
                    .a11y_label = "Inspect full codebase breakdown in Benchmarks",
                    .href       = "#/benchmarks",
                    .icon       = IG_ICON_ARROW_RIGHT,
                    .variant    = IG_BTN_GHOST,
                    .on_click   = manifesto_on_go_bench,
                    .ud         = app
                );
            }
        }
    }
    }
}

static SITE_NOINLINE void manifesto_mount_ch4(ig_ctx_t *ctx, site_app_t *app, manifesto_cite_rt_t *cite_rt, ig_bp_t bp) {
    VIEW(ctx) {
    /* ── CHAPTER 04: PLAIN .C OVER UI LANGUAGES (+ Distinct GPU Math Beat) ── */
    COL(.gap = rem(1.15f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.65f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "plain-c",
                "04 \xC2\xB7 PLAIN .C OVER UI LANGUAGES",
                "Plain .c files beat custom UI languages");
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[9]);
        }

        /* Distinct visual sub-beat: Direct Math over Heavy Rendering Stacks (56rem) */
        COL(.gap = rem(0.75f), .align_x = IG_CENTER, .w = pct(100.0f)) {
            BOX(
                .dir = IG_DIR_COL, .gap = rem(0.25f),
                            .w = pct(100.0f), .max_w = rem(44.0f)
            ) {
                TEXT("DIRECT MATH OVER HEAVY RENDERING STACKS",
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true
                );
                TEXT(SC_GET_ARR(man_prose)[10], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true);
            }

            GRID(
                .cols = (bp <= IG_BP_SM) ? "1fr" : "repeat(auto-fit, minmax(21rem, 1fr))",
                .gap  = rem(0.75f)
            ) {
                BOX(
                    .dir = IG_DIR_ROW, .pad = pad_xy_rem(1.00f, 0.85f),
                                .gap = rem(0.75f), .w = pct(100.0f), .align_y = IG_STRETCH,
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f
                ) {
                    BOX(
                        .w = px(2.0f), .no_shrink = true,
                        .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f
                    ) {}
                    COL(.gap = rem(0.32f), .w = grow(1.0f)) {
                        TEXT("Single-Quad Analytical Shadows",
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                        );
                        (void)manifesto_build_cited_text_ex(ctx, cite_rt, SC_GET_ARR(man_prose)[11],
                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                    }
                }

                BOX(
                    .dir = IG_DIR_ROW, .pad = pad_xy_rem(1.00f, 0.85f),
                                .gap = rem(0.75f), .w = pct(100.0f), .align_y = IG_STRETCH,
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f
                ) {
                    BOX(
                        .w = px(2.0f), .no_shrink = true,
                        .bg_tok = IG_TOK_ACCENT_FG, .radius_rem = 0.10f
                    ) {}
                    COL(.gap = rem(0.32f), .w = grow(1.0f)) {
                        TEXT("OLED-Safe Grayscale Text",
                            .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true
                        );
                        (void)manifesto_build_cited_text_ex(ctx, cite_rt, SC_GET_ARR(man_prose)[12],
                            IG_TYPE_SMALL, IG_TOK_FG_SECONDARY);
                    }
                }
            }
        }
    }
    }
}

static SITE_NOINLINE void manifesto_mount_ch5_to_footer(ig_ctx_t *ctx, site_app_t *app, manifesto_cite_rt_t *cite_rt,
                                          ig_bp_t bp, bool compact) {
    VIEW(ctx) {
    /* ── CHAPTER 05: BUILT-IN VERIFICATION (+ Live Self-Auditor & verify_window.c) ── */
    COL(.gap = rem(1.25f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.65f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "verification",
                "05 \xC2\xB7 BUILT-IN VERIFICATION",
                "The build should catch visual bugs before users do");
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[13]);
        }

        manifesto_build_audit_section(ctx, app, bp);
    }

    manifesto_build_divider(ctx);

    /* ── CHAPTER 06: AGENT-NATIVE CLI TOOLING (+ 5-Row Monospace igni Strip) ── */
    COL(.gap = rem(1.20f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        ig_router_set_anchor(ctx, ig_builder_parent(ctx), "agent-tooling");
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.65f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "agent-tooling",
                "06 \xC2\xB7 AGENT-NATIVE CLI TOOLING",
                "Built for humans and AI agents from the terminal up");
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[14]);
            (void)manifesto_build_cited_text(ctx, cite_rt, SC_GET_ARR(man_prose)[15]);
        }

        manifesto_build_igni_strip(ctx);
    }

    manifesto_build_divider(ctx);

    /* ── CHAPTER 07: HONEST RELEASE STATUS & CLOSING SIGN-OFF ── */
    COL(.gap = rem(1.15f), .align_x = IG_CENTER, .w = pct(100.0f)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.50f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            manifesto_build_chapter_head(ctx, app, "status",
                "07 \xC2\xB7 WHERE " IGNI_VERSION_TAG " STANDS",
                "Where " IGNI_VERSION_TAG " stands today, and what comes next");
        }

        manifesto_build_status_strip(ctx, bp);

        /* Crisp 2-sentence closing manifesto sign-off (44rem editorial track) */
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.45f),
                        .w = pct(100.0f), .max_w = rem(44.0f)
        ) {
            TEXT(SC_GET_ARR(man_prose)[16], .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true);
            TEXT("Stonebreak Labs \xC2\xB7 Igni " IGNI_VERSION_TAG, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
        }
    }

    manifesto_build_divider(ctx);

    /* ── COMPACT 2-COLUMN SOURCES CITED GRID (56rem) ── */
    manifesto_build_sources_grid(ctx, app, cite_rt, bp);

    /* ── NEXT STEPS FOOTER ── */
    ROW(.gap = rem(0.60f), .wrap = true, .w = pct(100.0f)) {
        BUTTON(
            .label = compact ? "Components" : "Explore Component Wiki",
            .a11y_label = "Explore Component Wiki",
            .href = "#/components",
            .icon = IG_ICON_LAYERS,
            .variant = IG_BTN_SOLID, .on_click = manifesto_on_go_comp, .ud = app
        );
        BUTTON(
            .label = compact ? "Docs Wiki" : "Read Documentation",
            .a11y_label = "Read Documentation Wiki",
            .href = "#/docs",
            .icon = IG_ICON_ARROW_RIGHT,
            .variant = IG_BTN_TINTED, .on_click = manifesto_on_go_docs, .ud = app
        );
        BUTTON(
            .label = compact ? "Benchmarks" : "Measured Benchmarks",
            .a11y_label = "View Verified Benchmarks",
            .href = "#/benchmarks",
            .icon = IG_ICON_ZAP,
            .variant = IG_BTN_SURFACE, .on_click = manifesto_on_go_bench, .ud = app
        );
    }
    }
}

static void manifesto_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    manifesto_ensure_init(ctx, app);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    ig_bp_t bp = ig_breakpoint(ig_ctx_tokens(ctx), win_w);
    bool compact = (bp <= IG_BP_MD);
    ig_len_t ch_gap = (bp <= IG_BP_SM) ? ig_rem(1.05f) : ig_rem(1.35f); /* 2.70rem rhythm across dividers */

    manifesto_pipe_rt_t *pipe_rt = (manifesto_pipe_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_pipe_rt_t));
    if (pipe_rt) {
        pipe_rt->app         = app;
        pipe_rt->pulse_sig   = ig_sig_f32(ctx, -1.0f);
        pipe_rt->pulse_timer = IG_TIMER_NULL;
    }

    manifesto_cite_rt_t *cite_rt = (manifesto_cite_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(manifesto_cite_rt_t));
    if (cite_rt) {
        cite_rt->app        = app;
        cite_rt->active_ref = ig_sig_i32(ctx, -1);
    }

    MOUNT(ctx, parent) {
        SCROLL(
            .scroll_y = true, .fill = true,
            .pad = (bp <= IG_BP_SM) ? pad_trbl_rem(0.95f, 0.95f, 2.00f, 0.45f)
                                     : pad_trbl_rem(2.00f, 1.25f, 3.25f, 1.25f)
        ) {
            COL(.gap = rem(1.5f), .align_x = IG_CENTER, .w = pct(100.0f)) {
                /* 56rem visual breakout stage with centered 44rem editorial prose tracks inside */
                BOX(
                    .dir = IG_DIR_COL, .gap = ch_gap, .align_x = IG_CENTER,
                                .w = pct(100.0f), .max_w = rem(56.0f),
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni Manifesto"
                ) {
                    manifesto_mount_hero_and_ch1(ctx, app, cite_rt);
                    manifesto_build_divider(ctx);
                    manifesto_mount_ch2_ch3(ctx, app, pipe_rt, cite_rt, bp, compact);
                    manifesto_build_divider(ctx);
                    manifesto_mount_ch4(ctx, app, cite_rt, bp);
                    manifesto_build_divider(ctx);
                    manifesto_mount_ch5_to_footer(ctx, app, cite_rt, bp, compact);
                }
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_MANIFESTO_H */
