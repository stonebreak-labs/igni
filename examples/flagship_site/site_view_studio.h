#ifndef IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_studio_templates.h"
#include "site_studio_compiler.h"

/* ==================== Section 6: Real Live In-Browser & Native C11 Studio (#/studio) ==================== */

static void studio_format_wcag_rule(const iui_ctx_t *ctx, const iui_audit_issue_t *iss,
                                    char *out, size_t cap) {
    if (!iss || !out || cap == 0u) return;
    iui_str_buf_t lbl;
    iui_str_buf_init(&lbl, iui_alloc_default());
    (void)iui_a11y_effective_label(ctx, iss->node, &lbl);
    const char *name = iui_str_buf_cstr(&lbl);
    if (!name || !name[0]) name = "preview node";

    const char *rule = iui_audit_code_name(iss->code);
    switch (iss->code) {
        case IUI_AUDIT_CONTRAST_LOW:
            snprintf(out, cap, "- %s (WCAG 1.4.3): \"%s\" has %.2f:1 contrast (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IUI_AUDIT_HIT_TARGET_SMALL:
            snprintf(out, cap, "- %s (WCAG 2.5.8): \"%s\" target is %.0f px (needs >= %.0f px)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        case IUI_AUDIT_NON_TEXT_CONTRAST:
            snprintf(out, cap, "- %s (WCAG 1.4.11): \"%s\" non-text contrast %.2f:1 (needs >= %.1f:1)\n",
                     rule, name, (double)iss->measured, (double)iss->required);
            break;
        default:
            snprintf(out, cap, "- %s: \"%s\" (%s)\n",
                     rule, name, iss->detail[0] ? iss->detail : "check layout & tokens");
            break;
    }
    iui_str_buf_free(&lbl);
}

static void studio_run_preview_audit(iui_ctx_t *ctx, site_app_t *app, bool push_toast) {
    if (!ctx || !app) return;
    (void)iui_layout_solve(ctx, app->win);

    iui_audit_report_t rep;
    iui_audit_report_init(&rep, iui_alloc_default());
    (void)iui_audit_window(ctx, app->win, &rep);

    uint32_t preview_nodes  = site_studio_count_subtree_nodes(ctx, app->studio_preview_root);
    uint64_t lp_now         = iui_layout_stats(ctx).layout_pass_count;
    uint64_t lp_delta       = (lp_now >= app->studio_layout_base) ? (lp_now - app->studio_layout_base) : 0u;
    uint32_t preview_issues = 0u;

    iui_str_buf_t detail_buf;
    iui_str_buf_init(&detail_buf, iui_alloc_default());

    for (uint32_t i = 0u; i < rep.count; i++) {
        if (!site_studio_node_in_subtree(ctx, rep.issues[i].node, app->studio_preview_root)) continue;
        preview_issues++;
        if (preview_issues <= 8u) {
            char line[256];
            studio_format_wcag_rule(ctx, &rep.issues[i], line, sizeof(line));
            iui_str_buf_append_cstr(&detail_buf, line);
        }
    }

    if (preview_issues == 0u) {
        if (preview_nodes == 0u) {
            iui_str_buf_append_cstr(&detail_buf, "No preview widgets mounted yet. Click Compile & Run (Ctrl+Enter).");
        } else {
            iui_str_buf_append_cstr(&detail_buf,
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

    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->studio_audit_badge, badge);
        iui_sig_set_i32(ctx, app->studio_audit_tone,
                        (int32_t)(preview_issues == 0u ? IUI_TONE_SUCCESS : IUI_TONE_DANGER));
        iui_sig_set_str(ctx, app->studio_audit_summary, summary);
        iui_sig_set_str(ctx, app->studio_audit_details, iui_str_buf_cstr(&detail_buf));
    }

    if (push_toast && app->toasts) {
        char tmsg[128];
        snprintf(tmsg, sizeof(tmsg), "WCAG Audit: %s (%u preview nodes checked)", badge, preview_nodes);
        iui_toast_push(app->toasts, tmsg,
                       preview_issues == 0u ? IUI_TONE_SUCCESS : IUI_TONE_WARNING, 2000u);
    }

    iui_str_buf_free(&detail_buf);
    iui_audit_report_free(&rep);
}

/* ==================== Studio Result Handler & Compile Trigger ==================== */

static void studio_on_compile_result(iui_ctx_t *ctx, site_app_t *app, bool ok,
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
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            iui_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IUI_TONE_SUCCESS);
            iui_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            iui_sig_set_i32(ctx, app->studio_diag_tone,
                            (int32_t)(lint_warnings > 0u ? IUI_TONE_WARNING : IUI_TONE_SUCCESS));
            iui_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag
                            : "Clean build \xC2\xB7 0 compiler errors, 0 lint warnings.");
        }
        /* Solve layout once for the freshly mounted preview, then record baseline for 0-layout proof! */
        (void)iui_layout_solve(ctx, app->win);
        app->studio_layout_base = iui_layout_stats(ctx).layout_pass_count;
        studio_run_preview_audit(ctx, app, false);
    } else {
        snprintf(cbadge, sizeof(cbadge), "Build failed (%.0f ms)", compile_ms);
        snprintf(dbadge, sizeof(dbadge), "Compiler error");
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            iui_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IUI_TONE_DANGER);
            iui_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            iui_sig_set_i32(ctx, app->studio_diag_tone, (int32_t)IUI_TONE_DANGER);
            iui_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag : "Compilation failed.");
        }
    }
}

static void studio_trigger_compile(iui_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app || !iui_doc_is_alive(ctx, app->studio_doc)) return;
    if (!iui_node_is_alive(ctx, app->studio_preview_root)) return;

    iui_str_buf_t src;
    iui_str_buf_init(&src, iui_alloc_default());
    if (!iui_doc_get_text(ctx, app->studio_doc, &src)) {
        iui_str_buf_free(&src);
        return;
    }

#ifdef __wasm__
    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->studio_compile_badge, "Compiling in WASM...");
        iui_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IUI_TONE_ACCENT);
    }
#endif

    site_studio_compile_and_mount(ctx, app, app->studio_host_scope, app->studio_preview_root,
                                  iui_str_buf_cstr(&src), src.len,
                                  studio_on_compile_result, NULL);
    iui_str_buf_free(&src);
}

/* ==================== Studio UI Callbacks & Reactive Effects ==================== */

static void studio_load_template(iui_ctx_t *ctx, site_app_t *app, uint32_t idx, bool auto_compile) {
    if (!ctx || !app) return;
    if (idx >= SITE_STUDIO_TEMPLATE_COUNT) idx = 0u;
    const site_studio_template_t *t = site_get_studio_template(idx);
    if (!t) return;

    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->studio_template_idx, (int32_t)idx);
        if (iui_doc_is_alive(ctx, app->studio_doc)) {
            iui_doc_set_text(ctx, app->studio_doc, t->source, strlen(t->source));
            iui_doc_set_cursor(ctx, app->studio_doc, 0u, false);
        }
    }
    if (iui_node_is_alive(ctx, app->studio_editor_node)) {
        iui_node_set_scroll(ctx, app->studio_editor_node, 0.0f, 0.0f);
    }

    if (auto_compile && idx != 3u) {
        studio_trigger_compile(ctx, app);
    } else if (idx == 3u) {
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->studio_diag_badge, "Ready to build");
            iui_sig_set_i32(ctx, app->studio_diag_tone, (int32_t)IUI_TONE_WARNING);
            iui_sig_set_str(ctx, app->studio_diag_text,
                "Loaded Intentional WCAG Bug template. Click 'Compile & Run' (Ctrl+Enter), then 'Run WCAG Audit' to watch the auditor catch the contrast and hit-target violations live.");
        }
    }
}

static void studio_on_template_select(iui_ctx_t *ctx, int32_t idx, void *ud) {
    studio_load_template(ctx, (site_app_t *)ud, (uint32_t)(idx >= 0 ? idx : 0), true);
}

static void studio_on_compile_click(iui_ev_t *ev, void *ud) {
    studio_trigger_compile(ev->ctx, (site_app_t *)ud);
}

static void studio_on_audit_click(iui_ev_t *ev, void *ud) {
    studio_run_preview_audit(ev->ctx, (site_app_t *)ud, true);
}

static void studio_on_reset_template(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ev->ctx, app->studio_template_idx);
    studio_load_template(ev->ctx, app, (uint32_t)(idx >= 0 ? idx : 0), idx != 3);
    if (app->toasts) iui_toast_push(app->toasts, "Restored starter template source", IUI_TONE_ACCENT, 1400u);
}

static void studio_on_copy_source(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!iui_doc_is_alive(ev->ctx, app->studio_doc)) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ev->ctx, app->studio_doc, &tmp)) {
        iui_clipboard_set(ev->ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied studio.c to clipboard", IUI_TONE_SUCCESS, 1500u);
    }
    iui_str_buf_free(&tmp);
}

static void studio_on_key_capture(iui_ev_t *ev, void *ud) {
    if ((ev->mods & IUI_MOD_CTRL) != 0u && ev->key == IUI_KEY_ENTER) {
        ev->stop_propagation = true;
        ev->prevent_default  = true;
        studio_trigger_compile(ev->ctx, (site_app_t *)ud);
    }
}

static void studio_viewport_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t mode = iui_sig_get_i32(ctx, app->studio_viewport_mode);
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!iui_node_is_alive(ctx, app->studio_preview_frame)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;
    float scope_w = 0.0f;
    iui_layout_in_t li = *iui_node_get_layout(ctx, app->studio_preview_frame);
    li.width         = iui_pct(100.0f);
    li.clip_overflow = true;
    if (mode == 1)      { li.max_w = iui_rem(42.5f); scope_w = 42.5f * rem_px; } /* ~640px Tablet frame */
    else if (mode == 2) { li.max_w = iui_rem(20.6f); scope_w = 20.6f * rem_px; } /* ~310px Narrow mobile frame */
    else                { li.max_w = iui_auto();     scope_w = 0.0f;           } /* Full available preview width */
    iui_node_set_layout(ctx, app->studio_preview_frame, &li);
    iui_node_set_bp_scope_width(ctx, app->studio_preview_frame, scope_w);
    iui_style_t fst = *iui_node_get_style(ctx, app->studio_preview_frame);
    fst.border_w   = (mode > 0) ? 1.0f : 0.0f;
    fst.border_tok = (mode > 0) ? IUI_TOK_BORDER_SUBTLE : IUI_TOK_NONE;
    iui_node_set_style(ctx, app->studio_preview_frame, &fst);
}

static void studio_zoom_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t zm = iui_sig_get_i32(ctx, app->studio_zoom_mode);
    if (app->studio_syncing_zoom) return;
    static const float k_zooms[3] = { 1.0f, 1.50f, 2.0f };
    if (zm < 0 || zm >= 3) zm = 0;
    const iui_theme_t *th = iui_ctx_theme(ctx);
    if (th && fabsf(th->zoom - k_zooms[zm]) > 0.02f) {
        app->studio_syncing_zoom = true;
        iui_theme_set_zoom(ctx, k_zooms[zm]);
        app->studio_syncing_zoom = false;
    }
    if (iui_node_is_alive(ctx, app->studio_split_node)) {
        iui_layout_in_t hli = *iui_node_get_layout(ctx, app->studio_split_node);
        hli.height = (zm > 0) ? iui_rem(26.0f) : iui_grow(1.0f);
        iui_node_set_layout(ctx, app->studio_split_node, &hli);
    }
    /* Keep focused Zoom control scrolled cleanly into view after a 150%/200% reflow */
    if (iui_node_is_alive(ctx, app->studio_root_node)) {
        (void)iui_layout_solve(ctx, app->win);
        iui_node_t foc = iui_focus_get(ctx);
        if (iui_node_is_alive(ctx, foc)) {
            iui_rect_t sr = iui_node_rect(ctx, app->studio_root_node);
            iui_rect_t fr = iui_node_rect(ctx, foc);
            const iui_layout_out_t *so = iui_node_get_rect_out(ctx, app->studio_root_node);
            if (so && fr.y + fr.h > sr.y + sr.h - 4.0f) {
                float dy = (fr.y + fr.h) - (sr.y + sr.h) + 16.0f;
                iui_node_set_scroll(ctx, app->studio_root_node, so->scroll_x, so->scroll_y + dy);
            } else if (so && fr.y < sr.y + 4.0f) {
                float dy = (sr.y + 8.0f) - fr.y;
                float ny = so->scroll_y - dy;
                if (ny < 0.0f) ny = 0.0f;
                iui_node_set_scroll(ctx, app->studio_root_node, so->scroll_x, ny);
            }
        }
    }
}

static void studio_unmount_cleanup(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    site_studio_detach_target(app->ctx, app, app->studio_preview_root);
    /* Restore pre-Studio zoom cleanly so navigating away doesn't leave 200% zoom stuck */
    if (app->studio_prev_zoom > 0.5f) {
        const iui_theme_t *th = iui_ctx_theme(app->ctx);
        if (th && fabsf(th->zoom - app->studio_prev_zoom) > 0.02f) {
            iui_theme_set_zoom(app->ctx, app->studio_prev_zoom);
        }
    }
    app->studio_root_node     = IUI_NODE_NULL;
    app->studio_split_node    = IUI_NODE_NULL;
    app->studio_preview_frame = IUI_NODE_NULL;
    app->studio_preview_root  = IUI_NODE_NULL;
    app->studio_editor_node   = IUI_NODE_NULL;
    app->studio_host_scope    = IUI_SCOPE_NULL;
}

/* ==================== Shared Left & Right Pane Builders ==================== */

static void studio_mount_editor_pane(iui_ctx_t *ctx, site_app_t *app, bool compact) {
    iui_ctx_t *_iui_ctx = ctx;
    IUI_BOX(&(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .fill = !compact, .w = iui_pct(100.0f),
                    .gap = iui_px(0.0f), .pad = iui_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                    .inner_rim = 0.145f,
                    .backdrop_blur = 20.0f },
    }) {
        /* Editor Pane Header (Warm Amber indicator + hairline divider) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_px(0.0f), .w = iui_pct(100.0f), .no_shrink = true },
        }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                  .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f),
                                  .pad = iui_pad_xy_rem(0.85f, 0.42f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(0.44f), .h = iui_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.25f },
                    }) {}
                    IUI_TEXT("studio.c (ISO C11)", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .wrap = true });
                    IUI_BADGE(&(iui_badge_t){ .label_sig = app->studio_compile_badge, .tone_sig = app->studio_compile_tone });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.25f), .wrap = true }) {
                    iui_node_t rbtn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Reset Template", .variant = IUI_BTN_GHOST,
                        .on_click = studio_on_reset_template, .ud = app,
                    });
                    {
                        iui_layout_in_t li = *iui_node_get_layout(ctx, rbtn);
                        li.pad   = iui_pad_xy_rem(0.50f, 0.22f);
                        li.min_h = iui_rem(2.05f);
                        iui_node_set_layout(ctx, rbtn, &li);
                    }
                    iui_node_t cbtn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Copy C11", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST,
                        .on_click = studio_on_copy_source, .ud = app,
                    });
                    {
                        iui_layout_in_t li = *iui_node_get_layout(ctx, cbtn);
                        li.pad   = iui_pad_xy_rem(0.50f, 0.22f);
                        li.min_h = iui_rem(2.05f);
                        iui_node_set_layout(ctx, cbtn, &li);
                    }
                }
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Syntax-Highlighted Editable C11 Code Editor (seamless edge-to-edge obsidian well) */
        app->studio_editor_node = IUI_CODE_EDITOR(&(iui_editor_t){
            .doc          = app->studio_doc,
            .lang         = IUI_LANG_C11,
            .line_numbers = true,
            .fill         = !compact,
            .w            = iui_pct(100.0f),
            .h            = compact ? iui_rem(16.0f) : iui_grow(1.0f),
            .a11y_label   = "Studio C11 code editor",
        });
        if (!iui_node_is_null(app->studio_editor_node)) {
            iui_style_t est = *iui_node_get_style(ctx, app->studio_editor_node);
            est.radius = iui_radii_all(0.0f);
            iui_node_set_style(ctx, app->studio_editor_node, &est);
            if (!compact) {
                iui_layout_in_t eli = *iui_node_get_layout(ctx, app->studio_editor_node);
                eli.min_h = iui_rem(12.0f);
                eli.flex_shrink = 0.0f;
                iui_node_set_layout(ctx, app->studio_editor_node, &eli);
            }
        }

        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {}

        /* Inline Compiler & Lint Diagnostics Strip (seamless bottom bar, zero nested box border) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .gap = iui_rem(0.30f),
                        .pad = iui_pad_xy_rem(0.85f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f },
        }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                  .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("Compiler & Lint", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
                IUI_BADGE(&(iui_badge_t){
                    .label_sig = app->studio_diag_badge, .tone_sig = app->studio_diag_tone,
                });
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                            .min_h = iui_rem(3.8f), .max_h = iui_rem(10.0f),
                            .scroll_y = true, .auto_gutter = true },
            }) {
                IUI_TEXT_BIND(app->studio_diag_text, &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY,
                    .monospace = true, .wrap = true, .selectable = true,
                });
            }
        }
    }
}

static void studio_mount_preview_pane(iui_ctx_t *ctx, site_app_t *app, bool compact) {
    iui_ctx_t *_iui_ctx = ctx;
    IUI_BOX(&(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .fill = !compact, .w = iui_pct(100.0f),
                    .gap = iui_px(0.0f), .pad = iui_pad_rem(0.0f),
                    .clip_overflow = true, .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.75f, .elev = IUI_ELEV_2,
                    .inner_rim = 0.145f,
                    .backdrop_blur = 20.0f },
    }) {
        /* Preview Stage Header (Electric Cyan live dot + hairline divider) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_px(0.0f), .w = iui_pct(100.0f), .no_shrink = true },
        }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                                  .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f),
                                  .pad = iui_pad_xy_rem(0.85f, 0.48f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.42f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(0.44f), .h = iui_rem(0.44f), .no_shrink = true },
                        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                    }) {}
                    IUI_TEXT("Live Preview", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .wrap = true });
                }
#ifdef __wasm__
                IUI_BADGE(&(iui_badge_t){ .text = "Browser WASM \xC2\xB7 144 Hz", .tone = IUI_TONE_ACCENT });
#else
                IUI_BADGE(&(iui_badge_t){ .text = "Native .so \xC2\xB7 144 Hz", .tone = IUI_TONE_ACCENT });
#endif
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
            }) {}
        }

        /* Scrollable Centered Stage Area holding the Portal-Contained Preview Frame (clean stepped obsidian well) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                        .w = iui_pct(100.0f),
                        .h = compact ? iui_auto() : iui_grow(1.0f),
                        .min_h = iui_rem(8.0f),
                        .pad = iui_pad_rem(0.95f),
                        .scroll_y = !compact, .auto_gutter = !compact },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_NONE,
                        .border_w = 0.0f },
        }) {
            app->studio_preview_frame = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                            .pad = iui_pad_rem(0.25f), .gap = iui_rem(0.50f),
                            .clip_overflow = true, .portal_root = true },
                .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.50f },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Compiled C11 preview stage",
            });
            iui_node_set_portal_root(ctx, app->studio_preview_frame, true);
            app->studio_preview_root = app->studio_preview_frame;
        }

        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_px(1.0f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_BORDER_SUBTLE },
        }) {}

        /* Live WCAG & Cost Scorecard (seamless bottom strip, zero nested box border) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .gap = iui_rem(0.30f),
                        .pad = iui_pad_xy_rem(0.85f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_NONE, .border_tok = IUI_TOK_NONE, .border_w = 0.0f },
        }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_x = IUI_SPACE_BETWEEN,
                                  .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_TEXT("WCAG 2.2 AA", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IUI_BADGE(&(iui_badge_t){
                        .label_sig = app->studio_audit_badge, .tone_sig = app->studio_audit_tone,
                    });
                }
                IUI_TEXT_BIND(app->studio_audit_summary, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                    .monospace = true, .wrap = true,
                });
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                            .max_h = iui_rem(7.5f), .scroll_y = true, .auto_gutter = true },
            }) {
                IUI_TEXT_BIND(app->studio_audit_details, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                    .wrap = true, .selectable = true,
                });
            }
        }
    }
}

/* ==================== Studio Section Mount (Live Reactive Split <-> Stacked) ==================== */

typedef struct {
    site_app_t *app;
    iui_node_t  root;
    iui_node_t  panes_host;
    iui_sig_t   compact_sig;
    bool        initial_mounted;
} studio_bp_rt_t;

static bool studio_should_stack(iui_ctx_t *ctx, site_app_t *app, iui_node_t host) {
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    iui_bp_t bp = iui_node_is_alive(ctx, host)
                ? iui_node_breakpoint(ctx, host)
                : iui_breakpoint(tok, win_w);
    return (bp < IUI_BP_LG) || (win_h < iui_rem_px(tok, 38.0f));
}

static void studio_mount_panes_stacked(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    app->studio_split_node = IUI_NODE_NULL;
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
            studio_mount_editor_pane(ctx, app, true);
            studio_mount_preview_pane(ctx, app, true);
        }
    }
    if (rt->initial_mounted) {
        int32_t cur_tmpl = iui_sig_get_i32(ctx, app->studio_template_idx);
        if (cur_tmpl != 3) studio_trigger_compile(ctx, app);
    }
}

static void studio_mount_panes_split(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    site_app_t *app = rt->app;
    IUI_MOUNT(ctx, parent) {
        iui_split_nodes_t hsp = iui_build_split_pane(ctx, &(iui_split_pane_t){
            .vertical = false, .ratio = app->studio_h_split,
            .default_ratio = 0.50f, .min_ratio = 0.32f, .max_ratio = 0.68f,
            .fill = true, .w = iui_pct(100.0f), .a11y_label = "Studio editor preview split",
        });
        app->studio_split_node = hsp.container;
        if (!iui_node_is_null(hsp.container)) {
            iui_layout_in_t hli = *iui_node_get_layout(ctx, hsp.container);
            hli.min_h = iui_rem(26.0f);
            hli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, hsp.container, &hli);
        }
        IUI_INTO(hsp.pane_a) {
            studio_mount_editor_pane(ctx, app, false);
        }
        IUI_INTO(hsp.pane_b) {
            studio_mount_preview_pane(ctx, app, false);
        }
    }
    if (rt->initial_mounted) {
        int32_t cur_tmpl = iui_sig_get_i32(ctx, app->studio_template_idx);
        if (cur_tmpl != 3) studio_trigger_compile(ctx, app);
    }
}

static void studio_bp_watch_effect(iui_ctx_t *ctx, void *ud) {
    studio_bp_rt_t *rt = (studio_bp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool want = studio_should_stack(ctx, rt->app, rt->root);
    if (iui_node_is_alive(ctx, rt->panes_host)) {
        iui_layout_in_t pli = *iui_node_get_layout(ctx, rt->panes_host);
        iui_len_t want_h     = want ? iui_auto() : iui_grow(1.0f);
        iui_len_t want_min_h = want ? iui_auto() : iui_rem(26.0f);
        float want_fg        = want ? 0.0f : 1.0f;
        float want_fs        = 0.0f;
        if (pli.height.unit != want_h.unit || pli.min_h.unit != want_min_h.unit ||
            pli.flex_grow != want_fg || pli.flex_shrink != want_fs) {
            pli.width       = iui_pct(100.0f);
            pli.height      = want_h;
            pli.min_h       = want_min_h;
            pli.flex_grow   = want_fg;
            pli.flex_shrink = want_fs;
            iui_node_set_layout(ctx, rt->panes_host, &pli);
        }
    }
    if (want != iui_sig_get_bool(ctx, rt->compact_sig)) {
        IUI_UNTRACK(ctx) {
            iui_sig_set_bool(ctx, rt->compact_sig, want);
        }
    }
}

static void studio_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const iui_theme_t *th = iui_ctx_theme(ctx);

    app->studio_host_scope = iui_scope_current(ctx);
    app->studio_prev_zoom  = th ? th->zoom : 1.0f;
    app->studio_syncing_zoom = true;
    iui_sig_set_i32(ctx, app->studio_zoom_mode, 0);
    app->studio_syncing_zoom = false;

    iui_on_cleanup(ctx, studio_unmount_cleanup, app);

    studio_bp_rt_t *bprt = (studio_bp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(studio_bp_rt_t));
    if (!bprt) return;
    bprt->app         = app;
    bprt->compact_sig = iui_sig_bool(ctx, studio_should_stack(ctx, app, parent));

    static const char *const k_tmpl_opts[SITE_STUDIO_TEMPLATE_COUNT] = {
        "Counter & Signals",
        "Settings Card",
        "Vector & Card",
        "WCAG Bug Demo",
    };
    static const char *const k_vp_labels_compact[3] = { "Full", "640px", "310px" };
    static const char *const k_vp_labels[3] = { "Full", "Tablet (640px)", "Narrow (310px)" };
    static const char *const k_zm_labels[3] = { "100%", "150%", "200%" };

    iui_node_t studio_root = IUI_NODE_NULL;

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true,
                        .pad = iui_pad_xy_rem(0.75f, 0.42f), .gap = iui_rem(0.42f),
                        .scroll_y = true, .auto_gutter = true },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite C11 Studio",
        }) {
            studio_root = iui_builder_parent(ctx);
            bprt->root  = studio_root;

            /* Consolidated Razor-Lean Single-Row Workspace HUD Bar (1:1 gpui_studio.png) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.30f),
                            .pad = iui_pad_xy_rem(0.55f, 0.36f), .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_NONE,
                            .border_w = 0.0f, .radius_rem = 0.70f, .elev = IUI_ELEV_1,
                            .inner_rim = 0.145f,
                            .backdrop_blur = 20.0f },
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.00f, .fg_tok = IUI_TOK_ACCENT_FG });
                    {
                        iui_node_t sh1 = IUI_TEXT("Ignite Studio", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .no_shrink = true });
                        iui_a11y_set_role(ctx, sh1, IUI_A11Y_ROLE_HEADING);
                        iui_a11y_set_heading_level(ctx, sh1, 1u);
                    }
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(12.6f), .max_w = iui_pct(100.0f) },
                    }) {
                        iui_node_t tsel = IUI_SELECT(&(iui_select_t){
                            .label = NULL, .options = k_tmpl_opts,
                            .count = SITE_STUDIO_TEMPLATE_COUNT, .selected = app->studio_template_idx,
                            .w = iui_pct(100.0f),
                            .on_change = studio_on_template_select, .ud = app,
                        });
                        iui_a11y_set_label(ctx, tsel, "Starter Template");
                        iui_layout_in_t tli = *iui_node_get_layout(ctx, tsel);
                        tli.pad   = iui_pad_xy_rem(0.50f, 0.22f);
                        tli.min_h = iui_rem(2.05f);
                        iui_node_set_layout(ctx, tsel, &tli);
                    }
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BOX(&(iui_box_t){ .layout = { .show_from_bp = IUI_FROM_BP(IUI_BP_MD) } }) {
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_vp_labels, .count = 3u, .active = app->studio_viewport_mode,
                            .a11y_label = "Preview viewport frame",
                        });
                    }
                    IUI_BOX(&(iui_box_t){ .layout = { .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) } }) {
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_vp_labels_compact, .count = 3u, .active = app->studio_viewport_mode,
                            .a11y_label = "Preview viewport frame compact",
                        });
                    }
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_zm_labels, .count = 3u, .active = app->studio_zoom_mode,
                        .a11y_label = "Studio text zoom",
                    });
                    iui_node_t audit_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Run WCAG Audit", .a11y_label = "Run live WCAG audit on preview",
                        .icon = IUI_ICON_CHECK, .variant = IUI_BTN_TINTED,
                        .on_click = studio_on_audit_click, .ud = app,
                    });
                    {
                        iui_layout_in_t ali = *iui_node_get_layout(ctx, audit_btn);
                        ali.pad   = iui_pad_xy_rem(0.48f, 0.22f);
                        ali.min_h = iui_rem(2.05f);
                        iui_node_set_layout(ctx, audit_btn, &ali);
                    }
                    iui_node_t cmp_btn = IUI_BUTTON(&(iui_btn_t){
                        .label = "Compile & Run",
                        .a11y_label = "Compile and run C11 code (Ctrl+Enter)",
                        .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SOLID,
                        .on_click = studio_on_compile_click, .ud = app,
                    });
                    {
                        iui_layout_in_t cli = *iui_node_get_layout(ctx, cmp_btn);
                        cli.pad   = iui_pad_xy_rem(0.52f, 0.22f);
                        cli.min_h = iui_rem(2.05f);
                        iui_node_set_layout(ctx, cmp_btn, &cli);
                    }
                }
            }

            /* Live Reactive Panes: Split Pane on Desktop >= LG, Vertical Stack on Tablet/Mobile */
            bool init_compact = iui_sig_get_bool(ctx, bprt->compact_sig);
            iui_node_t panes_host = IUI_SHOW(bprt->compact_sig,
                                             studio_mount_panes_stacked,
                                             studio_mount_panes_split, bprt);
            bprt->panes_host = panes_host;
            if (!iui_node_is_null(panes_host)) {
                iui_layout_in_t pli = *iui_node_get_layout(ctx, panes_host);
                pli.width       = iui_pct(100.0f);
                pli.height      = init_compact ? iui_auto() : iui_grow(1.0f);
                pli.min_h       = init_compact ? iui_auto() : iui_rem(26.0f);
                pli.flex_grow   = init_compact ? 0.0f : 1.0f;
                pli.flex_shrink = 0.0f;
                iui_node_set_layout(ctx, panes_host, &pli);
            }
        }
    }

    bprt->initial_mounted = true;
    app->studio_root_node = studio_root;
    if (!iui_node_is_null(studio_root)) {
        iui_node_on(ctx, studio_root, IUI_EV_KEY_DOWN, true, studio_on_key_capture, app);
    }

    (void)iui_effect_create(ctx, studio_bp_watch_effect, bprt);
    (void)iui_effect_create(ctx, studio_viewport_effect, app);
    (void)iui_effect_create(ctx, studio_zoom_effect, app);

    /* Auto-compile & mount the default template (or current buffer) on first visit! */
    int32_t cur_tmpl = iui_sig_get_i32(ctx, app->studio_template_idx);
    if (cur_tmpl != 3) {
        studio_trigger_compile(ctx, app);
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H */
