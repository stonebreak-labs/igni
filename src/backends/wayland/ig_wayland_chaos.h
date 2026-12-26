#ifndef IGNI_WAYLAND_CHAOS_H
#define IGNI_WAYLAND_CHAOS_H

/* Headless/ctl chaos injection command handler for wl_handle_ctl_client(). */

static bool wl_ctl_handle_chaos(ig_ctx_t *ctx, const char *line, ig_str_buf_t *resp) {
    if (strcmp(line, "chaos") == 0) {
        const ig_chaos_cfg_t *cur = ig_ctx_get_chaos(ctx);
        bool en = cur && cur->enabled;
        ig_str_fmt(resp,
                   "{\"ok\":true,\"enabled\":%s,\"latency_min_ms\":%u,"
                   "\"latency_max_ms\":%u,\"stream_interval_ms\":%u}\n",
                   en ? "true" : "false",
                   en ? cur->latency_min_ms : 0u,
                   en ? cur->latency_max_ms : 0u,
                   en ? cur->stream_interval_ms : 0u);
        return true;
    }
    if (strncmp(line, "chaos ", 6) != 0) return false;

    const char *arg = line + 6;
    while (*arg == ' ' || *arg == '\t') arg++;
    if (strcmp(arg, "off") == 0 || strcmp(arg, "0") == 0) {
        ig_ctx_set_chaos(ctx, NULL);
        ig_str_buf_set_cstr(resp,
                            "{\"ok\":true,\"enabled\":false,\"latency_min_ms\":0,"
                            "\"latency_max_ms\":0,\"stream_interval_ms\":0}\n");
        return true;
    }

    unsigned int min_ms = 0u, max_ms = 0u, stream_ms = 0u;
    int got = sscanf(arg, "%u %u %u", &min_ms, &max_ms, &stream_ms);
    if (got < 2) {
        ig_str_buf_set_cstr(resp,
                            "{\"ok\":false,\"error\":\"usage: chaos off | chaos <min_ms> <max_ms> [stream_ms]\"}\n");
        return true;
    }
    if (max_ms < min_ms) max_ms = min_ms;
    ig_chaos_cfg_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.enabled            = true;
    cfg.latency_min_ms     = min_ms;
    cfg.latency_max_ms     = max_ms;
    cfg.stream_interval_ms = (got >= 3) ? stream_ms : 0u;
    ig_ctx_set_chaos(ctx, &cfg);
    ig_str_fmt(resp,
               "{\"ok\":true,\"enabled\":true,\"latency_min_ms\":%u,"
               "\"latency_max_ms\":%u,\"stream_interval_ms\":%u}\n",
               cfg.latency_min_ms, cfg.latency_max_ms, cfg.stream_interval_ms);
    return true;
}

#endif /* IGNI_WAYLAND_CHAOS_H */
