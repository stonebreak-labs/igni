#ifndef IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H
#define IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H

#include "site_state.h"
#include "site_studio_templates.h"
#include "site_studio_compiler.h"

/* ==================== Section 6: Real Live In-Browser & Native C11 Studio (#/studio) ==================== */

static uint32_t studio_count_subtree_nodes(const iui_ctx_t *ctx, iui_node_t root) {
    if (!ctx || !iui_node_is_alive(ctx, root)) return 0u;
    uint32_t total = 0u;
    iui_node_t c = iui_node_first_child(ctx, root);
    while (!iui_node_is_null(c)) {
        total += 1u + studio_count_subtree_nodes(ctx, c);
        c = iui_node_next_sibling(ctx, c);
    }
    return total;
}

static bool studio_node_is_in_preview(const iui_ctx_t *ctx, iui_node_t node, iui_node_t preview_root) {
    if (!ctx || !iui_node_is_alive(ctx, node) || !iui_node_is_alive(ctx, preview_root)) return false;
    iui_node_t cur = node;
    for (uint32_t depth = 0u; depth < 128u && !iui_node_is_null(cur); depth++) {
        if (iui_node_eq(cur, preview_root)) return true;
        cur = iui_node_parent(ctx, cur);
    }
    return false;
}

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

    uint32_t preview_nodes  = studio_count_subtree_nodes(ctx, app->studio_preview_root);
    uint64_t lp_now         = iui_layout_stats(ctx).layout_pass_count;
    uint64_t lp_delta       = (lp_now >= app->studio_layout_base) ? (lp_now - app->studio_layout_base) : 0u;
    uint32_t preview_issues = 0u;

    iui_str_buf_t detail_buf;
    iui_str_buf_init(&detail_buf, iui_alloc_default());

    for (uint32_t i = 0u; i < rep.count; i++) {
        if (!studio_node_is_in_preview(ctx, rep.issues[i].node, app->studio_preview_root)) continue;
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
        snprintf(badge, sizeof(badge), "PASS - 0 issues");
    } else {
        snprintf(badge, sizeof(badge), "FAIL - %u %s", preview_issues, preview_issues == 1u ? "issue" : "issues");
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

/* ==================== Isolated Guest Scope Lifecycle (100% Leak- & UAF-Free) ==================== */

static void studio_dispose_guest_preview(iui_ctx_t *ctx, site_app_t *app) {
    if (!ctx || !app) return;
    if (app->studio_scope_pushed) {
        iui_scope_pop(ctx);
        app->studio_scope_pushed = false;
    }
    /* Step 1: Dispose isolated guest scope FIRST so all guest cleanup callbacks run safely */
    if (iui_scope_is_alive(ctx, app->studio_preview_scope)) {
        iui_scope_dispose(ctx, app->studio_preview_scope);
    }
    app->studio_preview_scope = IUI_SCOPE_NULL;

    /* Destroy any stray direct children left inside preview_root */
    if (iui_node_is_alive(ctx, app->studio_preview_root)) {
        iui_node_t ch = iui_node_first_child(ctx, app->studio_preview_root);
        while (!iui_node_is_null(ch)) {
            iui_node_t nxt = iui_node_next_sibling(ctx, ch);
            iui_node_destroy(ctx, ch);
            ch = nxt;
        }
    }

#ifndef __wasm__
    /* Step 2: dlclose previous .so strictly AFTER guest scope disposal */
    if (app->studio_dl_handle) {
        dlclose(app->studio_dl_handle);
        app->studio_dl_handle = NULL;
    }
#endif
}

static void studio_apply_compile_result(iui_ctx_t *ctx, site_app_t *app, bool ok,
                                        double compile_ms, uint32_t bin_bytes,
                                        uint32_t lint_warnings, const char *diag) {
    if (!ctx || !app) return;
    char cbadge[64], dbadge[64];
    double kb = (double)bin_bytes / 1024.0;

    if (ok) {
        snprintf(cbadge, sizeof(cbadge), "%.0f ms - %.1f KB", compile_ms, kb);
        if (lint_warnings > 0u) {
            snprintf(dbadge, sizeof(dbadge), "0 err - %u lint", lint_warnings);
        } else {
            snprintf(dbadge, sizeof(dbadge), "0 err - 0 lint");
        }
        IUI_BATCH(ctx) {
            iui_sig_set_str(ctx, app->studio_compile_badge, cbadge);
            iui_sig_set_i32(ctx, app->studio_compile_tone, (int32_t)IUI_TONE_SUCCESS);
            iui_sig_set_str(ctx, app->studio_diag_badge, dbadge);
            iui_sig_set_i32(ctx, app->studio_diag_tone,
                            (int32_t)(lint_warnings > 0u ? IUI_TONE_WARNING : IUI_TONE_SUCCESS));
            iui_sig_set_str(ctx, app->studio_diag_text,
                            (diag && diag[0]) ? diag
                            : "Clean build - 0 compiler errors, 0 lint warnings.");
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

#ifdef __wasm__

static uint32_t studio_wasm_get_preview_root(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx || !iui_node_is_alive(app->ctx, app->studio_preview_root)) return 0u;
    return app->studio_preview_root.raw;
}

static uint32_t studio_wasm_prepare_remount(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx || !iui_node_is_alive(app->ctx, app->studio_preview_root)) return 0u;
    studio_dispose_guest_preview(app->ctx, app);

    iui_scope_t parent_sc = iui_scope_is_alive(app->ctx, app->studio_host_scope)
                          ? app->studio_host_scope : iui_scope_current(app->ctx);
    app->studio_preview_scope = iui_scope_create(app->ctx, parent_sc);
    iui_scope_push(app->ctx, app->studio_preview_scope);
    app->studio_scope_pushed = true;
    return app->studio_preview_root.raw;
}

static void studio_wasm_finish_remount(int ok, float compile_ms, uint32_t wasm_bytes,
                                       const char *diag, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    if (app->studio_scope_pushed) {
        iui_scope_pop(app->ctx);
        app->studio_scope_pushed = false;
    }
    if (!ok && iui_scope_is_alive(app->ctx, app->studio_preview_scope) &&
        studio_count_subtree_nodes(app->ctx, app->studio_preview_root) == 0u) {
        /* If studio_mount trapped mid-mount, dispose any partial signals cleanly */
        studio_dispose_guest_preview(app->ctx, app);
    }
    studio_apply_compile_result(app->ctx, app, ok != 0, (double)compile_ms, wasm_bytes, 0u, diag);
}

#endif /* __wasm__ */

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
    iui_wasm_studio_compile_run(iui_str_buf_cstr(&src), (uint32_t)src.len);
#else
    app->studio_compile_gen++;
    site_studio_native_res_t res = site_studio_compile_native(
        iui_str_buf_cstr(&src), src.len, app->studio_compile_gen);

    if (!res.ok) {
        studio_apply_compile_result(ctx, app, false, res.compile_ms, 0u,
                                    res.lint_warnings, res.diagnostics);
    } else {
        studio_dispose_guest_preview(ctx, app);
        app->studio_dl_handle = res.dl_handle;

        iui_scope_t parent_sc = iui_scope_is_alive(ctx, app->studio_host_scope)
                              ? app->studio_host_scope : iui_scope_current(ctx);
        app->studio_preview_scope = iui_scope_create(ctx, parent_sc);
        iui_scope_push(ctx, app->studio_preview_scope);
        res.mount_fn(ctx, app->studio_preview_root);
        iui_scope_pop(ctx);

        studio_apply_compile_result(ctx, app, true, res.compile_ms, res.binary_bytes,
                                    res.lint_warnings, res.diagnostics);
    }
#endif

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
    if (!iui_node_is_alive(ctx, app->studio_preview_frame)) return;
    iui_layout_in_t li = *iui_node_get_layout(ctx, app->studio_preview_frame);
    li.width = iui_pct(100.0f);
    if (mode == 1)      li.max_w = iui_rem(42.5f); /* ~640px Tablet frame */
    else if (mode == 2) li.max_w = iui_rem(20.6f); /* ~310px Narrow mobile frame */
    else                li.max_w = iui_auto();     /* Full available preview width */
    iui_node_set_layout(ctx, app->studio_preview_frame, &li);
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
#ifdef __wasm__
    iui_wasm_studio_register(NULL);
#endif
    studio_dispose_guest_preview(app->ctx, app);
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
                    .gap = iui_rem(0.45f), .pad = iui_pad_rem(0.65f),
                    .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.60f },
    }) {
        /* Editor Pane Header */
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                              .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                IUI_ICON(IUI_ICON_CODE, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG });
                IUI_TEXT("studio.c (ISO C11)", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true }) {
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Reset Template", .variant = IUI_BTN_GHOST,
                    .on_click = studio_on_reset_template, .ud = app,
                });
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Copy C11", .icon = IUI_ICON_COPY, .variant = IUI_BTN_GHOST,
                    .on_click = studio_on_copy_source, .ud = app,
                });
            }
        }

        /* Syntax-Highlighted Editable C11 Code Editor */
        app->studio_editor_node = IUI_CODE_EDITOR(&(iui_editor_t){
            .doc          = app->studio_doc,
            .lang         = IUI_LANG_C11,
            .line_numbers = true,
            .fill         = !compact,
            .w            = iui_pct(100.0f),
            .h            = compact ? iui_rem(16.0f) : iui_grow(1.0f),
            .a11y_label   = "Studio C11 code editor",
        });
        if (!compact && !iui_node_is_null(app->studio_editor_node)) {
            iui_layout_in_t eli = *iui_node_get_layout(ctx, app->studio_editor_node);
            eli.min_h = iui_rem(12.0f);
            eli.flex_shrink = 0.0f;
            iui_node_set_layout(ctx, app->studio_editor_node, &eli);
        }

        /* Inline Compiler & Lint Diagnostics Box */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .gap = iui_rem(0.35f),
                        .pad = iui_pad_xy_rem(0.70f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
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
                            .max_h = iui_rem(7.0f), .scroll_y = true, .auto_gutter = true },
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
                    .gap = iui_rem(0.50f), .pad = iui_pad_rem(0.65f),
                    .scroll_y = !compact, .auto_gutter = !compact },
        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                    .border_w = 1.0f, .radius_rem = 0.60f },
    }) {
        /* Preview Stage Header */
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_SPACE_BETWEEN,
                              .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG });
                IUI_TEXT("Live Preview", &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
            }
#ifdef __wasm__
            IUI_BADGE(&(iui_badge_t){ .text = "Browser WASM - 144 Hz", .tone = IUI_TONE_ACCENT });
#else
            IUI_BADGE(&(iui_badge_t){ .text = "Native .so - 144 Hz", .tone = IUI_TONE_ACCENT });
#endif
        }

        /* Scrollable Centered Stage Area holding the Resizable Bordered Preview Frame */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                        .w = iui_pct(100.0f),
                        .h = compact ? iui_auto() : iui_grow(1.0f),
                        .min_h = iui_rem(8.0f),
                        .pad = iui_pad_rem(0.75f),
                        .scroll_y = !compact, .auto_gutter = !compact },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
        }) {
            app->studio_preview_frame = iui_build_box(ctx, &(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                            .pad = iui_pad_rem(0.65f), .gap = iui_rem(0.50f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_STRONG,
                            .border_w = 1.0f, .radius_rem = 0.55f },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Compiled C11 preview stage",
            });
            app->studio_preview_root = app->studio_preview_frame;
        }

        /* Live WCAG & Cost Scorecard */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f), .gap = iui_rem(0.35f),
                        .pad = iui_pad_xy_rem(0.75f, 0.55f), .no_shrink = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.45f },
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

/* ==================== Studio Section Mount ==================== */

static void studio_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    iui_bp_t bp = iui_breakpoint(tok, win_w);
    bool compact = (bp < IUI_BP_LG) || (win_h < iui_rem_px(tok, 40.0f));

    app->studio_host_scope = iui_scope_current(ctx);
    app->studio_prev_zoom  = th ? th->zoom : 1.0f;
    app->studio_syncing_zoom = true;
    iui_sig_set_i32(ctx, app->studio_zoom_mode, 0);
    app->studio_syncing_zoom = false;

    iui_on_cleanup(ctx, studio_unmount_cleanup, app);

#ifdef __wasm__
    {
        iui_wasm_studio_hooks_t hooks = {
            .on_prepare_remount   = studio_wasm_prepare_remount,
            .on_finish_remount    = studio_wasm_finish_remount,
            .get_preview_root_raw = studio_wasm_get_preview_root,
            .ud                   = app,
        };
        iui_wasm_studio_register(&hooks);
    }
#endif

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
        if (compact) {
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = iui_pad_trbl_rem(0.75f, 1.05f, 1.25f, 0.75f),
            }) {
                studio_root = iui_builder_parent(ctx);
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.75f), .w = iui_pct(100.0f) }) {
                    /* Orientation Header */
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.40f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_x = IUI_SPACE_BETWEEN,
                                              .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                                IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.15f, .fg_tok = IUI_TOK_ACCENT_FG });
                                {
                                    iui_node_t sh1 = IUI_TEXT("Ignite Studio", &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY });
                                    iui_a11y_set_role(ctx, sh1, IUI_A11Y_ROLE_HEADING);
                                    iui_a11y_set_heading_level(ctx, sh1, 1u);
                                }
                                IUI_BADGE(&(iui_badge_t){ .label_sig = app->studio_compile_badge, .tone_sig = app->studio_compile_tone });
                            }
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true }) {
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Compile & Run", .a11y_label = "Compile and run C11 code (Ctrl+Enter)",
                                    .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SOLID,
                                    .on_click = studio_on_compile_click, .ud = app,
                                });
                                IUI_BUTTON(&(iui_btn_t){
                                    .label = "Run WCAG Audit", .a11y_label = "Run live WCAG audit on preview",
                                    .icon = IUI_ICON_CHECK, .variant = IUI_BTN_TINTED,
                                    .on_click = studio_on_audit_click, .ud = app,
                                });
                            }
                        }
                        IUI_TEXT("Write or paste arbitrary ISO C11 below — compiled live to native machine code (or WebAssembly in your browser with zero server), rendered at 144 Hz, and mechanically checked for WCAG 2.2 AA compliance.",
                                 &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    }

                    /* Starter Template + Viewport Frame + Text Zoom Controls */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .wrap = true,
                                    .gap = iui_rem(0.65f), .pad = iui_pad_xy_rem(0.75f, 0.55f),
                                    .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.55f },
                    }) {
                        IUI_SELECT(&(iui_select_t){
                            .label = "Starter Template", .options = k_tmpl_opts,
                            .count = SITE_STUDIO_TEMPLATE_COUNT, .selected = app->studio_template_idx,
                            .w = iui_pct(100.0f),
                            .on_change = studio_on_template_select, .ud = app,
                        });
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_vp_labels_compact, .count = 3u, .active = app->studio_viewport_mode,
                            .a11y_label = "Preview viewport frame",
                        });
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_zm_labels, .count = 3u, .active = app->studio_zoom_mode,
                            .a11y_label = "Studio text zoom",
                        });
                    }

                    /* Vertical Stack: Live Preview + Editor */
                    studio_mount_editor_pane(ctx, app, true);
                    studio_mount_preview_pane(ctx, app, true);
                }
            }
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true,
                            .pad = iui_pad_xy_rem(0.95f, 0.65f), .gap = iui_rem(0.60f),
                            .scroll_y = true, .auto_gutter = true },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite C11 Studio",
            }) {
                studio_root = iui_builder_parent(ctx);

                /* Orientation Header */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.30f), .w = iui_pct(100.0f), .no_shrink = true },
                }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN,
                                          .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                            IUI_ICON(IUI_ICON_TERMINAL, &(iui_icon_spec_t){ .size_rem = 1.20f, .fg_tok = IUI_TOK_ACCENT_FG });
                            {
                                iui_node_t sh1 = IUI_TEXT("Ignite Studio", &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY });
                                iui_a11y_set_role(ctx, sh1, IUI_A11Y_ROLE_HEADING);
                                iui_a11y_set_heading_level(ctx, sh1, 1u);
                            }
                            IUI_BADGE(&(iui_badge_t){ .label_sig = app->studio_compile_badge, .tone_sig = app->studio_compile_tone });
                        }
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Compile & Run (Ctrl+Enter)",
                                .a11y_label = "Compile and run C11 code (Ctrl+Enter)",
                                .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SOLID,
                                .on_click = studio_on_compile_click, .ud = app,
                            });
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Run WCAG Audit", .a11y_label = "Run live WCAG audit on preview",
                                .icon = IUI_ICON_CHECK, .variant = IUI_BTN_TINTED,
                                .on_click = studio_on_audit_click, .ud = app,
                            });
                        }
                    }
                    IUI_TEXT("Write or paste arbitrary ISO C11 below — compiled live to native machine code (or WebAssembly in your browser with zero server), rendered at 144 Hz, and mechanically checked for WCAG 2.2 AA compliance.",
                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                }

                /* Starter Template Picker + Preview Viewport Frame + Text Zoom Strip */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .wrap = true, .gap = iui_rem(0.65f),
                                .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.55f },
                }) {
                    IUI_SELECT(&(iui_select_t){
                        .label = "Starter Template", .options = k_tmpl_opts,
                        .count = SITE_STUDIO_TEMPLATE_COUNT, .selected = app->studio_template_idx,
                        .w = iui_rem(19.0f),
                        .on_change = studio_on_template_select, .ud = app,
                    });
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                            IUI_TEXT("Preview Frame", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_vp_labels, .count = 3u, .active = app->studio_viewport_mode,
                                .a11y_label = "Preview viewport frame",
                            });
                        }
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                            IUI_TEXT("Text Zoom", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_zm_labels, .count = 3u, .active = app->studio_zoom_mode,
                                .a11y_label = "Studio text zoom",
                            });
                        }
                    }
                }

                /* Balanced 2-Pane Split: Left (C11 Editor + Diagnostics) | Right (Live Preview + WCAG Scorecard) */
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
        }
    }

    app->studio_root_node = studio_root;
    if (!iui_node_is_null(studio_root)) {
        iui_node_on(ctx, studio_root, IUI_EV_KEY_DOWN, true, studio_on_key_capture, app);
    }

    (void)iui_effect_create(ctx, studio_viewport_effect, app);
    (void)iui_effect_create(ctx, studio_zoom_effect, app);

    /* Auto-compile & mount the default template (or current buffer) on first visit! */
    int32_t cur_tmpl = iui_sig_get_i32(ctx, app->studio_template_idx);
    if (cur_tmpl != 3) {
        studio_trigger_compile(ctx, app);
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_STUDIO_H */
