#ifndef IG_VK_SPV_DELTA_H
#define IG_VK_SPV_DELTA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Pure ISO C11 bit-exact SPIR-V 32-bit word delta decoder.
 * Uses a tiny piecewise-constant SSA-ID shift table so matching shader regions
 * collapse to 1-byte run-length copies (< 1 KB compressed .rodata vs 12+ KB).
 */

static inline uint32_t ig_spv_rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint32_t ig_spv_map_word(uint32_t w, uint32_t bound, uint8_t seg_count,
                                       const uint32_t *seg_lo, const uint32_t *seg_delta) {
    if (seg_count == 0u || w >= bound || w < seg_lo[0]) return w;
    uint32_t d = 0u;
    for (uint8_t i = 0u; i < seg_count; i++) {
        if (w >= seg_lo[i]) d = seg_delta[i];
        else break;
    }
    return w + d;
}

static inline bool ig_spv_apply_delta(const uint32_t *base, uint32_t base_nwords,
                                      const uint8_t *patch, size_t patch_len,
                                      uint32_t *out, uint32_t out_nwords) {
    if (!base || !patch || !out || patch_len < 10u || base_nwords < 5u || out_nwords < 5u) {
        return false;
    }
    uint32_t target_nwords = ig_spv_rd_u32_le(patch);
    if (target_nwords != out_nwords) return false;
    uint32_t base_bound = ig_spv_rd_u32_le(patch + 4u);
    uint8_t seg_count   = patch[8];
    uint8_t delta_count = patch[9];
    if (seg_count > 32u || delta_count > 127u) return false;
    size_t pos = 10u + (size_t)seg_count * 8u + (size_t)delta_count * 4u;
    if (pos > patch_len) return false;

    uint32_t seg_lo[32];
    uint32_t seg_delta[32];
    for (uint8_t i = 0u; i < seg_count; i++) {
        size_t o = 10u + (size_t)i * 8u;
        seg_lo[i]    = ig_spv_rd_u32_le(patch + o);
        seg_delta[i] = ig_spv_rd_u32_le(patch + o + 4u);
    }
    uint32_t deltas[128];
    size_t d_off = 10u + (size_t)seg_count * 8u;
    for (uint8_t i = 0u; i < delta_count; i++) {
        deltas[i] = ig_spv_rd_u32_le(patch + d_off + (size_t)i * 4u);
    }

    uint32_t bpos = 0u;
    uint32_t tpos = 0u;
    while (pos < patch_len) {
        uint8_t op = patch[pos++];
        if (op == 0xFFu) {
            return tpos == out_nwords;
        } else if (op == 0x00u) {
            if (bpos >= base_nwords || tpos >= out_nwords) return false;
            out[tpos++] = ig_spv_map_word(base[bpos++], base_bound, seg_count, seg_lo, seg_delta);
        } else if (op <= 0x7Fu) {
            uint8_t didx = (uint8_t)(op - 1u);
            if (didx >= delta_count || bpos >= base_nwords || tpos >= out_nwords) return false;
            out[tpos++] = base[bpos++] + deltas[didx];
        } else if (op <= 0xEFu) {
            uint32_t run = (uint32_t)(op - 0x7Eu);
            if (run > base_nwords - bpos || run > out_nwords - tpos) return false;
            for (uint32_t i = 0u; i < run; i++) {
                out[tpos++] = ig_spv_map_word(base[bpos++], base_bound, seg_count, seg_lo, seg_delta);
            }
        } else if (op == 0xF0u) {
            if (pos + 4u > patch_len) return false;
            int32_t db = (int32_t)ig_spv_rd_u32_le(patch + pos);
            pos += 4u;
            int64_t nb = (int64_t)bpos + (int64_t)db;
            if (nb < 0 || nb > (int64_t)base_nwords) return false;
            bpos = (uint32_t)nb;
        } else if (op == 0xF1u) {
            if (pos + 4u > patch_len || tpos >= out_nwords) return false;
            out[tpos++] = ig_spv_rd_u32_le(patch + pos);
            pos += 4u;
        } else if (op == 0xF2u) {
            if (pos + 4u > patch_len || bpos >= base_nwords || tpos >= out_nwords) return false;
            out[tpos++] = ig_spv_rd_u32_le(patch + pos);
            pos += 4u;
            bpos++;
        } else if (op == 0xF3u) {
            if (pos + 4u > patch_len || bpos >= base_nwords || tpos >= out_nwords) return false;
            uint32_t d = ig_spv_rd_u32_le(patch + pos);
            pos += 4u;
            out[tpos++] = base[bpos++] + d;
        } else {
            return false;
        }
    }
    return false;
}

#endif /* IG_VK_SPV_DELTA_H */
