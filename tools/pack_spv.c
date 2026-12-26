/*
 * tools/pack_spv.c — Pure ISO C11 Build-Time DEFLATE & Delta Packer for Built-In Vulkan SPIR-V Shaders
 *
 * Compresses compiled SPIR-V binaries with shared tools/ig_deflate.c (RFC 1951),
 * roundtrip-verifies via tools/ig_minipng.c (and ig_spv_apply_delta() for --delta),
 * and emits compact C11 byte arrays inflated once at Vulkan pipeline creation.
 *
 * Usage:
 *   ./bin/pack_spv <in.spv> <out.spv.h> <sym_name>
 *   ./bin/pack_spv --delta <base.spv> <target.spv> <out.spv.h> <sym_name>
 */
#include "ig_deflate.h"
#include "ig_minipng.h"
#include "../src/backends/vulkan/ig_vk_spv_delta.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *load_spv_file(const char *path, size_t *out_sz) {
    *out_sz = 0u;
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot open %s\n", path);
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 20 || (sz & 3) != 0 || sz > 4 * 1024 * 1024) {
        fprintf(stderr, "ERROR: invalid SPIR-V size %ld in %s\n", sz, path);
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    uint8_t *raw = (uint8_t *)malloc((size_t)sz);
    if (!raw || fread(raw, 1u, (size_t)sz, fp) != (size_t)sz) {
        free(raw);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *out_sz = (size_t)sz;
    return raw;
}

static uint32_t *bytes_to_words(const uint8_t *raw, size_t sz, uint32_t *out_n) {
    uint32_t n = (uint32_t)(sz / 4u);
    uint32_t *w = (uint32_t *)malloc((size_t)n * sizeof(uint32_t));
    if (!w) return NULL;
    for (uint32_t i = 0u; i < n; i++) {
        w[i] = ig_spv_rd_u32_le(raw + (size_t)i * 4u);
    }
    *out_n = n;
    return w;
}

static void write_u32_le(uint8_t *dst, uint32_t v) {
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void write_byte_array(FILE *out, const uint8_t *buf, size_t len) {
    for (size_t i = 0u; i < len; i++) {
        if ((i % 16u) == 0u) fputs("    ", out);
        fprintf(out, "0x%02x", buf[i]);
        if (i + 1u < len) fputc(',', out);
        if ((i % 16u) == 15u || i + 1u == len) fputc('\n', out);
    }
    fputs("};\n", out);
}

/* ==================== SPIR-V Instruction-Aligned Word Delta ==================== */

typedef struct {
    uint32_t off;
    uint32_t wc;
    uint32_t w0;
} spv_insn_t;

static spv_insn_t *parse_spv_insns(const uint32_t *words, uint32_t nwords, uint32_t *out_cnt) {
    *out_cnt = 0u;
    if (nwords < 5u || words[0] != 0x07230203u) return NULL;
    uint32_t cap = (nwords / 2u) + 16u;
    spv_insn_t *insns = (spv_insn_t *)malloc((size_t)cap * sizeof(spv_insn_t));
    if (!insns) return NULL;
    uint32_t cnt = 0u;
    uint32_t pos = 5u;
    while (pos < nwords) {
        uint32_t w0 = words[pos];
        uint32_t wc = w0 >> 16;
        if (wc == 0u || pos + wc > nwords) {
            free(insns);
            return NULL;
        }
        if (cnt >= cap) {
            cap *= 2u;
            spv_insn_t *ni = (spv_insn_t *)realloc(insns, (size_t)cap * sizeof(spv_insn_t));
            if (!ni) { free(insns); return NULL; }
            insns = ni;
        }
        insns[cnt].off = pos;
        insns[cnt].wc  = wc;
        insns[cnt].w0  = w0;
        cnt++;
        pos += wc;
    }
    *out_cnt = cnt;
    return insns;
}

typedef enum {
    OP_WORD_PAIR = 0,
    OP_SEEK      = 1,
    OP_LIT       = 2,
    OP_REPLACE   = 3
} delta_op_kind_t;

typedef struct {
    uint8_t  kind;
    uint32_t base_val;
    uint32_t target_val;
} delta_op_t;

typedef struct {
    delta_op_t *items;
    size_t      count;
    size_t      cap;
} delta_op_vec_t;

static bool op_vec_push(delta_op_vec_t *v, uint8_t kind, uint32_t bv, uint32_t tv) {
    if (v->count >= v->cap) {
        size_t ncap = v->cap ? v->cap * 2u : 1024u;
        delta_op_t *ni = (delta_op_t *)realloc(v->items, ncap * sizeof(delta_op_t));
        if (!ni) return false;
        v->items = ni;
        v->cap   = ncap;
    }
    v->items[v->count].kind       = kind;
    v->items[v->count].base_val   = bv;
    v->items[v->count].target_val = tv;
    v->count++;
    return true;
}

typedef struct {
    uint32_t delta;
    uint32_t freq;
} delta_freq_t;

static int cmp_delta_freq_desc(const void *a, const void *b) {
    const delta_freq_t *da = (const delta_freq_t *)a;
    const delta_freq_t *db = (const delta_freq_t *)b;
    if (db->freq != da->freq) return (db->freq > da->freq) ? 1 : -1;
    return (da->delta > db->delta) - (da->delta < db->delta);
}

static uint32_t hash_triplet(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 2654435761u ^ (b * 2246822519u) ^ (c * 3266489917u);
    h ^= h >> 16;
    return h;
}

static uint8_t build_id_segments(const delta_op_vec_t *ops, uint32_t base_bound,
                                 uint32_t seg_lo[32], uint32_t seg_delta[32]) {
    if (base_bound < 8u || base_bound > 131072u) return 0u;
    uint8_t  *seen = (uint8_t *)calloc(base_bound, 1u);
    uint32_t *dval = (uint32_t *)calloc(base_bound, sizeof(uint32_t));
    if (!seen || !dval) { free(seen); free(dval); return 0u; }

    for (size_t i = 0u; i < ops->count; i++) {
        if (ops->items[i].kind != OP_WORD_PAIR) continue;
        uint32_t bw = ops->items[i].base_val;
        uint32_t tw = ops->items[i].target_val;
        if (bw == 0u || bw >= base_bound) continue;
        uint32_t d = tw - bw;
        if (seen[bw] == 0u) {
            dval[bw] = d;
            seen[bw] = 1u;
        } else if (dval[bw] == d && seen[bw] < 250u) {
            seen[bw]++;
        } else if (seen[bw] > 1u) {
            seen[bw]--;
        } else {
            dval[bw] = d;
        }
    }

    uint8_t sc = 0u;
    uint32_t cur_d = 0u;
    for (uint32_t id = 1u; id < base_bound && sc < 32u; id++) {
        if (!seen[id] || dval[id] == cur_d) continue;
        uint32_t cand_d = dval[id];
        uint32_t votes = 0u;
        uint32_t checked = 0u;
        for (uint32_t k = id; k < base_bound && checked < 10u; k++) {
            if (!seen[k]) continue;
            checked++;
            if (dval[k] == cand_d) votes++;
        }
        if (votes >= 4u) {
            seg_lo[sc]    = id;
            seg_delta[sc] = cand_d;
            sc++;
            cur_d = cand_d;
        }
    }

    free(seen);
    free(dval);
    return sc;
}

static bool align_spv_insns_to_ops(const uint32_t *base_w, const uint32_t *target_w,
                                   const spv_insn_t *bi_arr, uint32_t nb,
                                   const spv_insn_t *ti_arr, uint32_t nt,
                                   delta_op_vec_t *ops) {
    const uint32_t hmask = 16383u;
    int32_t *head = (int32_t *)malloc((size_t)(hmask + 1u) * sizeof(int32_t));
    int32_t *next = (int32_t *)malloc((size_t)(nb + 1u) * sizeof(int32_t));
    if (!head || !next) {
        free(head);
        free(next);
        return false;
    }
    for (uint32_t i = 0u; i <= hmask; i++) head[i] = -1;
    for (uint32_t i = nb; i > 0u; i--) {
        uint32_t idx = i - 1u;
        if (idx + 2u < nb) {
            uint32_t h = hash_triplet(bi_arr[idx].w0, bi_arr[idx + 1u].w0, bi_arr[idx + 2u].w0) & hmask;
            next[idx] = head[h];
            head[h] = (int32_t)idx;
        } else {
            next[idx] = -1;
        }
    }

    bool ok = true;
    for (uint32_t k = 0u; k < 5u && ok; k++) {
        if (target_w[k] == base_w[k]) ok = op_vec_push(ops, OP_WORD_PAIR, base_w[k], target_w[k]);
        else                          ok = op_vec_push(ops, OP_REPLACE, 0u, target_w[k]);
    }

    uint32_t bpos = 5u;
    uint32_t bi = 0u;
    for (uint32_t ti = 0u; ti < nt && ok; ti++) {
        bool matched = false;
        if (bi < nb && bi_arr[bi].w0 == target_w[ti_arr[ti].off]) {
            matched = true;
        } else if (ti + 2u < nt) {
            uint32_t h = hash_triplet(ti_arr[ti].w0, ti_arr[ti + 1u].w0, ti_arr[ti + 2u].w0) & hmask;
            int32_t best = -1;
            uint32_t best_run = 0u;
            int64_t best_dist = (int64_t)nb * 4;
            for (int32_t c = head[h]; c >= 0; c = next[c]) {
                uint32_t cu = (uint32_t)c;
                if (bi_arr[cu].w0 != ti_arr[ti].w0 ||
                    bi_arr[cu + 1u].w0 != ti_arr[ti + 1u].w0 ||
                    bi_arr[cu + 2u].w0 != ti_arr[ti + 2u].w0) {
                    continue;
                }
                uint32_t run = 3u;
                while (run < 32u && cu + run < nb && ti + run < nt &&
                       bi_arr[cu + run].w0 == ti_arr[ti + run].w0) {
                    run++;
                }
                int64_t dist = (cu >= bi) ? (int64_t)(cu - bi) : (int64_t)(bi - cu) + (int64_t)nb;
                if (run > best_run || (run == best_run && dist < best_dist)) {
                    best = c;
                    best_run = run;
                    best_dist = dist;
                }
            }
            if (best >= 0) {
                bi = (uint32_t)best;
                matched = true;
            }
        }
        if (!matched && bi + 2u < nb && ti + 1u < nt &&
            bi_arr[bi + 1u].w0 == ti_arr[ti].w0 && bi_arr[bi + 2u].w0 == ti_arr[ti + 1u].w0) {
            bi++;
            matched = true;
        }

        if (matched) {
            uint32_t want_bpos = bi_arr[bi].off;
            if (want_bpos != bpos) {
                int32_t db = (int32_t)((int64_t)want_bpos - (int64_t)bpos);
                ok = op_vec_push(ops, OP_SEEK, 0u, (uint32_t)db);
                bpos = want_bpos;
            }
            uint32_t wc = ti_arr[ti].wc;
            for (uint32_t k = 0u; k < wc && ok; k++) {
                ok = op_vec_push(ops, OP_WORD_PAIR, base_w[bpos + k], target_w[ti_arr[ti].off + k]);
            }
            bpos += wc;
            bi++;
        } else {
            uint32_t wc = ti_arr[ti].wc;
            for (uint32_t k = 0u; k < wc && ok; k++) {
                ok = op_vec_push(ops, OP_LIT, 0u, target_w[ti_arr[ti].off + k]);
            }
        }
    }

    free(head);
    free(next);
    return ok;
}

static uint8_t *serialize_delta_ops(const delta_op_vec_t *ops, uint32_t target_nw,
                                    uint32_t base_bound, size_t *out_len) {
    *out_len = 0u;
    uint32_t seg_lo[32];
    uint32_t seg_delta[32];
    uint8_t  seg_count = build_id_segments(ops, base_bound, seg_lo, seg_delta);

    delta_freq_t *freqs = NULL;
    size_t fcnt = 0u, fcap = 0u;
    for (size_t i = 0u; i < ops->count; i++) {
        if (ops->items[i].kind != OP_WORD_PAIR) continue;
        uint32_t pred = ig_spv_map_word(ops->items[i].base_val, base_bound, seg_count, seg_lo, seg_delta);
        if (pred == ops->items[i].target_val) continue;
        uint32_t d = ops->items[i].target_val - ops->items[i].base_val;
        bool found = false;
        for (size_t j = 0u; j < fcnt; j++) {
            if (freqs[j].delta == d) { freqs[j].freq++; found = true; break; }
        }
        if (!found) {
            if (fcnt >= fcap) {
                size_t ncap = fcap ? fcap * 2u : 64u;
                delta_freq_t *nf = (delta_freq_t *)realloc(freqs, ncap * sizeof(delta_freq_t));
                if (!nf) { free(freqs); return NULL; }
                freqs = nf;
                fcap = ncap;
            }
            freqs[fcnt].delta = d;
            freqs[fcnt].freq  = 1u;
            fcnt++;
        }
    }
    if (fcnt > 1u) qsort(freqs, fcnt, sizeof(delta_freq_t), cmp_delta_freq_desc);
    uint8_t delta_count = (uint8_t)(fcnt > 127u ? 127u : fcnt);

    size_t p_cap = 10u + (size_t)seg_count * 8u + (size_t)delta_count * 4u + ops->count * 5u + 16u;
    uint8_t *patch = (uint8_t *)malloc(p_cap);
    if (!patch) { free(freqs); return NULL; }

    size_t p_len = 0u;
    write_u32_le(patch + p_len, target_nw);  p_len += 4u;
    write_u32_le(patch + p_len, base_bound); p_len += 4u;
    patch[p_len++] = seg_count;
    patch[p_len++] = delta_count;
    for (uint8_t i = 0u; i < seg_count; i++) {
        write_u32_le(patch + p_len, seg_lo[i]);    p_len += 4u;
        write_u32_le(patch + p_len, seg_delta[i]); p_len += 4u;
    }
    for (uint8_t i = 0u; i < delta_count; i++) {
        write_u32_le(patch + p_len, freqs[i].delta);
        p_len += 4u;
    }

    for (size_t i = 0u; i < ops->count; ) {
        if (ops->items[i].kind == OP_WORD_PAIR &&
            ig_spv_map_word(ops->items[i].base_val, base_bound, seg_count, seg_lo, seg_delta) ==
                ops->items[i].target_val) {
            size_t run = 1u;
            while (i + run < ops->count && run < 113u &&
                   ops->items[i + run].kind == OP_WORD_PAIR &&
                   ig_spv_map_word(ops->items[i + run].base_val, base_bound, seg_count, seg_lo, seg_delta) ==
                       ops->items[i + run].target_val) {
                run++;
            }
            patch[p_len++] = (run == 1u) ? 0x00u : (uint8_t)(0x7Eu + run);
            i += run;
            continue;
        }
        if (ops->items[i].kind == OP_WORD_PAIR) {
            uint32_t d = ops->items[i].target_val - ops->items[i].base_val;
            int found_idx = -1;
            for (uint8_t j = 0u; j < delta_count; j++) {
                if (freqs[j].delta == d) { found_idx = (int)j; break; }
            }
            if (found_idx >= 0) {
                patch[p_len++] = (uint8_t)(1 + found_idx);
            } else {
                patch[p_len++] = 0xF3u;
                write_u32_le(patch + p_len, d);
                p_len += 4u;
            }
        } else if (ops->items[i].kind == OP_SEEK) {
            patch[p_len++] = 0xF0u;
            write_u32_le(patch + p_len, ops->items[i].target_val);
            p_len += 4u;
        } else if (ops->items[i].kind == OP_LIT) {
            patch[p_len++] = 0xF1u;
            write_u32_le(patch + p_len, ops->items[i].target_val);
            p_len += 4u;
        } else if (ops->items[i].kind == OP_REPLACE) {
            patch[p_len++] = 0xF2u;
            write_u32_le(patch + p_len, ops->items[i].target_val);
            p_len += 4u;
        }
        i++;
    }
    patch[p_len++] = 0xFFu;
    free(freqs);
    *out_len = p_len;
    return patch;
}

static int pack_delta_mode(const char *base_path, const char *target_path,
                           const char *out_path, const char *sym_name) {
    size_t base_sz = 0u, target_sz = 0u;
    uint8_t *base_raw   = load_spv_file(base_path, &base_sz);
    uint8_t *target_raw = load_spv_file(target_path, &target_sz);
    if (!base_raw || !target_raw) {
        free(base_raw);
        free(target_raw);
        return 1;
    }

    uint32_t base_nw = 0u, target_nw = 0u;
    uint32_t *base_w   = bytes_to_words(base_raw, base_sz, &base_nw);
    uint32_t *target_w = bytes_to_words(target_raw, target_sz, &target_nw);
    uint32_t nb = 0u, nt = 0u;
    spv_insn_t *bi_arr = base_w ? parse_spv_insns(base_w, base_nw, &nb) : NULL;
    spv_insn_t *ti_arr = target_w ? parse_spv_insns(target_w, target_nw, &nt) : NULL;
    if (!base_w || !target_w || !bi_arr || !ti_arr) {
        fprintf(stderr, "ERROR: invalid SPIR-V instruction stream in delta mode\n");
        free(base_raw); free(target_raw); free(base_w); free(target_w);
        free(bi_arr); free(ti_arr);
        return 1;
    }

    delta_op_vec_t ops = {0};
    bool ok = align_spv_insns_to_ops(base_w, target_w, bi_arr, nb, ti_arr, nt, &ops);
    free(bi_arr);
    free(ti_arr);

    size_t p_len = 0u;
    uint8_t *patch = ok ? serialize_delta_ops(&ops, target_nw, base_w[3], &p_len) : NULL;
    free(ops.items);
    if (!patch || p_len == 0u) {
        free(patch); free(base_raw); free(target_raw); free(base_w); free(target_w);
        return 1;
    }

    size_t zlen = 0u;
    uint8_t *zbuf = ig_deflate_raw(patch, p_len, &zlen);
    if (!zbuf || zlen == 0u) {
        fprintf(stderr, "ERROR: deflate failed for delta %s -> %s\n", base_path, target_path);
        free(patch); free(zbuf); free(base_raw); free(target_raw); free(base_w); free(target_w);
        return 1;
    }

    /* Mandatory bit-exact build-time roundtrip verification */
    uint8_t *inflated = (uint8_t *)malloc(p_len);
    uint32_t *recon   = (uint32_t *)malloc((size_t)target_nw * sizeof(uint32_t));
    size_t inf_len = 0u;
    bool rt_ok = inflated && recon &&
                 ig_minipng_inflate_raw(zbuf, zlen, inflated, p_len, &inf_len) &&
                 inf_len == p_len &&
                 ig_spv_apply_delta(base_w, base_nw, inflated, inf_len, recon, target_nw);
    if (rt_ok) {
        for (uint32_t i = 0u; i < target_nw; i++) {
            if (recon[i] != target_w[i]) { rt_ok = false; break; }
        }
    }
    free(inflated); free(recon); free(patch);
    free(base_raw); free(target_raw); free(base_w); free(target_w);

    if (!rt_ok) {
        fprintf(stderr, "ERROR: pack_spv --delta roundtrip verification FAILED for %s -> %s\n",
                base_path, target_path);
        free(zbuf);
        return 1;
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "ERROR: cannot write %s\n", out_path);
        free(zbuf);
        return 1;
    }
    fprintf(out,
            "/* AUTO-GENERATED by bin/pack_spv --delta from %s -> %s (%zu B -> %zu B patch -> %zu B DEFLATE) */\n"
            "static const uint32_t %s_raw_size = %luu;\n"
            "static const uint32_t %s_delta_raw_size = %luu;\n"
            "static const uint8_t  %s_delta_z[%zuu] = {\n",
            base_path, target_path, target_sz, p_len, zlen,
            sym_name, (unsigned long)target_sz,
            sym_name, (unsigned long)p_len,
            sym_name, zlen);
    write_byte_array(out, zbuf, zlen);
    fclose(out);
    free(zbuf);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 6 && strcmp(argv[1], "--delta") == 0) {
        return pack_delta_mode(argv[2], argv[3], argv[4], argv[5]);
    }
    if (argc != 4) {
        fprintf(stderr,
                "Usage:\n"
                "  %s <in.spv> <out.spv.h> <sym_name>\n"
                "  %s --delta <base.spv> <target.spv> <out.spv.h> <sym_name>\n",
                argv[0], argv[0]);
        return 2;
    }
    const char *in_path  = argv[1];
    const char *out_path = argv[2];
    const char *sym_name = argv[3];

    size_t sz = 0u;
    uint8_t *raw = load_spv_file(in_path, &sz);
    if (!raw) return 1;

    size_t zlen = 0u;
    uint8_t *zbuf = ig_deflate_raw(raw, sz, &zlen);
    if (!zbuf || zlen == 0u) {
        fprintf(stderr, "ERROR: deflate failed for %s\n", in_path);
        free(raw);
        free(zbuf);
        return 1;
    }

    uint8_t *check = (uint8_t *)malloc(sz);
    size_t check_len = 0u;
    bool ok = check &&
              ig_minipng_inflate_raw(zbuf, zlen, check, sz, &check_len) &&
              check_len == sz && memcmp(raw, check, sz) == 0;
    free(check);
    free(raw);
    if (!ok) {
        fprintf(stderr, "ERROR: pack_spv roundtrip verification FAILED for %s\n", in_path);
        free(zbuf);
        return 1;
    }

    FILE *out = fopen(out_path, "wb");
    if (!out) {
        fprintf(stderr, "ERROR: cannot write %s\n", out_path);
        free(zbuf);
        return 1;
    }
    fprintf(out,
            "/* AUTO-GENERATED by bin/pack_spv from %s (%zu B -> %zu B DEFLATE) */\n"
            "static const uint32_t %s_raw_size = %luu;\n"
            "static const uint8_t  %s_z[%zuu] = {\n",
            in_path, sz, zlen, sym_name, (unsigned long)sz, sym_name, zlen);
    write_byte_array(out, zbuf, zlen);
    fclose(out);
    free(zbuf);
    return 0;
}
