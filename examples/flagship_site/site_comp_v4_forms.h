#ifndef IGNI_FLAGSHIP_SITE_COMP_V4_FORMS_H
#define IGNI_FLAGSHIP_SITE_COMP_V4_FORMS_H

typedef struct {
    site_app_t *app;
    ig_sig_t    slug_sig;
    ig_sig_t    slug_err_sig;
    ig_sig_t    combo_single;
    ig_sig_t    combo_multi_ver;
    bool        combo_flags[6];
    ig_sig_t    combo_status;
    ig_sig_t    num_blur;
    ig_sig_t    num_border;
    ig_sig_t    num_status;
    ig_sig_t    date_single_iso;
    ig_sig_t    date_range_iso;
    ig_sig_t    date_status;
    ig_sig_t    color_sig;
    ig_sig_t    color_status;
    ig_node_t   swatch_box;
    ig_node_t   swatch_txt;
} cw_v4_forms_rt_t;

static const char *const k_cw_backends[6] = {
    "Vulkan 1.3", "WebGPU WGSL", "WebGL2 ES 3.00", "Wayland Native", "Static musl", "Headless Audit"
};

static const char *const k_cw_features[6] = {
    "4x MSAA", "Kawase", "DMA-BUF", "Temporal", "DataGrid", "OLED 4P"
};

static void cw_forms_validate_slug(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    const char *s = ig_sig_get_str(ctx, rt->slug_sig);
    size_t len = s ? strlen(s) : 0u;
    if (len == 0u) {
        ig_sig_set_str(ctx, rt->slug_err_sig, "Workspace slug is required.");
        return;
    }
    if (len < 3u) {
        ig_sig_set_str(ctx, rt->slug_err_sig, "Must be at least 3 characters.");
        return;
    }
    for (size_t i = 0u; i < len; i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        if (!ok) {
            ig_sig_set_str(ctx, rt->slug_err_sig, "Use lowercase a-z, digits 0-9, or hyphens only.");
            return;
        }
    }
    ig_sig_set_str(ctx, rt->slug_err_sig, "");
}

static void cw_forms_sync_combo_status(ig_ctx_t *ctx, cw_v4_forms_rt_t *rt) {
    if (!rt) return;
    int32_t si = ig_sig_get_i32(ctx, rt->combo_single);
    const char *sname = (si >= 0 && si < 6) ? k_cw_backends[si] : "None";
    uint32_t mcnt = 0u;
    for (uint32_t i = 0u; i < 6u; i++) if (rt->combo_flags[i]) mcnt++;
    char buf[128];
    snprintf(buf, sizeof(buf), "Target: %s  |  Enabled features: %u / 6", sname, (unsigned)mcnt);
    ig_sig_set_str(ctx, rt->combo_status, buf);
}

static void cw_forms_on_combo_single(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    cw_forms_sync_combo_status(ctx, (cw_v4_forms_rt_t *)ud);
}

static void cw_forms_on_combo_multi(ig_ctx_t *ctx, const bool *flags, uint32_t count, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    for (uint32_t i = 0u; i < 6u && i < count; i++) rt->combo_flags[i] = flags[i];
    cw_forms_sync_combo_status(ctx, rt);
}

static void cw_forms_sync_num(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    float b = ig_sig_get_f32(ctx, rt->num_blur);
    float r = ig_sig_get_f32(ctx, rt->num_border);
    char buf[96];
    snprintf(buf, sizeof(buf), "Blur: %.0f px  |  Corner Radius: %.2f rem", (double)b, (double)r);
    ig_sig_set_str(ctx, rt->num_status, buf);
}

static void cw_forms_on_datetime(ig_ctx_t *ctx, ig_plain_datetime_t dt, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    int32_t iso_y = 0;
    uint8_t wk = ig_date_iso_week(dt.date, &iso_y);
    char iso[32] = "";
    ig_datetime_format_iso(dt, false, iso, sizeof(iso));
    char buf[128];
    snprintf(buf, sizeof(buf), "Selected: %s  |  ISO Week %d-W%02u", iso, (int)iso_y, (unsigned)wk);
    ig_sig_set_str(ctx, rt->date_status, buf);
}

static void cw_forms_on_range(ig_ctx_t *ctx, ig_date_range_t range, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    int64_t days = ig_date_days_between(range.start, range.end);
    char s0[16] = "", s1[16] = "";
    ig_date_format_iso(range.start, s0, sizeof(s0));
    ig_date_format_iso(range.end, s1, sizeof(s1));
    char buf[128];
    snprintf(buf, sizeof(buf), "Range: %s .. %s  (%lld days)", s0, s1, (long long)days);
    ig_sig_set_str(ctx, rt->date_status, buf);
}

static void cw_forms_sync_color(ig_ctx_t *ctx, void *ud) {
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ud;
    if (!rt) return;
    ig_rgba_t c = ig_sig_get_rgba(ctx, rt->color_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    char hex[16] = "";
    ig_color_format_hex(c, true, hex, sizeof(hex));
    ig_rgba_t ink = ig_wcag_on_color(c);
    float ratio = ig_wcag_contrast(ink, c);
    char buf[128];
    snprintf(buf, sizeof(buf), "Hex: %s  |  Auto-Ink WCAG Contrast: %.2f:1", hex, (double)ratio);
    ig_sig_set_str(ctx, rt->color_status, buf);
    if (ig_node_is_alive(ctx, rt->swatch_box)) {
        ig_node_set_bg_color(ctx, rt->swatch_box, ig_rgba_a(c, 1.0f));
    }
}

static void cw_mount_playground_forms_pickers(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)compact;
    cw_v4_forms_rt_t *rt = (cw_v4_forms_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v4_forms_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->slug_sig        = ig_sig_str(ctx, "stonebreak-ui");
    rt->slug_err_sig    = ig_sig_str(ctx, "");
    rt->combo_single    = ig_sig_i32(ctx, 0);
    rt->combo_multi_ver = ig_sig_i32(ctx, 1);
    rt->combo_flags[0]  = true;
    rt->combo_flags[2]  = true;
    rt->combo_flags[4]  = true;
    rt->combo_status    = ig_sig_str(ctx, "Target: Vulkan 1.3  |  Enabled features: 3 / 6");
    rt->num_blur        = ig_sig_f32(ctx, 18.0f);
    rt->num_border      = ig_sig_f32(ctx, 0.65f);
    rt->num_status      = ig_sig_str(ctx, "Blur: 18 px  |  Corner Radius: 0.65 rem");
    rt->date_single_iso = ig_sig_str(ctx, "2026-06-15T09:30");
    rt->date_range_iso  = ig_sig_str(ctx, "2026-06-10..2026-06-24");
    rt->date_status     = ig_sig_str(ctx, "Range: 2026-06-10 .. 2026-06-24  (14 days)");
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    rt->color_sig       = ig_sig_rgba(ctx, tok ? tok->accent : ig_rgba_a(ig_ctx_theme(ctx)->accent, 1.0f));
    rt->color_status    = ig_sig_str(ctx, "");

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* 1. FormField + NumberInput */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "FormField (Live Validation)",
                .subtitle = "Type uppercase letters, spaces, or delete below 3 chars to trigger reactive inline error state.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                IG_FORM_FIELD(&(ig_form_field_t){
                    .label     = "Workspace Slug",
                    .helper    = "Lowercase letters, digits, and hyphens (min 3 chars).",
                    .error_sig = rt->slug_err_sig,
                    .required  = true,
                }) {
                    IG_TEXTFIELD(&(ig_textfield_t){
                        .value_sig   = rt->slug_sig,
                        .placeholder = "stonebreak-ui",
                        .a11y_label  = "Workspace slug input",
                        .w           = ig_pct(100.0f),
                    });
                }
            }

            IG_CARD(&(ig_card_t){
                .title    = "NumberInput (Drag-to-Scrub + Units)",
                .subtitle = "Drag horizontally on the label or unit badge, use +/- steppers, or press Up/Down (Shift = 10x).",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.60f),
            }) {
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label         = "Backdrop Blur",
                    .unit          = "px",
                    .value         = rt->num_blur,
                    .min_val       = 0.0f,
                    .max_val       = 48.0f,
                    .step          = 1.0f,
                    .precision     = 0,
                    .has_precision = true,
                });
                IG_NUMBER_INPUT(&(ig_number_input_t){
                    .label         = "Corner Radius",
                    .unit          = "rem",
                    .value         = rt->num_border,
                    .min_val       = 0.0f,
                    .max_val       = 2.0f,
                    .step          = 0.05f,
                    .precision     = 2,
                    .has_precision = true,
                });
                IG_TEXT_BIND(rt->num_status, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
            }
        }

        /* 2. Combobox (Single & Multi-Select) */
        IG_CARD(&(ig_card_t){
            .title    = "Combobox (Single & Multi-Select Filterable)",
            .subtitle = "Type to filter options live; multi-select renders removable chips and supports Backspace removal.",
            .elev     = IG_ELEV_1,
            .gap      = ig_rem(0.65f),
        }) {
            IG_GRID(&(ig_grid_t){
                .cols = "repeat(auto-fit, minmax(14rem, 1fr))",
                .gap  = ig_rem(0.85f),
            }) {
                IG_COMBOBOX(&(ig_combobox_t){
                    .label       = "Render Backend (Single)",
                    .placeholder = "Filter backends...",
                    .options     = k_cw_backends,
                    .count       = 6u,
                    .selected    = rt->combo_single,
                    .on_change   = cw_forms_on_combo_single,
                    .ud          = rt,
                });
                IG_COMBOBOX(&(ig_combobox_t){
                    .label           = "Pipeline Features (Multi)",
                    .placeholder     = "Add feature...",
                    .options         = k_cw_features,
                    .count           = 6u,
                    .multi           = true,
                    .initial_mask    = (1ull << 0) | (1ull << 2) | (1ull << 4),
                    .selected_flags  = rt->combo_flags,
                    .version_sig     = rt->combo_multi_ver,
                    .on_multi_change = cw_forms_on_combo_multi,
                    .ud              = rt,
                });
            }
            IG_TEXT_BIND(rt->combo_status, &(ig_text_t){
                .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
            });
        }

        /* 3. DatePicker (Temporal) + ColorPicker (HSV + Hex + Swatches) */
        IG_GRID(&(ig_grid_t){
            .cols = "repeat(auto-fit, minmax(15.5rem, 1fr))",
            .gap  = ig_rem(0.85f),
        }) {
            IG_CARD(&(ig_card_t){
                .title    = "DatePicker (Pure-C11 Temporal)",
                .subtitle = "Single date + HH:MM time and inclusive range mode with Today jump & ISO 8601 output.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                {
                    ig_node_t dsc1 = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                    ig_layout_in_t dli1 = *ig_node_get_layout(ctx, dsc1);
                    dli1.scroll_x = true; dli1.clip_overflow = true;
                    ig_node_set_layout(ctx, dsc1, &dli1);
                    IG_INTO(dsc1) {
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(14.5f) } }) {
                            IG_DATE_PICKER(&(ig_date_picker_t){
                                .label              = "Deploy Timestamp (Date + Time)",
                                .iso_sig            = rt->date_single_iso,
                                .initial            = ig_plain_date(2026, 6, 15),
                                .today              = ig_plain_date(2026, 6, 15),
                                .show_time          = true,
                                .initial_time       = ig_plain_time(9, 30, 0, 0),
                                .on_datetime_change = cw_forms_on_datetime,
                                .ud                 = rt,
                            });
                        }
                    }
                }
                {
                    ig_node_t dsc = ig_build_box(ctx, &(ig_box_t){ .layout = { .w = ig_pct(100.0f) } });
                    ig_layout_in_t dli = *ig_node_get_layout(ctx, dsc);
                    dli.scroll_x = true; dli.clip_overflow = true;
                    ig_node_set_layout(ctx, dsc, &dli);
                    IG_INTO(dsc) {
                        IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(19.0f) } }) {
                            IG_DATE_PICKER(&(ig_date_picker_t){
                                .label           = "Release Window (Range Mode)",
                                .iso_sig         = rt->date_range_iso,
                                .initial         = ig_plain_date(2026, 6, 10),
                                .initial_end     = ig_plain_date(2026, 6, 24),
                                .today           = ig_plain_date(2026, 6, 15),
                                .range_mode      = true,
                                .on_range_change = cw_forms_on_range,
                                .ud              = rt,
                            });
                        }
                    }
                }
                IG_TEXT_BIND(rt->date_status, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                });
            }

            IG_CARD(&(ig_card_t){
                .title    = "ColorPicker (HSV Plane + Hex + Swatches)",
                .subtitle = "Drag across the 2D HSV plane, adjust Hue/Alpha, edit #RRGGBBAA hex, or tap any swatch.",
                .elev     = IG_ELEV_1,
                .gap      = ig_rem(0.65f),
            }) {
                IG_COLOR_PICKER(&(ig_color_picker_t){
                    .color      = rt->color_sig,
                    .show_alpha = true,
                    .a11y_label = "Accent color picker playground",
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.65f),
                                .w = ig_pct(100.0f), .pad = ig_pad_xy_rem(0.65f, 0.50f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.45f },
                }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(1.75f), .h = ig_rem(1.75f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.35f },
                    }) { rt->swatch_box = ig_builder_parent(ctx); }
                    rt->swatch_txt = IG_TEXT_BIND(rt->color_status, &(ig_text_t){
                        .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                }
            }
        }
    }

    ig_effect_create(ctx, cw_forms_validate_slug, rt);
    ig_effect_create(ctx, cw_forms_sync_num, rt);
    ig_effect_create(ctx, cw_forms_sync_color, rt);
}

/* ==================== Page 14: Desktop Chrome, Media & Charts ==================== */
#endif /* IGNI_FLAGSHIP_SITE_COMP_V4_FORMS_H */
