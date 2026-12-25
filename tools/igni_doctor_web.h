/*
 * tools/igni_doctor_web.h — Mobile Web Shell, Thin-Host JS & Discovery Hygiene
 * Included only by tools/igni_doctor.c (single-TU unity compilation).
 */
#ifndef IGNI_DOCTOR_WEB_H
#define IGNI_DOCTOR_WEB_H

static bool has_css_prop_val(const char *src, const char *prop, const char *val) {
    size_t plen = strlen(prop);
    size_t vlen = strlen(val);
    const char *p = strstr(src, prop);
    while (p) {
        bool lb = (p == src) || (!is_ident_c(p[-1]) && p[-1] != '-');
        if (lb) {
            const char *q = p + plen;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == ':') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                if (strncmp(q, val, vlen) == 0 && !is_ident_c(q[vlen]) && q[vlen] != '-') {
                    return true;
                }
            }
        }
        p = strstr(p + 1, prop);
    }
    return false;
}

static bool pos_in_js_line_comment(const char *buf, const char *pos) {
    const char *ls = pos;
    while (ls > buf && ls[-1] != '\n') ls--;
    const char *trim = ls;
    while (trim < pos && (*trim == ' ' || *trim == '\t' || *trim == '\r')) trim++;
    if (trim + 1 < pos && trim[0] == '/' && (trim[1] == '/' || trim[1] == '*')) return true;
    if (trim < pos && trim[0] == '*') return true;
    for (const char *c = trim; c + 1 < pos; c++) {
        if (c[0] == '/' && c[1] == '/' && (c == trim || (c[-1] != ':' && c[-1] != '\\'))) {
            return true;
        }
    }
    return false;
}

static int find_code_symbol_line(const char *src, const char *sym) {
    size_t slen = strlen(sym);
    int lno = 1;
    const char *line = src;
    while (line && *line) {
        const char *nl = strchr(line, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        const char *trim = line;
        while (trim < line + llen && (*trim == ' ' || *trim == '\t' || *trim == '\r')) trim++;
        size_t rem = (size_t)((line + llen) - trim);
        bool is_comment = (rem >= 2u && trim[0] == '/' && (trim[1] == '/' || trim[1] == '*')) ||
                          (rem >= 1u && trim[0] == '*');
        if (!is_comment && rem >= slen) {
            for (const char *p = trim; p + slen <= line + llen; p++) {
                if (memcmp(p, sym, slen) == 0) {
                    bool lb = (p == trim) || !is_ident_c(p[-1]);
                    bool rb = (p + slen == line + llen) || !is_ident_c(p[slen]);
                    if (lb && rb && !pos_in_js_line_comment(line, p)) return lno;
                }
            }
        }
        if (!nl) break;
        line = nl + 1;
        lno++;
    }
    return 0;
}

static const char *find_js_method_body(const char *js, const char *name,
                                       const char **out_sig_start,
                                       const char **out_sig_end,
                                       const char **out_body_end) {
    size_t nlen = strlen(name);
    const char *p = strstr(js, name);
    while (p) {
        bool lb = (p == js) || (!is_ident_c(p[-1]) && p[-1] != '.');
        if (lb && p[nlen] == '(' && !pos_in_js_line_comment(js, p)) {
            const char *rp = strchr(p + nlen + 1, ')');
            if (rp) {
                const char *q = rp + 1;
                while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
                if (*q == '{') {
                    int depth = 0;
                    const char *cur = q;
                    while (*cur) {
                        if (*cur == '{') {
                            depth++;
                        } else if (*cur == '}') {
                            depth--;
                            if (depth == 0) {
                                if (out_sig_start) *out_sig_start = p;
                                if (out_sig_end)   *out_sig_end = rp + 1;
                                if (out_body_end)  *out_body_end = cur + 1;
                                return q;
                            }
                        }
                        cur++;
                    }
                    return NULL;
                }
            }
        }
        p = strstr(p + 1, name);
    }
    return NULL;
}

static const char *find_js_listener_body(const char *js, const char *event_name,
                                         const char **out_body_end) {
    size_t elen = strlen(event_name);
    const char *p = strstr(js, "addEventListener(");
    while (p) {
        if (!pos_in_js_line_comment(js, p)) {
            const char *q = p + 17;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if ((*q == '"' || *q == '\'') &&
                strncmp(q + 1, event_name, elen) == 0 &&
                q[1 + elen] == *q) {
                const char *brace = strchr(q + 2 + elen, '{');
                if (brace) {
                    int depth = 0;
                    const char *cur = brace;
                    while (*cur) {
                        if (*cur == '/' && cur[1] == '/') {
                            cur += 2;
                            while (*cur && *cur != '\n') cur++;
                            continue;
                        }
                        if (*cur == '/' && cur[1] == '*') {
                            cur += 2;
                            while (*cur && !(cur[0] == '*' && cur[1] == '/')) cur++;
                            if (*cur) cur += 2;
                            continue;
                        }
                        if (*cur == '"' || *cur == '\'' || *cur == '`') {
                            char quote = *cur++;
                            while (*cur && *cur != quote) {
                                if (*cur == '\\' && cur[1]) cur += 2;
                                else cur++;
                            }
                            if (*cur == quote) cur++;
                            continue;
                        }
                        if (*cur == '{') {
                            depth++;
                        } else if (*cur == '}') {
                            depth--;
                            if (depth == 0) {
                                if (out_body_end) *out_body_end = cur + 1;
                                return brace;
                            }
                        }
                        cur++;
                    }
                    return NULL;
                }
            }
        }
        p = strstr(p + 1, "addEventListener(");
    }
    return NULL;
}

static const char *js_skip_ws(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static bool js_skip_trivia(const char **pp, const char *end) {
    const char *p = *pp;
    if (p + 1 < end && p[0] == '/' && p[1] == '/') {
        p += 2;
        while (p < end && *p != '\n') p++;
        *pp = p;
        return true;
    }
    if (p + 1 < end && p[0] == '/' && p[1] == '*') {
        p += 2;
        while (p + 1 < end && !(p[0] == '*' && p[1] == '/')) p++;
        if (p + 1 < end) p += 2;
        else p = end;
        *pp = p;
        return true;
    }
    if (p < end && (*p == '"' || *p == '\'' || *p == '`')) {
        char q = *p++;
        while (p < end && *p != q) {
            if (*p == '\\' && p + 1 < end) p += 2;
            else p++;
        }
        if (p < end && *p == q) p++;
        *pp = p;
        return true;
    }
    return false;
}

static const char *find_code_substr(const char *buf, const char *end, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0u || !buf || !end || end <= buf) return NULL;
    bool left_id  = is_ident_c(needle[0]);
    bool right_id = is_ident_c(needle[nlen - 1u]);
    const char *p = buf;
    while (p < end) {
        if (js_skip_trivia(&p, end)) continue;
        if (p + nlen <= end && memcmp(p, needle, nlen) == 0) {
            bool lb = !left_id  || (p == buf) || !is_ident_c(p[-1]);
            bool rb = !right_id || (p + nlen == end) || !is_ident_c(p[nlen]);
            if (lb && rb) return p;
        }
        p++;
    }
    return NULL;
}

static const char *js_match_eq_op(const char *p, const char *end) {
    p = js_skip_ws(p, end);
    if (p + 3 <= end && p[0] == '=' && p[1] == '=' && p[2] == '=') return p + 3;
    if (p + 2 <= end && p[0] == '=' && p[1] == '=' && (p + 2 == end || p[2] != '=')) return p + 2;
    return NULL;
}

static const char *js_match_ident_tok(const char *p, const char *end, const char *tok) {
    p = js_skip_ws(p, end);
    size_t tlen = strlen(tok);
    if (p + tlen <= end && memcmp(p, tok, tlen) == 0 &&
        (p + tlen == end || !is_ident_c(p[tlen]))) {
        return p + tlen;
    }
    return NULL;
}

static const char *js_match_quoted_lit(const char *p, const char *end, const char *lit) {
    p = js_skip_ws(p, end);
    size_t llen = strlen(lit);
    if (p + llen + 2u <= end && (*p == '"' || *p == '\'')) {
        char q = *p;
        if (memcmp(p + 1, lit, llen) == 0 && p[1 + llen] == q) {
            return p + llen + 2u;
        }
    }
    return NULL;
}

static const char *find_js_zoom_reset_cond(const char *buf, const char *end, const char **out_next) {
    if (!buf || !end || end <= buf) return NULL;
    const char *p = buf;
    while (p < end) {
        if (js_skip_trivia(&p, end)) continue;
        if (is_ident_c(*p) && (p == buf || !is_ident_c(p[-1]))) {
            const char *m = NULL;
            /* 1. IG_KEY_0 symbol */
            if ((m = js_match_ident_tok(p, end, "IG_KEY_0")) != NULL) {
                if (out_next) *out_next = m;
                return p;
            }
            /* 2. k === 17 / k == 17 (whitespace-tolerant, strict digit boundary so 170 never matches) */
            if ((m = js_match_ident_tok(p, end, "k")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "17") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 2b. Reversed 17 === k / 17 == k */
            if ((m = js_match_ident_tok(p, end, "17")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "k") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 3. keyCode === 48 / which === 48 (whitespace-tolerant, digit boundary) */
            if ((m = js_match_ident_tok(p, end, "keyCode")) != NULL ||
                (m = js_match_ident_tok(p, end, "which")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_ident_tok(eq, end, "48") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 3b. Reversed 48 === ev.keyCode / 48 === keyCode */
            if ((m = js_match_ident_tok(p, end, "48")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                if (eq) {
                    const char *q = js_skip_ws(eq, end);
                    while (q < end && (is_ident_c(*q) || *q == '.')) {
                        const char *rhs = js_match_ident_tok(q, end, "keyCode");
                        if (!rhs) rhs = js_match_ident_tok(q, end, "which");
                        if (rhs) {
                            if (out_next) *out_next = rhs;
                            return p;
                        }
                        if (*q == '.') q++;
                        else { while (q < end && is_ident_c(*q)) q++; }
                    }
                }
            }
            /* 4. key === "0" / key == '0' (whitespace-tolerant) */
            if ((m = js_match_ident_tok(p, end, "key")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = eq ? js_match_quoted_lit(eq, end, "0") : NULL;
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 5. code === "Digit0" / "Numpad0" (whitespace-tolerant) */
            if ((m = js_match_ident_tok(p, end, "code")) != NULL) {
                const char *eq = js_match_eq_op(m, end);
                const char *rhs = NULL;
                if (eq) {
                    rhs = js_match_quoted_lit(eq, end, "Digit0");
                    if (!rhs) rhs = js_match_quoted_lit(eq, end, "Numpad0");
                }
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            /* 6. switch case "Digit0" / "Numpad0" / "0" / 17 / 48 */
            if ((m = js_match_ident_tok(p, end, "case")) != NULL) {
                const char *rhs = js_match_quoted_lit(m, end, "Digit0");
                if (!rhs) rhs = js_match_quoted_lit(m, end, "Numpad0");
                if (!rhs) rhs = js_match_quoted_lit(m, end, "0");
                if (!rhs) rhs = js_match_ident_tok(m, end, "17");
                if (!rhs) rhs = js_match_ident_tok(m, end, "48");
                if (rhs) {
                    if (out_next) *out_next = rhs;
                    return p;
                }
            }
            while (p < end && is_ident_c(*p)) p++;
            continue;
        }
        p++;
    }
    return NULL;
}

static bool has_fontcss_logical_px(const char *src) {
    const char *p = strstr(src, "fontCss(");
    while (p) {
        if (!pos_in_js_line_comment(src, p)) {
            const char *comma = strchr(p + 8, ',');
            const char *rp = strchr(p + 8, ')');
            if (comma && rp && comma < rp) {
                const char *arg = comma + 1;
                while (arg < rp && (*arg == ' ' || *arg == '\t')) arg++;
                if ((size_t)(rp - arg) >= 9u && memcmp(arg, "logicalPx", 9u) == 0) {
                    const char *after = arg + 9;
                    while (after < rp && (*after == ' ' || *after == '\t')) after++;
                    if (after == rp) return true;
                }
            }
        }
        p = strstr(p + 1, "fontCss(");
    }
    return false;
}

static bool has_md_http_link(const char *s) {
    const char *p = s;
    while ((p = strstr(p, "](http")) != NULL) {
        const char *lb = p;
        while (lb > s && *lb != '\n' && *lb != '[') lb--;
        if (*lb == '[' && lb + 1 < p) return true;
        p += 6;
    }
    return false;
}

static void check_web_host_js_hygiene(const char *js_path, const char *js) {
    /* 3. Missing visualViewport tracking misses mobile address bar & virtual keyboard resizes */
    if (find_code_symbol_line(js, "visualViewport") == 0) {
        add_drift(js_path, 0, "WEB_NO_VISUAL_VIEWPORT",
                  "Missing 'visualViewport' resize tracking in site/igni_host.js (mobile toolbar & keyboard layout)");
    }

    /* 4. Text measurement/rasterization scale drift: measureRun vs getRun physical-pixel rounding */
    {
        const char *mr_sig_s = NULL, *mr_sig_e = NULL, *mr_end = NULL;
        const char *mr_body = find_js_method_body(js, "measureRun", &mr_sig_s, &mr_sig_e, &mr_end);
        const char *gr_end = NULL;
        const char *gr_body = find_js_method_body(js, "getRun", NULL, NULL, &gr_end);
        if (mr_body && mr_end && mr_end > mr_body) {
            size_t mr_len = (size_t)(mr_end - mr_body);
            char *mr_src = (char *)malloc(mr_len + 1u);
            if (mr_src) {
                memcpy(mr_src, mr_body, mr_len);
                mr_src[mr_len] = '\0';

                bool uses_logical_font = has_fontcss_logical_px(mr_src);
                bool gr_uses_phys = false;
                if (gr_body && gr_end && gr_end > gr_body) {
                    size_t gr_len = (size_t)(gr_end - gr_body);
                    char *gr_src = (char *)malloc(gr_len + 1u);
                    if (gr_src) {
                        memcpy(gr_src, gr_body, gr_len);
                        gr_src[gr_len] = '\0';
                        gr_uses_phys = (strstr(gr_src, "physPx") != NULL) ||
                                       (strstr(gr_src, "Math.round") != NULL);
                        free(gr_src);
                    }
                }

                bool mr_sig_has_scale = false;
                if (mr_sig_s && mr_sig_e && mr_sig_e > mr_sig_s) {
                    size_t sig_len = (size_t)(mr_sig_e - mr_sig_s);
                    char sig_buf[256];
                    if (sig_len >= sizeof(sig_buf)) sig_len = sizeof(sig_buf) - 1u;
                    memcpy(sig_buf, mr_sig_s, sig_len);
                    sig_buf[sig_len] = '\0';
                    mr_sig_has_scale = line_has_symbol(sig_buf, "scale");
                }

                bool mr_uses_phys = (strstr(mr_src, "physPx") != NULL) ||
                                    (strstr(mr_src, "PhysPx") != NULL) ||
                                    (strstr(mr_src, "Math.round") != NULL) ||
                                    (strstr(mr_src, "getRun(") != NULL);
                bool mr_uses_scale = !mr_sig_has_scale || line_has_symbol(mr_src, "scale");

                if (uses_logical_font) {
                    add_drift(js_path, line_number_at(js, mr_body), "WEB_TEXT_SCALE_DRIFT",
                              "GlyphAtlas.measureRun uses fontCss(slot, logicalPx) instead of rounded physical px (physPx)");
                } else if (gr_uses_phys && (!mr_uses_phys || !mr_uses_scale)) {
                    add_drift(js_path, line_number_at(js, mr_body), "WEB_TEXT_SCALE_DRIFT",
                              "GlyphAtlas.measureRun does not match getRun physical-pixel (physPx) rounding & scale");
                }
                free(mr_src);
            }
        }
    }

    /* 5. Thin-Host law: touch drag & momentum physics belong in C11 core, not JS */
    {
        int mom_fn_line  = find_code_symbol_line(js, "startTouchMomentum");
        int mom_raf_line = find_code_symbol_line(js, "momentumRaf");
        if (mom_fn_line > 0 || mom_raf_line > 0) {
            int line = (mom_fn_line > 0 && (mom_raf_line == 0 || mom_fn_line < mom_raf_line))
                       ? mom_fn_line : mom_raf_line;
            add_drift(js_path, line, "WEB_JS_TOUCH_PHYSICS",
                      "Duplicated JS touch momentum physics (startTouchMomentum/momentumRaf) violates Thin-Host law; move to C11 core");
        }
    }

    /* 6. Option 1 Zoom Hygiene: allow Ctrl/Cmd++ and - to drive Igni's crisp rem reflow zoom,
     *    but NEVER preventDefault Ctrl+0 / Cmd+0 reset (traps saved browser zoom) or Ctrl+Wheel. */
    {
        const char *kd_end = NULL;
        const char *kd_body = find_js_listener_body(js, "keydown", &kd_end);
        if (kd_body && kd_end && kd_end > kd_body) {
            const char *scan = kd_body;
            const char *hit = NULL;
            const char *next_scan = NULL;
            while ((hit = find_js_zoom_reset_cond(scan, kd_end, &next_scan)) != NULL) {
                const char *stmt_end = next_scan ? next_scan : (hit + 1);
                int brace_depth = 0;
                while (stmt_end < kd_end) {
                    if (js_skip_trivia(&stmt_end, kd_end)) continue;
                    if (*stmt_end == '{') brace_depth++;
                    else if (*stmt_end == '}') {
                        if (brace_depth == 0) break;
                        brace_depth--;
                        if (brace_depth == 0) { stmt_end++; break; }
                    } else if (*stmt_end == ';' && brace_depth == 0) {
                        stmt_end++;
                        break;
                    }
                    stmt_end++;
                }
                if (find_code_substr(next_scan ? next_scan : hit, stmt_end, "preventDefault") != NULL) {
                    add_drift(js_path, line_number_at(js, hit), "WEB_ZOOM_RESET_HIJACK",
                              "keydown listener calls preventDefault() on Ctrl+0/Cmd+0 zoom reset (traps saved browser zoom)");
                    break;
                }
                scan = next_scan ? next_scan : (hit + 1);
            }
        }

        const char *wh_end = NULL;
        const char *wh_body = find_js_listener_body(js, "wheel", &wh_end);
        if (wh_body && wh_end && wh_end > wh_body) {
            const char *pd = find_code_substr(wh_body, wh_end, "preventDefault");
            if (pd) {
                const char *ctrl_guard = find_code_substr(wh_body, pd, "ctrlKey");
                if (!ctrl_guard) {
                    add_drift(js_path, line_number_at(js, pd), "WEB_ZOOM_WHEEL_HIJACK",
                              "wheel listener calls preventDefault() without checking ev.ctrlKey (blocks native browser zoom/pinch)");
                }
            }
        }
    }
}

static void check_web_discovery_and_isolation(const char *root) {
    /* 6b. Generic Host Isolation: all 4 generic browser host ES modules must stay 100% generic
     *     for EVERY Igni app with zero flagship-site Studio compiler, Local AI, or app-specific symbols. */
    static const char *const k_host_js_modules[4] = {
        "site/igni_host.js",
        "site/igni_webgpu.js",
        "site/igni_webgl2.js",
        "site/igni_web_os.js"
    };
    static const char *const k_banned_host_tokens[] = {
        "ig_studio_", "cc_worker", "studio_worker", "cc.wasm",
        "STUDIO_AI_", "ollama", "llama.cpp", "studio_guest",
        "sdk_headers", "igni_site.wasm", "studioWorker", "studioAi"
    };
    for (size_t m = 0u; m < sizeof(k_host_js_modules) / sizeof(k_host_js_modules[0]); m++) {
        char mod_path[512];
        snprintf(mod_path, sizeof(mod_path), "%s/%s", root, k_host_js_modules[m]);
        char *mod_js = read_file_text(mod_path);
        if (!mod_js) continue;
        for (size_t i = 0u; i < sizeof(k_banned_host_tokens) / sizeof(k_banned_host_tokens[0]); i++) {
            const char *hit = find_substr_ci(mod_js, k_banned_host_tokens[i]);
            if (hit) {
                char msg[256];
                snprintf(msg, sizeof(msg),
                         "App-specific / flagship-site symbol '%s' found in generic %s "
                         "(move behind mountIgni opts.extraImports)",
                         k_banned_host_tokens[i], k_host_js_modules[m]);
                add_drift(mod_path, line_number_at(mod_js, hit), "WEB_HOST_APP_LEAK", msg);
            }
        }
        free(mod_js);
    }

    /* 7. Discovery hygiene: evergreen site/llms.txt + ARD v1.0 manifest matching skills/igni-* */
    char llms_path[512];
    snprintf(llms_path, sizeof(llms_path), "%s/site/llms.txt", root);
    char *llms = read_file_text(llms_path);
    if (!llms) {
        add_drift(llms_path, 0, "WEB_LLMS_MISSING", "Missing site/llms.txt");
    } else {
        bool has_h1 = (strncmp(llms, "# ", 2u) == 0) || (strstr(llms, "\n# ") != NULL);
        if (strlen(llms) <= 50u || !has_h1 || !has_md_http_link(llms)) {
            add_drift(llms_path, 0, "WEB_LLMS_INVALID",
                      "site/llms.txt must be >50 bytes with '# ' H1 and a Markdown [text](http...) link");
        }
        free(llms);
    }

    char ard_path[512];
    snprintf(ard_path, sizeof(ard_path), "%s/site/.well-known/ard.json", root);
    char *ard = read_file_text(ard_path);
    if (!ard) {
        add_drift(ard_path, 0, "WEB_ARD_MISSING", "Missing site/.well-known/ard.json");
    } else {
        if (!strstr(ard, "\"specVersion\"") || !strstr(ard, "\"urn:air:igni.stonebreak.dev:skill:")) {
            add_drift(ard_path, 0, "WEB_ARD_INVALID",
                      "site/.well-known/ard.json missing \"specVersion\" or \"urn:air:igni.stonebreak.dev:skill:\"");
        }
        char sk_dir[512];
        snprintf(sk_dir, sizeof(sk_dir), "%s/skills", root);
        DIR *sd = opendir(sk_dir);
        if (sd) {
            struct dirent *ent;
            while ((ent = readdir(sd)) != NULL) {
                if (strncmp(ent->d_name, "igni-", 5u) != 0) continue;
                char sp[768];
                snprintf(sp, sizeof(sp), "%.460s/%.200s", sk_dir, ent->d_name);
                struct stat st;
                if (stat(sp, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                char urn[160];
                snprintf(urn, sizeof(urn), "\"urn:air:igni.stonebreak.dev:skill:%.100s\"", ent->d_name);
                if (!strstr(ard, urn)) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/.well-known/ard.json missing entry for skills/%.64s",
                             ent->d_name);
                    add_drift(ard_path, 0, "WEB_ARD_SKILL_DRIFT", msg);
                }
            }
            closedir(sd);
        }
        free(ard);
    }
}

static void check_web_shell_hygiene(const char *root) {
    char html_path[512];
    snprintf(html_path, sizeof(html_path), "%s/site/index.html", root);
    char *html = read_file_text(html_path);
    if (html) {
        /* 1. Static 100vh without 100dvh clips mobile browser bottoms behind OS toolbars */
        const char *vh = strstr(html, "100vh");
        if (vh != NULL && strstr(html, "100dvh") == NULL) {
            add_drift(html_path, line_number_at(html, vh), "WEB_STATIC_100VH",
                      "Static '100vh' used without '100dvh' (clips mobile browser bottoms behind OS toolbars)");
        }
        /* 2. Missing overscroll-behavior: none allows mobile rubber-band / pull-to-refresh */
        if (!has_css_prop_val(html, "overscroll-behavior", "none")) {
            add_drift(html_path, 0, "WEB_NO_OVERSCROLL_LOCK",
                      "Missing 'overscroll-behavior: none' in site/index.html (allows mobile pull-to-refresh/bounce)");
        }
        free(html);
    }

    char js_path[512];
    snprintf(js_path, sizeof(js_path), "%s/site/igni_host.js", root);
    char *js = read_file_text(js_path);
    if (js) {
        check_web_host_js_hygiene(js_path, js);
        free(js);
    }

    check_web_discovery_and_isolation(root);
}

#endif /* IGNI_DOCTOR_WEB_H */
