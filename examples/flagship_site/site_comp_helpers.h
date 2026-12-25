#ifndef IGNI_FLAGSHIP_SITE_COMP_HELPERS_H
#define IGNI_FLAGSHIP_SITE_COMP_HELPERS_H
/* ==================== Section 3: Dedicated Component Wiki (#/components/<slug>) ==================== */

/* ── Page 1 (Buttons): Live Variant Playground Memo & Reactive Preview ── */
static const char *const k_cw_btn_variants[6] = {
    "SOLID", "TINTED", "SURFACE", "OUTLINE", "GHOST", "DANGER"
};

static ig_btn_variant_t cw_variant_from_idx(int32_t idx) {
    switch (idx) {
        case 0: return IG_BTN_SOLID;
        case 1: return IG_BTN_TINTED;
        case 2: return IG_BTN_SURFACE;
        case 3: return IG_BTN_OUTLINE;
        case 4: return IG_BTN_GHOST;
        case 5: return IG_BTN_DANGER;
        default: return IG_BTN_SOLID;
    }
}

static void cw_btn_compute_status(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t vi = ig_sig_get_i32(ctx, app->cw_btn_variant);
    if (vi < 0 || vi >= 6) vi = 0;
    bool dis = ig_sig_get_bool(ctx, app->cw_btn_disabled);
    bool ico = ig_sig_get_bool(ctx, app->cw_btn_icon);
    int32_t c = ig_sig_get_i32(ctx, app->cw_btn_clicks);
    ig_str_fmt(out, "Variant: %s  \xC2\xB7  Icon: %s  \xC2\xB7  Disabled: %s  \xC2\xB7  Activations: %d",
                k_cw_btn_variants[vi], ico ? "ON" : "OFF", dis ? "YES" : "NO", (int)c);
}

static void cw_btn_on_preview_click(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t next = ig_sig_get_i32(ev->ctx, app->cw_btn_clicks) + 1;
    ig_sig_set_i32(ev->ctx, app->cw_btn_clicks, next);
    if (app->toasts) {
        char msg[80];
        snprintf(msg, sizeof(msg), "Playground button activated (#%d)", (int)next);
        ig_toast_push(app->toasts, msg, IG_TONE_ACCENT, 1400u);
    }
}

static void cw_btn_on_icon_action(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) {
        ig_toast_push(app->toasts, "Icon Button activated (WCAG 2.5.8 target verified)", IG_TONE_SUCCESS, 1500u);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  host;
    ig_scope_t parent_scope;
    ig_scope_t child_scope;
} cw_slot_rt_t;

static void cw_slot_free(void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = ig_alloc_default();
    ig_mem_free(&a, rt);
}

static void cw_recessed_bg_sync(ig_ctx_t *ctx, void *ud) {
    ig_node_t *host = (ig_node_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!host || !ig_node_is_alive(ctx, *host)) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (th) ig_node_set_bg_color(ctx, *host, ig_rgba_a(th->bg_dark, 1.0f));
}

static void cw_btn_preview_sync(ig_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    int32_t vi = ig_sig_get_i32(ctx, rt->app->cw_btn_variant);
    bool dis   = ig_sig_get_bool(ctx, rt->app->cw_btn_disabled);
    bool ico   = ig_sig_get_bool(ctx, rt->app->cw_btn_icon);
    if (!ig_node_is_alive(ctx, rt->host)) return;

    IG_UNTRACK(ctx) {
        if (!ig_scope_is_null(rt->child_scope)) {
            ig_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IG_SCOPE_NULL;
        }
        rt->child_scope = ig_scope_create(ctx, rt->parent_scope);
        ig_scope_push(ctx, rt->child_scope);
        IG_MOUNT(ctx, rt->host) {
            IG_BUTTON(&(ig_btn_t){
                .label      = "Launch Action",
                .a11y_label = "Playground live button",
                .icon       = ico ? IG_ICON_ZAP : IG_ICON_NONE,
                .variant    = cw_variant_from_idx(vi),
                .disabled   = dis,
                .on_click   = cw_btn_on_preview_click,
                .ud         = rt->app,
            });
        }
        ig_scope_pop(ctx);
    }
}

/* ── Page 2 (Selection Controls): Live Zero-Layout Readout ── */
static const char *const k_cw_sel_radios[3] = { "Wayland + Vulkan", "WASM WebGPU", "Static musl" };
static const char *const k_cw_sel_segs[3]   = { "OLED Gray", "4x MSAA", "Kawase" };
static const char *const k_cw_sel_opts[4]   = { "Stonebreak Dark", "Studio Indigo", "Stonebreak Light", "Warm Paper" };

static void cw_sel_compute_readout(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool chk = ig_sig_get_bool(ctx, app->cw_sel_chk);
    bool sw  = ig_sig_get_bool(ctx, app->cw_sel_sw);
    int32_t rad = ig_sig_get_i32(ctx, app->cw_sel_radio);
    int32_t seg = ig_sig_get_i32(ctx, app->cw_sel_seg);
    int32_t drp = ig_sig_get_i32(ctx, app->cw_sel_drop);
    int32_t ops = ig_sig_get_i32(ctx, app->cw_sel_ops);
    if (rad < 0 || rad >= 3) rad = 0;
    if (seg < 0 || seg >= 3) seg = 0;
    if (drp < 0 || drp >= 4) drp = 0;
    uint64_t lp = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (ops > 0 && lp >= app->cw_sel_layout_base) ? (lp - app->cw_sel_layout_base) : 0u;
    ig_str_fmt(out, "Chk=%s | Sw=%s | Radio=%s | Seg=%s | Select=%s | Ops=%d | Layout passes delta: %llu",
                chk ? "ON" : "OFF", sw ? "ON" : "OFF",
                k_cw_sel_radios[rad], k_cw_sel_segs[seg], k_cw_sel_opts[drp],
                (int)ops, (unsigned long long)delta);
}

static void cw_sel_on_bool(ig_ctx_t *ctx, bool v, void *ud) {
    (void)v;
    site_app_t *app = (site_app_t *)ud;
    int32_t ops = ig_sig_get_i32(ctx, app->cw_sel_ops);
    if (ops == 0) app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;
    ig_sig_set_i32(ctx, app->cw_sel_ops, ops + 1);
}

static void cw_sel_on_idx(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    site_app_t *app = (site_app_t *)ud;
    int32_t ops = ig_sig_get_i32(ctx, app->cw_sel_ops);
    if (ops == 0) app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;
    ig_sig_set_i32(ctx, app->cw_sel_ops, ops + 1);
}

/* ── Page 3 (Sliders & Progress): Shared Float Signal ── */
static void cw_sl_compute_readout(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float v = ig_sig_get_f32(ctx, app->cw_sl_val);
    int pct = (int)(v * 100.0f + 0.5f);
    ig_str_fmt(out, "Shared f32 signal = %.2f (%d%%)  -  H-Slider, V-Slider, Bar & Ring synced",
                (double)v, pct);
}

static void cw_sl_compute_ring_lbl(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float v = ig_sig_get_f32(ctx, app->cw_sl_val);
    int pct = (int)(v * 100.0f + 0.5f);
    ig_str_fmt(out, "Progress Ring — %d%%", pct);
}

static void cw_sl_set_0(ig_ev_t *ev, void *ud)   { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.00f); }
static void cw_sl_set_25(ig_ev_t *ev, void *ud)  { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.25f); }
static void cw_sl_set_50(ig_ev_t *ev, void *ud)  { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.50f); }
static void cw_sl_set_75(ig_ev_t *ev, void *ud)  { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.75f); }
static void cw_sl_set_100(ig_ev_t *ev, void *ud) { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 1.00f); }

typedef struct {
    site_app_t *app;
    ig_node_t  btns[5];
    ig_node_t  lbls[5];
} cw_sl_presets_rt_t;

static void cw_sl_presets_free(void *ud) {
    ig_alloc_t a = ig_alloc_default();
    ig_mem_free(&a, ud);
}

static void cw_sl_presets_sync(ig_ctx_t *ctx, void *ud) {
    cw_sl_presets_rt_t *rt = (cw_sl_presets_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float v = ig_sig_get_f32(ctx, rt->app->cw_sl_val);
    static const float k_targets[5] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f };
    for (int i = 0; i < 5; i++) {
        if (!ig_node_is_alive(ctx, rt->btns[i])) continue;
        bool active = (fabsf(v - k_targets[i]) <= 0.02f);
        ig_style_t st = *ig_node_get_style(ctx, rt->btns[i]);
        st.bg_kind    = IG_BG_SOLID;
        st.bg_tok     = active ? IG_TOK_ACCENT : IG_TOK_SURFACE_ELEVATED;
        st.border_w   = 0.0f;
        st.border_tok = IG_TOK_NONE;
        ig_node_set_style(ctx, rt->btns[i], &st);
        if (ig_node_is_alive(ctx, rt->lbls[i])) {
            ig_node_set_fg_tok(ctx, rt->lbls[i], active ? IG_TOK_ACCENT_ON : IG_TOK_FG_PRIMARY);
        }
        ig_a11y_set_states(ctx, rt->btns[i], IG_A11Y_STATE_PRESSED, active);
    }
}

/* ── Page 4 (Text Inputs & Code Editor): Live Metrics ── */
static void cw_tf_compute_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ctx, app->cw_tf_doc)) {
        ig_str_fmt(out, "Chars: 0");
        return;
    }
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, app->cw_tf_doc));
    uint32_t bytes = ig_doc_len(ctx, app->cw_tf_doc);
    ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, app->cw_tf_doc, ig_doc_cursor(ctx, app->cw_tf_doc));
    ig_str_fmt(out, "Length: %u bytes  -  Caret Col: %u  -  Undo Depth: %u",
                bytes, loc.col_chars + 1u, ig_doc_undo_depth(ctx, app->cw_tf_doc));
}

static void cw_tf_on_clear(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (ig_doc_is_alive(ev->ctx, app->cw_tf_doc)) {
        ig_doc_set_text(ev->ctx, app->cw_tf_doc, "", 0u);
    }
    ig_sig_set_str(ev->ctx, app->cw_tf_val, "");
}

static void cw_ed_compute_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ctx, app->cw_ed_doc)) {
        ig_str_fmt(out, "Editor ready");
        return;
    }
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, app->cw_ed_doc));
    ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, app->cw_ed_doc, ig_doc_cursor(ctx, app->cw_ed_doc));
    ig_str_fmt(out, "Ln %u, Col %u  -  %u lines  -  %u bytes  -  Undo: %u",
                loc.line + 1u, loc.col_chars + 1u,
                ig_doc_line_count(ctx, app->cw_ed_doc),
                ig_doc_len(ctx, app->cw_ed_doc),
                ig_doc_undo_depth(ctx, app->cw_ed_doc));
}

static void cw_ed_on_undo(ig_ev_t *ev, void *ud) { (void)ig_doc_undo(ev->ctx, ((site_app_t *)ud)->cw_ed_doc); }
static void cw_ed_on_redo(ig_ev_t *ev, void *ud) { (void)ig_doc_redo(ev->ctx, ((site_app_t *)ud)->cw_ed_doc); }
static void cw_ed_on_copy(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ev->ctx, app->cw_ed_doc, &tmp)) {
        ig_clipboard_set(ev->ctx, ig_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) ig_toast_push(app->toasts, "Copied editor C11 buffer", IG_TONE_SUCCESS, 1600u);
    }
    ig_str_buf_free(&tmp);
}

/* ── Page 5 (Prose & Editorial Typography): Clickable Inline Code Chips & ARC_TEXT ── */
static void cw_arc_compute_readout(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float r = ig_sig_get_f32(ctx, app->cw_arc_rise);
    const char *mode = (r > 0.08f) ? "Upward Arch" : ((r < -0.08f) ? "Downward Smile" : "Flat Baseline");
    ig_str_fmt(out, "rise_rem = %+.2f rem  |  %s  |  exact rotated-glyph AABB + WCAG audit",
               (double)r, mode);
}

static void cw_tnum_compute_text(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t c = ig_sig_get_i32(ctx, app->cw_tnum_counter);
    int32_t sec = 10 + (c % 50);
    int32_t ms  = (c * 137) % 1000;
    int32_t fps_d = 1400 + ((c * 29) % 48);
    ig_str_fmt(out, "09:42:%02d.%03d  |  %d.%d FPS  |  #%04d",
               (int)sec, (int)ms, (int)(fps_d / 10), (int)(fps_d % 10), (int)(c % 10000));
}

#if !defined(IG_WASM_CHUNK) || defined(IG_WASM_CHUNK_V5_COMP)
static uint32_t cw_prose_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 16u && memcmp(sym, "ig_scope_alloc()", 16u) == 0) return 1u;
    if (len == 10u && memcmp(sym, "IG_BATCH()", 10u) == 0)       return 2u;
    if (len == 17u && memcmp(sym, "ig_audit_window()", 17u) == 0)return 3u;
    return 0u;
}

static void cw_prose_on_link(ig_ctx_t *ctx, ig_node_t node, uint32_t link_id, void *ud) {
    (void)node;
    site_app_t *app = (site_app_t *)ud;
    if (!app) return;
    static const char *const k_msgs[4] = {
        "Click any highlighted inline code chip above to inspect its signature.",
        "void *ig_scope_alloc(ig_ctx_t *ctx, size_t size) — auto-freed on scope disposal.",
        "IG_BATCH(ctx) { ... } — coalesces multi-signal writes into one diamond-free flush.",
        "bool ig_audit_window(ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep) — 20 WCAG & layout rules.",
    };
    uint32_t idx = (link_id < 4u) ? link_id : 0u;
    ig_sig_set_str(ctx, app->cw_prose_status, k_msgs[idx]);
    if (app->toasts && idx > 0u) {
        ig_toast_push(app->toasts, "Resolved inline code chip link", IG_TONE_ACCENT, 1500u);
    }
}

static void cw_arc_set_flat(ig_ev_t *ev, void *ud)  { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_arc_rise,  0.00f); }
static void cw_arc_set_arch(ig_ev_t *ev, void *ud)  { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_arc_rise,  1.20f); }
static void cw_arc_set_smile(ig_ev_t *ev, void *ud) { ig_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_arc_rise, -1.00f); }

static void cw_clarity_on_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ud;
    if (idx < 0 || idx > 3) idx = 0;
    ig_theme_set_subpixel_policy(ctx, (ig_subpixel_policy_t)idx);
}

static void cw_tnum_on_step(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t next = ig_sig_get_i32(ev->ctx, app->cw_tnum_counter) + 137;
    ig_sig_set_i32(ev->ctx, app->cw_tnum_counter, next);
}

static void cw_tnum_mount_on(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_TEXT_BIND(app->cw_tnum_text, &(ig_text_t){
            .role = IG_TYPE_H2, .fg_tok = IG_TOK_ACCENT_FG,
            .weight = IG_WEIGHT_SEMIBOLD, .tabular_nums = true, .wrap = true,
        });
    }
}

static void cw_tnum_mount_off(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_MOUNT(ctx, parent) {
        IG_TEXT_BIND(app->cw_tnum_text, &(ig_text_t){
            .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY,
            .weight = IG_WEIGHT_SEMIBOLD, .tabular_nums = false, .wrap = true,
        });
    }
}
#endif /* !IG_WASM_CHUNK || IG_WASM_CHUNK_V5_COMP */

/* ── Page 6 (TextArea): Live Soft-Wrap Multi-Line Metrics ── */
static void cw_ta_compute_stats(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ctx, app->cw_ta_doc)) {
        ig_str_fmt(out, "Lines: 0  -  Bytes: 0");
        return;
    }
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, app->cw_ta_doc));
    ig_doc_loc_t loc = ig_doc_pos_to_loc(ctx, app->cw_ta_doc, ig_doc_cursor(ctx, app->cw_ta_doc));
    ig_str_fmt(out, "Ln %u, Col %u  -  %u lines  -  %u bytes  -  Undo: %u",
                loc.line + 1u, loc.col_chars + 1u,
                ig_doc_line_count(ctx, app->cw_ta_doc),
                ig_doc_len(ctx, app->cw_ta_doc),
                ig_doc_undo_depth(ctx, app->cw_ta_doc));
}

static void cw_ta_on_undo(ig_ev_t *ev, void *ud) { (void)ig_doc_undo(ev->ctx, ((site_app_t *)ud)->cw_ta_doc); }
static void cw_ta_on_redo(ig_ev_t *ev, void *ud) { (void)ig_doc_redo(ev->ctx, ((site_app_t *)ud)->cw_ta_doc); }
static void cw_ta_on_clear(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (ig_doc_is_alive(ev->ctx, app->cw_ta_doc)) {
        ig_doc_set_text(ev->ctx, app->cw_ta_doc, "", 0u);
    }
    ig_sig_set_str(ev->ctx, app->cw_ta_val, "");
}
static void cw_ta_on_submit(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    site_app_t *app = (site_app_t *)ud;
    if (app && app->toasts) {
        ig_toast_push(app->toasts, "TextArea submitted (Ctrl+Enter)", IG_TONE_SUCCESS, 1600u);
    }
}

/* ── Page 5 (Layout & Nav): Callbacks ── */
static void cw_ln_on_bc(ig_ctx_t *ctx, uint32_t idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const char *const k_segs[4] = { "Workspace", "src", "core", "ig_layout.c" };
    char buf[80];
    snprintf(buf, sizeof(buf), "Clicked breadcrumb segment #%u: %s", idx + 1u, k_segs[idx < 4u ? idx : 0u]);
    ig_sig_set_str(ctx, app->cw_ln_bc_txt, buf);
}

static void cw_ln_on_reset_splits(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, app->cw_ln_hsplit, 0.44f);
        ig_sig_set_f32(ev->ctx, app->cw_ln_vsplit, 0.50f);
    }
}

/* ── Page 6 (Data Views): Virtual List, Sparkline & DnD Callbacks ── */
static void cw_dv_on_push_spark(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    for (uint32_t i = 0u; i < 15u; i++) {
        app->cw_dv_spark_samples[i] = app->cw_dv_spark_samples[i + 1u];
    }
    int32_t ver = ig_sig_get_i32(ev->ctx, app->cw_dv_spark_ver) + 1;
    app->cw_dv_spark_samples[15] = 18.0f + (float)((ver * 19) % 55);
    ig_sig_set_i32(ev->ctx, app->cw_dv_spark_ver, ver);
}

static uint64_t cw_dv_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void cw_dv_vlist_mount_row(ig_ctx_t *ctx, ig_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    static const char *const k_t[4] = { "DOD", "GPU", "SIG", "A11Y" };
    static const char *const k_m[4] = {
        "SoA pool slot active (20-bit index + 12-bit generation)",
        "4x MSAA vector + SDF batch compiled in 0.31 ms",
        "Paint-only signal flush: 0 layout passes triggered",
        "WCAG 2.2 AA+ verified: contrast >= 4.5:1, hit >= 24px",
    };
    uint32_t k = index & 3u;
    ig_tone_t tone = (k == 0u) ? IG_TONE_ACCENT : (k == 1u ? IG_TONE_SUCCESS : (k == 2u ? IG_TONE_DEFAULT : IG_TONE_WARNING));
    char line[128];
    snprintf(line, sizeof(line), "#%06u  %s", index, k_m[k]);
    IG_MOUNT(ctx, row_container) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_auto(), .min_w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = line,
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .gap = ig_rem(0.45f), .pad = ig_pad_trbl_rem(0.16f, 1.15f, 0.16f, 0.60f),
                            .w = ig_auto(), .min_w = ig_pct(100.0f), .h = ig_grow(1.0f) },
            }) {
                ig_node_t lt = IG_TEXT(line, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS });
                ig_layout_in_t ltli = *ig_node_get_layout(ctx, lt);
                ltli.flex_shrink = 1.0f;
                ltli.min_w       = ig_px(0.0f);
                ig_node_set_layout(ctx, lt, &ltli);
                IG_BADGE(&(ig_badge_t){ .text = k_t[k], .tone = tone });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
        }
    }
}

/* ── Page 7 (Overlays & Universal Nav): Live Triggers ── */
static void cw_ov_modal_open(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->cw_ov_modal, true);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, "Opened Focus-Trapped Frosted Modal (press Escape or Close).");
}
static void cw_ov_modal_close(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->cw_ov_modal, false);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, "Dismissed Frosted Modal cleanly; focus restored.");
}
static void cw_ov_drawer_tog(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !ig_sig_get_bool(ev->ctx, app->cw_ov_drawer);
    ig_sig_set_bool(ev->ctx, app->cw_ov_drawer, next);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, next ? "Opened Side Drawer." : "Closed Side Drawer.");
}
static void cw_ov_popover_tog(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !ig_sig_get_bool(ev->ctx, app->cw_ov_popover);
    ig_sig_set_bool(ev->ctx, app->cw_ov_popover, next);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, next ? "Opened Anchored Popover (flip-clamped)." : "Closed Popover.");
}
static void cw_ov_toast_ok(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) ig_toast_push(app->toasts, "Success toast: 0 WCAG issues detected", IG_TONE_SUCCESS, 2200u);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, "Pushed SUCCESS toast notification.");
}
static void cw_ov_toast_warn(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) ig_toast_push(app->toasts, "Warning toast: auto-dismisses cleanly", IG_TONE_WARNING, 2200u);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, "Pushed WARNING toast notification.");
}
static void cw_ov_menu_action(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_str(ctx, app->cw_ov_status, "Cascading context menu item executed.");
    if (app->toasts) ig_toast_push(app->toasts, "Cascading menu command ran", IG_TONE_ACCENT, 1600u);
}
static void cw_ov_cmenu_open(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static ig_menu_item_t k_sub[2];
    static ig_menu_item_t k_root[4];
    k_sub[0] = (ig_menu_item_t){ .label = "Export Audit JSON", .icon = IG_ICON_CODE, .on_select = cw_ov_menu_action, .ud = app };
    k_sub[1] = (ig_menu_item_t){ .label = "Dump A11y Tree",    .icon = IG_ICON_EYE,  .on_select = cw_ov_menu_action, .ud = app };
    k_root[0] = (ig_menu_item_t){ .label = "Copy Component API", .shortcut = "Ctrl+C", .icon = IG_ICON_COPY, .on_select = cw_ov_menu_action, .ud = app };
    k_root[1] = (ig_menu_item_t){ .label = "Run Verification",   .shortcut = "Ctrl+R", .icon = IG_ICON_PLAY, .on_select = cw_ov_menu_action, .ud = app };
    k_root[2] = (ig_menu_item_t){ .label = "Diagnostics",        .icon = IG_ICON_SLIDERS, .children = k_sub, .child_count = 2u };
    k_root[3] = (ig_menu_item_t){ .label = "Reset Playground",   .icon = IG_ICON_MINUS, .on_select = cw_ov_menu_action, .ud = app };
    ig_context_menu_open_at_node(app->cmenu, app->cw_ov_menu_anchor, k_root, 4u);
    ig_sig_set_str(ev->ctx, app->cw_ov_status, "Opened Cascading Context Menu with Diagnostics submenu.");
    ev->stop_propagation = true;
}
static void cw_ov_palette(ig_ev_t *ev, void *ud)   { (void)ev; ig_palette_open(((site_app_t *)ud)->palette); }
static void cw_ov_hints(ig_ev_t *ev, void *ud)     { (void)ev; ig_hints_toggle(((site_app_t *)ud)->hints); }
static void cw_ov_inspector(ig_ev_t *ev, void *ud) { (void)ev; ig_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Navigation Callbacks for Component Wiki Sidebar, Catalog, Breadcrumbs & Prev/Next ── */
typedef struct {
    site_app_t *app;
    uint32_t    page_idx;
} cw_nav_ud_t;

static cw_nav_ud_t g_cw_nav_uds[SITE_COMP_COUNT];

/* Logical sidebar & Prev/Next display order grouping all 18 pages into 6 clean sections
 * while preserving stable 0..17 route/chunk enum indices. */
static const uint32_t k_cw_sidebar_order[SITE_COMP_COUNT] = {
    0u,                     /* Catalog: Overview */
    1u, 2u, 3u, 13u,        /* Controls & Forms: Buttons, Selection, Sliders, Forms & Pickers */
    4u, 6u, 5u,             /* Text & Code: Text & Code Editor, TextArea, Prose */
    7u, 9u,                 /* Layout & Overlays: Layout & Nav, Overlays & Nav */
    16u, 8u, 12u,           /* Lists, Tables & Grids: Lists & 2D Card Grid, Tables & Trees, DataGrid & Loading States */
    14u, 17u, 10u, 11u,     /* Canvas, Media & Shaders: Media/Chrome/Charts, 2D Canvas, Shader Canvas, Shader Playground */
    15u,                    /* AI & Agent */
};

static uint32_t cw_sidebar_pos_of(uint32_t page_idx) {
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        if (k_cw_sidebar_order[i] == page_idx) return i;
    }
    return 0u;
}

static void cw_on_select_page(ig_ev_t *ev, void *ud) {
    (void)ev;
    cw_nav_ud_t *d = (cw_nav_ud_t *)ud;
    site_navigate_comp(d->app, (int32_t)d->page_idx);
}
static void cw_on_prev(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->comp_idx_sig);
    uint32_t pos = cw_sidebar_pos_of(cur >= 0 ? (uint32_t)cur : 0u);
    if (pos > 0u) site_navigate_comp(app, (int32_t)k_cw_sidebar_order[pos - 1u]);
}
static void cw_on_next(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->comp_idx_sig);
    uint32_t pos = cw_sidebar_pos_of(cur >= 0 ? (uint32_t)cur : 0u);
    if (pos + 1u < SITE_COMP_COUNT) site_navigate_comp(app, (int32_t)k_cw_sidebar_order[pos + 1u]);
}
static void cw_on_toggle_sidebar(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->comp_sidebar_sig, !ig_sig_get_bool(ev->ctx, app->comp_sidebar_sig));
}
static void cw_on_bc_click(ig_ctx_t *ctx, uint32_t index, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (index == 0u) site_navigate(app, SITE_ROUTE_HOME, -1);
    else if (index == 1u) site_navigate_comp(app, 0);
}
static void cw_format_href(char *buf, size_t cap, uint32_t page_idx) {
    if (page_idx == 0u || page_idx >= SITE_COMP_COUNT ||
        strcmp(k_site_comp_meta[page_idx].slug, "overview") == 0) {
        snprintf(buf, cap, "#/components");
    } else {
        snprintf(buf, cap, "#/components/%s", k_site_comp_meta[page_idx].slug);
    }
}
static void cw_wire_bc_hrefs(ig_ctx_t *ctx, ig_node_t bc_row) {
    static const char *const k_bc_hrefs[2] = { "#/", "#/components" };
    uint32_t bi = 0u;
    for (ig_node_t ch = ig_node_first_child(ctx, bc_row);
         !ig_node_is_null(ch) && bi < 2u;
         ch = ig_node_next_sibling(ctx, ch)) {
        ig_a11y_info_t info;
        if (ig_a11y_get_info(ctx, ch, &info) && info.role == IG_A11Y_ROLE_BUTTON) {
            ig_a11y_set_role(ctx, ch, IG_A11Y_ROLE_LINK);
            ig_a11y_set_href(ctx, ch, k_bc_hrefs[bi++]);
        }
    }
}
static void cw_on_clear_search(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (ig_doc_is_alive(ev->ctx, app->cw_search_doc)) {
        ig_doc_set_text(ev->ctx, app->cw_search_doc, "", 0u);
    }
    IG_BATCH(ev->ctx) {
        ig_sig_set_str(ev->ctx, app->cw_search_sig, "");
        ig_sig_set_i32(ev->ctx, app->cw_cat_filter, 0);
    }
}

/* ── Overview Catalog Grid (Reactive live search + 6-section category filter!) ── */
#define CW_CAT_FILTER_COUNT 7u
static const char *const k_cw_cat_labels[CW_CAT_FILTER_COUNT] = {
    "All",
    "Controls & Forms",
    "Text & Code",
    "Layout & Overlays",
    "Lists, Tables & Grids",
    "Canvas, Media & Shaders",
    "AI & Agent",
};

static void cw_overview_catalog_sync(ig_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    site_app_t *app = rt->app;
    const char *q = ig_sig_get_str(ctx, app->cw_search_sig);
    int32_t cat = ig_sig_get_i32(ctx, app->cw_cat_filter);
    if (!ig_node_is_alive(ctx, rt->host)) return;

    IG_UNTRACK(ctx) {
        if (!ig_scope_is_null(rt->child_scope)) {
            ig_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IG_SCOPE_NULL;
        }
        rt->child_scope = ig_scope_create(ctx, rt->parent_scope);
        ig_scope_push(ctx, rt->child_scope);

        uint32_t count = 0u;
        const site_comp_catalog_item_t *items = site_get_comp_catalog(&count);
        uint32_t matched = 0u;

        IG_MOUNT(ctx, rt->host) {
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(14.5rem, 1fr))",
                .gap  = ig_rem(0.75f),
            }) {
                for (uint32_t i = 0u; i < count; i++) {
                    const site_comp_catalog_item_t *it = &items[i];
                    if (cat > 0 && (uint32_t)cat < CW_CAT_FILTER_COUNT && strcmp(it->category, k_cw_cat_labels[cat]) != 0) continue;
                    if (q && q[0] != '\0') {
                        if (!site_str_icontains(it->name, q) &&
                            !site_str_icontains(it->category, q) &&
                            !site_str_icontains(it->summary, q) &&
                            !site_str_icontains(it->badge, q)) {
                            continue;
                        }
                    }
                    matched++;
                    g_cw_nav_uds[it->page_idx].app = app;
                    g_cw_nav_uds[it->page_idx].page_idx = it->page_idx;

                    char open_a11y[64];
                    snprintf(open_a11y, sizeof(open_a11y), "Open %s playground", it->name);
                    ig_node_t ccard = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                                    .pad = ig_pad_rem(0.95f), .gap = ig_rem(0.50f),
                                    .w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                    .inner_rim = 0.145f },
                        .role   = IG_A11Y_ROLE_LINK, .a11y_label = open_a11y,
                    });
                    {
                        char card_href[64];
                        cw_format_href(card_href, sizeof(card_href), it->page_idx);
                        ig_a11y_set_href(ctx, ccard, card_href);
                    }
                    ig_a11y_set_states(ctx, ccard, IG_A11Y_STATE_FOCUSABLE, true);
                    ig_node_on(ctx, ccard, IG_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[it->page_idx]);
                    IG_INTO(ccard) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.40f), .w = ig_pct(100.0f) }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER }) {
                                    IG_ICON(it->icon, &(ig_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IG_TOK_ACCENT_FG });
                                    IG_TEXT(it->name, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true });
                                }
                                IG_ICON(IG_ICON_EXTERNAL_LINK, &(ig_icon_spec_t){ .size_rem = 0.80f, .fg_tok = IG_TOK_FG_TERTIARY });
                            }
                            IG_TEXT(it->summary, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true });
                        }
                        IG_TEXT(it->category, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true });
                    }
                }
            }
            if (matched == 0u) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_rem(1.25f), .gap = ig_rem(0.65f),
                                .align_x = IG_CENTER, .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1,
                                .inner_rim = 0.14f },
                }) {
                    IG_TEXT("No components matched your filter.", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Reset Search Filter", .icon = IG_ICON_CLOSE,
                        .variant = IG_BTN_SURFACE, .on_click = cw_on_clear_search, .ud = app,
                    });
                }
            }
        }
        ig_scope_pop(ctx);
    }
}

/* ── Page 10 (Shader Canvas): Pre-Compiled 3-Mode GPU Shader Callbacks (0 layout passes!) ── */
typedef struct {
    site_app_t     *app;
    ig_node_t       canvas;
    site_viz_sim_t  sim;
    uint64_t        layout_base;
    uint64_t        frames;
} cw_sh_rt_t;

static void cw_sh_update_status(ig_ctx_t *ctx, cw_sh_rt_t *rt, int32_t mode, bool playing) {
    static const char *const k_names[3] = { "Spectrum", "Waveform", "Radial" };
    const char *mname = (mode >= 0 && mode < 3) ? k_names[mode] : "Spectrum";
    uint64_t lp = ig_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (lp >= rt->layout_base) ? (lp - rt->layout_base) : 0u;
    char buf[128];
    if (playing) {
        snprintf(buf, sizeof(buf),
                 "Mode: %s  |  Display-Rate Active (frames=%llu)  |  Layout passes delta: %llu",
                 mname, (unsigned long long)rt->frames, (unsigned long long)delta);
    } else {
        snprintf(buf, sizeof(buf),
                 "Mode: %s  |  Paused (0%% idle CPU)  |  Layout passes delta: %llu",
                 mname, (unsigned long long)delta);
    }
    ig_sig_set_str(ctx, rt->app->cw_sh_status, buf);
}

static void cw_sh_apply_freq_pose(site_viz_sim_t *sim, float intensity, float freq, site_viz_sim_t *out) {
    *out = *sim;
    float f = ig_clampf(freq, 0.50f, 2.50f);
    if (fabsf(f - 1.0f) < 0.01f) return;
    float tf = (float)sim->song_sec;
    for (int i = 0; i < 24; i++) {
        float u = (float)i / 23.0f;
        float mod = 0.72f + 0.28f * sinf(u * 6.2831853f * f + tf * 1.8f);
        out->bars[i]  = ig_clampf(sim->bars[i] * mod, 0.04f, 0.98f);
        out->peaks[i] = ig_clampf(sim->peaks[i] * mod, out->bars[i], 0.99f);
    }
    for (int i = 0; i < 32; i++) {
        float u = (float)i / 31.0f;
        float w = 0.52f * sinf(u * 6.2831853f * (2.0f * f) + tf * 4.2f)
                + 0.30f * sinf(u * 6.2831853f * (3.5f * f) - tf * 6.4f)
                + 0.14f * cosf(u * 6.2831853f * (5.5f * f) + tf * 9.6f);
        out->wave[i] = ig_clampf(w * intensity, -0.96f, 0.96f);
    }
}

static void cw_sh_push_params(ig_ctx_t *ctx, cw_sh_rt_t *rt) {
    if (!rt || !ig_node_is_alive(ctx, rt->canvas)) return;
    int32_t mode = ig_sig_get_i32(ctx, rt->app->cw_sh_mode);
    float glow   = ig_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    float freq   = ig_sig_get_f32(ctx, rt->app->cw_sh_freq);
    site_viz_sim_t shaped;
    cw_sh_apply_freq_pose(&rt->sim, glow, freq, &shaped);
    float params[IG_SHADER_MAX_PARAMS];
    site_viz_pack_params(&shaped, mode, true, 0.50f, glow,
                         false, ig_rgba(0, 0, 0, 0), 0.96f, 0.22f, params);
    ig_shader_canvas_set_params(ctx, rt->canvas, params, IG_SHADER_MAX_PARAMS);
}

static void cw_sh_sync_effect(ig_ctx_t *ctx, void *ud) {
    cw_sh_rt_t *rt = (cw_sh_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t mode = ig_sig_get_i32(ctx, rt->app->cw_sh_mode);
    bool playing = ig_sig_get_bool(ctx, rt->app->cw_sh_playing);
    float glow   = ig_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    (void)ig_sig_get_f32(ctx, rt->app->cw_sh_speed);
    (void)ig_sig_get_f32(ctx, rt->app->cw_sh_freq);
    if (!playing) {
        site_viz_init_frozen_pose(&rt->sim, 0, glow);
    }
    cw_sh_push_params(ctx, rt);
    IG_UNTRACK(ctx) {
        cw_sh_update_status(ctx, rt, mode, playing);
    }
}

static void cw_sh_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    cw_sh_rt_t *rt = (cw_sh_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->canvas)) return;
    float glow = ig_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    float spd  = ig_sig_get_f32(ctx, rt->app->cw_sh_speed);
    site_viz_step(&rt->sim, dt_sec, 0, glow, spd);
    rt->frames++;
    cw_sh_push_params(ctx, rt);
    if ((rt->frames & 7u) == 1u) {
        cw_sh_update_status(ctx, rt, ig_sig_get_i32(ctx, rt->app->cw_sh_mode), true);
    }
}

static void cw_sh_on_cycle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, app->cw_sh_mode);
    ig_sig_set_i32(ev->ctx, app->cw_sh_mode, (cur + 1) % 3);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_HELPERS_H */
