/*
 * tools/igni_check_perf.h — Automated Runtime Perf-Smell & Hover-Flash Gates
 *
 * Included by tools/igni_check_dynamic.h inside dyn_run_streaming_gate() so every
 * `igni audit --dynamic-gate` and `igni check` run catches render-loop perf smells
 * alongside WCAG defects with zero extra process spawns:
 *   1. INFINITE_EFFECT_LOOP / SIGNAL_STORM: effect cycle trips or runaway effect flushes.
 *   2. IDLE_WAKEUP_STORM:                   continuous layout/node/scope/effect churn at idle.
 *   3. HOVER_THRASH & HOVER_FLASH_DEFECT:   hover layout/node thrash + [0,24,72,160ms] alpha/luma flash.
 *   4. SCROLL_LAYOUT_THRASH:                scrolling forcing repeated full layout solves.
 *   5. TAB_SWITCH_THRASH:                   clicking role="tab" triggering reactive/node storm.
 */
#ifndef IGNI_CHECK_PERF_H
#define IGNI_CHECK_PERF_H

typedef struct {
    bool     ok;
    uint64_t signal_writes;
    uint64_t effect_runs;
    uint32_t effect_max_flush_depth;
    uint32_t effect_cycle_trips;
    uint64_t nodes_created;
    uint64_t nodes_destroyed;
    uint64_t scopes_created;
    uint64_t scopes_disposed;
    uint64_t layout_passes;
    uint64_t paint_dirty_frames;
    uint32_t active_frame_cbs;
    uint32_t active_anims;
} perf_snap_t;

static uint64_t perf_extract_u64(const char *s, const char *e, const char *key) {
    const char *v = json_find_key_in_span(s, e, key);
    if (!v) return 0u;
    return (uint64_t)strtoull(v, NULL, 10);
}

static double perf_extract_f64(const char *s, const char *e, const char *key) {
    const char *v = json_find_key_in_span(s, e, key);
    if (!v) return 0.0;
    return strtod(v, NULL);
}

static bool perf_query_snap(const char *sock, perf_snap_t *out) {
    memset(out, 0, sizeof(*out));
    char resp[1024];
    if (!ctl_send(sock, "perf", resp, sizeof(resp))) return false;
    const char *s = strchr(resp, '{');
    if (!s) return false;
    const char *e = resp + strlen(resp);
    out->ok                     = extract_span_bool(s + 1, e, "ok", false);
    out->signal_writes          = perf_extract_u64(s + 1, e, "signal_writes");
    out->effect_runs            = perf_extract_u64(s + 1, e, "effect_runs");
    out->effect_max_flush_depth = (uint32_t)perf_extract_u64(s + 1, e, "effect_max_flush_depth");
    out->effect_cycle_trips     = (uint32_t)perf_extract_u64(s + 1, e, "effect_cycle_trips");
    out->nodes_created          = perf_extract_u64(s + 1, e, "nodes_created");
    out->nodes_destroyed        = perf_extract_u64(s + 1, e, "nodes_destroyed");
    out->scopes_created         = perf_extract_u64(s + 1, e, "scopes_created");
    out->scopes_disposed        = perf_extract_u64(s + 1, e, "scopes_disposed");
    out->layout_passes          = perf_extract_u64(s + 1, e, "layout_passes");
    out->paint_dirty_frames     = perf_extract_u64(s + 1, e, "paint_dirty_frames");
    out->active_frame_cbs       = (uint32_t)perf_extract_u64(s + 1, e, "active_frame_cbs");
    out->active_anims           = (uint32_t)perf_extract_u64(s + 1, e, "active_anims");
    return out->ok;
}

static bool perf_query_node_bg(const char *sock, uint32_t id, double *out_luma, double *out_alpha) {
    char cmd[64], resp[512];
    snprintf(cmd, sizeof(cmd), "node-bg %u", id);
    if (!ctl_send(sock, cmd, resp, sizeof(resp))) return false;
    const char *s = strchr(resp, '{');
    if (!s) return false;
    const char *e = resp + strlen(resp);
    if (!extract_span_bool(s + 1, e, "ok", false)) return false;
    if (out_luma)  *out_luma  = perf_extract_f64(s + 1, e, "luma");
    if (out_alpha) *out_alpha = perf_extract_f64(s + 1, e, "a");
    return true;
}

static void perf_run_smell_gates(const char *sock, const char *sdir, const char *slug,
                                 const locator_list_t *locs, route_result_t *res) {
    char resp[1024], rstep[128];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);

    perf_snap_t p_init;
    if (!perf_query_snap(sock, &p_init)) return;

    /* 1. INFINITE_EFFECT_LOOP: any cycle breaker trip during route mount or streaming ticks */
    if (p_init.effect_cycle_trips > 0u) {
        char msg[240];
        snprintf(msg, sizeof(msg),
                 "Reactive effect cycle breaker tripped %u time(s) (max flush depth %u); "
                 "break signal->effect->signal loop with ig_memo_* or IG_UNTRACK",
                 p_init.effect_cycle_trips, p_init.effect_max_flush_depth);
        const char *st[] = { rstep, "perf" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "INFINITE_EFFECT_LOOP",
                         "<reactive-graph>", 0u, true,
                         (double)p_init.effect_cycle_trips, 0.0, st, 2, msg);
    }

    /* 2. IDLE_WAKEUP_STORM: 12 idle 16ms frames with no input (park pointer at 0,0) */
    (void)ctl_send(sock, "hover 0 0", resp, sizeof(resp));
    (void)ctl_send(sock, "tick 240 60", resp, sizeof(resp)); /* let enter anims settle */

    int idle_churn_ticks = 0;
    int idle_layout_ticks = 0;
    uint64_t max_eff_delta = 0u;
    uint32_t cycles_before = p_init.effect_cycle_trips;
    perf_snap_t p_idle0;
    (void)perf_query_snap(sock, &p_idle0);

    for (int k = 0; k < 12; k++) {
        if (ctl_send(sock, "tick 16 16", resp, sizeof(resp))) {
            const char *s = strchr(resp, '{');
            if (s) {
                const char *e = resp + strlen(resp);
                uint64_t lpd = perf_extract_u64(s + 1, e, "layout_passes_delta");
                uint64_t efd = perf_extract_u64(s + 1, e, "effect_runs_delta");
                uint64_t ncd = perf_extract_u64(s + 1, e, "nodes_created_delta");
                uint64_t sdd = perf_extract_u64(s + 1, e, "scopes_disposed_delta");
                if (lpd > 0u) idle_layout_ticks++;
                if (ncd > 0u || sdd > 0u) idle_churn_ticks++;
                if (efd > max_eff_delta) max_eff_delta = efd;
            }
        }
    }
    perf_snap_t p_idle1;
    (void)perf_query_snap(sock, &p_idle1);

    if (p_idle1.effect_cycle_trips > cycles_before) {
        char msg[240];
        snprintf(msg, sizeof(msg),
                 "Reactive effect cycle tripped during idle frames (%u trips)",
                 p_idle1.effect_cycle_trips - cycles_before);
        const char *st[] = { rstep, "tick 16 16 (x12)", "perf" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "INFINITE_EFFECT_LOOP",
                         "<idle-loop>", 0u, true,
                         (double)(p_idle1.effect_cycle_trips - cycles_before), 0.0, st, 3, msg);
    } else if (max_eff_delta > 64u) {
        char msg[240];
        snprintf(msg, sizeof(msg),
                 "Idle signal storm: single 16ms tick triggered %llu effect runs (> 64)",
                 (unsigned long long)max_eff_delta);
        const char *st[] = { rstep, "tick 16 16 (x12)", "perf" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "SIGNAL_STORM",
                         "<idle-loop>", 0u, true, (double)max_eff_delta, 64.0, st, 3, msg);
    }

    if (idle_churn_ticks >= 8 || idle_layout_ticks >= 10) {
        char msg[256];
        snprintf(msg, sizeof(msg),
                 "Idle wakeup storm: 12 idle frames caused structural churn on %d/12 ticks and layout on %d/12 ticks",
                 idle_churn_ticks, idle_layout_ticks);
        const char *st[] = { rstep, "hover 0 0", "tick 16 16 (x12)", "perf" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "IDLE_WAKEUP_STORM",
                         "<idle-loop>", 0u, true,
                         (double)(idle_churn_ticks > idle_layout_ticks ? idle_churn_ticks : idle_layout_ticks),
                         2.0, st, 4, msg);
    }

    /* 3. HOVER_THRASH & HOVER_FLASH_DEFECT: sample up to 4 visible interactive controls across [0,24,72,160ms] */
    int hover_tested = 0;
    for (int i = 0; i < locs->count && hover_tested < 4; i++) {
        const locator_t *L = &locs->items[i];
        if (!L->in_viewport || L->disabled || L->id == 0u || L->w < 20.0f || L->h < 20.0f) continue;
        if (control_should_skip(L)) continue;
        if (strcmp(L->role, "button") != 0 && strcmp(L->role, "tab") != 0 &&
            strcmp(L->role, "listitem") != 0 && strcmp(L->role, "link") != 0) continue;

        double luma0 = 0.0, a0 = 0.0;
        if (!perf_query_node_bg(sock, L->id, &luma0, &a0)) continue;
        hover_tested++;

        perf_snap_t ph0;
        (void)perf_query_snap(sock, &ph0);

        char hcmd[96];
        snprintf(hcmd, sizeof(hcmd), "hover %.1f %.1f",
                 (double)(L->x + L->w * 0.5f), (double)(L->y + L->h * 0.5f));
        (void)ctl_send(sock, hcmd, resp, sizeof(resp));

        double lumas[4]  = { luma0, luma0, luma0, luma0 };
        double alphas[4] = { a0, a0, a0, a0 };
        (void)perf_query_node_bg(sock, L->id, &lumas[0], &alphas[0]);

        static const char *const k_steps[3] = { "tick 24 24", "tick 48 48", "tick 88 88" };
        bool any_tooltip = false;
        for (int s = 0; s < 3; s++) {
            if (ctl_send(sock, k_steps[s], resp, sizeof(resp))) {
                const char *js = strchr(resp, '{');
                if (js && extract_span_bool(js + 1, resp + strlen(resp), "tooltip_visible", false)) {
                    any_tooltip = true;
                }
            }
            (void)perf_query_node_bg(sock, L->id, &lumas[s + 1], &alphas[s + 1]);
        }

        perf_snap_t ph1;
        (void)perf_query_snap(sock, &ph1);
        uint64_t h_lp = (ph1.layout_passes >= ph0.layout_passes) ? (ph1.layout_passes - ph0.layout_passes) : 0u;
        uint64_t h_nc = (ph1.nodes_created >= ph0.nodes_created) ? (ph1.nodes_created - ph0.nodes_created) : 0u;

        char ctrl[128];
        snprintf(ctrl, sizeof(ctrl), "%.30s:%.80s",
                 L->role[0] ? L->role : "control", L->label[0] ? L->label : "<unlabeled>");

        if (!any_tooltip && (h_lp > 2u || h_nc > 8u)) {
            char msg[240];
            snprintf(msg, sizeof(msg),
                     "Hover over '%.56s' caused render thrash (%llu layout passes, %llu nodes created); "
                     "use paint-only hover tokens & GPU transforms",
                     L->label[0] ? L->label : ctrl,
                     (unsigned long long)h_lp, (unsigned long long)h_nc);
            const char *st[] = { rstep, hcmd, "tick 160 24", "perf" };
            record_defect_ex(res, sock, sdir, slug, "2.2.2", "HOVER_THRASH",
                             ctrl, L->id, true, (double)h_lp, 0.0, st, 4, msg);
        }

        /* Opaque-to-translucent alpha drop or mid-transition luminance flash */
        bool alpha_drop = (a0 >= 0.50) && (alphas[1] < 0.40 || alphas[2] < 0.40 || alphas[3] < 0.40);
        double lo_luma = (luma0 < lumas[3] ? luma0 : lumas[3]) - 0.12;
        double hi_luma = (luma0 > lumas[3] ? luma0 : lumas[3]) + 0.12;
        bool luma_flash = (a0 >= 0.50 && alphas[3] >= 0.50) &&
                          (lumas[1] < lo_luma || lumas[1] > hi_luma ||
                           lumas[2] < lo_luma || lumas[2] > hi_luma);
        if (alpha_drop || luma_flash) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Hover visual flash on '%.50s': %s (a: %.2f->%.2f->%.2f, luma: %.2f->%.2f->%.2f)",
                     L->label[0] ? L->label : ctrl,
                     alpha_drop ? "opaque surface dropped to translucent hover alpha"
                                : "non-monotonic mid-transition luminance overshoot",
                     a0, alphas[1], alphas[3], luma0, lumas[1], lumas[3]);
            const char *st[] = { rstep, hcmd, "node-bg" };
            record_defect_ex(res, sock, sdir, slug, "2.3.1", "HOVER_FLASH_DEFECT",
                             ctrl, L->id, true, lumas[1], lumas[3], st, 3, msg);
        }

        (void)ctl_send(sock, "hover 0 0", resp, sizeof(resp));
        (void)ctl_send(sock, "tick 200 100", resp, sizeof(resp));
    }

    /* 4. SCROLL_LAYOUT_THRASH: scrolling primary scroll container must not trigger repeated full layout solves */
    {
        char sresp[2048];
        if (ctl_send(sock, "scroll-info", sresp, sizeof(sresp))) {
            const char *mxp = strstr(sresp, "\"max_y\":");
            double max_y = mxp ? strtod(mxp + 8, NULL) : 0.0;
            if (max_y > 24.0) {
                perf_snap_t ps0, ps1;
                (void)perf_query_snap(sock, &ps0);
                (void)ctl_send(sock, "scroll 0 60", resp, sizeof(resp));
                (void)ctl_send(sock, "scroll 0 -60", resp, sizeof(resp));
                (void)perf_query_snap(sock, &ps1);
                uint64_t slp = (ps1.layout_passes >= ps0.layout_passes)
                             ? (ps1.layout_passes - ps0.layout_passes) : 0u;
                if (slp > 2u) {
                    char msg[240];
                    snprintf(msg, sizeof(msg),
                             "Scrolling triggered %llu full layout solves (expected <= 2; scroll is O(children) paint-only)",
                             (unsigned long long)slp);
                    const char *st[] = { rstep, "scroll 0 60", "scroll 0 -60", "perf" };
                    record_defect_ex(res, sock, sdir, slug, "2.2.2", "SCROLL_LAYOUT_THRASH",
                                     "<scroll>", 0u, true, (double)slp, 2.0, st, 4, msg);
                }
            }
        }
    }

    /* 5. TAB_SWITCH_THRASH: clicking an inactive role="tab" must not cause effect/node storm */
    {
        const locator_t *orig_tab = NULL;
        const locator_t *alt_tab  = NULL;
        for (int i = 0; i < locs->count; i++) {
            const locator_t *L = &locs->items[i];
            if (!L->in_viewport || L->disabled || strcmp(L->role, "tab") != 0) continue;
            if (control_should_skip(L)) continue;
            if (L->checked && !orig_tab) orig_tab = L;
            else if (!L->checked && !alt_tab) alt_tab = L;
        }
        if (alt_tab) {
            perf_snap_t pt0, pt1;
            (void)perf_query_snap(sock, &pt0);
            char ccmd[96];
            snprintf(ccmd, sizeof(ccmd), "click %.1f %.1f",
                     (double)(alt_tab->x + alt_tab->w * 0.5f),
                     (double)(alt_tab->y + alt_tab->h * 0.5f));
            (void)ctl_send(sock, ccmd, resp, sizeof(resp));
            (void)perf_query_snap(sock, &pt1);
            uint64_t tef = (pt1.effect_runs >= pt0.effect_runs) ? (pt1.effect_runs - pt0.effect_runs) : 0u;
            uint32_t tcy = (pt1.effect_cycle_trips >= pt0.effect_cycle_trips)
                         ? (pt1.effect_cycle_trips - pt0.effect_cycle_trips) : 0u;
            if (tcy > 0u || tef > 192u) {
                char ctrl[128], msg[240];
                snprintf(ctrl, sizeof(ctrl), "tab:%.80s",
                         alt_tab->label[0] ? alt_tab->label : "<tab>");
                snprintf(msg, sizeof(msg),
                         "Tab switch to '%.56s' caused reactive storm (%llu effect runs, %u cycle trips)",
                         alt_tab->label[0] ? alt_tab->label : ctrl,
                         (unsigned long long)tef, tcy);
                const char *st[] = { rstep, ccmd, "perf" };
                record_defect_ex(res, sock, sdir, slug, "2.2.2", "TAB_SWITCH_THRASH",
                                 ctrl, alt_tab->id, true, (double)tef, 192.0, st, 3, msg);
            }
            if (orig_tab) {
                snprintf(ccmd, sizeof(ccmd), "click %.1f %.1f",
                         (double)(orig_tab->x + orig_tab->w * 0.5f),
                         (double)(orig_tab->y + orig_tab->h * 0.5f));
                (void)ctl_send(sock, ccmd, resp, sizeof(resp));
            }
        }
    }
}

#endif /* IGNI_CHECK_PERF_H */
