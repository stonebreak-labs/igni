#ifndef IGNITE_FLAGSHIP_SITE_SCENE_H
#define IGNITE_FLAGSHIP_SITE_SCENE_H

#include "site_state.h"
#include "site_docs_data.h"
#include "site_components_data.h"
#include "site_view_home.h"
#include "site_view_manifesto.h"
#include "site_view_components.h"
#include "site_view_examples.h"
#include "site_view_docs.h"
#include "site_view_benchmarks.h"
#include "site_view_studio.h"

/* ==================== Top Navigation Bar & Global Shell ==================== */

static void nav_on_home(iui_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_HOME, -1); }
static void nav_on_manifesto(iui_ev_t *ev, void *ud)  { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_MANIFESTO, -1); }
static void nav_on_components(iui_ev_t *ev, void *ud) { (void)ev; site_navigate_comp((site_app_t *)ud, -1); }
static void nav_on_examples(iui_ev_t *ev, void *ud)   { (void)ev; site_navigate_example((site_app_t *)ud, -1); }
static void nav_on_docs(iui_ev_t *ev, void *ud)       { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_DOCS, -1); }
static void nav_on_benchmarks(iui_ev_t *ev, void *ud) { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_BENCHMARKS, -1); }
static void nav_on_studio(iui_ev_t *ev, void *ud)     { (void)ev; site_navigate((site_app_t *)ud, SITE_ROUTE_STUDIO, -1); }
static void nav_on_search(iui_ev_t *ev, void *ud)     { (void)ev; iui_palette_open(((site_app_t *)ud)->palette); }

static void nav_on_theme_toggle(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void nav_on_theme_picker_toggle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool cur = iui_sig_get_bool(ev->ctx, app->theme_popover_open);
    iui_sig_set_bool(ev->ctx, app->theme_popover_open, !cur);
}

typedef struct {
    site_app_t        *app;
    iui_theme_preset_t preset;
} nav_preset_ud_t;

static nav_preset_ud_t g_nav_preset_uds[4];

static void nav_on_select_preset(iui_ev_t *ev, void *ud) {
    nav_preset_ud_t *pu = (nav_preset_ud_t *)ud;
    if (!pu || !pu->app) return;
    iui_theme_apply_preset(ev->ctx, pu->preset);
    iui_sig_set_bool(ev->ctx, pu->app->theme_popover_open, false);
}

static void nav_on_zoom_cycle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t zi = (iui_sig_get_i32(ev->ctx, app->zoom_idx_sig) + 1) % 3;
    iui_sig_set_i32(ev->ctx, app->zoom_idx_sig, zi);
    static const float k_zooms[3] = { 1.0f, 1.25f, 1.50f };
    iui_theme_set_zoom(ev->ctx, k_zooms[zi]);
    if (app->toasts) {
        static const char *const k_zmsg[3] = { "Font scale: 100%", "Font scale: 125%", "Font scale: 150%" };
        iui_toast_push(app->toasts, k_zmsg[zi], IUI_TONE_ACCENT, 1400u);
    }
}

static void nav_sync_active_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t r = iui_sig_get_i32(ctx, app->route_sig);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    if (iui_node_is_alive(ctx, app->topbar_node)) {
        iui_node_set_bg_color(ctx, app->topbar_node,
                              iui_rgba_a(tok->surface_card, tok->is_dark ? 0.86f : 0.90f));
    }

    for (uint32_t i = 0u; i < SITE_NAV_COUNT; i++) {
        if (!iui_node_is_alive(ctx, app->nav_btns[i])) continue;
        iui_style_t st = *iui_node_get_style(ctx, app->nav_btns[i]);
        if ((int32_t)i == r) {
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = IUI_TOK_SURFACE_TINTED;
            st.border_w   = 1.0f;
            st.border_tok = IUI_TOK_BORDER_STRONG;
        } else {
            st.bg_kind    = IUI_BG_NONE;
            st.bg_tok     = IUI_TOK_NONE;
            st.border_w   = 0.0f;
            st.border_tok = IUI_TOK_NONE;
        }
        iui_node_set_style(ctx, app->nav_btns[i], &st);
        iui_a11y_set_states(ctx, app->nav_btns[i], IUI_A11Y_STATE_SELECTED, (int32_t)i == r);
    }

    iui_theme_preset_t active_pr = iui_theme_get_preset(ctx);
    for (uint32_t p = 0u; p < 4u; p++) {
        bool sel = ((uint32_t)active_pr == p);
        if (iui_node_is_alive(ctx, app->theme_preset_rows[p])) {
            iui_style_t pst = *iui_node_get_style(ctx, app->theme_preset_rows[p]);
            pst.bg_kind    = sel ? IUI_BG_SOLID : IUI_BG_NONE;
            pst.bg_tok     = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE;
            pst.border_w   = sel ? 1.0f : 0.0f;
            pst.border_tok = sel ? IUI_TOK_BORDER_STRONG : IUI_TOK_NONE;
            iui_node_set_style(ctx, app->theme_preset_rows[p], &pst);
            iui_a11y_set_states(ctx, app->theme_preset_rows[p], IUI_A11Y_STATE_SELECTED, sel);
        }
        if (iui_node_is_alive(ctx, app->theme_preset_checks[p])) {
            iui_node_set_opacity(ctx, app->theme_preset_checks[p], sel ? 1.0f : 0.0f);
        }
    }
}

/* Command Palette Dispatcher (7 routes + 5 examples + 8 component wiki pages + 9 docs + 4 theme presets + zoom + devtools) */
static void site_on_palette_cmd(iui_ctx_t *ctx, uint32_t id, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (id < SITE_NAV_COUNT) {
        if (id == (uint32_t)SITE_ROUTE_COMPONENTS) {
            site_navigate_comp(app, 0);
        } else if (id == (uint32_t)SITE_ROUTE_EXAMPLES) {
            site_navigate_example(app, 0);
        } else {
            site_navigate(app, (site_route_t)id, -1);
        }
    } else if (id >= 100u && id < 100u + SITE_DOC_COUNT) {
        site_navigate(app, SITE_ROUTE_DOCS, (int32_t)(id - 100u));
    } else if (id >= 300u && id < 300u + SITE_COMP_COUNT) {
        site_navigate_comp(app, (int32_t)(id - 300u));
    } else if (id >= 400u && id < 400u + SITE_EX_COUNT) {
        site_navigate_example(app, (int32_t)(id - 400u));
    } else if (id == 200u) {
        iui_theme_toggle(ctx);
    } else if (id == 201u) {
        iui_theme_apply_preset(ctx, IUI_PRESET_IGNITE_CARBON);
    } else if (id == 202u) {
        iui_theme_apply_preset(ctx, IUI_PRESET_STUDIO_INDIGO);
    } else if (id == 203u) {
        iui_theme_apply_preset(ctx, IUI_PRESET_ALABASTER_LIGHT);
    } else if (id == 204u) {
        iui_theme_apply_preset(ctx, IUI_PRESET_WARM_PAPER);
    } else if (id == 210u) {
        iui_theme_set_zoom(ctx, 1.0f);
        iui_sig_set_i32(ctx, app->zoom_idx_sig, 0);
    } else if (id == 211u) {
        iui_theme_set_zoom(ctx, 1.25f);
        iui_sig_set_i32(ctx, app->zoom_idx_sig, 1);
    } else if (id == 212u) {
        iui_theme_set_zoom(ctx, 1.50f);
        iui_sig_set_i32(ctx, app->zoom_idx_sig, 2);
    } else if (id == 220u) {
        iui_hints_toggle(app->hints);
    } else if (id == 221u) {
        iui_inspector_toggle(app->inspector);
    }
}

static inline bool site_app_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    (void)ctx; (void)dt_sec; (void)ud;
    return false; /* 0% idle CPU when no spring or smooth-scroll animation is active! */
}

static void site_app_cleanup_docs(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    ex_cleanup_docs(app);
    if (iui_doc_is_alive(app->ctx, app->cw_search_doc)) iui_doc_destroy(app->ctx, app->cw_search_doc);
    if (iui_doc_is_alive(app->ctx, app->cw_tf_doc))     iui_doc_destroy(app->ctx, app->cw_tf_doc);
    if (iui_doc_is_alive(app->ctx, app->cw_ed_doc))     iui_doc_destroy(app->ctx, app->cw_ed_doc);
    if (iui_doc_is_alive(app->ctx, app->doc5_editor_doc)) iui_doc_destroy(app->ctx, app->doc5_editor_doc);
    if (iui_doc_is_alive(app->ctx, app->studio_doc))    iui_doc_destroy(app->ctx, app->studio_doc);
}

static void site_app_mount_into(iui_ctx_t *ctx, iui_win_t win, iui_node_t mount_root, site_app_t *app) {
    char saved_init_route[128];
    snprintf(saved_init_route, sizeof(saved_init_route), "%s", app->initial_route);
    memset(app, 0, sizeof(*app));
    snprintf(app->initial_route, sizeof(app->initial_route), "%s", saved_init_route);
    app->ctx = ctx;
    app->win = win;

    /* Initialize core navigation & section signals */
    app->route_sig          = iui_sig_i32(ctx, (int32_t)SITE_ROUTE_HOME);
    app->comp_idx_sig       = iui_sig_i32(ctx, 0);
    app->ex_idx_sig         = iui_sig_i32(ctx, 0);
    app->doc_idx_sig        = iui_sig_i32(ctx, 0);
    app->zoom_idx_sig       = iui_sig_i32(ctx, 0);
    app->comp_sidebar_sig   = iui_sig_bool(ctx, true);
    app->ex_sidebar_sig     = iui_sig_bool(ctx, true);
    app->docs_sidebar_sig   = iui_sig_bool(ctx, true);
    app->theme_popover_open = iui_sig_bool(ctx, false);

    /* Home Live Reactive Card Playground & Peer Comparison */
    app->home_radius       = iui_sig_f32(ctx, 12.0f);
    app->home_opacity      = iui_sig_f32(ctx, 1.0f);
    app->home_elev         = iui_sig_i32(ctx, 2);
    app->home_accent       = iui_sig_bool(ctx, true);
    app->home_paint_ops    = iui_sig_i32(ctx, 0);
    app->home_preview_meta = iui_memo_str(ctx, home_compute_meta, app);
    app->home_proof_txt    = iui_memo_str(ctx, home_compute_proof, app);
    app->home_peer_idx     = iui_sig_i32(ctx, 0);

    /* Manifesto Interactive Pipeline & Live Self-Auditor state */
    app->man_pipe_mode       = iui_sig_i32(ctx, 0);
    app->man_audit_runs      = iui_sig_i32(ctx, 0);
    app->man_audit_nodes     = iui_sig_str(ctx, "--");
    app->man_audit_overflows = iui_sig_str(ctx, "--");
    app->man_audit_text_ov   = iui_sig_str(ctx, "--");
    app->man_audit_overlaps  = iui_sig_str(ctx, "--");
    app->man_audit_contrast  = iui_sig_str(ctx, "--");
    app->man_audit_targets   = iui_sig_str(ctx, "--");
    app->man_audit_summary   = iui_sig_str(ctx, "Click Run Live Audit to inspect every node on this page.");
    app->man_audit_json      = iui_sig_str(ctx, "{\"status\":\"ready\",\"hint\":\"Click Run Live Audit above\"}");

    /* Dedicated Component Wiki (#/components & #/components/<slug>) */
    app->cw_search_doc = iui_doc_create(ctx, "");
    app->cw_search_sig = iui_sig_str(ctx, "");
    app->cw_cat_filter = iui_sig_i32(ctx, 0);

    /* Component Page 1: Buttons */
    app->cw_btn_variant  = iui_sig_i32(ctx, 0);
    app->cw_btn_disabled = iui_sig_bool(ctx, false);
    app->cw_btn_icon     = iui_sig_bool(ctx, true);
    app->cw_btn_clicks   = iui_sig_i32(ctx, 0);
    app->cw_btn_status   = iui_memo_str(ctx, cw_btn_compute_status, app);

    /* Component Page 2: Selection */
    app->cw_sel_chk     = iui_sig_bool(ctx, true);
    app->cw_sel_sw      = iui_sig_bool(ctx, true);
    app->cw_sel_radio   = iui_sig_i32(ctx, 0);
    app->cw_sel_seg     = iui_sig_i32(ctx, 0);
    app->cw_sel_drop    = iui_sig_i32(ctx, 0);
    app->cw_sel_ops     = iui_sig_i32(ctx, 0);
    app->cw_sel_readout = iui_memo_str(ctx, cw_sel_compute_readout, app);

    /* Component Page 3: Sliders & Progress (1 shared float signal) */
    app->cw_sl_val      = iui_sig_f32(ctx, 0.68f);
    app->cw_sl_readout  = iui_memo_str(ctx, cw_sl_compute_readout, app);
    app->cw_sl_ring_lbl = iui_memo_str(ctx, cw_sl_compute_ring_lbl, app);

    /* Component Page 4: Text Inputs & Code Editor */
    app->cw_tf_doc   = iui_doc_create(ctx, "Ignite UI v0.1.0 — Pure ISO C11");
    app->cw_tf_val   = iui_sig_str(ctx, "Ignite UI v0.1.0 — Pure ISO C11");
    app->cw_tf_stats = iui_memo_str(ctx, cw_tf_compute_stats, app);
    app->cw_ed_doc   = iui_doc_create(ctx,
        "/* Live Component Wiki C11 Editor (iui_doc_t) */\n"
        "#include <igniteui/igniteui.h>\n"
        "\n"
        "static void mount_badge(iui_ctx_t *ctx, iui_node_t root) {\n"
        "    IUI_MOUNT(ctx, root) {\n"
        "        IUI_BADGE(&(iui_badge_t){ .text = \"Zero UAF\", .tone = IUI_TONE_SUCCESS });\n"
        "    }\n"
        "}\n");
    app->cw_ed_stats = iui_memo_str(ctx, cw_ed_compute_stats, app);

    /* Component Page 5: Layout & Nav */
    app->cw_ln_tab    = iui_sig_i32(ctx, 0);
    app->cw_ln_chip   = iui_sig_i32(ctx, 0);
    app->cw_ln_acc1   = iui_sig_bool(ctx, true);
    app->cw_ln_acc2   = iui_sig_bool(ctx, false);
    app->cw_ln_hsplit = iui_sig_f32(ctx, 0.44f);
    app->cw_ln_vsplit = iui_sig_f32(ctx, 0.50f);
    app->cw_ln_bc_txt = iui_sig_str(ctx, "Click any breadcrumb segment above to inspect its callback.");

    /* Component Page 6: Data Views */
    app->cw_dv_tbl_sel     = iui_sig_i32(ctx, 0);
    app->cw_dv_tbl_sort    = iui_sig_i32(ctx, -1);
    app->cw_dv_tbl_asc     = iui_sig_bool(ctx, true);
    app->cw_dv_spark_ver   = iui_sig_i32(ctx, 1);
    static const float k_dv_sp[16] = { 28, 34, 31, 42, 48, 39, 52, 46, 55, 61, 53, 58, 64, 59, 66, 62 };
    memcpy(app->cw_dv_spark_samples, k_dv_sp, sizeof(k_dv_sp));
    app->cw_dv_vlist_total = iui_sig_i32(ctx, 100000);
    app->cw_dv_vlist_sel   = iui_sig_i32(ctx, 0);
    app->cw_dv_tree_sel    = iui_sig_i32(ctx, 3);
    app->cw_dv_tree_items[0] = (iui_tree_item_t){ 1u, 0u, "components",    "35",   IUI_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[1] = (iui_tree_item_t){ 2u, 1u, "controls",      "8",    IUI_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[2] = (iui_tree_item_t){ 3u, 2u, "button.c",      "WCAG", IUI_ICON_CODE,   false, false };
    app->cw_dv_tree_items[3] = (iui_tree_item_t){ 4u, 2u, "slider.c",      "144Hz",IUI_ICON_CODE,   false, false };
    app->cw_dv_tree_items[4] = (iui_tree_item_t){ 5u, 1u, "overlays",      "9",    IUI_ICON_FOLDER, true,  true  };
    app->cw_dv_tree_items[5] = (iui_tree_item_t){ 6u, 5u, "modal.c",       "Trap", IUI_ICON_CODE,   false, false };
    app->cw_dv_tree_items[6] = (iui_tree_item_t){ 7u, 5u, "palette.c",     "CtrlK",IUI_ICON_CODE,   false, false };
    app->cw_dv_dnd_items[0] = "1. Static Lint Gate";
    app->cw_dv_dnd_items[1] = "2. ASan + UBSan Suite";
    app->cw_dv_dnd_items[2] = "3. 756x Overflow Matrix";
    app->cw_dv_dnd_items[3] = "4. Vulkan 4x MSAA Diff";

    /* Component Page 7: Overlays & Nav */
    app->cw_ov_modal   = iui_sig_bool(ctx, false);
    app->cw_ov_drawer  = iui_sig_bool(ctx, false);
    app->cw_ov_popover = iui_sig_bool(ctx, false);
    app->cw_ov_status  = iui_sig_str(ctx, "Ready - click any overlay trigger below (Escape dismisses active overlay).");

    /* Section 3b: Real App Examples Showcase (#/examples/<slug>) */
    ex_init_state(ctx, app);

    /* Docs embedded live demos */
    app->doc0_clicks      = iui_sig_i32(ctx, 1);
    app->doc0_energy      = iui_sig_f32(ctx, 0.72f);
    app->doc0_summary     = iui_memo_str(ctx, doc0_compute_summary, app);

    app->doc1_rev         = iui_sig_i32(ctx, 0);
    app->doc1_pool_txt    = iui_memo_str(ctx, doc1_compute_pool, app);

    app->doc2_show_panel  = iui_sig_bool(ctx, true);
    app->doc2_paint_pulse = iui_sig_i32(ctx, 0);
    app->doc2_list.count    = 3u;
    app->doc2_list.next_key = 4u;
    app->doc2_list.items[0] = (site_for_item_t){ 1u, "Signal Atom #1",  88 };
    app->doc2_list.items[1] = (site_for_item_t){ 2u, "Derived Memo #2", 95 };
    app->doc2_list.items[2] = (site_for_item_t){ 3u, "Effect Binding #3", 99 };
    app->doc2_list_sig   = iui_sig_ptr(ctx, &app->doc2_list);
    app->doc2_status_txt = iui_memo_str(ctx, doc2_compute_status, app);

    app->doc3_cols_mode = iui_sig_i32(ctx, 2);
    app->doc3_gap_mode  = iui_sig_i32(ctx, 1);

    app->doc4_elev   = iui_sig_i32(ctx, 2);
    app->doc4_blur   = iui_sig_f32(ctx, 18.0f);
    app->doc4_radial = iui_sig_bool(ctx, false);

    app->doc5_editor_doc = iui_doc_create(ctx,
        "/* Live Gap-Buffer Editor (iui_doc_t) */\n"
        "#include <igniteui/igniteui.h>\n"
        "\n"
        "static int32_t ignite_hz(void) {\n"
        "    const char *mode = \"4x MSAA Linear\";\n"
        "    return 144; /* zero layout passes */\n"
        "}\n");
    app->doc5_metrics_txt = iui_memo_str(ctx, doc5_compute_metrics, app);

    app->doc6_tab     = iui_sig_i32(ctx, 0);
    app->doc6_seg     = iui_sig_i32(ctx, 0);
    app->doc6_sel     = iui_sig_i32(ctx, 0);
    app->doc6_chk     = iui_sig_bool(ctx, true);
    app->doc6_sw      = iui_sig_bool(ctx, true);
    app->doc6_prog    = iui_sig_f32(ctx, 0.78f);
    app->doc6_acc     = iui_sig_bool(ctx, true);
    app->doc6_modal   = iui_sig_bool(ctx, false);
    app->doc6_drawer  = iui_sig_bool(ctx, false);
    app->doc6_popover = iui_sig_bool(ctx, false);

    app->doc7_wcag_txt = iui_memo_str(ctx, doc7_compute_wcag, app);

    /* Benchmarks live runner (starts clean & empty until user clicks a live benchmark) */
    app->bench_sig_status  = iui_sig_str(ctx, "Ready - click 'Run 10,000-Signal Reactive Flush' to benchmark live.");
    app->bench_node_status = iui_sig_str(ctx, "Ready - click 'Mount & Dispose 1,000 Retained Nodes' to measure SoA pools.");
    app->bench_spark_ver   = iui_sig_i32(ctx, 0);
    app->bench_has_data    = iui_sig_bool(ctx, false);
    memset(app->bench_samples, 0, sizeof(app->bench_samples));

    /* Real Live Token, Audit & Causal Trace Developer Studio */
    const iui_theme_t *init_th = iui_ctx_theme(ctx);
    app->studio_file_idx      = iui_sig_i32(ctx, 0);
    app->studio_tree_sel      = iui_sig_i32(ctx, 2);
    app->studio_h_split       = iui_sig_f32(ctx, 0.28f);
    app->studio_v_split       = iui_sig_f32(ctx, 0.56f);
    app->studio_bottom_tab    = iui_sig_i32(ctx, 0);
    app->studio_font_px       = iui_sig_f32(ctx, init_th ? init_th->base_font_px : 15.0f);
    app->studio_radius_px     = iui_sig_f32(ctx, init_th ? init_th->corner_radius : 8.0f);
    app->studio_wcag_pri      = iui_memo_str(ctx, studio_compute_wcag_pri, app);
    app->studio_wcag_acc      = iui_memo_str(ctx, studio_compute_wcag_acc, app);
    app->studio_wcag_btn      = iui_memo_str(ctx, studio_compute_wcag_btn, app);
    app->studio_trace_summary = iui_sig_str(ctx, "Causal trace active in Studio — click Refresh Trace after interacting.");
    app->studio_trace_text    = iui_sig_str(ctx, "");
    app->studio_audit_badge   = iui_sig_str(ctx, "Ready");
    app->studio_audit_tone    = iui_sig_i32(ctx, (int32_t)IUI_TONE_DEFAULT);
    app->studio_audit_summary = iui_sig_str(ctx, "Click Run Audit to execute iui_audit_window() live on Studio.");
    app->studio_audit_json    = iui_sig_str(ctx, "{\"status\":\"ready\"}");
    app->studio_vlist_total   = iui_sig_i32(ctx, 100000);
    app->studio_vlist_sel     = iui_sig_i32(ctx, 0);
    app->studio_vlist_info    = iui_sig_str(ctx, "100,000-row O(visible) virtualization benchmark — scroll to inspect live mounted slot count.");
    app->studio_active_file   = iui_sig_str(ctx, site_get_studio_file(0u)->path);
    app->studio_doc           = iui_doc_create(ctx, site_get_studio_file(0u)->source);
    app->studio_status_txt    = iui_memo_str(ctx, studio_compute_status, app);

    app->studio_tree_items[0] = (iui_tree_item_t){ 1u, 0u, "examples",           "v0.1.0", IUI_ICON_FOLDER, true,  true  };
    app->studio_tree_items[1] = (iui_tree_item_t){ 2u, 1u, "hello_app.c",        "C11",    IUI_ICON_CODE,   false, false };
    app->studio_tree_items[2] = (iui_tree_item_t){ 3u, 1u, "sysmon.c",           "Linux",  IUI_ICON_CODE,   false, false };
    app->studio_tree_items[3] = (iui_tree_item_t){ 4u, 1u, "notes.c",            "App",    IUI_ICON_CODE,   false, false };
    app->studio_tree_items[4] = (iui_tree_item_t){ 5u, 1u, "reactive_signals.c", "Signals",IUI_ICON_CODE,   false, false };
    app->studio_tree_items[5] = (iui_tree_item_t){ 6u, 1u, "Makefile",           "Build",  IUI_ICON_FILE,   false, false };

    iui_on_cleanup(ctx, site_app_cleanup_docs, app);

    /* Apply initial route (CLI --route or browser window.location.hash) before mounting! */
    if (app->initial_route[0]) {
        site_apply_hash(app, app->initial_route);
    }
#ifdef __wasm__
    else {
        const char *h = iui_wasm_initial_hash();
        if (h && h[0]) site_apply_hash(app, h);
    }
#else
    else {
        site_sync_browser_route(app, SITE_ROUTE_HOME, 0u, 0u, 0u, false);
    }
#endif

    /* Lazy Per-Window Services (M9 Ergonomics — shared seamlessly with IUI_CODE_BLOCK copy toasts) */
    app->cmenu     = iui_win_menu(ctx, win);
    app->tooltips  = iui_win_tooltips(ctx, win);
    app->toasts    = iui_win_toasts(ctx, win);
    app->palette   = iui_win_palette(ctx, win);
    app->hints     = iui_win_hints(ctx, win);
    app->inspector = iui_win_inspector(ctx, win);

    /* Clear any prior commands on hot-reload before indexing routes, examples, components, docs & theme presets */
    iui_palette_clear_cmds(app->palette);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_HOME,       "Navigate", "Home — Overview",            "#/",           site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_MANIFESTO,  "Navigate", "Engineering Manifesto",      "#/manifesto",  site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_COMPONENTS, "Navigate", "Component Wiki (36)",        "#/components", site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_EXAMPLES,   "Navigate", "Real App Examples (5)",      "#/examples",   site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_DOCS,       "Navigate", "Documentation Wiki",         "#/docs",       site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_BENCHMARKS, "Navigate", "Live Benchmarks & Stress",   "#/benchmarks", site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, (uint32_t)SITE_ROUTE_STUDIO,     "Navigate", "Developer Studio",           "#/studio",     site_on_palette_cmd, app);
    for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
        const site_ex_page_t *ep = site_get_ex_page(i);
        iui_palette_add_cmd(app->palette, 400u + i, "Examples", ep->short_label, ep->slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
        const site_comp_page_t *cp = site_get_comp_page(i);
        iui_palette_add_cmd(app->palette, 300u + i, "Components", cp->title, cp->slug, site_on_palette_cmd, app);
    }
    for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
        const site_doc_page_t *pg = site_get_doc_page(i);
        iui_palette_add_cmd(app->palette, 100u + i, "Docs", pg->title, pg->slug, site_on_palette_cmd, app);
    }
    iui_palette_add_cmd(app->palette, 200u, "Theme", "Toggle Dark / Light Theme",        "T",            site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 201u, "Theme", "Preset: Ignite Carbon (Dark)",     "Carbon",       site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 202u, "Theme", "Preset: Studio Indigo (Dark)",     "Indigo",       site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 203u, "Theme", "Preset: Alabaster Light",          "Alabaster",    site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 204u, "Theme", "Preset: Warm Paper (Light)",       "Paper",        site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 210u, "Zoom",  "Font Scale 100%",                  "Ctrl+0",       site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 211u, "Zoom",  "Font Scale 125%",                  "125%",         site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 212u, "Zoom",  "Font Scale 150%",                  "150%",         site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 220u, "DevTools", "Toggle Vimium Hints",           "Ctrl+J",       site_on_palette_cmd, app);
    iui_palette_add_cmd(app->palette, 221u, "DevTools", "Toggle Element Inspector",      "Ctrl+Shift+I", site_on_palette_cmd, app);

    float init_w = 1280.0f, init_h = 800.0f;
    iui_win_size(ctx, win, &init_w, &init_h);
    bool nav_compact = (iui_breakpoint(iui_ctx_tokens(ctx), init_w) <= IUI_BP_SM);

    iui_node_t root = !iui_node_is_null(mount_root) ? mount_root : iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI Flagship Site",
        }) {
            /* ── Sticky Frosted Top Navigation Bar (1 row on desktop even at 18px; compact on mobile) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true,
                            .gap = iui_rem(nav_compact ? 0.30f : 0.35f),
                            .pad = nav_compact ? iui_pad_xy_rem(0.50f, 0.30f) : iui_pad_xy_rem(0.70f, 0.38f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .elev = IUI_ELEV_1, .backdrop_blur = 16.0f, .z_index = 20 },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Primary Navigation",
            }) {
                app->topbar_node = iui_builder_parent(ctx);

                /* Brand Logo + Title */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(1.75f), .h = iui_rem(1.75f),
                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.42f },
                    }) {
                        site_build_brand_emblem(ctx, 1.05f, true);
                    }
                    IUI_TEXT("Ignite UI", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                    if (!nav_compact) {
                        IUI_BADGE(&(iui_badge_t){ .text = "v0.1.0", .tone = IUI_TONE_ACCENT });
                    }
                }

                /* Section Navigation Tabs (7 top-level routes) */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(nav_compact ? 0.12f : 0.14f), .align_y = IUI_CENTER, .wrap = true }) {
                    static const char *const k_nav_lbls[SITE_NAV_COUNT] = {
                        "Home", "Manifesto", "Components", "Examples", "Docs", "Benchmarks", "Studio"
                    };
                    iui_ev_fn nav_fns[SITE_NAV_COUNT] = {
                        nav_on_home, nav_on_manifesto, nav_on_components, nav_on_examples,
                        nav_on_docs, nav_on_benchmarks, nav_on_studio
                    };
                    for (uint32_t ni = 0u; ni < SITE_NAV_COUNT; ni++) {
                        iui_node_t nb = IUI_BUTTON(&(iui_btn_t){
                            .label = k_nav_lbls[ni], .variant = IUI_BTN_GHOST, .on_click = nav_fns[ni], .ud = app,
                        });
                        iui_layout_in_t nli = *iui_node_get_layout(ctx, nb);
                        nli.pad = nav_compact ? iui_pad_xy_rem(0.45f, 0.28f) : iui_pad_xy_rem(0.52f, 0.34f);
                        iui_node_set_layout(ctx, nb, &nli);
                        app->nav_btns[ni] = nb;
                    }
                }

                /* Utility Cluster: Search (Ctrl+K), Theme Preset Picker, Dark/Light Toggle, Font Scale */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.25f), .align_y = IUI_CENTER, .wrap = true }) {
                    iui_node_t sb = nav_compact
                        ? IUI_ICON_BUTTON(&(iui_icon_btn_t){
                              .icon = IUI_ICON_SEARCH,
                              .a11y_label = "Search docs, components and commands (Ctrl+K)",
                              .tooltip = "Open Command Palette (Ctrl+K)",
                              .variant = IUI_BTN_SURFACE, .on_click = nav_on_search, .ud = app,
                          })
                        : IUI_BUTTON(&(iui_btn_t){
                              .label = "Search", .a11y_label = "Search docs, components and commands (Ctrl+K)",
                              .icon = IUI_ICON_SEARCH, .variant = IUI_BTN_SURFACE,
                              .on_click = nav_on_search, .ud = app,
                          });
                    if (!nav_compact) {
                        iui_layout_in_t sli = *iui_node_get_layout(ctx, sb);
                        sli.pad = iui_pad_xy_rem(0.60f, 0.34f);
                        iui_node_set_layout(ctx, sb, &sli);
                    }
                    iui_tooltip_attach(app->tooltips, sb, "Open Command Palette (Ctrl+K)");

                    app->theme_picker_anchor = nav_compact
                        ? IUI_ICON_BUTTON(&(iui_icon_btn_t){
                              .icon = IUI_ICON_SPARKLES, .a11y_label = "Theme preset picker",
                              .tooltip = "Switch among 4 built-in color palettes",
                              .variant = IUI_BTN_SURFACE, .on_click = nav_on_theme_picker_toggle, .ud = app,
                          })
                        : IUI_BUTTON(&(iui_btn_t){
                              .label = "Themes", .a11y_label = "Theme preset picker",
                              .icon = IUI_ICON_SPARKLES, .variant = IUI_BTN_SURFACE,
                              .on_click = nav_on_theme_picker_toggle, .ud = app,
                          });
                    if (!nav_compact) {
                        iui_layout_in_t tli = *iui_node_get_layout(ctx, app->theme_picker_anchor);
                        tli.pad = iui_pad_xy_rem(0.60f, 0.34f);
                        iui_node_set_layout(ctx, app->theme_picker_anchor, &tli);
                        IUI_INTO(app->theme_picker_anchor) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_rem(0.55f), .h = iui_rem(0.55f) },
                                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.28f },
                            }) {}
                        }
                    }
                    iui_tooltip_attach(app->tooltips, app->theme_picker_anchor,
                                       "Switch among 4 built-in color palettes");

                    iui_node_t tb = IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_SUN_MOON, .a11y_label = "Toggle Dark or Light theme",
                        .tooltip = "Toggle Dark / Light theme", .variant = IUI_BTN_SURFACE,
                        .on_click = nav_on_theme_toggle, .ud = app,
                    });
                    iui_tooltip_attach(app->tooltips, tb, "Switch between Dark and Light themes");

                    iui_node_t zb = IUI_BUTTON(&(iui_btn_t){
                        .label = "Aa", .a11y_label = "Cycle font scale 100% 125% 150%",
                        .variant = IUI_BTN_SURFACE, .on_click = nav_on_zoom_cycle, .ud = app,
                    });
                    {
                        iui_layout_in_t zli = *iui_node_get_layout(ctx, zb);
                        zli.pad = iui_pad_xy_rem(0.50f, 0.34f);
                        iui_node_set_layout(ctx, zb, &zli);
                    }
                    iui_tooltip_attach(app->tooltips, zb, "Cycle text scale (100% / 125% / 150%)");
                }
            }

            /* ── Live Theme Preset Picker Popover (4 Curated Palettes, 0 Layout Passes!) ── */
            IUI_POPOVER(&(iui_popover_t){
                .open       = app->theme_popover_open,
                .anchor     = app->theme_picker_anchor,
                .side       = IUI_SIDE_BOTTOM,
                .max_w      = iui_rem(18.5f),
                .a11y_label = "Theme preset menu",
            }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("THEME PRESETS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                    static const char *const k_pr_names[4] = {
                        "Ignite Carbon", "Studio Indigo", "Alabaster Light", "Warm Paper"
                    };
                    static const char *const k_pr_descs[4] = {
                        "Dark - Carbon + Ember", "Dark - Graphite + Indigo",
                        "Light - Porcelain + Ember", "Light - Ivory + Terracotta"
                    };
                    for (uint32_t p = 0u; p < 4u; p++) {
                        iui_theme_t pth;
                        iui_theme_init_preset(&pth, (iui_theme_preset_t)p);
                        g_nav_preset_uds[p].app    = app;
                        g_nav_preset_uds[p].preset = (iui_theme_preset_t)p;

                        iui_node_t pr_row = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                        .gap = iui_rem(0.55f), .pad = iui_pad_xy_rem(0.55f, 0.40f),
                                        .w = iui_pct(100.0f), .min_h = iui_rem(2.50f) },
                            .style  = { .radius_rem = 0.45f },
                            .role   = IUI_A11Y_ROLE_MENUITEM, .a11y_label = k_pr_names[p],
                        });
                        IUI_INTO(pr_row) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER }) {
                                /* Single-source-of-truth preview swatch derived from iui_theme_init_preset() */
                                iui_node_t sw = iui_build_box(ctx, &(iui_box_t){
                                    .layout = { .w = iui_rem(1.45f), .h = iui_rem(1.45f),
                                                .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                                    .style  = { .border_tok = IUI_TOK_BORDER_STRONG, .border_w = 1.0f,
                                                .radius_rem = 0.40f },
                                });
                                iui_node_set_bg_color(ctx, sw, pth.bg_card);
                                IUI_INTO(sw) {
                                    iui_node_t dot = iui_build_box(ctx, &(iui_box_t){
                                        .layout = { .w = iui_rem(0.65f), .h = iui_rem(0.65f) },
                                        .style  = { .radius_rem = 0.35f },
                                    });
                                    iui_node_set_bg_color(ctx, dot, pth.accent);
                                }

                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.05f) }) {
                                    IUI_TEXT(k_pr_names[p], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
                                    IUI_TEXT(k_pr_descs[p], &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                                }
                            }
                            app->theme_preset_checks[p] = IUI_ICON(IUI_ICON_CHECK, &(iui_icon_spec_t){
                                .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG,
                            });
                        }
                        iui_style_t r_st = *iui_node_get_style(ctx, pr_row);
                        r_st.cursor = IUI_CURSOR_POINTER;
                        iui_node_set_style(ctx, pr_row, &r_st);
                        iui_a11y_set_states(ctx, pr_row, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, pr_row, IUI_EV_CLICK, false, nav_on_select_preset, &g_nav_preset_uds[p]);
                        app->theme_preset_rows[p] = pr_row;
                    }
                }
            }

            /* ── Main Routed Content Viewport (Solid-Style IUI_SWITCH — 1 Scope Per Route) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) },
            }) {
                IUI_SWITCH(app->route_sig) {
                    IUI_MATCH((int32_t)SITE_ROUTE_HOME,       home_mount_section,       app);
                    IUI_MATCH((int32_t)SITE_ROUTE_MANIFESTO,  manifesto_mount_section,  app);
                    IUI_MATCH((int32_t)SITE_ROUTE_COMPONENTS, components_mount_section, app);
                    IUI_MATCH((int32_t)SITE_ROUTE_EXAMPLES,   examples_mount_section,   app);
                    IUI_MATCH((int32_t)SITE_ROUTE_DOCS,       docs_mount_section,       app);
                    IUI_MATCH((int32_t)SITE_ROUTE_BENCHMARKS, bench_mount_section,      app);
                    IUI_MATCH((int32_t)SITE_ROUTE_STUDIO,     studio_mount_section,     app);
                    IUI_MATCH_DEFAULT(home_mount_section, app);
                }
            }
        }
    }

    (void)iui_effect_create(ctx, nav_sync_active_effect, app);
}

static inline void site_app_mount(iui_ctx_t *ctx, iui_win_t win, site_app_t *app) {
    site_app_mount_into(ctx, win, iui_win_root(ctx, win), app);
}

#endif /* IGNITE_FLAGSHIP_SITE_SCENE_H */
