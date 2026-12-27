#ifndef IGNI_WORKBENCH_BUILD_H
#define IGNI_WORKBENCH_BUILD_H

/*
 * tools/igni_workbench_build.h — Staged .so/.frag Loading, Async Build Worker & Inotify Watcher
 *
 * Included by tools/igni_workbench.c.
 */

static bool wb_ensure_stage_dir(wb_cli_t *cli) {
    if (!cli) return false;
    if (cli->stage_dir[0]) return true;

    const char *xdg = getenv("XDG_RUNTIME_DIR");
    if (xdg && xdg[0] == '/') {
        struct stat st;
        if (lstat(xdg, &st) == 0 && S_ISDIR(st.st_mode) &&
            st.st_uid == geteuid() && (st.st_mode & 0077) == 0) {
            char tmpl[256];
            size_t xlen = strlen(xdg);
            while (xlen > 1u && xdg[xlen - 1u] == '/') xlen--;
            int wn = snprintf(tmpl, sizeof(tmpl), "%.*s/igni-wb-XXXXXX", (int)xlen, xdg);
            if (wn > 0 && (size_t)wn < sizeof(tmpl) && mkdtemp(tmpl) != NULL) {
                (void)chmod(tmpl, 0700);
                snprintf(cli->stage_dir, sizeof(cli->stage_dir), "%s", tmpl);
                return true;
            }
        }
    }

    char tmpl[256];
    snprintf(tmpl, sizeof(tmpl), "/tmp/igni-wb-XXXXXX");
    if (!mkdtemp(tmpl)) return false;
    (void)chmod(tmpl, 0700);
    snprintf(cli->stage_dir, sizeof(cli->stage_dir), "%s", tmpl);
    return true;
}

static void wb_cleanup_stage_files(wb_cli_t *cli) {
    if (!cli) return;
    if (cli->loaded_copy[0]) {
        unlink(cli->loaded_copy);
        cli->loaded_copy[0] = '\0';
    }
    if (cli->auto_built_so && cli->so_path[0]) {
        unlink(cli->so_path);
        cli->so_path[0] = '\0';
    }
    if (cli->stage_dir[0]) {
        DIR *dp = opendir(cli->stage_dir);
        if (dp) {
            struct dirent *ent;
            while ((ent = readdir(dp)) != NULL) {
                if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
                char p[512];
                int wn = snprintf(p, sizeof(p), "%.250s/%.250s", cli->stage_dir, ent->d_name);
                if (wn > 0 && (size_t)wn < sizeof(p)) {
                    struct stat st;
                    if (lstat(p, &st) == 0 && S_ISREG(st.st_mode)) {
                        (void)unlink(p);
                    }
                }
            }
            closedir(dp);
        }
        (void)rmdir(cli->stage_dir);
        cli->stage_dir[0] = '\0';
    }
}

static bool wb_stage_so_copy(wb_cli_t *cli, const char *src, char *out_path, size_t out_cap) {
    if (!cli || !src || !out_path || out_cap < 32u) return false;
    if (!wb_ensure_stage_dir(cli)) return false;

    int wn = snprintf(out_path, out_cap, "%s/gen_%u_XXXXXX.so",
                      cli->stage_dir, cli->reload_gen + 1u);
    if (wn <= 0 || (size_t)wn >= out_cap) return false;

    int out_fd = mkstemps(out_path, 3);
    if (out_fd < 0) return false;
    if (fchmod(out_fd, 0700) != 0) {
        close(out_fd);
        unlink(out_path);
        return false;
    }

    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) {
        close(out_fd);
        unlink(out_path);
        return false;
    }

    char buf[16384];
    ssize_t n;
    bool ok = true;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0 || (n < 0 && errno == EINTR)) {
        if (n < 0) continue;
        ssize_t w = 0;
        while (w < n) {
            ssize_t r = write(out_fd, buf + w, (size_t)(n - w));
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) { ok = false; break; }
            w += r;
        }
        if (!ok) break;
    }
    if (n < 0) ok = false;
    close(in_fd);
    if (close(out_fd) != 0) ok = false;
    if (!ok) unlink(out_path);
    return ok;
}

static int split_cmd_words(char *s, char **argv, int max_n) {
    int n = 0;
    char *p = s;
    while (*p && n + 1 < max_n) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            argv[n++] = p;
            while (*p && *p != q) p++;
            if (*p) *p++ = '\0';
        } else {
            argv[n++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
            if (*p) *p++ = '\0';
        }
    }
    argv[n] = NULL;
    return n;
}

static void wb_update_status(wb_cli_t *cli) {
    if (!cli || !cli->wb) return;
    char buf[256];
    if (cli->build_in_flight) {
        snprintf(buf, sizeof(buf), "Rebuilding...  |  Gen #%u", cli->reload_gen);
        ig_wb_set_status(cli->wb, buf, NULL);
    } else if (cli->build_err[0]) {
        snprintf(buf, sizeof(buf), "%s | Gen #%u",
                 cli->shader_path[0] ? "SHADER ERR" : "BUILD ERR", cli->reload_gen);
        ig_wb_set_status(cli->wb, buf, cli->build_err);
    } else if (cli->last_err[0]) {
        snprintf(buf, sizeof(buf), "ERR: %.200s", cli->last_err);
        ig_wb_set_status(cli->wb, buf, cli->last_err);
    } else {
        const char *title = (cli->mod && cli->mod->title) ? cli->mod->title
                          : (cli->shader_path[0] ? wb_path_base(cli->shader_path) : "Workbench");
        snprintf(buf, sizeof(buf), "%.120s  |  Gen #%u (%.2f ms)",
                 title, cli->reload_gen, cli->last_reload_ms);
        ig_wb_set_status(cli->wb, buf, NULL);
    }
}

static bool wb_exec_build(const wb_build_req_t *req, char *err_out, size_t err_cap) {
    if (err_out && err_cap > 0u) err_out[0] = '\0';
    if (!req || (!req->build_cmd[0] && !req->auto_build_path[0])) return true;

    char cmd_copy[512];
    char *argv[32];
    if (req->build_cmd[0]) {
        snprintf(cmd_copy, sizeof(cmd_copy), "%s", req->build_cmd);
        if (split_cmd_words(cmd_copy, argv, 32) == 0) return true;
    } else {
        int k = 0;
        argv[k++] = (char *)(req->self_exe[0] ? req->self_exe : "igni");
        argv[k++] = (char *)"build";
        argv[k++] = (char *)req->auto_build_path;
        argv[k++] = (char *)"--mod";
        argv[k++] = (char *)"--out";
        argv[k++] = (char *)req->so_path;
        argv[k++] = (char *)"--force";
        argv[k]   = NULL;
    }

    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) {
        if (err_out && err_cap > 0u) snprintf(err_out, err_cap, "Compile failed: pipe2() error");
        return false;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        if (err_out && err_cap > 0u) snprintf(err_out, err_cap, "Compile failed: fork() error");
        return false;
    }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);

    char out[512];
    size_t len = 0u;
    out[0] = '\0';
    for (;;) {
        char tmp[256];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        if (len + 1u < sizeof(out)) {
            size_t cp = (size_t)r;
            if (cp > sizeof(out) - 1u - len) cp = sizeof(out) - 1u - len;
            memcpy(out + len, tmp, cp);
            len += cp;
            out[len] = '\0';
        }
    }
    close(pfd[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    if (rc != 0) {
        for (size_t i = 0u; out[i]; i++) {
            if (out[i] == '\r') out[i] = ' ';
        }
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap, "Compile failed (rc=%d): %.440s",
                     rc, out[0] ? out : (req->build_cmd[0] ? req->build_cmd : req->auto_build_path));
        }
        return false;
    }
    return true;
}

static void wb_fill_build_req(const wb_cli_t *cli, wb_build_req_t *req) {
    memset(req, 0, sizeof(*req));
    if (!cli) return;
    snprintf(req->build_cmd, sizeof(req->build_cmd), "%s", cli->build_cmd);
    snprintf(req->auto_build_path, sizeof(req->auto_build_path), "%s", cli->auto_build_path);
    snprintf(req->self_exe, sizeof(req->self_exe), "%s", cli->self_exe);
    snprintf(req->so_path, sizeof(req->so_path), "%s", cli->so_path);
}

static bool wb_run_build_cmd(wb_cli_t *cli) {
    if (!cli || (!cli->build_cmd[0] && !cli->auto_build_path[0])) return true;
    wb_build_req_t req;
    wb_fill_build_req(cli, &req);
    char err[512];
    if (!wb_exec_build(&req, err, sizeof(err))) {
        snprintf(cli->build_err, sizeof(cli->build_err), "%s", err);
        wb_update_status(cli);
        return false;
    }
    cli->build_err[0] = '\0';
    return true;
}

static bool wb_load_module(wb_cli_t *cli, bool is_reload) {
    double t0 = wb_now_ms();
    struct stat st;
    if (stat(cli->so_path, &st) != 0 || st.st_size < 1024) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Waiting for %.200s", cli->so_path);
        wb_update_status(cli);
        return false;
    }

    char copy_path[512];
    if (!wb_stage_so_copy(cli, cli->so_path, copy_path, sizeof(copy_path))) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Failed to stage %.200s", cli->so_path);
        wb_update_status(cli);
        return false;
    }

    void *h = dlopen(copy_path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        snprintf(cli->last_err, sizeof(cli->last_err), "dlopen: %.180s", dlerror());
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    ig_workbench_entry_fn entry = NULL;
    *(void **)(&entry) = dlsym(h, "ig_workbench_entry");
    if (!entry) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Missing symbol ig_workbench_entry");
        dlclose(h);
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    const ig_workbench_module_t *m = entry();
    if (!m || m->abi_version != IGNI_WORKBENCH_ABI_VERSION) {
        snprintf(cli->last_err, sizeof(cli->last_err), "ABI mismatch (got %u, want %u)",
                 m ? m->abi_version : 0u, IGNI_WORKBENCH_ABI_VERSION);
        dlclose(h);
        unlink(copy_path);
        wb_update_status(cli);
        return false;
    }

    bool was_sh_iso = false;
    char prev_sh_iso_name[64];
    prev_sh_iso_name[0] = '\0';
    if (cli->wb) {
        ig_wb_begin_guest_reload(cli->wb, &was_sh_iso, prev_sh_iso_name, sizeof(prev_sh_iso_name));
    }

    ig_node_t stage_content = cli->wb ? ig_wb_stage_root(cli->wb) : ig_win_root(cli->ctx, cli->win);
    bool state_replaced = (m->state_size != cli->mod_state_size) && (cli->mod_state != NULL);
    if (cli->mod && cli->mod->on_unmount) {
        cli->mod->on_unmount(cli->ctx, cli->mod_state);
    }
    if (!ig_scope_is_null(cli->mod_scope)) {
        ig_scope_dispose(cli->ctx, cli->mod_scope);
        cli->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(cli->ctx, stage_content);
    if (state_replaced && cli->mod && cli->mod->on_destroy) {
        cli->mod->on_destroy(cli->ctx, cli->mod_state);
    }

    if (cli->dl_handle) {
        dlclose(cli->dl_handle);
        if (cli->loaded_copy[0]) unlink(cli->loaded_copy);
    }

    cli->dl_handle = h;
    snprintf(cli->loaded_copy, sizeof(cli->loaded_copy), "%s", copy_path);
    cli->mod            = m;
    cli->last_mtime     = st.st_mtim;
    cli->reload_gen++;
    cli->last_reload_ms = wb_now_ms() - t0;
    cli->last_err[0]    = '\0';
    cli->build_err[0]   = '\0';

    bool fresh_state = false;
    if (m->state_size != cli->mod_state_size) {
        free(cli->mod_state);
        cli->mod_state      = m->state_size > 0u ? calloc(1u, m->state_size) : NULL;
        cli->mod_state_size = m->state_size;
        fresh_state         = (m->state_size > 0u);
    }

    cli->mod_scope = ig_scope_create(cli->ctx, ig_scope_current(cli->ctx));
    ig_scope_push(cli->ctx, cli->mod_scope);
    ig_ab_begin_reload(cli->ctx);
    if (fresh_state && m->on_init) m->on_init(cli->ctx, cli->mod_state);
    if (is_reload && m->on_reload) m->on_reload(cli->ctx, cli->mod_state, cli->reload_gen);
    if (m->on_mount) {
        ig_builder_push(cli->ctx, stage_content);
        m->on_mount(cli->ctx, stage_content, cli->mod_state);
        ig_builder_pop(cli->ctx);
    }
    ig_scope_pop(cli->ctx);
    ig_ab_end_reload(cli->ctx);

    if (cli->wb) {
        ig_wb_notify_guest_reloaded(cli->wb, cli->reload_gen, cli->last_reload_ms, m->title, is_reload);
        ig_wb_finish_shader_restore(cli->wb, was_sh_iso, prev_sh_iso_name);
    }
    wb_update_status(cli);
    return true;
}

static void wb_on_shader_status(ig_ctx_t *ctx, bool ok, const char *err_code,
                                const char *err_msg, void *ud) {
    (void)ctx;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    if (ok) {
        cli->build_err[0] = '\0';
        cli->last_err[0]  = '\0';
    } else {
        if (err_code && err_code[0] && err_msg && err_msg[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s %s", err_code, err_msg);
        } else if (err_msg && err_msg[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_msg);
        } else if (err_code && err_code[0]) {
            snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_code);
        } else {
            snprintf(cli->build_err, sizeof(cli->build_err), "Shader compilation failed");
        }
        for (size_t i = 0u; cli->build_err[i]; i++) {
            if (cli->build_err[i] == '\r' || cli->build_err[i] == '\n') cli->build_err[i] = ' ';
        }
    }
    wb_update_status(cli);
}

static void wb_shader_doc_cleanup(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->ctx || ig_doc_is_null(cli->shader_doc)) return;
    ig_doc_destroy(cli->ctx, cli->shader_doc);
    cli->shader_doc = IG_DOC_NULL;
}

static bool wb_load_shader(wb_cli_t *cli, bool is_reload) {
    if (!cli || !cli->ctx || !cli->shader_path[0]) return false;
    double t0 = wb_now_ms();

    struct stat st;
    if (stat(cli->shader_path, &st) != 0) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Waiting for %.200s", cli->shader_path);
        wb_update_status(cli);
        return false;
    }

    size_t src_len = 0u;
    char *src = wb_read_file_all(cli->shader_path, 4u * 1024u * 1024u, &src_len);
    if (!src) {
        snprintf(cli->last_err, sizeof(cli->last_err), "Failed to read %.200s", cli->shader_path);
        wb_update_status(cli);
        return false;
    }

    ig_node_t stage_content = ig_wb_stage_root(cli->wb);
    if (!ig_scope_is_null(cli->mod_scope)) {
        ig_scope_dispose(cli->ctx, cli->mod_scope);
        cli->mod_scope = IG_SCOPE_NULL;
    }
    ig_node_clear_children(cli->ctx, stage_content);

    if (ig_sig_is_null(cli->shader_animate_sig)) {
        cli->shader_animate_sig = ig_sig_bool(cli->ctx, true);
    }

    cli->last_mtime = st.st_mtim;
    cli->reload_gen++;
    cli->last_err[0]  = '\0';
    cli->build_err[0] = '\0';

    const char *fname = wb_path_base(cli->shader_path);
    char pg_title[160];
    snprintf(pg_title, sizeof(pg_title), "Shader \xE2\x80\x94 %.120s", fname);
    char sh_name[128];
    snprintf(sh_name, sizeof(sh_name), "wb.shader.%u", cli->reload_gen);

    cli->mod_scope = ig_scope_create(cli->ctx, ig_scope_current(cli->ctx));
    ig_scope_push(cli->ctx, cli->mod_scope);
    ig_doc_t empty_doc = IG_DOC_NULL;
    if (src_len == 0u) {
        empty_doc = ig_doc_create(cli->ctx, "");
        cli->shader_doc = empty_doc;
        ig_on_cleanup(cli->ctx, wb_shader_doc_cleanup, cli);
    }
    IG_MOUNT(cli->ctx, stage_content) {
        IG_BOX(&(ig_box_t){
            .dir    = IG_DIR_COL,
            .pad    = ig_pad_rem(0.75f),
            .w      = ig_pct(100.0f),
            .h      = ig_pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_BASE,
        }) {
            (void)IG_SHADER_PLAYGROUND(&(ig_shader_playground_t){
                .title        = pg_title,
                .shader_name  = sh_name,
                .doc          = empty_doc,
                .initial_src  = src,
                .animate_sig  = cli->shader_animate_sig,
                .on_status    = wb_on_shader_status,
                .on_status_ud = cli,
                .auto_compile = true,
                .w            = ig_pct(100.0f),
                .h            = ig_pct(100.0f),
                .radius_rem   = 0.65f,
                .a11y_label   = "Workbench live shader playground",
            });
        }
    }
    ig_scope_pop(cli->ctx);
    free(src);

    cli->last_reload_ms = wb_now_ms() - t0;
    ig_wb_notify_guest_reloaded(cli->wb, cli->reload_gen, cli->last_reload_ms, fname, is_reload);
    wb_update_status(cli);
    return true;
}

static bool wb_reload_active(wb_cli_t *cli, bool is_reload) {
    if (!cli) return false;
    if (cli->shader_path[0]) return wb_load_shader(cli, is_reload);
    return wb_load_module(cli, is_reload);
}

/* ==================== Non-Blocking Background Build Worker (Wayland-Safe) ==================== */

static bool wb_name_is_c_or_h(const char *name);
static bool wb_start_async_build(wb_cli_t *cli);

static void wb_drain_inotify_after_build(wb_cli_t *cli) {
    if (!cli || cli->inotify_fd < 0) return;
    _Alignas(struct inotify_event) char evbuf[4096];
    for (;;) {
        ssize_t len = read(cli->inotify_fd, evbuf, sizeof(evbuf));
        if (len <= 0) break;
        ssize_t off = 0;
        while (off + (ssize_t)sizeof(struct inotify_event) <= len) {
            const struct inotify_event *ev = (const struct inotify_event *)(const void *)(evbuf + off);
            size_t avail = (size_t)(len - off) - sizeof(struct inotify_event);
            if (ev->len > avail) break;
            if (ev->len > 0u) {
                for (uint32_t i = 0u; i < cli->watch_count; i++) {
                    const wb_watch_entry_t *e = &cli->watches[i];
                    if (e->wd < 0 || e->wd != ev->wd) continue;
                    if (e->is_so || e->is_shader) continue;
                    if (e->is_dir) {
                        if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u && wb_name_is_c_or_h(ev->name)) {
                            cli->build_pending_retrigger = true;
                        }
                    } else if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u && strcmp(ev->name, e->base) == 0) {
                        cli->build_pending_retrigger = true;
                    }
                }
            }
            off += (ssize_t)(sizeof(struct inotify_event) + ev->len);
        }
    }
}

static void wb_on_async_build_done(ig_ctx_t *ctx, void *payload, void *ud) {
    (void)ctx;
    (void)payload;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || !cli->build_mu_inited) return;

    bool shutting_down = false;
    bool ready = false;
    bool ok = false;
    char err_buf[512];
    err_buf[0] = '\0';

    pthread_mutex_lock(&cli->build_mu);
    shutting_down = cli->build_shutting_down;
    ready         = cli->build_res_ready;
    if (ready) {
        ok = cli->build_res_ok;
        snprintf(err_buf, sizeof(err_buf), "%s", cli->build_res_err);
        cli->build_res_ready = false;
    }
    pthread_mutex_unlock(&cli->build_mu);

    if (shutting_down || !ready) return;

    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }

    if (ok) {
        cli->build_err[0] = '\0';
        wb_drain_inotify_after_build(cli);
        cli->build_in_flight = false;
        (void)wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    } else {
        snprintf(cli->build_err, sizeof(cli->build_err), "%s", err_buf);
        cli->build_in_flight = false;
        wb_update_status(cli);
    }

    if (cli->build_pending_retrigger && !cli->build_shutting_down) {
        cli->build_pending_retrigger = false;
        (void)wb_start_async_build(cli);
    }
}

static void *wb_build_worker(void *arg) {
    wb_cli_t *cli = (wb_cli_t *)arg;
    char err_buf[512];
    bool ok = wb_exec_build(&cli->build_req, err_buf, sizeof(err_buf));

    pthread_mutex_lock(&cli->build_mu);
    cli->build_res_ok = ok;
    snprintf(cli->build_res_err, sizeof(cli->build_res_err), "%s", err_buf);
    cli->build_res_ready = true;
    bool shutting_down = cli->build_shutting_down;
    ig_ctx_t *ctx = cli->ctx;
    pthread_mutex_unlock(&cli->build_mu);

    if (!shutting_down && ctx) {
        (void)ig_async_post(ctx, wb_on_async_build_done, NULL, cli);
    }
    return NULL;
}

static bool wb_start_async_build(wb_cli_t *cli) {
    if (!cli) return false;
    if (!cli->build_cmd[0] && !cli->auto_build_path[0]) {
        return wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    }
    if (cli->build_in_flight) {
        cli->build_pending_retrigger = true;
        return true;
    }
    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }
    if (!cli->build_mu_inited || !cli->ctx) {
        if (!wb_run_build_cmd(cli)) return false;
        return wb_reload_active(cli, cli->mod != NULL || cli->reload_gen > 0u);
    }

    wb_fill_build_req(cli, &cli->build_req);
    pthread_mutex_lock(&cli->build_mu);
    cli->build_res_ready  = false;
    cli->build_res_ok     = false;
    cli->build_res_err[0] = '\0';
    pthread_mutex_unlock(&cli->build_mu);

    cli->build_in_flight         = true;
    cli->build_pending_retrigger = false;
    wb_update_status(cli);

    if (pthread_create(&cli->build_thread, NULL, wb_build_worker, cli) != 0) {
        cli->build_in_flight = false;
        snprintf(cli->build_err, sizeof(cli->build_err), "Failed to spawn background build thread");
        wb_update_status(cli);
        return false;
    }
    cli->build_thread_active = true;
    return true;
}

static void wb_join_build_thread(wb_cli_t *cli) {
    if (!cli) return;
    if (cli->build_mu_inited) {
        pthread_mutex_lock(&cli->build_mu);
        cli->build_shutting_down = true;
        pthread_mutex_unlock(&cli->build_mu);
    }
    if (cli->build_thread_active) {
        (void)pthread_join(cli->build_thread, NULL);
        cli->build_thread_active = false;
    }
    cli->build_in_flight         = false;
    cli->build_pending_retrigger = false;
}

static void wb_on_cleanup(void *ud) {
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    wb_join_build_thread(cli);
    if (cli->mod && cli->mod->on_unmount) {
        cli->mod->on_unmount(cli->ctx, cli->mod_state);
    }
    if (cli->ctx && !ig_scope_is_null(cli->mod_scope)) {
        ig_scope_dispose(cli->ctx, cli->mod_scope);
        cli->mod_scope = IG_SCOPE_NULL;
    }
    if (cli->ctx) {
        ig_node_t st = cli->wb ? ig_wb_stage_root(cli->wb) : ig_win_root(cli->ctx, cli->win);
        if (!ig_node_is_null(st)) ig_node_clear_children(cli->ctx, st);
    }
    if (cli->mod && cli->mod->on_destroy) {
        cli->mod->on_destroy(cli->ctx, cli->mod_state);
    }
    cli->mod = NULL;
}

static void wb_pump_wl_while_building(wb_cli_t *cli) {
    if (!cli || !cli->be || !cli->ctx) return;
    ig_wl_backend_t *be = cli->be;
    int wl_fd = (!be->headless && be->dpy) ? wl_display_get_fd(be->dpy) : -1;

    while (cli->build_in_flight && !g_wb_quit && be->running) {
        (void)ig_async_drain(cli->ctx);
        if (!cli->build_in_flight) break;

        if (wl_fd >= 0 && be->dpy) {
            if (wl_display_get_error(be->dpy) != 0) break;
            while (wl_display_prepare_read(be->dpy) != 0) {
                if (wl_display_dispatch_pending(be->dpy) < 0) {
                    be->running = false;
                    return;
                }
            }
            bool need_out = false;
            if (wl_display_flush(be->dpy) < 0) {
                if (errno == EAGAIN) need_out = true;
                else { wl_display_cancel_read(be->dpy); break; }
            }
            struct pollfd pfds[2] = {
                { .fd = wl_fd,       .events = (short)(POLLIN | (need_out ? POLLOUT : 0)), .revents = 0 },
                { .fd = be->wake_fd, .events = POLLIN,                                    .revents = 0 },
            };
            int pr = poll(pfds, 2, 16);
            if (pr > 0 && (pfds[0].revents & POLLIN)) {
                if (wl_display_read_events(be->dpy) < 0 ||
                    wl_display_dispatch_pending(be->dpy) < 0) {
                    be->running = false;
                    break;
                }
            } else {
                wl_display_cancel_read(be->dpy);
            }
            if (pr > 0 && (pfds[0].revents & (POLLHUP | POLLERR | POLLNVAL))) {
                break;
            }
            if (pr > 0 && (pfds[0].revents & POLLOUT)) {
                if (wl_display_flush(be->dpy) < 0 && errno != EAGAIN) break;
            }
            if (pr > 0 && be->wake_fd >= 0 && (pfds[1].revents & POLLIN)) {
                uint64_t exp = 0u;
                ssize_t nr = read(be->wake_fd, &exp, sizeof(exp));
                (void)nr;
            }
        } else {
            struct pollfd pfd = { .fd = be->wake_fd, .events = POLLIN, .revents = 0 };
            int pr = poll(&pfd, 1, 16);
            if (pr > 0 && be->wake_fd >= 0 && (pfd.revents & POLLIN)) {
                uint64_t exp = 0u;
                ssize_t nr = read(be->wake_fd, &exp, sizeof(exp));
                (void)nr;
            }
        }
    }
    (void)ig_async_drain(cli->ctx);
}

/* ==================== Zero-Idle OS poll() inotify File & Dir Watcher ==================== */

static bool wb_name_is_c_or_h(const char *name) {
    if (!name || !name[0] || name[0] == '.') return false;
    size_t n = strlen(name);
    if (n >= 3u && name[n - 2u] == '.' && (name[n - 1u] == 'c' || name[n - 1u] == 'h')) return true;
    if (n >= 6u && strcmp(name + n - 5u, ".frag") == 0) return true;
    return false;
}

static bool wb_should_skip_subdir(const char *name) {
    if (!name || !name[0] || name[0] == '.') return true;
    return strcmp(name, "build") == 0 ||
           strcmp(name, "bin") == 0 ||
           strcmp(name, "node_modules") == 0 ||
           strcmp(name, "site") == 0 ||
           strcmp(name, "target") == 0 ||
           strcmp(name, "dist") == 0;
}

static bool wb_has_dir_watch(const wb_cli_t *cli, const char *dir) {
    for (uint32_t i = 0u; i < cli->watch_count; i++) {
        if (cli->watches[i].is_dir && strcmp(cli->watches[i].dir, dir) == 0) return true;
    }
    return false;
}

static void wb_watch_subdirs_rec(wb_cli_t *cli, const char *parent_dir, int depth, bool *found_src) {
    if (!cli || !parent_dir || !parent_dir[0] || depth > 8) return;
    DIR *d = opendir(parent_dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (found_src && wb_name_is_c_or_h(de->d_name)) *found_src = true;
        if (wb_should_skip_subdir(de->d_name)) continue;
        if (cli->watch_count >= WB_MAX_WATCHES) continue;
        char sub[512];
        if ((size_t)snprintf(sub, sizeof(sub), "%s/%s", parent_dir, de->d_name) >= sizeof(sub)) continue;
        struct stat st;
        if (lstat(sub, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        if (!wb_has_dir_watch(cli, sub)) {
            wb_watch_entry_t *e = &cli->watches[cli->watch_count++];
            memset(e, 0, sizeof(*e));
            e->is_dir = true;
            snprintf(e->path, sizeof(e->path), "%s", sub);
            snprintf(e->dir,  sizeof(e->dir),  "%s", sub);
            e->wd = (cli->inotify_fd >= 0)
                  ? inotify_add_watch(cli->inotify_fd, e->dir, IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE)
                  : -1;
        }
        wb_watch_subdirs_rec(cli, sub, depth + 1, found_src);
    }
    closedir(d);
}

static void wb_add_watch_entry(wb_cli_t *cli, const char *path, bool is_so, bool is_shader) {
    if (!cli || !path || !path[0] || cli->watch_count >= WB_MAX_WATCHES) return;
    wb_watch_entry_t *e = &cli->watches[cli->watch_count++];
    memset(e, 0, sizeof(*e));
    e->wd        = -1;
    e->is_so     = is_so;
    e->is_shader = is_shader;
    snprintf(e->path, sizeof(e->path), "%s", path);
}

static void wb_init_inotify(wb_cli_t *cli) {
    cli->inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (cli->inotify_fd < 0) return;

    if (cli->so_path[0])     wb_add_watch_entry(cli, cli->so_path, true, false);
    if (cli->shader_path[0]) wb_add_watch_entry(cli, cli->shader_path, false, true);

    uint32_t initial_count = cli->watch_count;
    for (uint32_t i = 0u; i < initial_count; i++) {
        wb_watch_entry_t *e = &cli->watches[i];
        struct stat st;
        if (!e->is_so && !e->is_shader && stat(e->path, &st) == 0 && S_ISDIR(st.st_mode)) {
            e->is_dir = true;
            snprintf(e->dir, sizeof(e->dir), "%s", e->path);
            size_t dl = strlen(e->dir);
            while (dl > 1u && e->dir[dl - 1u] == '/') e->dir[--dl] = '\0';
            e->base[0] = '\0';
            e->wd = inotify_add_watch(cli->inotify_fd, e->dir, IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
            wb_watch_subdirs_rec(cli, e->dir, 1, NULL);
        } else {
            e->is_dir = false;
            snprintf(e->dir, sizeof(e->dir), "%s", e->path);
            char *slash = strrchr(e->dir, '/');
            if (slash) {
                snprintf(e->base, sizeof(e->base), "%.255s", slash + 1);
                if (slash == e->dir) e->dir[1] = '\0';
                else *slash = '\0';
            } else {
                snprintf(e->base, sizeof(e->base), "%.255s", e->path);
                snprintf(e->dir, sizeof(e->dir), ".");
            }
            e->wd = inotify_add_watch(cli->inotify_fd, e->dir, IN_CLOSE_WRITE | IN_MOVED_TO);
        }
    }
}

static void wb_debounce_fire(ig_ctx_t *ctx, void *ud) {
    (void)ctx;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli) return;
    cli->debounce_timer = IG_TIMER_NULL;
    bool do_build  = cli->pending_src_rebuild;
    bool do_reload = cli->pending_so_reload;
    bool do_shader = cli->pending_shader_reload;
    cli->pending_src_rebuild   = false;
    cli->pending_so_reload     = false;
    cli->pending_shader_reload = false;

    if (do_shader && cli->shader_path[0]) {
        (void)wb_load_shader(cli, cli->reload_gen > 0u);
        return;
    }
    if (do_build) {
        (void)wb_start_async_build(cli);
        return;
    }
    if (do_reload && cli->so_path[0]) {
        if (cli->build_in_flight) return;
        struct stat st;
        if (stat(cli->so_path, &st) == 0 && st.st_size >= 1024) {
            if (!cli->mod ||
                st.st_mtim.tv_sec  != cli->last_mtime.tv_sec ||
                st.st_mtim.tv_nsec != cli->last_mtime.tv_nsec) {
                (void)wb_load_module(cli, cli->mod != NULL);
            }
        }
    }
}

static void wb_on_inotify_fd(int fd, short revents, void *ud) {
    (void)revents;
    wb_cli_t *cli = (wb_cli_t *)ud;
    if (!cli || fd < 0) return;

    _Alignas(struct inotify_event) char evbuf[4096];
    bool matched = false;
    for (;;) {
        ssize_t len = read(fd, evbuf, sizeof(evbuf));
        if (len <= 0) break;
        ssize_t off = 0;
        while (off + (ssize_t)sizeof(struct inotify_event) <= len) {
            const struct inotify_event *ev = (const struct inotify_event *)(const void *)(evbuf + off);
            size_t avail = (size_t)(len - off) - sizeof(struct inotify_event);
            if (ev->len > avail) break;
            if (ev->len > 0u) {
                uint32_t n_watches = cli->watch_count;
                for (uint32_t i = 0u; i < n_watches; i++) {
                    const wb_watch_entry_t *e = &cli->watches[i];
                    if (e->wd < 0 || e->wd != ev->wd) continue;
                    if (e->is_shader) {
                        if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u &&
                            strcmp(ev->name, e->base) == 0) {
                            cli->pending_shader_reload = true;
                            matched = true;
                        }
                    } else if (e->is_so) {
                        if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u &&
                            !cli->build_in_flight && strcmp(ev->name, e->base) == 0) {
                            cli->pending_so_reload = true;
                            matched = true;
                        }
                    } else if (e->is_dir) {
                        if ((ev->mask & IN_ISDIR) != 0u &&
                            (ev->mask & (IN_CREATE | IN_MOVED_TO)) != 0u &&
                            !wb_should_skip_subdir(ev->name) &&
                            cli->watch_count < WB_MAX_WATCHES) {
                            char sub[512];
                            if ((size_t)snprintf(sub, sizeof(sub), "%s/%s", e->dir, ev->name) < sizeof(sub) &&
                                !wb_has_dir_watch(cli, sub)) {
                                wb_watch_entry_t *ne = &cli->watches[cli->watch_count++];
                                memset(ne, 0, sizeof(*ne));
                                ne->is_dir = true;
                                snprintf(ne->path, sizeof(ne->path), "%s", sub);
                                snprintf(ne->dir,  sizeof(ne->dir),  "%s", sub);
                                ne->wd = inotify_add_watch(cli->inotify_fd, ne->dir,
                                                           IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE);
                                bool found_src = false;
                                wb_watch_subdirs_rec(cli, sub, 2, &found_src);
                                if (found_src || (ev->mask & IN_MOVED_TO) != 0u) {
                                    cli->pending_src_rebuild = true;
                                    matched = true;
                                }
                            }
                        } else if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u &&
                                   wb_name_is_c_or_h(ev->name)) {
                            cli->pending_src_rebuild = true;
                            matched = true;
                        }
                    } else if ((ev->mask & (IN_CLOSE_WRITE | IN_MOVED_TO)) != 0u &&
                               strcmp(ev->name, e->base) == 0) {
                        cli->pending_src_rebuild = true;
                        matched = true;
                    }
                }
            }
            off += (ssize_t)(sizeof(struct inotify_event) + ev->len);
        }
    }

    if (matched && cli->ctx) {
        if (!ig_timer_is_alive(cli->ctx, cli->debounce_timer)) {
            cli->debounce_timer = IG_TIMER_NULL;
        } else {
            ig_timer_cancel(cli->ctx, cli->debounce_timer);
        }
        uint32_t delay_ms = cli->pending_shader_reload ? 10u : 40u;
        cli->debounce_timer = ig_timer_after(cli->ctx, delay_ms, wb_debounce_fire, cli);
    }
}

#endif /* IGNI_WORKBENCH_BUILD_H */
