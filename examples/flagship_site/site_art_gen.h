#ifndef IGNI_FLAGSHIP_SITE_ART_GEN_H
#define IGNI_FLAGSHIP_SITE_ART_GEN_H

#include <igni/igni.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

/* ==================== Pure ISO C11 Procedural GPU Artwork Generator ====================
 * Generates crisp 128x128 RGBA8 textures directly in pure C11 (zero external PNG/JPEG files,
 * deterministic pixel output for 0.0000% Dark<->Light roundtrip, scope-owned via
 * ig_image_own_in_scope() for zero leaks under ASan+LSan and freestanding WASM).
 */

static inline uint8_t site_art_u8(float v) {
    if (v <= 0.0f) return 0u;
    if (v >= 1.0f) return 255u;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline float site_art_smoothstep(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

static inline void site_art_mix3(float *r, float *g, float *b,
                                 float r1, float g1, float b1, float t) {
    if (t <= 0.0f) return;
    if (t >= 1.0f) { *r = r1; *g = g1; *b = b1; return; }
    *r = *r * (1.0f - t) + r1 * t;
    *g = *g * (1.0f - t) + g1 * t;
    *b = *b * (1.0f - t) + b1 * t;
}

/* 5 distinct album-cover moods matching Music Player's 5 tracks:
 *   0: Nocturnal Skyline (Midnight Indigo + Electric Cyan twilight moon & reflections)
 *   1: Amber Vinyl Rings (Warm Basalt + Molten Amber concentric groove glow)
 *   2: Deep Oceanic Waves (Abyssal Navy + Bioluminescent Teal layered waves)
 *   3: Crimson Prism (Obsidian Violet + Ruby/Cyan chromatic light beam)
 *   4: Sunset Synthwave (Dusk Magenta + Golden Solar horizon & perspective grid)
 */
static inline ig_image_t site_art_create_album_cover(ig_ctx_t *ctx, int32_t style) {
    if (!ctx) return IG_IMAGE_NULL;
    const uint32_t W = 128u;
    const uint32_t H = 128u;
    uint8_t *px = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    if (!px) return IG_IMAGE_NULL;

    int32_t m = ((style % 5) + 5) % 5;

    for (uint32_t y = 0u; y < H; y++) {
        float v = ((float)y + 0.5f) / (float)H;
        for (uint32_t x = 0u; x < W; x++) {
            float u = ((float)x + 0.5f) / (float)W;
            float r = 0.05f, g = 0.07f, b = 0.11f;

            if (m == 0) {
                /* Nocturnal Skyline & Reflective Cyan Horizon */
                r = 0.04f + 0.06f * (1.0f - v);
                g = 0.07f + 0.14f * (1.0f - v) + 0.05f * u;
                b = 0.15f + 0.28f * (1.0f - v);

                float dx = u - 0.68f, dy = v - 0.28f;
                float d  = sqrtf(dx * dx + dy * dy);
                float halo = expf(-d * 5.2f);
                site_art_mix3(&r, &g, &b, 0.12f, 0.78f, 0.96f, halo * 0.65f);
                float moon = 1.0f - site_art_smoothstep(0.125f, 0.145f, d);
                site_art_mix3(&r, &g, &b, 0.88f, 0.96f, 1.00f, moon);

                /* Layered skyline silhouettes above horizon v=0.66 */
                float bld_h = 0.66f;
                if (u > 0.06f && u < 0.19f) bld_h = 0.42f;
                else if (u > 0.21f && u < 0.36f) bld_h = 0.28f;
                else if (u > 0.38f && u < 0.50f) bld_h = 0.37f;
                else if (u > 0.52f && u < 0.62f) bld_h = 0.50f;
                else if (u > 0.76f && u < 0.92f) bld_h = 0.34f;
                if (v >= bld_h && v < 0.66f) {
                    site_art_mix3(&r, &g, &b, 0.04f, 0.06f, 0.10f, 0.92f);
                    float wx = fmodf(u * 48.0f, 1.0f);
                    float wy = fmodf(v * 32.0f, 1.0f);
                    if (wx > 0.30f && wx < 0.65f && wy > 0.35f && wy < 0.65f) {
                        site_art_mix3(&r, &g, &b, 0.95f, 0.72f, 0.42f, 0.55f);
                    }
                }
                /* Water reflections below horizon */
                if (v >= 0.66f) {
                    float wt = (v - 0.66f) / 0.34f;
                    site_art_mix3(&r, &g, &b, 0.03f, 0.07f, 0.14f, 0.82f);
                    float rip = 0.5f + 0.5f * sinf(v * 95.0f + sinf(u * 18.0f) * 1.4f);
                    float col_glow = expf(-fabsf(u - 0.68f) * 6.5f) * (1.0f - wt * 0.45f);
                    site_art_mix3(&r, &g, &b, 0.18f, 0.82f, 0.98f, col_glow * (0.35f + 0.55f * rip));
                }
            } else if (m == 1) {
                /* Amber Vinyl Rings */
                r = 0.09f + 0.12f * (1.0f - v);
                g = 0.06f + 0.07f * (1.0f - v);
                b = 0.05f + 0.05f * u;
                float dx = u - 0.50f, dy = v - 0.50f;
                float d  = sqrtf(dx * dx + dy * dy);
                float ang = atan2f(dy, dx);
                float disc = 1.0f - site_art_smoothstep(0.42f, 0.44f, d);
                float groove = 0.5f + 0.5f * sinf(d * 180.0f);
                float spec = powf(0.5f + 0.5f * cosf(ang * 2.0f - 0.9f), 3.0f);
                float dr = 0.10f + 0.16f * spec + 0.04f * groove;
                float dg = 0.08f + 0.11f * spec + 0.03f * groove;
                float db = 0.07f + 0.06f * spec + 0.02f * groove;
                site_art_mix3(&r, &g, &b, dr, dg, db, disc);
                /* Warm amber center label */
                float lbl = 1.0f - site_art_smoothstep(0.155f, 0.170f, d);
                site_art_mix3(&r, &g, &b, 0.95f, 0.56f, 0.22f, lbl);
                float ring = expf(-fabsf(d - 0.29f) * 55.0f);
                site_art_mix3(&r, &g, &b, 0.96f, 0.68f, 0.36f, ring * 0.45f);
                float hole = 1.0f - site_art_smoothstep(0.032f, 0.044f, d);
                site_art_mix3(&r, &g, &b, 0.05f, 0.04f, 0.04f, hole);
            } else if (m == 2) {
                /* Deep Oceanic Bioluminescent Waves */
                r = 0.02f + 0.05f * (1.0f - v);
                g = 0.11f + 0.22f * (1.0f - v);
                b = 0.22f + 0.34f * (1.0f - v);
                float dx = u - 0.50f, dy = v - 0.36f;
                float d  = sqrtf(dx * dx + dy * dy);
                site_art_mix3(&r, &g, &b, 0.14f, 0.85f, 0.82f, expf(-d * 3.8f) * 0.55f);
                for (int w = 0; w < 4; w++) {
                    float base_y = 0.42f + (float)w * 0.14f;
                    float wave_y = base_y + 0.055f * sinf(u * (7.0f + (float)w * 1.6f) + (float)w * 1.3f);
                    float fill = site_art_smoothstep(wave_y - 0.012f, wave_y + 0.012f, v);
                    float crest = expf(-fabsf(v - wave_y) * 52.0f);
                    float shade = 0.85f - (float)w * 0.16f;
                    site_art_mix3(&r, &g, &b, 0.02f * shade, 0.16f * shade, 0.28f * shade, fill * 0.72f);
                    site_art_mix3(&r, &g, &b, 0.32f, 0.96f, 0.90f, crest * 0.62f);
                }
            } else if (m == 3) {
                /* Crimson Prism & Spectral Dispersion */
                r = 0.09f + 0.10f * u;
                g = 0.04f + 0.05f * (1.0f - v);
                b = 0.14f + 0.16f * (1.0f - u);
                /* Incoming white beam from left */
                float in_y = 0.54f - (u - 0.10f) * 0.14f;
                if (u < 0.46f) {
                    float bm = expf(-fabsf(v - in_y) * 55.0f);
                    site_art_mix3(&r, &g, &b, 0.96f, 0.94f, 1.00f, bm * 0.85f);
                } else {
                    /* Dispersed cyan / amber / crimson rays on right */
                    float t = (u - 0.46f);
                    float r1 = expf(-fabsf(v - (0.49f - t * 0.36f)) * 42.0f);
                    float r2 = expf(-fabsf(v - (0.50f + t * 0.04f)) * 42.0f);
                    float r3 = expf(-fabsf(v - (0.51f + t * 0.42f)) * 42.0f);
                    site_art_mix3(&r, &g, &b, 0.12f, 0.84f, 0.98f, r1 * 0.85f);
                    site_art_mix3(&r, &g, &b, 0.98f, 0.72f, 0.26f, r2 * 0.85f);
                    site_art_mix3(&r, &g, &b, 0.95f, 0.26f, 0.44f, r3 * 0.88f);
                }
                /* Center glass triangle */
                float ty = (v - 0.18f) / 0.64f;
                if (ty >= 0.0f && ty <= 1.0f) {
                    float half_w = ty * 0.34f;
                    float dist_edge = fabsf(fabsf(u - 0.50f) - half_w);
                    if (fabsf(u - 0.50f) <= half_w) {
                        site_art_mix3(&r, &g, &b, 0.24f, 0.16f, 0.36f, 0.52f);
                    }
                    float rim = expf(-dist_edge * 65.0f);
                    float bot = (ty > 0.94f && fabsf(u - 0.50f) <= half_w) ? 0.75f : 0.0f;
                    site_art_mix3(&r, &g, &b, 0.98f, 0.48f, 0.66f, (rim > bot ? rim : bot) * 0.85f);
                }
            } else {
                /* Sunset Synthwave Solar Horizon */
                r = 0.14f + 0.46f * site_art_smoothstep(0.0f, 0.65f, v);
                g = 0.05f + 0.16f * site_art_smoothstep(0.15f, 0.65f, v);
                b = 0.26f + 0.22f * (1.0f - v);
                float dx = u - 0.50f, dy = v - 0.44f;
                float d  = sqrtf(dx * dx + dy * dy);
                float sun = 1.0f - site_art_smoothstep(0.24f, 0.255f, d);
                if (sun > 0.01f && v < 0.66f) {
                    float stripe = (v > 0.46f && fmodf(v * 24.0f, 1.0f) < 0.26f) ? 0.0f : 1.0f;
                    float sr = 1.00f;
                    float sg = 0.86f - (v - 0.20f) * 1.35f;
                    float sb = 0.32f + (v - 0.20f) * 0.45f;
                    site_art_mix3(&r, &g, &b, sr, sg, sb, sun * stripe);
                }
                if (v >= 0.64f) {
                    float gz = (v - 0.64f) / 0.36f + 0.06f;
                    site_art_mix3(&r, &g, &b, 0.07f, 0.03f, 0.14f, 0.90f);
                    float gx = fabsf(fmodf((u - 0.50f) / gz * 2.2f + 50.5f, 1.0f) - 0.5f);
                    float gy = fabsf(fmodf(1.2f / gz, 1.0f) - 0.5f);
                    float gl = expf(-gx * 26.0f) + expf(-gy * 22.0f);
                    site_art_mix3(&r, &g, &b, 0.96f, 0.28f, 0.72f, gl * 0.58f);
                }
            }

            /* Subtle optical vignette */
            float vx = (u - 0.5f) * 2.0f, vy = (v - 0.5f) * 2.0f;
            float vig = 1.0f - 0.22f * (vx * vx + vy * vy);
            if (vig < 0.65f) vig = 0.65f;

            size_t off = ((size_t)y * (size_t)W + (size_t)x) * 4u;
            px[off + 0u] = site_art_u8(r * vig);
            px[off + 1u] = site_art_u8(g * vig);
            px[off + 2u] = site_art_u8(b * vig);
            px[off + 3u] = 255u;
        }
    }

    ig_image_t img = ig_image_create_rgba8(
        ctx, px, W, H, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP | IG_IMAGE_CLAMP | IG_IMAGE_SRGB);
    free(px);
    if (!ig_image_is_null(img)) {
        ig_image_own_in_scope(ctx, img);
    }
    return img;
}

/* Crisp 256x256 procedural GPU Avatar emblem (Stonebreak Obsidian + Electric Cyan / Amber prism) */
static inline ig_image_t site_art_create_avatar(ig_ctx_t *ctx) {
    if (!ctx) return IG_IMAGE_NULL;
    const uint32_t W = 256u;
    const uint32_t H = 256u;
    uint8_t *px = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    if (!px) return IG_IMAGE_NULL;

    const float aa_uv = 1.5f / (float)W;

    for (uint32_t y = 0u; y < H; y++) {
        float v = ((float)y + 0.5f) / (float)H;
        for (uint32_t x = 0u; x < W; x++) {
            float u = ((float)x + 0.5f) / (float)W;
            float r = 0.08f + 0.10f * (1.0f - v);
            float g = 0.14f + 0.24f * (1.0f - v);
            float b = 0.24f + 0.34f * (1.0f - v);

            /* Warm radial key light */
            float lx = u - 0.32f, ly = v - 0.28f;
            float ld = sqrtf(lx * lx + ly * ly);
            site_art_mix3(&r, &g, &b, 0.10f, 0.76f, 0.94f, expf(-ld * 2.8f) * 0.65f);

            /* Minimal stylized silhouette (head + shoulders) with analytical AA */
            float hx = u - 0.50f, hy = v - 0.38f;
            float hd = sqrtf(hx * hx + hy * hy);
            float head = 1.0f - site_art_smoothstep(0.175f - aa_uv, 0.175f + aa_uv, hd);
            site_art_mix3(&r, &g, &b, 0.95f, 0.97f, 1.00f, head * 0.95f);

            float sx = (u - 0.50f) / 0.33f, sy = (v - 0.84f) / 0.26f;
            float sd = sqrtf(sx * sx + sy * sy);
            float sgrad = sqrtf((sx / 0.33f) * (sx / 0.33f) + (sy / 0.26f) * (sy / 0.26f));
            float sd_uv = (sgrad > 1e-4f) ? ((sd - 0.98f) / sgrad) : (sd - 0.98f);
            float shld = 1.0f - site_art_smoothstep(-aa_uv, aa_uv, sd_uv);
            site_art_mix3(&r, &g, &b, 0.92f, 0.95f, 0.99f, shld * 0.93f);

            /* Subtle molten-amber accent rim */
            float rx = u - 0.72f, ry = v - 0.74f;
            site_art_mix3(&r, &g, &b, 0.95f, 0.64f, 0.36f, expf(-sqrtf(rx * rx + ry * ry) * 3.5f) * 0.35f);

            size_t off = ((size_t)y * (size_t)W + (size_t)x) * 4u;
            px[off + 0u] = site_art_u8(r);
            px[off + 1u] = site_art_u8(g);
            px[off + 2u] = site_art_u8(b);
            px[off + 3u] = 255u;
        }
    }

    ig_image_t img = ig_image_create_rgba8(
        ctx, px, W, H, IG_IMAGE_LINEAR | IG_IMAGE_MIPMAP | IG_IMAGE_CLAMP | IG_IMAGE_SRGB);
    free(px);
    if (!ig_image_is_null(img)) {
        ig_image_own_in_scope(ctx, img);
    }
    return img;
}

#endif /* IGNI_FLAGSHIP_SITE_ART_GEN_H */
