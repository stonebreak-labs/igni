/*
 * tools/igni_check_chaos.h — v0.5.0-M5 Item 38 Async Chaos, Menu-Toggle, Action-Idempotency,
 *                            Stale-Toast-On-Remount & Shader-Temporal-Jitter Gate
 *
 * Included by tools/igni_check_dynamic.h inside dyn_run_streaming_gate() (zero extra process
 * spawns, reusing the already-booted warm headless worker over --ctl-sock):
 *   1. MENU_TOGGLE_FLICKER:    Re-clicking an open menu trigger must close cleanly (no reopen).
 *   2. MENU_ORPHANED_ON_TICK:  Open context menu must survive 10x33ms (30 Hz) ticks + chaos
 *                              without vanishing or jumping to (0, 0).
 *   3. ACTION_NOT_IDEMPOTENT / DUPLICATE_TOAST: Rapid 16ms double-click on safe action buttons
 *                              must not stack duplicate active toasts or double-dispatch busy actions.
 *   4. STALE_TOAST_ON_REMOUNT: Expired toasts must not replay when the view/route remounts.
 *   5. SHADER_TEMPORAL_JITTER: Active IG_SHADER_CANVAS nodes stepped 8 frames at 30 Hz (33ms)
 *                              must not exhibit NaN/blackout collapses, violent strobe reversals,
 *                              or single-frame phase-snap spikes.
 */
#ifndef IGNI_CHECK_CHAOS_H
#define IGNI_CHECK_CHAOS_H

#define CHAOS_MAX_MENUS    16
#define CHAOS_MAX_ALERTS   16
#define CHAOS_MAX_BUSY     32
#define CHAOS_MAX_SHADERS  8
#define CHAOS_MAX_SEEN     16
#define CHAOS_SH_GRID_W    48
#define CHAOS_SH_GRID_H    32
#define CHAOS_SH_MAX_PX    (CHAOS_SH_GRID_W * CHAOS_SH_GRID_H)

typedef struct {
    uint32_t id;
    float    x, y, w, h;
    char     label[96];
} chaos_rect_node_t;

typedef struct {
    uint32_t id;
    bool     is_toast;
    char     label[128];
} chaos_alert_t;

typedef struct {
    float             vp_w, vp_h;
    chaos_rect_node_t menus[CHAOS_MAX_MENUS];
    int               menu_count;
    chaos_alert_t     alerts[CHAOS_MAX_ALERTS];
    int               alert_count;
    uint32_t          busy_ids[CHAOS_MAX_BUSY];
    int               busy_count;
    chaos_rect_node_t shaders[CHAOS_MAX_SHADERS];
    int               shader_count;
} chaos_tree_snap_t;

/* ==================== Tree Snapshot Extractor ==================== */

static const char *chaos_parse_tree_rec(const char *p, const char *end, bool in_toast_stack,
                                        bool is_root, chaos_tree_snap_t *out) {
    while (p < end && isspace((unsigned char)*p)) p++;
    if (p >= end || *p != '{') return p;

    const char *obj_s = p + 1;
    const char *q = obj_s;
    int brace = 1;
    while (q < end && brace > 0) {
        if (*q == '"') { q = json_skip_string(q); continue; }
        if (*q == '{') brace++;
        else if (*q == '}') brace--;
        q++;
    }
    const char *obj_e = (brace == 0) ? (q - 1) : q;

    uint32_t id = extract_span_u32(obj_s, obj_e, "id", 0u);
    char role[32] = "", kind[24] = "", label[128] = "";
    (void)extract_span_str(obj_s, obj_e, "role", role, sizeof(role));
    (void)extract_span_str(obj_s, obj_e, "kind", kind, sizeof(kind));
    (void)extract_span_str(obj_s, obj_e, "label", label, sizeof(label));
    bool hidden = extract_span_bool(obj_s, obj_e, "hidden", false);
    bool in_vp  = extract_span_bool(obj_s, obj_e, "in_viewport", false);
    bool busy   = extract_span_bool(obj_s, obj_e, "busy", false);
    int  z      = extract_span_int(obj_s, obj_e, "z", 0);
    float rx = 0.0f, ry = 0.0f, rw = 0.0f, rh = 0.0f;
    (void)extract_span_rect4(obj_s, obj_e, "rect", &rx, &ry, &rw, &rh);
    float vx = rx, vy = ry, vw = rw, vh = rh;
    (void)extract_span_rect4(obj_s, obj_e, "vis", &vx, &vy, &vw, &vh);

    if (is_root && rw > 1.0f && rh > 1.0f) {
        out->vp_w = rw;
        out->vp_h = rh;
    }

    bool child_toast_stack = in_toast_stack || (z >= 1700);
    if (!hidden) {
        if (busy && out->busy_count < CHAOS_MAX_BUSY) {
            out->busy_ids[out->busy_count++] = id;
        }
        if (strcmp(role, "menu") == 0 && rw > 4.0f && rh > 4.0f &&
            out->menu_count < CHAOS_MAX_MENUS) {
            chaos_rect_node_t *m = &out->menus[out->menu_count++];
            m->id = id; m->x = rx; m->y = ry; m->w = rw; m->h = rh;
            snprintf(m->label, sizeof(m->label), "%.95s", label);
        }
        if (strcmp(role, "alert") == 0 && rw > 4.0f && rh > 4.0f &&
            out->alert_count < CHAOS_MAX_ALERTS) {
            chaos_alert_t *a = &out->alerts[out->alert_count++];
            a->id = id;
            a->is_toast = in_toast_stack || (z >= 1600) ||
                          (strstr(obj_s, "Dismiss notification") != NULL &&
                           strstr(obj_s, "Dismiss notification") < obj_e);
            snprintf(a->label, sizeof(a->label), "%.127s", label);
        }
        if (strcmp(kind, "shader") == 0 && in_vp && vw >= 16.0f && vh >= 16.0f &&
            out->shader_count < CHAOS_MAX_SHADERS) {
            chaos_rect_node_t *s = &out->shaders[out->shader_count++];
            s->id = id; s->x = vx; s->y = vy; s->w = vw; s->h = vh;
            snprintf(s->label, sizeof(s->label), "%.95s", label);
        }
    }

    const char *ch = json_find_key_in_span(obj_s, obj_e, "children");
    if (ch && *ch == '[') {
        const char *cp = ch + 1;
        while (cp < obj_e) {
            while (cp < obj_e && (isspace((unsigned char)*cp) || *cp == ',')) cp++;
            if (cp >= obj_e || *cp == ']') break;
            if (*cp != '{') break;
            const char *next = chaos_parse_tree_rec(cp, obj_e, child_toast_stack, false, out);
            if (next <= cp) break;
            cp = next;
        }
    }
    return q;
}

static bool chaos_query_tree_snap(const char *sock, chaos_tree_snap_t *out) {
    memset(out, 0, sizeof(*out));
    char *tree = ctl_send_dyn(sock, "tree", NULL);
    if (!tree) return false;
    (void)chaos_parse_tree_rec(tree, tree + strlen(tree), false, true, out);
    free(tree);
    return true;
}

static bool chaos_snap_has_busy(const chaos_tree_snap_t *s, uint32_t id) {
    for (int i = 0; i < s->busy_count; i++) {
        if (s->busy_ids[i] == id) return true;
    }
    return false;
}

static bool chaos_snap_has_alert_label(const chaos_tree_snap_t *s, const char *lbl, bool toast_only) {
    if (!lbl || !lbl[0]) return false;
    for (int i = 0; i < s->alert_count; i++) {
        if (toast_only && !s->alerts[i].is_toast) continue;
        if (strcmp(s->alerts[i].label, lbl) == 0) return true;
    }
    return false;
}

static void chaos_record_seen_toasts(const chaos_tree_snap_t *s,
                                     char seen[][128], int *seen_cnt) {
    for (int i = 0; i < s->alert_count && *seen_cnt < CHAOS_MAX_SEEN; i++) {
        if (!s->alerts[i].is_toast || !s->alerts[i].label[0]) continue;
        bool dup = false;
        for (int j = 0; j < *seen_cnt; j++) {
            if (strcmp(seen[j], s->alerts[i].label) == 0) { dup = true; break; }
        }
        if (!dup) {
            snprintf(seen[*seen_cnt], 128u, "%.127s", s->alerts[i].label);
            (*seen_cnt)++;
        }
    }
}

/* ==================== 1. Menu Trigger-Toggle & 30 Hz Tick Anchor Survival ==================== */

static bool chaos_label_is_menu_trigger(const char *lbl) {
    if (!lbl || !lbl[0]) return false;
    if (dyn_label_is_risky(lbl) || str_icontains(lbl, "navigation") ||
        str_icontains(lbl, "toggle notes")) {
        return false;
    }
    return str_icontains(lbl, "menu") || str_icontains(lbl, "more") ||
           str_icontains(lbl, "options") || str_icontains(lbl, "actions") ||
           str_icontains(lbl, "context") || strstr(lbl, "...") != NULL;
}

static void chaos_verify_open_menu_ticks(const char *sock, const char *sdir, const char *slug,
                                         const char *rstep, const char *open_cmd,
                                         const locator_t *trig, const chaos_tree_snap_t *base,
                                         const chaos_tree_snap_t *s_open, bool test_reclick,
                                         route_result_t *res) {
    const chaos_rect_node_t *m0 = &s_open->menus[s_open->menu_count - 1];
    char resp[512];
    for (int step = 0; step < 10; step++) {
        (void)ctl_send(sock, "tick 33 33", resp, sizeof(resp));
    }

    chaos_tree_snap_t s_tick;
    (void)chaos_query_tree_snap(sock, &s_tick);

    char ctrl[128], msg[256];
    snprintf(ctrl, sizeof(ctrl), "%.30s:%.80s",
             trig->role[0] ? trig->role : "button", trig->label[0] ? trig->label : "<menu>");

    if (s_tick.menu_count <= base->menu_count) {
        snprintf(msg, sizeof(msg),
                 "Open context menu for '%.56s' vanished unexpectedly during 10x33ms (30 Hz) live ticks",
                 trig->label[0] ? trig->label : ctrl);
        const char *st[] = { rstep, open_cmd, "tick 33 33 (x10)" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "MENU_ORPHANED_ON_TICK",
                         ctrl, trig->id, false, 0.0, 0.0, st, 3, msg);
        return;
    }

    const chaos_rect_node_t *m1 = &s_tick.menus[s_tick.menu_count - 1];
    float dx = m1->x - m0->x; if (dx < 0.0f) dx = -dx;
    float dy = m1->y - m0->y; if (dy < 0.0f) dy = -dy;
    bool jumped_origin = ((m0->x > 12.0f || m0->y > 12.0f) && m1->x <= 2.0f && m1->y <= 2.0f);
    if (jumped_origin || dx > 80.0f || dy > 80.0f) {
        snprintf(msg, sizeof(msg),
                 "Open context menu jumped from (%.0f,%.0f) to (%.0f,%.0f) during 30 Hz live ticks (orphaned anchor)",
                 (double)m0->x, (double)m0->y, (double)m1->x, (double)m1->y);
        const char *st[] = { rstep, open_cmd, "tick 33 33 (x10)" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "MENU_ORPHANED_ON_TICK",
                         ctrl, m1->id, false, 0.0, 0.0, st, 3, msg);
    }

    if (test_reclick) {
        (void)ctl_send(sock, open_cmd, resp, sizeof(resp));
        chaos_tree_snap_t s_re;
        (void)chaos_query_tree_snap(sock, &s_re);
        if (s_re.menu_count > base->menu_count) {
            snprintf(msg, sizeof(msg),
                     "Re-clicking menu trigger '%.56s' left context menu open (press-close / click-reopen flicker)",
                     trig->label[0] ? trig->label : ctrl);
            const char *st[] = { rstep, open_cmd, open_cmd };
            record_defect_ex(res, sock, sdir, slug, "2.5.2", "MENU_TOGGLE_FLICKER",
                             ctrl, trig->id, false, 0.0, 0.0, st, 3, msg);
        }
    }

    (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
}

static void chaos_check_menus(const char *sock, const char *sdir, const char *slug,
                              const locator_list_t *locs, const chaos_tree_snap_t *base,
                              route_result_t *res) {
    char rstep[128], resp[512];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);

    int tried = 0;
    bool found_menu = false;
    for (int i = 0; i < locs->count && tried < 4; i++) {
        const locator_t *L = &locs->items[i];
        if (!L->in_viewport || L->disabled || L->w < 12.0f || L->h < 12.0f) continue;
        if (control_should_skip(L) || strcmp(L->role, "button") != 0) continue;
        if (!chaos_label_is_menu_trigger(L->label)) continue;
        tried++;

        char cmd[96];
        snprintf(cmd, sizeof(cmd), "click %.1f %.1f",
                 (double)(L->x + L->w * 0.5f), (double)(L->y + L->h * 0.5f));
        (void)ctl_send(sock, cmd, resp, sizeof(resp));
        chaos_tree_snap_t s_open;
        (void)chaos_query_tree_snap(sock, &s_open);
        if (s_open.menu_count > base->menu_count) {
            found_menu = true;
            chaos_verify_open_menu_ticks(sock, sdir, slug, rstep, cmd, L, base, &s_open, true, res);
            break;
        }
        (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
    }

    if (found_menu) return;

    /* Fallback: probe up to 2 rows/listitems with right-click to check 30 Hz menu anchor survival */
    int rtried = 0;
    for (int i = 0; i < locs->count && rtried < 2; i++) {
        const locator_t *L = &locs->items[i];
        if (!L->in_viewport || L->disabled || L->w < 12.0f || L->h < 12.0f) continue;
        if (control_should_skip(L) || dyn_label_is_risky(L->label)) continue;
        if (strcmp(L->role, "listitem") != 0 && strcmp(L->role, "row") != 0) continue;
        rtried++;

        char cmd[96];
        snprintf(cmd, sizeof(cmd), "rclick %.1f %.1f",
                 (double)(L->x + L->w * 0.5f), (double)(L->y + L->h * 0.5f));
        (void)ctl_send(sock, cmd, resp, sizeof(resp));
        chaos_tree_snap_t s_open;
        (void)chaos_query_tree_snap(sock, &s_open);
        if (s_open.menu_count > base->menu_count) {
            chaos_verify_open_menu_ticks(sock, sdir, slug, rstep, cmd, L, base, &s_open, false, res);
            break;
        }
    }
}

/* ==================== 2. Rapid 16ms Double-Click Idempotency & Duplicate Toasts ==================== */

static bool chaos_alerts_counter_twins(const char *a, const char *b) {
    if (!a || !b || !a[0] || !b[0]) return false;
    if (strcmp(a, b) == 0) return true;
    size_t i = 0u;
    while (a[i] && b[i] && a[i] == b[i]) i++;
    if (i < 6u) return false;
    const char *ra = a + i, *rb = b + i;
    while (*ra && (*ra == '#' || *ra == '(' || *ra == ')' || *ra == ' ')) ra++;
    while (*rb && (*rb == '#' || *rb == '(' || *rb == ')' || *rb == ' ')) rb++;
    if (!isdigit((unsigned char)*ra) || !isdigit((unsigned char)*rb)) return false;
    while (*ra && (isdigit((unsigned char)*ra) || *ra == ')')) ra++;
    while (*rb && (isdigit((unsigned char)*rb) || *rb == ')')) rb++;
    return *ra == '\0' && *rb == '\0';
}

static bool chaos_find_duplicate_alert(const chaos_tree_snap_t *s, const chaos_tree_snap_t *prev,
                                       bool allow_counter_twins, char *out_lbl, size_t cap) {
    for (int i = 0; i < s->alert_count; i++) {
        if (!s->alerts[i].label[0]) continue;
        for (int j = i + 1; j < s->alert_count; j++) {
            if (!s->alerts[j].label[0]) continue;
            bool both_toasts = s->alerts[i].is_toast && s->alerts[j].is_toast;
            bool exact = (strcmp(s->alerts[i].label, s->alerts[j].label) == 0);
            if (exact) {
                if (!both_toasts) {
                    int cur_c = 0, prev_c = 0;
                    for (int k = 0; k < s->alert_count; k++) {
                        if (strcmp(s->alerts[k].label, s->alerts[i].label) == 0) cur_c++;
                    }
                    if (prev) {
                        for (int k = 0; k < prev->alert_count; k++) {
                            if (strcmp(prev->alerts[k].label, s->alerts[i].label) == 0) prev_c++;
                        }
                    }
                    if (cur_c <= prev_c) continue;
                }
                snprintf(out_lbl, cap, "%.127s", s->alerts[i].label);
                return true;
            }
            bool twin = allow_counter_twins && both_toasts &&
                        chaos_alerts_counter_twins(s->alerts[i].label, s->alerts[j].label) &&
                        (!prev || (!chaos_snap_has_alert_label(prev, s->alerts[i].label, false) &&
                                   !chaos_snap_has_alert_label(prev, s->alerts[j].label, false)));
            if (twin) {
                snprintf(out_lbl, cap, "%.127s", s->alerts[i].label);
                return true;
            }
        }
    }
    return false;
}

static bool chaos_is_safe_action_btn(const locator_t *L) {
    if (!L->in_viewport || L->disabled || L->w < 12.0f || L->h < 12.0f) return false;
    if (control_should_skip(L) || dyn_target_is_risky(L)) return false;
    if (strcmp(L->role, "button") != 0) return false;
    if (label_hints_overlay(L->label) || chaos_label_is_menu_trigger(L->label)) return false;
    return true;
}

static void chaos_check_double_click_idempotency(const char *sock, const char *sdir,
                                                 const char *slug, const locator_list_t *locs,
                                                 char seen_toasts[][128], int *seen_cnt,
                                                 route_result_t *res) {
    char rstep[128], resp[512];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);

    int tested = 0;
    for (int i = 0; i < locs->count && tested < 4; i++) {
        const locator_t *B = &locs->items[i];
        if (!chaos_is_safe_action_btn(B)) continue;
        tested++;

        chaos_tree_snap_t s0, s1, s2, s3;
        (void)chaos_query_tree_snap(sock, &s0);
        chaos_record_seen_toasts(&s0, seen_toasts, seen_cnt);

        float cx = B->x + B->w * 0.5f, cy = B->y + B->h * 0.5f;
        char dn[96], up[96];
        snprintf(dn, sizeof(dn), "pointer-down %.1f %.1f 0", (double)cx, (double)cy);
        snprintf(up, sizeof(up), "pointer-up %.1f %.1f 0", (double)cx, (double)cy);

        /* Rapid back-to-back double-click (dt = 16ms) */
        (void)ctl_send(sock, dn, resp, sizeof(resp));
        (void)ctl_send(sock, up, resp, sizeof(resp));
        (void)chaos_query_tree_snap(sock, &s1);
        chaos_record_seen_toasts(&s1, seen_toasts, seen_cnt);
        bool busy_after1 = chaos_snap_has_busy(&s1, B->id);

        (void)ctl_send(sock, "tick 16 16", resp, sizeof(resp));
        (void)ctl_send(sock, dn, resp, sizeof(resp));
        (void)ctl_send(sock, up, resp, sizeof(resp));
        (void)chaos_query_tree_snap(sock, &s2);
        chaos_record_seen_toasts(&s2, seen_toasts, seen_cnt);

        (void)ctl_send(sock, "tick 400 100", resp, sizeof(resp));
        (void)chaos_query_tree_snap(sock, &s3);
        chaos_record_seen_toasts(&s3, seen_toasts, seen_cnt);

        char ctrl[128], dup_lbl[128] = "", msg[256];
        snprintf(ctrl, sizeof(ctrl), "button:%.80s", B->label[0] ? B->label : "<button>");

        if (chaos_find_duplicate_alert(&s2, &s0, true, dup_lbl, sizeof(dup_lbl)) ||
            chaos_find_duplicate_alert(&s3, &s0, true, dup_lbl, sizeof(dup_lbl))) {
            snprintf(msg, sizeof(msg),
                     "Rapid 16ms double-click on '%.48s' stacked duplicate active toasts ('%.64s'); use ig_action_t / ig_toast_push_keyed",
                     B->label[0] ? B->label : ctrl, dup_lbl);
            const char *st[] = { rstep, dn, up, "tick 16 16", dn, up };
            record_defect_ex(res, sock, sdir, slug, "3.3.4", "DUPLICATE_TOAST",
                             ctrl, B->id, false, 0.0, 0.0, st, 6, msg);
        }

        if (busy_after1 && (s2.alert_count > s1.alert_count ||
                            chaos_find_duplicate_alert(&s3, &s0, true, dup_lbl, sizeof(dup_lbl)))) {
            snprintf(msg, sizeof(msg),
                     "Busy action button '%.48s' dispatched a second mutation/toast on rapid 16ms double-click",
                     B->label[0] ? B->label : ctrl);
            const char *st[] = { rstep, dn, up, "tick 16 16", dn, up };
            record_defect_ex(res, sock, sdir, slug, "3.3.4", "ACTION_NOT_IDEMPOTENT",
                             ctrl, B->id, false, 0.0, 0.0, st, 6, msg);
        }

        (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
    }
}

/* ==================== 3. Stale Toast Replay On Remount ==================== */

static void chaos_check_stale_toast_on_remount(const char *sock, const char *sdir,
                                               const char *slug, bool routing_supported,
                                               const char *init_route,
                                               char seen_toasts[][128], int seen_cnt,
                                               route_result_t *res) {
    if (seen_cnt <= 0) return;

    char resp[512];
    (void)ctl_send(sock, "wait 6000 1000", resp, sizeof(resp));

    chaos_tree_snap_t s_exp;
    (void)chaos_query_tree_snap(sock, &s_exp);

    char expired[CHAOS_MAX_SEEN][128];
    int exp_cnt = 0;
    for (int i = 0; i < seen_cnt; i++) {
        if (!chaos_snap_has_alert_label(&s_exp, seen_toasts[i], true)) {
            snprintf(expired[exp_cnt++], 128u, "%.127s", seen_toasts[i]);
        }
    }
    if (exp_cnt == 0) return;

    const char *ret_route = (init_route && init_route[0]) ? init_route : "/";
    bool can_route = routing_supported;
    if (!can_route && ctl_send(sock, "route \"/__ig_chaos_reopen\"", resp, sizeof(resp)) &&
        strstr(resp, "\"ok\":true") != NULL) {
        can_route = true;
    } else if (can_route) {
        (void)ctl_send(sock, "route \"/__ig_chaos_reopen\"", resp, sizeof(resp));
    }
    if (!can_route) return;

    char rcmd[320];
    snprintf(rcmd, sizeof(rcmd), "route \"%.250s\"", ret_route);
    (void)ctl_send(sock, rcmd, resp, sizeof(resp));
    (void)ctl_send(sock, "tick 64 64", resp, sizeof(resp));

    chaos_tree_snap_t s_re;
    (void)chaos_query_tree_snap(sock, &s_re);

    char rstep[128];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
    for (int i = 0; i < exp_cnt; i++) {
        if (chaos_snap_has_alert_label(&s_re, expired[i], true)) {
            char msg[256];
            snprintf(msg, sizeof(msg),
                     "Expired toast '%.80s' replayed after view/route remount; use ig_toast_push_keyed() / ig_action_t",
                     expired[i]);
            const char *st[] = { rstep, "wait 6000 1000", "route \"/__ig_chaos_reopen\"", rcmd };
            record_defect_ex(res, sock, sdir, slug, "2.2.2", "STALE_TOAST_ON_REMOUNT",
                             expired[i], 0u, false, 0.0, 0.0, st, 4, msg);
            break;
        }
    }
}

/* ==================== 4. 8-Frame 30 Hz Shader Temporal-Jitter Gate ==================== */

typedef struct {
    uint8_t rgb[CHAOS_SH_MAX_PX * 3];
    int     count;
    double  mean_luma;
    double  zero_frac;
    double  cx, cy;
} chaos_sh_frame_t;

static bool chaos_sample_shader_frame(const audit_img_t *img, float vp_w, float vp_h,
                                      const chaos_rect_node_t *sh, chaos_sh_frame_t *out) {
    memset(out, 0, sizeof(*out));
    if (!img->rgba || img->w == 0u || img->h == 0u || vp_w < 1.0f || vp_h < 1.0f) return false;

    float sx = (float)img->w / vp_w, sy = (float)img->h / vp_h;
    int x0 = (int)(sh->x * sx), y0 = (int)(sh->y * sy);
    int x1 = (int)((sh->x + sh->w) * sx), y1 = (int)((sh->y + sh->h) * sy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > (int)img->w) x1 = (int)img->w;
    if (y1 > (int)img->h) y1 = (int)img->h;
    int bw = x1 - x0, bh = y1 - y0;
    if (bw < 8 || bh < 8) return false;

    int gw = bw < CHAOS_SH_GRID_W ? bw : CHAOS_SH_GRID_W;
    int gh = bh < CHAOS_SH_GRID_H ? bh : CHAOS_SH_GRID_H;
    double sum_l = 0.0, sum_lx = 0.0, sum_ly = 0.0;
    int zeros = 0, idx = 0;

    for (int gy = 0; gy < gh; gy++) {
        int py = y0 + (gy * bh) / gh;
        const uint8_t *row = img->rgba + (size_t)py * (size_t)img->w * 4u;
        for (int gx = 0; gx < gw; gx++) {
            int px = x0 + (gx * bw) / gw;
            const uint8_t *p = row + (size_t)px * 4u;
            out->rgb[idx * 3 + 0] = p[0];
            out->rgb[idx * 3 + 1] = p[1];
            out->rgb[idx * 3 + 2] = p[2];
            double l = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
            sum_l  += l;
            sum_lx += l * ((double)gx / (double)(gw > 1 ? gw - 1 : 1));
            sum_ly += l * ((double)gy / (double)(gh > 1 ? gh - 1 : 1));
            if (p[0] == 0u && p[1] == 0u && p[2] == 0u) zeros++;
            idx++;
        }
    }
    out->count     = idx;
    out->mean_luma = idx > 0 ? (sum_l / (double)idx) : 0.0;
    out->zero_frac = idx > 0 ? ((double)zeros / (double)idx) : 0.0;
    out->cx        = sum_l > 1e-3 ? (sum_lx / sum_l) : 0.5;
    out->cy        = sum_l > 1e-3 ? (sum_ly / sum_l) : 0.5;
    return idx > 0;
}

static void chaos_check_shader_jitter(const char *sock, const char *sdir, const char *slug,
                                      const chaos_tree_snap_t *base, route_result_t *res) {
    if (base->shader_count <= 0) return;

    int best = 0;
    float best_area = base->shaders[0].w * base->shaders[0].h;
    for (int i = 1; i < base->shader_count; i++) {
        float a = base->shaders[i].w * base->shaders[i].h;
        if (a > best_area) { best_area = a; best = i; }
    }
    const chaos_rect_node_t *sh = &base->shaders[best];
    chaos_sh_frame_t *frames = (chaos_sh_frame_t *)calloc(8u, sizeof(chaos_sh_frame_t));
    if (!frames) return;

    char tmp_png[160], scmd[224], resp[256];
    snprintf(tmp_png, sizeof(tmp_png), "/tmp/ig_sh_jit_%d_%u.png", (int)getpid(), sh->id);
    snprintf(scmd, sizeof(scmd), "screenshot %s", tmp_png);

    int captured = 0;
    for (int f = 0; f < 8; f++) {
        if (f > 0) (void)ctl_send(sock, "tick 33 33", resp, sizeof(resp));
        if (!ctl_send(sock, scmd, resp, sizeof(resp)) || !strstr(resp, "\"ok\":true")) break;
        audit_img_t img;
        bool ok = png_load_rgba(tmp_png, &img) &&
                  chaos_sample_shader_frame(&img, base->vp_w, base->vp_h, sh, &frames[f]);
        free(img.rgba);
        if (!ok) break;
        captured++;
    }
    unlink(tmp_png);

    if (captured == 8) {
        double sorted[7], dl[7], dx[7], dy[7];
        bool blackout = false;
        double max_mae = 0.0;
        for (int f = 1; f < 8; f++) {
            const chaos_sh_frame_t *a = &frames[f - 1], *b = &frames[f];
            double acc = 0.0;
            int n = a->count < b->count ? a->count : b->count;
            for (int k = 0; k < n * 3; k++) acc += (double)abs((int)a->rgb[k] - (int)b->rgb[k]);
            double m = n > 0 ? (acc / (double)(n * 3)) : 0.0;
            sorted[f - 1] = m;
            if (m > max_mae) max_mae = m;
            dl[f - 1] = b->mean_luma - a->mean_luma;
            dx[f - 1] = b->cx - a->cx;
            dy[f - 1] = b->cy - a->cy;
            if ((b->zero_frac >= 0.90 && a->mean_luma >= 12.0 && a->zero_frac < 0.50) ||
                (a->zero_frac >= 0.90 && b->mean_luma >= 12.0 && b->zero_frac < 0.50)) {
                blackout = true;
            }
        }
        for (int i = 0; i < 7; i++) {
            for (int j = i + 1; j < 7; j++) {
                if (sorted[j] < sorted[i]) { double t = sorted[i]; sorted[i] = sorted[j]; sorted[j] = t; }
            }
        }
        double med_mae = sorted[3];
        int reversals = 0;
        for (int i = 1; i < 7; i++) {
            bool r_l = (dl[i] * dl[i - 1] < 0.0 && (dl[i] > 10.0 || dl[i] < -10.0) &&
                        (dl[i - 1] > 10.0 || dl[i - 1] < -10.0));
            bool r_x = (dx[i] * dx[i - 1] < 0.0 && (dx[i] > 0.06 || dx[i] < -0.06) &&
                        (dx[i - 1] > 0.06 || dx[i - 1] < -0.06));
            bool r_y = (dy[i] * dy[i - 1] < 0.0 && (dy[i] > 0.06 || dy[i] < -0.06) &&
                        (dy[i - 1] > 0.06 || dy[i - 1] < -0.06));
            if (r_l || r_x || r_y) reversals++;
        }
        bool phase_spike = (max_mae >= 28.0 && (max_mae - med_mae) >= 20.0 && max_mae >= med_mae * 3.5);
        if (blackout || reversals >= 3 || phase_spike) {
            char rstep[128], ctrl[128], msg[256];
            snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
            snprintf(ctrl, sizeof(ctrl), "shader:%.80s", sh->label[0] ? sh->label : "<shader>");
            snprintf(msg, sizeof(msg),
                     "IG_SHADER_CANVAS '%.48s' exhibited temporal jitter over 8x33ms (30 Hz) steps "
                     "(blackout=%s, reversals=%d, max_mae=%.1f, med_mae=%.1f); smooth with ig_smooth.h / ig_phase_step()",
                     sh->label[0] ? sh->label : "canvas",
                     blackout ? "true" : "false", reversals, max_mae, med_mae);
            const char *st[] = { rstep, "tick 33 33 (x7)", "screenshot (x8)" };
            record_defect_ex(res, sock, sdir, slug, "2.3.1", "SHADER_TEMPORAL_JITTER",
                             ctrl, sh->id, true, max_mae, 28.0, st, 3, msg);
        }
    }
    free(frames);
}

/* ==================== Unified Chaos Gate Orchestrator ==================== */

static void chaos_run_dynamic_gates(const char *sock, const char *sdir, const char *slug,
                                    bool routing_supported, const char *init_route,
                                    bool dark_before, const locator_list_t *locs_init,
                                    route_result_t *res) {
    char resp[512], rstep[128];
    snprintf(rstep, sizeof(rstep), "route %.115s", res->route);
    (void)ctl_send(sock, "key Escape", resp, sizeof(resp));
    bool chaos_on_ok = ctl_send(sock, "chaos 250 400 33", resp, sizeof(resp)) &&
                       strstr(resp, "\"ok\":true") != NULL;
    if (!chaos_on_ok) {
        const char *st[] = { rstep, "chaos 250 400 33" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "ASYNC_CHAOS_GATE",
                         "ctl:chaos", 0u, false, 0.0, 1.0, st, 2,
                         "Target backend rejected `chaos 250 400 33` ctl injection; async chaos gate could not engage");
    }

    chaos_tree_snap_t snap_base;
    if (!chaos_query_tree_snap(sock, &snap_base)) {
        (void)ctl_send(sock, "chaos off", resp, sizeof(resp));
        return;
    }

    char seen_toasts[CHAOS_MAX_SEEN][128];
    int  seen_cnt = 0;
    chaos_record_seen_toasts(&snap_base, seen_toasts, &seen_cnt);

    /* 1. Menu trigger-toggle & 30 Hz live-tick anchor survival */
    chaos_check_menus(sock, sdir, slug, locs_init, &snap_base, res);
    restore_clean_route(sock, init_route, dark_before, routing_supported);

    /* 2. Rapid 16ms double-click idempotency & duplicate toast check */
    chaos_check_double_click_idempotency(sock, sdir, slug, locs_init, seen_toasts, &seen_cnt, res);

    /* 3. Expired toast must not replay across view/route remount */
    chaos_check_stale_toast_on_remount(sock, sdir, slug, routing_supported, init_route,
                                       seen_toasts, seen_cnt, res);
    restore_clean_route(sock, init_route, dark_before, routing_supported);

    /* 4. Active IG_SHADER_CANVAS 8-frame 30 Hz temporal-jitter gate */
    if (snap_base.shader_count > 0) {
        chaos_check_shader_jitter(sock, sdir, slug, &snap_base, res);
    }

    bool chaos_off_ok = ctl_send(sock, "chaos off", resp, sizeof(resp)) &&
                        strstr(resp, "\"ok\":true") != NULL;
    if (chaos_on_ok && !chaos_off_ok) {
        const char *st[] = { rstep, "chaos off" };
        record_defect_ex(res, sock, sdir, slug, "2.2.2", "ASYNC_CHAOS_GATE",
                         "ctl:chaos", 0u, false, 0.0, 1.0, st, 2,
                         "Target backend rejected `chaos off` cleanup command after dynamic chaos gate");
    }
    restore_clean_route(sock, init_route, dark_before, routing_supported);
}

#endif /* IGNI_CHECK_CHAOS_H */
