#ifndef IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_data/site_studio_blob_z.h"

/* ==================== Section 6: Real Live In-Browser & Native C11 Studio (#/studio) ==================== */

static void studio_format_wcag_rule(const ig_ctx_t *ctx, const ig_audit_issue_t *iss,
                                    char *out, size_t cap) {
    if (!iss || !out || cap == 0u) return;
    ig_str_buf_t lbl;
    ig_str_buf_init(&lbl, ig_alloc_default());
    (void)ig_a11y_effective_label(ctx, iss->node, &lbl);
    const char *name = ig_str_buf_cstr(&lbl);
    if (!name || !name[0]) name = "preview node";

    const char *rule = ig_audit_code_name(iss->code);
    switch (iss->code) {
        case IG_AUDIT_CONTRAST_LOW:
            snprintf(out, cap, "- %s (WCAG 1.4.3): \"%s\" has %.2f:1 contrast (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IG_AUDIT_HIT_TARGET_SMALL:
            snprintf(out, cap, "- %s (WCAG 2.5.8): \"%s\" target is %.0f px (needs >= %.0f px)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IG_AUDIT_NON_TEXT_CONTRAST:
            snprintf(out, cap, "- %s (WCAG 1.4.11): \"%s\" non-text contrast %.2f:1 (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        default:
            snprintf(out, cap, "- %s: \"%s\" (%s)\n",
                     rule, name, iss->detail[0] ? iss->detail : "check layout & tokens");
            break;
    }
    ig_str_buf_free(&lbl);
}

static void studio_run_preview_audit(ig_ctx_t *ctx, site_app_t *app, bool push_toast) {
    if (!ctx || !app) return;
    (void)ig_layout_solve(ctx, app->win);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(ctx, app->win, &rep);

    uint32_t preview_nodes  = site_studio_count_subtree_nodes(ctx, app->studio_preview_root);
    uint64_t lp_now         = ig_layout_stats(ctx).layout_pass_count;
    uint64_t lp_delta       = (lp_now >= app->studio_layout_base) ? (lp_now - app->studio_layout_base) : 0u;
    uint32_t preview_issues = 0u;

    ig_str_buf_t detail_buf;
    ig_str_buf_init(&detail_buf, ig_alloc_default());

    for (uint32_t i = 0u; i < rep.count; i++) {
        if (!site_studio_node_in_subtree(ctx, rep.issues[i].node, app->studio_preview_root)) continue;
        preview_issues++;
        if (preview_issues <= 8u) {
            char line[256];
            studio_format_wcag_rule(ctx, &rep.issues[i], line, sizeof(line));
            ig_str_buf_append_cstr(&detail_buf, line);
        }
    }

    if (preview_issues == 0u) {
        if (preview_nodes == 0u) {
            ig_str_buf_append_cstr(&detail_buf, "No preview widgets mounted yet. Click Compile & Run (Ctrl+Enter).");
        } else {
            ig_str_buf_append_cstr(&detail_buf,
                "All live preview widgets pass WCAG 2.2 AA contrast (>= 4.5:1), >= 24x24 px hit targets, keyboard operability, and zero geometric overflow.");
        }
    }

    char badge[48], summary[160];
    if (preview_issues == 0u) {
        snprintf(badge, sizeof(badge), "PASS \xC2\xB7 0 issues");
    } else {
        snprintf(badge, sizeof(badge), "FAIL \xC2\xB7 %u %s", preview_issues, preview_issues == 1u ? "issue" : "issues");
    }
    snprintf(summary, sizeof(summary), "Nodes mounted: %u  |  Layout passes since mount: %llu",
             preview_nodes, (unsigned long long)lp_delta);

    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->studio_audit_badge, badge);
        ig_sig_set_i32(ctx, app->studio_audit_tone,
                        (int32_t)(preview_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_DANGER));
        ig_sig_set_str(ctx, app->studio_audit_summary, summary);
        ig_sig_set_str(ctx, app->studio_audit_details, ig_str_buf_cstr(&detail_buf));
    }

    if (push_toast && app->toasts) {
        char tmsg[128];
        snprintf(tmsg, sizeof(tmsg), "WCAG Audit: %s (%u preview nodes checked)", badge, preview_nodes);
        ig_toast_push(app->toasts, tmsg,
                       preview_issues == 0u ? IG_TONE_SUCCESS : IG_TONE_WARNING, 2000u);
    }

    ig_str_buf_free(&detail_buf);
    ig_audit_report_free(&rep);
}

/* ==================== Studio Result Handler & Compile Trigger ==================== */

static void studio_on_compile_result(ig_ctx_t *ctx, site_app_t *app, bool ok,
                                     double compile_ms, uint32_t bin_bytes,
                                     uint32_t lint_warnings, const char *diag, void *ud) {
    (void)ud;
    if (!ctx || !app) return;
    char cbadge[64], dbadge[64];
    double kb = (double)bin_bytes / 1024.0;

    if (ok) {
        snprintf(cbadge, sizeof(cbadge), "%.0f ms \xC2\xB7 %.1f KB", compile_ms, kb);
        if (lint_warnings > 0u) {
            snprintf(dbadge, sizeof(dbadge), "0 err \xC2\xB7 %u lint", lint_warnings);
        } else {
            snprintf(dbadge, sizeof(dbadge), "0 err \xC2\xB7 0 lint");
        }
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_SUCCESS);
            ig_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            ig_sig_set_i32(ctx, app->studio_diag_tone,
                            (int32_t)(lint_warnings > 0u ? IG_TONE_WARNING : IG_TONE_SUCCESS));
            ig_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag
                            : "Clean build \xC2\xB7 0 compiler errors, 0 lint warnings.");
        }
        /* Solve layout once for the freshly mounted preview, then record baseline for 0-layout proof! */
        (void)ig_layout_solve(ctx, app->win);
        app->studio_layout_base = ig_layout_stats(ctx).layout_pass_count;
        studio_run_preview_audit(ctx, app, false);
    } else {
        snprintf(cbadge, sizeof(cbadge), "Build failed (%.0f ms)", compile_ms);
        snprintf(dbadge, sizeof(dbadge), "Compiler error");
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_DANGER);
            ig_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            ig_sig_set_i32(ctx, app->studio_diag_tone, (int32_t)IG_TONE_DANGER);
            ig_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag : "Compilation failed.");
        }
    }
}

static void studio_trigger_compile(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || !ig_doc_is_alive(ctx, app->studio_doc)) return;
    if (!ig_node_is_alive(ctx, app->studio_preview_root)) return;

    ig_str_buf_t src;
    ig_str_buf_init(&src, ig_alloc_default());
    if (!ig_doc_get_text(ctx, app->studio_doc, &src)) {
        ig_str_buf_free(&src);
        return;
    }

#ifdef __wasm__
    IG_BATCH(ctx) {
        ig_sig_set_str(ctx, app->studio_compile_badge, "Compiling in WASM...");
        ig_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IG_TONE_ACCENT);
    }
#endif

    if (app->studio_compile_fn) {
        app->studio_compile_fn(ctx, app, app->studio_host_scope, app->studio_preview_root,
                               ig_str_buf_cstr(&src), src.len,
                               studio_on_compile_result, NULL);
    }
    ig_str_buf_free(&src);
}

/* ==================== Studio UI Callbacks & Reactive Effects ==================== */

static void studio_load_template(ig_ctx_t *ctx, site_app_t *app, uint32_t idx, bool auto_compile) {
    if (!ctx || !app) return;
    if (idx >= SITE_STUDIO_TEMPLATE_COUNT) idx = 0u;
    const site_studio_template_t *t = site_get_studio_template(idx);
    if (!t) return;

    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, app->studio_template_idx, (int32_t)idx);
        if (ig_doc_is_alive(ctx, app->studio_doc)) {
            ig_doc_set_text(ctx, app->studio_doc, t->source, strlen(t->source));
            ig_doc_set_cursor(ctx, app->studio_doc, 0u, false);
        }
    }
    if (ig_node_is_alive(ctx, app->studio_editor_node)) {
        ig_node_set_scroll(ctx, app->studio_editor_node, 0.0f, 0.0f);
    }

    if (auto_compile && idx != 3u) {
        studio_trigger_compile(ctx, app);
    } else if (idx == 3u) {
        IG_BATCH(ctx) {
            ig_sig_set_str(ctx, app->studio_diag_badge, "Ready to build");
            ig_sig_set_i32(ctx, app->studio_diag_tone, (int32_t)IG_TONE_WARNING);
            ig_sig_set_str(ctx, app->studio_diag_text,
                "Loaded Intentional WCAG Bug template. Click 'Compile & Run' (Ctrl+Enter), then 'Run WCAG Audit' to watch the auditor catch the contrast and hit-target violations live.");
        }
    }
}

static void studio_on_template_select(ig_ctx_t *ctx, int32_t idx, void *ud) {
    studio_load_template(ctx, (site_app_t *)ud, (uint32_t)(idx >= 0 ? idx : 0), true);
}

static void studio_on_compile_click(ig_ev_t *ev, void *ud) {
    studio_trigger_compile(ev->ctx, (site_app_t *)ud);
}

static void studio_on_audit_click(ig_ev_t *ev, void *ud) {
    studio_run_preview_audit(ev->ctx, (site_app_t *)ud, true);
}

static void studio_on_reset_template(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = ig_sig_get_i32(ev->ctx, app->studio_template_idx);
    studio_load_template(ev->ctx, app, (uint32_t)(idx >= 0 ? idx : 0), idx != 3);
    if (app->toasts) ig_toast_push(app->toasts, "Restored starter template source", IG_TONE_ACCENT, 1400u);
}

static void studio_on_copy_source(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ig_doc_is_alive(ev->ctx, app->studio_doc)) return;
    ig_str_buf_t tmp;
    ig_str_buf_init(&tmp, ig_alloc_default());
    if (ig_doc_get_text(ev->ctx, app->studio_doc, &tmp)) {
        ig_clipboard_set(ev->ctx, ig_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) ig_toast_push(app->toasts, "Copied studio.c to clipboard", IG_TONE_SUCCESS, 1500u);
    }
    ig_str_buf_free(&tmp);
}

static void studio_on_key_capture(ig_ev_t *ev, void *ud) {
    if ((ev->mods & IG_MOD_CTRL) != 0u && ev->key == IG_KEY_ENTER) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        studio_trigger_compile(ev->ctx, (site_app_t *)ud);
    }
}

static void studio_viewport_effect(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t mode = ig_sig_get_i32(ctx, app->studio_viewport_mode);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    if (!ig_node_is_alive(ctx, app->studio_preview_frame)) return;
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;
    float scope_w = 0.0f;
    ig_layout_in_t li = *ig_node_get_layout(ctx, app->studio_preview_frame);
    li.width         = ig_pct(100.0f);
    li.clip_overflow = true;
    if (mode == 1)      { li.max_w = ig_rem(42.5f); scope_w = 42.5f * rem_px; } /* ~640px Tablet frame */
    else if (mode == 2) { li.max_w = ig_rem(20.6f); scope_w = 20.6f * rem_px; } /* ~310px Narrow mobile frame */
    else                { li.max_w = ig_auto();     scope_w = 0.0f;           } /* Full available preview width */
    ig_node_set_layout(ctx, app->studio_preview_frame, &li);
    ig_node_set_bp_scope_width(ctx, app->studio_preview_frame, scope_w);
    ig_style_t fst = *ig_node_get_style(ctx, app->studio_preview_frame);
    fst.border_w   = (mode > 0) ? 1.0f : 0.0f;
    fst.border_tok = (mode > 0) ? IG_TOK_BORDER_SUBTLE : IG_TOK_NONE;
    ig_node_set_style(ctx, app->studio_preview_frame, &fst);
}

static void studio_zoom_effect(ig_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t zm = ig_sig_get_i32(ctx, app->studio_zoom_mode);
    if (app->studio_syncing_zoom) return;
    static const float k_zooms[3] = { 1.0f, 1.50f, 2.0f };
    if (zm < 0 || zm >= 3) zm = 0;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (th && fabsf(th->zoom - k_zooms[zm]) > 0.02f) {
        app->studio_syncing_zoom = true;
        ig_theme_set_zoom(ctx, k_zooms[zm]);
        app->studio_syncing_zoom = false;
    }
    if (ig_node_is_alive(ctx, app->studio_split_node)) {
        ig_layout_in_t hli = *ig_node_get_layout(ctx, app->studio_split_node);
        hli.height = (zm > 0) ? ig_rem(26.0f) : ig_grow(1.0f);
        ig_node_set_layout(ctx, app->studio_split_node, &hli);
    }
    /* Keep focused Zoom control scrolled cleanly into view after a 150%/200% reflow */
    if (ig_node_is_alive(ctx, app->studio_root_node)) {
        (void)ig_layout_solve(ctx, app->win);
        ig_node_t foc = ig_focus_get(ctx);
        if (ig_node_is_alive(ctx, foc)) {
            ig_rect_t sr = ig_node_rect(ctx, app->studio_root_node);
            ig_rect_t fr = ig_node_rect(ctx, foc);
            const ig_layout_out_t *so = ig_node_get_rect_out(ctx, app->studio_root_node);
            if (so && fr.y + fr.h > sr.y + sr.h - 4.0f) {
                float dy = (fr.y + fr.h) - (sr.y + sr.h) + 16.0f;
                ig_node_set_scroll(ctx, app->studio_root_node, so->scroll_x, so->scroll_y + dy);
            } else if (so && fr.y < sr.y + 4.0f) {
                float dy = (sr.y + 8.0f) - fr.y;
                float ny = so->scroll_y - dy;
                if (ny < 0.0f) ny = 0.0f;
                ig_node_set_scroll(ctx, app->studio_root_node, so->scroll_x, ny);
            }
        }
    }
}

static void studio_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    if (app->studio_detach_fn) {
        app->studio_detach_fn(app->ctx, app, app->studio_preview_root);
    }
    /* Restore pre-Studio zoom cleanly so navigating away doesn't leave 200% zoom stuck */
    if (app->studio_prev_zoom > 0.5f) {
        const ig_theme_t *th = ig_ctx_theme(app->ctx);
        if (th && fabsf(th->zoom - app->studio_prev_zoom) > 0.02f) {
            ig_theme_set_zoom(app->ctx, app->studio_prev_zoom);
        }
    }
    app->studio_root_node     = IG_NODE_NULL;
    app->studio_split_node    = IG_NODE_NULL;
    app->studio_preview_frame = IG_NODE_NULL;
    app->studio_preview_root  = IG_NODE_NULL;
    app->studio_editor_node   = IG_NODE_NULL;
    app->studio_host_scope    = IG_SCOPE_NULL;
}

/* ==================== Shared Left & Right Pane Builders ==================== */

static void studio_mount_editor_pane(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .fill = !compact, .w = ig_pct(100.0f),
                    .gap = ig_px(0.0f), .pad = ig_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                    .inner_rim = 0.145f,
                    .backdrop_blur = 20.0f },
    }) {
        /* Editor Pane Header (Warm Amber indicator + hairline divider) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_px(0.0f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
                                  .pad = ig_pad_xy_rem(0.85f, 0.42f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(0.44f), .h = ig_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.25f },
                    }) {}
                    IG_TEXT("studio.c (ISO C11)", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true });
                    IG_BADGE(&(ig_badge_t){ .label_sig = app->studio_compile_badge, .tone_sig = app->studio_compile_tone });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.25f), .wrap = true }) {
                    ig_node_t rbtn = IG_BUTTON(&(ig_btn_t){
                        .label = "Reset Template", .variant = IG_BTN_GHOST,
                        .on_click = studio_on_reset_template, .ud = app,
                    });
                    {
                        ig_layout_in_t li = *ig_node_get_layout(ctx, rbtn);
                        li.pad   = ig_pad_xy_rem(0.50f, 0.22f);
                        li.min_h = ig_rem(2.05f);
                        ig_node_set_layout(ctx, rbtn, &li);
                    }
                    ig_node_t cbtn = IG_BUTTON(&(ig_btn_t){
                        .label = "Copy C11", .icon = IG_ICON_COPY, .variant = IG_BTN_GHOST,
                        .on_click = studio_on_copy_source, .ud = app,
                    });
                    {
                        ig_layout_in_t li = *ig_node_get_layout(ctx, cbtn);
                        li.pad   = ig_pad_xy_rem(0.50f, 0.22f);
                        li.min_h = ig_rem(2.05f);
                        ig_node_set_layout(ctx, cbtn, &li);
                    }
                }
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Syntax-Highlighted Editable C11 Code Editor (seamless edge-to-edge obsidian well) */
        app->studio_editor_node = IG_CODE_EDITOR(&(ig_editor_t){
            .doc          = app->studio_doc,
            .lang         = IG_LANG_C11,
            .line_numbers = true,
            .fill         = !compact,
            .w            = ig_pct(100.0f),
            .h            = compact ? ig_rem(16.0f) : ig_grow(1.0f),
            .a11y_label   = "Studio C11 code editor",
        });
        if (!ig_node_is_null(app->studio_editor_node)) {
            ig_style_t est = *ig_node_get_style(ctx, app->studio_editor_node);
            est.radius = ig_radii_all(0.0f);
            ig_node_set_style(ctx, app->studio_editor_node, &est);
            if (!compact) {
                ig_layout_in_t eli = *ig_node_get_layout(ctx, app->studio_editor_node);
                eli.min_h = ig_rem(12.0f);
                eli.flex_shrink = 0.0f;
                ig_node_set_layout(ctx, app->studio_editor_node, &eli);
            }
        }

        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Inline Compiler & Lint Diagnostics Strip (seamless bottom bar, zero nested box border) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("Compiler & Lint", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_BADGE(&(ig_badge_t){
                    .label_sig = app->studio_diag_badge, .tone_sig = app->studio_diag_tone,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .min_h = ig_rem(3.8f), .max_h = ig_rem(10.0f),
                            .scroll_y = true, .auto_gutter = true },
            }) {
                IG_TEXT_BIND(app->studio_diag_text, &(ig_text_t){
                    .role = IG_TYPE_CODE, .fg_tok = IG_TOK_FG_PRIMARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }
        }
    }
}

static void studio_mount_preview_pane(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    IG_BOX(&(ig_box_t){
        .layout = { .dir = IG_DIR_COL, .fill = !compact, .w = ig_pct(100.0f),
                    .gap = ig_px(0.0f), .pad = ig_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IG_ELEV_2,
                    .inner_rim = 0.145f,
                    .backdrop_blur = 20.0f },
    }) {
        /* Preview Stage Header (Electric Cyan live dot + hairline divider) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_px(0.0f), .w = ig_pct(100.0f), .no_shrink = true },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f),
                                  .pad = ig_pad_xy_rem(0.85f, 0.48f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.42f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(0.44f), .h = ig_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                    }) {}
                    IG_TEXT("Live Preview", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .wrap = true });
                }
#ifdef __wasm__
                IG_BADGE(&(ig_badge_t){ .text = "Browser WASM \xC2\xB7 144 Hz", .tone = IG_TONE_ACCENT });
#else
                IG_BADGE(&(ig_badge_t){ .text = "Native .so \xC2\xB7 144 Hz", .tone = IG_TONE_ACCENT });
#endif
            }
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Scrollable Centered Stage Area holding the Portal-Contained Preview Frame (clean stepped obsidian well) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                        .w = ig_pct(100.0f),
                        .h = compact ? ig_auto() : ig_grow(1.0f),
                        .min_h = ig_rem(8.0f),
                        .pad = ig_pad_rem(0.95f),
                        .scroll_y = !compact, .auto_gutter = !compact },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f },
        }) {
            app->studio_preview_frame = ig_build_box(ctx, &(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .pad = ig_pad_rem(0.25f), .gap = ig_rem(0.50f),
                            .clip_overflow = true, .portal_root = true },
                .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.50f },
                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Compiled C11 preview stage",
            });
            ig_node_set_portal_root(ctx, app->studio_preview_frame, true);
            app->studio_preview_root = app->studio_preview_frame;
        }

        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_BORDER_SUBTLE },
        }) {}

        /* Live WCAG & Cost Scorecard (seamless bottom strip, zero nested box border) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f), .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.85f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IG_TOK_NONE, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
        }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_x = IG_SPACE_BETWEEN,
                                  .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_TEXT("WCAG 2.2 AA", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_BADGE(&(ig_badge_t){
                        .label_sig = app->studio_audit_badge, .tone_sig = app->studio_audit_tone,
                    });
                }
                IG_TEXT_BIND(app->studio_audit_summary, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .wrap = true,
                });
            }
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_pct(100.0f),
                            .max_h = ig_rem(7.5f), .scroll_y = true, .auto_gutter = true },
            }) {
                IG_TEXT_BIND(app->studio_audit_details, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .wrap = true, .selectable = true,
                });
            }
        }
    }
}

/* ==================== Studio Section Mount (Live Reactive Split <-> Stacked) ==================== */

typedef struct {
    site_app_t *app;
    ig_node_t  root;
    ig_node_t  panes_host;
    ig_sig_t   compact_sig;
    bool        initial_mounted;
} studio_bp_rt_t;

static bool studio_should_stack(ig_ctx_t *ctx, site_app_t *app, ig_node_t host) {
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    ig_bp_t bp = ig_node_is_alive(ctx, host)
                ? ig_node_breakpoint(ctx, host)
                : ig_breakpoint(tok, win_w);
    return (bp < IG_BP_LG) || (win_h < ig_rem_px(tok, 38.0f));
}

static void studio_mount_panes_stacked(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    app->studio_split_node = IG_NODE_NULL;
    IG_MOUNT(ctx, parent) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.75f), .w = ig_pct(100.0f) }) {
            studio_mount_editor_pane(ctx, app, true);
            studio_mount_preview_pane(ctx, app, true);
        }
    }
    if (rt->initial_mounted) {
        int32_t cur_tmpl = ig_sig_get_i32(ctx, app->studio_template_idx);
        if (cur_tmpl != 3) studio_trigger_compile(ctx, app);
    }
}

static void studio_mount_panes_split(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    IG_MOUNT(ctx, parent) {
        ig_split_nodes_t hsp = ig_build_split_pane(ctx, &(ig_split_pane_t){
            .vertical = false, .ratio = app->studio_h_split,
            .default_ratio = 0.50f, .min_ratio = 0.32f, .max_ratio = 0.68f,
            .fill = true, .w = ig_pct(100.0f), .a11y_label = "Studio editor preview split",
        });
        app->studio_split_node = hsp.container;
        if (!ig_node_is_null(hsp.container)) {
            ig_layout_in_t hli = *ig_node_get_layout(ctx, hsp.container);
            hli.min_h = ig_rem(26.0f);
            hli.flex_shrink = 0.0f;
            ig_node_set_layout(ctx, hsp.container, &hli);
        }
        IG_INTO(hsp.pane_a) {
            studio_mount_editor_pane(ctx, app, false);
        }
        IG_INTO(hsp.pane_b) {
            studio_mount_preview_pane(ctx, app, false);
        }
    }
    if (rt->initial_mounted) {
        int32_t cur_tmpl = ig_sig_get_i32(ctx, app->studio_template_idx);
        if (cur_tmpl != 3) studio_trigger_compile(ctx, app);
    }
}

static void studio_bp_watch_effect(ig_ctx_t *ctx, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool want = studio_should_stack(ctx, rt->app, rt->root);
    if (ig_node_is_alive(ctx, rt->panes_host)) {
        ig_layout_in_t pli = *ig_node_get_layout(ctx, rt->panes_host);
        ig_len_t want_h     = want ? ig_auto() : ig_grow(1.0f);
        ig_len_t want_min_h = want ? ig_auto() : ig_rem(26.0f);
        float want_fg        = want ? 0.0f : 1.0f;
        float want_fs        = 0.0f;
        if (pli.height.unit != want_h.unit || pli.min_h.unit != want_min_h.unit ||
            pli.flex_grow != want_fg || pli.flex_shrink != want_fs) {
            pli.width       = ig_pct(100.0f);
            pli.height      = want_h;
            pli.min_h       = want_min_h;
            pli.flex_grow   = want_fg;
            pli.flex_shrink = want_fs;
            ig_node_set_layout(ctx, rt->panes_host, &pli);
        }
    }
    if (want != ig_sig_get_bool(ctx, rt->compact_sig)) {
        IG_UNTRACK(ctx) {
            ig_sig_set_bool(ctx, rt->compact_sig, want);
        }
    }
}

static void studio_ensure_init(ig_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || app->studio_inited) return;
    ig_scope_t sc = ig_scope_is_alive(ctx, app->app_scope) ? app->app_scope : ig_scope_current(ctx);
    ig_scope_push(ctx, sc);

    app->studio_template_idx  = ig_sig_i32(ctx, 0);
    app->studio_viewport_mode = ig_sig_i32(ctx, 0);
    app->studio_zoom_mode     = ig_sig_i32(ctx, 0);
    app->studio_h_split       = ig_sig_f32(ctx, 0.50f);
    app->studio_compile_badge = ig_sig_str(ctx, "Ready");
    app->studio_compile_tone  = ig_sig_i32(ctx, (int32_t)IG_TONE_DEFAULT);
    app->studio_diag_badge    = ig_sig_str(ctx, "0 errors - 0 lint warnings");
    app->studio_diag_tone     = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_diag_text     = ig_sig_str(ctx, "Click Compile & Run (Ctrl+Enter) to compile studio.c live.");
    app->studio_audit_badge   = ig_sig_str(ctx, "PASS \xC2\xB7 0 issues");
    app->studio_audit_tone    = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);
    app->studio_audit_summary = ig_sig_str(ctx, "Nodes mounted: 0  |  Layout passes since mount: 0");
    app->studio_audit_details = ig_sig_str(ctx, "Click Run WCAG Audit to inspect the live compiled preview.");
    app->studio_doc           = ig_doc_create(ctx, site_get_studio_template(0u)->source);

    ig_scope_pop(ctx);
    app->studio_inited = true;
}

static void studio_mount_section(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    studio_ensure_init(ctx, app);
    const ig_theme_t *th = ig_ctx_theme(ctx);

    app->studio_host_scope = ig_scope_current(ctx);
    app->studio_prev_zoom  = th ? th->zoom : 1.0f;
    app->studio_syncing_zoom = true;
    ig_sig_set_i32(ctx, app->studio_zoom_mode, 0);
    app->studio_syncing_zoom = false;

    ig_on_cleanup(ctx, studio_unmount_cleanup, app);

    studio_bp_rt_t *bprt = (studio_bp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(studio_bp_rt_t));
    if (!bprt) return;
    bprt->app         = app;
    bprt->compact_sig = ig_sig_bool(ctx, studio_should_stack(ctx, app, parent));

    static const char *const k_tmpl_opts[SITE_STUDIO_TEMPLATE_COUNT] = {
        "Counter & Signals",
        "Settings Card",
        "Vector & Card",
        "WCAG Bug Demo",
    };
    static const char *const k_vp_labels_compact[3] = { "Full", "640px", "310px" };
    static const char *const k_vp_labels[3] = { "Full", "Tablet (640px)", "Narrow (310px)" };
    static const char *const k_zm_labels[3] = { "100%", "150%", "200%" };

    ig_node_t studio_root = IG_NODE_NULL;

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true,
                        .pad = ig_pad_xy_rem(0.75f, 0.42f), .gap = ig_rem(0.42f),
                        .scroll_y = true, .auto_gutter = true },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni C11 Studio",
        }) {
            studio_root = ig_builder_parent(ctx);
            bprt->root  = studio_root;

            /* Consolidated Razor-Lean Single-Row Workspace HUD Bar (1:1 gpui_studio.png) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .wrap = true, .gap = ig_rem(0.30f),
                            .pad = ig_pad_xy_rem(0.55f, 0.36f), .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.70f, .elev = IG_ELEV_1,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_ICON(IG_ICON_TERMINAL, &(ig_icon_spec_t){ .size_rem = 1.00f, .fg_tok = IG_TOK_ACCENT_FG });
                    {
                        ig_node_t sh1 = IG_TEXT("Igni Studio", &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .no_shrink = true });
                        ig_a11y_set_role(ctx, sh1, IG_A11Y_ROLE_HEADING);
                        ig_a11y_set_heading_level(ctx, sh1, 1u);
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(12.6f), .max_w = ig_pct(100.0f) },
                    }) {
                        ig_node_t tsel = IG_SELECT(&(ig_select_t){
                            .label = NULL, .options = k_tmpl_opts,
                            .count = SITE_STUDIO_TEMPLATE_COUNT, .selected = app->studio_template_idx,
                            .w = ig_pct(100.0f),
                            .on_change = studio_on_template_select, .ud = app,
                        });
                        ig_a11y_set_label(ctx, tsel, "Starter Template");
                        ig_layout_in_t tli = *ig_node_get_layout(ctx, tsel);
                        tli.pad   = ig_pad_xy_rem(0.50f, 0.22f);
                        tli.min_h = ig_rem(2.05f);
                        ig_node_set_layout(ctx, tsel, &tli);
                    }
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_vp_labels, .count = 3u, .active = app->studio_viewport_mode,
                            .a11y_label = "Preview viewport frame",
                        });
                    }
                    IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_vp_labels_compact, .count = 3u, .active = app->studio_viewport_mode,
                            .a11y_label = "Preview viewport frame compact",
                        });
                    }
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_zm_labels, .count = 3u, .active = app->studio_zoom_mode,
                        .a11y_label = "Studio text zoom",
                    });
                    ig_node_t audit_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Run WCAG Audit", .a11y_label = "Run live WCAG audit on preview",
                        .icon = IG_ICON_CHECK, .variant = IG_BTN_TINTED,
                        .on_click = studio_on_audit_click, .ud = app,
                    });
                    {
                        ig_layout_in_t ali = *ig_node_get_layout(ctx, audit_btn);
                        ali.pad   = ig_pad_xy_rem(0.48f, 0.22f);
                        ali.min_h = ig_rem(2.05f);
                        ig_node_set_layout(ctx, audit_btn, &ali);
                    }
                    ig_node_t cmp_btn = IG_BUTTON(&(ig_btn_t){
                        .label = "Compile & Run",
                        .a11y_label = "Compile and run C11 code (Ctrl+Enter)",
                        .icon = IG_ICON_PLAY, .variant = IG_BTN_SOLID,
                        .on_click = studio_on_compile_click, .ud = app,
                    });
                    {
                        ig_layout_in_t cli = *ig_node_get_layout(ctx, cmp_btn);
                        cli.pad   = ig_pad_xy_rem(0.52f, 0.22f);
                        cli.min_h = ig_rem(2.05f);
                        ig_node_set_layout(ctx, cmp_btn, &cli);
                    }
                }
            }

            /* Live Reactive Panes: Split Pane on Desktop >= LG, Vertical Stack on Tablet/Mobile */
            bool init_compact = ig_sig_get_bool(ctx, bprt->compact_sig);
            ig_node_t panes_host = IG_SHOW(bprt->compact_sig,
                                             studio_mount_panes_stacked,
                                             studio_mount_panes_split, bprt);
            bprt->panes_host = panes_host;
            if (!ig_node_is_null(panes_host)) {
                ig_layout_in_t pli = *ig_node_get_layout(ctx, panes_host);
                pli.width       = ig_pct(100.0f);
                pli.height      = init_compact ? ig_auto() : ig_grow(1.0f);
                pli.min_h       = init_compact ? ig_auto() : ig_rem(26.0f);
                pli.flex_grow   = init_compact ? 0.0f : 1.0f;
                pli.flex_shrink = 0.0f;
                ig_node_set_layout(ctx, panes_host, &pli);
            }
        }
    }

    bprt->initial_mounted = true;
    app->studio_root_node = studio_root;
    if (!ig_node_is_null(studio_root)) {
        ig_node_on(ctx, studio_root, IG_EV_KEY_DOWN, true, studio_on_key_capture, app);
    }

    (void)ig_effect_create(ctx, studio_bp_watch_effect, bprt);
    (void)ig_effect_create(ctx, studio_viewport_effect, app);
    (void)ig_effect_create(ctx, studio_zoom_effect, app);

    /* Auto-compile & mount the default template (or current buffer) on first visit! */
    int32_t cur_tmpl = ig_sig_get_i32(ctx, app->studio_template_idx);
    if (cur_tmpl != 3) {
        studio_trigger_compile(ctx, app);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_VIEW_STUDIO_H */
