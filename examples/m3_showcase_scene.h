#ifndef IGNITE_M3_SHOWCASE_SCENE_H
#define IGNITE_M3_SHOWCASE_SCENE_H

#include <igniteui/igniteui.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    iui_ctx_t          *ctx;
    iui_win_t           win;

    /* Reactive state signals */
    iui_sig_t           active_tab;
    iui_sig_t           seg_mode;
    iui_sig_t           chip_filter;
    iui_sig_t           check_aa;
    iui_sig_t           switch_springs;
    iui_sig_t           radio_backend;
    iui_sig_t           slider_h_val;
    iui_sig_t           slider_v_val;
    iui_sig_t           select_lang;
    iui_sig_t           acc_open;
    iui_sig_t           split_ratio;
    iui_sig_t           vlist_total;
    iui_sig_t           vlist_sel;
    iui_sig_t           tree_sel;
    iui_sig_t           table_sel;
    iui_sig_t           table_sort_col;
    iui_sig_t           table_sort_asc;
    iui_sig_t           modal_open;
    iui_sig_t           drawer_open;
    iui_sig_t           popover_open;
    iui_sig_t           spark_ver;
    iui_sig_t           tf_val;
    iui_sig_t           menu_action;
    iui_sig_t           pal_action;
    iui_sig_t           dnd_rev;
    iui_sig_t           tree_rev;
    iui_sig_t           hint_clicks;
    iui_sig_t           telemetry_txt;

    /* Documents & Managers */
    iui_doc_t           tf_doc;
    iui_doc_t           code_doc;
    iui_virtual_list_t *vlist_rt;
    iui_context_menu_t *cmenu;
    iui_tooltip_mgr_t  *tooltips;
    iui_toast_mgr_t    *toasts;
    iui_palette_t      *palette;
    iui_hints_t        *hints;
    iui_inspector_t    *inspector;

    /* Key handles */
    iui_node_t          menu_anchor_btn;
    iui_node_t          popover_anchor_btn;
    iui_node_t          modal_trigger_btn;
    iui_node_t          split_handle_node;

    /* Mutable data backing */
    const char         *dnd_items[4];
    iui_tree_item_t     tree_items[8];
    float               spark_samples[16];
} m3_showcase_t;

static void m3_compute_telemetry(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    const char *tf   = iui_sig_get_str(ctx, s->tf_val);
    const char *ma   = iui_sig_get_str(ctx, s->menu_action);
    const char *pa   = iui_sig_get_str(ctx, s->pal_action);
    float sp         = iui_sig_get_f32(ctx, s->split_ratio);
    bool mod         = iui_sig_get_bool(ctx, s->modal_open);
    int32_t hc       = iui_sig_get_i32(ctx, s->hint_clicks);
    (void)iui_sig_get_i32(ctx, s->dnd_rev);
    (void)iui_sig_get_i32(ctx, s->tree_rev);
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, s->code_doc));

    uint32_t exp_cnt = 0u;
    for (uint32_t i = 0u; i < 8u; i++) {
        if (s->tree_items[i].has_children && s->tree_items[i].expanded) exp_cnt++;
    }
    uint32_t vl_first = s->vlist_rt ? iui_virtual_list_first_visible(s->vlist_rt) : 0u;
    iui_str_fmt(out, "tf=%s | lines=%u | split=%d%% | dnd0=%s | treeExp=%u | menu=%s | pal=%s | modal=%s | hints=%d | vl=%u",
                tf ? tf : "",
                iui_doc_line_count(ctx, s->code_doc),
                (int)(sp * 100.0f + 0.5f),
                s->dnd_items[0] ? s->dnd_items[0] : "",
                exp_cnt,
                ma ? ma : "none",
                pa ? pa : "none",
                mod ? "open" : "closed",
                (int)hc,
                vl_first);
}

static void m3_on_theme(iui_ev_t *ev, void *ud) {
    (void)ud;
    iui_theme_toggle(ev->ctx);
}

static void m3_on_modal_open(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_bool(ev->ctx, s->modal_open, true);
}

static void m3_on_modal_close(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_bool(ev->ctx, s->modal_open, false);
}

static void m3_on_drawer_toggle(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_bool(ev->ctx, s->drawer_open, !iui_sig_get_bool(ev->ctx, s->drawer_open));
}

static void m3_on_popover_toggle(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_bool(ev->ctx, s->popover_open, !iui_sig_get_bool(ev->ctx, s->popover_open));
}

static void m3_on_palette_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_palette_open(s->palette);
}

static void m3_on_hints_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_hints_toggle(s->hints);
}

static void m3_on_inspector_btn(iui_ev_t *ev, void *ud) {
    (void)ev;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_inspector_toggle(s->inspector);
}

static void m3_on_hint_target(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_i32(ev->ctx, s->hint_clicks, iui_sig_get_i32(ev->ctx, s->hint_clicks) + 1);
    iui_toast_push(s->toasts, "Action triggered!", IUI_TONE_SUCCESS, 1800u);
}

static void m3_on_sub_export_png(iui_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_str(ctx, s->menu_action, "export_png");
    iui_toast_push(s->toasts, "Submenu: Export PNG", IUI_TONE_ACCENT, 1800u);
}

static void m3_on_sub_export_svg(iui_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_str(ctx, s->menu_action, "export_svg");
    iui_toast_push(s->toasts, "Submenu: Export SVG", IUI_TONE_ACCENT, 1800u);
}

static void m3_on_menu_copy(iui_ctx_t *ctx, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_str(ctx, s->menu_action, "copy_code");
}

static void m3_on_menu_theme(iui_ctx_t *ctx, void *ud) {
    (void)ud;
    iui_theme_toggle(ctx);
}

static void m3_on_open_menu(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    static iui_menu_item_t k_export_sub[2];
    static iui_menu_item_t k_root_menu[4];

    k_export_sub[0] = (iui_menu_item_t){
        .label = "Export PNG", .shortcut = "Ctrl+P", .icon = IUI_ICON_FILE,
        .on_select = m3_on_sub_export_png, .ud = s,
    };
    k_export_sub[1] = (iui_menu_item_t){
        .label = "Export SVG", .shortcut = "Ctrl+S", .icon = IUI_ICON_LAYERS,
        .on_select = m3_on_sub_export_svg, .ud = s,
    };

    k_root_menu[0] = (iui_menu_item_t){
        .label = "Copy Buffer", .shortcut = "Ctrl+C", .icon = IUI_ICON_COPY,
        .on_select = m3_on_menu_copy, .ud = s,
    };
    k_root_menu[1] = (iui_menu_item_t){
        .label = "Export", .icon = IUI_ICON_EXTERNAL_LINK,
        .children = k_export_sub, .child_count = 2u,
    };
    k_root_menu[2] = (iui_menu_item_t){ .separator = true };
    k_root_menu[3] = (iui_menu_item_t){
        .label = "Toggle Theme", .shortcut = "T", .icon = IUI_ICON_SUN_MOON,
        .on_select = m3_on_menu_theme, .ud = NULL,
    };

    iui_context_menu_open_at_node(s->cmenu, s->menu_anchor_btn, k_root_menu, 4u);
    ev->stop_propagation = true;
}

static void m3_on_pal_cmd(iui_ctx_t *ctx, uint32_t id, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    if (id == 1u) {
        iui_theme_toggle(ctx);
        iui_sig_set_str(ctx, s->pal_action, "toggle_theme");
    } else if (id == 2u) {
        iui_sig_set_bool(ctx, s->modal_open, true);
        iui_sig_set_str(ctx, s->pal_action, "open_modal");
    } else if (id == 3u) {
        iui_inspector_toggle(s->inspector);
        iui_sig_set_str(ctx, s->pal_action, "toggle_inspector");
    } else if (id == 4u) {
        iui_sig_set_f32(ctx, s->split_ratio, 0.5f);
        iui_sig_set_str(ctx, s->pal_action, "reset_split");
    }
}

static void m3_on_dnd_reorder(iui_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    (void)from_idx; (void)to_idx;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_i32(ctx, s->dnd_rev, iui_sig_get_i32(ctx, s->dnd_rev) + 1);
    iui_toast_push(s->toasts, "List reordered!", IUI_TONE_SUCCESS, 1500u);
}

static void m3_on_tree_toggle(iui_ctx_t *ctx, uint32_t item_id, bool expanded, void *ud) {
    (void)item_id; (void)expanded;
    m3_showcase_t *s = (m3_showcase_t *)ud;
    iui_sig_set_i32(ctx, s->tree_rev, iui_sig_get_i32(ctx, s->tree_rev) + 1);
}

static void m3_on_vlist_wheel_sync(iui_ev_t *ev, void *ud) {
    m3_showcase_t *s = (m3_showcase_t *)ud;
    (void)ev;
    iui_sig_set_i32(s->ctx, s->dnd_rev, iui_sig_get_i32(s->ctx, s->dnd_rev) + 1);
}

static uint64_t m3_vlist_key(uint32_t index, void *ud) {
    (void)ud;
    return (uint64_t)index + 1u;
}

static void m3_vlist_mount_row(iui_ctx_t *ctx, iui_node_t row_container, uint32_t index, uint64_t key, void *ud) {
    (void)key; (void)ud;
    char buf[64];
    snprintf(buf, sizeof(buf), "Row #%06u  -  DOD Virtual Slot", index);
    IUI_MOUNT(ctx, row_container) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                        .gap = iui_rem(0.5f), .pad = iui_pad_xy_rem(0.65f, 0.25f),
                        .w = iui_auto(), .min_w = iui_pct(100.0f), .h = iui_pct(100.0f) },
            .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
            .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = buf,
        }) {
            iui_node_t rt = IUI_TEXT(buf, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY });
            iui_layout_in_t rtli = *iui_node_get_layout(ctx, rt);
            rtli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, rt, &rtli);
            IUI_BADGE(&(iui_badge_t){ .text = (index % 2u == 0u) ? "144Hz" : "O(vis)", .tone = IUI_TONE_ACCENT });
        }
    }
}

static inline bool m3_showcase_tick(iui_ctx_t *ctx, float dt_sec, void *ud) {
    (void)ctx; (void)dt_sec; (void)ud;
    return false; /* 0% idle CPU when no spring animation is running! */
}

static void m3_showcase_mount(iui_ctx_t *ctx, iui_win_t win, m3_showcase_t *s) {
    memset(s, 0, sizeof(*s));
    s->ctx = ctx;
    s->win = win;

    s->active_tab     = iui_sig_i32(ctx, 0);
    s->seg_mode       = iui_sig_i32(ctx, 1);
    s->chip_filter    = iui_sig_i32(ctx, 0);
    s->check_aa       = iui_sig_bool(ctx, true);
    s->switch_springs = iui_sig_bool(ctx, true);
    s->radio_backend  = iui_sig_i32(ctx, 0);
    s->slider_h_val   = iui_sig_f32(ctx, 0.68f);
    s->slider_v_val   = iui_sig_f32(ctx, 0.55f);
    s->select_lang    = iui_sig_i32(ctx, 0);
    s->acc_open       = iui_sig_bool(ctx, true);
    s->split_ratio    = iui_sig_f32(ctx, 0.50f);
    s->vlist_total    = iui_sig_i32(ctx, 100000);
    s->vlist_sel      = iui_sig_i32(ctx, 0);
    s->tree_sel       = iui_sig_i32(ctx, 1);
    s->table_sel      = iui_sig_i32(ctx, 0);
    s->table_sort_col = iui_sig_i32(ctx, -1);
    s->table_sort_asc = iui_sig_bool(ctx, true);
    s->modal_open     = iui_sig_bool(ctx, false);
    s->drawer_open    = iui_sig_bool(ctx, false);
    s->popover_open   = iui_sig_bool(ctx, false);
    s->spark_ver      = iui_sig_i32(ctx, 1);
    s->tf_val         = iui_sig_str(ctx, "Ignite");
    s->menu_action    = iui_sig_str(ctx, "none");
    s->pal_action     = iui_sig_str(ctx, "none");
    s->dnd_rev        = iui_sig_i32(ctx, 0);
    s->tree_rev       = iui_sig_i32(ctx, 0);
    s->hint_clicks    = iui_sig_i32(ctx, 0);

    s->tf_doc = iui_doc_create(ctx, "Ignite");
    s->code_doc = iui_doc_create(ctx,
        "#include <igniteui/igniteui.h>\n"
        "/* Pure ISO C11 DOD Retained UI */\n"
        "static int compute_fps(uint32_t hz) {\n"
        "    const char *tag = \"144Hz\";\n"
        "    return (int)hz; // zero bloat\n"
        "}\n");

    s->dnd_items[0] = "Alpha Task";
    s->dnd_items[1] = "Beta Shader";
    s->dnd_items[2] = "Gamma Layout";
    s->dnd_items[3] = "Delta Signals";

    s->tree_items[0] = (iui_tree_item_t){ 1u, 0u, "src",             "dir",  IUI_ICON_FOLDER, true,  true  };
    s->tree_items[1] = (iui_tree_item_t){ 2u, 1u, "core",            "14",   IUI_ICON_FOLDER, true,  true  };
    s->tree_items[2] = (iui_tree_item_t){ 3u, 2u, "iui_doc.c",       "C11",  IUI_ICON_CODE,   false, false };
    s->tree_items[3] = (iui_tree_item_t){ 4u, 2u, "iui_components.c","C11",  IUI_ICON_CODE,   false, false };
    s->tree_items[4] = (iui_tree_item_t){ 5u, 1u, "backends",        "2",    IUI_ICON_FOLDER, true,  false };
    s->tree_items[5] = (iui_tree_item_t){ 6u, 5u, "iui_wayland.c",   "WL",   IUI_ICON_FILE,   false, false };
    s->tree_items[6] = (iui_tree_item_t){ 7u, 5u, "iui_wasm.c",      "WASM", IUI_ICON_FILE,   false, false };
    s->tree_items[7] = (iui_tree_item_t){ 8u, 0u, "Makefile",        "make", IUI_ICON_FILE,   false, false };

    static const float k_spark[16] = {
        12.0f, 18.0f, 15.0f, 26.0f, 34.0f, 29.0f, 44.0f, 52.0f,
        48.0f, 61.0f, 57.0f, 70.0f, 66.0f, 82.0f, 79.0f, 94.0f
    };
    memcpy(s->spark_samples, k_spark, sizeof(k_spark));

    s->telemetry_txt = iui_memo_str(ctx, m3_compute_telemetry, s);

    /* Universal Overlays & Navigation */
    s->cmenu     = iui_context_menu_create(ctx, win);
    s->tooltips  = iui_tooltip_mgr_create(ctx, win);
    s->toasts    = iui_toast_mgr_create(ctx, win);
    s->palette   = iui_palette_create(ctx, win);
    s->hints     = iui_hints_create(ctx, win);
    s->inspector = iui_inspector_create(ctx, win);

    iui_palette_add_cmd(s->palette, 1u, "Theme",   "Toggle Dark / Light",     "T",            m3_on_pal_cmd, s);
    iui_palette_add_cmd(s->palette, 2u, "Overlay", "Open Frosted Modal",      "M",            m3_on_pal_cmd, s);
    iui_palette_add_cmd(s->palette, 3u, "Tools",   "Toggle Element Inspector","Ctrl+Shift+I", m3_on_pal_cmd, s);
    iui_palette_add_cmd(s->palette, 4u, "Layout",  "Reset Split Pane Ratio",  "R",            m3_on_pal_cmd, s);

    iui_node_t root = iui_win_root(ctx, win);
    IUI_MOUNT(ctx, root) {
        IUI_BOX(&(iui_box_t){
            .layout = { .fill = true, .dir = IUI_DIR_COL, .pad = iui_pad_rem(0.75f), .gap = iui_rem(0.65f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI M3 Showcase",
        }) {
            /* ── Sticky Responsive Header Toolbar ── */
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "IGNITE " IGNITE_UI_VERSION_TAG, .tone = IUI_TONE_ACCENT });
                    IUI_TEXT("Component & Text Engine Showcase", &(iui_text_t){
                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .selectable = true,
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                    iui_node_t btn_act = IUI_BUTTON(&(iui_btn_t){
                        .label = "Pulse", .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID,
                        .on_click = m3_on_hint_target, .ud = s,
                    });
                    iui_tooltip_attach(s->tooltips, btn_act, "Trigger reactive counter & toast notification");
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Theme", .icon = IUI_ICON_SUN_MOON, .variant = IUI_BTN_TINTED,
                        .on_click = m3_on_theme,
                    });
                    s->menu_anchor_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Menu", .icon = IUI_ICON_MENU, .variant = IUI_BTN_SURFACE,
                        .on_click = m3_on_open_menu, .ud = s,
                    });
                    s->modal_trigger_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Modal", .icon = IUI_ICON_LAYERS, .variant = IUI_BTN_SURFACE,
                        .on_click = m3_on_modal_open, .ud = s,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Drawer", .icon = IUI_ICON_WINDOW, .variant = IUI_BTN_SURFACE,
                        .on_click = m3_on_drawer_toggle, .ud = s,
                    });
                    s->popover_anchor_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Popover", .icon = IUI_ICON_INFO, .variant = IUI_BTN_OUTLINE,
                        .on_click = m3_on_popover_toggle, .ud = s,
                    });
                    IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_SEARCH, .a11y_label = "Open Command Palette",
                        .variant = IUI_BTN_GHOST, .on_click = m3_on_palette_btn, .ud = s,
                    });
                    IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_SPARKLES, .a11y_label = "Toggle Vimium Hints",
                        .variant = IUI_BTN_GHOST, .on_click = m3_on_hints_btn, .ud = s,
                    });
                    IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_EYE, .a11y_label = "Toggle Element Inspector",
                        .variant = IUI_BTN_GHOST, .on_click = m3_on_inspector_btn, .ud = s,
                    });
                }
            }

            /* Live telemetry bar (selectable + exposed in a11y tree) */
            IUI_TEXT_BIND(s->telemetry_txt, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true,
            });

            /* ── Scrollable Responsive Showcase Body ── */
            IUI_SCROLL(&(iui_scroll_t){ .scroll_y = true, .fill = true, .pad = iui_pad_trbl_rem(0.0f, 0.85f, 0.5f, 0.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {

                    /* 1. TextField + C11 Syntax-Highlighted Code Editor */
                    IUI_CARD(&(iui_card_t){
                        .title = "Real Text & Document Engine", .badge = "Gap Buffer + C11",
                        .elev = IUI_ELEV_1, .gap = iui_rem(0.55f),
                    }) {
                        static const char *const k_crumbs[3] = { "ignite-ui", "src", "iui_doc.c" };
                        IUI_BREADCRUMBS(&(iui_breadcrumbs_t){ .items = k_crumbs, .count = 3u });

                        IUI_TEXTFIELD(&(iui_textfield_t){
                            .doc = s->tf_doc, .value_sig = s->tf_val,
                            .placeholder = "Type, select, undo/redo...", .a11y_label = "Primary TextField",
                        });

                        IUI_CODE_EDITOR(&(iui_editor_t){
                            .doc = s->code_doc, .lang = IUI_LANG_C11, .line_numbers = true,
                            .h = iui_rem(10.5f), .a11y_label = "C11 Code Editor",
                        });
                    }

                    /* 2. Resizable Split Pane: Collapsible Tree + 100k Virtual List */
                    IUI_CARD(&(iui_card_t){
                        .title = "Split Panes, Virtual Tree & 100k List", .badge = "O(visible)",
                        .elev = IUI_ELEV_1, .gap = iui_rem(0.55f),
                    }) {
                        iui_split_nodes_t sp = iui_build_split_pane(ctx, &(iui_split_pane_t){
                            .vertical = false, .ratio = s->split_ratio, .default_ratio = 0.50f,
                            .h = iui_rem(12.5f), .a11y_label = "Workspace Split Handle",
                        });
                        s->split_handle_node = sp.handle;

                        IUI_INTO(sp.pane_a) {
                            IUI_TREE(&(iui_tree_t){
                                .items = s->tree_items, .count = 8u, .selected_id = s->tree_sel,
                                .fill = true, .a11y_label = "Project Tree",
                                .on_toggle = m3_on_tree_toggle, .ud = s,
                            });
                        }
                        IUI_INTO(sp.pane_b) {
                            iui_vlist_nodes_t vl = iui_build_vlist(ctx, &(iui_vlist_t){
                                .total_count = s->vlist_total, .selected_index = s->vlist_sel,
                                .row_height_rem = 2.25f, .overscan = 2u, .fill = true,
                                .a11y_label = "100k Virtual List",
                                .key_fn = m3_vlist_key, .mount_row = m3_vlist_mount_row, .ud = s,
                            });
                            s->vlist_rt = vl.vl;
                            iui_node_on(ctx, vl.scroll_box, IUI_EV_SCROLL, false, m3_on_vlist_wheel_sync, s);
                        }
                    }

                    /* 3. Layers 1-3 Controls & Drag-and-Drop */
                    IUI_GRID(&(iui_grid_t){
                        .cols = "repeat(auto-fit, minmax(12rem, 1fr))",
                        .gap  = iui_rem(0.75f),
                    }) {
                        IUI_CARD(&(iui_card_t){
                            .title = "Controls & Indicators", .badge = "WCAG AA+",
                            .elev = IUI_ELEV_1, .gap = iui_rem(0.55f),
                        }) {
                            static const char *const k_tabs[3]  = { "Core", "GPU", "Docs" };
                            static const char *const k_segs[3]  = { "Auto", "144Hz", "Calm" };
                            static const char *const k_chips[4] = { "C11", "DOD", "SDF", "WASM" };
                            static const char *const k_rad[2]   = { "Vulkan", "WebGPU" };
                            static const char *const k_opts[3]  = { "ISO C11", "GLSL 450", "WGSL" };

                            IUI_TABS(&(iui_tabs_t){ .labels = k_tabs, .count = 3u, .active = s->active_tab, .a11y_label = "Showcase Tabs" });
                            IUI_SEGMENTED(&(iui_segmented_t){ .labels = k_segs, .count = 3u, .active = s->seg_mode, .a11y_label = "Frame Pacing" });
                            IUI_CHIP_FLOW(&(iui_chip_flow_t){ .labels = k_chips, .count = 4u, .active_sig = s->chip_filter });
                            IUI_CHECKBOX(&(iui_checkbox_t){ .label = "Analytical AA", .checked = s->check_aa });
                            IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "144Hz Springs", .checked = s->switch_springs });
                            IUI_RADIO_GROUP(&(iui_radio_group_t){ .options = k_rad, .count = 2u, .selected = s->radio_backend, .horizontal = true, .a11y_label = "Renderer" });
                            IUI_SELECT(&(iui_select_t){ .label = "Shader Language", .options = k_opts, .count = 3u, .selected = s->select_lang });
                            IUI_SLIDER(&(iui_slider_t){ .label = "Blur Radius", .value = s->slider_h_val });
                            IUI_PROGRESS_BAR(&(iui_progress_t){ .label = "Linear Progress", .value = s->slider_h_val, .tone = IUI_TONE_SUCCESS });

                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .align_y = IUI_CENTER, .wrap = true }) {
                                IUI_PROGRESS_RING(&(iui_progress_ring_t){ .label = "Ring Progress", .value = s->slider_h_val, .tone = IUI_TONE_ACCENT });
                                IUI_SLIDER_V(&(iui_slider_v_t){ .label = "Gain", .value = s->slider_v_val, .h = iui_rem(5.5f) });
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .wrap = true }) {
                                    IUI_BUTTON(&(iui_btn_t){ .label = "Danger", .variant = IUI_BTN_DANGER, .on_click = m3_on_hint_target, .ud = s });
                                    IUI_BUTTON(&(iui_btn_t){ .label = "Disabled", .variant = IUI_BTN_SURFACE, .disabled = true });
                                }
                            }
                        }

                        IUI_CARD(&(iui_card_t){
                            .title = "Data, Telemetry & DnD", .badge = "Live Vectors",
                            .elev = IUI_ELEV_1, .gap = iui_rem(0.55f),
                        }) {
                            IUI_KV_ROW(&(iui_kv_row_t){ .key = "Pipeline", .value = "RGBA16F Linear", .tone = IUI_TONE_ACCENT, .selectable = true });
                            IUI_KV_ROW(&(iui_kv_row_t){ .key = "Idle CPU", .value = "0.0%", .tone = IUI_TONE_SUCCESS });
                            IUI_SPARKLINE(&(iui_sparkline_t){
                                .samples = s->spark_samples, .count = 16u, .version_sig = s->spark_ver,
                                .tone = IUI_TONE_ACCENT, .area_fill = true, .h = iui_rem(3.6f),
                                .a11y_label = "Frame Throughput Sparkline",
                            });

                            static const iui_table_col_t k_cols[3] = {
                                { "Module", 1.4f, true }, { "LOC", 0.7f, true }, { "Status", 0.9f, true }
                            };
                            static const char *const k_cells[9] = {
                                "iui_doc.c", "640", "PASS",
                                "iui_layout.c", "1055", "PASS",
                                "iui_signal.c", "1948", "PASS",
                            };
                            IUI_TABLE(&(iui_table_t){
                                .cols = k_cols, .col_count = 3u, .cells = k_cells, .row_count = 3u,
                                .selected_row = s->table_sel, .sort_col = s->table_sort_col, .sort_asc = s->table_sort_asc,
                                .a11y_label = "Module Table",
                            });

                            IUI_DND_LIST(&(iui_dnd_list_t){
                                .items = s->dnd_items, .count = 4u, .a11y_label = "Reorderable Tasks",
                                .on_reorder = m3_on_dnd_reorder, .ud = s,
                            });

                            IUI_ACCORDION(&(iui_accordion_t){ .title = "Selectable Code Snippet", .badge = "Copyable", .open = s->acc_open }) {
                                iui_build_code_block(ctx, "iui_sig_t n = iui_sig_i32(ctx, 42);\nreturn n.raw;", IUI_LANG_C11, "Sample C11 Block");
                            }
                        }
                    }
                }
            }

            /* ── Overlays: Frosted Modal, Side Drawer, Anchored Popover ── */
            IUI_MODAL(&(iui_modal_t){ .title = "Frosted Focus-Trapped Modal", .open = s->modal_open }) {
                IUI_TEXT("Tab cycles strictly inside this modal; Escape or scrim click dismisses and restores focus cleanly.",
                         &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .selectable = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.5f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Confirm Modal", .variant = IUI_BTN_SOLID, .on_click = m3_on_modal_close, .ud = s,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Cancel Modal", .variant = IUI_BTN_SURFACE, .on_click = m3_on_modal_close, .ud = s,
                    });
                }
            }

            IUI_DRAWER(&(iui_drawer_t){ .title = "Settings Drawer", .open = s->drawer_open, .width = iui_rem(18.0f) }) {
                IUI_TEXT("Slide-over frosted side panel with focus trap and Esc dismissal.",
                         &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){ .label = "Smooth Springs", .checked = s->switch_springs });
                IUI_BUTTON(&(iui_btn_t){ .label = "Close Drawer", .variant = IUI_BTN_SOLID, .on_click = m3_on_drawer_toggle, .ud = s });
            }

            IUI_POPOVER(&(iui_popover_t){ .anchor = s->popover_anchor_btn, .side = IUI_SIDE_BOTTOM, .open = s->popover_open, .a11y_label = "Quick Info Popover" }) {
                IUI_TEXT("Viewport-Clamped Popover", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                IUI_TEXT("Flips automatically near screen edges.", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                IUI_BUTTON(&(iui_btn_t){ .label = "Dismiss Popover", .variant = IUI_BTN_SURFACE, .on_click = m3_on_popover_toggle, .ud = s });
            }
        }
    }
}

#endif /* IGNITE_M3_SHOWCASE_SCENE_H */
