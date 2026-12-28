/* The observer owns terminal evidence. Worker messages contain no command arguments. */
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/syscall.h>

static char wb_session[33];
static int wb_event_fd = -1;
static bool wb_replaced;

typedef struct {
    char phase[24], action[32], route[128], detail[512], reason[48], artifact[512];
    uint32_t gen, attempt;
    int code, pending;
} wb_event_t;
static wb_event_t wb_current;

static void wb_emit(const char *phase, int pending, const char *detail) {
    if (wb_event_fd < 0) return;
    snprintf(wb_current.phase, sizeof(wb_current.phase), "%s", phase);
    snprintf(wb_current.detail, sizeof(wb_current.detail), "%s", detail ? detail : "");
    wb_current.pending = pending;
    ssize_t n = send(wb_event_fd, &wb_current, sizeof(wb_current), MSG_NOSIGNAL | MSG_DONTWAIT);
    if (n < 0 && errno != EPIPE) perror("workbench event");
}

static void wb_control_done(void *ud) {
    (void)ud;
    wb_emit("control_done", -1, NULL);
}

static bool wb_event_preflight(const char *sock, char *err, size_t cap) {
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    if (snprintf(sa.sun_path, sizeof(sa.sun_path), "%s.events", sock) >= (int)sizeof(sa.sun_path)) {
        snprintf(err, cap, "event socket path too long"); return false;
    }
    unsigned char id[16];
    if (getrandom(id, sizeof(id), 0) != sizeof(id)) {
        snprintf(err, cap, "cannot generate launch ID"); return false;
    }
    for (int i = 0; i < 16; ++i) snprintf(wb_session + i * 2, 3, "%02x", id[i]);
    struct stat st;
    if (lstat(sa.sun_path, &st) < 0 && errno == ENOENT) return true;
    if (lstat(sa.sun_path, &st) == 0 && S_ISSOCK(st.st_mode) && st.st_uid == geteuid()) {
        pid_t peer = -1;
        int e = 0, fd = wb_sock_connect_timeout(sa.sun_path, 200, &peer, NULL, &e);
        if (fd >= 0) {
            close(fd);
            if (wb_pid_is_igni_workbench(peer) && access(sock, F_OK) == 0) return true;
        } else if (e == ECONNREFUSED && unlink(sa.sun_path) == 0) return true;
    }
    snprintf(err, cap, "refusing foreign event endpoint: %s", sa.sun_path);
    return false;
}

static int wb_listen_events(const char *sock, char *path, size_t cap) {
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    snprintf(path, cap, "%s.events", sock);
    memcpy(sa.sun_path, path, strlen(path) + 1);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    mode_t mask = umask(0177);
    int rc = bind(fd, (struct sockaddr *)&sa, sizeof(sa));
    umask(mask);
    if (rc == 0 && listen(fd, 8) == 0) return fd;
    if (rc == 0) unlink(path);
    close(fd);
    return -1;
}

typedef struct {
    pid_t pid;
    const char *sock, *log;
    char cwd[PATH_MAX], json[65536];
    const char *status, *reason;
    wb_event_t event;
    char history[32][72];
    unsigned seq;
    int code;
    bool core, rejected;
    double deadline;
    struct pollfd fds[11];
} wb_monitor_t;

static void wb_snapshot(wb_monitor_t *m) {
    const wb_event_t *e = &m->event;
    snprintf(m->history[m->seq % 32], 72, "%u:%s:%s", m->seq + 1, e->phase, e->action);
    ++m->seq;
    FILE *f = fmemopen(m->json, sizeof(m->json), "w");
    if (!f) _exit(1);
    fprintf(f, "{\"session\":\"%s\",\"seq\":%u,\"pid\":%ld,\"status\":\"%s\",\"reason\":\"%s\",\"code\":%d,\"cwd\":",
            wb_session, m->seq, (long)m->pid, m->status, m->reason, m->code);
    ig_tool_json_fstr(f, m->cwd);
    fputs(",\"log\":", f); ig_tool_json_fstr(f, m->log);
    fputs(",\"detail\":", f); ig_tool_json_fstr(f, e->detail);
    fputs(",\"route\":", f); ig_tool_json_fstr(f, e->route);
    fputs(",\"artifact\":", f); ig_tool_json_fstr(f, e->artifact);
    fprintf(f, ",\"phase\":\"%s\",\"action\":\"%s\",\"reload_gen\":%u,\"attempt\":%u,\"stale\":%s,\"targets\":[],\"core\":",
            e->phase, e->action, e->gen, e->attempt, m->rejected ? "true" : "false");
    if (m->core) fprintf(f, "\"pid:%ld\"", (long)m->pid); else fputs("null", f);
    fputs(",\"history\":[", f);
    for (unsigned i = m->seq > 32 ? m->seq - 32 : 0; i < m->seq; ++i) {
        ig_tool_json_fstr(f, m->history[i % 32]);
        if (i + 1 < m->seq) fputc(',', f);
    }
    fputs("]}\n", f);
    fclose(f);
}

static void wb_broadcast(wb_monitor_t *m, int first) {
    size_t n = strlen(m->json);
    for (int i = first; i < 11; ++i) {
        int fd = m->fds[i].fd;
        if (fd >= 0 && send(fd, m->json, n, MSG_NOSIGNAL | MSG_DONTWAIT) != (ssize_t)n) {
            close(fd); m->fds[i].fd = -1;
        }
    }
}

static void wb_monitor_status(wb_monitor_t *m) {
    char path[320], buf[2048];
    snprintf(path, sizeof(path), "%s.status", m->sock);
    snprintf(buf, sizeof(buf), "status=%s\nreason=%s\ncode=%d\npid=%ld\nsock=%s\nlog=%s\ndetail=%s\nsession=%s\n",
             m->status, m->reason, m->code, (long)m->pid, m->sock, m->log, m->event.detail, wb_session);
    if (!wb_write_file_atomic(path, buf, strlen(buf))) perror("workbench status");
}

static void wb_monitor_finish(wb_monitor_t *m, int st) {
    char path[384];
    m->status = "exited";
    if (WIFSIGNALED(st)) {
        m->code = WTERMSIG(st);
        m->core = WCOREDUMP(st);
        m->status = m->code == SIGKILL ? "exited" : "crashed";
        m->reason = m->code == SIGKILL ? "killed" : "signal";
        snprintf(m->event.detail, sizeof(m->event.detail), "signal %d (%s)", m->code, strsignal(m->code));
    } else {
        m->code = WEXITSTATUS(st);
        m->reason = *m->event.reason ? m->event.reason : "unexpected_exit";
    }
    wb_snapshot(m);
    if (strcmp(m->reason, "user_close") && strcmp(m->reason, "signal_stop") && strcmp(m->reason, "replaced")) {
        snprintf(path, sizeof(path), "%s.%s.incident.json", m->sock, wb_session);
        if (!wb_write_file_atomic(path, m->json, strlen(m->json))) perror("workbench incident");
    }
    snprintf(path, sizeof(path), "%s.last.json", m->sock);
    if (!wb_write_file_atomic(path, m->json, strlen(m->json))) perror("workbench snapshot");
    wb_monitor_status(m);
    wb_broadcast(m, 3);
}

static void wb_monitor_write_last(wb_monitor_t *m) {
    char path[384];
    snprintf(path, sizeof(path), "%s.last.json", m->sock);
    if (!wb_write_file_atomic(path, m->json, strlen(m->json))) perror("workbench snapshot");
}

static void wb_monitor_read(wb_monitor_t *m) {
    wb_event_t e;
    bool state_changed = false;
    while (recv(m->fds[1].fd, &e, sizeof(e), MSG_DONTWAIT) == sizeof(e)) {
        if (*e.reason) {
            snprintf(m->event.reason, sizeof(m->event.reason), "%s", e.reason);
            snprintf(m->event.detail, sizeof(m->event.detail), "%s", e.detail);
            continue;
        }
        const char *prev_status = m->status;
        const char *prev_reason = m->reason;
        m->event = e;
        if (e.pending > 0 && !m->deadline) m->deadline = wb_now_ms() + 2000;
        if (e.pending < 0) m->deadline = 0;
        if (!strcmp(e.phase, "rejected")) m->rejected = true;
        if (!strcmp(e.phase, "loaded")) m->rejected = false;
        m->status = m->rejected ? "stale" : "running";
        m->reason = m->rejected ? "build_rejected" : "active";
        if (prev_status != m->status || prev_reason != m->reason ||
            !strcmp(e.phase, "loaded") || !strcmp(e.phase, "rejected") || !strcmp(e.phase, "resolved")) {
            state_changed = true;
        }
        wb_snapshot(m);
        wb_broadcast(m, 3);
    }
    if (state_changed) {
        wb_monitor_status(m);
        wb_monitor_write_last(m);
    }
}

static void wb_monitor_run(wb_cli_t *cli, const char *log, pid_t pid, int listen_fd, int feed, const char *path) {
    static wb_monitor_t m;
    m.log = log; m.sock = cli->ctl_sock; m.pid = pid;
    m.status = "running"; m.reason = "starting";
    if (!getcwd(m.cwd, sizeof(m.cwd))) _exit(1);
    snprintf(m.event.phase, sizeof(m.event.phase), "startup");
    for (int i = 0; i < 11; i++) m.fds[i] = (struct pollfd){ .fd = -1, .events = POLLIN };
    m.fds[0].fd = listen_fd;
    m.fds[1].fd = feed;
    m.fds[2].fd = (int)syscall(SYS_pidfd_open, pid, 0);
    wb_snapshot(&m);
    wb_monitor_status(&m);
    for (;;) {
        int ms = -1;
        if (m.deadline > 0) {
            ms = (int)(m.deadline - wb_now_ms());
            if (ms < 0) ms = 0;
        }
        if (poll(m.fds, 11, ms) < 0) { if (errno == EINTR) continue; break; }
        if (m.fds[1].revents || m.fds[2].revents) wb_monitor_read(&m);
        if (m.fds[2].revents || (m.fds[1].revents & POLLHUP)) break;
        if (m.deadline > 0 && wb_now_ms() >= m.deadline) {
            m.deadline = -1;
            m.status = "stalled"; m.reason = "ack_timeout";
            wb_snapshot(&m); wb_monitor_status(&m); wb_monitor_write_last(&m); wb_broadcast(&m, 3);
        }
        for (int i = 3; i < 11; ++i) if (m.fds[i].revents && m.fds[i].fd >= 0) {
            close(m.fds[i].fd); m.fds[i].fd = -1;
        }
        if (m.fds[0].revents & POLLIN) {
            int fd = accept4(listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (fd < 0) continue;
            struct ucred cred;
            socklen_t size = sizeof(cred);
            int i = 3;
            while (i < 11 && m.fds[i].fd >= 0) ++i;
            if (i == 11 || getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &size) || cred.uid != geteuid() ||
                send(fd, m.json, strlen(m.json), MSG_NOSIGNAL) != (ssize_t)strlen(m.json)) close(fd);
            else m.fds[i].fd = fd;
        }
    }
    int st;
    while (waitpid(pid, &st, 0) < 0) if (errno != EINTR) _exit(1);
    wb_monitor_read(&m);
    wb_monitor_finish(&m, st);
    wb_cleanup_dead_child_sock(cli->ctl_sock);
    unlink(path);
    _exit(0);
}

static bool wb_spawn_observed(wb_cli_t *cli, const char *log) {
    int pair[2];
    char path[320];
    int listener = wb_listen_events(cli->ctl_sock, path, sizeof(path));
    if (listener < 0) return false;
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, pair)) {
        unlink(path); return false;
    }
    pid_t parent = getpid(), pid = fork();
    if (pid < 0) { unlink(path); return false; }
    if (pid > 0) {
        close(pair[1]); close(cli->ready_pipe_fd);
        wb_monitor_run(cli, log, pid, listener, pair[0], path);
    }
    if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(1);
    close(listener); close(pair[0]);
    wb_event_fd = pair[1];
    return true;
}
