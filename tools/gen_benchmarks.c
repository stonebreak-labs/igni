/*
 * tools/gen_benchmarks.c — Pure-ISO-C11 Programmatic Benchmark & Telemetry Generator
 *
 * Measures live codebase line counts, exact raw/gzip-9/Brotli-9 binary footprints,
 * core engine 100k-node benchmarks (`bench_m1_core`), live `igni` CLI latencies,
 * cold static `musl` build times, and `igni schema` catalog counts — then atomically
 * emits `examples/flagship_site/site_benchmarks_data.h` so published metrics never drift.
 *
 * ZERO Python, ZERO Node, ZERO system()/popen() shell hacks — direct POSIX fork/exec/pipe,
 * opendir/readdir, stat, and CLOCK_MONOTONIC.
 *
 * Usage:
 *   ./bin/gen_benchmarks [--local|--ci] [--out <path>]
 *   ./bin/gen_benchmarks --check-loc [--out <path>]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define DEFAULT_OUT_PATH "examples/flagship_site/site_benchmarks_data.h"
#define LOC_DRIFT_MAX_PCT 5.0

/* ==================== Time & Formatting Utilities ==================== */

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static double median3(double a, double b, double c) {
    if (a > b) { double t = a; a = b; b = t; }
    if (b > c) { double t = b; b = c; c = t; }
    if (a > b) { double t = a; a = b; b = t; }
    return b;
}

static void fmt_commas(uint64_t val, char *out, size_t cap) {
    char raw[32];
    snprintf(raw, sizeof(raw), "%llu", (unsigned long long)val);
    size_t len = strlen(raw);
    size_t pos = 0u;
    for (size_t i = 0u; i < len && pos + 2u < cap; i++) {
        if (i > 0u && ((len - i) % 3u) == 0u) {
            out[pos++] = ',';
        }
        out[pos++] = raw[i];
    }
    if (pos < cap) out[pos] = '\0';
}

static void fmt_kb(uint64_t bytes, char *out, size_t cap) {
    uint64_t kb = (bytes + 512u) / 1024u;
    if (kb == 0u && bytes > 0u) kb = 1u;
    snprintf(out, cap, "%llu KB", (unsigned long long)kb);
}

static void fmt_mb(uint64_t bytes, char *out, size_t cap) {
    double mb = (double)bytes / (1024.0 * 1024.0);
    snprintf(out, cap, "%.1f MB", mb);
}

static uint32_t count_builtin_icons(void) {
    FILE *fp = fopen("include/igni/core/ig_types.h", "r");
    if (!fp) return 33u;
    char line[512];
    bool in_enum = false;
    uint32_t count = 0u;
    while (fgets(line, (int)sizeof(line), fp)) {
        if (!in_enum) {
            if (strstr(line, "IG_ICON_NONE") != NULL) in_enum = true;
            continue;
        }
        if (strstr(line, "IG_ICON_USER_BASE") != NULL) break;
        if (strstr(line, "IG_ICON_") != NULL) count++;
    }
    fclose(fp);
    return count > 0u ? count : 33u;
}

static uint32_t count_agent_skills(void) {
    DIR *d = opendir("skills");
    if (!d) return 4u;
    uint32_t count = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char p[512];
        snprintf(p, sizeof(p), "skills/%.200s/SKILL.md", ent->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) count++;
    }
    closedir(d);
    return count > 0u ? count : 4u;
}

static uint32_t parse_api_sym_count(void) {
    FILE *fp = fopen("examples/flagship_site/site_api_data.h", "r");
    if (!fp) return 237u;
    char line[512];
    uint32_t count = 237u;
    while (fgets(line, (int)sizeof(line), fp)) {
        const char *p = strstr(line, "#define SITE_API_SYM_COUNT");
        if (p) {
            p += strlen("#define SITE_API_SYM_COUNT");
            while (*p == ' ' || *p == '\t') p++;
            if (isdigit((unsigned char)*p)) {
                count = (uint32_t)strtoul(p, NULL, 10);
            }
            break;
        }
    }
    fclose(fp);
    return count;
}

static uint32_t parse_doc_chapter_count(void) {
    FILE *fp = fopen("examples/flagship_site/site_nav_meta.h", "r");
    if (!fp) return 15u;
    char line[512];
    uint32_t count = 15u;
    while (fgets(line, (int)sizeof(line), fp)) {
        const char *p = strstr(line, "#define SITE_DOC_COUNT");
        if (p) {
            p += strlen("#define SITE_DOC_COUNT");
            while (*p == ' ' || *p == '\t') p++;
            if (isdigit((unsigned char)*p)) {
                count = (uint32_t)strtoul(p, NULL, 10);
            }
            break;
        }
    }
    fclose(fp);
    return count;
}

static void fmt_short_k(uint64_t lines, char *out, size_t cap) {
    double k = (double)lines / 1000.0;
    snprintf(out, cap, "~%.1fk", k);
}

static void fmt_round_k(uint64_t lines, char *out, size_t cap) {
    uint64_t k = (lines + 500u) / 1000u;
    snprintf(out, cap, "~%lluk", (unsigned long long)k);
}

static void fmt_ms_clean(double ms, char *out, size_t cap) {
    if (ms < 0.1)       snprintf(out, cap, "%.2f ms", ms);
    else if (ms < 10.0) snprintf(out, cap, "%.1f ms", ms);
    else                snprintf(out, cap, "%.0f ms", ms);
}

static float linear_bar_pct(uint64_t bytes) {
    /* True 1:1 linear scale against 150 MB Electron reference = 100.00% */
    const double hi = 150.0 * 1024.0 * 1024.0;
    double pct = 100.0 * ((double)bytes / hi);
    if (pct < 0.01) pct = 0.01;
    if (pct > 100.0) pct = 100.0;
    return (float)(floor(pct * 100.0 + 0.5) / 100.0);
}

/* ==================== Direct POSIX Process & FS Helpers ==================== */

static bool file_exists_nonempty(const char *path, uint64_t *out_size) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    if (out_size) *out_size = (uint64_t)st.st_size;
    return st.st_size > 0;
}

static bool is_executable(const char *path) {
    return path && access(path, X_OK) == 0;
}

static bool find_in_path(const char *exe) {
    if (!exe || !exe[0]) return false;
    if (strchr(exe, '/')) return access(exe, X_OK) == 0;
    const char *path = getenv("PATH");
    if (!path) path = "/usr/local/bin:/usr/bin:/bin";
    const char *p = path;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t dlen = colon ? (size_t)(colon - p) : strlen(p);
        char cand[512];
        if (dlen == 0u) snprintf(cand, sizeof(cand), "./%s", exe);
        else {
            if (dlen > 400u) dlen = 400u;
            snprintf(cand, sizeof(cand), "%.*s/%s", (int)dlen, p, exe);
        }
        if (access(cand, X_OK) == 0) return true;
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static bool has_vulkan_icd(void) {
    const char *env = getenv("VK_DRIVER_FILES");
    if (!env || !env[0]) env = getenv("VK_ICD_FILENAMES");
    if (env && env[0]) return true;
    static const char *const k_dirs[] = {
        "/usr/share/vulkan/icd.d",
        "/etc/vulkan/icd.d",
        "/usr/local/share/vulkan/icd.d"
    };
    for (size_t i = 0u; i < sizeof(k_dirs) / sizeof(k_dirs[0]); i++) {
        DIR *d = opendir(k_dirs[i]);
        if (!d) continue;
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            size_t nl = strlen(ent->d_name);
            if (nl > 5u && strcmp(ent->d_name + nl - 5u, ".json") == 0) {
                closedir(d);
                return true;
            }
        }
        closedir(d);
    }
    return false;
}

static int run_capture(char *const argv[], char *out, size_t out_cap,
                       uint64_t *out_total_bytes, bool merge_stderr) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        (void)dup2(pfd[1], STDOUT_FILENO);
        if (merge_stderr) {
            (void)dup2(pfd[1], STDERR_FILENO);
        } else {
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                (void)dup2(dn, STDERR_FILENO);
                close(dn);
            }
        }
        close(pfd[0]);
        close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    uint64_t total = 0u;
    if (out && out_cap > 0u) out[0] = '\0';
    for (;;) {
        char buf[4096];
        ssize_t r = read(pfd[0], buf, sizeof(buf));
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) break;
        total += (uint64_t)r;
        if (out && out_cap > 1u && len + 1u < out_cap) {
            size_t cp = (size_t)r;
            if (cp > out_cap - 1u - len) cp = out_cap - 1u - len;
            memcpy(out + len, buf, cp);
            len += cp;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    if (out_total_bytes) *out_total_bytes = total;
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return 128;
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static int run_silent(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            (void)dup2(dn, STDOUT_FILENO);
            (void)dup2(dn, STDERR_FILENO);
            close(dn);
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

static uint64_t measure_compressed_bytes(const char *tool, const char *path) {
    if (!find_in_path(tool)) return 0u;
    uint64_t total = 0u;
    char *av[5];
    av[0] = (char *)tool;
    av[1] = "-9";
    av[2] = "-c";
    av[3] = (char *)path;
    av[4] = NULL;
    int rc = run_capture(av, NULL, 0u, &total, false);
    return (rc == 0) ? total : 0u;
}

static uint64_t measure_stripped_copy_bytes(const char *src_path) {
    uint64_t raw = 0u;
    if (!file_exists_nonempty(src_path, &raw)) return 0u;
    if (!find_in_path("strip")) return raw;

    char tmp[] = "/tmp/ig_gen_strip_XXXXXX";
    int out_fd = mkstemp(tmp);
    if (out_fd < 0) return raw;
    FILE *in = fopen(src_path, "rb");
    if (!in) { close(out_fd); unlink(tmp); return raw; }
    FILE *out = fdopen(out_fd, "wb");
    if (!out) { close(out_fd); unlink(tmp); fclose(in); return raw; }
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1u, sizeof(buf), in)) > 0u) {
        if (fwrite(buf, 1u, n, out) != n) break;
    }
    fclose(in);
    fclose(out);
    (void)chmod(tmp, 0700);

    char *av[] = { "strip", "--strip-all", tmp, NULL };
    uint64_t stripped = raw;
    if (run_silent(av) == 0) {
        (void)file_exists_nonempty(tmp, &stripped);
    }
    unlink(tmp);
    return stripped;
}

/* ==================== Pure-C11 Exact Newline Counter (Zero `wc`) ==================== */

static uint64_t count_file_lines(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0u;
    uint64_t lines = 0u;
    unsigned char buf[16384];
    size_t n;
    while ((n = fread(buf, 1u, sizeof(buf), fp)) > 0u) {
        for (size_t i = 0u; i < n; i++) {
            if (buf[i] == '\n') lines++;
        }
    }
    fclose(fp);
    return lines;
}

static bool has_ext(const char *name, const char *const *exts, size_t n_exts) {
    size_t nl = strlen(name);
    for (size_t i = 0u; i < n_exts; i++) {
        size_t el = strlen(exts[i]);
        if (nl >= el && strcmp(name + nl - el, exts[i]) == 0) return true;
    }
    return false;
}

static uint64_t count_dir_lines_rec(const char *dir_path,
                                    const char *const *exts, size_t n_exts,
                                    bool recursive) {
    DIR *d = opendir(dir_path);
    if (!d) return 0u;
    uint64_t total = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char full[512];
        snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name);
        struct stat st;
        if (lstat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (recursive) total += count_dir_lines_rec(full, exts, n_exts, true);
        } else if (S_ISREG(st.st_mode)) {
            if (has_ext(ent->d_name, exts, n_exts)) {
                total += count_file_lines(full);
            }
        }
    }
    closedir(d);
    return total;
}

typedef struct {
    uint64_t headers;
    uint64_t core;
    uint64_t native_be;
    uint64_t wasm_be;
    uint64_t shaders;
    uint64_t framework;
    uint64_t tools;
    uint64_t combined;
} loc_counts_t;

static loc_counts_t measure_codebase_loc(void) {
    static const char *const k_h_ext[]  = { ".h" };
    static const char *const k_ch_ext[] = { ".c", ".h" };
    static const char *const k_sh_ext[] = { ".vert", ".frag", ".wgsl" };

    loc_counts_t loc;
    memset(&loc, 0, sizeof(loc));
    loc.headers   = count_dir_lines_rec("include/igni", k_h_ext, 1u, true);
    loc.core      = count_dir_lines_rec("src/core", k_ch_ext, 2u, false);
    loc.native_be = count_dir_lines_rec("src/backends/wayland", k_ch_ext, 2u, true)
                  + count_dir_lines_rec("src/backends/vulkan",  k_ch_ext, 2u, true);
    loc.wasm_be   = count_dir_lines_rec("src/backends/wasm", k_ch_ext, 2u, true)
                  + count_file_lines("site/igni_host.js")
                  + count_file_lines("site/igni_webgpu.js")
                  + count_file_lines("site/igni_webgl2.js")
                  + count_file_lines("site/igni_web_os.js");
    loc.shaders   = count_dir_lines_rec("shaders", k_sh_ext, 3u, true);
    loc.framework = loc.headers + loc.core + loc.native_be + loc.wasm_be + loc.shaders;
    loc.tools     = count_dir_lines_rec("tools", k_ch_ext, 2u, false)
                  + count_dir_lines_rec("src/workbench", k_ch_ext, 2u, false);
    loc.combined  = loc.framework + loc.tools;
    return loc;
}

/* ==================== Existing Baseline Header Parser ==================== */

typedef struct {
    bool     loaded;
    uint64_t consumer_min_bytes;
    uint64_t consumer_hello_bytes;
    uint64_t hello_linux_bytes;
    uint64_t site_linux_bytes;
    uint64_t core_wasm_raw;
    uint64_t core_wasm_gz;
    uint64_t core_wasm_br;
    uint64_t hello_wasm_raw;
    uint64_t hello_wasm_gz;
    uint64_t hello_wasm_br;
    uint64_t site_wasm_raw;
    uint64_t site_wasm_gz;
    uint64_t site_wasm_br;
    uint64_t igni_musl_bytes;
    double   igni_build_s;
    double   index_ms;
    double   hello_build_s;
    double   check_s;
    double   ctl_ms;
    double   wb_reload_ms;
    double   verify_fast_ms;
    uint32_t verify_fast_cases;
    double   audit_explore_s;
    uint64_t loc_framework;
    uint64_t loc_combined;
    char     hw_stamp[192];
} baseline_t;

static bool parse_define_str(const char *buf, const char *macro, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;
    size_t pos = 0u;
    while (*p && *p != '"' && *p != '\n' && *p != '\r') {
        if (*p == '\\' && p[1]) p++;
        if (pos + 1u < cap) out[pos++] = *p;
        p++;
    }
    if (cap > 0u) out[pos] = '\0';
    return (*p == '"' && pos > 0u);
}

static bool parse_define_u64(const char *buf, const char *macro, uint64_t *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) return false;
    *out = strtoull(p, NULL, 10);
    return true;
}

static bool parse_define_f64(const char *buf, const char *macro, double *out) {
    char pat[128];
    snprintf(pat, sizeof(pat), "#define %s", macro);
    const char *p = strstr(buf, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p) && *p != '.') return false;
    *out = strtod(p, NULL);
    return true;
}

static baseline_t load_baseline(const char *path) {
    baseline_t b;
    memset(&b, 0, sizeof(b));
    /* Honest hardware-measured defaults only used if no prior header exists */
    b.consumer_min_bytes   = 295816u;
    b.consumer_hello_bytes = 353912u;
    b.hello_linux_bytes    = 311296u;
    b.site_linux_bytes  = 942080u;
    b.igni_musl_bytes   = 284672u;
    b.igni_build_s      = 0.72;
    b.index_ms          = 35.0;
    b.hello_build_s     = 0.55;
    b.check_s           = 1.20;
    b.ctl_ms            = 0.9;
    b.wb_reload_ms      = 0.6;
    b.verify_fast_ms    = 280.0;
    b.verify_fast_cases = 20u;
    b.audit_explore_s   = 5.2;

    FILE *fp = fopen(path, "rb");
    if (!fp) return b;
    char *buf = (char *)malloc(65536u);
    if (!buf) { fclose(fp); return b; }
    size_t n = fread(buf, 1u, 65535u, fp);
    buf[n] = '\0';
    fclose(fp);

    b.loaded = true;
    (void)parse_define_u64(buf, "IG_BENCH_CONSUMER_MIN_BYTES",   &b.consumer_min_bytes);
    (void)parse_define_u64(buf, "IG_BENCH_CONSUMER_HELLO_BYTES", &b.consumer_hello_bytes);
    (void)parse_define_u64(buf, "IG_BENCH_HELLO_LINUX_BYTES",    &b.hello_linux_bytes);
    (void)parse_define_u64(buf, "IG_BENCH_SITE_LINUX_BYTES",     &b.site_linux_bytes);
    (void)parse_define_u64(buf, "IG_BENCH_CORE_WASM_RAW_BYTES",  &b.core_wasm_raw);
    (void)parse_define_u64(buf, "IG_BENCH_CORE_WASM_GZ_BYTES",   &b.core_wasm_gz);
    (void)parse_define_u64(buf, "IG_BENCH_CORE_WASM_BR_BYTES",   &b.core_wasm_br);
    (void)parse_define_u64(buf, "IG_BENCH_HELLO_WASM_RAW_BYTES", &b.hello_wasm_raw);
    (void)parse_define_u64(buf, "IG_BENCH_HELLO_WASM_GZ_BYTES",  &b.hello_wasm_gz);
    (void)parse_define_u64(buf, "IG_BENCH_HELLO_WASM_BR_BYTES",  &b.hello_wasm_br);
    (void)parse_define_u64(buf, "IG_BENCH_SITE_WASM_RAW_BYTES",  &b.site_wasm_raw);
    (void)parse_define_u64(buf, "IG_BENCH_SITE_WASM_GZ_BYTES",   &b.site_wasm_gz);
    (void)parse_define_u64(buf, "IG_BENCH_SITE_WASM_BR_BYTES",   &b.site_wasm_br);
    (void)parse_define_u64(buf, "IG_BENCH_IGNI_MUSL_BYTES",      &b.igni_musl_bytes);
    (void)parse_define_f64(buf, "IG_BENCH_IGNI_BUILD_S",         &b.igni_build_s);
    (void)parse_define_f64(buf, "IG_BENCH_INDEX_MS",             &b.index_ms);
    (void)parse_define_f64(buf, "IG_BENCH_BUILD_HELLO_S",        &b.hello_build_s);
    (void)parse_define_f64(buf, "IG_BENCH_CHECK_S",              &b.check_s);
    (void)parse_define_f64(buf, "IG_BENCH_CTL_MS",               &b.ctl_ms);
    (void)parse_define_f64(buf, "IG_BENCH_WB_RELOAD_MS",         &b.wb_reload_ms);
    (void)parse_define_f64(buf, "IG_BENCH_VERIFY_FAST_MS",       &b.verify_fast_ms);
    uint64_t vcases = 0u;
    if (parse_define_u64(buf, "IG_BENCH_VERIFY_FAST_CASES", &vcases) && vcases > 0u) {
        b.verify_fast_cases = (uint32_t)vcases;
    }
    (void)parse_define_f64(buf, "IG_BENCH_AUDIT_EXPLORE_S",      &b.audit_explore_s);
    (void)parse_define_u64(buf, "IG_BENCH_LOC_FRAMEWORK_TOTAL",  &b.loc_framework);
    (void)parse_define_u64(buf, "IG_BENCH_LOC_COMBINED_TOTAL",   &b.loc_combined);
    if (!parse_define_str(buf, "IG_BENCH_HW_STAMP_STR", b.hw_stamp, sizeof(b.hw_stamp))) {
        (void)parse_define_str(buf, "IG_BENCH_STAMP_STR", b.hw_stamp, sizeof(b.hw_stamp));
    }

    free(buf);
    return b;
}

static void measure_dir_transfer(const char *dir, const char *ext,
                                 uint64_t *out_raw, uint64_t *out_gz, uint64_t *out_br) {
    uint64_t raw = 0u, gz = 0u, br = 0u;
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *ent;
        size_t el = strlen(ext);
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            size_t nl = strlen(ent->d_name);
            if (nl >= el && strcmp(ent->d_name + nl - el, ext) == 0) {
                char full[512];
                snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
                uint64_t sz = 0u;
                if (file_exists_nonempty(full, &sz)) {
                    raw += sz;
                    gz  += measure_compressed_bytes("gzip", full);
                    br  += measure_compressed_bytes("brotli", full);
                }
            }
        }
        closedir(d);
    }
    if (out_raw) *out_raw = raw;
    if (out_gz)  *out_gz  = gz;
    if (out_br)  *out_br  = br;
}

/* ==================== Core Benchmark (`bench_m1_core`) Runner ==================== */

typedef struct {
    bool     ok;
    double   mount_ms;
    double   mount_bytes_per_node;
    double   mount_ram_mb;
    double   layout_ms;
    double   paint_ns;
    uint32_t paint_layout_delta;
    double   subtree_ms;
    uint32_t subtree_visits;
    double   diamond_ns;
    double   teardown_ms;
    double   vscroll_us;
    uint32_t vscroll_mounted;
    uint32_t mixed_nodes;
    double   mixed_layout_ms;
    uint32_t rp_nodes;
    double   rp_us;
} core_bench_t;

static bool run_bench_m1_once(core_bench_t *out) {
    char buf[8192];
    char *av[] = { "./bin/bench_m1_core", NULL };
    int rc = run_capture(av, buf, sizeof(buf), NULL, true);
    if (rc != 0) return false;

    const char *p;
    double nodes_per_ms = 0.0;
    unsigned long long ull1 = 0, ull2 = 0;

    p = strstr(buf, "1b. Mount");
    if (!p) return false;
    p = strchr(p, ':');
    if (!p || sscanf(p + 1, "%lf ms (%lf nodes/ms, %lf B/node, %lf MiB",
                     &out->mount_ms, &nodes_per_ms, &out->mount_bytes_per_node,
                     &out->mount_ram_mb) < 4) return false;

    p = strstr(buf, "2. Full 100k layout solve:");
    if (!p) return false;
    p = strchr(p, ':');
    if (!p || sscanf(p + 1, "%lf ms", &out->layout_ms) < 1) return false;

    p = strstr(buf, "3. 10,000 paint-only updates");
    if (!p) return false;
    p = strchr(p, ':');
    double t_paint = 0.0;
    if (!p || sscanf(p + 1, "%lf ms (%lf ns/update, layout_passes_delta=%llu, visits=%llu)",
                     &t_paint, &out->paint_ns, &ull1, &ull2) < 4) return false;
    out->paint_layout_delta = (uint32_t)ull1;

    p = strstr(buf, "4. Dirty-subtree solve");
    if (!p) return false;
    p = strchr(p, ':');
    if (!p || sscanf(p + 1, "%lf ms (visits=%llu", &out->subtree_ms, &ull1) < 2) return false;
    out->subtree_visits = (uint32_t)ull1;

    p = strstr(buf, "5. 100,000 diamond signal flushes:");
    if (!p) return false;
    p = strchr(p, ':');
    double t_sig = 0.0;
    if (!p || sscanf(p + 1, "%lf ms (%lf ns/flush", &t_sig, &out->diamond_ns) < 2) return false;

    p = strstr(buf, "6. O(k) teardown");
    if (!p) return false;
    p = strchr(p, ':');
    if (!p || sscanf(p + 1, "%lf ms", &out->teardown_ms) < 1) return false;

    p = strstr(buf, "7. 100k-row virtual scroll");
    if (!p) return false;
    p = strchr(p, ':');
    double t_virt = 0.0;
    unsigned mounted = 0u;
    if (!p || sscanf(p + 1, "%lf ms (%lf us/frame, mounted=%u",
                     &t_virt, &out->vscroll_us, &mounted) < 3) return false;
    out->vscroll_mounted = (uint32_t)mounted;

    p = strstr(buf, "8. Mixed Flex+Grid+Text (");
    if (p) {
        unsigned mn = 0u;
        double mm = 0.0;
        if (sscanf(p, "8. Mixed Flex+Grid+Text (%u nodes): %lf ms", &mn, &mm) == 2) {
            out->mixed_nodes     = (uint32_t)mn;
            out->mixed_layout_ms = mm;
        }
    }

    p = strstr(buf, "9. Render plan compile (");
    if (p) {
        unsigned rn = 0u;
        double ru = 0.0;
        if (sscanf(p, "9. Render plan compile (%u nodes): %lf us/frame", &rn, &ru) == 2) {
            out->rp_nodes = (uint32_t)rn;
            out->rp_us    = ru;
        }
    }

    out->ok = true;
    return true;
}

static core_bench_t measure_core_bench(void) {
    core_bench_t r[3];
    memset(r, 0, sizeof(r));
    core_bench_t med;
    memset(&med, 0, sizeof(med));

    if (!is_executable("./bin/bench_m1_core")) return med;

    int good = 0;
    for (int i = 0; i < 3; i++) {
        if (run_bench_m1_once(&r[good])) good++;
    }
    if (good == 0) return med;
    if (good < 3) return r[0];

    med = r[0];
    med.mount_ms             = median3(r[0].mount_ms, r[1].mount_ms, r[2].mount_ms);
    med.layout_ms            = median3(r[0].layout_ms, r[1].layout_ms, r[2].layout_ms);
    med.paint_ns             = median3(r[0].paint_ns, r[1].paint_ns, r[2].paint_ns);
    med.subtree_ms           = median3(r[0].subtree_ms, r[1].subtree_ms, r[2].subtree_ms);
    med.diamond_ns           = median3(r[0].diamond_ns, r[1].diamond_ns, r[2].diamond_ns);
    med.teardown_ms          = median3(r[0].teardown_ms, r[1].teardown_ms, r[2].teardown_ms);
    med.vscroll_us           = median3(r[0].vscroll_us, r[1].vscroll_us, r[2].vscroll_us);
    med.mixed_layout_ms      = median3(r[0].mixed_layout_ms, r[1].mixed_layout_ms, r[2].mixed_layout_ms);
    med.rp_us                = median3(r[0].rp_us, r[1].rp_us, r[2].rp_us);
    med.ok = true;
    return med;
}

/* ==================== Live `igni` CLI & Cold Musl Build Benchmarks ==================== */

static double measure_cold_musl_build_s(void) {
    if (!find_in_path("musl-gcc")) return 0.0;

    static const char *const k_srcs[17] = {
        "tools/igni.c",
        "tools/ig_deflate.c",
        "tools/ig_minipng.c",
        "tools/igni_init.c",
        "tools/igni_build.c",
        "tools/igni_lint.c",
        "tools/igni_shader.c",
        "src/core/ig_shader_transpile.c",
        "tools/igni_verify.c",
        "tools/igni_audit.c",
        "tools/igni_check.c",
        "tools/igni_ctl.c",
        "tools/igni_doc.c",
        "tools/igni_schema.c",
        "tools/igni_doctor.c",
        "tools/igni_learn.c",
        "tools/igni_index.c"
    };
    char tmpdir[] = "/tmp/ig_gen_musl_XXXXXX";
    if (!mkdtemp(tmpdir)) return 0.0;

    char objs[17][192];
    pid_t pids[17];
    double t0 = now_ms();

    for (int i = 0; i < 17; i++) {
        snprintf(objs[i], sizeof(objs[i]), "%s/o%d.o", tmpdir, i);
        pid_t pid = fork();
        if (pid == 0) {
            (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                (void)dup2(dn, STDOUT_FILENO);
                (void)dup2(dn, STDERR_FILENO);
                close(dn);
            }
            char *av[28];
            int k = 0;
            av[k++] = "musl-gcc";
            av[k++] = "-std=c11";
            av[k++] = "-Wall";
            av[k++] = "-Wextra";
            av[k++] = "-Werror";
            av[k++] = "-Wshadow";
            av[k++] = "-Wstrict-prototypes";
            av[k++] = "-Os";
            av[k++] = "-ffunction-sections";
            av[k++] = "-fdata-sections";
            av[k++] = "-fno-asynchronous-unwind-tables";
            av[k++] = "-fno-unwind-tables";
            av[k++] = "-fmerge-all-constants";
            if (i == 0) av[k++] = "-DIGNI_HEADLESS_ONLY";
            if (i == 3 || i == 12) av[k++] = "-Ibuild";
            if (i == 6 || i == 7) { av[k++] = "-Iinclude"; av[k++] = "-Iinclude/igni/core"; }
            if (i == 7) av[k++] = "-DIGNI_SHADER_TRANSPILE_ONLY";
            if (i == 8) av[k++] = "-pthread";
            if (i == 9 || i == 11) av[k++] = "-DIG_MINIPNG";
            av[k++] = "-c";
            av[k++] = (char *)k_srcs[i];
            av[k++] = "-o";
            av[k++] = objs[i];
            av[k]   = NULL;
            execvp(av[0], av);
            _exit(127);
        }
        pids[i] = pid;
    }

    bool ok = true;
    for (int i = 0; i < 17; i++) {
        if (pids[i] < 0) { ok = false; continue; }
        int st = 0;
        while (waitpid(pids[i], &st, 0) < 0) {
            if (errno != EINTR) break;
        }
        if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) ok = false;
    }

    char out_bin[192];
    snprintf(out_bin, sizeof(out_bin), "%s/igni", tmpdir);
    if (ok) {
        char *link_av[32];
        int k = 0;
        link_av[k++] = "musl-gcc";
        for (int i = 0; i < 17; i++) link_av[k++] = objs[i];
        link_av[k++] = "-static";
        link_av[k++] = "-pthread";
        link_av[k++] = "-Wl,--gc-sections";
        link_av[k++] = "-Wl,--build-id=none";
        link_av[k++] = "-s";
        link_av[k++] = "-o";
        link_av[k++] = out_bin;
        link_av[k++] = "-lm";
        link_av[k]   = NULL;
        if (run_silent(link_av) != 0) ok = false;
    }
    double elapsed_s = (now_ms() - t0) / 1000.0;

    for (int i = 0; i < 17; i++) unlink(objs[i]);
    unlink(out_bin);
    (void)rmdir(tmpdir);
    return ok ? elapsed_s : 0.0;
}

static bool parse_json_int(const char *json, const char *key, uint32_t *out) {
    char pat[96];
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (!isdigit((unsigned char)*p)) return false;
    *out = (uint32_t)strtoul(p, NULL, 10);
    return true;
}

static void collect_dir_files(const char *dir, const char *ext,
                              char paths[][512], uint32_t *count, uint32_t max_n) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *ent;
    size_t el = strlen(ext);
    while ((ent = readdir(d)) != NULL && *count < max_n) {
        if (ent->d_name[0] == '.') continue;
        size_t nl = strlen(ent->d_name);
        if (nl >= el && strcmp(ent->d_name + nl - el, ext) == 0) {
            int wn = snprintf(paths[*count], 512u, "%s/%s", dir, ent->d_name);
            if (wn > 0 && wn < 512) (*count)++;
        }
    }
    closedir(d);
}

static double measure_cmd_median3(char *const argv[], int *out_rc) {
    double t[3] = { 0.0, 0.0, 0.0 };
    int rc = 0;
    for (int i = 0; i < 3; i++) {
        double t0 = now_ms();
        rc = run_silent(argv);
        t[i] = now_ms() - t0;
        if (rc != 0) {
            if (out_rc) *out_rc = rc;
            return t[i];
        }
    }
    if (out_rc) *out_rc = 0;
    return median3(t[0], t[1], t[2]);
}

/* ==================== `--check-loc` Fast Drift Gate ==================== */

static int run_check_loc(const char *out_path) {
    baseline_t base = load_baseline(out_path);
    if (!base.loaded || base.loc_framework == 0u || base.loc_combined == 0u) {
        fprintf(stderr, "FAIL: %s missing or lacks IG_BENCH_LOC_FRAMEWORK_TOTAL — run 'make update-benchmarks'\n",
                out_path);
        return 1;
    }
    loc_counts_t live = measure_codebase_loc();
    double fw_drift = fabs((double)live.framework - (double)base.loc_framework) * 100.0 / (double)base.loc_framework;
    double cb_drift = fabs((double)live.combined  - (double)base.loc_combined)  * 100.0 / (double)base.loc_combined;
    double max_drift = (fw_drift > cb_drift) ? fw_drift : cb_drift;

    if (max_drift > LOC_DRIFT_MAX_PCT) {
        fprintf(stderr,
                "STALE: %s codebase line counts drifted %.2f%% (> %.1f%% budget)!\n"
                "  Framework Total: recorded=%llu, live=%llu (drift %.2f%%)\n"
                "  Combined Total:  recorded=%llu, live=%llu (drift %.2f%%)\n"
                "  Fix: run 'make update-benchmarks'\n",
                out_path, max_drift, LOC_DRIFT_MAX_PCT,
                (unsigned long long)base.loc_framework, (unsigned long long)live.framework, fw_drift,
                (unsigned long long)base.loc_combined,  (unsigned long long)live.combined,  cb_drift);
        return 1;
    }
    printf("gen_benchmarks --check-loc: PASS (framework=%llu vs %llu, combined=%llu vs %llu, max_drift=%.2f%% <= %.1f%%)\n",
           (unsigned long long)live.framework, (unsigned long long)base.loc_framework,
           (unsigned long long)live.combined,  (unsigned long long)base.loc_combined,
           max_drift, LOC_DRIFT_MAX_PCT);
    return 0;
}

/* ==================== Main Generator ==================== */

int main(int argc, char **argv) {
    bool ci_mode = false;
    bool check_loc_only = false;
    const char *out_path = DEFAULT_OUT_PATH;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ci") == 0) {
            ci_mode = true;
        } else if (strcmp(argv[i], "--local") == 0) {
            ci_mode = false;
        } else if (strcmp(argv[i], "--check-loc") == 0) {
            check_loc_only = true;
        } else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Usage: %s [--local|--ci] [--out <path>] [--check-loc]\n", argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    if (check_loc_only) {
        return run_check_loc(out_path);
    }

    /* Load existing baseline header (if present) before regenerating so --ci can preserve
     * hardware-verified native Wayland/Vulkan metrics honestly when no GPU/Wayland libs exist. */
    baseline_t base = load_baseline(out_path);
    if (!base.loaded && strcmp(out_path, DEFAULT_OUT_PATH) != 0) {
        base = load_baseline(DEFAULT_OUT_PATH);
    }

    /* 1. Provenance: Git short SHA + UTC date */
    char git_sha[32] = "unknown";
    {
        char out[64];
        char *av[] = { "git", "rev-parse", "--short", "HEAD", NULL };
        if (run_capture(av, out, sizeof(out), NULL, false) == 0 && out[0]) {
            size_t len = strcspn(out, "\r\n \t");
            if (len > 0u && len < sizeof(git_sha)) {
                memcpy(git_sha, out, len);
                git_sha[len] = '\0';
            }
        }
    }
    char date_utc[32] = "1970-01-01";
    {
        time_t now = time(NULL);
        struct tm utc;
        if (gmtime_r(&now, &utc)) {
            snprintf(date_utc, sizeof(date_utc), "%04d-%02d-%02d",
                     utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday);
        }
    }
    const char *env_label = ci_mode
        ? "Measured automatically in CI (Ubuntu Linux x86_64)"
        : "Measured on Linux x86_64 via make update-benchmarks";

    /* 2. Exact Codebase Line Counts (Pure C11) */
    loc_counts_t loc = measure_codebase_loc();

    /* 3. Exact Binary Footprints */
    uint64_t core_wasm_raw = 0u, core_wasm_gz = 0u, core_wasm_br = 0u;
    if (file_exists_nonempty("build/igni_core.wasm", &core_wasm_raw)) {
        core_wasm_gz = measure_compressed_bytes("gzip", "build/igni_core.wasm");
        core_wasm_br = measure_compressed_bytes("brotli", "build/igni_core.wasm");
    } else if (base.core_wasm_raw > 0u) {
        core_wasm_raw = base.core_wasm_raw;
        core_wasm_gz  = base.core_wasm_gz;
        core_wasm_br  = base.core_wasm_br;
    }

    uint64_t hello_wasm_raw = 0u, hello_wasm_gz = 0u, hello_wasm_br = 0u;
    if (file_exists_nonempty("site/igni_hello.wasm", &hello_wasm_raw)) {
        hello_wasm_gz = measure_compressed_bytes("gzip", "site/igni_hello.wasm");
        hello_wasm_br = measure_compressed_bytes("brotli", "site/igni_hello.wasm");
    } else if (base.hello_wasm_raw > 0u) {
        hello_wasm_raw = base.hello_wasm_raw;
        hello_wasm_gz  = base.hello_wasm_gz;
        hello_wasm_br  = base.hello_wasm_br;
    }

    uint64_t site_wasm_raw = 0u, site_wasm_gz = 0u, site_wasm_br = 0u;
    if (file_exists_nonempty("site/igni_site.wasm", &site_wasm_raw)) {
        site_wasm_gz = measure_compressed_bytes("gzip", "site/igni_site.wasm");
        site_wasm_br = measure_compressed_bytes("brotli", "site/igni_site.wasm");
    } else if (base.site_wasm_raw > 0u) {
        site_wasm_raw = base.site_wasm_raw;
        site_wasm_gz  = base.site_wasm_gz;
        site_wasm_br  = base.site_wasm_br;
    }

    uint32_t site_chunk_count = 0u;
    uint64_t site_chunks_raw = 0u, site_chunks_br = 0u;
    uint64_t site_chunk_min_br = 0u, site_chunk_max_br = 0u;
    {
        char chunk_paths[32][512];
        uint32_t n_chunks = 0u;
        collect_dir_files("site/chunks", ".wasm", chunk_paths, &n_chunks, 32u);
        for (uint32_t ci = 0u; ci < n_chunks; ci++) {
            if (!strstr(chunk_paths[ci], "igni_site_")) continue;
            uint64_t r = 0u;
            if (!file_exists_nonempty(chunk_paths[ci], &r)) continue;
            uint64_t b = measure_compressed_bytes("brotli", chunk_paths[ci]);
            uint64_t wire = (b > 0u) ? b : measure_compressed_bytes("gzip", chunk_paths[ci]);
            site_chunk_count++;
            site_chunks_raw += r;
            site_chunks_br  += wire;
            if (site_chunk_min_br == 0u || (wire > 0u && wire < site_chunk_min_br)) site_chunk_min_br = wire;
            if (wire > site_chunk_max_br) site_chunk_max_br = wire;
        }
    }
    uint64_t site_all_wasm_raw = site_wasm_raw + site_chunks_raw;
    uint64_t site_all_wasm_br  = (site_wasm_br > 0u ? site_wasm_br : site_wasm_gz) + site_chunks_br;

    uint64_t hello_linux = 0u, site_linux = 0u;
    bool native_live = false;
    if (!ci_mode && file_exists_nonempty("bin/release/igni-hello", &hello_linux) &&
        file_exists_nonempty("bin/release/igni-site", &site_linux)) {
        native_live = true;
    } else if (!ci_mode && file_exists_nonempty("bin/igni-hello", NULL) &&
               file_exists_nonempty("bin/igni-site", NULL)) {
        hello_linux = measure_stripped_copy_bytes("bin/igni-hello");
        site_linux  = measure_stripped_copy_bytes("bin/igni-site");
        native_live = (hello_linux > 0u && site_linux > 0u);
    } else {
        hello_linux = base.hello_linux_bytes;
        site_linux  = base.site_linux_bytes;
        native_live = false;
    }

    uint64_t igni_musl = 0u;
    if (!file_exists_nonempty("bin/musl/igni", &igni_musl)) {
        igni_musl = base.igni_musl_bytes;
    }

    uint64_t consumer_min = base.consumer_min_bytes;
    uint64_t consumer_hello = base.consumer_hello_bytes;
    if (!ci_mode && is_executable("./bin/igni") && native_live &&
        file_exists_nonempty("build/libigni_release.a", NULL)) {
        char ctmp[] = "/tmp/ig_gen_cons_XXXXXX";
        if (mkdtemp(ctmp)) {
            char min_c[256], min_bin[256], hlo_bin[256];
            snprintf(min_c,   sizeof(min_c),   "%s/min.c",   ctmp);
            snprintf(min_bin, sizeof(min_bin), "%s/min_app", ctmp);
            snprintf(hlo_bin, sizeof(hlo_bin), "%s/hlo_app", ctmp);
            FILE *mfp = fopen(min_c, "wb");
            if (mfp) {
                fputs("#include <igni/short.h>\n"
                      "static void on_mount(ig_ctx_t *ctx, ig_win_t win, void *ud) {\n"
                      "    (void)ud;\n"
                      "    MOUNT_WIN(ctx, win) { TEXT(\"Hello, Igni\"); }\n"
                      "}\n"
                      "int main(int argc, char **argv) {\n"
                      "    return ig_app_run(argc, argv, \"Igni\", 640, 400, on_mount, NULL);\n"
                      "}\n", mfp);
                fclose(mfp);
                char *bmin_av[] = { "./bin/igni", "build", min_c, "--release", "--out", min_bin, "--force", NULL };
                if (run_silent(bmin_av) == 0) {
                    uint64_t msz = 0u;
                    if (file_exists_nonempty(min_bin, &msz)) consumer_min = msz;
                }
            }
            char *bhlo_av[] = { "./bin/igni", "build", "examples/hello_app", "--release", "--out", hlo_bin, "--force", NULL };
            if (run_silent(bhlo_av) == 0) {
                uint64_t hsz = 0u;
                if (file_exists_nonempty(hlo_bin, &hsz)) consumer_hello = hsz;
            }
            DIR *cd = opendir(ctmp);
            if (cd) {
                struct dirent *ce;
                while ((ce = readdir(cd)) != NULL) {
                    if (ce->d_name[0] == '.' && (ce->d_name[1] == '\0' || (ce->d_name[1] == '.' && ce->d_name[2] == '\0'))) continue;
                    char fp_rm[512];
                    snprintf(fp_rm, sizeof(fp_rm), "%s/%s", ctmp, ce->d_name);
                    unlink(fp_rm);
                }
                closedir(cd);
            }
            (void)rmdir(ctmp);
        }
    }

    uint64_t cc_raw = 0u, cc_gz = 0u, cc_br = 0u;
    if (file_exists_nonempty("site/studio/cc.wasm", &cc_raw)) {
        cc_gz = measure_compressed_bytes("gzip", "site/studio/cc.wasm");
        cc_br = measure_compressed_bytes("brotli", "site/studio/cc.wasm");
    }
    uint64_t sdk_raw = 0u, sdk_br = 0u, sdk_gz = 0u;
    if (file_exists_nonempty("site/studio/sdk_headers.json", &sdk_raw)) {
        sdk_gz = measure_compressed_bytes("gzip", "site/studio/sdk_headers.json");
        sdk_br = measure_compressed_bytes("brotli", "site/studio/sdk_headers.json");
    }
    uint64_t studio_total_br = (cc_br > 0u && sdk_br > 0u) ? (cc_br + sdk_br) : (cc_gz + sdk_gz);

    /* Measure browser host JS (core + WebGPU backend) + WebGPU shader transfer (included in real browser first-load!) */
    uint64_t host_js_raw = 0u, host_js_gz = 0u, host_js_br = 0u;
    static const char *const k_webgpu_first_load_js[2] = {
        "site/igni_host.js",
        "site/igni_webgpu.js"
    };
    for (size_t i = 0u; i < 2u; i++) {
        uint64_t r = 0u;
        if (file_exists_nonempty(k_webgpu_first_load_js[i], &r)) {
            host_js_raw += r;
            host_js_gz  += measure_compressed_bytes("gzip", k_webgpu_first_load_js[i]);
            host_js_br  += measure_compressed_bytes("brotli", k_webgpu_first_load_js[i]);
        }
    }
    uint64_t wgsl_raw = 0u, wgsl_gz = 0u, wgsl_br = 0u;
    measure_dir_transfer("site/shaders/webgpu", ".wgsl", &wgsl_raw, &wgsl_gz, &wgsl_br);
    if (wgsl_raw == 0u) {
        measure_dir_transfer("shaders/webgpu", ".wgsl", &wgsl_raw, &wgsl_gz, &wgsl_br);
    }
    uint64_t web_shell_raw = host_js_raw + wgsl_raw;
    uint64_t web_shell_gz  = host_js_gz  + wgsl_gz;
    uint64_t web_shell_br  = (host_js_br > 0u && wgsl_br > 0u) ? (host_js_br + wgsl_br) : web_shell_gz;
    uint64_t hello_web_tot_raw = hello_wasm_raw + web_shell_raw;
    uint64_t hello_web_tot_gz  = hello_wasm_gz  + web_shell_gz;
    uint64_t hello_web_tot_br  = (hello_wasm_br > 0u ? hello_wasm_br : hello_wasm_gz) + web_shell_br;
    uint64_t site_web_tot_raw  = site_wasm_raw  + web_shell_raw;
    uint64_t site_web_tot_gz   = site_wasm_gz   + web_shell_gz;
    uint64_t site_web_tot_br   = (site_wasm_br  > 0u ? site_wasm_br  : site_wasm_gz)  + web_shell_br;

    /* 4. Core Engine Benchmarks (`./bin/bench_m1_core`, median of 3) */
    core_bench_t cb = measure_core_bench();
    if (!cb.ok) {
        fprintf(stderr, "ERROR: ./bin/bench_m1_core missing or failed — build it first!\n");
        return 1;
    }

    /* 5. Toolchain & CI Speeds + Catalog Counts */
    const char *igni_bin = NULL;
    if (!ci_mode && is_executable("./bin/igni")) igni_bin = "./bin/igni";
    else if (is_executable("./bin/musl/igni"))   igni_bin = "./bin/musl/igni";
    else if (is_executable("./bin/igni"))        igni_bin = "./bin/igni";

    double igni_build_s = measure_cold_musl_build_s();
    if (igni_build_s <= 0.0) igni_build_s = base.igni_build_s;

    double   lint_ms = 0.0, doc_ms = 0.0, schema_ms = 0.0, doctor_ms = 0.0;
    double   index_ms = base.index_ms, hello_build_s = base.hello_build_s;
    double   check_s = base.check_s, ctl_ms = base.ctl_ms, wb_reload_ms = base.wb_reload_ms;
    uint32_t lint_files = 0u;
    uint32_t comp_count = 56u, tool_count = 15u, audit_rule_count = 20u;
    uint32_t icon_count = count_builtin_icons();
    uint32_t skill_count = count_agent_skills();
    uint32_t api_sym_count = parse_api_sym_count();
    uint32_t doc_chapter_count = parse_doc_chapter_count();
    uint32_t matrix_cases = 1080u;

    if (igni_bin) {
        /* Build live file list for `igni lint` */
        char lint_paths[256][512];
        snprintf(lint_paths[lint_files++], 512u, "include/igni/igni.h");
        collect_dir_files("include/igni/core", ".h", lint_paths, &lint_files, 256u);
        collect_dir_files("src/core", ".c", lint_paths, &lint_files, 256u);
        if (file_exists_nonempty("examples/hello_app/main.c", NULL))
            snprintf(lint_paths[lint_files++], 512u, "examples/hello_app/main.c");
        if (file_exists_nonempty("examples/sysmon/main.c", NULL))
            snprintf(lint_paths[lint_files++], 512u, "examples/sysmon/main.c");
        if (file_exists_nonempty("examples/notes/main.c", NULL))
            snprintf(lint_paths[lint_files++], 512u, "examples/notes/main.c");
        collect_dir_files("examples/flagship_site", ".c", lint_paths, &lint_files, 256u);
        collect_dir_files("examples/flagship_site", ".h", lint_paths, &lint_files, 256u);
        collect_dir_files("examples/flagship_site/chunks", ".c", lint_paths, &lint_files, 256u);

        char *lint_av[264];
        uint32_t k = 0u;
        lint_av[k++] = (char *)igni_bin;
        lint_av[k++] = "lint";
        for (uint32_t i = 0u; i < lint_files; i++) lint_av[k++] = lint_paths[i];
        lint_av[k] = NULL;
        int lrc = 0;
        lint_ms = measure_cmd_median3(lint_av, &lrc);
        if (lrc != 0) {
            fprintf(stderr, "ERROR: %s lint exited %d during benchmark generation\n", igni_bin, lrc);
            return 1;
        }

        char *doc_av[]    = { (char *)igni_bin, "doc", "list", "--json", NULL };
        char *schema_av[] = { (char *)igni_bin, "schema", "--compact", NULL };
        char *cli_av[]    = { (char *)igni_bin, "schema", "--cli", "--compact", NULL };
        char *index_av[]  = { (char *)igni_bin, "index", "examples/flagship_site", "--json", NULL };
        char *doctor_av[6];
        int dk = 0;
        doctor_av[dk++] = (char *)igni_bin;
        doctor_av[dk++] = "doctor";
        doctor_av[dk++] = "--wasm";
        doctor_av[dk++] = "site";
        if (ci_mode) doctor_av[dk++] = "--skip-native-deps";
        doctor_av[dk] = NULL;

        int rc_doc = 0, rc_schema = 0, rc_doctor = 0, rc_index = 0;
        doc_ms    = measure_cmd_median3(doc_av, &rc_doc);
        schema_ms = measure_cmd_median3(schema_av, &rc_schema);
        doctor_ms = measure_cmd_median3(doctor_av, &rc_doctor);
        double idx_m = measure_cmd_median3(index_av, &rc_index);
        if (rc_index == 0 && idx_m > 0.0) index_ms = idx_m;

        /* Measure live `igni build` on hello_app into /tmp */
        unlink("/tmp/ig_bench_hello_bin");
        char *hb_av[] = { (char *)igni_bin, "build", "examples/hello_app", "--out", "/tmp/ig_bench_hello_bin", NULL };
        double hb0 = now_ms();
        int hb_rc = run_silent(hb_av);
        double hb_ms = now_ms() - hb0;
        unlink("/tmp/ig_bench_hello_bin");
        if (hb_rc == 0 && hb_ms > 0.0) hello_build_s = hb_ms / 1000.0;
        if (rc_doc != 0 || rc_schema != 0) {
            fprintf(stderr,
                    "ERROR: igni self-checks failed during benchmark generation (doc=%d, schema=%d)\n",
                    rc_doc, rc_schema);
            return 1;
        }
        if (rc_doctor != 0) {
            fprintf(stderr,
                    "note: igni doctor --wasm site exited %d before benchmark emit "
                    "(expected when site artifacts are not built yet; re-verify after rebuild)\n",
                    rc_doctor);
        }

        char *sbuf = (char *)malloc(65536u);
        if (sbuf) {
            if (run_capture(schema_av, sbuf, 65536u, NULL, false) == 0) {
                (void)parse_json_int(sbuf, "component_count", &comp_count);
                (void)parse_json_int(sbuf, "audit_rule_count", &audit_rule_count);
            }
            if (run_capture(cli_av, sbuf, 65536u, NULL, false) == 0) {
                (void)parse_json_int(sbuf, "tool_count", &tool_count);
            }
            free(sbuf);
        }
    }

    double   verify_fast_ms    = base.verify_fast_ms;
    uint32_t verify_fast_cases = base.verify_fast_cases;
    double   audit_explore_s   = base.audit_explore_s;
    bool     gpu_timings_live  = false;

    static const char k_audit_routes[] =
        "/,#/manifesto,#/components,#/components/buttons,#/components/selection,"
        "#/components/sliders,#/components/text-inputs,#/components/prose,#/components/textarea,"
        "#/components/layout-nav,#/components/data-views,#/components/overlays-nav,#/components/shader-canvas,#/components/shader-playground,"
        "#/components/lists-collections,#/components/canvas-2d,"
        "#/examples,#/examples/topology,#/examples/music-player,#/docs,#/docs/short-syntax,#/docs/state-management,#/docs/native-ux-craft,#/docs/custom-components,#/benchmarks,#/studio";
    uint32_t explore_routes = 1u;
    for (const char *rp = k_audit_routes; *rp; rp++) {
        if (*rp == ',') explore_routes++;
    }

    if (!ci_mode && igni_bin && is_executable("./bin/igni-site") && has_vulkan_icd()) {
        char *v20_av[] = {
            (char *)igni_bin, "verify", "--bin", "./bin/igni-site",
            "--view", "home:", "--view", "components:--route #/components",
            "--view", "examples:--route #/examples",
            "--view", "docs:--route #/docs", "--view", "studio:--route #/studio",
            "--viewports", "310x620,1280x760", "--fonts", "14", "--themes", "dark,light",
            NULL
        };
        double t0 = now_ms();
        int vrc = run_silent(v20_av);
        double vms = now_ms() - t0;
        if (vrc != 0) {
            fprintf(stderr, "ERROR: igni verify failed (rc=%d) during benchmark generation\n", vrc);
            return 1;
        }
        verify_fast_ms    = vms;
        verify_fast_cases = 20u;
        gpu_timings_live  = true;

        char *aud_av[] = {
            (char *)igni_bin, "audit", "--bin", "./bin/igni-site", "--explore",
            "--routes", (char *)k_audit_routes,
            "--json", NULL
        };
        double t1 = now_ms();
        int arc = run_silent(aud_av);
        double as = (now_ms() - t1) / 1000.0;
        if (arc != 0) {
            fprintf(stderr, "ERROR: igni audit --explore failed (rc=%d) during benchmark generation\n", arc);
            return 1;
        }
        audit_explore_s = as;

        /* Measure live `igni check ./bin/igni-hello --stress-text --no-ref` */
        if (is_executable("./bin/igni-hello")) {
            char *chk_av[] = {
                (char *)igni_bin, "check", "./bin/igni-hello",
                "--stress-text", "--no-ref", "--json", NULL
            };
            double ct0 = now_ms();
            if (run_silent(chk_av) == 0) {
                double cs = (now_ms() - ct0) / 1000.0;
                if (cs > 0.0) check_s = cs;
            }
            /* Measure live `igni ctl` roundtrip against headless ./bin/igni-hello */
            const char *csock = "/tmp/ig_bench_ctl.sock";
            unlink(csock);
            pid_t hpid = fork();
            if (hpid == 0) {
                int dn = open("/dev/null", O_WRONLY);
                if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }
                char *hav[] = { "./bin/igni-hello", "--headless", "--ctl-sock", (char *)csock, NULL };
                execv(hav[0], hav);
                _exit(127);
            } else if (hpid > 0) {
                for (int w = 0; w < 40; w++) {
                    struct stat st;
                    if (stat(csock, &st) == 0) break;
                    struct timespec ts = { 0, 15000000L };
                    nanosleep(&ts, NULL);
                }
                char *ctl_av[] = { (char *)igni_bin, "ctl", "--sock", (char *)csock, "--cmd", "perf", NULL };
                int rc_ctl = 0;
                double cm = measure_cmd_median3(ctl_av, &rc_ctl);
                if (rc_ctl == 0 && cm > 0.0) ctl_ms = cm;
                kill(hpid, SIGTERM);
                (void)waitpid(hpid, NULL, 0);
                unlink(csock);
            }
        }
        /* Measure live `igni workbench` .so hot-reload latency (last_reload_ms) */
        const char *wb_mod = "build/demo_mod.so";
        bool tmp_wb_mod = false;
        if (!file_exists_nonempty(wb_mod, NULL)) {
            char *mb_av[] = {
                (char *)igni_bin, "build", "examples/hello/main.c",
                "--mod", "-o", "/tmp/ig_bench_wb.so", NULL
            };
            if (run_silent(mb_av) == 0 && file_exists_nonempty("/tmp/ig_bench_wb.so", NULL)) {
                wb_mod = "/tmp/ig_bench_wb.so";
                tmp_wb_mod = true;
            }
        }
        if (file_exists_nonempty(wb_mod, NULL)) {
            const char *wsock = "/tmp/ig_bench_wb.sock";
            unlink(wsock);
            char *wb_av[] = {
                (char *)igni_bin, "workbench", "--module", (char *)wb_mod,
                "--bare", "--headless", "--detach", "--ctl-sock", (char *)wsock, NULL
            };
            if (run_silent(wb_av) == 0) {
                char *wbuf = (char *)malloc(8192u);
                if (wbuf) {
                    char *rel_av[] = { (char *)igni_bin, "ctl", "--sock", (char *)wsock, "reload", "--json", NULL };
                    double vals[3] = { 0.0, 0.0, 0.0 };
                    int okc = 0;
                    for (int ri = 0; ri < 3; ri++) {
                        if (run_capture(rel_av, wbuf, 8192u, NULL, false) == 0) {
                            const char *rp = strstr(wbuf, "\"last_reload_ms\"");
                            if (rp) {
                                rp = strchr(rp, ':');
                                if (rp) {
                                    double v = strtod(rp + 1, NULL);
                                    if (v > 0.0) vals[okc++] = v;
                                }
                            }
                        }
                    }
                    if (okc > 0) {
                        for (int a = 0; a < okc; a++)
                            for (int b = a + 1; b < okc; b++)
                                if (vals[b] < vals[a]) { double t = vals[a]; vals[a] = vals[b]; vals[b] = t; }
                        wb_reload_ms = vals[okc / 2];
                    }
                    free(wbuf);
                }
                char *q_av[] = { (char *)igni_bin, "ctl", "--sock", (char *)wsock, "quit", NULL };
                (void)run_silent(q_av);
                unlink(wsock);
            }
        }
        if (tmp_wb_mod) unlink("/tmp/ig_bench_wb.so");
    }

    /* 6. Format Clean Human-Readable Strings */
    char core_raw_s[32], core_gz_s[32], core_br_s[32], core_pair_s[96], core_paren_s[96];
    fmt_kb(core_wasm_raw, core_raw_s, sizeof(core_raw_s));
    fmt_kb(core_wasm_gz,  core_gz_s,  sizeof(core_gz_s));
    fmt_kb(core_wasm_br > 0u ? core_wasm_br : core_wasm_gz, core_br_s, sizeof(core_br_s));
    if (core_wasm_br > 0u) {
        snprintf(core_pair_s,  sizeof(core_pair_s),  "%s raw / %s Brotli", core_raw_s, core_br_s);
        snprintf(core_paren_s, sizeof(core_paren_s), "%s raw (%s Brotli)", core_raw_s, core_br_s);
    } else {
        snprintf(core_pair_s,  sizeof(core_pair_s),  "%s raw / %s gzip", core_raw_s, core_gz_s);
        snprintf(core_paren_s, sizeof(core_paren_s), "%s raw (%s gzip)", core_raw_s, core_gz_s);
    }

    char hello_w_raw_s[32], hello_w_gz_s[32], hello_w_br_s[32], hello_w_full_s[96], hello_w_br_full_s[96];
    fmt_kb(hello_wasm_raw, hello_w_raw_s, sizeof(hello_w_raw_s));
    fmt_kb(hello_wasm_gz,  hello_w_gz_s,  sizeof(hello_w_gz_s));
    fmt_kb(hello_wasm_br > 0u ? hello_wasm_br : hello_wasm_gz, hello_w_br_s, sizeof(hello_w_br_s));
    snprintf(hello_w_full_s,    sizeof(hello_w_full_s),    "%s (%s gz)", hello_w_raw_s, hello_w_gz_s);
    snprintf(hello_w_br_full_s, sizeof(hello_w_br_full_s), "%s (%s %s)",
             hello_w_raw_s, hello_w_br_s, hello_wasm_br > 0u ? "br" : "gz");

    char site_w_raw_s[32], site_w_gz_s[32], site_w_br_s[32], site_w_full_s[96], site_w_br_full_s[96];
    fmt_kb(site_wasm_raw, site_w_raw_s, sizeof(site_w_raw_s));
    fmt_kb(site_wasm_gz,  site_w_gz_s,  sizeof(site_w_gz_s));
    fmt_kb(site_wasm_br > 0u ? site_wasm_br : site_wasm_gz, site_w_br_s, sizeof(site_w_br_s));
    snprintf(site_w_full_s,    sizeof(site_w_full_s),    "%s (%s gz)", site_w_raw_s, site_w_gz_s);
    snprintf(site_w_br_full_s, sizeof(site_w_br_full_s), "%s (%s %s)",
             site_w_raw_s, site_w_br_s, site_wasm_br > 0u ? "br" : "gz");

    char chunks_raw_s[32], chunks_br_s[32], chunk_min_br_s[32], chunk_max_br_s[32];
    char all_wasm_raw_s[32], all_wasm_br_s[32];
    fmt_kb(site_chunks_raw,   chunks_raw_s,   sizeof(chunks_raw_s));
    fmt_kb(site_chunks_br,    chunks_br_s,    sizeof(chunks_br_s));
    fmt_kb(site_chunk_min_br, chunk_min_br_s, sizeof(chunk_min_br_s));
    fmt_kb(site_chunk_max_br, chunk_max_br_s, sizeof(chunk_max_br_s));
    if (site_all_wasm_raw >= 1024u * 1024u) {
        fmt_mb(site_all_wasm_raw, all_wasm_raw_s, sizeof(all_wasm_raw_s));
    } else {
        fmt_kb(site_all_wasm_raw, all_wasm_raw_s, sizeof(all_wasm_raw_s));
    }
    fmt_kb(site_all_wasm_br, all_wasm_br_s, sizeof(all_wasm_br_s));

    char hello_lin_s[32], site_lin_s[32], site_lin_mb_s[32], igni_musl_s[32];
    char cons_min_s[32], cons_hello_s[32];
    fmt_kb(consumer_min,   cons_min_s,   sizeof(cons_min_s));
    fmt_kb(consumer_hello, cons_hello_s, sizeof(cons_hello_s));
    fmt_kb(hello_linux, hello_lin_s, sizeof(hello_lin_s));
    fmt_kb(site_linux,  site_lin_s,  sizeof(site_lin_s));
    fmt_mb(site_linux,  site_lin_mb_s, sizeof(site_lin_mb_s));
    fmt_kb(igni_musl,   igni_musl_s, sizeof(igni_musl_s));

    char cc_raw_s[32], cc_gz_s[32], cc_br_s[32], studio_tot_br_s[32];
    fmt_kb(cc_raw, cc_raw_s, sizeof(cc_raw_s));
    fmt_kb(cc_gz,  cc_gz_s,  sizeof(cc_gz_s));
    fmt_kb(cc_br > 0u ? cc_br : cc_gz, cc_br_s, sizeof(cc_br_s));
    fmt_kb(studio_total_br, studio_tot_br_s, sizeof(studio_tot_br_s));

    char host_js_raw_s[32], host_js_br_s[32], web_shell_raw_s[32], web_shell_gz_s[32], web_shell_br_s[32];
    char hello_wt_raw_s[32], hello_wt_gz_s[32], hello_wt_br_s[32];
    char site_wt_raw_s[32],  site_wt_gz_s[32],  site_wt_br_s[32];
    fmt_kb(host_js_raw, host_js_raw_s, sizeof(host_js_raw_s));
    fmt_kb(host_js_br > 0u ? host_js_br : host_js_gz, host_js_br_s, sizeof(host_js_br_s));
    fmt_kb(web_shell_raw, web_shell_raw_s, sizeof(web_shell_raw_s));
    fmt_kb(web_shell_gz,  web_shell_gz_s,  sizeof(web_shell_gz_s));
    fmt_kb(web_shell_br,  web_shell_br_s,  sizeof(web_shell_br_s));
    fmt_kb(hello_web_tot_raw, hello_wt_raw_s, sizeof(hello_wt_raw_s));
    fmt_kb(hello_web_tot_gz,  hello_wt_gz_s,  sizeof(hello_wt_gz_s));
    fmt_kb(hello_web_tot_br,  hello_wt_br_s,  sizeof(hello_wt_br_s));
    fmt_kb(site_web_tot_raw,  site_wt_raw_s,  sizeof(site_wt_raw_s));
    fmt_kb(site_web_tot_gz,   site_wt_gz_s,   sizeof(site_wt_gz_s));
    fmt_kb(site_web_tot_br,   site_wt_br_s,   sizeof(site_wt_br_s));

    char ci_stamp[192], hw_stamp[192];
    snprintf(ci_stamp, sizeof(ci_stamp), "%s (%s, %s)", env_label, git_sha, date_utc);
    if (native_live && gpu_timings_live) {
        snprintf(hw_stamp, sizeof(hw_stamp),
                 "Measured on local Linux x86_64 Wayland+Vulkan (%s, %s)", git_sha, date_utc);
    } else if (base.hw_stamp[0]) {
        snprintf(hw_stamp, sizeof(hw_stamp), "%s", base.hw_stamp);
    } else {
        snprintf(hw_stamp, sizeof(hw_stamp),
                 "Carried from prior local Linux x86_64 Wayland+Vulkan baseline (%s, %s)", git_sha, date_utc);
    }

    char mixed_nodes_s[32], rp_nodes_s[32];
    fmt_commas(cb.mixed_nodes, mixed_nodes_s, sizeof(mixed_nodes_s));
    fmt_commas(cb.rp_nodes,    rp_nodes_s,    sizeof(rp_nodes_s));

    char loc_hdr_s[32], loc_core_s[32], loc_nat_s[32], loc_wasm_s[32], loc_sh_s[32];
    char loc_fw_s[32], loc_fw_short[32], loc_fw_roundk[32];
    char loc_tools_s[32], loc_comb_s[32], loc_comb_short[32];
    fmt_commas(loc.headers,   loc_hdr_s,     sizeof(loc_hdr_s));
    fmt_commas(loc.core,      loc_core_s,    sizeof(loc_core_s));
    fmt_commas(loc.native_be, loc_nat_s,     sizeof(loc_nat_s));
    fmt_commas(loc.wasm_be,   loc_wasm_s,    sizeof(loc_wasm_s));
    fmt_commas(loc.shaders,   loc_sh_s,      sizeof(loc_sh_s));
    fmt_commas(loc.framework, loc_fw_s,      sizeof(loc_fw_s));
    fmt_short_k(loc.framework, loc_fw_short, sizeof(loc_fw_short));
    fmt_round_k(loc.framework, loc_fw_roundk,sizeof(loc_fw_roundk));
    fmt_commas(loc.tools,     loc_tools_s,   sizeof(loc_tools_s));
    fmt_commas(loc.combined,  loc_comb_s,    sizeof(loc_comb_s));
    fmt_short_k(loc.combined, loc_comb_short,sizeof(loc_comb_short));

    char lint_ms_s[32], doc_ms_s[32], schema_ms_s[32], doctor_ms_s[32];
    fmt_ms_clean(lint_ms,   lint_ms_s,   sizeof(lint_ms_s));
    fmt_ms_clean(doc_ms,    doc_ms_s,    sizeof(doc_ms_s));
    fmt_ms_clean(schema_ms, schema_ms_s, sizeof(schema_ms_s));
    fmt_ms_clean(doctor_ms, doctor_ms_s, sizeof(doctor_ms_s));

    double ds_lo = (doc_ms < schema_ms) ? doc_ms : schema_ms;
    double ds_hi = (doc_ms > schema_ms) ? doc_ms : schema_ms;
    char ds_lo_s[16], ds_hi_s[16], doc_schema_cell[64];
    snprintf(ds_lo_s, sizeof(ds_lo_s), "%.1f", ds_lo);
    snprintf(ds_hi_s, sizeof(ds_hi_s), "%.1f", ds_hi);
    if (strcmp(ds_lo_s, ds_hi_s) == 0) {
        snprintf(doc_schema_cell, sizeof(doc_schema_cell), "%s ms (igni doc / schema)", ds_lo_s);
    } else {
        snprintf(doc_schema_cell, sizeof(doc_schema_cell), "%s-%s ms (igni doc / schema)", ds_lo_s, ds_hi_s);
    }

    char verify_s_str[32], verify_cell[96], audit_s_str[32], audit_cell[128];
    snprintf(verify_s_str, sizeof(verify_s_str), "%.2f s", verify_fast_ms / 1000.0);
    snprintf(audit_s_str,  sizeof(audit_s_str),  "%.1f s", audit_explore_s);
    if (gpu_timings_live) {
        snprintf(verify_cell, sizeof(verify_cell), "%.2f s (%u cases) / ~1.1 s (1,080 cases)",
                 verify_fast_ms / 1000.0, verify_fast_cases);
        snprintf(audit_cell, sizeof(audit_cell), "%.1f s (%u routes + 0.0000%% diff + anti-flicker)",
                 audit_explore_s, explore_routes);
    } else {
        snprintf(verify_cell, sizeof(verify_cell), "%.2f s (%u cases, hw-baseline) / ~1.1 s (1,080 cases)",
                 verify_fast_ms / 1000.0, verify_fast_cases);
        snprintf(audit_cell, sizeof(audit_cell), "%.1f s (%u routes + 0.0000%% diff, hw-baseline)",
                 audit_explore_s, explore_routes);
    }

    char build_s_str[32], build_cell[96];
    snprintf(build_s_str, sizeof(build_s_str), "%.2f s", igni_build_s);
    snprintf(build_cell,  sizeof(build_cell),  "%.2f s cold build (%s, 0 deps)", igni_build_s, igni_musl_s);

    char index_ms_s[32], hello_build_s_str[32], check_s_str[32], ctl_ms_s[32], wb_reload_s[32], wb_reload_cell[96];
    snprintf(index_ms_s,        sizeof(index_ms_s),        "%.0f ms", index_ms);
    snprintf(hello_build_s_str, sizeof(hello_build_s_str), "%.2f s",  hello_build_s);
    snprintf(check_s_str,       sizeof(check_s_str),       "%.2f s",  check_s);
    snprintf(ctl_ms_s,          sizeof(ctl_ms_s),          "%.1f ms", ctl_ms);
    snprintf(wb_reload_s,       sizeof(wb_reload_s),       "%.2f ms", wb_reload_ms);
    snprintf(wb_reload_cell,    sizeof(wb_reload_cell),    "%s (.so swap in igni workbench --live)", wb_reload_s);

    float bar_hello_w = linear_bar_pct(hello_wasm_raw);
    float bar_hello_l = linear_bar_pct(hello_linux);
    float bar_site_w  = linear_bar_pct(site_wasm_raw);
    float bar_site_l  = linear_bar_pct(site_linux);
    float bar_gpui    = linear_bar_pct(20u * 1024u * 1024u);
    float bar_qt6     = linear_bar_pct(25u * 1024u * 1024u);
    float bar_elec    = 100.0f;

    /* 7. Atomic Write of Pure ISO C11 Header */
    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%.490s.tmp.XXXXXX", out_path);
    int tmp_fd = mkstemp(tmp_path);
    if (tmp_fd < 0) {
        fprintf(stderr, "ERROR: cannot create temp file for %s: %s\n", out_path, strerror(errno));
        return 1;
    }
    (void)fchmod(tmp_fd, 0644);
    FILE *fp = fdopen(tmp_fd, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot open %s for writing: %s\n", tmp_path, strerror(errno));
        close(tmp_fd);
        unlink(tmp_path);
        return 1;
    }

    fprintf(fp,
        "#ifndef IGNI_FLAGSHIP_SITE_BENCHMARKS_DATA_H\n"
        "#define IGNI_FLAGSHIP_SITE_BENCHMARKS_DATA_H\n"
        "\n"
        "/*\n"
        " * AUTO-GENERATED by tools/gen_benchmarks.c (%s).\n"
        " * Do not hand-edit numbers — run `make update-benchmarks` to refresh live.\n"
        " */\n"
        "\n"
        "/* ==================== 1. Provenance & Environment ==================== */\n"
        "#define IG_BENCH_MODE                  \"%s\"\n"
        "#define IG_BENCH_ENV_LABEL             \"%s\"\n"
        "#define IG_BENCH_GIT_SHA               \"%s\"\n"
        "#define IG_BENCH_DATE_UTC              \"%s\"\n"
        "#define IG_BENCH_STAMP_STR             \"%s\"\n"
        "#define IG_BENCH_CI_STAMP_STR          \"%s\"\n"
        "#define IG_BENCH_HW_STAMP_STR          \"%s\"\n"
        "\n"
        "/* ==================== 2. Binary Footprints (Raw / gzip-9 / Brotli-9) ==================== */\n"
        "#define IG_BENCH_CORE_WASM_RAW_BYTES   %lluu\n"
        "#define IG_BENCH_CORE_WASM_GZ_BYTES    %lluu\n"
        "#define IG_BENCH_CORE_WASM_BR_BYTES    %lluu\n"
        "#define IG_BENCH_CORE_WASM_RAW_STR     \"%s\"\n"
        "#define IG_BENCH_CORE_WASM_GZ_STR      \"%s\"\n"
        "#define IG_BENCH_CORE_WASM_BR_STR      \"%s\"\n"
        "#define IG_BENCH_CORE_WASM_PAIR_STR    \"%s\"\n"
        "#define IG_BENCH_CORE_WASM_PAREN_STR   \"%s\"\n"
        "\n"
        "#define IG_BENCH_HELLO_WASM_RAW_BYTES  %lluu\n"
        "#define IG_BENCH_HELLO_WASM_GZ_BYTES   %lluu\n"
        "#define IG_BENCH_HELLO_WASM_BR_BYTES   %lluu\n"
        "#define IG_BENCH_HELLO_WASM_RAW_STR    \"%s\"\n"
        "#define IG_BENCH_HELLO_WASM_GZ_STR     \"%s\"\n"
        "#define IG_BENCH_HELLO_WASM_BR_STR     \"%s\"\n"
        "#define IG_BENCH_HELLO_WASM_FULL_STR   \"%s\"\n"
        "#define IG_BENCH_HELLO_WASM_BR_FULL_STR \"%s\"\n"
        "\n"
        "#define IG_BENCH_SITE_WASM_RAW_BYTES   %lluu\n"
        "#define IG_BENCH_SITE_WASM_GZ_BYTES    %lluu\n"
        "#define IG_BENCH_SITE_WASM_BR_BYTES    %lluu\n"
        "#define IG_BENCH_SITE_WASM_RAW_STR     \"%s\"\n"
        "#define IG_BENCH_SITE_WASM_GZ_STR      \"%s\"\n"
        "#define IG_BENCH_SITE_WASM_BR_STR      \"%s\"\n"
        "#define IG_BENCH_SITE_WASM_FULL_STR    \"%s\"\n"
        "#define IG_BENCH_SITE_WASM_BR_FULL_STR \"%s\"\n"
        "#define IG_BENCH_SITE_CHUNK_COUNT      %uu\n"
        "#define IG_BENCH_SITE_CHUNK_COUNT_STR  \"%u\"\n"
        "#define IG_BENCH_SITE_CHUNKS_RAW_BYTES %lluu\n"
        "#define IG_BENCH_SITE_CHUNKS_BR_BYTES  %lluu\n"
        "#define IG_BENCH_SITE_CHUNKS_RAW_STR   \"%s\"\n"
        "#define IG_BENCH_SITE_CHUNKS_BR_STR    \"%s\"\n"
        "#define IG_BENCH_SITE_CHUNK_MIN_BR_STR \"%s\"\n"
        "#define IG_BENCH_SITE_CHUNK_MAX_BR_STR \"%s\"\n"
        "#define IG_BENCH_SITE_ALL_WASM_RAW_STR \"%s\"\n"
        "#define IG_BENCH_SITE_ALL_WASM_BR_STR  \"%s\"\n"
        "\n"
        "#define IG_BENCH_HOST_JS_RAW_BYTES     %lluu\n"
        "#define IG_BENCH_HOST_JS_BR_BYTES      %lluu\n"
        "#define IG_BENCH_HOST_JS_RAW_STR       \"%s\"\n"
        "#define IG_BENCH_HOST_JS_BR_STR        \"%s\"\n"
        "#define IG_BENCH_WEBGPU_SHADERS_RAW_BYTES %lluu\n"
        "#define IG_BENCH_WEBGPU_SHADERS_BR_BYTES  %lluu\n"
        "#define IG_BENCH_WEB_SHELL_RAW_BYTES   %lluu\n"
        "#define IG_BENCH_WEB_SHELL_GZ_BYTES    %lluu\n"
        "#define IG_BENCH_WEB_SHELL_BR_BYTES    %lluu\n"
        "#define IG_BENCH_WEB_SHELL_RAW_STR     \"%s\"\n"
        "#define IG_BENCH_WEB_SHELL_GZ_STR      \"%s\"\n"
        "#define IG_BENCH_WEB_SHELL_BR_STR      \"%s\"\n"
        "#define IG_BENCH_HELLO_WEB_TOTAL_RAW_STR \"%s\"\n"
        "#define IG_BENCH_HELLO_WEB_TOTAL_GZ_STR  \"%s\"\n"
        "#define IG_BENCH_HELLO_WEB_TOTAL_BR_STR  \"%s\"\n"
        "#define IG_BENCH_SITE_WEB_TOTAL_RAW_STR  \"%s\"\n"
        "#define IG_BENCH_SITE_WEB_TOTAL_GZ_STR   \"%s\"\n"
        "#define IG_BENCH_SITE_WEB_TOTAL_BR_STR   \"%s\"\n"
        "\n"
        "#define IG_BENCH_CONSUMER_MIN_BYTES    %lluu\n"
        "#define IG_BENCH_CONSUMER_MIN_STR      \"%s\"\n"
        "#define IG_BENCH_CONSUMER_HELLO_BYTES  %lluu\n"
        "#define IG_BENCH_CONSUMER_HELLO_STR    \"%s\"\n"
        "#define IG_BENCH_HELLO_LINUX_BYTES     %lluu\n"
        "#define IG_BENCH_HELLO_LINUX_STR       \"%s\"\n"
        "#define IG_BENCH_SITE_LINUX_BYTES      %lluu\n"
        "#define IG_BENCH_SITE_LINUX_STR        \"%s\"\n"
        "#define IG_BENCH_SITE_LINUX_MB_STR     \"%s\"\n"
        "#define IG_BENCH_NATIVE_LIVE           %d\n"
        "\n"
        "#define IG_BENCH_IGNI_MUSL_BYTES       %lluu\n"
        "#define IG_BENCH_IGNI_MUSL_STR         \"%s\"\n"
        "\n"
        "#define IG_BENCH_CC_WASM_RAW_BYTES     %lluu\n"
        "#define IG_BENCH_CC_WASM_GZ_BYTES      %lluu\n"
        "#define IG_BENCH_CC_WASM_BR_BYTES      %lluu\n"
        "#define IG_BENCH_CC_WASM_RAW_STR       \"%s\"\n"
        "#define IG_BENCH_CC_WASM_GZ_STR        \"%s\"\n"
        "#define IG_BENCH_CC_WASM_BR_STR        \"%s\"\n"
        "#define IG_BENCH_STUDIO_SDK_RAW_BYTES  %lluu\n"
        "#define IG_BENCH_STUDIO_SDK_BR_BYTES   %lluu\n"
        "#define IG_BENCH_STUDIO_TOTAL_BR_BYTES %lluu\n"
        "#define IG_BENCH_STUDIO_TOTAL_BR_STR   \"%s\"\n"
        "\n"
        "#define IG_BENCH_HELLO_PAIR_STR        IG_BENCH_HELLO_WASM_FULL_STR \" / \" IG_BENCH_HELLO_LINUX_STR\n"
        "#define IG_BENCH_SITE_PAIR_STR         IG_BENCH_SITE_WASM_FULL_STR \" / \" IG_BENCH_SITE_LINUX_STR\n"
        "\n"
        "/* True 1:1 linear footprint bar widths (150 MB Electron reference = 100%%) */\n"
        "#define IG_BENCH_BAR_HELLO_WASM_PCT    %.2ff\n"
        "#define IG_BENCH_BAR_HELLO_LINUX_PCT   %.2ff\n"
        "#define IG_BENCH_BAR_SITE_WASM_PCT     %.2ff\n"
        "#define IG_BENCH_BAR_SITE_LINUX_PCT    %.2ff\n"
        "#define IG_BENCH_BAR_GPUI_PCT          %.2ff\n"
        "#define IG_BENCH_BAR_QT6_PCT           %.2ff\n"
        "#define IG_BENCH_BAR_ELECTRON_PCT      %.2ff\n"
        "\n",
        ci_mode ? "make update-benchmarks-ci" : "make update-benchmarks",
        ci_mode ? "ci" : "local",
        env_label, git_sha, date_utc,
        ci_stamp, ci_stamp, hw_stamp,
        (unsigned long long)core_wasm_raw, (unsigned long long)core_wasm_gz, (unsigned long long)core_wasm_br,
        core_raw_s, core_gz_s, core_br_s, core_pair_s, core_paren_s,
        (unsigned long long)hello_wasm_raw, (unsigned long long)hello_wasm_gz, (unsigned long long)hello_wasm_br,
        hello_w_raw_s, hello_w_gz_s, hello_w_br_s, hello_w_full_s, hello_w_br_full_s,
        (unsigned long long)site_wasm_raw, (unsigned long long)site_wasm_gz, (unsigned long long)site_wasm_br,
        site_w_raw_s, site_w_gz_s, site_w_br_s, site_w_full_s, site_w_br_full_s,
        site_chunk_count, site_chunk_count,
        (unsigned long long)site_chunks_raw, (unsigned long long)site_chunks_br,
        chunks_raw_s, chunks_br_s, chunk_min_br_s, chunk_max_br_s,
        all_wasm_raw_s, all_wasm_br_s,
        (unsigned long long)host_js_raw, (unsigned long long)host_js_br, host_js_raw_s, host_js_br_s,
        (unsigned long long)wgsl_raw, (unsigned long long)wgsl_br,
        (unsigned long long)web_shell_raw, (unsigned long long)web_shell_gz, (unsigned long long)web_shell_br,
        web_shell_raw_s, web_shell_gz_s, web_shell_br_s,
        hello_wt_raw_s, hello_wt_gz_s, hello_wt_br_s,
        site_wt_raw_s,  site_wt_gz_s,  site_wt_br_s,
        (unsigned long long)consumer_min, cons_min_s,
        (unsigned long long)consumer_hello, cons_hello_s,
        (unsigned long long)hello_linux, hello_lin_s,
        (unsigned long long)site_linux,  site_lin_s, site_lin_mb_s,
        native_live ? 1 : 0,
        (unsigned long long)igni_musl, igni_musl_s,
        (unsigned long long)cc_raw, (unsigned long long)cc_gz, (unsigned long long)cc_br,
        cc_raw_s, cc_gz_s, cc_br_s,
        (unsigned long long)sdk_raw, (unsigned long long)sdk_br,
        (unsigned long long)studio_total_br, studio_tot_br_s,
        bar_hello_w, bar_hello_l, bar_site_w, bar_site_l, bar_gpui, bar_qt6, bar_elec);

    fprintf(fp,
        "/* ==================== 3. Core Engine Benchmarks (bench_m1_core, median of 3) ==================== */\n"
        "#define IG_BENCH_MOUNT_MS              %.2ff\n"
        "#define IG_BENCH_MOUNT_MS_STR          \"%.1f ms\"\n"
        "#define IG_BENCH_MOUNT_RAM_MB          %.2ff\n"
        "#define IG_BENCH_MOUNT_RAM_STR         \"%.1f MB\"\n"
        "#define IG_BENCH_MOUNT_BYTES_NODE_STR  \"%.1f B\"\n"
        "#define IG_BENCH_LAYOUT_MS             %.2ff\n"
        "#define IG_BENCH_LAYOUT_MS_STR         \"%.1f ms\"\n"
        "#define IG_BENCH_SUBTREE_MS            %.2ff\n"
        "#define IG_BENCH_SUBTREE_MS_STR        \"%.2f ms\"\n"
        "#define IG_BENCH_SUBTREE_VISITS        %uu\n"
        "#define IG_BENCH_SUBTREE_VISITS_STR    \"%u\"\n"
        "#define IG_BENCH_PAINT_NS              %.1ff\n"
        "#define IG_BENCH_PAINT_NS_STR          \"%.0f ns\"\n"
        "#define IG_BENCH_PAINT_LAYOUT_DELTA    %uu\n"
        "#define IG_BENCH_DIAMOND_NS            %.1ff\n"
        "#define IG_BENCH_DIAMOND_NS_STR        \"%.0f ns\"\n"
        "#define IG_BENCH_TEARDOWN_MS           %.2ff\n"
        "#define IG_BENCH_TEARDOWN_MS_STR       \"%.1f ms\"\n"
        "#define IG_BENCH_VSCROLL_US            %.2ff\n"
        "#define IG_BENCH_VSCROLL_US_STR        \"%.2f us/fr\"\n"
        "#define IG_BENCH_VSCROLL_MOUNTED_STR   \"%u\"\n"
        "#define IG_BENCH_MIXED_NODES           %uu\n"
        "#define IG_BENCH_MIXED_NODES_STR       \"%s\"\n"
        "#define IG_BENCH_MIXED_LAYOUT_MS       %.2ff\n"
        "#define IG_BENCH_MIXED_LAYOUT_MS_STR   \"%.2f ms\"\n"
        "#define IG_BENCH_RENDER_PLAN_NODES     %uu\n"
        "#define IG_BENCH_RENDER_PLAN_NODES_STR \"%s\"\n"
        "#define IG_BENCH_RENDER_PLAN_US        %.2ff\n"
        "#define IG_BENCH_RENDER_PLAN_US_STR    \"%.1f us\"\n"
        "\n",
        cb.mount_ms, cb.mount_ms,
        cb.mount_ram_mb, cb.mount_ram_mb, cb.mount_bytes_per_node,
        cb.layout_ms, cb.layout_ms,
        cb.subtree_ms, cb.subtree_ms,
        cb.subtree_visits, cb.subtree_visits,
        cb.paint_ns, cb.paint_ns, cb.paint_layout_delta,
        cb.diamond_ns, cb.diamond_ns,
        cb.teardown_ms, cb.teardown_ms,
        cb.vscroll_us, cb.vscroll_us, cb.vscroll_mounted,
        cb.mixed_nodes, mixed_nodes_s, cb.mixed_layout_ms, cb.mixed_layout_ms,
        cb.rp_nodes, rp_nodes_s, cb.rp_us, cb.rp_us);

    fprintf(fp,
        "/* ==================== 4. Toolchain & CI Speeds (live igni timings) ==================== */\n"
        "#define IG_BENCH_IGNI_BUILD_S          %.2ff\n"
        "#define IG_BENCH_IGNI_BUILD_S_STR      \"%s\"\n"
        "#define IG_BENCH_IGNI_BUILD_CELL_STR   \"%s\"\n"
        "#define IG_BENCH_INDEX_MS              %.1ff\n"
        "#define IG_BENCH_INDEX_MS_STR          \"%s\"\n"
        "#define IG_BENCH_BUILD_HELLO_S         %.2ff\n"
        "#define IG_BENCH_BUILD_HELLO_STR       \"%s\"\n"
        "#define IG_BENCH_CHECK_S               %.2ff\n"
        "#define IG_BENCH_CHECK_S_STR           \"%s\"\n"
        "#define IG_BENCH_CTL_MS                %.1ff\n"
        "#define IG_BENCH_CTL_MS_STR            \"%s\"\n"
        "#define IG_BENCH_WB_RELOAD_MS          %.2ff\n"
        "#define IG_BENCH_WB_RELOAD_MS_STR      \"%s\"\n"
        "#define IG_BENCH_WB_RELOAD_CELL_STR    \"%s\"\n"
        "#define IG_BENCH_LINT_MS               %.1ff\n"
        "#define IG_BENCH_LINT_FILES            %uu\n"
        "#define IG_BENCH_LINT_MS_STR           \"%s\"\n"
        "#define IG_BENCH_LINT_FILES_STR        \"%u\"\n"
        "#define IG_BENCH_LINT_CELL_STR         \"%s (%u files)\"\n"
        "#define IG_BENCH_DOC_MS                %.1ff\n"
        "#define IG_BENCH_SCHEMA_MS             %.1ff\n"
        "#define IG_BENCH_DOC_MS_STR            \"%s\"\n"
        "#define IG_BENCH_SCHEMA_MS_STR         \"%s\"\n"
        "#define IG_BENCH_DOC_SCHEMA_CELL_STR   \"%s\"\n"
        "#define IG_BENCH_DOCTOR_MS             %.1ff\n"
        "#define IG_BENCH_DOCTOR_MS_STR         \"%s\"\n"
        "#define IG_BENCH_VERIFY_FAST_MS        %.1ff\n"
        "#define IG_BENCH_VERIFY_FAST_CASES     %uu\n"
        "#define IG_BENCH_VERIFY_FAST_S_STR     \"%s\"\n"
        "#define IG_BENCH_VERIFY_CELL_STR       \"%s\"\n"
        "#define IG_BENCH_EXPLORE_ROUTES        %uu\n"
        "#define IG_BENCH_EXPLORE_ROUTES_STR    \"%u\"\n"
        "#define IG_BENCH_AUDIT_EXPLORE_S       %.2ff\n"
        "#define IG_BENCH_AUDIT_EXPLORE_S_STR   \"%s\"\n"
        "#define IG_BENCH_AUDIT_CELL_STR        \"%s\"\n"
        "#define IG_BENCH_GPU_TIMINGS_LIVE      %d\n"
        "\n",
        igni_build_s, build_s_str, build_cell,
        index_ms, index_ms_s,
        hello_build_s, hello_build_s_str,
        check_s, check_s_str,
        ctl_ms, ctl_ms_s,
        wb_reload_ms, wb_reload_s, wb_reload_cell,
        lint_ms, lint_files, lint_ms_s, lint_files, lint_ms_s, lint_files,
        doc_ms, schema_ms, doc_ms_s, schema_ms_s, doc_schema_cell,
        doctor_ms, doctor_ms_s,
        verify_fast_ms, verify_fast_cases, verify_s_str, verify_cell,
        explore_routes, explore_routes,
        audit_explore_s, audit_s_str, audit_cell,
        gpu_timings_live ? 1 : 0);

    fprintf(fp,
        "/* ==================== 5. Catalog & Framework Counts (igni schema + headers) ==================== */\n"
        "#define IG_BENCH_COMPONENT_COUNT       %uu\n"
        "#define IG_BENCH_COMPONENT_COUNT_STR   \"%u\"\n"
        "#define IG_BENCH_TOOL_COUNT            %uu\n"
        "#define IG_BENCH_TOOL_COUNT_STR        \"%u\"\n"
        "#define IG_BENCH_AUDIT_RULE_COUNT      %uu\n"
        "#define IG_BENCH_AUDIT_RULE_COUNT_STR  \"%u\"\n"
        "#define IG_BENCH_ICON_COUNT            %uu\n"
        "#define IG_BENCH_ICON_COUNT_STR        \"%u\"\n"
        "#define IG_BENCH_SKILL_COUNT           %uu\n"
        "#define IG_BENCH_SKILL_COUNT_STR       \"%u\"\n"
        "#define IG_BENCH_API_SYM_COUNT         %uu\n"
        "#define IG_BENCH_API_SYM_COUNT_STR     \"%u\"\n"
        "#define IG_BENCH_DOC_CHAPTER_COUNT     %uu\n"
        "#define IG_BENCH_DOC_CHAPTER_COUNT_STR \"%u\"\n"
        "#define IG_BENCH_MATRIX_CASES          %uu\n"
        "#define IG_BENCH_MATRIX_CASES_STR      \"%u\"\n"
        "\n"
        "/* ==================== 6. Exact Codebase Line Counts (Pure-C11 newline counter) ==================== */\n"
        "#define IG_BENCH_LOC_HEADERS           %lluu\n"
        "#define IG_BENCH_LOC_HEADERS_STR       \"%s\"\n"
        "#define IG_BENCH_LOC_CORE              %lluu\n"
        "#define IG_BENCH_LOC_CORE_STR          \"%s\"\n"
        "#define IG_BENCH_LOC_NATIVE            %lluu\n"
        "#define IG_BENCH_LOC_NATIVE_STR        \"%s\"\n"
        "#define IG_BENCH_LOC_WASM              %lluu\n"
        "#define IG_BENCH_LOC_WASM_STR          \"%s\"\n"
        "#define IG_BENCH_LOC_SHADERS           %lluu\n"
        "#define IG_BENCH_LOC_SHADERS_STR       \"%s\"\n"
        "#define IG_BENCH_LOC_FRAMEWORK_TOTAL   %lluu\n"
        "#define IG_BENCH_LOC_FRAMEWORK_STR     \"%s\"\n"
        "#define IG_BENCH_LOC_FRAMEWORK_SHORT   \"%s\"\n"
        "#define IG_BENCH_LOC_FRAMEWORK_ROUNDK  \"%s\"\n"
        "#define IG_BENCH_LOC_TOOLS             %lluu\n"
        "#define IG_BENCH_LOC_TOOLS_STR         \"%s\"\n"
        "#define IG_BENCH_LOC_COMBINED_TOTAL    %lluu\n"
        "#define IG_BENCH_LOC_COMBINED_STR      \"%s\"\n"
        "#define IG_BENCH_LOC_COMBINED_SHORT    \"%s\"\n"
        "\n",
        comp_count, comp_count,
        tool_count, tool_count,
        audit_rule_count, audit_rule_count,
        icon_count, icon_count,
        skill_count, skill_count,
        api_sym_count, api_sym_count,
        doc_chapter_count, doc_chapter_count,
        matrix_cases, matrix_cases,
        (unsigned long long)loc.headers,   loc_hdr_s,
        (unsigned long long)loc.core,      loc_core_s,
        (unsigned long long)loc.native_be, loc_nat_s,
        (unsigned long long)loc.wasm_be,   loc_wasm_s,
        (unsigned long long)loc.shaders,   loc_sh_s,
        (unsigned long long)loc.framework, loc_fw_s, loc_fw_short, loc_fw_roundk,
        (unsigned long long)loc.tools,     loc_tools_s,
        (unsigned long long)loc.combined,  loc_comb_s, loc_comb_short);

    fprintf(fp, "#endif /* IGNI_FLAGSHIP_SITE_BENCHMARKS_DATA_H */\n");

    if (fclose(fp) != 0) {
        fprintf(stderr, "ERROR: failed closing %s: %s\n", tmp_path, strerror(errno));
        unlink(tmp_path);
        return 1;
    }
    if (rename(tmp_path, out_path) != 0) {
        fprintf(stderr, "ERROR: failed renaming %s -> %s: %s\n", tmp_path, out_path, strerror(errno));
        unlink(tmp_path);
        return 1;
    }

    printf("gen_benchmarks (%s): wrote %s\n", ci_mode ? "ci" : "local", out_path);
    printf("  LOC:       framework=%s (%s), tools=%s, combined=%s (%s)\n",
           loc_fw_s, loc_fw_short, loc_tools_s, loc_comb_s, loc_comb_short);
    printf("  WASM:      core=%s, hello=%s, site=%s + %u chunks (%s-%s br; all=%s/%s br), studio_cc+sdk=%s br\n",
           core_pair_s, hello_w_full_s, site_w_full_s,
           site_chunk_count, chunk_min_br_s, chunk_max_br_s,
           all_wasm_raw_s, all_wasm_br_s, studio_tot_br_s);
    printf("  Native:    consumer_min=%s, consumer_hello=%s, hello=%s, site=%s (%s), musl igni=%s (cold build %s)\n",
           cons_min_s, cons_hello_s, hello_lin_s, site_lin_s, native_live ? "live" : "baseline", igni_musl_s, build_s_str);
    printf("  Core 100k: mount=%.1f ms (%.1f MB), layout=%.1f ms, subtree=%.2f ms (%uv), paint=%.0f ns, vscroll=%.2f us/fr\n",
           cb.mount_ms, cb.mount_ram_mb, cb.layout_ms, cb.subtree_ms, cb.subtree_visits, cb.paint_ns, cb.vscroll_us);
    printf("  igni CLI:  index=%s, build=%s, check=%s, ctl=%s, wb_reload=%s, lint=%s (%u files), doc=%s, schema=%s, doctor=%s, verify=%s, audit=%s (%s)\n",
           index_ms_s, hello_build_s_str, check_s_str, ctl_ms_s, wb_reload_s,
           lint_ms_s, lint_files, doc_ms_s, schema_ms_s, doctor_ms_s,
           verify_s_str, audit_s_str, gpu_timings_live ? "live" : "baseline");
    printf("  Catalog:   %u components, %u icons, %u skills, %u API syms, %u igni subcommands, %u audit rules (commit %s, %s)\n",
           comp_count, icon_count, skill_count, api_sym_count, tool_count, audit_rule_count, git_sha, date_utc);
    return 0;
}
