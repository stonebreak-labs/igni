#include "iui_color.h"
#include "iui_theme.h"

#include <math.h>

static void rgb_to_hsl(float r, float g, float b, float *h_out, float *s_out, float *l_out) {
    float mx = fmaxf(r, fmaxf(g, b));
    float mn = fminf(r, fminf(g, b));
    float l = (mx + mn) * 0.5f;
    float d = mx - mn;
    float h = 0.0f, s = 0.0f;
    if (d > 1e-5f) {
        s = (l > 0.5f) ? (d / (2.0f - mx - mn)) : (d / (mx + mn));
        if (mx == r)      h = (g - b) / d + (g < b ? 6.0f : 0.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else              h = (r - g) / d + 4.0f;
        h /= 6.0f;
    }
    *h_out = h;
    *s_out = s;
    *l_out = l;
}

static float hue2rgb(float p, float q, float t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f)        return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

static iui_rgba_t hsl_to_rgba(float h, float s, float l) {
    if (s <= 1e-5f) return (iui_rgba_t){ l, l, l, 1.0f };
    float q = (l < 0.5f) ? (l * (1.0f + s)) : (l + s - l * s);
    float p = 2.0f * l - q;
    return (iui_rgba_t){
        hue2rgb(p, q, h + 1.0f / 3.0f),
        hue2rgb(p, q, h),
        hue2rgb(p, q, h - 1.0f / 3.0f),
        1.0f,
    };
}

bool iui_color_extract_rgba(const uint8_t *rgba, uint32_t w, uint32_t h,
                            iui_rgba_t *out_dominant, iui_rgba_t *out_vivid) {
    if (!rgba || w == 0 || h == 0) return false;
    float bin_w[12] = { 0 };
    float bin_r[12] = { 0 }, bin_g[12] = { 0 }, bin_b[12] = { 0 };

    uint32_t step_x = w > 48 ? w / 48 : 1;
    uint32_t step_y = h > 48 ? h / 48 : 1;

    for (uint32_t y = 0; y < h; y += step_y) {
        for (uint32_t x = 0; x < w; x += step_x) {
            const uint8_t *p = rgba + ((size_t)y * w + x) * 4u;
            if (p[3] < 128u) continue;
            float r = (float)p[0] / 255.0f;
            float g = (float)p[1] / 255.0f;
            float b = (float)p[2] / 255.0f;
            float hh, ss, ll;
            rgb_to_hsl(r, g, b, &hh, &ss, &ll);

            if (ll < 0.08f || ll > 0.92f || ss < 0.14f) continue;

            float lum_w = 1.0f - fabsf(ll - 0.50f) * 1.4f;
            if (lum_w < 0.15f) lum_w = 0.15f;
            float wt = ss * ss * lum_w;
            int bi = (int)floorf(hh * 12.0f) % 12;
            if (bi < 0) bi += 12;
            bin_w[bi] += wt;
            bin_r[bi] += r * wt;
            bin_g[bi] += g * wt;
            bin_b[bi] += b * wt;
        }
    }

    int best = -1;
    float best_w = 0.0f;
    for (int i = 0; i < 12; i++) {
        if (bin_w[i] > best_w) {
            best_w = bin_w[i];
            best = i;
        }
    }

    if (best < 0 || best_w <= 0.01f) {
        return false;
    }

    iui_rgba_t dom = {
        bin_r[best] / best_w,
        bin_g[best] / best_w,
        bin_b[best] / best_w,
        1.0f,
    };

    /* Lift dark hues using WCAG linearized relative luminance (>= 0.32 -> >= 5:1 on dark glass) */
    float hh, ss, ll;
    rgb_to_hsl(dom.r, dom.g, dom.b, &hh, &ss, &ll);
    float vs = fmaxf(0.64f, fminf(0.92f, ss * 1.25f));
    float vl = fmaxf(0.52f, fminf(0.66f, ll));
    iui_rgba_t vivid = hsl_to_rgba(hh, vs, vl);
    while (iui_wcag_luma(vivid) < 0.32f && vl < 0.82f) {
        vl += 0.02f;
        vivid = hsl_to_rgba(hh, vs, vl);
    }

    if (out_dominant) *out_dominant = dom;
    if (out_vivid)    *out_vivid = vivid;
    return true;
}
