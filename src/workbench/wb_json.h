/* wb_json.h — RFC 8259 JSON serializer & parser for comments and A/B review */
/* ==================== RFC 8259 Comment JSON Serializer & Loader ==================== */

static void wb_json_escape(ig_str_buf_t *out, const char *s) {
    ig_str_buf_append_cstr(out, "\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') {
            char e[2] = { '\\', (char)*p };
            ig_str_buf_append(out, e, 2u);
        } else if (*p == '\n') {
            ig_str_buf_append_cstr(out, "\\n");
        } else if (*p == '\r') {
            ig_str_buf_append_cstr(out, "\\r");
        } else if (*p == '\t') {
            ig_str_buf_append_cstr(out, "\\t");
        } else if (*p < 0x20u) {
            char u[8];
            snprintf(u, sizeof(u), "\\u%04x", (unsigned)*p);
            ig_str_buf_append_cstr(out, u);
        } else {
            char ch = (char)*p;
            ig_str_buf_append(out, &ch, 1u);
        }
    }
    ig_str_buf_append_cstr(out, "\"");
}

static void wb_append_comment_json(ig_str_buf_t *out, const wb_comment_t *c) {
    char num[256];
    snprintf(num, sizeof(num),
             "{\"id\":%u,\"resolved\":%s,\"route\":",
             c->id, c->resolved ? "true" : "false");
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->route);

    snprintf(num, sizeof(num),
             ",\"dark\":%s,\"viewport\":{\"w\":%.1f,\"h\":%.1f,\"font_px\":%.1f},"
             "\"target\":{\"kind\":",
             c->dark ? "true" : "false",
             (double)c->win_w, (double)c->win_h, (double)c->font_px);
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->target_kind);
    ig_str_buf_append_cstr(out, ",\"role\":");
    wb_json_escape(out, c->target_role);
    ig_str_buf_append_cstr(out, ",\"label\":");
    wb_json_escape(out, c->target_label);

    snprintf(num, sizeof(num),
             ",\"rect\":[%.1f,%.1f,%.1f,%.1f]},"
             "\"anchor\":{\"rel_x\":%.3f,\"rel_y\":%.3f,\"stage_x\":%.1f,\"stage_y\":%.1f},"
             "\"text\":",
             (double)c->target_rect[0], (double)c->target_rect[1],
             (double)c->target_rect[2], (double)c->target_rect[3],
             (double)c->rel_x, (double)c->rel_y,
             (double)c->stage_x, (double)c->stage_y);
    ig_str_buf_append_cstr(out, num);
    wb_json_escape(out, c->text);
    ig_str_buf_append_cstr(out, ",\"reply\":");
    wb_json_escape(out, c->reply);
    ig_str_buf_append_cstr(out, ",\"snapshot_path\":");
    wb_json_escape(out, c->snapshot_path);
    if (c->ab_id[0]) {
        ig_str_buf_append_cstr(out, ",\"ab_id\":");
        wb_json_escape(out, c->ab_id);
        snprintf(num, sizeof(num), ",\"ab_option_idx\":%d,\"ab_option_label\":", c->ab_option_idx);
        ig_str_buf_append_cstr(out, num);
        wb_json_escape(out, c->ab_option_label);
    }
    if (c->shader_name[0]) {
        ig_str_buf_append_cstr(out, ",\"shader\":");
        wb_json_escape(out, c->shader_name);
    }
    ig_str_buf_append_cstr(out, "}");
}

static bool wb_comments_save(const ig_wb_t *wb) {
    if (!wb || !wb->cfg.ops.on_save_comments_json) return false;
    ig_str_buf_t out;
    ig_str_buf_init(&out, ig_alloc_default());

    char head[128];
    snprintf(head, sizeof(head), "{\"version\":1,\"next_id\":%u,\"comments\":[",
             wb->next_comment_id ? wb->next_comment_id : 1u);
    ig_str_buf_set_cstr(&out, head);
    for (uint32_t i = 0u; i < wb->comment_count; i++) {
        if (i > 0u) ig_str_buf_append_cstr(&out, ",");
        wb_append_comment_json(&out, &wb->comments[i]);
    }
    ig_str_buf_append_cstr(&out, "]}\n");

    bool ok = wb->cfg.ops.on_save_comments_json(ig_str_buf_cstr(&out), out.len, wb->cfg.ud);
    ig_str_buf_free(&out);
    return ok;
}

static void wb_j_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool wb_j_hex4(const char **p, uint32_t *out) {
    uint32_t code = 0u;
    for (int k = 0; k < 4; k++) {
        unsigned char h = (unsigned char)**p;
        if (!wb_isxdigit(h)) return false;
        (*p)++;
        uint32_t d = (h >= '0' && h <= '9') ? (uint32_t)(h - '0')
                   : (h >= 'a' && h <= 'f') ? (uint32_t)(h - 'a' + 10)
                   : (uint32_t)(h - 'A' + 10);
        code = (code << 4) | d;
    }
    *out = code;
    return true;
}

static size_t wb_utf8_encode(uint32_t cp, char dst[4]) {
    if (cp < 0x80u) {
        dst[0] = (char)cp;
        return 1u;
    }
    if (cp < 0x800u) {
        dst[0] = (char)(0xC0u | (cp >> 6));
        dst[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2u;
    }
    if (cp < 0x10000u) {
        dst[0] = (char)(0xE0u | (cp >> 12));
        dst[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3u;
    }
    if (cp <= 0x10FFFFu) {
        dst[0] = (char)(0xF0u | (cp >> 18));
        dst[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
        dst[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        dst[3] = (char)(0x80u | (cp & 0x3Fu));
        return 4u;
    }
    dst[0] = '?';
    return 1u;
}

static bool wb_j_str(const char **p, char *out, size_t cap) {
    wb_j_ws(p);
    if (**p != '"') return false;
    (*p)++;
    size_t oi = 0u;
    while (**p && **p != '"') {
        char ch = *(*p)++;
        if (ch == '\\' && **p) {
            char e = *(*p)++;
            if (e == 'n')      ch = '\n';
            else if (e == 'r') ch = '\r';
            else if (e == 't') ch = '\t';
            else if (e == 'b') ch = '\b';
            else if (e == 'f') ch = '\f';
            else if (e == 'u') {
                uint32_t cp = 0u;
                if (!wb_j_hex4(p, &cp)) return false;
                if (cp >= 0xD800u && cp <= 0xDBFFu && (*p)[0] == '\\' && (*p)[1] == 'u') {
                    const char *save = *p;
                    *p += 2;
                    uint32_t lo = 0u;
                    if (wb_j_hex4(p, &lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                        cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                    } else {
                        *p = save;
                    }
                }
                char u8[4];
                size_t ulen = wb_utf8_encode(cp, u8);
                if (out && oi + ulen < cap) {
                    memcpy(out + oi, u8, ulen);
                    oi += ulen;
                }
                continue;
            } else {
                ch = e;
            }
        }
        if (out && oi + 1u < cap) out[oi++] = ch;
    }
    if (**p != '"') return false;
    (*p)++;
    if (out && cap > 0u) out[oi] = '\0';
    return true;
}

static bool wb_j_num(const char **p, double *out) {
    wb_j_ws(p);
    const char *ep = NULL;
    double v = 0.0;
    if (!wb_parse_double(*p, &v, &ep) || ep == *p) return false;
    *p = ep;
    if (out) *out = v;
    return true;
}

static bool wb_j_bool(const char **p, bool *out) {
    wb_j_ws(p);
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; if (out) *out = true; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; if (out) *out = false; return true; }
    return false;
}

static bool wb_j_skip_val(const char **p, int depth) {
    if (depth > 32) return false;
    wb_j_ws(p);
    if (**p == '"') return wb_j_str(p, NULL, 0u);
    if (**p == '{') {
        (*p)++;
        wb_j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            if (!wb_j_str(p, NULL, 0u)) return false;
            wb_j_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!wb_j_skip_val(p, depth + 1)) return false;
            wb_j_ws(p);
            if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++;
        wb_j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!wb_j_skip_val(p, depth + 1)) return false;
            wb_j_ws(p);
            if (**p == ']') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    return wb_j_num(p, NULL);
}

static bool wb_j_parse_comment(const char **p, wb_comment_t *c) {
    memset(c, 0, sizeof(*c));
    snprintf(c->route, sizeof(c->route), "#/");
    c->rel_x         = 0.5f;
    c->rel_y         = 0.5f;
    c->ab_option_idx = -1;
    wb_j_ws(p);
    if (**p != '{') return false;
    (*p)++;
    wb_j_ws(p);
    if (**p == '}') { (*p)++; return true; }
    for (;;) {
        char key[64];
        if (!wb_j_str(p, key, sizeof(key))) return false;
        wb_j_ws(p);
        if (**p != ':') return false;
        (*p)++;
        wb_j_ws(p);
        if (strcmp(key, "id") == 0) {
            double v = 0.0;
            if (!wb_j_num(p, &v)) return false;
            c->id = (v > 0.0) ? (uint32_t)v : 0u;
        } else if (strcmp(key, "resolved") == 0) {
            if (!wb_j_bool(p, &c->resolved)) return false;
        } else if (strcmp(key, "dark") == 0) {
            if (!wb_j_bool(p, &c->dark)) return false;
        } else if (strcmp(key, "route") == 0) {
            char raw_r[128];
            if (!wb_j_str(p, raw_r, sizeof(raw_r))) return false;
            wb_normalize_route(raw_r, c->route, sizeof(c->route));
        } else if (strcmp(key, "text") == 0) {
            if (!wb_j_str(p, c->text, sizeof(c->text))) return false;
        } else if (strcmp(key, "reply") == 0) {
            if (!wb_j_str(p, c->reply, sizeof(c->reply))) return false;
        } else if (strcmp(key, "snapshot_path") == 0) {
            if (!wb_j_str(p, c->snapshot_path, sizeof(c->snapshot_path))) return false;
        } else if (strcmp(key, "ab_id") == 0) {
            if (!wb_j_str(p, c->ab_id, sizeof(c->ab_id))) return false;
        } else if (strcmp(key, "ab_option_idx") == 0) {
            double dv = -1.0;
            if (!wb_j_num(p, &dv)) return false;
            c->ab_option_idx = (int32_t)dv;
        } else if (strcmp(key, "ab_option_label") == 0) {
            if (!wb_j_str(p, c->ab_option_label, sizeof(c->ab_option_label))) return false;
        } else if (strcmp(key, "shader") == 0) {
            if (!wb_j_str(p, c->shader_name, sizeof(c->shader_name))) return false;
        } else if (strcmp(key, "viewport") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char vk[32];
                if (!wb_j_str(p, vk, sizeof(vk))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                double dv = 0.0;
                if (strcmp(vk, "w") == 0 && wb_j_num(p, &dv))           c->win_w = (float)dv;
                else if (strcmp(vk, "h") == 0 && wb_j_num(p, &dv))      c->win_h = (float)dv;
                else if (strcmp(vk, "font_px") == 0 && wb_j_num(p, &dv)) c->font_px = (float)dv;
                else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else if (strcmp(key, "anchor") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char ak[32];
                if (!wb_j_str(p, ak, sizeof(ak))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                double dv = 0.0;
                if (strcmp(ak, "rel_x") == 0 && wb_j_num(p, &dv))        c->rel_x = (float)dv;
                else if (strcmp(ak, "rel_y") == 0 && wb_j_num(p, &dv))   c->rel_y = (float)dv;
                else if (strcmp(ak, "stage_x") == 0 && wb_j_num(p, &dv)) c->stage_x = (float)dv;
                else if (strcmp(ak, "stage_y") == 0 && wb_j_num(p, &dv)) c->stage_y = (float)dv;
                else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else if (strcmp(key, "target") == 0 && **p == '{') {
            (*p)++;
            wb_j_ws(p);
            while (**p && **p != '}') {
                char tk[32];
                if (!wb_j_str(p, tk, sizeof(tk))) return false;
                wb_j_ws(p);
                if (**p != ':') return false;
                (*p)++;
                wb_j_ws(p);
                if (strcmp(tk, "kind") == 0) {
                    if (!wb_j_str(p, c->target_kind, sizeof(c->target_kind))) return false;
                } else if (strcmp(tk, "role") == 0) {
                    if (!wb_j_str(p, c->target_role, sizeof(c->target_role))) return false;
                } else if (strcmp(tk, "label") == 0) {
                    if (!wb_j_str(p, c->target_label, sizeof(c->target_label))) return false;
                } else if (strcmp(tk, "rect") == 0 && **p == '[') {
                    (*p)++;
                    for (int ri = 0; ri < 4; ri++) {
                        double rv = 0.0;
                        if (!wb_j_num(p, &rv)) return false;
                        c->target_rect[ri] = (float)rv;
                        wb_j_ws(p);
                        if (ri < 3 && **p == ',') (*p)++;
                    }
                    wb_j_ws(p);
                    if (**p != ']') return false;
                    (*p)++;
                } else if (!wb_j_skip_val(p, 1)) return false;
                wb_j_ws(p);
                if (**p == ',') (*p)++;
            }
            if (**p != '}') return false;
            (*p)++;
        } else {
            if (!wb_j_skip_val(p, 1)) return false;
        }
        wb_j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        if (**p != ',') return false;
        (*p)++;
    }
}

bool ig_wb_comments_load_json(ig_wb_t *wb, const char *json) {
    if (!wb || !json || !json[0]) return false;

    wb->comment_count = 0u;
    uint32_t max_id = 0u;
    uint32_t file_next_id = 1u;

    const char *p = json;
    wb_j_ws(&p);
    if (*p != '{') return false;
    p++;
    wb_j_ws(&p);
    while (*p && *p != '}') {
        char key[64];
        if (!wb_j_str(&p, key, sizeof(key))) break;
        wb_j_ws(&p);
        if (*p != ':') break;
        p++;
        wb_j_ws(&p);
        if (strcmp(key, "next_id") == 0) {
            double dv = 1.0;
            if (wb_j_num(&p, &dv) && dv >= 1.0) file_next_id = (uint32_t)dv;
        } else if (strcmp(key, "comments") == 0 && *p == '[') {
            p++;
            wb_j_ws(&p);
            while (*p && *p != ']') {
                wb_comment_t tmp;
                if (!wb_j_parse_comment(&p, &tmp)) break;
                if (tmp.id == 0u) tmp.id = ++max_id;
                if (tmp.id > max_id) max_id = tmp.id;
                wb_comment_t *slot = wb_append_comment_slot(wb);
                if (slot) *slot = tmp;
                wb_j_ws(&p);
                if (*p == ',') p++;
                wb_j_ws(&p);
            }
            if (*p == ']') p++;
        } else {
            if (!wb_j_skip_val(&p, 1)) break;
        }
        wb_j_ws(&p);
        if (*p == ',') p++;
        wb_j_ws(&p);
    }
    wb->next_comment_id = (file_next_id > max_id + 1u) ? file_next_id : (max_id + 1u);
    if (wb->mounted) {
        wb_comments_rebuild_pins(wb);
        wb_comments_update_pins_badge(wb);
        if (wb->drawer_open) wb_comments_rebuild_drawer(wb);
    }
    wb_notify_comments_changed(wb);
    return true;
}

static void wb_comments_load(ig_wb_t *wb) {
    if (!wb || !wb->cfg.ops.on_load_comments_json) return;
    ig_str_buf_t buf;
    ig_str_buf_init(&buf, ig_alloc_default());
    if (wb->cfg.ops.on_load_comments_json(&buf, wb->cfg.ud) && buf.len > 0u) {
        (void)ig_wb_comments_load_json(wb, ig_str_buf_cstr(&buf));
    }
    ig_str_buf_free(&buf);
}



static bool wb_ab_save(const ig_wb_t *wb) {
    if (!wb || !wb->ctx || !wb->cfg.ops.on_save_ab_json) return false;
    uint32_t n = ig_ab_count(wb->ctx);

    ig_str_buf_t out;
    ig_str_buf_init(&out, ig_alloc_default());
    char head[128];
    snprintf(head, sizeof(head), "{\"version\":1,\"active_idx\":%d,\"items\":[",
             ig_ab_active_idx(wb->ctx));
    ig_str_buf_set_cstr(&out, head);

    for (uint32_t i = 0u; i < n; i++) {
        ig_ab_item_info_t info;
        if (!ig_ab_item_info(wb->ctx, i, &info)) continue;
        if (i > 0u) ig_str_buf_append_cstr(&out, ",");
        ig_str_buf_append_cstr(&out, "{\"id\":");
        wb_json_escape(&out, info.id);
        char nums[96];
        snprintf(nums, sizeof(nums), ",\"selected_idx\":%d,\"picked_idx\":%d,\"picked_label\":",
                 info.selected_idx, info.picked_idx);
        ig_str_buf_append_cstr(&out, nums);
        const char *plbl = (info.picked_idx >= 0 && (uint32_t)info.picked_idx < info.option_count)
                         ? info.options[info.picked_idx] : "";
        wb_json_escape(&out, plbl);
        ig_str_buf_append_cstr(&out, "}");
    }
    ig_str_buf_append_cstr(&out, "]}\n");

    bool ok = wb->cfg.ops.on_save_ab_json(ig_str_buf_cstr(&out), out.len, wb->cfg.ud);
    ig_str_buf_free(&out);
    return ok;
}

bool ig_wb_ab_load_json(ig_wb_t *wb, const char *json) {
    if (!wb || !json || !json[0]) return false;
    wb->ab_saved_count      = 0u;
    wb->ab_saved_active_idx = 0;
    wb->ab_saved_applied    = false;

    const char *p = json;
    wb_j_ws(&p);
    if (*p != '{') return false;
    p++;
    wb_j_ws(&p);
    while (*p && *p != '}') {
        char key[64];
        if (!wb_j_str(&p, key, sizeof(key))) break;
        wb_j_ws(&p);
        if (*p != ':') break;
        p++;
        wb_j_ws(&p);
        if (strcmp(key, "active_idx") == 0) {
            double dv = 0.0;
            if (wb_j_num(&p, &dv) && dv >= 0.0) wb->ab_saved_active_idx = (int32_t)dv;
        } else if (strcmp(key, "items") == 0 && *p == '[') {
            p++;
            wb_j_ws(&p);
            while (*p && *p != ']') {
                if (*p != '{') break;
                p++;
                wb_j_ws(&p);
                wb_ab_saved_t sv;
                memset(&sv, 0, sizeof(sv));
                sv.picked_idx = -1;
                while (*p && *p != '}') {
                    char ik[64];
                    if (!wb_j_str(&p, ik, sizeof(ik))) break;
                    wb_j_ws(&p);
                    if (*p != ':') break;
                    p++;
                    wb_j_ws(&p);
                    double dv = 0.0;
                    if (strcmp(ik, "id") == 0) {
                        if (!wb_j_str(&p, sv.id, sizeof(sv.id))) break;
                    } else if (strcmp(ik, "selected_idx") == 0 && wb_j_num(&p, &dv)) {
                        sv.selected_idx = (int32_t)dv;
                    } else if (strcmp(ik, "picked_idx") == 0 && wb_j_num(&p, &dv)) {
                        sv.picked_idx = (int32_t)dv;
                    } else if (strcmp(ik, "picked_label") == 0) {
                        if (!wb_j_str(&p, sv.picked_label, sizeof(sv.picked_label))) break;
                    } else {
                        if (!wb_j_skip_val(&p, 1)) break;
                    }
                    wb_j_ws(&p);
                    if (*p == ',') p++;
                    wb_j_ws(&p);
                }
                if (*p == '}') p++;
                if (sv.id[0] && wb->ab_saved_count < IG_AB_MAX_ITEMS) {
                    wb->ab_saved[wb->ab_saved_count++] = sv;
                }
                wb_j_ws(&p);
                if (*p == ',') p++;
                wb_j_ws(&p);
            }
            if (*p == ']') p++;
        } else {
            if (!wb_j_skip_val(&p, 1)) break;
        }
        wb_j_ws(&p);
        if (*p == ',') p++;
        wb_j_ws(&p);
    }
    if (wb->mounted && wb->ctx && ig_ab_count(wb->ctx) > 0u) {
        wb_ab_apply_saved(wb);
        wb_ab_update_review_pill(wb);
    }
    return true;
}

static void wb_ab_load(ig_wb_t *wb) {
    if (!wb || !wb->cfg.ops.on_load_ab_json) return;
    ig_str_buf_t buf;
    ig_str_buf_init(&buf, ig_alloc_default());
    if (wb->cfg.ops.on_load_ab_json(&buf, wb->cfg.ud) && buf.len > 0u) {
        (void)ig_wb_ab_load_json(wb, ig_str_buf_cstr(&buf));
    }
    ig_str_buf_free(&buf);
}
