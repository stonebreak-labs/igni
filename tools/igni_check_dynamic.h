/*
 * tools/igni_check_dynamic.h — Live-Tick Remount, Dropped-Click & Layout-Thrash Gate
 *
 * Included by tools/igni_audit.c inside audit_route_on_warm() (reusing the already-booted
 * warm headless worker with zero extra process spawns).
 *
 * Verifies 4 dynamic invariants per explored route:
 *   1. TICK_REMOUNT:        Visible interactive controls keep their 32-bit generational
 *                           ig_node_t handle across 18x64ms (1152ms > 1Hz timer) live
 *                           streaming ticks (no coarse IG_REACTIVE_SLOT rebuilds).
 *   2. CLICK_CANCELLED:     An in-flight pointer-down -> 18x64ms ticks -> pointer-up on a
 *                           visible interactive control does NOT orphan/destroy the
 *                           pressed ig_node_t before pointer-up.
 *   3. TICK_LAYOUT_THRASH:  Steady-state ticks do not force a full layout solve on nearly
 *                           every tick when no resize or user interaction occurred.
 *   4. RESIZE_RECOVERY:     Live viewport transition (1280x760 -> 450x540 -> 1280x760)
 *                           without remounting recovers with 0 audit defects.
 */
#ifndef IGNI_CHECK_DYNAMIC_H
#define IGNI_CHECK_DYNAMIC_H

#define DYN_TICK_STEPS 18
#define DYN_TICK_MS    64

static bool dyn_label_is_risky(const char *lbl) {
    if (!lbl || !lbl[0]) return false;
    return str_icontains(lbl, "close") || str_icontains(lbl, "cancel") ||
           str_icontains(lbl, "delete") || str_icontains(lbl, "remove") ||
           str_icontains(lbl, "reset") || str_icontains(lbl, "theme") ||
           str_icontains(lbl, "dark") || str_icontains(lbl, "light") ||
           str_icontains(lbl, "quit") || str_icontains(lbl, "exit") ||
           str_icontains(lbl, "inspector") || str_icontains(lbl, "hints") ||
           str_icontains(lbl, "palette") || str_icontains(lbl, "modal") ||
           str_icontains(lbl, "drawer") || str_icontains(lbl, "clear") ||
           str_icontains(lbl, "font") || str_icontains(lbl, "zoom");
}

static bool dyn_target_is_risky(const locator_t *L) {
    if (!L) return true;
    if (dyn_label_is_risky(L->label)) return true;
    if (strcmp(L->role, "link") == 0 || strcmp(L->role, "tab") == 0 ||
        strcmp(L->role, "menuitem") == 0 || strcmp(L->role, "combobox") == 0 ||
        strcmp(L->role, "listbox") == 0 || strcmp(L->role, "option") == 0) {
        return true;
    }
    return false;
}

#include "igni_check_chaos.h"
#include "igni_check_perf.h"

static const locator_t *dyn_pick_press_target(const locator_list_t *locs) {
    const locator_t *best = NULL;
    int best_score = -1000;
    for (int i = 0; i < locs->count; i++) {
        const locator_t *L = &locs->items[i];
        if (!L->in_viewport || L->disabled || L->w < 12.0f || L->h < 12.0f) continue;
        if (control_should_skip(L)) continue;
        int score = 10;
        if (strcmp(L->role, "button") == 0) score = 60;
        else if (strcmp(L->role, "checkbox") == 0 || strcmp(L->role, "switch") == 0 ||
                 strcmp(L->role, "radio") == 0) score = 45;
        else if (strcmp(L->role, "textbox") == 0 || strcmp(L->role, "slider") == 0) score = 25;
        else if (strcmp(L->role, "tab") == 0) score = 12;
        else if (strcmp(L->role, "link") == 0) score = 8;
        else if (strcmp(L->role, "menuitem") == 0 || strcmp(L->role, "combobox") == 0 ||
                 strcmp(L->role, "listbox") == 0 || strcmp(L->role, "option") == 0) score = 5;
        if (dyn_label_is_risky(L->label)) {
            score -= 45;
        }
        if (score > best_score) {
            best_score = score;
            best = L;
        }
    }
    return best;
}

static uint32_t dyn_find_remount_replacement(const locator_list_t *after, const locator_t *orig) {
    for (int i = 0; i < after->count; i++) {
        const locator_t *C = &after->items[i];
        if (C->id == orig->id || C->id == 0u) continue;
        if (strcmp(C->role, orig->role) != 0) continue;
        if (orig->label[0] && strcmp(C->label, orig->label) == 0) return C->id;
        float dx = C->x - orig->x;
        float dy = C->y - orig->y;
        if (dx < 0.0f) dx = -dx;
        if (dy < 0.0f) dy = -dy;
        if (dx <= 24.0f && dy <= 24.0f) return C->id;
    }
    return 0u;
}

static void dyn_check_remounts(const char *sock, const char *sdir, const char *slug,
                               const locator_list_t *before, const locator_list_t *after,
                               route_result_t *res) {
    char rstep[128], tstep[48];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
    snprintf(tstep, sizeof(tstep), "tick %d %d (x%d)", DYN_TICK_MS, DYN_TICK_MS, DYN_TICK_STEPS);
    int reported = 0;
    for (int i = 0; i < before->count && reported < 3; i++) {
        const locator_t *L = &before->items[i];
        if (!L->in_viewport || L->disabled || L->id == 0u) continue;
        if (locator_list_has_id(after, L->id)) continue;
        uint32_t repl = dyn_find_remount_replacement(after, L);
        if (repl == 0u) continue;
        res->dyn_remounts++;
        reported++;
        char ctrl[128], msg[256];
        snprintf(ctrl, sizeof(ctrl), "%.30s:%.80s",
                 L->role[0] ? L->role : "control", L->label[0] ? L->label : "<unlabeled>");
        snprintf(msg, sizeof(msg),
                 "Interactive control '%.56s' remounted during live ticks (id %u -> %u); "
                 "bind signals instead of coarse IG_REACTIVE_SLOT",
                 L->label[0] ? L->label : ctrl, L->id, repl);
        const char *st[] = { rstep, tstep, "locators interactive" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "TICK_REMOUNT",
                         ctrl, repl, true, (double)res->dyn_remounts, 0.0, st, 3, msg);
    }
}

static void dyn_run_resize_recovery(const char *sock, const char *sdir, const char *slug,
                                    const char *size_str, route_result_t *res) {
    int orig_w = 1280, orig_h = 760;
    bool ok_sz = false;
    if (size_str && size_str[0]) {
        char *ep = NULL;
        long pw = strtol(size_str, &ep, 10);
        if (ep && (*ep == 'x' || *ep == 'X')) {
            long ph = strtol(ep + 1, &ep, 10);
            if (pw >= 32 && ph >= 24) { orig_w = (int)pw; orig_h = (int)ph; ok_sz = true; }
        }
    }
    if (!ok_sz) {
        orig_w = 1280;
        orig_h = 760;
    }

    int mid_w = (orig_w > 520) ? 450 : ((orig_w < 960) ? 1040 : orig_w);
    int mid_h = (orig_h < 200) ? orig_h : ((orig_w > 520) ? 540 : 700);

    char cmd_mid[64], cmd_back[64];
    snprintf(cmd_mid, sizeof(cmd_mid), "resize %d %d", mid_w, mid_h);
    snprintf(cmd_back, sizeof(cmd_back), "resize %d %d", orig_w, orig_h);

    int f1 = ctl_open_write(sock, cmd_mid);
    int f2 = ctl_open_write(sock, "tick 64 64");
    int f3 = ctl_open_write(sock, cmd_back);
    int f4 = ctl_open_write(sock, "tick 64 64");
    int f5 = ctl_open_write(sock, "audit");

    free(ctl_read_dyn_close(f1, NULL));
    free(ctl_read_dyn_close(f2, NULL));
    free(ctl_read_dyn_close(f3, NULL));
    free(ctl_read_dyn_close(f4, NULL));
    char *b_aud = ctl_read_dyn_close(f5, NULL);

    res->dyn_resize_ok = true;
    if (b_aud) {
        audit_snap_t aud;
        parse_audit_json(b_aud, &aud);
        free(b_aud);
        if (!aud.ok) {
            res->dyn_resize_ok = false;
            char rstep[128], msg[256];
            snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
            snprintf(msg, sizeof(msg),
                     "Audit failed after live resize %dx%d -> %dx%d -> %dx%d (%s: %.120s)",
                     orig_w, orig_h, mid_w, mid_h, orig_w, orig_h,
                     aud.first_code[0] ? aud.first_code : "AUDIT", aud.first_detail);
            const char *st[] = { rstep, cmd_mid, cmd_back, "audit" };
            record_defect_ex(res, sock, sdir, slug,
                             audit_code_to_wcag_sc(aud.first_code),
                             aud.first_code[0] ? aud.first_code : "RESIZE_RECOVERY_FAIL",
                             "<resize-recovery>", aud.first_node,
                             aud.has_metrics, aud.first_measured, aud.first_required,
                             st, 4, msg);
        }
    }
}

static void dyn_run_streaming_gate(const char *sock, const char *sdir, const char *slug,
                                   const char *size_str, bool routing_supported,
                                   const char *init_route, route_result_t *res) {
    res->dyn_checked = true;
    res->dyn_resize_ok = true;

    char resp[1024];
    (void)ctl_send(sock, "scroll-top", resp, sizeof(resp));
    (void)ctl_send(sock, "hover 0 0", resp, sizeof(resp));

    bool dark_before = true;
    (void)query_state_dark(sock, &dark_before);

    locator_list_t locs_init;
    memset(&locs_init, 0, sizeof(locs_init));
    if (!query_locators(sock, "interactive", &locs_init)) {
        return;
    }

    char route_before[256] = "";
    (void)query_route(sock, route_before, sizeof(route_before));

    const locator_t *target = dyn_pick_press_target(&locs_init);
    locator_t tgt_copy;
    memset(&tgt_copy, 0, sizeof(tgt_copy));
    bool has_target = (target != NULL);
    bool risky_target = false;
    if (has_target) {
        tgt_copy = *target;
        risky_target = dyn_target_is_risky(&tgt_copy);
    }

    uint32_t pressed_id = 0u;
    float cx = 0.0f, cy = 0.0f;
    char down_cmd[96] = "", up_cmd[96] = "";

    if (has_target) {
        cx = tgt_copy.x + tgt_copy.w * 0.5f;
        cy = tgt_copy.y + tgt_copy.h * 0.5f;
        char hov_cmd[96];
        snprintf(hov_cmd, sizeof(hov_cmd), "hover %.1f %.1f", (double)cx, (double)cy);
        snprintf(down_cmd, sizeof(down_cmd), "pointer-down %.1f %.1f 0", (double)cx, (double)cy);
        if (risky_target) {
            snprintf(up_cmd, sizeof(up_cmd), "pointer-up 0.0 0.0 0");
        } else {
            snprintf(up_cmd, sizeof(up_cmd), "pointer-up %.1f %.1f 0", (double)cx, (double)cy);
        }

        (void)ctl_send(sock, hov_cmd, resp, sizeof(resp));
        if (ctl_send(sock, down_cmd, resp, sizeof(resp))) {
            const char *s = strchr(resp, '{');
            if (s) pressed_id = extract_span_u32(s + 1, resp + strlen(resp), "pressed", 0u);
        }
    }

    locator_list_t locs_down;
    memset(&locs_down, 0, sizeof(locs_down));
    (void)query_locators(sock, "interactive", &locs_down);

    int ticks_with_layout = 0;
    uint32_t total_lp_delta = 0u;
    bool dropped_mid_tick = false;
    char tick_cmd[32], tstep[48];
    snprintf(tick_cmd, sizeof(tick_cmd), "tick %d %d", DYN_TICK_MS, DYN_TICK_MS);
    snprintf(tstep, sizeof(tstep), "tick %d %d (x%d)", DYN_TICK_MS, DYN_TICK_MS, DYN_TICK_STEPS);

    for (int step = 0; step < DYN_TICK_STEPS; step++) {
        if (ctl_send(sock, tick_cmd, resp, sizeof(resp))) {
            const char *s = strchr(resp, '{');
            if (s) {
                const char *e = resp + strlen(resp);
                uint32_t d = extract_span_u32(s + 1, e, "layout_passes_delta", 0u);
                uint32_t pr = extract_span_u32(s + 1, e, "pressed", 0u);
                if (d > 0u) {
                    ticks_with_layout++;
                    total_lp_delta += d;
                }
                if (pressed_id != 0u && pr == 0u) dropped_mid_tick = true;
            }
        }
    }
    res->dyn_tick_layout_passes = (int)total_lp_delta;

    locator_list_t locs_after;
    memset(&locs_after, 0, sizeof(locs_after));
    (void)query_locators(sock, "interactive", &locs_after);

    char route_after[256] = "";
    (void)query_route(sock, route_after, sizeof(route_after));
    bool same_route = (strcmp(route_before, route_after) == 0);

    uint32_t pressed_before_up = 0u;
    bool pressed_alive = true;
    if (has_target) {
        if (ctl_send(sock, up_cmd, resp, sizeof(resp))) {
            const char *s = strchr(resp, '{');
            if (s) {
                const char *e = resp + strlen(resp);
                pressed_before_up = extract_span_u32(s + 1, e, "pressed_before_up", 0u);
                pressed_alive     = extract_span_bool(s + 1, e, "pressed_alive", false);
            }
        }
        bool target_survived = locator_list_has_id(&locs_after, tgt_copy.id);
        if (same_route && pressed_id != 0u &&
            (!pressed_alive || dropped_mid_tick || pressed_before_up != pressed_id || !target_survived)) {
            res->dyn_click_cancelled = true;
            uint32_t report_id = target_survived ? tgt_copy.id
                                                 : dyn_find_remount_replacement(&locs_after, &tgt_copy);
            char rstep[128], ctrl[128], msg[256];
            snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
            snprintf(ctrl, sizeof(ctrl), "%.30s:%.80s",
                     tgt_copy.role[0] ? tgt_copy.role : "button",
                     tgt_copy.label[0] ? tgt_copy.label : "<target>");
            snprintf(msg, sizeof(msg),
                     "In-flight click on '%.56s' (id=%u) cancelled mid-press during %dx%dms ticks "
                     "(pressed_before_up=%u, alive=%s)",
                     tgt_copy.label[0] ? tgt_copy.label : ctrl, tgt_copy.id,
                     DYN_TICK_STEPS, DYN_TICK_MS,
                     pressed_before_up, pressed_alive ? "true" : "false");
            const char *st[] = { rstep, down_cmd, tstep, up_cmd };
            record_defect_ex(res, sock, sdir, slug, "2.5.2", "CLICK_CANCELLED",
                             ctrl, report_id ? report_id : tgt_copy.id,
                             true, 0.0, 1.0, st, 4, msg);
        }
    }

    if (same_route) {
        dyn_check_remounts(sock, sdir, slug, &locs_down, &locs_after, res);
    }

    if (same_route && ticks_with_layout >= (DYN_TICK_STEPS - 2)) {
        char rstep[128], msg[256];
        snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
        snprintf(msg, sizeof(msg),
                 "Steady-state ticks forced layout on %d/%d steps (%u passes total; expected <= 2 settling passes)",
                 ticks_with_layout, DYN_TICK_STEPS, (unsigned)total_lp_delta);
        const char *st[] = { rstep, tstep };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "TICK_LAYOUT_THRASH",
                         "<route>", 0u, true, (double)ticks_with_layout, 2.0, st, 2, msg);
    }

    locator_list_free(&locs_after);
    locator_list_free(&locs_down);

    /* Restore theme, route, overlays & scroll cleanly before perf-smell, chaos & resize recovery */
    (void)ctl_send(sock, "hover 0 0", resp, sizeof(resp));
    restore_clean_route(sock, init_route, dark_before, routing_supported);

    perf_run_smell_gates(sock, sdir, slug, &locs_init, res);
    restore_clean_route(sock, init_route, dark_before, routing_supported);

    chaos_run_dynamic_gates(sock, sdir, slug, routing_supported, init_route,
                            dark_before, &locs_init, res);
    locator_list_free(&locs_init);

    dyn_run_resize_recovery(sock, sdir, slug, size_str, res);
}

#endif /* IGNI_CHECK_DYNAMIC_H */
