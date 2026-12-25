#ifndef IGNI_FLAGSHIP_SITE_COMP_V5_LISTS_H
#define IGNI_FLAGSHIP_SITE_COMP_V5_LISTS_H

/* ==================== Page 16: ListItem, InlineEdit, Keymap & 100k VGrid ==================== */

#define CW_V5_LIST_N 5u

typedef struct {
    uint64_t    key;
    ig_icon_t   icon;
    const char *default_title;
    const char *subtitle;
    const char *meta;
    ig_sig_t    title_sig;
    ig_sig_t    meta_sig;
    bool        pinned;
} cw_v5_item_t;

typedef struct {
    site_app_t     *app;
    cw_v5_item_t    items[CW_V5_LIST_N];
    uint32_t        active_idx;
    ig_selection_t *list_sel;
    ig_keymap_t    *keymap;
    ig_sig_t        rename_sig;
    ig_sig_t        list_status_sig;

    /* 100k VGrid state */
    ig_vgrid_rt_t  *vg;
    ig_selection_t *grid_sel;
    ig_sig_t        total_sig;
    ig_sig_t        grid_status_sig;
} cw_v5_lists_rt_t;

typedef struct {
    cw_v5_lists_rt_t *rt;
    uint32_t          idx;
} cw_v5_row_ud_t;

typedef struct {
    cw_v5_lists_rt_t *rt;
    ig_node_t         card;
    uint32_t          index;
    uint64_t          key;
} cw_v5_cell_ud_t;

static uint64_t cw_v5_list_key_at(uint32_t idx, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    return idx < CW_V5_LIST_N ? rt->items[idx].key : 0u;
}

static uint64_t cw_v5_vgrid_key_at(uint32_t idx, void *ud) {
    (void)ud;
    return (uint64_t)idx + 1u;
}

static void cw_v5_list_update_status(ig_ctx_t *ctx, cw_v5_lists_rt_t *rt, const char *note) {
    if (!rt) return;
    const char *title = ig_sig_get_str(ctx, rt->items[rt->active_idx].title_sig);
    uint32_t sel_n = rt->list_sel ? ig_selection_count(rt->list_sel) : 0u;
    ig_sig_fmt(ctx, rt->list_status_sig,
               "%s  |  Active: \"%s\" (%s)  |  Selected: %u / %u",
               note, title ? title : "",
               rt->items[rt->active_idx].pinned ? "Pinned" : "Unpinned",
               (unsigned)sel_n, (unsigned)CW_V5_LIST_N);
}

static void cw_v5_list_toggle_pin_idx(ig_ctx_t *ctx, cw_v5_lists_rt_t *rt, uint32_t idx) {
    if (!rt || idx >= CW_V5_LIST_N) return;
    rt->items[idx].pinned = !rt->items[idx].pinned;
    ig_sig_fmt(ctx, rt->items[idx].meta_sig, "%s%s",
               rt->items[idx].pinned ? "[Pin] " : "", rt->items[idx].meta);
    cw_v5_list_update_status(ctx, rt, rt->items[idx].pinned ? "Pinned item" : "Unpinned item");
}

static void cw_v5_list_on_row_click(ig_ev_t *ev, void *ud) {
    cw_v5_row_ud_t *ru = (cw_v5_row_ud_t *)ud;
    if (!ru || !ru->rt || ru->idx >= CW_V5_LIST_N) return;
    cw_v5_lists_rt_t *rt = ru->rt;
    rt->active_idx = ru->idx;
    const char *title = ig_sig_get_str(ev->ctx, rt->items[rt->active_idx].title_sig);
    ig_sig_set_str(ev->ctx, rt->rename_sig, title ? title : "");
    cw_v5_list_update_status(ev->ctx, rt, "Selected row");
}

static void cw_v5_list_on_pin_btn(ig_ev_t *ev, void *ud) {
    cw_v5_row_ud_t *ru = (cw_v5_row_ud_t *)ud;
    if (!ru || !ru->rt) return;
    ru->rt->active_idx = ru->idx;
    cw_v5_list_toggle_pin_idx(ev->ctx, ru->rt, ru->idx);
    ev->stop_propagation = true;
}

static void cw_v5_list_on_inspect_btn(ig_ev_t *ev, void *ud) {
    cw_v5_row_ud_t *ru = (cw_v5_row_ud_t *)ud;
    if (!ru || !ru->rt || ru->idx >= CW_V5_LIST_N) return;
    cw_v5_lists_rt_t *rt = ru->rt;
    rt->active_idx = ru->idx;
    const char *title = ig_sig_get_str(ev->ctx, rt->items[ru->idx].title_sig);
    ig_sig_set_str(ev->ctx, rt->rename_sig, title ? title : "");
    cw_v5_list_update_status(ev->ctx, rt, "Loaded into inline editor");
    ev->stop_propagation = true;
}

static void cw_v5_list_mount_trailing(ig_ctx_t *ctx, void *ud) {
    ig_ctx_t *_ig_ctx = ctx;
    cw_v5_row_ud_t *ru = (cw_v5_row_ud_t *)ud;
    if (!ru || !ru->rt || ru->idx >= CW_V5_LIST_N) return;
    char pin_lbl[64], ins_lbl[64];
    snprintf(pin_lbl, sizeof(pin_lbl), "Pin %s", ru->rt->items[ru->idx].default_title);
    snprintf(ins_lbl, sizeof(ins_lbl), "Inspect %s", ru->rt->items[ru->idx].default_title);

    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.20f), .align_y = IG_CENTER }) {
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_PIN, .variant = IG_BTN_GHOST, .size_rem = 1.85f,
            .a11y_label = pin_lbl, .tooltip = "Pin item (Ctrl+Shift+P)",
            .show_on_parent_hover = true, .on_click = cw_v5_list_on_pin_btn, .ud = ru,
        });
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_EYE, .variant = IG_BTN_GHOST, .size_rem = 1.85f,
            .a11y_label = ins_lbl, .tooltip = "Focus item for rename",
            .show_on_parent_hover = true, .on_click = cw_v5_list_on_inspect_btn, .ud = ru,
        });
    }
}

static void cw_v5_keymap_exec(ig_ctx_t *ctx, uint32_t id, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!rt) return;
    if (id == 101u) {
        cw_v5_list_toggle_pin_idx(ctx, rt, rt->active_idx);
    } else if (id == 102u) {
        ig_selection_select_all(rt->list_sel, CW_V5_LIST_N, cw_v5_list_key_at, rt);
        cw_v5_list_update_status(ctx, rt, "Selected all items (ig_keymap_t)");
    } else if (id == 103u) {
        IG_BATCH(ctx) {
            for (uint32_t i = 0u; i < CW_V5_LIST_N; i++) {
                rt->items[i].pinned = false;
                ig_sig_set_str(ctx, rt->items[i].title_sig, rt->items[i].default_title);
                ig_sig_set_str(ctx, rt->items[i].meta_sig, rt->items[i].meta);
            }
            ig_sig_set_str(ctx, rt->rename_sig, rt->items[rt->active_idx].default_title);
        }
        cw_v5_list_update_status(ctx, rt, "Reset workspace names");
    }
}

static void cw_v5_rename_commit(ig_ctx_t *ctx, const char *new_text, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!rt || !new_text || !new_text[0]) return;
    ig_sig_set_str(ctx, rt->items[rt->active_idx].title_sig, new_text);
    cw_v5_list_update_status(ctx, rt, "Renamed via IG_INLINE_EDIT");
    if (rt->app && rt->app->toasts) {
        char msg[96];
        snprintf(msg, sizeof(msg), "Renamed item to \"%s\"", new_text);
        ig_toast_push(rt->app->toasts, msg, IG_TONE_SUCCESS, 1500u);
    }
}

static void cw_v5_rename_cancel(ig_ctx_t *ctx, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    cw_v5_list_update_status(ctx, rt, "Inline rename reverted (Escape)");
}

/* ── Card 1: IG_LIST_ITEM, IG_INLINE_EDIT & Scoped ig_keymap_t ── */
static void cw_mount_v5_list_card(ig_ctx_t *ctx, cw_v5_lists_rt_t *rt) {
    ig_ctx_t *_ig_ctx = ctx;
    rt->keymap = ig_keymap_create(ctx, rt->app->win);
    if (rt->keymap) {
        ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
            .id = 101u, .category = "Workspace", .label = "Toggle Pin Item",
            .chord = "Ctrl+Shift+P", .icon = IG_ICON_PIN, .on_exec = cw_v5_keymap_exec, .ud = rt,
        });
        ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
            .id = 102u, .category = "Workspace", .label = "Select All Items",
            .chord = "Ctrl+Shift+A", .icon = IG_ICON_CHECK, .on_exec = cw_v5_keymap_exec, .ud = rt,
        });
        ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
            .id = 103u, .category = "Workspace", .label = "Reset Names",
            .chord = "Ctrl+Shift+0", .icon = IG_ICON_REPEAT, .on_exec = cw_v5_keymap_exec, .ud = rt,
        });
    }

    uint32_t menu_ids[3] = { 101u, 102u, 103u };
    ig_menu_item_t menu[3];
    uint32_t menu_n = rt->keymap ? ig_keymap_build_menu(rt->keymap, menu_ids, 3u, menu, 3u) : 0u;

    cw_v5_row_ud_t *ruds = (cw_v5_row_ud_t *)ig_scope_calloc(ctx, CW_V5_LIST_N, sizeof(cw_v5_row_ud_t));

    IG_CARD(&(ig_card_t){
        .title    = "IG_LIST_ITEM, IG_INLINE_EDIT & Scoped ig_keymap_t",
        .subtitle = "Hover any row to reveal trailing actions with 0 layout shift, right-click for a keymap-generated context menu, or press F2 / double-click the inline rename bar.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.70f),
    }) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                        .pad = ig_pad_xy_rem(0.75f, 0.55f), .w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
        }) {
            IG_TEXT("Inline Rename (F2 or Double-Click):", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
            IG_INLINE_EDIT(&(ig_inline_edit_t){
                .value_sig  = rt->rename_sig,
                .a11y_label = "Inline rename workspace item",
                .role       = IG_TYPE_BODY,
                .w          = ig_pct(100.0f),
                .on_commit  = cw_v5_rename_commit,
                .on_cancel  = cw_v5_rename_cancel,
                .ud         = rt,
            });
        }

        IG_COL(&(ig_col_t){ .gap = ig_rem(0.25f), .w = ig_pct(100.0f) }) {
            for (uint32_t i = 0u; i < CW_V5_LIST_N; i++) {
                if (ruds) { ruds[i].rt = rt; ruds[i].idx = i; }
                IG_LIST_ITEM(&(ig_list_item_t){
                    .leading_icon      = rt->items[i].icon,
                    .leading_icon_tok  = IG_TOK_ACCENT_FG,
                    .title_sig         = rt->items[i].title_sig,
                    .subtitle          = rt->items[i].subtitle,
                    .meta_sig          = rt->items[i].meta_sig,
                    .mount_trailing    = cw_v5_list_mount_trailing,
                    .trailing_on_hover = true,
                    .selection         = rt->list_sel,
                    .item_key          = rt->items[i].key,
                    .item_index        = i,
                    .total_count       = CW_V5_LIST_N,
                    .key_at            = cw_v5_list_key_at,
                    .key_at_ud         = rt,
                    .on_click          = cw_v5_list_on_row_click,
                    .menu_items        = menu_n > 0u ? menu : NULL,
                    .menu_count        = menu_n,
                    .a11y_label        = rt->items[i].default_title,
                    .ud                = ruds ? &ruds[i] : NULL,
                });
            }
        }

        IG_TEXT_BIND(rt->list_status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });
    }
}

/* ── Card 2: IG_VGRID (100,000-Item 2D Virtual Grid) + ig_selection_t ── */
static void cw_v5_grid_update_status(ig_ctx_t *ctx, cw_v5_lists_rt_t *rt) {
    if (!rt) return;
    uint32_t cols    = rt->vg ? ig_vgrid_cols(rt->vg) : 0u;
    uint32_t mounted = rt->vg ? ig_vgrid_mounted_count(rt->vg) : 0u;
    uint32_t sel_n   = rt->grid_sel ? ig_selection_count(rt->grid_sel) : 0u;
    uint64_t pri     = rt->grid_sel ? ig_selection_primary_key(rt->grid_sel) : 0u;
    if (pri > 0u) {
        ig_sig_fmt(ctx, rt->grid_status_sig,
                   "Items: 100,000  |  Auto-fit cols: %u  |  Mounted cells: %u (O(visible))  |  Selected: %u (primary #%llu)",
                   (unsigned)cols, (unsigned)mounted, (unsigned)sel_n, (unsigned long long)pri);
    } else {
        ig_sig_fmt(ctx, rt->grid_status_sig,
                   "Items: 100,000  |  Auto-fit cols: %u  |  Mounted cells: %u (O(visible))  |  Selected: 0",
                   (unsigned)cols, (unsigned)mounted);
    }
}

static void cw_v5_grid_sync_effect(ig_ctx_t *ctx, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!rt) return;
    (void)ig_sig_get_i32(ctx, ig_selection_version_sig(rt->grid_sel));
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    IG_UNTRACK(ctx) {
        cw_v5_grid_update_status(ctx, rt);
    }
}

static void cw_v5_cell_sel_effect(ig_ctx_t *ctx, void *ud) {
    cw_v5_cell_ud_t *cu = (cw_v5_cell_ud_t *)ud;
    if (!cu || !cu->rt || !ig_node_is_alive(ctx, cu->card)) return;
    (void)ig_sig_get_i32(ctx, ig_selection_version_sig(cu->rt->grid_sel));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool sel = ig_selection_contains(cu->rt->grid_sel, cu->key);
    ig_style_t st = *ig_node_get_style(ctx, cu->card);
    st.bg_tok     = sel ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD;
    st.elev       = IG_ELEV_1;
    st.border_tok = sel ? IG_TOK_ACCENT : IG_TOK_NONE;
    st.border_w   = sel ? 1.5f : 0.0f;
    ig_node_set_style(ctx, cu->card, &st);
    ig_a11y_set_states(ctx, cu->card, IG_A11Y_STATE_SELECTED, sel);
}

static void cw_v5_cell_click(ig_ev_t *ev, void *ud) {
    cw_v5_cell_ud_t *cu = (cw_v5_cell_ud_t *)ud;
    if (!cu || !cu->rt) return;
    ig_selection_handle_click(cu->rt->grid_sel, cu->index, cu->key, 100000u,
                              cw_v5_vgrid_key_at, cu->rt, ev->mods);
}

static void cw_v5_vgrid_mount_cell(ig_ctx_t *ctx, ig_node_t cell_container,
                                   uint32_t index, uint64_t key, void *ud) {
    static const char *const k_kinds[4] = { "Vulkan Shader", "Vector Mesh", "Audio DSP", "UI Scope" };
    static const ig_icon_t k_icons[4]   = { IG_ICON_SPARKLES, IG_ICON_LAYERS, IG_ICON_EQUALIZER, IG_ICON_CPU };
    static const ig_tone_t k_tones[4]   = { IG_TONE_ACCENT, IG_TONE_SUCCESS, IG_TONE_WARNING, IG_TONE_DEFAULT };
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    uint32_t k = index & 3u;
    char id_s[24], title_s[48], a11y_s[64];
    snprintf(id_s, sizeof(id_s), "#%06u", (unsigned)(index + 1u));
    snprintf(title_s, sizeof(title_s), "Asset %06u", (unsigned)(index + 1u));
    snprintf(a11y_s, sizeof(a11y_s), "Asset %06u (%s)", (unsigned)(index + 1u), k_kinds[k]);

    cw_v5_cell_ud_t *cu = (cw_v5_cell_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v5_cell_ud_t));
    if (cu) { cu->rt = rt; cu->index = index; cu->key = key; }

    IG_MOUNT(ctx, cell_container) {
        ig_node_t card = ig_build_box(ctx, &(ig_box_t){
            .layout     = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                            .pad = ig_pad_rem(0.60f), .gap = ig_rem(0.25f),
                            .w = ig_pct(100.0f), .h = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
            .style      = { .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1,
                            .radius_rem = 0.55f, .inner_rim = 0.14f },
            .role       = IG_A11Y_ROLE_CELL,
            .a11y_label = a11y_s,
        });
        ig_node_on(ctx, card, IG_EV_CLICK, false, cw_v5_cell_click, cu);
        if (cu) cu->card = card;
        IG_INTO(card) {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                IG_ICON(k_icons[k], &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG });
                IG_BADGE(&(ig_badge_t){ .text = id_s, .tone = k_tones[k] });
            }
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_pct(100.0f) }) {
                IG_TEXT(title_s, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                IG_TEXT(k_kinds[k], &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
            }
        }
    }
    if (cu) ig_effect_create(ctx, cw_v5_cell_sel_effect, cu);
}

static void cw_v5_vgrid_jump_mid(ig_ev_t *ev, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!rt || !rt->vg) return;
    ig_vgrid_scroll_to_index(ev->ctx, rt->vg, 50000u);
    ig_selection_select_one(rt->grid_sel, 50000u, 50001u);
    cw_v5_grid_update_status(ev->ctx, rt);
}

static void cw_v5_vgrid_clear_sel(ig_ev_t *ev, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!rt || !rt->grid_sel) return;
    ig_selection_clear(rt->grid_sel);
    cw_v5_grid_update_status(ev->ctx, rt);
}

static void cw_v5_vgrid_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!ctx || !rt || !rt->vg || rect.w <= 1.0f) return;
    ig_vgrid_sync(ctx, rt->vg);
    cw_v5_grid_update_status(ctx, rt);
}

static void cw_v5_vgrid_on_scroll(ig_ev_t *ev, void *ud) {
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ud;
    if (!ev || !ev->ctx || !rt || !rt->vg) return;
    cw_v5_grid_update_status(ev->ctx, rt);
}

static void cw_mount_v5_vgrid_card(ig_ctx_t *ctx, cw_v5_lists_rt_t *rt) {
    ig_ctx_t *_ig_ctx = ctx;
    ig_node_t grid_wrap = IG_NODE_NULL;
    ig_node_t grid_scroll = IG_NODE_NULL;

    IG_CARD(&(ig_card_t){
        .title    = "IG_VGRID (100,000-Item 2D Responsive Virtual Grid) + ig_selection_t",
        .subtitle = "Auto-fits columns at min_col_rem = 9.5rem while mounting only O(visible) cell scopes. Supports Click, Ctrl+Click, Shift+Click range, Ctrl+A, and 2D Arrow keys.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.70f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_BUTTON(&(ig_btn_t){
                .label = "Jump to #50,001", .icon = IG_ICON_ARROW_RIGHT, .variant = IG_BTN_TINTED,
                .on_click = cw_v5_vgrid_jump_mid, .ud = rt,
            });
            IG_BUTTON(&(ig_btn_t){
                .label = "Clear Selection", .icon = IG_ICON_CLOSE, .variant = IG_BTN_SURFACE,
                .on_click = cw_v5_vgrid_clear_sel, .ud = rt,
            });
        }
        IG_TEXT_BIND(rt->grid_status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true,
        });
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_rem(18.0f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.55f },
        }) {
            grid_wrap = ig_builder_parent(ctx);
            ig_vgrid_nodes_t vgn = IG_VGRID(&(ig_vgrid_t){
                .total_count    = rt->total_sig,
                .selection      = rt->grid_sel,
                .min_col_rem    = 9.5f,
                .row_height_rem = 5.6f,
                .gap_rem        = 0.55f,
                .overscan_rows  = 2u,
                .w              = ig_pct(100.0f),
                .h              = ig_pct(100.0f),
                .a11y_label     = "100,000-item virtualized 2D asset grid",
                .key_fn         = cw_v5_vgrid_key_at,
                .mount_cell     = cw_v5_vgrid_mount_cell,
                .ud             = rt,
            });
            rt->vg = vgn.vg;
            grid_scroll = vgn.scroll_box;
        }
    }
    if (!ig_node_is_null(grid_wrap)) {
        ig_node_on_layout(ctx, grid_wrap, cw_v5_vgrid_on_layout, rt);
    }
    if (!ig_node_is_null(grid_scroll)) {
        ig_node_on(ctx, grid_scroll, IG_EV_SCROLL, false, cw_v5_vgrid_on_scroll, rt);
    }
    ig_effect_create(ctx, cw_v5_grid_sync_effect, rt);
}

/* ── Page 16 Entrypoint ── */
static void cw_mount_playground_lists_collections(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    cw_v5_lists_rt_t *rt = (cw_v5_lists_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v5_lists_rt_t));
    if (!rt) return;
    rt->app      = app;
    rt->list_sel = ig_selection_create(ctx, IG_SEL_MULTI);
    rt->grid_sel = ig_selection_create(ctx, IG_SEL_MULTI);

    static const struct { ig_icon_t ic; const char *t; const char *sub; const char *m; } k_init[CW_V5_LIST_N] = {
        { IG_ICON_LAYERS,   "ig_scene.c",  "SoA generational scene graph & scopes",  "64 B slab"             },
        { IG_ICON_SLIDERS,  "ig_layout.c", "Flexbox, Flex-Wrap & W3C CSS Grid",      IG_BENCH_SUBTREE_MS_STR },
        { IG_ICON_ZAP,      "ig_signal.c", "3-state diamond-glitch-free signals",    IG_BENCH_PAINT_NS_STR   },
        { IG_ICON_SPARKLES, "ig_canvas.c", "Zero-alloc 2D painter & pan/zoom",       "144 Hz"                },
        { IG_ICON_CPU,      "ig_vgrid.c",  "O(visible) 100k 2D virtualized grid",    IG_BENCH_VSCROLL_US_STR },
    };
    for (uint32_t i = 0u; i < CW_V5_LIST_N; i++) {
        rt->items[i].key           = 201u + (uint64_t)i;
        rt->items[i].icon          = k_init[i].ic;
        rt->items[i].default_title = k_init[i].t;
        rt->items[i].subtitle      = k_init[i].sub;
        rt->items[i].meta          = k_init[i].m;
        rt->items[i].title_sig     = ig_sig_str(ctx, k_init[i].t);
        rt->items[i].meta_sig      = ig_sig_str(ctx, k_init[i].m);
    }
    ig_selection_select_one(rt->list_sel, 0u, rt->items[0].key);
    ig_selection_select_one(rt->grid_sel, 0u, 1u);
    rt->active_idx      = 0u;
    rt->rename_sig      = ig_sig_str(ctx, rt->items[0].default_title);
    rt->list_status_sig = ig_sig_str(ctx, "Ready  |  Active: \"ig_scene.c\" (Unpinned)  |  Selected: 1 / 5");
    rt->total_sig       = ig_sig_i32(ctx, 100000);
    rt->grid_status_sig = ig_sig_str(ctx, "Items: 100,000  |  Selected: 1 (primary #1)");

    cw_mount_v5_list_card(ctx, rt);
    cw_mount_v5_vgrid_card(ctx, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_V5_LISTS_H */
