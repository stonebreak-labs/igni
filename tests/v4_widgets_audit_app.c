/*
 * tests/v4_widgets_audit_app.c — Dedicated v0.4.0 14-Component WCAG 2.2 AA & CLI Audit Harness
 *
 * Mounts ALL 14 new v0.4.0 retained components using pure ISO C11 (<igni/short.h> + ig_app_run):
 *   1. IG_MENU_BAR     2. IG_ALERT         3. IG_FORM_FIELD   4. IG_COMBOBOX
 *   5. IG_NUMBER_INPUT 6. IG_DATE_PICKER   7. IG_COLOR_PICKER 8. IG_IMAGE (real GPU RGBA8)
 *   9. IG_AVATAR      10. IG_DATA_GRID    11. IG_CHART       12. IG_SKELETON
 *  13. IG_SPINNER     14. IG_EMPTY_STATE
 *
 * Verified mechanically by:
 *   igni lint --json
 *   igni verify --dpi 1.0,1.25,1.5 --fonts 12,16,20 --themes dark,light (90 matrix cases)
 *   igni audit --explore (Dark<->Light roundtrip, anti-flicker, Tab/Esc/popover crawl)
 */
#include <igni/short.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    ig_sig_bool_t  anim_active;
    ig_sig_bool_t  gridlines;
    ig_sig_bool_t  alert_vis;
    ig_sig_str_t   host_val;
    ig_sig_str_t   host_err;
    ig_sig_i32_t   region_idx;
    ig_sig_i32_t   multi_ver;
    bool           backend_flags[4];
    ig_sig_f32_t   pad_px;
    ig_sig_i32_t   release_date;
    ig_sig_str_t   release_iso;
    ig_sig_rgba_t  swatch_color;
    ig_sig_i32_t   grid_selected;
    ig_sig_i32_t   grid_sort_col;
    ig_sig_bool_t  grid_sort_asc;
    ig_sig_i32_t   grid_ver;
    ig_sig_i32_t   snap_count;
    ig_sig_str_t   status_msg;
    ig_image_t     gpu_img;
    ig_image_t     avatar_img;
} audit_app_t;

static const char *const k_regions[] = {
    "us-west-2 (Oregon)",
    "us-east-1 (Virginia)",
    "eu-central-1 (Frankfurt)",
    "ap-northeast-1 (Tokyo)"
};

static const char *const k_backends[] = {
    "Vulkan 4x MSAA",
    "Wayland xdg-shell",
    "WebGPU WGSL",
    "WebGL2 Fallback"
};

static const ig_data_grid_col_t k_grid_cols[4] = {
    { .title = "Service",  .width_rem = 10.5f, .min_width_rem = 6.0f, .sortable = true, .resizable = true },
    { .title = "Region",   .width_rem = 8.5f,  .min_width_rem = 5.5f, .sortable = true, .resizable = true },
    { .title = "Latency",  .width_rem = 6.5f,  .min_width_rem = 5.0f, .align = IG_TEXT_RIGHT, .sortable = true, .resizable = true },
    { .title = "Notes",    .width_rem = 0.0f,  .flex = 1.0f, .min_width_rem = 8.0f, .sortable = false, .resizable = true }
};

static const float k_frame_vk[6]   = { 1.8f, 1.6f, 1.9f, 1.5f, 1.7f, 1.4f };
static const float k_frame_wgpu[6] = { 2.4f, 2.2f, 2.5f, 2.1f, 2.3f, 2.0f };
static const char *const k_quarters[6] = { "Q1", "Q2", "Q3", "Q4", "Q5", "Q6" };

static const ig_chart_series_t k_area_series[2] = {
    { .label = "Vulkan 4x MSAA", .values = k_frame_vk,   .count = 6u, .tone = IG_TONE_ACCENT },
    { .label = "WebGPU WGSL",    .values = k_frame_wgpu, .count = 6u, .tone = IG_TONE_SUCCESS }
};

static const float k_bar_read[5]  = { 42.0f, 58.0f, 51.0f, 67.0f, 74.0f };
static const float k_bar_write[5] = { 24.0f, 31.0f, 29.0f, 39.0f, 44.0f };
static const char *const k_days[5] = { "Mon", "Tue", "Wed", "Thu", "Fri" };

static const ig_chart_series_t k_bar_series[2] = {
    { .label = "Read Ops",  .values = k_bar_read,  .count = 5u, .tone = IG_TONE_ACCENT },
    { .label = "Write Ops", .values = k_bar_write, .count = 5u, .tone = IG_TONE_WARNING }
};

static ig_image_t make_procedural_image(ig_ctx_t *ctx, uint32_t w, uint32_t h, bool radial) {
    uint8_t px_buf[64u * 64u * 4u];
    if (w > 64u) w = 64u;
    if (h > 64u) h = 64u;
    for (uint32_t y = 0u; y < h; y++) {
        for (uint32_t x = 0u; x < w; x++) {
            float u = (float)x / (float)(w > 1u ? w - 1u : 1u);
            float v = (float)y / (float)(h > 1u ? h - 1u : 1u);
            uint8_t r, g, b;
            if (radial) {
                float dx = u - 0.5f, dy = v - 0.5f;
                float d = dx * dx + dy * dy;
                float k = d < 0.25f ? (1.0f - d * 3.0f) : 0.25f;
                if (k < 0.0f) k = 0.0f;
                r = (uint8_t)(24.0f + 190.0f * k * (0.4f + 0.6f * u));
                g = (uint8_t)(88.0f + 145.0f * k);
                b = (uint8_t)(135.0f + 115.0f * (1.0f - v * 0.4f));
            } else {
                r = (uint8_t)(18.0f + 210.0f * u * (1.0f - 0.35f * v));
                g = (uint8_t)(64.0f + 150.0f * (1.0f - u * 0.3f) * (0.35f + 0.65f * v));
                b = (uint8_t)(112.0f + 130.0f * (1.0f - v * 0.5f));
            }
            size_t idx = ((size_t)y * (size_t)w + (size_t)x) * 4u;
            px_buf[idx + 0u] = r;
            px_buf[idx + 1u] = g;
            px_buf[idx + 2u] = b;
            px_buf[idx + 3u] = 255u;
        }
    }
    ig_image_t img = ig_image_create_rgba8(ctx, px_buf, w, h, IG_IMAGE_LINEAR | IG_IMAGE_SRGB);
    if (!ig_image_is_null(img)) ig_image_own_in_scope(ctx, img);
    return img;
}

static void on_menu_action(ig_ctx_t *ctx, void *ud) {
    audit_app_t *st = (audit_app_t *)ud;
    ig_set(ctx, st->status_msg, "Menu action executed");
}

static void on_host_validate(ig_ctx_t *ctx, ig_doc_t doc, void *ud) {
    (void)doc;
    audit_app_t *st = (audit_app_t *)ud;
    const char *val = ig_get(ctx, st->host_val);
    if (!val || !val[0]) {
        ig_set(ctx, st->host_err, "Hostname is required.");
    } else if (strchr(val, ' ') != NULL) {
        ig_set(ctx, st->host_err, "Hostname cannot contain spaces.");
    } else if (strchr(val, '.') == NULL) {
        ig_set(ctx, st->host_err, "Include a valid domain suffix (e.g. .dev).");
    } else {
        ig_set(ctx, st->host_err, "");
    }
}

static void on_grid_cell_text(uint32_t row_index, uint32_t col_index,
                              char *out_buf, size_t out_cap, void *ud) {
    (void)ud;
    static const char *const k_svcs[6] = {
        "igni-vulkan", "igni-wayland", "igni-wasm", "igni-router", "igni-audit", "igni-workbench"
    };
    static const char *const k_regs[4] = { "us-west-2", "us-east-1", "eu-central", "ap-east-1" };
    switch (col_index) {
        case 0u:
            snprintf(out_buf, out_cap, "%s-%03u", k_svcs[row_index % 6u], row_index + 1u);
            break;
        case 1u:
            snprintf(out_buf, out_cap, "%s", k_regs[row_index % 4u]);
            break;
        case 2u:
            snprintf(out_buf, out_cap, "%.1f ms", 0.8 + (double)((row_index * 17u) % 45u) * 0.1);
            break;
        default:
            snprintf(out_buf, out_cap,
                     "Row #%u active virtualized telemetry note verifying ellipsis tooltips cleanly",
                     row_index + 1u);
            break;
    }
}

static void on_grid_sort(ig_ctx_t *ctx, int32_t col_index, bool ascending, void *ud) {
    audit_app_t *st = (audit_app_t *)ud;
    char buf[96];
    snprintf(buf, sizeof(buf), "Sorted column %d (%s)", col_index, ascending ? "asc" : "desc");
    ig_set(ctx, st->status_msg, buf);
}

static void on_create_snapshot(ig_ev_t *ev, void *ud) {
    audit_app_t *st = (audit_app_t *)ud;
    int32_t n = ig_get(ev->ctx, st->snap_count) + 1;
    ig_set(ev->ctx, st->snap_count, n);
    char buf[64];
    snprintf(buf, sizeof(buf), "Snapshot #%d captured", n);
    ig_set(ev->ctx, st->status_msg, buf);
}

static void on_toggle_theme(ig_ev_t *ev, void *ud) {
    (void)ud;
    ig_theme_toggle(ev->ctx);
}

static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    audit_app_t *st = STATE(ctx, audit_app_t);
    st->anim_active   = ig_tsig_bool(ctx, false);
    st->gridlines     = ig_tsig_bool(ctx, true);
    st->alert_vis     = ig_tsig_bool(ctx, true);
    st->host_val      = ig_tsig_str(ctx, "staging-node");
    st->host_err      = ig_tsig_str(ctx, "Include a valid domain suffix (e.g. .dev).");
    st->region_idx    = ig_tsig_i32(ctx, 0);
    st->multi_ver     = ig_tsig_i32(ctx, 0);
    st->backend_flags[0] = true;
    st->backend_flags[2] = true;
    st->pad_px        = ig_tsig_f32(ctx, 16.0f);
    ig_plain_date_t init_d = { 2026, 6, 15 };
    ig_plain_date_t min_d  = { 2026, 1, 1 };
    ig_plain_date_t max_d  = { 2027, 12, 31 };
    ig_plain_time_t init_t = { 14, 30, 0, 0 };
    st->release_date  = ig_tsig_i32(ctx, ig_date_pack(init_d));
    st->release_iso   = ig_tsig_str(ctx, "2026-06-15 14:30");
    st->swatch_color  = ig_tsig_rgba(ctx, ig_ctx_tokens(ctx)->accent);
    st->grid_selected = ig_tsig_i32(ctx, 0);
    st->grid_sort_col = ig_tsig_i32(ctx, 0);
    st->grid_sort_asc = ig_tsig_bool(ctx, true);
    st->grid_ver      = ig_tsig_i32(ctx, 0);
    st->snap_count    = ig_tsig_i32(ctx, 0);
    st->status_msg    = ig_tsig_str(ctx, "All 14 v0.4.0 components mounted");
    st->gpu_img       = make_procedural_image(ctx, 64u, 48u, false);
    st->avatar_img    = make_procedural_image(ctx, 48u, 48u, true);

    static ig_menubar_item_t s_file_items[4];
    static ig_menubar_item_t s_edit_items[3];
    static ig_menubar_item_t s_view_items[2];
    static ig_menubar_menu_t s_menus[3];

    s_file_items[0] = (ig_menubar_item_t){ .label = "New Workspace", .shortcut = "Ctrl+N", .icon = IG_ICON_PLUS, .on_select = on_menu_action, .ud = st };
    s_file_items[1] = (ig_menubar_item_t){ .label = "Save Config",   .shortcut = "Ctrl+S", .icon = IG_ICON_CHECK, .on_select = on_menu_action, .ud = st };
    s_file_items[2] = (ig_menubar_item_t){ .separator = true };
    s_file_items[3] = (ig_menubar_item_t){ .label = "Export PDF",    .disabled = true };

    s_edit_items[0] = (ig_menubar_item_t){ .label = "Undo", .shortcut = "Ctrl+Z", .on_select = on_menu_action, .ud = st };
    s_edit_items[1] = (ig_menubar_item_t){ .label = "Redo", .shortcut = "Ctrl+Y", .on_select = on_menu_action, .ud = st };
    s_edit_items[2] = (ig_menubar_item_t){ .label = "Copy", .shortcut = "Ctrl+C", .on_select = on_menu_action, .ud = st };

    s_view_items[0] = (ig_menubar_item_t){ .label = "Show Gridlines", .checkable = true, .checked_sig = st->gridlines.sig };
    s_view_items[1] = (ig_menubar_item_t){ .label = "Animate Loaders", .checkable = true, .checked_sig = st->anim_active.sig };

    s_menus[0] = (ig_menubar_menu_t){ .label = "File", .items = s_file_items, .item_count = 4u };
    s_menus[1] = (ig_menubar_menu_t){ .label = "Edit", .items = s_edit_items, .item_count = 3u };
    s_menus[2] = (ig_menubar_menu_t){ .label = "View", .items = s_view_items, .item_count = 2u };

    MOUNT_WIN(ctx, win) {
        BOX(.layout = { .dir = IG_DIR_COL, .w = pct(100.0f), .h = pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE }) {
            /* 1. IG_MENU_BAR */
            MENU_BAR(.menus = s_menus, .menu_count = 3u, .a11y_label = "Workspace menu bar");

            SCROLL(.w = pct(100.0f), .h = grow(1.0f), .scroll_y = true) {
                BOX(.layout = { .dir = IG_DIR_COL, .w = pct(100.0f), .max_w = rem(72.0f),
                                .pad = pad_rem(1.25f), .gap = rem(1.0f) }) {
                    /* Header strip */
                    ROW(.w = pct(100.0f), .gap = rem(0.75f), .wrap = true,
                        .stack_below_bp = BELOW_BP(IG_BP_MD),
                        .align_y = IG_CENTER, .align_x = IG_SPACE_BETWEEN) {
                        COL(.gap = rem(0.2f), .w = grow(1.0f)) {
                            ig_node_t h1 = TEXT("Igni v0.4.0 Component Suite", .role = IG_TYPE_H1, .wrap = true);
                            ig_a11y_set_heading_level(ctx, h1, 1u);
                            TEXT_BIND(st->status_msg.sig, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                        }
                        ROW(.gap = rem(0.5f), .wrap = true, .align_y = IG_CENTER) {
                            BUTTON(.label = "Toggle Theme", .variant = IG_BTN_OUTLINE,
                                   .on_click = on_toggle_theme, .ud = st);
                        }
                    }

                    /* 2. IG_ALERT (Info polite STATUS + Error assertive ALERT) */
                    ALERT(.tone = IG_ALERT_INFO,
                          .title = "Workspace Synced",
                          .description = "All 14 retained v0.4.0 widgets pass mechanical WCAG 2.2 AA validation.",
                          .visible_sig = st->alert_vis.sig,
                          .dismissible = true);

                    ALERT(.tone = IG_ALERT_ERROR,
                          .title = "Deployment Check",
                          .description = "Resolve the hostname validation error below before publishing.",
                          .assertive = true);

                    /* 3-7. Forms & Pickers */
                    CARD(.title = "Forms & Pickers",
                         .subtitle = "Accessible inputs, autocomplete chips, numeric scrubbers, calendar & color pickers",
                         .elev = IG_ELEV_1) {
                        GRID(.cols = "repeat(auto-fit, minmax(15rem, 1fr))", .gap = rem(1.0f)) {
                            /* 3. IG_FORM_FIELD */
                            FORM_FIELD(.label = "Service Hostname",
                                       .helper = "Enter a fully qualified domain name.",
                                       .error_sig = st->host_err.sig,
                                       .required = true) {
                                TEXTFIELD(.value_sig = st->host_val.sig,
                                          .placeholder = "api.stonebreak.dev",
                                          .a11y_label = "Service Hostname",
                                          .on_change = on_host_validate,
                                          .ud = st);
                            }

                            /* 4a. IG_COMBOBOX (single-select) */
                            COMBOBOX(.label = "Target Region",
                                     .placeholder = "Filter regions...",
                                     .options = k_regions,
                                     .count = 4u,
                                     .selected = st->region_idx.sig);

                            /* 4b. IG_COMBOBOX (multi-select with removable chips) */
                            COMBOBOX(.label = "Active Backends",
                                     .placeholder = "Add backend...",
                                     .options = k_backends,
                                     .count = 4u,
                                     .multi = true,
                                     .selected_flags = st->backend_flags,
                                     .version_sig = st->multi_ver.sig);

                            /* 5. IG_NUMBER_INPUT */
                            NUMBER_INPUT(.label = "Canvas Padding",
                                         .unit = "px",
                                         .value = st->pad_px.sig,
                                         .min_val = 0.0f,
                                         .max_val = 128.0f,
                                         .step = 2.0f,
                                         .precision = 0,
                                         .has_precision = true);

                            /* 6. IG_DATE_PICKER */
                            DATE_PICKER(.label = "Release Date",
                                        .date_sig = st->release_date.sig,
                                        .iso_sig = st->release_iso.sig,
                                        .initial = init_d,
                                        .today   = init_d,
                                        .min_date = min_d,
                                        .max_date = max_d,
                                        .show_time = true,
                                        .initial_time = init_t);

                            /* 7. IG_COLOR_PICKER */
                            COLOR_PICKER(.label = "Accent Swatch",
                                         .color = st->swatch_color.sig,
                                         .show_alpha = true);
                        }
                    }

                    /* 8-9. GPU Images & Avatars */
                    CARD(.title = "Media & Identity",
                         .subtitle = "GPU-accelerated RGBA8 textures and presence-aware avatars with WCAG 1.1.1 alt text",
                         .elev = IG_ELEV_1) {
                        ROW(.w = pct(100.0f), .gap = rem(1.25f), .wrap = true, .align_y = IG_CENTER) {
                            /* 8. IG_IMAGE (real GPU RGBA8 texture + decorative accent image) */
                            IMAGE(st->gpu_img,
                                  .w = rem(10.0f),
                                  .h = rem(6.5f),
                                  .radius_rem = 0.5f,
                                  .fit = IG_FIT_COVER,
                                  .a11y_label = "Procedural Stonebreak gradient preview card");

                            IMAGE(st->gpu_img,
                                  .w = rem(3.0f),
                                  .h = rem(3.0f),
                                  .radius_rem = 0.4f,
                                  .fit = IG_FIT_COVER,
                                  .decorative = true);

                            /* 9. IG_AVATAR (GPU image, initials, and icon fallback) */
                            ROW(.gap = rem(0.75f), .wrap = true, .align_y = IG_CENTER) {
                                AVATAR(.image = st->avatar_img,
                                       .size = IG_AVATAR_LG,
                                       .alt = "Elena Vance profile photo",
                                       .status = IG_AVATAR_STATUS_ONLINE);
                                AVATAR(.name = "Ada Lovelace",
                                       .size = IG_AVATAR_MD,
                                       .tone = IG_TONE_ACCENT,
                                       .status = IG_AVATAR_STATUS_BUSY);
                                AVATAR(.fallback_icon = IG_ICON_INFO,
                                       .size = IG_AVATAR_SM,
                                       .tone = IG_TONE_SUCCESS,
                                       .alt = "Guest operator avatar",
                                       .status = IG_AVATAR_STATUS_AWAY);
                            }
                        }
                    }

                    /* 10. IG_DATA_GRID */
                    CARD(.title = "Virtualized DataGrid",
                         .subtitle = "1,000 pooled rows with sortable & keyboard-resizable columns",
                         .elev = IG_ELEV_1) {
                        DATA_GRID(.cols = k_grid_cols,
                                  .col_count = 4u,
                                  .row_count = 1000u,
                                  .selected_row = st->grid_selected.sig,
                                  .sort_col = st->grid_sort_col.sig,
                                  .sort_asc = st->grid_sort_asc.sig,
                                  .data_version = st->grid_ver.sig,
                                  .h = rem(14.5f),
                                  .resizable_cols = true,
                                  .get_cell_text = on_grid_cell_text,
                                  .on_sort = on_grid_sort,
                                  .ud = st,
                                  .a11y_label = "Telemetry services grid");
                    }

                    /* 11. IG_CHART (Area + Bar multi-series) */
                    CARD(.title = "Multi-Series Vector Charts",
                         .subtitle = "WCAG >=3:1 auto-adapted series colors with interactive legend and keyboard scrubbing",
                         .elev = IG_ELEV_1) {
                        GRID(.cols = "repeat(auto-fit, minmax(15rem, 1fr))", .gap = rem(1.0f)) {
                            CHART(.title = "Frame Timing",
                                  .series = k_area_series,
                                  .series_count = 2u,
                                  .x_labels = k_quarters,
                                  .x_label_count = 6u,
                                  .mode = IG_CHART_AREA,
                                  .y_unit = "ms",
                                  .h = rem(13.0f));

                            CHART(.title = "Daily Throughput",
                                  .series = k_bar_series,
                                  .series_count = 2u,
                                  .x_labels = k_days,
                                  .x_label_count = 5u,
                                  .mode = IG_CHART_BAR,
                                  .y_unit = "k",
                                  .h = rem(13.0f));
                        }
                    }

                    /* 12-14. Feedback & Loading (Skeleton, Spinner, EmptyState) */
                    GRID(.cols = "repeat(auto-fit, minmax(15rem, 1fr))", .gap = rem(1.0f)) {
                        CARD(.title = "Loading Placeholders",
                             .subtitle = "Reduced-motion safe skeletons & live-region spinner",
                             .elev = IG_ELEV_1) {
                            COL(.gap = rem(0.75f), .w = pct(100.0f)) {
                                ROW(.gap = rem(0.75f), .align_y = IG_CENTER, .wrap = true) {
                                    /* 12. IG_SKELETON */
                                    SKELETON(.kind = IG_SKELETON_CIRCLE,
                                             .w = rem(2.5f),
                                             .decorative = true,
                                             .active_sig = st->anim_active.sig);
                                    /* 13. IG_SPINNER */
                                    SPINNER(.label = "Syncing index",
                                            .a11y_label = "Syncing index",
                                            .active_sig = st->anim_active.sig);
                                }
                                SKELETON(.kind = IG_SKELETON_TEXT,
                                         .lines = 3u,
                                         .decorative = true,
                                         .active_sig = st->anim_active.sig);
                                SKELETON(.kind = IG_SKELETON_RECT,
                                         .h = rem(3.0f),
                                         .decorative = true,
                                         .active_sig = st->anim_active.sig);
                            }
                        }

                        /* 14. IG_EMPTY_STATE (renders its own Stonebreak SURFACE_CARD) */
                        EMPTY_STATE(.icon = IG_ICON_SEARCH,
                                    .title = "No Archived Snapshots",
                                    .description = "Capture a baseline snapshot to compare visual diffs over time.",
                                    .action_label = "Capture Snapshot",
                                    .action_icon = IG_ICON_PLUS,
                                    .on_action = on_create_snapshot,
                                    .ud = st);
                    }
                }
            }
        }
    }
}

APP_MAIN(.title = "Igni v0.4.0 Audit Showcase",
         .default_w = 1280.0f,
         .default_h = 760.0f,
         .on_mount = on_mount)
