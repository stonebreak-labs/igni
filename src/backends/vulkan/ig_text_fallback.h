#ifndef IGNI_VK_TEXT_FALLBACK_H
#define IGNI_VK_TEXT_FALLBACK_H

/* Multi-Font Script Fallback Chains & Lazy RGBA8 Color Emoji Rasterizer (Igni v0.5.0 Item 18)
 * Included internally by src/backends/vulkan/ig_text_atlas.c.
 *
 * Guarantees:
 * - Zero overhead fast path on pure ASCII / primary-covered Latin text.
 * - Emoji cluster preservation (ZWJ U+200D, VS16 U+FE0F, Fitzpatrick skin-tone modifiers,
 *   Regional Indicator flag pairs, keycap U+20E3, tag sequences) + Unicode combining marks.
 * - Lazy Fontconfig FcFontSort fallback cache (up to IG_ATLAS_MAX_FALLBACKS = 16 faces +
 *   64-entry miss cache -> 0 per-frame Fontconfig calls once warmed, cleanly freed on destroy).
 * - Lazy RGBA8 Color Emoji atlas (0 B allocated until the first color glyph is rasterized),
 *   supporting both fixed-strike CBDT/CBLC bitmaps (high-quality area downsample to phys_px)
 *   and scalable COLRv0/COLRv1 vector color faces via FT_LOAD_COLOR. */

static uint32_t ig_fb_utf8_decode(const char *s, size_t len, size_t *io_pos) {
    size_t i = *io_pos;
    if (i >= len) return 0u;
    uint8_t b0 = (uint8_t)s[i];
    if (b0 < 0x80u) {
        *io_pos = i + 1u;
        return (uint32_t)b0;
    }
    if ((b0 & 0xE0u) == 0xC0u && i + 1u < len) {
        uint8_t b1 = (uint8_t)s[i + 1u];
        if ((b1 & 0xC0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(b1 & 0x3Fu);
            if (cp >= 0x80u) { *io_pos = i + 2u; return cp; }
        }
    } else if ((b0 & 0xF0u) == 0xE0u && i + 2u < len) {
        uint8_t b1 = (uint8_t)s[i + 1u];
        uint8_t b2 = (uint8_t)s[i + 2u];
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x0Fu) << 12) |
                          ((uint32_t)(b1 & 0x3Fu) << 6) |
                          (uint32_t)(b2 & 0x3Fu);
            if (cp >= 0x800u && !(cp >= 0xD800u && cp <= 0xDFFFu)) {
                *io_pos = i + 3u;
                return cp;
            }
        }
    } else if ((b0 & 0xF8u) == 0xF0u && i + 3u < len) {
        uint8_t b1 = (uint8_t)s[i + 1u];
        uint8_t b2 = (uint8_t)s[i + 2u];
        uint8_t b3 = (uint8_t)s[i + 3u];
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
            uint32_t cp = ((uint32_t)(b0 & 0x07u) << 18) |
                          ((uint32_t)(b1 & 0x3Fu) << 12) |
                          ((uint32_t)(b2 & 0x3Fu) << 6) |
                          (uint32_t)(b3 & 0x3Fu);
            if (cp >= 0x10000u && cp <= 0x10FFFFu) {
                *io_pos = i + 4u;
                return cp;
            }
        }
    }
    *io_pos = i + 1u;
    return 0xFFFDu;
}

static bool ig_fb_cp_is_skin_tone(uint32_t cp) {
    return cp >= 0x1F3FBu && cp <= 0x1F3FFu;
}

static bool ig_fb_cp_is_regional_ind(uint32_t cp) {
    return cp >= 0x1F1E6u && cp <= 0x1F1FFu;
}

static bool ig_fb_cp_is_tag_char(uint32_t cp) {
    return cp >= 0xE0020u && cp <= 0xE007Fu;
}

static bool ig_fb_cp_is_combining(uint32_t cp) {
    if (cp < 0x0300u) return false;
    hb_unicode_general_category_t cat =
        hb_unicode_general_category(hb_unicode_funcs_get_default(), (hb_codepoint_t)cp);
    return cat == HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK ||
           cat == HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK ||
           cat == HB_UNICODE_GENERAL_CATEGORY_ENCLOSING_MARK;
}

/* Codepoints with default Emoji_Presentation per Unicode UTS #51 */
static bool ig_fb_cp_is_emoji_presentation(uint32_t cp) {
    if (cp >= 0x1F300u && cp <= 0x1FAFFu) return true;
    if (cp >= 0x1F1E6u && cp <= 0x1F1FFu) return true;
    if (cp == 0x1F004u || cp == 0x1F0CFu || cp == 0x1F18Eu) return true;
    if (cp >= 0x1F191u && cp <= 0x1F19Au) return true;
    if (cp >= 0x1F201u && cp <= 0x1F251u) return true;
    if (cp >= 0x231Au && cp <= 0x231Bu) return true;
    if (cp >= 0x23E9u && cp <= 0x23ECu) return true;
    if (cp == 0x23F0u || cp == 0x23F3u) return true;
    if (cp == 0x25FDu || cp == 0x25FEu) return true;
    if (cp == 0x2614u || cp == 0x2615u || cp == 0x267Fu || cp == 0x2693u ||
        cp == 0x26A1u || cp == 0x26AAu || cp == 0x26ABu || cp == 0x26BDu ||
        cp == 0x26BEu || cp == 0x26C4u || cp == 0x26C5u || cp == 0x26CEu ||
        cp == 0x26D4u || cp == 0x26EAu || cp == 0x26F2u || cp == 0x26F3u ||
        cp == 0x26F5u || cp == 0x26FAu || cp == 0x26FDu) return true;
    if (cp >= 0x2648u && cp <= 0x2653u) return true;
    if (cp == 0x2705u || cp == 0x270Au || cp == 0x270Bu || cp == 0x2728u ||
        cp == 0x274Cu || cp == 0x274Eu || cp == 0x2757u || cp == 0x27B0u ||
        cp == 0x27BFu || cp == 0x2B1Bu || cp == 0x2B1Cu || cp == 0x2B50u ||
        cp == 0x2B55u) return true;
    if (cp >= 0x2753u && cp <= 0x2755u) return true;
    if (cp >= 0x2795u && cp <= 0x2797u) return true;
    return false;
}

static FT_Face ig_fb_face_for_id(ig_text_atlas_t *a, uint16_t font_id) {
    if (!a) return NULL;
    if (font_id < IG_ATLAS_MAX_FONTS) return a->faces[font_id];
    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    if (fi < a->fallback_count && a->fallbacks[fi].in_use) {
        return a->fallbacks[fi].face;
    }
    return a->faces[0];
}

static hb_font_t *ig_fb_hb_for_id(ig_text_atlas_t *a, uint16_t font_id) {
    if (!a) return NULL;
    if (font_id < IG_ATLAS_MAX_FONTS) return a->hb_fonts[font_id];
    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    if (fi < a->fallback_count && a->fallbacks[fi].in_use) {
        return a->fallbacks[fi].hb_font;
    }
    return a->hb_fonts[0];
}

static bool ig_fb_is_color_id(const ig_text_atlas_t *a, uint16_t font_id) {
    if (!a || font_id < IG_ATLAS_MAX_FONTS) return false;
    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    return fi < a->fallback_count && a->fallbacks[fi].in_use && a->fallbacks[fi].is_color;
}

static float ig_fb_bitmap_scale_for_id(const ig_text_atlas_t *a, uint16_t font_id) {
    if (!a || font_id < IG_ATLAS_MAX_FONTS) return 1.0f;
    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    if (fi < a->fallback_count && a->fallbacks[fi].in_use && a->fallbacks[fi].is_fixed_size) {
        return a->fallbacks[fi].bitmap_scale > 0.01f ? a->fallbacks[fi].bitmap_scale : 1.0f;
    }
    return 1.0f;
}

static bool ig_fb_uses_ot_funcs(const ig_text_atlas_t *a, uint16_t font_id) {
    if (!a || font_id < IG_ATLAS_MAX_FONTS) return true;
    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    if (fi < a->fallback_count && a->fallbacks[fi].in_use) {
        return a->fallbacks[fi].uses_ot_funcs;
    }
    return true;
}

static void ig_fb_set_size(ig_text_atlas_t *a, uint16_t font_id, uint16_t px_size) {
    if (!a) return;
    if (px_size < 8u) px_size = 8u;
    if (px_size > 128u) px_size = 128u;

    if (font_id < IG_ATLAS_MAX_FONTS) {
        if (a->cur_px[font_id] != px_size) {
            FT_Set_Pixel_Sizes(a->faces[font_id], 0, px_size);
            hb_font_set_scale(a->hb_fonts[font_id], (int)px_size * 64, (int)px_size * 64);
            a->cur_px[font_id] = px_size;
        }
        return;
    }

    uint32_t fi = (uint32_t)(font_id - IG_ATLAS_MAX_FONTS);
    if (fi >= a->fallback_count || !a->fallbacks[fi].in_use) return;
    ig_atlas_fb_font_t *fb = &a->fallbacks[fi];
    if (fb->cur_px == px_size) return;

    if (fb->is_fixed_size && fb->face->num_fixed_sizes > 0) {
        int best_ge_idx = -1, best_ge_diff = 100000;
        int largest_idx = 0;
        float largest_ppem = -1.0f;
        for (int s = 0; s < fb->face->num_fixed_sizes; s++) {
            float ppem = fb->face->available_sizes[s].y_ppem > 0
                       ? ((float)fb->face->available_sizes[s].y_ppem / 64.0f)
                       : (float)fb->face->available_sizes[s].height;
            if (ppem > largest_ppem) {
                largest_ppem = ppem;
                largest_idx  = s;
            }
            int diff = (int)lroundf(ppem) - (int)px_size;
            if (diff >= 0 && diff < best_ge_diff) {
                best_ge_diff = diff;
                best_ge_idx  = s;
            }
        }
        int best = (best_ge_idx >= 0) ? best_ge_idx : largest_idx;
        if (FT_Select_Size(fb->face, best) == 0) {
            float strike_ppem = fb->face->available_sizes[best].y_ppem > 0
                              ? ((float)fb->face->available_sizes[best].y_ppem / 64.0f)
                              : (float)fb->face->available_sizes[best].height;
            if (strike_ppem < 1.0f) strike_ppem = (float)px_size;
            fb->bitmap_scale = (float)px_size / strike_ppem;
        } else {
            fb->bitmap_scale = 1.0f;
        }
        if (fb->uses_ot_funcs) {
            hb_font_set_scale(fb->hb_font, (int)px_size * 64, (int)px_size * 64);
        } else {
            hb_ft_font_changed(fb->hb_font);
        }
    } else {
        FT_Set_Pixel_Sizes(fb->face, 0, px_size);
        hb_font_set_scale(fb->hb_font, (int)px_size * 64, (int)px_size * 64);
        fb->bitmap_scale = 1.0f;
    }
    fb->cur_px = px_size;
}

static bool ig_fb_miss_check(const ig_text_atlas_t *a, uint32_t key) {
    for (uint32_t i = 0u; i < IG_ATLAS_MISS_CACHE_SLOTS; i++) {
        if (a->miss_cps[i] == key) return true;
    }
    return false;
}

static void ig_fb_miss_record(ig_text_atlas_t *a, uint32_t key) {
    a->miss_cps[a->miss_cursor & (IG_ATLAS_MISS_CACHE_SLOTS - 1u)] = key;
    a->miss_cursor++;
}

static bool ig_fb_face_has_cp(const ig_atlas_fb_font_t *fb, uint32_t cp) {
    if (!fb || !fb->in_use || !fb->face) return false;
    if (fb->fc_charset && !FcCharSetHasChar((const FcCharSet *)fb->fc_charset, (FcChar32)cp)) {
        return false;
    }
    return FT_Get_Char_Index(fb->face, (FT_ULong)cp) != 0u;
}

static uint16_t ig_fb_load_from_fc(ig_text_atlas_t *a, uint16_t base_font_id,
                                   uint32_t cp, bool want_emoji) {
    if (!a || a->fallback_count >= IG_ATLAS_MAX_FALLBACKS) return base_font_id;
    static const int   k_fc_weights[4]  = { FC_WEIGHT_REGULAR, FC_WEIGHT_MEDIUM, FC_WEIGHT_SEMIBOLD, FC_WEIGHT_BOLD };
    static const float k_var_weights[4] = { 400.0f, 500.0f, 600.0f, 700.0f };
    bool want_mono = (base_font_id >= 4u && base_font_id < IG_ATLAS_MAX_FONTS);
    uint32_t wt_idx = (uint32_t)(base_font_id & 3u);

    FcPattern *pat = FcPatternCreate();
    if (!pat) return base_font_id;
    FcCharSet *req_cs = FcCharSetCreate();
    if (!req_cs) { FcPatternDestroy(pat); return base_font_id; }
    FcCharSetAddChar(req_cs, (FcChar32)cp);

    const char *fam = want_emoji ? "emoji" : (want_mono ? a->mono_family : a->sans_family);
    if (fam && fam[0]) FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)fam);
    if (!want_emoji) FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)(want_mono ? "monospace" : "sans-serif"));
    FcPatternAddInteger(pat, FC_WEIGHT, k_fc_weights[wt_idx]);
    FcPatternAddCharSet(pat, FC_CHARSET, req_cs);
    if (want_emoji) FcPatternAddBool(pat, FC_COLOR, FcTrue);

    FcConfigSubstitute(NULL, pat, FcMatchPattern);
    FcDefaultSubstitute(pat);

    FcResult res = FcResultNoMatch;
    FcFontSet *fs = FcFontSort(NULL, pat, FcTrue, NULL, &res);
    FcCharSetDestroy(req_cs);
    FcPatternDestroy(pat);
    if (!fs) return base_font_id;

    uint16_t found_id = base_font_id;
    int passes = want_emoji ? 2 : 1;
    for (int pass = 0; pass < passes && found_id == base_font_id; pass++) {
        bool require_color = (want_emoji && pass == 0);
        for (int i = 0; i < fs->nfont; i++) {
            FcPattern *cand = fs->fonts[i];
            if (!cand) continue;
            FcCharSet *cs = NULL;
            if (FcPatternGetCharSet(cand, FC_CHARSET, 0, &cs) != FcResultMatch || !cs) continue;
            if (!FcCharSetHasChar(cs, (FcChar32)cp)) continue;
            if (require_color) {
                FcBool is_col = FcFalse;
                if (FcPatternGetBool(cand, FC_COLOR, 0, &is_col) != FcResultMatch || !is_col) continue;
            }
            FcChar8 *file = NULL;
            if (FcPatternGetString(cand, FC_FILE, 0, &file) != FcResultMatch || !file || !file[0]) continue;
            int fidx = 0;
            (void)FcPatternGetInteger(cand, FC_INDEX, 0, &fidx);

            /* Reuse if already loaded in fallbacks */
            bool dup = false;
            for (uint32_t j = 0u; j < a->fallback_count; j++) {
                if (a->fallbacks[j].in_use && a->fallbacks[j].face_index == fidx &&
                    strcmp(a->fallbacks[j].path, (const char *)file) == 0) {
                    if (FT_Get_Char_Index(a->fallbacks[j].face, (FT_ULong)cp) != 0u) {
                        found_id = (uint16_t)(IG_ATLAS_MAX_FONTS + j);
                    }
                    dup = true;
                    break;
                }
            }
            if (dup) {
                if (found_id != base_font_id) break;
                continue;
            }

            FT_Face face = NULL;
            if (FT_New_Face(a->ft, (const char *)file, (FT_Long)fidx, &face) != 0 || !face) continue;
            if (FT_Get_Char_Index(face, (FT_ULong)cp) == 0u) {
                FT_Done_Face(face);
                continue;
            }
            if (require_color && !FT_HAS_COLOR(face)) {
                FT_Done_Face(face);
                continue;
            }

            bool is_color = FT_HAS_COLOR(face) != 0;
            bool is_fixed = (FT_HAS_FIXED_SIZES(face) != 0) && (FT_IS_SCALABLE(face) == 0);
            if (!is_fixed) {
                apply_var_font_weight(a->ft, face, k_var_weights[wt_idx]);
                FT_Set_Pixel_Sizes(face, 0, 15);
            } else if (face->num_fixed_sizes > 0) {
                (void)FT_Select_Size(face, 0);
            }

            hb_font_t *hbf = hb_ft_font_create_referenced(face);
            if (!hbf) {
                FT_Done_Face(face);
                continue;
            }
            bool use_ot = (face->units_per_EM > 0);
            if (use_ot) {
                hb_ot_font_set_funcs(hbf);
                if (!is_fixed && FT_HAS_MULTIPLE_MASTERS(face)) {
                    hb_variation_t wvar = { HB_TAG('w', 'g', 'h', 't'), k_var_weights[wt_idx] };
                    hb_font_set_variations(hbf, &wvar, 1u);
                }
                hb_font_set_scale(hbf, 15 * 64, 15 * 64);
            }

            uint32_t slot_i = a->fallback_count++;
            ig_atlas_fb_font_t *fb = &a->fallbacks[slot_i];
            memset(fb, 0, sizeof(*fb));
            fb->face          = face;
            fb->hb_font       = hbf;
            fb->fc_charset    = FcCharSetCopy(cs);
            snprintf(fb->path, sizeof(fb->path), "%s", (const char *)file);
            fb->face_index    = fidx;
            fb->cur_px        = 0u; /* force ig_fb_set_size on first use */
            fb->bitmap_scale  = 1.0f;
            fb->is_color      = is_color;
            fb->is_fixed_size = is_fixed;
            fb->uses_ot_funcs = use_ot;
            fb->in_use        = true;
            found_id = (uint16_t)(IG_ATLAS_MAX_FONTS + slot_i);
            break;
        }
    }

    FcFontSetDestroy(fs);
    return found_id;
}

static uint16_t ig_fb_resolve_font_for_cp(ig_text_atlas_t *a, uint16_t base_font_id,
                                          uint32_t cp, bool want_emoji) {
    if (!a || cp < 0x20u) return base_font_id;
    FT_Face primary = a->faces[base_font_id < IG_ATLAS_MAX_FONTS ? base_font_id : 0u];

    if (!want_emoji && primary && FT_Get_Char_Index(primary, (FT_ULong)cp) != 0u) {
        return base_font_id;
    }

    /* 1. Fast in-memory check over cached fallbacks (0 Fontconfig calls) */
    if (want_emoji) {
        for (uint32_t i = 0u; i < a->fallback_count; i++) {
            if (a->fallbacks[i].is_color && ig_fb_face_has_cp(&a->fallbacks[i], cp)) {
                return (uint16_t)(IG_ATLAS_MAX_FONTS + i);
            }
        }
    } else {
        for (uint32_t i = 0u; i < a->fallback_count; i++) {
            if (!a->fallbacks[i].is_color && ig_fb_face_has_cp(&a->fallbacks[i], cp)) {
                return (uint16_t)(IG_ATLAS_MAX_FONTS + i);
            }
        }
    }

    /* 2. Check negative miss cache so missing system fonts never re-query Fontconfig */
    uint32_t miss_key = (cp & 0x001FFFFFu) | (want_emoji ? 0x80000000u : 0u);
    if (!ig_fb_miss_check(a, miss_key)) {
        uint16_t loaded = ig_fb_load_from_fc(a, base_font_id, cp, want_emoji);
        if (loaded != base_font_id) return loaded;
        ig_fb_miss_record(a, miss_key);
    }

    /* 3. Graceful degrade: if emoji wanted and no color font found, accept primary or monochrome fallback */
    if (want_emoji) {
        if (primary && FT_Get_Char_Index(primary, (FT_ULong)cp) != 0u) return base_font_id;
        for (uint32_t i = 0u; i < a->fallback_count; i++) {
            if (ig_fb_face_has_cp(&a->fallbacks[i], cp)) {
                return (uint16_t)(IG_ATLAS_MAX_FONTS + i);
            }
        }
    }
    return base_font_id;
}

typedef struct {
    uint32_t start;
    uint32_t end;
    uint16_t font_id;
} ig_fb_subrun_t;

/* Segment UTF-8 text into contiguous font sub-runs while keeping emoji & combining clusters intact */
static uint32_t ig_fb_segment_runs(ig_text_atlas_t *a, uint16_t base_font_id,
                                   const char *str, size_t len,
                                   ig_fb_subrun_t *out_runs, uint32_t max_runs) {
    uint32_t n_runs = 0u;
    size_t pos = 0u;
    FT_Face primary = a->faces[base_font_id < IG_ATLAS_MAX_FONTS ? base_font_id : 0u];

    while (pos < len) {
        size_t c_start = pos;
        uint32_t cp0 = ig_fb_utf8_decode(str, len, &pos);
        bool force_emoji = false;
        bool force_text  = false;
        bool has_zwj     = false;
        bool has_missing = (!primary || (cp0 >= 0x20u && FT_Get_Char_Index(primary, (FT_ULong)cp0) == 0u));
        uint32_t missing_cp = has_missing ? cp0 : 0u;

        /* Regional Indicator pair (flags like U+1F1FA U+1F1F8) */
        if (ig_fb_cp_is_regional_ind(cp0) && pos < len) {
            size_t peek = pos;
            uint32_t cp1 = ig_fb_utf8_decode(str, len, &peek);
            if (ig_fb_cp_is_regional_ind(cp1)) {
                pos = peek;
                force_emoji = true;
            }
        }

        /* Absorb cluster extenders: VS15/VS16, skin tones, combining marks, tags, and ZWJ chains */
        while (pos < len) {
            size_t peek = pos;
            uint32_t nxt = ig_fb_utf8_decode(str, len, &peek);
            if (nxt == 0xFE0Fu) {
                force_emoji = true;
                pos = peek;
            } else if (nxt == 0xFE0Eu) {
                force_text = true;
                pos = peek;
            } else if (ig_fb_cp_is_skin_tone(nxt) || ig_fb_cp_is_tag_char(nxt) || nxt == 0x20E3u) {
                force_emoji = true;
                pos = peek;
            } else if (nxt == 0x200Du) {
                /* Only consume ZWJ into an emoji cluster when the cluster is already emoji-capable */
                bool emoji_base = !force_text &&
                                  (force_emoji || ig_fb_cp_is_emoji_presentation(cp0) || cp0 >= 0x2300u);
                if (!emoji_base) break;
                has_zwj = true;
                pos = peek;
                if (pos < len) {
                    uint32_t joined = ig_fb_utf8_decode(str, len, &pos);
                    if (ig_fb_cp_is_emoji_presentation(joined)) force_emoji = true;
                }
            } else if (ig_fb_cp_is_combining(nxt)) {
                if (primary && FT_Get_Char_Index(primary, (FT_ULong)nxt) == 0u && !has_missing) {
                    /* If primary covers cp0 but NOT combining mark nxt, check whether a fallback
                     * face covers BOTH cp0 and nxt; if not, stop the cluster before nxt so cp0
                     * stays in primary and nxt resolves independently with 0 .notdef tofu. */
                    uint16_t both_fid = base_font_id;
                    for (uint32_t fi = 0u; fi < a->fallback_count; fi++) {
                        if (!a->fallbacks[fi].is_color &&
                            ig_fb_face_has_cp(&a->fallbacks[fi], cp0) &&
                            ig_fb_face_has_cp(&a->fallbacks[fi], nxt)) {
                            both_fid = (uint16_t)(IG_ATLAS_MAX_FONTS + fi);
                            break;
                        }
                    }
                    if (both_fid == base_font_id) {
                        uint16_t cand = ig_fb_resolve_font_for_cp(a, base_font_id, nxt, false);
                        if (cand >= IG_ATLAS_MAX_FONTS &&
                            ig_fb_face_has_cp(&a->fallbacks[cand - IG_ATLAS_MAX_FONTS], cp0)) {
                            both_fid = cand;
                        }
                    }
                    if (both_fid == base_font_id) break;
                    has_missing = true;
                    missing_cp  = nxt;
                }
                pos = peek;
            } else {
                break;
            }
        }

        bool want_emoji = !force_text &&
                          (force_emoji || ig_fb_cp_is_emoji_presentation(cp0) ||
                           (has_zwj && cp0 >= 0x2300u));
        uint16_t fid = base_font_id;
        if (cp0 <= 0x20u || cp0 == 0x00A0u) {
            fid = base_font_id;
        } else if (want_emoji) {
            fid = ig_fb_resolve_font_for_cp(a, base_font_id, cp0, true);
        } else if (has_missing) {
            uint32_t qcp = missing_cp ? missing_cp : cp0;
            fid = ig_fb_resolve_font_for_cp(a, base_font_id, qcp, false);
            /* If a combining mark triggered fallback over a primary base char, prefer a cached
             * non-color fallback that covers BOTH cp0 and missing_cp so neither turns to tofu. */
            if (qcp != cp0 && fid >= IG_ATLAS_MAX_FONTS &&
                !ig_fb_face_has_cp(&a->fallbacks[fid - IG_ATLAS_MAX_FONTS], cp0)) {
                for (uint32_t fi = 0u; fi < a->fallback_count; fi++) {
                    if (!a->fallbacks[fi].is_color &&
                        ig_fb_face_has_cp(&a->fallbacks[fi], cp0) &&
                        ig_fb_face_has_cp(&a->fallbacks[fi], qcp)) {
                        fid = (uint16_t)(IG_ATLAS_MAX_FONTS + fi);
                        break;
                    }
                }
            }
        }

        if (n_runs > 0u && out_runs[n_runs - 1u].font_id == fid) {
            out_runs[n_runs - 1u].end = (uint32_t)pos;
        } else if (n_runs < max_runs) {
            out_runs[n_runs].start   = (uint32_t)c_start;
            out_runs[n_runs].end     = (uint32_t)pos;
            out_runs[n_runs].font_id = fid;
            n_runs++;
        } else {
            out_runs[n_runs - 1u].end = (uint32_t)pos;
        }
    }

    /* Post-pass: bridge whitespace-only base_font runs sitting between two runs of the SAME
     * non-color script fallback face (if that face covers the whitespace) so multi-word RTL
     * phrases like Arabic "مرحبا بكم" shape as ONE contiguous HarfBuzz run without word reversal. */
    if (n_runs >= 3u) {
        uint32_t w = 0u;
        for (uint32_t r = 0u; r < n_runs; r++) {
            if (w > 0u && r + 1u < n_runs && out_runs[r].font_id == base_font_id) {
                uint16_t prev_f = out_runs[w - 1u].font_id;
                uint16_t next_f = out_runs[r + 1u].font_id;
                if (prev_f == next_f && prev_f >= IG_ATLAS_MAX_FONTS && !ig_fb_is_color_id(a, prev_f)) {
                    const ig_atlas_fb_font_t *fb = &a->fallbacks[prev_f - IG_ATLAS_MAX_FONTS];
                    bool bridgeable = true;
                    size_t sp = out_runs[r].start;
                    while (sp < out_runs[r].end) {
                        uint32_t scp = ig_fb_utf8_decode(str, out_runs[r].end, &sp);
                        if ((scp != 0x20u && scp != 0x00A0u) || !ig_fb_face_has_cp(fb, scp)) {
                            bridgeable = false;
                            break;
                        }
                    }
                    if (bridgeable) {
                        out_runs[w - 1u].end = out_runs[r + 1u].end;
                        r++; /* consume bridged whitespace + next run */
                        continue;
                    }
                }
            }
            out_runs[w++] = out_runs[r];
        }
        n_runs = w;
    }
    return n_runs;
}

/* ==================== Lazy RGBA8 Color Emoji Atlas ==================== */

static void atlas_reset_shelf(ig_text_atlas_t *a);

static void ig_fb_color_atlas_reset(ig_text_atlas_t *a) {
    if (!a) return;
    /* Reset shared open-addressing glyph table cleanly alongside both shelves
     * so linear-probing chains never develop tombstones. */
    atlas_reset_shelf(a);
}

/* Area-averaged downsample from FreeType premultiplied sRGB BGRA8 -> premultiplied sRGB RGBA8 */
static void ig_fb_downsample_bgra_to_rgba(const uint8_t *src_base, int sw, int sh, int pitch,
                                          uint8_t *dst_atlas, int dst_x, int dst_y, int dw, int dh) {
    size_t stride = (size_t)(pitch >= 0 ? pitch : -pitch);
    float sx_ratio = (float)sw / (float)dw;
    float sy_ratio = (float)sh / (float)dh;

    for (int y = 0; y < dh; y++) {
        float fy0 = (float)y * sy_ratio;
        float fy1 = (float)(y + 1) * sy_ratio;
        int iy0 = (int)floorf(fy0);
        int iy1 = (int)ceilf(fy1);
        if (iy0 < 0) iy0 = 0;
        if (iy1 > sh) iy1 = sh;
        if (iy1 <= iy0) iy1 = iy0 + 1 <= sh ? iy0 + 1 : sh;

        uint8_t *dst_row = dst_atlas + ((size_t)(dst_y + y) * (size_t)IG_COLOR_ATLAS_W + (size_t)dst_x) * 4u;
        for (int x = 0; x < dw; x++) {
            float fx0 = (float)x * sx_ratio;
            float fx1 = (float)(x + 1) * sx_ratio;
            int ix0 = (int)floorf(fx0);
            int ix1 = (int)ceilf(fx1);
            if (ix0 < 0) ix0 = 0;
            if (ix1 > sw) ix1 = sw;
            if (ix1 <= ix0) ix1 = ix0 + 1 <= sw ? ix0 + 1 : sw;

            float acc_r = 0.0f, acc_g = 0.0f, acc_b = 0.0f, acc_a = 0.0f, acc_w = 0.0f;
            for (int sy = iy0; sy < iy1; sy++) {
                float wy = fminf(fy1, (float)(sy + 1)) - fmaxf(fy0, (float)sy);
                if (wy <= 0.0f) continue;
                const uint8_t *srow = (pitch >= 0)
                    ? (src_base + (size_t)sy * stride)
                    : (src_base - (size_t)sy * stride);
                for (int sx = ix0; sx < ix1; sx++) {
                    float wx = fminf(fx1, (float)(sx + 1)) - fmaxf(fx0, (float)sx);
                    if (wx <= 0.0f) continue;
                    float w = wx * wy;
                    const uint8_t *px = srow + (size_t)sx * 4u;
                    acc_b += (float)px[0] * w;
                    acc_g += (float)px[1] * w;
                    acc_r += (float)px[2] * w;
                    acc_a += (float)px[3] * w;
                    acc_w += w;
                }
            }
            float inv = acc_w > 1e-6f ? (1.0f / acc_w) : 0.0f;
            int or_i = (int)lroundf(acc_r * inv);
            int og_i = (int)lroundf(acc_g * inv);
            int ob_i = (int)lroundf(acc_b * inv);
            int oa_i = (int)lroundf(acc_a * inv);
            if (or_i < 0) or_i = 0; else if (or_i > 255) or_i = 255;
            if (og_i < 0) og_i = 0; else if (og_i > 255) og_i = 255;
            if (ob_i < 0) ob_i = 0; else if (ob_i > 255) ob_i = 255;
            if (oa_i < 0) oa_i = 0; else if (oa_i > 255) oa_i = 255;
            dst_row[(size_t)x * 4u + 0u] = (uint8_t)or_i;
            dst_row[(size_t)x * 4u + 1u] = (uint8_t)og_i;
            dst_row[(size_t)x * 4u + 2u] = (uint8_t)ob_i;
            dst_row[(size_t)x * 4u + 3u] = (uint8_t)oa_i;
        }
    }
}

/* Returns true if rasterized as a full-color BGRA glyph into lazy color_pixels; false -> use R8 path */
static bool ig_fb_try_raster_color(ig_text_atlas_t *a, uint16_t font_id,
                                   uint16_t px_size, uint32_t glyph_idx,
                                   ig_atlas_glyph_t *g, bool *out_retry) {
    *out_retry = false;
    FT_Face face = ig_fb_face_for_id(a, font_id);
    if (!face || !FT_HAS_COLOR(face)) return false;

    ig_fb_set_size(a, font_id, px_size);
    FT_Error err = FT_Load_Glyph(face, glyph_idx, FT_LOAD_COLOR);
    if (err != 0) return false;
    FT_GlyphSlot gs = face->glyph;
    if (gs->format != FT_GLYPH_FORMAT_BITMAP) {
        err = FT_Render_Glyph(gs, FT_RENDER_MODE_NORMAL);
        if (err != 0) return false;
    }
    if (gs->bitmap.pixel_mode != FT_PIXEL_MODE_BGRA) {
        return false; /* monochrome glyph inside a color-capable font -> fall back to R8 path */
    }

    int sw = (int)gs->bitmap.width;
    int sh = (int)gs->bitmap.rows;
    float bscale = ig_fb_bitmap_scale_for_id(a, font_id);
    int dw = (sw > 0) ? (int)lroundf((float)sw * bscale) : 0;
    int dh = (sh > 0) ? (int)lroundf((float)sh * bscale) : 0;
    if (sw > 0 && dw < 1) dw = 1;
    if (sh > 0 && dh < 1) dh = 1;
    if (dw > 160) dw = 160;
    if (dh > 160) dh = 160;

    if (dw > 0 && dh > 0) {
        if (!a->color_pixels) {
            a->color_pixels = (uint8_t *)calloc((size_t)IG_COLOR_ATLAS_W * (size_t)IG_COLOR_ATLAS_H * 4u, 1u);
            if (!a->color_pixels) return false;
            a->color_pen_x    = 2;
            a->color_pen_y    = 2;
            a->color_row_h    = 2;
            a->color_dirty    = true;
            a->color_dirty_y0 = 0;
            a->color_dirty_y1 = 4;
        }
        if (a->color_pen_x + dw + 2 >= IG_COLOR_ATLAS_W) {
            a->color_pen_x = 2;
            a->color_pen_y += a->color_row_h + 2;
            a->color_row_h = 2;
        }
        if (a->color_pen_y + dh + 2 >= IG_COLOR_ATLAS_H) {
            ig_fb_color_atlas_reset(a);
            *out_retry = true;
            return true;
        }
        if (gs->bitmap.buffer) {
            int pitch = gs->bitmap.pitch;
            size_t stride = (size_t)(pitch >= 0 ? pitch : -pitch);
            const uint8_t *src_base = (pitch >= 0)
                ? gs->bitmap.buffer
                : (gs->bitmap.buffer + (size_t)(sh - 1) * stride);
            if (dw == sw && dh == sh) {
                for (int r = 0; r < sh; r++) {
                    const uint8_t *srow = (pitch >= 0)
                        ? (src_base + (size_t)r * stride)
                        : (src_base - (size_t)r * stride);
                    uint8_t *drow = a->color_pixels +
                        ((size_t)(a->color_pen_y + r) * (size_t)IG_COLOR_ATLAS_W + (size_t)a->color_pen_x) * 4u;
                    for (int c = 0; c < sw; c++) {
                        drow[(size_t)c * 4u + 0u] = srow[(size_t)c * 4u + 2u]; /* R */
                        drow[(size_t)c * 4u + 1u] = srow[(size_t)c * 4u + 1u]; /* G */
                        drow[(size_t)c * 4u + 2u] = srow[(size_t)c * 4u + 0u]; /* B */
                        drow[(size_t)c * 4u + 3u] = srow[(size_t)c * 4u + 3u]; /* A */
                    }
                }
            } else {
                ig_fb_downsample_bgra_to_rgba(src_base, sw, sh, pitch,
                                              a->color_pixels, a->color_pen_x, a->color_pen_y, dw, dh);
            }
        }
        g->u0 = (float)a->color_pen_x / (float)IG_COLOR_ATLAS_W;
        g->v0 = (float)a->color_pen_y / (float)IG_COLOR_ATLAS_H;
        g->u1 = (float)(a->color_pen_x + dw) / (float)IG_COLOR_ATLAS_W;
        g->v1 = (float)(a->color_pen_y + dh) / (float)IG_COLOR_ATLAS_H;
        if (a->color_pen_y < a->color_dirty_y0) a->color_dirty_y0 = a->color_pen_y;
        if (a->color_pen_y + dh > a->color_dirty_y1) a->color_dirty_y1 = a->color_pen_y + dh;
        a->color_pen_x += dw + 2;
        if (dh > a->color_row_h) a->color_row_h = dh;
        a->color_dirty = true;
        a->color_glyph_count++;
    } else {
        g->u0 = g->v0 = g->u1 = g->v1 = 0.0f;
    }

    g->font_id   = font_id;
    g->px_size   = px_size;
    g->glyph_idx = glyph_idx;
    g->bearing_x = (int16_t)lroundf((float)gs->bitmap_left * bscale);
    g->bearing_y = (int16_t)lroundf((float)gs->bitmap_top * bscale);
    g->w         = (uint16_t)dw;
    g->h         = (uint16_t)dh;
    g->phase     = 0u;
    g->is_color  = true;
    g->used      = true;
    a->glyph_count++;
    return true;
}

static void ig_fb_destroy_all(ig_text_atlas_t *a) {
    if (!a) return;
    for (uint32_t i = 0u; i < a->fallback_count; i++) {
        if (a->fallbacks[i].hb_font)    hb_font_destroy(a->fallbacks[i].hb_font);
        if (a->fallbacks[i].face)       FT_Done_Face(a->fallbacks[i].face);
        if (a->fallbacks[i].fc_charset) FcCharSetDestroy((FcCharSet *)a->fallbacks[i].fc_charset);
    }
    a->fallback_count = 0u;
    free(a->color_pixels);
    a->color_pixels = NULL;
}

#endif /* IGNI_VK_TEXT_FALLBACK_H */
