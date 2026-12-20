#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define CLAY_IMPLEMENTATION
#include "iui_clay.h"
#pragma GCC diagnostic pop

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void iui_clay_noop_error(Clay_ErrorData err) { (void)err; }

bool iui_clay_surface_init(iui_clay_surface_t *s, float init_w, float init_h,
                           iui_measure_ctx_t *mctx) {
    if (!s) return false;
    memset(s, 0, sizeof(*s));
    uint32_t sz = Clay_MinMemorySize();
    s->mem = malloc(sz);
    if (!s->mem) return false;
    Clay_Context *prev_ctx = Clay_GetCurrentContext();
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(sz, s->mem);
    Clay_ErrorHandler eh = { .errorHandlerFunction = iui_clay_noop_error };
    s->ctx = Clay_Initialize(arena,
                             (Clay_Dimensions){ init_w > 1.0f ? init_w : 320.0f,
                                                init_h > 1.0f ? init_h : 64.0f },
                             eh);
    if (!s->ctx) {
        if (prev_ctx) Clay_SetCurrentContext(prev_ctx);
        free(s->mem);
        s->mem = NULL;
        return false;
    }
    Clay_SetCurrentContext(s->ctx);
    if (mctx) {
        Clay_SetMeasureTextFunction(iui_clay_measure_cb, mctx);
    }
    if (prev_ctx) {
        Clay_SetCurrentContext(prev_ctx);
    }
    return true;
}

void iui_clay_surface_use(const iui_clay_surface_t *s) {
    if (s && s->ctx) {
        Clay_SetCurrentContext(s->ctx);
    }
}

void iui_clay_surface_destroy(iui_clay_surface_t *s) {
    if (!s) return;
    if (s->ctx && Clay_GetCurrentContext() == s->ctx) {
        Clay_SetCurrentContext(NULL);
    }
    free(s->mem);
    s->mem = NULL;
    s->ctx = NULL;
}

Clay_String iui_vfmt(iui_str_arena_t *a, const char *fmt, va_list ap) {
    if (!a || !fmt) {
        return (Clay_String){ .isStaticallyAllocated = true, .length = 0, .chars = "" };
    }
    if (a->used >= sizeof(a->buf) - 256u) {
        a->used = 0u;
    }
    char *dst = a->buf + a->used;
    size_t rem = sizeof(a->buf) - a->used;
    int n = vsnprintf(dst, rem, fmt, ap);
    if (n < 0) n = 0;
    if ((size_t)n >= rem) n = (int)rem - 1;
    a->used += (size_t)n + 1u;
    return (Clay_String){ .isStaticallyAllocated = false, .length = n, .chars = dst };
}

Clay_String iui_fmt(iui_str_arena_t *a, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    Clay_String out = iui_vfmt(a, fmt, ap);
    va_end(ap);
    return out;
}

Clay_String iui_dup(iui_str_arena_t *a, const char *s) {
    if (!a || !s || !s[0]) {
        return (Clay_String){ .isStaticallyAllocated = true, .length = 0, .chars = "" };
    }
    size_t len = strlen(s);
    if (len + 1u >= sizeof(a->buf)) len = sizeof(a->buf) - 1u;
    if (a->used + len + 1u >= sizeof(a->buf)) {
        a->used = 0u;
    }
    char *dst = a->buf + a->used;
    memcpy(dst, s, len);
    dst[len] = '\0';
    a->used += len + 1u;
    return (Clay_String){ .isStaticallyAllocated = false, .length = (int32_t)len, .chars = dst };
}

Clay_String iui_str(const char *s) {
    if (!s || !s[0]) {
        return (Clay_String){ .isStaticallyAllocated = true, .length = 0, .chars = "" };
    }
    return (Clay_String){ .isStaticallyAllocated = true, .length = (int32_t)strlen(s), .chars = s };
}

Clay_Dimensions iui_clay_measure_cb(Clay_StringSlice text, Clay_TextElementConfig *cfg,
                                    void *user_data) {
    iui_measure_ctx_t *mc = (iui_measure_ctx_t *)user_data;
    if (!mc || !mc->measurer || !mc->measurer->measure) return (Clay_Dimensions){ 0.0f, 0.0f };
    float w = 0.0f, h = 0.0f;
    float sc = (mc->scale > 0.5f) ? mc->scale : 1.0f;
    mc->measurer->measure(mc->measurer->ud, cfg->fontId, (float)cfg->fontSize, sc,
                          text.chars, text.length, &w, &h);
    return (Clay_Dimensions){ .width = ceilf(w), .height = ceilf(h) };
}

void iui_measure_text_px(const iui_text_measurer_t *m, uint16_t font_id,
                         uint16_t px_size, float scale, const char *str,
                         float *out_w, float *out_h) {
    float w = 0.0f, h = 0.0f;
    if (m && m->measure && str && str[0]) {
        float sc = (scale > 0.5f) ? scale : 1.0f;
        m->measure(m->ud, font_id, (float)px_size, sc, str, (int32_t)strlen(str), &w, &h);
    }
    if (out_w) *out_w = ceilf(w);
    if (out_h) *out_h = ceilf(h);
}

void iui_ellipsize_px(char *dst, size_t cap, const char *src,
                      const iui_text_measurer_t *m, uint16_t font_id,
                      uint16_t px_size, float scale, float max_w) {
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    if (!src || !src[0]) return;
    if (!m || !m->measure) {
        snprintf(dst, cap, "%s", src);
        return;
    }
    float w = 0.0f, h = 0.0f;
    int32_t len = (int32_t)strlen(src);
    m->measure(m->ud, font_id, (float)px_size, scale, src, len, &w, &h);
    if (ceilf(w) <= max_w || max_w <= 12.0f) {
        snprintf(dst, cap, "%s", src);
        return;
    }
    const char *ell = "\xe2\x80\xa6"; /* U+2026 HORIZONTAL ELLIPSIS */
    float ew = 0.0f, eh = 0.0f;
    m->measure(m->ud, font_id, (float)px_size, scale, ell, 3, &ew, &eh);
    float budget = max_w - ceilf(ew);
    if (budget < 4.0f) budget = 4.0f;

    size_t best = 0;
    size_t pos = 0;
    while (src[pos]) {
        size_t cl = iui_utf8_char_len((const unsigned char *)(src + pos));
        if (pos + cl + 4u >= cap) break;
        m->measure(m->ud, font_id, (float)px_size, scale, src, (int32_t)(pos + cl), &w, &h);
        if (ceilf(w) > budget) break;
        best = pos + cl;
        pos += cl;
    }
    while (best > 0 && src[best - 1] == ' ') best--;
    memcpy(dst, src, best);
    memcpy(dst + best, ell, 4u);
}

void iui_emit_text_quads(const iui_renderer_t *r, float scale,
                         float lx, float ly, float lw, float lh,
                         uint16_t font_id, float logical_px, iui_rgba_t col,
                         const float clip[4], const char *txt, int32_t len) {
    iui_renderer_emit_text(r, scale, lx, ly, lw, lh, font_id, logical_px, col, clip, txt, len);
}

void iui_emit_cubic_curve(const iui_renderer_t *r, bool fg, float scale,
                          float x0, float y0, float x1, float y1,
                          iui_rgba_t col, float stroke_w, float dash_px,
                          float glow_w, float dot_r, const float clip[4]) {
    if (!r) return;
    float px0 = x0 * scale, py0 = y0 * scale;
    float px1 = x1 * scale, py1 = y1 * scale;
    float dx = (px1 - px0) * 0.48f;
    iui_flow_curve_t c = {
        .p0_p1 = { px0, py0, px0 + dx, py0 },
        .p2_p3 = { px1 - dx, py1, px1, py1 },
        .color = { col.r, col.g, col.b, col.a },
        .params = { stroke_w * scale, dash_px * scale, glow_w * scale, dot_r * scale },
        .clip = { clip[0], clip[1], clip[2], clip[3] },
    };
    iui_renderer_push_curve(r, fg, &c);
}

void iui_emit_scrollbar(const iui_renderer_t *r, const iui_theme_t *th, float scale,
                        Clay_ElementId scroll_id) {
    if (!r || !th) return;
    Clay_ScrollContainerData sc = Clay_GetScrollContainerData(scroll_id);
    if (!sc.found || sc.contentDimensions.height <= sc.scrollContainerDimensions.height + 2.0f) {
        return;
    }
    Clay_ElementData ed = Clay_GetElementData(scroll_id);
    if (!ed.found) return;

    float view_h = sc.scrollContainerDimensions.height;
    float cont_h = sc.contentDimensions.height;
    float max_scroll = cont_h - view_h;
    if (max_scroll < 1.0f) return;

    float scroll_y = sc.scrollPosition ? -sc.scrollPosition->y : 0.0f;
    if (scroll_y < 0.0f) scroll_y = 0.0f;
    if (scroll_y > max_scroll) scroll_y = max_scroll;

    float track_pad = 4.0f;
    float track_h = view_h - track_pad * 2.0f;
    if (track_h < 20.0f) return;
    float thumb_h = track_h * (view_h / cont_h);
    if (thumb_h < 26.0f) thumb_h = 26.0f;
    if (thumb_h > track_h) thumb_h = track_h;
    float thumb_y = ed.boundingBox.y + track_pad + (track_h - thumb_h) * (scroll_y / max_scroll);
    float thumb_w = 3.5f;
    float thumb_x = ed.boundingBox.x + ed.boundingBox.width - thumb_w - 2.0f;

    float full_clip[4] = { 0.0f, 0.0f, 1e6f, 1e6f };
    iui_rgba_t tc = iui_rgba_a(th->fg, th->is_dark ? 0.32f : 0.28f);
    iui_quad_t q = {
        .rect = { thumb_x * scale, thumb_y * scale, thumb_w * scale, thumb_h * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { tc.r, tc.g, tc.b, tc.a },
        .border_rgba = { 0, 0, 0, 0 },
        .clip_rect = { full_clip[0], full_clip[1], full_clip[2], full_clip[3] },
        .params = { 2.0f * scale, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &q);
}

static void emit_auto_scrollbar_for_clip(const iui_renderer_t *r, const iui_theme_t *th,
                                         float scale, uint32_t elem_id, const float clip[4]) {
    if (!r || !th || elem_id == 0u) return;
    Clay_ScrollContainerData sd = Clay_GetScrollContainerData((Clay_ElementId){ .id = elem_id });
    if (!sd.found || !sd.scrollPosition || !sd.config.vertical) return;
    float view_h = sd.scrollContainerDimensions.height;
    float content_h = sd.contentDimensions.height;
    if (view_h < 24.0f || content_h <= view_h + 2.0f) return;

    float max_scroll = content_h - view_h;
    float progress = -sd.scrollPosition->y / max_scroll;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    float pad_y = 5.0f * scale;
    float sb_w = 4.5f * scale;
    float track_x = clip[2] - sb_w - 6.0f * scale;
    float track_y = clip[1] + pad_y;
    float track_h = (clip[3] - clip[1]) - 2.0f * pad_y;
    if (track_h < 24.0f * scale) return;

    float ratio = view_h / content_h;
    if (ratio < 0.08f) ratio = 0.08f;
    if (ratio > 1.0f) ratio = 1.0f;
    float thumb_h = fmaxf(26.0f * scale, track_h * ratio);
    if (thumb_h > track_h) thumb_h = track_h;
    float thumb_y = track_y + progress * (track_h - thumb_h);

    iui_quad_t track_q = {
        .rect = { track_x, track_y, sb_w, track_h },
        .fill_rgba = { th->fg.r, th->fg.g, th->fg.b, 0.11f },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { sb_w * 0.5f, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &track_q);

    iui_quad_t thumb_q = {
        .rect = { track_x, thumb_y, sb_w, thumb_h },
        .fill_rgba = { th->fg.r, th->fg.g, th->fg.b, 0.44f },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { sb_w * 0.5f, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &thumb_q);
}

void iui_compile_clay_ex(const iui_renderer_t *r, float scale,
                         Clay_RenderCommandArray cmds,
                         const iui_compile_opts_t *opts) {
    if (!r) return;
    bool first_rect_is_bg = opts ? opts->first_rect_is_bg : false;
    bool auto_sb = (opts && opts->auto_scrollbars && opts->theme != NULL);
    const iui_draw_pool_t *draw_pool = opts ? opts->draw_pool : NULL;
    iui_custom_cmd_fn custom_fn = opts ? opts->custom_fn : NULL;
    void *custom_ud = opts ? opts->custom_ud : NULL;

    float clip_stack[16][4];
    uint32_t clip_ids[16];
    int clip_depth = 0;
    clip_stack[0][0] = 0.0f;
    clip_stack[0][1] = 0.0f;
    clip_stack[0][2] = (r->width > 0) ? (float)r->width : 1e6f;
    clip_stack[0][3] = (r->height > 0) ? (float)r->height : 1e6f;
    clip_ids[0] = 0u;

    bool root_emitted = false;

    for (int32_t i = 0; i < cmds.length; i++) {
        Clay_RenderCommand *rc = Clay_RenderCommandArray_Get(&cmds, i);
        const float *cur_clip = clip_stack[clip_depth];
        switch (rc->commandType) {
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START: {
                if (clip_depth + 1 < 16) {
                    float nx0 = rc->boundingBox.x * scale;
                    float ny0 = rc->boundingBox.y * scale;
                    float nx1 = (rc->boundingBox.x + rc->boundingBox.width) * scale;
                    float ny1 = (rc->boundingBox.y + rc->boundingBox.height) * scale;
                    clip_depth++;
                    clip_stack[clip_depth][0] = fmaxf(cur_clip[0], nx0);
                    clip_stack[clip_depth][1] = fmaxf(cur_clip[1], ny0);
                    clip_stack[clip_depth][2] = fminf(cur_clip[2], nx1);
                    clip_stack[clip_depth][3] = fminf(cur_clip[3], ny1);
                    clip_ids[clip_depth] = rc->id;
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END:
                if (clip_depth > 0) {
                    if (auto_sb) {
                        emit_auto_scrollbar_for_clip(r, opts->theme, scale,
                                                     clip_ids[clip_depth], clip_stack[clip_depth]);
                    }
                    clip_depth--;
                }
                break;
            case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
                Clay_Color cc = rc->renderData.rectangle.backgroundColor;
                if (cc.a <= 0.5f && !(first_rect_is_bg && !root_emitted)) break;
                iui_quad_t q = {
                    .rect = {
                        rc->boundingBox.x * scale,
                        rc->boundingBox.y * scale,
                        rc->boundingBox.width * scale,
                        rc->boundingBox.height * scale,
                    },
                    .uv = { 0, 0, 1, 1 },
                    .fill_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                    .border_rgba = { 0, 0, 0, 0 },
                    .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    .params = { rc->renderData.rectangle.cornerRadius.topLeft * scale, 0.0f, 0.0f, 0.0f },
                };
                bool fg = !(first_rect_is_bg && !root_emitted);
                root_emitted = true;
                iui_renderer_push_quad(r, fg, &q);
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_BORDER: {
                Clay_Color cc = rc->renderData.border.color;
                Clay_BorderWidth bw = rc->renderData.border.width;
                if (cc.a <= 0.5f) break;
                if (bw.bottom > 0 && bw.top == 0 && bw.left == 0 && bw.right == 0) {
                    iui_quad_t q = {
                        .rect = {
                            rc->boundingBox.x * scale,
                            (rc->boundingBox.y + rc->boundingBox.height) * scale - (float)bw.bottom * scale,
                            rc->boundingBox.width * scale,
                            (float)bw.bottom * scale,
                        },
                        .fill_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                        .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    };
                    iui_renderer_push_quad(r, true, &q);
                } else if (bw.left > 0 && bw.top == 0 && bw.bottom == 0 && bw.right == 0) {
                    iui_quad_t q = {
                        .rect = {
                            rc->boundingBox.x * scale,
                            rc->boundingBox.y * scale,
                            (float)bw.left * scale,
                            rc->boundingBox.height * scale,
                        },
                        .fill_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                        .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    };
                    iui_renderer_push_quad(r, true, &q);
                } else if (bw.top > 0 && bw.left == 0 && bw.bottom == 0 && bw.right == 0) {
                    iui_quad_t q = {
                        .rect = {
                            rc->boundingBox.x * scale,
                            rc->boundingBox.y * scale,
                            rc->boundingBox.width * scale,
                            (float)bw.top * scale,
                        },
                        .fill_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                        .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    };
                    iui_renderer_push_quad(r, true, &q);
                } else if (bw.right > 0 && bw.left == 0 && bw.top == 0 && bw.bottom == 0) {
                    iui_quad_t q = {
                        .rect = {
                            (rc->boundingBox.x + rc->boundingBox.width) * scale - (float)bw.right * scale,
                            rc->boundingBox.y * scale,
                            (float)bw.right * scale,
                            rc->boundingBox.height * scale,
                        },
                        .fill_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                        .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    };
                    iui_renderer_push_quad(r, true, &q);
                } else {
                    uint16_t b = bw.top ? bw.top : (bw.left ? bw.left : bw.bottom);
                    if (b == 0) break;
                    iui_quad_t q = {
                        .rect = {
                            rc->boundingBox.x * scale,
                            rc->boundingBox.y * scale,
                            rc->boundingBox.width * scale,
                            rc->boundingBox.height * scale,
                        },
                        .uv = { 0, 0, 1, 1 },
                        .fill_rgba = { 0, 0, 0, 0 },
                        .border_rgba = { cc.r / 255.0f, cc.g / 255.0f, cc.b / 255.0f, cc.a / 255.0f },
                        .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                        .params = { rc->renderData.border.cornerRadius.topLeft * scale, fmaxf(1.0f, (float)b * scale), 0.0f, 0.0f },
                    };
                    iui_renderer_push_quad(r, true, &q);
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_TEXT: {
                Clay_TextRenderData *td = &rc->renderData.text;
                iui_rgba_t col = {
                    td->textColor.r / 255.0f,
                    td->textColor.g / 255.0f,
                    td->textColor.b / 255.0f,
                    td->textColor.a / 255.0f,
                };
                iui_renderer_emit_text(r, scale,
                                       rc->boundingBox.x, rc->boundingBox.y,
                                       rc->boundingBox.width, rc->boundingBox.height,
                                       td->fontId, (float)td->fontSize, col, cur_clip,
                                       td->stringContents.chars, td->stringContents.length);
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_IMAGE: {
                const iui_icon_slot_t *slot = (const iui_icon_slot_t *)rc->renderData.image.imageData;
                if (!slot || !slot->valid) break;
                Clay_Color cc = rc->renderData.image.backgroundColor;
                float cr = (cc.a > 0.5f) ? (cc.r / 255.0f) : 1.0f;
                float cg = (cc.a > 0.5f) ? (cc.g / 255.0f) : 1.0f;
                float cb = (cc.a > 0.5f) ? (cc.b / 255.0f) : 1.0f;
                float ca = (cc.a > 0.5f) ? (cc.a / 255.0f) : 1.0f;
                iui_quad_t q = {
                    .rect = {
                        rc->boundingBox.x * scale,
                        rc->boundingBox.y * scale,
                        rc->boundingBox.width * scale,
                        rc->boundingBox.height * scale,
                    },
                    .uv = { slot->u0, slot->v0, slot->u1, slot->v1 },
                    .fill_rgba = { cr, cg, cb, ca },
                    .border_rgba = { 0, 0, 0, 0 },
                    .clip_rect = { cur_clip[0], cur_clip[1], cur_clip[2], cur_clip[3] },
                    .params = { 0.0f, 0.0f, 2.0f, 0.0f },
                };
                iui_renderer_push_quad(r, true, &q);
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_CUSTOM: {
                const void *cdata = rc->renderData.custom.customData;
                const iui_draw_cmd_t *dc = iui_draw_pool_lookup(draw_pool, cdata);
                if (dc) {
                    Clay_BoundingBox bb = rc->boundingBox;
                    if (dc->kind == IUI_DRAW_ARTWORK) {
                        iui_emit_artwork_quad(r, true, scale,
                                              bb.x, bb.y, bb.width, bb.height,
                                              dc->art, dc->radius, dc->border_w,
                                              dc->border_col, dc->tint, 0.0f, cur_clip);
                    } else if (dc->kind == IUI_DRAW_SLIDER_H) {
                        iui_emit_line_slider(r, scale,
                                             bb.x, bb.y, bb.width, bb.height,
                                             dc->value, dc->active,
                                             dc->border_col, dc->tint, dc->aux_col, cur_clip);
                    } else if (dc->kind == IUI_DRAW_SLIDER_V) {
                        iui_emit_vbar_slider(r, scale,
                                             bb.x, bb.y, bb.width, bb.height,
                                             dc->value, dc->active,
                                             dc->border_col, dc->tint, dc->aux_col, cur_clip);
                    } else if (dc->kind == IUI_DRAW_SPARKLINE && dc->samples && dc->sample_count >= 2u) {
                        float mn = dc->sample_min;
                        float mx = dc->sample_max;
                        if (mx <= mn) {
                            mn = dc->samples[0];
                            mx = dc->samples[0];
                            for (uint32_t si = 1u; si < dc->sample_count; si++) {
                                if (dc->samples[si] < mn) mn = dc->samples[si];
                                if (dc->samples[si] > mx) mx = dc->samples[si];
                            }
                            float pad_v = fmaxf(0.25f, (mx - mn) * 0.12f);
                            mn -= pad_v;
                            mx += pad_v;
                        }
                        float span = fmaxf(1e-4f, mx - mn);
                        float pad_x = 4.0f;
                        float pad_y = 5.0f;
                        float plot_w = fmaxf(4.0f, bb.width - pad_x * 2.0f);
                        float plot_h = fmaxf(4.0f, bb.height - pad_y * 2.0f);
                        float stroke_r = fmaxf(0.85f, dc->radius > 0.0f ? dc->radius : 1.1f);
                        float glow_px  = dc->border_w > 0.0f ? dc->border_w : 2.8f;
                        for (uint32_t si = 0u; si + 1u < dc->sample_count; si++) {
                            float f0 = (float)si / (float)(dc->sample_count - 1u);
                            float f1 = (float)(si + 1u) / (float)(dc->sample_count - 1u);
                            float n0 = (dc->samples[si] - mn) / span;
                            float n1 = (dc->samples[si + 1u] - mn) / span;
                            if (n0 < 0.0f) n0 = 0.0f;
                            if (n0 > 1.0f) n0 = 1.0f;
                            if (n1 < 0.0f) n1 = 0.0f;
                            if (n1 > 1.0f) n1 = 1.0f;
                            float x0 = bb.x + pad_x + plot_w * f0;
                            float x1 = bb.x + pad_x + plot_w * f1;
                            float y0 = bb.y + bb.height - pad_y - plot_h * n0;
                            float y1 = bb.y + bb.height - pad_y - plot_h * n1;
                            iui_emit_polyline_seg(r, true, scale, x0, y0, x1, y1,
                                                  stroke_r, glow_px, si > 0u,
                                                  dc->tint, cur_clip);
                        }
                    } else if (dc->kind == IUI_DRAW_PROGRESS_RING) {
                        float sz = bb.width < bb.height ? bb.width : bb.height;
                        float cx = bb.x + (bb.width - sz) * 0.5f;
                        float cy = bb.y + (bb.height - sz) * 0.5f;
                        float thick = dc->border_w > 0.0f ? dc->border_w : 2.0f;
                        if (dc->art && dc->art->state == IUI_IMG_READY) {
                            float inset = thick + 1.0f;
                            float asz = sz - inset * 2.0f;
                            if (asz > 2.0f) {
                                iui_rgba_t atint = dc->aux_col.a > 0.0f
                                    ? dc->aux_col
                                    : (iui_rgba_t){ 1.0f, 1.0f, 1.0f, dc->dimmed ? 0.55f : 1.0f };
                                iui_emit_artwork_quad(r, true, scale,
                                                      cx + inset, cy + inset, asz, asz,
                                                      dc->art, asz * 0.5f, 0.0f,
                                                      (iui_rgba_t){ 0, 0, 0, 0 },
                                                      atint, 0.0f, cur_clip);
                            }
                        }
                        iui_emit_progress_ring(r, true, scale, cx, cy, sz, thick,
                                               dc->value, -1.5707963f,
                                               dc->tint, dc->border_col, cur_clip);
                    } else if (dc->kind == IUI_DRAW_CHECKBOX) {
                        float t = iui_clampf(dc->value, 0.0f, 1.0f);
                        float sz = bb.width < bb.height ? bb.width : bb.height;
                        float cx = bb.x + (bb.width - sz) * 0.5f;
                        float cy = bb.y + (bb.height - sz) * 0.5f;
                        float rad = dc->radius > 0.0f ? dc->radius : sz * 0.24f;
                        iui_rgba_t fill = iui_rgba_mix(dc->aux_col, dc->tint, t);
                        iui_rgba_t brd  = iui_rgba_mix(dc->border_col, dc->tint, t);
                        iui_emit_rounded_rect(r, true, scale, cx, cy, sz, sz,
                                              rad, 1.5f, fill, brd, cur_clip);
                        if (t > 0.08f) {
                            float sw = fmaxf(1.25f, sz * 0.095f);
                            iui_rgba_t chk = iui_rgba_a(dc->dimmed ? dc->border_col : iui_wcag_on_color(dc->tint), t);
                            float p0x = cx + sz * 0.24f, p0y = cy + sz * 0.52f;
                            float p1x = cx + sz * 0.43f, p1y = cy + sz * 0.71f;
                            float p2x = cx + sz * 0.77f, p2y = cy + sz * 0.30f;
                            float t1 = iui_clampf(t * 2.0f, 0.0f, 1.0f);
                            float m1x = p0x + (p1x - p0x) * t1;
                            float m1y = p0y + (p1y - p0y) * t1;
                            iui_emit_polyline_seg(r, true, scale, p0x, p0y, m1x, m1y, sw, 0.0f, false, chk, cur_clip);
                            if (t > 0.48f) {
                                float t2 = iui_clampf((t - 0.48f) / 0.52f, 0.0f, 1.0f);
                                float m2x = p1x + (p2x - p1x) * t2;
                                float m2y = p1y + (p2y - p1y) * t2;
                                iui_emit_polyline_seg(r, true, scale, p1x, p1y, m2x, m2y, sw, 0.0f, true, chk, cur_clip);
                            }
                        }
                    } else if (dc->kind == IUI_DRAW_RADIO) {
                        float t = iui_clampf(dc->value, 0.0f, 1.0f);
                        float sz = bb.width < bb.height ? bb.width : bb.height;
                        float cx = bb.x + (bb.width - sz) * 0.5f;
                        float cy = bb.y + (bb.height - sz) * 0.5f;
                        iui_rgba_t brd = iui_rgba_mix(dc->border_col, dc->tint, t);
                        iui_emit_rounded_rect(r, true, scale, cx, cy, sz, sz,
                                              sz * 0.5f, 1.5f, dc->aux_col, brd, cur_clip);
                        if (t > 0.05f) {
                            float dot = sz * (0.48f * t);
                            float dx = cx + (sz - dot) * 0.5f;
                            float dy = cy + (sz - dot) * 0.5f;
                            iui_emit_rounded_rect(r, true, scale, dx, dy, dot, dot,
                                                  dot * 0.5f, 0.0f, iui_rgba_a(dc->tint, t),
                                                  (iui_rgba_t){ 0, 0, 0, 0 }, cur_clip);
                        }
                    } else if (dc->kind == IUI_DRAW_SWITCH) {
                        float t = iui_clampf(dc->value, 0.0f, 1.0f);
                        float h = bb.height;
                        float w = bb.width;
                        iui_rgba_t track = iui_rgba_mix(dc->aux_col, dc->tint, t);
                        iui_rgba_t brd   = iui_rgba_mix(dc->border_col, dc->tint, t * 0.85f);
                        iui_emit_rounded_rect(r, true, scale, bb.x, bb.y, w, h,
                                              h * 0.5f, 1.0f, track, brd, cur_clip);
                        float pad = fmaxf(2.5f, h * 0.14f);
                        float knob = fmaxf(8.0f, h - pad * 2.0f);
                        float kx = bb.x + pad + (w - knob - pad * 2.0f) * t;
                        float ky = bb.y + (h - knob) * 0.5f;
                        iui_rgba_t knob_col = iui_wcag_on_color(track);
                        iui_emit_rounded_rect(r, true, scale, kx, ky, knob, knob,
                                              knob * 0.5f, 0.0f, knob_col,
                                              (iui_rgba_t){ 0, 0, 0, 0 }, cur_clip);
                    }
                } else if (custom_fn) {
                    custom_fn(r, rc, cur_clip, scale, custom_ud);
                }
                break;
            }
            default:
                break;
        }
    }
}

void iui_emit_rounded_rect(const iui_renderer_t *r, bool fg, float scale,
                           float lx, float ly, float lw, float lh,
                           float radius, float border_w,
                           iui_rgba_t fill, iui_rgba_t border,
                           const float clip[4]) {
    if (!r || lw <= 0.0f || lh <= 0.0f) return;
    iui_quad_t q = {
        .rect = { lx * scale, ly * scale, lw * scale, lh * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { fill.r, fill.g, fill.b, fill.a },
        .border_rgba = { border.r, border.g, border.b, border.a },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { radius * scale, border_w * scale, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_artwork_quad(const iui_renderer_t *r, bool fg, float scale,
                           float lx, float ly, float lw, float lh,
                           const iui_image_slot_t *slot,
                           float radius, float border_w, iui_rgba_t border_col,
                           iui_rgba_t tint, float rotation_rad, const float clip[4]) {
    if (!r || !slot || slot->state != IUI_IMG_READY || lw <= 0.0f || lh <= 0.0f) return;
    iui_quad_t q = {
        .rect = { lx * scale, ly * scale, lw * scale, lh * scale },
        .uv = { slot->u0, slot->v0, slot->u1, slot->v1 },
        .fill_rgba = { tint.r, tint.g, tint.b, tint.a },
        .border_rgba = { border_col.r, border_col.g, border_col.b, border_col.a },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { radius * scale, border_w * scale, 3.0f, rotation_rad },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_blurred_artwork(const iui_renderer_t *r, bool fg, float scale,
                              float lx, float ly, float lw, float lh,
                              const iui_image_slot_t *slot,
                              float radius, float blur_lod, float sat_boost,
                              float opacity, iui_rgba_t scrim_col,
                              const float clip[4]) {
    if (!r || !slot || slot->state != IUI_IMG_READY || lw <= 0.0f || lh <= 0.0f) return;
    iui_quad_t q = {
        .rect = { lx * scale, ly * scale, lw * scale, lh * scale },
        .uv = { slot->u0, slot->v0, slot->u1, slot->v1 },
        .fill_rgba = { 1.0f, 1.0f, 1.0f, iui_clampf(opacity, 0.0f, 1.0f) },
        .border_rgba = { scrim_col.r, scrim_col.g, scrim_col.b, scrim_col.a },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { radius * scale, blur_lod, 7.0f, sat_boost },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_color_bloom(const iui_renderer_t *r, bool fg, float scale,
                          float lx, float ly, float lw, float lh,
                          float radius, float focal_x, float focal_y,
                          float rad_x, float rad_y,
                          iui_rgba_t primary, iui_rgba_t secondary,
                          const float clip[4]) {
    if (!r || lw <= 0.0f || lh <= 0.0f) return;
    iui_quad_t q = {
        .rect = { lx * scale, ly * scale, lw * scale, lh * scale },
        .uv = { focal_x, focal_y, rad_x, rad_y },
        .fill_rgba = { primary.r, primary.g, primary.b, primary.a },
        .border_rgba = { secondary.r, secondary.g, secondary.b, secondary.a },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { radius * scale, 0.0f, 4.0f, 0.0f },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_line_slider(const iui_renderer_t *r, float scale,
                          float lx, float ly, float lw, float lh,
                          float t, bool active,
                          iui_rgba_t track_col, iui_rgba_t fill_col,
                          iui_rgba_t thumb_col, const float clip[4]) {
    if (!r || lw <= 2.0f || lh <= 2.0f) return;
    t = iui_clampf(t, 0.0f, 1.0f);
    float track_h = active ? 5.0f : 3.5f;
    float ty = ly + (lh - track_h) * 0.5f;
    float tr = track_h * 0.5f;

    iui_quad_t bg = {
        .rect = { lx * scale, ty * scale, lw * scale, track_h * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { track_col.r, track_col.g, track_col.b, track_col.a },
        .border_rgba = { 0, 0, 0, 0 },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { tr * scale, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &bg);

    float fw = lw * t;
    if (fw > 0.5f) {
        if (fw < track_h) fw = track_h;
        iui_quad_t fill = {
            .rect = { lx * scale, ty * scale, fw * scale, track_h * scale },
            .uv = { 0, 0, 1, 1 },
            .fill_rgba = { fill_col.r, fill_col.g, fill_col.b, fill_col.a },
            .border_rgba = { 0, 0, 0, 0 },
            .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
            .params = { tr * scale, 0.0f, 0.0f, 0.0f },
        };
        iui_renderer_push_quad(r, true, &fill);
    }

    float knob_d = active ? 11.0f : 7.0f;
    float kx = lx + lw * t - knob_d * 0.5f;
    float ky = ly + (lh - knob_d) * 0.5f;
    if (kx < lx) kx = lx;
    if (kx + knob_d > lx + lw) kx = lx + lw - knob_d;
    iui_quad_t knob = {
        .rect = { kx * scale, ky * scale, knob_d * scale, knob_d * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { thumb_col.r, thumb_col.g, thumb_col.b, thumb_col.a },
        .border_rgba = { fill_col.r, fill_col.g, fill_col.b, active ? 0.85f : 0.40f },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { (knob_d * 0.5f) * scale, (active ? 1.5f : 1.0f) * scale, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &knob);
}

void iui_emit_vbar_slider(const iui_renderer_t *r, float scale,
                          float lx, float ly, float lw, float lh,
                          float norm_signed, bool active,
                          iui_rgba_t track_col, iui_rgba_t fill_col,
                          iui_rgba_t thumb_col, const float clip[4]) {
    if (!r || lw <= 2.0f || lh <= 8.0f) return;
    norm_signed = iui_clampf(norm_signed, -1.0f, 1.0f);
    float tw = active ? 5.0f : 4.0f;
    float tx = lx + (lw - tw) * 0.5f;
    float tr = tw * 0.5f;

    iui_quad_t bg = {
        .rect = { tx * scale, ly * scale, tw * scale, lh * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { track_col.r, track_col.g, track_col.b, track_col.a },
        .border_rgba = { 0, 0, 0, 0 },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { tr * scale, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &bg);

    float mid_y = ly + lh * 0.5f;
    iui_quad_t zero_tick = {
        .rect = { (lx + 2.0f) * scale, (mid_y - 0.5f) * scale, (lw - 4.0f) * scale, 1.0f * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { track_col.r, track_col.g, track_col.b, iui_clampf(track_col.a * 1.4f, 0.0f, 0.6f) },
        .border_rgba = { 0, 0, 0, 0 },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { 0.5f * scale, 0.0f, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &zero_tick);

    float pad = 5.0f;
    float usable_h = lh - pad * 2.0f;
    float knob_y = mid_y - norm_signed * (usable_h * 0.5f);
    float fy0 = (knob_y < mid_y) ? knob_y : mid_y;
    float fy1 = (knob_y < mid_y) ? mid_y : knob_y;
    if (fy1 - fy0 > 1.0f) {
        iui_quad_t fill = {
            .rect = { tx * scale, fy0 * scale, tw * scale, (fy1 - fy0) * scale },
            .uv = { 0, 0, 1, 1 },
            .fill_rgba = { fill_col.r, fill_col.g, fill_col.b, fill_col.a },
            .border_rgba = { 0, 0, 0, 0 },
            .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
            .params = { tr * scale, 0.0f, 0.0f, 0.0f },
        };
        iui_renderer_push_quad(r, true, &fill);
    }

    float kd = active ? 10.0f : 8.0f;
    iui_quad_t knob = {
        .rect = { (lx + (lw - kd) * 0.5f) * scale, (knob_y - kd * 0.5f) * scale, kd * scale, kd * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { thumb_col.r, thumb_col.g, thumb_col.b, thumb_col.a },
        .border_rgba = { fill_col.r, fill_col.g, fill_col.b, active ? 0.90f : 0.45f },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { (kd * 0.5f) * scale, 1.25f * scale, 0.0f, 0.0f },
    };
    iui_renderer_push_quad(r, true, &knob);
}

void iui_emit_progress_ring(const iui_renderer_t *r, bool fg, float scale,
                            float lx, float ly, float size,
                            float thickness, float progress, float start_angle_rad,
                            iui_rgba_t arc_col, iui_rgba_t track_col,
                            const float clip[4]) {
    if (!r || size <= 2.0f) return;
    iui_quad_t q = {
        .rect = { lx * scale, ly * scale, size * scale, size * scale },
        .uv = { 0, 0, 1, 1 },
        .fill_rgba = { arc_col.r, arc_col.g, arc_col.b, arc_col.a },
        .border_rgba = { track_col.r, track_col.g, track_col.b, track_col.a },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { thickness * scale, iui_clampf(progress, 0.0f, 1.0f), 5.0f, start_angle_rad },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_polyline_seg(const iui_renderer_t *r, bool fg, float scale,
                           float ax, float ay, float bx, float by,
                           float radius, float glow_px, bool clip_start,
                           iui_rgba_t col, const float clip[4]) {
    if (!r || col.a <= 0.002f) return;
    float pad = radius + glow_px + 2.0f;
    float min_x = fminf(ax, bx) - pad;
    float min_y = fminf(ay, by) - pad;
    float max_x = fmaxf(ax, bx) + pad;
    float max_y = fmaxf(ay, by) + pad;
    float rw = max_x - min_x;
    float rh = max_y - min_y;
    if (rw <= 0.5f || rh <= 0.5f) return;
    iui_quad_t q = {
        .rect = { min_x * scale, min_y * scale, rw * scale, rh * scale },
        .uv = { (ax - min_x) * scale, (ay - min_y) * scale,
                (bx - min_x) * scale, (by - min_y) * scale },
        .fill_rgba = { col.r, col.g, col.b, col.a },
        .border_rgba = { 0, 0, 0, 0 },
        .clip_rect = { clip[0], clip[1], clip[2], clip[3] },
        .params = { radius * scale, glow_px * scale, 6.0f, clip_start ? 1.0f : 0.0f },
    };
    iui_renderer_push_quad(r, fg, &q);
}

void iui_emit_capsule(const iui_renderer_t *r, bool fg, float scale,
                      float ax, float ay, float bx, float by,
                      float radius, float glow_px, iui_rgba_t col,
                      const float clip[4]) {
    iui_emit_polyline_seg(r, fg, scale, ax, ay, bx, by, radius, glow_px, false, col, clip);
}

void iui_compile_clay(const iui_renderer_t *r, float scale,
                      Clay_RenderCommandArray cmds,
                      iui_custom_cmd_fn custom_fn, void *custom_ud) {
    iui_compile_opts_t opts = {
        .first_rect_is_bg = false,
        .auto_scrollbars  = false,
        .theme            = NULL,
        .custom_fn        = custom_fn,
        .custom_ud        = custom_ud,
    };
    iui_compile_clay_ex(r, scale, cmds, &opts);
}
