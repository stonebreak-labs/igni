#include "igni/backends/ig_asset_load.h"

#include <ctype.h>
#include <fontconfig/fontconfig.h>
#include <string.h>

static bool ig_fc_name_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a || *b) {
        while (*a == ' ' || *a == '\t') a++;
        while (*b == ' ' || *b == '\t') b++;
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        if (*a) a++;
        if (*b) b++;
    }
    return true;
}

static bool ig_fc_is_generic_family(const char *family) {
    if (!family || !family[0]) return true;
    return ig_fc_name_eq(family, "sans-serif") ||
           ig_fc_name_eq(family, "sans") ||
           ig_fc_name_eq(family, "serif") ||
           ig_fc_name_eq(family, "monospace") ||
           ig_fc_name_eq(family, "mono") ||
           ig_fc_name_eq(family, "system-ui") ||
           ig_fc_name_eq(family, "ui-sans-serif") ||
           ig_fc_name_eq(family, "ui-monospace");
}

static bool ig_fc_match_matches_family(FcPattern *match, const char *requested) {
    if (!match || !requested || !requested[0]) return false;
    for (int i = 0;; i++) {
        FcChar8 *fam = NULL;
        if (FcPatternGetString(match, FC_FAMILY, i, &fam) != FcResultMatch) break;
        if (fam && ig_fc_name_eq((const char *)fam, requested)) return true;
    }
    for (int i = 0;; i++) {
        FcChar8 *full = NULL;
        if (FcPatternGetString(match, FC_FULLNAME, i, &full) != FcResultMatch) break;
        if (full && ig_fc_name_eq((const char *)full, requested)) return true;
    }
    return false;
}

static bool ig_fc_probe_family_charset(const char *family_or_null,
                                       const uint32_t *codepoints,
                                       uint32_t count) {
    if (!codepoints || count == 0u) return false;
    for (uint32_t i = 0u; i < count; i++) {
        if (codepoints[i] > 0x10FFFFu) return false;
    }
    if (!FcInit()) return false;

    const char *query = (family_or_null && family_or_null[0] != '\0')
                            ? family_or_null
                            : "sans-serif";
    bool is_generic = ig_fc_is_generic_family(family_or_null);

    FcPattern *pat = FcPatternCreate();
    if (!pat) return false;
    if (!FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)query)) {
        FcPatternDestroy(pat);
        return false;
    }
    if (!FcConfigSubstitute(NULL, pat, FcMatchPattern)) {
        FcPatternDestroy(pat);
        return false;
    }
    FcDefaultSubstitute(pat);

    FcResult res = FcResultNoMatch;
    FcPattern *match = FcFontMatch(NULL, pat, &res);
    FcPatternDestroy(pat);
    if (!match || res != FcResultMatch) {
        if (match) FcPatternDestroy(match);
        return false;
    }

    bool ok = false;
    if (is_generic || ig_fc_match_matches_family(match, query)) {
        FcCharSet *cs = NULL;
        if (FcPatternGetCharSet(match, FC_CHARSET, 0, &cs) == FcResultMatch && cs) {
            ok = true;
            for (uint32_t i = 0u; i < count; i++) {
                if (!FcCharSetHasChar(cs, (FcChar32)codepoints[i])) {
                    ok = false;
                    break;
                }
            }
        }
    }

    FcPatternDestroy(match);
    return ok;
}

bool ig_font_has_codepoint(const char *family_or_null, uint32_t codepoint) {
    return ig_fc_probe_family_charset(family_or_null, &codepoint, 1u);
}

bool ig_font_has_codepoints(const char *family_or_null,
                            const uint32_t *codepoints, uint32_t count) {
    return ig_fc_probe_family_charset(family_or_null, codepoints, count);
}

bool ig_font_pick_covering_family(const char *const *candidates, uint32_t candidate_count,
                                  const uint32_t *required_cps, uint32_t cp_count,
                                  char *out_family, size_t out_cap) {
    if (!candidates || candidate_count == 0u || !required_cps || cp_count == 0u ||
        !out_family || out_cap == 0u) {
        return false;
    }
    out_family[0] = '\0';

    for (uint32_t i = 0u; i < candidate_count; i++) {
        const char *cand = candidates[i];
        if (!cand || cand[0] == '\0') continue;
        if (ig_fc_probe_family_charset(cand, required_cps, cp_count)) {
            size_t len = strlen(cand);
            if (len >= out_cap) len = out_cap - 1u;
            memcpy(out_family, cand, len);
            out_family[len] = '\0';
            return true;
        }
    }
    return false;
}
