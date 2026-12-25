/*
 * tests/test_v5_m4_blueprints.c — v0.5.0-M4 Item 28 Pure-C11 Verification Suite
 *
 * Mechanically proves:
 *   1. `igni doc list --json` & `igni doc show blueprint/<name>` across BOTH
 *      `./bin/igni` and static `./bin/musl/igni` for all 5 production blueprints.
 *   2. `igni init <dir>` defaults to crisp `<igni/short.h>` (STATE / MOUNT_WIN / APP_MAIN),
 *      while `--canonical` / `--long-names` emits `<igni/igni.h>` (IG_MOUNT).
 *   3. `igni init <dir> --blueprint <name>` scaffolds all 5 blueprints (including
 *      `shaders/backdrop.frag` for `media-shader`) and passes BOTH:
 *        - `./bin/igni check <dir> --stress-text --json` (0 lint, 0 verify, 0 audit defects)
 *        - `./bin/igni build <dir> --wasm --json` (clean freestanding wasm32 compilation)
 *
 * Zero Python, zero bash, zero system()/popen() — direct POSIX fork/execvp.
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); } \
} while (0)

/* ==================== Strict RFC 8259 JSON Validator ==================== */

static void j_ws(const char **p) {
    while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++;
}

static bool j_val(const char **p, int depth);

static bool j_str(const char **p) {
    if (**p != '"') return false;
    (*p)++;
    while (**p && **p != '"') {
        unsigned char c = (unsigned char)**p;
        if (c < 0x20u) return false;
        if (c == '\\') {
            (*p)++;
            char e = **p;
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
                (*p)++;
            } else if (e == 'u') {
                (*p)++;
                for (int i = 0; i < 4; i++) {
                    if (!isxdigit((unsigned char)**p)) return false;
                    (*p)++;
                }
            } else return false;
        } else {
            (*p)++;
        }
    }
    if (**p != '"') return false;
    (*p)++;
    return true;
}

static bool j_num(const char **p) {
    if (**p == '-') (*p)++;
    if (**p == '0') (*p)++;
    else if (isdigit((unsigned char)**p)) {
        while (isdigit((unsigned char)**p)) (*p)++;
    } else return false;
    if (**p == '.') {
        (*p)++;
        if (!isdigit((unsigned char)**p)) return false;
        while (isdigit((unsigned char)**p)) (*p)++;
    }
    if (**p == 'e' || **p == 'E') {
        (*p)++;
        if (**p == '+' || **p == '-') (*p)++;
        if (!isdigit((unsigned char)**p)) return false;
        while (isdigit((unsigned char)**p)) (*p)++;
    }
    return true;
}

static bool j_val(const char **p, int depth) {
    if (depth > 64) return false;
    j_ws(p);
    if (**p == '"') return j_str(p);
    if (**p == '{') {
        (*p)++;
        j_ws(p);
        if (**p == '}') { (*p)++; return true; }
        for (;;) {
            j_ws(p);
            if (!j_str(p)) return false;
            j_ws(p);
            if (**p != ':') return false;
            (*p)++;
            if (!j_val(p, depth + 1)) return false;
            j_ws(p);
            if (**p == '}') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (**p == '[') {
        (*p)++;
        j_ws(p);
        if (**p == ']') { (*p)++; return true; }
        for (;;) {
            if (!j_val(p, depth + 1)) return false;
            j_ws(p);
            if (**p == ']') { (*p)++; return true; }
            if (**p != ',') return false;
            (*p)++;
        }
    }
    if (strncmp(*p, "true", 4) == 0)  { *p += 4; return true; }
    if (strncmp(*p, "false", 5) == 0) { *p += 5; return true; }
    if (strncmp(*p, "null", 4) == 0)  { *p += 4; return true; }
    return j_num(p);
}

static bool is_valid_json(const char *s) {
    if (!s || !s[0]) return false;
    const char *p = s;
    if (!j_val(&p, 0)) return false;
    j_ws(&p);
    return *p == '\0';
}

/* ==================== Direct POSIX Subprocess Helpers ==================== */

typedef struct {
    int    rc;
    char  *out;
    size_t len;
} proc_res_t;

static proc_res_t run_exec(char *const argv[]) {
    proc_res_t r = { -1, NULL, 0u };
    int pfd[2];
    if (pipe(pfd) != 0) return r;
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return r; }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t cap = 4096u;
    r.out = (char *)malloc(cap);
    if (r.out) {
        r.out[0] = '\0';
        for (;;) {
            if (r.len + 2048u >= cap) {
                cap *= 2u;
                char *nb = (char *)realloc(r.out, cap);
                if (!nb) break;
                r.out = nb;
            }
            ssize_t n = read(pfd[0], r.out + r.len, 2048u);
            if (n <= 0) break;
            r.len += (size_t)n;
            r.out[r.len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    r.rc = WIFEXITED(st) ? WEXITSTATUS(st) : 128;
    return r;
}

static void proc_free(proc_res_t *r) {
    free(r->out);
    r->out = NULL;
    r->len = 0u;
}

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 2 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t n = fread(buf, 1u, (size_t)sz, fp);
    buf[n] = '\0';
    fclose(fp);
    return buf;
}

static size_t file_size_bytes(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0u;
    return (size_t)st.st_size;
}

static void rm_rf(const char *path) {
    char *av[] = { "rm", "-rf", (char *)path, NULL };
    proc_res_t r = run_exec(av);
    proc_free(&r);
}

/* ==================== 1. Offline DEFLATE Docs Blueprints (Native + Musl) ==================== */

static const char *const k_blueprints[5] = {
    "ide-inspector",
    "media-shader",
    "utility-popout",
    "data-saas",
    "ai-workstation",
};

static void test_doc_blueprints_for_bin(const char *cli_bin) {
    char *list_av[] = { (char *)cli_bin, "doc", "list", "--json", NULL };
    proc_res_t lr = run_exec(list_av);
    CHECK(lr.rc == 0 && lr.out && is_valid_json(lr.out) &&
          strstr(lr.out, "\"blueprints\":[") != NULL,
          "igni doc list --json emits valid JSON with blueprints array");
    for (int i = 0; i < 5; i++) {
        char slug[64];
        snprintf(slug, sizeof(slug), "\"blueprint/%s\"", k_blueprints[i]);
        CHECK(lr.out && strstr(lr.out, slug) != NULL,
              "igni doc list --json lists blueprint/<name>");
    }
    proc_free(&lr);

    char *list_txt_av[] = { (char *)cli_bin, "doc", "list", NULL };
    proc_res_t lt = run_exec(list_txt_av);
    CHECK(lt.rc == 0 && lt.out &&
          strstr(lt.out, "App Blueprints (5):") != NULL &&
          strstr(lt.out, "blueprint/ide-inspector") != NULL &&
          strstr(lt.out, "blueprint/ai-workstation") != NULL,
          "igni doc list human output lists all 5 App Blueprints");
    proc_free(&lt);

    for (int i = 0; i < 5; i++) {
        char topic[64];
        snprintf(topic, sizeof(topic), "blueprint/%s", k_blueprints[i]);
        char *show_av[] = { (char *)cli_bin, "doc", "show", topic, "--json", NULL };
        proc_res_t sr = run_exec(show_av);
        CHECK(sr.rc == 0 && sr.out && is_valid_json(sr.out) &&
              strstr(sr.out, "\"kind\":\"blueprint\"") != NULL &&
              strstr(sr.out, "<igni/short.h>") != NULL &&
              strstr(sr.out, "\"architecture\":") != NULL &&
              strstr(sr.out, "\"idioms\":") != NULL &&
              strstr(sr.out, "APP_MAIN(") != NULL,
              "igni doc show blueprint/<name> --json returns architecture, idioms & <igni/short.h> source");
        if (strcmp(k_blueprints[i], "media-shader") == 0) {
            CHECK(sr.out && strstr(sr.out, "\"extra_file\":\"shaders/backdrop.frag\"") != NULL &&
                  strstr(sr.out, "IgShaderUbo") != NULL,
                  "igni doc show blueprint/media-shader --json includes companion GLSL 450 shader");
        }
        proc_free(&sr);
    }
}

/* ==================== 2. Default <igni/short.h>, --canonical & All 5 Blueprints ==================== */

static void verify_scaffold_check_and_wasm(const char *dir, const char *label, bool expect_shader) {
    char main_p[320], wasm_p[320], sh_p[320];
    snprintf(main_p, sizeof(main_p), "%s/main.c", dir);
    snprintf(wasm_p, sizeof(wasm_p), "%s/%s.wasm", dir, label);
    snprintf(sh_p,   sizeof(sh_p),   "%s/shaders/backdrop.frag", dir);

    char *src = read_file_text(main_p);
    CHECK(src != NULL && strstr(src, "#include <igni/short.h>") != NULL &&
          strstr(src, "STATE(") != NULL &&
          strstr(src, "MOUNT_WIN(") != NULL &&
          strstr(src, "APP_MAIN(") != NULL,
          "scaffolded app uses crisp <igni/short.h> idioms (STATE, MOUNT_WIN, APP_MAIN)");
    free(src);

    if (expect_shader) {
        char *frag = read_file_text(sh_p);
        CHECK(frag != NULL && strstr(frag, "#version 450") != NULL &&
              strstr(frag, "IgShaderUbo") != NULL,
              "media-shader blueprint writes companion shaders/backdrop.frag");
        free(frag);
    }

    char *chk_av[] = { "./bin/igni", "check", (char *)dir, "--stress-text", "--json", NULL };
    proc_res_t cr = run_exec(chk_av);
    bool chk_ok = (cr.rc == 0 && cr.out && is_valid_json(cr.out) &&
                   strstr(cr.out, "\"ok\":true") != NULL &&
                   strstr(cr.out, "\"findings\":0") != NULL &&
                   strstr(cr.out, "\"failed\":0") != NULL &&
                   strstr(cr.out, "\"defects\":0") != NULL);
    CHECK(chk_ok, "scaffolded app passes `igni check --stress-text --json` (0 lint, 0 verify, 0 audit defects)");
    if (!chk_ok && cr.out) {
        fprintf(stderr, "igni check failed for %s (rc=%d):\n%s\n", label, cr.rc, cr.out);
    }
    proc_free(&cr);

    char *wasm_av[] = { "./bin/igni", "build", (char *)dir, "--wasm", "--json", NULL };
    proc_res_t wr = run_exec(wasm_av);
    bool wasm_ok = (wr.rc == 0 && wr.out && is_valid_json(wr.out) &&
                    strstr(wr.out, "\"ok\":true") != NULL &&
                    file_size_bytes(wasm_p) > 4096u);
    CHECK(wasm_ok, "scaffolded app compiles cleanly to freestanding wasm32 (`igni build --wasm`)");
    if (!wasm_ok && wr.out) {
        fprintf(stderr, "igni build --wasm failed for %s (rc=%d):\n%s\n", label, wr.rc, wr.out);
    }
    proc_free(&wr);
}

static void test_init_default_canonical_and_blueprints(void) {
    const char *root = "/tmp/ig_v5_m4_blueprints_test";
    rm_rf(root);

    /* A. Default `igni init <dir>` -> <igni/short.h> */
    char def_dir[256];
    snprintf(def_dir, sizeof(def_dir), "%s/default_app", root);
    char *def_av[] = { "./bin/igni", "init", def_dir, "--json", NULL };
    proc_res_t dr = run_exec(def_av);
    CHECK(dr.rc == 0 && dr.out && is_valid_json(dr.out) &&
          strstr(dr.out, "\"ok\":true") != NULL &&
          strstr(dr.out, "\"syntax\":\"short\"") != NULL,
          "default `igni init <dir>` succeeds with syntax=short");
    proc_free(&dr);
    verify_scaffold_check_and_wasm(def_dir, "default_app", false);

    /* B. Explicit `--canonical` -> <igni/igni.h> + IG_MOUNT */
    char can_dir[256], can_main[320];
    snprintf(can_dir, sizeof(can_dir), "%s/canon_app", root);
    snprintf(can_main, sizeof(can_main), "%s/main.c", can_dir);
    char *can_av[] = { "./bin/igni", "init", can_dir, "--canonical", "--json", NULL };
    proc_res_t cr = run_exec(can_av);
    CHECK(cr.rc == 0 && cr.out && is_valid_json(cr.out) &&
          strstr(cr.out, "\"ok\":true") != NULL &&
          strstr(cr.out, "\"syntax\":\"canonical\"") != NULL,
          "`igni init <dir> --canonical` succeeds with syntax=canonical");
    proc_free(&cr);
    char *csrc = read_file_text(can_main);
    CHECK(csrc != NULL && strstr(csrc, "#include <igni/igni.h>") != NULL &&
          strstr(csrc, "IG_MOUNT(") != NULL,
          "--canonical emits <igni/igni.h> canonical IG_* syntax");
    free(csrc);
    char *cchk[] = { "./bin/igni", "check", can_dir, "--stress-text", "--json", NULL };
    proc_res_t ccr = run_exec(cchk);
    CHECK(ccr.rc == 0 && ccr.out && strstr(ccr.out, "\"ok\":true") != NULL,
          "--canonical app passes `igni check --stress-text`");
    proc_free(&ccr);

    /* C. All 5 production blueprints */
    for (int i = 0; i < 5; i++) {
        char bp_dir[256];
        snprintf(bp_dir, sizeof(bp_dir), "%s/%s", root, k_blueprints[i]);
        char *bp_av[] = {
            "./bin/igni", "init", bp_dir,
            "--blueprint", (char *)k_blueprints[i],
            "--json", NULL
        };
        proc_res_t br = run_exec(bp_av);
        CHECK(br.rc == 0 && br.out && is_valid_json(br.out) &&
              strstr(br.out, "\"ok\":true") != NULL &&
              strstr(br.out, "\"blueprint\":") != NULL,
              "igni init <dir> --blueprint <name> scaffolds cleanly");
        proc_free(&br);
        verify_scaffold_check_and_wasm(bp_dir, k_blueprints[i],
                                       strcmp(k_blueprints[i], "media-shader") == 0);
    }

    /* D. Unknown --blueprint rejected cleanly */
    char bad_dir[256];
    snprintf(bad_dir, sizeof(bad_dir), "%s/bad_bp", root);
    char *bad_av[] = { "./bin/igni", "init", bad_dir, "--blueprint", "nonexistent-bp", "--json", NULL };
    proc_res_t badr = run_exec(bad_av);
    CHECK(badr.rc == 2 && badr.out && is_valid_json(badr.out) &&
          strstr(badr.out, "\"ok\":false") != NULL,
          "igni init --blueprint <unknown> exits 2 with valid JSON error");
    proc_free(&badr);

    rm_rf(root);
}

int main(void) {
    printf("=== v0.5.0-M4 Item 28: <igni/short.h> Default & 5 App Blueprints ===\n");
    test_doc_blueprints_for_bin("./bin/igni");
    if (access("./bin/musl/igni", X_OK) == 0) {
        test_doc_blueprints_for_bin("./bin/musl/igni");
    } else {
        CHECK(false, "./bin/musl/igni must exist for static CLI blueprint doc verification");
    }
    test_init_default_canonical_and_blueprints();

    printf("test_v5_m4_blueprints: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
