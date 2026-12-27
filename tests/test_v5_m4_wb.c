#define _GNU_SOURCE
/*
 * tests/test_v5_m4_wb.c — v0.5.0-M4 Item 29 Verification Suite
 *
 * Verifies:
 *   1. Non-blocking `igni workbench <app> --detach --headless --ctl-sock <sock> --json`:
 *      - exits 0 immediately with valid JSON (`pid`, `sock`, `log`)
 *      - responds immediately to `igni ctl workbench-status`, `assert-audit`, `reload`
 *      - exits cleanly and unlinks `<sock>` on `igni ctl quit` (0 orphan processes)
 *   2. Stale socket cleanup & live older-instance replacement on the same `--ctl-sock`
 *   3. Synchronous compile failure on broken `.c` file (non-zero rc, 0 daemon/socket)
 *   4. Detached standalone `--shader <path.frag> --detach --headless` lifecycle
 *   5. `igni doctor --check-drift` `SHADER_UBO_DRIFT` positive & negative checks
 *      (field name drift, byte-size drift, missing u_image_b doc, ig_shader.h drift,
 *       transpiler k_ubo_fields drift)
 */

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); } \
} while (0)

typedef struct {
    int   rc;
    char *out;
} proc_res_t;

static void sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    (void)nanosleep(&ts, NULL);
}

static proc_res_t run_exec(char *const argv[]) {
    proc_res_t res = { -1, NULL };
    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) return res;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return res;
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

    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        close(pfd[0]);
        (void)waitpid(pid, NULL, 0);
        return res;
    }
    buf[0] = '\0';
    for (;;) {
        char tmp[1024];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        if (len + (size_t)r + 1u > cap) {
            while (len + (size_t)r + 1u > cap) cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        }
        memcpy(buf + len, tmp, (size_t)r);
        len += (size_t)r;
        buf[len] = '\0';
    }
    close(pfd[0]);

    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    res.rc  = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    res.out = buf;
    return res;
}

static void proc_free(proc_res_t *r) {
    free(r->out);
    r->out = NULL;
    r->rc  = -1;
}

static bool write_text_file(const char *path, const char *txt) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return false;
    size_t len = strlen(txt);
    bool ok = (fwrite(txt, 1u, len, fp) == len);
    if (fclose(fp) != 0) ok = false;
    return ok;
}

static long parse_json_pid(const char *json) {
    if (!json) return -1;
    const char *p = strstr(json, "\"pid\":");
    if (!p) return -1;
    p += 6;
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) return -1;
    return strtol(p, NULL, 10);
}

static bool wait_pid_gone(pid_t pid, int timeout_ms) {
    if (pid <= 1) return true;
    int steps = timeout_ms / 15;
    if (steps < 1) steps = 1;
    for (int i = 0; i < steps; i++) {
        if (kill(pid, 0) != 0 && errno == ESRCH) return true;
        sleep_ms(15);
    }
    return (kill(pid, 0) != 0 && errno == ESRCH);
}

static bool wait_file_gone(const char *path, int timeout_ms) {
    int steps = timeout_ms / 15;
    if (steps < 1) steps = 1;
    for (int i = 0; i < steps; i++) {
        if (access(path, F_OK) != 0) return true;
        sleep_ms(15);
    }
    return access(path, F_OK) != 0;
}

/* ==================== 1. Detached Workbench Lifecycle ==================== */

static void test_workbench_detach_lifecycle(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_wb_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for detached workbench lifecycle");
        return;
    }
    char sock[320], logp[320];
    snprintf(sock, sizeof(sock), "%s/wb.sock", tmp_dir);
    snprintf(logp, sizeof(logp), "%s/wb.log",  tmp_dir);

    char *start_argv[] = {
        "./bin/igni", "workbench", "examples/hello_app",
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(start_argv);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && sr.out &&
          strstr(sr.out, "\"ok\":true") != NULL &&
          strstr(sr.out, "\"detached\":true") != NULL &&
          strstr(sr.out, sock) != NULL &&
          strstr(sr.out, logp) != NULL &&
          pid > 1,
          "igni workbench examples/hello_app --detach --headless --json exits 0 with valid JSON pid/sock/log");
    if (sr.rc != 0 || pid <= 1) {
        fprintf(stderr, "detach start output (rc=%d):\n%s\n", sr.rc, sr.out ? sr.out : "");
    }
    proc_free(&sr);

    if (pid > 1) {
        CHECK(kill((pid_t)pid, 0) == 0, "detached workbench daemon PID is alive after parent exits");
        CHECK(access(sock, F_OK) == 0, "detached workbench UNIX ctl socket exists immediately");
        CHECK(access(logp, F_OK) == 0, "detached workbench log file created");

        char *st_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_argv);
        CHECK(st.rc == 0 && st.out &&
              strstr(st.out, "\"ok\":true") != NULL &&
              strstr(st.out, "\"has_error\":false") != NULL &&
              strstr(st.out, "\"reload_gen\":1") != NULL,
              "igni ctl workbench-status succeeds immediately on detached workbench");
        proc_free(&st);

        char *au_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "assert-audit", NULL };
        proc_res_t au = run_exec(au_argv);
        CHECK(au.rc == 0 && au.out && strstr(au.out, "\"ok\":true") != NULL,
              "igni ctl assert-audit passes on detached hello_app workbench");
        proc_free(&au);

        char *rl_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
        proc_res_t rl = run_exec(rl_argv);
        CHECK(rl.rc == 0 && rl.out &&
              strstr(rl.out, "\"ok\":true") != NULL &&
              strstr(rl.out, "\"reload_gen\":2") != NULL,
              "igni ctl reload rebuilds & hot-reloads detached workbench to gen #2");
        proc_free(&rl);

        char *qt_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qt = run_exec(qt_argv);
        CHECK(qt.rc == 0 && qt.out && strstr(qt.out, "\"ok\":true") != NULL,
              "igni ctl quit returns ok:true on detached workbench");
        proc_free(&qt);

        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone, "detached workbench exits cleanly on igni ctl quit (0 orphan processes)");
        CHECK(wait_file_gone(sock, 1000), "detached workbench unlinks ctl socket file on quit");
    }

    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 2. Stale Socket & Live Instance Replacement ==================== */

static void test_workbench_detach_replace_and_stale(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_rep_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for stale/replace test");
        return;
    }
    char sock[320], logp[320];
    snprintf(sock, sizeof(sock), "%s/wb.sock", tmp_dir);
    snprintf(logp, sizeof(logp), "%s/wb.log",  tmp_dir);

    /* Create a stale UNIX domain socket file (bound then closed with no listener) */
    int sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd >= 0) {
        struct sockaddr_un addr;
        memset(&addr, 0, sizeof(addr));
        addr.sun_family = AF_UNIX;
        snprintf(addr.sun_path, sizeof(addr.sun_path), "%.107s", sock);
        (void)bind(sfd, (struct sockaddr *)&addr, sizeof(addr));
        close(sfd);
    }
    CHECK(access(sock, F_OK) == 0, "stale socket file created for replacement test");

    /* Launch #1 over stale socket */
    char *argv1[] = {
        "./bin/igni", "workbench", "examples/hello_app",
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t r1 = run_exec(argv1);
    long pid1 = parse_json_pid(r1.out);
    CHECK(r1.rc == 0 && pid1 > 1,
          "igni workbench --detach cleans up stale socket file and starts instance #1");
    proc_free(&r1);

    /* Launch #2 over LIVE instance #1 on the same --ctl-sock */
    proc_res_t r2 = run_exec(argv1);
    long pid2 = parse_json_pid(r2.out);
    CHECK(r2.rc == 0 && pid2 > 1 && pid2 != pid1,
          "igni workbench --detach cleanly replaces live older workbench on same --ctl-sock");
    proc_free(&r2);

    if (pid1 > 1) {
        bool old_gone = wait_pid_gone((pid_t)pid1, 2000);
        if (!old_gone) (void)kill((pid_t)pid1, SIGKILL);
        CHECK(old_gone, "older detached workbench instance exited cleanly upon replacement");
    }
    if (pid2 > 1) {
        char *st_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_argv);
        CHECK(st.rc == 0 && st.out && strstr(st.out, "\"ok\":true") != NULL,
              "replacement detached workbench responds to workbench-status");
        proc_free(&st);

        char *qt_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qt = run_exec(qt_argv);
        proc_free(&qt);
        bool g2 = wait_pid_gone((pid_t)pid2, 3000);
        if (!g2) (void)kill((pid_t)pid2, SIGKILL);
        CHECK(g2 && wait_file_gone(sock, 1000),
              "replacement detached workbench exits cleanly and unlinks socket on quit");
    }

    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 3. Synchronous Compile Failure on Broken .c ==================== */

static void test_workbench_detach_broken_c(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_bad_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for broken .c test");
        return;
    }
    char bad_c[320], sock[320], logp[320];
    snprintf(bad_c, sizeof(bad_c), "%s/broken.c", tmp_dir);
    snprintf(sock,  sizeof(sock),  "%s/wb.sock",  tmp_dir);
    snprintf(logp,  sizeof(logp),  "%s/wb.log",   tmp_dir);

    CHECK(write_text_file(bad_c,
                          "#include <igni/igni.h>\n"
                          "int main(void) { THIS_IS_A_DELIBERATE_SYNTAX_ERROR }\n"),
          "wrote deliberately broken .c file");

    char *bad_argv[] = {
        "./bin/igni", "workbench", bad_c,
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t br = run_exec(bad_argv);
    CHECK(br.rc != 0 && br.out &&
          strstr(br.out, "\"ok\":false") != NULL &&
          strstr(br.out, "\"detached\":false") != NULL &&
          strstr(br.out, "\"error\":") != NULL,
          "igni workbench --detach on broken .c fails synchronously with non-zero rc & JSON error");
    CHECK(access(sock, F_OK) != 0,
          "broken .c --detach leaves zero background socket or daemon behind");
    proc_free(&br);

    unlink(bad_c);
    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 4. Detached Standalone Shader Mode ==================== */

static void test_workbench_detach_shader(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_sh_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for detached shader test");
        return;
    }
    char frag[320], sock[320], logp[320];
    snprintf(frag, sizeof(frag), "%s/demo.frag", tmp_dir);
    snprintf(sock, sizeof(sock), "%s/wb.sock",   tmp_dir);
    snprintf(logp, sizeof(logp), "%s/wb.log",    tmp_dir);

    char *init_argv[] = { "./bin/igni", "shader", "init", frag, NULL };
    proc_res_t ir = run_exec(init_argv);
    CHECK(ir.rc == 0 && access(frag, R_OK) == 0, "igni shader init created starter .frag");
    proc_free(&ir);

    char *sh_argv[] = {
        "./bin/igni", "workbench", "--shader", frag,
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(sh_argv);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && pid > 1 && sr.out && strstr(sr.out, "\"detached\":true") != NULL,
          "igni workbench --shader --detach --headless starts cleanly");
    proc_free(&sr);

    if (pid > 1) {
        char *st_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_argv);
        CHECK(st.rc == 0 && st.out &&
              strstr(st.out, "\"ok\":true") != NULL &&
              strstr(st.out, "\"has_error\":false") != NULL,
              "detached --shader workbench responds cleanly to workbench-status");
        proc_free(&st);

        char *qt_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qt = run_exec(qt_argv);
        proc_free(&qt);
        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone && wait_file_gone(sock, 1000),
              "detached --shader workbench exits cleanly and unlinks socket on quit");
    }

    unlink(frag);
    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 4b. Detached Native Module Dir (examples/workbench_demo) ==================== */

static void test_workbench_detach_mod_dir(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_mod_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for workbench_demo test");
        return;
    }
    char sock[320], logp[320];
    snprintf(sock, sizeof(sock), "%s/wb.sock", tmp_dir);
    snprintf(logp, sizeof(logp), "%s/wb.log",  tmp_dir);

    char *argv[] = {
        "./bin/igni", "workbench", "examples/workbench_demo",
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(argv);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && pid > 1 && sr.out && strstr(sr.out, "\"detached\":true") != NULL,
          "igni workbench examples/workbench_demo --detach --headless starts cleanly");
    proc_free(&sr);

    if (pid > 1) {
        char *st_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_argv);
        CHECK(st.rc == 0 && st.out &&
              strstr(st.out, "\"has_error\":false") != NULL &&
              strstr(st.out, "Hot-Reload Demo") != NULL,
              "detached examples/workbench_demo reports Hot-Reload Demo title with has_error:false");
        proc_free(&st);

        char *qt_argv[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qt = run_exec(qt_argv);
        proc_free(&qt);
        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone && wait_file_gone(sock, 1000),
              "detached examples/workbench_demo exits cleanly and unlinks socket on quit");
    }

    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 4c. Foreign UNIX Socket Protection ==================== */

static pid_t spawn_foreign_unix_listener(const char *sock_path, bool spoof_wb_json) {
    int lfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (lfd < 0) return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%.107s", sock_path);
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(lfd, 8) != 0) {
        close(lfd);
        return -1;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(lfd);
        return -1;
    }
    if (pid == 0) {
        for (;;) {
            int cfd = accept(lfd, NULL, NULL);
            if (cfd < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (spoof_wb_json) {
                char req[128];
                ssize_t nr = read(cfd, req, sizeof(req));
                (void)nr;
                static const char k_spoof[] = "{\"ok\":true,\"reload_gen\":1}\n";
                ssize_t nw = write(cfd, k_spoof, sizeof(k_spoof) - 1u);
                (void)nw;
            } else {
                sleep_ms(50);
            }
            close(cfd);
        }
        close(lfd);
        _exit(0);
    }
    close(lfd);
    return pid;
}

static void stop_child_pid(pid_t pid) {
    if (pid <= 1) return;
    (void)kill(pid, SIGTERM);
    for (int i = 0; i < 40; i++) {
        if (waitpid(pid, NULL, WNOHANG) == pid) return;
        sleep_ms(15);
    }
    (void)kill(pid, SIGKILL);
    while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
}

static bool can_connect_unix_sock(const char *sock_path) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%.107s", sock_path);
    bool ok = (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    close(fd);
    return ok;
}

static void test_workbench_detach_refuses_foreign_socket(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_for_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for foreign socket protection test");
        return;
    }
    char sock1[320], sock2[320], logp[320];
    snprintf(sock1, sizeof(sock1), "%s/foreign.sock", tmp_dir);
    snprintf(sock2, sizeof(sock2), "%s/spoof.sock",   tmp_dir);
    snprintf(logp,  sizeof(logp),  "%s/wb.log",       tmp_dir);

    /* Case A: live non-workbench listener (e.g., compositor / tmux / ssh-agent) */
    pid_t fpid = spawn_foreign_unix_listener(sock1, false);
    CHECK(fpid > 1, "spawned live foreign UNIX socket listener");
    if (fpid > 1) {
        char *argv[] = {
            "./bin/igni", "workbench", "examples/hello_app",
            "--detach", "--headless", "--ctl-sock", sock1, "--log", logp, "--json", NULL
        };
        proc_res_t r = run_exec(argv);
        struct stat st;
        CHECK(r.rc != 0 && r.out && strstr(r.out, "\"ok\":false") != NULL,
              "igni workbench --detach refuses live foreign UNIX socket with non-zero error");
        CHECK(kill(fpid, 0) == 0,
              "foreign UNIX socket listener PID remains alive (never signaled)");
        CHECK(lstat(sock1, &st) == 0 && S_ISSOCK(st.st_mode) && can_connect_unix_sock(sock1),
              "foreign UNIX socket file remains intact and accepting connections");
        proc_free(&r);
        stop_child_pid(fpid);
    }

    /* Case B: live foreign listener spoofing workbench JSON without igni workbench cmdline */
    pid_t spid = spawn_foreign_unix_listener(sock2, true);
    CHECK(spid > 1, "spawned spoofed-JSON foreign UNIX socket listener");
    if (spid > 1) {
        char *argv[] = {
            "./bin/igni", "workbench", "examples/hello_app",
            "--detach", "--headless", "--ctl-sock", sock2, "--log", logp, "--json", NULL
        };
        proc_res_t r = run_exec(argv);
        struct stat st;
        CHECK(r.rc != 0 && r.out && strstr(r.out, "\"ok\":false") != NULL,
              "igni workbench --detach refuses spoofed JSON listener failing /proc cmdline check");
        CHECK(kill(spid, 0) == 0,
              "spoofed foreign listener PID remains alive (never signaled)");
        CHECK(lstat(sock2, &st) == 0 && S_ISSOCK(st.st_mode) && can_connect_unix_sock(sock2),
              "spoofed foreign UNIX socket file remains intact");
        proc_free(&r);
        stop_child_pid(spid);
    }

    unlink(sock1);
    unlink(sock2);
    unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 4d. int main(void) + project shaders + struct { int main; } + multi-TU ==================== */

static void test_workbench_detach_main_void_shaders_and_struct_main(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_shapp_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for main(void) + shader app test");
        return;
    }
    char sh_dir[340], src_dir[340], bld_dir[340], bsh_dir[360];
    char frag[380], gen_h[400], main_c[380], helper_c[380], sock[360], logp[360];
    snprintf(sh_dir,   sizeof(sh_dir),   "%s/shaders",       tmp_dir);
    snprintf(src_dir,  sizeof(src_dir),  "%s/src",           tmp_dir);
    snprintf(bld_dir,  sizeof(bld_dir),  "%s/build",         tmp_dir);
    snprintf(bsh_dir,  sizeof(bsh_dir),  "%s/build/shaders", tmp_dir);
    snprintf(frag,     sizeof(frag),     "%s/demo.frag",     sh_dir);
    snprintf(gen_h,    sizeof(gen_h),    "%s/demo.h",        bsh_dir);
    snprintf(main_c,   sizeof(main_c),   "%s/main.c",        tmp_dir);
    snprintf(helper_c, sizeof(helper_c), "%s/helper.c",      src_dir);
    snprintf(sock,     sizeof(sock),     "%s/wb.sock",       tmp_dir);
    snprintf(logp,     sizeof(logp),     "%s/wb.log",        tmp_dir);
    mkdir(sh_dir, 0755);
    mkdir(src_dir, 0755);

    char *init_av[] = { "./bin/igni", "shader", "init", frag, NULL };
    proc_res_t ir = run_exec(init_av);
    CHECK(ir.rc == 0 && access(frag, R_OK) == 0, "created shaders/demo.frag via igni shader init");
    proc_free(&ir);

    write_text_file(helper_c,
                    "#include <igni/igni.h>\n"
                    "void app_mount_helper_badge(ig_ctx_t *ctx, int val) {\n"
                    "    (void)val;\n"
                    "    (void)ig_build_badge(ctx, &(ig_badge_t){ .text = \"Multi-TU Ready\", .tone = IG_TONE_ACCENT });\n"
                    "}\n");

    write_text_file(main_c,
                    "#include <igni/igni.h>\n"
                    "#include \"shaders/demo.h\"\n"
                    "typedef struct { int main; } app_cfg_t;\n"
                    "extern void app_mount_helper_badge(ig_ctx_t *ctx, int val);\n"
                    "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                    "    (void)ud;\n"
                    "    app_cfg_t cfg = { .main = 42 };\n"
                    "    ig_shader_desc_t sd = ig_shader_desc_demo(\"app.demo\");\n"
                    "    ig_shader_t sh = ig_shader_register(ctx, &sd);\n"
                    "    IG_MOUNT(ctx, ig_win_root(ctx, win)) {\n"
                    "        IG_BOX(&(ig_box_t){\n"
                    "            .fill = true, .dir = IG_DIR_COL, .gap = ig_rem(0.75f),\n"
                    "                        .pad = ig_pad_rem(1.0f), .scroll_y = true, .auto_gutter = true,\n"
                    "            .bg_tok = IG_TOK_SURFACE_BASE,\n"
                    "        }) {\n"
                    "            app_mount_helper_badge(ctx, cfg.main);\n"
                    "            IG_TEXT(\"Void Main Shader App\", &(ig_text_t){ .role = IG_TYPE_H3, .wrap = true });\n"
                    "            (void)IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){\n"
                    "                .shader = sh, .w = ig_pct(100.0f), .h = ig_rem(8.0f),\n"
                    "                .radius_rem = 0.5f, .a11y_label = \"Demo shader canvas\",\n"
                    "            });\n"
                    "        }\n"
                    "    }\n"
                    "}\n"
                    "int main(void) {\n"
                    "    app_cfg_t cfg = { .main = 1 };\n"
                    "    ig_app_desc_t desc = {\n"
                    "        .title     = \"Void Main Shader App\",\n"
                    "        .app_id    = \"void-main-shader-app\",\n"
                    "        .default_w = 640.0f,\n"
                    "        .default_h = 480.0f,\n"
                    "        .on_mount  = on_mount,\n"
                    "    };\n"
                    "    return cfg.main ? ig_app_run(&desc, 0, NULL) : 1;\n"
                    "}\n");

    char *start_av[] = {
        "./bin/igni", "workbench", tmp_dir,
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(start_av);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && pid > 1 && sr.out && strstr(sr.out, "\"detached\":true") != NULL,
          "igni workbench --detach builds & launches int main(void) + shaders/demo.frag + struct { int main; } + src/helper.c");
    if (sr.rc != 0 || pid <= 1) {
        fprintf(stderr, "shader app detach output (rc=%d):\n%s\n", sr.rc, sr.out ? sr.out : "");
    }
    proc_free(&sr);

    CHECK(access(gen_h, R_OK) == 0,
          "igni build --mod preserved real proj_dir and auto-compiled build/shaders/demo.h");

    if (pid > 1) {
        char *st_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_av);
        CHECK(st.rc == 0 && st.out &&
              strstr(st.out, "\"ok\":true") != NULL &&
              strstr(st.out, "\"has_error\":false") != NULL &&
              strstr(st.out, "Void Main Shader App") != NULL,
              "detached int main(void) + shader app reports Void Main Shader App with has_error:false");
        proc_free(&st);

        char *au_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "assert-audit", NULL };
        proc_res_t au = run_exec(au_av);
        CHECK(au.rc == 0 && au.out && strstr(au.out, "\"ok\":true") != NULL,
              "igni ctl assert-audit passes on detached int main(void) + shader app");
        proc_free(&au);

        char *qt_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
        proc_res_t qt = run_exec(qt_av);
        proc_free(&qt);
        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone && wait_file_gone(sock, 1000),
              "detached int main(void) + shader app exits cleanly and unlinks socket on quit");
    }

    unlink(gen_h); rmdir(bsh_dir); rmdir(bld_dir);
    unlink(frag); rmdir(sh_dir);
    unlink(helper_c); rmdir(src_dir);
    unlink(main_c); unlink(sock); unlink(logp);
    rmdir(tmp_dir);
}

/* ==================== 5. SHADER_UBO_DRIFT Positive & Negative Gate ==================== */

static const char *const k_valid_shader_h =
    "/*\n"
    " * Fixed 512-byte (32 x vec4, std140) uniform block:\n"
    " *   0: u_rect_px      (x, y, w, h)\n"
    " *   1: u_clip_rect    (x0, y0, x1, y1)\n"
    " *   2: u_clip_radii   (tl, tr, br, bl)\n"
    " *   3: u_radii        (tl, tr, br, bl)\n"
    " *   4: u_time_dpi     (t, dt, dpi, dark)\n"
    " *   5: u_flags        (opacity, reduced, px, py)\n"
    " *   6: u_theme_bg     (sRGB)\n"
    " *   7: u_theme_accent (sRGB)\n"
    " *   8..31: u_params[0..23]\n"
    " */\n"
    "#define IG_SHADER_STD_VEC4S   8u\n"
    "#define IG_SHADER_PARAM_VEC4S 24u\n"
    "#define IG_SHADER_UBO_VEC4S   (IG_SHADER_STD_VEC4S + IG_SHADER_PARAM_VEC4S)\n"
    "#define IG_SHADER_UBO_BYTES   (IG_SHADER_UBO_VEC4S * 16u)\n";

static const char *const k_valid_skill_md =
    "## 2. Portable GLSL 450 Fragment Subset Contract\n"
    "All Igni custom shaders share one locked **512-byte (`std140`) uniform block**:\n"
    "- **Uniform Block (`IgShaderUbo`, `set = 0, binding = 0` — exact 512 B layout):**\n"
    "  - `vec4 u_rect_px`\n"
    "  - `vec4 u_clip_rect`\n"
    "  - `vec4 u_clip_radii`\n"
    "  - `vec4 u_radii`\n"
    "  - `vec4 u_time_dpi`\n"
    "  - `vec4 u_flags`\n"
    "  - `vec4 u_theme_bg`\n"
    "  - `vec4 u_theme_accent`\n"
    "  - `vec4 u_params[24]`\n"
    "- **Optional Bound GPU Textures (`set = 0, binding = 1` & `binding = 2`):**\n"
    "  - `layout(set = 0, binding = 1) uniform sampler2D u_image;` via `ig_shader_canvas_set_image()`\n"
    "  - `layout(set = 0, binding = 2) uniform sampler2D u_image_b;` via `ig_shader_canvas_set_image_b()`\n";

static void test_shader_ubo_drift_gate(void) {
    /* 1. Positive check on the real repository root: 0 SHADER_UBO_DRIFT */
    char *repo_argv[] = { "./bin/check_sdk_drift", "--json", NULL };
    proc_res_t rr = run_exec(repo_argv);
    CHECK(rr.out != NULL && strstr(rr.out, "SHADER_UBO_DRIFT") == NULL,
          "real repo has 0 SHADER_UBO_DRIFT findings in check_sdk_drift");
    if (rr.out && strstr(rr.out, "SHADER_UBO_DRIFT") != NULL) {
        fprintf(stderr, "unexpected SHADER_UBO_DRIFT on real repo:\n%s\n", rr.out);
    }
    proc_free(&rr);

    /* Create isolated temp root for controlled positive + negative drift cases */
    char tmp_root[] = "/tmp/ig_v5_m4_ubo_XXXXXX";
    if (!mkdtemp(tmp_root)) {
        CHECK(false, "mkdtemp for SHADER_UBO_DRIFT tests");
        return;
    }
    char d_inc[320], d_igni[340], d_core[360], d_sk[320], d_shsk[360], d_src[320], d_sc[360], d_tools[320];
    char p_hdr[400], p_skill[400], p_tr[400], p_shcli[400];
    snprintf(d_inc,   sizeof(d_inc),   "%s/include", tmp_root);
    snprintf(d_igni,  sizeof(d_igni),  "%s/include/igni", tmp_root);
    snprintf(d_core,  sizeof(d_core),  "%s/include/igni/core", tmp_root);
    snprintf(d_sk,    sizeof(d_sk),    "%s/skills", tmp_root);
    snprintf(d_shsk,  sizeof(d_shsk),  "%s/skills/igni-shaders", tmp_root);
    snprintf(d_src,   sizeof(d_src),   "%s/src", tmp_root);
    snprintf(d_sc,    sizeof(d_sc),    "%s/src/core", tmp_root);
    snprintf(d_tools, sizeof(d_tools), "%s/tools", tmp_root);
    snprintf(p_hdr,   sizeof(p_hdr),   "%s/ig_shader.h", d_core);
    snprintf(p_skill, sizeof(p_skill), "%s/SKILL.md", d_shsk);
    snprintf(p_tr,    sizeof(p_tr),    "%s/ig_shader_transpile.c", d_sc);
    snprintf(p_shcli, sizeof(p_shcli), "%s/igni_shader.c", d_tools);

    mkdir(d_inc, 0755); mkdir(d_igni, 0755); mkdir(d_core, 0755);
    mkdir(d_sk,  0755); mkdir(d_shsk, 0755);
    mkdir(d_src, 0755); mkdir(d_sc,   0755);
    mkdir(d_tools, 0755);

    char *doc_argv[] = { "./bin/check_sdk_drift", "--root", tmp_root, "--json", NULL };

    /* 2. Synthetic clean positive fixture: 0 SHADER_UBO_DRIFT */
    write_text_file(p_hdr, k_valid_shader_h);
    write_text_file(p_skill, k_valid_skill_md);
    proc_res_t pos = run_exec(doc_argv);
    CHECK(pos.out != NULL && strstr(pos.out, "SHADER_UBO_DRIFT") == NULL,
          "matching ig_shader.h + SKILL.md produces 0 SHADER_UBO_DRIFT");
    proc_free(&pos);

    /* 3. Negative case A: drifted field name in SKILL.md (`u_flags` -> `u_mouse`) */
    char drifted_field[2048];
    snprintf(drifted_field, sizeof(drifted_field), "%s", k_valid_skill_md);
    char *fpos = strstr(drifted_field, "u_flags");
    if (fpos) memcpy(fpos, "u_mouse", 7u);
    write_text_file(p_skill, drifted_field);
    proc_res_t neg_f = run_exec(doc_argv);
    CHECK(neg_f.rc != 0 && neg_f.out &&
          strstr(neg_f.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_f.out, "u_mouse") != NULL &&
          strstr(neg_f.out, "u_flags") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT on SKILL.md field rename (u_mouse vs u_flags)");
    proc_free(&neg_f);

    /* 4. Negative case B: drifted byte size in SKILL.md (`512-byte` -> `256-byte`) */
    char drifted_sz[2048];
    snprintf(drifted_sz, sizeof(drifted_sz), "%s", k_valid_skill_md);
    char *spos = strstr(drifted_sz, "512-byte");
    if (spos) memcpy(spos, "256-byte", 8u);
    write_text_file(p_skill, drifted_sz);
    proc_res_t neg_s = run_exec(doc_argv);
    CHECK(neg_s.rc != 0 && neg_s.out &&
          strstr(neg_s.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_s.out, "256-byte") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT on SKILL.md byte-size drift (256 vs 512)");
    proc_free(&neg_s);

    /* 5. Negative case C: missing u_image_b dual-sampler doc in SKILL.md */
    char missing_b[2048];
    snprintf(missing_b, sizeof(missing_b), "%s", k_valid_skill_md);
    char *bpos = strstr(missing_b, "binding = 2");
    if (bpos) *bpos = '\0';
    write_text_file(p_skill, missing_b);
    proc_res_t neg_b = run_exec(doc_argv);
    CHECK(neg_b.rc != 0 && neg_b.out &&
          strstr(neg_b.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_b.out, "u_image_b") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT when u_image_b dual-sampler doc is missing");
    proc_free(&neg_b);

    /* 6. Negative case D: transpiler k_ubo_fields drifts from ig_shader.h */
    write_text_file(p_skill, k_valid_skill_md);
    write_text_file(p_tr,
                    "static const char *const k_ubo_fields[9] = {\n"
                    "  \"u_rect_px\", \"u_clip_rect\", \"u_clip_radii\", \"u_radii\",\n"
                    "  \"u_time_dpi\", \"u_mouse\", \"u_theme_bg\", \"u_theme_accent\", \"u_params\"\n"
                    "};\n"
                    "static const char *const k_ubo_names[9] = {\n"
                    "  \"u_rect_px\", \"u_clip_rect\", \"u_clip_radii\", \"u_radii\",\n"
                    "  \"u_time_dpi\", \"u_flags\", \"u_theme_bg\", \"u_theme_accent\", \"u_params\"\n"
                    "};\n"
                    "const char *s1 = \"u_image\"; const char *s2 = \"u_image_b\";\n");
    proc_res_t neg_t = run_exec(doc_argv);
    CHECK(neg_t.rc != 0 && neg_t.out &&
          strstr(neg_t.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_t.out, "ig_shader_transpile.c") != NULL &&
          strstr(neg_t.out, "k_ubo_fields") != NULL &&
          strstr(neg_t.out, "u_mouse") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT when transpiler k_ubo_fields drifts");
    proc_free(&neg_t);

    /* 6b. Negative case F: transpiler k_ubo_names drifts from ig_shader.h */
    write_text_file(p_tr,
                    "static const char *const k_ubo_fields[9] = {\n"
                    "  \"u_rect_px\", \"u_clip_rect\", \"u_clip_radii\", \"u_radii\",\n"
                    "  \"u_time_dpi\", \"u_flags\", \"u_theme_bg\", \"u_theme_accent\", \"u_params\"\n"
                    "};\n"
                    "static const char *const k_ubo_names[9] = {\n"
                    "  \"u_rect_px\", \"u_clip_rect\", \"u_clip_radii\", \"u_radii\",\n"
                    "  \"u_time_dpi\", \"u_drifted_sema\", \"u_theme_bg\", \"u_theme_accent\", \"u_params\"\n"
                    "};\n"
                    "const char *s1 = \"u_image\"; const char *s2 = \"u_image_b\";\n");
    proc_res_t neg_tn = run_exec(doc_argv);
    CHECK(neg_tn.rc != 0 && neg_tn.out &&
          strstr(neg_tn.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_tn.out, "ig_shader_transpile.c") != NULL &&
          strstr(neg_tn.out, "k_ubo_names") != NULL &&
          strstr(neg_tn.out, "u_drifted_sema") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT when transpiler k_ubo_names drifts");
    proc_free(&neg_tn);

    /* 6c. Negative case G: igni_shader.c uniform IgShaderUbo { missing closing }; */
    unlink(p_tr);
    write_text_file(p_shcli, "const char *k = \"uniform IgShaderUbo { vec4 u_rect_px; \";\n");
    proc_res_t neg_unclosed = run_exec(doc_argv);
    CHECK(neg_unclosed.rc != 0 && neg_unclosed.out &&
          strstr(neg_unclosed.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_unclosed.out, "tools/igni_shader.c") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT when uniform IgShaderUbo lacks closing };");
    proc_free(&neg_unclosed);
    unlink(p_shcli);

    /* 7. Negative case E: ig_shader.h breaks locked 512-byte contract */
    write_text_file(p_hdr,
                    "#define IG_SHADER_STD_VEC4S   8u\n"
                    "#define IG_SHADER_PARAM_VEC4S 16u\n"
                    "#define IG_SHADER_UBO_VEC4S   (IG_SHADER_STD_VEC4S + IG_SHADER_PARAM_VEC4S)\n"
                    "#define IG_SHADER_UBO_BYTES   (IG_SHADER_UBO_VEC4S * 16u)\n");
    proc_res_t neg_h = run_exec(doc_argv);
    CHECK(neg_h.rc != 0 && neg_h.out &&
          strstr(neg_h.out, "\"kind\":\"SHADER_UBO_DRIFT\"") != NULL &&
          strstr(neg_h.out, "512-byte") != NULL,
          "igni doctor --check-drift flags SHADER_UBO_DRIFT when ig_shader.h breaks 512-byte contract");
    proc_free(&neg_h);

    unlink(p_shcli);
    unlink(p_tr);
    unlink(p_skill);
    unlink(p_hdr);
    rmdir(d_tools);
    rmdir(d_sc); rmdir(d_src);
    rmdir(d_shsk); rmdir(d_sk);
    rmdir(d_core); rmdir(d_igni); rmdir(d_inc);
    rmdir(tmp_root);
}

int main(void) {
    test_workbench_detach_lifecycle();
    test_workbench_detach_replace_and_stale();
    test_workbench_detach_broken_c();
    test_workbench_detach_shader();
    test_workbench_detach_mod_dir();
    test_workbench_detach_refuses_foreign_socket();
    test_workbench_detach_main_void_shaders_and_struct_main();
    test_shader_ubo_drift_gate();

    printf("test_v5_m4_wb: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
