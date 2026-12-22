#ifndef IGNI_M3_SHOWCASE_SCENE_H
#define IGNI_M3_SHOWCASE_SCENE_H

#include <igni/igni.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    ig_ctx_t          *ctx;
    ig_win_t           win;

    /* Reactive state signals */
    ig_sig_t           active_tab;
    ig_sig_t           seg_mode;
    ig_sig_t           chip_filter;
    ig_sig_t           check_aa;
    ig_sig_t           switch_springs;
    ig_sig_t           radio_backend;
    ig_sig_t           slider_h_val;
    ig_sig_t           slider_v_val;
    ig_sig_t           select_lang;
    ig_sig_t           acc_open;
    ig_sig_t           split_ratio;
    ig_sig_t           vlist_total;
    ig_sig_t           vlist_sel;
    ig_sig_t           tree_sel;
    ig_sig_t           table_sel;
    ig_sig_t           table_sort_col;
    ig_sig_t           table_sort_asc;
    ig_sig_t           modal_open;
    ig_sig_t           drawer_open;
    ig_sig_t           popover_open;
    ig_sig_t           spark_ver;
    ig_sig_t           tf_val;
    ig_sig_t           menu_action;
    ig_sig_t           pal_action;
    ig_sig_t           dnd_rev;
    ig_sig_t           tree_rev;
    ig_sig_t           hint_clicks;
    ig_sig_t           telemetry_txt;

    /* Documents & Managers */
    ig_doc_t           tf_doc;
    ig_doc_t           code_doc;
    ig_virtual_list_t *vlist_rt;
    ig_context_menu_t *cmenu;
    ig_tooltip_mgr_t  *tooltips;
    ig_toast_mgr_t    *toasts;
    ig_palette_t      *palette;
    ig_hints_t        *hints;
    ig_inspector_t    *inspector;

    /* Key handles */
    ig_node_t          menu_anchor_btn;
    ig_node_t          popover_anchor_btn;
    ig_node_t          modal_trigger_btn;
    ig_node_t          split_handle_node;

    /* Mutable data backing */
    const char         *dnd_items[4];
    ig_tree_item_t     tree_items[8];
    float               spark_samples[16];
} m3_showcase_t;

static void m3_compute_telemetry(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    const char *tf   = ig_sig_get_str(ctx, s->tf_val);
    const char *ma   = ig_sig_get_str(ctx, s->menu_action);
    const char *pa   = ig_sig_get_str(ctx, s->pal_action);
    float sp         = ig_sig_get_f32(ctx, s->split_ratio);
    bool mod         = ig_sig_get_bool(ctx, s->modal_open);
    int32_t hc       = ig_sig_get_i32(ctx, s->hint_clicks);
    (void)ig_sig_get_i32(ctx, s->dnd_rev);
    (void)ig_sig_get_i32(ctx, s->tree_rev);
    (void)ig_sig_get_i32(ctx, ig_doc_version_sig(ctx, s->code_doc));

    uint32_t exp_cnt = 0u;
    for (uint32_t i = 0u; i < 8u; i++) {
        if (s->tree_items[i].has_children && s->tree_items[i].expanded) exp_cnt++;
    }
    uint32_t vl_first = s->vlist_rt ? ig_virtual_list_first_visible(s->vlist_rt) : 0u;
    ig_str_fmt(out, "tf=%s | lines=%u | split=%d%% | dnd0=%s | treeExp=%u | menu=%s | pal=%s | modal=%s | hints=%d | vl=%u",
                tf ? tf : "",
                ig_doc_line_count(ctx, s->code_doc),
                (int)(sp * 100.0f + 0.5f),
                s->dnd_items[0] ? s->dnd_items[0] : "",
                exp_cnt,
                ma ? ma : "none",
                pa ? pa : "none",
                mod ? "open" : "closed",
                (int)hc,
                vl_first);
}

static void m3_on_theme(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void m3_on_modal_open(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_bool(ev->ctx, s->modal_open, true);
}

static void m3_on_modal_close(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_bool(ev->ctx, s->modal_open, false);
}

static void m3_on_drawer_toggle(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_bool(ev->ctx, s->drawer_open, !ig_sig_get_bool(ev->ctx, s->drawer_open));
}

static void m3_on_popover_toggle(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_bool(ev->ctx, s->popover_open, !ig_sig_get_bool(ev->ctx, s->popover_open));
}

static void m3_on_palette_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_palette_open(s->palette);
}

static void m3_on_hints_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_hints_toggle(s->hints);
}

static void m3_on_inspector_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_inspector_toggle(s->inspector);
}

static void m3_on_hint_target(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_i32(ev->ctx, s->hint_clicks, ig_sig_get_i32(ev->ctx, s->hint_clicks) + 1);
    ig_toast_push(s->toasts, "Action triggered!", IG_TONE_SUCCESS, 1800u);
}

static void m3_on_sub_export_png(ig_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_str(ctx, s->menu_action, "export_png");
    ig_toast_push(s->toasts, "Submenu: Export PNG", IG_TONE_ACCENT, 1800u);
}

static void m3_on_sub_export_svg(ig_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_str(ctx, s->menu_action, "export_svg");
    ig_toast_push(s->toasts, "Submenu: Export SVG", IG_TONE_ACCENT, 1800u);
}

static void m3_on_menu_copy(ig_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_str(ctx, s->menu_action, "copy_code");
}

static void m3_on_menu_theme(ig_ctx_t *ctx, void *ud) {
    (void)ud;
    ig_theme_toggle(ctx);
}

static void m3_on_open_menu(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    static ig_menu_item_t k_export_sub[2];
    static ig_menu_item_t k_root_menu[4];

    k_export_sub[0] = (ig_menu_item_t){
        .label = "Export PNG", .shortcut = "Ctrl+P", .icon = IG_ICON_FILE,
        .on_select = m3_on_sub_export_png, .ud = s,
    };
    k_export_sub[1] = (ig_menu_item_t){
        .label = "Export SVG", .shortcut = "Ctrl+S", .icon = IG_ICON_LAYERS,
        .on_select = m3_on_sub_export_svg, .ud = s,
    };

    k_root_menu[0] = (ig_menu_item_t){
        .label = "Copy Buffer", .shortcut = "Ctrl+C", .icon = IG_ICON_COPY,
        .on_select = m3_on_menu_copy, .ud = s,
    };
    k_root_menu[1] = (ig_menu_item_t){
        .label = "Export", .icon = IG_ICON_EXTERNAL_LINK,
        .children = k_export_sub, .child_count = 2u,
    };
    k_root_menu[2] = (ig_menu_item_t){ .separator = true };
    k_root_menu[3] = (ig_menu_item_t){
        .label = "Toggle Theme", .shortcut = "T", .icon = IG_ICON_SUN_MOON,
        .on_select = m3_on_menu_theme, .ud = NULL,
    };

    ig_context_menu_open_at_node(s->cmenu, s->menu_anchor_btn, k_root_menu, 4u);
    ev->stop_propagation = true;
}

static void m3_on_pal_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    if (id == 1u) {
        ig_theme_toggle(ctx);
        ig_sig_set_str(ctx, s->pal_action, "toggle_theme");
    } else if (id == 2u) {
        ig_sig_set_bool(ctx, s->modal_open, true);
        ig_sig_set_str(ctx, s->pal_action, "open_modal");
    } else if (id == 3u) {
        ig_inspector_toggle(s->inspector);
        ig_sig_set_str(ctx, s->pal_action, "toggle_inspector");
    } else if (id == 4u) {
        ig_sig_set_f32(ctx, s->split_ratio, 0.5f);
        ig_sig_set_str(ctx, s->pal_action, "reset_split");
    }
}

static void m3_on_dnd_reorder(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)from_idx; (void)to_idx;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_i32(ctx, s->dnd_rev, ig_sig_get_i32(ctx, s->dnd_rev) + 1);
    ig_toast_push(s->toasts, "List reordered!", IG_TONE_SUCCESS, 1500u);
}

static void m3_on_tree_toggle(ig_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud) {
    (void)item_id; (void)expanded;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    ig_sig_set_i32(ctx, s->tree_rev, ig_sig_get_i32(ctx, s->tree_rev) + 1);
}

static void m3_on_vlist_wheel_sync(ig_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    (void)ev;
    ig_sig_set_i32(s->ctx, s->dnd_rev, ig_sig_get_i32(s->ctx, s->dnd_rev) + 1);
}

static uint64_t m3_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void m3_vlist_mount_row(ig_ctx_t *ctx, ig_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char buf[64];
    snprintf(buf, sizeof(buf), "Row #%06u  -  DOD Virtual Slot", index);
    IG_MOUNT(ctx, row_container) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.5f), .pad = ig_pad_xy_rem(0.65f, 0.25f),
                        .w = ig_auto(), .min_w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .border_tok = IG_TOK_BORDER_SUBTLE, .border_w = 1.0f },
            .role   = IG_A11Y_ROLE_LISTITEM, .a11y_label = buf,
        }) {
            ig_node_t rt = IG_TEXT(buf, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY });
            ig_layout_in_t rtli = *ig_node_get_layout(ctx, rt);
            rtli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, rt, &rtli);
            IG_BADGE(&(ig_badge_t){ .text = (index % 2u == 0u) ? "144Hz" : "O(vis)", .tone = IG_TONE_ACCENT });
        }
    }
}

static inline bool m3_showcase_tick(ig_ctx_t *ctx, float dt_sec, void *ud) {
    (void)ctx; (void)dt_sec; (void)ud;
    return false; /* 0% idle CPU when no spring animation is running! */
}

static void m3_showcase_mount(ig_ctx_t *ctx, ig_win_t win, m3_showcase_t *s) {
    memset(s, 0, sizeof(*s));
    s->ctx = ctx;
    s->win = win;

    s->active_tab     = ig_sig_i32(ctx, 0);
    s->seg_mode       = ig_sig_i32(ctx, 1);
    s->chip_filter    = ig_sig_i32(ctx, 0);
    s->check_aa       = ig_sig_bool(ctx, true);
    s->switch_springs = ig_sig_bool(ctx, true);
    s->radio_backend  = ig_sig_i32(ctx, 0);
    s->slider_h_val   = ig_sig_f32(ctx, 0.68f);
    s->slider_v_val   = ig_sig_f32(ctx, 0.55f);
    s->select_lang    = ig_sig_i32(ctx, 0);
    s->acc_open       = ig_sig_bool(ctx, true);
    s->split_ratio    = ig_sig_f32(ctx, 0.50f);
    s->vlist_total    = ig_sig_i32(ctx, 100000);
    s->vlist_sel      = ig_sig_i32(ctx, 0);
    s->tree_sel       = ig_sig_i32(ctx, 1);
    s->table_sel      = ig_sig_i32(ctx, 0);
    s->table_sort_col = ig_sig_i32(ctx, -1);
    s->table_sort_asc = ig_sig_bool(ctx, true);
    s->modal_open     = ig_sig_bool(ctx, false);
    s->drawer_open    = ig_sig_bool(ctx, false);
    s->popover_open   = ig_sig_bool(ctx, false);
    s->spark_ver      = ig_sig_i32(ctx, 1);
    s->tf_val         = ig_sig_str(ctx, "Igni");
    s->menu_action    = ig_sig_str(ctx, "none");
    s->pal_action     = ig_sig_str(ctx, "none");
    s->dnd_rev        = ig_sig_i32(ctx, 0);
    s->tree_rev       = ig_sig_i32(ctx, 0);
    s->hint_clicks    = ig_sig_i32(ctx, 0);

    s->tf_doc = ig_doc_create(ctx, "Igni");
    s->code_doc = ig_doc_create(ctx,
        "#include <igni/igni.h>\n"
        "/* Pure ISO C11 DOD Retained UI */\n"
        "static int compute_fps(uint32_t hz) {\n"
        "    const char *tag = \"144Hz\";\n"
        "    return (int)hz; // zero bloat\n"
        "}\n");

    s->dnd_items[0] = "Alpha Task";
    s->dnd_items[1] = "Beta Shader";
    s->dnd_items[2] = "Gamma Layout";
    s->dnd_items[3] = "Delta Signals";

    s->tree_items[0] = (ig_tree_item_t){ 1u, 0u, "src",             "dir",  IG_ICON_FOLDER, true,  true  };
    s->tree_items[1] = (ig_tree_item_t){ 2u, 1u, "core",            "14",   IG_ICON_FOLDER, true,  true  };
    s->tree_items[2] = (ig_tree_item_t){ 3u, 2u, "ig_doc.c",       "C11",  IG_ICON_CODE,   false, false };
    s->tree_items[3] = (ig_tree_item_t){ 4u, 2u, "ig_components.c","C11",  IG_ICON_CODE,   false, false };
    s->tree_items[4] = (ig_tree_item_t){ 5u, 1u, "backends",        "2",    IG_ICON_FOLDER, true,  false };
    s->tree_items[5] = (ig_tree_item_t){ 6u, 5u, "ig_wayland.c",   "WL",   IG_ICON_FILE,   false, false };
    s->tree_items[6] = (ig_tree_item_t){ 7u, 5u, "ig_wasm.c",      "WASM", IG_ICON_FILE,   false, false };
    s->tree_items[7] = (ig_tree_item_t){ 8u, 0u, "Makefile",        "make", IG_ICON_FILE,   false, false };

    static const float k_spark[16] = {
        12.0f, 18.0f, 15.0f, 26.0f, 34.0f, 29.0f, 44.0f, 52.0f,
        48.0f, 61.0f, 57.0f, 70.0f, 66.0f, 82.0f, 79.0f, 94.0f
    };
    memcpy(s->spark_samples, k_spark, sizeof(k_spark));

    s->telemetry_txt = ig_memo_str(ctx, m3_compute_telemetry, s);

    /* Universal Overlays & Navigation */
    s->cmenu     = ig_context_menu_create(ctx, win);
    s->tooltips  = ig_tooltip_mgr_create(ctx, win);
    s->toasts    = ig_toast_mgr_create(ctx, win);
    s->palette   = ig_palette_create(ctx, win);
    s->hints     = ig_hints_create(ctx, win);
    s->inspector = ig_inspector_create(ctx, win);

    ig_palette_add_cmd(s->palette, 1u, "Theme",   "Toggle Dark / Light",     "T",            m3_on_pal_cmd, s);
    ig_palette_add_cmd(s->palette, 2u, "Overlay", "Open Frosted Modal",      "M",            m3_on_pal_cmd, s);
    ig_palette_add_cmd(s->palette, 3u, "Tools",   "Toggle Element Inspector","Ctrl+Shift+I", m3_on_pal_cmd, s);
    ig_palette_add_cmd(s->palette, 4u, "Layout",  "Reset Split Pane Ratio",  "R",            m3_on_pal_cmd, s);

    ig_node_t root = ig_win_root(ctx, win);
    IG_MOUNT(ctx, root) {
        IG_BOX(&(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .pad = ig_pad_rem(0.75f), .gap = ig_rem(0.65f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni M3 Showcase",
        }) {
            /* ── Sticky Responsive Header Toolbar ── */
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .text = "IGNI " IGNI_VERSION_TAG, .tone = IG_TONE_ACCENT });
                    IG_TEXT("Component & Text Engine Showcase", &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
                    });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                    ig_node_t btn_act = IG_BUTTON(&(ig_btn_t){
                        .label = "Pulse", .icon = IG_ICON_ZAP, .variant = IG_BTN_SOLID,
                        .on_click = m3_on_hint_target, .ud = s,
                    });
                    ig_tooltip_attach(s->tooltips, btn_act, "Trigger reactive counter & toast notification");
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Theme", .icon = IG_ICON_SUN_MOON, .variant = IG_BTN_TINTED,
                        .on_click = m3_on_theme,
                    });
                    s->menu_anchor_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Menu", .icon = IG_ICON_MENU, .variant = IG_BTN_SURFACE,
                        .on_click = m3_on_open_menu, .ud = s,
                    });
                    s->modal_trigger_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Modal", .icon = IG_ICON_LAYERS, .variant = IG_BTN_SURFACE,
                        .on_click = m3_on_modal_open, .ud = s,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Drawer", .icon = IG_ICON_WINDOW, .variant = IG_BTN_SURFACE,
                        .on_click = m3_on_drawer_toggle, .ud = s,
                    });
                    s->popover_anchor_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Popover", .icon = IG_ICON_INFO, .variant = IG_BTN_OUTLINE,
                        .on_click = m3_on_popover_toggle, .ud = s,
                    });
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SEARCH, .a11y_label = "Open Command Palette",
                        .variant = IG_BTN_GHOST, .on_click = m3_on_palette_btn, .ud = s,
                    });
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_SPARKLES, .a11y_label = "Toggle Vimium Hints",
                        .variant = IG_BTN_GHOST, .on_click = m3_on_hints_btn, .ud = s,
                    });
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_EYE, .a11y_label = "Toggle Element Inspector",
                        .variant = IG_BTN_GHOST, .on_click = m3_on_inspector_btn, .ud = s,
                    });
                }
            }

            /* Live telemetry bar (selectable + exposed in a11y tree) */
            IG_TEXT_BIND(s->telemetry_txt, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true,
            });

            /* ── Scrollable Responsive Showcase Body ── */
            IG_SCROLL(&(ig_scroll_t){ .scroll_y = true, .fill = true, .pad = ig_pad_trbl_rem(0.0f, 0.85f, 0.5f, 0.0f) }) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {

                    /* 1. TextField + C11 Syntax-Highlighted Code Editor */
                    IG_CARD(&(ig_card_t){
                        .title = "Real Text & Document Engine", .badge = "Gap Buffer + C11",
                        .elev = IG_ELEV_1, .gap = ig_rem(0.55f),
                    }) {
                        static const char *const k_crumbs[3] = { "igni", "src", "ig_doc.c" };
                        IG_BREADCRUMBS(&(ig_breadcrumbs_t){ .items = k_crumbs, .count = 3u });

                        IG_TEXTFIELD(&(ig_textfield_t){
                            .doc = s->tf_doc, .value_sig = s->tf_val,
                            .placeholder = "Type, select, undo/redo...", .a11y_label = "Primary TextField",
                        });

                        IG_CODE_EDITOR(&(ig_editor_t){
                            .doc = s->code_doc, .lang = IG_LANG_C11, .line_numbers = true,
                            .h = ig_rem(10.5f), .a11y_label = "C11 Code Editor",
                        });
                    }

                    /* 2. Resizable Split Pane: Collapsible Tree + 100k Virtual List */
                    IG_CARD(&(ig_card_t){
                        .title = "Split Panes, Virtual Tree & 100k List", .badge = "O(visible)",
                        .elev = IG_ELEV_1, .gap = ig_rem(0.55f),
                    }) {
                        ig_split_nodes_t sp = ig_build_split_pane(ctx, &(ig_split_pane_t){
                            .vertical = false, .ratio = s->split_ratio, .default_ratio = 0.50f,
                            .h = ig_rem(12.5f), .a11y_label = "Workspace Split Handle",
                        });
                        s->split_handle_node = sp.handle;

                        IG_INTO(sp.pane_a) {
                            IG_TREE(&(ig_tree_t){
                                .items = s->tree_items, .count = 8u, .selected_id = s->tree_sel,
                                .fill = true, .a11y_label = "Project Tree",
                                .on_toggle = m3_on_tree_toggle, .ud = s,
                            });
                        }
                        IG_INTO(sp.pane_b) {
                            ig_vlist_nodes_t vl = ig_build_vlist(ctx, &(ig_vlist_t){
                                .total_count = s->vlist_total, .selected_index = s->vlist_sel,
                                .row_height_rem = 2.25f, .overscan = 2u, .fill = true,
                                .a11y_label = "100k Virtual List",
                                .key_fn = m3_vlist_key, .mount_row = m3_vlist_mount_row, .ud = s,
                            });
                            s->vlist_rt = vl.vl;
                            ig_node_on(ctx, vl.scroll_box, IG_EV_SCROLL, false, m3_on_vlist_wheel_sync, s);
                        }
                    }

                    /* 3. Layers 1-3 Controls & Drag-and-Drop */
                    IG_GRID(&(ig_grid_t){
                        .cols = "repeat(auto-fit, minmax(12rem, 1fr))",
                        .gap  = ig_rem(0.75f),
                    }) {
                        IG_CARD(&(ig_card_t){
                            .title = "Controls & Indicators", .badge = "WCAG AA+",
                            .elev = IG_ELEV_1, .gap = ig_rem(0.55f),
                        }) {
                            static const char *const k_tabs[3]  = { "Core", "GPU", "Docs" };
                            static const char *const k_segs[3]  = { "Auto", "144Hz", "Calm" };
                            static const char *const k_chips[4] = { "C11", "DOD", "SDF", "WASM" };
                            static const char *const k_rad[2]   = { "Vulkan", "WebGPU" };
                            static const char *const k_opts[3]  = { "ISO C11", "GLSL 450", "WGSL" };

                            IG_TABS(&(ig_tabs_t){ .labels = k_tabs, .count = 3u, .active = s->active_tab, .a11y_label = "Showcase Tabs" });
                            IG_SEGMENTED(&(ig_segmented_t){ .labels = k_segs, .count = 3u, .active = s->seg_mode, .a11y_label = "Frame Pacing" });
                            IG_CHIP_FLOW(&(ig_chip_flow_t){ .labels = k_chips, .count = 4u, .active_sig = s->chip_filter });
                            IG_CHECKBOX(&(ig_checkbox_t){ .label = "Analytical AA", .checked = s->check_aa });
                            IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "144Hz Springs", .checked = s->switch_springs });
                            IG_RADIO_GROUP(&(ig_radio_group_t){ .options = k_rad, .count = 2u, .selected = s->radio_backend, .horizontal = true, .a11y_label = "Renderer" });
                            IG_SELECT(&(ig_select_t){ .label = "Shader Language", .options = k_opts, .count = 3u, .selected = s->select_lang });
                            IG_SLIDER(&(ig_slider_t){ .label = "Blur Radius", .value = s->slider_h_val });
                            IG_PROGRESS_BAR(&(ig_progress_t){ .label = "Linear Progress", .value = s->slider_h_val, .tone = IG_TONE_SUCCESS });

                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.75f), .align_y = IG_CENTER, .wrap = true }) {
                                IG_PROGRESS_RING(&(ig_progress_ring_t){ .label = "Ring Progress", .value = s->slider_h_val, .tone = IG_TONE_ACCENT });
                                IG_SLIDER_V(&(ig_slider_v_t){ .label = "Gain", .value = s->slider_v_val, .h = ig_rem(5.5f) });
                                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .wrap = true }) {
                                    IG_BUTTON(&(ig_btn_t){ .label = "Danger", .variant = IG_BTN_DANGER, .on_click = m3_on_hint_target, .ud = s });
                                    IG_BUTTON(&(ig_btn_t){ .label = "Disabled", .variant = IG_BTN_SURFACE, .disabled = true });
                                }
                            }
                        }

                        IG_CARD(&(ig_card_t){
                            .title = "Data, Telemetry & DnD", .badge = "Live Vectors",
                            .elev = IG_ELEV_1, .gap = ig_rem(0.55f),
                        }) {
                            IG_KV_ROW(&(ig_kv_row_t){ .key = "Pipeline", .value = "RGBA16F Linear", .tone = IG_TONE_ACCENT, .selectable = true });
                            IG_KV_ROW(&(ig_kv_row_t){ .key = "Idle CPU", .value = "0.0%", .tone = IG_TONE_SUCCESS });
                            IG_SPARKLINE(&(ig_sparkline_t){
                                .samples = s->spark_samples, .count = 16u, .version_sig = s->spark_ver,
                                .tone = IG_TONE_ACCENT, .area_fill = true, .h = ig_rem(3.6f),
                                .a11y_label = "Frame Throughput Sparkline",
                            });

                            static const ig_table_col_t k_cols[3] = {
                                { "Module", 1.4f, true }, { "LOC", 0.7f, true }, { "Status", 0.9f, true }
                            };
                            static const char *const k_cells[9] = {
                                "ig_doc.c", "640", "PASS",
                                "ig_layout.c", "1055", "PASS",
                                "ig_signal.c", "1948", "PASS",
                            };
                            IG_TABLE(&(ig_table_t){
                                .cols = k_cols, .col_count = 3u, .cells = k_cells, .row_count = 3u,
                                .selected_row = s->table_sel, .sort_col = s->table_sort_col, .sort_asc = s->table_sort_asc,
                                .a11y_label = "Module Table",
                            });

                            IG_DND_LIST(&(ig_dnd_list_t){
                                .items = s->dnd_items, .count = 4u, .a11y_label = "Reorderable Tasks",
                                .on_reorder = m3_on_dnd_reorder, .ud = s,
                            });

                            IG_ACCORDION(&(ig_accordion_t){ .title = "Selectable Code Snippet", .badge = "Copyable", .open = s->acc_open }) {
                                ig_build_code_block(ctx, "ig_sig_t n = ig_sig_i32(ctx, 42);\nreturn n.raw;", IG_LANG_C11, "Sample C11 Block");
                            }
                        }
                    }
                }
            }

            /* ── Overlays: Frosted Modal, Side Drawer, Anchored Popover ── */
            IG_MODAL(&(ig_modal_t){ .title = "Frosted Focus-Trapped Modal", .open = s->modal_open }) {
                IG_TEXT("Tab cycles strictly inside this modal; Escape or scrim click dismisses and restores focus cleanly.",
                         &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.5f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Confirm Modal", .variant = IG_BTN_SOLID, .on_click = m3_on_modal_close, .ud = s,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Cancel Modal", .variant = IG_BTN_SURFACE, .on_click = m3_on_modal_close, .ud = s,
                    });
                }
            }

            IG_DRAWER(&(ig_drawer_t){ .title = "Settings Drawer", .open = s->drawer_open, .width = ig_rem(18.0f) }) {
                IG_TEXT("Slide-over frosted side panel with focus trap and Esc dismissal.",
                         &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Smooth Springs", .checked = s->switch_springs });
                IG_BUTTON(&(ig_btn_t){ .label = "Close Drawer", .variant = IG_BTN_SOLID, .on_click = m3_on_drawer_toggle, .ud = s });
            }

            IG_POPOVER(&(ig_popover_t){ .anchor = s->popover_anchor_btn, .side = IG_SIDE_BOTTOM, .open = s->popover_open, .a11y_label = "Quick Info Popover" }) {
                IG_TEXT("Viewport-Clamped Popover", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY });
                IG_TEXT("Flips automatically near screen edges.", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                IG_BUTTON(&(ig_btn_t){ .label = "Dismiss Popover", .variant = IG_BTN_SURFACE, .on_click = m3_on_popover_toggle, .ud = s });
            }
        }
    }
}

#endif /* IGNI_M3_SHOWCASE_SCENE_H */
