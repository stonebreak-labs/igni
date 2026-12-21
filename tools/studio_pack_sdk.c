/*
 * tools/studio_pack_sdk.c — Pure ISO C11 SDK Header Bundler (Zero Python!)
 *
 * Packs Ignite UI public headers + minimal xcc std headers into a single
 * RFC 8259 JSON map (`site/studio/sdk_headers.json`) mounted into the
 * in-memory WASI VFS of `site/studio/studio_worker.js`.
 *
 * Usage:
 *   studio-pack-sdk <out.json> <vfs_path>=<host_path> ...
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void emit_json_str(FILE *fp, const char *s, size_t len) {
    fputc('"', fp);
    for (size_t i = 0u; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"':  fputs("\\\"", fp); break;
            case '\\': fputs("\\\\", fp); break;
            case '\b': fputs("\\b", fp);  break;
            case '\f': fputs("\\f", fp);  break;
            case '\n': fputs("\\n", fp);  break;
            case '\r': fputs("\\r", fp);  break;
            case '\t': fputs("\\t", fp);  break;
            default:
                if (c < 0x20u) fprintf(fp, "\\u%04x", (unsigned)c);
                else fputc((int)c, fp);
                break;
        }
    }
    fputc('"', fp);
}

static char *read_whole_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    size_t nr = sz > 0 ? fread(buf, 1u, (size_t)sz, fp) : 0u;
    fclose(fp);
    buf[nr] = '\0';
    *out_len = nr;
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <out.json> <vfs_path>=<host_path> ...\n", argv[0]);
        return 2;
    }
    const char *out_path = argv[1];
    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "ERROR: cannot open %s for writing\n", out_path);
        return 1;
    }
    fputs("{\n", out);
    size_t count = 0u;
    for (int i = 2; i < argc; i++) {
        const char *eq = strchr(argv[i], '=');
        if (!eq || eq == argv[i] || eq[1] == '\0') {
            fprintf(stderr, "ERROR: invalid mapping '%s' (expected vfs=host)\n", argv[i]);
            fclose(out);
            return 2;
        }
        size_t vfs_len = (size_t)(eq - argv[i]);
        const char *host_path = eq + 1;
        size_t content_len = 0u;
        char *content = read_whole_file(host_path, &content_len);
        if (!content) {
            fprintf(stderr, "ERROR: cannot read '%s'\n", host_path);
            fclose(out);
            return 1;
        }
        if (count > 0u) fputs(",\n", out);
        fputs("  ", out);
        emit_json_str(out, argv[i], vfs_len);
        fputs(": ", out);
        emit_json_str(out, content, content_len);
        free(content);
        count++;
    }
    fputs("\n}\n", out);
    fclose(out);
    return 0;
}
