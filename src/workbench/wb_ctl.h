/* wb_ctl.h — Stage-scoped audit and ig_wb_handle_ctl_cmd dispatch */
/* ==================== Stage-Scoped Audit ==================== */

static uint32_t wb_count_subtree_nodes(const ig_ctx_t *ctx, ig_node_t node, int depth) {
    if (!ctx || depth > 256 || ig_node_is_null(node) || !ig_node_is_alive(ctx, node)) return 0u;
    uint32_t total = 1u;
    for (ig_node_t ch = ig_node_first_child(ctx, node);
         !ig_node_is_null(ch);
         ch = ig_node_next_sibling(ctx, ch)) {
        total += wb_count_subtree_nodes(ctx, ch, depth + 1);
    }
    return total;
}

bool ig_wb_run_stage_audit(ig_wb_t *wb, ig_wb_audit_summary_t *out) {
    if (!wb || !wb->ctx || ig_win_is_null(wb->win) || !out) return false;
    memset(out, 0, sizeof(*out));
    wb_settle_now(wb);

    ig_node_t scope_root = ig_node_is_alive(wb->ctx, wb->stage_content)
                         ? wb->stage_content : wb->stage_node;
    if (ig_node_is_null(scope_root)) return false;

    out->nodes_checked = wb_count_subtree_nodes(wb->ctx, scope_root, 0);

    ig_audit_report_t rep;
    ig_audit_report_init(&rep, ig_alloc_default());
    (void)ig_audit_window(wb->ctx, wb->win, &rep);

    for (uint32_t i = 0u; i < rep.count; i++) {
        const ig_audit_issue_t *iss = &rep.issues[i];
        if (!wb_node_is_descendant(wb->ctx, iss->node, scope_root)) continue;
        out->total_issues++;
        if (!out->first_issue[0]) {
            snprintf(out->first_issue, sizeof(out->first_issue), "[%s] %.140s",
                     ig_audit_code_name(iss->code), iss->detail);
        }
        if (out->issue_count < IG_WB_AUDIT_MAX_ISSUES) {
            snprintf(out->issues[out->issue_count], sizeof(out->issues[0]), "%s: %.120s",
                     ig_audit_code_name(iss->code), iss->detail);
            out->issue_count++;
        }
        switch (iss->code) {
            case IG_AUDIT_OVERFLOW_X:
            case IG_AUDIT_CHILD_OVERFLOW_X:
            case IG_AUDIT_CHILD_OVERFLOW_Y:
            case IG_AUDIT_TEXT_OVERFLOW:
            case IG_AUDIT_SIBLING_OVERLAP:
            case IG_AUDIT_ZERO_SIZE_CONTENT:
            case IG_AUDIT_FIT_POPOUT_SCROLL:
                out->overflow_issues++;
                break;
            case IG_AUDIT_CONTRAST_LOW:
            case IG_AUDIT_NON_TEXT_CONTRAST:
            case IG_AUDIT_FOCUS_RING_CONTRAST:
            case IG_AUDIT_SURFACE_UNSEPARATED:
            case IG_AUDIT_THEME_LADDER:
                out->contrast_issues++;
                break;
            default:
                out->a11y_issues++;
                break;
        }
    }

    ig_audit_report_free(&rep);
    return true;
}

#ifndef IG_NO_CTL
/* ==================== Shared Ctl Command Dispatcher ==================== */

static void wb_unquote_tail(const char *src, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!src) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0u && isspace((unsigned char)src[len - 1u])) len--;
    if (len >= 2u && ((src[0] == '"' && src[len - 1u] == '"') ||
                      (src[0] == '\'' && src[len - 1u] == '\''))) {
        src++;
        len -= 2u;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(out, src, len);
    out[len] = '\0';
}

static bool wb_handle_ctl_ab(ig_wb_t *wb, const char *line, ig_str_buf_t *resp) {
    ig_ctx_t *ctx = wb->ctx;

    if (strcmp(line, "ab") == 0 || strcmp(line, "ab --pending") == 0) {
        bool only_pending = (strstr(line, "--pending") != NULL);
        return ig_wb_ab_to_json(wb, only_pending, resp);
    }

    if (strncmp(line, "ab-select ", 10) == 0) {
        const char *p = line + 10;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok1[128] = "", tok2[64] = "";
        size_t t1 = 0u;
        while (*p && !isspace((unsigned char)*p) && t1 + 1u < sizeof(tok1)) tok1[t1++] = *p++;
        tok1[t1] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;
        size_t t2 = 0u;
        while (*p && !isspace((unsigned char)*p) && t2 + 1u < sizeof(tok2)) tok2[t2++] = *p++;
        tok2[t2] = '\0';

        int32_t idx = wb_ab_resolve_id_or_idx(ctx, tok1);
        if (idx < 0) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"A/B item not found\"}\n");
            return true;
        }
        ig_ab_item_info_t info;
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);
        int32_t opt_idx = -1;
        if (tok2[0]) {
            const char *ep = NULL;
            long v = 0L;
            if (!wb_parse_long(tok2, &v, &ep) || !ep || *ep != '\0' || v < 0L || (uint32_t)v >= info.option_count) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"invalid option_idx\"}\n");
                return true;
            }
            opt_idx = (int32_t)v;
        }

        (void)ig_wb_ab_select(wb, tok1, opt_idx);
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);

        char head[192];
        snprintf(head, sizeof(head), "{\"ok\":true,\"idx\":%d,\"id\":", idx);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, info.id);
        snprintf(head, sizeof(head), ",\"selected_idx\":%d,\"selected_label\":", info.selected_idx);
        ig_str_buf_append_cstr(resp, head);
        wb_json_escape(resp, info.options[info.selected_idx]);
        ig_str_buf_append_cstr(resp, ",\"diff_summary\":");
        wb_json_escape(resp, wb->ab_diff_summary);
        snprintf(head, sizeof(head),
                 ",\"modified\":%u,\"added\":%u,\"moved\":%u,\"text_diffs\":%u}\n",
                 wb->ab_diff_modified, wb->ab_diff_added, wb->ab_diff_moved, wb->ab_text_diff_count);
        ig_str_buf_append_cstr(resp, head);
        return true;
    }

    if (strncmp(line, "ab-pick ", 8) == 0) {
        const char *p = line + 8;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok1[128] = "", tok2[64] = "";
        size_t t1 = 0u;
        while (*p && !isspace((unsigned char)*p) && t1 + 1u < sizeof(tok1)) tok1[t1++] = *p++;
        tok1[t1] = '\0';
        while (*p && isspace((unsigned char)*p)) p++;
        size_t t2 = 0u;
        while (*p && !isspace((unsigned char)*p) && t2 + 1u < sizeof(tok2)) tok2[t2++] = *p++;
        tok2[t2] = '\0';

        int32_t idx = wb_ab_resolve_id_or_idx(ctx, tok1);
        if (idx < 0) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"A/B item not found\"}\n");
            return true;
        }
        ig_ab_item_info_t info;
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);
        int32_t opt_idx = info.selected_idx;
        if (tok2[0]) {
            const char *ep = NULL;
            long v = 0L;
            if (!wb_parse_long(tok2, &v, &ep) || !ep || *ep != '\0' || v < 0L || (uint32_t)v >= info.option_count) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"invalid option_idx\"}\n");
                return true;
            }
            opt_idx = (int32_t)v;
        }
        (void)ig_wb_ab_pick(wb, tok1, opt_idx);
        (void)ig_ab_item_info(ctx, (uint32_t)idx, &info);

        char head[160];
        snprintf(head, sizeof(head), "{\"ok\":true,\"idx\":%d,\"id\":", idx);
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, info.id);
        snprintf(head, sizeof(head), ",\"picked_idx\":%d,\"picked_label\":", info.picked_idx);
        ig_str_buf_append_cstr(resp, head);
        wb_json_escape(resp, (info.picked_idx >= 0) ? info.options[info.picked_idx] : "");
        snprintf(head, sizeof(head), ",\"picked_count\":%u,\"count\":%u}\n",
                 wb_ab_count_picked(ctx), ig_ab_count(ctx));
        ig_str_buf_append_cstr(resp, head);
        return true;
    }

    if (strcmp(line, "ab-clear") == 0) {
        ig_wb_ab_clear_picks(wb);
        char out[96];
        snprintf(out, sizeof(out), "{\"ok\":true,\"picked_count\":0,\"count\":%u}\n", ig_ab_count(ctx));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }
    return false;
}

static bool wb_handle_ctl_comments(ig_wb_t *wb, const char *line, ig_str_buf_t *resp) {
    if (strcmp(line, "comments") == 0 || strcmp(line, "comments --open") == 0) {
        bool only_open = (strstr(line, "--open") != NULL);
        return ig_wb_comments_to_json(wb, only_open, resp);
    }

    if (strncmp(line, "comment-add ", 12) == 0) {
        const char *p = line + 12;
        const char *ep1 = NULL, *ep2 = NULL;
        double x = 0.0, y = 0.0;
        bool ok1 = wb_parse_double(p, &x, &ep1);
        bool ok2 = ok1 && wb_parse_double(ep1, &y, &ep2);
        char note[512];
        wb_unquote_tail(ok2 ? ep2 : "", note, sizeof(note));
        if (!ok1 || !ok2 || !note[0]) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-add <x> <y> <text...>\"}\n");
            return true;
        }
        uint32_t cid = ig_wb_add_comment_at_screen(wb, (float)x, (float)y, note);
        wb_comment_t *added = wb_find_comment(wb, cid);
        if (!added) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"failed to create comment\"}\n");
            return true;
        }
        char head[96];
        snprintf(head, sizeof(head), "{\"ok\":true,\"id\":%u,\"comment\":", added->id);
        ig_str_buf_set_cstr(resp, head);
        wb_append_comment_json(resp, added);
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-resolve ", 16) == 0) {
        const char *p = line + 16;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: comment-resolve <id> [reply...]\"}\n");
            return true;
        }
        wb_comment_t *c = wb_find_comment(wb, (uint32_t)id);
        if (!c) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        char reply[512];
        wb_unquote_tail(ep, reply, sizeof(reply));
        (void)ig_wb_resolve_comment(wb, (uint32_t)id, reply[0] ? reply : NULL);
        char head[128];
        snprintf(head, sizeof(head),
                 "{\"ok\":true,\"id\":%lu,\"resolved\":true,\"open_count\":%u,\"reply\":",
                 id, ig_wb_comment_open_count(wb));
        ig_str_buf_set_cstr(resp, head);
        wb_json_escape(resp, c->reply);
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "comment-reopen ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !ig_wb_reopen_comment(wb, (uint32_t)id)) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"resolved\":false,\"open_count\":%u}\n",
                 id, ig_wb_comment_open_count(wb));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strncmp(line, "comment-delete ", 15) == 0) {
        const char *p = line + 15;
        char *ep = NULL;
        unsigned long id = strtoul(p, &ep, 10);
        if (!ep || ep == p || id == 0ul || !ig_wb_delete_comment(wb, (uint32_t)id)) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"comment not found\"}\n");
            return true;
        }
        char out[128];
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"id\":%lu,\"count\":%u,\"open_count\":%u}\n",
                 id, wb->comment_count, ig_wb_comment_open_count(wb));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strcmp(line, "comment-clear") == 0) {
        ig_wb_clear_comments(wb);
        ig_str_buf_set_cstr(resp, "{\"ok\":true,\"count\":0,\"open_count\":0}\n");
        return true;
    }
    return false;
}

static bool wb_handle_ctl_shaders(ig_wb_t *wb, const char *line, ig_str_buf_t *resp) {
    ig_ctx_t *ctx = wb->ctx;

    if (strcmp(line, "shaders") == 0) {
        return ig_wb_shaders_to_json(wb, resp);
    }

    if (strncmp(line, "shader-isolate ", 15) == 0) {
        const char *p = line + 15;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok[128] = "";
        size_t tl = 0u;
        while (*p && !isspace((unsigned char)*p) && tl + 1u < sizeof(tok)) tok[tl++] = *p++;
        tok[tl] = '\0';

        if (!tok[0] || strcmp(tok, "off") == 0 || strcmp(tok, "none") == 0) {
            (void)ig_wb_shader_isolate(wb, "off");
            ig_str_buf_set_cstr(resp, "{\"ok\":true,\"isolated\":false,\"shader\":\"\"}\n");
            return true;
        }
        int32_t sidx = wb_shader_resolve_token(ctx, tok);
        if (sidx < 0 || !ig_wb_shader_isolate(wb, tok)) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"shader not found\"}\n");
            return true;
        }
        ig_shader_info_t info;
        (void)ig_shader_get_info(ctx, (uint32_t)sidx, &info);
        char out[192];
        snprintf(out, sizeof(out), "{\"ok\":true,\"isolated\":true,\"idx\":%d,\"id\":%u,\"shader\":",
                 sidx, info.id);
        ig_str_buf_set_cstr(resp, out);
        wb_json_escape(resp, info.name ? info.name : "");
        ig_str_buf_append_cstr(resp, "}\n");
        return true;
    }

    if (strncmp(line, "shader-param ", 13) == 0) {
        const char *p = line + 13;
        while (*p && isspace((unsigned char)*p)) p++;
        char tok[128] = "";
        size_t tl = 0u;
        while (*p && !isspace((unsigned char)*p) && tl + 1u < sizeof(tok)) tok[tl++] = *p++;
        tok[tl] = '\0';
        const char *ep1 = NULL, *ep2 = NULL;
        long pidx = 0L;
        double val = 0.0;
        bool ok1 = wb_parse_long(p, &pidx, &ep1);
        bool ok2 = ok1 && wb_parse_double(ep1, &val, &ep2);
        int32_t sidx = wb_shader_resolve_token(ctx, tok);
        if (sidx < 0 || !ok1 || !ok2 || pidx < 0L || pidx >= (long)IG_SHADER_MAX_PARAMS) {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: shader-param <id|name> <param_idx> <value>\"}\n");
            return true;
        }
        (void)ig_wb_shader_set_param(wb, tok, (uint32_t)pidx, (float)val);
        char out[160];
        snprintf(out, sizeof(out), "{\"ok\":true,\"idx\":%d,\"param_idx\":%ld,\"value\":%.4f}\n",
                 sidx, pidx, val);
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    if (strncmp(line, "shader-drs ", 11) == 0) {
        const char *p = line + 11;
        while (*p && isspace((unsigned char)*p)) p++;
        if (strcmp(p, "on") == 0) {
            (void)ig_wb_shader_set_drs(wb, true, true, 1.0f);
        } else if (strcmp(p, "off") == 0) {
            (void)ig_wb_shader_set_drs(wb, true, false, 1.0f);
        } else {
            const char *ep = NULL;
            double sc = 1.0;
            if (!wb_parse_double(p, &sc, &ep) || !ep || ep == p) {
                ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: shader-drs <on|off|0.25..1.0>\"}\n");
                return true;
            }
            (void)ig_wb_shader_set_drs(wb, false, false, (float)sc);
        }
        char out[128];
        snprintf(out, sizeof(out), "{\"ok\":true,\"drs_scale\":%.2f}\n", (double)ig_shader_render_scale(ctx));
        ig_str_buf_set_cstr(resp, out);
        return true;
    }
    return false;
}

bool ig_wb_handle_ctl_cmd(ig_wb_t *wb, const char *line, ig_str_buf_t *resp) {
    if (!wb || !wb->ctx || !line || !resp) return false;
    if (wb_handle_ctl_ab(wb, line, resp))       return true;
    if (wb_handle_ctl_comments(wb, line, resp)) return true;
    if (wb_handle_ctl_shaders(wb, line, resp))  return true;

    if (strncmp(line, "breakpoint ", 11) == 0) {
        const char *p = line + 11;
        while (*p && isspace((unsigned char)*p)) p++;
        ig_wb_bp_t bp = IG_WB_BP_FULL;
        if (strcmp(p, "full") == 0 || strcmp(p, "0") == 0)      bp = IG_WB_BP_FULL;
        else if (strcmp(p, "xs") == 0 || strcmp(p, "1") == 0)   bp = IG_WB_BP_XS;
        else if (strcmp(p, "sm") == 0 || strcmp(p, "2") == 0)   bp = IG_WB_BP_SM;
        else if (strcmp(p, "md") == 0 || strcmp(p, "3") == 0)   bp = IG_WB_BP_MD;
        else if (strcmp(p, "lg") == 0 || strcmp(p, "4") == 0)   bp = IG_WB_BP_LG;
        else {
            ig_str_buf_set_cstr(resp, "{\"ok\":false,\"error\":\"Usage: breakpoint <full|xs|sm|md|lg>\"}\n");
            return true;
        }
        ig_wb_set_breakpoint(wb, bp);
        wb_settle_now(wb);
        char out[96];
        snprintf(out, sizeof(out), "{\"ok\":true,\"breakpoint\":%d}\n", (int)bp);
        ig_str_buf_set_cstr(resp, out);
        return true;
    }

    return false;
}
#endif /* !IG_NO_CTL */
