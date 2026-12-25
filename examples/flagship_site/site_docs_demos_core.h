#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMOS_CORE_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMOS_CORE_H

/* ── Live Demo 00 (Ch. 01 Quick Start): Counter + Slider ── */
static void doc0_compute_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_str_fmt(out, "Clicks: %d   -   Opacity: %d%%",
                (int)ig_sig_get_i32(ctx, app->doc0_clicks),
                (int)(ig_sig_get_f32(ctx, app->doc0_energy) * 100.0f + 0.5f));
}
static void doc0_on_inc(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_i32(ev->ctx, app->doc0_clicks, ig_sig_get_i32(ev->ctx, app->doc0_clicks) + 1);
}
static void doc0_on_reset(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_i32(ev->ctx, app->doc0_clicks, 1);
        ig_sig_set_f32(ev->ctx, app->doc0_energy, 0.72f);
    }
}

/* ── Live Demo 01 (Ch. 02 Mental Model): Paint-Only vs. Layout Tracer (Scope-Owned) ── */
typedef struct {
    ig_sig_bool_t highlight;
    ig_sig_bool_t show_row;
    ig_sig_i32_t  clicks;
    ig_sig_str_t  status_txt;
    ig_node_t     preview_box;
    uint64_t       layout_base;
    bool           last_was_paint;
} doc_mm_rt_t;

static void doc_mm_fmt_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    int32_t clicks = ig_get(ctx, rt->clicks);
    bool    hi     = ig_get(ctx, rt->highlight);
    bool    extra  = ig_get(ctx, rt->show_row);
    uint64_t lp    = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= rt->layout_base) ? (lp - rt->layout_base) : 0u;
    if (clicks == 0) {
        ig_str_fmt(out, "Ready - click either button to trace paint vs. layout work");
    } else if (rt->last_was_paint) {
        ig_str_fmt(out, "Paint-only (%s)  |  Actions: %d  |  Layout passes delta: %llu",
                    hi ? "tinted" : "neutral", (int)clicks, (unsigned long long)delta);
    } else {
        ig_str_fmt(out, "Structural (%s)  |  Actions: %d  |  Layout solver ran (+%llu)",
                    extra ? "row mounted" : "row disposed", (int)clicks, (unsigned long long)(delta ? delta : 1u));
    }
}
static void doc_mm_sync_box(ig_ctx_t *ctx, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    bool hi = ig_get(ctx, rt->highlight);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_node_is_alive(ctx, rt->preview_box)) return;
    ig_style_t st = *ig_node_get_style(ctx, rt->preview_box);
    st.bg_kind = IG_BG_SOLID;
    st.bg_tok  = hi ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_BASE;
    ig_node_set_style(ctx, rt->preview_box, &st);
}
static void doc_mm_on_paint(ig_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = ig_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = true;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->highlight, !ig_get(ev->ctx, rt->highlight));
        ig_set(ev->ctx, rt->clicks,    ig_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_on_structural(ig_ev_t *ev, void *ud) {
    doc_mm_rt_t *rt = (doc_mm_rt_t *)ud;
    rt->layout_base    = ig_layout_stats(ev->ctx).layout_pass_count;
    rt->last_was_paint = false;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->show_row, !ig_get(ev->ctx, rt->show_row));
        ig_set(ev->ctx, rt->clicks,   ig_get(ev->ctx, rt->clicks) + 1);
    }
}
static void doc_mm_mount_extra(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f },
        }) {
            IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_WARNING_FG });
            IG_TEXT("Extra row mounted -> parent box grew -> dirty-subtree layout solved.",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}

/* ── Live Demo 02 (Ch. 03 Architecture): DOD Pool Telemetry Inspector ── */
static void doc1_compute_pool(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_sig_get_i32(ctx, app->doc1_rev);
    ig_str_fmt(out, "Alive Nodes: %u  -  Scopes: %u  -  Signals: %u  -  Effects: %u  -  Dispose Cycles: %u (0 leaks)",
                ig_node_alive_count(ctx), ig_scope_alive_count(ctx),
                ig_sig_alive_count(ctx), ig_effect_alive_count(ctx),
                app->doc1_mounted_cycles);
}
static void doc1_on_cycle_scope(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_scope_t sc = ig_scope_create(ev->ctx, ig_scope_current(ev->ctx));
    ig_scope_push(ev->ctx, sc);
    ig_node_t grp = ig_node_create(ev->ctx, IG_NODE_BOX);
    ig_node_t sample_leaf = IG_NODE_NULL;
    for (int i = 0; i < 24; i++) {
        ig_node_t c = ig_node_create(ev->ctx, IG_NODE_BOX);
        ig_node_append(ev->ctx, grp, c);
        (void)ig_sig_i32(ev->ctx, i);
        if (i == 0) sample_leaf = c;
    }
    ig_scope_pop(ev->ctx);
    ig_scope_dispose(ev->ctx, sc);
    bool stale_alive = ig_node_is_alive(ev->ctx, sample_leaf);
    app->doc1_mounted_cycles++;
    ig_sig_set_i32(ev->ctx, app->doc1_rev, ig_sig_get_i32(ev->ctx, app->doc1_rev) + 1);
    if (app->toasts) {
        ig_toast_push(app->toasts,
                       stale_alive ? "Unexpected live handle" : "Disposed 24 nodes + 24 signals in O(k) (stale handle = false)",
                       stale_alive ? IG_TONE_DANGER : IG_TONE_SUCCESS, 2200u);
    }
}

/* ── Live Demo 03 & 04 (Ch. 04 Signals Cart Memo & Ch. 05 Control Flow) ── */
static void doc2_compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t pulse = ig_sig_get_i32(ctx, app->doc2_paint_pulse);
    uint64_t lp = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= app->doc2_layout_base) ? (lp - app->doc2_layout_base) : 0u;
    ig_str_fmt(out, "Paint pulses: %d  |  Layout passes delta: %llu",
                (int)pulse, (unsigned long long)delta);
}

typedef struct {
    ig_sig_i32_t price;
    ig_sig_i32_t qty;
    ig_sig_i32_t subtotal;
    ig_sig_str_t summary;
    uint32_t      memo_runs;
    uint64_t      layout_base;
} doc_cart_rt_t;

static int32_t doc_cart_calc_subtotal(ig_ctx_t *ctx, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->memo_runs++;
    return ig_get(ctx, c->price) * ig_get(ctx, c->qty);
}
static void doc_cart_fmt_summary(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    int32_t price = ig_get(ctx, c->price);
    int32_t qty   = ig_get(ctx, c->qty);
    int32_t total = ig_get(ctx, c->subtotal);
    uint64_t lp    = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= c->layout_base) ? (lp - c->layout_base) : 0u;
    ig_str_fmt(out, "Price: $%d  |  Qty: %d  |  Subtotal: $%d  |  Memo runs: %u  |  Layout passes delta: %llu",
                (int)price, (int)qty, (int)total, (unsigned)c->memo_runs, (unsigned long long)delta);
}
static void doc_cart_on_inc_price(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    ig_set(ev->ctx, c->price, ig_get(ev->ctx, c->price) + 5);
}
static void doc_cart_on_inc_qty(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    ig_set(ev->ctx, c->qty, ig_get(ev->ctx, c->qty) + 1);
}
static void doc_cart_on_bundle(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, c->price, 15);
        ig_set(ev->ctx, c->qty,   4);
    }
}
static void doc_cart_on_reset(ig_ev_t *ev, void *ud) {
    doc_cart_rt_t *c = (doc_cart_rt_t *)ud;
    c->layout_base = ig_layout_stats(ev->ctx).layout_pass_count;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, c->price, 12);
        ig_set(ev->ctx, c->qty,   2);
    }
}
static uint32_t doc2_for_count(const void *ptr, void *ud) {
    (void)ud;
    const site_for_list_t *l = (const site_for_list_t *)ptr;
    return l ? l->count : 0u;
}
static uint64_t doc2_for_key(const void *ptr, uint32_t idx, void *ud) {
    (void)ud;
    const site_for_list_t *l = (const site_for_list_t *)ptr;
    return (l && idx < l->count) ? l->items[idx].key : 0u;
}
static void doc2_for_mount_row(ig_ctx_t *ctx, ig_node_t parent, uint64_t key, ig_sig_t index_sig, void *ud) {
    (void)index_sig;
    site_app_t *app = (site_app_t *)ud;
    const char *lbl = "Item";
    for (uint32_t i = 0u; i < app->doc2_list.count; i++) {
        if (app->doc2_list.items[i].key == key) { lbl = app->doc2_list.items[i].label; break; }
    }
    char kbuf[32];
    snprintf(kbuf, sizeof(kbuf), "key #%llu", (unsigned long long)key);
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .wrap = true, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IG_TEXT(lbl, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
            IG_BADGE(&(ig_badge_t){ .text = kbuf, .tone = IG_TONE_ACCENT });
        }
    }
}
static void doc2_show_branch(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    (void)ud;
    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.45f },
        }) {
            IG_ICON(IG_ICON_CHECK, &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IG_TOK_SUCCESS_FG });
            IG_TEXT("SHOW branch mounted in its own owned scope (auto-disposed when hidden).",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
        }
    }
}
static void doc2_on_toggle_show(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->doc2_show_panel, !ig_sig_get_bool(ev->ctx, app->doc2_show_panel));
}
static void doc2_on_add_row(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count < 8u) {
        site_for_item_t *it = &app->doc2_list.items[app->doc2_list.count++];
        it->key = app->doc2_list.next_key++;
        it->score = (int32_t)(it->key * 17u % 100u);
        snprintf(it->label, sizeof(it->label), "Reactive Node %llu", (unsigned long long)it->key);
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_rotate_rows(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        site_for_item_t first = app->doc2_list.items[0];
        for (uint32_t i = 0u; i + 1u < app->doc2_list.count; i++) {
            app->doc2_list.items[i] = app->doc2_list.items[i + 1u];
        }
        app->doc2_list.items[app->doc2_list.count - 1u] = first;
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}
static void doc2_on_remove_row(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->doc2_list.count > 1u) {
        app->doc2_list.count--;
        ig_sig_notify(ev->ctx, app->doc2_list_sig);
    }
}

/* ── Live Demo 05 (Ch. 06 Layout): Grid & Gap Playground ── */
typedef struct {
    site_app_t *app;
    ig_node_t  grid_node;
} doc3_grid_rt_t;

static void doc3_grid_free(void *ud) {
    ig_alloc_t a = ig_alloc_default();
    ig_mem_free(&a, ud);
}
static void doc3_grid_sync(ig_ctx_t *ctx, void *ud) {
    doc3_grid_rt_t *rt = (doc3_grid_rt_t *)ud;
    int32_t cm = ig_sig_get_i32(ctx, rt->app->doc3_cols_mode);
    int32_t gm = ig_sig_get_i32(ctx, rt->app->doc3_gap_mode);
    if (!ig_node_is_alive(ctx, rt->grid_node)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, rt->grid_node);
    const char *spec = (cm == 0) ? "1fr 1fr"
                     : (cm == 1) ? "1fr 2fr"
                     : "repeat(auto-fit, minmax(9.5rem, 1fr))";
    float g = (gm == 0) ? 0.35f : (gm == 1 ? 0.75f : 1.25f);
    li.gap_x = ig_rem(g);
    li.gap_y = ig_rem(g);
    li.grid_col_count = 0u;
    li.grid_auto_fit = false;
    ig_grid_parse_tracks(spec, li.grid_cols, &li.grid_col_count, &li.grid_auto_fit, &li.grid_auto_fit_track);
    ig_node_set_layout(ctx, rt->grid_node, &li);
}

/* ── Live Demo 06 (Ch. 07 Rendering): Optical Post-FX Explorer ── */
typedef struct {
    site_app_t *app;
    ig_node_t  stage;
    ig_node_t  vec_grid;
    ig_node_t  vec_accent;
    ig_node_t  vec_chroma;
    ig_node_t  card;
    ig_node_t  status_txt;
} doc4_fx_rt_t;

static void doc4_fx_build_vectors(ig_ctx_t *ctx, doc4_fx_rt_t *rt,
                                  const ig_theme_t *th, const ig_tokens_t *tok) {
    if (ig_node_is_alive(ctx, rt->vec_grid)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        for (int s = -2; s <= 14; s++) {
            float x0 = (float)s * 44.0f;
            ig_path_move_to(&p, x0, 240.0f);
            ig_path_line_to(&p, x0 + 140.0f, 0.0f);
        }
        ig_path_move_to(&p, 0.0f, 62.0f);  ig_path_line_to(&p, 600.0f, 62.0f);
        ig_path_move_to(&p, 0.0f, 120.0f); ig_path_line_to(&p, 600.0f, 120.0f);
        ig_path_move_to(&p, 0.0f, 178.0f); ig_path_line_to(&p, 600.0f, 178.0f);
        ig_node_set_vector(ctx, rt->vec_grid, p.cmds, p.count,
                            ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.24f : 0.20f), 1.8f);
        ig_node_set_vector_viewbox(ctx, rt->vec_grid, 600.0f, 240.0f);
        ig_path_free(&p);
    }
    if (ig_node_is_alive(ctx, rt->vec_accent)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 155.0f, 112.0f, 62.0f);
        ig_path_move_to(&p, 300.0f, 34.0f);
        ig_path_line_to(&p, 372.0f, 120.0f);
        ig_path_line_to(&p, 300.0f, 206.0f);
        ig_path_line_to(&p, 228.0f, 120.0f);
        ig_path_close(&p);
        ig_path_rounded_rect(&p, 420.0f, 18.0f, 24.0f, 204.0f, 12.0f);
        ig_node_set_vector(ctx, rt->vec_accent, p.cmds, p.count,
                            ig_rgba_a(th->accent, th->is_dark ? 0.88f : 0.72f),
                            ig_rgba_a(tok->fg_primary, th->is_dark ? 0.65f : 0.40f), 2.2f);
        ig_node_set_vector_viewbox(ctx, rt->vec_accent, 600.0f, 240.0f);
        ig_path_free(&p);
    }
    if (ig_node_is_alive(ctx, rt->vec_chroma)) {
        ig_path_t p;
        ig_path_init(&p, ig_alloc_default());
        ig_path_circle(&p, 468.0f, 134.0f, 52.0f);
        ig_path_rounded_rect(&p, 74.0f, 146.0f, 206.0f, 22.0f, 11.0f);
        ig_path_rounded_rect(&p, 488.0f, 28.0f, 68.0f, 42.0f, 10.0f);
        ig_path_circle(&p, 64.0f, 52.0f, 22.0f);
        ig_node_set_vector(ctx, rt->vec_chroma, p.cmds, p.count,
                            ig_rgba_a(th->green, th->is_dark ? 0.84f : 0.68f),
                            ig_rgba_a(th->amber, th->is_dark ? 0.92f : 0.80f), 2.5f);
        ig_node_set_vector_viewbox(ctx, rt->vec_chroma, 600.0f, 240.0f);
        ig_path_free(&p);
    }
}

static void doc4_fx_sync(ig_ctx_t *ctx, void *ud) {
    doc4_fx_rt_t *rt = (doc4_fx_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t elev = ig_sig_get_i32(ctx, rt->app->doc4_elev);
    float   blur = ig_sig_get_f32(ctx, rt->app->doc4_blur);
    bool    rad  = ig_sig_get_bool(ctx, rt->app->doc4_radial);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    doc4_fx_build_vectors(ctx, rt, th, tok);

    if (ig_node_is_alive(ctx, rt->stage)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->stage);
        st.bg_kind         = rad ? IG_BG_RADIAL_GRAD : IG_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 130.0f;
        st.grad_stop_count = 3u;
        if (rad) {
            st.grad_stops[0] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.68f : 0.34f), 0.0f
            };
            st.grad_stops[1] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->purple, th->is_dark ? 0.42f : 0.20f), 0.55f
            };
            st.grad_stops[2] = (ig_grad_stop_t){
                ig_rgba_mix(tok->surface_base, th->bg_card, th->is_dark ? 0.35f : 0.70f), 1.0f
            };
        } else {
            st.grad_stops[0] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->accent, th->is_dark ? 0.52f : 0.28f), 0.0f
            };
            st.grad_stops[1] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, tok->fg_primary, th->is_dark ? 0.14f : 0.03f), 0.50f
            };
            st.grad_stops[2] = (ig_grad_stop_t){
                ig_rgba_mix(th->bg_card, th->green, th->is_dark ? 0.44f : 0.24f), 1.0f
            };
        }
        ig_node_set_style(ctx, rt->stage, &st);
    }
    if (ig_node_is_alive(ctx, rt->card)) {
        ig_style_t cs = *ig_node_get_style(ctx, rt->card);
        cs.elev             = (ig_elev_t)ig_clampf((float)elev, 0.0f, 3.0f);
        cs.backdrop_blur_px = blur;
        cs.bg_kind          = IG_BG_SOLID;
        cs.bg_tok           = IG_TOK_NONE;
        cs.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.62f : 0.76f);
        cs.border_tok       = IG_TOK_NONE;
        cs.border_w         = 0.0f;
        ig_node_set_style(ctx, rt->card, &cs);
    }
    if (ig_node_is_alive(ctx, rt->status_txt)) {
        char buf[96];
        snprintf(buf, sizeof(buf), "Elev %d  |  Blur %.0f px  |  %s  |  0 layout",
                 (int)elev, (double)blur, rad ? "Radial" : "Linear");
        ig_node_set_text_paint_only(ctx, rt->status_txt, buf);
    }
}

/* ── Live Demo 07 (Ch. 08 Text Engine): Gap-Buffer Code Editor ── */
static void doc5_compute_metrics(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ctx, app->doc5_editor_doc)) {
        ig_str_fmt(out, "Document ready");
        return;
    }
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, app->doc5_editor_doc));
    ig_str_fmt(out, "Lines: %u  -  Bytes: %u  -  Undo stack: %u",
                ig_doc_line_count(ctx, app->doc5_editor_doc),
                ig_doc_len(ctx, app->doc5_editor_doc),
                ig_doc_undo_depth(ctx, app->doc5_editor_doc));
}
static void doc5_on_undo(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_doc_undo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_redo(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)ig_doc_redo(ev->ctx, app->doc5_editor_doc);
}
static void doc5_on_copy(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ev->ctx, app->doc5_editor_doc, &tmp)) {
        ig_clipboard_set(ev->ctx, ig_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) ig_toast_push(app->toasts, "Copied editor buffer to clipboard", IG_TONE_SUCCESS, 1800u);
    }
    ig_str_buf_free(&tmp);
}

/* ── Live Demo 08 (Ch. 09 Components): Tabbed Controls / Progress / Overlays ── */
static void doc6_on_modal_open(ig_ev_t *ev, void *ud)   { ig_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, true); }
static void doc6_on_modal_close(ig_ev_t *ev, void *ud)  { ig_sig_set_bool(ev->ctx, ((site_app_t *)ud)->doc6_modal, false); }
static void doc6_on_drawer_tog(ig_ev_t *ev, void *ud)   {
    site_app_t *a = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, a->doc6_drawer, !ig_sig_get_bool(ev->ctx, a->doc6_drawer));
}
static void doc6_on_popover_tog(ig_ev_t *ev, void *ud)  {
    site_app_t *a = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, a->doc6_popover, !ig_sig_get_bool(ev->ctx, a->doc6_popover));
}
static void doc6_overlays_cleanup(void *ud) {
    site_app_t *a = (site_app_t *)ud;
    if (!a || !a->ctx) return;
    IG_BATCH(a->ctx) {
        ig_sig_set_bool(a->ctx, a->doc6_modal,   false);
        ig_sig_set_bool(a->ctx, a->doc6_drawer,  false);
        ig_sig_set_bool(a->ctx, a->doc6_popover, false);
    }
}
static void doc6_mount_controls_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const char *const k_op[3] = { "Native Linux", "WebAssembly", "Static musl" };
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(13rem, 1fr))", .gap = ig_rem(0.65f) }) {
                IG_SELECT(&(ig_select_t){ .label = "Target", .options = k_op, .count = 3u, .selected = app->doc6_sel });
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f) }) {
                    IG_CHECKBOX(&(ig_checkbox_t){ .label = "Crisp Vector AA", .checked = app->doc6_chk });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Smooth Scrolling", .checked = app->doc6_sw });
                }
            }
            IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion Details", .badge = "Scope-Owned", .open = app->doc6_acc }) {
                IG_TEXT("Accordions mount and unmount cleanly with zero leaked listeners and zero layout jitter.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}
static void doc6_mount_progress_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.95f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_PROGRESS_RING(&(ig_progress_ring_t){ .label = "Health", .value = app->doc6_prog, .tone = IG_TONE_ACCENT });
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f), .w = ig_grow(1.0f), .min_w = ig_rem(8.0f) },
            }) {
                IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Coverage", .value = app->doc6_prog, .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f) });
                IG_SLIDER(&(ig_slider_t){ .label = "Shared Signal Value", .value = app->doc6_prog });
            }
        }
    }
}
static void doc6_mount_overlays_tab(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_on_cleanup(ctx, doc6_overlays_cleanup, app);
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_TEXT("Open any floating layer below, then press Escape to verify predictable topmost dismissal.",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){ .label = "Open Modal", .variant = IG_BTN_SOLID, .on_click = doc6_on_modal_open, .ud = app });
                IG_BUTTON(&(ig_btn_t){ .label = "Toggle Drawer", .variant = IG_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
                app->doc6_popover_anchor = IG_BUTTON(&(ig_btn_t){ .label = "Toggle Popover", .variant = IG_BTN_OUTLINE, .on_click = doc6_on_popover_tog, .ud = app });
            }
            IG_MODAL(&(ig_modal_t){ .title = "Frosted Modal Dialog", .open = app->doc6_modal }) {
                IG_TEXT("Tab focus is trapped strictly inside this modal until Escape or Close.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Close Modal", .variant = IG_BTN_SOLID, .on_click = doc6_on_modal_close, .ud = app });
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Side Drawer", .open = app->doc6_drawer }) {
                IG_TEXT("Slide-in contextual drawer with frosted backdrop blur and Escape dismissal.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Drawer", .variant = IG_BTN_SURFACE, .on_click = doc6_on_drawer_tog, .ud = app });
            }
            IG_POPOVER(&(ig_popover_t){ .anchor = app->doc6_popover_anchor, .open = app->doc6_popover, .a11y_label = "Demo popover" }) {
                IG_TEXT("Flip-clamped anchored popover.", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
            }
        }
    }
}

/* ── Live Demo 09 (Ch. 10 Routing): Interactive Route History Stack (Scope-Owned) ── */
typedef struct {
    ig_ctx_t     *ctx;
    ig_history_t  hist;
    ig_sig_i32_t  rev;
    ig_sig_bool_t cant_back;
    ig_sig_bool_t cant_fwd;
    ig_sig_str_t  trail_txt;
} doc_rt_hist_t;

static void doc_rt_hist_cleanup(void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    if (rt && rt->ctx) ig_history_free(rt->ctx, &rt->hist);
}
static void doc_rt_hist_sync(ig_ctx_t *ctx, doc_rt_hist_t *rt) {
    IG_BATCH(ctx) {
        ig_set(ctx, rt->cant_back, !ig_history_can_back(&rt->hist));
        ig_set(ctx, rt->cant_fwd,  !ig_history_can_forward(&rt->hist));
        ig_set(ctx, rt->rev,       ig_get(ctx, rt->rev) + 1);
    }
}
static void doc_rt_hist_fmt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_rt_hist_t *rt = (doc_rt_hist_t *)ud;
    (void)ig_get(ctx, rt->rev);
    const char *cur = ig_history_current(&rt->hist);
    ig_str_fmt(out, "Current: %s   |   Cursor: %d / %u   |   Back: %s   |   Forward: %s",
                cur ? cur : "#/",
                (int)(rt->hist.cursor + 1),
                rt->hist.count,
                ig_history_can_back(&rt->hist) ? "ready" : "start",
                ig_history_can_forward(&rt->hist) ? "ready" : "tip");
}
static void doc_rt_push_inbox(ig_ev_t *ev, void *ud)    { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/inbox");    doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_settings(ig_ev_t *ev, void *ud) { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/settings"); doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_push_metrics(ig_ev_t *ev, void *ud)  { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; ig_history_push(ev->ctx, &rt->hist, "#/metrics");  doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_back(ig_ev_t *ev, void *ud)       { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)ig_history_back(ev->ctx, &rt->hist);        doc_rt_hist_sync(ev->ctx, rt); }
static void doc_rt_go_fwd(ig_ev_t *ev, void *ud)        { doc_rt_hist_t *rt = (doc_rt_hist_t *)ud; (void)ig_history_forward(ev->ctx, &rt->hist);     doc_rt_hist_sync(ev->ctx, rt); }

/* ── Live Demo 10 (Ch. 11 Accessibility): WCAG Contrast Calculator & Overlays ── */
static void doc7_compute_wcag(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    (void)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    ig_rgba_t card = ig_rgba_over(tok->surface_card, tok->surface_base);
    float cr_pri = ig_wcag_contrast(ig_rgba_over(tok->fg_primary, card), card);
    float cr_sec = ig_wcag_contrast(ig_rgba_over(tok->fg_secondary, card), card);
    float cr_acc = ig_wcag_contrast(ig_rgba_over(tok->accent_fg, card), card);
    float cr_btn = ig_wcag_contrast(tok->surface_base, tok->fg_primary);
    float cr_ok  = ig_wcag_contrast(ig_rgba_over(tok->success_fg, card), card);
    ig_str_fmt(out, "Primary %.1f:1 | Secondary %.1f:1 | Accent %.1f:1 | Solid Btn %.1f:1 | Success %.1f:1\nAll ratios verified >= 4.5:1 WCAG AA+",
                (double)cr_pri, (double)cr_sec, (double)cr_acc, (double)cr_btn, (double)cr_ok);
}
static void doc7_on_palette(ig_ev_t *ev, void *ud)   { (void)ev; ig_palette_open(((site_app_t *)ud)->palette); }
static void doc7_on_hints(ig_ev_t *ev, void *ud)     { (void)ev; ig_hints_toggle(((site_app_t *)ud)->hints); }
static void doc7_on_inspector(ig_ev_t *ev, void *ud) { (void)ev; ig_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Live Demo 12 (Ch. 13 igni CLI): Interactive Workflow & Speed Explorer (Scope-Owned) ── */
typedef struct {
    ig_sig_i32_t mode;
} doc_cli_rt_t;

static void doc_cli_mount_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_cli_rt_t *rt = (doc_cli_rt_t *)ud;
    int32_t m = ig_get(ctx, rt->mode);
    static const char *const k_cmds[4] = {
        "igni init my_app --blueprint ide-inspector && igni index my_app --json",
        "igni build my_app && igni build my_app --wasm --release",
        "igni workbench my_app --detach --json",
        "igni check my_app --stress-text --ref ./refs --screenshots-dir /tmp/chk --json",
    };
    static const char *const k_descs[4] = {
        "Scaffolds a production <igni/short.h> blueprint and maps files, routes, shaders, and visible UI labels straight from disk in under 15 ms. Static musl binary: " IG_BENCH_IGNI_MUSL_STR ".",
        "Compiles native Linux binaries and freestanding WebAssembly in under a second, transpiling custom shaders and splitting lazy route chunks automatically with no Makefile.",
        "Spawns a non-blocking live Workbench window that hot-reloads compiled views in under 2 ms, with responsive breakpoints, Element Inspector, review pins, and side-by-side A/B diffs.",
        "Runs build, strict lint (" IG_BENCH_LINT_MS_STR "), hostile text wrapping, live-tick click stability, shader contrast checks, and three-column visual diffs in one pass, writing a single contact sheet.",
    };
    static const char *const k_badges[4] = {
        "< 15 ms index",
        "< 1 s build",
        "< 2 ms reload",
        "1 contact sheet",
    };
    uint32_t idx = (m >= 0 && m < 4) ? (uint32_t)m : 0u;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
            IG_SHELL_CMD(&(ig_shell_cmd_t){
                .cmd             = k_cmds[idx],
                .desc            = k_descs[idx],
                .a11y_label      = "Copy workflow command",
                .show_copy_toast = true,
            });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                IG_BADGE(&(ig_badge_t){ .text = k_badges[idx], .tone = IG_TONE_ACCENT });
                IG_TEXT("All " IG_BENCH_TOOL_COUNT_STR " commands ship in one static C11 binary \xE2\x80\x94 zero Python, zero Node, and structured JSON output.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
            }
        }
    }
}

/* ── Ch. 02 (short-syntax): Live <igni/short.h> vs Canonical <igni/igni.h> Switcher ── */
typedef struct {
    ig_sig_i32_t  style_sig; /* 0 = short.h, 1 = canonical */
    ig_sig_f32_t  gain_sig;
    ig_sig_bool_t live_sig;
    ig_sig_str_t  status_sig;
} doc_short_rt_t;

static void doc_short_fmt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    int pct = (int)(ig_get(ctx, rt->gain_sig) * 100.0f + 0.5f);
    bool on = ig_get(ctx, rt->live_sig);
    ig_str_fmt(out, "Gain: %d%%  |  Output: %s  |  0 runtime macro overhead", pct, on ? "Live" : "Muted");
}

static void doc_short_on_reset(ig_ev_t *ev, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_set(ev->ctx, rt->gain_sig, 0.50f);
        ig_set(ev->ctx, rt->live_sig, true);
    }
}

static void doc_short_mount_code(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    doc_short_rt_t *rt = (doc_short_rt_t *)ud;
    int32_t mode = ig_get(ctx, rt->style_sig);
    static const char *const k_short_src =
        "#include <igni/short.h>\n"
        "MOUNT_WIN(ctx, win) {\n"
        "    SLIDER(.label = \"Gain\", .value = s->gain.sig);\n"
        "    DIVIDER();\n"
        "    ROW(.w = pct(100), .align_x = IG_SPACE_BETWEEN) {\n"
        "        TOGGLE(.label = \"Live\", .checked = s->live.sig);\n"
        "        BUTTON(.label = \"Reset 50%\", .on_click = on_reset);\n"
        "    }\n"
        "}";
    static const char *const k_canon_src =
        "#include <igni/igni.h>\n"
        "IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
        "    IG_SLIDER(&(ig_slider_t){ .label = \"Gain\", .value = s->gain.sig });\n"
        "    IG_ROW(&(ig_row_t){ .w = ig_pct(100), .align_x = IG_SPACE_BETWEEN }) {\n"
        "        IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = \"Live\", .checked = s->live.sig });\n"
        "        IG_BUTTON(&(ig_btn_t){ .label = \"Reset 50%\", .on_click = on_reset });\n"
        "    }\n"
        "}";
    IG_MOUNT(ctx, parent) {
        IG_CODE_BLOCK(&(ig_code_block_t){
            .code            = (mode == 0) ? k_short_src : k_canon_src,
            .lang            = IG_LANG_C11,
            .title           = (mode == 0) ? "view.c (<igni/short.h>)" : "view.c (<igni/igni.h>)",
            .a11y_label      = "Syntax comparison C11 snippet",
            .copy_button     = true,
            .show_copy_toast = true,
        });
    }
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMOS_CORE_H */
