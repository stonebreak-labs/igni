/*
 * tools/gen_api_docs_parse.h — Pure-C11 Public Header Parser Helpers
 *
 * Included by tools/gen_api_docs.c to keep every tool file <= 1000 lines and
 * every function <= 220 lines under `igni lint --strict-hygiene`.
 */
#ifndef IGNI_GEN_API_DOCS_PARSE_H
#define IGNI_GEN_API_DOCS_PARSE_H

static char *read_whole_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}

static void clean_comment_block(const char *raw, char *out, size_t cap) {
    char tmp[1024];
    size_t j = 0u;
    const char *p = raw;
    if (p[0] == '/' && p[1] == '*') p += 2;
    else if (p[0] == '/' && p[1] == '/') p += 2;
    while (*p && j + 1u < sizeof(tmp)) {
        if (p[0] == '*' && p[1] == '/') break;
        if (*p == '\n' || *p == '\r') {
            tmp[j++] = ' ';
            p++;
            while (*p == ' ' || *p == '\t' || *p == '*') p++;
            continue;
        }
        tmp[j++] = *p++;
    }
    tmp[j] = '\0';
    collapse_ws(tmp, out, cap);
}

static const char *friendly_variadic_params(const char *mname) {
    static const struct { const char *name; const char *plist; } k_map[] = {
        { "IG_TEXT",                      "const char *str, const ig_text_t *spec" },
        { "IG_TEXT_BIND",                 "ig_sig_t str_sig, const ig_text_t *spec" },
        { "IG_TEXT_SIG",                  "ig_sig_t str_sig, const ig_text_t *spec" },
        { "IG_ICON",                      "ig_icon_t icon, const ig_icon_spec_t *spec" },
        { "IG_IMAGE",                     "uint32_t img_id, const ig_image_spec_t *spec" },
        { "IG_BOX",                       "const ig_box_t *spec" },
        { "IG_ROW",                       "const ig_row_t *spec" },
        { "IG_COL",                       "const ig_col_t *spec" },
        { "IG_GRID",                      "const ig_grid_t *spec" },
        { "IG_SCROLL",                    "const ig_scroll_t *spec" },
        { "IG_CARD",                      "const ig_card_t *spec" },
        { "IG_BUTTON",                    "const ig_btn_t *spec" },
        { "IG_ICON_BUTTON",               "const ig_icon_btn_t *spec" },
        { "IG_BADGE",                     "const ig_badge_t *spec" },
        { "IG_CHIP_FLOW",                 "const ig_chip_flow_t *spec" },
        { "IG_CHECKBOX",                  "const ig_checkbox_t *spec" },
        { "IG_TOGGLE_SWITCH",             "const ig_switch_t *spec" },
        { "IG_RADIO_GROUP",               "const ig_radio_group_t *spec" },
        { "IG_SLIDER",                    "const ig_slider_t *spec" },
        { "IG_SLIDER_V",                  "const ig_slider_v_t *spec" },
        { "IG_TABS",                      "const ig_tabs_t *spec" },
        { "IG_SEGMENTED",                 "const ig_segmented_t *spec" },
        { "IG_SELECT",                    "const ig_select_t *spec" },
        { "IG_PROGRESS_BAR",              "const ig_progress_t *spec" },
        { "IG_PROGRESS_RING",             "const ig_progress_ring_t *spec" },
        { "IG_ACCORDION",                 "const ig_accordion_t *spec" },
        { "IG_BREADCRUMBS",               "const ig_breadcrumbs_t *spec" },
        { "IG_NAV_MENU",                  "const ig_nav_menu_spec_t *spec" },
        { "IG_CODE_BLOCK",                "const ig_code_block_t *spec" },
        { "IG_SHELL_CMD",                 "const ig_shell_cmd_t *spec" },
        { "IG_PROSE",                     "const ig_prose_t *spec" },
        { "IG_TEXTAREA",                  "const ig_textarea_t *spec" },
        { "IG_SPLIT_PANE",                "const ig_split_pane_t *spec" },
        { "IG_KV_ROW",                    "const ig_kv_row_t *spec" },
        { "IG_TABLE",                     "const ig_table_t *spec" },
        { "IG_SPARKLINE",                 "const ig_sparkline_t *spec" },
        { "IG_SHADER_CANVAS",             "const ig_shader_canvas_spec_t *spec" },
        { "IG_SHADER_CANVAS_IN",          "ig_ctx_t *ctx, ig_node_t parent, const ig_shader_canvas_spec_t *spec" },
        { "IG_SHADER_PLAYGROUND",         "const ig_shader_playground_t *spec" },
        { "IG_SHADER_PLAYGROUND_IN",      "ig_ctx_t *ctx, ig_node_t parent, const ig_shader_playground_t *spec" },
        { "IG_SHADER_PLAYGROUND_EDITOR",  "const ig_shader_playground_t *spec" },
        { "IG_SHADER_PLAYGROUND_EDITOR_IN","ig_ctx_t *ctx, ig_node_t parent, const ig_shader_playground_t *spec" },
        { "IG_VLIST",                     "const ig_vlist_t *spec" },
        { "IG_VGRID",                     "const ig_vgrid_t *spec" },
        { "IG_FOR_SLICE",                 "const ig_for_slice_t *spec" },
        { "IG_SLICE_AT",                  "ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, T, ig_sig_t index_sig" },
        { "IG_LIST_ITEM",                 "const ig_list_item_t *spec" },
        { "IG_INLINE_EDIT",               "const ig_inline_edit_t *spec" },
        { "IG_CANVAS_2D",                 "const ig_canvas_2d_t *spec" },
        { "IG_TREE",                      "const ig_tree_t *spec" },
        { "IG_DND_LIST",                  "const ig_dnd_list_t *spec" },
        { "IG_MODAL",                     "const ig_modal_t *spec" },
        { "IG_DRAWER",                    "const ig_drawer_t *spec" },
        { "IG_POPOVER",                   "const ig_popover_t *spec" },
        { "IG_HOVER_CARD",                "const ig_hover_card_t *spec" },
        { "IG_TEXTFIELD",                 "const ig_textfield_t *spec" },
        { "IG_CODE_EDITOR",               "const ig_editor_t *spec" },
        { "IG_TOOL_STEP",                 "const ig_tool_step_t *spec" },
        { "IG_CHAT_THREAD",               "const ig_chat_thread_t *spec" },
        { "IG_CHAT_COMPOSER",             "const ig_chat_composer_t *spec" },
        { "TOOL_STEP",                    "ig_tool_step_t fields" },
        { "CHAT_THREAD",                  "ig_chat_thread_t fields" },
        { "CHAT_COMPOSER",                "ig_chat_composer_t fields" },
        { "APP_MAIN",                     "ig_app_desc_t fields" },
        { "BOX",                          "ig_box_t fields" },
        { "ROW",                          "ig_row_t fields" },
        { "COL",                          "ig_col_t fields" },
        { "GRID",                         "ig_grid_t fields" },
        { "SCROLL",                       "ig_scroll_t fields" },
        { "CARD",                         "ig_card_t fields" },
        { "ACCORDION",                    "ig_accordion_t fields" },
        { "MODAL",                        "ig_modal_t fields" },
        { "DRAWER",                       "ig_drawer_t fields" },
        { "POPOVER",                      "ig_popover_t fields" },
        { "HOVER_CARD",                   "ig_hover_card_t fields" },
        { "TEXT",                         "const char *str, ig_text_t fields" },
        { "TEXT_BIND",                    "ig_sig_t str_sig, ig_text_t fields" },
        { "TEXT_SIG",                     "ig_sig_t str_sig, ig_text_t fields" },
        { "PROSE",                        "ig_prose_t fields" },
        { "ICON",                         "ig_icon_t icon, ig_icon_spec_t fields" },
        { "IMAGE",                        "uint32_t img_id, ig_image_spec_t fields" },
        { "BUTTON",                       "ig_btn_t fields" },
        { "ICON_BUTTON",                  "ig_icon_btn_t fields" },
        { "BADGE",                        "ig_badge_t fields" },
        { "CHIP_FLOW",                    "ig_chip_flow_t fields" },
        { "CHECKBOX",                     "ig_checkbox_t fields" },
        { "TOGGLE_SWITCH",                "ig_switch_t fields" },
        { "TOGGLE",                       "ig_switch_t fields" },
        { "RADIO_GROUP",                  "ig_radio_group_t fields" },
        { "SLIDER",                       "ig_slider_t fields" },
        { "SLIDER_V",                     "ig_slider_v_t fields" },
        { "TABS",                         "ig_tabs_t fields" },
        { "SEGMENTED",                    "ig_segmented_t fields" },
        { "SELECT",                       "ig_select_t fields" },
        { "PROGRESS_BAR",                 "ig_progress_t fields" },
        { "PROGRESS_RING",                "ig_progress_ring_t fields" },
        { "BREADCRUMBS",                  "ig_breadcrumbs_t fields" },
        { "NAV_MENU",                     "ig_nav_menu_spec_t fields" },
        { "TEXTFIELD",                    "ig_textfield_t fields" },
        { "TEXTAREA",                     "ig_textarea_t fields" },
        { "CODE_EDITOR",                  "ig_editor_t fields" },
        { "CODE_BLOCK",                   "ig_code_block_t fields" },
        { "SHELL_CMD",                    "ig_shell_cmd_t fields" },
        { "SPLIT_PANE",                   "ig_split_pane_t fields" },
        { "KV_ROW",                       "ig_kv_row_t fields" },
        { "TABLE",                        "ig_table_t fields" },
        { "SPARKLINE",                    "ig_sparkline_t fields" },
        { "SHADER_CANVAS",                "ig_shader_canvas_spec_t fields" },
        { "SHADER_CANVAS_IN",             "ig_ctx_t *ctx, ig_node_t parent, ig_shader_canvas_spec_t fields" },
        { "SHADER_PLAYGROUND",            "ig_shader_playground_t fields" },
        { "SHADER_PLAYGROUND_IN",         "ig_ctx_t *ctx, ig_node_t parent, ig_shader_playground_t fields" },
        { "SHADER_PLAYGROUND_EDITOR",     "ig_shader_playground_t fields" },
        { "SHADER_PLAYGROUND_EDITOR_IN",  "ig_ctx_t *ctx, ig_node_t parent, ig_shader_playground_t fields" },
        { "VLIST",                        "ig_vlist_t fields" },
        { "VGRID",                        "ig_vgrid_t fields" },
        { "FOR_SLICE",                    "ig_for_slice_t fields" },
        { "SLICE_AT",                     "ig_ctx_t *ctx, const ig_for_slice_ctx_t *slice, T, ig_sig_t index_sig" },
        { "LIST_ITEM",                    "ig_list_item_t fields" },
        { "INLINE_EDIT",                  "ig_inline_edit_t fields" },
        { "CANVAS_2D",                    "ig_canvas_2d_t fields" },
        { "TREE",                         "ig_tree_t fields" },
        { "DND_LIST",                     "ig_dnd_list_t fields" },
        { "SHOW",                         "ig_sig_t cond_sig, ig_mount_fn mount_then, ig_mount_fn mount_else, void *ud" },
        { "REACTIVE_SLOT",                "ig_sig_t dep_sig, ig_mount_fn mount_fn, void *ud" },
        { "SWITCH",                       "ig_sig_t key_sig" },
        { "MATCH",                        "int32_t val, ig_mount_fn mount_fn, void *ud" },
        { "MATCH_DEFAULT",                "ig_mount_fn mount_fn, void *ud" },
        { "FOR",                          "ig_sig_t list_sig, ig_list_count_fn count_fn, ig_list_key_fn key_fn, ig_list_mount_fn mount_row, void *ud" },
        { "BATCH",                        "ig_ctx_t *ctx" },
        { "UNTRACK",                      "ig_ctx_t *ctx" },
        { "IG_CALL_COMPONENT",            "fn_name, spec_t, ..." },
        { "IG_CALL_CONTAINER",            "fn_name, spec_t, ..." },
        { "CALL_COMPONENT",               "fn_name, spec_t, ..." },
        { "CALL_CONTAINER",               "fn_name, spec_t, ..." }
    };
    size_t n = sizeof(k_map) / sizeof(k_map[0]);
    for (size_t i = 0u; i < n; i++) {
        if (strcmp(mname, k_map[i].name) == 0) return k_map[i].plist;
    }
    return NULL;
}

static const char *skip_balanced_stmt_(const char *p) {
    int bd = 0;
    while (*p) {
        if (*p == '/' && p[1] == '*') {
            const char *e = strstr(p + 2, "*/");
            if (!e) break;
            p = e + 2;
            continue;
        }
        if (*p == '/' && p[1] == '/') {
            const char *nl = strchr(p, '\n');
            if (!nl) break;
            p = nl + 1;
            continue;
        }
        if (*p == '{') bd++;
        else if (*p == '}' && bd > 0) bd--;
        else if (*p == ';' && bd == 0) { p++; break; }
        p++;
    }
    return p;
}

static void parse_enum_constants_(const char *lb, const char *rb,
                                  const char *tname, const char *hdr_file) {
    if (!lb || !rb || rb <= lb) return;
    const char *ep = lb + 1;
    while (ep < rb) {
        while (ep < rb && (isspace((unsigned char)*ep) || *ep == ',')) ep++;
        if (ep >= rb) break;
        if (ep + 1 < rb && ep[0] == '/' && ep[1] == '*') {
            const char *ce = strstr(ep + 2, "*/");
            ep = (ce && ce < rb) ? (ce + 2) : rb;
            continue;
        }
        if (ep + 1 < rb && ep[0] == '/' && ep[1] == '/') {
            const char *nl = strchr(ep + 2, '\n');
            ep = (nl && nl < rb) ? (nl + 1) : rb;
            continue;
        }
        if (isalpha((unsigned char)*ep) || *ep == '_') {
            const char *ens = ep;
            while (ep < rb && (isalnum((unsigned char)*ep) || *ep == '_')) ep++;
            size_t elen = (size_t)(ep - ens);
            if (elen > 0u && elen < MAX_NAME_LEN) {
                char ename[MAX_NAME_LEN];
                memcpy(ename, ens, elen);
                ename[elen] = '\0';
                char esig[MAX_SIG_LEN];
                if (tname && tname[0]) snprintf(esig, sizeof(esig), "enum %s { ..., %s, ... };", tname, ename);
                else                   snprintf(esig, sizeof(esig), "enum { ..., %s, ... };", ename);
                register_symbol(ename, KIND_TYPE, hdr_file, esig, NULL, NULL);
            }
            while (ep < rb && *ep != ',') {
                if (ep + 1 < rb && ep[0] == '/' && ep[1] == '*') {
                    const char *ce = strstr(ep + 2, "*/");
                    ep = (ce && ce < rb) ? (ce + 2) : rb;
                } else if (ep + 1 < rb && ep[0] == '/' && ep[1] == '/') {
                    const char *nl = strchr(ep + 2, '\n');
                    ep = (nl && nl < rb) ? (nl + 1) : rb;
                } else {
                    ep++;
                }
            }
        } else {
            ep++;
        }
    }
}

static void parse_define_directive_(const char *line, const char *line_end,
                                    const char *hdr_file, const char *pending_comment) {
    if (strncmp(line, "#define", 7) != 0 || !isspace((unsigned char)line[7])) return;
    const char *m = line + 7;
    while (*m == ' ' || *m == '\t') m++;
    const char *ns = m;
    while (isalnum((unsigned char)*m) || *m == '_') m++;
    size_t nlen = (size_t)(m - ns);
    if (nlen == 0u || nlen >= MAX_NAME_LEN) return;
    char mname[MAX_NAME_LEN];
    memcpy(mname, ns, nlen);
    mname[nlen] = '\0';
    char sig[MAX_SIG_LEN];
    char plist[MAX_SIG_LEN] = "";
    if (*m == '(') {
        const char *ps = m + 1;
        const char *pe = strchr(ps, ')');
        if (pe && pe < line_end) {
            size_t plen = (size_t)(pe - ps);
            if (plen >= sizeof(plist)) plen = sizeof(plist) - 1u;
            memcpy(plist, ps, plen);
            plist[plen] = '\0';
            const char *friendly = friendly_variadic_params(mname);
            if (friendly) snprintf(plist, sizeof(plist), "%s", friendly);
            snprintf(sig, sizeof(sig), "#define %s(%s)", mname, plist);
        } else {
            snprintf(sig, sizeof(sig), "#define %s", mname);
        }
    } else {
        snprintf(sig, sizeof(sig), "#define %s", mname);
    }
    register_symbol(mname, KIND_MACRO, hdr_file, sig, plist, pending_comment);
}

static void parse_standalone_enum_(const char *start, const char *stmt_end, const char *hdr_file) {
    size_t elen_tot = (size_t)(stmt_end - start);
    const char *lb = (const char *)memchr(start, '{', elen_tot);
    const char *rb = lb ? (const char *)memchr(lb, '}', (size_t)(stmt_end - lb)) : NULL;
    char tname[MAX_NAME_LEN] = "";
    const char *q = stmt_end;
    while (*q && isspace((unsigned char)*q)) q++;
    if (strncmp(q, "typedef", 7) == 0 && isspace((unsigned char)q[7])) {
        const char *semi = strchr(q, ';');
        if (semi && semi - q < 96) {
            const char *te = semi - 1;
            while (te > q && isspace((unsigned char)*te)) te--;
            const char *ts = te + 1;
            while (te > q && (isalnum((unsigned char)te[-1]) || te[-1] == '_')) te--;
            size_t tl = (size_t)(ts - te);
            if (tl > 0u && tl < sizeof(tname)) {
                memcpy(tname, te, tl);
                tname[tl] = '\0';
            }
        }
    }
    parse_enum_constants_(lb, rb, tname, hdr_file);
}

static void parse_typedef_decl_(const char *start, const char *stmt_end,
                                const char *hdr_file, const char *pending_comment) {
    size_t tlen = (size_t)(stmt_end - start);
    const char *end = stmt_end - 1;
    while (end > start && (*end == ';' || isspace((unsigned char)*end))) end--;
    if (end > start && *end == ')') {
        const char *fp = strstr(start, "(*");
        if (!fp || fp >= end) return;
        const char *ns = fp + 2;
        while (ns < end && isspace((unsigned char)*ns)) ns++;
        const char *ne = ns;
        while (ne < end && (isalnum((unsigned char)*ne) || *ne == '_')) ne++;
        size_t nlen = (size_t)(ne - ns);
        if (nlen == 0u || nlen >= MAX_NAME_LEN) return;
        char tname[MAX_NAME_LEN], raw_fp[MAX_SIG_LEN], sig[MAX_SIG_LEN];
        memcpy(tname, ns, nlen);
        tname[nlen] = '\0';
        size_t cp = tlen < sizeof(raw_fp) - 1u ? tlen : sizeof(raw_fp) - 1u;
        memcpy(raw_fp, start, cp);
        raw_fp[cp] = '\0';
        collapse_ws(raw_fp, sig, sizeof(sig));
        register_symbol(tname, KIND_TYPE, hdr_file, sig, NULL, pending_comment);
        return;
    }
    if (end <= start || !(isalnum((unsigned char)*end) || *end == '_')) return;
    const char *ne = end + 1;
    while (end > start && (isalnum((unsigned char)end[-1]) || end[-1] == '_')) end--;
    size_t nlen = (size_t)(ne - end);
    if (nlen == 0u || nlen >= MAX_NAME_LEN) return;
    char tname[MAX_NAME_LEN], sig[MAX_SIG_LEN];
    memcpy(tname, end, nlen);
    tname[nlen] = '\0';
    bool is_enum = (strstr(start, "enum") && strstr(start, "enum") < start + 16);
    if (is_enum) {
        snprintf(sig, sizeof(sig), "typedef enum { ... } %s;", tname);
    } else if (strstr(start, "struct") && strstr(start, "struct") < start + 16 &&
               memchr(start, '{', tlen) != NULL && tlen >= 56u) {
        snprintf(sig, sizeof(sig), "typedef struct { ... } %s;", tname);
    } else {
        char tmp[128];
        size_t cp = tlen < sizeof(tmp) - 1u ? tlen : sizeof(tmp) - 1u;
        memcpy(tmp, start, cp);
        tmp[cp] = '\0';
        collapse_ws(tmp, sig, sizeof(sig));
    }
    register_symbol(tname, KIND_TYPE, hdr_file, sig, NULL, pending_comment);
    if (is_enum) {
        const char *lb = (const char *)memchr(start, '{', tlen);
        const char *rb = lb ? (const char *)memchr(lb, '}', (size_t)(end - lb)) : NULL;
        parse_enum_constants_(lb, rb, tname, hdr_file);
    }
}

static void parse_func_decl_(const char *start, const char *decl_end,
                             const char *hdr_file, const char *pending_comment) {
    size_t dlen = (size_t)(decl_end - start);
    if (dlen <= 4u || dlen >= 600u) return;
    char raw[640], flat[MAX_SIG_LEN];
    memcpy(raw, start, dlen);
    raw[dlen] = '\0';
    if (raw[dlen - 1u] == ';') raw[dlen - 1u] = '\0';
    collapse_ws(raw, flat, sizeof(flat));

    char *sig_start = flat;
    if (strncmp(sig_start, "IG_ALWAYS_INLINE_ ", 18) == 0) sig_start += 18;
    if (strncmp(sig_start, "static inline ", 14) == 0) sig_start += 14;
    char *lp = strchr(sig_start, '(');
    char *rp = NULL;
    if (lp) {
        int par_depth = 0;
        for (char *q = lp; *q; q++) {
            if (*q == '(') par_depth++;
            else if (*q == ')') {
                par_depth--;
                if (par_depth == 0) { rp = q; break; }
            }
        }
    }
    if (!lp || !rp || rp <= lp) return;
    char *ne = lp;
    while (ne > sig_start && isspace((unsigned char)ne[-1])) ne--;
    char *ns = ne;
    while (ns > sig_start && (isalnum((unsigned char)ns[-1]) || ns[-1] == '_')) ns--;
    size_t nlen = (size_t)(ne - ns);
    if (nlen <= 3u || nlen >= MAX_NAME_LEN || strncmp(ns, "ig_", 3) != 0) return;
    char fname[MAX_NAME_LEN], plist[MAX_SIG_LEN];
    memcpy(fname, ns, nlen);
    fname[nlen] = '\0';
    size_t plen = (size_t)(rp - (lp + 1));
    if (plen >= sizeof(plist)) plen = sizeof(plist) - 1u;
    memcpy(plist, lp + 1, plen);
    plist[plen] = '\0';
    rp[1] = '\0';
    register_symbol(fname, KIND_FUNC, hdr_file, sig_start, plist, pending_comment);
}

static void parse_header_file(const char *full_path, const char *hdr_file) {
    size_t len = 0u;
    char *src = read_whole_file(full_path, &len);
    if (!src) return;

    char pending_comment[MAX_DESC_LEN] = "";
    const char *p = src;
    int brace_depth = 0;

    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r') p++;
        if (*p == '\n') { p++; continue; }

        if (p[0] == '/' && p[1] == '*') {
            const char *end = strstr(p + 2, "*/");
            if (!end) break;
            size_t clen = (size_t)(end + 2 - p);
            char raw[1024];
            if (clen >= sizeof(raw)) clen = sizeof(raw) - 1u;
            memcpy(raw, p, clen);
            raw[clen] = '\0';
            if (brace_depth == 0) clean_comment_block(raw, pending_comment, sizeof(pending_comment));
            p = end + 2;
            continue;
        }
        if (p[0] == '/' && p[1] == '/') {
            const char *nl = strchr(p, '\n');
            size_t clen = nl ? (size_t)(nl - p) : strlen(p);
            char raw[512];
            if (clen >= sizeof(raw)) clen = sizeof(raw) - 1u;
            memcpy(raw, p, clen);
            raw[clen] = '\0';
            if (brace_depth == 0) clean_comment_block(raw, pending_comment, sizeof(pending_comment));
            p = nl ? nl + 1 : p + clen;
            continue;
        }
        if (*p == '#') {
            const char *line = p;
            while (*p) {
                if (*p == '\\' && (p[1] == '\n' || (p[1] == '\r' && p[2] == '\n'))) {
                    p += (p[1] == '\r') ? 3 : 2;
                    continue;
                }
                if (*p == '\n') { p++; break; }
                p++;
            }
            if (brace_depth == 0) parse_define_directive_(line, p, hdr_file, pending_comment);
            pending_comment[0] = '\0';
            continue;
        }
        if (strncmp(p, "extern \"C\"", 10) == 0) {
            const char *b = strchr(p, '{');
            p = b ? (b + 1) : (p + 10);
            continue;
        }
        if (*p == '}') { if (brace_depth > 0) brace_depth--; p++; continue; }
        if (*p == '{') { brace_depth++; p++; continue; }
        if (brace_depth > 0) {
            while (*p && *p != '{' && *p != '}' && *p != '\n') p++;
            continue;
        }
        if (strncmp(p, "enum", 4) == 0 && (isspace((unsigned char)p[4]) || p[4] == '{')) {
            const char *start = p;
            p = skip_balanced_stmt_(p);
            parse_standalone_enum_(start, p, hdr_file);
            continue;
        }
        if (strncmp(p, "typedef", 7) == 0 && isspace((unsigned char)p[7])) {
            const char *start = p;
            p = skip_balanced_stmt_(p);
            parse_typedef_decl_(start, p, hdr_file, pending_comment);
            pending_comment[0] = '\0';
            continue;
        }

        const char *start = p;
        int pd = 0;
        bool hit_brace = false;
        while (*p) {
            if (*p == '/' && p[1] == '*') {
                const char *e = strstr(p + 2, "*/");
                if (!e) break;
                p = e + 2;
                continue;
            }
            if (*p == '(') pd++;
            else if (*p == ')' && pd > 0) pd--;
            else if (*p == ';' && pd == 0) { p++; break; }
            else if (*p == '{' && pd == 0) { hit_brace = true; break; }
            p++;
        }
        parse_func_decl_(start, p, hdr_file, pending_comment);
        if (hit_brace && *p == '{') {
            int bd = 0;
            while (*p) {
                if (*p == '\'' || *p == '"') {
                    char qc = *p++;
                    while (*p && *p != qc) {
                        if (*p == '\\' && p[1]) p += 2;
                        else p++;
                    }
                    if (*p == qc) p++;
                    continue;
                }
                if (*p == '{') bd++;
                else if (*p == '}') { bd--; if (bd == 0) { p++; break; } }
                p++;
            }
        }
        pending_comment[0] = '\0';
    }
    free(src);
}

#endif /* IGNI_GEN_API_DOCS_PARSE_H */
