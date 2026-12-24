/* wb_shaders.h — Shaders Studio tab, isolated stage, DRS, params, lint & apply */
/* ==================== Module Mode: Dedicated Shaders Studio Tab ==================== */

static uint32_t wb_visible_shader_count(const ig_wb_t *wb) {
    if (!wb || !wb->ctx || wb->cfg.shader_only_mode) return 0u;
    uint32_t total = ig_shader_count(wb->ctx);
    if (!wb->cfg.embedded || total == 0u) return total;
    if (!ig_node_is_alive(wb->ctx, wb->stage_node)) return 0u;
    uint32_t in_stage = 0u;
    for (uint32_t i = 0u; i < total; i++) {
        ig_shader_info_t info;
        if (ig_shader_get_info(wb->ctx, i, &info) &&
            info.node_count > 0u &&
            ig_node_is_alive(wb->ctx, info.primary_node) &&
            wb_node_is_descendant(wb->ctx, info.primary_node, wb->stage_node)) {
            in_stage++;
        }
    }
    return in_stage;
}

static void wb_shaders_update_pill(ig_wb_t *wb) {
    if (!wb || !wb->ctx || wb->cfg.shader_only_mode) return;
    uint32_t n = wb_visible_shader_count(wb);
    wb->shaders_last_count = n;
    if (!ig_sig_is_null(wb->shaders_label_sig)) {
        char buf[48];
        if (wb->sh_isolated && wb->sh_isolated_name[0]) {
            snprintf(buf, sizeof(buf), "Shaders (%u)*", n);
        } else {
            snprintf(buf, sizeof(buf), "Shaders (%u)", n);
        }
        ig_sig_set_str(wb->ctx, wb->shaders_label_sig, buf);
    }
    if (ig_node_is_alive(wb->ctx, wb->shaders_btn)) {
        ig_node_set_display(wb->ctx, wb->shaders_btn, n > 0u ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
}

static int32_t wb_shader_resolve_token(const ig_ctx_t *ctx, const char *tok) {
    if (!ctx || !tok || !tok[0]) return -1;
    uint32_t n = ig_shader_count(ctx);
    if (n == 0u) return -1;
    for (uint32_t i = 0u; i < n; i++) {
        ig_shader_info_t info;
        if (ig_shader_get_info(ctx, i, &info) && info.name && strcmp(info.name, tok) == 0) {
            return (int32_t)i;
        }
    }
    char *ep = NULL;
    unsigned long v = strtoul(tok, &ep, 10);
    if (ep && ep != tok && *ep == '\0') {
        for (uint32_t i = 0u; i < n; i++) {
            ig_shader_info_t info;
            if (ig_shader_get_info(ctx, i, &info) && info.id == (uint32_t)v) {
                return (int32_t)i;
            }
        }
        if (v < (unsigned long)n) return (int32_t)v;
    }
    return -1;
}

static void wb_shader_run_check_only(ig_wb_t *wb, const char *src, const char *fname) {
    wb->sh_diag_count = 0u;
    wb->sh_diag_ok    = true;
    wb->sh_diag_summary[0] = '\0';
    if (!src || !src[0]) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "No GLSL 450 source attached (precompiled SPIR-V binary).");
        return;
    }
    ig_shader_transpile_result_t res;
    bool ok = ig_shader_transpile_glsl(src, strlen(src), fname ? fname : "shader.frag", false, &res);
    wb->sh_diag_ok = ok && res.error_count == 0u;
    if (wb->sh_diag_ok) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: 0 errors, %u warning%s (portable GLSL 450)",
                 res.warning_count, res.warning_count == 1u ? "" : "s");
    } else {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: %u error%s, %u warning%s",
                 res.error_count, res.error_count == 1u ? "" : "s",
                 res.warning_count, res.warning_count == 1u ? "" : "s");
    }
    for (uint32_t i = 0u; i < res.diag_count && wb->sh_diag_count < 4u; i++) {
        const ig_shader_diag_t *d = &res.diags[i];
        snprintf(wb->sh_diag_lines[wb->sh_diag_count], sizeof(wb->sh_diag_lines[0]),
                 "L%u:%u [%s] %.140s",
                 (unsigned)d->line, (unsigned)d->col, d->code, d->message);
        wb->sh_diag_count++;
    }
    ig_shader_transpile_result_free(&res);
}

static void wb_shader_load_selected(ig_wb_t *wb, bool force_reload) {
    if (!wb || !wb->ctx) return;
    uint32_t n = ig_shader_count(wb->ctx);
    if (n == 0u) return;
    if (wb->sh_selected_idx < 0 || (uint32_t)wb->sh_selected_idx >= n) wb->sh_selected_idx = 0;

    ig_shader_info_t info;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    if (!force_reload && wb->sh_param_loaded_id == info.id) return;

    wb->sh_param_loaded_id = info.id;
    wb->sh_peeking_orig    = false;
    wb->sh_syncing_ui      = true;
    for (uint32_t i = 0u; i < 8u; i++) {
        float v = (i < info.param_count) ? info.params[i] : 0.0f;
        wb->sh_param_defaults[i] = v;
        if (!ig_sig_is_null(wb->sh_param_sigs[i])) {
            ig_sig_set_f32(wb->ctx, wb->sh_param_sigs[i], v);
        }
    }
    if (!ig_sig_is_null(wb->sh_drs_en_sig))    ig_sig_set_bool(wb->ctx, wb->sh_drs_en_sig, info.drs_enabled);
    if (!ig_sig_is_null(wb->sh_drs_scale_sig)) {
        float norm_sc = (info.drs_scale - 0.25f) / 0.75f;
        if (norm_sc < 0.0f) norm_sc = 0.0f;
        if (norm_sc > 1.0f) norm_sc = 1.0f;
        ig_sig_set_f32(wb->ctx, wb->sh_drs_scale_sig, norm_sc);
    }
    wb->sh_syncing_ui = false;

    ig_str_buf_t disk_buf;
    ig_str_buf_init(&disk_buf, ig_alloc_default());
    const char *src = info.glsl450_src;
    wb->sh_editor_src_path[0] = '\0';
    if ((!src || !src[0]) && wb->cfg.ops.on_load_shader_source) {
        if (wb->cfg.ops.on_load_shader_source(&info, &disk_buf, wb->sh_editor_src_path,
                                              sizeof(wb->sh_editor_src_path), wb->cfg.ud) &&
            disk_buf.len > 0u) {
            src = ig_str_buf_cstr(&disk_buf);
            if (wb->sh_editor_src_path[0]) {
                ig_shader_set_source_path(wb->ctx, info.handle, wb->sh_editor_src_path);
            }
        }
    }
    if (!src || !src[0]) {
        src = "// Precompiled SPIR-V shader (no .frag source found on disk).\n"
              "// Edit or paste portable GLSL 450 here and click Apply Live.\n";
        wb->sh_orig_glsl[0] = '\0';
    } else {
        snprintf(wb->sh_orig_glsl, sizeof(wb->sh_orig_glsl), "%s", src);
    }
    if (!ig_doc_is_null(wb->sh_editor_doc) && ig_doc_is_alive(wb->ctx, wb->sh_editor_doc)) {
        ig_doc_set_text(wb->ctx, wb->sh_editor_doc, src, strlen(src));
    }
    wb_shader_run_check_only(wb, wb->sh_orig_glsl[0] ? wb->sh_orig_glsl : NULL,
                             wb->sh_editor_src_path[0] ? wb->sh_editor_src_path : info.name);
    ig_str_buf_free(&disk_buf);
}

static void wb_shader_apply_params_to_nodes(ig_wb_t *wb, ig_shader_t sh,
                                            const float *params, uint32_t count) {
    if (!wb || !wb->ctx || ig_shader_is_null(sh)) return;
    ig_shader_info_t info;
    for (uint32_t i = 0u; i < ig_shader_count(wb->ctx); i++) {
        if (ig_shader_get_info(wb->ctx, i, &info) && info.handle.raw == sh.raw) {
            if (ig_node_is_alive(wb->ctx, info.primary_node)) {
                ig_shader_canvas_set_params(wb->ctx, info.primary_node, params, count);
            }
            break;
        }
    }
    if (ig_node_is_alive(wb->ctx, wb->sh_iso_canvas)) {
        ig_shader_canvas_set_params(wb->ctx, wb->sh_iso_canvas, params, count);
    }
}

static void wb_on_shader_back_in_context(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb_shader_set_isolated(wb, -1);
    wb_comments_rebuild_drawer(wb);
}

static void wb_shader_set_isolated(ig_wb_t *wb, int32_t idx_or_neg1) {
    if (!wb || !wb->ctx) return;

    if (!ig_scope_is_null(wb->sh_iso_scope)) {
        ig_scope_dispose(wb->ctx, wb->sh_iso_scope);
        wb->sh_iso_scope  = IG_SCOPE_NULL;
        wb->sh_iso_wrap   = IG_NODE_NULL;
        wb->sh_iso_canvas = IG_NODE_NULL;
    } else if (ig_node_is_alive(wb->ctx, wb->sh_iso_wrap)) {
        ig_node_destroy(wb->ctx, wb->sh_iso_wrap);
        wb->sh_iso_wrap   = IG_NODE_NULL;
        wb->sh_iso_canvas = IG_NODE_NULL;
    }

    if (idx_or_neg1 < 0) {
        wb->sh_isolated         = false;
        wb->sh_isolated_name[0] = '\0';
        if (ig_node_is_alive(wb->ctx, wb->stage_content)) {
            ig_node_set_display(wb->ctx, wb->stage_content, IG_DISPLAY_FLEX);
        }
        wb->sh_syncing_ui = true;
        if (!ig_sig_is_null(wb->sh_stage_mode_sig)) ig_sig_set_i32(wb->ctx, wb->sh_stage_mode_sig, 0);
        wb->sh_syncing_ui = false;
        wb_shaders_update_pill(wb);
        if (wb->cfg.ops.on_shader_isolate) {
            wb->cfg.ops.on_shader_isolate(wb, -1, NULL, wb->cfg.ud);
        }
        return;
    }

    ig_shader_info_t info;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)idx_or_neg1, &info)) return;

    wb->sh_selected_idx = idx_or_neg1;
    wb_shader_load_selected(wb, false);
    wb->sh_isolated = true;
    snprintf(wb->sh_isolated_name, sizeof(wb->sh_isolated_name), "%s", info.name ? info.name : "");
    wb->sh_syncing_ui = true;
    if (!ig_sig_is_null(wb->sh_stage_mode_sig)) ig_sig_set_i32(wb->ctx, wb->sh_stage_mode_sig, 1);
    wb->sh_syncing_ui = false;

    if (ig_node_is_alive(wb->ctx, wb->stage_content)) {
        ig_node_set_display(wb->ctx, wb->stage_content, IG_DISPLAY_NONE);
    }

    if (ig_sig_is_null(wb->sh_animate_sig)) {
        ig_scope_push(wb->ctx, wb->ui_scope);
        wb->sh_animate_sig = ig_sig_bool(wb->ctx, true);
        ig_scope_pop(wb->ctx);
    }

    wb->sh_iso_scope = ig_scope_create(wb->ctx, wb->ui_scope);
    ig_scope_push(wb->ctx, wb->sh_iso_scope);
    IG_MOUNT(wb->ctx, wb->stage_node) {
        wb->sh_iso_wrap = ig_build_box(wb->ctx, &(ig_box_t){
            .layout = { .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.55f),
                        .pad = ig_pad_rem(0.75f), .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Isolated shader stage",
        });
        IG_INTO(wb->sh_iso_wrap) {
            char hdr[160];
            snprintf(hdr, sizeof(hdr), "Isolated Stage \xC2\xB7 %.80s (v%u \xC2\xB7 DRS %.0f%%)",
                     info.name ? info.name : "shader", info.version, (double)(info.drs_scale * 100.0f));
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.5f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_ROW(&(ig_row_t){ .align_y = IG_CENTER, .gap = ig_rem(0.45f), .wrap = true }) {
                    IG_BADGE(&(ig_badge_t){ .text = "ISOLATED", .tone = IG_TONE_ACCENT });
                    IG_TEXT(hdr, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                        .overflow = IG_TEXT_ELLIPSIS,
                    });
                }
                IG_BUTTON(&(ig_btn_t){
                    .label = "Back to In-Context", .a11y_label = "Return to In-Context application stage",
                    .variant = IG_BTN_SURFACE, .on_click = wb_on_shader_back_in_context, .ud = wb,
                });
            }
            wb->sh_iso_canvas = ig_build_shader_canvas(wb->ctx, wb->sh_iso_wrap, &(ig_shader_canvas_spec_t){
                .shader              = info.handle,
                .initial_params      = info.param_count > 0u ? info.params : NULL,
                .initial_param_count = info.param_count,
                .animate_sig         = wb->sh_animate_sig,
                .w                   = ig_pct(100.0f),
                .h                   = ig_grow(1.0f),
                .radius_rem          = 0.55f,
                .a11y_label          = "Isolated custom shader preview",
            });
        }
    }
    ig_scope_pop(wb->ctx);
    wb_shaders_update_pill(wb);
    if (wb->cfg.ops.on_shader_isolate) {
        wb->cfg.ops.on_shader_isolate(wb, idx_or_neg1, wb->sh_isolated_name, wb->cfg.ud);
    }
}

static bool wb_shader_lint_and_apply(ig_wb_t *wb, bool apply_live) {
    if (!wb || !wb->ctx || ig_doc_is_null(wb->sh_editor_doc)) return false;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) {
        return false;
    }

    ig_str_buf_t sbuf;
    ig_str_buf_init(&sbuf, ig_alloc_default());
    ig_doc_get_text(wb->ctx, wb->sh_editor_doc, &sbuf);
    const char *src = sbuf.data ? sbuf.data : "";
    size_t slen = sbuf.len;

    ig_shader_transpile_result_t tres;
    bool tok = ig_shader_transpile_glsl(src, slen,
                                        wb->sh_editor_src_path[0] ? wb->sh_editor_src_path : info.name,
                                        apply_live, &tres);
    wb->sh_diag_count = 0u;
    wb->sh_diag_ok    = tok && tres.error_count == 0u;
    if (wb->sh_diag_ok) {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 apply_live ? "Compiled & applied live (0 errors)" : "igni shader check: 0 errors, %u warnings",
                 tres.warning_count);
    } else {
        snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary),
                 "igni shader check: %u error%s, %u warning%s",
                 tres.error_count, tres.error_count == 1u ? "" : "s",
                 tres.warning_count, tres.warning_count == 1u ? "" : "s");
    }
    for (uint32_t i = 0u; i < tres.diag_count && wb->sh_diag_count < 4u; i++) {
        const ig_shader_diag_t *d = &tres.diags[i];
        snprintf(wb->sh_diag_lines[wb->sh_diag_count], sizeof(wb->sh_diag_lines[0]),
                 "L%u:%u [%s] %.140s",
                 (unsigned)d->line, (unsigned)d->col, d->code, d->message);
        wb->sh_diag_count++;
    }

    if (!wb->sh_diag_ok) {
        ig_shader_set_status(wb->ctx, info.handle, false,
                             wb->sh_diag_count > 0u ? wb->sh_diag_lines[0] : "Shader check failed");
        if (wb->cfg.ops.on_shader_source_edit) {
            wb->cfg.ops.on_shader_source_edit(wb, info.name ? info.name : "", src, false, wb->cfg.ud);
        }
        ig_shader_transpile_result_free(&tres);
        ig_str_buf_free(&sbuf);
        return false;
    }

    bool ok = true;
    if (apply_live) {
        uint32_t *spv_words = NULL;
        uint32_t  spv_count = 0u;
        char err_buf[256] = "";
        const ig_backend_vtable_t *be = ig_ctx_backend(wb->ctx);
        if (be && be->compile_glsl_spv) {
            if (!be->compile_glsl_spv(be->ud, src, slen, &spv_words, &spv_count, err_buf, sizeof(err_buf))) {
                ok = false;
                wb->sh_diag_ok = false;
                snprintf(wb->sh_diag_summary, sizeof(wb->sh_diag_summary), "SPIR-V compile failed");
                snprintf(wb->sh_diag_lines[0], sizeof(wb->sh_diag_lines[0]), "%.180s",
                         err_buf[0] ? err_buf : "glslc failed");
                wb->sh_diag_count = 1u;
                ig_shader_set_status(wb->ctx, info.handle, false, wb->sh_diag_lines[0]);
            }
        }
        if (ok) {
            ig_shader_desc_t desc = {
                .name             = info.name,
                .spirv_words      = spv_words,
                .spirv_word_count = spv_count,
                .wgsl_src         = tres.wgsl,
                .glsl_es300_src   = tres.webgl2,
                .glsl450_src      = src,
            };
            ig_shader_t updated = ig_shader_register(wb->ctx, &desc);
            if (!ig_shader_is_null(updated)) {
                ig_shader_set_status(wb->ctx, updated, true, "");
                ig_node_mark_dirty(wb->ctx, wb->stage_node, IG_DIRTY_PAINT);
            }
        }
        free(spv_words);
    }

    if (wb->cfg.ops.on_shader_source_edit) {
        wb->cfg.ops.on_shader_source_edit(wb, info.name ? info.name : "", src, apply_live && ok, wb->cfg.ud);
    }
    ig_shader_transpile_result_free(&tres);
    ig_str_buf_free(&sbuf);
    return ok;
}

static void wb_on_shaders_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx || wb_visible_shader_count(wb) == 0u) return;
    if (wb->drawer_open && wb->drawer_tab == 2) {
        wb_comments_set_drawer_open(wb, false);
    } else {
        wb->drawer_tab = 2;
        wb_comments_set_drawer_open(wb, true);
    }
}

static void wb_on_shader_select_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    wb_sh_sel_ud_t *su = (wb_sh_sel_ud_t *)ud;
    if (!su || !su->wb) return;
    ig_wb_t *wb = su->wb;
    wb->sh_selected_idx = su->shader_idx;
    wb_shader_load_selected(wb, true);
    if (wb->sh_isolated) wb_shader_set_isolated(wb, wb->sh_selected_idx);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_stage_mode_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || wb->sh_syncing_ui) return;
    if (idx == 1) {
        wb_shader_set_isolated(wb, wb->sh_selected_idx >= 0 ? wb->sh_selected_idx : 0);
    } else {
        wb_shader_set_isolated(wb, -1);
    }
    wb_comments_rebuild_drawer(wb);
}

static void wb_shader_params_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !ctx) return;
    float vals[8];
    for (uint32_t i = 0u; i < 8u; i++) {
        vals[i] = !ig_sig_is_null(wb->sh_param_sigs[i]) ? ig_sig_get_f32(ctx, wb->sh_param_sigs[i]) : 0.0f;
    }
    if (wb->sh_syncing_ui) return;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    float params[IG_SHADER_MAX_PARAMS];
    memset(params, 0, sizeof(params));
    uint32_t cnt = info.param_count > 8u ? info.param_count : 8u;
    if (info.param_count > 0u) memcpy(params, info.params, (size_t)info.param_count * sizeof(float));
    memcpy(params, vals, sizeof(vals));
    wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
}

static void wb_shader_drs_scale_effect(ig_ctx_t *ctx, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !ctx || ig_sig_is_null(wb->sh_drs_scale_sig)) return;
    float val = ig_sig_get_f32(ctx, wb->sh_drs_scale_sig);
    if (wb->sh_syncing_ui) return;
    float sc = 0.25f + val * 0.75f;
    ig_shader_set_render_scale(ctx, sc);
}

static void wb_on_shader_reset_params(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx) return;
    ig_shader_info_t info;
    if (wb->sh_selected_idx < 0 || !ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) return;
    wb->sh_syncing_ui = true;
    for (uint32_t i = 0u; i < 8u; i++) {
        if (!ig_sig_is_null(wb->sh_param_sigs[i])) {
            ig_sig_set_f32(wb->ctx, wb->sh_param_sigs[i], wb->sh_param_defaults[i]);
        }
    }
    wb->sh_syncing_ui = false;
    uint32_t cnt = info.param_count > 8u ? info.param_count : 8u;
    float params[IG_SHADER_MAX_PARAMS];
    memset(params, 0, sizeof(params));
    if (info.param_count > 0u) memcpy(params, info.params, (size_t)info.param_count * sizeof(float));
    memcpy(params, wb->sh_param_defaults, sizeof(wb->sh_param_defaults));
    wb_shader_apply_params_to_nodes(wb, info.handle, params, cnt);
}

static void wb_on_shader_drs_toggle(ig_ctx_t *ctx, bool en, void *ud) {
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || wb->sh_syncing_ui) return;
    ig_shader_set_dynamic_scale(ctx, en, 60.0f, 0.50f);
    wb->sh_syncing_ui = true;
    float norm_sc = (ig_shader_render_scale(ctx) - 0.25f) / 0.75f;
    if (norm_sc < 0.0f) norm_sc = 0.0f;
    if (norm_sc > 1.0f) norm_sc = 1.0f;
    if (!ig_sig_is_null(wb->sh_drs_scale_sig)) ig_sig_set_f32(ctx, wb->sh_drs_scale_sig, norm_sc);
    wb->sh_syncing_ui = false;
}

static void wb_on_shader_check_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    (void)wb_shader_lint_and_apply(wb, false);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_apply_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb->sh_peeking_orig = false;
    (void)wb_shader_lint_and_apply(wb, true);
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_peek_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb || !wb->ctx || !wb->sh_orig_glsl[0]) return;
    wb->sh_peeking_orig = !wb->sh_peeking_orig;
    if (wb->sh_peeking_orig) {
        ig_shader_info_t info;
        if (wb->sh_selected_idx >= 0 && ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &info)) {
            ig_shader_transpile_result_t tres;
            if (ig_shader_transpile_glsl(wb->sh_orig_glsl, strlen(wb->sh_orig_glsl), info.name, true, &tres) &&
                tres.error_count == 0u) {
                uint32_t *spv_w = NULL;
                uint32_t  spv_n = 0u;
                char eb[128] = "";
                const ig_backend_vtable_t *be = ig_ctx_backend(wb->ctx);
                if (!be || !be->compile_glsl_spv ||
                    be->compile_glsl_spv(be->ud, wb->sh_orig_glsl, strlen(wb->sh_orig_glsl),
                                         &spv_w, &spv_n, eb, sizeof(eb))) {
                    ig_shader_desc_t d = {
                        .name = info.name, .spirv_words = spv_w, .spirv_word_count = spv_n,
                        .wgsl_src = tres.wgsl, .glsl_es300_src = tres.webgl2, .glsl450_src = wb->sh_orig_glsl,
                    };
                    (void)ig_shader_register(wb->ctx, &d);
                    ig_node_mark_dirty(wb->ctx, wb->stage_node, IG_DIRTY_PAINT);
                }
                free(spv_w);
            }
            ig_shader_transpile_result_free(&tres);
        }
    } else {
        (void)wb_shader_lint_and_apply(wb, true);
    }
    wb_comments_rebuild_drawer(wb);
}

static void wb_on_shader_pin_btn(ig_ev_t *ev, void *ud) {
    (void)ev;
    ig_wb_t *wb = (ig_wb_t *)ud;
    if (!wb) return;
    wb_set_comment_mode(wb, true);
}

static void wb_render_shaders_list(ig_wb_t *wb, ig_ctx_t *_ig_ctx, uint32_t sh_n) {
    char sh_hdr[64];
    snprintf(sh_hdr, sizeof(sh_hdr), "Custom Shaders (%u)", sh_n);
    IG_TEXT(sh_hdr, &(ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });

    for (uint32_t i = 0u; i < sh_n; i++) {
        ig_shader_info_t info;
        if (!ig_shader_get_info(wb->ctx, i, &info)) continue;
        bool active = ((int32_t)i == wb->sh_selected_idx);

        wb_sh_sel_ud_t *su = (wb_sh_sel_ud_t *)ig_scope_alloc(wb->ctx, sizeof(wb_sh_sel_ud_t));
        if (su) { su->wb = wb; su->shader_idx = (int32_t)i; }

        char meta[96], a11y[128];
        if (info.frame_time_us >= 1000u) {
            snprintf(meta, sizeof(meta), "%.1f ms \xC2\xB7 %u node%s",
                     (double)info.frame_time_us / 1000.0, info.node_count,
                     info.node_count == 1u ? "" : "s");
        } else {
            snprintf(meta, sizeof(meta), "%u us \xC2\xB7 %u node%s",
                     info.frame_time_us, info.node_count,
                     info.node_count == 1u ? "" : "s");
        }
        snprintf(a11y, sizeof(a11y), "Select shader %.80s", info.name ? info.name : "shader");

        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .gap = ig_rem(0.35f), .pad = ig_pad_xy_rem(0.55f, 0.38f), .w = ig_pct(100.0f) },
            .style  = {
                .bg_tok     = active ? IG_TOK_SURFACE_ELEVATED : IG_TOK_SURFACE_CARD,
                .border_tok = active ? IG_TOK_ACCENT : IG_TOK_NONE,
                .border_w   = active ? 1.5f : 0.0f,
                .radius_rem = 0.40f,
                .elev       = IG_ELEV_1,
                .inner_rim  = 0.145f,
            },
        }) {
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f), .w = ig_grow(1.0f) }) {
                IG_TEXT(info.name && info.name[0] ? info.name : "(unnamed)", &(ig_text_t){
                    .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS,
                });
                IG_TEXT(meta, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER }) {
                IG_BADGE(&(ig_badge_t){
                    .text = info.compile_ok ? "OK" : "ERR",
                    .tone = info.compile_ok ? IG_TONE_SUCCESS : IG_TONE_DANGER,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = active ? "Active" : "Inspect", .a11y_label = a11y,
                    .variant = active ? IG_BTN_TINTED : IG_BTN_GHOST,
                    .on_click = wb_on_shader_select_btn, .ud = su,
                });
            }
        }
    }
}

static void wb_render_shaders_tab(ig_wb_t *wb, float list_max_h) {
    ig_ctx_t *_ig_ctx = wb->ctx;
    uint32_t sh_n = ig_shader_count(wb->ctx);
    if (sh_n == 0u) {
        IG_TEXT("No custom shaders registered in the running app yet.",
                &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        return;
    }

    wb_shader_load_selected(wb, false);
    ig_shader_info_t sel;
    if (!ig_shader_get_info(wb->ctx, (uint32_t)wb->sh_selected_idx, &sel)) {
        wb->sh_selected_idx = 0;
        if (!ig_shader_get_info(wb->ctx, 0u, &sel)) return;
    }

    ig_node_t sc = ig_build_scroll(wb->ctx, &(ig_scroll_t){
        .scroll_y = true, .w = ig_pct(100.0f),
    });
    {
        ig_layout_in_t sli = *ig_node_get_layout(wb->ctx, sc);
        sli.max_h = ig_px(list_max_h);
        ig_node_set_layout(wb->ctx, sc, &sli);
    }

    static const char *const k_stage_modes[2] = { "In-Context", "Isolated Stage" };

    IG_INTO(sc) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
            wb_render_shaders_list(wb, _ig_ctx, sh_n);

            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.35f), .w = ig_pct(100.0f), .wrap = true }) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_stage_modes, .count = 2u,
                    .active = wb->sh_stage_mode_sig,
                    .a11y_label = "Shader stage view mode",
                    .on_change = wb_on_shader_stage_mode_change, .ud = wb,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                    if (wb->sh_orig_glsl[0]) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = wb->sh_peeking_orig ? "Viewing Orig" : "A/B Orig",
                            .a11y_label = "Toggle between baseline and edited shader",
                            .variant = wb->sh_peeking_orig ? IG_BTN_SOLID : IG_BTN_SURFACE,
                            .on_click = wb_on_shader_peek_btn, .ud = wb,
                        });
                    }
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Pin", .a11y_label = "Drop shader-scoped review pin",
                        .icon = IG_ICON_MESSAGE, .variant = IG_BTN_SURFACE,
                        .on_click = wb_on_shader_pin_btn, .ud = wb,
                    });
                }
            }

            {
                char drs_lbl[64];
                snprintf(drs_lbl, sizeof(drs_lbl), "DRS Scale (%.0f%% \xC2\xB7 %u us)",
                         (double)(sel.drs_scale * 100.0f), sel.frame_time_us);
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
                }) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label = "Dynamic Resolution Scaling",
                        .checked = wb->sh_drs_en_sig,
                        .on_change = wb_on_shader_drs_toggle, .ud = wb,
                    });
                    wb->sh_syncing_ui = true;
                    float norm_sc = (sel.drs_scale - 0.25f) / 0.75f;
                    if (norm_sc < 0.0f) norm_sc = 0.0f;
                    if (norm_sc > 1.0f) norm_sc = 1.0f;
                    ig_sig_set_f32(wb->ctx, wb->sh_drs_scale_sig, norm_sc);
                    wb->sh_syncing_ui = false;
                    IG_SLIDER(&(ig_slider_t){
                        .label = drs_lbl, .value = wb->sh_drs_scale_sig,
                    });
                }
            }

            {
                uint32_t show_p = sel.param_count > 4u ? sel.param_count : 4u;
                if (show_p > 8u) show_p = 8u;
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.35f),
                                .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
                }) {
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_TEXT("Uniform Parameters (u_params)", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Reset", .a11y_label = "Reset uniform parameters to initial values",
                            .variant = IG_BTN_GHOST, .on_click = wb_on_shader_reset_params, .ud = wb,
                        });
                    }
                    static const char *const k_p_names[8] = {
                        "u_params[0].x", "u_params[0].y", "u_params[0].z", "u_params[0].w",
                        "u_params[1].x", "u_params[1].y", "u_params[1].z", "u_params[1].w"
                    };
                    for (uint32_t pi = 0u; pi < show_p; pi++) {
                        IG_SLIDER(&(ig_slider_t){
                            .label = k_p_names[pi], .value = wb->sh_param_sigs[pi],
                        });
                    }
                    ig_effect_create(wb->ctx, wb_shader_params_effect, wb);
                    ig_effect_create(wb->ctx, wb_shader_drs_scale_effect, wb);
                }
            }

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.40f),
                            .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.40f, .inner_rim = 0.145f },
            }) {
                IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.3f), .w = ig_pct(100.0f), .wrap = true }) {
                    IG_TEXT("GLSL 450 Source", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true,
                    });
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .align_y = IG_CENTER }) {
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Check", .a11y_label = "Run igni shader check diagnostics",
                            .variant = IG_BTN_SURFACE, .on_click = wb_on_shader_check_btn, .ud = wb,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Apply Live", .a11y_label = "Compile and hot-apply edited GLSL shader",
                            .variant = IG_BTN_SOLID, .on_click = wb_on_shader_apply_btn, .ud = wb,
                        });
                    }
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .pad = ig_pad_xy_rem(0.50f, 0.25f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = wb->sh_diag_ok ? IG_TOK_SURFACE_TINTED : IG_TOK_DANGER_BG,
                                .radius_rem = 0.40f },
                }) {
                    IG_TEXT(wb->sh_diag_summary[0] ? wb->sh_diag_summary : "Ready", &(ig_text_t){
                        .role   = IG_TYPE_SMALL,
                        .fg_tok = wb->sh_diag_ok ? IG_TOK_FG_PRIMARY : IG_TOK_DANGER_ON,
                        .wrap   = true,
                    });
                }
                for (uint32_t di = 0u; di < wb->sh_diag_count; di++) {
                    IG_TEXT(wb->sh_diag_lines[di], &(ig_text_t){
                        .role = IG_TYPE_CODE_SM,
                        .fg_tok = wb->sh_diag_ok ? IG_TOK_WARNING_FG : IG_TOK_DANGER_FG,
                        .monospace = true, .wrap = true,
                    });
                }
                if (!ig_doc_is_null(wb->sh_editor_doc)) {
                    IG_CODE_EDITOR(&(ig_editor_t){
                        .doc          = wb->sh_editor_doc,
                        .lang         = IG_LANG_C11,
                        .line_numbers = true,
                        .w            = ig_pct(100.0f),
                        .h            = ig_rem(14.0f),
                        .wrap         = true,
                        .compact      = true,
                        .flush        = true,
                        .a11y_label   = "Live GLSL 450 shader source editor",
                    });
                }
            }
        }
    }
}
