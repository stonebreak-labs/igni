#ifndef SITE_MUSIC_VIZ_H
#define SITE_MUSIC_VIZ_H

#include <igniteui/igniteui.h>
#include <math.h>
#include <string.h>

/* Backend-guarded shader payloads: WGSL/GLSL ES 3.00 only on __wasm__, SPIR-V only on native. */
#ifdef __wasm__
#include "shaders/music_viz_web.h"
#else
static const uint32_t k_music_viz_frag_spv[] =
#include "shaders/music_viz.frag.spv.h"
;
#endif

typedef struct {
    float  bars[24];
    float  peaks[24];
    float  peak_vel[24];
    float  wave[32];
    float  bass;
    float  energy;
    float  phase;
    float  radial_angle;
    double song_sec;
} site_viz_sim_t;

static inline iui_shader_t site_music_viz_register(iui_ctx_t *ctx) {
    iui_shader_desc_t desc = {
        .name             = "swampbox.music_viz",
#ifdef __wasm__
        .spirv_words      = NULL,
        .spirv_word_count = 0u,
        .wgsl_src         = k_music_viz_wgsl,
        .glsl_es300_src   = k_music_viz_webgl2,
#else
        .spirv_words      = k_music_viz_frag_spv,
        .spirv_word_count = (uint32_t)(sizeof(k_music_viz_frag_spv) / sizeof(k_music_viz_frag_spv[0])),
        .wgsl_src         = NULL,
        .glsl_es300_src   = NULL,
#endif
    };
    return iui_shader_register(ctx, &desc);
}

/* Synthesize musical 24-band FFT spectrum + 32-sample oscilloscope waveform at song time `t` */
static inline void site_viz_synth_target(double t, int track_idx, float intensity,
                                         float out_bars[24], float out_wave[32]) {
    static const float k_bpm[5]   = { 118.0f, 126.0f, 96.0f, 112.0f, 132.0f };
    static const float k_sub[5]   = { 1.05f, 1.18f, 0.92f, 1.00f, 1.15f };
    static const float k_spark[5] = { 0.85f, 1.05f, 0.72f, 0.95f, 1.10f };
    int ti = (track_idx >= 0 && track_idx < 5) ? track_idx : 0;

    float bpm  = k_bpm[ti];
    float beat = (float)(t * (double)(bpm / 60.0f));
    float b_frac = beat - floorf(beat);
    float kick = expf(-b_frac * 5.8f) * k_sub[ti];
    float half_f = (beat * 0.5f + 0.5f) - floorf(beat * 0.5f + 0.5f);
    float snare = expf(-half_f * 9.5f) * 0.82f;
    float hat_f = (beat * 2.0f) - floorf(beat * 2.0f);
    float hihat = expf(-hat_f * 14.0f) * 0.45f * k_spark[ti];

    float tf = (float)t;
    for (int i = 0; i < 24; i++) {
        float u = (float)i / 23.0f;
        /* Sub-bass + punchy kick envelope on low bins */
        float low  = expf(-u * 4.2f) * (0.28f + 0.68f * kick + 0.14f * sinf(tf * 2.3f + (float)i * 0.4f));
        /* Musical melody & vocal harmonics across mid bins */
        float mid_env = expf(-powf((u - 0.36f) / 0.24f, 2.0f));
        float mid  = mid_env * (0.26f + 0.36f * snare +
                                0.24f * (0.5f + 0.5f * sinf(tf * 3.4f + (float)i * 0.72f + (float)ti)) +
                                0.14f * (0.5f + 0.5f * cosf(tf * 5.1f - (float)i * 0.55f)));
        /* Air & cymbal shimmer across upper bins */
        float hi_env = expf(-powf((u - 0.76f) / 0.22f, 2.0f));
        float hi   = hi_env * (0.14f + 0.42f * hihat +
                               0.18f * (0.5f + 0.5f * sinf(tf * 7.8f + (float)i * 1.15f)));
        float val = (low + mid + hi) * intensity;
        if (val < 0.04f) val = 0.04f;
        if (val > 0.98f) val = 0.98f;
        out_bars[i] = val;
    }

    for (int i = 0; i < 32; i++) {
        float u = (float)i / 31.0f;
        float w = 0.46f * sinf(u * 6.2831853f * 2.0f + tf * 4.2f) * (0.55f + 0.55f * kick)
                + 0.28f * sinf(u * 6.2831853f * 3.5f - tf * 6.8f + (float)ti) * (0.45f + 0.55f * snare)
                + 0.16f * cosf(u * 6.2831853f * 6.0f + tf * 10.5f) * (0.35f + 0.65f * hihat);
        out_wave[i] = iui_clampf(w * intensity, -0.96f, 0.96f);
    }
}

/* Deterministic rich frozen musical pose on mount / pause (0% idle CPU, 0.0000% roundtrip!) */
static inline void site_viz_init_frozen_pose(site_viz_sim_t *sim, int track_idx, float intensity) {
    if (!sim) return;
    memset(sim, 0, sizeof(*sim));
    sim->song_sec = 4.35 + (double)(track_idx % 5) * 1.15;
    float tb[24], tw[32];
    site_viz_synth_target(sim->song_sec, track_idx, intensity, tb, tw);
    float bass_sum = 0.0f, max_e = 0.0f;
    for (int i = 0; i < 24; i++) {
        sim->bars[i]     = tb[i];
        sim->peaks[i]    = iui_clampf(tb[i] + 0.07f + 0.05f * sinf((float)i * 0.9f), tb[i], 0.99f);
        sim->peak_vel[i] = 0.0f;
        if (i < 5) bass_sum += tb[i];
        if (tb[i] > max_e) max_e = tb[i];
    }
    for (int i = 0; i < 32; i++) {
        sim->wave[i] = tw[i];
    }
    sim->bass         = bass_sum / 5.0f;
    sim->energy       = max_e;
    sim->phase        = 2.15f + (float)track_idx * 0.65f;
    sim->radial_angle = 0.72f + (float)track_idx * 0.35f;
}

/* Exact dt-normalized Swampbox AudioVisualizer.qml envelope & gravity peak physics */
static inline void site_viz_step(site_viz_sim_t *sim, double dt_sec, int track_idx,
                                 float intensity, float speed_mult) {
    if (!sim) return;
    float dt = (float)dt_sec;
    if (dt < 0.0001f) dt = 1.0f / 60.0f;
    if (dt > 0.05f)   dt = 0.05f;
    float frames60 = dt * 60.0f;

    sim->song_sec += (double)dt * (double)(speed_mult > 0.05f ? speed_mult : 1.0f);

    float tb[24], tw[32];
    site_viz_synth_target(sim->song_sec, track_idx, intensity, tb, tw);

    /* Exact Swampbox 60Hz rates normalized to arbitrary refresh rate (60 / 120 / 144 Hz) */
    float k_atk = 1.0f - powf(1.0f - 0.36f, frames60);
    float k_rel = 1.0f - powf(1.0f - 0.14f, frames60);
    float k_wav = 1.0f - powf(1.0f - 0.32f, frames60);
    float grav  = 0.0011f * frames60;

    float bass_sum = 0.0f;
    float max_e    = 0.0f;
    for (int i = 0; i < 24; i++) {
        float cur = sim->bars[i];
        float tgt = tb[i];
        cur += (tgt - cur) * (tgt > cur ? k_atk : k_rel);
        sim->bars[i] = cur;

        /* Floating gravity-accelerated peak-hold cap with brief hang time */
        if (cur >= sim->peaks[i]) {
            sim->peaks[i]    = cur;
            sim->peak_vel[i] = -0.0015f; /* gentle upward hang before gravity pulls down */
        } else {
            sim->peak_vel[i] += grav;
            sim->peaks[i]    -= sim->peak_vel[i] * frames60;
            if (sim->peaks[i] < cur) {
                sim->peaks[i]    = cur;
                sim->peak_vel[i] = 0.0f;
            }
        }
        if (i < 5) bass_sum += cur;
        if (cur > max_e) max_e = cur;
    }

    for (int i = 0; i < 32; i++) {
        sim->wave[i] += (tw[i] - sim->wave[i]) * k_wav;
        float aw = fabsf(sim->wave[i]);
        if (aw > max_e) max_e = aw;
    }

    sim->bass   = bass_sum / 5.0f;
    sim->energy = max_e;
    /* Monotonic integrated phase & radial rotation (never raw bass jitter!) */
    sim->phase        += (0.042f + sim->bass * 0.095f) * frames60;
    sim->radial_angle += (0.0035f + sim->bass * 0.009f) * frames60;
}

static inline void site_viz_pack_params(const site_viz_sim_t *sim,
                                        int mode, bool showcase,
                                        float radial_cy_norm, float intensity,
                                        bool use_custom_accent, iui_rgba_t custom_accent,
                                        float alpha_scale, float radial_inner_r,
                                        float out_params[IUI_SHADER_MAX_PARAMS]) {
    memset(out_params, 0, sizeof(float) * IUI_SHADER_MAX_PARAMS);
    if (!sim) return;
    memcpy(out_params + 0,  sim->bars,  sizeof(float) * 24u);
    memcpy(out_params + 24, sim->peaks, sizeof(float) * 24u);
    memcpy(out_params + 48, sim->wave,  sizeof(float) * 32u);
    /* u_params[20] (indices 80..83) */
    out_params[80] = sim->bass;
    out_params[81] = sim->energy;
    out_params[82] = sim->phase;
    out_params[83] = sim->radial_angle;
    /* u_params[21] (indices 84..87) */
    out_params[84] = (float)mode;
    out_params[85] = showcase ? 1.0f : 0.0f;
    out_params[86] = radial_cy_norm;
    out_params[87] = intensity;
    /* u_params[22] (indices 88..91) */
    out_params[88] = custom_accent.r;
    out_params[89] = custom_accent.g;
    out_params[90] = custom_accent.b;
    out_params[91] = use_custom_accent ? 1.0f : 0.0f;
    /* u_params[23] (indices 92..95) */
    out_params[92] = alpha_scale;
    out_params[93] = radial_inner_r;
    out_params[94] = 0.0f;
    out_params[95] = 0.0f;
}

#endif /* SITE_MUSIC_VIZ_H */
