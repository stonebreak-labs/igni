/*
 * tools/igni_doctor_common.h — Shared file, text, process & diagnostic helpers
 * Included by tools/igni_doctor.c (consumer CLI) and tools/check_sdk_drift.c (internal SDK gate).
 */
#ifndef IGNI_DOCTOR_COMMON_H
#define IGNI_DOCTOR_COMMON_H

#define MAX_DRIFT 256

typedef struct {
    char file[256];
    int  line;
    char kind[48];
    char detail[256];
} drift_item_t;

static drift_item_t g_drift[MAX_DRIFT];
static int          g_drift_count = 0;

static void add_drift(const char *file, int line, const char *kind, const char *detail) {
    if (g_drift_count >= MAX_DRIFT) return;
    drift_item_t *d = &g_drift[g_drift_count++];
    snprintf(d->file, sizeof(d->file), "%s", file);
    d->line = line;
    snprintf(d->kind, sizeof(d->kind), "%s", kind);
    snprintf(d->detail, sizeof(d->detail), "%s", detail);
}

static void json_str(const char *s) {
    putchar('"');
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"' || *p == '\\') { putchar('\\'); putchar((int)*p); }
            else if (*p == '\n')         fputs("\\n", stdout);
            else if (*p == '\r')         fputs("\\r", stdout);
            else if (*p == '\t')         fputs("\\t", stdout);
            else if (*p < 0x20u)         printf("\\u%04x", (unsigned)*p);
            else                         putchar((int)*p);
        }
    }
    putchar('"');
}

static int run_exec_capture(char *const argv[], char *out, size_t out_cap) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]); close(pfd[1]);
        return -1;
    }
    if (pid == 0) {
        (void)dup2(pfd[1], STDOUT_FILENO);
        (void)dup2(pfd[1], STDERR_FILENO);
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t len = 0u;
    if (out && out_cap > 0u) out[0] = '\0';
    for (;;) {
        char tmp[512];
        ssize_t r = read(pfd[0], tmp, sizeof(tmp));
        if (r <= 0) break;
        if (out && out_cap > 1u && len + 1u < out_cap) {
            size_t cp = (size_t)r;
            if (cp > out_cap - 1u - len) cp = out_cap - 1u - len;
            memcpy(out + len, tmp, cp);
            len += cp;
            out[len] = '\0';
        }
    }
    close(pfd[0]);
    int st = 0;
    (void)waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128;
}

static char *read_file_text(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 4 * 1024 * 1024) { fclose(fp); return NULL; }
    rewind(fp);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t rd = fread(buf, 1u, (size_t)sz, fp);
    buf[rd] = '\0';
    fclose(fp);
    return buf;
}

static bool is_ident_c(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

static bool line_has_symbol(const char *line, const char *sym) {
    size_t slen = strlen(sym);
    const char *p = strstr(line, sym);
    while (p) {
        bool lb = (p == line) || !is_ident_c(p[-1]);
        bool rb = !is_ident_c(sym[slen - 1u]) || !is_ident_c(p[slen]);
        if (lb && rb) return true;
        p = strstr(p + 1, sym);
    }
    return false;
}

static int line_number_at(const char *buf, const char *pos) {
    if (!buf || !pos || pos < buf) return 0;
    int line = 1;
    for (const char *p = buf; p < pos; p++) {
        if (*p == '\n') line++;
    }
    return line;
}

#endif /* IGNI_DOCTOR_COMMON_H */
