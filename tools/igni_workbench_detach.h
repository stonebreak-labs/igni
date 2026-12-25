#ifndef IGNI_WORKBENCH_DETACH_H
#define IGNI_WORKBENCH_DETACH_H

/*
 * tools/igni_workbench_detach.h — Non-Blocking `igni workbench --detach` Lifecycle
 *
 * Included by tools/igni_workbench.c.
 * Handles synchronous pre-fork validation & initial build, clean replacement of
 * existing/stale --ctl-sock instances, setsid() daemonization with stdio
 * redirection to --log, readiness-pipe synchronization, and JSON startup output.
 */

static void wb_detach_sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    (void)nanosleep(&ts, NULL);
}

static void wb_detach_json_fputs(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        if (*p == '"' || *p == '\\') { fputc('\\', fp); fputc((int)*p, fp); }
        else if (*p == '\n')         fputs("\\n", fp);
        else if (*p == '\r')         fputs("\\r", fp);
        else if (*p == '\t')         fputs("\\t", fp);
        else if (*p < 0x20u)         fprintf(fp, "\\u%04x", (unsigned)*p);
        else                         fputc((int)*p, fp);
    }
    fputc('"', fp);
}

static void wb_detach_print_result(bool ok, bool json, pid_t pid,
                                   const char *sock, const char *log_path,
                                   const char *err) {
    if (json) {
        if (ok) {
            fprintf(stdout, "{\"ok\":true,\"detached\":true,\"pid\":%ld,\"sock\":", (long)pid);
            wb_detach_json_fputs(stdout, sock);
            fputs(",\"log\":", stdout);
            wb_detach_json_fputs(stdout, log_path);
            fputs("}\n", stdout);
        } else {
            fputs("{\"ok\":false,\"detached\":false,\"sock\":", stdout);
            wb_detach_json_fputs(stdout, sock);
            fputs(",\"log\":", stdout);
            wb_detach_json_fputs(stdout, log_path);
            fputs(",\"error\":", stdout);
            wb_detach_json_fputs(stdout, (err && err[0]) ? err : "failed to start detached workbench");
            fputs("}\n", stdout);
        }
        fflush(stdout);
    } else if (ok) {
        printf("igni workbench: detached pid=%ld sock=%s log=%s\n",
               (long)pid, sock ? sock : "", log_path ? log_path : "");
        fflush(stdout);
    } else {
        fprintf(stderr, "igni workbench: %s\n",
                (err && err[0]) ? err : "failed to start detached workbench");
    }
}

static int wb_sock_connect_timeout(const char *sock_path, int timeout_ms,
                                   pid_t *peer_pid_out, uid_t *peer_uid_out,
                                   int *connect_err_out) {
    if (peer_pid_out)    *peer_pid_out    = -1;
    if (peer_uid_out)    *peer_uid_out    = (uid_t)-1;
    if (connect_err_out) *connect_err_out = 0;
    if (!sock_path || !sock_path[0]) {
        if (connect_err_out) *connect_err_out = EINVAL;
        return -1;
    }
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        if (connect_err_out) *connect_err_out = ENAMETOOLONG;
        return -1;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        if (connect_err_out) *connect_err_out = errno;
        return -1;
    }

    int rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
    if (rc < 0 && errno == EINPROGRESS) {
        struct pollfd pfd = { .fd = fd, .events = POLLOUT, .revents = 0 };
        int pr = poll(&pfd, 1, timeout_ms);
        if (pr <= 0) {
            if (connect_err_out) *connect_err_out = (pr == 0) ? ETIMEDOUT : errno;
            close(fd);
            return -1;
        }
        int so_err = 0;
        socklen_t slen = (socklen_t)sizeof(so_err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) != 0 || so_err != 0) {
            if (connect_err_out) *connect_err_out = (so_err != 0) ? so_err : errno;
            close(fd);
            return -1;
        }
    } else if (rc < 0) {
        if (connect_err_out) *connect_err_out = errno;
        close(fd);
        return -1;
    }

    if (peer_pid_out || peer_uid_out) {
        struct ucred cred;
        socklen_t clen = (socklen_t)sizeof(cred);
        if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &clen) == 0 &&
            clen == (socklen_t)sizeof(cred)) {
            if (peer_uid_out) *peer_uid_out = cred.uid;
            if (peer_pid_out) *peer_pid_out = cred.pid;
        }
    }
    return fd;
}

static bool wb_sock_exchange_fd(int fd, const char *cmd,
                                char *resp, size_t resp_cap, int timeout_ms) {
    if (resp && resp_cap > 0u) resp[0] = '\0';
    if (fd < 0 || !cmd) return false;

    char wire[256];
    int wn = snprintf(wire, sizeof(wire), "%s\n", cmd);
    if (wn <= 0 || (size_t)wn >= sizeof(wire)) return false;

    size_t sent = 0u;
    double deadline = wb_now_ms() + (double)timeout_ms;
    while (sent < (size_t)wn) {
        ssize_t n = send(fd, wire + sent, (size_t)wn - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            int rem = (int)(deadline - wb_now_ms());
            if (rem <= 0) return false;
            struct pollfd pfd = { .fd = fd, .events = POLLOUT, .revents = 0 };
            if (poll(&pfd, 1, rem) <= 0) return false;
            continue;
        }
        return false;
    }

    size_t len = 0u;
    for (;;) {
        int rem = (int)(deadline - wb_now_ms());
        if (rem <= 0) break;
        struct pollfd pfd = { .fd = fd, .events = POLLIN, .revents = 0 };
        int pr = poll(&pfd, 1, rem);
        if (pr <= 0) break;
        char tmp[512];
        ssize_t r = recv(fd, tmp, sizeof(tmp), 0);
        if (r < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) continue;
        if (r <= 0) break;
        if (resp && resp_cap > 1u && len + 1u < resp_cap) {
            size_t cp = (size_t)r;
            if (cp > resp_cap - 1u - len) cp = resp_cap - 1u - len;
            memcpy(resp + len, tmp, cp);
            len += cp;
            resp[len] = '\0';
        }
        if (memchr(tmp, '\n', (size_t)r) != NULL) break;
    }
    return len > 0u;
}

static bool wb_sock_send_cmd(const char *sock_path, const char *cmd,
                             char *resp, size_t resp_cap, int timeout_ms,
                             pid_t *peer_pid_out) {
    if (resp && resp_cap > 0u) resp[0] = '\0';
    int fd = wb_sock_connect_timeout(sock_path, timeout_ms, peer_pid_out, NULL, NULL);
    if (fd < 0) return false;
    bool ok = wb_sock_exchange_fd(fd, cmd, resp, resp_cap, timeout_ms);
    close(fd);
    return ok;
}

static bool wb_pid_is_igni_workbench(pid_t pid) {
    if (pid <= 1 || pid == getpid()) return false;
    char path[64];
    snprintf(path, sizeof(path), "/proc/%ld/cmdline", (long)pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;

    char buf[4096];
    size_t total = 0u;
    while (total + 1u < sizeof(buf)) {
        ssize_t r = read(fd, buf + total, sizeof(buf) - 1u - total);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        total += (size_t)r;
    }
    close(fd);
    if (total == 0u) return false;
    buf[total] = '\0';

    bool has_igni = false;
    bool has_wb   = false;
    size_t pos = 0u;
    while (pos < total) {
        const char *arg = buf + pos;
        if (strstr(arg, "igni") != NULL)      has_igni = true;
        if (strstr(arg, "workbench") != NULL) has_wb   = true;
        pos += strlen(arg) + 1u;
    }
    return has_igni && has_wb;
}

static bool wb_wait_pid_esrch(pid_t pid, int steps, int step_ms) {
    for (int i = 0; i < steps; i++) {
        if (kill(pid, 0) != 0 && errno == ESRCH) return true;
        wb_detach_sleep_ms(step_ms);
    }
    return (kill(pid, 0) != 0 && errno == ESRCH);
}

static bool wb_sock_probe_and_stop(const char *sock_path, char *err_out, size_t err_cap) {
    if (err_out && err_cap > 0u) err_out[0] = '\0';
    if (!sock_path || !sock_path[0]) return true;

    struct stat st;
    if (lstat(sock_path, &st) != 0) {
        if (errno == ENOENT) return true;
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap, "cannot inspect ctl-sock %.180s: %s", sock_path, strerror(errno));
        }
        return false;
    }
    if (!S_ISSOCK(st.st_mode)) {
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap, "ctl-sock path exists and is not a UNIX socket: %.180s", sock_path);
        }
        return false;
    }

    pid_t old_pid = -1;
    uid_t peer_uid = (uid_t)-1;
    int conn_err = 0;
    int fd = wb_sock_connect_timeout(sock_path, 400, &old_pid, &peer_uid, &conn_err);
    if (fd < 0) {
        if (conn_err == ECONNREFUSED || conn_err == ENOENT) {
            if (lstat(sock_path, &st) == 0 && S_ISSOCK(st.st_mode)) {
                (void)unlink(sock_path);
            }
            return true;
        }
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap,
                     "refusing to unlink ctl-sock %.160s (connect failed: %s)",
                     sock_path, strerror(conn_err ? conn_err : EIO));
        }
        return false;
    }

    char probe_resp[512];
    bool got_status = wb_sock_exchange_fd(fd, "workbench-status", probe_resp, sizeof(probe_resp), 400);
    close(fd);

    bool json_ok = got_status &&
                   strstr(probe_resp, "\"ok\":true") != NULL &&
                   strstr(probe_resp, "\"reload_gen\"") != NULL;
    bool pid_ok  = (peer_uid == geteuid()) && wb_pid_is_igni_workbench(old_pid);
    if (!json_ok || !pid_ok) {
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap,
                     "ctl-sock is in use by a non-workbench listener (refusing to stop or unlink): %.160s",
                     sock_path);
        }
        return false;
    }

    char qresp[128];
    (void)wb_sock_send_cmd(sock_path, "quit", qresp, sizeof(qresp), 500, NULL);
    bool gone = wb_wait_pid_esrch(old_pid, 100, 15);
    if (!gone) {
        (void)kill(old_pid, SIGTERM);
        gone = wb_wait_pid_esrch(old_pid, 40, 15);
    }
    if (!gone && wb_pid_is_igni_workbench(old_pid)) {
        (void)kill(old_pid, SIGKILL);
        gone = wb_wait_pid_esrch(old_pid, 40, 15);
    }
    if (!gone) {
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap,
                     "timed out stopping existing igni workbench (pid=%ld) on %.160s",
                     (long)old_pid, sock_path);
        }
        return false;
    }

    if (lstat(sock_path, &st) == 0 && S_ISSOCK(st.st_mode)) {
        (void)unlink(sock_path);
    }
    return true;
}

static void wb_cleanup_dead_child_sock(const char *sock_path) {
    if (!sock_path || !sock_path[0]) return;
    struct stat st;
    if (lstat(sock_path, &st) != 0 || !S_ISSOCK(st.st_mode)) return;
    int conn_err = 0;
    int fd = wb_sock_connect_timeout(sock_path, 150, NULL, NULL, &conn_err);
    if (fd >= 0) {
        close(fd);
        return;
    }
    if (conn_err == ECONNREFUSED) {
        (void)unlink(sock_path);
    }
}

static void wb_detach_reap_child(pid_t pid) {
    if (pid <= 1) return;
    int st = 0;
    pid_t wp = waitpid(pid, &st, WNOHANG);
    if (wp == pid || (wp < 0 && errno == ECHILD)) return;

    (void)kill(pid, SIGTERM);
    for (int i = 0; i < 30; i++) {
        wp = waitpid(pid, &st, WNOHANG);
        if (wp == pid || (wp < 0 && errno == ECHILD)) return;
        wb_detach_sleep_ms(15);
    }
    (void)kill(pid, SIGKILL);
    for (;;) {
        wp = waitpid(pid, &st, 0);
        if (wp == pid || (wp < 0 && errno != EINTR)) break;
    }
}

static void wb_detach_signal_ready(wb_cli_t *cli) {
    if (!cli || cli->ready_pipe_fd < 0) return;
    static const char k_ok[] = "OK\n";
    ssize_t nw = write(cli->ready_pipe_fd, k_ok, sizeof(k_ok) - 1u);
    (void)nw;
    close(cli->ready_pipe_fd);
    cli->ready_pipe_fd = -1;
}

static void wb_detach_signal_error(wb_cli_t *cli, const char *msg) {
    if (!cli || cli->ready_pipe_fd < 0) return;
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "ERR:%s\n", (msg && msg[0]) ? msg : "startup failed");
    if (n > 0) {
        size_t len = (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1u;
        ssize_t nw = write(cli->ready_pipe_fd, buf, len);
        (void)nw;
    }
    close(cli->ready_pipe_fd);
    cli->ready_pipe_fd = -1;
}

static bool wb_detach_redirect_stdio(const char *log_path, char *err_out, size_t err_cap) {
    int null_fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
    int log_fd  = open(log_path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (log_fd < 0) {
        if (null_fd >= 0) close(null_fd);
        if (err_out && err_cap > 0u) {
            snprintf(err_out, err_cap, "failed to open log file %.180s: %s", log_path, strerror(errno));
        }
        return false;
    }
    if (null_fd >= 0) {
        (void)dup2(null_fd, STDIN_FILENO);
        if (null_fd > STDERR_FILENO) close(null_fd);
    }
    (void)dup2(log_fd, STDOUT_FILENO);
    (void)dup2(log_fd, STDERR_FILENO);
    if (log_fd > STDERR_FILENO) close(log_fd);
    return true;
}

static bool wb_detach_validate_sync(wb_cli_t *cli, char *err_out, size_t err_cap) {
    if (err_out && err_cap > 0u) err_out[0] = '\0';
    if (cli->auto_build_path[0] || cli->build_cmd[0]) {
        if (!wb_run_build_cmd(cli)) {
            snprintf(err_out, err_cap, "%s",
                     cli->build_err[0] ? cli->build_err : "initial build failed");
            return false;
        }
        cli->initial_build_done = true;
    } else if (cli->so_path[0]) {
        struct stat st;
        if (stat(cli->so_path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 1024) {
            snprintf(err_out, err_cap, "module file not found or invalid: %.200s", cli->so_path);
            return false;
        }
    }
    return wb_sock_probe_and_stop(cli->ctl_sock, err_out, err_cap);
}

static bool wb_detach_parent_wait(pid_t pid, int read_fd, const char *sock_path,
                                  char *err_out, size_t err_cap) {
    char rbuf[512];
    size_t rlen = 0u;
    rbuf[0] = '\0';
    double deadline = wb_now_ms() + 5000.0;
    bool got_line = false;

    while (!got_line) {
        int rem = (int)(deadline - wb_now_ms());
        if (rem <= 0) break;
        struct pollfd pfd = { .fd = read_fd, .events = POLLIN, .revents = 0 };
        int pr = poll(&pfd, 1, rem > 100 ? 100 : rem);
        if (pr < 0 && errno == EINTR) continue;
        if (pr > 0) {
            char tmp[256];
            ssize_t r = read(read_fd, tmp, sizeof(tmp));
            if (r > 0) {
                size_t cp = (size_t)r;
                if (rlen + cp >= sizeof(rbuf)) cp = sizeof(rbuf) - 1u - rlen;
                if (cp > 0u) {
                    memcpy(rbuf + rlen, tmp, cp);
                    rlen += cp;
                    rbuf[rlen] = '\0';
                }
                if (strchr(rbuf, '\n') != NULL) got_line = true;
            } else if (r == 0) {
                break;
            }
        }
    }
    close(read_fd);

    while (rlen > 0u && (rbuf[rlen - 1u] == '\n' || rbuf[rlen - 1u] == '\r')) rbuf[--rlen] = '\0';

    if (strncmp(rbuf, "OK", 2) != 0) {
        int st = 0;
        pid_t wp = waitpid(pid, &st, WNOHANG);
        if (strncmp(rbuf, "ERR:", 4) == 0 && rbuf[4]) {
            snprintf(err_out, err_cap, "%s", rbuf + 4);
        } else if (wp == pid) {
            int code = WIFEXITED(st) ? WEXITSTATUS(st) : (WIFSIGNALED(st) ? 128 + WTERMSIG(st) : 1);
            snprintf(err_out, err_cap, "detached workbench exited early (rc=%d)", code);
        } else {
            snprintf(err_out, err_cap, "timed out waiting for detached workbench readiness");
        }
        if (wp != pid) {
            wb_detach_reap_child(pid);
        }
        return false;
    }

    double sock_deadline = wb_now_ms() + 2000.0;
    if (deadline > sock_deadline) sock_deadline = deadline;
    bool sock_ready = false;
    while (wb_now_ms() < sock_deadline) {
        char resp[512];
        if (wb_sock_send_cmd(sock_path, "workbench-status", resp, sizeof(resp), 400, NULL) &&
            strstr(resp, "\"ok\":true") != NULL) {
            sock_ready = true;
            break;
        }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) {
            int code = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
            snprintf(err_out, err_cap, "detached workbench exited before ctl socket answered (rc=%d)", code);
            return false;
        }
        wb_detach_sleep_ms(15);
    }
    if (!sock_ready) {
        snprintf(err_out, err_cap, "detached workbench ctl socket did not respond: %.180s", sock_path);
        wb_detach_reap_child(pid);
        return false;
    }
    return true;
}

static bool wb_detach_launch(wb_cli_t *cli, bool json, const char *log_path,
                             bool *is_child_out, int *parent_rc_out) {
    *is_child_out  = false;
    *parent_rc_out = 1;

    char err[512];
    if (!wb_detach_validate_sync(cli, err, sizeof(err))) {
        wb_cleanup_stage_files(cli);
        wb_detach_print_result(false, json, -1, cli->ctl_sock, log_path, err);
        return false;
    }

    int rpipe[2] = { -1, -1 };
    if (pipe2(rpipe, O_CLOEXEC) != 0) {
        wb_cleanup_stage_files(cli);
        wb_detach_print_result(false, json, -1, cli->ctl_sock, log_path, "pipe2() failed");
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(rpipe[0]);
        close(rpipe[1]);
        wb_cleanup_stage_files(cli);
        wb_detach_print_result(false, json, -1, cli->ctl_sock, log_path, "fork() failed");
        return false;
    }

    if (pid == 0) {
        close(rpipe[0]);
        cli->ready_pipe_fd  = rpipe[1];
        cli->detached_child = true;
        (void)setsid();
        char rerr[256];
        if (!wb_detach_redirect_stdio(log_path, rerr, sizeof(rerr))) {
            wb_detach_signal_error(cli, rerr);
            _exit(1);
        }
        *is_child_out = true;
        return true;
    }

    close(rpipe[1]);
    if (!wb_detach_parent_wait(pid, rpipe[0], cli->ctl_sock, err, sizeof(err))) {
        wb_cleanup_stage_files(cli);
        wb_cleanup_dead_child_sock(cli->ctl_sock);
        wb_detach_print_result(false, json, pid, cli->ctl_sock, log_path, err);
        *parent_rc_out = 1;
        return false;
    }

    wb_detach_print_result(true, json, pid, cli->ctl_sock, log_path, NULL);
    *parent_rc_out = 0;
    return true;
}

#endif /* IGNI_WORKBENCH_DETACH_H */
