#include "iui_audit.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ==================== Standard Agent-Native CLI Parser ==================== */

void iui_cli_parse(iui_cli_opts_t *opts, int argc, char **argv) {
    if (!opts) return;
    memset(opts, 0, sizeof(*opts));
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            unsigned int sw = 0, sh = 0;
            if (sscanf(argv[++i], "%ux%u", &sw, &sh) == 2 && sw >= 200 && sh >= 120) {
                opts->width = sw;
                opts->height = sh;
            }
        } else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            int w = atoi(argv[++i]);
            if (w >= 200 && w <= 3840) opts->width = (uint32_t)w;
        } else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            int h = atoi(argv[++i]);
            if (h >= 120 && h <= 2160) opts->height = (uint32_t)h;
        } else if (strcmp(argv[i], "--font-size") == 0 && i + 1 < argc) {
            int fs = atoi(argv[++i]);
            if (fs >= 10 && fs <= 28) opts->font_size = (uint16_t)fs;
        } else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            if (strcmp(m, "dark") == 0) opts->theme_mode = 1;
            else if (strcmp(m, "light") == 0) opts->theme_mode = 2;
        } else if (strcmp(argv[i], "--dark") == 0) {
            opts->theme_mode = 1;
        } else if (strcmp(argv[i], "--light") == 0) {
            opts->theme_mode = 2;
        } else if (strcmp(argv[i], "--audit-layout") == 0) {
            opts->audit_layout = true;
        } else if (strcmp(argv[i], "--audit-json") == 0) {
            opts->audit_json = true;
        } else if (strcmp(argv[i], "--dump-tree") == 0) {
            opts->dump_tree = true;
        } else if (strcmp(argv[i], "--render-png") == 0 && i + 1 < argc) {
            opts->render_png = argv[++i];
        }
    }
    const char *env_a = getenv("IUI_AUDIT");
    if (env_a && strcmp(env_a, "1") == 0) opts->audit_layout = true;
}

void iui_cli_apply_theme(iui_theme_t *th, const iui_cli_opts_t *opts) {
    if (!th || !opts) return;
    if (opts->theme_mode == 1) {
        th->is_dark     = true;
        th->popup_alpha = 0.88f;
        th->bg          = (iui_rgba_t){ 0.08f, 0.09f, 0.12f, 1.0f };
        th->bg_dark     = (iui_rgba_t){ 0.06f, 0.07f, 0.09f, 1.0f };
        th->bg_card     = (iui_rgba_t){ 0.13f, 0.14f, 0.18f, 1.0f };
        th->fg          = (iui_rgba_t){ 0.90f, 0.92f, 0.96f, 1.0f };
        th->fg_bright   = (iui_rgba_t){ 0.96f, 0.97f, 0.99f, 1.0f };
        th->fg_muted    = (iui_rgba_t){ 0.56f, 0.60f, 0.68f, 1.0f };
        th->accent      = (iui_rgba_t){ 0.90f, 0.52f, 0.34f, 1.0f };
        th->green       = (iui_rgba_t){ 0.36f, 0.80f, 0.52f, 1.0f };
        th->amber       = (iui_rgba_t){ 0.94f, 0.72f, 0.28f, 1.0f };
        th->crimson     = (iui_rgba_t){ 0.92f, 0.34f, 0.38f, 1.0f };
        th->purple      = (iui_rgba_t){ 0.68f, 0.52f, 0.92f, 1.0f };
    } else if (opts->theme_mode == 2) {
        /* Frosted Alabaster light-mode verification theme */
        th->is_dark     = false;
        th->popup_alpha = 0.92f;
        th->bg          = (iui_rgba_t){ 0.93f, 0.94f, 0.96f, 1.0f };
        th->bg_dark     = (iui_rgba_t){ 0.88f, 0.90f, 0.93f, 1.0f };
        th->bg_card     = (iui_rgba_t){ 0.97f, 0.98f, 0.99f, 1.0f };
        th->fg          = (iui_rgba_t){ 0.10f, 0.11f, 0.14f, 1.0f };
        th->fg_bright   = (iui_rgba_t){ 0.06f, 0.07f, 0.09f, 1.0f };
        th->fg_muted    = (iui_rgba_t){ 0.36f, 0.39f, 0.44f, 1.0f };
        th->accent      = (iui_rgba_t){ 0.16f, 0.42f, 0.78f, 1.0f };
        th->green       = (iui_rgba_t){ 0.12f, 0.52f, 0.28f, 1.0f };
        th->amber       = (iui_rgba_t){ 0.66f, 0.42f, 0.04f, 1.0f };
        th->crimson     = (iui_rgba_t){ 0.74f, 0.14f, 0.18f, 1.0f };
        th->purple      = (iui_rgba_t){ 0.44f, 0.24f, 0.72f, 1.0f };
    }
    if (opts->font_size >= 10u && opts->font_size <= 28u) {
        iui_theme_recompute_scale(th, opts->font_size, 0, 0, 0, 0, 0);
    }
}

/* ==================== Runtime Layout, Contrast & A11y Auditor ==================== */

const char *iui_audit_rule_name(iui_audit_rule_t rule) {
    switch (rule) {
        case IUI_AUDIT_OVERFLOW_X:         return "OVERFLOW_X";
        case IUI_AUDIT_TEXT_OVERFLOW:      return "TEXT_OVERFLOW";
        case IUI_AUDIT_TEXT_COLLISION:     return "TEXT_COLLISION";
        case IUI_AUDIT_CONTRAST_LOW:       return "CONTRAST_LOW";
        case IUI_AUDIT_HIT_TARGET_SMALL:   return "HIT_TARGET_SMALL";
        case IUI_AUDIT_A11Y_LABEL_EMPTY:   return "A11Y_LABEL_EMPTY";
        case IUI_AUDIT_ARTWORK_DIMMED:     return "ARTWORK_DIMMED";
        case IUI_AUDIT_SCISSOR_UNBALANCED: return "SCISSOR_UNBALANCED";
        case IUI_AUDIT_DUPLICATE_ID:       return "DUPLICATE_ID";
        case IUI_AUDIT_SCOPE_UNBALANCED:   return "SCOPE_UNBALANCED";
        default:                           return "UNKNOWN";
    }
}

static void add_issue(iui_audit_report_t *rep, iui_audit_rule_t rule,
                      uint32_t elem_id, float x, float y, float w, float h,
                      const char *subject, const char *detail, const char *fix) {
    if (!rep) return;
    switch (rule) {
        case IUI_AUDIT_OVERFLOW_X:         rep->overflow_count++; break;
        case IUI_AUDIT_TEXT_OVERFLOW:
        case IUI_AUDIT_TEXT_COLLISION:     rep->text_count++; break;
        case IUI_AUDIT_CONTRAST_LOW:       rep->contrast_count++; break;
        case IUI_AUDIT_HIT_TARGET_SMALL:
        case IUI_AUDIT_A11Y_LABEL_EMPTY:
        case IUI_AUDIT_DUPLICATE_ID:
        case IUI_AUDIT_SCOPE_UNBALANCED:   rep->a11y_count++; break;
        case IUI_AUDIT_ARTWORK_DIMMED:     rep->artwork_count++; break;
        default: break;
    }
    if (rep->issue_count >= IUI_AUDIT_MAX_ISSUES) return;
    iui_audit_issue_t *it = &rep->issues[rep->issue_count++];
    memset(it, 0, sizeof(*it));
    it->rule    = rule;
    it->elem_id = elem_id;
    it->x = x; it->y = y; it->w = w; it->h = h;
    if (subject) snprintf(it->subject, sizeof(it->subject), "%s", subject);
    if (detail)  snprintf(it->detail,  sizeof(it->detail),  "%s", detail);
    if (fix)     snprintf(it->fix_hint, sizeof(it->fix_hint), "%s", fix);
}

static iui_rgba_t blend_over(iui_rgba_t fg, iui_rgba_t bg) {
    float a = iui_clampf(fg.a, 0.0f, 1.0f);
    return (iui_rgba_t){
        fg.r * a + bg.r * (1.0f - a),
        fg.g * a + bg.g * (1.0f - a),
        fg.b * a + bg.b * (1.0f - a),
        1.0f,
    };
}

typedef struct {
    float      x0, y0, x1, y1;
    iui_rgba_t col;
    uint32_t   clip_id;
    uint32_t   layer;
} audit_rect_t;

typedef struct {
    float      x0, y0, x1, y1;
    uint32_t   elem_id;
    uint32_t   clip_id;
    uint32_t   layer;
    bool       horiz_clip;
    char       preview[48];
} audit_text_t;

void iui_audit_frame(Clay_RenderCommandArray cmds,
                     const iui_focus_t *focus_or_null,
                     const iui_draw_pool_t *draw_pool_or_null,
                     const iui_text_measurer_t *measurer,
                     const iui_theme_t *th,
                     float win_w, float win_h, float scale,
                     iui_audit_report_t *out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->min_text_contrast = 21.0f;

    float sc = (scale > 0.25f) ? scale : 1.0f;
    iui_rgba_t base_bg = th
        ? (th->is_dark ? iui_rgba_mix(th->bg_dark, th->bg, 0.50f) : th->bg)
        : (iui_rgba_t){ 0.08f, 0.09f, 0.12f, 1.0f };
    base_bg.a = 1.0f;

    float clip_stack[16][4];
    uint32_t clip_ids[16];
    bool clip_h_flags[16];
    int clip_depth = 0;
    clip_stack[0][0] = 0.0f;
    clip_stack[0][1] = 0.0f;
    clip_stack[0][2] = (win_w > 1.0f) ? win_w : 1e6f;
    clip_stack[0][3] = (win_h > 1.0f) ? win_h : 1e6f;
    clip_ids[0] = 0u;
    clip_h_flags[0] = false;

    audit_rect_t rects[512];
    uint32_t rect_count = 0u;
    audit_text_t texts[512];
    uint32_t text_count = 0u;
    uint32_t cur_layer = 0u;

    for (int32_t i = 0; i < cmds.length; i++) {
        Clay_RenderCommand *rc = Clay_RenderCommandArray_Get(&cmds, i);
        const float *cc = clip_stack[clip_depth];
        uint32_t cur_clip_id = clip_ids[clip_depth];
        bool cur_h_clip = clip_h_flags[clip_depth];

        switch (rc->commandType) {
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START: {
                if (clip_depth + 1 < 16) {
                    float nx0 = rc->boundingBox.x;
                    float ny0 = rc->boundingBox.y;
                    float nx1 = rc->boundingBox.x + rc->boundingBox.width;
                    float ny1 = rc->boundingBox.y + rc->boundingBox.height;
                    clip_depth++;
                    clip_stack[clip_depth][0] = fmaxf(cc[0], nx0);
                    clip_stack[clip_depth][1] = fmaxf(cc[1], ny0);
                    clip_stack[clip_depth][2] = fminf(cc[2], nx1);
                    clip_stack[clip_depth][3] = fminf(cc[3], ny1);
                    clip_ids[clip_depth] = rc->id;
                    Clay_ScrollContainerData sd = Clay_GetScrollContainerData((Clay_ElementId){ .id = rc->id });
                    clip_h_flags[clip_depth] = cur_h_clip || (sd.found && sd.config.horizontal);
                }
                break;
            }
            case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END:
                if (clip_depth > 0) {
                    clip_depth--;
                } else {
                    add_issue(out, IUI_AUDIT_SCISSOR_UNBALANCED, rc->id, 0, 0, 0, 0,
                              "SCISSOR_END", "Extra SCISSOR_END without matching SCISSOR_START",
                              "Never combine .floating and .clip on the same Clay element");
                }
                break;

            case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
                Clay_BoundingBox bb = rc->boundingBox;
                Clay_Color col = rc->renderData.rectangle.backgroundColor;
                if (col.a <= 0.5f) break;

                /* Detect modal/palette scrim starting a new floating z-layer */
                if (bb.width >= win_w - 2.0f && bb.height >= win_h - 2.0f && i > 2) {
                    cur_layer++;
                }

                bool vis_y = (bb.y + bb.height > cc[1] + 0.5f) && (bb.y < cc[3] - 0.5f);
                if (vis_y && rect_count < 512u) {
                    rects[rect_count++] = (audit_rect_t){
                        .x0 = fmaxf(bb.x, cc[0]), .y0 = fmaxf(bb.y, cc[1]),
                        .x1 = fminf(bb.x + bb.width, cc[2]), .y1 = fminf(bb.y + bb.height, cc[3]),
                        .col = { col.r / 255.0f, col.g / 255.0f, col.b / 255.0f, col.a / 255.0f },
                        .clip_id = cur_clip_id,
                        .layer = cur_layer,
                    };
                }
                if (vis_y && !cur_h_clip && bb.width < win_w + 1.0f &&
                    (bb.x < -2.0f || bb.x + bb.width > win_w + 2.5f)) {
                    char det[160];
                    snprintf(det, sizeof(det), "Rect [%.0f..%.0f] overflows viewport width %.0f",
                             bb.x, bb.x + bb.width, win_w);
                    add_issue(out, IUI_AUDIT_OVERFLOW_X, rc->id, bb.x, bb.y, bb.width, bb.height,
                              "Rectangle", det, "Use iui_w_chip_flow(), iui_breakpoint(), or CLAY_SIZING_GROW(0)");
                }
                break;
            }

            case CLAY_RENDER_COMMAND_TYPE_TEXT: {
                Clay_BoundingBox bb = rc->boundingBox;
                Clay_TextRenderData *td = &rc->renderData.text;
                if (!td->stringContents.chars || td->stringContents.length <= 0) break;

                /* Skip elements completely scrolled out of vertical clip */
                if (bb.y + bb.height <= cc[1] + 0.5f || bb.y >= cc[3] - 0.5f) break;

                char preview[48];
                int plen = td->stringContents.length;
                if (plen >= (int)sizeof(preview)) plen = (int)sizeof(preview) - 1;
                memcpy(preview, td->stringContents.chars, (size_t)plen);
                preview[plen] = '\0';

                float mw = bb.width, mh = bb.height;
                if (measurer) {
                    char full[256];
                    int fl = td->stringContents.length;
                    if (fl >= (int)sizeof(full)) fl = (int)sizeof(full) - 1;
                    memcpy(full, td->stringContents.chars, (size_t)fl);
                    full[fl] = '\0';
                    iui_measure_text_px(measurer, td->fontId, td->fontSize, sc, full, &mw, &mh);
                }
                float rx1 = bb.x + fmaxf(bb.width, mw);
                out->checked_texts++;

                /* 1. Viewport horizontal overflow check (when not inside intentional horizontal clip) */
                if (!cur_h_clip && (bb.x < -2.0f || rx1 > win_w + 2.5f)) {
                    char det[160];
                    snprintf(det, sizeof(det), "Text \"%s\" [%.0f..%.0f] bleeds outside viewport %.0f",
                             preview, bb.x, rx1, win_w);
                    add_issue(out, IUI_AUDIT_OVERFLOW_X, rc->id, bb.x, bb.y, rx1 - bb.x, bb.height,
                              preview, det, "Wrap row with iui_w_chip_flow() or ellipsize with iui_ellipsize_px()");
                }

                /* 2. Enclosing container box overflow + WCAG background contrast */
                float vis_x0 = fmaxf(bb.x, cc[0]);
                float vis_x1 = fminf(bb.x + bb.width, cc[2]);
                float vis_y0 = fmaxf(bb.y, cc[1]);
                float vis_y1 = fminf(bb.y + bb.height, cc[3]);
                float cx = vis_x0 + fminf(fmaxf(0.0f, vis_x1 - vis_x0), 8.0f) * 0.5f;
                float cy = (vis_y0 + vis_y1) * 0.5f;
                iui_rgba_t bg_comp = base_bg;
                float inner_box_w = 0.0f;
                float inner_box_x1 = 0.0f;
                for (uint32_t r = 0; r < rect_count; r++) {
                    const audit_rect_t *rr = &rects[r];
                    if (rr->layer != cur_layer) continue;
                    if (rr->clip_id != cur_clip_id && rr->clip_id != 0u) continue;
                    if (cx >= rr->x0 - 1.0f && cx <= rr->x1 + 1.0f &&
                        cy >= rr->y0 - 1.0f && cy <= rr->y1 + 1.0f) {
                        bg_comp = blend_over(rr->col, bg_comp);
                        float bw = rr->x1 - rr->x0;
                        if (bw < win_w - 32.0f && (inner_box_w == 0.0f || bw < inner_box_w)) {
                            inner_box_w = bw;
                            inner_box_x1 = rr->x1;
                        }
                    }
                }

                if (!cur_h_clip && inner_box_w > 16.0f && rx1 > inner_box_x1 + 3.5f) {
                    char det[160];
                    snprintf(det, sizeof(det), "Text \"%s\" right edge %.0f exceeds container edge %.0f",
                             preview, rx1, inner_box_x1);
                    add_issue(out, IUI_AUDIT_TEXT_OVERFLOW, rc->id, bb.x, bb.y, rx1 - bb.x, bb.height,
                              preview, det, "Ellipsize text to container width or use iui_w_chip_flow()");
                }

                /* WCAG 2.2 AA Contrast Check (1.4.3 normal >= 4.5, large/icon >= 3.0) */
                iui_rgba_t raw_fg = {
                    td->textColor.r / 255.0f, td->textColor.g / 255.0f,
                    td->textColor.b / 255.0f, td->textColor.a / 255.0f,
                };
                if (raw_fg.a > 0.15f) {
                    iui_rgba_t fg_comp = blend_over(raw_fg, bg_comp);
                    float ratio = iui_wcag_contrast(fg_comp, bg_comp);
                    if (ratio < out->min_text_contrast) out->min_text_contrast = ratio;
                    bool is_large = (td->fontId == IUI_FONT_ICON) ||
                                    (td->fontSize >= 24u) ||
                                    (td->fontSize >= 18u && td->fontId != IUI_FONT_REGULAR);
                    float min_req = is_large ? 3.0f : 4.5f;
                    if (ratio + 0.05f < min_req) {
                        char det[160];
                        snprintf(det, sizeof(det), "WCAG contrast %.2f:1 < %.1f:1 on \"%s\"",
                                 ratio, min_req, preview);
                        add_issue(out, IUI_AUDIT_CONTRAST_LOW, rc->id, bb.x, bb.y, bb.width, bb.height,
                                  preview, det, "Use tok->fg_primary/secondary/tertiary or iui_wcag_adapt_fg()");
                    }
                }

                if (text_count < 512u) {
                    texts[text_count++] = (audit_text_t){
                        .x0 = bb.x, .y0 = bb.y, .x1 = rx1, .y1 = bb.y + bb.height,
                        .elem_id = rc->id, .clip_id = cur_clip_id, .layer = cur_layer,
                        .horiz_clip = cur_h_clip,
                    };
                    snprintf(texts[text_count - 1u].preview, sizeof(texts[0].preview), "%s", preview);
                }
                break;
            }

            case CLAY_RENDER_COMMAND_TYPE_CUSTOM: {
                const iui_draw_cmd_t *dc = iui_draw_pool_lookup(
                    draw_pool_or_null, rc->renderData.custom.customData);
                if (dc) {
                    if (dc->kind == IUI_DRAW_ARTWORK) {
                        out->checked_artworks++;
                        if (!dc->dimmed && dc->tint.a < 0.90f) {
                            char det[160];
                            snprintf(det, sizeof(det), "UI artwork alpha %.2f < 0.90 (looks dim/washed out)",
                                     dc->tint.a);
                            add_issue(out, IUI_AUDIT_ARTWORK_DIMMED, rc->id,
                                      rc->boundingBox.x, rc->boundingBox.y,
                                      rc->boundingBox.width, rc->boundingBox.height,
                                      "Artwork", det, "Use iui_w_artwork() with dimmed=false ({1,1,1,1} tint)");
                        }
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    if (clip_depth != 0) {
        add_issue(out, IUI_AUDIT_SCISSOR_UNBALANCED, 0u, 0, 0, 0, 0,
                  "SCISSOR_STACK", "Unclosed SCISSOR_START remaining at end of frame",
                  "Ensure every .clip element closes cleanly and never shares an element with .floating");
    }

    /* 3. Sibling text collision check on same layer & clip */
    for (uint32_t i = 0; i < text_count; i++) {
        if (texts[i].horiz_clip) continue;
        for (uint32_t j = i + 1u; j < text_count; j++) {
            if (texts[j].horiz_clip) continue;
            if (texts[i].layer != texts[j].layer || texts[i].clip_id != texts[j].clip_id) continue;
            float oy = fminf(texts[i].y1, texts[j].y1) - fmaxf(texts[i].y0, texts[j].y0);
            float min_h = fminf(texts[i].y1 - texts[i].y0, texts[j].y1 - texts[j].y0);
            if (min_h <= 0.0f || oy < min_h * 0.45f) continue;
            float ox = fminf(texts[i].x1, texts[j].x1) - fmaxf(texts[i].x0, texts[j].x0);
            if (ox > 2.5f) {
                char det[160];
                snprintf(det, sizeof(det), "\"%s\" overlaps \"%s\" horizontally by %.0f px",
                         texts[i].preview, texts[j].preview, ox);
                add_issue(out, IUI_AUDIT_TEXT_COLLISION, texts[i].elem_id,
                          texts[i].x0, texts[i].y0, texts[i].x1 - texts[i].x0, texts[i].y1 - texts[i].y0,
                          texts[i].preview, det, "Use iui_w_chip_flow() or budget row widths with iui_ellipsize_px()");
            }
        }
    }

    /* 4. WCAG 2.5.8 hit-target floor, duplicate ID & accessible label check on focus registry */
    if (focus_or_null) {
        uint32_t n_dups = focus_or_null->dup_count < 16u ? focus_or_null->dup_count : 16u;
        for (uint32_t d = 0u; d < n_dups; d++) {
            char det[160];
            snprintf(det, sizeof(det), "Element ID %u registered more than once in the same frame",
                     focus_or_null->dup_ids[d]);
            add_issue(out, IUI_AUDIT_DUPLICATE_ID, focus_or_null->dup_ids[d],
                      0, 0, 0, 0, "DuplicateElementId", det,
                      "Use CLAY_IDI(\"Name\", idx) inside loops instead of reusing CLAY_ID");
        }
        for (uint32_t i = 0; i < focus_or_null->item_count; i++) {
            const iui_focus_item_t *fi = &focus_or_null->items[i];
            if (fi->scope != focus_or_null->active_scope) continue;
            out->checked_targets++;
            if (fi->label[0] == '\0') {
                add_issue(out, IUI_AUDIT_A11Y_LABEL_EMPTY, fi->id,
                          fi->x, fi->y, fi->w, fi->h,
                          "FocusableControl", "Interactive control registered with empty accessible label",
                          "Pass a descriptive tooltip/a11y label to iui_w_* / iui_focus_register()");
            }
            if (fi->w > 0.5f && fi->h > 0.5f) {
                bool is_thin = (fi->role == IUI_ROLE_SLIDER_H || fi->role == IUI_ROLE_SLIDER_V ||
                                fi->role == IUI_ROLE_SPLITTER);
                float min_w = is_thin ? 6.0f : 23.5f;
                float min_h = is_thin ? 6.0f : 23.5f;
                if (fi->w < min_w || fi->h < min_h) {
                    char det[160];
                    snprintf(det, sizeof(det), "Target \"%s\" is %.0fx%.0f px (< 24x24 WCAG 2.5.8 floor)",
                             fi->label, fi->w, fi->h);
                    add_issue(out, IUI_AUDIT_HIT_TARGET_SMALL, fi->id,
                              fi->x, fi->y, fi->w, fi->h,
                              fi->label, det, "Size interactive controls via tok->btn_sm/md/lg or tok->pill_h/row_sm");
                }
            }
        }
    }
}

void iui_audit_check_ui_state(const iui_ui_state_t *ui, iui_audit_report_t *out) {
    if (!ui || !out) return;
    if (ui->scope_unbalanced || ui->scope_depth != 0) {
        add_issue(out, IUI_AUDIT_SCOPE_UNBALANCED, 0u, 0, 0, 0, 0,
                  "OverlayScope", "Unbalanced modal/drawer focus scope at end of frame",
                  "Use scoped IUI_MODAL/IUI_DRAWER macros or pair every _begin() with _end()");
    }
}

/* ==================== Output Formatters (Human + Agent-Native JSON) ==================== */

static void json_esc_fputs(const char *s, FILE *fp) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"') fputs("\\\"", fp);
            else if (*p == '\\') fputs("\\\\", fp);
            else if (*p == '\n') fputs("\\n", fp);
            else if (*p == '\r') fputs("\\r", fp);
            else if (*p == '\t') fputs("\\t", fp);
            else if (*p < 0x20) fprintf(fp, "\\u%04x", *p);
            else fputc(*p, fp);
        }
    }
    fputc('"', fp);
}

void iui_audit_print_text(const iui_audit_report_t *rep, FILE *fp) {
    if (!rep || !fp) return;
    fprintf(fp, "ignite-ui audit: %s (issues=%u, texts=%u, targets=%u, artworks=%u, min_contrast=%.2f:1)\n",
            rep->issue_count == 0u ? "PASS" : "FAIL",
            rep->issue_count, rep->checked_texts, rep->checked_targets,
            rep->checked_artworks, rep->min_text_contrast);
    for (uint32_t i = 0; i < rep->issue_count; i++) {
        const iui_audit_issue_t *it = &rep->issues[i];
        fprintf(fp, "  [%s] %s @ (%.0f,%.0f %.0fx%.0f): %s -> %s\n",
                iui_audit_rule_name(it->rule), it->subject,
                it->x, it->y, it->w, it->h, it->detail, it->fix_hint);
    }
}

void iui_audit_print_json(const iui_audit_report_t *rep,
                          float win_w, float win_h, uint16_t font_px,
                          bool is_dark, FILE *fp) {
    if (!rep || !fp) return;
    fprintf(fp, "{\"ok\":%s,\"viewport\":[%.0f,%.0f],\"font_px\":%u,\"theme\":\"%s\","
                "\"checked\":{\"texts\":%u,\"targets\":%u,\"artworks\":%u},"
                "\"min_contrast\":%.2f,\"issue_count\":%u,\"issues\":[",
            rep->issue_count == 0u ? "true" : "false",
            win_w, win_h, (unsigned)font_px, is_dark ? "dark" : "light",
            rep->checked_texts, rep->checked_targets, rep->checked_artworks,
            rep->min_text_contrast, rep->issue_count);
    for (uint32_t i = 0; i < rep->issue_count; i++) {
        const iui_audit_issue_t *it = &rep->issues[i];
        if (i > 0u) fputc(',', fp);
        fputs("{\"rule\":", fp);
        json_esc_fputs(iui_audit_rule_name(it->rule), fp);
        fprintf(fp, ",\"elem_id\":%u,\"rect\":[%.1f,%.1f,%.1f,%.1f],\"subject\":",
                it->elem_id, it->x, it->y, it->w, it->h);
        json_esc_fputs(it->subject, fp);
        fputs(",\"detail\":", fp);
        json_esc_fputs(it->detail, fp);
        fputs(",\"fix\":", fp);
        json_esc_fputs(it->fix_hint, fp);
        fputc('}', fp);
    }
    fputs("]}\n", fp);
}

static const char *role_name(iui_focus_role_t r) {
    switch (r) {
        case IUI_ROLE_BUTTON:    return "button";
        case IUI_ROLE_TAB:       return "tab";
        case IUI_ROLE_TOGGLE:    return "switch";
        case IUI_ROLE_SLIDER_H:  return "slider_h";
        case IUI_ROLE_SLIDER_V:  return "slider_v";
        case IUI_ROLE_TEXTFIELD: return "textbox";
        case IUI_ROLE_LIST_ROW:  return "listitem";
        case IUI_ROLE_ACCORDION: return "accordion";
        case IUI_ROLE_SELECT:    return "combobox";
        case IUI_ROLE_TABLE_ROW: return "row";
        case IUI_ROLE_CHECKBOX:  return "checkbox";
        case IUI_ROLE_RADIO:     return "radio";
        case IUI_ROLE_SWITCH:    return "switch";
        case IUI_ROLE_SPLITTER:  return "separator";
        case IUI_ROLE_TREE_ROW:  return "treeitem";
        case IUI_ROLE_MENU_ITEM: return "menuitem";
        case IUI_ROLE_TEXTAREA:  return "textarea";
        default:                 return "control";
    }
}

void iui_audit_dump_tree_json(const iui_focus_t *focus,
                              float win_w, float win_h, FILE *fp) {
    if (!focus || !fp) return;
    fprintf(fp, "{\"viewport\":[%.0f,%.0f],\"active_scope\":%u,\"focused_id\":%u,\"nodes\":[",
            win_w, win_h, (unsigned)focus->active_scope, focus->focused_id);
    bool first = true;
    for (uint32_t i = 0; i < focus->item_count; i++) {
        const iui_focus_item_t *fi = &focus->items[i];
        if (fi->scope != focus->active_scope) continue;
        if (!first) fputc(',', fp);
        first = false;
        fprintf(fp, "{\"tab_index\":%u,\"id\":%u,\"role\":\"%s\",\"label\":",
                i, fi->id, role_name(fi->role));
        json_esc_fputs(fi->label, fp);
        if (fi->value[0] != '\0') {
            fputs(",\"value\":", fp);
            json_esc_fputs(fi->value, fp);
        }
        fprintf(fp, ",\"rect\":[%.1f,%.1f,%.1f,%.1f],\"wcag_target_ok\":%s,\"focused\":%s}",
                fi->x, fi->y, fi->w, fi->h,
                (fi->w >= 23.5f && fi->h >= 23.5f) ? "true" : "false",
                (fi->id == focus->focused_id) ? "true" : "false");
    }
    fputs("]}\n", fp);
}
