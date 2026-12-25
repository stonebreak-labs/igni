/*
 * tools/igni_audit_explore.h — Stateful `--explore` control/overlay crawler & Tab traversal
 * Included only by tools/igni_audit.c (single-TU unity compilation).
 */
#ifndef IGNI_AUDIT_EXPLORE_H
#define IGNI_AUDIT_EXPLORE_H

static int explore_phase_tab_walk(const char *sock, const char *sdir, const char *slug,
                                  const char *rstep0, int n_enabled,
                                  uint32_t *visited, bool *out_tab_stalled,
                                  route_result_t *res) {
    char resp[1024];
    focus_snap_t prev_f;
    (void)query_focus(sock, &prev_f);
    int max_steps = n_enabled + 8;
    if (max_steps < 64) max_steps = 64;
    if (max_steps > 256) max_steps = 256;

    int vcount = 0;
    bool cycle_closed = false;
    bool tab_stalled  = false;

    /* Overlap [key Tab, focus, audit] with next step before draining audit so server
     * stays inside its ctl_fd accept() loop with 0 intermediate Vulkan renders! */
    int p_tab = -1, p_foc = -1, p_aud = -1;
    if (max_steps > 0) {
        p_tab = ctl_open_write(sock, "key Tab");
        p_foc = ctl_open_write(sock, "focus");
        p_aud = ctl_open_write(sock, "audit");
    }

    for (int step = 0; step < max_steps; step++) {
        char *b_tab = ctl_read_dyn_close(p_tab, NULL);
        free(b_tab);
        char *b_foc = ctl_read_dyn_close(p_foc, NULL);
        p_tab = -1; p_foc = -1;
        if (!b_foc) {
            free(ctl_read_dyn_close(p_aud, NULL));
            p_aud = -1;
            break;
        }
        focus_snap_t cur_f;
        parse_focus_json(b_foc, &cur_f);
        free(b_foc);

        char ctrl[128];
        snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)",
                 cur_f.label[0] ? cur_f.label : "<none>",
                 cur_f.role[0] ? cur_f.role : "none", cur_f.id);

        bool will_stop  = false;
        bool stall_none = false;
        bool stall_same = false;
        bool is_close   = false;
        bool is_subloop = false;

        if (n_enabled > 0) {
            if (cur_f.id == 0u) {
                stall_none = true;
                will_stop = true;
            } else {
                bool kbd_entered = (!prev_f.keyboard_mode && cur_f.keyboard_mode);
                if (n_enabled > 1 && cur_f.id == prev_f.id && !kbd_entered) {
                    stall_same = true;
                    will_stop = true;
                }
            }
        }
        if (!will_stop) {
            if (vcount > 0 && cur_f.id == visited[0]) {
                is_close = true;
                will_stop = true;
            } else {
                int seen_at = -1;
                for (int j = 0; j < vcount; j++) {
                    if (visited[j] == cur_f.id) { seen_at = j; break; }
                }
                if (seen_at > 0 && !cur_f.is_modal) {
                    is_subloop = true;
                    will_stop = true;
                }
            }
        }

        /* Pre-queue next step BEFORE reading p_aud so server keeps draining backlog! */
        int n_tab = -1, n_foc = -1, n_aud = -1;
        if (!will_stop && step + 1 < max_steps) {
            n_tab = ctl_open_write(sock, "key Tab");
            n_foc = ctl_open_write(sock, "focus");
            n_aud = ctl_open_write(sock, "audit");
        }

        char *b_aud = ctl_read_dyn_close(p_aud, NULL);
        p_aud = -1;
        audit_snap_t aud;
        memset(&aud, 0, sizeof(aud));
        bool got_aud = (b_aud != NULL);
        if (b_aud) {
            parse_audit_json(b_aud, &aud);
            free(b_aud);
        }

        if (stall_none) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (step %d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Tab step %d produced no focused node (id=0) despite %d interactive controls",
                     step + 1, n_enabled);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }
        if (stall_same) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (step %d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Tab step %d silently stalled on '%s' (id=%u unchanged, keyboard_mode=%s)",
                     step + 1, cur_f.label, cur_f.id, cur_f.keyboard_mode ? "true" : "false");
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }

        /* Live audit while focused/scrolled (catches FOCUS_OBSCURED, FOCUS_OUT_OF_VIEW, overflow) */
        if (got_aud && !aud.ok) {
            if (n_tab >= 0 && sdir && sdir[0]) {
                free(ctl_read_dyn_close(n_tab, NULL));
                free(ctl_read_dyn_close(n_foc, NULL));
                free(ctl_read_dyn_close(n_aud, NULL));
                n_tab = n_foc = n_aud = -1;
                (void)ctl_send(sock, "key Shift+Tab", resp, sizeof(resp));
            }
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (x%d -> %.80s)", step + 1, cur_f.label);
            snprintf(msg, sizeof(msg), "Audit failed on focused '%.48s': %.32s (%.120s)",
                     cur_f.label, aud.first_code, aud.first_detail);
            const char *st[] = { rstep0, s1 };
            record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud.first_code),
                             aud.first_code[0] ? aud.first_code : "LIVE_STATE_AUDIT",
                             ctrl, aud.first_node ? aud.first_node : cur_f.id,
                             aud.has_metrics, aud.first_measured, aud.first_required,
                             st, 2, msg);
            if (!will_stop && step + 1 < max_steps && n_tab < 0) {
                n_tab = ctl_open_write(sock, "key Tab");
                n_foc = ctl_open_write(sock, "focus");
                n_aud = ctl_open_write(sock, "audit");
            }
        }

        if (is_close) {
            cycle_closed = true;
            if (vcount <= 2 && n_enabled >= 4 && !cur_f.is_modal) {
                char s1[128], msg[256];
                snprintf(s1, sizeof(s1), "key Tab (x%d)", step + 1);
                snprintf(msg, sizeof(msg),
                         "Keyboard trap: Tab cycled over only %d node(s) while %d visible focusables exist outside a modal",
                         vcount, n_enabled);
                const char *st[] = { rstep0, s1 };
                record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", ctrl, st, 2, msg);
            }
            break;
        }
        if (is_subloop) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "key Tab (x%d)", step + 1);
            snprintf(msg, sizeof(msg),
                     "Keyboard trap: Tab entered a sub-loop at '%s' (visited %d of %d) without closing full cycle",
                     cur_f.label, vcount, n_enabled);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", ctrl, st, 2, msg);
            tab_stalled = true;
            break;
        }

        if (vcount < 512) visited[vcount++] = cur_f.id;
        prev_f = cur_f;
        p_tab = n_tab; p_foc = n_foc; p_aud = n_aud;
    }
    if (p_tab >= 0) free(ctl_read_dyn_close(p_tab, NULL));
    if (p_foc >= 0) free(ctl_read_dyn_close(p_foc, NULL));
    if (p_aud >= 0) free(ctl_read_dyn_close(p_aud, NULL));

    bool hit_large_page_cap = (n_enabled > max_steps && vcount >= max_steps);
    if (n_enabled > 1 && !cycle_closed && !tab_stalled && !hit_large_page_cap) {
        char s1[128], msg[256];
        snprintf(s1, sizeof(s1), "key Tab (x%d)", max_steps);
        snprintf(msg, sizeof(msg),
                 "Tab walk did not close cycle within %d steps (visited=%d, interactive=%d)",
                 max_steps, vcount, n_enabled);
        const char *st[] = { rstep0, s1 };
        record_defect(res, sock, sdir, slug, "2.1.2", "KEYBOARD_TRAP", "<route>", st, 2, msg);
    }
    res->tab_visited = vcount;
    *out_tab_stalled = tab_stalled;
    return vcount;
}

static void explore_phase_shift_tab(const char *sock, const char *sdir, const char *slug,
                                    const char *rstep0, int vcount, route_result_t *res) {
    focus_snap_t rp;
    (void)query_focus(sock, &rp);
    int rev_n = vcount < 8 ? vcount : 8;
    int st_fds[16];
    int sent_r = 0, recvd_r = 0;
    bool rev_failed = false;
    while (recvd_r < rev_n) {
        while (!rev_failed && sent_r < rev_n && (sent_r - recvd_r) < 3) {
            st_fds[sent_r * 2 + 0] = ctl_open_write(sock, "key Shift+Tab");
            st_fds[sent_r * 2 + 1] = ctl_open_write(sock, "focus");
            sent_r++;
        }
        if (recvd_r >= sent_r) break;
        free(ctl_read_dyn_close(st_fds[recvd_r * 2 + 0], NULL));
        char *bf = ctl_read_dyn_close(st_fds[recvd_r * 2 + 1], NULL);
        if (!bf) { recvd_r++; break; }
        focus_snap_t rc;
        parse_focus_json(bf, &rc);
        free(bf);
        if (!rev_failed && (rc.id == 0u || rc.id == rp.id)) {
            char ctrl[128], s1[128], msg[256];
            snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)", rc.label, rc.role, rc.id);
            snprintf(s1, sizeof(s1), "key Shift+Tab (step %d)", recvd_r + 1);
            snprintf(msg, sizeof(msg), "Shift+Tab stalled on '%s' (id=%u)", rc.label, rc.id);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.4.3", "SHIFT_TAB_STALL", ctrl, st, 2, msg);
            rev_failed = true;
        }
        rp = rc;
        recvd_r++;
    }
    for (int i = recvd_r; i < sent_r; i++) {
        free(ctl_read_dyn_close(st_fds[i * 2 + 0], NULL));
        free(ctl_read_dyn_close(st_fds[i * 2 + 1], NULL));
    }
}

static void explore_phase_focus_anchor(const char *sock, const char *sdir, const char *slug,
                                       const char *rstep0, uint32_t first_foc_id,
                                       const locator_list_t *inter0, const locator_list_t *all_locs,
                                       route_result_t *res) {
    if (first_foc_id == 0u || all_locs->vp_h <= 100.0f) return;
    char resp[1024];
    for (int i = 0; i < all_locs->count; i++) {
        const locator_t *a = &all_locs->items[i];
        if (a->interactive || !a->in_viewport) continue;
        if (a->w < 40.0f || a->h < 12.0f) continue;
        if (a->y < all_locs->vp_h * 0.28f || a->y + a->h > all_locs->vp_h - 12.0f) continue;
        if (strcmp(a->role, "text") != 0 && strcmp(a->role, "heading") != 0) continue;

        float cx = a->x + a->w * 0.5f;
        float cy = a->y + a->h * 0.5f;

        /* Ensure click point does not land inside any interactive node or transient tooltip/status overlay */
        bool hits_inter = false;
        for (int j = 0; j < inter0->count; j++) {
            const locator_t *it = &inter0->items[j];
            if (cx >= it->x - 2.0f && cx <= it->x + it->w + 2.0f &&
                cy >= it->y - 2.0f && cy <= it->y + it->h + 2.0f) {
                hits_inter = true;
                break;
            }
        }
        if (!hits_inter) {
            for (int j = 0; j < all_locs->count; j++) {
                const locator_t *ov = &all_locs->items[j];
                if (strcmp(ov->role, "tooltip") != 0 && strcmp(ov->role, "status") != 0) continue;
                if (cx >= ov->x - 2.0f && cx <= ov->x + ov->w + 2.0f &&
                    cy >= ov->y - 2.0f && cy <= ov->y + ov->h + 2.0f) {
                    hits_inter = true;
                    break;
                }
            }
        }
        if (hits_inter) continue;

        /* Ensure there is at least one visible enabled focusable AFTER this anchor */
        bool has_after = false;
        for (int j = 0; j < inter0->count; j++) {
            const locator_t *it = &inter0->items[j];
            if (!it->disabled && it->id != first_foc_id && it->y >= a->y - 4.0f) {
                has_after = true;
                break;
            }
        }
        if (!has_after) continue;

        char ccmd[96];
        snprintf(ccmd, sizeof(ccmd), "click %.1f %.1f", (double)cx, (double)cy);
        (void)ctl_send(sock, ccmd, resp, sizeof(resp));
        focus_snap_t f_clk;
        (void)query_focus(sock, &f_clk);
        if (f_clk.id != 0u) continue; /* accidentally hit a focusable ancestor */

        (void)ctl_send(sock, "key Tab", resp, sizeof(resp));
        focus_snap_t f_tab;
        (void)query_focus(sock, &f_tab);
        if (f_tab.id == 0u) {
            char s1[128], msg[256];
            snprintf(s1, sizeof(s1), "click %.0f %.0f ('%.48s'); key Tab", (double)cx, (double)cy, a->label);
            snprintf(msg, sizeof(msg), "Tab after clicking non-focusable '%s' failed to focus any control", a->label);
            const char *st[] = { rstep0, s1 };
            record_defect(res, sock, sdir, slug, "2.1.1", "TAB_SILENT_STALL", a->label, st, 2, msg);
        } else if (f_tab.id == first_foc_id && f_tab.y + 80.0f < a->y) {
            char s1[128], s2[128], msg[256];
            snprintf(s1, sizeof(s1), "click %.0f %.0f ('%.48s')", (double)cx, (double)cy, a->label);
            snprintf(s2, sizeof(s2), "key Tab -> focused '%.48s' at y=%.0f", f_tab.label, (double)f_tab.y);
            snprintf(msg, sizeof(msg),
                     "Clicking non-focusable '%.48s' (y=%.0f) then Tab unconditionally snapped back to top element #0 '%.48s' (y=%.0f)",
                     a->label, (double)a->y, f_tab.label, (double)f_tab.y);
            const char *st[] = { rstep0, s1, s2 };
            record_defect(res, sock, sdir, slug, "2.4.3", "CONTEXT_FOCUS_RESET", a->label, st, 3, msg);
        }
        break; /* tested one clean lower/mid non-focusable anchor */
    }
}

static void explore_phase_text_select(const char *sock, const char *sdir, const char *slug,
                                      const char *rstep0, const locator_list_t *inter0,
                                      const locator_list_t *all_locs, route_result_t *res) {
    int checked_sel = 0;
    uint32_t tested_ids[2] = { 0u, 0u };
    for (int pass = 0; pass < 2 && checked_sel < 2; pass++) {
        /* Pass 0 prefers nodes below sticky header (y >= 64); pass 1 allows y >= 8 */
        float min_y = (pass == 0) ? 64.0f : 8.0f;
        for (int i = 0; i < all_locs->count && checked_sel < 2; i++) {
            const locator_t *t = &all_locs->items[i];
            if (t->interactive || !t->in_viewport) continue;
            if (t->id == tested_ids[0] || t->id == tested_ids[1]) continue;
            if (strcmp(t->role, "text") != 0 && strcmp(t->role, "heading") != 0) continue;
            if (strcmp(t->cursor, "text") != 0) continue; /* skip non-selectable badges/chips */
            const char *src_txt = t->text[0] ? t->text : t->label;
            if (strlen(src_txt) < 8u) continue;
            if (t->w < 32.0f || t->h < 10.0f) continue;

            float cx = t->x + t->w * 0.5f;
            float cy = t->y + t->h * 0.5f;
            if (t->y < min_y || cx < 8.0f || cx > all_locs->vp_w - 8.0f ||
                cy < min_y || cy > all_locs->vp_h - 8.0f) {
                continue;
            }

            /* Ensure double-click center does not overlap any interactive node */
            bool hits_inter = false;
            for (int j = 0; j < inter0->count; j++) {
                const locator_t *it = &inter0->items[j];
                if (cx >= it->x - 2.0f && cx <= it->x + it->w + 2.0f &&
                    cy >= it->y - 2.0f && cy <= it->y + it->h + 2.0f) {
                    hits_inter = true;
                    break;
                }
            }
            if (hits_inter) continue;

            tested_ids[checked_sel++] = t->id;
            char dcmd[96];
            snprintf(dcmd, sizeof(dcmd), "dblclick %.1f %.1f", (double)cx, (double)cy);
            int f_cs = ctl_open_write(sock, "clipboard-set \"\"");
            int f_dc = ctl_open_write(sock, dcmd);
            int f_cc = ctl_open_write(sock, "key Ctrl+C");
            int f_cb = ctl_open_write(sock, "clipboard");
            free(ctl_read_dyn_close(f_cs, NULL));
            free(ctl_read_dyn_close(f_dc, NULL));
            free(ctl_read_dyn_close(f_cc, NULL));
            char *clip_dyn = ctl_read_dyn_close(f_cb, NULL);
            char copied[512] = "";
            if (!clip_dyn ||
                !extract_json_str(clip_dyn, "text", copied, sizeof(copied)) ||
                copied[0] == '\0') {
                char ctrl[128], s1[128], msg[256];
                snprintf(ctrl, sizeof(ctrl), "%.80s (%.24s#%u)", src_txt, t->role, t->id);
                snprintf(s1, sizeof(s1), "dblclick %.1f %.1f; key Ctrl+C", (double)cx, (double)cy);
                snprintf(msg, sizeof(msg),
                         "Readable text node '%.64s' failed to highlight/copy on double-click + Ctrl+C (clipboard empty)",
                         src_txt);
                const char *st[] = { rstep0, "clipboard-set \"\"", s1, "clipboard" };
                record_defect_ex(res, sock, sdir, slug, "1.4.4", "TEXT_SELECT_BROKEN",
                                 ctrl, t->id, false, 0.0, 0.0, st, 4, msg);
            }
            free(clip_dyn);
        }
    }
}

static void explore_test_overlay_cycle(const char *sock, const char *sdir, const char *slug,
                                       const char *rstep0, const char *ctrl_name,
                                       const char *click_step, const locator_t *L,
                                       const locator_list_t *before_locs,
                                       const uint32_t *new_ids, int new_count,
                                       const focus_snap_t *f0, bool is_true_modal,
                                       focus_snap_t *out_fp, bool *out_escaped,
                                       bool *out_stalled, int *out_max_tabs,
                                       route_result_t *res) {
    /* 1. Immediate Mouse-Open -> Tab Handoff Check (lazy frame-hash only if !keyboard_mode) */
    char h0[64] = "", h1[64] = "";
    if (!f0->keyboard_mode) (void)query_frame_hash(sock, h0, sizeof(h0));
    int ft1 = ctl_open_write(sock, "key Tab");
    int ff1 = ctl_open_write(sock, "focus");
    free(ctl_read_dyn_close(ft1, NULL));
    char *bf1 = ctl_read_dyn_close(ff1, NULL);
    focus_snap_t f1;
    memset(&f1, 0, sizeof(f1));
    if (bf1) { parse_focus_json(bf1, &f1); free(bf1); }

    bool moved = (f1.id != 0u && f1.id != f0->id);
    bool visible_kbd_entry = false;
    if (!moved && !f0->keyboard_mode && f1.keyboard_mode) {
        (void)query_frame_hash(sock, h1, sizeof(h1));
        visible_kbd_entry = (h0[0] && h1[0] && strcmp(h0, h1) != 0);
    }
    if (!moved && !visible_kbd_entry) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Mouse-open -> Tab handoff stalled on overlay opened by '%.48s': "
                 "focus stayed on id=%u ('%.40s'), kbd %s->%s, frame_changed=%s",
                 L->label, f1.id, f1.label,
                 f0->keyboard_mode ? "true" : "false",
                 f1.keyboard_mode ? "true" : "false",
                 (h0[0] && h1[0] && strcmp(h0, h1) != 0) ? "true" : "false");
        const char *st[] = { rstep0, click_step, "key Tab" };
        record_defect(res, sock, sdir, slug, "2.1.1", "OVERLAY_TAB_STALL",
                      ctrl_name, st, 3, msg);
    }

    /* 2. Repeated Tab cycling inside overlay (pipelined + zero wasted frame-hashes!) */
    int max_ov_tabs = (new_count > 0 ? new_count : 4) + 3;
    if (max_ov_tabs > 24) max_ov_tabs = 24;
    focus_snap_t fp = f1;
    bool escaped_to_bg = false;
    bool ov_stalled    = false;
    bool visual_nav_ok = false;

    /* Check if initial Tab already exited a non-modal overlay (e.g. Select) */
    if (f1.focus_trap_root == 0u && locator_list_has_id(before_locs, f1.id)) {
        bool in_new = false;
        for (int ni = 0; ni < new_count; ni++) {
            if (new_ids[ni] == f1.id) { in_new = true; break; }
        }
        if (!in_new) escaped_to_bg = true;
    }

    for (int t = 0; t < max_ov_tabs; t++) {
        if (fp.focus_trap_root == 0u) {
            locator_list_t cur_locs;
            (void)query_locators(sock, "interactive", &cur_locs);
            bool any_new_alive = false;
            for (int ni = 0; ni < new_count; ni++) {
                if (locator_list_has_id(&cur_locs, new_ids[ni])) { any_new_alive = true; break; }
            }
            locator_list_free(&cur_locs);
            if (!any_new_alive) break;
        }

        int f_ot = ctl_open_write(sock, "key Tab");
        int f_of = ctl_open_write(sock, "focus");
        int f_oa = ctl_open_write(sock, "audit");
        free(ctl_read_dyn_close(f_ot, NULL));
        char *b_of = ctl_read_dyn_close(f_of, NULL);
        char *b_oa = ctl_read_dyn_close(f_oa, NULL);

        focus_snap_t fc;
        memset(&fc, 0, sizeof(fc));
        if (b_of) { parse_focus_json(b_of, &fc); free(b_of); }

        if (b_oa) {
            audit_snap_t aud_ov;
            parse_audit_json(b_oa, &aud_ov);
            free(b_oa);
            if (!aud_ov.ok) {
                char tstep[64], msg[256];
                snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                snprintf(msg, sizeof(msg),
                         "Audit failed while Tabbing inside overlay '%.36s' on '%.32s': %.32s (%.96s)",
                         L->label, fc.label, aud_ov.first_code, aud_ov.first_detail);
                const char *st[] = { rstep0, click_step, tstep, "audit" };
                record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud_ov.first_code),
                                 aud_ov.first_code[0] ? aud_ov.first_code : "LIVE_STATE_AUDIT",
                                 ctrl_name, aud_ov.first_node ? aud_ov.first_node : fc.id,
                                 aud_ov.has_metrics, aud_ov.first_measured, aud_ov.first_required,
                                 st, 4, msg);
            }
        }

        bool kbd_flip = (!fp.keyboard_mode && fc.keyboard_mode);
        if (new_count > 1 && (fc.id == 0u || (fc.id == fp.id && !kbd_flip))) {
            bool visual_moved = visual_nav_ok && (fc.id != 0u && fc.id == fp.id);
            if (!visual_moved && fc.id != 0u && fc.id == fp.id) {
                /* Some overlays (Command Palette, Context Menu) keep focus on a single
                 * host node while moving active item highlight visually on Tab! */
                char hb[64] = "", ha[64] = "";
                int fh1 = ctl_open_write(sock, "frame-hash");
                int fkt = ctl_open_write(sock, "key Tab");
                int fh2 = ctl_open_write(sock, "frame-hash");
                char *bh1 = ctl_read_dyn_close(fh1, NULL);
                free(ctl_read_dyn_close(fkt, NULL));
                char *bh2 = ctl_read_dyn_close(fh2, NULL);
                if (bh1) { (void)extract_json_str(bh1, "hash", hb, sizeof(hb)); free(bh1); }
                if (bh2) { (void)extract_json_str(bh2, "hash", ha, sizeof(ha)); free(bh2); }
                if (hb[0] && ha[0] && strcmp(hb, ha) != 0) {
                    visual_moved = true;
                    visual_nav_ok = true;
                }
            }
            if (!visual_moved) {
                char tstep[64], msg[256];
                snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                snprintf(msg, sizeof(msg),
                         "Overlay opened by '%.48s' stalled on repeated Tab at '%.40s' (id=%u)",
                         L->label, fc.label, fc.id);
                const char *st[] = { rstep0, click_step, tstep };
                record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_TAB_STALL",
                              ctrl_name, st, 3, msg);
                ov_stalled = true;
                break;
            }
        }

        bool in_new = false;
        for (int ni = 0; ni < new_count; ni++) {
            if (new_ids[ni] == fc.id) { in_new = true; break; }
        }
        if (!in_new && locator_list_has_id(before_locs, fc.id)) {
            if (is_true_modal) {
                char tstep[64], msg[256];
                snprintf(tstep, sizeof(tstep), "key Tab (x%d)", t + 2);
                snprintf(msg, sizeof(msg),
                         "True modal opened by '%.48s' leaked Tab focus to background control '%.48s'",
                         L->label, fc.label);
                const char *st[] = { rstep0, click_step, tstep };
                record_defect(res, sock, sdir, slug, "2.4.3", "MODAL_TRAP_LEAK",
                              ctrl_name, st, 3, msg);
                break;
            } else {
                escaped_to_bg = true;
            }
        }
        fp = fc;
    }

    *out_fp       = fp;
    *out_escaped  = escaped_to_bg;
    *out_stalled  = ov_stalled;
    *out_max_tabs = max_ov_tabs;
}

static void explore_test_overlay_dismiss(const char *sock, const char *sdir, const char *slug,
                                         const char *rstep0, const char *ctrl_name,
                                         const char *click_step, const locator_t *L,
                                         const uint32_t *new_ids, int new_count,
                                         const focus_snap_t *fp, bool is_true_modal,
                                         bool escaped_to_bg, bool ov_stalled, int max_ov_tabs,
                                         route_result_t *res) {
    /* Check if non-modal overlay permanently trapped Tab */
    bool still_open_post_tab = (fp->focus_trap_root != 0u);
    if (!still_open_post_tab) {
        locator_list_t post_tab_locs;
        (void)query_locators(sock, "interactive", &post_tab_locs);
        for (int ni = 0; ni < new_count && !still_open_post_tab; ni++) {
            if (locator_list_has_id(&post_tab_locs, new_ids[ni])) still_open_post_tab = true;
        }
        locator_list_free(&post_tab_locs);
    }

    if (!is_true_modal && still_open_post_tab && !escaped_to_bg && !ov_stalled) {
        char tstep[64], msg[256];
        snprintf(tstep, sizeof(tstep), "key Tab (x%d)", max_ov_tabs + 1);
        snprintf(msg, sizeof(msg),
                 "Non-modal overlay opened by '%.48s' permanently traps Tab across %d presses (trap_root=%u)",
                 L->label, max_ov_tabs + 1, fp->focus_trap_root);
        const char *st[] = { rstep0, click_step, tstep };
        record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_NONMODAL_TRAP",
                      ctrl_name, st, 3, msg);
    }

    /* 3. Shift+Tab reverse navigation inside overlay (if still open) */
    if (still_open_post_tab && !ov_stalled) {
        focus_snap_t sb = *fp;
        int f_st = ctl_open_write(sock, "key Shift+Tab");
        int f_sf = ctl_open_write(sock, "focus");
        free(ctl_read_dyn_close(f_st, NULL));
        char *b_sf = ctl_read_dyn_close(f_sf, NULL);
        focus_snap_t sa;
        memset(&sa, 0, sizeof(sa));
        if (b_sf) { parse_focus_json(b_sf, &sa); free(b_sf); }
        bool kbd_flip = (!sb.keyboard_mode && sa.keyboard_mode);
        if (new_count > 1 && (sa.id == 0u || (sa.id == sb.id && !kbd_flip))) {
            bool visual_moved = false;
            if (sa.id != 0u && sa.id == sb.id) {
                char hb[64] = "", ha[64] = "";
                int fh1 = ctl_open_write(sock, "frame-hash");
                int fkt = ctl_open_write(sock, "key Shift+Tab");
                int fh2 = ctl_open_write(sock, "frame-hash");
                char *bh1 = ctl_read_dyn_close(fh1, NULL);
                free(ctl_read_dyn_close(fkt, NULL));
                char *bh2 = ctl_read_dyn_close(fh2, NULL);
                if (bh1) { (void)extract_json_str(bh1, "hash", hb, sizeof(hb)); free(bh1); }
                if (bh2) { (void)extract_json_str(bh2, "hash", ha, sizeof(ha)); free(bh2); }
                if (hb[0] && ha[0] && strcmp(hb, ha) != 0) visual_moved = true;
            }
            if (!visual_moved) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "Shift+Tab stalled inside overlay opened by '%.48s' on '%.40s'",
                         L->label, sa.label);
                const char *st[] = { rstep0, click_step, "key Shift+Tab" };
                record_defect(res, sock, sdir, slug, "2.4.3", "OVERLAY_SHIFT_TAB_STALL",
                              ctrl_name, st, 3, msg);
            }
        }
    }

    /* 4. Escape dismissal & focus restoration */
    if (still_open_post_tab) {
        int f_es = ctl_open_write(sock, "key Escape");
        int f_ef = ctl_open_write(sock, "focus");
        int f_el = ctl_open_write(sock, "locators interactive");
        free(ctl_read_dyn_close(f_es, NULL));
        char *b_ef = ctl_read_dyn_close(f_ef, NULL);
        char *b_el = ctl_read_dyn_close(f_el, NULL);

        focus_snap_t f_esc;
        memset(&f_esc, 0, sizeof(f_esc));
        if (b_ef) { parse_focus_json(b_ef, &f_esc); free(b_ef); }
        locator_list_t esc_locs;
        memset(&esc_locs, 0, sizeof(esc_locs));
        if (b_el) { parse_locators_json(b_el, &esc_locs); free(b_el); }

        bool still_open_esc = (f_esc.focus_trap_root != 0u);
        for (int ni = 0; ni < new_count && !still_open_esc; ni++) {
            if (locator_list_has_id(&esc_locs, new_ids[ni])) still_open_esc = true;
        }
        locator_list_free(&esc_locs);

        if (still_open_esc) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Pressing Escape failed to close overlay opened by '%.48s' (trap_root=%u)",
                     L->label, f_esc.focus_trap_root);
            const char *st[] = { rstep0, click_step, "key Escape" };
            record_defect(res, sock, sdir, slug, "2.1.2", "OVERLAY_ESCAPE_FAIL",
                          ctrl_name, st, 3, msg);
        } else if (f_esc.id == 0u) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Closing overlay '%.48s' with Escape lost focus (focus_id=0) instead of restoring to a live control",
                     L->label);
            const char *st[] = { rstep0, click_step, "key Escape" };
            record_defect(res, sock, sdir, slug, "2.4.3", "OVERLAY_FOCUS_LOST",
                          ctrl_name, st, 3, msg);
        }
    }
}

static void explore_phase_click_controls(const char *sock, const char *sdir, const char *slug,
                                         const char *rstep0, int route_idx, bool capture_overlays,
                                         bool baseline_dark, bool has_routing,
                                         const char *init_route, route_result_t *res) {
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t targets;
    (void)query_locators(sock, "interactive", &targets);

    locator_list_t cached_locs;
    memset(&cached_locs, 0, sizeof(cached_locs));
    bool have_cached_locs = false;
    bool need_restore = false;

    for (int k = 0; k < targets.count; k++) {
        const locator_t *L = &targets.items[k];
        if (control_should_skip(L)) continue;

        if (need_restore) {
            restore_clean_route(sock, init_route, baseline_dark, has_routing);
            have_cached_locs = false;
            need_restore = false;
        }

        locator_list_t before_locs;
        if (have_cached_locs) {
            before_locs = cached_locs;
            memset(&cached_locs, 0, sizeof(cached_locs));
            have_cached_locs = false;
        } else {
            (void)query_locators(sock, "interactive", &before_locs);
        }
        uint32_t live_id = locator_find_matching_id(&before_locs, L);
        if (live_id == 0u) {
            locator_list_free(&before_locs);
            continue;
        }

        char ctrl_name[128], click_step[128], ccmd[96];
        snprintf(ctrl_name, sizeof(ctrl_name), "%.80s (%.24s#%u)",
                 L->label[0] ? L->label : "<unlabeled>", L->role, live_id);
        snprintf(click_step, sizeof(click_step), "click-id %u ('%.60s')", live_id, L->label);
        snprintf(ccmd, sizeof(ccmd), "click-id %u", live_id);

        /* Pipeline [click-id, audit, route, focus, locators interactive] in 1 burst! */
        int f_clk = ctl_open_write(sock, ccmd);
        int f_aud = ctl_open_write(sock, "audit");
        int f_rte = ctl_open_write(sock, "route");
        int f_foc = ctl_open_write(sock, "focus");
        int f_loc = ctl_open_write(sock, "locators interactive");

        char *b_clk = ctl_read_dyn_close(f_clk, NULL);
        char *b_aud = ctl_read_dyn_close(f_aud, NULL);
        char *b_rte = ctl_read_dyn_close(f_rte, NULL);
        char *b_foc = ctl_read_dyn_close(f_foc, NULL);
        char *b_loc = ctl_read_dyn_close(f_loc, NULL);

        bool clk_ok = (b_clk != NULL && strstr(b_clk, "\"ok\":true") != NULL);
        free(b_clk);
        if (!clk_ok) {
            free(b_aud); free(b_rte); free(b_foc); free(b_loc);
            locator_list_free(&before_locs);
            need_restore = true;
            continue;
        }
        res->controls_tested++;

        if (b_aud) {
            audit_snap_t aud_live;
            parse_audit_json(b_aud, &aud_live);
            if (!aud_live.ok) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Live-state audit failed after clicking '%.48s': %.32s (%.110s)",
                         L->label, aud_live.first_code, aud_live.first_detail);
                const char *st[] = { rstep0, click_step, "audit" };
                record_defect_ex(res, sock, sdir, slug, audit_code_to_wcag_sc(aud_live.first_code),
                                 aud_live.first_code[0] ? aud_live.first_code : "LIVE_STATE_AUDIT",
                                 ctrl_name, aud_live.first_node ? aud_live.first_node : live_id,
                                 aud_live.has_metrics, aud_live.first_measured, aud_live.first_required,
                                 st, 3, msg);
            }
            free(b_aud);
        }

        char after_r[256] = "";
        if (b_rte) {
            (void)extract_json_str(b_rte, "route", after_r, sizeof(after_r));
            free(b_rte);
        }
        bool same_route = (!has_routing || strcmp(init_route, after_r) == 0);

        focus_snap_t f0;
        memset(&f0, 0, sizeof(f0));
        if (b_foc) { parse_focus_json(b_foc, &f0); free(b_foc); }

        locator_list_t after_locs;
        memset(&after_locs, 0, sizeof(after_locs));
        if (b_loc) { parse_locators_json(b_loc, &after_locs); free(b_loc); }

        uint32_t new_ids[256];
        int new_count = 0;
        bool has_new_overlay_role = false;
        for (int i = 0; i < after_locs.count; i++) {
            const locator_t *al = &after_locs.items[i];
            if (al->disabled) continue;
            if (!locator_list_has_id(&before_locs, al->id)) {
                if (new_count < 256) new_ids[new_count++] = al->id;
                if (strcmp(al->role, "dialog") == 0 || strcmp(al->role, "menu") == 0 ||
                    strcmp(al->role, "menuitem") == 0) {
                    has_new_overlay_role = true;
                }
            }
        }

        bool is_overlay = (f0.focus_trap_root != 0u) ||
                          (same_route && (has_new_overlay_role ||
                                          (strcmp(L->role, "combobox") == 0 && new_count > 0) ||
                                          (strcmp(L->role, "tab") != 0 &&
                                           label_hints_overlay(L->label) && new_count > 0)));

        if (is_overlay) {
            res->overlays_tested++;
            bool is_true_modal = f0.is_modal;

            /* 0. Automatic Opened-Overlay PNG Capture (right while freshly opened!) */
            int captured_ov_idx = -1;
            int defects_before_ov = res->defect_count;
            if (capture_overlays && sdir && sdir[0] &&
                res->overlay_capture_count < MAX_ROUTE_OVERLAYS) {
                const char *ov_lbl = L->label[0] ? L->label : L->role;
                bool dup_lbl = false;
                for (int oi = 0; oi < res->overlay_capture_count; oi++) {
                    if (strcmp(res->overlays[oi].label, ov_lbl) == 0) { dup_lbl = true; break; }
                }
                if (!dup_lbl) {
                    (void)mkdir(sdir, 0755);
                    char lslug[48];
                    sanitize_slug(ov_lbl, lslug, sizeof(lslug));
                    overlay_capture_t *ov = &res->overlays[res->overlay_capture_count];
                    memset(ov, 0, sizeof(*ov));
                    memcpy(ov->route, res->route, sizeof(ov->route));
                    ov->route[sizeof(ov->route) - 1u] = '\0';
                    snprintf(ov->label, sizeof(ov->label), "%.95s", ov_lbl);
                    snprintf(ov->path, sizeof(ov->path), "%.200s/_ov_r%02d_%02d_%.40s.png",
                             sdir, route_idx, res->overlay_capture_count + 1, lslug);
                    char scmd[512], sresp[512];
                    snprintf(scmd, sizeof(scmd), "screenshot %s", ov->path);
                    if (ctl_send(sock, scmd, sresp, sizeof(sresp)) && strstr(sresp, "\"ok\":true")) {
                        ov->ok = true;
                        captured_ov_idx = res->overlay_capture_count++;
                    } else {
                        ov->path[0] = '\0';
                    }
                }
            }

            focus_snap_t fp;
            bool escaped_to_bg = false, ov_stalled = false;
            int max_ov_tabs = 0;
            explore_test_overlay_cycle(sock, sdir, slug, rstep0, ctrl_name, click_step, L,
                                       &before_locs, new_ids, new_count, &f0, is_true_modal,
                                       &fp, &escaped_to_bg, &ov_stalled, &max_ov_tabs, res);
            explore_test_overlay_dismiss(sock, sdir, slug, rstep0, ctrl_name, click_step, L,
                                         new_ids, new_count, &fp, is_true_modal,
                                         escaped_to_bg, ov_stalled, max_ov_tabs, res);

            if (captured_ov_idx >= 0) {
                res->overlays[captured_ov_idx].ok = (res->defect_count == defects_before_ov);
            }
            need_restore = true;
            locator_list_free(&after_locs);
        } else {
            bool theme_btn = str_icontains(L->label, "theme") ||
                             str_icontains(L->label, "dark") ||
                             str_icontains(L->label, "light") ||
                             str_icontains(L->label, "preset");
            bool mode_overlay = str_icontains(L->label, "inspector") ||
                                str_icontains(L->label, "hints");
            if (mode_overlay) {
                char eresp[256];
                (void)ctl_send(sock, "key Escape", eresp, sizeof(eresp));
            }
            if (!same_route || theme_btn || mode_overlay || f0.focus_trap_root != 0u) {
                need_restore = true;
                locator_list_free(&after_locs);
            } else {
                cached_locs = after_locs;
                have_cached_locs = true;
            }
        }

        locator_list_free(&before_locs);
    }

    if (have_cached_locs) locator_list_free(&cached_locs);
    locator_list_free(&targets);
}

static void explore_run_phases(const char *sock, const char *sdir, const char *slug,
                               int route_idx, bool capture_overlays,
                               bool baseline_dark, bool has_routing, const char *init_route,
                               route_result_t *res) {
    char rstep0[128];
    snprintf(rstep0, sizeof(rstep0), "route %.115s", res->route);

    /* Phase 2: Automated Full Keyboard Walk (Tab & Shift+Tab, Pipelined) */
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t inter0;
    (void)query_locators(sock, "interactive", &inter0);
    int n_enabled = 0;
    for (int i = 0; i < inter0.count; i++) {
        if (!inter0.items[i].disabled) n_enabled++;
    }

    uint32_t visited[512];
    bool tab_stalled = false;
    int vcount = explore_phase_tab_walk(sock, sdir, slug, rstep0, n_enabled,
                                        visited, &tab_stalled, res);
    if (vcount >= 2 && !tab_stalled) {
        explore_phase_shift_tab(sock, sdir, slug, rstep0, vcount, res);
    }

    /* Phase 3 & 3B: Context-Aware Focus Anchor & Readable Text Selection Checks */
    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    locator_list_t all_locs;
    (void)query_locators(sock, "all", &all_locs);
    uint32_t first_foc_id = (vcount > 0) ? visited[0] : (inter0.count > 0 ? inter0.items[0].id : 0u);
    explore_phase_focus_anchor(sock, sdir, slug, rstep0, first_foc_id, &inter0, &all_locs, res);

    restore_clean_route(sock, init_route, baseline_dark, has_routing);
    explore_phase_text_select(sock, sdir, slug, rstep0, &inter0, &all_locs, res);
    locator_list_free(&all_locs);

    /* Phase 4: Exhaustive Click-Every-Control & Mouse->Keyboard Handoffs */
    explore_phase_click_controls(sock, sdir, slug, rstep0, route_idx, capture_overlays,
                                 baseline_dark, has_routing, init_route, res);
    locator_list_free(&inter0);
}

#endif /* IGNI_AUDIT_EXPLORE_H */
