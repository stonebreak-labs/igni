/*
 * tools/build_engine.h — Zero-Dependency Pure-C11 Parallel Build Engine
 *
 * Provides:
 *   - Dynamic argv builders & shell-free POSIX fork/execvp runner
 *   - Fixed-overhead parallel worker pool (defaults to sysconf(_SC_NPROCESSORS_ONLN))
 *   - Compiler -MMD -MF .d depfile parser for exact header dependency tracking
 *   - Portable POSIX file/dir helpers (mkdir_p, copy, install, rm_rf, mtime_ns)
 */
#ifndef IG_BUILD_ENGINE_H
#define IG_BUILD_ENGINE_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BE_PATH_MAX 1024
#define BE_MAX_JOBS 128

static bool g_verbose = false;
static int  g_jobs    = 0;

static void be_die(const char *msg) {
    fprintf(stderr, "build: error: %s\n", msg);
    exit(1);
}

static void *be_xmalloc(size_t n) {
    void *p = malloc(n ? n : 1u);
    if (!p) be_die("out of memory");
    return p;
}

static void *be_xrealloc(void *ptr, size_t n) {
    void *p = realloc(ptr, n ? n : 1u);
    if (!p) be_die("out of memory");
    return p;
}

static char *be_xstrdup(const char *s) {
    size_t n = strlen(s) + 1u;
    char *p = (char *)be_xmalloc(n);
    memcpy(p, s, n);
    return p;
}

static double be_now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* ==================== Dynamic String / Argv Vector ==================== */

typedef struct {
    char **items;
    size_t count;
    size_t cap;
} be_vec_t;

static void be_vec_push(be_vec_t *v, const char *s) {
    if (v->count + 2u > v->cap) {
        v->cap = v->cap ? v->cap * 2u : 16u;
        v->items = (char **)be_xrealloc(v->items, v->cap * sizeof(char *));
    }
    v->items[v->count++] = be_xstrdup(s);
    v->items[v->count]   = NULL;
}

static void be_vec_push_words(be_vec_t *v, const char *words) {
    if (!words || !words[0]) return;
    const char *p = words;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        const char *start = p;
        while (*p && !isspace((unsigned char)*p)) p++;
        size_t len = (size_t)(p - start);
        char *tok = (char *)be_xmalloc(len + 1u);
        memcpy(tok, start, len);
        tok[len] = '\0';
        if (v->count + 2u > v->cap) {
            v->cap = v->cap ? v->cap * 2u : 16u;
            v->items = (char **)be_xrealloc(v->items, v->cap * sizeof(char *));
        }
        v->items[v->count++] = tok;
        v->items[v->count]   = NULL;
    }
}

static void be_vec_extend(be_vec_t *dst, const be_vec_t *src) {
    for (size_t i = 0u; i < src->count; i++) be_vec_push(dst, src->items[i]);
}

static void be_vec_free(be_vec_t *v) {
    for (size_t i = 0u; i < v->count; i++) free(v->items[i]);
    free(v->items);
    v->items = NULL;
    v->count = v->cap = 0u;
}

static void be_print_argv(FILE *out, char *const *argv) {
    for (size_t i = 0u; argv && argv[i]; i++) {
        if (i) fputc(' ', out);
        fputs(argv[i], out);
    }
    fputc('\n', out);
}

/* ==================== Filesystem Helpers ==================== */

static bool be_file_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int64_t be_mtime_ns(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (int64_t)st.st_mtim.tv_sec * 1000000000LL + (int64_t)st.st_mtim.tv_nsec;
}

static int64_t be_file_size(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0) return -1;
    return (int64_t)st.st_size;
}

static void be_mkdir_p(const char *path) {
    if (!path || !path[0]) return;
    char buf[BE_PATH_MAX];
    snprintf(buf, sizeof(buf), "%s", path);
    size_t len = strlen(buf);
    while (len > 1u && buf[len - 1u] == '/') buf[--len] = '\0';
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
                fprintf(stderr, "build: mkdir %s: %s\n", buf, strerror(errno));
                exit(1);
            }
            *p = '/';
        }
    }
    if (mkdir(buf, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "build: mkdir %s: %s\n", buf, strerror(errno));
        exit(1);
    }
}

static void be_mkdir_parent(const char *file_path) {
    const char *sl = strrchr(file_path, '/');
    if (!sl || sl == file_path) return;
    char dir[BE_PATH_MAX];
    size_t n = (size_t)(sl - file_path);
    if (n >= sizeof(dir)) n = sizeof(dir) - 1u;
    memcpy(dir, file_path, n);
    dir[n] = '\0';
    be_mkdir_p(dir);
}

static void be_copy_file(const char *src, const char *dst, mode_t mode) {
    be_mkdir_parent(dst);
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) {
        fprintf(stderr, "build: open %s: %s\n", src, strerror(errno));
        exit(1);
    }
    char tmp[BE_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", dst, (int)getpid());
    int out_fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (out_fd < 0) {
        close(in_fd);
        fprintf(stderr, "build: create %s: %s\n", tmp, strerror(errno));
        exit(1);
    }
    char buf[32768];
    ssize_t r;
    while ((r = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < r) {
            ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
            if (w < 0) {
                close(in_fd);
                close(out_fd);
                unlink(tmp);
                fprintf(stderr, "build: write %s: %s\n", tmp, strerror(errno));
                exit(1);
            }
            off += w;
        }
    }
    close(in_fd);
    close(out_fd);
    if (chmod(tmp, mode) != 0 || rename(tmp, dst) != 0) {
        unlink(tmp);
        fprintf(stderr, "build: install %s -> %s: %s\n", src, dst, strerror(errno));
        exit(1);
    }
}

static void be_write_file(const char *dst, const char *data, mode_t mode) {
    be_mkdir_parent(dst);
    FILE *fp = fopen(dst, "wb");
    if (!fp) {
        fprintf(stderr, "build: write %s: %s\n", dst, strerror(errno));
        exit(1);
    }
    size_t n = strlen(data);
    if (n > 0u && fwrite(data, 1u, n, fp) != n) {
        fclose(fp);
        be_die("short write");
    }
    fclose(fp);
    chmod(dst, mode);
}

static void be_rm_rf(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        unlink(path);
        return;
    }
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *ent;
    char child[BE_PATH_MAX];
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        snprintf(child, sizeof(child), "%s/%s", path, ent->d_name);
        be_rm_rf(child);
    }
    closedir(d);
    rmdir(path);
}

static void be_glob_dir(const char *dir, const char *suffix, be_vec_t *out) {
    DIR *d = opendir(dir);
    if (!d) return;
    size_t slen = suffix ? strlen(suffix) : 0u;
    struct dirent *ent;
    char full[BE_PATH_MAX];
    be_vec_t tmp = {0};
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        size_t nlen = strlen(ent->d_name);
        if (slen > 0u && (nlen < slen || strcmp(ent->d_name + nlen - slen, suffix) != 0)) continue;
        snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        if (be_file_exists(full)) be_vec_push(&tmp, full);
    }
    closedir(d);
    /* Sort deterministically */
    for (size_t i = 0u; i < tmp.count; i++) {
        for (size_t j = i + 1u; j < tmp.count; j++) {
            if (strcmp(tmp.items[i], tmp.items[j]) > 0) {
                char *t = tmp.items[i];
                tmp.items[i] = tmp.items[j];
                tmp.items[j] = t;
            }
        }
    }
    be_vec_extend(out, &tmp);
    be_vec_free(&tmp);
}

/* ==================== -MMD Depfile Dependency Checker ==================== */

static bool be_depfile_stale(const char *depfile, int64_t out_mt) {
    if (!depfile || !depfile[0]) return false;
    FILE *fp = fopen(depfile, "rb");
    if (!fp) return true;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(fp); return true; }
    rewind(fp);
    char *buf = (char *)be_xmalloc((size_t)sz + 1u);
    size_t n = fread(buf, 1u, (size_t)sz, fp);
    fclose(fp);
    buf[n] = '\0';

    /* Find ':' separator (skipping Windows drive letters just in case) */
    char *p = strchr(buf, ':');
    if (!p) { free(buf); return true; }
    p++;

    bool stale = false;
    char tok[BE_PATH_MAX];
    while (*p && !stale) {
        while (*p && (isspace((unsigned char)*p) || *p == '\\')) {
            if (*p == '\\' && (p[1] == '\n' || p[1] == '\r')) { p += 2; continue; }
            if (*p == '\\') break;
            p++;
        }
        if (!*p) break;
        size_t ti = 0u;
        while (*p && !isspace((unsigned char)*p)) {
            if (*p == '\\' && (p[1] == ' ' || p[1] == '\\' || p[1] == '#')) p++;
            else if (*p == '\\' && (p[1] == '\n' || p[1] == '\r')) { p += 2; break; }
            if (ti + 1u < sizeof(tok)) tok[ti++] = *p;
            p++;
        }
        tok[ti] = '\0';
        if (ti > 0u) {
            int64_t mt = be_mtime_ns(tok);
            if (mt < 0 || mt > out_mt) stale = true;
        }
    }
    free(buf);
    return stale;
}

static bool be_needs_rebuild(const char *out, const char *const *inputs, size_t n_inputs,
                             const char *depfile) {
    int64_t out_mt = be_mtime_ns(out);
    if (out_mt < 0 || be_file_size(out) <= 0) return true;
    for (size_t i = 0u; i < n_inputs; i++) {
        if (!inputs[i] || !inputs[i][0]) continue;
        int64_t mt = be_mtime_ns(inputs[i]);
        if (mt < 0 || mt > out_mt) return true;
    }
    if (depfile && depfile[0]) return be_depfile_stale(depfile, out_mt);
    return false;
}

/* ==================== Synchronous Command & Probe Runner ==================== */

static bool be_has_cmd(const char *name) {
    if (!name || !name[0]) return false;
    if (strchr(name, '/')) return access(name, X_OK) == 0;
    const char *path = getenv("PATH");
    if (!path) return false;
    char buf[BE_PATH_MAX];
    const char *p = path;
    while (*p) {
        const char *colon = strchr(p, ':');
        size_t len = colon ? (size_t)(colon - p) : strlen(p);
        if (len > 0u && len + strlen(name) + 2u < sizeof(buf)) {
            memcpy(buf, p, len);
            buf[len] = '/';
            strcpy(buf + len + 1u, name);
            if (access(buf, X_OK) == 0) return true;
        }
        if (!colon) break;
        p = colon + 1;
    }
    return false;
}

static int be_capture_argv(char *const *argv, char *out, size_t out_cap) {
    int pipefd[2];
    if (pipe(pipefd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(pipefd[0]); close(pipefd[1]); return -1; }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, STDERR_FILENO); close(devnull); }
        close(pipefd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pipefd[1]);
    size_t pos = 0u;
    if (out && out_cap > 0u) {
        ssize_t r;
        while ((r = read(pipefd[0], out + pos, out_cap - 1u - pos)) > 0) {
            pos += (size_t)r;
            if (pos + 1u >= out_cap) break;
        }
        out[pos] = '\0';
        while (pos > 0u && (out[pos - 1u] == '\n' || out[pos - 1u] == '\r' || out[pos - 1u] == ' ')) {
            out[--pos] = '\0';
        }
    }
    close(pipefd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    return (WIFEXITED(st) && WEXITSTATUS(st) == 0) ? 0 : -1;
}

static int be_run_sync_env(char *const *argv, const char *env_k1, const char *env_v1,
                           const char *env_k2, const char *env_v2) {
    if (g_verbose) be_print_argv(stdout, argv);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        if (env_k1 && env_v1) setenv(env_k1, env_v1, 1);
        if (env_k2 && env_v2) setenv(env_k2, env_v2, 1);
        execvp(argv[0], argv);
        fprintf(stderr, "build: exec %s: %s\n", argv[0], strerror(errno));
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "build: FAILED: ");
        be_print_argv(stderr, argv);
        return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
    }
    return 0;
}

static void be_must_run(char *const *argv) {
    int rc = be_run_sync_env(argv, NULL, NULL, NULL, NULL);
    if (rc != 0) exit(rc);
}

static void be_must_run_vec(const be_vec_t *v) {
    be_must_run(v->items);
}

static void be_must_run_sh(const char *cmd) {
    char *av[4] = { (char *)"sh", (char *)"-c", (char *)cmd, NULL };
    be_must_run(av);
}

/* ==================== Parallel Worker Pool ==================== */

typedef struct {
    be_vec_t argv;
    char    *label;
    pid_t    pid;
} be_job_t;

typedef struct {
    be_job_t *jobs;
    size_t    count;
    size_t    cap;
} be_pool_t;

static void be_pool_add(be_pool_t *p, const be_vec_t *argv, const char *label) {
    if (p->count >= p->cap) {
        p->cap = p->cap ? p->cap * 2u : 32u;
        p->jobs = (be_job_t *)be_xrealloc(p->jobs, p->cap * sizeof(be_job_t));
    }
    be_job_t *j = &p->jobs[p->count++];
    memset(j, 0, sizeof(*j));
    be_vec_extend(&j->argv, argv);
    j->label = label ? be_xstrdup(label) : NULL;
}

static void be_pool_run(be_pool_t *p) {
    if (p->count == 0u) return;
    int max_w = g_jobs > 0 ? g_jobs : (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (max_w < 1) max_w = 1;
    if (max_w > BE_MAX_JOBS) max_w = BE_MAX_JOBS;

    size_t next = 0u;
    size_t active = 0u;
    int failed = 0;

    while (next < p->count || active > 0u) {
        while (!failed && next < p->count && (int)active < max_w) {
            be_job_t *j = &p->jobs[next++];
            if (g_verbose) be_print_argv(stdout, j->argv.items);
            else if (j->label) printf("  %s\n", j->label);
            fflush(stdout);
            pid_t pid = fork();
            if (pid < 0) be_die("fork failed");
            if (pid == 0) {
                execvp(j->argv.items[0], j->argv.items);
                fprintf(stderr, "build: exec %s: %s\n", j->argv.items[0], strerror(errno));
                _exit(127);
            }
            j->pid = pid;
            active++;
        }
        int st = 0;
        pid_t done = waitpid(-1, &st, 0);
        if (done < 0) {
            if (errno == EINTR) continue;
            break;
        }
        active--;
        if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
            failed = 1;
            for (size_t i = 0u; i < p->count; i++) {
                if (p->jobs[i].pid == done) {
                    fprintf(stderr, "build: FAILED: ");
                    be_print_argv(stderr, p->jobs[i].argv.items);
                    break;
                }
            }
        }
    }

    for (size_t i = 0u; i < p->count; i++) {
        be_vec_free(&p->jobs[i].argv);
        free(p->jobs[i].label);
    }
    free(p->jobs);
    p->jobs = NULL;
    p->count = p->cap = 0u;
    if (failed) exit(1);
}

#endif /* IG_BUILD_ENGINE_H */
