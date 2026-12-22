#ifndef IGNITE_FLAGSHIP_SITE_VIEW_COMPONENTS_H
#define IGNITE_FLAGSHIP_SITE_VIEW_COMPONENTS_H

#include "site_state.h"
#include "site_benchmarks_data.h"
#include "site_music_viz.h"

/* ==================== Section 3: Dedicated Component Wiki (#/components/<slug>) ==================== */

/* ── Page 1 (Buttons): Live Variant Playground Memo & Reactive Preview ── */
static const char *const k_cw_btn_variants[6] = {
    "SOLID", "TINTED", "SURFACE", "OUTLINE", "GHOST", "DANGER"
};

static iui_btn_variant_t cw_variant_from_idx(int32_t idx) {
    switch (idx) {
        case 0: return IUI_BTN_SOLID;
        case 1: return IUI_BTN_TINTED;
        case 2: return IUI_BTN_SURFACE;
        case 3: return IUI_BTN_OUTLINE;
        case 4: return IUI_BTN_GHOST;
        case 5: return IUI_BTN_DANGER;
        default: return IUI_BTN_SOLID;
    }
}

static void cw_btn_compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t vi = iui_sig_get_i32(ctx, app->cw_btn_variant);
    if (vi < 0 || vi >= 6) vi = 0;
    bool dis = iui_sig_get_bool(ctx, app->cw_btn_disabled);
    bool ico = iui_sig_get_bool(ctx, app->cw_btn_icon);
    int32_t c = iui_sig_get_i32(ctx, app->cw_btn_clicks);
    iui_str_fmt(out, "Variant: %s  \xC2\xB7  Icon: %s  \xC2\xB7  Disabled: %s  \xC2\xB7  Activations: %d",
                k_cw_btn_variants[vi], ico ? "ON" : "OFF", dis ? "YES" : "NO", (int)c);
}

static void cw_btn_on_preview_click(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t next = iui_sig_get_i32(ev->ctx, app->cw_btn_clicks) + 1;
    iui_sig_set_i32(ev->ctx, app->cw_btn_clicks, next);
    if (app->toasts) {
        char msg[80];
        snprintf(msg, sizeof(msg), "Playground button activated (#%d)", (int)next);
        iui_toast_push(app->toasts, msg, IUI_TONE_ACCENT, 1400u);
    }
}

static void cw_btn_on_icon_action(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) {
        iui_toast_push(app->toasts, "Icon Button activated (WCAG 2.5.8 target verified)", IUI_TONE_SUCCESS, 1500u);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  host;
    iui_scope_t parent_scope;
    iui_scope_t child_scope;
} cw_slot_rt_t;

static void cw_slot_free(void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void cw_recessed_bg_sync(iui_ctx_t *ctx, void *ud) {
    iui_node_t *host = (iui_node_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!host || !iui_node_is_alive(ctx, *host)) return;
    const iui_theme_t *th = iui_ctx_theme(ctx);
    if (th) iui_node_set_bg_color(ctx, *host, iui_rgba_a(th->bg_dark, 1.0f));
}

static void cw_btn_preview_sync(iui_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    int32_t vi = iui_sig_get_i32(ctx, rt->app->cw_btn_variant);
    bool dis   = iui_sig_get_bool(ctx, rt->app->cw_btn_disabled);
    bool ico   = iui_sig_get_bool(ctx, rt->app->cw_btn_icon);
    if (!iui_node_is_alive(ctx, rt->host)) return;

    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);
        IUI_MOUNT(ctx, rt->host) {
            IUI_BUTTON(&(iui_btn_t){
                .label      = "Launch Action",
                .a11y_label = "Playground live button",
                .icon       = ico ? IUI_ICON_ZAP : IUI_ICON_NONE,
                .variant    = cw_variant_from_idx(vi),
                .disabled   = dis,
                .on_click   = cw_btn_on_preview_click,
                .ud         = rt->app,
            });
        }
        iui_scope_pop(ctx);
    }
}

/* ── Page 2 (Selection Controls): Live Zero-Layout Readout ── */
static const char *const k_cw_sel_radios[3] = { "Wayland + Vulkan", "WASM WebGPU", "Static musl" };
static const char *const k_cw_sel_segs[3]   = { "OLED Gray", "4x MSAA", "Kawase" };
static const char *const k_cw_sel_opts[4]   = { "Stonebreak Dark", "Studio Indigo", "Stonebreak Light", "Warm Paper" };

static void cw_sel_compute_readout(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool chk = iui_sig_get_bool(ctx, app->cw_sel_chk);
    bool sw  = iui_sig_get_bool(ctx, app->cw_sel_sw);
    int32_t rad = iui_sig_get_i32(ctx, app->cw_sel_radio);
    int32_t seg = iui_sig_get_i32(ctx, app->cw_sel_seg);
    int32_t drp = iui_sig_get_i32(ctx, app->cw_sel_drop);
    int32_t ops = iui_sig_get_i32(ctx, app->cw_sel_ops);
    if (rad < 0 || rad >= 3) rad = 0;
    if (seg < 0 || seg >= 3) seg = 0;
    if (drp < 0 || drp >= 4) drp = 0;
    uint64_t lp = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (ops > 0 && lp >= app->cw_sel_layout_base) ? (lp - app->cw_sel_layout_base) : 0u;
    iui_str_fmt(out, "Chk=%s | Sw=%s | Radio=%s | Seg=%s | Select=%s | Ops=%d | Layout passes delta: %llu",
                chk ? "ON" : "OFF", sw ? "ON" : "OFF",
                k_cw_sel_radios[rad], k_cw_sel_segs[seg], k_cw_sel_opts[drp],
                (int)ops, (unsigned long long)delta);
}

static void cw_sel_on_bool(iui_ctx_t *ctx, bool v, void *ud) {
    (void)v;
    site_app_t *app = (site_app_t *)ud;
    int32_t ops = iui_sig_get_i32(ctx, app->cw_sel_ops);
    if (ops == 0) app->cw_sel_layout_base = iui_layout_stats(ctx).layout_pass_count;
    iui_sig_set_i32(ctx, app->cw_sel_ops, ops + 1);
}

static void cw_sel_on_idx(iui_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    site_app_t *app = (site_app_t *)ud;
    int32_t ops = iui_sig_get_i32(ctx, app->cw_sel_ops);
    if (ops == 0) app->cw_sel_layout_base = iui_layout_stats(ctx).layout_pass_count;
    iui_sig_set_i32(ctx, app->cw_sel_ops, ops + 1);
}

/* ── Page 3 (Sliders & Progress): Shared Float Signal ── */
static void cw_sl_compute_readout(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float v = iui_sig_get_f32(ctx, app->cw_sl_val);
    int pct = (int)(v * 100.0f + 0.5f);
    iui_str_fmt(out, "Shared f32 signal = %.2f (%d%%)  -  H-Slider, V-Slider, Bar & Ring synced",
                (double)v, pct);
}

static void cw_sl_compute_ring_lbl(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float v = iui_sig_get_f32(ctx, app->cw_sl_val);
    int pct = (int)(v * 100.0f + 0.5f);
    iui_str_fmt(out, "Progress Ring — %d%%", pct);
}

static void cw_sl_set_0(iui_ev_t *ev, void *ud)   { iui_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.00f); }
static void cw_sl_set_25(iui_ev_t *ev, void *ud)  { iui_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.25f); }
static void cw_sl_set_50(iui_ev_t *ev, void *ud)  { iui_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.50f); }
static void cw_sl_set_75(iui_ev_t *ev, void *ud)  { iui_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 0.75f); }
static void cw_sl_set_100(iui_ev_t *ev, void *ud) { iui_sig_set_f32(ev->ctx, ((site_app_t *)ud)->cw_sl_val, 1.00f); }

typedef struct {
    site_app_t *app;
    iui_node_t  btns[5];
    iui_node_t  lbls[5];
} cw_sl_presets_rt_t;

static void cw_sl_presets_free(void *ud) {
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, ud);
}

static void cw_sl_presets_sync(iui_ctx_t *ctx, void *ud) {
    cw_sl_presets_rt_t *rt = (cw_sl_presets_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float v = iui_sig_get_f32(ctx, rt->app->cw_sl_val);
    static const float k_targets[5] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f };
    for (int i = 0; i < 5; i++) {
        if (!iui_node_is_alive(ctx, rt->btns[i])) continue;
        bool active = (fabsf(v - k_targets[i]) <= 0.02f);
        iui_style_t st = *iui_node_get_style(ctx, rt->btns[i]);
        st.bg_kind    = IUI_BG_SOLID;
        st.bg_tok     = active ? IUI_TOK_ACCENT : IUI_TOK_SURFACE_ELEVATED;
        st.border_w   = 0.0f;
        st.border_tok = IUI_TOK_NONE;
        iui_node_set_style(ctx, rt->btns[i], &st);
        if (iui_node_is_alive(ctx, rt->lbls[i])) {
            iui_node_set_fg_tok(ctx, rt->lbls[i], active ? IUI_TOK_ACCENT_ON : IUI_TOK_FG_PRIMARY);
        }
        iui_a11y_set_states(ctx, rt->btns[i], IUI_A11Y_STATE_PRESSED, active);
    }
}

/* ── Page 4 (Text Inputs & Code Editor): Live Metrics ── */
static void cw_tf_compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!iui_doc_is_alive(ctx, app->cw_tf_doc)) {
        iui_str_fmt(out, "Chars: 0");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, app->cw_tf_doc));
    uint32_t bytes = iui_doc_len(ctx, app->cw_tf_doc);
    iui_doc_loc_t loc = iui_doc_pos_to_loc(ctx, app->cw_tf_doc, iui_doc_cursor(ctx, app->cw_tf_doc));
    iui_str_fmt(out, "Length: %u bytes  -  Caret Col: %u  -  Undo Depth: %u",
                bytes, loc.col_chars + 1u, iui_doc_undo_depth(ctx, app->cw_tf_doc));
}

static void cw_tf_on_clear(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (iui_doc_is_alive(ev->ctx, app->cw_tf_doc)) {
        iui_doc_set_text(ev->ctx, app->cw_tf_doc, "", 0u);
    }
    iui_sig_set_str(ev->ctx, app->cw_tf_val, "");
}

static void cw_ed_compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!iui_doc_is_alive(ctx, app->cw_ed_doc)) {
        iui_str_fmt(out, "Editor ready");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, app->cw_ed_doc));
    iui_doc_loc_t loc = iui_doc_pos_to_loc(ctx, app->cw_ed_doc, iui_doc_cursor(ctx, app->cw_ed_doc));
    iui_str_fmt(out, "Ln %u, Col %u  -  %u lines  -  %u bytes  -  Undo: %u",
                loc.line + 1u, loc.col_chars + 1u,
                iui_doc_line_count(ctx, app->cw_ed_doc),
                iui_doc_len(ctx, app->cw_ed_doc),
                iui_doc_undo_depth(ctx, app->cw_ed_doc));
}

static void cw_ed_on_undo(iui_ev_t *ev, void *ud) { (void)iui_doc_undo(ev->ctx, ((site_app_t *)ud)->cw_ed_doc); }
static void cw_ed_on_redo(iui_ev_t *ev, void *ud) { (void)iui_doc_redo(ev->ctx, ((site_app_t *)ud)->cw_ed_doc); }
static void cw_ed_on_copy(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ev->ctx, app->cw_ed_doc, &tmp)) {
        iui_clipboard_set(ev->ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied editor C11 buffer", IUI_TONE_SUCCESS, 1600u);
    }
    iui_str_buf_free(&tmp);
}

/* ── Page 5 (Prose): Clickable Inline Code Chips ── */
static uint32_t cw_prose_resolve(const char *sym, uint32_t len, void *ud) {
    (void)ud;
    if (len == 17u && memcmp(sym, "iui_scope_alloc()", 17u) == 0) return 1u;
    if (len == 11u && memcmp(sym, "IUI_BATCH()", 11u) == 0)       return 2u;
    if (len == 18u && memcmp(sym, "iui_audit_window()", 18u) == 0)return 3u;
    return 0u;
}

static void cw_prose_on_link(iui_ctx_t *ctx, iui_node_t node, uint32_t link_id, void *ud) {
    (void)node;
    site_app_t *app = (site_app_t *)ud;
    if (!app) return;
    static const char *const k_msgs[4] = {
        "Click any highlighted inline code chip above to inspect its signature.",
        "void *iui_scope_alloc(iui_ctx_t *ctx, size_t size) — auto-freed on scope disposal.",
        "IUI_BATCH(ctx) { ... } — coalesces multi-signal writes into one diamond-free flush.",
        "bool iui_audit_window(iui_ctx_t *ctx, iui_win_t win, iui_audit_report_t *rep) — 15 WCAG & layout rules.",
    };
    uint32_t idx = (link_id < 4u) ? link_id : 0u;
    iui_sig_set_str(ctx, app->cw_prose_status, k_msgs[idx]);
    if (app->toasts && idx > 0u) {
        iui_toast_push(app->toasts, "Resolved inline code chip link", IUI_TONE_ACCENT, 1500u);
    }
}

/* ── Page 6 (TextArea): Live Soft-Wrap Multi-Line Metrics ── */
static void cw_ta_compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!iui_doc_is_alive(ctx, app->cw_ta_doc)) {
        iui_str_fmt(out, "Lines: 0  -  Bytes: 0");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, app->cw_ta_doc));
    iui_doc_loc_t loc = iui_doc_pos_to_loc(ctx, app->cw_ta_doc, iui_doc_cursor(ctx, app->cw_ta_doc));
    iui_str_fmt(out, "Ln %u, Col %u  -  %u lines  -  %u bytes  -  Undo: %u",
                loc.line + 1u, loc.col_chars + 1u,
                iui_doc_line_count(ctx, app->cw_ta_doc),
                iui_doc_len(ctx, app->cw_ta_doc),
                iui_doc_undo_depth(ctx, app->cw_ta_doc));
}

static void cw_ta_on_undo(iui_ev_t *ev, void *ud) { (void)iui_doc_undo(ev->ctx, ((site_app_t *)ud)->cw_ta_doc); }
static void cw_ta_on_redo(iui_ev_t *ev, void *ud) { (void)iui_doc_redo(ev->ctx, ((site_app_t *)ud)->cw_ta_doc); }
static void cw_ta_on_clear(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (iui_doc_is_alive(ev->ctx, app->cw_ta_doc)) {
        iui_doc_set_text(ev->ctx, app->cw_ta_doc, "", 0u);
    }
    iui_sig_set_str(ev->ctx, app->cw_ta_val, "");
}
static void cw_ta_on_submit(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    (void)ctx; (void)doc;
    site_app_t *app = (site_app_t *)ud;
    if (app && app->toasts) {
        iui_toast_push(app->toasts, "TextArea submitted (Ctrl+Enter)", IUI_TONE_SUCCESS, 1600u);
    }
}

/* ── Page 5 (Layout & Nav): Callbacks ── */
static void cw_ln_on_bc(iui_ctx_t *ctx, uint32_t idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const char *const k_segs[4] = { "Workspace", "src", "core", "iui_layout.c" };
    char buf[80];
    snprintf(buf, sizeof(buf), "Clicked breadcrumb segment #%u: %s", idx + 1u, k_segs[idx < 4u ? idx : 0u]);
    iui_sig_set_str(ctx, app->cw_ln_bc_txt, buf);
}

static void cw_ln_on_reset_splits(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->cw_ln_hsplit, 0.44f);
        iui_sig_set_f32(ev->ctx, app->cw_ln_vsplit, 0.50f);
    }
}

/* ── Page 6 (Data Views): Virtual List, Sparkline & DnD Callbacks ── */
static void cw_dv_on_push_spark(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    for (uint32_t i = 0u; i < 15u; i++) {
        app->cw_dv_spark_samples[i] = app->cw_dv_spark_samples[i + 1u];
    }
    int32_t ver = iui_sig_get_i32(ev->ctx, app->cw_dv_spark_ver) + 1;
    app->cw_dv_spark_samples[15] = 18.0f + (float)((ver * 19) % 55);
    iui_sig_set_i32(ev->ctx, app->cw_dv_spark_ver, ver);
}

static uint64_t cw_dv_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void cw_dv_vlist_mount_row(iui_ctx_t *ctx, iui_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    static const char *const k_t[4] = { "DOD", "GPU", "SIG", "A11Y" };
    static const char *const k_m[4] = {
        "SoA pool slot active (20-bit index + 12-bit generation)",
        "4x MSAA vector + SDF batch compiled in 0.31 ms",
        "Paint-only signal flush: 0 layout passes triggered",
        "WCAG 2.2 AA+ verified: contrast >= 4.5:1, hit >= 24px",
    };
    uint32_t k = index & 3u;
    iui_tone_t tone = (k == 0u) ? IUI_TONE_ACCENT : (k == 1u ? IUI_TONE_SUCCESS : (k == 2u ? IUI_TONE_DEFAULT : IUI_TONE_WARNING));
    char line[128];
    snprintf(line, sizeof(line), "#%06u  %s", index, k_m[k]);
    IUI_MOUNT(ctx, row_container) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_pct(100.0f) },
            .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = line,
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .gap = iui_rem(0.45f), .pad = iui_pad_trbl_rem(0.16f, 1.15f, 0.16f, 0.60f),
                            .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_grow(1.0f) },
            }) {
                iui_node_t lt = IUI_TEXT(line, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY });
                iui_layout_in_t ltli = *iui_node_get_layout(ctx, lt);
                ltli.flex_shrink = 0.0f;
                iui_node_set_layout(ctx, lt, &ltli);
                IUI_BADGE(&(iui_badge_t){ .text = k_t[k], .tone = tone });
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            }) {}
        }
    }
}

static void cw_dv_on_dnd(iui_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) {
        char msg[80];
        snprintf(msg, sizeof(msg), "Reordered item %u -> %u", from_idx + 1u, to_idx + 1u);
        iui_toast_push(app->toasts, msg, IUI_TONE_ACCENT, 1500u);
    }
}

/* ── Page 7 (Overlays & Universal Nav): Live Triggers ── */
static void cw_ov_modal_open(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->cw_ov_modal, true);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, "Opened Focus-Trapped Frosted Modal (press Escape or Close).");
}
static void cw_ov_modal_close(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->cw_ov_modal, false);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, "Dismissed Frosted Modal cleanly; focus restored.");
}
static void cw_ov_drawer_tog(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->cw_ov_drawer);
    iui_sig_set_bool(ev->ctx, app->cw_ov_drawer, next);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, next ? "Opened Side Drawer." : "Closed Side Drawer.");
}
static void cw_ov_popover_tog(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->cw_ov_popover);
    iui_sig_set_bool(ev->ctx, app->cw_ov_popover, next);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, next ? "Opened Anchored Popover (flip-clamped)." : "Closed Popover.");
}
static void cw_ov_toast_ok(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) iui_toast_push(app->toasts, "Success toast: 0 WCAG issues detected", IUI_TONE_SUCCESS, 2200u);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, "Pushed SUCCESS toast notification.");
}
static void cw_ov_toast_warn(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->toasts) iui_toast_push(app->toasts, "Warning toast: auto-dismisses cleanly", IUI_TONE_WARNING, 2200u);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, "Pushed WARNING toast notification.");
}
static void cw_ov_menu_action(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_str(ctx, app->cw_ov_status, "Cascading context menu item executed.");
    if (app->toasts) iui_toast_push(app->toasts, "Cascading menu command ran", IUI_TONE_ACCENT, 1600u);
}
static void cw_ov_cmenu_open(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static iui_menu_item_t k_sub[2];
    static iui_menu_item_t k_root[4];
    k_sub[0] = (iui_menu_item_t){ .label = "Export Audit JSON", .icon = IUI_ICON_CODE, .on_select = cw_ov_menu_action, .ud = app };
    k_sub[1] = (iui_menu_item_t){ .label = "Dump A11y Tree",    .icon = IUI_ICON_EYE,  .on_select = cw_ov_menu_action, .ud = app };
    k_root[0] = (iui_menu_item_t){ .label = "Copy Component API", .shortcut = "Ctrl+C", .icon = IUI_ICON_COPY, .on_select = cw_ov_menu_action, .ud = app };
    k_root[1] = (iui_menu_item_t){ .label = "Run Verification",   .shortcut = "Ctrl+R", .icon = IUI_ICON_PLAY, .on_select = cw_ov_menu_action, .ud = app };
    k_root[2] = (iui_menu_item_t){ .label = "Diagnostics",        .icon = IUI_ICON_SLIDERS, .children = k_sub, .child_count = 2u };
    k_root[3] = (iui_menu_item_t){ .label = "Reset Playground",   .icon = IUI_ICON_MINUS, .on_select = cw_ov_menu_action, .ud = app };
    iui_context_menu_open_at_node(app->cmenu, app->cw_ov_menu_anchor, k_root, 4u);
    iui_sig_set_str(ev->ctx, app->cw_ov_status, "Opened Cascading Context Menu with Diagnostics submenu.");
    ev->stop_propagation = true;
}
static void cw_ov_palette(iui_ev_t *ev, void *ud)   { (void)ev; iui_palette_open(((site_app_t *)ud)->palette); }
static void cw_ov_hints(iui_ev_t *ev, void *ud)     { (void)ev; iui_hints_toggle(((site_app_t *)ud)->hints); }
static void cw_ov_inspector(iui_ev_t *ev, void *ud) { (void)ev; iui_inspector_toggle(((site_app_t *)ud)->inspector); }

/* ── Navigation Callbacks for Component Wiki Sidebar, Catalog, Breadcrumbs & Prev/Next ── */
typedef struct {
    site_app_t *app;
    uint32_t    page_idx;
} cw_nav_ud_t;

static cw_nav_ud_t g_cw_nav_uds[SITE_COMP_COUNT];

static void cw_on_select_page(iui_ev_t *ev, void *ud) {
    (void)ev;
    cw_nav_ud_t *d = (cw_nav_ud_t *)ud;
    site_navigate_comp(d->app, (int32_t)d->page_idx);
}
static void cw_on_select_page_key(iui_ev_t *ev, void *ud);
static void cw_on_prev(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (cur > 0) site_navigate_comp(app, cur - 1);
}
static void cw_on_next(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (cur + 1 < (int32_t)SITE_COMP_COUNT) site_navigate_comp(app, cur + 1);
}
static void cw_on_toggle_sidebar(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->comp_sidebar_sig, !iui_sig_get_bool(ev->ctx, app->comp_sidebar_sig));
}
static void cw_on_bc_click(iui_ctx_t *ctx, uint32_t index, void *ud) {
    (void)ctx;
    site_app_t *app = (site_app_t *)ud;
    if (index == 0u) site_navigate(app, SITE_ROUTE_HOME, -1);
    else if (index == 1u) site_navigate_comp(app, 0);
}
static void cw_on_clear_search(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (iui_doc_is_alive(ev->ctx, app->cw_search_doc)) {
        iui_doc_set_text(ev->ctx, app->cw_search_doc, "", 0u);
    }
    IUI_BATCH(ev->ctx) {
        iui_sig_set_str(ev->ctx, app->cw_search_sig, "");
        iui_sig_set_i32(ev->ctx, app->cw_cat_filter, 0);
    }
}

/* ── Overview Catalog Grid (Reactive live search + category filter!) ── */
static const char *const k_cw_cat_labels[9] = {
    "All", "Controls", "Selection", "Range", "Text & Code", "Layout & Nav", "Data Views", "Overlays", "GPU Shaders"
};

static void cw_overview_catalog_sync(iui_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    site_app_t *app = rt->app;
    const char *q = iui_sig_get_str(ctx, app->cw_search_sig);
    int32_t cat = iui_sig_get_i32(ctx, app->cw_cat_filter);
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, app->win));
    if (!iui_node_is_alive(ctx, rt->host)) return;

    bool compact = (iui_node_breakpoint(ctx, rt->host) <= IUI_BP_SM);

    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);

        uint32_t count = 0u;
        const site_comp_catalog_item_t *items = site_get_comp_catalog(&count);
        uint32_t matched = 0u;

        IUI_MOUNT(ctx, rt->host) {
            IUI_GRID(&(iui_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(14.5rem, 1fr))",
                .gap  = iui_rem(0.75f),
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
                    iui_node_t ccard = iui_build_box(ctx, &(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_y = IUI_SPACE_BETWEEN,
                                    .pad = iui_pad_rem(0.95f), .gap = iui_rem(0.50f),
                                    .w = iui_pct(100.0f), .cursor = IUI_CURSOR_POINTER },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.60f, .elev = IUI_ELEV_1,
                                    .inner_rim = 0.145f },
                        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = open_a11y,
                    });
                    iui_a11y_set_states(ctx, ccard, IUI_A11Y_STATE_FOCUSABLE, true);
                    iui_node_on(ctx, ccard, IUI_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[it->page_idx]);
                    iui_node_on(ctx, ccard, IUI_EV_KEY_DOWN, false, cw_on_select_page_key, &g_cw_nav_uds[it->page_idx]);
                    IUI_INTO(ccard) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.40f), .w = iui_pct(100.0f) }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER }) {
                                    IUI_ICON(it->icon, &(iui_icon_spec_t){ .size_rem = 1.0f, .fg_tok = IUI_TOK_ACCENT_FG });
                                    IUI_TEXT(it->name, &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .non_selectable = true });
                                }
                                IUI_ICON(IUI_ICON_EXTERNAL_LINK, &(iui_icon_spec_t){ .size_rem = 0.80f, .fg_tok = IUI_TOK_FG_TERTIARY });
                            }
                            IUI_TEXT(it->summary, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .non_selectable = true });
                        }
                        IUI_TEXT(it->category, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                    }
                }
            }
            if (matched == 0u) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_rem(1.25f), .gap = iui_rem(0.65f),
                                .align_x = IUI_CENTER, .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },
                }) {
                    IUI_TEXT("No components matched your filter.", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Reset Search Filter", .icon = IUI_ICON_CLOSE,
                        .variant = IUI_BTN_SURFACE, .on_click = cw_on_clear_search, .ud = app,
                    });
                }
            }
        }
        iui_scope_pop(ctx);
    }
}

/* ── Page 8 (Shader Canvas): Live 3-Mode GPU Shader Callbacks (0 layout passes!) ── */
typedef struct {
    site_app_t     *app;
    iui_node_t      canvas;
    site_viz_sim_t  sim;
    uint64_t        layout_base;
    uint64_t        frames;
} cw_sh_rt_t;

static void cw_sh_update_status(iui_ctx_t *ctx, cw_sh_rt_t *rt, int32_t mode, bool playing) {
    static const char *const k_names[3] = { "Spectrum", "Waveform", "Radial" };
    const char *mname = (mode >= 0 && mode < 3) ? k_names[mode] : "Spectrum";
    uint64_t lp = iui_layout_stats(ctx).layout_pass_count;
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
    iui_sig_set_str(ctx, rt->app->cw_sh_status, buf);
}

static void cw_sh_push_params(iui_ctx_t *ctx, cw_sh_rt_t *rt) {
    if (!rt || !iui_node_is_alive(ctx, rt->canvas)) return;
    int32_t mode = iui_sig_get_i32(ctx, rt->app->cw_sh_mode);
    float inten  = iui_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    float params[IUI_SHADER_MAX_PARAMS];
    site_viz_pack_params(&rt->sim, mode, true, 0.50f, inten,
                         false, iui_rgba(0, 0, 0, 0), 0.96f, 0.22f, params);
    iui_shader_canvas_set_params(ctx, rt->canvas, params, IUI_SHADER_MAX_PARAMS);
}

static void cw_sh_sync_effect(iui_ctx_t *ctx, void *ud) {
    cw_sh_rt_t *rt = (cw_sh_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t mode = iui_sig_get_i32(ctx, rt->app->cw_sh_mode);
    bool playing = iui_sig_get_bool(ctx, rt->app->cw_sh_playing);
    (void)iui_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    (void)iui_sig_get_f32(ctx, rt->app->cw_sh_speed);
    cw_sh_push_params(ctx, rt);
    IUI_UNTRACK(ctx) {
        cw_sh_update_status(ctx, rt, mode, playing);
    }
}

static void cw_sh_on_frame(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    cw_sh_rt_t *rt = (cw_sh_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->canvas)) return;
    float inten = iui_sig_get_f32(ctx, rt->app->cw_sh_intensity);
    float spd   = iui_sig_get_f32(ctx, rt->app->cw_sh_speed);
    site_viz_step(&rt->sim, dt_sec, 0, inten, spd);
    rt->frames++;
    cw_sh_push_params(ctx, rt);
    if ((rt->frames & 7u) == 1u) {
        cw_sh_update_status(ctx, rt, iui_sig_get_i32(ctx, rt->app->cw_sh_mode), true);
    }
}

static void cw_sh_on_cycle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->cw_sh_mode);
    iui_sig_set_i32(ev->ctx, app->cw_sh_mode, (cur + 1) % 3);
}

/* ── Mount the Live Interactive Playground for Component Page `idx` ── */
static void cw_mount_playground(iui_ctx_t *ctx, site_app_t *app, uint32_t idx, bool compact) {
    iui_ctx_t *_iui_ctx = ctx;

    switch (idx) {
        case 0u: { /* overview: Search + Category Filter + 40-Component Visual Catalog Grid */
            IUI_CARD(&(iui_card_t){
                .title    = "Interactive Component Catalog",
                .subtitle = "Filter all " IUI_BENCH_COMPONENT_COUNT_STR " retained components by keyword or category, then click Inspect for live playgrounds and C11 API docs.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.75f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->cw_search_doc,
                        .value_sig   = app->cw_search_sig,
                        .placeholder = "Filter " IUI_BENCH_COMPONENT_COUNT_STR " components...",
                        .a11y_label  = "Search component catalog",
                        .w           = compact ? iui_pct(100.0f) : iui_rem(22.0f),
                    });
                    iui_node_t clr_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Clear", .a11y_label = "Clear component search filter",
                        .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_SURFACE,
                        .on_click = cw_on_clear_search, .ud = app,
                    });
                    site_btn_borderless(ctx, clr_btn);
                }
                IUI_CHIP_FLOW(&(iui_chip_flow_t){
                    .labels     = k_cw_cat_labels,
                    .count      = 9u,
                    .active_sig = app->cw_cat_filter,
                });
            }

            /* Reactive catalog container */
            iui_node_t cat_host = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.75f), .w = iui_pct(100.0f) });
            {
                iui_alloc_t a = iui_alloc_default();
                cw_slot_rt_t *rt = (cw_slot_rt_t *)iui_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                if (rt) {
                    rt->app          = app;
                    rt->host         = cat_host;
                    rt->parent_scope = iui_scope_current(ctx);
                    iui_on_cleanup(ctx, cw_slot_free, rt);
                    iui_effect_create(ctx, cw_overview_catalog_sync, rt);
                }
            }
            break;
        }

        case 1u: { /* buttons */
            IUI_CARD(&(iui_card_t){
                .title    = "Live Button Playground",
                .subtitle = "Switch variants, toggle icon or disabled state, and click the live button below.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_CHIP_FLOW(&(iui_chip_flow_t){
                    .labels     = k_cw_btn_variants,
                    .count      = 6u,
                    .active_sig = app->cw_btn_variant,
                });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(1.0f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Show Icon", .checked = app->cw_btn_icon });
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Disabled",  .checked = app->cw_btn_disabled });
                }
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                .pad = iui_pad_xy_rem(0.95f, 0.80f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.50f },
                }) {
                    iui_node_t prev_host = iui_builder_parent(ctx);
                    iui_node_t *bg_ud = (iui_node_t *)iui_scope_alloc(ctx, sizeof(iui_node_t));
                    if (bg_ud) {
                        *bg_ud = prev_host;
                        iui_effect_create(ctx, cw_recessed_bg_sync, bg_ud);
                    }
                    iui_alloc_t a = iui_alloc_default();
                    cw_slot_rt_t *rt = (cw_slot_rt_t *)iui_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                    if (rt) {
                        rt->app          = app;
                        rt->host         = prev_host;
                        rt->parent_scope = iui_scope_current(ctx);
                        iui_on_cleanup(ctx, cw_slot_free, rt);
                        iui_effect_create(ctx, cw_btn_preview_sync, rt);
                    }
                }
                IUI_TEXT_BIND(app->cw_btn_status, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
            }

            IUI_GRID(&(iui_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                .gap  = iui_rem(0.85f),
            }) {
                IUI_CARD(&(iui_card_t){ .title = "All Button Variants", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Solid",    .icon = IUI_ICON_ZAP,  .variant = IUI_BTN_SOLID,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Tinted",   .icon = IUI_ICON_PLAY, .variant = IUI_BTN_TINTED,  .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Surface",  .variant = IUI_BTN_SURFACE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Outline",  .variant = IUI_BTN_OUTLINE, .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Ghost",    .variant = IUI_BTN_GHOST,   .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Danger",   .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_DANGER, .on_click = cw_btn_on_preview_click, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Disabled", .variant = IUI_BTN_SURFACE, .disabled = true });
                    }
                }
                IUI_CARD(&(iui_card_t){ .title = "Icon Buttons & Badges", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true, .align_y = IUI_CENTER }) {
                        iui_node_t ib1 = IUI_ICON_BUTTON(&(iui_icon_btn_t){ .icon = IUI_ICON_SEARCH, .a11y_label = "Search action", .variant = IUI_BTN_SOLID,   .on_click = cw_btn_on_icon_action, .ud = app });
                        iui_node_t ib2 = IUI_ICON_BUTTON(&(iui_icon_btn_t){ .icon = IUI_ICON_COPY,   .a11y_label = "Copy action",   .variant = IUI_BTN_TINTED,  .on_click = cw_btn_on_icon_action, .ud = app });
                        iui_node_t ib3 = IUI_ICON_BUTTON(&(iui_icon_btn_t){ .icon = IUI_ICON_SETTINGS,.a11y_label = "Settings action",.variant = IUI_BTN_SURFACE,.on_click = cw_btn_on_icon_action, .ud = app });
                        iui_node_t ib4 = IUI_ICON_BUTTON(&(iui_icon_btn_t){ .icon = IUI_ICON_EYE,    .a11y_label = "Inspect action",.variant = IUI_BTN_OUTLINE, .on_click = cw_btn_on_icon_action, .ud = app });
                        if (app->tooltips) {
                            iui_tooltip_attach(app->tooltips, ib1, "Solid Icon Button");
                            iui_tooltip_attach(app->tooltips, ib2, "Tinted Icon Button");
                            iui_tooltip_attach(app->tooltips, ib3, "Surface Icon Button");
                            iui_tooltip_attach(app->tooltips, ib4, "Outline Icon Button");
                        }
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.22f), .wrap = true }) {
                        IUI_BADGE(&(iui_badge_t){ .text = "DEFAULT", .tone = IUI_TONE_DEFAULT });
                        IUI_BADGE(&(iui_badge_t){ .text = "ACCENT",  .tone = IUI_TONE_ACCENT });
                        IUI_BADGE(&(iui_badge_t){ .text = "SUCCESS", .tone = IUI_TONE_SUCCESS });
                        IUI_BADGE(&(iui_badge_t){ .text = "WARNING", .tone = IUI_TONE_WARNING });
                        IUI_BADGE(&(iui_badge_t){ .text = "DANGER",  .tone = IUI_TONE_DANGER });
                        IUI_BADGE(&(iui_badge_t){ .text = "MUTED",   .tone = IUI_TONE_MUTED });
                    }
                }
            }
            break;
        }

        case 2u: { /* selection */
            app->cw_sel_layout_base = iui_layout_stats(ctx).layout_pass_count;
            IUI_CARD(&(iui_card_t){
                .title    = "Selection Controls Playground",
                .subtitle = "Toggle any switch, checkbox, radio, segment, or select option — watch Layout passes delta remain 0.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.85f),
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.85f, 0.65f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->cw_sel_readout, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IUI_GRID(&(iui_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                    .gap  = iui_rem(0.90f),
                }) {
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f) }) {
                        IUI_CHECKBOX(&(iui_checkbox_t){
                            .label = "Spring Checkbox", .sublabel = "Zero-layout spring checkmark",
                            .checked = app->cw_sel_chk, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IUI_TOGGLE_SWITCH(&(iui_switch_t){
                            .label = "Spring Toggle Switch", .sublabel = "144Hz GPU thumb spring",
                            .checked = app->cw_sel_sw, .on_change = cw_sel_on_bool, .ud = app,
                        });
                        IUI_SELECT(&(iui_select_t){
                            .label = "Theme Preset", .options = k_cw_sel_opts, .count = 4u,
                            .selected = app->cw_sel_drop, .on_change = cw_sel_on_idx, .ud = app,
                        });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f) }) {
                        IUI_TEXT("Radio Group", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                        IUI_RADIO_GROUP(&(iui_radio_group_t){
                            .options = k_cw_sel_radios, .count = 3u, .selected = app->cw_sel_radio,
                            .horizontal = false, .a11y_label = "Target runtime radio group",
                            .on_change = cw_sel_on_idx, .ud = app,
                        });
                        IUI_TEXT("Segmented Control", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                        IUI_SEGMENTED(&(iui_segmented_t){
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
            IUI_CARD(&(iui_card_t){
                .title    = "Synchronized Float Signal Playground",
                .subtitle = "All four controls bind to one single reactive f32 signal for 144Hz lockstep updates.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.85f),
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.85f, 0.65f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->cw_sl_readout, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                    });
                }

                {
                    iui_node_t pbtns[5];
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                        pbtns[0] = IUI_BUTTON(&(iui_btn_t){ .label = "0%",   .a11y_label = "Set shared value to 0 percent",   .variant = IUI_BTN_SURFACE, .on_click = cw_sl_set_0,   .ud = app });
                        pbtns[1] = IUI_BUTTON(&(iui_btn_t){ .label = "25%",  .a11y_label = "Set shared value to 25 percent",  .variant = IUI_BTN_SURFACE, .on_click = cw_sl_set_25,  .ud = app });
                        pbtns[2] = IUI_BUTTON(&(iui_btn_t){ .label = "50%",  .a11y_label = "Set shared value to 50 percent",  .variant = IUI_BTN_SURFACE, .on_click = cw_sl_set_50,  .ud = app });
                        pbtns[3] = IUI_BUTTON(&(iui_btn_t){ .label = "75%",  .a11y_label = "Set shared value to 75 percent",  .variant = IUI_BTN_SURFACE, .on_click = cw_sl_set_75,  .ud = app });
                        pbtns[4] = IUI_BUTTON(&(iui_btn_t){ .label = "100%", .a11y_label = "Set shared value to 100 percent", .variant = IUI_BTN_SURFACE, .on_click = cw_sl_set_100, .ud = app });
                    }
                    iui_alloc_t a = iui_alloc_default();
                    cw_sl_presets_rt_t *prt = (cw_sl_presets_rt_t *)iui_mem_calloc(&a, 1u, sizeof(cw_sl_presets_rt_t));
                    if (prt) {
                        prt->app = app;
                        for (int i = 0; i < 5; i++) {
                            prt->btns[i] = pbtns[i];
                            prt->lbls[i] = iui_node_first_child(ctx, pbtns[i]);
                        }
                        iui_on_cleanup(ctx, cw_sl_presets_free, prt);
                        iui_effect_create(ctx, cw_sl_presets_sync, prt);
                    }
                }

                IUI_GRID(&(iui_grid_t){
                    .cols = compact ? "1fr" : "repeat(auto-fit, minmax(14rem, 1fr))",
                    .gap  = iui_rem(1.0f),
                }) {
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f) }) {
                        IUI_SLIDER(&(iui_slider_t){
                            .label = "Horizontal Slider", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                        });
                        IUI_PROGRESS_BAR(&(iui_progress_t){
                            .label = "Progress (Accent)", .value = app->cw_sl_val,
                            .tone = IUI_TONE_ACCENT, .w = iui_pct(100.0f),
                        });
                        IUI_PROGRESS_BAR(&(iui_progress_t){
                            .label = "Progress (Success)", .value = app->cw_sl_val,
                            .tone = IUI_TONE_SUCCESS, .w = iui_pct(100.0f),
                        });
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(1.25f), .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_SLIDER_V(&(iui_slider_v_t){
                            .label = "Vertical", .value = app->cw_sl_val,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f, .h = iui_rem(8.5f),
                        });
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .align_x = IUI_CENTER }) {
                            IUI_PROGRESS_RING(&(iui_progress_ring_t){
                                .label = "Vector Ring", .value = app->cw_sl_val,
                                .size_rem = 4.6f, .stroke_px = 5.0f, .tone = IUI_TONE_ACCENT,
                            });
                            iui_node_t rlbl = IUI_TEXT_BIND(app->cw_sl_ring_lbl, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .monospace = true, .fixed_box = true,
                            });
                            iui_layout_in_t rli = *iui_node_get_layout(ctx, rlbl);
                            rli.min_w = iui_rem(10.5f);
                            iui_node_set_layout(ctx, rlbl, &rli);
                        }
                    }
                }
            }
            break;
        }

        case 4u: { /* text-inputs */
            IUI_CARD(&(iui_card_t){
                .title    = "Single-Line TextField (UTF-8 Gap Buffer)",
                .subtitle = "Click to place the 2px analytical SDF caret, type, select words, or press Clear.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->cw_tf_doc,
                        .value_sig   = app->cw_tf_val,
                        .placeholder = "Type UTF-8 text here...",
                        .a11y_label  = "Demo single-line text field",
                        .w           = compact ? iui_pct(100.0f) : iui_rem(22.0f),
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Clear", .a11y_label = "Clear text field",
                        .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_SURFACE,
                        .on_click = cw_tf_on_clear, .ud = app,
                    });
                }
                IUI_TEXT_BIND(app->cw_tf_stats, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Multiline C11 Syntax-Highlighted Code Editor",
                .subtitle = "Supports double-click word select, triple-click line select, drag select, clipboard, and coalesced Undo/Redo.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->cw_ed_stats, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Undo", .variant = IUI_BTN_SURFACE, .on_click = cw_ed_on_undo, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Redo", .variant = IUI_BTN_SURFACE, .on_click = cw_ed_on_redo, .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Copy", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST, .on_click = cw_ed_on_copy, .ud = app });
                    }
                }
                IUI_CODE_EDITOR(&(iui_editor_t){
                    .doc = app->cw_ed_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                    .w = iui_pct(100.0f), .h = iui_rem(11.0f), .a11y_label = "Component wiki C11 code editor",
                });
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Shell Command Bar (IUI_SHELL_CMD)",
                .subtitle = "Compact terminal strip with built-in shell syntax highlighting, horizontal scroll, and one-click copy feedback.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.55f),
            }) {
                IUI_SHELL_CMD(&(iui_shell_cmd_t){
                    .cmd             = "igni verify --bin ./bin/ignite-ui-site --view default: --fonts 12,16,20",
                    .desc            = "Click the copy icon on the right to copy the command to your clipboard.",
                    .show_copy_toast = true,
                });
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Selectable Copyable Code Block",
                .subtitle = "Read-only syntax-highlighted block supporting drag selection and Ctrl+C.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.55f),
            }) {
                iui_node_t cb_sc = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f) } });
                iui_layout_in_t cbli = *iui_node_get_layout(ctx, cb_sc);
                cbli.scroll_x = true;
                cbli.clip_overflow = true;
                iui_node_set_layout(ctx, cb_sc, &cbli);
                IUI_INTO(cb_sc) {
                    iui_build_code_block(ctx,
                        "/* Drag-select any line and press Ctrl+C */\n"
                        "iui_audit_report_t rep;\n"
                        "iui_audit_report_init(&rep, iui_alloc_default());\n"
                        "bool ok = iui_audit_window(ctx, win, &rep);",
                        IUI_LANG_C11, "Read-only C11 code block");
                }
            }
            break;
        }

        case 5u: { /* prose */
            IUI_CARD(&(iui_card_t){
                .title    = "Live Inline Code-Chip Prose (IUI_PROSE)",
                .subtitle = "Backticked tokens render at 88% optical scale with reserved pill insets. Click any linked chip below to inspect its signature.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.75f),
            }) {
                IUI_PROSE(&(iui_prose_t){
                    .text          = "Allocate per-view state with `iui_scope_alloc()`, coalesce multi-signal writes inside `IUI_BATCH()`, "
                                     "and verify zero layout or contrast defects via `iui_audit_window()`. Adjacent `(`, `)`, and `,` punctuation "
                                     "never collides with pill edges at 1.0x, 1.25x, or 1.5x DPI.",
                    .role          = IUI_TYPE_BODY,
                    .fg_tok        = IUI_TOK_FG_PRIMARY,
                    .resolve_link  = cw_prose_resolve,
                    .on_link_click = cw_prose_on_link,
                    .ud            = app,
                });
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.85f, 0.55f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->cw_prose_status, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true, .selectable = true,
                    });
                }
            }
            break;
        }

        case 6u: { /* textarea */
            IUI_CARD(&(iui_card_t){
                .title    = "Live Multi-Line Soft-Wrapping TextArea (IUI_TEXTAREA)",
                .subtitle = "Proportional UTF-8 gap-buffer input growing smoothly from 3 to 6 rows before scrolling. Press Ctrl+Enter to submit.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->cw_ta_stats, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                        IUI_BUTTON(&(iui_btn_t){ .label = "Undo",  .variant = IUI_BTN_SURFACE, .on_click = cw_ta_on_undo,  .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Redo",  .variant = IUI_BTN_SURFACE, .on_click = cw_ta_on_redo,  .ud = app });
                        IUI_BUTTON(&(iui_btn_t){ .label = "Clear", .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_GHOST, .on_click = cw_ta_on_clear, .ud = app });
                    }
                }
                IUI_TEXTAREA(&(iui_textarea_t){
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
            static const char *const k_lbc[4]   = { "Workspace", "src", "core", "iui_layout.c" };
            static const char *const k_lchips[6]= { "Flexbox", "Flex-Wrap", "CSS Grid", "rem Units", "Sticky", "Zero-Overflow" };
            const iui_nav_item_t demo_nav_items[3] = {
                { "Overview",    IUI_ICON_LAYERS,   "1", NULL, NULL },
                { "Constraints", IUI_ICON_SLIDERS,  "2", NULL, NULL },
                { "Scroll",      IUI_ICON_TERMINAL, "3", NULL, NULL },
            };

            IUI_CARD(&(iui_card_t){
                .title    = "Responsive Nav Menu & Declarative Breakpoints",
                .subtitle = "IUI_NAV_MENU renders inline tabs on wide screens and swaps automatically to an accessible Hamburger popover below collapse_rem.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.75f),
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .wrap = true, .gap = iui_rem(0.50f), .pad = iui_pad_xy_rem(0.60f, 0.45f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_NAV_MENU(&(iui_nav_menu_spec_t){
                        .items            = demo_nav_items,
                        .item_count       = 3u,
                        .active_sig       = app->cw_ln_tab,
                        .collapse_rem     = 58.0f,
                        .menu_label       = "Demo navigation menu",
                        .show_active_pill = true,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                        IUI_BADGE(&(iui_badge_t){ .text = "MD+ Visible", .tone = IUI_TONE_ACCENT, .show_from_bp = IUI_FROM_BP(IUI_BP_MD) });
                        IUI_BADGE(&(iui_badge_t){ .text = "Compact <= SM", .tone = IUI_TONE_SUCCESS, .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) });
                    }
                }
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Tabs, Breadcrumbs, Chip Flow & Accordions",
                .subtitle = "Click any breadcrumb, tab, wrapping chip, or disclosure header.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.75f),
            }) {
                IUI_TABS(&(iui_tabs_t){ .labels = k_ltabs, .count = 3u, .active = app->cw_ln_tab, .a11y_label = "Demo tabs" });
                IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = k_lbc, .count = 4u, .on_click = cw_ln_on_bc, .ud = app });
                IUI_TEXT_BIND(app->cw_ln_bc_txt, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                IUI_TEXT("Wrapping Chip Flow (flex_wrap):", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                IUI_CHIP_FLOW(&(iui_chip_flow_t){ .labels = k_lchips, .count = 6u, .active_sig = app->cw_ln_chip });

                IUI_ACCORDION(&(iui_accordion_t){ .title = "Accordion #1 — Scope-Owned Body", .badge = "Open", .open = app->cw_ln_acc1 }) {
                    IUI_TEXT("Disposing an accordion branch cancels every child event listener automatically.",
                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                }
                IUI_ACCORDION(&(iui_accordion_t){ .title = "Accordion #2 — Nested Smooth Scroll", .badge = "144Hz", .open = app->cw_ln_acc2 }) {
                    IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .w = iui_pct(100.0f), .h = iui_rem(6.0f), .pad = iui_pad_trbl_rem(0.50f, 1.05f, 0.50f, 0.50f) }) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                            for (int k = 1; k <= 8; k++) {
                                char row_s[64];
                                snprintf(row_s, sizeof(row_s), "Scrollable item #%d — 0 layout passes while wheeling", k);
                                IUI_TEXT(row_s, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Resizable Split Panes (Horizontal & Vertical)",
                .subtitle = "Drag dividers to resize or double-click any handle to snap back to its default ratio.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Reset Split Ratios", .icon = IUI_ICON_LAYERS,
                    .variant = IUI_BTN_SURFACE, .on_click = cw_ln_on_reset_splits, .ud = app,
                });
                if (compact) {
                    iui_split_nodes_t vsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                        .vertical = true, .ratio = app->cw_ln_vsplit,
                        .default_ratio = 0.50f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = iui_pct(100.0f), .h = iui_rem(11.0f), .a11y_label = "Demo vertical split pane",
                    });
                    IUI_INTO(vsp.pane_a) {
                        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IUI_TEXT("Top Pane (drag divider below)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        }
                    }
                    IUI_INTO(vsp.pane_b) {
                        IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.55f, 1.05f, 0.55f, 0.55f) }) {
                            IUI_TEXT("Bottom Pane (double-click handle to reset)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                } else {
                    iui_split_nodes_t hsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                        .vertical = false, .ratio = app->cw_ln_hsplit,
                        .default_ratio = 0.44f, .min_ratio = 0.25f, .max_ratio = 0.75f,
                        .w = iui_pct(100.0f), .h = iui_rem(11.5f), .a11y_label = "Demo horizontal split pane",
                    });
                    IUI_INTO(hsp.pane_a) {
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.30f) },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.45f },
                        }) {
                            IUI_TEXT("Left Pane (H-Split)", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                            IUI_TEXT("Drag the divider horizontally or double-click to reset.", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                        }
                    }
                    IUI_INTO(hsp.pane_b) {
                        iui_split_nodes_t vsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                            .vertical = true, .ratio = app->cw_ln_vsplit,
                            .default_ratio = 0.50f, .min_ratio = 0.28f, .max_ratio = 0.72f,
                            .fill = true, .w = iui_pct(100.0f), .a11y_label = "Demo nested vertical split pane",
                        });
                        IUI_INTO(vsp.pane_a) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.65f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.45f },
                            }) {
                                IUI_TEXT("Top-Right Pane (V-Split)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                            }
                        }
                        IUI_INTO(vsp.pane_b) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_COL, .fill = true, .pad = iui_pad_rem(0.65f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f, .radius_rem = 0.45f },
                            }) {
                                IUI_TEXT("Bottom-Right Pane (V-Split)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                            }
                        }
                    }
                }
            }
            break;
        }

        case 8u: { /* data-views */
            IUI_GRID(&(iui_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = iui_rem(0.85f),
            }) {
                IUI_CARD(&(iui_card_t){ .title = "Key-Value Telemetry Rows", .elev = IUI_ELEV_1, .gap = iui_rem(0.45f) }) {
                    IUI_KV_ROW(&(iui_kv_row_t){ .key = "Core WASM",        .value = IUI_BENCH_CORE_WASM_PAREN_STR,   .tone = IUI_TONE_SUCCESS });
                    IUI_KV_ROW(&(iui_kv_row_t){ .key = "Signal Flush",     .value = IUI_BENCH_PAINT_NS_STR " / op",  .tone = IUI_TONE_ACCENT });
                    IUI_KV_ROW(&(iui_kv_row_t){ .key = "100k Virtual List",.value = IUI_BENCH_VSCROLL_US_STR,        .tone = IUI_TONE_DEFAULT });
                    IUI_KV_ROW(&(iui_kv_row_t){ .key = "Idle dGPU VRAM",   .value = "0 MiB",                         .tone = IUI_TONE_SUCCESS });
                }
                IUI_CARD(&(iui_card_t){ .title = "Vector Sparkline", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                    IUI_SPARKLINE(&(iui_sparkline_t){
                        .samples = app->cw_dv_spark_samples, .count = 16u,
                        .version_sig = app->cw_dv_spark_ver, .tone = IUI_TONE_ACCENT,
                        .area_fill = true, .w = iui_pct(100.0f), .h = iui_rem(5.0f),
                        .a11y_label = "Live data views vector sparkline",
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Push Live Sample", .icon = IUI_ICON_ZAP,
                        .variant = IUI_BTN_TINTED, .on_click = cw_dv_on_push_spark, .ud = app,
                    });
                }
            }

            IUI_CARD(&(iui_card_t){
                .title    = "Sortable Data Table",
                .subtitle = "Click any column header to sort ascending/descending; click a row to select.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.60f),
            }) {
                iui_node_t tsc = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f) } });
                iui_layout_in_t tli = *iui_node_get_layout(ctx, tsc);
                tli.scroll_x = true; tli.clip_overflow = true;
                iui_node_set_layout(ctx, tsc, &tli);
                IUI_INTO(tsc) {
                    IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(26.0f) } }) {
                        static const iui_table_col_t k_dc[4] = {
                            { "Subsystem", 1.3f, true }, { "Latency", 0.9f, true },
                            { "Memory",    1.0f, true }, { "Status",  0.9f, true },
                        };
                        static const char *const k_dr[4 * 4] = {
                            "Signal Graph",    IUI_BENCH_PAINT_NS_STR,   "SoA flat",   "Verified",
                            "Dirty Layout",    IUI_BENCH_SUBTREE_MS_STR, IUI_BENCH_SUBTREE_VISITS_STR " visits", "Verified",
                            "Virtual List",    IUI_BENCH_VSCROLL_US_STR, "O(visible)", "Verified",
                            "Kawase Backdrop", "0.42 ms",                "Pooled RT",  "Verified",
                        };
                        IUI_TABLE(&(iui_table_t){
                            .cols = k_dc, .col_count = 4u, .cells = k_dr, .row_count = 4u,
                            .selected_row = app->cw_dv_tbl_sel, .sort_col = app->cw_dv_tbl_sort,
                            .sort_asc = app->cw_dv_tbl_asc, .a11y_label = "Sortable subsystem metrics table",
                        });
                    }
                }
            }

            IUI_CARD(&(iui_card_t){
                .title    = "100,000-Row Virtualized List",
                .subtitle = "Scroll freely through 100,000 rows — only visible rows exist in the SoA scene graph.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.55f),
            }) {
                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_rem(10.5f) } }) {
                    (void)iui_build_vlist(ctx, &(iui_vlist_t){
                        .total_count    = app->cw_dv_vlist_total,
                        .selected_index = app->cw_dv_vlist_sel,
                        .row_height_rem = 2.0f,
                        .overscan       = 3u,
                        .fill           = true,
                        .w              = iui_pct(100.0f),
                        .a11y_label     = "100,000-row virtualized demo list",
                        .key_fn         = cw_dv_vlist_key,
                        .mount_row      = cw_dv_vlist_mount_row,
                        .ud             = app,
                    });
                }
            }

            IUI_GRID(&(iui_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                .gap  = iui_rem(0.85f),
            }) {
                IUI_CARD(&(iui_card_t){ .title = "Collapsible Tree View", .elev = IUI_ELEV_1, .gap = iui_rem(0.50f) }) {
                    IUI_TREE(&(iui_tree_t){
                        .items = app->cw_dv_tree_items, .count = 7u,
                        .selected_id = app->cw_dv_tree_sel, .h = iui_rem(10.0f),
                        .w = iui_pct(100.0f), .a11y_label = "Component wiki collapsible tree",
                    });
                }
                IUI_CARD(&(iui_card_t){ .title = "Drag-and-Drop Reorder List", .elev = IUI_ELEV_1, .gap = iui_rem(0.50f) }) {
                    IUI_DND_LIST(&(iui_dnd_list_t){
                        .items = app->cw_dv_dnd_items, .count = 4u,
                        .w = iui_pct(100.0f), .a11y_label = "Drag and drop reorder demo list",
                        .on_reorder = cw_dv_on_dnd, .ud = app,
                    });
                }
            }
            break;
        }

        case 9u: /* overlays-nav */
        default: {
            IUI_CARD(&(iui_card_t){
                .title    = "Live Overlay & Universal Navigation Triggers",
                .subtitle = "Trigger every frosted overlay, cascading menu, toast, tooltip, and keyboard nav overlay directly below.",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.80f),
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.85f, 0.60f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->cw_ov_status, &(iui_text_t){ .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                }

                IUI_TEXT("Layered Surfaces & Menus:", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Open Modal", .a11y_label = "Open Frosted Modal",
                        .icon = IUI_ICON_WINDOW, .variant = IUI_BTN_SOLID,
                        .on_click = cw_ov_modal_open, .ud = app,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Side Drawer", .a11y_label = "Toggle Side Drawer",
                        .icon = IUI_ICON_LAYERS, .variant = IUI_BTN_TINTED,
                        .on_click = cw_ov_drawer_tog, .ud = app,
                    });
                    app->cw_ov_pop_anchor = IUI_BUTTON(&(iui_btn_t){
                        .label = "Open Popover", .a11y_label = "Toggle Anchored Popover",
                        .icon = IUI_ICON_SPARKLES, .variant = IUI_BTN_SURFACE,
                        .on_click = cw_ov_popover_tog, .ud = app,
                    });
                    app->cw_ov_menu_anchor = IUI_BUTTON(&(iui_btn_t){
                        .label = "Context Menu", .a11y_label = "Open Cascading Context Menu",
                        .icon = IUI_ICON_MENU, .variant = IUI_BTN_OUTLINE,
                        .on_click = cw_ov_cmenu_open, .ud = app,
                    });
                }

                IUI_TEXT("Toasts, Tooltips & Universal DevTools:", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .wrap = true }) {
                    iui_node_t tip_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Hover Tooltip", .a11y_label = "Hover for viewport-clamped tooltip",
                        .icon = IUI_ICON_EYE, .variant = IUI_BTN_SURFACE,
                        .on_click = cw_ov_toast_ok, .ud = app,
                    });
                    if (app->tooltips) {
                        iui_tooltip_attach(app->tooltips, tip_btn, "Viewport-clamped tooltip (stays inside margins at any DPI)");
                    }
                    IUI_BUTTON(&(iui_btn_t){ .label = "Success Toast", .variant = IUI_BTN_SURFACE, .on_click = cw_ov_toast_ok,   .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Warn Toast",    .variant = IUI_BTN_SURFACE, .on_click = cw_ov_toast_warn, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = compact ? "Palette" : "Command Palette (Ctrl+K)", .a11y_label = "Open Command Palette", .icon = IUI_ICON_SEARCH, .variant = IUI_BTN_TINTED,  .on_click = cw_ov_palette,   .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = compact ? "Hints"   : "Vimium Hints (Ctrl+J)",    .a11y_label = "Toggle Vimium Hints",  .icon = IUI_ICON_ZAP,    .variant = IUI_BTN_OUTLINE, .on_click = cw_ov_hints,     .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = compact ? "Inspect" : "Inspector (Ctrl+Shift+I)", .a11y_label = "Toggle Element Inspector", .icon = IUI_ICON_EYE, .variant = IUI_BTN_OUTLINE, .on_click = cw_ov_inspector, .ud = app });
                }
            }

            IUI_MODAL(&(iui_modal_t){ .title = "Focus-Trapped Frosted Modal", .open = app->cw_ov_modal }) {
                IUI_TEXT("Tab cycles strictly inside this frosted dialog. Press Escape or click Close Modal to restore focus.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Close Modal", .variant = IUI_BTN_SOLID, .on_click = cw_ov_modal_close, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Push Toast",  .variant = IUI_BTN_SURFACE, .on_click = cw_ov_toast_ok,  .ud = app });
                }
            }
            IUI_DRAWER(&(iui_drawer_t){ .title = "Slide-In Frosted Drawer", .open = app->cw_ov_drawer }) {
                IUI_TEXT("Contextual side drawer with Dual Kawase blur, scrim dismiss, and Escape close.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_BUTTON(&(iui_btn_t){ .label = "Dismiss Drawer", .variant = IUI_BTN_SURFACE, .on_click = cw_ov_drawer_tog, .ud = app });
            }
            IUI_POPOVER(&(iui_popover_t){ .anchor = app->cw_ov_pop_anchor, .open = app->cw_ov_popover, .a11y_label = "Anchored demo popover" }) {
                IUI_TEXT("Anchored popover automatically flips near window edges. Tab through actions or past the last button to continue.",
                         &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Push Toast", .a11y_label = "Push Popover Toast", .variant = IUI_BTN_TINTED, .on_click = cw_ov_toast_ok, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Close Popover", .variant = IUI_BTN_GHOST, .on_click = cw_ov_popover_tog, .ud = app });
                }
            }
            break;
        }

        case 10u: { /* shader-canvas: Live 3-Mode Custom GPU Shader Playground */
            cw_sh_rt_t *srt = (cw_sh_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(cw_sh_rt_t));
            iui_shader_t sh = site_music_viz_register(ctx);
            if (srt) {
                srt->app         = app;
                srt->layout_base = iui_layout_stats(ctx).layout_pass_count;
                site_viz_init_frozen_pose(&srt->sim, 0, iui_sig_get_f32(ctx, app->cw_sh_intensity));
            }
            static const char *const k_sh_modes[3] = { "Spectrum", "Waveform", "Radial" };

            /* Forward-declared static helpers live just above cw_mount_playground */
            IUI_CARD(&(iui_card_t){
                .title    = "Live Custom GPU Shader Playground",
                .subtitle = "Real 4x MSAA RGBA16F fragment shader running across Vulkan SPIR-V, WebGPU WGSL, and WebGL2. Click the stage to cycle modes; toggle Play for display-rate pacing (0 layout passes).",
                .elev     = IUI_ELEV_2,
                .gap      = iui_rem(0.85f),
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .pad = iui_pad_xy_rem(0.85f, 0.55f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.45f },
                }) {
                    IUI_TEXT_BIND(app->cw_sh_status, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true, .fixed_box = true,
                    });
                }

                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.60f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_sh_modes, .count = 3u, .active = app->cw_sh_mode,
                        .a11y_label = "Shader Canvas visualizer mode",
                    });
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){
                        .label = "Animate (Display Rate)",
                        .checked = app->cw_sh_playing,
                    });
                }

                /* Live GPU Shader Stage (click or Space/Enter cycles modes!) */
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .h = iui_rem(compact ? 11.5f : 14.5f), .clip_overflow = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_1 },
                }) {
                    float init_p[IUI_SHADER_MAX_PARAMS];
                    site_viz_pack_params(srt ? &srt->sim : NULL,
                                         iui_sig_get_i32(ctx, app->cw_sh_mode), true,
                                         0.50f, iui_sig_get_f32(ctx, app->cw_sh_intensity),
                                         false, iui_rgba(0, 0, 0, 0), 0.96f, 0.22f, init_p);
                    iui_node_t cv = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
                        .shader              = sh,
                        .w                   = iui_pct(100.0f),
                        .h                   = iui_pct(100.0f),
                        .radius_rem          = 0.72f,
                        .animate_sig         = app->cw_sh_playing,
                        .on_frame            = cw_sh_on_frame,
                        .on_frame_ud         = srt,
                        .initial_params      = init_p,
                        .initial_param_count = IUI_SHADER_MAX_PARAMS,
                        .a11y_label          = "Live GPU Shader Canvas preview (click to cycle Spectrum, Waveform, Radial)",
                        .on_click            = cw_sh_on_cycle,
                        .on_click_ud         = app,
                    });
                    if (srt) {
                        srt->canvas = cv;
                        (void)iui_effect_create(ctx, cw_sh_sync_effect, srt);
                    }
                }

                IUI_GRID(&(iui_grid_t){
                    .cols = compact ? "1fr" : "1fr 1fr",
                    .gap  = iui_rem(0.85f),
                }) {
                    IUI_SLIDER(&(iui_slider_t){
                        .label = "Intensity", .value = app->cw_sh_intensity,
                        .min_val = 0.40f, .max_val = 1.40f, .step = 0.05f,
                    });
                    IUI_SLIDER(&(iui_slider_t){
                        .label = "Playback Speed", .value = app->cw_sh_speed,
                        .min_val = 0.50f, .max_val = 2.00f, .step = 0.10f,
                    });
                }
            }
            break;
        }
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  contract_grid;
} cw_page_bp_rt_t;

static void cw_page_bp_effect(iui_ctx_t *ctx, void *ud) {
    cw_page_bp_rt_t *rt = (cw_page_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!iui_node_is_alive(ctx, rt->contract_grid)) return;
    bool compact = (iui_node_breakpoint(ctx, rt->contract_grid) <= IUI_BP_SM);
    iui_layout_in_t gli = *iui_node_get_layout(ctx, rt->contract_grid);
    iui_grid_parse_tracks(compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                          gli.grid_cols, &gli.grid_col_count, &gli.grid_auto_fit, &gli.grid_auto_fit_track);
    iui_node_set_layout(ctx, rt->contract_grid, &gli);
}

typedef struct {
    site_app_t *app;
    iui_node_t  btn;
} cw_cat_btn_rt_t;

static void cw_cat_btn_sync(iui_ctx_t *ctx, void *ud) {
    cw_cat_btn_rt_t *rt = (cw_cat_btn_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->btn)) return;
    bool open = iui_sig_get_bool(ctx, rt->app->comp_sidebar_sig);
    iui_node_set_display(ctx, rt->btn, open ? IUI_DISPLAY_NONE : IUI_DISPLAY_FLEX);
}

/* ── Mount One Component Wiki Page (Header + Playground + C11 Snippet + API Table + WCAG Contract + Prev/Next) ── */
static void cw_mount_page_content(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx_i = iui_sig_get_i32(ctx, app->comp_idx_sig);
    uint32_t idx = (idx_i >= 0 && (uint32_t)idx_i < SITE_COMP_COUNT) ? (uint32_t)idx_i : 0u;
    const site_comp_page_t *pg = site_get_comp_page(idx);
    bool compact = (iui_node_breakpoint(ctx, parent) <= IUI_BP_SM);
    iui_node_t contract_grid = IUI_NODE_NULL;
    iui_node_t cat_btn = IUI_NODE_NULL;

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.75f, 0.45f, 1.5f, 0.45f)
                           : iui_pad_trbl_rem(0.25f, 1.0f, 2.0f, 0.35f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(1.00f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.95f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(68.0f) },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = pg->title,
                }) {
                    /* Breadcrumbs + Sidebar Toggle (shown only when sidebar is collapsed) */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        const char *bc[3] = { "Ignite UI", "Components", pg->category };
                        IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = bc, .count = 3u, .on_click = cw_on_bc_click, .ud = app });
                        cat_btn = IUI_BUTTON(&(iui_btn_t){
                            .label = "Catalog", .a11y_label = "Toggle component wiki sidebar",
                            .icon = IUI_ICON_MENU, .variant = IUI_BTN_GHOST,
                            .on_click = cw_on_toggle_sidebar, .ud = app,
                        });
                    }

                    /* Title & Subtitle (crisp lead hierarchy, zero duplicate eyebrow) */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                        iui_node_t h1 = IUI_TEXT(pg->title, &(iui_text_t){ .role = IUI_TYPE_H1, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                        iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, h1, 1u);
                        IUI_TEXT(pg->subtitle, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY,   .wrap = true, .selectable = true });
                        IUI_TEXT(pg->overview, &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                    }

                    /* Live Interactive Playground / Searchable Catalog */
                    cw_mount_playground(ctx, app, idx, compact);

                    /* Copyable Syntax-Highlighted Pure-C11 Usage Snippet */
                    site_build_code_card(ctx, app, pg->code_title, pg->code_snippet);

                    /* Structured API Options Table (on detail pages) */
                    if (pg->props && pg->prop_count > 0u) {
                        IUI_CARD(&(iui_card_t){
                            .title    = "Pure-C11 API Options",
                            .subtitle = "Designated-initializer struct fields — zero magic strings, checked at compile time.",
                            .elev     = IUI_ELEV_1,
                            .gap      = iui_rem(0.60f),
                        }) {
                            const char *cells[48];
                            uint32_t rc = pg->prop_count > 12u ? 12u : pg->prop_count;
                            for (uint32_t r = 0u; r < rc; r++) {
                                cells[r * 4u + 0u] = pg->props[r].name;
                                cells[r * 4u + 1u] = pg->props[r].type;
                                cells[r * 4u + 2u] = pg->props[r].def_val;
                                cells[r * 4u + 3u] = pg->props[r].desc;
                            }
                            static const iui_table_col_t k_ac[4] = {
                                { "Field",       1.0f, false },
                                { "C11 Type",    1.15f, false },
                                { "Default",     0.95f, false },
                                { "Description", 2.10f, false },
                            };
                            iui_node_t tsc = iui_build_box(ctx, &(iui_box_t){ .layout = { .w = iui_pct(100.0f) } });
                            iui_layout_in_t tli = *iui_node_get_layout(ctx, tsc);
                            tli.scroll_x = true; tli.clip_overflow = true;
                            iui_node_set_layout(ctx, tsc, &tli);
                            IUI_INTO(tsc) {
                                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(38.0f) } }) {
                                    IUI_TABLE(&(iui_table_t){
                                        .cols = k_ac, .col_count = 4u, .cells = cells, .row_count = rc,
                                        .a11y_label = "Component API options table",
                                    });
                                }
                            }
                        }
                    }

                    /* Keyboard & WCAG 2.2 AA+ Contract */
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr" : "repeat(auto-fit, minmax(16rem, 1fr))",
                        .gap  = iui_rem(0.85f),
                    }) {
                        contract_grid = iui_builder_parent(ctx);
                        IUI_CARD(&(iui_card_t){ .title = "Keyboard Contract", .elev = IUI_ELEV_1, .gap = iui_rem(0.45f) }) {
                            IUI_TEXT(pg->kb_contract, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                        IUI_CARD(&(iui_card_t){ .title = "WCAG 2.2 AA+ Contract", .elev = IUI_ELEV_1, .gap = iui_rem(0.45f) }) {
                            IUI_TEXT(pg->wcag_contract, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                        }
                    }

                    /* Prev / Next Component Page Footer */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .align_x = IUI_SPACE_BETWEEN, .wrap = true, .w = iui_pct(100.0f) }) {
                        if (idx > 0u) {
                            const site_comp_page_t *prev_pg = site_get_comp_page(idx - 1u);
                            IUI_BUTTON(&(iui_btn_t){
                                .label = compact ? "Previous" : prev_pg->short_label, .a11y_label = "Previous component page",
                                .icon = IUI_ICON_CHEVRON_LEFT, .variant = IUI_BTN_SURFACE,
                                .on_click = cw_on_prev, .ud = app,
                            });
                        } else {
                            IUI_SPACER();
                        }
                        if (idx + 1u < SITE_COMP_COUNT) {
                            const site_comp_page_t *next_pg = site_get_comp_page(idx + 1u);
                            IUI_BUTTON(&(iui_btn_t){
                                .label = compact ? "Next" : next_pg->short_label, .a11y_label = "Next component page",
                                .icon = IUI_ICON_CHEVRON_RIGHT, .variant = IUI_BTN_TINTED,
                                .on_click = cw_on_next, .ud = app,
                            });
                        }
                    }
                }
            }
        }
    }
    cw_page_bp_rt_t *bprt = (cw_page_bp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(cw_page_bp_rt_t));
    if (bprt) {
        bprt->app           = app;
        bprt->contract_grid = contract_grid;
        (void)iui_effect_create(ctx, cw_page_bp_effect, bprt);
    }
    cw_cat_btn_rt_t *crt = (cw_cat_btn_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(cw_cat_btn_rt_t));
    if (crt) {
        crt->app = app;
        crt->btn = cat_btn;
        (void)iui_effect_create(ctx, cw_cat_btn_sync, crt);
    }
}

static void cw_on_select_page_key(iui_ev_t *ev, void *ud) {
    if (!ev || (ev->key != IUI_KEY_ENTER && ev->key != IUI_KEY_SPACE)) return;
    ev->stop_propagation = true;
    ev->prevent_default  = true;
    cw_on_select_page(ev, ud);
}

/* ── Left Categorized Sidebar with Live Search Filter ── */
static void cw_sidebar_list_sync(iui_ctx_t *ctx, void *ud) {
    cw_slot_rt_t *rt = (cw_slot_rt_t *)ud;
    site_app_t *app = rt->app;
    int32_t active = iui_sig_get_i32(ctx, app->comp_idx_sig);
    const char *q  = iui_sig_get_str(ctx, app->cw_search_sig);
    if (!iui_node_is_alive(ctx, rt->host)) return;

    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);

        IUI_MOUNT(ctx, rt->host) {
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
                    IUI_BOX(&(iui_box_t){ .layout = { .pad = iui_pad_trbl_rem(0.50f, 0.20f, 0.14f, 0.30f) } }) {
                        IUI_TEXT(pg->category, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true });
                    }
                }
                bool sel = ((int32_t)i == active);
                iui_node_t b = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .gap = iui_rem(0.35f),
                                .pad = iui_pad_trbl_rem(0.36f, 0.50f, 0.36f, 0.28f),
                                .w = iui_pct(100.0f), .min_h = iui_rem(2.15f),
                                .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE,
                                .border_tok = IUI_TOK_NONE, .border_w = 0.0f,
                                .radius_rem = 0.38f },
                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = pg->title,
                });
                iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_SELECTED, sel);
                IUI_INTO(b) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .w = iui_grow(1.0f) }) {
                        iui_node_t bar = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .w = iui_px(2.0f), .h = iui_rem(1.10f), .no_shrink = true },
                            .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.10f },
                        });
                        iui_node_set_opacity(ctx, bar, sel ? 1.0f : 0.0f);
                        iui_node_set_pointer_events(ctx, bar, IUI_PE_NONE);
                        IUI_TEXT(pg->short_label, &(iui_text_t){
                            .role = IUI_TYPE_SMALL,
                            .fg_tok = sel ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                            .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                        });
                    }
                    if (sel) {
                        iui_node_t chv = IUI_ICON(IUI_ICON_CHEVRON_RIGHT, &(iui_icon_spec_t){
                            .size_rem = 0.80f, .fg_tok = IUI_TOK_ACCENT_FG,
                        });
                        iui_node_set_pointer_events(ctx, chv, IUI_PE_NONE);
                    }
                }
                iui_node_on(ctx, b, IUI_EV_CLICK,    false, cw_on_select_page,     &g_cw_nav_uds[i]);
                iui_node_on(ctx, b, IUI_EV_KEY_DOWN, false, cw_on_select_page_key, &g_cw_nav_uds[i]);
            }
            if (shown == 0u) {
                IUI_TEXT("No matching pages", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
            }
        }
        iui_scope_pop(ctx);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  sb_wrap;
    iui_node_t  sb_box;
    iui_node_t  sb_scroll;
} cw_sb_bp_rt_t;

static void cw_sb_bp_effect(iui_ctx_t *ctx, void *ud) {
    cw_sb_bp_rt_t *rt = (cw_sb_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool narrow = (iui_node_breakpoint(ctx, rt->sb_box) <= IUI_BP_MD);
    if (iui_node_is_alive(ctx, rt->sb_wrap)) {
        iui_layout_in_t wli = *iui_node_get_layout(ctx, rt->sb_wrap);
        wli.dir    = IUI_DIR_COL;
        wli.width  = narrow ? iui_pct(100.0f) : iui_auto();
        wli.height = narrow ? iui_auto() : iui_pct(100.0f);
        iui_node_set_layout(ctx, rt->sb_wrap, &wli);
    }
    if (iui_node_is_alive(ctx, rt->sb_box)) {
        iui_layout_in_t li = *iui_node_get_layout(ctx, rt->sb_box);
        li.width  = narrow ? iui_pct(100.0f) : iui_rem(16.0f);
        li.height = narrow ? iui_auto() : iui_pct(100.0f);
        iui_node_set_layout(ctx, rt->sb_box, &li);
    }
    if (iui_node_is_alive(ctx, rt->sb_scroll)) {
        iui_layout_in_t sli = *iui_node_get_layout(ctx, rt->sb_scroll);
        sli.height    = narrow ? iui_rem(11.0f) : iui_grow(1.0f);
        sli.flex_grow = narrow ? 0.0f : 1.0f;
        iui_node_set_layout(ctx, rt->sb_scroll, &sli);
    }
}

static void cw_mount_sidebar(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool narrow = (iui_node_breakpoint(ctx, parent) <= IUI_BP_MD);
    iui_node_t sb_wrap = IUI_NODE_NULL;
    iui_node_t sb_box = IUI_NODE_NULL;
    iui_node_t sb_scroll = IUI_NODE_NULL;

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL,
                        .w = narrow ? iui_pct(100.0f) : iui_auto(),
                        .h = narrow ? iui_auto() : iui_pct(100.0f),
                        .pad = narrow ? iui_pad_xy_rem(0.55f, 0.55f) : iui_pad_rem(0.0f) },
        }) {
            sb_wrap = iui_builder_parent(ctx);
            /* Floating Frosted Rounded Card Sidebar (1:1 Stonebreak Core) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL,
                            .w = narrow ? iui_pct(100.0f) : iui_rem(16.0f),
                            .h = narrow ? iui_auto() : iui_pct(100.0f),
                            .pad = iui_pad_xy_rem(0.85f, 0.90f), .gap = iui_rem(0.45f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Component Wiki Navigation",
            }) {
                sb_box = iui_builder_parent(ctx);
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .w = iui_pct(100.0f), .no_shrink = true },
                }) {
                    IUI_TEXT("COMPONENTS (" IUI_BENCH_COMPONENT_COUNT_STR ")", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                    });
                    iui_node_t cbtn = IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_CHEVRON_LEFT, .a11y_label = "Collapse component wiki sidebar",
                        .variant = IUI_BTN_GHOST, .on_click = cw_on_toggle_sidebar, .ud = app,
                    });
                    iui_node_t cic = iui_node_first_child(ctx, cbtn);
                    if (iui_node_is_alive(ctx, cic)) {
                        iui_node_set_icon(ctx, cic, IUI_ICON_CHEVRON_LEFT, 0.85f, IUI_TOK_FG_TERTIARY, iui_rgba(0, 0, 0, 0));
                    }
                    iui_layout_in_t cli = *iui_node_get_layout(ctx, cbtn);
                    cli.pad   = iui_pad_rem(0.24f);
                    cli.min_w = iui_rem(2.05f);
                    cli.min_h = iui_rem(2.05f);
                    cli.flex_shrink = 0.0f;
                    iui_node_set_layout(ctx, cbtn, &cli);
                    iui_style_t cst = *iui_node_get_style(ctx, cbtn);
                    cst.radius = iui_radii_all(99.0f);
                    iui_node_set_style(ctx, cbtn, &cst);
                }
                IUI_TEXTFIELD(&(iui_textfield_t){
                    .doc         = app->cw_search_doc,
                    .value_sig   = app->cw_search_sig,
                    .placeholder = "Filter...",
                    .a11y_label  = "Filter component sidebar",
                    .w           = iui_pct(100.0f),
                });
                IUI_SCROLL(&(iui_scroll_t){
                    .scroll_y = true, .fill = !narrow, .w = iui_pct(100.0f),
                    .h = narrow ? iui_rem(11.0f) : iui_grow(1.0f),
                    .pad = iui_pad_trbl_rem(0.20f, 0.50f, 0.25f, 0.0f),
                }) {
                    sb_scroll = iui_builder_parent(ctx);
                    iui_node_t list_col = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.20f), .w = iui_pct(100.0f) });
                    iui_alloc_t a = iui_alloc_default();
                    cw_slot_rt_t *rt = (cw_slot_rt_t *)iui_mem_calloc(&a, 1u, sizeof(cw_slot_rt_t));
                    if (rt) {
                        rt->app          = app;
                        rt->host         = list_col;
                        rt->parent_scope = iui_scope_current(ctx);
                        iui_on_cleanup(ctx, cw_slot_free, rt);
                        iui_effect_create(ctx, cw_sidebar_list_sync, rt);
                    }
                }
            }
        }
    }
    cw_sb_bp_rt_t *sbrt = (cw_sb_bp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(cw_sb_bp_rt_t));
    if (sbrt) {
        sbrt->app       = app;
        sbrt->sb_wrap   = sb_wrap;
        sbrt->sb_box    = sb_box;
        sbrt->sb_scroll = sb_scroll;
        (void)iui_effect_create(ctx, cw_sb_bp_effect, sbrt);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  outer;
    iui_node_t  sb_host;
    bool        was_narrow;
} cw_resize_rt_t;

static void cw_resize_effect(iui_ctx_t *ctx, void *ud) {
    cw_resize_rt_t *rt = (cw_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool narrow = (iui_node_breakpoint(ctx, rt->outer) <= IUI_BP_MD);
    if (narrow == rt->was_narrow) return;
    rt->was_narrow = narrow;
    IUI_UNTRACK(ctx) {
        if (iui_node_is_alive(ctx, rt->outer)) {
            iui_layout_in_t oli = *iui_node_get_layout(ctx, rt->outer);
            oli.dir   = narrow ? IUI_DIR_COL : IUI_DIR_ROW;
            oli.pad   = narrow ? iui_pad_rem(0.0f) : iui_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f);
            oli.gap_x = narrow ? iui_rem(0.0f) : iui_rem(1.75f);
            iui_node_set_layout(ctx, rt->outer, &oli);
        }
        if (iui_node_is_alive(ctx, rt->sb_host)) {
            iui_layout_in_t sli = *iui_node_get_layout(ctx, rt->sb_host);
            sli.height = narrow ? iui_auto() : iui_pct(100.0f);
            iui_node_set_layout(ctx, rt->sb_host, &sli);
        }
        iui_sig_set_bool(ctx, rt->app->comp_sidebar_sig, !narrow);
    }
}

static void components_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_bp_t bp = iui_node_breakpoint(ctx, parent);
    bool narrow = (bp <= IUI_BP_MD); /* < 48rem stacked responsive layout */
    iui_sig_set_bool(ctx, app->comp_sidebar_sig, !narrow);

    iui_node_t outer = IUI_NODE_NULL;
    iui_node_t sb_host = IUI_NODE_NULL;
    IUI_MOUNT(ctx, parent) {
        outer = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = narrow ? IUI_DIR_COL : IUI_DIR_ROW, .fill = true,
                        .w = iui_pct(100.0f), .h = iui_pct(100.0f),
                        .pad = narrow ? iui_pad_rem(0.0f) : iui_pad_trbl_rem(1.35f, 1.75f, 1.25f, 1.75f),
                        .gap = narrow ? iui_rem(0.0f) : iui_rem(1.75f) },
        });
        IUI_INTO(outer) {
            sb_host = IUI_SHOW(app->comp_sidebar_sig, cw_mount_sidebar, NULL, app);
            if (!narrow && !iui_node_is_null(sb_host)) {
                iui_layout_in_t sli = *iui_node_get_layout(ctx, sb_host);
                sli.height = iui_pct(100.0f);
                iui_node_set_layout(ctx, sb_host, &sli);
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_grow(1.0f), .h = iui_grow(1.0f) },
            }) {
                IUI_SWITCH(app->comp_idx_sig) {
                    for (int32_t c = 0; c < (int32_t)SITE_COMP_COUNT; c++) {
                        IUI_MATCH(c, cw_mount_page_content, app);
                    }
                    IUI_MATCH_DEFAULT(cw_mount_page_content, app);
                }
            }
        }
    }
    cw_resize_rt_t *rrt = (cw_resize_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(cw_resize_rt_t));
    if (rrt) {
        rrt->app        = app;
        rrt->outer      = outer;
        rrt->sb_host    = sb_host;
        rrt->was_narrow = narrow;
        (void)iui_effect_create(ctx, cw_resize_effect, rrt);
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_COMPONENTS_H */
