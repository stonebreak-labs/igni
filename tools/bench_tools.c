/*
 * tools/bench_tools.c — Pure-C11 CLI Toolchain Latency Benchmark & Budget Gate (`make bench-tools`)
 *
 * Measures wall-clock latency of Ignite UI's pure-C11 developer & verification CLIs
 * (zero Python, zero /bin/sh — direct POSIX fork/execvp + PR_SET_PDEATHSIG) and
 * enforces hard CI latency budgets.
 *
 * Usage:
 *   ./bin/bench_tools [--json] [--no-budget-fail]
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    const char *name;
    double      elapsed_ms;
    double      budget_ms;
    int         rc;
    bool        ok;
} bench_row_t;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    (void)nanosleep(&ts, NULL);
}

static int run_silent(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return 127;
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        execvp(argv[0], argv);
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return 128;
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static bench_row_t measure_cmd(const char *name, char *const argv[], double budget_ms) {
    bench_row_t r;
    r.name      = name;
    r.budget_ms = budget_ms;
    double t0   = now_ms();
    r.rc        = run_silent(argv);
    r.elapsed_ms = now_ms() - t0;
    r.ok        = (r.rc == 0) && (r.elapsed_ms <= budget_ms);
    return r;
}

static bool sock_ping(const char *sock) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;
    struct timeval tv = { 2, 0 };
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof(a.sun_path), "%s", sock);
    if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
        close(fd);
        return false;
    }
    const char *cmd = "ping\n";
    if (write(fd, cmd, 5u) != 5) { close(fd); return false; }
    char buf[128];
    ssize_t n = read(fd, buf, sizeof(buf) - 1u);
    close(fd);
    if (n <= 0) return false;
    buf[n] = '\0';
    return strstr(buf, "\"ok\":true") != NULL;
}

static bench_row_t measure_ctl_roundtrip(double budget_ms) {
    bench_row_t r = { "igni ctl (ping+state)", 0.0, budget_ms, 1, false };
    char sock[96];
    snprintf(sock, sizeof(sock), "/tmp/m12c_bench_ctl_%d.sock", (int)getpid());
    unlink(sock);

    pid_t pid = fork();
    if (pid < 0) return r;
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            (void)dup2(devnull, STDOUT_FILENO);
            (void)dup2(devnull, STDERR_FILENO);
            close(devnull);
        }
        char *av[] = {
            "./bin/ignite-ui-hello", "--headless", "--size", "640x480",
            "--ctl-sock", sock, NULL
        };
        execvp(av[0], av);
        _exit(127);
    }

    bool ready = false;
    for (int i = 0; i < 400; i++) {
        if (sock_ping(sock)) { ready = true; break; }
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        sleep_ms(2);
    }

    if (ready) {
        char *av_state[] = { "./bin/igni", "ctl", "--sock", sock, "state", NULL };
        double t0 = now_ms();
        int rc = run_silent(av_state);
        r.elapsed_ms = now_ms() - t0;
        r.rc = rc;
        r.ok = (rc == 0) && (r.elapsed_ms <= budget_ms);
    }

    char *av_quit[] = { "./bin/igni", "ctl", "--sock", sock, "quit", NULL };
    (void)run_silent(av_quit);
    for (int i = 0; i < 50; i++) {
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        sleep_ms(2);
    }
    kill(pid, SIGKILL);
    (void)waitpid(pid, NULL, 0);
    unlink(sock);
    return r;
}

static bool has_exe_in_path(const char *exe) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/')) return access(exe, X_OK) == 0;
    const char *path = getenv("PATH");
    if (!path) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *col = strchr(p, ':');
        size_t dlen = col ? (size_t)(col - p) : strlen(p);
        char cand[512];
        if (dlen == 0u) snprintf(cand, sizeof(cand), "./%s", exe);
        else {
            if (dlen > 400u) dlen = 400u;
            snprintf(cand, sizeof(cand), "%.*s/%s", (int)dlen, p, exe);
        }
        if (access(cand, X_OK) == 0) return true;
        if (!col) break;
        p = col + 1;
    }
    return false;
}

int main(int argc, char **argv) {
    bool json_mode = false;
    bool enforce_budgets = true;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--json") == 0) json_mode = true;
        else if (strcmp(argv[i], "--no-budget-fail") == 0) enforce_budgets = false;
    }

    char *lint_argv[] = {
        "./bin/igni", "lint",
        "include/igniteui/igniteui.h",
        "include/igniteui/core/iui_types.h", "include/igniteui/core/iui_theme.h",
        "include/igniteui/core/iui_scene.h", "include/igniteui/core/iui_signal.h",
        "include/igniteui/core/iui_layout.h", "include/igniteui/core/iui_event.h",
        "include/igniteui/core/iui_anim.h", "include/igniteui/core/iui_async.h",
        "include/igniteui/core/iui_a11y.h", "include/igniteui/core/iui_vector.h",
        "include/igniteui/core/iui_render_plan.h", "include/igniteui/core/iui_backend.h",
        "include/igniteui/core/iui_builder.h", "include/igniteui/core/iui_doc.h",
        "include/igniteui/core/iui_shader.h", "include/igniteui/core/iui_components.h",
        "include/igniteui/core/iui_trace.h", "include/igniteui/core/iui_app.h",
        "include/igniteui/core/iui_workbench.h",
        "src/core/iui_types.c", "src/core/iui_theme.c", "src/core/iui_scene.c",
        "src/core/iui_signal.c", "src/core/iui_layout.c", "src/core/iui_event.c",
        "src/core/iui_anim.c", "src/core/iui_async.c", "src/core/iui_a11y.c",
        "src/core/iui_vector.c", "src/core/iui_render_plan.c", "src/core/iui_builder.c",
        "src/core/iui_doc.c", "src/core/iui_shader.c", "src/core/iui_components.c",
        "src/core/iui_trace.c",
        "examples/hello_app/main.c", "examples/sysmon/main.c", "examples/notes/main.c",
        "examples/flagship_site/main.c", "examples/flagship_site/site_scene.h",
        NULL
    };
    char *schema_argv[] = { "./bin/igni", "schema", "--compact", NULL };
    char *doc_argv[]    = { "./bin/igni", "doc", "list", "--json", NULL };
    char *doctor_argv[] = { "./bin/igni", "doctor", "--check-drift", NULL };
    char *v20_argv[] = {
        "./bin/igni", "verify", "--bin", "./bin/ignite-ui-site",
        "--view", "home:", "--view", "components:--route #/components",
        "--view", "examples:--route #/examples",
        "--view", "docs:--route #/docs", "--view", "studio:--route #/studio",
        "--viewports", "310x620,1280x760", "--fonts", "14", "--themes", "dark,light",
        NULL
    };
    char *v30_argv[] = {
        "./bin/igni", "verify", "--bin", "./bin/ignite-ui-hello",
        "--view", "default:",
        "--viewports", "310x620,450x540,760x620,1040x700,1280x760",
        "--fonts", "12,16,20", "--themes", "dark,light",
        NULL
    };
    char *aud_hello_argv[] = {
        "./bin/igni", "audit", "--bin", "./bin/ignite-ui-hello", "--explore", "--json", NULL
    };
    char *aud_site_argv[] = {
        "./bin/igni", "audit", "--bin", "./bin/ignite-ui-site", "--explore",
        "--routes", "/,#/manifesto,#/components,#/components/buttons,#/components/selection,"
                    "#/components/layout-nav,#/components/data-views,#/components/overlays-nav,"
                    "#/examples,#/examples/topology,#/examples/music-player,#/docs,#/benchmarks,#/studio",
        "--json", NULL
    };

    char *wasm_site_argv[] = {
        "./bin/igni", "verify", "--bin", "./bin/ignite-ui-site",
        "--wasm", "./site", "--json", NULL
    };

    bool has_chromium = has_exe_in_path("/usr/lib/chromium/chromium") ||
                        has_exe_in_path("chromium") ||
                        has_exe_in_path("google-chrome") ||
                        has_exe_in_path("chromium-browser");
    bool has_site_wasm = (access("./site/ignite_site.wasm", R_OK) == 0);

    bench_row_t rows[10];
    int n = 0;
    rows[n++] = measure_cmd("igni lint (41 files)",              lint_argv,      50.0);
    rows[n++] = measure_cmd("igni schema --compact",             schema_argv,    50.0);
    rows[n++] = measure_cmd("igni doc list --json",              doc_argv,       50.0);
    rows[n++] = measure_cmd("igni doctor --check-drift",         doctor_argv,   200.0);
    rows[n++] = measure_ctl_roundtrip(50.0);
    rows[n++] = measure_cmd("igni verify (20-case site)",        v20_argv,     3000.0);
    rows[n++] = measure_cmd("igni verify (30-case hello)",       v30_argv,     3000.0);
    rows[n++] = measure_cmd("igni audit --explore (hello)",      aud_hello_argv, 4000.0);
    rows[n++] = measure_cmd("igni audit --explore (14 routes)",  aud_site_argv, 12000.0);
    if (has_chromium && has_site_wasm) {
        rows[n++] = measure_cmd("igni verify --wasm (site parity)", wasm_site_argv, 4500.0);
    }

    bool all_ok = true;
    for (int i = 0; i < n; i++) {
        if (!rows[i].ok) all_ok = false;
    }

    if (json_mode) {
        printf("{\"ok\":%s,\"benchmarks\":[", all_ok ? "true" : "false");
        for (int i = 0; i < n; i++) {
            if (i > 0) putchar(',');
            printf("{\"name\":\"%s\",\"elapsed_ms\":%.1f,\"budget_ms\":%.1f,\"rc\":%d,\"ok\":%s}",
                   rows[i].name, rows[i].elapsed_ms, rows[i].budget_ms,
                   rows[i].rc, rows[i].ok ? "true" : "false");
        }
        printf("]}\n");
    } else {
        printf("\n=== Ignite UI Pure-C11 CLI Toolchain Latency Benchmarks ===\n");
        printf("%-36s %10s %10s %8s\n", "CLI / Workload", "Measured", "Budget", "Status");
        printf("--------------------------------------------------------------------\n");
        for (int i = 0; i < n; i++) {
            printf("%-36s %7.1f ms %7.0f ms %8s%s\n",
                   rows[i].name, rows[i].elapsed_ms, rows[i].budget_ms,
                   rows[i].ok ? "PASS" : "FAIL",
                   rows[i].rc != 0 ? " (non-zero rc)" : "");
        }
        printf("--------------------------------------------------------------------\n");
        printf("bench-tools: %s (%d workloads checked)\n", all_ok ? "PASS" : "FAIL", n);
    }

    return (!enforce_budgets || all_ok) ? 0 : 1;
}
