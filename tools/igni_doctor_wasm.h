/*
 * tools/igni_doctor_wasm.h — Generic WebAssembly binary section parser & chunk verifier
 * Included by tools/igni_doctor.c (consumer CLI) and tools/check_sdk_drift.c (internal SDK gate).
 */
#ifndef IGNI_DOCTOR_WASM_H
#define IGNI_DOCTOR_WASM_H

typedef struct {
    char    mod[64];
    char    name[128];
    uint8_t kind; /* 0=func, 1=table, 2=memory, 3=global, 4=tag */
} wasm_sym_t;

typedef struct {
    wasm_sym_t *items;
    size_t      count;
    size_t      cap;
} wasm_sym_list_t;

static void wasm_sym_list_free(wasm_sym_list_t *l) {
    free(l->items);
    l->items = NULL;
    l->count = 0u;
    l->cap   = 0u;
}

static bool wasm_sym_list_push(wasm_sym_list_t *l, const char *mod, size_t mlen,
                               const char *name, size_t nlen, uint8_t kind) {
    if (l->count >= l->cap) {
        size_t ncap = l->cap ? l->cap * 2u : 128u;
        wasm_sym_t *ni = (wasm_sym_t *)realloc(l->items, ncap * sizeof(wasm_sym_t));
        if (!ni) return false;
        l->items = ni;
        l->cap   = ncap;
    }
    wasm_sym_t *s = &l->items[l->count++];
    size_t mc = (mlen < sizeof(s->mod) - 1u) ? mlen : (sizeof(s->mod) - 1u);
    if (mod && mc > 0u) memcpy(s->mod, mod, mc);
    s->mod[mc] = '\0';
    size_t nc = (nlen < sizeof(s->name) - 1u) ? nlen : (sizeof(s->name) - 1u);
    if (name && nc > 0u) memcpy(s->name, name, nc);
    s->name[nc] = '\0';
    s->kind = kind;
    return true;
}

static bool wasm_read_uleb(const uint8_t *buf, size_t len, size_t *pos, uint32_t *out) {
    uint32_t val = 0u;
    unsigned shift = 0u;
    while (*pos < len && shift < 35u) {
        uint8_t b = buf[(*pos)++];
        if (shift == 28u && (b & 0xF0u) != 0u) return false;
        val |= (uint32_t)(b & 0x7fu) << shift;
        if ((b & 0x80u) == 0u) {
            *out = val;
            return true;
        }
        shift += 7u;
    }
    return false;
}

static bool wasm_skip_limits(const uint8_t *buf, size_t len, size_t *pos) {
    if (*pos >= len) return false;
    uint8_t flags = buf[(*pos)++];
    uint32_t dummy = 0u;
    if (!wasm_read_uleb(buf, len, pos, &dummy)) return false;
    if ((flags & 0x01u) != 0u) {
        if (!wasm_read_uleb(buf, len, pos, &dummy)) return false;
    }
    return true;
}

static uint8_t *read_file_bytes(const char *path, size_t *out_len) {
    if (out_len) *out_len = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 32 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    if (out_len) *out_len = rd;
    return buf;
}

static bool wasm_parse_sections(const uint8_t *buf, size_t len,
                                wasm_sym_list_t *imports, wasm_sym_list_t *exports) {
    if (!buf || len < 8u) return false;
    if (buf[0] != 0x00u || buf[1] != 0x61u || buf[2] != 0x73u || buf[3] != 0x6du ||
        buf[4] != 0x01u || buf[5] != 0x00u || buf[6] != 0x00u || buf[7] != 0x00u) {
        return false;
    }
    size_t pos = 8u;
    while (pos < len) {
        uint8_t sec_id = buf[pos++];
        uint32_t sec_sz = 0u;
        if (!wasm_read_uleb(buf, len, &pos, &sec_sz)) return false;
        if (sec_sz > len - pos) return false;
        size_t sec_end = pos + (size_t)sec_sz;

        if (sec_id == 2u && imports) {
            uint32_t cnt = 0u;
            if (!wasm_read_uleb(buf, sec_end, &pos, &cnt)) return false;
            for (uint32_t i = 0u; i < cnt; i++) {
                uint32_t mlen = 0u, nlen = 0u;
                if (!wasm_read_uleb(buf, sec_end, &pos, &mlen) || mlen > sec_end - pos) return false;
                const char *mptr = (const char *)(buf + pos);
                pos += mlen;
                if (!wasm_read_uleb(buf, sec_end, &pos, &nlen) || nlen > sec_end - pos) return false;
                const char *nptr = (const char *)(buf + pos);
                pos += nlen;
                if (pos >= sec_end) return false;
                uint8_t kind = buf[pos++];
                if (kind == 0u) {
                    uint32_t tidx = 0u;
                    if (!wasm_read_uleb(buf, sec_end, &pos, &tidx)) return false;
                } else if (kind == 1u) {
                    if (pos >= sec_end) return false;
                    pos++; /* elem_type */
                    if (!wasm_skip_limits(buf, sec_end, &pos)) return false;
                } else if (kind == 2u) {
                    if (!wasm_skip_limits(buf, sec_end, &pos)) return false;
                } else if (kind == 3u) {
                    if (pos + 2u > sec_end) return false;
                    pos += 2u; /* val_type + mut */
                } else if (kind == 4u) {
                    uint32_t tidx = 0u;
                    if (pos >= sec_end) return false;
                    pos++; /* attr */
                    if (!wasm_read_uleb(buf, sec_end, &pos, &tidx)) return false;
                } else {
                    return false;
                }
                if (!wasm_sym_list_push(imports, mptr, mlen, nptr, nlen, kind)) return false;
            }
        } else if (sec_id == 7u && exports) {
            uint32_t cnt = 0u;
            if (!wasm_read_uleb(buf, sec_end, &pos, &cnt)) return false;
            for (uint32_t i = 0u; i < cnt; i++) {
                uint32_t nlen = 0u, idx = 0u;
                if (!wasm_read_uleb(buf, sec_end, &pos, &nlen) || nlen > sec_end - pos) return false;
                const char *nptr = (const char *)(buf + pos);
                pos += nlen;
                if (pos >= sec_end) return false;
                uint8_t kind = buf[pos++];
                if (!wasm_read_uleb(buf, sec_end, &pos, &idx)) return false;
                if (!wasm_sym_list_push(exports, "", 0u, nptr, nlen, kind)) return false;
            }
        }
        pos = sec_end;
    }
    return true;
}

static bool wasm_exports_has(const wasm_sym_list_t *exps, const char *name, int req_kind) {
    for (size_t i = 0u; i < exps->count; i++) {
        if (strcmp(exps->items[i].name, name) == 0 &&
            (req_kind < 0 || (int)exps->items[i].kind == req_kind)) {
            return true;
        }
    }
    return false;
}

static bool wasm_host_env_has_func(const char *name) {
    static const char *const k_host_funcs[] = {
        "floorf", "ceilf", "sqrtf", "fabsf", "fmaxf", "fminf", "roundf",
        "sinf", "cosf", "powf", "expf", "atan2f", "fmodf",
        "sin", "cos", "sqrt", "pow", "floor", "ceil", "round", "fabs", "exp", "log", "atan2",
        "ig_wasm_sinf", "ig_wasm_cosf", "ig_wasm_atan2f", "ig_wasm_expf", "ig_wasm_powf",
        "ig_wasm_js_now_ms"
    };
    for (size_t i = 0u; i < sizeof(k_host_funcs) / sizeof(k_host_funcs[0]); i++) {
        if (strcmp(name, k_host_funcs[i]) == 0) return true;
    }
    return false;
}

static void wasm_verify_chunk_against_main(const char *chunk_label,
                                           const char *chunk_path,
                                           const char *main_label,
                                           const wasm_sym_list_t *main_exports,
                                           size_t max_chunk_bytes) {
    size_t clen = 0u;
    uint8_t *cbytes = read_file_bytes(chunk_path, &clen);
    if (!cbytes) {
        add_drift(chunk_label, 0, "WASM_CHUNK_IMPORT_DRIFT", "Unable to read WASM chunk file");
        return;
    }

    if (max_chunk_bytes > 0u && clen > max_chunk_bytes) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "%.140s is %zu B (exceeds per-chunk cap %zu B)",
                 chunk_label, clen, max_chunk_bytes);
        add_drift(chunk_label, 0, "WASM_SIZE_CAP", msg);
    }

    wasm_sym_list_t c_imports = {0};
    wasm_sym_list_t c_exports = {0};
    if (!wasm_parse_sections(cbytes, clen, &c_imports, &c_exports)) {
        add_drift(chunk_label, 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "Failed to parse WebAssembly binary header/sections in route chunk");
        free(cbytes);
        wasm_sym_list_free(&c_imports);
        wasm_sym_list_free(&c_exports);
        return;
    }
    free(cbytes);

    /* Verify 0 unresolved imports against main .wasm exports + igni_host.js env */
    for (size_t i = 0u; i < c_imports.count; i++) {
        const wasm_sym_t *imp = &c_imports.items[i];
        bool ok = false;
        if (strcmp(imp->mod, "env") == 0) {
            if (imp->kind == 2u && strcmp(imp->name, "memory") == 0) {
                ok = wasm_exports_has(main_exports, "memory", 2);
            } else if (imp->kind == 1u && strcmp(imp->name, "__indirect_function_table") == 0) {
                ok = wasm_exports_has(main_exports, "__indirect_function_table", 1);
            } else if (imp->kind == 3u &&
                       (strcmp(imp->name, "__memory_base") == 0 ||
                        strcmp(imp->name, "__table_base") == 0)) {
                ok = true;
            } else if (imp->kind == 3u && strcmp(imp->name, "__stack_pointer") == 0) {
                ok = wasm_exports_has(main_exports, "__stack_pointer", 3);
            } else if (imp->kind == 0u) {
                ok = wasm_exports_has(main_exports, imp->name, 0) ||
                     wasm_host_env_has_func(imp->name);
            }
        } else if (strcmp(imp->mod, "GOT.func") == 0) {
            ok = wasm_exports_has(main_exports, imp->name, 0) ||
                 wasm_host_env_has_func(imp->name);
        } else if (strcmp(imp->mod, "GOT.mem") == 0) {
            ok = wasm_exports_has(main_exports, imp->name, 3);
        }
        if (!ok) {
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "Unresolved chunk import '%s.%s' (kind=%u) not provided by %.120s or igni_host.js",
                     imp->mod, imp->name, (unsigned)imp->kind, main_label);
            add_drift(chunk_label, 0, "WASM_CHUNK_IMPORT_DRIFT", msg);
        }
    }

    /* Verify 0 core library duplication inside side chunks */
    static const char *const k_banned_core_exports[] = {
        "ig_ctx_create", "ig_ctx_destroy", "ig_layout_solve", "ig_render_plan_compile",
        "ig_node_create", "ig_sig_i32", "ig_scope_create", "ig_audit_window",
        "ig_router", "malloc", "free", "calloc", "realloc", "snprintf"
    };
    for (size_t i = 0u; i < c_exports.count; i++) {
        const char *en = c_exports.items[i].name;
        bool dup = false;
        if (strncmp(en, "ig_", 3u) == 0 && strncmp(en, "ig_chunk_", 9u) != 0) {
            dup = true;
        }
        for (size_t b = 0u; !dup && b < sizeof(k_banned_core_exports) / sizeof(k_banned_core_exports[0]); b++) {
            if (strcmp(en, k_banned_core_exports[b]) == 0) dup = true;
        }
        if (dup) {
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "Chunk exports duplicated core/libc symbol '%s' (must import from main %.120s)",
                     en, main_label);
            add_drift(chunk_label, 0, "WASM_CHUNK_CORE_DUP", msg);
        }
    }

    wasm_sym_list_free(&c_imports);
    wasm_sym_list_free(&c_exports);
}

#endif /* IGNI_DOCTOR_WASM_H */
