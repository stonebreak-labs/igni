#ifndef IGNITE_FLAGSHIP_SITE_STATE_H
#define IGNITE_FLAGSHIP_SITE_STATE_H

#include <igniteui/igniteui.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __wasm__
#include <igniteui/backends/wasm/iui_wasm.h>
#else
#include <time.h>
#endif

/* ==================== Top-Level Routes, Docs & Component Wiki Slugs ==================== */

typedef enum {
    SITE_ROUTE_HOME = 0,
    SITE_ROUTE_MANIFESTO,
    SITE_ROUTE_COMPONENTS,
    SITE_ROUTE_DOCS,
    SITE_ROUTE_BENCHMARKS,
    SITE_ROUTE_STUDIO
} site_route_t;

#define SITE_NAV_COUNT         6u
#define SITE_COMP_COUNT        8u
#define SITE_COMP_CATALOG_MAX  35u
#define SITE_DOC_COUNT         9u
#define SITE_STUDIO_FILE_COUNT 5u

typedef struct {
    const char *name;
    const char *type;
    const char *def_val;
    const char *desc;
} site_comp_prop_t;

typedef struct {
    const char *name;
    const char *category;
    uint32_t    page_idx;
    const char *badge;
    const char *summary;
    iui_icon_t  icon;
} site_comp_catalog_item_t;

typedef struct {
    const char             *slug;
    const char             *category;
    const char             *title;
    const char             *short_label;
    const char             *subtitle;
    const char             *badge;
    const char             *overview;
    const char             *code_title;
    const char             *code_snippet;
    const char             *kb_contract;
    const char             *wcag_contract;
    const site_comp_prop_t *props;
    uint32_t                prop_count;
} site_comp_page_t;

typedef struct {
    const char *slug;
    const char *section;
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *lead;
    const char *body_a;
    const char *heading_b;
    const char *body_b;
    const char *code_title;
    const char *code_snippet;
    const char *demo_title;
    const char *demo_caption;
} site_doc_page_t;

typedef struct {
    uint32_t    id;
    const char *name;
    const char *path;
    const char *badge;
    const char *source;
} site_studio_file_t;

typedef struct {
    uint64_t    key;
    char        label[40];
    int32_t     score;
} site_for_item_t;

typedef struct {
    site_for_item_t items[12];
    uint32_t        count;
    uint64_t        next_key;
} site_for_list_t;

/* ==================== Application Model (Zero Globals in Core) ==================== */

typedef struct site_app {
    iui_ctx_t          *ctx;
    iui_win_t           win;

    /* Navigation & Browser Routing Signals */
    iui_sig_t           route_sig;        /* i32: site_route_t */
    iui_sig_t           comp_idx_sig;     /* i32: 0..SITE_COMP_COUNT-1 */
    iui_sig_t           doc_idx_sig;      /* i32: 0..SITE_DOC_COUNT-1 */
    iui_sig_t           zoom_idx_sig;     /* i32: 0=100%, 1=125%, 2=150% */
    iui_sig_t           comp_sidebar_sig; /* bool: component wiki sidebar expanded */
    iui_sig_t           docs_sidebar_sig; /* bool: docs sidebar expanded */

    /* Section 1 — Home Live Reactivity Proof */
    iui_sig_t           home_clicks;      /* i32 */
    iui_sig_t           home_gain;        /* f32 [0..1] */
    iui_sig_t           home_glow;        /* bool */
    iui_sig_t           home_paint_ops;   /* i32 paint-only updates */
    uint64_t            home_layout_base;
    iui_sig_t           home_derived_txt; /* memo str */
    iui_sig_t           home_proof_txt;   /* memo str */
    iui_node_t          home_spring_card;
    float               home_spring_rot;

    /* Section 2 — Manifesto Live Self-Auditor State */
    iui_sig_t           man_audit_runs;      /* i32 */
    iui_sig_t           man_audit_nodes;     /* str */
    iui_sig_t           man_audit_overflows; /* str */
    iui_sig_t           man_audit_text_ov;   /* str */
    iui_sig_t           man_audit_overlaps;  /* str */
    iui_sig_t           man_audit_contrast;  /* str */
    iui_sig_t           man_audit_targets;   /* str */
    iui_sig_t           man_audit_summary;   /* str */
    iui_sig_t           man_audit_json;      /* str */

    /* Section 3 — Dedicated Component Wiki (#/components & #/components/<slug>) */
    iui_doc_t           cw_search_doc;       /* live search filter TextField doc */
    iui_sig_t           cw_search_sig;       /* str: live search query */
    iui_sig_t           cw_cat_filter;       /* i32: 0=All, 1..7 categories */

    /* Component Page 1: Buttons & Badges */
    iui_sig_t           cw_btn_variant;      /* i32: 0..5 */
    iui_sig_t           cw_btn_disabled;     /* bool */
    iui_sig_t           cw_btn_icon;         /* bool */
    iui_sig_t           cw_btn_clicks;       /* i32 */
    iui_sig_t           cw_btn_status;       /* memo str */

    /* Component Page 2: Selection Controls */
    iui_sig_t           cw_sel_chk;          /* bool */
    iui_sig_t           cw_sel_sw;           /* bool */
    iui_sig_t           cw_sel_radio;        /* i32 */
    iui_sig_t           cw_sel_seg;          /* i32 */
    iui_sig_t           cw_sel_drop;         /* i32 */
    iui_sig_t           cw_sel_ops;          /* i32 */
    uint64_t            cw_sel_layout_base;
    iui_sig_t           cw_sel_readout;      /* memo str */

    /* Component Page 3: Sliders & Progress (1 shared float signal!) */
    iui_sig_t           cw_sl_val;           /* f32 [0..1] */
    iui_sig_t           cw_sl_readout;       /* memo str */

    /* Component Page 4: Text Inputs & Code Editor */
    iui_doc_t           cw_tf_doc;
    iui_sig_t           cw_tf_val;           /* str */
    iui_sig_t           cw_tf_stats;         /* memo str */
    iui_doc_t           cw_ed_doc;
    iui_sig_t           cw_ed_stats;         /* memo str */

    /* Component Page 5: Layout & Navigation */
    iui_sig_t           cw_ln_tab;           /* i32 */
    iui_sig_t           cw_ln_chip;          /* i32 */
    iui_sig_t           cw_ln_acc1;          /* bool */
    iui_sig_t           cw_ln_acc2;          /* bool */
    iui_sig_t           cw_ln_hsplit;        /* f32 */
    iui_sig_t           cw_ln_vsplit;        /* f32 */
    iui_sig_t           cw_ln_bc_txt;        /* str */

    /* Component Page 6: Data Views */
    iui_sig_t           cw_dv_tbl_sel;       /* i32 */
    iui_sig_t           cw_dv_tbl_sort;      /* i32 */
    iui_sig_t           cw_dv_tbl_asc;       /* bool */
    iui_sig_t           cw_dv_spark_ver;     /* i32 */
    float               cw_dv_spark_samples[16];
    iui_sig_t           cw_dv_vlist_total;   /* i32: 100000 */
    iui_sig_t           cw_dv_vlist_sel;     /* i32 */
    iui_sig_t           cw_dv_tree_sel;      /* i32 */
    iui_tree_item_t     cw_dv_tree_items[7];
    const char         *cw_dv_dnd_items[4];

    /* Component Page 7: Overlays & Universal Nav */
    iui_sig_t           cw_ov_modal;         /* bool */
    iui_sig_t           cw_ov_drawer;        /* bool */
    iui_sig_t           cw_ov_popover;       /* bool */
    iui_node_t          cw_ov_pop_anchor;
    iui_node_t          cw_ov_menu_anchor;
    iui_sig_t           cw_ov_status;        /* str */

    /* Section 4 — Embedded Interactive Doc Demo State */
    /* Doc 0: Quick Start */
    iui_sig_t           doc0_clicks;
    iui_sig_t           doc0_energy;
    iui_sig_t           doc0_summary;
    /* Doc 1: Architecture pool inspector */
    iui_sig_t           doc1_rev;
    iui_sig_t           doc1_pool_txt;
    uint32_t            doc1_mounted_cycles;
    /* Doc 2: Reactivity control flow */
    iui_sig_t           doc2_show_panel;
    iui_sig_t           doc2_list_sig;       /* ptr -> &doc2_list */
    iui_sig_t           doc2_paint_pulse;
    iui_sig_t           doc2_status_txt;
    uint64_t            doc2_layout_base;
    site_for_list_t     doc2_list;
    /* Doc 3: Layout playground */
    iui_sig_t           doc3_cols_mode;      /* 0=2col, 1=1fr 2fr, 2=auto-fit */
    iui_sig_t           doc3_gap_mode;       /* 0=compact, 1=normal, 2=airy */
    /* Doc 4: Optical Post-FX explorer */
    iui_sig_t           doc4_elev;           /* 0..3 */
    iui_sig_t           doc4_blur;           /* f32 0..28 */
    iui_sig_t           doc4_radial;         /* bool */
    /* Doc 5: Gap-Buffer text engine */
    iui_doc_t           doc5_editor_doc;
    iui_sig_t           doc5_metrics_txt;
    /* Doc 6: Components sampler */
    iui_sig_t           doc6_tab;
    iui_sig_t           doc6_seg;
    iui_sig_t           doc6_sel;
    iui_sig_t           doc6_chk;
    iui_sig_t           doc6_sw;
    iui_sig_t           doc6_prog;
    iui_sig_t           doc6_acc;
    iui_sig_t           doc6_modal;
    iui_sig_t           doc6_drawer;
    iui_sig_t           doc6_popover;
    iui_node_t          doc6_popover_anchor;
    /* Doc 7: Accessibility live WCAG ratios */
    iui_sig_t           doc7_wcag_txt;

    /* Section 5 — Live Stress Benchmarks */
    iui_sig_t           bench_sig_status;
    iui_sig_t           bench_node_status;
    iui_sig_t           bench_spark_ver;
    float               bench_samples[16];
    uint32_t            bench_runs;

    /* Section 6 — Studio Mini-IDE */
    iui_sig_t           studio_file_idx;     /* i32 0..SITE_STUDIO_FILE_COUNT-1 */
    iui_sig_t           studio_tree_sel;     /* i32 item.id */
    iui_sig_t           studio_h_split;      /* f32 */
    iui_sig_t           studio_v_split;      /* f32 */
    iui_sig_t           studio_bottom_tab;   /* i32: 0=Logs, 1=Telemetry */
    iui_sig_t           studio_log_total;    /* i32: 100000 */
    iui_sig_t           studio_log_sel;      /* i32 */
    iui_sig_t           studio_spark_ver;    /* i32 */
    iui_sig_t           studio_status_txt;   /* memo str */
    iui_sig_t           studio_active_file;  /* str */
    iui_doc_t           studio_doc;
    iui_virtual_list_t *studio_vlist_rt;
    iui_node_t          studio_menu_anchor;
    iui_tree_item_t     studio_tree_items[8];
    const char         *studio_pipeline[4];
    float               studio_frame_ms[20];
    uint32_t            studio_build_count;

    /* Global Overlays & Managers */
    iui_context_menu_t *cmenu;
    iui_tooltip_mgr_t  *tooltips;
    iui_toast_mgr_t    *toasts;
    iui_palette_t      *palette;
    iui_hints_t        *hints;
    iui_inspector_t    *inspector;

    /* Top Nav Reactive Highlights & Live Theme Preset Switcher */
    iui_node_t          nav_btns[SITE_NAV_COUNT];
    iui_node_t          topbar_node;
    iui_sig_t           theme_popover_open;
    iui_node_t          theme_picker_anchor;
    iui_node_t          theme_preset_rows[4];
    iui_node_t          theme_preset_checks[4];
    char                initial_route[128];
} site_app_t;

/* ==================== Portable Sub-Millisecond Monotonic Timer ==================== */

static inline double site_now_ms_f64(iui_ctx_t *ctx) {
#ifdef __wasm__
    (void)ctx;
    return iui_wasm_now_ms_f64();
#else
    (void)ctx;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
    }
    return 0.0;
#endif
}

/* ==================== Data Declarations ==================== */

static const site_doc_page_t          *site_get_doc_page(uint32_t idx);
static const site_studio_file_t       *site_get_studio_file(uint32_t idx);
static const site_comp_page_t         *site_get_comp_page(uint32_t idx);
static const site_comp_catalog_item_t *site_get_comp_catalog(uint32_t *out_count);

/* ==================== Case-Insensitive Substring Helper (Pure ISO C11) ==================== */

static inline bool site_str_icontains(const char *hay, const char *needle) {
    if (!needle || needle[0] == '\0') return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

/* ==================== Route & Browser Hash Synchronization ==================== */

static void site_sync_browser_route(site_app_t *app, site_route_t r,
                                    uint32_t doc_idx, uint32_t comp_idx, bool push_hash) {
    char hash[128];
    char win_title[160];
    if (doc_idx >= SITE_DOC_COUNT) doc_idx = 0u;
    if (comp_idx >= SITE_COMP_COUNT) comp_idx = 0u;

    switch (r) {
        case SITE_ROUTE_MANIFESTO:
            snprintf(hash, sizeof(hash), "#/manifesto");
            snprintf(win_title, sizeof(win_title), "Agent-Native Manifesto — Ignite UI v1.0");
            break;
        case SITE_ROUTE_COMPONENTS: {
            const site_comp_page_t *cp = site_get_comp_page(comp_idx);
            if (comp_idx == 0u || !cp) {
                snprintf(hash, sizeof(hash), "#/components");
                snprintf(win_title, sizeof(win_title), "Component Wiki — Ignite UI v1.0");
            } else {
                snprintf(hash, sizeof(hash), "#/components/%s", cp->slug);
                snprintf(win_title, sizeof(win_title), "%s — Ignite UI v1.0 Components", cp->title);
            }
            break;
        }
        case SITE_ROUTE_DOCS: {
            const site_doc_page_t *pg = site_get_doc_page(doc_idx);
            snprintf(hash, sizeof(hash), "#/docs/%s", pg ? pg->slug : "quick-start");
            snprintf(win_title, sizeof(win_title), "%s — Ignite UI v1.0 Docs", pg ? pg->title : "Docs");
            break;
        }
        case SITE_ROUTE_BENCHMARKS:
            snprintf(hash, sizeof(hash), "#/benchmarks");
            snprintf(win_title, sizeof(win_title), "Benchmarks — Ignite UI v1.0");
            break;
        case SITE_ROUTE_STUDIO:
            snprintf(hash, sizeof(hash), "#/studio");
            snprintf(win_title, sizeof(win_title), "Studio Mini-IDE — Ignite UI v1.0");
            break;
        case SITE_ROUTE_HOME:
        default:
            snprintf(hash, sizeof(hash), "#/");
            snprintf(win_title, sizeof(win_title), "Ignite UI v1.0 — Pure ISO C11 Agent-Native GPU UI Framework");
            break;
    }

#ifdef __wasm__
    (void)app;
    if (push_hash) iui_wasm_set_hash(hash);
    iui_wasm_set_title(win_title);
#else
    (void)hash; (void)push_hash;
    const iui_backend_vtable_t *be = app && app->ctx ? iui_ctx_backend(app->ctx) : NULL;
    if (be && be->win_set_title) be->win_set_title(be->ud, app->win, win_title);
#endif
}

static void site_navigate(site_app_t *app, site_route_t route, int32_t doc_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t d = doc_idx_or_neg >= 0 ? doc_idx_or_neg : iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;
    int32_t c = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (c < 0 || (uint32_t)c >= SITE_COMP_COUNT) c = 0;

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->doc_idx_sig, d);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)route);
    }
    site_sync_browser_route(app, route, (uint32_t)d, (uint32_t)c, true);
}

static void site_navigate_comp(site_app_t *app, int32_t comp_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t c = comp_idx_or_neg >= 0 ? comp_idx_or_neg : iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (c < 0 || (uint32_t)c >= SITE_COMP_COUNT) c = 0;
    int32_t d = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->comp_idx_sig, c);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)SITE_ROUTE_COMPONENTS);
    }
    site_sync_browser_route(app, SITE_ROUTE_COMPONENTS, (uint32_t)d, (uint32_t)c, true);
}

static void site_apply_hash(site_app_t *app, const char *raw_hash) {
    if (!app || !app->ctx || !raw_hash) return;
    const char *p = raw_hash;
    while (*p == '#' || *p == '/') p++;

    site_route_t route = SITE_ROUTE_HOME;
    int32_t doc_idx = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (doc_idx < 0 || (uint32_t)doc_idx >= SITE_DOC_COUNT) doc_idx = 0;
    int32_t comp_idx = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (comp_idx < 0 || (uint32_t)comp_idx >= SITE_COMP_COUNT) comp_idx = 0;

    if (strncmp(p, "manifesto", 9) == 0) {
        route = SITE_ROUTE_MANIFESTO;
    } else if (strncmp(p, "components", 10) == 0) {
        route = SITE_ROUTE_COMPONENTS;
        const char *slug = p + 10;
        while (*slug == '/') slug++;
        if (*slug == '\0') {
            comp_idx = 0;
        } else {
            comp_idx = 0;
            for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
                const site_comp_page_t *cp = site_get_comp_page(i);
                if (cp && strcmp(cp->slug, slug) == 0) {
                    comp_idx = (int32_t)i;
                    break;
                }
            }
        }
    } else if (strncmp(p, "benchmarks", 10) == 0) {
        route = SITE_ROUTE_BENCHMARKS;
    } else if (strncmp(p, "studio", 6) == 0) {
        route = SITE_ROUTE_STUDIO;
    } else if (strncmp(p, "docs", 4) == 0) {
        route = SITE_ROUTE_DOCS;
        const char *slug = p + 4;
        while (*slug == '/') slug++;
        if (*slug != '\0') {
            for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                const site_doc_page_t *pg = site_get_doc_page(i);
                if (pg && strcmp(pg->slug, slug) == 0) {
                    doc_idx = (int32_t)i;
                    break;
                }
            }
        }
    } else {
        route = SITE_ROUTE_HOME;
    }

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->doc_idx_sig, doc_idx);
        iui_sig_set_i32(app->ctx, app->comp_idx_sig, comp_idx);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)route);
    }
    site_sync_browser_route(app, route, (uint32_t)doc_idx, (uint32_t)comp_idx, false);
}

/* ==================== Shared Flagship UI Primitives ==================== */

/* Custom crisp 2D vector Ignite emblem (flame diamond) */
typedef struct {
    iui_node_t node;
    bool       on_accent;
} site_logo_rt_t;

static void site_logo_free(void *ud) {
    site_logo_rt_t *rt = (site_logo_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void site_logo_sync(iui_ctx_t *ctx, void *ud) {
    site_logo_rt_t *rt = (site_logo_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !iui_node_is_alive(ctx, rt->node)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_rgba_t stroke = rt->on_accent ? tok->accent_on : tok->accent_fg;
    iui_rgba_t fill   = iui_rgba_a(stroke, rt->on_accent ? 0.30f : 0.24f);

    iui_path_t p;
    iui_path_init(&p, iui_alloc_default());
    iui_path_move_to(&p, 12.0f, 2.0f);
    iui_path_cubic_to(&p, 17.8f, 6.4f, 21.0f, 11.8f, 12.0f, 22.0f);
    iui_path_cubic_to(&p, 3.0f,  11.8f, 6.2f,  6.4f, 12.0f, 2.0f);
    iui_path_close(&p);
    iui_node_set_vector(ctx, rt->node, p.cmds, p.count, fill, stroke, 1.9f);
    iui_node_set_vector_viewbox(ctx, rt->node, 24.0f, 24.0f);
    iui_path_free(&p);
}

static iui_node_t site_build_brand_emblem(iui_ctx_t *ctx, float size_rem, bool on_accent) {
    iui_node_t v = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, iui_builder_parent(ctx), v);
    iui_layout_in_t li = iui_layout_in_default();
    li.width  = iui_rem(size_rem);
    li.height = iui_rem(size_rem);
    iui_node_set_layout(ctx, v, &li);

    iui_alloc_t a = iui_alloc_default();
    site_logo_rt_t *rt = (site_logo_rt_t *)iui_mem_calloc(&a, 1u, sizeof(site_logo_rt_t));
    if (rt) {
        rt->node = v;
        rt->on_accent = on_accent;
        iui_on_cleanup(ctx, site_logo_free, rt);
        iui_effect_create(ctx, site_logo_sync, rt);
    }
    return v;
}

/* Syntax-highlighted, drag-selectable C11 code card with Copy button + toast feedback */
typedef struct {
    site_app_t *app;
    iui_node_t  text_node;
    const char *code;
} site_code_card_rt_t;

static void site_code_card_free(void *ud) {
    site_code_card_rt_t *rt = (site_code_card_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void site_code_card_sync(iui_ctx_t *ctx, void *ud) {
    site_code_card_rt_t *rt = (site_code_card_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !rt->code || !iui_node_is_alive(ctx, rt->text_node)) return;

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_text_span_t spans[256];
    uint32_t total = 0u;
    bool in_blk = false;
    uint32_t len = (uint32_t)strlen(rt->code);
    uint32_t pos = 0u;
    while (pos < len && total < 256u) {
        uint32_t ls = pos;
        while (pos < len && rt->code[pos] != '\n') pos++;
        uint32_t llen = pos - ls;
        if (llen > 0u) {
            uint32_t n = iui_syntax_highlight_line(tok, IUI_LANG_C11, rt->code + ls, llen,
                                                   in_blk, &in_blk, spans + total, 256u - total);
            for (uint32_t i = 0u; i < n; i++) spans[total + i].start += ls;
            total += n;
        }
        if (pos < len && rt->code[pos] == '\n') pos++;
    }
    iui_node_set_text_spans(ctx, rt->text_node, spans, total);
}

static void site_code_card_copy(iui_ev_t *ev, void *ud) {
    site_code_card_rt_t *rt = (site_code_card_rt_t *)ud;
    if (!rt || !rt->code) return;
    iui_clipboard_set(ev->ctx, rt->code, strlen(rt->code));
    if (rt->app && rt->app->toasts) {
        iui_toast_push(rt->app->toasts, "Copied C11 snippet to clipboard", IUI_TONE_SUCCESS, 2000u);
    }
}

static iui_node_t site_build_code_card(iui_ctx_t *ctx, site_app_t *app,
                                       const char *title, const char *code) {
    iui_node_t card = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_1 },
        .role   = IUI_A11Y_ROLE_REGION,
        .a11y_label = title ? title : "C11 code example",
    });
    if (iui_node_is_null(card)) return card;

    iui_alloc_t a = iui_alloc_default();
    site_code_card_rt_t *rt = (site_code_card_rt_t *)iui_mem_calloc(&a, 1u, sizeof(site_code_card_rt_t));
    if (!rt) return card;
    rt->app  = app;
    rt->code = code ? code : "";

    iui_builder_push(ctx, card);
    /* Crisp code card header bar */
    iui_node_t hdr = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                    .wrap = true, .gap = iui_rem(0.4f), .pad = iui_pad_xy_rem(0.85f, 0.45f),
                    .w = iui_pct(100.0f) },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.60f },
    });
    iui_builder_push(ctx, hdr);
    iui_node_t lhs = iui_build_row(ctx, &(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true });
    iui_builder_push(ctx, lhs);
    iui_build_icon(ctx, IUI_ICON_CODE, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG });
    iui_node_t fn_sc = iui_build_box(ctx, &(iui_box_t){ .layout = { .max_w = iui_pct(100.0f) } });
    {
        iui_layout_in_t fli = *iui_node_get_layout(ctx, fn_sc);
        fli.scroll_x = true;
        fli.clip_overflow = true;
        iui_node_set_layout(ctx, fn_sc, &fli);
    }
    iui_builder_push(ctx, fn_sc);
    iui_build_text(ctx, title ? title : "example.c",
                   &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true });
    iui_builder_pop(ctx);
    iui_build_badge(ctx, &(iui_badge_t){ .text = "ISO C11", .tone = IUI_TONE_ACCENT });
    iui_builder_pop(ctx);

    iui_build_button(ctx, &(iui_btn_t){
        .label = "Copy", .a11y_label = "Copy C11 snippet",
        .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST,
        .on_click = site_code_card_copy, .ud = rt,
    });
    iui_builder_pop(ctx);

    /* Horizontal scroll container for long code lines (0 overflow at 310px + clean bottom scrollbar gutter) */
    iui_node_t sc = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_pct(100.0f), .pad = iui_pad_trbl_rem(0.75f, 0.90f, 1.10f, 0.90f) },
    });
    iui_layout_in_t sli = *iui_node_get_layout(ctx, sc);
    sli.scroll_x = true;
    sli.clip_overflow = true;
    iui_node_set_layout(ctx, sc, &sli);

    iui_builder_push(ctx, sc);
    rt->text_node = iui_build_text(ctx, rt->code, &(iui_text_t){
        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
        .monospace = true, .selectable = true,
    });
    iui_builder_pop(ctx);
    iui_builder_pop(ctx);

    iui_on_cleanup(ctx, site_code_card_free, rt);
    iui_effect_create(ctx, site_code_card_sync, rt);
    return card;
}

/* Reactive themed hero gradient + frosted glass binder (100% atomic Dark/Light!) */
typedef struct {
    iui_node_t stage;
    iui_node_t glass;
    float      angle_deg;
    bool       radial;
} site_glass_stage_rt_t;

static void site_glass_stage_free(void *ud) {
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void site_glass_stage_sync(iui_ctx_t *ctx, void *ud) {
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt) return;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (iui_node_is_alive(ctx, rt->stage)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->stage);
        st.bg_kind         = rt->radial ? IUI_BG_RADIAL_GRAD : IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = rt->angle_deg;
        st.grad_stop_count = 3u;
        if (th->is_dark) {
            st.grad_stops[0] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_elevated, th->accent, 0.50f), 0.0f };
            st.grad_stops[1] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card,     th->purple, 0.45f), 0.52f };
            st.grad_stops[2] = (iui_grad_stop_t){ iui_rgba_mix(th->bg,          th->green,  0.28f), 1.0f };
        } else {
            st.grad_stops[0] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, th->accent, 0.24f), 0.0f };
            st.grad_stops[1] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, th->purple, 0.20f), 0.52f };
            st.grad_stops[2] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_dark, th->green,  0.14f), 1.0f };
        }
        iui_node_set_style(ctx, rt->stage, &st);
    }
    if (iui_node_is_alive(ctx, rt->glass)) {
        float alpha = th->is_dark ? 0.80f : 0.86f;
        iui_node_set_bg_color(ctx, rt->glass, iui_rgba_a(tok->surface_card, alpha));
    }
}

static void site_bind_glass_stage(iui_ctx_t *ctx, iui_node_t stage, iui_node_t glass,
                                  float angle_deg, bool radial) {
    iui_alloc_t a = iui_alloc_default();
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)iui_mem_calloc(&a, 1u, sizeof(site_glass_stage_rt_t));
    if (!rt) return;
    rt->stage     = stage;
    rt->glass     = glass;
    rt->angle_deg = angle_deg;
    rt->radial    = radial;
    iui_on_cleanup(ctx, site_glass_stage_free, rt);
    iui_effect_create(ctx, site_glass_stage_sync, rt);
}

#endif /* IGNITE_FLAGSHIP_SITE_STATE_H */
