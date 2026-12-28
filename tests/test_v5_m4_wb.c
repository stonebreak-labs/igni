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
#include <dirent.h>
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
        if (getenv("IG_TEST_WB_ASAN") && !strcmp(argv[0], "./bin/igni")) execv("./bin/igni-asan", argv);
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

/* ==================== 4e. Bulletproof Reload Torture (state_scope, ig_resource_t, Palette, Hints, --bare, Errors) ==================== */

static void write_torture_mod(const char *path, int variant, bool extra_state_field, bool syntax_err) {
    char src[8192];
    if (syntax_err) {
        snprintf(src, sizeof(src),
                 "#include <igni/igni.h>\n"
                 "THIS_IS_A_BROKEN_MID_SESSION_EDIT\n");
        write_text_file(path, src);
        return;
    }
    snprintf(src, sizeof(src),
        "#include <igni/short.h>\n"
        "#include <stdio.h>\n"
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "#include <unistd.h>\n"
        "#include <sys/socket.h>\n"
        "#include <sys/un.h>\n"
        "#include <igni/backends/ig_image_load.h>\n"
        "static void t_image(ig_ctx_t *ctx,ig_image_t img,uint32_t w,uint32_t h,bool ok,void *ud){\n"
        "    (void)ctx;(void)img;(void)w;(void)h;(void)ok;(void)ud;\n"
        "}\n"
        "typedef struct {\n"
        "    ig_resource_t *res;\n"
        "    ig_sig_t       hits;\n"
        "    ig_doc_t       doc;\n"
        "    int            fetches;\n"
        "    int            unmounts;\n"
        "    int            destroys;\n"
        "    ig_win_t       win;\n"
        "    int            tick_armed;\n"
        "    int            route_armed;\n"
        "    int            async_hits;\n"
        "%s"
        "} torture_state_t;\n"
        "\n"
        "static void t_free_str(void *p, void *ud) { (void)ud; free(p); }\n"
        "static bool t_is_empty(const void *p, void *ud) { (void)ud; const char *s = (const char *)p; return !s || !s[0]; }\n"
        "static void t_fetch(ig_ctx_t *ctx, ig_res_req_t req, void *ud) {\n"
        "    (void)ctx;\n"
        "    torture_state_t *st = (torture_state_t *)ud;\n"
        "    st->fetches++;\n"
        "    char *msg = (char *)malloc(64u);\n"
        "    if (msg) snprintf(msg, 64u, \"ResData v%d fetch=%%d\", st->fetches);\n"
        "    ig_resource_resolve(req, msg, t_free_str, NULL);\n"
        "}\n"
        "static void t_mount_ready(ig_ctx_t *ctx, void *data, void *ud) {\n"
        "    (void)ud;\n"
        "    const char *s = (const char *)data;\n"
        "    VIEW(ctx) {\n"
        "        TEXT(s ? s : \"(null)\", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY);\n"
        "    }\n"
        "}\n"
        "static void t_on_refetch(ig_ev_t *ev, void *ud) {\n"
        "    torture_state_t *st = (torture_state_t *)ud;\n"
        "    if (st && st->res) ig_resource_refetch(ev->ctx, st->res);\n"
        "}\n"
        "static void t_pal_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {\n"
        "    (void)id;\n"
        "    torture_state_t *st = (torture_state_t *)ud;\n"
        "    if (st && ig_sig_is_alive(ctx, st->hits)) {\n"
        "        ig_sig_set_i32(ctx, st->hits, ig_sig_get_i32(ctx, st->hits) + 1);\n"
        "    }\n"
        "}\n"
        "static void t_on_init(ig_ctx_t *ctx, void *raw) {\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    st->hits = ig_sig_i32(ctx, 0);\n"
        "    st->doc  = ig_doc_create(ctx, \"persisted\");\n"
        "    st->res  = ig_resource_create(ctx, &(const ig_resource_desc_t){\n"
        "        .fetch     = t_fetch,\n"
        "        .free_data = t_free_str,\n"
        "        .is_empty  = t_is_empty,\n"
        "        .ud        = st,\n"
        "    });\n"
        "}\n"
        "static void t_on_unmount(ig_ctx_t *ctx, void *raw) {\n"
        "    (void)ctx;\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    if (st) st->unmounts++;\n"
        "    (void)ig_resource_refetch(ctx,st->res);\n"
        "}\n"
        "static void t_on_destroy(ig_ctx_t *ctx, void *raw) {\n"
        "    (void)ctx;\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    if (st) st->destroys++;\n"
        "}\n"
        "static void t_tick_timer_cb(ig_ctx_t *ctx, void *ud) {\n"
        "    torture_state_t *st = (torture_state_t *)ud;\n"
        "    if (st && ig_sig_is_alive(ctx, st->hits)) {\n"
        "        ig_sig_set_i32(ctx, st->hits, ig_sig_get_i32(ctx, st->hits) + 1);\n"
        "    }\n"
        "}\n"
        "static void t_route_key_cb(ig_ev_t *ev, void *ud) { (void)ev; (void)ud; }\n"
        "static void t_async_cb(ig_ctx_t *ctx, void *payload, void *ud) {\n"
        "    (void)ctx; (void)payload;\n"
        "    torture_state_t *st = (torture_state_t *)ud;\n"
        "    if (st) st->async_hits++;\n"
        "}\n"
        "static bool t_on_tick(ig_ctx_t *ctx, float dt_sec, void *raw) {\n"
        "    (void)dt_sec;\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    if (st && !st->tick_armed) {\n"
        "        st->tick_armed = 1;\n"
        "        (void)ig_timer_every(ctx, 25u, t_tick_timer_cb, st);\n"
        "    }\n"
        "    return false;\n"
        "}\n"
        "static void t_on_route(ig_ctx_t *ctx, const char *hash, void *raw) {\n"
        "    if (hash && strstr(hash,\"fault-stall\")) sleep(3);\n"
        "    if (hash && strstr(hash,\"fault-exit\")) _exit(17);\n"
        "    if (hash && strstr(hash,\"fault-display\")) {\n"
        "        for(int fd=3;fd<256;++fd) { struct sockaddr_un a={0}; socklen_t n=sizeof(a);\n"
        "            if (!getpeername(fd,(struct sockaddr*)&a,&n) && a.sun_family==AF_UNIX &&\n"
        "                strstr(a.sun_path,getenv(\"WAYLAND_DISPLAY\"))) shutdown(fd,SHUT_RDWR); }\n"
        "    }\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    if (st && !st->route_armed) {\n"
        "        st->route_armed = 1;\n"
        "        ig_node_t wr = ig_win_root(ctx, st->win);\n"
        "        if (ig_node_is_alive(ctx, wr)) ig_node_on(ctx, wr, IG_EV_KEY_DOWN, false, t_route_key_cb, st);\n"
        "    }\n"
        "}\n"
        "static void t_on_mount(ig_ctx_t *ctx, ig_node_t root, void *raw) {\n"
        "    torture_state_t *st = (torture_state_t *)raw;\n"
        "    ig_win_t win = ig_node_window(ctx, root);\n"
        "    st->win = win;\n"
        "    (void)ig_image_load_url_async(ctx,\"/dev/null\",0,t_image,st);\n"
        "    ig_palette_t *pal = ig_win_palette(ctx, win);\n"
        "    if (pal) {\n"
        "        ig_palette_clear_cmds(pal);\n"
        "        ig_palette_add_cmd(pal, 1u, \"Torture\", \"Bump Hits\", \"\", t_pal_cmd, st);\n"
        "    }\n"
        "    (void)ig_win_hints(ctx, win);\n"
        "    ig_toast_mgr_t *tm = ig_win_toasts(ctx, win);\n"
        "    if (tm) ig_toast_push(tm, \"Reload Ready\", IG_TONE_ACCENT, 2000u);\n"
        "    (void)ig_async_post(ctx, t_async_cb, st, st);\n"
        "    ig_pointer_capture(ctx, root);\n"
        "    MOUNT(ctx, root) {\n"
        "        BOX(.fill = true, .dir = IG_DIR_COL, .gap = rem(0.6f), .pad = pad_rem(1.0f), .bg_tok = IG_TOK_SURFACE_BASE) {\n"
        "            TEXT(\"Torture Variant %d\", .role = IG_TYPE_H3);\n"
        "            BUTTON(.label = \"Refetch\", .variant = IG_BTN_SOLID, .on_click = t_on_refetch, .ud = st);\n"
        "            RESOURCE_VIEW(.resource = st->res, .mount_ready = t_mount_ready, .ud = st);\n"
        "        }\n"
        "    }\n"
        "}\n"
        "IG_WORKBENCH_EXPORT const ig_workbench_module_t *ig_workbench_entry(void) {\n"
        "    static const ig_workbench_module_t k_mod = {\n"
        "        .abi_version = IGNI_WORKBENCH_ABI_VERSION,\n"
        "        .state_size  = sizeof(torture_state_t),\n"
        "        .title       = \"Torture Module\",\n"
        "        .on_init     = t_on_init,\n"
        "        .on_mount    = t_on_mount,\n"
        "        .on_tick     = t_on_tick,\n"
        "        .on_route    = t_on_route,\n"
        "        .on_unmount  = t_on_unmount,\n"
        "        .on_destroy  = t_on_destroy,\n"
        "    };\n"
        "    return &k_mod;\n"
        "}\n",
        extra_state_field ? "    uint64_t       extra_pad[4];\n" : "",
        variant, variant);
    write_text_file(path, src);
}

static FILE *subscribe_events(const char *sock) {
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    snprintf(sa.sun_path, sizeof(sa.sun_path), "%.99s.events", sock);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct timeval tv = { .tv_sec = 6 };
    if (fd < 0) return NULL;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (connect(fd, (struct sockaddr *)&sa, sizeof(sa))) { close(fd); return NULL; }
    return fdopen(fd, "r");
}

static void test_workbench_monitor(void) {
    char dir[] = "/tmp/ig-observe-XXXXXX";
    if (!mkdtemp(dir)) { CHECK(false, "observer tempdir"); return; }
    char path[256], sock[96], logp[128], mod[128], line[65536], id[33] = "";
    snprintf(sock, sizeof(sock), "%s/ctl", dir);
    snprintf(logp, sizeof(logp), "%s/log", dir);
    snprintf(mod, sizeof(mod), "%s/mod.c", dir);
    write_torture_mod(mod, 1, false, false);
    const char *reason[] = {"signal", "killed", "unexpected_exit", "user_close", "compositor_disconnect"};
    for (int i = 0; i < 5; ++i) {
        if (i == 4 && !getenv("WAYLAND_DISPLAY")) continue;
        char *av[] = {"./bin/igni","workbench",mod,"--detach","--ctl-sock",sock,"--log",logp,"--json",
                      i == 4 ? "--live" : "--headless",NULL};
        proc_res_t r = run_exec(av);
        pid_t pid = (pid_t)parse_json_pid(r.out);
        CHECK(!r.rc && pid > 1, "isolated monitor worker ready");
        proc_free(&r);
        if (pid <= 1) break;
        FILE *events = subscribe_events(sock);
        CHECK(events && fgets(line, sizeof(line), events) && strstr(line, "\"reload_gen\":1"), "snapshot on attach");
        if (events) fclose(events);
        events = subscribe_events(sock);
        if (!events || !fgets(line, sizeof(line), events)) {
            CHECK(false, "reattach after lost subscriber"); kill(pid, SIGTERM); break;
        }
        char previous[33];
        memcpy(previous, id, sizeof(id));
        CHECK(sscanf(line, "{\"session\":\"%32[0-9a-f]\"", id) == 1 && strlen(id) == 32 &&
              strcmp(previous, id), "new unique session per launch");
        if (*previous) {
            char *resolve[] = {"./bin/igni","ctl","--sock",sock,"incident-resolve",previous,"monitor-regression",NULL};
            proc_res_t proof = run_exec(resolve);
            CHECK((proof.rc == 0) == (i != 4), "resolve only retained incidents after deliberate verification");
            proc_free(&proof);
        }
        if (i < 2) kill(pid, i ? SIGKILL : SIGABRT);
        else {
            char *run[] = {"./bin/igni","ctl","--sock",sock,"--cmd",i == 2 ? "route #fault-exit" :
                i == 3 ? "type PRIVATE; route #fault-stall; quit" : "route #fault-display",NULL};
            proc_res_t result = run_exec(run);
            proc_free(&result);
        }
        int stalls = 0, exits = 0;
        char match[128];
        snprintf(match, sizeof(match), "\"reason\":\"%s\"", reason[i]);
        while (fgets(line, sizeof(line), events)) {
            CHECK(!strstr(line, "PRIVATE"), "no raw text in history");
            if (strstr(line, "\"status\":\"stalled\"")) ++stalls;
            if (strstr(line, match)) ++exits;
        }
        fclose(events);
        CHECK(stalls == (i == 3) && exits == 1, reason[i]);
        CHECK(wait_pid_gone(pid, 500) && wait_file_gone(sock, 500), "worker reaped and no replacement");
        if (kill(pid, 0) == 0) kill(pid, SIGTERM);
        snprintf(path, sizeof(path), "%s.%s.incident.json", sock, id);
        struct stat st;
        CHECK(i == 3 ? access(path, F_OK) != 0 : !stat(path, &st) && (st.st_mode & 0777) == 0600,
              "private incident remains after socket loss, not after intentional close");
    }
}

static void test_workbench_reload_torture_and_bare(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_tor_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for workbench reload torture");
        return;
    }
    char mod_c[340], sock[340], status_p[380], logp[340];
    snprintf(mod_c,    sizeof(mod_c),    "%s/torture_mod.c", tmp_dir);
    snprintf(sock,     sizeof(sock),     "%s/wb.sock",       tmp_dir);
    snprintf(status_p, sizeof(status_p), "%s.status",        sock);
    snprintf(logp,     sizeof(logp),     "%s/wb.log",        tmp_dir);

    /* Run torture in BOTH standard Workbench mode and --bare mode */
    for (int mode = 0; mode < 2; mode++) {
        bool bare = (mode == 1);
        write_torture_mod(mod_c, 1, false, false);

        char *av_std[] = {
            "./bin/igni", "workbench", mod_c,
            "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
        };
        char *av_bare[] = {
            "./bin/igni", "workbench", mod_c, "--bare",
            "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
        };
        if (getenv("IG_TEST_WB_WAYLAND")) { av_std[4] = "--live"; av_bare[5] = "--live"; }
        proc_res_t sr = run_exec(bare ? av_bare : av_std);
        long pid = parse_json_pid(sr.out);
        CHECK(sr.rc == 0 && pid > 1 && sr.out && strstr(sr.out, "\"detached\":true") != NULL,
              bare ? "torture(--bare): detached workbench started" : "torture(std): detached workbench started");
        if (sr.rc != 0 || pid <= 1) {
            fprintf(stderr, "torture start fail (bare=%d): %s\n", bare, sr.out ? sr.out : "");
            proc_free(&sr);
            continue;
        }
        proc_free(&sr);

        /* 1. Verify initial on_init ig_resource_t rendered + open palette (Ctrl+K) BEFORE reload */
        {
            char *av[] = {
                "./bin/igni", "ctl", "--json", "--sock", sock,
                "--cmd", "assert-visible \"ResData v1 fetch=1\"; key Ctrl+k; wait 32", NULL
            };
            proc_res_t r = run_exec(av);
            CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL,
                  bare ? "torture(--bare): gen1 resource + open palette ok" : "torture(std): gen1 resource + open palette ok");
            proc_free(&r);
        }

        /* 2. Hot-reload 3x with SAME state_size while palette/timers/route-listeners are active */
        for (int gen = 2; gen <= 4; gen++) {
            write_torture_mod(mod_c, gen, false, false);
            char *rl_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
            proc_res_t rl = run_exec(rl_av);
            CHECK(rl.rc == 0 && rl.out && strstr(rl.out, "\"ok\":true") != NULL,
                  bare ? "torture(--bare): same-state_size reload survived" : "torture(std): same-state_size reload survived");
            proc_free(&rl);

            char *chk_av[] = {
                "./bin/igni", "ctl", "--json", "--sock", sock,
                "--cmd", "route #/step; wait 40; click-label \"Refetch\"; wait 32; key Ctrl+k; wait 16; key Escape; key f; wait 16; key Escape", NULL
            };
            proc_res_t ck = run_exec(chk_av);
            CHECK(ck.rc == 0 && ck.out && strstr(ck.out, "\"ok\":true") != NULL,
                  bare ? "torture(--bare): post-reload Refetch + Ctrl+K palette + f hints 0 crash"
                       : "torture(std): post-reload Refetch + Ctrl+K palette + f hints 0 crash");
            if (ck.rc != 0 && ck.out) fprintf(stderr, "torture post-reload fail (bare=%d, gen=%d): %s\n", bare, gen, ck.out);
            proc_free(&ck);
        }

        /* 2b. Repeated same-size reloads must keep descriptors & mappings bounded:
         * compare after warm-up (4 reloads) vs after 8 more so ASan's fixed shadow
         * overhead does not skew the absolute count. */
        {
            int fd_warm = 0, map_warm = 0, fd_after = 0, map_after = 0;
            for (int extra = 0; extra < 8; extra++) {
                char *rl_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
                proc_res_t rl = run_exec(rl_av);
                CHECK(rl.rc == 0 && rl.out && strstr(rl.out, "\"ok\":true") != NULL,
                      bare ? "torture(--bare): repeated unmount reload stays healthy"
                           : "torture(std): repeated unmount reload stays healthy");
                proc_free(&rl);
                if (extra == 3 || extra == 7) {
                    int fdc = 0, mapc = 0;
                    char fdp[64], mp[64];
                    snprintf(fdp, sizeof(fdp), "/proc/%ld/fd", pid);
                    DIR *dp = opendir(fdp);
                    if (dp) {
                        struct dirent *de;
                        while ((de = readdir(dp)) != NULL) if (de->d_name[0] != '.') fdc++;
                        closedir(dp);
                    }
                    snprintf(mp, sizeof(mp), "/proc/%ld/maps", pid);
                    FILE *mf = fopen(mp, "rb");
                    if (mf) {
                        char lb[512];
                        while (fgets(lb, sizeof(lb), mf)) mapc++;
                        fclose(mf);
                    }
                    if (extra == 3) { fd_warm = fdc; map_warm = mapc; }
                    else            { fd_after = fdc; map_after = mapc; }
                }
            }
            CHECK(kill((pid_t)pid, 0) == 0 && fd_warm > 0 && fd_after > 0 && fd_after <= fd_warm + 2,
                  bare ? "torture(--bare): descriptor count bounded after repeated reloads"
                       : "torture(std): descriptor count bounded after repeated reloads");
            CHECK(map_warm > 0 && map_after > 0 && map_after <= map_warm + 24,
                  bare ? "torture(--bare): mapping count bounded after repeated reloads"
                       : "torture(std): mapping count bounded after repeated reloads");
        }

        /* 3. Mid-session broken edit -> reload fails gracefully, workbench stays alive -> recover */
        write_torture_mod(mod_c, 4, false, true);
        {
            char *rl_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
            proc_res_t rl = run_exec(rl_av);
            CHECK(rl.rc != 0 && kill((pid_t)pid, 0) == 0,
                  bare ? "torture(--bare): broken edit fails reload cleanly without crashing workbench"
                       : "torture(std): broken edit fails reload cleanly without crashing workbench");
            proc_free(&rl);
        }

        /* 4. State-size change -> disposes state_scope + on_destroy + fresh on_init -> recovers */
        write_torture_mod(mod_c, 5, true, false);
        {
            char *rl_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
            proc_res_t rl = run_exec(rl_av);
            CHECK(rl.rc == 0 && rl.out && strstr(rl.out, "\"ok\":true") != NULL,
                  bare ? "torture(--bare): recovery + state_size change reload ok"
                       : "torture(std): recovery + state_size change reload ok");
            proc_free(&rl);

            char *av[] = {
                "./bin/igni", "ctl", "--json", "--sock", sock,
                "--cmd", "assert-visible \"ResData v5 fetch=1\"; click-label \"Refetch\"; wait 32; assert-visible \"ResData v5 fetch=2\"", NULL
            };
            proc_res_t ck = run_exec(av);
            CHECK(ck.rc == 0 && ck.out && strstr(ck.out, "\"ok\":true") != NULL,
                  bare ? "torture(--bare): fresh state_scope resource after state_size change works"
                       : "torture(std): fresh state_scope resource after state_size change works");
            if (ck.rc != 0 && ck.out) fprintf(stderr, "torture state_size fail (bare=%d): %s\n", bare, ck.out);
            proc_free(&ck);
        }

        /* 5. Clean exit (SIGTERM on std mode, ctl quit on --bare mode) & verify status file */
        if (!bare) {
            (void)kill((pid_t)pid, SIGTERM);
        } else {
            char *qt_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "quit", NULL };
            proc_res_t qt = run_exec(qt_av);
            proc_free(&qt);
        }
        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone && wait_file_gone(sock, 1000),
              bare ? "torture(--bare): clean quit + socket unlinked"
                   : "torture(std): clean SIGTERM exit + socket unlinked");

        FILE *sf = fopen(status_p, "rb");
        char sbuf[512] = "";
        if (sf) {
            size_t nr = fread(sbuf, 1u, sizeof(sbuf) - 1u, sf);
            sbuf[nr] = '\0';
            fclose(sf);
        }
        CHECK(strstr(sbuf, "status=exited") != NULL &&
              strstr(sbuf, bare ? "reason=user_close" : "reason=signal_stop") != NULL,
              bare ? "torture(--bare): status file records user_close"
                   : "torture(std): status file records signal_stop on SIGTERM");
        if (!strstr(sbuf, "status=exited") ||
            !strstr(sbuf, bare ? "reason=user_close" : "reason=signal_stop")) {
            fprintf(stderr, "torture exit status (bare=%d): %s\n", bare ? 1 : 0, sbuf);
            FILE *lf = fopen(logp, "rb");
            if (lf) {
                char lb[2048];
                size_t ln = fread(lb, 1u, sizeof(lb) - 1u, lf);
                lb[ln] = '\0';
                fprintf(stderr, "torture exit log:\n%s\n", lb);
                fclose(lf);
            }
        }
    }

    unlink(mod_c);
    unlink(sock);
    unlink(status_p);
    unlink(logp);
    rmdir(tmp_dir);
}

static void test_workbench_shutdown_during_build(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_sdb_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for shutdown-during-build test");
        return;
    }
    char mod_c[340], so_p[340], sock[340], logp[340], touch_c[340];
    snprintf(mod_c,   sizeof(mod_c),   "%s/mod.c",  tmp_dir);
    snprintf(so_p,    sizeof(so_p),    "%s/mod.so", tmp_dir);
    snprintf(sock,    sizeof(sock),    "%s/wb.sock", tmp_dir);
    snprintf(logp,    sizeof(logp),    "%s/wb.log",  tmp_dir);
    snprintf(touch_c, sizeof(touch_c), "%s/other.c", tmp_dir);
    write_torture_mod(mod_c, 1, false, false);
    write_text_file(touch_c, "int untouched;\n");

    char *bld[] = { "./bin/igni", "build", mod_c, "--mod", "--out", so_p, NULL };
    proc_res_t br = run_exec(bld);
    CHECK(br.rc == 0 && access(so_p, R_OK) == 0, "shutdown-during-build: fixture module compiled");
    proc_free(&br);

    char *av[] = {
        "./bin/igni", "workbench", "--module", so_p, "--watch", tmp_dir,
        "--build-cmd", "sh -c \"sleep 5\"",
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(av);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && pid > 1 && sr.out && strstr(sr.out, "\"detached\":true") != NULL,
          "shutdown-during-build: workbench ready");
    proc_free(&sr);

    if (pid > 1) {
        write_text_file(touch_c, "int touched_now = 1;\n");
        sleep_ms(120);
        char *st_av[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "workbench-status", NULL };
        proc_res_t st = run_exec(st_av);
        CHECK(st.rc == 0 && st.out && strstr(st.out, "\"ok\":true") != NULL,
              "shutdown-during-build: workbench responsive while background build runs");
        proc_free(&st);
        (void)kill((pid_t)pid, SIGTERM);
        bool gone = wait_pid_gone((pid_t)pid, 3000);
        if (!gone) (void)kill((pid_t)pid, SIGKILL);
        CHECK(gone && wait_file_gone(sock, 1000),
              "shutdown-during-build: SIGTERM during build exits cleanly and unlinks socket");
    }

    unlink(mod_c);
    unlink(so_p);
    unlink(touch_c);
    unlink(sock);
    unlink(logp);
    rmdir(tmp_dir);
}

static void test_workbench_scoped_palette_and_clean_quit(void) {
    char tmp_dir[] = "/tmp/ig_v5_m4_spal_XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        CHECK(false, "mkdtemp for scoped palette wb test");
        return;
    }
    char mod_c[340], sock[340], status_p[380], logp[340];
    snprintf(mod_c,    sizeof(mod_c),    "%s/shell_app.c", tmp_dir);
    snprintf(sock,     sizeof(sock),     "%s/wb.sock",     tmp_dir);
    snprintf(status_p, sizeof(status_p), "%s.status",      sock);
    snprintf(logp,     sizeof(logp),     "%s/wb.log",      tmp_dir);

    const char *src =
        "#include <igni/short.h>\n"
        "#include <string.h>\n"
        "typedef struct { ig_ctx_t *ctx; ig_win_t win; ig_sig_bool_t open; ig_palette_t *pal; ig_hints_t *hints; } st_t;\n"
        "static void noop_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) { (void)ctx; (void)id; (void)ud; }\n"
        "static void mount_app(ig_ctx_t *ctx, ig_node_t parent, void *ud) {\n"
        "    st_t *s = (st_t *)ud;\n"
        "    MOUNT(ctx, parent) {\n"
        "        BOX(.dir = IG_DIR_COL, .w = px(320.0f), .h = px(260.0f), .pad = pad_rem(0.75f),\n"
        "            .gap = rem(0.5f), .bg_tok = IG_TOK_SURFACE_POPOVER, .clip_overflow = true, .portal_root = true) {\n"
        "            s->pal = ig_palette_create(ctx, s->win);\n"
        "            s->hints = ig_hints_create(ctx, s->win);\n"
        "            ig_palette_add_cmd(s->pal, 1u, \"App\", \"Play Swamp Track\", \"P\", noop_cmd, s);\n"
        "            BUTTON(.label = \"PlayNow\");\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static void on_init(ig_ctx_t *ctx, void *raw) {\n"
        "    st_t *s = (st_t *)raw; s->ctx = ctx; s->open = ig_tsig_bool(ctx, false);\n"
        "}\n"
        "static void on_mount(ig_ctx_t *ctx, ig_node_t root, void *raw) {\n"
        "    st_t *s = (st_t *)raw; s->ctx = ctx; s->win = ig_node_window(ctx, root);\n"
        "    const char *peek_lbl = (ig_win_palette_peek(ctx, s->win) == NULL) ? \"PEEK_NULL\" : \"PEEK_GHOST\";\n"
        "    MOUNT(ctx, root) {\n"
        "        BOX(.dir = IG_DIR_COL, .w = pct(100.0f), .h = pct(100.0f), .portal_root = true, .clip_overflow = true) {\n"
        "            ig_node_t bar_btn = BUTTON(.label = peek_lbl);\n"
        "            POPOVER(.anchor = bar_btn, .open = s->open.sig, .frameless = true,\n"
        "                    .w = px(320.0f), .h = px(260.0f), .a11y_label = \"SwampApp\") {\n"
        "                IG_SHOW(s->open.sig, mount_app, NULL, s);\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "}\n"
        "static void on_route(ig_ctx_t *ctx, const char *hash, void *raw) {\n"
        "    st_t *s = (st_t *)raw;\n"
        "    ig_set(ctx, s->open, hash && strstr(hash, \"app\") != NULL);\n"
        "}\n"
        "static const ig_workbench_module_t k_mod = {\n"
        "    .abi_version = IGNI_WORKBENCH_ABI_VERSION, .state_size = (uint32_t)sizeof(st_t),\n"
        "    .title = \"ScopedShell\", .on_init = on_init, .on_mount = on_mount, .on_route = on_route,\n"
        "};\n"
        "IG_WORKBENCH_EXPORT const ig_workbench_module_t *ig_workbench_entry(void) { return &k_mod; }\n";
    write_text_file(mod_c, src);

    char *av[] = {
        "./bin/igni", "workbench", mod_c, "--bare",
        "--detach", "--headless", "--ctl-sock", sock, "--log", logp, "--json", NULL
    };
    proc_res_t sr = run_exec(av);
    long pid = parse_json_pid(sr.out);
    CHECK(sr.rc == 0 && pid > 1, "scoped-wb: detached workbench started");
    if (sr.rc != 0 || pid <= 1) fprintf(stderr, "scoped-wb start fail: %s\n", sr.out ? sr.out : "");
    proc_free(&sr);
    if (pid <= 1) goto cleanup;

    /* 1. Closed shell: ig_win_palette_peek == NULL and Ctrl+K / ':' open zero overlays */
    {
        char *c1[] = {
            "./bin/igni", "ctl", "--json", "--sock", sock,
            "--cmd", "assert-visible \"PEEK_NULL\"; key Ctrl+k; wait 24; assert-not-visible \"No matching commands\"; key :; wait 24; assert-not-visible \"No matching commands\"",
            NULL
        };
        proc_res_t r = run_exec(c1);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL,
              "scoped-wb: no ghost palette when closed (PEEK_NULL + Ctrl+K/':' no-op)");
        proc_free(&r);
    }

    /* 2. Open app popover: Ctrl+K and ':' open app's populated palette; reload preserves behavior */
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {
            char *rl[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "reload", NULL };
            proc_res_t rr = run_exec(rl);
            CHECK(rr.rc == 0 && rr.out && strstr(rr.out, "\"ok\":true") != NULL,
                  "scoped-wb: hot-reload succeeded without creating ghost palette");
            proc_free(&rr);
        }
        char *c2[] = {
            "./bin/igni", "ctl", "--json", "--sock", sock,
            "--cmd", "assert-visible \"PEEK_NULL\"; route #app; wait 32; "
                     "key Ctrl+k; wait 24; assert-visible \"Play Swamp Track\"; key Escape; wait 24; "
                     "key :; wait 24; assert-visible \"Play Swamp Track\"; key Escape; wait 24; "
                     "key f; wait 24; key Escape; wait 24; "
                     "route #; wait 32; key Ctrl+k; wait 24; assert-not-visible \"Play Swamp Track\"; assert-not-visible \"No matching commands\"",
            NULL
        };
        proc_res_t r = run_exec(c2);
        CHECK(r.rc == 0 && r.out && strstr(r.out, "\"ok\":true") != NULL,
              pass == 0 ? "scoped-wb: pre-reload popover Ctrl+K / ':' / 'f' and close cleanup ok"
                        : "scoped-wb: post-reload popover Ctrl+K / ':' / 'f' and close cleanup ok");
        if (r.rc != 0 && r.out) fprintf(stderr, "scoped-wb pass=%d fail: %s\n", pass, r.out);
        proc_free(&r);
    }

    /* 3. Clean `igni ctl --cmd quit` exits 0 with ok:true, and repeat quit on clean status also exits 0 */
    {
        char *q1[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "--cmd", "quit", NULL };
        proc_res_t r1 = run_exec(q1);
        CHECK(r1.rc == 0 && r1.out && strstr(r1.out, "\"ok\":true") != NULL,
              "scoped-wb: igni ctl --cmd quit exits 0 with ok:true");
        proc_free(&r1);
        CHECK(wait_pid_gone((pid_t)pid, 2000) && wait_file_gone(sock, 1000),
              "scoped-wb: workbench exited cleanly after ctl --cmd quit");
        char *q2[] = { "./bin/igni", "ctl", "--json", "--sock", sock, "--cmd", "quit", NULL };
        proc_res_t r2 = run_exec(q2);
        CHECK(r2.rc == 0 && r2.out && strstr(r2.out, "\"ok\":true") != NULL,
              "scoped-wb: repeat igni ctl --cmd quit against clean user_close status exits 0");
        proc_free(&r2);
    }

cleanup:
    unlink(mod_c);
    unlink(sock);
    unlink(status_p);
    unlink(logp);
    rmdir(tmp_dir);
}

int main(void) {
    if (getenv("IG_TEST_WB_ASAN") || getenv("IG_TEST_WB_WAYLAND")) {
        test_workbench_reload_torture_and_bare();
        test_workbench_shutdown_during_build();
        test_workbench_scoped_palette_and_clean_quit();
        printf("reload torture: %d passed, %d failed\n", g_pass, g_fail);
        return g_fail != 0;
    }
    test_workbench_monitor();
    test_workbench_detach_lifecycle();
    test_workbench_detach_replace_and_stale();
    test_workbench_detach_broken_c();
    test_workbench_detach_shader();
    test_workbench_detach_mod_dir();
    test_workbench_detach_refuses_foreign_socket();
    test_workbench_detach_main_void_shaders_and_struct_main();
    test_workbench_reload_torture_and_bare();
    test_workbench_shutdown_during_build();
    test_workbench_scoped_palette_and_clean_quit();
    test_shader_ubo_drift_gate();

    printf("test_v5_m4_wb: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
