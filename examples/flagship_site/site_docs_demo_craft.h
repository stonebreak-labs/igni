#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMO_CRAFT_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMO_CRAFT_H

/* Interactive sandbox for Ch. 18: Crafting Tactile Native Interfaces (#/docs/native-ux-craft) */

typedef struct doc_craft_rt_ doc_craft_rt_t;
typedef struct { doc_craft_rt_t *rt; uint8_t idx; } doc_craft_tog_t;
typedef struct { doc_craft_rt_t *rt; ig_res_req_t req; int32_t tab; } doc_craft_fetch_t;

struct doc_craft_rt_ {
    site_app_t       *app;
    ig_sig_i32_t      tab_sig;
    ig_sig_bool_t     toggles[3]; /* 0=shuffle, 1=pinned, 2=liked */
    ig_sig_str_t      perf_str;
    ig_sig_str_t      row_str;
    ig_resource_t    *res;
    uint32_t          fetch_count;
    uint32_t          base_layout;
    doc_craft_fetch_t jobs[4];
    uint32_t          job_seq;
};

static void doc_craft_free_val(void *data, void *ud) {
    (void)ud;
    free(data);
}

static void doc_craft_sync_perf(ig_ctx_t *ctx, doc_craft_rt_t *rt, const char *note) {
    if (!ctx || !rt) return;
    ig_perf_stats_t ps = ig_ctx_perf_stats(ctx);
    uint64_t ldelta = ps.layout_passes >= rt->base_layout ? (ps.layout_passes - rt->base_layout) : 0u;
    char buf[144];
    snprintf(buf, sizeof(buf), "%s  |  layout +%llu  |  cycles %u  |  SWR fetches %u",
             note ? note : "Ready", (unsigned long long)ldelta,
             (unsigned)ps.effect_cycle_trips, (unsigned)rt->fetch_count);
    ig_set(ctx, rt->perf_str, buf);
}

static void doc_craft_fetch_done(ig_ctx_t *ctx, void *ud) {
    doc_craft_fetch_t *f = (doc_craft_fetch_t *)ud;
    if (!f) return;
    int32_t *val = (int32_t *)malloc(sizeof(int32_t));
    if (val) *val = f->tab;
    ig_resource_resolve(f->req, val, doc_craft_free_val, NULL);
    doc_craft_sync_perf(ctx, f->rt, "Loaded (cached in SWR)");
}

static void doc_craft_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {
    doc_craft_rt_t *rt = (doc_craft_rt_t *)ud;
    if (!rt) return;
    rt->fetch_count++;
    doc_craft_fetch_t *f = &rt->jobs[rt->job_seq++ & 3u];
    f->rt = rt; f->req = req; f->tab = ig_get(ctx, rt->tab_sig);
    doc_craft_sync_perf(ctx, rt, "Cache miss -> GPU shimmer");
    (void)ig_timer_after(ctx, 260u, doc_craft_fetch_done, f);
}

static void doc_craft_mount_loading(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    VIEW(ctx) {
        GRID(.cols = "repeat(auto-fit, minmax(10.5rem, 1fr))", .gap = rem(0.55f)) {
            for (int i = 0; i < 3; i++) {
                BOX(.dir = IG_DIR_COL, .gap = rem(0.35f), .pad = pad_rem(0.65f),
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_w = 1.0f,
                    .border_tok = IG_TOK_BORDER_SUBTLE, .radius_rem = 0.55f) {
                    SKELETON(.kind = IG_SKELETON_RECT, .w = pct(100.0f), .h = rem(2.6f), .radius_rem = 0.40f);
                    SKELETON(.kind = IG_SKELETON_TEXT, .lines = 2u);
                }
            }
        }
    }
}

static void doc_craft_on_card(ig_ev_t *ev, void *ud) {
    doc_craft_sync_perf(ev->ctx, (doc_craft_rt_t *)ud, "Card activated (0 layout)");
}

static void doc_craft_mount_ready(ig_ctx_t *ctx, void *data, void *ud) {
    doc_craft_rt_t *rt = (doc_craft_rt_t *)ud;
    int32_t tab = data ? *(const int32_t *)data : 0;
    static const char k_titles[3][3][14] = {
        { "Night Drive",   "Ambient Tape",  "Studio Mix" },
        { "Signal Graph",  "Vulkan Pass",   "Linear Light" },
        { "Nocturne EP",   "Glass Physics", "Zero Diff" },
    };
    static const char k_subs[3][38] = {
        "Opaque hover step + 2px GPU lift",
        "Instant 0 ms revisit from SWR cache",
        "Press scale 0.985 + 0 layout passes",
    };
    int t = (tab >= 0 && tab < 3) ? tab : 0;
    VIEW(ctx) {
        GRID(.cols = "repeat(auto-fit, minmax(10.5rem, 1fr))", .gap = rem(0.55f)) {
            for (int i = 0; i < 3; i++) {
                BOX(.dir = IG_DIR_COL, .gap = rem(0.24f), .pad = pad_rem(0.68f),
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .hover_bg_tok = IG_TOK_SURFACE_HIGHEST,
                    .hover_lift_px = 2.0f, .press_scale = 0.985f,
                    .radius_rem = 0.55f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
                    .interactive = true, .role = IG_A11Y_ROLE_BUTTON,
                    .a11y_label = k_titles[t][i], .cursor = IG_CURSOR_POINTER,
                    .on_click = doc_craft_on_card, .ud = rt) {
                    TEXT(k_titles[t][i], .role = IG_TYPE_SMALL, .weight = IG_WEIGHT_SEMIBOLD,
                         .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS);
                    TEXT(k_subs[i], .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
            }
        }
    }
}

static void doc_craft_on_tab(ig_ctx_t *ctx, int32_t idx, void *ud) {
    doc_craft_rt_t *rt = (doc_craft_rt_t *)ud;
    if (!rt) return;
    ig_set(ctx, rt->tab_sig, idx);
    doc_craft_sync_perf(ctx, rt, "Tab switched");
}

static void doc_craft_on_toggle(ig_ev_t *ev, void *ud) {
    doc_craft_tog_t *tg = (doc_craft_tog_t *)ud;
    if (!tg || !tg->rt || tg->idx >= 3u) return;
    ig_set(ev->ctx, tg->rt->toggles[tg->idx], !ig_get(ev->ctx, tg->rt->toggles[tg->idx]));
    static const char k_notes[3][28] = {
        "Flat ghost Shuffle toggled", "Flat ghost Pin toggled", "Flat ghost Like toggled"
    };
    doc_craft_sync_perf(ev->ctx, tg->rt, k_notes[tg->idx]);
}

static void doc_craft_on_row(ig_ev_t *ev, void *ud) {
    ig_set(ev->ctx, ((doc_craft_rt_t *)ud)->row_str, "Row clicked -> plays track");
}

static void doc_craft_on_inline_q(ig_ev_t *ev, void *ud) {
    ig_set(ev->ctx, ((doc_craft_rt_t *)ud)->row_str,
           "Inline Queue clicked (stop_click_propagation = true: row did NOT fire!)");
}

static SITE_NOINLINE void doc_mount_demo_native_craft(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    doc_craft_rt_t *rt = STATE(ctx, doc_craft_rt_t);
    if (!rt) return;
    rt->app         = app;
    rt->tab_sig     = ig_tsig_i32(ctx, 0);
    rt->toggles[0]  = ig_tsig_bool(ctx, true);
    rt->toggles[1]  = ig_tsig_bool(ctx, false);
    rt->toggles[2]  = ig_tsig_bool(ctx, true);
    rt->perf_str    = ig_tsig_str(ctx, "Hover cards, flip tabs twice for 0 ms SWR hits, or toggle flat icons.");
    rt->row_str     = ig_tsig_str(ctx, "Hover row to reveal inline Queue button; click it vs clicking the row.");
    rt->base_layout = (uint32_t)ig_ctx_perf_stats(ctx).layout_passes;
    rt->res         = ig_resource_create(ctx, &(const ig_resource_desc_t){
        .source_sig = rt->tab_sig.sig, .fetch = doc_craft_fetch, .cache_cap = 3u, .ud = rt,
    });

    static const char *const k_tabs[3] = { "Playlists", "Songs", "Albums" };
    static const struct { uint8_t icon, tone; char a11y[16]; } k_togs[3] = {
        { IG_ICON_SHUFFLE, IG_TONE_ACCENT,  "Toggle shuffle" },
        { IG_ICON_STAR,    IG_TONE_SUCCESS, "Pin offline" },
        { IG_ICON_CHECK,   IG_TONE_ACCENT,  "Like track" },
    };
    doc_craft_tog_t *tuds = (doc_craft_tog_t *)ig_scope_calloc(ctx, 3u, sizeof(*tuds));

    VIEW(ctx) {
        COL(.gap = rem(0.85f), .w = pct(100.0f)) {
            ROW(.gap = rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                SEGMENTED(.labels = k_tabs, .count = 3u, .active = rt->tab_sig.sig,
                          .on_change = doc_craft_on_tab, .ud = rt);
                BADGE(.text = "cache_cap = 3", .tone = IG_TONE_ACCENT, .flat = true);
            }
            RESOURCE_VIEW(.resource = rt->res, .mount_loading = doc_craft_mount_loading,
                          .mount_ready = doc_craft_mount_ready, .transition = IG_TRANS_FADE_UP, .ud = rt);

            BOX(.dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                .gap = rem(0.65f), .pad = pad_xy_rem(0.75f, 0.55f), .w = pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_ELEVATED, .hover_bg_tok = IG_TOK_SURFACE_HIGHEST,
                .elev = IG_ELEV_1, .inner_rim = 0.14f,
                .radius_rem = 0.55f, .interactive = true, .role = IG_A11Y_ROLE_BUTTON,
                .a11y_label = "Sample track row", .cursor = IG_CURSOR_POINTER,
                .on_click = doc_craft_on_row, .ud = rt) {
                BOX(.dir = IG_DIR_ROW, .gap = rem(0.55f), .align_y = IG_CENTER, .w = grow(1.0f), .min_w = px(0.0f)) {
                    ICON_BUTTON(.icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT,
                                .shape = IG_BTN_CIRCLE, .size_rem = 2.0f, .icon_rem = 0.95f,
                                .a11y_label = "Primary play button", .stop_click_propagation = true,
                                .on_click = doc_craft_on_row, .ud = rt);
                    BOX(.dir = IG_DIR_COL, .gap = rem(0.06f), .w = grow(1.0f), .min_w = px(0.0f)) {
                        TEXT("Solid Primary CTA + Flat Ghost Toggles", .role = IG_TYPE_SMALL,
                             .weight = IG_WEIGHT_SEMIBOLD, .overflow = IG_TEXT_ELLIPSIS);
                        TEXT_BIND(rt->row_str.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                  .overflow = IG_TEXT_ELLIPSIS);
                    }
                }
                BOX(.dir = IG_DIR_ROW, .gap = rem(0.20f), .align_y = IG_CENTER, .no_shrink = true) {
                    BOX(.dir = IG_DIR_ROW, .show_on_parent_hover = true) {
                        ICON_BUTTON(.icon = IG_ICON_PLUS, .variant = IG_BTN_GHOST, .flat = true,
                                    .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.85f,
                                    .a11y_label = "Add track to queue", .tooltip = "Add to Queue (stops propagation)",
                                    .stop_click_propagation = true, .on_click = doc_craft_on_inline_q, .ud = rt);
                    }
                    for (uint32_t i = 0u; i < 3u; i++) {
                        if (tuds) { tuds[i].rt = rt; tuds[i].idx = (uint8_t)i; }
                        ICON_BUTTON(.icon = (ig_icon_t)k_togs[i].icon, .variant = IG_BTN_GHOST, .flat = true,
                                    .shape = IG_BTN_CIRCLE, .size_rem = 1.75f, .icon_rem = 0.85f,
                                    .tone = (ig_tone_t)k_togs[i].tone, .active_sig = rt->toggles[i].sig,
                                    .a11y_label = k_togs[i].a11y, .stop_click_propagation = true,
                                    .on_click = doc_craft_on_toggle, .ud = tuds ? &tuds[i] : NULL);
                    }
                }
            }

            BOX(.dir = IG_DIR_ROW, .pad = pad_xy_rem(0.70f, 0.45f), .w = pct(100.0f),
                .bg_tok = IG_TOK_SURFACE_BASE, .radius_rem = 0.45f,
                .border_w = 1.0f, .border_tok = IG_TOK_BORDER_SUBTLE) {
                TEXT_BIND(rt->perf_str.sig, .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMO_CRAFT_H */
