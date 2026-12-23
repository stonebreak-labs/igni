#ifndef IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H
#define IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_music_viz.h"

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

/* ── Page 5 (Prose): Clickable Inline Code Chips ── */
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
        "bool ig_audit_window(ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep) — 15 WCAG & layout rules.",
    };
    uint32_t idx = (link_id < 4u) ? link_id : 0u;
    ig_sig_set_str(ctx, app->cw_prose_status, k_msgs[idx]);
    if (app->toasts && idx > 0u) {
        ig_toast_push(app->toasts, "Resolved inline code chip link", IG_TONE_ACCENT, 1500u);
    }
}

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
                ig_node_t lt = IG_TEXT(line, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY });
                ig_layout_in_t ltli = *ig_node_get_layout(ctx, lt);
                ltli.flex_shrink = 0.0f;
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

static void cw_dv_on_dnd(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) {
        char msg[80];
        snprintf(msg, sizeof(msg), "Reordered item %u -> %u", from_idx + 1u, to_idx + 1u);
        ig_toast_push(app->toasts, msg, IG_TONE_ACCENT, 1500u);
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

static void cw_on_select_page(ig_ev_t *ev, void *ud) {
    (void)ev;
    cw_nav_ud_t *d = (cw_nav_ud_t *)ud;
    site_navigate_comp(d->app, (int32_t)d->page_idx);
}
static void cw_on_select_page_key(ig_ev_t *ev, void *ud);
static void cw_on_prev(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (cur > 0) site_navigate_comp(app, cur - 1);
}
static void cw_on_next(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (cur + 1 < (int32_t)SITE_COMP_COUNT) site_navigate_comp(app, cur + 1);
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

/* ── Overview Catalog Grid (Reactive live search + category filter!) ── */
static const char *const k_cw_cat_labels[9] = {
    "All", "Controls", "Selection", "Range", "Text & Code", "Layout & Nav", "Data Views", "Overlays", "GPU Shaders"
};

static void cw_overview_catalog_sync(ig_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    site_app_t *app = rt->app;
    const char *q = ig_sig_get_str(ctx, app->cw_search_sig);
    int32_t cat = ig_sig_get_i32(ctx, app->cw_cat_filter);
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, app->win));
    if (!ig_node_is_alive(ctx, rt->host)) return;

    bool compact = (ig_node_breakpoint(ctx, rt->host) <= IG_BP_SM);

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
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
                .gap  = ig_rem(0.75f),
            }) {
                for (uint32_t i = 0u; i < count; i++) {
                    const site_comp_catalog_item_t *it = &items[i];
                    if (cat > 0 && cat < 9 && strcmp(it->category, k_cw_cat_labels[cat]) != 0) continue;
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
                        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = open_a11y,
                    });
                    ig_a11y_set_states(ctx, ccard, IG_A11Y_STATE_FOCUSABLE, true);
                    ig_node_on(ctx, ccard, IG_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[it->page_idx]);
                    ig_node_on(ctx, ccard, IG_EV_KEY_DOWN, false, cw_on_select_page_key, &g_cw_nav_uds[it->page_idx]);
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
                        IG_TEXT(it->category, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true });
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

/* ── Page 11 (Shader Playground): Live Stonebreak GLSL 450 Shader ── */
static void cw_shader_drs_cleanup(void *ud) {
    ig_ctx_t *ctx = (ig_ctx_t *)ud;
    if (ctx) ig_shader_set_dynamic_scale(ctx, false, 60.0f, 0.50f);
}

static const char *const k_cw_shader_playground_glsl =
    "#version 450\n"
    "\n"
    "layout(std140, set = 0, binding = 0) uniform IgShaderUbo {\n"
    "    vec4 u_rect_px;\n"
    "    vec4 u_clip_rect;\n"
    "    vec4 u_clip_radii;\n"
    "    vec4 u_radii;\n"
    "    vec4 u_time_dpi;\n"
    "    vec4 u_flags;\n"
    "    vec4 u_theme_bg;\n"
    "    vec4 u_theme_accent;\n"
    "    vec4 u_params[24];\n"
    "};\n"
    "\n"
    "layout(location = 0) in vec2 v_uv;\n"
    "layout(location = 1) in vec2 v_local_px;\n"
    "layout(location = 2) in vec2 v_screen_px;\n"
    "layout(location = 0) out vec4 out_color;\n"
    "\n"
    "float sd_rbox(vec2 p, vec2 b, vec4 r) {\n"
    "    float rad = (p.x > 0.0) ? ((p.y > 0.0) ? r.z : r.y)\n"
    "                            : ((p.y > 0.0) ? r.w : r.x);\n"
    "    rad = min(rad, min(b.x, b.y));\n"
    "    vec2 q = abs(p) - b + vec2(rad);\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "}\n"
    "\n"
    "void main() {\n"
    "    vec2 clip_c = 0.5 * (u_clip_rect.xy + u_clip_rect.zw);\n"
    "    vec2 clip_h = max(0.5 * (u_clip_rect.zw - u_clip_rect.xy), vec2(0.0));\n"
    "    float m_clip = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_screen_px - clip_c, clip_h, u_clip_radii));\n"
    "    vec2 sz = max(u_rect_px.zw, vec2(1.0));\n"
    "    float m_own = 1.0 - smoothstep(-0.6, 0.6, sd_rbox(v_local_px - 0.5 * sz, 0.5 * sz, u_radii));\n"
    "    float mask = m_clip * m_own * clamp(u_flags.x, 0.0, 1.0);\n"
    "    if (mask <= 0.001) discard;\n"
    "\n"
    "    float speed = max(u_params[0].x, 0.2);\n"
    "    float freq  = max(u_params[0].y, 1.0);\n"
    "    float glow  = clamp(u_params[0].z, 0.2, 2.0);\n"
    "    float t     = u_time_dpi.x * speed;\n"
    "    float dark  = u_time_dpi.w;\n"
    "\n"
    "    /* Pointer focus (u_flags.zw in [0..1] when hovered, smooth orbit at rest) */\n"
    "    vec2 focus = vec2(0.5 + 0.16 * sin(t * 0.7 + 0.6), 0.5 + 0.12 * cos(t * 0.5));\n"
    "    if (u_flags.z >= 0.0 && u_flags.z <= 1.0 && u_flags.w >= 0.0 && u_flags.w <= 1.0) {\n"
    "        focus = u_flags.zw;\n"
    "    }\n"
    "\n"
    "    vec2 aspect = vec2(sz.x / max(sz.y, 1.0), 1.0);\n"
    "    vec2 p = (v_uv - focus) * aspect;\n"
    "    float r = length(p);\n"
    "    float wave = 0.5 + 0.5 * sin(r * (8.0 * freq) - t * 2.6 + sin(v_uv.x * (3.5 * freq) + t));\n"
    "    float ribbon = exp(-abs(v_uv.y - 0.5 - 0.16 * sin(v_uv.x * (4.0 * freq) + t * 1.4)) * 11.0);\n"
    "    float core = exp(-dot(p, p) * 7.5);\n"
    "\n"
    "    vec3 cyan  = vec3(0.03, 0.62, 0.88);\n"
    "    vec3 amber = vec3(0.92, 0.38, 0.05);\n"
    "    vec3 base  = mix(vec3(0.84, 0.88, 0.92), u_theme_bg.rgb * 0.65, dark);\n"
    "    vec3 field = mix(cyan, amber, clamp(ribbon * 0.85 + 0.25 * wave, 0.0, 1.0));\n"
    "    float energy = clamp((core * 0.9 + ribbon * 0.65 + wave * 0.22) * glow, 0.0, 1.0);\n"
    "    vec3 col = mix(base, field, energy * mix(0.65, 0.92, dark));\n"
    "    float dither = (fract(sin(dot(v_screen_px, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;\n"
    "    col = max(col + vec3(dither), vec3(0.0));\n"
    "    out_color = vec4(col * mask, mask);\n"
    "}\n";

/* ── Mount the Live Interactive Playground for Component Page `idx` ── */
static void cw_mount_playground(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;

    switch (idx) {
        case 0u: { /* overview: Search + Category Filter + 41-Component Visual Catalog Grid */
            IG_CARD(&(ig_card_t){
                .title    = "Interactive Component Catalog",
                .subtitle = "Filter all " IG_BENCH_COMPONENT_COUNT_STR " retained components by keyword or category, then click Inspect for live playgrounds and C11 API docs.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.75f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc         = app->cw_search_doc,
                        .value_sig   = app->cw_search_sig,
                        .placeholder = "Filter " IG_BENCH_COMPONENT_COUNT_STR " components...",
                        .a11y_label  = "Search component catalog",
                        .w           = compact ? ig_pct(100.0f) : ig_rem(22.0f),
                    });
                    ig_node_t clr_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Clear", .a11y_label = "Clear component search filter",
                        .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_on_clear_search, .ud = app,
                    });
                    site_btn_borderless(ctx, clr_btn);
                }
                IG_CHIP_FLOW(&(ig_chip_flow_t){
                    .labels     = k_cw_cat_labels,
                    .count      = 9u,
                    .active_sig = app->cw_cat_filter,
                });
            }

            /* Reactive catalog container */
            ig_node_t cat_host = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) });
            {
                ig_alloc_t a = ig_alloc_default();
                cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                if (rt) {
                    rt->app          = app;
                    rt->host         = cat_host;
                    rt->parent_scope = ig_scope_current(ctx);
                    ig_on_cleanup(ctx, cw_slot_free, rt);
                    ig_effect_create(ctx, cw_overview_catalog_sync, rt);
                }
            }
            break;
        }

        case 1u: { /* buttons */
            IG_CARD(&(ig_card_t){
                .title    = "Live Button Playground",
                .subtitle = "Switch variants, toggle icon or disabled state, and click the live button below.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_CHIP_FLOW(&(ig_chip_flow_t){
                    .labels     = k_cw_btn_variants,
                    .count      = 6u,
                    .active_sig = app->cw_btn_variant,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(1.0f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Show Icon", .checked = app->cw_btn_icon });
                    IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Disabled",  .checked = app->cw_btn_disabled });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                .pad = ig_pad_xy_rem(0.95f, 0.80f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.50f },
                }) {
                    ig_node_t prev_host = ig_builder_parent(ctx);
                    ig_node_t *bg_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
                    if (bg_ud) {
                        *bg_ud = prev_host;
                        ig_effect_create(ctx, cw_recessed_bg_sync, bg_ud);
                    }
                    ig_alloc_t a = ig_alloc_default();
                    cw_slot_rt_t *rt = (cw_slot_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                    if (rt) {
                        rt->app          = app;
                        rt->host         = prev_host;
                        rt->parent_scope = ig_scope_current(ctx);
                        ig_on_cleanup(ctx, cw_slot_free, rt);
                        ig_effect_create(ctx, cw_btn_preview_sync, rt);
                    }
                }
                IG_TEXT_BIND(app->cw_btn_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
            }

            IG_GRID(&(ig_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "All Button Variants", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Solid",    .icon = IG_ICON_ZAP,  .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Tinted",   .icon = IG_ICON_PLAY, .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Surface",  .variant = IG_BTN_SURFACE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Outline",  .variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Ghost",    .variant = IG_BTN_GHOST,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Danger",   .icon = IG_ICON_CLOSE, .variant = IG_BTN_DANGER, .on_click = cw_btn_on_preview_click, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Disabled", .variant = IG_BTN_SURFACE, .disabled = true });
                    }
                }
                IG_CARD(&(ig_card_t){ .title = "Icon Buttons & Badges", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true, .align_y = IG_CENTER }) {
                        ig_node_t ib1 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SEARCH, .a11y_label = "Search action", .variant = IG_BTN_SOLID,   .on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib2 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_COPY,   .a11y_label = "Copy action",   .variant = IG_BTN_TINTED,  .on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib3 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_SETTINGS,.a11y_label = "Settings action",.variant = IG_BTN_SURFACE,.on_click = cw_btn_on_icon_action, .ud = app });
                        ig_node_t ib4 = IG_ICON_BUTTON(&(ig_icon_btn_t){ .icon = IG_ICON_EYE,    .a11y_label = "Inspect action",.variant = IG_BTN_OUTLINE, .on_click = cw_btn_on_icon_action, .ud = app });
                        if (app->tooltips) {
                            ig_tooltip_attach(app->tooltips, ib1, "Solid Icon Button");
                            ig_tooltip_attach(app->tooltips, ib2, "Tinted Icon Button");
                            ig_tooltip_attach(app->tooltips, ib3, "Surface Icon Button");
                            ig_tooltip_attach(app->tooltips, ib4, "Outline Icon Button");
                        }
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.22f), .wrap = true }) {
                        IG_BADGE(&(ig_badge_t){ .text = "DEFAULT", .tone = IG_TONE_DEFAULT });
                        IG_BADGE(&(ig_badge_t){ .text = "ACCENT",  .tone = IG_TONE_ACCENT });
                        IG_BADGE(&(ig_badge_t){ .text = "SUCCESS", .tone = IG_TONE_SUCCESS });
                        IG_BADGE(&(ig_badge_t){ .text = "WARNING", .tone = IG_TONE_WARNING });
                        IG_BADGE(&(ig_badge_t){ .text = "DANGER",  .tone = IG_TONE_DANGER });
                        IG_BADGE(&(ig_badge_t){ .text = "MUTED",   .tone = IG_TONE_MUTED });
                    }
                }
            }
            break;
        }

        case 2u: { /* selection */
            app->cw_sel_layout_base = ig_layout_stats(ctx).layout_pass_count;
            IG_CARD(&(ig_card_t){
                .title    = "Selection Controls Playground",
                .subtitle = "Toggle any switch, checkbox, radio, segment, or select option — watch Layout passes delta remain 0.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.85f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_sel_readout, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IG_GRID(&(ig_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                    .gap  = ig_rem(0.90f),
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.65f) }) {
                        IG_CHECKBOX(&(ig_checkbox_t){
                            .label = "Spring Checkbox", .sublabel = "Zero-layout spring checkmark",
                            .checked = app->cw_sel_chk, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IG_TOGGLE_SWITCH(&(ig_switch_t){
                            .label = "Spring Toggle Switch", .sublabel = "144Hz GPU thumb spring",
                            .checked = app->cw_sel_sw, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IG_SELECT(&(ig_select_t){
                            .label = "Theme Preset", .options = k_cw_sel_opts, .count = 4u,
                            .selected = app->cw_sel_drop, .on_change = cw_sel_on_idx, .ud = app,
                        });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                        IG_TEXT("Radio Group", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                        IG_RADIO_GROUP(&(ig_radio_group_t){
                            .options = k_cw_sel_radios, .count = 3u, .selected = app->cw_sel_radio,
                            .horizontal = false, .a11y_label = "Target runtime radio group",
                            .on_change = cw_sel_on_idx, .ud = app,
                        });
                        IG_TEXT("Segmented Control", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_cw_sel_segs, .count = 3u, .active = app->cw_sel_seg,
                            .a11y_label = "Optical mode segmented control",
                            .on_change = cw_sel_on_idx, .ud = app,
                        });
                    }
                }
            }
            break;
        }

        case 3u: { /* sliders */
            IG_CARD(&(ig_card_t){
                .title    = "Synchronized Float Signal Playground",
                .subtitle = "All four controls bind to one single reactive f32 signal for 144Hz lockstep updates.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.85f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.65f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_sl_readout, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                    });
                }

                {
                    ig_node_t pbtns[5];
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                        pbtns[0] = IG_BUTTON(&(ig_btn_t){ .label = "0%",   .a11y_label = "Set shared value to 0 percent",   .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_0,   .ud = app });
                        pbtns[1] = IG_BUTTON(&(ig_btn_t){ .label = "25%",  .a11y_label = "Set shared value to 25 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_25,  .ud = app });
                        pbtns[2] = IG_BUTTON(&(ig_btn_t){ .label = "50%",  .a11y_label = "Set shared value to 50 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_50,  .ud = app });
                        pbtns[3] = IG_BUTTON(&(ig_btn_t){ .label = "75%",  .a11y_label = "Set shared value to 75 percent",  .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_75,  .ud = app });
                        pbtns[4] = IG_BUTTON(&(ig_btn_t){ .label = "100%", .a11y_label = "Set shared value to 100 percent", .variant = IG_BTN_SURFACE, .on_click = cw_sl_set_100, .ud = app });
                    }
                    ig_alloc_t a = ig_alloc_default();
                    cw_sl_presets_rt_t *prt = (cw_sl_presets_rt_t *)ig_mem_calloc(&a, 1u, sizeof(cw_sl_presets_rt_t));
                    if (prt) {
                        prt->app = app;
                        for (int i = 0; i < 5; i++) {
                            prt->btns[i] = pbtns[i];
                            prt->lbls[i] = ig_node_first_child(ctx, pbtns[i]);
                        }
                        ig_on_cleanup(ctx, cw_sl_presets_free, prt);
                        ig_effect_create(ctx, cw_sl_presets_sync, prt);
                    }
                }

                IG_GRID(&(ig_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(14rem, 1fr))",
                    .gap  = ig_rem(1.0f),
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f) }) {
                        IG_SLIDER(&(ig_slider_t){
                            .label = "Horizontal Slider", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                        });
                        IG_PROGRESS_BAR(&(ig_progress_t){
                            .label = "Progress (Accent)", .value = app->cw_sl_val,
                            .tone = IG_TONE_ACCENT, .w = ig_pct(100.0f),
                        });
                        IG_PROGRESS_BAR(&(ig_progress_t){
                            .label = "Progress (Success)", .value = app->cw_sl_val,
                            .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f),
                        });
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(1.25f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_SLIDER_V(&(ig_slider_v_t){
                            .label = "Vertical", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f, .h = ig_rem(8.5f),
                        });
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .align_x = IG_CENTER }) {
                            IG_PROGRESS_RING(&(ig_progress_ring_t){
                                .label = "Vector Ring", .value = app->cw_sl_val,
                                .size_rem = 4.6f, .stroke_px = 5.0f, .tone = IG_TONE_ACCENT,
                            });
                            ig_node_t rlbl = IG_TEXT_BIND(app->cw_sl_ring_lbl, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .monospace = true, .fixed_box = true,
                            });
                            ig_layout_in_t rli = *ig_node_get_layout(ctx, rlbl);
                            rli.min_w = ig_rem(10.5f);
                            ig_node_set_layout(ctx, rlbl, &rli);
                        }
                    }
                }
            }
            break;
        }

        case 4u: { /* text-inputs */
            IG_CARD(&(ig_card_t){
                .title    = "Single-Line TextField (UTF-8 Gap Buffer)",
                .subtitle = "Click anywhere to place the cursor, type, select words, or press Clear.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .doc         = app->cw_tf_doc,
                        .value_sig   = app->cw_tf_val,
                        .placeholder = "Type UTF-8 text here...",
                        .a11y_label  = "Demo single-line text field",
                        .w           = compact ? ig_pct(100.0f) : ig_rem(22.0f),
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Clear", .a11y_label = "Clear text field",
                        .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_tf_on_clear, .ud = app,
                    });
                }
                IG_TEXT_BIND(app->cw_tf_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Multiline C11 Syntax-Highlighted Code Editor",
                .subtitle = "Supports double-click word select, triple-click line select, drag select, clipboard, and coalesced Undo/Redo.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->cw_ed_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_undo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo", .variant = IG_BTN_SURFACE, .on_click = cw_ed_on_redo, .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Copy", .icon = IG_ICON_COPY, .variant = IG_BTN_GHOST, .on_click = cw_ed_on_copy, .ud = app });
                    }
                }
                IG_CODE_EDITOR(&(ig_editor_t){
                    .doc = app->cw_ed_doc, .lang = IG_LANG_C11, .line_numbers = true,
                    .w = ig_pct(100.0f), .h = ig_rem(11.0f), .a11y_label = "Component wiki C11 code editor",
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Shell Command Bar (IG_SHELL_CMD)",
                .subtitle = "Compact terminal strip with built-in shell syntax highlighting, horizontal scroll, and one-click copy feedback.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_SHELL_CMD(&(ig_shell_cmd_t){
                    .cmd             = "igni verify --bin ./bin/igni-site --view default: --fonts 12,16,20",
                    .desc            = "Click the copy icon on the right to copy the command to your clipboard.",
                    .show_copy_toast = true,
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "Selectable Copyable Code Block",
                .subtitle = "Read-only syntax-highlighted block supporting drag selection and Ctrl+C.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                ig_node_t cb_sc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t cbli = *ig_node_get_layout(ctx, cb_sc);
                cbli.scroll_x = true;
                cbli.clip_overflow = true;
                ig_node_set_layout(ctx, cb_sc, &cbli);
                IG_INTO(cb_sc) {
                    ig_build_code_block(ctx,
                        "/* Drag-select any line and press Ctrl+C */\n"
                        "ig_audit_report_t rep;\n"
                        "ig_audit_report_init(&rep, ig_alloc_default());\n"
                        "bool ok = ig_audit_window(ctx, win, &rep);",
                        IG_LANG_C11, "Read-only C11 code block");
                }
            }
            break;
        }

        case 5u: { /* prose */
            IG_CARD(&(ig_card_t){
                .title    = "Live Inline Code-Chip Prose",
                .subtitle = "Backticked tokens render at 88% optical scale with reserved pill insets. Click any linked chip below to inspect its signature.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_PROSE(&(ig_prose_t){
                    .text          = "Allocate per-view state with `ig_scope_alloc()`, coalesce multi-signal writes inside `IG_BATCH()`, "
                                     "and verify zero layout or contrast defects via `ig_audit_window()`. Adjacent `(`, `)`, and `,` punctuation "
                                     "never collides with pill edges at 1.0x, 1.25x, or 1.5x DPI.",
                    .role          = IG_TYPE_BODY,
                    .fg_tok        = IG_TOK_FG_PRIMARY,
                    .resolve_link  = cw_prose_resolve,
                    .on_link_click = cw_prose_on_link,
                    .ud            = app,
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.55f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_prose_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true, .selectable = true,
                    });
                }
            }
            break;
        }

        case 6u: { /* textarea */
            IG_CARD(&(ig_card_t){
                .title    = "Live Multi-Line Soft-Wrapping TextArea",
                .subtitle = "Proportional UTF-8 gap-buffer input growing smoothly from 3 to 6 rows before scrolling. Press Ctrl+Enter to submit.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.65f),
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT_BIND(app->cw_ta_stats, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                        IG_BUTTON(&(ig_btn_t){ .label = "Undo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_undo,  .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Redo",  .variant = IG_BTN_SURFACE, .on_click = cw_ta_on_redo,  .ud = app });
                        IG_BUTTON(&(ig_btn_t){ .label = "Clear", .icon = IG_ICON_CLOSE, .variant = IG_BTN_GHOST, .on_click = cw_ta_on_clear, .ud = app });
                    }
                }
                IG_TEXTAREA(&(ig_textarea_t){
                    .doc        = app->cw_ta_doc,
                    .value_sig  = app->cw_ta_val,
                    .placeholder= "Write notes or review feedback (Ctrl+Enter submits)...",
                    .a11y_label = "Component wiki soft-wrapping text area",
                    .min_rows   = 3u,
                    .max_rows   = 6u,
                    .on_submit  = cw_ta_on_submit,
                    .ud         = app,
                });
            }
            break;
        }

        case 7u: { /* layout-nav */
            static const char *const k_ltabs[3] = { "Overview", "Constraints", "Scroll" };
            static const char *const k_lbc[4]   = { "Workspace", "src", "core", "ig_layout.c" };
            static const char *const k_lchips[6]= { "Flexbox", "Flex-Wrap", "CSS Grid", "rem Units", "Sticky", "Zero-Overflow" };
            const ig_nav_item_t demo_nav_items[3] = {
                { "Overview",    IG_ICON_LAYERS,   "1", NULL, NULL, NULL },
                { "Constraints", IG_ICON_SLIDERS,  "2", NULL, NULL, NULL },
                { "Scroll",      IG_ICON_TERMINAL, "3", NULL, NULL, NULL },
            };

            IG_CARD(&(ig_card_t){
                .title    = "Responsive Nav Menu & Declarative Breakpoints",
                .subtitle = "IG_NAV_MENU renders inline tabs on wide screens and swaps automatically to an accessible Hamburger popover below collapse_rem.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.60f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_NAV_MENU(&(ig_nav_menu_spec_t){
                        .items            = demo_nav_items,
                        .item_count       = 3u,
                        .active_sig       = app->cw_ln_tab,
                        .collapse_rem     = 58.0f,
                        .menu_label       = "Demo navigation menu",
                        .show_active_pill = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                        IG_BADGE(&(ig_badge_t){ .text = "MD+ Visible", .tone = IG_TONE_ACCENT, .show_from_bp = IG_FROM_BP(IG_BP_MD) });
                        IG_BADGE(&(ig_badge_t){ .text = "Compact <= SM", .tone = IG_TONE_SUCCESS, .show_until_bp = IG_UNTIL_BP(IG_BP_SM) });
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Tabs, Breadcrumbs, Chip Flow & Accordions",
                .subtitle = "Click any breadcrumb, tab, wrapping chip, or disclosure header.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_TABS(&(ig_tabs_t){ .labels = k_ltabs, .count = 3u, .active = app->cw_ln_tab, .a11y_label = "Demo tabs" });
                IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = k_lbc, .count = 4u, .on_click = cw_ln_on_bc, .ud = app });
                IG_TEXT_BIND(app->cw_ln_bc_txt, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                IG_TEXT("Wrapping Chip Flow (flex_wrap):", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_CHIP_FLOW(&(ig_chip_flow_t){ .labels = k_lchips, .count = 6u, .active_sig = app->cw_ln_chip });

                IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion #1 — Scope-Owned Body", .badge = "Open", .open = app->cw_ln_acc1 }) {
                    IG_TEXT("Disposing an accordion branch cancels every child event listener automatically.",
                             &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                }
                IG_ACCORDION(&(ig_accordion_t){ .title = "Accordion #2 — Nested Smooth Scroll", .badge = "144Hz", .open = app->cw_ln_acc2 }) {
                    IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .w = ig_pct(100.0f), .h = ig_rem(6.0f), .pad = ig_pad_trbl_rem(0.50f, 1.05f, 0.50f, 0.50f) }) {
                        IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                            for (int k = 1; k <= 8; k++) {
                                char row_s[64];
                                snprintf(row_s, sizeof(row_s), "Scrollable item #%d — 0 layout passes while wheeling", k);
                                IG_TEXT(row_s, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Resizable Split Panes (Horizontal & Vertical)",
                .subtitle = "Drag dividers to resize or double-click any handle to snap back to its default ratio.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Reset Split Ratios", .icon = IG_ICON_LAYERS,
                    .variant = IG_BTN_SURFACE, .on_click = cw_ln_on_reset_splits, .ud = app,
                });
                if (compact) {
                    ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                        .vertical = true, .ratio = app->cw_ln_vsplit,
                        .default_ratio = 0.50f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = ig_pct(100.0f), .h = ig_rem(11.0f), .a11y_label = "Demo vertical split pane",
                    });
                    IG_INTO(vsp.pane_a) {
                        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IG_TEXT("Top Pane (drag divider below)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        }
                    }
                    IG_INTO(vsp.pane_b) {
                        IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IG_TEXT("Bottom Pane (double-click handle to reset)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                } else {
                    ig_split_nodes_t hsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                        .vertical = false, .ratio = app->cw_ln_hsplit,
                        .default_ratio = 0.44f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = ig_pct(100.0f), .h = ig_rem(11.5f), .a11y_label = "Demo horizontal split pane",
                    });
                    IG_INTO(hsp.pane_a) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.30f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                        }) {
                            IG_TEXT("Left Pane (H-Split)", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                            IG_TEXT("Drag the divider horizontally or double-click to reset.", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                    IG_INTO(hsp.pane_b) {
                        ig_split_nodes_t vsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                            .vertical = true, .ratio = app->cw_ln_vsplit,
                            .default_ratio = 0.50f, .min_ratio = 0.28f, .max_ratio = 0.72f,
                            .fill = true, .w = ig_pct(100.0f), .a11y_label = "Demo nested vertical split pane",
                        });
                        IG_INTO(vsp.pane_a) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.65f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                            }) {
                                IG_TEXT("Top-Right Pane (V-Split)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                            }
                        }
                        IG_INTO(vsp.pane_b) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_COL, .fill = true, .pad = ig_pad_rem(0.65f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                            }) {
                                IG_TEXT("Bottom-Right Pane (V-Split)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }
            break;
        }

        case 8u: { /* data-views */
            IG_GRID(&(ig_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "Key-Value Telemetry Rows", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Core WASM",        .value = IG_BENCH_CORE_WASM_PAREN_STR,   .tone = IG_TONE_SUCCESS });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Signal Flush",     .value = IG_BENCH_PAINT_NS_STR " / op",  .tone = IG_TONE_ACCENT });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "100k Virtual List",.value = IG_BENCH_VSCROLL_US_STR,        .tone = IG_TONE_DEFAULT });
                    IG_KV_ROW(&(ig_kv_row_t){ .key = "Idle dGPU VRAM",   .value = "0 MiB",                         .tone = IG_TONE_SUCCESS });
                }
                IG_CARD(&(ig_card_t){ .title = "Vector Sparkline", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                    IG_SPARKLINE(&(ig_sparkline_t){
                        .samples = app->cw_dv_spark_samples, .count = 16u,
                        .version_sig = app->cw_dv_spark_ver, .tone = IG_TONE_ACCENT,
                        .area_fill = true, .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                        .a11y_label = "Live data views vector sparkline",
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Push Live Sample", .icon = IG_ICON_ZAP,
                        .variant = IG_BTN_TINTED, .on_click = cw_dv_on_push_spark, .ud = app,
                    });
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "Sortable Data Table",
                .subtitle = "Click any column header to sort ascending/descending; click a row to select.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                ig_node_set_layout(ctx, tsc, &tli);
                IG_INTO(tsc) {
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(26.0f) } }) {
                        static const ig_table_col_t k_dc[4] = {
                            { "Subsystem", 1.3f, true }, { "Latency", 0.9f, true },
                            { "Memory",    1.0f, true }, { "Status",  0.9f, true },
                        };
                        static const char *const k_dr[4 * 4] = {
                            "Signal Graph",    IG_BENCH_PAINT_NS_STR,   "SoA flat",   "Verified",
                            "Dirty Layout",    IG_BENCH_SUBTREE_MS_STR, IG_BENCH_SUBTREE_VISITS_STR " visits", "Verified",
                            "Virtual List",    IG_BENCH_VSCROLL_US_STR, "O(visible)", "Verified",
                            "Kawase Backdrop", "0.42 ms",                "Pooled RT",  "Verified",
                        };
                        IG_TABLE(&(ig_table_t){
                            .cols = k_dc, .col_count = 4u, .cells = k_dr, .row_count = 4u,
                            .selected_row = app->cw_dv_tbl_sel, .sort_col = app->cw_dv_tbl_sort,
                            .sort_asc = app->cw_dv_tbl_asc, .a11y_label = "Sortable subsystem metrics table",
                        });
                    }
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "100,000-Row Virtualized List",
                .subtitle = "Scroll through 100,000 rows while Igni mounts only the rows currently on screen.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.55f),
            }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_rem(10.5f) } }) {
                    (void)ig_build_vlist(ctx, &(ig_vlist_t){
                        .total_count    = app->cw_dv_vlist_total,
                        .selected_index = app->cw_dv_vlist_sel,
                        .row_height_rem = 2.0f,
                        .overscan       = 3u,
                        .fill           = true,
                        .w              = ig_pct(100.0f),
                        .a11y_label     = "100,000-row virtualized demo list",
                        .key_fn         = cw_dv_vlist_key,
                        .mount_row      = cw_dv_vlist_mount_row,
                        .ud             = app,
                    });
                }
            }

            IG_GRID(&(ig_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_CARD(&(ig_card_t){ .title = "Collapsible Tree View", .elev = IG_ELEV_1, .gap = ig_rem(0.50f) }) {
                    IG_TREE(&(ig_tree_t){
                        .items = app->cw_dv_tree_items, .count = 7u,
                        .selected_id = app->cw_dv_tree_sel, .h = ig_rem(10.0f),
                        .w = ig_pct(100.0f), .a11y_label = "Component wiki collapsible tree",
                    });
                }
                IG_CARD(&(ig_card_t){ .title = "Drag-and-Drop Reorder List", .elev = IG_ELEV_1, .gap = ig_rem(0.50f) }) {
                    IG_DND_LIST(&(ig_dnd_list_t){
                        .items = app->cw_dv_dnd_items, .count = 4u,
                        .w = ig_pct(100.0f), .a11y_label = "Drag and drop reorder demo list",
                        .on_reorder = cw_dv_on_dnd, .ud = app,
                    });
                }
            }
            break;
        }

        case 9u: /* overlays-nav */
        default: {
            IG_CARD(&(ig_card_t){
                .title    = "Live Overlay & Universal Navigation Triggers",
                .subtitle = "Trigger every frosted overlay, cascading menu, toast, tooltip, and keyboard nav overlay directly below.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.80f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .pad = ig_pad_xy_rem(0.85f, 0.60f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    IG_TEXT_BIND(app->cw_ov_status, &(ig_text_t){ .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                }

                IG_TEXT("Layered Surfaces & Menus:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Open Modal", .a11y_label = "Open Frosted Modal",
                        .icon = IG_ICON_WINDOW, .variant = IG_BTN_SOLID,
                        .on_click = cw_ov_modal_open, .ud = app,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Side Drawer", .a11y_label = "Toggle Side Drawer",
                        .icon = IG_ICON_LAYERS, .variant = IG_BTN_TINTED,
                        .on_click = cw_ov_drawer_tog, .ud = app,
                    });
                    app->cw_ov_pop_anchor = IG_BUTTON(&(ig_btn_t){
                        .label = "Open Popover", .a11y_label = "Toggle Anchored Popover",
                        .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SURFACE,
                        .on_click = cw_ov_popover_tog, .ud = app,
                    });
                    app->cw_ov_menu_anchor = IG_BUTTON(&(ig_btn_t){
                        .label = "Context Menu", .a11y_label = "Open Cascading Context Menu",
                        .icon = IG_ICON_MENU, .variant = IG_BTN_OUTLINE,
                        .on_click = cw_ov_cmenu_open, .ud = app,
                    });
                }

                IG_TEXT("Toasts, Tooltips & Universal DevTools:", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .wrap = true }) {
                    ig_node_t tip_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Hover Tooltip", .a11y_label = "Hover for viewport-clamped tooltip",
                        .icon = IG_ICON_EYE, .variant = IG_BTN_SURFACE,
                        .on_click = cw_ov_toast_ok, .ud = app,
                    });
                    if (app->tooltips) {
                        ig_tooltip_attach(app->tooltips, tip_btn, "Viewport-clamped tooltip (stays inside margins at any DPI)");
                    }
                    IG_BUTTON(&(ig_btn_t){ .label = "Success Toast", .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,   .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Warn Toast",    .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_warn, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Palette" : "Command Palette (Ctrl+K)", .a11y_label = "Open Command Palette", .icon = IG_ICON_SEARCH, .variant = IG_BTN_TINTED,  .on_click = cw_ov_palette,   .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Hints"   : "Vimium Hints (Ctrl+J)",    .a11y_label = "Toggle Vimium Hints",  .icon = IG_ICON_ZAP,    .variant = IG_BTN_OUTLINE, .on_click = cw_ov_hints,     .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = compact ? "Inspect" : "Inspector (Ctrl+Shift+I)", .a11y_label = "Toggle Element Inspector", .icon = IG_ICON_EYE, .variant = IG_BTN_OUTLINE, .on_click = cw_ov_inspector, .ud = app });
                }
            }

            IG_MODAL(&(ig_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = app->cw_ov_modal }) {
                IG_TEXT("Tab cycles strictly inside this frosted dialog. Press Escape or click Close Modal to restore focus.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Close Modal", .variant = IG_BTN_SOLID, .on_click = cw_ov_modal_close, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Push Toast",  .variant = IG_BTN_SURFACE, .on_click = cw_ov_toast_ok,  .ud = app });
                }
            }
            IG_DRAWER(&(ig_drawer_t){ .title = "Slide-In Frosted Drawer", .open = app->cw_ov_drawer }) {
                IG_TEXT("Contextual side drawer with Dual Kawase blur, scrim dismiss, and Escape close.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Drawer", .variant = IG_BTN_SURFACE, .on_click = cw_ov_drawer_tog, .ud = app });
            }
            IG_POPOVER(&(ig_popover_t){ .anchor = app->cw_ov_pop_anchor, .open = app->cw_ov_popover, .a11y_label = "Anchored demo popover" }) {
                IG_TEXT("Anchored popover automatically flips near window edges. Tab through actions or past the last button to continue.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Push Toast", .a11y_label = "Push Popover Toast", .variant = IG_BTN_TINTED, .on_click = cw_ov_toast_ok, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Close Popover", .variant = IG_BTN_GHOST, .on_click = cw_ov_popover_tog, .ud = app });
                }
            }
            break;
        }

        case 10u: { /* shader-canvas: Pre-Compiled Single-Source SHADER_CANVAS (0 GLSL Editor) */
            static const char *const k_sh_modes[3] = { "Spectrum", "Waveform", "Radial" };
            ig_shader_t sh = site_music_viz_register(ctx);
            cw_sh_rt_t *srt = (cw_sh_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sh_rt_t));
            if (srt) {
                srt->app         = app;
                srt->layout_base = ig_layout_stats(ctx).layout_pass_count;
                site_viz_init_frozen_pose(&srt->sim, 0, ig_sig_get_f32(ctx, app->cw_sh_intensity));
            }

            IG_CARD(&(ig_card_t){
                .title    = "Live Pre-Compiled Shader Canvas",
                .subtitle = "Single-source GLSL 450 compiled at build time into SPIR-V, WebGPU WGSL, and WebGL2 via igni shader compile. Click the canvas or toggle Play/Pause and sliders to update u_params with 0 layout passes.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.75f, 0.50f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    ig_node_t st_host = ig_builder_parent(ctx);
                    ig_node_t *st_ud = (ig_node_t *)ig_scope_alloc(ctx, sizeof(ig_node_t));
                    if (st_ud) {
                        *st_ud = st_host;
                        ig_effect_create(ctx, cw_recessed_bg_sync, st_ud);
                    }
                    IG_TEXT_BIND(app->cw_sh_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.60f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_sh_modes, .count = 3u, .active = app->cw_sh_mode,
                        .a11y_label = "Shader Canvas visualizer mode",
                    });
                    IG_BOX(&(ig_box_t){ .layout = { .w = ig_rem(11.2f), .no_shrink = true } }) {
                        IG_TOGGLE_SWITCH(&(ig_switch_t){
                            .label = "Play / Pause",
                            .checked = app->cw_sh_playing,
                        });
                    }
                }

                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(compact ? 11.5f : 14.0f), .clip_overflow = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_1 },
                }) {
                    float init_p[IG_SHADER_MAX_PARAMS];
                    site_viz_pack_params(srt ? &srt->sim : NULL,
                                         ig_sig_get_i32(ctx, app->cw_sh_mode), true,
                                         0.50f, ig_sig_get_f32(ctx, app->cw_sh_intensity),
                                         false, ig_rgba(0, 0, 0, 0), 0.96f, 0.22f, init_p);
                    ig_node_t cv = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                        .shader              = sh,
                        .w                   = ig_pct(100.0f),
                        .h                   = ig_pct(100.0f),
                        .radius_rem          = 0.65f,
                        .animate_sig         = app->cw_sh_playing,
                        .on_frame            = cw_sh_on_frame,
                        .on_frame_ud         = srt,
                        .initial_params      = init_p,
                        .initial_param_count = IG_SHADER_MAX_PARAMS,
                        .a11y_label          = "Live GPU Shader Canvas preview (click to cycle Spectrum, Waveform, Radial)",
                        .on_click            = cw_sh_on_cycle,
                        .on_click_ud         = app,
                    });
                    if (srt) {
                        srt->canvas = cv;
                        (void)ig_effect_create(ctx, cw_sh_sync_effect, srt);
                    }
                }

                IG_GRID(&(ig_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(11.5rem, 1fr))",
                    .gap  = ig_rem(0.85f),
                }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Speed", .value = app->cw_sh_speed,
                        .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Frequency", .value = app->cw_sh_freq,
                        .min_val = 0.50f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Glow", .value = app->cw_sh_intensity,
                        .min_val = 0.40f, .max_val = 1.60f, .step = 0.05f,
                    });
                }
            }
            break;
        }

        case 11u: { /* shader-playground: Live Editable GLSL 450 Shader Playground (Chunk-Local WASM) */
            ig_sig_t freq_sig = ig_sig_f32(ctx, 2.20f);
            ig_sig_t glow_sig = ig_sig_f32(ctx, 1.05f);

            /* Enable adaptive DRS for full-viewport shaders while on this page (1.0x on fast GPUs,
             * automatic step-down on low-CU iGPUs so live preview stays smooth; restored on exit). */
            ig_shader_set_dynamic_scale(ctx, true, 60.0f, 0.50f);
            ig_on_cleanup(ctx, cw_shader_drs_cleanup, ctx);

            IG_CARD(&(ig_card_t){
                .title    = "Live GLSL 450 Shader Playground",
                .subtitle = "Edit single-source GLSL 450 and press Compile & Run (or Ctrl+Enter). Compiles in-memory to WebGPU WGSL & WebGL2 in WASM and to SPIR-V via glslc natively; sliders update u_params[0].xyz with 0 layout passes.",
                .elev     = IG_ELEV_2,
                .gap      = ig_rem(0.75f),
            }) {
                (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                    .title        = "Stonebreak Energy Waves (GLSL 450)",
                    .shader_name  = "site.cw.shader_playground",
                    .initial_src  = k_cw_shader_playground_glsl,
                    .animate_sig  = app->cw_pg_playing,
                    .param_sigs   = { app->cw_pg_speed, freq_sig, glow_sig },
                    .param_count  = 3u,
                    .frameless    = true,
                    .auto_compile = true,
                    .w            = ig_pct(100.0f),
                    .radius_rem   = 0.65f,
                    .a11y_label   = "Live GLSL 450 shader playground",
                });

                IG_GRID(&(ig_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(11.5rem, 1fr))",
                    .gap  = ig_rem(0.85f),
                }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Speed", .value = app->cw_pg_speed,
                        .min_val = 0.25f, .max_val = 2.50f, .step = 0.05f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Frequency", .value = freq_sig,
                        .min_val = 1.00f, .max_val = 5.00f, .step = 0.10f,
                    });
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Glow", .value = glow_sig,
                        .min_val = 0.30f, .max_val = 1.80f, .step = 0.05f,
                    });
                }
            }
            break;
        }
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  contract_grid;
} cw_page_bp_rt_t;

static void cw_page_bp_effect(ig_ctx_t *ctx, void *ud) {
    cw_page_bp_rt_t *rt = (cw_page_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_node_is_alive(ctx, rt->contract_grid)) return;
    bool compact = (ig_node_breakpoint(ctx, rt->contract_grid) <= IG_BP_SM);
    ig_layout_in_t gli = *ig_node_get_layout(ctx, rt->contract_grid);
    ig_grid_parse_tracks(compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                          gli.grid_cols, &gli.grid_col_count, &gli.grid_auto_fit, &gli.grid_auto_fit_track);
    ig_node_set_layout(ctx, rt->contract_grid, &gli);
}

typedef struct {
    site_app_t *app;
    ig_node_t  btn;
} cw_cat_btn_rt_t;

static void cw_cat_btn_sync(ig_ctx_t *ctx, void *ud) {
    cw_cat_btn_rt_t *rt = (cw_cat_btn_rt_t *)ud;
    if (!rt || !rt->app || !ig_node_is_alive(ctx, rt->btn)) return;
    bool open = ig_sig_get_bool(ctx, rt->app->comp_sidebar_sig);
    ig_node_set_display(ctx, rt->btn, open ? IG_DISPLAY_NONE : IG_DISPLAY_FLEX);
}

/* ── Mount One Component Wiki Page (Header + Playground + C11 Snippet + API Table + WCAG Contract + Prev/Next) ── */
static void cw_mount_page_content(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx_i = ig_sig_get_i32(ctx, app->comp_idx_sig);
    uint32_t idx = (idx_i >= 0 && (uint32_t)idx_i < SITE_COMP_COUNT) ? (uint32_t)idx_i : 0u;
    const site_comp_page_t *pg = site_get_comp_page(idx);
    bool compact = (ig_node_breakpoint(ctx, parent) <= IG_BP_SM);
    ig_node_t contract_grid = IG_NODE_NULL;
    ig_node_t cat_btn = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? ig_pad_trbl_rem(0.75f, 0.45f, 1.5f, 0.45f)
                           : ig_pad_trbl_rem(0.25f, 1.25f, 2.0f, 1.25f),
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(1.00f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.95f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(68.0f) },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* Breadcrumbs + Sidebar Toggle (shown only when sidebar is collapsed) */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                        const char *bc[3] = { "Igni", "Components", pg->category };
                        IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = cw_on_bc_click, .ud = app });
                        cat_btn = IG_BUTTON(&(ig_btn_t){
                            .label = "Catalog", .a11y_label = "Toggle component wiki sidebar",
                            .icon = IG_ICON_MENU, .variant = IG_BTN_GHOST,
                            .on_click = cw_on_toggle_sidebar, .ud = app,
                        });
                    }

                    /* Title & Subtitle (crisp lead hierarchy, zero duplicate eyebrow) */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                        ig_node_t h1 = IG_TEXT(pg->title, &(ig_text_t){ .role = IG_TYPE_H1, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, h1, 1u);
                        IG_TEXT(pg->subtitle, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,   .wrap = true, .selectable = true });
                        IG_TEXT(pg->overview, &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* Live Interactive Playground / Searchable Catalog */
                    cw_mount_playground(ctx, app, idx, compact);

                    /* Copyable Syntax-Highlighted Pure-C11 Usage Snippet */
                    site_build_code_card(ctx, app, pg->code_title, pg->code_snippet);

                    /* Structured API Options Table (on detail pages) */
                    if (pg->props && pg->prop_count > 0u) {
                        IG_CARD(&(ig_card_t){
                            .title    = "Pure-C11 API Options",
                            .subtitle = "Designated-initializer struct fields — zero magic strings, checked at compile time.",
                            .elev     = IG_ELEV_1,
                            .gap      = ig_rem(0.60f),
                        }) {
                            const char *cells[48];
                            uint32_t rc = pg->prop_count > 12u ? 12u : pg->prop_count;
                            for (uint32_t r = 0u; r < rc; r++) {
                                cells[r * 4u + 0u] = pg->props[r].name;
                                cells[r * 4u + 1u] = pg->props[r].type;
                                cells[r * 4u + 2u] = pg->props[r].def_val;
                                cells[r * 4u + 3u] = pg->props[r].desc;
                            }
                            static const ig_table_col_t k_ac[4] = {
                                { "Field",       1.0f, false },
                                { "C11 Type",    1.15f, false },
                                { "Default",     0.95f, false },
                                { "Description", 2.10f, false },
                            };
                            ig_node_t tsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                            ig_layout_in_t tli = *ig_node_get_layout(ctx, tsc);
                            tli.scroll_x = true; tli.clip_overflow = true;
                            ig_node_set_layout(ctx, tsc, &tli);
                            IG_INTO(tsc) {
                                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(38.0f) } }) {
                                    IG_TABLE(&(ig_table_t){
                                        .cols = k_ac, .col_count = 4u, .cells = cells, .row_count = rc,
                                        .a11y_label = "Component API options table",
                                    });
                                }
                            }
                        }
                    }

                    /* Keyboard & WCAG 2.2 AA+ Contract */
                    IG_GRID(&(ig_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                        .gap  = ig_rem(0.85f),
                    }) {
                        contract_grid = ig_builder_parent(ctx);
                        IG_CARD(&(ig_card_t){ .title = "Keyboard Contract", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                            IG_TEXT(pg->kb_contract, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                        IG_CARD(&(ig_card_t){ .title = "WCAG 2.2 AA+ Contract", .elev = IG_ELEV_1, .gap = ig_rem(0.45f) }) {
                            IG_TEXT(pg->wcag_contract, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                    }

                    /* Prev / Next Component Page Footer */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_x = IG_SPACE_BETWEEN, .wrap = true, .w = ig_pct(100.0f) }) {
                        if (idx > 0u) {
                            const site_comp_page_t *prev_pg = site_get_comp_page(idx - 1u);
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Previous" : prev_pg->short_label, .a11y_label = "Previous component page",
                                .icon = IG_ICON_CHEVRON_LEFT, .variant = IG_BTN_SURFACE,
                                .on_click = cw_on_prev, .ud = app,
                            });
                        } else {
                            IG_SPACER();
                        }
                        if (idx + 1u < SITE_COMP_COUNT) {
                            const site_comp_page_t *next_pg = site_get_comp_page(idx + 1u);
                            IG_BUTTON(&(ig_btn_t){
                                .label = compact ? "Next" : next_pg->short_label, .a11y_label = "Next component page",
                                .icon = IG_ICON_CHEVRON_RIGHT, .variant = IG_BTN_TINTED,
                                .on_click = cw_on_next, .ud = app,
                            });
                        }
                    }
                }
            }
        }
    }
    cw_page_bp_rt_t *bprt = (cw_page_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_page_bp_rt_t));
    if (bprt) {
        bprt->app           = app;
        bprt->contract_grid = contract_grid;
        (void)ig_effect_create(ctx, cw_page_bp_effect, bprt);
    }
    cw_cat_btn_rt_t *crt = (cw_cat_btn_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_cat_btn_rt_t));
    if (crt) {
        crt->app = app;
        crt->btn = cat_btn;
        (void)ig_effect_create(ctx, cw_cat_btn_sync, crt);
    }
}

static void cw_on_select_page_key(ig_ev_t *ev, void *ud) {
    if (!ev || (ev->key != IG_KEY_ENTER && ev->key != IG_KEY_SPACE)) return;
    ev->stop_propagation = true;
    ev->prevent_default  = true;
    cw_on_select_page(ev, ud);
}

/* ── Left Categorized Sidebar with Live Search Filter ── */
typedef struct {
    site_app_t *app;
    ig_node_t   host;
    ig_node_t   sb_scroll;
    ig_scope_t  parent_scope;
    ig_scope_t  child_scope;
    int32_t     last_scrolled_idx;
} cw_sb_list_rt_t;

static void cw_sb_on_active_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ud;
    if (!ctx || !rt || !rt->app || rect.h <= 1.0f) return;
    int32_t active = ig_sig_get_i32(ctx, rt->app->comp_idx_sig);
    if (active == rt->last_scrolled_idx) return;
    if (!ig_node_is_alive(ctx, rt->sb_scroll)) return;
    ig_rect_t sr = ig_node_rect(ctx, rt->sb_scroll);
    if (sr.h <= 1.0f) return;
    (void)ig_node_scroll_into_view(ctx, node, NULL);
    rt->last_scrolled_idx = active;
}

static void cw_sidebar_list_sync(ig_ctx_t *ctx, void *ud) {
    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ud;
    site_app_t *app = rt->app;
    int32_t active = ig_sig_get_i32(ctx, app->comp_idx_sig);
    const char *q  = ig_sig_get_str(ctx, app->cw_search_sig);
    if (!ig_node_is_alive(ctx, rt->host)) return;

    IG_UNTRACK(ctx) {
        if (!ig_scope_is_null(rt->child_scope)) {
            ig_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IG_SCOPE_NULL;
        }
        rt->child_scope = ig_scope_create(ctx, rt->parent_scope);
        ig_scope_push(ctx, rt->child_scope);

        IG_MOUNT(ctx, rt->host) {
            const char *prev_cat = NULL;
            uint32_t shown = 0u;
            for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
                const site_comp_page_t *pg = site_get_comp_page(i);
                if (q && q[0] != '\0' && i > 0u) {
                    if (!site_str_icontains(pg->title, q) &&
                        !site_str_icontains(pg->short_label, q) &&
                        !site_str_icontains(pg->category, q) &&
                        !site_str_icontains(pg->subtitle, q)) {
                        continue;
                    }
                }
                shown++;
                g_cw_nav_uds[i].app = app;
                g_cw_nav_uds[i].page_idx = i;

                if (!prev_cat || strcmp(prev_cat, pg->category) != 0) {
                    prev_cat = pg->category;
                    IG_BOX(&(ig_box_t){ .layout = { .pad = ig_pad_trbl_rem(0.50f, 0.20f, 0.14f, 0.30f) } }) {
                        IG_TEXT(pg->category, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true });
                    }
                }
                bool sel = ((int32_t)i == active);
                ig_node_t b = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .gap = ig_rem(0.35f),
                                .pad = ig_pad_trbl_rem(0.36f, 0.50f, 0.36f, 0.28f),
                                .w = ig_pct(100.0f), .min_h = ig_rem(2.15f),
                                .cursor = IG_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_NONE,
                                .border_tok = IG_TOK_NONE, .border_w = 0.0f,
                                .radius_rem = 0.38f },
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = pg->title,
                });
                ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
                ig_a11y_set_states(ctx, b, IG_A11Y_STATE_SELECTED, sel);
                IG_INTO(b) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .w = ig_grow(1.0f) }) {
                        ig_node_t bar = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_px(2.0f), .h = ig_rem(1.10f), .no_shrink = true },
                            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.10f },
                        });
                        ig_node_set_opacity(ctx, bar, sel ? 1.0f : 0.0f);
                        ig_node_set_pointer_events(ctx, bar, IG_PE_NONE);
                        IG_TEXT(pg->short_label, &(ig_text_t){
                            .role = IG_TYPE_SMALL,
                            .fg_tok = sel ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                        });
                    }
                    if (sel) {
                        ig_node_t chv = IG_ICON(IG_ICON_CHEVRON_RIGHT, &(ig_icon_spec_t){
                            .size_rem = 0.80f, .fg_tok = IG_TOK_ACCENT_FG,
                        });
                        ig_node_set_pointer_events(ctx, chv, IG_PE_NONE);
                    }
                }
                ig_node_on(ctx, b, IG_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[i]);
                ig_node_on(ctx, b, IG_EV_KEY_DOWN, false, cw_on_select_page_key, &g_cw_nav_uds[i]);
                if (sel) {
                    ig_node_on_layout(ctx, b, cw_sb_on_active_layout, rt);
                }
            }
            if (shown == 0u) {
                IG_TEXT("No matching pages", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
            }
        }
        ig_scope_pop(ctx);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  sb_wrap;
    ig_node_t  sb_box;
    ig_node_t  sb_scroll;
} cw_sb_bp_rt_t;

static void cw_sb_bp_effect(ig_ctx_t *ctx, void *ud) {
    cw_sb_bp_rt_t *rt = (cw_sb_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool narrow = (ig_node_breakpoint(ctx, rt->sb_box) <= IG_BP_MD);
    if (ig_node_is_alive(ctx, rt->sb_wrap)) {
        ig_layout_in_t wli = *ig_node_get_layout(ctx, rt->sb_wrap);
        wli.dir    = IG_DIR_COL;
        wli.width  = narrow ? ig_pct(100.0f) : ig_auto();
        wli.height = narrow ? ig_auto() : ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->sb_wrap, &wli);
    }
    if (ig_node_is_alive(ctx, rt->sb_box)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->sb_box);
        li.width  = narrow ? ig_pct(100.0f) : ig_rem(16.0f);
        li.height = narrow ? ig_auto() : ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->sb_box, &li);
    }
    if (ig_node_is_alive(ctx, rt->sb_scroll)) {
        ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_scroll);
        sli.height    = narrow ? ig_rem(11.0f) : ig_grow(1.0f);
        sli.flex_grow = narrow ? 0.0f : 1.0f;
        ig_node_set_layout(ctx, rt->sb_scroll, &sli);
    }
}

static void cw_mount_sidebar(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool narrow = (ig_node_breakpoint(ctx, parent) <= IG_BP_MD);
    ig_node_t sb_wrap = IG_NODE_NULL;
    ig_node_t sb_box = IG_NODE_NULL;
    ig_node_t sb_scroll = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL,
                        .w = narrow ? ig_pct(100.0f) : ig_auto(),
                        .h = narrow ? ig_auto() : ig_pct(100.0f),
                        .pad = narrow ? ig_pad_xy_rem(0.55f, 0.55f) : ig_pad_rem(0.0f) },
        }) {
            sb_wrap = ig_builder_parent(ctx);
            /* Floating Frosted Rounded Card Sidebar (1:1 Stonebreak Core) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL,
                            .w = narrow ? ig_pct(100.0f) : ig_rem(16.0f),
                            .h = narrow ? ig_auto() : ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.90f), .gap = ig_rem(0.45f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Component Wiki Navigation",
            }) {
                sb_box = ig_builder_parent(ctx);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .w = ig_pct(100.0f), .no_shrink = true },
                }) {
                    IG_TEXT("COMPONENTS (" IG_BENCH_COMPONENT_COUNT_STR ")", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                    });
                    ig_node_t cbtn = IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_CHEVRON_LEFT, .a11y_label = "Collapse component wiki sidebar",
                        .variant = IG_BTN_GHOST, .on_click = cw_on_toggle_sidebar, .ud = app,
                    });
                    ig_node_t cic = ig_node_first_child(ctx, cbtn);
                    if (ig_node_is_alive(ctx, cic)) {
                        ig_node_set_icon(ctx, cic, IG_ICON_CHEVRON_LEFT, 0.85f, IG_TOK_FG_TERTIARY, ig_rgba(0, 0, 0, 0));
                    }
                    ig_layout_in_t cli = *ig_node_get_layout(ctx, cbtn);
                    cli.pad   = ig_pad_rem(0.24f);
                    cli.min_w = ig_rem(2.05f);
                    cli.min_h = ig_rem(2.05f);
                    cli.flex_shrink = 0.0f;
                    ig_node_set_layout(ctx, cbtn, &cli);
                    ig_style_t cst = *ig_node_get_style(ctx, cbtn);
                    cst.radius = ig_radii_all(99.0f);
                    ig_node_set_style(ctx, cbtn, &cst);
                }
                IG_TEXTFIELD(&(ig_textfield_t){
                    .doc         = app->cw_search_doc,
                    .value_sig   = app->cw_search_sig,
                    .placeholder = "Filter...",
                    .a11y_label  = "Filter component sidebar",
                    .w           = ig_pct(100.0f),
                });
                IG_SCROLL(&(ig_scroll_t){
                    .scroll_y = true, .fill = !narrow, .w = ig_pct(100.0f),
                    .h = narrow ? ig_rem(11.0f) : ig_grow(1.0f),
                    .pad = ig_pad_trbl_rem(0.20f, 0.50f, 0.25f, 0.0f),
                }) {
                    sb_scroll = ig_builder_parent(ctx);
                    ig_node_t list_col = ig_build_col(ctx, &(ig_col_t){ .gap = ig_rem(0.20f), .w = ig_pct(100.0f) });
                    cw_sb_list_rt_t *rt = (cw_sb_list_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sb_list_rt_t));
                    if (rt) {
                        rt->app               = app;
                        rt->host              = list_col;
                        rt->sb_scroll         = sb_scroll;
                        rt->parent_scope      = ig_scope_current(ctx);
                        rt->last_scrolled_idx = -1;
                        ig_effect_create(ctx, cw_sidebar_list_sync, rt);
                    }
                }
            }
        }
    }
    cw_sb_bp_rt_t *sbrt = (cw_sb_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_sb_bp_rt_t));
    if (sbrt) {
        sbrt->app       = app;
        sbrt->sb_wrap   = sb_wrap;
        sbrt->sb_box    = sb_box;
        sbrt->sb_scroll = sb_scroll;
        (void)ig_effect_create(ctx, cw_sb_bp_effect, sbrt);
    }
}

typedef struct {
    site_app_t *app;
    ig_node_t  outer;
    ig_node_t  sb_host;
    bool        was_narrow;
} cw_resize_rt_t;

static void cw_resize_effect(ig_ctx_t *ctx, void *ud) {
    cw_resize_rt_t *rt = (cw_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool narrow = (ig_node_breakpoint(ctx, rt->outer) <= IG_BP_MD);
    if (narrow == rt->was_narrow) return;
    rt->was_narrow = narrow;
    IG_UNTRACK(ctx) {
        if (ig_node_is_alive(ctx, rt->outer)) {
            ig_layout_in_t oli = *ig_node_get_layout(ctx, rt->outer);
            oli.dir   = narrow ? IG_DIR_COL : IG_DIR_ROW;
            oli.pad   = narrow ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f);
            oli.gap_x = narrow ? ig_rem(0.0f) : ig_rem(1.75f);
            ig_node_set_layout(ctx, rt->outer, &oli);
        }
        if (ig_node_is_alive(ctx, rt->sb_host)) {
            ig_layout_in_t sli = *ig_node_get_layout(ctx, rt->sb_host);
            sli.height = narrow ? ig_auto() : ig_pct(100.0f);
            ig_node_set_layout(ctx, rt->sb_host, &sli);
        }
        ig_sig_set_bool(ctx, rt->app->comp_sidebar_sig, !narrow);
    }
}

static void components_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->components_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->cw_search_doc = ig_doc_create(ctx, "");
    app->cw_search_sig = ig_sig_str(ctx, "");
    app->cw_cat_filter = ig_sig_i32(ctx, 0);

    app->cw_btn_variant  = ig_sig_i32(ctx, 0);
    app->cw_btn_disabled = ig_sig_bool(ctx, false);
    app->cw_btn_icon     = ig_sig_bool(ctx, true);
    app->cw_btn_clicks   = ig_sig_i32(ctx, 0);
    app->cw_btn_status   = ig_memo_str(ctx, cw_btn_compute_status, app);

    app->cw_sel_chk     = ig_sig_bool(ctx, true);
    app->cw_sel_sw      = ig_sig_bool(ctx, true);
    app->cw_sel_radio   = ig_sig_i32(ctx, 0);
    app->cw_sel_seg     = ig_sig_i32(ctx, 0);
    app->cw_sel_drop    = ig_sig_i32(ctx, 0);
    app->cw_sel_ops     = ig_sig_i32(ctx, 0);
    app->cw_sel_readout = ig_memo_str(ctx, cw_sel_compute_readout, app);

    app->cw_sl_val      = ig_sig_f32(ctx, 0.68f);
    app->cw_sl_readout  = ig_memo_str(ctx, cw_sl_compute_readout, app);
    app->cw_sl_ring_lbl = ig_memo_str(ctx, cw_sl_compute_ring_lbl, app);

    app->cw_tf_doc   = ig_doc_create(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_val   = ig_sig_str(ctx, "Igni " IGNI_VERSION_TAG " — Pure ISO C11");
    app->cw_tf_stats = ig_memo_str(ctx, cw_tf_compute_stats, app);
    app->cw_ed_doc   = ig_doc_create(ctx,
        "/* Live Component Wiki C11 Editor (ig_doc_t) */\n"
        "#include <igni/igni.h>\n"
        "\n"
        "static void mount_badge(ig_ctx_t *ctx, ig_node_t root) {\n"
        "    IG_MOUNT(ctx, root) {\n"
        "        IG_BADGE(&(ig_badge_t){ .text = \"Zero UAF\", .tone = IG_TONE_SUCCESS });\n"
        "    }\n"
        "}\n");
    app->cw_ed_stats = ig_memo_str(ctx, cw_ed_compute_stats, app);

    app->cw_prose_status = ig_sig_str(ctx, "Click any highlighted inline code chip above to inspect its signature.");
    app->cw_ta_doc       = ig_doc_create(ctx,
        "IG_TEXTAREA soft-wraps proportional UTF-8 text cleanly across 310px mobile tiles and wide desktop panels.\n"
        "Edit here, try Ctrl+Z / Ctrl+Y undo/redo, or press Ctrl+Enter to submit.");
    app->cw_ta_val       = ig_sig_str(ctx, "");
    app->cw_ta_stats     = ig_memo_str(ctx, cw_ta_compute_stats, app);

    app->cw_ln_tab    = ig_sig_i32(ctx, 0);
    app->cw_ln_chip   = ig_sig_i32(ctx, 0);
    app->cw_ln_acc1   = ig_sig_bool(ctx, true);
    app->cw_ln_acc2   = ig_sig_bool(ctx, false);
    app->cw_ln_hsplit = ig_sig_f32(ctx, 0.44f);
    app->cw_ln_vsplit = ig_sig_f32(ctx, 0.50f);
    app->cw_ln_bc_txt = ig_sig_str(ctx, "Click any breadcrumb segment above to inspect its callback.");

    app->cw_dv_tbl_sel     = ig_sig_i32(ctx, 0);
    app->cw_dv_tbl_sort    = ig_sig_i32(ctx, -1);
    app->cw_dv_tbl_asc     = ig_sig_bool(ctx, true);
    app->cw_dv_spark_ver   = ig_sig_i32(ctx, 1);
    static const float k_dv_sp[16] = { 28, 34, 31, 42, 48, 39, 52, 46, 55, 61, 53, 58, 64, 59, 66, 62 };
    memcpy(app->cw_dv_spark_samples, k_dv_sp, sizeof(k_dv_sp));
    app->cw_dv_vlist_total = ig_sig_i32(ctx, 100000);
    app->cw_dv_vlist_sel   = ig_sig_i32(ctx, 0);
    app->cw_dv_tree_sel    = ig_sig_i32(ctx, 3);
    app->cw_dv_tree_items[0] = (ig_tree_item_t){ 1u, 0u, "components",    IG_BENCH_COMPONENT_COUNT_STR, IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[1] = (ig_tree_item_t){ 2u, 1u, "controls",      "8",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[2] = (ig_tree_item_t){ 3u, 2u, "button.c",      "WCAG", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[3] = (ig_tree_item_t){ 4u, 2u, "slider.c",      "144Hz",IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[4] = (ig_tree_item_t){ 5u, 1u, "overlays",      "9",    IG_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[5] = (ig_tree_item_t){ 6u, 5u, "modal.c",       "Trap", IG_ICON_CODE,   false, false };
    app->cw_dv_tree_items[6] = (ig_tree_item_t){ 7u, 5u, "palette.c",     "CtrlK",IG_ICON_CODE,   false, false };
    app->cw_dv_dnd_items[0] = "1. Static Lint Gate";
    app->cw_dv_dnd_items[1] = "2. ASan + UBSan Suite";
    app->cw_dv_dnd_items[2] = "3. " IG_BENCH_MATRIX_CASES_STR "x Overflow Matrix";
    app->cw_dv_dnd_items[3] = "4. Vulkan 4x MSAA Diff";

    app->cw_ov_modal   = ig_sig_bool(ctx, false);
    app->cw_ov_drawer  = ig_sig_bool(ctx, false);
    app->cw_ov_popover = ig_sig_bool(ctx, false);
    app->cw_ov_status  = ig_sig_str(ctx, "Ready - click any overlay trigger below (Escape dismisses active overlay).");

    app->cw_sh_mode      = ig_sig_i32(ctx, 0);
    app->cw_sh_playing   = ig_sig_bool(ctx, false);
    app->cw_sh_intensity = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_speed     = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_freq      = ig_sig_f32(ctx, 1.0f);
    app->cw_sh_status    = ig_sig_str(ctx, "Mode: Spectrum  |  Paused (0% idle CPU)  |  Layout passes delta: 0");

    app->cw_pg_playing   = ig_sig_bool(ctx, false);
    app->cw_pg_speed     = ig_sig_f32(ctx, 1.0f);

    ig_scope_pop(ctx);
    app->components_inited = true;
}

static void components_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    components_ensure_init(ctx, app);
    ig_bp_t bp = ig_node_breakpoint(ctx, parent);
    bool narrow = (bp <= IG_BP_MD); /* < 48rem stacked responsive layout */
    ig_sig_set_bool(ctx, app->comp_sidebar_sig, !narrow);

    ig_node_t outer = IG_NODE_NULL;
    ig_node_t sb_host = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        outer = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = narrow ? IG_DIR_COL : IG_DIR_ROW, .fill = true,
                        .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                        .pad = narrow ? ig_pad_rem(0.0f) : ig_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = narrow ? ig_rem(0.0f) : ig_rem(1.75f) },
        });
        IG_INTO(outer) {
            sb_host = IG_SHOW(app->comp_sidebar_sig, cw_mount_sidebar, NULL, app);
            if (!narrow && !ig_node_is_null(sb_host)) {
                ig_layout_in_t sli = *ig_node_get_layout(ctx, sb_host);
                sli.height = ig_pct(100.0f);
                ig_node_set_layout(ctx, sb_host, &sli);
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_grow(1.0f), .h = ig_grow(1.0f) },
            }) {
                IG_SWITCH(app->comp_idx_sig) {
                    for (int32_t c = 0; c < (int32_t)SITE_COMP_COUNT; c++) {
                        IG_MATCH(c, cw_mount_page_content, app);
                    }
                    IG_MATCH_DEFAULT(cw_mount_page_content, app);
                }
            }
        }
    }
    cw_resize_rt_t *rrt = (cw_resize_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_resize_rt_t));
    if (rrt) {
        rrt->app        = app;
        rrt->outer      = outer;
        rrt->sb_host    = sb_host;
        rrt->was_narrow = narrow;
        (void)ig_effect_create(ctx, cw_resize_effect, rrt);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_COMPONENTS_H */
