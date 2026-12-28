/*
 * tools/igni_check_journey.h — Declarative Interaction & Motion Journey Runner for `igni check`
 *
 * Included by tools/igni_check.c. Runs each `--journey <file.ctl>` via `igni ctl run --batch`,
 * collects emitted filmstrip PNG paths, and surfaces failed interaction/motion assertions.
 */
#ifndef IGNI_CHECK_JOURNEY_H
#define IGNI_CHECK_JOURNEY_H

static void chk_extract_filmstrips(const char *out, chk_state_t *st) {
    if (!out || !st) return;
    const char *p = out;
    while ((p = strstr(p, "\"filmstrip\":\"")) != NULL && st->filmstrip_count < CHK_MAX_FILMSTRIPS) {
        p += 13;
        char path[256];
        size_t n = 0u;
        while (*p && *p != '"' && n + 1u < sizeof(path)) {
            if (*p == '\\' && p[1]) { path[n++] = p[1]; p += 2; continue; }
            path[n++] = *p++;
        }
        path[n] = '\0';
        if (path[0]) {
            bool dup = false;
            for (int i = 0; i < st->filmstrip_count; i++) {
                if (strcmp(st->filmstrips[i], path) == 0) { dup = true; break; }
            }
            if (!dup) snprintf(st->filmstrips[st->filmstrip_count++], 256u, "%s", path);
        }
    }
}

static void chk_step_journeys(chk_state_t *st) {
    if (st->journey_count <= 0) {
        st->journey_skip = true;
        st->journey_ok   = true;
        return;
    }
    if (!st->build_ok || !st->bin_path[0]) {
        st->journey_skip = true;
        st->journey_ok   = false;
        return;
    }
    st->journey_skip = false;
    st->journey_ok   = true;
    for (int ji = 0; ji < st->journey_count; ji++) {
        const char *jpath = st->journeys[ji];
        char *jav[CHK_MAX_APP_ARGS * 2 + 20];
        int ja = 0;
        jav[ja++] = st->self_exe;
        jav[ja++] = "ctl";
        jav[ja++] = "run";
        jav[ja++] = "--bin";
        jav[ja++] = st->bin_path;
        jav[ja++] = "--size";
        jav[ja++] = (st->size_str && st->size_str[0]) ? (char *)st->size_str : "1280x760";
        jav[ja++] = "--batch";
        jav[ja++] = (char *)jpath;
        jav[ja++] = "--json";
        for (int a = 0; a < st->app_argc; a++) {
            jav[ja++] = "--extra-arg";
            jav[ja++] = (char *)st->app_args[a];
        }
        jav[ja] = NULL;

        chk_exec_t jx;
        (void)chk_run_self(st->self_exe, jav, &jx);
        st->journey_ms += jx.elapsed_ms;
        st->journey_total++;
        int steps = cj_get_int(jx.out, "steps", 0);
        int fails = cj_get_int(jx.out, "failures", 0);
        st->journey_steps += steps;
        chk_extract_filmstrips(jx.out, st);
        bool jok = (jx.rc == 0) && (fails == 0) && (jx.out && strstr(jx.out, "\"ok\":true") != NULL);
        if (jok) {
            st->journey_passed++;
        } else {
            st->journey_failed++;
            st->journey_ok = false;
            char jerr[256] = "";
            const char *last_err = jx.out ? strstr(jx.out, "\"error\":\"") : NULL;
            if (last_err) {
                cj_parse_str(last_err + 8, jerr, sizeof(jerr));
            }
            if (!jerr[0]) {
                snprintf(jerr, sizeof(jerr), "journey failed (%d step%s, %d failure%s)",
                         steps, steps == 1 ? "" : "s", fails, fails == 1 ? "" : "s");
            }
            const char *fstrip = st->filmstrip_count > 0 ? st->filmstrips[st->filmstrip_count - 1] : "";
            cj_push_finding(st->findings, &st->finding_count, "journey", "JOURNEY_FAILED",
                            jpath, jerr, fstrip);
        }
        free(jx.out);
    }
}

#endif /* IGNI_CHECK_JOURNEY_H */
