/*
 * tools/igni_ctl_motion.h — Live Multi-Frame Motion Filmstrip & Animation Assertions
 *
 * Included by tools/igni_ctl.c.
 * Command syntax (works on live Workbench sockets, --cmd chains, ctl run, and check --journey):
 *   capture-filmstrip <out.png> <frames> <step_ms> [--node "<label>"] [--exact] [--min-pct F] [--max-pct F]
 *   (alias: motion-strip)
 */
#ifndef IGNI_CTL_MOTION_H
#define IGNI_CTL_MOTION_H

static bool ctl_motion_next_tok(const char **pp, char *out, size_t cap) {
    const char *p = *pp;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) { *pp = p; out[0] = '\0'; return false; }
    size_t n = 0u;
    if (*p == '"' || *p == '\'') {
        char q = *p++;
        while (*p && *p != q) {
            if (*p == '\\' && p[1] && n + 1u < cap) { out[n++] = p[1]; p += 2; continue; }
            if (n + 1u < cap) out[n++] = *p;
            p++;
        }
        if (*p == q) p++;
    } else {
        while (*p && !isspace((unsigned char)*p)) {
            if (n + 1u < cap) out[n++] = *p;
            p++;
        }
    }
    out[n] = '\0';
    *pp = p;
    return true;
}

static int run_capture_filmstrip(const char *sock, const char *args) {
    const char *p = args ? args : "";
    char out_path[512] = "", s_frames[32] = "", s_step[32] = "";
    if (!ctl_motion_next_tok(&p, out_path, sizeof(out_path)) ||
        !ctl_motion_next_tok(&p, s_frames, sizeof(s_frames)) ||
        !ctl_motion_next_tok(&p, s_step, sizeof(s_step))) {
        fprintf(stderr, "{\"ok\":false,\"error\":\"Usage: capture-filmstrip <out.png> <frames> <step_ms> [--node <label>] [--exact] [--min-pct F] [--max-pct F]\"}\n");
        return 2;
    }

    int frames  = atoi(s_frames);
    int step_ms = atoi(s_step);
    if (frames < 2) frames = 2;
    if (frames > 16) frames = 16;
    if (step_ms < 16) step_ms = 16;
    if (step_ms > 5000) step_ms = 5000;

    char node_lbl[256] = "";
    bool exact = false, has_min = false, has_max = false;
    double min_pct = 0.0, max_pct = 100.0;
    char tok[256];
    while (ctl_motion_next_tok(&p, tok, sizeof(tok))) {
        if (strcmp(tok, "--node") == 0) {
            (void)ctl_motion_next_tok(&p, node_lbl, sizeof(node_lbl));
        } else if (strcmp(tok, "--exact") == 0) {
            exact = true;
        } else if (strcmp(tok, "--min-pct") == 0) {
            char v[64];
            if (ctl_motion_next_tok(&p, v, sizeof(v))) { min_pct = ig_tool_strtod(v, NULL); has_min = true; }
        } else if (strcmp(tok, "--max-pct") == 0) {
            char v[64];
            if (ctl_motion_next_tok(&p, v, sizeof(v))) { max_pct = ig_tool_strtod(v, NULL); has_max = true; }
        }
    }

    uint32_t seq = ++g_tmp_seq;
    char fpaths[16][256];
    int captured = 0;
    bool cap_ok = true;
    for (int i = 0; i < frames; i++) {
        if (i > 0) {
            char wcmd[64];
            snprintf(wcmd, sizeof(wcmd), "wait %d", step_ms);
            char *wr = NULL;
            bool wok = sock_send_line(sock, wcmd, &wr) && wr && strstr(wr, "\"ok\":true") != NULL;
            free(wr);
            if (!wok) { cap_ok = false; break; }
        }
        snprintf(fpaths[i], sizeof(fpaths[i]), "/tmp/ig_fstrip_%d_%u_%02d.png", (int)getpid(), seq, i);
        char scmd[640];
        if (node_lbl[0]) {
            snprintf(scmd, sizeof(scmd), "screenshot-node %s\"%.240s\" %.240s 4",
                     exact ? "--exact " : "", node_lbl, fpaths[i]);
        } else {
            snprintf(scmd, sizeof(scmd), "screenshot %.240s", fpaths[i]);
        }
        char *sr = NULL;
        bool sok = sock_send_line(sock, scmd, &sr) && sr && strstr(sr, "\"ok\":true") != NULL;
        free(sr);
        if (!sok) { cap_ok = false; break; }
        captured++;
    }

    if (!cap_ok || captured < 2) {
        for (int i = 0; i < captured; i++) (void)unlink(fpaths[i]);
        printf("{\"ok\":false,\"error\":\"capture-filmstrip failed during frame capture\",\"captured\":%d,\"frames\":%d}\n",
               captured, frames);
        return 1;
    }

    double min_step = 100.0, max_step = 0.0, total_pct = 0.0;
    uint64_t dummy_px = 0u;
    int max_delta = 0, step_delta = 0;
    for (int i = 1; i < captured; i++) {
        double spct = 0.0;
        if (png_compute_diff(fpaths[i - 1], fpaths[i], &spct, &dummy_px, &step_delta)) {
            if (spct < min_step) min_step = spct;
            if (spct > max_step) max_step = spct;
            if (step_delta > max_delta) max_delta = step_delta;
        }
    }
    if (min_step > max_step) min_step = 0.0;
    (void)png_compute_diff(fpaths[0], fpaths[captured - 1], &total_pct, &dummy_px, &step_delta);
    if (step_delta > max_delta) max_delta = step_delta;

    /* Stitch horizontal filmstrip with 6px dark slate separators */
    img_rgba_t imgs[16];
    memset(imgs, 0, sizeof(imgs));
    uint32_t total_w = 0u, max_h = 0u, gap = 6u;
    bool loaded_all = true;
    for (int i = 0; i < captured; i++) {
        if (!png_load(fpaths[i], &imgs[i])) { loaded_all = false; break; }
        total_w += imgs[i].w + (i > 0 ? gap : 0u);
        if (imgs[i].h > max_h) max_h = imgs[i].h;
    }
    bool saved = false;
    if (loaded_all && total_w > 0u && max_h > 0u) {
        img_rgba_t strip = { total_w, max_h, (uint8_t *)calloc((size_t)total_w * max_h * 4u, 1u) };
        if (strip.rgba) {
            for (size_t k = 0u; k < (size_t)total_w * max_h; k++) {
                strip.rgba[k * 4u + 0u] = 28u;
                strip.rgba[k * 4u + 1u] = 32u;
                strip.rgba[k * 4u + 2u] = 42u;
                strip.rgba[k * 4u + 3u] = 255u;
            }
            uint32_t x_off = 0u;
            for (int i = 0; i < captured; i++) {
                for (uint32_t y = 0u; y < imgs[i].h; y++) {
                    memcpy(strip.rgba + ((size_t)y * total_w + x_off) * 4u,
                           imgs[i].rgba + (size_t)y * imgs[i].w * 4u,
                           (size_t)imgs[i].w * 4u);
                }
                x_off += imgs[i].w + gap;
            }
            saved = png_save(out_path, &strip);
            free(strip.rgba);
        }
    }
    for (int i = 0; i < captured; i++) {
        free(imgs[i].rgba);
        (void)unlink(fpaths[i]);
    }

    bool ok = saved;
    char err_msg[192] = "";
    if (!saved) {
        snprintf(err_msg, sizeof(err_msg), "failed to save filmstrip PNG");
    } else if (has_min && total_pct < min_pct) {
        ok = false;
        snprintf(err_msg, sizeof(err_msg), "motion %.4f%% < min-pct %.4f%% (animation static)", total_pct, min_pct);
    } else if (has_max && total_pct > max_pct) {
        ok = false;
        snprintf(err_msg, sizeof(err_msg), "motion %.4f%% > max-pct %.4f%% (unexpected movement/jitter)", total_pct, max_pct);
    }

    printf("{\"ok\":%s,\"filmstrip\":", ok ? "true" : "false");
    json_print_escaped(out_path);
    printf(",\"frames\":%d,\"step_ms\":%d,\"width\":%u,\"height\":%u,"
           "\"min_step_pct\":%.4f,\"max_step_pct\":%.4f,\"total_change_pct\":%.4f,\"max_delta\":%d",
           captured, step_ms, total_w, max_h, min_step, max_step, total_pct, max_delta);
    if (!ok) {
        printf(",\"error\":");
        json_print_escaped(err_msg);
    }
    printf("}\n");
    return ok ? 0 : 1;
}

#endif /* IGNI_CTL_MOTION_H */
