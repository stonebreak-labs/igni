/*
 * tools/igni_doctor_wasm.h — WASM/Binary footprint caps, leak tripwires & lazy chunk contract
 * Included only by tools/igni_doctor.c (single-TU unity compilation).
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

static void check_file_size_cap(const char *root, const char *rel, size_t max_bytes, const char *code) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", root, rel);
    struct stat st;
    if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
        if ((size_t)st.st_size > max_bytes) {
            char msg[512];
            snprintf(msg, sizeof(msg), "%s is %zu B (exceeds hard cap %zu B)",
                     rel, (size_t)st.st_size, max_bytes);
            add_drift(rel, 0, code, msg);
        }
    }
}

static void check_hello_wasm_leak_tripwire(const char *root) {
    char p[512];
    snprintf(p, sizeof(p), "%s/site/igni_hello.wasm", root);
    size_t len = 0u;
    uint8_t *bytes = read_file_bytes(p, &len);
    if (!bytes) return;

    wasm_sym_list_t imports = {0};
    wasm_sym_list_t exports = {0};
    if (wasm_parse_sections(bytes, len, &imports, &exports)) {
        /* Minimal apps like hello_app must strip opt-in libigni_wasm_os.a plumbing cleanly (0 B overhead). */
        static const char *const k_banned_hello_imports[] = {
            "ig_wasm_js_file_open",
            "ig_wasm_js_file_save",
            "ig_wasm_js_notify",
            "ig_wasm_js_prefs_load",
            "ig_wasm_js_prefs_save",
            "ig_wasm_js_wall_clock_ms",
            "ig_wasm_js_image_load_url",
            "ig_wasm_js_image_load_mem"
        };
        static const char *const k_banned_hello_exports[] = {
            "ig_wasm_os_alloc",
            "ig_wasm_on_file_dialog",
            "ig_wasm_file_drop"
        };
        for (size_t i = 0u; i < imports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_imports) / sizeof(k_banned_hello_imports[0]); b++) {
                if (strcmp(imports.items[i].name, k_banned_hello_imports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly imports opt-in OS/media symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             imports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
        for (size_t i = 0u; i < exports.count; i++) {
            for (size_t b = 0u; b < sizeof(k_banned_hello_exports) / sizeof(k_banned_hello_exports[0]); b++) {
                if (strcmp(exports.items[i].name, k_banned_hello_exports[b]) == 0) {
                    char msg[256];
                    snprintf(msg, sizeof(msg),
                             "site/igni_hello.wasm unexpectedly exports opt-in OS symbol '%s' "
                             "(check libigni_wasm_os.a stripping)",
                             exports.items[i].name);
                    add_drift("site/igni_hello.wasm", 0, "WASM_HELLO_OPT_IN_LEAK", msg);
                }
            }
        }
    }
    wasm_sym_list_free(&imports);
    wasm_sym_list_free(&exports);
    free(bytes);
}

static void check_wasm_chunk_contract(const char *root, bool explicit_mode) {
    /* 1. Enforce WASM & native release footprint budgets when artifacts are built */
    check_file_size_cap(root, "build/igni_core.wasm", 81920u, "WASM_SIZE_CAP");
    check_file_size_cap(root, "site/igni_hello.wasm", 242u * 1024u, "WASM_SIZE_CAP");
    check_hello_wasm_leak_tripwire(root);
    if (!explicit_mode) {
#if defined(__aarch64__) || defined(__arm64__)
        const size_t k_elf_page_pad = 196608u; /* 64 KB arm64 ELF segment alignment */
#else
        const size_t k_elf_page_pad = 0u;
#endif
        /* Native release caps (includes v0.5.0 M3 Wayland zwp_text_input_v3 IME, multi-font fallback, Color Emoji, vblank pacing, fit_content_w/h & per-monitor 3x LCD subpixel dualSrcBlend/nodual SPIR-V) */
        check_file_size_cap(root, "bin/release/igni-hello",  424u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-sysmon", 452u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-notes",  484u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/release/igni-site",   1624u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
        check_file_size_cap(root, "bin/musl/igni",           672u * 1024u + k_elf_page_pad, "BINARY_SIZE_CAP");
    }

    char site_wasm_p[512];
    snprintf(site_wasm_p, sizeof(site_wasm_p), "%s/site/igni_site.wasm", root);
    char chunks_dir_p[512];
    snprintf(chunks_dir_p, sizeof(chunks_dir_p), "%s/site/chunks", root);

    size_t site_len = 0u;
    uint8_t *site_bytes = read_file_bytes(site_wasm_p, &site_len);
    if (!site_bytes) {
        if (explicit_mode) {
            add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/igni_site.wasm (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        return;
    }

    /* 2. Initial Home shell raw byte cap (<= 604 KB = 618,496 B; includes Black Hole + Browser Compat + Ctrl+F Find + v0.5.0 M1-M4 core icons/sliders/buttons/dual-image/sticky/FLIP/baseline/tabular_nums/emoji/IME/wheel_v120) */
    const size_t k_site_cap = 604u * 1024u;
    if (site_len > k_site_cap) {
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "site/igni_site.wasm initial Home shell is %zu B (exceeds cap %zu B)",
                 site_len, k_site_cap);
        add_drift("site/igni_site.wasm", 0, "WASM_SIZE_CAP", msg);
    }

    wasm_sym_list_t main_exports = {0};
    if (!wasm_parse_sections(site_bytes, site_len, NULL, &main_exports)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "Failed to parse WebAssembly binary header/sections in site/igni_site.wasm");
        free(site_bytes);
        wasm_sym_list_free(&main_exports);
        return;
    }
    free(site_bytes);

    /* Main module must export shared-memory chunk ABI anchors */
    if (!wasm_exports_has(&main_exports, "memory", 2)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required memory export 'memory'");
    }
    if (!wasm_exports_has(&main_exports, "__indirect_function_table", 1)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required table export '__indirect_function_table'");
    }
    if (!wasm_exports_has(&main_exports, "__stack_pointer", 3)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required global export '__stack_pointer'");
    }
    if (!wasm_exports_has(&main_exports, "malloc", 0)) {
        add_drift("site/igni_site.wasm", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "site/igni_site.wasm missing required function export 'malloc'");
    }

    /* 3. Inspect every site/chunks/igni_site_*.wasm side module */
    DIR *cd = opendir(chunks_dir_p);
    if (!cd) {
        if (explicit_mode) {
            add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Missing site/chunks directory (run `./bin/igni build examples/flagship_site --wasm --release --out site/igni_site.wasm`)");
        }
        wasm_sym_list_free(&main_exports);
        return;
    }

    int chunk_count = 0;
    const size_t k_chunk_cap = 240u * 1024u; /* 240 KB raw ceiling per lazy route chunk (plain text tables for optimal Brotli wire size) */
    struct dirent *ent;
    while ((ent = readdir(cd)) != NULL) {
        size_t nl = strlen(ent->d_name);
        if (nl < 16u || strncmp(ent->d_name, "igni_site_", 10u) != 0 ||
            strcmp(ent->d_name + nl - 5u, ".wasm") != 0) {
            continue;
        }
        chunk_count++;
        char rel[256];
        snprintf(rel, sizeof(rel), "site/chunks/%.200s", ent->d_name);
        char full[768];
        snprintf(full, sizeof(full), "%.450s/%.200s", chunks_dir_p, ent->d_name);

        size_t clen = 0u;
        uint8_t *cbytes = read_file_bytes(full, &clen);
        if (!cbytes) {
            add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT", "Unable to read WASM chunk file");
            continue;
        }

        if (clen > k_chunk_cap) {
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "%.140s is %zu B (exceeds per-chunk cap %zu B)", rel, clen, k_chunk_cap);
            add_drift(rel, 0, "WASM_SIZE_CAP", msg);
        }

        wasm_sym_list_t c_imports = {0};
        wasm_sym_list_t c_exports = {0};
        if (!wasm_parse_sections(cbytes, clen, &c_imports, &c_exports)) {
            add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT",
                      "Failed to parse WebAssembly binary header/sections in route chunk");
            free(cbytes);
            wasm_sym_list_free(&c_imports);
            wasm_sym_list_free(&c_exports);
            continue;
        }
        free(cbytes);

        /* Verify 0 unresolved imports against site/igni_site.wasm exports + site/igni_host.js env */
        for (size_t i = 0u; i < c_imports.count; i++) {
            const wasm_sym_t *imp = &c_imports.items[i];
            bool ok = false;
            if (strcmp(imp->mod, "env") == 0) {
                if (imp->kind == 2u && strcmp(imp->name, "memory") == 0) {
                    ok = wasm_exports_has(&main_exports, "memory", 2);
                } else if (imp->kind == 1u && strcmp(imp->name, "__indirect_function_table") == 0) {
                    ok = wasm_exports_has(&main_exports, "__indirect_function_table", 1);
                } else if (imp->kind == 3u &&
                           (strcmp(imp->name, "__memory_base") == 0 ||
                            strcmp(imp->name, "__table_base") == 0)) {
                    ok = true;
                } else if (imp->kind == 3u && strcmp(imp->name, "__stack_pointer") == 0) {
                    ok = wasm_exports_has(&main_exports, "__stack_pointer", 3);
                } else if (imp->kind == 0u) {
                    ok = wasm_exports_has(&main_exports, imp->name, 0) ||
                         wasm_host_env_has_func(imp->name);
                }
            } else if (strcmp(imp->mod, "GOT.func") == 0) {
                ok = wasm_exports_has(&main_exports, imp->name, 0) ||
                     wasm_host_env_has_func(imp->name);
            } else if (strcmp(imp->mod, "GOT.mem") == 0) {
                ok = wasm_exports_has(&main_exports, imp->name, 3);
            }
            if (!ok) {
                char msg[512];
                snprintf(msg, sizeof(msg),
                         "Unresolved chunk import '%s.%s' (kind=%u) not provided by site/igni_site.wasm or igni_host.js",
                         imp->mod, imp->name, (unsigned)imp->kind);
                add_drift(rel, 0, "WASM_CHUNK_IMPORT_DRIFT", msg);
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
                         "Chunk exports duplicated core/libc symbol '%s' (must import from main site/igni_site.wasm)",
                         en);
                add_drift(rel, 0, "WASM_CHUNK_CORE_DUP", msg);
            }
        }

        wasm_sym_list_free(&c_imports);
        wasm_sym_list_free(&c_exports);
    }
    closedir(cd);

    if (explicit_mode && chunk_count == 0) {
        add_drift("site/chunks", 0, "WASM_CHUNK_IMPORT_DRIFT",
                  "No site/chunks/igni_site_*.wasm modules found");
    }

    wasm_sym_list_free(&main_exports);
}

#endif /* IGNI_DOCTOR_WASM_H */
