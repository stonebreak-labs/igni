#ifndef IGNI_SHADER_SPV_H
#define IGNI_SHADER_SPV_H

/*
 * tools/igni_shader_spv.h — Direct fork/exec Vulkan SPIR-V Compiler & Size Optimizer
 *
 * Compiles GLSL 450 fragment shaders via `glslc -Os`, and when `spirv-opt` is
 * available (non-compact host builds), also evaluates non-inlined SSA-optimized
 * `glslc -O0` + `spirv-opt` (`spirv-val` verified when present), keeping whichever
 * valid SPIR-V module produces the strictly smaller RFC 1951 DEFLATE payload.
 */

static int run_spv_cmd_capture(char *const argv_exec[], sh_sb_t *err_sb) {
    int err_pipe[2] = { -1, -1 };
    if (pipe(err_pipe) != 0) return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(err_pipe[0]);
        close(err_pipe[1]);
        return -1;
    }
    if (pid == 0) {
        close(err_pipe[0]);
        dup2(err_pipe[1], STDERR_FILENO);
        dup2(err_pipe[1], STDOUT_FILENO);
        close(err_pipe[1]);
        execvp(argv_exec[0], argv_exec);
        _exit(127);
    }
    close(err_pipe[1]);
    char rbuf[512];
    for (;;) {
        ssize_t r = read(err_pipe[0], rbuf, sizeof(rbuf));
        if (r > 0) {
            if (err_sb) sb_putn(err_sb, rbuf, (size_t)r);
        } else if (r == 0 || errno != EINTR) {
            break;
        }
    }
    close(err_pipe[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

#ifndef IGNI_COMPACT_SHADER
static size_t measure_spv_deflate_len(const uint8_t *spv, size_t len) {
    if (!spv || len < 20u || (len & 3u) != 0u) return (size_t)-1;
    size_t zlen = 0u;
    uint8_t *z = ig_deflate_raw(spv, len, &zlen);
    free(z);
    return (z && zlen > 0u) ? zlen : (size_t)-1;
}

static uint8_t *try_spirv_opt_pass(const char *spv_in, char *const opt_flags[], size_t *out_len) {
    *out_len = 0u;
    char tmp_out[] = "/tmp/igni-spvopt-XXXXXX";
    int fd = mkstemp(tmp_out);
    if (fd < 0) return NULL;
    close(fd);

    char *argv_opt[32];
    size_t k = 0u;
    argv_opt[k++] = "spirv-opt";
    for (size_t i = 0u; opt_flags[i] && k + 4u < 32u; i++) argv_opt[k++] = opt_flags[i];
    argv_opt[k++] = (char *)spv_in;
    argv_opt[k++] = "-o";
    argv_opt[k++] = tmp_out;
    argv_opt[k]   = NULL;

    if (run_spv_cmd_capture(argv_opt, NULL) != 0) {
        unlink(tmp_out);
        return NULL;
    }
    char *const argv_val[] = { "spirv-val", tmp_out, NULL };
    int vrc = run_spv_cmd_capture(argv_val, NULL);
    if (vrc != 0 && vrc != 127) {
        unlink(tmp_out);
        return NULL;
    }
    uint8_t *bytes = sh_read_whole_file(tmp_out, out_len);
    unlink(tmp_out);
    if (!bytes || *out_len < 20u || (*out_len & 3u) != 0u) {
        free(bytes);
        *out_len = 0u;
        return NULL;
    }
    return bytes;
}
#endif

static bool compile_spirv_glslc(const char *in_path, uint8_t **out_bytes, size_t *out_len,
                                sh_diags_t *diags) {
    *out_bytes = NULL;
    *out_len   = 0u;
    char tmp_spv[] = "/tmp/igni-shader-XXXXXX";
    int tmp_fd = mkstemp(tmp_spv);
    if (tmp_fd < 0) {
        diag_add(diags, in_path, 1, 1, false, "SH020",
                 "failed to create temporary SPIR-V file via mkstemp()", strerror(errno));
        return false;
    }
    close(tmp_fd);

    const char *glslc = getenv("GLSLC");
    if (!glslc || !glslc[0]) glslc = "glslc";
    char safe_in[1024];
    const char *glslc_in = in_path;
    if (in_path && in_path[0] == '-') {
        snprintf(safe_in, sizeof(safe_in), "./%s", in_path);
        glslc_in = safe_in;
    }

    sh_sb_t err_sb;
    sb_init(&err_sb, 512u);
    char *const argv_os[] = {
        (char *)glslc, "-Os", "-fshader-stage=frag", (char *)glslc_in, "-o", tmp_spv, NULL
    };
    int code = run_spv_cmd_capture(argv_os, &err_sb);
    if (code < 0) {
        unlink(tmp_spv);
        sb_free(&err_sb);
        diag_add(diags, in_path, 1, 1, false, "SH020", "failed to fork/pipe `glslc`", "");
        return false;
    }
    if (code == 127) {
        unlink(tmp_spv);
        sb_free(&err_sb);
        diag_add(diags, in_path, 1, 1, false, "SH020",
                 "`glslc` not found in PATH",
                 "Install `shaderc`/`glslc` for Vulkan SPIR-V output, or pass `--no-spv` for WebGPU/WebGL2-only output.");
        return false;
    }
    if (code != 0) {
        unlink(tmp_spv);
        char msg[240];
        snprintf(msg, sizeof(msg), "glslc failed (exit %d): %s", code,
                 (err_sb.data && err_sb.len > 0u) ? err_sb.data : "unknown error");
        for (char *q = msg; *q; q++) if (*q == '\n' || *q == '\r') *q = ' ';
        diag_add(diags, in_path, 1, 1, false, "SH021", msg,
                 "Fix the GLSL 450 error reported by `glslc`.");
        sb_free(&err_sb);
        return false;
    }
    sb_free(&err_sb);

    size_t spv_len = 0u;
    uint8_t *spv = sh_read_whole_file(tmp_spv, &spv_len);
    if (!spv || spv_len < 20u || (spv_len & 3u) != 0u) {
        unlink(tmp_spv);
        free(spv);
        diag_add(diags, in_path, 1, 1, false, "SH021", "glslc produced invalid SPIR-V output", "");
        return false;
    }

#ifndef IGNI_COMPACT_SHADER
    size_t best_z = measure_spv_deflate_len(spv, spv_len);
    char *strip_flags[] = { "--strip-debug", "--compact-ids", NULL };
    size_t os_opt_len = 0u;
    uint8_t *os_opt = try_spirv_opt_pass(tmp_spv, strip_flags, &os_opt_len);
    if (os_opt) {
        size_t z = measure_spv_deflate_len(os_opt, os_opt_len);
        if (z < best_z) { free(spv); spv = os_opt; spv_len = os_opt_len; best_z = z; }
        else            { free(os_opt); }
    }

    char tmp_o0[] = "/tmp/igni-spvo0-XXXXXX";
    int fd0 = mkstemp(tmp_o0);
    if (fd0 >= 0) {
        close(fd0);
        char *const argv_o0[] = {
            (char *)glslc, "-O0", "-fshader-stage=frag", (char *)glslc_in, "-o", tmp_o0, NULL
        };
        if (run_spv_cmd_capture(argv_o0, NULL) == 0) {
            char *noinl_flags[] = {
                "--strip-debug", "--wrap-opkill", "--eliminate-dead-branches",
                "--merge-return", "--eliminate-dead-functions",
                "--eliminate-local-single-block", "--eliminate-local-single-store",
                "--eliminate-local-multi-store", "--ccp", "--redundancy-elimination",
                "--combine-access-chains", "--simplify-instructions", "--vector-dce",
                "--eliminate-dead-inserts", "--eliminate-dead-code-aggressive",
                "--cfg-cleanup", "--compact-ids", NULL
            };
            size_t ni_len = 0u;
            uint8_t *ni_spv = try_spirv_opt_pass(tmp_o0, noinl_flags, &ni_len);
            if (ni_spv) {
                size_t z = measure_spv_deflate_len(ni_spv, ni_len);
                if (z < best_z) { free(spv); spv = ni_spv; spv_len = ni_len; best_z = z; }
                else            { free(ni_spv); }
            }
        }
        unlink(tmp_o0);
    }
#endif

    unlink(tmp_spv);
    *out_bytes = spv;
    *out_len   = spv_len;
    return true;
}

#endif /* IGNI_SHADER_SPV_H */
