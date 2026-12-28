#ifndef IGNI_SITE_SWAMPBOX_CATALOG_H
#define IGNI_SITE_SWAMPBOX_CATALOG_H

#include <igni/igni.h>
#include <igni/backends/ig_image_load.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SB_DEMO_TRACK_COUNT 10
#define SB_DEMO_ART_COUNT   10
#define SB_DEMO_PL_COUNT    4
#define SB_DEMO_ALBUM_COUNT 4
#define SB_DEMO_ARTIST_COUNT 4

typedef struct {
    const char *video_id;
    const char *title;
    const char *artist;
    const char *album;
    const char *art_uri;
    const char *codec;
    int         art_idx;
    double      duration_sec;
    uint64_t    size_bytes;
    float       bpm;
    bool        initial_liked;
    bool        initial_offline;
} sb_demo_track_t;

typedef struct {
    const char *id;
    const char *playlist_id;
    const char *title;
    const char *subtitle;
    const char *kind;
    int         art_idx;
    int         track_indices[6];
    int         track_count;
} sb_demo_collection_t;

typedef struct {
    double      time_sec;
    const char *text;
} sb_demo_lyric_t;

static const sb_demo_track_t k_sb_demo_tracks[SB_DEMO_TRACK_COUNT] = {
    { "sb_t01", "Phantom Days",           "Dark Tranquillity", "Moment",             "art://0", "Opus 256k",  0, 239.0, 7420000u,  136.0f, true,  true  },
    { "sb_t02", "Nocturne Telemetry",     "Obsidian Foundry",  "Vulkan Skies",       "art://1", "FLAC 96kHz", 1, 214.0, 21400000u, 118.0f, true,  true  },
    { "sb_t03", "Copper Horizon",         "Amber Signal",      "Thermal Drift",      "art://2", "Opus 256k",  2, 268.0, 8150000u,  104.0f, false, true  },
    { "sb_t04", "Subpixel Rain",          "Kestrel & Tape",    "Glass Perimeter",    "art://3", "Opus 256k",  3, 198.0, 6280000u,  124.0f, true,  false },
    { "sb_t05", "Crimson Framebuffer",    "Vesper Circuit",    "Linear Light",       "art://4", "FLAC 48kHz", 4, 286.0, 25900000u, 142.0f, false, false },
    { "sb_t06", "Bioluminescent Tide",    "Deep Shelf",        "Abyssal Relay",      "art://5", "Opus 256k",  5, 251.0, 7890000u,   96.0f, true,  true  },
    { "sb_t07", "Zero Copy Midnight",     "Stonebreak Radio",  "Direct Scanout",     "art://6", "Opus 256k",  6, 224.0, 7010000u,  128.0f, false, false },
    { "sb_t08", "Emerald Pulse",          "Helios Foundry",    "Phosphor Bloom",     "art://7", "Opus 256k",  7, 206.0, 6410000u,  132.0f, true,  false },
    { "sb_t09", "Solar Grid Overdrive",   "Neon Parallax",     "Vector Dusk",        "art://8", "FLAC 48kHz", 8, 245.0, 22100000u, 120.0f, false, true  },
    { "sb_t10", "Silent Cache Eviction",  "Kestrel & Tape",    "Glass Perimeter",    "art://9", "Opus 256k",  9, 192.0, 5940000u,  110.0f, false, false },
};

static const sb_demo_collection_t k_sb_demo_playlists[SB_DEMO_PL_COUNT] = {
    { "liked",       "LM",         "Liked Music",        "Auto playlist · 5 tracks", "playlist", 0, { 0, 1, 3, 5, 7 }, 5 },
    { "VL_NIGHT",    "PL_NIGHT",   "Late Night Coding",  "Studio Mix · 5 tracks",    "playlist", 1, { 1, 3, 6, 8, 9 }, 5 },
    { "VL_METAL",    "PL_METAL",   "Melodic & Heavy",    "Curated · 4 tracks",       "playlist", 4, { 0, 4, 6, 7    }, 4 },
    { "VL_AMBIENT",  "PL_AMBIENT", "Deep Focus Drift",   "Instrumental · 4 tracks",  "playlist", 5, { 2, 5, 8, 9    }, 4 },
};

static const sb_demo_collection_t k_sb_demo_albums[SB_DEMO_ALBUM_COUNT] = {
    { "MPRE_MOMENT",  "OLAK_MOM",  "Moment",          "Dark Tranquillity · 2020", "album", 0, { 0, 4, 6 }, 3 },
    { "MPRE_VULKAN",  "OLAK_VUL",  "Vulkan Skies",    "Obsidian Foundry · 2026",  "album", 1, { 1, 7, 8 }, 3 },
    { "MPRE_GLASS",   "OLAK_GLA",  "Glass Perimeter", "Kestrel & Tape · 2025",    "album", 3, { 3, 9, 2 }, 3 },
    { "MPRE_ABYSS",   "OLAK_ABY",  "Abyssal Relay",   "Deep Shelf · 2025",        "album", 5, { 5, 2, 8 }, 3 },
};

static const sb_demo_collection_t k_sb_demo_artists[SB_DEMO_ARTIST_COUNT] = {
    { "UC_DT",       "PL_ART_DT",  "Dark Tranquillity", "Melodic Death · Gothenburg", "artist", 0, { 0, 4, 7 }, 3 },
    { "UC_OBSIDIAN", "PL_ART_OB",  "Obsidian Foundry",  "Analog Synth · 2 releases",  "artist", 1, { 1, 6, 8 }, 3 },
    { "UC_KESTREL",  "PL_ART_KE",  "Kestrel & Tape",    "Ambient Glitch · 2 albums",  "artist", 3, { 3, 9, 5 }, 3 },
    { "UC_VESPER",   "PL_ART_VE",  "Vesper Circuit",    "Electro-Industrial",         "artist", 4, { 4, 2, 0 }, 3 },
};

static const sb_demo_lyric_t k_sb_demo_lyrics[] = {
    {   0.0, "Static hums along the glass horizon" },
    {  14.0, "Every frame aligned in linear light" },
    {  28.0, "Fading echoes of a distant signal" },
    {  42.0, "Cutting sharply through the midnight wire" },
    {  56.0, "Hold the rhythm as the phosphor rises" },
    {  70.0, "Phantom days behind the frosted pane" },
    {  84.0, "Subtle pulses keep the room in motion" },
    {  98.0, "Quiet fire underneath the rain" },
    { 114.0, "Turn the dial until the static settles" },
    { 130.0, "Every shadow cast in crystal clear" },
    { 148.0, "Carry forward through the velvet silence" },
    { 166.0, "Zero jitter in the atmosphere" },
    { 186.0, "Drift beyond the amber skyline glow" },
    { 208.0, "Let the final chord dissolve to snow" },
};

typedef struct {
    float r0, g0, b0;
    float r1, g1, b1;
    float acc_r, acc_g, acc_b;
    int   pattern; /* 0=horizon, 1=rings, 2=waves, 3=prism, 4=grid */
} sb_demo_art_palette_t;

static const sb_demo_art_palette_t k_sb_demo_palettes[SB_DEMO_ART_COUNT] = {
    { 0.14f, 0.04f, 0.05f, 0.86f, 0.28f, 0.18f, 0.90f, 0.42f, 0.30f, 3 }, /* 0: Moment crimson/ember */
    { 0.04f, 0.07f, 0.16f, 0.14f, 0.64f, 0.92f, 0.36f, 0.74f, 0.96f, 0 }, /* 1: Nocturne cyan */
    { 0.14f, 0.08f, 0.04f, 0.90f, 0.56f, 0.16f, 0.92f, 0.64f, 0.28f, 1 }, /* 2: Copper amber */
    { 0.08f, 0.06f, 0.18f, 0.58f, 0.38f, 0.92f, 0.68f, 0.52f, 0.96f, 2 }, /* 3: Violet rain */
    { 0.16f, 0.04f, 0.12f, 0.88f, 0.20f, 0.48f, 0.92f, 0.38f, 0.62f, 3 }, /* 4: Crimson prism */
    { 0.03f, 0.10f, 0.14f, 0.12f, 0.78f, 0.68f, 0.26f, 0.84f, 0.74f, 2 }, /* 5: Bioluminescent teal */
    { 0.07f, 0.09f, 0.15f, 0.40f, 0.56f, 0.94f, 0.50f, 0.66f, 0.96f, 4 }, /* 6: Cobalt scanout */
    { 0.04f, 0.12f, 0.08f, 0.22f, 0.82f, 0.48f, 0.34f, 0.86f, 0.58f, 1 }, /* 7: Emerald pulse */
    { 0.16f, 0.05f, 0.18f, 0.94f, 0.48f, 0.28f, 0.92f, 0.56f, 0.42f, 4 }, /* 8: Sunset grid */
    { 0.06f, 0.08f, 0.12f, 0.54f, 0.68f, 0.82f, 0.62f, 0.74f, 0.88f, 0 }, /* 9: Frost silver */
};

static inline uint8_t sb_art_u8(float v) {
    if (v <= 0.0f) return 0u;
    if (v >= 1.0f) return 255u;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static inline ig_rgba_t sb_demo_art_accent(int idx) {
    int m = ((idx % SB_DEMO_ART_COUNT) + SB_DEMO_ART_COUNT) % SB_DEMO_ART_COUNT;
    const sb_demo_art_palette_t *p = &k_sb_demo_palettes[m];
    return ig_rgba(p->acc_r, p->acc_g, p->acc_b, 1.0f);
}

static inline ig_image_t sb_demo_create_cover(ig_ctx_t *ctx, int idx) {
    if (!ctx) return IG_IMAGE_NULL;
    int m = ((idx % SB_DEMO_ART_COUNT) + SB_DEMO_ART_COUNT) % SB_DEMO_ART_COUNT;
    const sb_demo_art_palette_t *p = &k_sb_demo_palettes[m];
    const uint32_t W = 128u, H = 128u;
    uint8_t *px = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    if (!px) return IG_IMAGE_NULL;

    for (uint32_t y = 0u; y < H; y++) {
        float v = ((float)y + 0.5f) / (float)H;
        for (uint32_t x = 0u; x < W; x++) {
            float u = ((float)x + 0.5f) / (float)W;
            float dx = u - 0.5f, dy = v - 0.5f;
            float dist = sqrtf(dx * dx + dy * dy);
            float grad = 0.25f + 0.75f * (1.0f - v * 0.85f);
            float r = p->r0 * (1.0f - grad) + p->r1 * grad * 0.42f;
            float g = p->g0 * (1.0f - grad) + p->g1 * grad * 0.42f;
            float b = p->b0 * (1.0f - grad) + p->b1 * grad * 0.42f;

            float glow = 0.0f;
            if (p->pattern == 0) {
                /* Moon orb + reflective horizon */
                float orb = expf(-((u - 0.56f) * (u - 0.56f) + (v - 0.34f) * (v - 0.34f)) * 28.0f);
                float hor = expf(-fabsf(v - 0.62f) * 18.0f) * (0.45f + 0.55f * sinf(u * 18.0f));
                glow = orb * 0.95f + (hor > 0.0f ? hor * 0.55f : 0.0f);
            } else if (p->pattern == 1) {
                /* Concentric vinyl / acoustic rings */
                float rings = 0.5f + 0.5f * sinf(dist * 46.0f);
                glow = expf(-dist * 3.1f) * (0.45f + 0.55f * rings);
            } else if (p->pattern == 2) {
                /* Layered harmonic waves */
                float w1 = expf(-fabsf(v - (0.46f + 0.12f * sinf(u * 7.5f + (float)m))) * 22.0f);
                float w2 = expf(-fabsf(v - (0.64f + 0.10f * cosf(u * 9.0f - (float)m))) * 18.0f);
                glow = w1 * 0.85f + w2 * 0.65f;
            } else if (p->pattern == 3) {
                /* Diagonal luminous prism beam + monolith stripe */
                float stripe = expf(-fabsf(u - 0.50f) * 14.0f) * (v > 0.14f && v < 0.86f ? 0.65f : 0.0f);
                float beam = expf(-fabsf((u - 0.18f) * 0.72f - (v - 0.20f)) * 16.0f);
                glow = stripe * 0.75f + beam * 0.85f;
            } else {
                /* Solar disc + perspective synth grid */
                float sun = expf(-((u - 0.5f) * (u - 0.5f) + (v - 0.36f) * (v - 0.36f)) * 24.0f);
                float grid = (v > 0.56f) ? (expf(-fabsf(sinf(u * 26.0f / (v - 0.42f))) * 10.0f) * 0.35f +
                                            expf(-fabsf(sinf((v - 0.56f) * 44.0f)) * 10.0f) * 0.35f) : 0.0f;
                glow = sun * 0.9f + grid;
            }

            float vig = 1.0f - dist * 0.52f;
            if (vig < 0.35f) vig = 0.35f;
            r = (r + p->r1 * glow * 0.88f) * vig;
            g = (g + p->g1 * glow * 0.88f) * vig;
            b = (b + p->b1 * glow * 0.88f) * vig;
            /* Crisp highlight accent core */
            float core = glow > 0.72f ? (glow - 0.72f) * 1.4f : 0.0f;
            r += core * 0.55f; g += core * 0.55f; b += core * 0.55f;

            size_t off = ((size_t)y * (size_t)W + (size_t)x) * 4u;
            px[off + 0u] = sb_art_u8(r);
            px[off + 1u] = sb_art_u8(g);
            px[off + 2u] = sb_art_u8(b);
            px[off + 3u] = 255u;
        }
    }

    ig_image_t img = ig_image_create_rgba8(ctx, px, W, H, IG_IMAGE_MIPMAP | IG_IMAGE_LINEAR);
    free(px);
    return img;
}

#endif /* IGNI_SITE_SWAMPBOX_CATALOG_H */
