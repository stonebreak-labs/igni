/*
 * tools/ig_wasm_verify.h — Pure ISO C11 Native-vs-Browser Mechanical Parity Gate (`igni verify --wasm`)
 *
 * Verifies:
 *   1. Generic Geometry Lockstep: Native `--dump-tree` (`--reduced-motion`) vs Browser `#ig-a11y-root`
 *      across configured viewports x DPI (matched by (role, label, occurrence)), checking
 *      max_rect_delta <= max_rect_delta_px and zero missing interactive/landmark nodes.
 *   2. Zoom-Out DPR Guard: 5800x3200 @ dpr=0.375 -> canvas <= ceil(w*dpr)+4 x ceil(h*dpr)+4.
 *   3. Visual Pixel Parity: Native `--render-png` vs Browser `Page.captureScreenshot` PNG decoded
 *      purely in RAM via `ig_minipng_read_rgba_mem()`, checking full-frame RGB MAE & largest
 *      content region/card RGB MAE.
 *   4. Zero-Error Runtime: 0 console errors, 0 uncaught exceptions, 0 WebGL/WGSL/Gecko warnings,
 *      gpuBusyDeferrals ratio < 10% across Chromium WebGL2, optional WebGPU, and optional Zen/Firefox BiDi.
 *
 * Uses ONE warm Chromium instance with flattened multiplexed CDP sessions (`Target.createTarget` +
 * `Target.attachToTarget` `flatten:true`) overlapped concurrently with native reference workers.
 */
#ifndef IG_WASM_VERIFY_H
#define IG_WASM_VERIFY_H

#include "ig_cdp_bridge.h"
#include "ig_minipng.h"

#include <math.h>

#define WV_MAX_VPS          16
#define WV_MAX_ROUTES       32
#define WV_MAX_CHUNKS       32
#define WV_MAX_NODES        2048
#define WV_MAX_LOGS         64
#define WV_LABEL_CAP        160
#define WV_ZOOM_W           5800
#define WV_ZOOM_H           3200
#define WV_ZOOM_DPR         0.375
#define WV_ZOOM_TOL_PX      4
#define WV_MAX_DEFERRAL_PCT 0.10

typedef enum {
    WV_BROWSER_AUTO = 0,
    WV_BROWSER_CHROMIUM,
    WV_BROWSER_ZEN,
    WV_BROWSER_ALL
} wv_browser_mode_t;

typedef struct {
    char   name[64];
    int    width;
    int    height;
    double dpr;
    bool   mobile;
    bool   capture_png;
} wv_vp_t;

typedef struct {
    char   role[32];
    char   label[WV_LABEL_CAP];
    double x, y, w, h;
    int    occurrence;
    bool   interactive_or_landmark;
    bool   in_viewport;
} wv_node_t;

typedef struct {
    wv_node_t *nodes;
    int        count;
    int        cap;
} wv_node_list_t;

typedef struct {
    char   site_dir[512];
    char   bin_path[512];
    char   settled_hash[192];
    wv_browser_mode_t browser_mode;
    double max_rect_delta;
    double max_full_mae;
    double max_region_mae;
    bool   check_zoom_out;
    bool   require_webgpu;
    bool   require_zen;
    wv_vp_t vps[WV_MAX_VPS];
    int     nvps;
    int     png_vp_idx;
    int     zen_vp_idx;
    char    routes[WV_MAX_ROUTES][192];
    int     nroutes;
} wv_config_t;

typedef struct {
    char   viewport[64];
    int    width;
    int    height;
    double dpr;
    double browser_dpr;
    int    canvas_w;
    int    canvas_h;
    int    a11y_count;
    int    matched_nodes;
    int    missing_required;
    double max_rect_delta;
    char   worst_node[192];
    char   first_missing[192];
    bool   ok;
    char   error[256];
} wv_geom_res_t;

typedef struct {
    bool   enabled;
    int    logical_w;
    int    logical_h;
    double dpr;
    double browser_dpr;
    int    canvas_w;
    int    canvas_h;
    int    max_w;
    int    max_h;
    bool   ok;
    char   error[256];
} wv_zoom_res_t;

typedef struct {
    bool   enabled;
    char   viewport[64];
    uint32_t native_w, native_h;
    uint32_t browser_w, browser_h;
    double region_rect[4];
    char   region_label[128];
    double full_mae;
    double region_mae;
    bool   ok;
    char   error[256];
} wv_visual_res_t;

typedef struct {
    char   route[192];
    bool   ok;
    bool   settled;
    int    console_errors;
    int    warnings;
    int    http_errors;
    int    matched_nodes;
    int    missing_required;
    double geom_max_delta_px;
    int    canvas_w;
    int    canvas_h;
    int    a11y_count;
    char   chunks_added[8][64];
    int    nchunks_added;
    double elapsed_ms;
    char   worst_node[192];
    char   error[256];
} wv_route_res_t;

typedef struct {
    char   browser[32];
    char   renderer[32];
    bool   available;
    bool   skipped;
    char   skip_reason[192];
    int    frame_count;
    int    gpu_busy_deferrals;
    double deferral_ratio;
    int    error_count;
    int    warning_count;
    int    routes_checked;
    char   errors[WV_MAX_LOGS][224];
    char   warnings[WV_MAX_LOGS][224];
    /* Zen geometry check summary */
    bool   has_geom;
    wv_geom_res_t geom;
    bool   ok;
} wv_runtime_res_t;

typedef struct {
    wv_geom_res_t    geom[WV_MAX_VPS];
    int              ngeom;
    wv_zoom_res_t    zoom;
    wv_visual_res_t  visual;
    wv_runtime_res_t chr_gl2;
    wv_runtime_res_t chr_webgpu;
    wv_runtime_res_t zen;
    wv_route_res_t   routes[WV_MAX_ROUTES];
    int              nroutes;
    bool             routes_ok;
    int              root_eager_chunks;
    int              total_http_errors;
    char             first_http_error[256];
    char             chunks_loaded[WV_MAX_CHUNKS][96];
    int              nchunks_loaded;
    bool             geom_ok;
    bool             zoom_ok;
    bool             visual_ok;
    bool             runtime_ok;
    bool             ok;
    double           elapsed_ms;
    int              checks_passed;
    int              checks_total;
    char             fatal_error[256];
} wv_report_t;

/* ==================== Node List & Generic Matching Helpers ==================== */

static void wv_nodes_init(wv_node_list_t *nl) {
    nl->nodes = NULL;
    nl->count = 0;
    nl->cap   = 0;
}

static void wv_nodes_free(wv_node_list_t *nl) {
    free(nl->nodes);
    nl->nodes = NULL;
    nl->count = 0;
    nl->cap   = 0;
}

static void wv_trim_copy(const char *src, char *dst, size_t cap) {
    if (!dst || cap == 0u) return;
    dst[0] = '\0';
    if (!src) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0u && isspace((unsigned char)src[len - 1u])) len--;
    if (len >= cap) len = cap - 1u;
    if (len > 0u) memcpy(dst, src, len);
    dst[len] = '\0';
}

static bool wv_role_skips_child_text(const char *r) {
    return strcmp(r, "heading") == 0 || strcmp(r, "button") == 0 ||
           strcmp(r, "checkbox") == 0 || strcmp(r, "switch") == 0 ||
           strcmp(r, "radio") == 0 || strcmp(r, "slider") == 0 ||
           strcmp(r, "textbox") == 0 || strcmp(r, "tab") == 0 ||
           strcmp(r, "menuitem") == 0 || strcmp(r, "progressbar") == 0 ||
           strcmp(r, "image") == 0 || strcmp(r, "link") == 0 ||
           strcmp(r, "combobox") == 0 || strcmp(r, "separator") == 0 ||
           strcmp(r, "cell") == 0 || strcmp(r, "tooltip") == 0 ||
           strcmp(r, "alert") == 0;
}

static bool wv_role_is_interactive_or_landmark(const char *r) {
    return strcmp(r, "button") == 0 || strcmp(r, "link") == 0 ||
           strcmp(r, "checkbox") == 0 || strcmp(r, "switch") == 0 ||
           strcmp(r, "radio") == 0 || strcmp(r, "slider") == 0 ||
           strcmp(r, "textbox") == 0 || strcmp(r, "tab") == 0 ||
           strcmp(r, "menuitem") == 0 || strcmp(r, "treeitem") == 0 ||
           strcmp(r, "combobox") == 0 || strcmp(r, "region") == 0 ||
           strcmp(r, "toolbar") == 0 || strcmp(r, "dialog") == 0 ||
           strcmp(r, "heading") == 0 || strcmp(r, "main") == 0 ||
           strcmp(r, "navigation") == 0 || strcmp(r, "banner") == 0 ||
           strcmp(r, "contentinfo") == 0 || strcmp(r, "search") == 0;
}

static bool wv_roles_compatible(const char *native_r, const char *dom_r) {
    if (strcmp(native_r, dom_r) == 0) return true;
    if (strcmp(native_r, "image") == 0 && strcmp(dom_r, "img") == 0) return true;
    if (strcmp(native_r, "alert") == 0 && strcmp(dom_r, "status") == 0) return true;
    if ((strcmp(native_r, "region") == 0 || strcmp(native_r, "toolbar") == 0) &&
        strcmp(dom_r, "group") == 0) return true;
    if (strcmp(native_r, "group") == 0 && strcmp(dom_r, "radiogroup") == 0) return true;
    if ((strcmp(native_r, "tab") == 0 || strcmp(native_r, "menuitem") == 0 ||
         strcmp(native_r, "treeitem") == 0) && strcmp(dom_r, "button") == 0) return true;
    return false;
}

static bool wv_nodes_push(wv_node_list_t *nl, const char *role, const char *label,
                          double x, double y, double w, double h, int vp_w, int vp_h) {
    if (nl->count >= WV_MAX_NODES) return false;
    if (nl->count >= nl->cap) {
        int ncap = nl->cap ? nl->cap * 2 : 64;
        if (ncap > WV_MAX_NODES) ncap = WV_MAX_NODES;
        wv_node_t *nn = (wv_node_t *)realloc(nl->nodes, (size_t)ncap * sizeof(wv_node_t));
        if (!nn) return false;
        nl->nodes = nn;
        nl->cap   = ncap;
    }
    wv_node_t *n = &nl->nodes[nl->count];
    memset(n, 0, sizeof(*n));
    snprintf(n->role, sizeof(n->role), "%s", role);
    wv_trim_copy(label, n->label, sizeof(n->label));
    n->x = x; n->y = y; n->w = w; n->h = h;
    n->interactive_or_landmark = wv_role_is_interactive_or_landmark(n->role);
    n->in_viewport = (w >= 1.0 && h >= 1.0 &&
                      x >= -1.0 && y >= -1.0 &&
                      x + w <= (double)vp_w + 1.5 &&
                      y + h <= (double)vp_h + 1.5);
    /* Count occurrence across matching (role, label) in tree order */
    int occ = 0;
    for (int i = 0; i < nl->count; i++) {
        if (strcmp(nl->nodes[i].role, n->role) == 0 &&
            strcmp(nl->nodes[i].label, n->label) == 0) {
            occ++;
        }
    }
    n->occurrence = occ;
    nl->count++;
    return true;
}

static bool wv_parse_rect4(const char *arr, double out[4]) {
    const char *p = cdp_jws(arr);
    if (!p || *p != '[') return false;
    p = cdp_jws(p + 1);
    for (int i = 0; i < 4; i++) {
        const char *end = NULL;
        if (!cdp_j_read_double(p, &out[i], &end)) return false;
        p = cdp_jws(end);
        if (i < 3) {
            if (*p != ',') return false;
            p = cdp_jws(p + 1);
        }
    }
    return (*p == ']');
}

/* Recursively parse native --dump-tree JSON matching wasm_walk_a11y_node skip_text semantics */
static void wv_parse_native_tree_rec(const char *obj, bool skip_text, int depth,
                                     int vp_w, int vp_h, wv_node_list_t *out) {
    if (!obj || depth > 64) return;
    const char *p = cdp_jws(obj);
    if (*p != '{') return;

    char role[32] = "";
    char label[WV_LABEL_CAP] = "";
    double rect[4] = { 0.0, 0.0, 0.0, 0.0 };
    bool has_in_vp = false;
    bool json_in_vp = true;

    const char *vr = cdp_j_obj_find(p, "role");
    if (vr) (void)cdp_j_read_str(vr, role, sizeof(role), NULL);
    const char *vl = cdp_j_obj_find(p, "label");
    if (vl) (void)cdp_j_read_str(vl, label, sizeof(label), NULL);
    const char *vrc = cdp_j_obj_find(p, "rect");
    if (vrc) (void)wv_parse_rect4(vrc, rect);
    const char *vvp = cdp_j_obj_find(p, "in_viewport");
    if (vvp && cdp_j_read_bool(vvp, &json_in_vp, NULL)) has_in_vp = true;

    if (depth > 0 && (rect[2] <= 0.5 || rect[3] <= 0.5)) return;

    char trimmed[WV_LABEL_CAP];
    wv_trim_copy(label, trimmed, sizeof(trimmed));

    bool next_skip = skip_text;
    if (strcmp(role, "text") == 0) {
        if (!skip_text && trimmed[0]) {
            if (wv_nodes_push(out, role, trimmed, rect[0], rect[1], rect[2], rect[3], vp_w, vp_h) && has_in_vp && !json_in_vp) {
                out->nodes[out->count - 1].in_viewport = false;
            }
        }
        return;
    }

    if (role[0] && strcmp(role, "window") != 0 && strcmp(role, "none") != 0) {
        if (trimmed[0]) {
            if (wv_nodes_push(out, role, trimmed, rect[0], rect[1], rect[2], rect[3], vp_w, vp_h) && has_in_vp && !json_in_vp) {
                out->nodes[out->count - 1].in_viewport = false;
            }
        }
        if (wv_role_skips_child_text(role)) next_skip = true;
    }

    const char *vc = cdp_j_obj_find(p, "children");
    if (vc) {
        const char *cp = cdp_jws(vc);
        if (*cp == '[') {
            cp = cdp_jws(cp + 1);
            while (*cp && *cp != ']') {
                wv_parse_native_tree_rec(cp, next_skip, depth + 1, vp_w, vp_h, out);
                const char *after = cdp_j_skip_val(cp);
                if (!after) break;
                cp = cdp_jws(after);
                if (*cp == ',') cp = cdp_jws(cp + 1);
            }
        }
    }
}

typedef struct {
    double         dpr;
    int            inner_w, inner_h;
    bool           has_canvas;
    int            canvas_w, canvas_h;
    bool           has_igni;
    char           renderer[32];
    int            frame_count;
    int            gpu_busy_deferrals;
    int            gpu_tier;
    int            a11y_count;
    char           loaded_chunks[WV_MAX_CHUNKS][64];
    int            nloaded_chunks;
    wv_node_list_t nodes;
} wv_dom_snap_t;

static void wv_dom_snap_free(wv_dom_snap_t *s) {
    wv_nodes_free(&s->nodes);
}

static __attribute__((noinline)) bool wv_parse_dom_snapshot(const char *json, int vp_w, int vp_h, wv_dom_snap_t *out) {
    memset(out, 0, sizeof(*out));
    wv_nodes_init(&out->nodes);
    if (!json) return false;
    const char *p = cdp_jws(json);
    if (*p != '{') return false;

    const char *v;
    int64_t iv = 0;
    if ((v = cdp_j_obj_find(p, "dpr")) != NULL) (void)cdp_j_read_double(v, &out->dpr, NULL);
    if ((v = cdp_j_obj_find(p, "a11yCount")) != NULL && cdp_j_read_i64(v, &iv, NULL)) out->a11y_count = (int)iv;

    if ((v = cdp_j_obj_find(p, "canvas")) != NULL && *cdp_jws(v) == '{') {
        out->has_canvas = true;
        const char *cw = cdp_j_obj_find(v, "width");
        const char *ch = cdp_j_obj_find(v, "height");
        if (cw && cdp_j_read_i64(cw, &iv, NULL)) out->canvas_w = (int)iv;
        if (ch && cdp_j_read_i64(ch, &iv, NULL)) out->canvas_h = (int)iv;
    }

    if ((v = cdp_j_obj_find(p, "igni")) != NULL && *cdp_jws(v) == '{') {
        out->has_igni = true;
        const char *vr = cdp_j_obj_find(v, "renderer");
        if (vr) (void)cdp_j_read_str(vr, out->renderer, sizeof(out->renderer), NULL);
        const char *vf = cdp_j_obj_find(v, "frameCount");
        if (vf && cdp_j_read_i64(vf, &iv, NULL)) out->frame_count = (int)iv;
        const char *vd = cdp_j_obj_find(v, "gpuBusyDeferrals");
        if (vd && cdp_j_read_i64(vd, &iv, NULL)) out->gpu_busy_deferrals = (int)iv;
        const char *vt = cdp_j_obj_find(v, "gpuTier");
        if (vt && cdp_j_read_i64(vt, &iv, NULL)) out->gpu_tier = (int)iv;
        const char *vc = cdp_j_obj_find(v, "loadedChunks");
        if (vc && *cdp_jws(vc) == '[') {
            const char *cp = cdp_jws(cdp_jws(vc) + 1);
            while (*cp && *cp != ']' && out->nloaded_chunks < WV_MAX_CHUNKS) {
                char cname[64] = "";
                const char *after = NULL;
                if (cdp_j_read_str(cp, cname, sizeof(cname), &after) && cname[0]) {
                    snprintf(out->loaded_chunks[out->nloaded_chunks++], 64u, "%.63s", cname);
                    cp = cdp_jws(after);
                } else {
                    after = cdp_j_skip_val(cp);
                    if (!after) break;
                    cp = cdp_jws(after);
                }
                if (*cp == ',') cp = cdp_jws(cp + 1);
            }
        }
    }

    const char *vnodes = cdp_j_obj_find(p, "nodes");
    if (vnodes && *cdp_jws(vnodes) == '[') {
        const char *np = cdp_jws(cdp_jws(vnodes) + 1);
        while (*np && *np != ']') {
            if (*np == '{') {
                char tag[16] = "", role[32] = "", label[WV_LABEL_CAP] = "";
                double rect[4] = { 0, 0, 0, 0 };
                bool hidden = false;
                const char *vt = cdp_j_obj_find(np, "tag");
                if (vt) (void)cdp_j_read_str(vt, tag, sizeof(tag), NULL);
                const char *vr = cdp_j_obj_find(np, "role");
                if (vr) (void)cdp_j_read_str(vr, role, sizeof(role), NULL);
                const char *vl = cdp_j_obj_find(np, "label");
                if (vl) (void)cdp_j_read_str(vl, label, sizeof(label), NULL);
                const char *vrc = cdp_j_obj_find(np, "rect");
                if (vrc) (void)wv_parse_rect4(vrc, rect);
                const char *vh = cdp_j_obj_find(np, "hidden");
                if (vh) (void)cdp_j_read_bool(vh, &hidden, NULL);

                if (!hidden) {
                    const char *norm_role = role;
                    if (!role[0]) {
                        if (strcmp(tag, "SPAN") == 0) norm_role = "text";
                        else if (strcmp(tag, "BUTTON") == 0) norm_role = "button";
                        else if (strcmp(tag, "A") == 0) norm_role = "link";
                        else if (tag[0] == 'H' && tag[1] >= '1' && tag[1] <= '6' && tag[2] == '\0') norm_role = "heading";
                        else if (strcmp(tag, "MAIN") == 0) norm_role = "main";
                        else if (strcmp(tag, "NAV") == 0) norm_role = "navigation";
                        else if (strcmp(tag, "HEADER") == 0) norm_role = "banner";
                        else if (strcmp(tag, "FOOTER") == 0) norm_role = "contentinfo";
                        else if (strcmp(tag, "SEARCH") == 0) norm_role = "search";
                    } else if (strcmp(role, "img") == 0) norm_role = "image";
                    else if (strcmp(role, "status") == 0) norm_role = "alert";
                    if (norm_role[0]) {
                        (void)wv_nodes_push(&out->nodes, norm_role, label,
                                            rect[0], rect[1], rect[2], rect[3], vp_w, vp_h);
                    }
                }
            }
            const char *after = cdp_j_skip_val(np);
            if (!after) break;
            np = cdp_jws(after);
            if (*np == ',') np = cdp_jws(np + 1);
        }
    }
    return true;
}

static double wv_rect_delta(const wv_node_t *a, const wv_node_t *b) {
    double dx = fabs(a->x - b->x);
    double dy = fabs(a->y - b->y);
    double dw = fabs(a->w - b->w);
    double dh = fabs(a->h - b->h);
    double m = dx > dy ? dx : dy;
    if (dw > m) m = dw;
    if (dh > m) m = dh;
    return m;
}

/*
 * Generic Node Matching across ANY Igni app:
 * Matches all visible-in-viewport named/role-bearing nodes between native `--dump-tree`
 * and browser `#ig-a11y-root` by (compatible role, trimmed label, occurrence).
 * Enforces max_rect_delta <= cfg->max_rect_delta AND zero missing interactive/landmark nodes.
 */
static __attribute__((noinline)) void wv_compare_geometry(const wv_node_list_t *native_nodes,
                                const wv_dom_snap_t *snap,
                                const wv_vp_t *vp,
                                double max_rect_delta_px,
                                wv_geom_res_t *out) {
    memset(out, 0, sizeof(*out));
    snprintf(out->viewport, sizeof(out->viewport), "%s", vp->name);
    out->width       = vp->width;
    out->height      = vp->height;
    out->dpr         = vp->dpr;
    out->browser_dpr = snap->dpr;
    out->canvas_w    = snap->canvas_w;
    out->canvas_h    = snap->canvas_h;
    out->a11y_count  = snap->a11y_count;

    if (snap->a11y_count <= 0 || native_nodes->count <= 0) {
        out->ok = false;
        snprintf(out->error, sizeof(out->error),
                 "empty accessibility tree (native=%d, browser=%d)",
                 native_nodes->count, snap->a11y_count);
        return;
    }

    bool *dom_used = (bool *)calloc((size_t)(snap->nodes.count > 0 ? snap->nodes.count : 1), sizeof(bool));
    int *nat_match = (int *)malloc((size_t)(native_nodes->count > 0 ? native_nodes->count : 1) * sizeof(int));
    if (nat_match) {
        for (int i = 0; i < native_nodes->count; i++) nat_match[i] = -1;
    }
    double worst = 0.0;
    int matched = 0;
    int missing_req = 0;

    /* Pass 1: Match all visible-in-viewport native nodes against browser DOM nodes */
    for (int i = 0; i < native_nodes->count; i++) {
        const wv_node_t *nn = &native_nodes->nodes[i];
        if (!nn->in_viewport || !nn->label[0]) continue;

        /* 1. Exact (role, label, occurrence) match on unused DOM nodes */
        int seen = 0;
        int match_idx = -1;
        for (int j = 0; j < snap->nodes.count; j++) {
            const wv_node_t *dn = &snap->nodes.nodes[j];
            if (strcmp(nn->role, dn->role) != 0) continue;
            if (strcmp(nn->label, dn->label) != 0) continue;
            if (seen == nn->occurrence) {
                if (!dom_used || !dom_used[j]) match_idx = j;
                break;
            }
            seen++;
        }
        /* 2. Fallback for ARIA-normalized compatible roles or reordered duplicates: closest unused match */
        if (match_idx < 0 && dom_used) {
            double best_d = 1e9;
            for (int j = 0; j < snap->nodes.count; j++) {
                if (dom_used[j]) continue;
                const wv_node_t *dn = &snap->nodes.nodes[j];
                if (!wv_roles_compatible(nn->role, dn->role)) continue;
                if (strcmp(nn->label, dn->label) != 0) continue;
                double d = wv_rect_delta(nn, dn);
                if (d < best_d) { best_d = d; match_idx = j; }
            }
        }

        if (match_idx < 0) {
            if (nn->interactive_or_landmark) {
                missing_req++;
                if (!out->first_missing[0]) {
                    snprintf(out->first_missing, sizeof(out->first_missing),
                             "%.31s \"%.140s\"", nn->role, nn->label);
                }
            }
            continue;
        }

        if (dom_used) dom_used[match_idx] = true;
        if (nat_match) nat_match[i] = match_idx;
        matched++;
    }

    /*
     * Pass 2: Detect benign +/-1-line cross-engine prose word-wrap boundaries
     * (FreeType/HarfBuzz vs browser Canvas2D glyph advance crossing a wrap threshold on
     * long multi-line wrapped text paragraphs). Horizontal bounds (x, w), adjusted y,
     * and non-prose/single-line heights remain 100% strictly enforced <= max_rect_delta_px.
     */
    typedef struct {
        int    nat_idx;
        double x, y, w, h, dh;
    } wv_wrap_shift_t;
    wv_wrap_shift_t shifts[16];
    int nshifts = 0;

    if (nat_match) {
        for (int i = 0; i < native_nodes->count && nshifts < 16; i++) {
            int j = nat_match[i];
            if (j < 0) continue;
            const wv_node_t *nn = &native_nodes->nodes[i];
            const wv_node_t *dn = &snap->nodes.nodes[j];
            if (strcmp(nn->role, "text") != 0) continue;
            if (nn->w < 200.0 || nn->h < 40.0 || dn->h < 40.0) continue;
            if (fabs(nn->x - dn->x) > max_rect_delta_px ||
                fabs(nn->w - dn->w) > max_rect_delta_px) continue;

            double prior_y = 0.0;
            for (int s = 0; s < nshifts; s++) {
                if (shifts[s].y + shifts[s].h <= nn->y + 2.0 &&
                    shifts[s].x < nn->x + nn->w && shifts[s].x + shifts[s].w > nn->x) {
                    prior_y += shifts[s].dh;
                }
            }
            if (fabs((nn->y + prior_y) - dn->y) > max_rect_delta_px) continue;

            double dh = dn->h - nn->h;
            double adh = fabs(dh);
            if (adh > max_rect_delta_px && adh >= 12.0 && adh <= 32.0 && (nn->h / adh) >= 2.0) {
                shifts[nshifts].nat_idx = i;
                shifts[nshifts].x  = nn->x;
                shifts[nshifts].y  = nn->y;
                shifts[nshifts].w  = nn->w;
                shifts[nshifts].h  = nn->h;
                shifts[nshifts].dh = dh;
                nshifts++;
            }
        }
    }

    /* Pass 3: Measure worst residual geometry delta across all matched nodes */
    if (nat_match) {
        for (int i = 0; i < native_nodes->count; i++) {
            int j = nat_match[i];
            if (j < 0) continue;
            const wv_node_t *nn = &native_nodes->nodes[i];
            const wv_node_t *dn = &snap->nodes.nodes[j];

            bool is_wrap_src = false;
            double y_shift = 0.0;
            double h_shift = 0.0;
            bool is_container = (strcmp(nn->role, "region") == 0 || strcmp(nn->role, "group") == 0 ||
                                 strcmp(nn->role, "dialog") == 0 || strcmp(nn->role, "tabpanel") == 0);
            for (int s = 0; s < nshifts; s++) {
                if (shifts[s].nat_idx == i) {
                    is_wrap_src = true;
                } else if (shifts[s].y + shifts[s].h <= nn->y + 2.0 &&
                           shifts[s].x < nn->x + nn->w && shifts[s].x + shifts[s].w > nn->x) {
                    y_shift += shifts[s].dh;
                } else if (is_container &&
                           nn->x <= shifts[s].x + 2.0 && nn->x + nn->w >= shifts[s].x + shifts[s].w - 2.0 &&
                           nn->y <= shifts[s].y + 2.0 && nn->y + nn->h >= shifts[s].y + shifts[s].h - 2.0) {
                    h_shift += shifts[s].dh;
                }
            }

            double dx = fabs(nn->x - dn->x);
            double dy = fabs((nn->y + y_shift) - dn->y);
            double dw = fabs(nn->w - dn->w);
            double dh = 0.0;
            if (!is_wrap_src) {
                double dh_raw = fabs(nn->h - dn->h);
                double dh_adj = fabs((nn->h + h_shift) - dn->h);
                dh = (h_shift != 0.0 && dh_adj < dh_raw) ? dh_adj : dh_raw;
            }
            double delta = dx > dy ? dx : dy;
            if (dw > delta) delta = dw;
            if (dh > delta) delta = dh;

            if (delta > worst) {
                worst = delta;
                snprintf(out->worst_node, sizeof(out->worst_node),
                         "%s \"%.80s\" native=[%.1f,%.1f,%.1f,%.1f] browser=[%.1f,%.1f,%.1f,%.1f]",
                         nn->role, nn->label,
                         nn->x, nn->y, nn->w, nn->h,
                         dn->x, dn->y, dn->w, dn->h);
            }
        }
    }
    free(nat_match);
    free(dom_used);

    out->matched_nodes    = matched;
    out->missing_required = missing_req;
    out->max_rect_delta   = worst;
    out->ok = (matched > 0) && (missing_req == 0) && (worst <= max_rect_delta_px);
    if (!out->ok && !out->error[0]) {
        if (matched == 0) {
            snprintf(out->error, sizeof(out->error), "0 visible nodes matched between native and browser");
        } else if (missing_req > 0) {
            snprintf(out->error, sizeof(out->error), "%d missing interactive/landmark node(s), first: %s",
                     missing_req, out->first_missing);
        } else {
            snprintf(out->error, sizeof(out->error), "max_rect_delta=%.2fpx > %.2fpx (%s)",
                     worst, max_rect_delta_px, out->worst_node);
        }
    }
}

/* ==================== Visual Pixel Parity (In-RAM RGB MAE) ==================== */

static double wv_compute_region_mae(const uint8_t *rgba_a, uint32_t wa, uint32_t ha,
                                    const uint8_t *rgba_b, uint32_t wb, uint32_t hb,
                                    double x0, double y0, double x1, double y1) {
    int cx0 = (int)floor(x0);
    int cy0 = (int)floor(y0);
    int cx1 = (int)ceil(x1);
    int cy1 = (int)ceil(y1);
    int mw  = (int)(wa < wb ? wa : wb);
    int mh  = (int)(ha < hb ? ha : hb);
    if (cx0 < 0) cx0 = 0;
    if (cy0 < 0) cy0 = 0;
    if (cx1 > mw) cx1 = mw;
    if (cy1 > mh) cy1 = mh;
    if (cx1 <= cx0 || cy1 <= cy0) return 255.0;

    uint64_t sum = 0u;
    uint64_t cnt = 0u;
    for (int y = cy0; y < cy1; y++) {
        const uint8_t *ra = rgba_a + (size_t)y * (size_t)wa * 4u;
        const uint8_t *rb = rgba_b + (size_t)y * (size_t)wb * 4u;
        for (int x = cx0; x < cx1; x++) {
            const uint8_t *pa = ra + (size_t)x * 4u;
            const uint8_t *pb = rb + (size_t)x * 4u;
            int dr = (int)pa[0] - (int)pb[0]; if (dr < 0) dr = -dr;
            int dg = (int)pa[1] - (int)pb[1]; if (dg < 0) dg = -dg;
            int db = (int)pa[2] - (int)pb[2]; if (db < 0) db = -db;
            sum += (uint64_t)(dr + dg + db);
            cnt += 3u;
        }
    }
    return cnt > 0u ? (double)sum / (double)cnt : 255.0;
}

static bool wv_pick_content_region(const wv_node_list_t *native_nodes, int vp_w, int vp_h,
                                   double out_rect[4], char *out_label, size_t label_cap) {
    /* Prefer largest non-full-viewport visible region/dialog/group (e.g. hero card) */
    double best_area = 0.0;
    int best_idx = -1;
    for (int i = 0; i < native_nodes->count; i++) {
        const wv_node_t *n = &native_nodes->nodes[i];
        if (!n->in_viewport) continue;
        if (strcmp(n->role, "region") != 0 && strcmp(n->role, "dialog") != 0 &&
            strcmp(n->role, "group") != 0) continue;
        bool full_vp = (n->w >= (double)vp_w * 0.98 && n->h >= (double)vp_h * 0.98);
        if (full_vp) continue;
        if (n->w < 80.0 || n->h < 40.0) continue;
        double area = n->w * n->h;
        if (area > best_area) {
            best_area = area;
            best_idx = i;
        }
    }
    if (best_idx >= 0) {
        const wv_node_t *n = &native_nodes->nodes[best_idx];
        out_rect[0] = n->x; out_rect[1] = n->y; out_rect[2] = n->w; out_rect[3] = n->h;
        snprintf(out_label, label_cap, "%.*s", (int)(label_cap > 0u ? label_cap - 1u : 0u), n->label);
        return true;
    }
    /* Fallback: bounding box of visible interactive/text nodes */
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    int cnt = 0;
    for (int i = 0; i < native_nodes->count; i++) {
        const wv_node_t *n = &native_nodes->nodes[i];
        if (!n->in_viewport) continue;
        if (strcmp(n->role, "image") == 0 && n->w >= (double)vp_w * 0.98) continue;
        if (strcmp(n->role, "region") == 0 && n->w >= (double)vp_w * 0.98) continue;
        if (n->x < x0) x0 = n->x;
        if (n->y < y0) y0 = n->y;
        if (n->x + n->w > x1) x1 = n->x + n->w;
        if (n->y + n->h > y1) y1 = n->y + n->h;
        cnt++;
    }
    if (cnt > 0 && x1 > x0 + 10.0 && y1 > y0 + 10.0) {
        out_rect[0] = x0; out_rect[1] = y0; out_rect[2] = x1 - x0; out_rect[3] = y1 - y0;
        snprintf(out_label, label_cap, "visible content bounds");
        return true;
    }
    out_rect[0] = 0.0; out_rect[1] = 0.0; out_rect[2] = (double)vp_w; out_rect[3] = (double)vp_h;
    snprintf(out_label, label_cap, "full viewport");
    return false;
}

/* ==================== Shared DOM Snapshot JS Expression ==================== */

static const char *const k_wv_dom_snapshot_expr =
    "JSON.stringify((() => {"
    "  const root = document.getElementById('ig-a11y-root');"
    "  const nodes = root ? [...root.querySelectorAll('*')].map((el) => {"
    "    const r = el.getBoundingClientRect();"
    "    return {"
    "      tag: el.tagName,"
    "      role: el.getAttribute('role') || '',"
    "      label: el.getAttribute('aria-label') || (el.children.length === 0 ? (el.textContent || '') : ''),"
    "      hidden: Boolean(el.hidden || el.id === 'ig-page-h1'),"
    "      rect: [r.x, r.y, r.width, r.height]"
    "    };"
    "  }) : [];"
    "  const c = document.getElementById('igni-canvas') || document.querySelector('canvas');"
    "  return {"
    "    dpr: window.devicePixelRatio,"
    "    inner: [window.innerWidth, window.innerHeight],"
    "    canvas: c ? { width: c.width, height: c.height } : null,"
    "    igni: window.__igni ? {"
    "      renderer: window.__igni.renderer || '',"
    "      frameCount: window.__igni.frameCount || 0,"
    "      gpuBusyDeferrals: window.__igni.gpuBusyDeferrals || 0,"
    "      gpuTier: window.__igni.gpuTier || 0,"
    "      loadedChunks: Array.isArray(window.__igni.loadedChunks) ? window.__igni.loadedChunks : []"
    "    } : null,"
    "    a11yCount: nodes.length,"
    "    nodes"
    "  };"
    "})())";

/* ==================== Environment & Headless Capability Detection ==================== */

static bool wv_has_display(void) {
    const char *d = getenv("DISPLAY");
    const char *w = getenv("WAYLAND_DISPLAY");
    return (d && d[0]) || (w && w[0]);
}

static bool wv_has_dri_render(void) {
    static const char *const k_nodes[] = {
        "/dev/dri/renderD128", "/dev/dri/renderD129",
        "/dev/dri/renderD130", "/dev/dri/renderD131"
    };
    for (size_t i = 0u; i < sizeof(k_nodes) / sizeof(k_nodes[0]); i++) {
        if (access(k_nodes[i], R_OK | W_OK) == 0) return true;
    }
    return false;
}

static bool wv_use_swiftshader(void) {
    return !wv_has_display() || !wv_has_dri_render();
}

static bool wv_needs_no_sandbox(void) {
    const char *ci = getenv("CI");
    return (ci && ci[0]) || (geteuid() == 0);
}

/* ==================== Route Helpers & Root Lazy-Chunk Barrier ==================== */

static bool wv_route_is_root(const char *route) {
    return !route || !route[0] ||
           strcmp(route, "/") == 0 ||
           strcmp(route, "#") == 0 ||
           strcmp(route, "#/") == 0;
}

static void wv_route_to_hash(const char *route, char *out, size_t cap) {
    if (wv_route_is_root(route)) {
        snprintf(out, cap, "#/");
    } else if (route[0] == '#') {
        snprintf(out, cap, "%s", route);
    } else if (route[0] == '/') {
        snprintf(out, cap, "#%s", route);
    } else {
        snprintf(out, cap, "#/%s", route);
    }
}

typedef struct {
    pthread_mutex_t mu;
    int             wake_pipe[2];
    bool            init_ok;
    bool            active;
    volatile bool   released;
    int             remaining;
    ig_http_srv_t  *http_srv;
    int             root_chunk_hits;
    int             root_http_errors;
    char            first_root_http_err[256];
} wv_root_gate_t;

static void wv_root_gate_init(wv_root_gate_t *g, int participants, ig_http_srv_t *srv) {
    memset(g, 0, sizeof(*g));
    g->http_srv     = srv;
    g->remaining    = participants;
    g->wake_pipe[0] = -1;
    g->wake_pipe[1] = -1;
    if (participants > 0 && pipe(g->wake_pipe) == 0 && pthread_mutex_init(&g->mu, NULL) == 0) {
        (void)fcntl(g->wake_pipe[0], F_SETFD, FD_CLOEXEC);
        (void)fcntl(g->wake_pipe[1], F_SETFD, FD_CLOEXEC);
        g->init_ok = true;
        g->active  = true;
    } else {
        if (g->wake_pipe[0] >= 0) { close(g->wake_pipe[0]); g->wake_pipe[0] = -1; }
        if (g->wake_pipe[1] >= 0) { close(g->wake_pipe[1]); g->wake_pipe[1] = -1; }
        g->released = true;
    }
}

static void wv_root_gate_destroy(wv_root_gate_t *g) {
    if (!g) return;
    if (g->wake_pipe[0] >= 0) { close(g->wake_pipe[0]); g->wake_pipe[0] = -1; }
    if (g->wake_pipe[1] >= 0) { close(g->wake_pipe[1]); g->wake_pipe[1] = -1; }
    if (g->init_ok) {
        pthread_mutex_destroy(&g->mu);
        g->init_ok = false;
        g->active  = false;
    }
}

/*
 * Synchronize all active browser threads right after initial '/' boot (BEFORE any
 * thread navigates to a lazy route) so we can mechanically inspect the loopback
 * HTTP server log and prove '/' fetched 0 lazy chunk .wasm modules!
 */
static void wv_root_gate_finish_root(wv_root_gate_t *g, bool wait_for_others) {
    if (!g || !g->active || !g->init_ok) return;
    pthread_mutex_lock(&g->mu);
    if (g->remaining > 0) g->remaining--;
    if (g->remaining <= 0 && !g->released) {
        if (g->http_srv) {
            int ok200 = 0, cerr = 0;
            ig_http_srv_count_chunk_hits(g->http_srv, 0, &ok200, &cerr);
            g->root_chunk_hits  = ok200 + cerr;
            g->root_http_errors = ig_http_srv_error_count(g->http_srv);
            if (g->root_http_errors > 0) {
                (void)ig_http_srv_first_error(g->http_srv, 0, g->first_root_http_err,
                                              sizeof(g->first_root_http_err));
            }
        }
        g->released = true;
        if (g->wake_pipe[1] >= 0) {
            close(g->wake_pipe[1]);
            g->wake_pipe[1] = -1;
        }
    }
    int rfd = g->wake_pipe[0];
    bool rel = g->released;
    pthread_mutex_unlock(&g->mu);

    while (wait_for_others && !rel && !g_cdp_interrupted && rfd >= 0) {
        struct pollfd pfd = { rfd, POLLIN, 0 };
        (void)poll(&pfd, 1, 100);
        pthread_mutex_lock(&g->mu);
        rel = g->released;
        pthread_mutex_unlock(&g->mu);
    }
}

/* ==================== Native Reference Capture (Overlapped Worker) ==================== */

typedef struct {
    const wv_config_t *cfg;
    wv_node_list_t     trees[WV_MAX_VPS];
    bool               tree_ok[WV_MAX_VPS];
    wv_node_list_t     route_trees[WV_MAX_ROUTES];
    bool               route_tree_ok[WV_MAX_ROUTES];
    uint8_t           *native_rgba;
    uint32_t           native_w;
    uint32_t           native_h;
    bool               png_ok;
    char               error[256];
} wv_native_ref_t;

static bool wv_exec_capture(char *const argv[], int timeout_ms, char **out_buf, size_t *out_len) {
    if (out_buf) *out_buf = NULL;
    if (out_len) *out_len = 0u;
    int pfd[2];
    if (pipe(pfd) != 0) return false;
    (void)fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
    (void)fcntl(pfd[0], F_SETFL, O_NONBLOCK);

    pid_t parent_pid = getpid();
    pid_t pid = fork();
    if (pid < 0) { close(pfd[0]); close(pfd[1]); return false; }
    if (pid == 0) {
        (void)setpgid(0, 0);
#ifdef __linux__
        (void)prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent_pid) _exit(1);
#endif
        int dn = open("/dev/null", O_WRONLY);
        (void)dup2(pfd[1], STDOUT_FILENO);
        if (dn >= 0) { (void)dup2(dn, STDERR_FILENO); close(dn); }
        close(pfd[0]); close(pfd[1]);
        execvp(argv[0], argv);
        _exit(127);
    }
    close(pfd[1]);
    cdp_buf_t b;
    cdp_buf_init(&b);
    double deadline = cdp_now_ms() + (double)(timeout_ms > 0 ? timeout_ms : 20000);
    bool timed_out = false;

    for (;;) {
        if (g_cdp_interrupted) { timed_out = true; break; }
        double rem = deadline - cdp_now_ms();
        if (rem <= 0.0) { timed_out = true; break; }
        struct pollfd pf = { pfd[0], POLLIN, 0 };
        int pr = poll(&pf, 1, (int)rem + 1);
        if (pr < 0) {
            if (errno == EINTR && !g_cdp_interrupted) continue;
            timed_out = true;
            break;
        }
        if (pr == 0) { timed_out = true; break; }

        if (pf.revents & POLLIN) {
            bool eof = false;
            for (;;) {
                char tmp[4096];
                ssize_t n = read(pfd[0], tmp, sizeof(tmp));
                if (n > 0) {
                    if (!cdp_buf_append(&b, tmp, (size_t)n)) { eof = true; break; }
                } else if (n == 0) {
                    eof = true;
                    break;
                } else {
                    if (errno == EINTR) continue;
                    break; /* EAGAIN */
                }
            }
            if (eof) break;
        }
        if (pf.revents & (POLLHUP | POLLERR)) break;
    }
    close(pfd[0]);
    if (timed_out) {
        (void)kill(-pid, SIGKILL);
        (void)kill(pid, SIGKILL);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) break;
    }
    bool ok = !timed_out && WIFEXITED(st) && WEXITSTATUS(st) == 0;
    if (ok && out_buf) {
        if (!b.data) b.data = (char *)calloc(1u, 1u);
        *out_buf = b.data;
        if (out_len) *out_len = b.len;
    } else {
        cdp_buf_free(&b);
    }
    return ok;
}

typedef enum {
    WV_NAT_VP_TREE = 0,
    WV_NAT_PNG,
    WV_NAT_ROUTE_TREE
} wv_nat_job_kind_t;

typedef struct {
    wv_nat_job_kind_t kind;
    int               idx;
} wv_nat_job_t;

typedef struct {
    const wv_config_t *cfg;
    wv_native_ref_t   *ref;
    wv_nat_job_t       jobs[WV_MAX_VPS + WV_MAX_ROUTES + 2];
    int                njobs;
    int                next_job;
    pthread_mutex_t    mu;
} wv_nat_pool_t;

static int wv_route_vp_idx(const wv_config_t *cfg) {
    return (cfg->browser_mode == WV_BROWSER_ZEN) ? cfg->zen_vp_idx : cfg->png_vp_idx;
}

static void wv_native_run_job(const wv_config_t *cfg, wv_native_ref_t *ref, const wv_nat_job_t *j) {
    int exec_to = wv_use_swiftshader() ? 30000 : 20000;
    if (j->kind == WV_NAT_VP_TREE || j->kind == WV_NAT_ROUTE_TREE) {
        const wv_vp_t *vp = (j->kind == WV_NAT_VP_TREE)
                          ? &cfg->vps[j->idx]
                          : &cfg->vps[wv_route_vp_idx(cfg)];
        const char *route = (j->kind == WV_NAT_VP_TREE)
                          ? (cfg->settled_hash[0] ? cfg->settled_hash : NULL)
                          : cfg->routes[j->idx];
        wv_node_list_t *dst_tree = (j->kind == WV_NAT_VP_TREE)
                                 ? &ref->trees[j->idx]
                                 : &ref->route_trees[j->idx];
        bool *dst_ok = (j->kind == WV_NAT_VP_TREE)
                     ? &ref->tree_ok[j->idx]
                     : &ref->route_tree_ok[j->idx];

        char sz[32], dpis[32];
        snprintf(sz, sizeof(sz), "%dx%d", vp->width, vp->height);
        snprintf(dpis, sizeof(dpis), "%.3f", vp->dpr);

        char *av[16];
        int k = 0;
        av[k++] = (char *)cfg->bin_path;
        av[k++] = "--size";          av[k++] = sz;
        av[k++] = "--dpi";           av[k++] = dpis;
        av[k++] = "--font-size";     av[k++] = "15";
        av[k++] = "--reduced-motion";
        if (route && route[0]) {
            av[k++] = "--route";     av[k++] = (char *)route;
        }
        av[k++] = "--dump-tree";
        av[k] = NULL;

        char *json = NULL;
        size_t jlen = 0u;
        if (wv_exec_capture(av, exec_to, &json, &jlen) && json && jlen > 2u) {
            const char *brace = strchr(json, '{');
            if (brace) {
                wv_parse_native_tree_rec(brace, false, 0, vp->width, vp->height, dst_tree);
                *dst_ok = (dst_tree->count > 0);
            }
        }
        free(json);
    } else {
        const wv_vp_t *vp = &cfg->vps[cfg->png_vp_idx];
        char sz[32], dpis[32], png_path[128];
        snprintf(sz, sizeof(sz), "%dx%d", vp->width, vp->height);
        snprintf(dpis, sizeof(dpis), "%.3f", vp->dpr);
        snprintf(png_path, sizeof(png_path), "/tmp/ig_wv_nat_%d_%d.png", (int)getpid(), cfg->png_vp_idx);
        unlink(png_path);

        char *av[18];
        int k = 0;
        av[k++] = (char *)cfg->bin_path;
        av[k++] = "--size";          av[k++] = sz;
        av[k++] = "--dpi";           av[k++] = dpis;
        av[k++] = "--font-size";     av[k++] = "15";
        av[k++] = "--reduced-motion";
        if (cfg->settled_hash[0]) {
            av[k++] = "--route";     av[k++] = (char *)cfg->settled_hash;
        }
        /* Keep native GPU tier locked to browser software tier when headless SwiftShader is active
         * so frosted backdrop blur / MSAA optical parity compares apples-to-apples on CI & headless hosts. */
        if (wv_use_swiftshader()) {
            av[k++] = "--gpu-tier";  av[k++] = "software";
        }
        av[k++] = "--render-png";    av[k++] = png_path;
        av[k] = NULL;

        char *out = NULL;
        if (wv_exec_capture(av, exec_to, &out, NULL)) {
            ref->png_ok = ig_minipng_read_rgba(png_path, &ref->native_w, &ref->native_h, &ref->native_rgba);
        }
        free(out);
        unlink(png_path);
    }
}

static void *wv_native_pool_worker(void *arg) {
    wv_nat_pool_t *pool = (wv_nat_pool_t *)arg;
    for (;;) {
        if (g_cdp_interrupted) break;
        pthread_mutex_lock(&pool->mu);
        int ji = pool->next_job;
        if (ji < pool->njobs) pool->next_job++;
        pthread_mutex_unlock(&pool->mu);
        if (ji >= pool->njobs) break;
        wv_native_run_job(pool->cfg, pool->ref, &pool->jobs[ji]);
    }
    return NULL;
}

static void *wv_native_ref_thread(void *arg) {
    wv_native_ref_t *ref = (wv_native_ref_t *)arg;
    const wv_config_t *cfg = ref->cfg;

    wv_nat_pool_t pool;
    memset(&pool, 0, sizeof(pool));
    pool.cfg = cfg;
    pool.ref = ref;
    for (int i = 0; i < cfg->nvps; i++) {
        pool.jobs[pool.njobs].kind = WV_NAT_VP_TREE;
        pool.jobs[pool.njobs].idx  = i;
        pool.njobs++;
    }
    pool.jobs[pool.njobs].kind = WV_NAT_PNG;
    pool.jobs[pool.njobs].idx  = -1;
    pool.njobs++;
    for (int r = 0; r < cfg->nroutes; r++) {
        /* Root route reuses baseline png_vp_idx tree when no custom settled_hash overrides it */
        if (wv_route_is_root(cfg->routes[r]) && !cfg->settled_hash[0]) continue;
        pool.jobs[pool.njobs].kind = WV_NAT_ROUTE_TREE;
        pool.jobs[pool.njobs].idx  = r;
        pool.njobs++;
    }

    int nworkers = pool.njobs < 6 ? pool.njobs : 6;
    if (nworkers < 1) nworkers = 1;
    pthread_mutex_init(&pool.mu, NULL);
    pthread_t ths[6];
    int started = 0;
    for (int i = 0; i < nworkers; i++) {
        if (pthread_create(&ths[started], NULL, wv_native_pool_worker, &pool) == 0) {
            started++;
        } else {
            wv_native_pool_worker(&pool);
        }
    }
    for (int i = 0; i < started; i++) (void)pthread_join(ths[i], NULL);
    pthread_mutex_destroy(&pool.mu);
    return NULL;
}

/* ==================== Runtime Log Helper ==================== */

static void wv_rt_push_err(wv_runtime_res_t *rt, const char *prefix, const char *msg) {
    if (rt->error_count < WV_MAX_LOGS) {
        snprintf(rt->errors[rt->error_count], sizeof(rt->errors[0]), "[%.31s] %.180s",
                 prefix ? prefix : "", msg ? msg : "");
    }
    rt->error_count++;
}

static void wv_rt_push_warn(wv_runtime_res_t *rt, const char *prefix, const char *msg) {
    if (rt->warning_count < WV_MAX_LOGS) {
        snprintf(rt->warnings[rt->warning_count], sizeof(rt->warnings[0]), "[%.31s] %.180s",
                 prefix ? prefix : "", msg ? msg : "");
    }
    rt->warning_count++;
}

static void wv_cdp_handle_log_event(const char *msg, const char *method,
                                    const char *tab_name, wv_runtime_res_t *rt) {
    const char *params = cdp_j_obj_find(msg, "params");
    if (!params) return;

    if (strcmp(method, "Runtime.exceptionThrown") == 0) {
        const char *det = cdp_j_obj_find(params, "exceptionDetails");
        char txt[192] = "uncaught exception";
        if (det) {
            const char *ex = cdp_j_obj_find(det, "exception");
            const char *desc = ex ? cdp_j_obj_find(ex, "description") : NULL;
            if (!desc) desc = cdp_j_obj_find(det, "text");
            if (desc) (void)cdp_j_read_str(desc, txt, sizeof(txt), NULL);
        }
        wv_rt_push_err(rt, tab_name, txt);
    } else if (strcmp(method, "Runtime.consoleAPICalled") == 0) {
        const char *vt = cdp_j_obj_find(params, "type");
        char ctype[32] = "";
        if (vt) (void)cdp_j_read_str(vt, ctype, sizeof(ctype), NULL);
        bool is_err  = (strcmp(ctype, "error") == 0 || strcmp(ctype, "assert") == 0);
        bool is_warn = (strcmp(ctype, "warning") == 0);
        if (!is_err && !is_warn) return;

        cdp_buf_t line;
        cdp_buf_init(&line);
        (void)cdp_buf_append_cstr(&line, is_err ? "console.error: " : "console.warn: ");
        const char *args = cdp_j_obj_find(params, "args");
        if (args && *cdp_jws(args) == '[') {
            const char *ap = cdp_jws(cdp_jws(args) + 1);
            int idx = 0;
            while (*ap && *ap != ']' && line.len < 190u) {
                if (idx++ > 0) (void)cdp_buf_append_char(&line, ' ');
                const char *vv = cdp_j_obj_find(ap, "value");
                const char *vd = cdp_j_obj_find(ap, "description");
                char piece[160] = "";
                if (vv && *cdp_jws(vv) == '"') (void)cdp_j_read_str(vv, piece, sizeof(piece), NULL);
                else if (vd && *cdp_jws(vd) == '"') (void)cdp_j_read_str(vd, piece, sizeof(piece), NULL);
                else if (vv) {
                    const char *e = cdp_j_skip_val(vv);
                    if (e && e > vv) {
                        size_t l = (size_t)(e - vv);
                        if (l >= sizeof(piece)) l = sizeof(piece) - 1u;
                        memcpy(piece, vv, l);
                        piece[l] = '\0';
                    }
                }
                if (piece[0]) (void)cdp_buf_append_cstr(&line, piece);
                const char *after = cdp_j_skip_val(ap);
                if (!after) break;
                ap = cdp_jws(after);
                if (*ap == ',') ap = cdp_jws(ap + 1);
            }
        }
        if (is_err) wv_rt_push_err(rt, tab_name, line.data ? line.data : "console.error");
        else        wv_rt_push_warn(rt, tab_name, line.data ? line.data : "console.warn");
        cdp_buf_free(&line);
    } else if (strcmp(method, "Log.entryAdded") == 0) {
        const char *ent = cdp_j_obj_find(params, "entry");
        if (!ent) return;
        char lvl[32] = "", src[32] = "", txt[160] = "";
        const char *vl = cdp_j_obj_find(ent, "level");
        const char *vs = cdp_j_obj_find(ent, "source");
        const char *vx = cdp_j_obj_find(ent, "text");
        if (vl) (void)cdp_j_read_str(vl, lvl, sizeof(lvl), NULL);
        if (vs) (void)cdp_j_read_str(vs, src, sizeof(src), NULL);
        if (vx) (void)cdp_j_read_str(vx, txt, sizeof(txt), NULL);
        char full[210];
        snprintf(full, sizeof(full), "log.%s: %.160s", src[0] ? src : "browser", txt);
        if (strcmp(lvl, "error") == 0) {
            wv_rt_push_err(rt, tab_name, full);
        } else if (strcmp(lvl, "warning") == 0) {
            /* Ignore Chromium ANGLE/SwiftShader informational ReadPixels performance hint */
            if (strstr(txt, "GPU stall due to ReadPixels") == NULL) {
                wv_rt_push_warn(rt, tab_name, full);
            }
        }
    }
}

/* ==================== CDP JSON-RPC Request Builders ==================== */

static bool wv_cdp_send_cmd(ig_ws_t *ws, int id, const char *session_id,
                            const char *method, const char *params_json) {
    cdp_buf_t b;
    cdp_buf_init(&b);
    char hdr[128];
    snprintf(hdr, sizeof(hdr), "{\"id\":%d,", id);
    bool ok = cdp_buf_append_cstr(&b, hdr);
    if (ok && session_id && session_id[0]) {
        ok = cdp_buf_append_cstr(&b, "\"sessionId\":") &&
             cdp_buf_append_json_str(&b, session_id) &&
             cdp_buf_append_char(&b, ',');
    }
    if (ok) {
        ok = cdp_buf_append_cstr(&b, "\"method\":") &&
             cdp_buf_append_json_str(&b, method) &&
             cdp_buf_append_cstr(&b, ",\"params\":") &&
             cdp_buf_append_cstr(&b, (params_json && params_json[0]) ? params_json : "{}") &&
             cdp_buf_append_char(&b, '}');
    }
    if (ok) ok = ig_ws_send_text(ws, b.data, b.len);
    cdp_buf_free(&b);
    return ok;
}

static bool wv_cdp_send_eval(ig_ws_t *ws, int id, const char *session_id,
                             const char *expr, bool await_promise) {
    cdp_buf_t p;
    cdp_buf_init(&p);
    bool ok = cdp_buf_append_cstr(&p, "{\"returnByValue\":true,\"awaitPromise\":") &&
              cdp_buf_append_cstr(&p, await_promise ? "true" : "false") &&
              cdp_buf_append_cstr(&p, ",\"expression\":") &&
              cdp_buf_append_json_str(&p, expr) &&
              cdp_buf_append_char(&p, '}');
    if (ok) ok = wv_cdp_send_cmd(ws, id, session_id, "Runtime.evaluate", p.data);
    cdp_buf_free(&p);
    return ok;
}

/* ==================== Multiplexed Single-Browser Chromium WebGL2 Suite ==================== */

typedef enum {
    TAB_INIT = 0,
    TAB_WAIT_BOOT,
    TAB_WAIT_SETTLED,
    TAB_WAIT_RAF,
    TAB_WAIT_PNG,
    TAB_WAIT_SNAP,
    TAB_DONE
} wv_tab_state_t;

typedef struct {
    char           name[64];
    char           active_label[64];
    int            vp_idx; /* -1 for zoom-out tab */
    int            width;
    int            height;
    double         dpr;
    bool           mobile;
    bool           capture_png;
    char           target_id[96];
    char           session_id[96];
    wv_tab_state_t state;
    int            pending_id;
    double         next_probe_ms;
    int            boot_fc;
    wv_dom_snap_t  snap;
    bool           has_snap;
    uint8_t       *png_rgba;
    uint32_t       png_w, png_h;
    bool           has_png;
    bool           failed;
    char           error[256];
} wv_cdp_tab_t;

typedef struct {
    const wv_config_t *cfg;
    uint16_t           http_port;
    ig_http_srv_t     *http_srv;
    wv_root_gate_t    *root_gate;
    wv_cdp_tab_t       tabs[WV_MAX_VPS + 1];
    int                ntabs;
    wv_dom_snap_t      route_snaps[WV_MAX_ROUTES];
    bool               route_has_snap[WV_MAX_ROUTES];
    wv_route_res_t     route_meta[WV_MAX_ROUTES];
    wv_runtime_res_t   rt;
    bool               launch_ok;
    char               error[256];
} wv_chr_gl2_ctx_t;

static __attribute__((noinline)) bool wv_cdp_wait_for_id(ig_ws_t *ws, ig_browser_proc_t *bp, int want_id,
                               int timeout_ms, char **out_msg,
                               wv_cdp_tab_t *tabs, int ntabs, wv_runtime_res_t *rt) {
    if (out_msg) *out_msg = NULL;
    double deadline = cdp_now_ms() + (double)timeout_ms;
    for (;;) {
        if (g_cdp_interrupted) return false;
        ig_browser_drain_stderr(bp);
        double rem = deadline - cdp_now_ms();
        if (rem <= 0.0) return false;
        char *msg = NULL;
        size_t mlen = 0u;
        if (!ig_ws_recv_text(ws, &msg, &mlen, (int)rem + 1)) return false;

        const char *vsid = cdp_j_obj_find(msg, "sessionId");
        char sid[96] = "";
        if (vsid) (void)cdp_j_read_str(vsid, sid, sizeof(sid), NULL);
        const char *tname = "chromium";
        for (int t = 0; t < ntabs; t++) {
            if (sid[0] && strcmp(tabs[t].session_id, sid) == 0) {
                tname = tabs[t].active_label[0] ? tabs[t].active_label : tabs[t].name;
                break;
            }
        }

        const char *vid = cdp_j_obj_find(msg, "id");
        int64_t mid = -1;
        if (vid && cdp_j_read_i64(vid, &mid, NULL)) {
            /* Surface protocol-level CDP errors even on pipelined setup commands */
            const char *verr = cdp_j_obj_find(msg, "error");
            if (verr && rt) {
                const char *vemsg = cdp_j_obj_find(verr, "message");
                char emsg[180] = "CDP command error";
                if (vemsg) (void)cdp_j_read_str(vemsg, emsg, sizeof(emsg), NULL);
                wv_rt_push_err(rt, tname, emsg);
            }
            if ((int)mid == want_id) {
                if (out_msg) *out_msg = msg;
                else free(msg);
                return true;
            }
            free(msg);
            continue;
        }
        const char *vm = cdp_j_obj_find(msg, "method");
        if (vm && rt) {
            char method[64] = "";
            (void)cdp_j_read_str(vm, method, sizeof(method), NULL);
            wv_cdp_handle_log_event(msg, method, tname, rt);
        }
        free(msg);
    }
}

static bool wv_extract_eval_str(const char *msg, char **out_str) {
    *out_str = NULL;
    const char *res = cdp_j_obj_find(msg, "result");
    if (!res) return false;
    const char *inner = cdp_j_obj_find(res, "result");
    if (!inner) return false;
    const char *val = cdp_j_obj_find(inner, "value");
    if (!val || *cdp_jws(val) != '"') return false;
    return cdp_j_read_str_alloc(val, out_str, NULL, NULL);
}

static void wv_build_set_hash_expr(const char *hash, cdp_buf_t *out) {
    cdp_buf_init(out);
    (void)cdp_buf_append_cstr(out,
        "(() => {"
        "  const fc = window.__igni ? (window.__igni.frameCount || 0) : 0;"
        "  if (window.__igni && window.__igni.setHash) window.__igni.setHash(");
    (void)cdp_buf_append_json_str(out, hash);
    (void)cdp_buf_append_cstr(out, "); else window.location.hash = ");
    (void)cdp_buf_append_json_str(out, hash);
    (void)cdp_buf_append_cstr(out, "; return String(fc); })()");
}

static void wv_build_route_settle_expr(int fc_before, char *out, size_t cap) {
    snprintf(out, cap,
        "JSON.stringify((()=>{const r=document.getElementById('ig-a11y-root');"
        "if(!r||!window.__igni)return{settled:false};"
        "const fc=window.__igni.frameCount||0;if(fc<=%d)return{settled:false};"
        "const e=r.querySelectorAll('*');if(!e.length)return{settled:false};"
        "let l=false,c=false;"
        "for(let i=0;i<e.length;i++){const x=e[i],a=x.getAttribute('aria-label')||'',"
        "t=x.children.length? '' : (x.textContent||'');"
        "if(a==='Loading route module'||a==='Loading route'||t==='Loading route chunk...'||t==='Loading view...'){l=true;break;}"
        "if(t.indexOf('Compiling in WASM')!==-1)c=true;}"
        "return{settled:(!l&&!c)};})())",
        fc_before);
}

static __attribute__((noinline)) bool wv_cdp_nav_route_settle(ig_ws_t *ws, ig_browser_proc_t *bp, int *next_id,
                                    const char *session_id, const char *route,
                                    int settle_to_ms, int eval_to_ms, int raf_to_ms,
                                    wv_cdp_tab_t *tabs, int ntabs, const char *log_label,
                                    wv_runtime_res_t *rt) {
    char hash[200];
    wv_route_to_hash(route, hash, sizeof(hash));

    cdp_buf_t hcmd;
    wv_build_set_hash_expr(hash, &hcmd);
    int hid = (*next_id)++;
    (void)wv_cdp_send_eval(ws, hid, session_id, hcmd.data, false);
    cdp_buf_free(&hcmd);

    int fc_before = 0;
    char *resp = NULL;
    if (wv_cdp_wait_for_id(ws, bp, hid, eval_to_ms, &resp, tabs, ntabs, rt)) {
        char *fcs = NULL;
        if (wv_extract_eval_str(resp, &fcs) && fcs) {
            fc_before = atoi(fcs);
        }
        free(fcs);
        free(resp);
    }

    char expr[960];
    wv_build_route_settle_expr(fc_before, expr, sizeof(expr));
    double deadline = cdp_now_ms() + (double)settle_to_ms;
    bool settled = false;
    while (cdp_now_ms() < deadline && !g_cdp_interrupted) {
        int eid = (*next_id)++;
        (void)wv_cdp_send_eval(ws, eid, session_id, expr, false);
        if (!wv_cdp_wait_for_id(ws, bp, eid, eval_to_ms, &resp, tabs, ntabs, rt)) {
            continue;
        }
        char *val = NULL;
        if (wv_extract_eval_str(resp, &val) && val) {
            const char *vs = cdp_j_obj_find(val, "settled");
            if (vs) (void)cdp_j_read_bool(vs, &settled, NULL);
        }
        free(val);
        free(resp);
        if (settled) break;

        struct pollfd pfd = { ws->fd, POLLIN, 0 };
        if (poll(&pfd, 1, 15) > 0) {
            char *ev = NULL; size_t el = 0u;
            if (ig_ws_recv_text(ws, &ev, &el, 5) && ev) {
                const char *vm = cdp_j_obj_find(ev, "method");
                if (vm && rt) {
                    char m[64] = "";
                    (void)cdp_j_read_str(vm, m, sizeof(m), NULL);
                    wv_cdp_handle_log_event(ev, m, log_label ? log_label : "chromium", rt);
                }
                free(ev);
            }
        }
    }

    if (settled) {
        int rid = (*next_id)++;
        (void)wv_cdp_send_eval(ws, rid, session_id,
            "new Promise((r)=>requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok'))))", true);
        if (wv_cdp_wait_for_id(ws, bp, rid, raf_to_ms, &resp, tabs, ntabs, rt)) {
            free(resp);
        }
    }
    return settled;
}

static void wv_record_new_chunks(const wv_dom_snap_t *snap,
                                 char seen[][64], int *nseen,
                                 wv_route_res_t *rmeta) {
    if (!snap || !seen || !nseen || !rmeta) return;
    for (int i = 0; i < snap->nloaded_chunks; i++) {
        const char *c = snap->loaded_chunks[i];
        bool found = false;
        for (int j = 0; j < *nseen; j++) {
            if (strcmp(seen[j], c) == 0) { found = true; break; }
        }
        if (!found) {
            if (*nseen < WV_MAX_CHUNKS) {
                snprintf(seen[(*nseen)++], 64u, "%.63s", c);
            }
            if (rmeta->nchunks_added < 8) {
                snprintf(rmeta->chunks_added[rmeta->nchunks_added++], 64u, "%.63s", c);
            }
        }
    }
}

static void *wv_chromium_webgl2_thread(void *arg) {
    wv_chr_gl2_ctx_t *ctx = (wv_chr_gl2_ctx_t *)arg;
    const wv_config_t *cfg = ctx->cfg;
    snprintf(ctx->rt.browser, sizeof(ctx->rt.browser), "chromium-webgl2");
    snprintf(ctx->rt.renderer, sizeof(ctx->rt.renderer), "WebGL2");

    char chr_bin[512];
    if (!ig_cdp_find_chromium(chr_bin, sizeof(chr_bin))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.ok = false;
        snprintf(ctx->error, sizeof(ctx->error), "Chromium binary not found (install chromium or google-chrome)");
        return NULL;
    }
    ctx->rt.available = true;

    char prof_dir[256];
    if (!ig_cdp_mktemp_dir("ig_wv_chr", prof_dir, sizeof(prof_dir))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        snprintf(ctx->error, sizeof(ctx->error), "mkdtemp failed for Chromium profile");
        return NULL;
    }
    char udir_arg[300];
    snprintf(udir_arg, sizeof(udir_arg), "--user-data-dir=%s", prof_dir);

    bool sw_gl = wv_use_swiftshader();
    bool no_sb = wv_needs_no_sandbox();
    int  boot_to = sw_gl ? 30000 : 8000;
    int  raf_to  = sw_gl ? 25000 : 4000;
    int  png_to  = sw_gl ? 25000 : 5000;
    int  eval_to = sw_gl ? 20000 : 4000;
    int  route_to = sw_gl ? 25000 : 8000;

    char *argv[24];
    int ac = 0;
    argv[ac++] = chr_bin;
    argv[ac++] = "--headless=new";
    argv[ac++] = "--remote-debugging-port=0";
    argv[ac++] = udir_arg;
    argv[ac++] = "--no-first-run";
    argv[ac++] = "--no-default-browser-check";
    argv[ac++] = "--disable-background-timer-throttling";
    argv[ac++] = "--disable-renderer-backgrounding";
    argv[ac++] = "--disable-backgrounding-occluded-windows";
    argv[ac++] = "--mute-audio";
    if (no_sb) argv[ac++] = "--no-sandbox";
    argv[ac++] = "--use-gl=angle";
    if (sw_gl) {
        argv[ac++] = "--use-angle=swiftshader-webgl";
        argv[ac++] = "--enable-unsafe-swiftshader";
    } else {
        argv[ac++] = "--use-angle=gl";
    }
    argv[ac++] = "about:blank";
    argv[ac]   = NULL;

    ig_browser_proc_t bp;
    char ready_line[512] = "";
    if (!ig_browser_launch(&bp, argv, prof_dir, "DevTools listening on ws://",
                            sw_gl ? 15000 : 10000, ready_line, sizeof(ready_line),
                            ctx->error, sizeof(ctx->error))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        return NULL;
    }

    const char *ws_url = strstr(ready_line, "ws://");
    uint16_t ws_port = 0u;
    char ws_path[256] = "";
    if (!ws_url || !cdp_parse_ws_url(ws_url, &ws_port, ws_path, sizeof(ws_path))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        snprintf(ctx->error, sizeof(ctx->error), "failed to parse CDP WebSocket URL: %.180s", ready_line);
        ig_browser_stop(&bp);
        return NULL;
    }

    ig_ws_t ws;
    if (!ig_ws_connect(&ws, ws_port, ws_path, 6000)) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        snprintf(ctx->error, sizeof(ctx->error), "CDP WebSocket handshake failed on port %u", (unsigned)ws_port);
        ig_browser_stop(&bp);
        return NULL;
    }
    ctx->launch_ok = true;

    /* Prepare tab descriptors: all configured viewports + optional zoom-out tab */
    ctx->ntabs = 0;
    for (int i = 0; i < cfg->nvps; i++) {
        wv_cdp_tab_t *t = &ctx->tabs[ctx->ntabs++];
        memset(t, 0, sizeof(*t));
        snprintf(t->name, sizeof(t->name), "%s", cfg->vps[i].name);
        t->vp_idx      = i;
        t->width       = cfg->vps[i].width;
        t->height      = cfg->vps[i].height;
        t->dpr         = cfg->vps[i].dpr;
        t->mobile      = cfg->vps[i].mobile;
        t->capture_png = cfg->vps[i].capture_png;
    }
    if (cfg->check_zoom_out) {
        wv_cdp_tab_t *t = &ctx->tabs[ctx->ntabs++];
        memset(t, 0, sizeof(*t));
        snprintf(t->name, sizeof(t->name), "zoom_out");
        t->vp_idx      = -1;
        t->width       = WV_ZOOM_W;
        t->height      = WV_ZOOM_H;
        t->dpr         = WV_ZOOM_DPR;
        t->mobile      = false;
        t->capture_png = false;
    }

    /* When --routes is active, run the png_vp_idx desktop tab LAST so we reuse it warm
     * for the multi-route sweep with 0 redundant cold boots and 1 active GPU canvas! */
    int order[WV_MAX_VPS + 1];
    int norder = 0;
    int route_tab_idx = -1;
    if (cfg->nroutes > 0) {
        for (int i = 0; i < ctx->ntabs; i++) {
            if (ctx->tabs[i].vp_idx == cfg->png_vp_idx) route_tab_idx = i;
            else order[norder++] = i;
        }
        if (route_tab_idx >= 0) order[norder++] = route_tab_idx;
    } else {
        for (int i = 0; i < ctx->ntabs; i++) order[norder++] = i;
    }

    int next_id = 1;
    bool gate_done = false;

    /*
     * Run each tab sequentially over the ONE warm Chromium process + ONE flattened WebSocket
     * (`Target.createTarget` -> `Target.attachToTarget(flatten:true)` -> ... -> `Target.closeTarget`).
     * Keeping 1 active GPU canvas at a time prevents artificial cross-tab GPU fence contention
     * (`gpuBusyDeferrals`) on heavy 3D shaders while staying faster than parallel Zen/WebGPU boot!
     */
    for (int oi = 0; oi < norder; oi++) {
        int i = order[oi];
        wv_cdp_tab_t *t = &ctx->tabs[i];
        int cid = next_id++;
        (void)wv_cdp_send_cmd(&ws, cid, NULL, "Target.createTarget", "{\"url\":\"about:blank\"}");
        char *resp = NULL;
        if (!wv_cdp_wait_for_id(&ws, &bp, cid, 5000, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
            t->failed = true;
            t->state  = TAB_DONE;
            snprintf(t->error, sizeof(t->error), "Target.createTarget timeout");
            continue;
        }
        const char *res = cdp_j_obj_find(resp, "result");
        const char *tid = res ? cdp_j_obj_find(res, "targetId") : NULL;
        if (tid) (void)cdp_j_read_str(tid, t->target_id, sizeof(t->target_id), NULL);
        free(resp);

        if (!t->target_id[0]) {
            t->failed = true;
            t->state  = TAB_DONE;
            snprintf(t->error, sizeof(t->error), "missing targetId");
            continue;
        }

        char ap[192];
        snprintf(ap, sizeof(ap), "{\"targetId\":\"%s\",\"flatten\":true}", t->target_id);
        int aid = next_id++;
        (void)wv_cdp_send_cmd(&ws, aid, NULL, "Target.attachToTarget", ap);
        if (!wv_cdp_wait_for_id(&ws, &bp, aid, 5000, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
            t->failed = true;
            t->state  = TAB_DONE;
            snprintf(t->error, sizeof(t->error), "Target.attachToTarget timeout");
            goto close_tab;
        }
        res = cdp_j_obj_find(resp, "result");
        const char *sid = res ? cdp_j_obj_find(res, "sessionId") : NULL;
        if (sid) (void)cdp_j_read_str(sid, t->session_id, sizeof(t->session_id), NULL);
        free(resp);

        if (!t->session_id[0]) {
            t->failed = true;
            t->state  = TAB_DONE;
            snprintf(t->error, sizeof(t->error), "missing sessionId");
            goto close_tab;
        }

        /* Pipeline enable + device metrics + reduced motion + navigate */
        (void)wv_cdp_send_cmd(&ws, next_id++, t->session_id, "Page.enable", "{}");
        (void)wv_cdp_send_cmd(&ws, next_id++, t->session_id, "Runtime.enable", "{}");
        (void)wv_cdp_send_cmd(&ws, next_id++, t->session_id, "Log.enable", "{}");

        char metrics[256];
        snprintf(metrics, sizeof(metrics),
                 "{\"width\":%d,\"height\":%d,\"deviceScaleFactor\":%.4f,\"mobile\":%s}",
                 t->width, t->height, t->dpr, t->mobile ? "true" : "false");
        (void)wv_cdp_send_cmd(&ws, next_id++, t->session_id, "Emulation.setDeviceMetricsOverride", metrics);
        (void)wv_cdp_send_cmd(&ws, next_id++, t->session_id, "Emulation.setEmulatedMedia",
                              "{\"features\":[{\"name\":\"prefers-reduced-motion\",\"value\":\"reduce\"},"
                              "{\"name\":\"prefers-color-scheme\",\"value\":\"dark\"}]}");

        char nav[256];
        snprintf(nav, sizeof(nav), "{\"url\":\"http://127.0.0.1:%u/?renderer=webgl2\"}",
                 (unsigned)ctx->http_port);
        int nav_id = next_id++;
        (void)wv_cdp_send_cmd(&ws, nav_id, t->session_id, "Page.navigate", nav);
        if (wv_cdp_wait_for_id(&ws, &bp, nav_id, 5000, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
            free(resp);
        }

        /* Event-driven boot wait */
        double deadline = cdp_now_ms() + (double)boot_to;
        bool booted = false;
        while (cdp_now_ms() < deadline && !g_cdp_interrupted) {
            char expr[320];
            if (t->vp_idx < 0) {
                snprintf(expr, sizeof(expr),
                         "JSON.stringify({done:Boolean(window.__igni && window.__igni.frameCount>=1"
                         " && (document.getElementById('igni-canvas')||document.querySelector('canvas'))?.width>0)})");
            } else {
                snprintf(expr, sizeof(expr),
                         "JSON.stringify({done:Boolean(window.__igni && window.__igni.frameCount>=1%s)})",
                         !cfg->settled_hash[0]
                             ? " && document.querySelectorAll('#ig-a11y-root *').length>0"
                             : "");
            }
            int eid = next_id++;
            (void)wv_cdp_send_eval(&ws, eid, t->session_id, expr, false);
            if (!wv_cdp_wait_for_id(&ws, &bp, eid, eval_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                continue;
            }
            char *val = NULL;
            if (wv_extract_eval_str(resp, &val) && val) {
                const char *vd = cdp_j_obj_find(val, "done");
                if (vd) (void)cdp_j_read_bool(vd, &booted, NULL);
            }
            free(val);
            free(resp);
            if (booted) break;
            struct pollfd pfd = { ws.fd, POLLIN, 0 };
            if (poll(&pfd, 1, 20) > 0) {
                char *ev = NULL; size_t el = 0u;
                if (ig_ws_recv_text(&ws, &ev, &el, 5) && ev) {
                    const char *vm = cdp_j_obj_find(ev, "method");
                    if (vm) {
                        char m[64] = "";
                        (void)cdp_j_read_str(vm, m, sizeof(m), NULL);
                        wv_cdp_handle_log_event(ev, m, t->name, &ctx->rt);
                    }
                    free(ev);
                }
            }
        }

        if (!booted) {
            t->failed = true;
            t->state  = TAB_DONE;
            snprintf(t->error, sizeof(t->error), "WASM boot timeout");
            goto close_tab;
        }

        /* Apply settled hash if requested and wait 2 rAFs for settled frame + a11y mirror */
        if (t->vp_idx >= 0 && cfg->settled_hash[0]) {
            cdp_buf_t hcmd;
            cdp_buf_init(&hcmd);
            (void)cdp_buf_append_cstr(&hcmd, "window.__igni && window.__igni.setHash(");
            (void)cdp_buf_append_json_str(&hcmd, cfg->settled_hash);
            (void)cdp_buf_append_char(&hcmd, ')');
            int hid = next_id++;
            (void)wv_cdp_send_eval(&ws, hid, t->session_id, hcmd.data, false);
            cdp_buf_free(&hcmd);
            if (wv_cdp_wait_for_id(&ws, &bp, hid, eval_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                free(resp);
            }
            int rid = next_id++;
            (void)wv_cdp_send_eval(&ws, rid, t->session_id,
                "new Promise((r)=>{const t0=performance.now();"
                "const w=()=>{if(!(window.__igni&&window.__igni.pendingShaders)||performance.now()-t0>3500){"
                "requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok')));}else{requestAnimationFrame(w);}};"
                "requestAnimationFrame(w);})", true);
            if (wv_cdp_wait_for_id(&ws, &bp, rid, raf_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                free(resp);
            }
        } else if (t->capture_png) {
            int rid = next_id++;
            (void)wv_cdp_send_eval(&ws, rid, t->session_id,
                "new Promise((r)=>{const t0=performance.now();"
                "const w=()=>{if(!(window.__igni&&window.__igni.pendingShaders)||performance.now()-t0>3500){"
                "requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok')));}else{requestAnimationFrame(w);}};"
                "requestAnimationFrame(w);})", true);
            if (wv_cdp_wait_for_id(&ws, &bp, rid, raf_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                free(resp);
            }
        }

        /* Visual PNG capture (decoded purely in RAM via ig_minipng_read_rgba_mem) */
        if (t->capture_png) {
            int pid = next_id++;
            (void)wv_cdp_send_cmd(&ws, pid, t->session_id, "Page.captureScreenshot", "{\"format\":\"png\"}");
            if (wv_cdp_wait_for_id(&ws, &bp, pid, png_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                const char *pres = cdp_j_obj_find(resp, "result");
                const char *vdata = pres ? cdp_j_obj_find(pres, "data") : NULL;
                char *b64 = NULL;
                size_t b64_len = 0u;
                if (vdata && cdp_j_read_str_alloc(vdata, &b64, &b64_len, NULL) && b64) {
                    uint8_t *png_bytes = NULL;
                    size_t png_len = 0u;
                    if (cdp_b64_decode(b64, b64_len, &png_bytes, &png_len)) {
                        t->has_png = ig_minipng_read_rgba_mem(png_bytes, png_len,
                                                               &t->png_w, &t->png_h, &t->png_rgba);
                        free(png_bytes);
                    }
                    free(b64);
                }
                free(resp);
            }
        }

        /* DOM + telemetry snapshot */
        {
            int sid_eval = next_id++;
            (void)wv_cdp_send_eval(&ws, sid_eval, t->session_id, k_wv_dom_snapshot_expr, false);
            if (wv_cdp_wait_for_id(&ws, &bp, sid_eval, eval_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                char *snap_s = NULL;
                if (wv_extract_eval_str(resp, &snap_s) && snap_s) {
                    t->has_snap = wv_parse_dom_snapshot(snap_s, t->width, t->height, &t->snap);
                    if (t->has_snap && t->snap.has_igni) {
                        ctx->rt.frame_count        += t->snap.frame_count;
                        ctx->rt.gpu_busy_deferrals += t->snap.gpu_busy_deferrals;
                    }
                } else {
                    t->failed = true;
                    snprintf(t->error, sizeof(t->error), "failed to evaluate DOM snapshot");
                }
                free(snap_s);
                free(resp);
            } else {
                t->failed = true;
                snprintf(t->error, sizeof(t->error), "DOM snapshot timeout");
            }
        }
        t->state = TAB_DONE;

        /* Reuse this warm desktop tab for the multi-route lazy-chunk sweep (0 extra cold boots!) */
        if (cfg->nroutes > 0 && i == route_tab_idx && !t->failed && t->session_id[0]) {
            wv_root_gate_finish_root(ctx->root_gate, true);
            gate_done = true;

            int last_tab_fc  = t->has_snap ? t->snap.frame_count : 0;
            int last_tab_def = t->has_snap ? t->snap.gpu_busy_deferrals : 0;
            char seen_chunks[WV_MAX_CHUNKS][64];
            int  nseen_chunks = 0;
            if (t->has_snap) {
                for (int c = 0; c < t->snap.nloaded_chunks && nseen_chunks < WV_MAX_CHUNKS; c++) {
                    snprintf(seen_chunks[nseen_chunks++], 64u, "%.63s", t->snap.loaded_chunks[c]);
                }
            }

            for (int r = 0; r < cfg->nroutes && !g_cdp_interrupted; r++) {
                wv_route_res_t *rm = &ctx->route_meta[r];
                memset(rm, 0, sizeof(*rm));
                snprintf(rm->route, sizeof(rm->route), "%s", cfg->routes[r]);
                snprintf(t->active_label, sizeof(t->active_label), "webgl2:%.52s", cfg->routes[r]);

                double t_r0 = cdp_now_ms();
                int err_before  = ctx->rt.error_count;
                int warn_before = ctx->rt.warning_count;
                int http_before = ig_http_srv_error_count(ctx->http_srv);

                bool settled = wv_cdp_nav_route_settle(&ws, &bp, &next_id, t->session_id,
                                                       cfg->routes[r], route_to, eval_to, raf_to,
                                                       ctx->tabs, ctx->ntabs, t->active_label, &ctx->rt);
                rm->settled = settled;

                if (settled) {
                    int sid_eval = next_id++;
                    (void)wv_cdp_send_eval(&ws, sid_eval, t->session_id, k_wv_dom_snapshot_expr, false);
                    if (wv_cdp_wait_for_id(&ws, &bp, sid_eval, eval_to, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                        char *snap_s = NULL;
                        if (wv_extract_eval_str(resp, &snap_s) && snap_s) {
                            ctx->route_has_snap[r] = wv_parse_dom_snapshot(
                                snap_s, t->width, t->height, &ctx->route_snaps[r]);
                            if (ctx->route_has_snap[r] && ctx->route_snaps[r].has_igni) {
                                int dfc = ctx->route_snaps[r].frame_count - last_tab_fc;
                                int ddf = ctx->route_snaps[r].gpu_busy_deferrals - last_tab_def;
                                if (dfc > 0) ctx->rt.frame_count += dfc;
                                if (ddf > 0) ctx->rt.gpu_busy_deferrals += ddf;
                                last_tab_fc  = ctx->route_snaps[r].frame_count;
                                last_tab_def = ctx->route_snaps[r].gpu_busy_deferrals;
                                wv_record_new_chunks(&ctx->route_snaps[r], seen_chunks, &nseen_chunks, rm);
                            }
                        } else {
                            snprintf(rm->error, sizeof(rm->error), "failed to evaluate DOM snapshot");
                        }
                        free(snap_s);
                        free(resp);
                    } else {
                        snprintf(rm->error, sizeof(rm->error), "DOM snapshot timeout");
                    }
                } else {
                    snprintf(rm->error, sizeof(rm->error), "route settle timeout");
                }

                rm->console_errors = ctx->rt.error_count - err_before;
                rm->warnings       = ctx->rt.warning_count - warn_before;
                rm->http_errors    = ig_http_srv_error_count(ctx->http_srv) - http_before;
                rm->elapsed_ms     = cdp_now_ms() - t_r0;
                ctx->rt.routes_checked++;
            }
            t->active_label[0] = '\0';
        }

    close_tab:
        if (t->target_id[0]) {
            char cp[160];
            snprintf(cp, sizeof(cp), "{\"targetId\":\"%s\"}", t->target_id);
            int clid = next_id++;
            (void)wv_cdp_send_cmd(&ws, clid, NULL, "Target.closeTarget", cp);
            if (wv_cdp_wait_for_id(&ws, &bp, clid, 2000, &resp, ctx->tabs, ctx->ntabs, &ctx->rt)) {
                free(resp);
            }
        }
    }

    if (!gate_done) wv_root_gate_finish_root(ctx->root_gate, false);

    ig_ws_close(&ws);
    ig_browser_stop(&bp);

    int denom = ctx->rt.frame_count + ctx->rt.gpu_busy_deferrals;
    ctx->rt.deferral_ratio = (denom > 0) ? ((double)ctx->rt.gpu_busy_deferrals / (double)denom) : 0.0;
    ctx->rt.ok = (ctx->rt.error_count == 0) && (ctx->rt.warning_count == 0) &&
                 (ctx->rt.frame_count > 0) && (ctx->rt.deferral_ratio < WV_MAX_DEFERRAL_PCT);
    return NULL;
}

/* ==================== Optional Chromium WebGPU Probe Thread ==================== */

typedef struct {
    const wv_config_t *cfg;
    uint16_t           http_port;
    wv_root_gate_t    *root_gate;
    wv_runtime_res_t   rt;
} wv_chr_wgpu_ctx_t;

static void *wv_chromium_webgpu_thread(void *arg) {
    wv_chr_wgpu_ctx_t *ctx = (wv_chr_wgpu_ctx_t *)arg;
    const wv_config_t *cfg = ctx->cfg;
    snprintf(ctx->rt.browser, sizeof(ctx->rt.browser), "chromium-webgpu");
    bool gate_done = false;

    char chr_bin[512];
    if (!ig_cdp_find_chromium(chr_bin, sizeof(chr_bin))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.skipped   = !cfg->require_webgpu;
        ctx->rt.ok        = !cfg->require_webgpu;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "Chromium binary not found");
        return NULL;
    }

    char prof_dir[256];
    if (!ig_cdp_mktemp_dir("ig_wv_wgpu", prof_dir, sizeof(prof_dir))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.skipped = !cfg->require_webgpu;
        ctx->rt.ok      = !cfg->require_webgpu;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "mkdtemp failed");
        return NULL;
    }
    char udir_arg[300];
    snprintf(udir_arg, sizeof(udir_arg), "--user-data-dir=%s", prof_dir);

    bool sw_gl = wv_use_swiftshader();
    bool no_sb = wv_needs_no_sandbox();
    char *argv[24];
    int ac = 0;
    argv[ac++] = chr_bin;
    argv[ac++] = "--headless=new";
    argv[ac++] = "--remote-debugging-port=0";
    argv[ac++] = udir_arg;
    argv[ac++] = "--no-first-run";
    argv[ac++] = "--no-default-browser-check";
    argv[ac++] = "--disable-background-timer-throttling";
    argv[ac++] = "--disable-renderer-backgrounding";
    argv[ac++] = "--disable-backgrounding-occluded-windows";
    argv[ac++] = "--mute-audio";
    if (no_sb) argv[ac++] = "--no-sandbox";
    argv[ac++] = "--enable-unsafe-webgpu";
    argv[ac++] = "--use-vulkan=swiftshader";
    argv[ac++] = "--enable-features=Vulkan";
    argv[ac++] = "--use-gl=angle";
    argv[ac++] = "--use-angle=swiftshader-webgl";
    argv[ac++] = "--enable-unsafe-swiftshader";
    argv[ac++] = "about:blank";
    argv[ac]   = NULL;

    ig_browser_proc_t bp;
    char ready_line[512] = "", lerr[256] = "";
    if (!ig_browser_launch(&bp, argv, prof_dir, "DevTools listening on ws://",
                            sw_gl ? 15000 : 8000, ready_line, sizeof(ready_line), lerr, sizeof(lerr))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.skipped   = !cfg->require_webgpu;
        ctx->rt.ok        = !cfg->require_webgpu;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "%.180s", lerr);
        return NULL;
    }

    const char *ws_url = strstr(ready_line, "ws://");
    uint16_t ws_port = 0u;
    char ws_path[256] = "";
    ig_ws_t ws;
    if (!ws_url || !cdp_parse_ws_url(ws_url, &ws_port, ws_path, sizeof(ws_path)) ||
        !ig_ws_connect(&ws, ws_port, ws_path, 5000)) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ig_browser_stop(&bp);
        ctx->rt.skipped = !cfg->require_webgpu;
        ctx->rt.ok      = !cfg->require_webgpu;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "WebGPU CDP connect failed");
        return NULL;
    }

    int next_id = 1;
    char tid[96] = "", sid[96] = "";
    char *resp = NULL;

    int cid = next_id++;
    (void)wv_cdp_send_cmd(&ws, cid, NULL, "Target.createTarget", "{\"url\":\"about:blank\"}");
    if (wv_cdp_wait_for_id(&ws, &bp, cid, 4000, &resp, NULL, 0, &ctx->rt)) {
        const char *res = cdp_j_obj_find(resp, "result");
        const char *vt = res ? cdp_j_obj_find(res, "targetId") : NULL;
        if (vt) (void)cdp_j_read_str(vt, tid, sizeof(tid), NULL);
        free(resp);
    }
    if (tid[0]) {
        char ap[192];
        snprintf(ap, sizeof(ap), "{\"targetId\":\"%s\",\"flatten\":true}", tid);
        int aid = next_id++;
        (void)wv_cdp_send_cmd(&ws, aid, NULL, "Target.attachToTarget", ap);
        if (wv_cdp_wait_for_id(&ws, &bp, aid, 4000, &resp, NULL, 0, &ctx->rt)) {
            const char *res = cdp_j_obj_find(resp, "result");
            const char *vs = res ? cdp_j_obj_find(res, "sessionId") : NULL;
            if (vs) (void)cdp_j_read_str(vs, sid, sizeof(sid), NULL);
            free(resp);
        }
    }

    if (sid[0]) {
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Page.enable", "{}");
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Runtime.enable", "{}");
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Log.enable", "{}");
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Emulation.setDeviceMetricsOverride",
                              "{\"width\":1280,\"height\":720,\"deviceScaleFactor\":1.0,\"mobile\":false}");
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Emulation.setEmulatedMedia",
                              "{\"features\":[{\"name\":\"prefers-reduced-motion\",\"value\":\"reduce\"},"
                              "{\"name\":\"prefers-color-scheme\",\"value\":\"dark\"}]}");
        char nav[256];
        snprintf(nav, sizeof(nav), "{\"url\":\"http://127.0.0.1:%u/?renderer=webgpu\"}",
                 (unsigned)ctx->http_port);
        (void)wv_cdp_send_cmd(&ws, next_id++, sid, "Page.navigate", nav);

        double deadline = cdp_now_ms() + (sw_gl ? 14000.0 : 7000.0);
        bool booted = false;
        while (cdp_now_ms() < deadline && !g_cdp_interrupted) {
            int eid = next_id++;
            (void)wv_cdp_send_eval(&ws, eid, sid,
                "JSON.stringify({done:Boolean(window.__igni && window.__igni.frameCount>=1),"
                "r:window.__igni?(window.__igni.renderer||''):''})", false);
            if (!wv_cdp_wait_for_id(&ws, &bp, eid, 1500, &resp, NULL, 0, &ctx->rt)) continue;
            char *val = NULL;
            if (wv_extract_eval_str(resp, &val) && val) {
                const char *vd = cdp_j_obj_find(val, "done");
                if (vd) (void)cdp_j_read_bool(vd, &booted, NULL);
                const char *vr = cdp_j_obj_find(val, "r");
                if (vr) (void)cdp_j_read_str(vr, ctx->rt.renderer, sizeof(ctx->rt.renderer), NULL);
            }
            free(val);
            free(resp);
            if (booted) break;
            struct pollfd pfd = { ws.fd, POLLIN, 0 };
            if (poll(&pfd, 1, 45) > 0) {
                char *ev = NULL; size_t el = 0u;
                if (ig_ws_recv_text(&ws, &ev, &el, 5) && ev) {
                    const char *vm = cdp_j_obj_find(ev, "method");
                    if (vm) {
                        char m[64] = "";
                        (void)cdp_j_read_str(vm, m, sizeof(m), NULL);
                        wv_cdp_handle_log_event(ev, m, "webgpu", &ctx->rt);
                    }
                    free(ev);
                }
            }
        }

        /* Allow async device.onuncapturederror / WGSL compile errors to flush before judging */
        {
            int rid = next_id++;
            (void)wv_cdp_send_eval(&ws, rid, sid,
                "new Promise((r)=>requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok'))))", true);
            if (wv_cdp_wait_for_id(&ws, &bp, rid, 3000, &resp, NULL, 0, &ctx->rt)) {
                free(resp);
            }
        }

        if (booted && strcmp(ctx->rt.renderer, "WebGPU") == 0) {
            int sid_eval = next_id++;
            (void)wv_cdp_send_eval(&ws, sid_eval, sid, k_wv_dom_snapshot_expr, false);
            if (wv_cdp_wait_for_id(&ws, &bp, sid_eval, 3000, &resp, NULL, 0, &ctx->rt)) {
                char *val = NULL;
                if (wv_extract_eval_str(resp, &val) && val) {
                    wv_dom_snap_t sn;
                    if (wv_parse_dom_snapshot(val, 1280, 720, &sn)) {
                        ctx->rt.available          = true;
                        ctx->rt.frame_count        = sn.frame_count;
                        ctx->rt.gpu_busy_deferrals = sn.gpu_busy_deferrals;
                        snprintf(ctx->rt.renderer, sizeof(ctx->rt.renderer), "%s", sn.renderer);
                    }
                    wv_dom_snap_free(&sn);
                }
                free(val);
                free(resp);
            }

            /* Reuse the SAME warm WebGPU tab to sweep all --routes (checks WGSL shaders + lazy chunks) */
            bool routes_settled_ok = true;
            if (cfg->nroutes > 0) {
                wv_root_gate_finish_root(ctx->root_gate, true);
                gate_done = true;

                wv_cdp_tab_t wtab;
                memset(&wtab, 0, sizeof(wtab));
                snprintf(wtab.session_id, sizeof(wtab.session_id), "%s", sid);
                snprintf(wtab.name, sizeof(wtab.name), "webgpu");
                int r_to = sw_gl ? 20000 : 8000;
                int e_to = sw_gl ? 12000 : 4000;
                int f_to = sw_gl ? 15000 : 4000;

                for (int r = 0; r < cfg->nroutes && !g_cdp_interrupted; r++) {
                    snprintf(wtab.active_label, sizeof(wtab.active_label), "webgpu:%.52s", cfg->routes[r]);
                    bool ok_r = wv_cdp_nav_route_settle(&ws, &bp, &next_id, sid, cfg->routes[r],
                                                        r_to, e_to, f_to,
                                                        &wtab, 1, wtab.active_label, &ctx->rt);
                    if (!ok_r) {
                        routes_settled_ok = false;
                        wv_rt_push_err(&ctx->rt, wtab.active_label, "WebGPU route settle timeout");
                    }
                    ctx->rt.routes_checked++;
                }

                int fin_eval = next_id++;
                (void)wv_cdp_send_eval(&ws, fin_eval, sid, k_wv_dom_snapshot_expr, false);
                if (wv_cdp_wait_for_id(&ws, &bp, fin_eval, 3000, &resp, &wtab, 1, &ctx->rt)) {
                    char *val = NULL;
                    if (wv_extract_eval_str(resp, &val) && val) {
                        wv_dom_snap_t sn;
                        if (wv_parse_dom_snapshot(val, 1280, 720, &sn) && sn.has_igni) {
                            ctx->rt.frame_count        = sn.frame_count;
                            ctx->rt.gpu_busy_deferrals = sn.gpu_busy_deferrals;
                        }
                        wv_dom_snap_free(&sn);
                    }
                    free(val);
                    free(resp);
                }
            }

            int denom = ctx->rt.frame_count + ctx->rt.gpu_busy_deferrals;
            ctx->rt.deferral_ratio = denom > 0 ? (double)ctx->rt.gpu_busy_deferrals / (double)denom : 0.0;
            ctx->rt.ok = (strcmp(ctx->rt.renderer, "WebGPU") == 0) &&
                         (ctx->rt.frame_count >= 1) &&
                         (ctx->rt.error_count == 0) &&
                         (ctx->rt.warning_count == 0) &&
                         (ctx->rt.deferral_ratio < WV_MAX_DEFERRAL_PCT) &&
                         routes_settled_ok;
        } else {
            /* Probe whether a WebGPU adapter was genuinely present so broken WGSL / fallback NEVER silently skips! */
            bool has_adapter = false;
            {
                int aid = next_id++;
                (void)wv_cdp_send_eval(&ws, aid, sid,
                    "(async()=>{try{return (navigator.gpu && await navigator.gpu.requestAdapter())?'yes':'no';}catch{return 'no';}})()",
                    true);
                if (wv_cdp_wait_for_id(&ws, &bp, aid, 2500, &resp, NULL, 0, &ctx->rt)) {
                    char *av = NULL;
                    if (wv_extract_eval_str(resp, &av) && av && strcmp(av, "yes") == 0) {
                        has_adapter = true;
                    }
                    free(av);
                    free(resp);
                }
            }
            if (ctx->rt.error_count > 0 || ctx->rt.warning_count > 0 || has_adapter) {
                ctx->rt.available = true;
                ctx->rt.skipped   = false;
                ctx->rt.ok        = false;
                snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason),
                         "WebGPU failed (adapter=%s, renderer=%s, errors=%d, warnings=%d)",
                         has_adapter ? "yes" : "no",
                         ctx->rt.renderer[0] ? ctx->rt.renderer : "none",
                         ctx->rt.error_count, ctx->rt.warning_count);
            } else {
                ctx->rt.available = false;
                ctx->rt.skipped   = !cfg->require_webgpu;
                ctx->rt.ok        = !cfg->require_webgpu;
                snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason),
                         "No WebGPU adapter in headless Chromium (renderer=%s)",
                         ctx->rt.renderer[0] ? ctx->rt.renderer : "none");
            }
        }
    } else {
        ctx->rt.skipped = !cfg->require_webgpu;
        ctx->rt.ok      = !cfg->require_webgpu;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "WebGPU target attach failed");
    }

    if (!gate_done) wv_root_gate_finish_root(ctx->root_gate, false);

    ig_ws_close(&ws);
    ig_browser_stop(&bp);
    return NULL;
}

/* ==================== Optional Zen / Firefox WebDriver BiDi Thread ==================== */

typedef struct {
    const wv_config_t *cfg;
    uint16_t           http_port;
    ig_http_srv_t     *http_srv;
    wv_root_gate_t    *root_gate;
    bool               capture_routes;
    wv_dom_snap_t      snap;
    bool               has_snap;
    wv_dom_snap_t      route_snaps[WV_MAX_ROUTES];
    bool               route_has_snap[WV_MAX_ROUTES];
    wv_route_res_t     route_meta[WV_MAX_ROUTES];
    bool               routes_settled_ok;
    wv_runtime_res_t   rt;
} wv_zen_ctx_t;

static bool wv_bidi_send_wait(ig_ws_t *ws, ig_browser_proc_t *bp, int id,
                              const char *method, const char *params_json,
                              int timeout_ms, char **out_msg, wv_runtime_res_t *rt) {
    if (out_msg) *out_msg = NULL;
    cdp_buf_t b;
    cdp_buf_init(&b);
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "{\"id\":%d,\"method\":", id);
    bool ok = cdp_buf_append_cstr(&b, hdr) &&
              cdp_buf_append_json_str(&b, method) &&
              cdp_buf_append_cstr(&b, ",\"params\":") &&
              cdp_buf_append_cstr(&b, (params_json && params_json[0]) ? params_json : "{}") &&
              cdp_buf_append_char(&b, '}');
    if (ok) ok = ig_ws_send_text(ws, b.data, b.len);
    cdp_buf_free(&b);
    if (!ok) return false;

    double deadline = cdp_now_ms() + (double)timeout_ms;
    for (;;) {
        ig_browser_drain_stderr(bp);
        double rem = deadline - cdp_now_ms();
        if (rem <= 0.0) return false;
        char *msg = NULL;
        size_t mlen = 0u;
        if (!ig_ws_recv_text(ws, &msg, &mlen, (int)rem + 1)) return false;

        const char *vid = cdp_j_obj_find(msg, "id");
        int64_t mid = -1;
        if (vid && cdp_j_read_i64(vid, &mid, NULL) && (int)mid == id) {
            if (out_msg) *out_msg = msg;
            else free(msg);
            return true;
        }
        const char *vtype = cdp_j_obj_find(msg, "type");
        const char *vmeth = cdp_j_obj_find(msg, "method");
        if (vtype && vmeth) {
            char tstr[32] = "", mstr[64] = "";
            (void)cdp_j_read_str(vtype, tstr, sizeof(tstr), NULL);
            (void)cdp_j_read_str(vmeth, mstr, sizeof(mstr), NULL);
            if (strcmp(tstr, "event") == 0 && strcmp(mstr, "log.entryAdded") == 0) {
                const char *params = cdp_j_obj_find(msg, "params");
                if (params) {
                    char lvl[32] = "", ltype[32] = "", txt[180] = "";
                    const char *vl = cdp_j_obj_find(params, "level");
                    const char *lt = cdp_j_obj_find(params, "type");
                    const char *tx = cdp_j_obj_find(params, "text");
                    if (vl) (void)cdp_j_read_str(vl, lvl, sizeof(lvl), NULL);
                    if (lt) (void)cdp_j_read_str(lt, ltype, sizeof(ltype), NULL);
                    if (tx) (void)cdp_j_read_str(tx, txt, sizeof(txt), NULL);
                    char full[216];
                    snprintf(full, sizeof(full), "%s: %.170s", ltype[0] ? ltype : "log", txt);
                    if (strcmp(lvl, "error") == 0) wv_rt_push_err(rt, "zen", full);
                    else if (strcmp(lvl, "warn") == 0 || strcmp(lvl, "warning") == 0) wv_rt_push_warn(rt, "zen", full);
                }
            }
        }
        free(msg);
    }
}

static bool wv_bidi_eval_str(ig_ws_t *ws, ig_browser_proc_t *bp, int *next_id,
                             const char *bctx, const char *expr, bool await_promise,
                             int timeout_ms, char **out_str, wv_runtime_res_t *rt) {
    *out_str = NULL;
    cdp_buf_t p;
    cdp_buf_init(&p);
    bool ok = cdp_buf_append_cstr(&p, "{\"target\":{\"context\":") &&
              cdp_buf_append_json_str(&p, bctx) &&
              cdp_buf_append_cstr(&p, "},\"awaitPromise\":") &&
              cdp_buf_append_cstr(&p, await_promise ? "true" : "false") &&
              cdp_buf_append_cstr(&p, ",\"expression\":") &&
              cdp_buf_append_json_str(&p, expr) &&
              cdp_buf_append_char(&p, '}');
    char *resp = NULL;
    if (ok) ok = wv_bidi_send_wait(ws, bp, (*next_id)++, "script.evaluate", p.data, timeout_ms, &resp, rt);
    cdp_buf_free(&p);
    if (!ok || !resp) { free(resp); return false; }

    const char *r1 = cdp_j_obj_find(resp, "result");
    const char *r2 = r1 ? cdp_j_obj_find(r1, "result") : NULL;
    const char *vv = r2 ? cdp_j_obj_find(r2, "value") : NULL;
    bool got = (vv && *cdp_jws(vv) == '"' && cdp_j_read_str_alloc(vv, out_str, NULL, NULL));
    free(resp);
    return got;
}

static bool wv_bidi_nav_route_settle(ig_ws_t *ws, ig_browser_proc_t *bp, int *next_id,
                                     const char *bctx, const char *route,
                                     int settle_to_ms, wv_runtime_res_t *rt) {
    char hash[200];
    wv_route_to_hash(route, hash, sizeof(hash));

    cdp_buf_t hcmd;
    wv_build_set_hash_expr(hash, &hcmd);
    char *fcs = NULL;
    int fc_before = 0;
    if (wv_bidi_eval_str(ws, bp, next_id, bctx, hcmd.data, false, 3000, &fcs, rt) && fcs) {
        fc_before = atoi(fcs);
    }
    free(fcs);
    cdp_buf_free(&hcmd);

    char expr[960];
    wv_build_route_settle_expr(fc_before, expr, sizeof(expr));
    double deadline = cdp_now_ms() + (double)settle_to_ms;
    bool settled = false;
    while (cdp_now_ms() < deadline && !g_cdp_interrupted) {
        char *val = NULL;
        if (wv_bidi_eval_str(ws, bp, next_id, bctx, expr, false, 2000, &val, rt) && val) {
            const char *vs = cdp_j_obj_find(val, "settled");
            if (vs) (void)cdp_j_read_bool(vs, &settled, NULL);
        }
        free(val);
        if (settled) break;
        struct pollfd pfd = { ws->fd, POLLIN, 0 };
        (void)poll(&pfd, 1, 20);
    }

    if (settled) {
        char *rval = NULL;
        (void)wv_bidi_eval_str(ws, bp, next_id, bctx,
            "new Promise((r)=>requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok'))))",
            true, 4000, &rval, rt);
        free(rval);
    }
    return settled;
}

static void *wv_zen_bidi_thread(void *arg) {
    wv_zen_ctx_t *ctx = (wv_zen_ctx_t *)arg;
    const wv_config_t *cfg = ctx->cfg;
    snprintf(ctx->rt.browser, sizeof(ctx->rt.browser), "zen-browser");
    ctx->routes_settled_ok = true;
    bool gate_done = false;

    char gecko_bin[512];
    if (!ig_cdp_find_gecko(gecko_bin, sizeof(gecko_bin))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.skipped   = !cfg->require_zen;
        ctx->rt.ok        = !cfg->require_zen;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "zen-browser/firefox not installed");
        return NULL;
    }
    if (!wv_has_display() && !cfg->require_zen) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.skipped   = true;
        ctx->rt.ok        = true;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason),
                 "headless environment without DISPLAY/WAYLAND_DISPLAY (Gecko requires display for WebGL2)");
        return NULL;
    }

    const wv_vp_t *zvp = &cfg->vps[cfg->zen_vp_idx];
    uint16_t bidi_port = 0u;
    if (!ig_cdp_pick_free_port(&bidi_port)) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.skipped = !cfg->require_zen;
        ctx->rt.ok      = !cfg->require_zen;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "failed to reserve BiDi port");
        return NULL;
    }

    char prof_dir[256];
    if (!ig_cdp_mktemp_dir("ig_wv_zen", prof_dir, sizeof(prof_dir))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.skipped = !cfg->require_zen;
        ctx->rt.ok      = !cfg->require_zen;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "mkdtemp failed for Zen profile");
        return NULL;
    }

    char user_js[320];
    snprintf(user_js, sizeof(user_js), "%s/user.js", prof_dir);
    FILE *fp = fopen(user_js, "wb");
    if (fp) {
        fprintf(fp,
                "user_pref(\"browser.shell.checkDefaultBrowser\", false);\n"
                "user_pref(\"browser.startup.homepage_override.mstone\", \"ignore\");\n"
                "user_pref(\"datareporting.policy.firstRunURL\", \"\");\n"
                "user_pref(\"toolkit.telemetry.reportingpolicy.firstRun\", false);\n"
                "user_pref(\"ui.prefersReducedMotion\", 1);\n"
                "user_pref(\"layout.css.devPixelsPerPx\", \"%.3f\");\n",
                zvp->dpr);
        fclose(fp);
    }

    char port_s[16];
    snprintf(port_s, sizeof(port_s), "%u", (unsigned)bidi_port);
    char *argv[] = {
        gecko_bin,
        "--headless",
        "--no-remote",
        "--profile", prof_dir,
        "--remote-debugging-port", port_s,
        NULL
    };

    ig_browser_proc_t bp;
    char ready_line[512] = "", lerr[256] = "";
    if (!ig_browser_launch(&bp, argv, prof_dir, "WebDriver BiDi listening on",
                            12000, ready_line, sizeof(ready_line), lerr, sizeof(lerr))) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ctx->rt.available = false;
        ctx->rt.skipped   = !cfg->require_zen;
        ctx->rt.ok        = !cfg->require_zen;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "%.180s", lerr);
        return NULL;
    }

    ig_ws_t ws;
    if (!ig_ws_connect(&ws, bidi_port, "/session", 6000)) {
        wv_root_gate_finish_root(ctx->root_gate, false);
        ig_browser_stop(&bp);
        ctx->rt.available = false;
        ctx->rt.ok        = false;
        snprintf(ctx->rt.skip_reason, sizeof(ctx->rt.skip_reason), "Zen BiDi WebSocket connect failed");
        return NULL;
    }
    ctx->rt.available = true;

    int next_id = 1;
    char *resp = NULL;
    char bctx[128] = "";

    if (wv_bidi_send_wait(&ws, &bp, next_id++, "session.new", "{\"capabilities\":{}}", 6000, &resp, &ctx->rt)) {
        free(resp);
        if (wv_bidi_send_wait(&ws, &bp, next_id++, "session.subscribe",
                              "{\"events\":[\"log.entryAdded\"]}", 4000, &resp, &ctx->rt)) {
            free(resp);
        }
        if (wv_bidi_send_wait(&ws, &bp, next_id++, "browsingContext.getTree", "{}", 4000, &resp, &ctx->rt)) {
            const char *res = cdp_j_obj_find(resp, "result");
            const char *ctxs = res ? cdp_j_obj_find(res, "contexts") : NULL;
            if (ctxs && *cdp_jws(ctxs) == '[') {
                const char *first = cdp_jws(cdp_jws(ctxs) + 1);
                const char *vc = (*first == '{') ? cdp_j_obj_find(first, "context") : NULL;
                if (vc) (void)cdp_j_read_str(vc, bctx, sizeof(bctx), NULL);
            }
            free(resp);
        }
    }

    if (bctx[0]) {
        char vp_params[256];
        snprintf(vp_params, sizeof(vp_params),
                 "{\"context\":\"%s\",\"viewport\":{\"width\":%d,\"height\":%d},\"devicePixelRatio\":%.4f}",
                 bctx, zvp->width, zvp->height, zvp->dpr);
        if (wv_bidi_send_wait(&ws, &bp, next_id++, "browsingContext.setViewport", vp_params, 4000, &resp, &ctx->rt)) {
            free(resp);
        }

        char nav_params[320];
        snprintf(nav_params, sizeof(nav_params),
                 "{\"context\":\"%s\",\"url\":\"http://127.0.0.1:%u/\",\"wait\":\"complete\"}",
                 bctx, (unsigned)ctx->http_port);
        if (wv_bidi_send_wait(&ws, &bp, next_id++, "browsingContext.navigate", nav_params, 8000, &resp, &ctx->rt)) {
            free(resp);
        }

        /* Event-driven boot wait */
        double deadline = cdp_now_ms() + 6000.0;
        bool booted = false;
        while (cdp_now_ms() < deadline) {
            char *val = NULL;
            if (wv_bidi_eval_str(&ws, &bp, &next_id, bctx,
                    "JSON.stringify({done:Boolean(window.__igni && window.__igni.frameCount>=1)})",
                    false, 1500, &val, &ctx->rt) && val) {
                const char *vd = cdp_j_obj_find(val, "done");
                if (vd) (void)cdp_j_read_bool(vd, &booted, NULL);
            }
            free(val);
            if (booted) break;
            struct pollfd pfd = { ws.fd, POLLIN, 0 };
            (void)poll(&pfd, 1, 35);
        }

        if (booted && cfg->settled_hash[0]) {
            cdp_buf_t hcmd;
            cdp_buf_init(&hcmd);
            (void)cdp_buf_append_cstr(&hcmd, "window.__igni && window.__igni.setHash(");
            (void)cdp_buf_append_json_str(&hcmd, cfg->settled_hash);
            (void)cdp_buf_append_cstr(&hcmd, ") || 'ok'");
            char *hval = NULL;
            (void)wv_bidi_eval_str(&ws, &bp, &next_id, bctx, hcmd.data, false, 2000, &hval, &ctx->rt);
            free(hval);
            cdp_buf_free(&hcmd);

            char *rval = NULL;
            (void)wv_bidi_eval_str(&ws, &bp, &next_id, bctx,
                "new Promise((r)=>requestAnimationFrame(()=>requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok')))))",
                true, 4000, &rval, &ctx->rt);
            free(rval);
        } else if (booted) {
            char *rval = NULL;
            (void)wv_bidi_eval_str(&ws, &bp, &next_id, bctx,
                "new Promise((r)=>requestAnimationFrame(()=>requestAnimationFrame(()=>r('ok'))))",
                true, 3000, &rval, &ctx->rt);
            free(rval);
        }

        if (booted) {
            char *snap_s = NULL;
            if (wv_bidi_eval_str(&ws, &bp, &next_id, bctx, k_wv_dom_snapshot_expr, false, 3000, &snap_s, &ctx->rt) && snap_s) {
                ctx->has_snap = wv_parse_dom_snapshot(snap_s, zvp->width, zvp->height, &ctx->snap);
                if (ctx->has_snap && ctx->snap.has_igni) {
                    snprintf(ctx->rt.renderer, sizeof(ctx->rt.renderer), "%s", ctx->snap.renderer);
                    ctx->rt.frame_count        = ctx->snap.frame_count;
                    ctx->rt.gpu_busy_deferrals = ctx->snap.gpu_busy_deferrals;
                }
            }
            free(snap_s);

            /* Reuse the SAME warm Zen browsing context to sweep all --routes */
            if (cfg->nroutes > 0) {
                wv_root_gate_finish_root(ctx->root_gate, true);
                gate_done = true;

                char seen_chunks[WV_MAX_CHUNKS][64];
                int  nseen_chunks = 0;
                if (ctx->has_snap) {
                    for (int c = 0; c < ctx->snap.nloaded_chunks && nseen_chunks < WV_MAX_CHUNKS; c++) {
                        snprintf(seen_chunks[nseen_chunks++], 64u, "%.63s", ctx->snap.loaded_chunks[c]);
                    }
                }

                for (int r = 0; r < cfg->nroutes && !g_cdp_interrupted; r++) {
                    double t_r0 = cdp_now_ms();
                    int err_before  = ctx->rt.error_count;
                    int warn_before = ctx->rt.warning_count;
                    int http_before = ig_http_srv_error_count(ctx->http_srv);

                    bool ok_r = wv_bidi_nav_route_settle(&ws, &bp, &next_id, bctx,
                                                         cfg->routes[r], 8000, &ctx->rt);
                    if (!ok_r) {
                        ctx->routes_settled_ok = false;
                        wv_rt_push_err(&ctx->rt, "zen-route", cfg->routes[r]);
                    }
                    if (ctx->capture_routes) {
                        wv_route_res_t *rm = &ctx->route_meta[r];
                        memset(rm, 0, sizeof(*rm));
                        snprintf(rm->route, sizeof(rm->route), "%s", cfg->routes[r]);
                        rm->settled = ok_r;
                        if (ok_r) {
                            char *rs = NULL;
                            if (wv_bidi_eval_str(&ws, &bp, &next_id, bctx, k_wv_dom_snapshot_expr,
                                                 false, 3000, &rs, &ctx->rt) && rs) {
                                ctx->route_has_snap[r] = wv_parse_dom_snapshot(
                                    rs, zvp->width, zvp->height, &ctx->route_snaps[r]);
                                if (ctx->route_has_snap[r] && ctx->route_snaps[r].has_igni) {
                                    ctx->rt.frame_count        = ctx->route_snaps[r].frame_count;
                                    ctx->rt.gpu_busy_deferrals = ctx->route_snaps[r].gpu_busy_deferrals;
                                    wv_record_new_chunks(&ctx->route_snaps[r], seen_chunks, &nseen_chunks, rm);
                                }
                            } else {
                                snprintf(rm->error, sizeof(rm->error), "Zen DOM snapshot failed");
                            }
                            free(rs);
                        } else {
                            snprintf(rm->error, sizeof(rm->error), "route settle timeout");
                        }
                        rm->console_errors = ctx->rt.error_count - err_before;
                        rm->warnings       = ctx->rt.warning_count - warn_before;
                        rm->http_errors    = ig_http_srv_error_count(ctx->http_srv) - http_before;
                        rm->elapsed_ms     = cdp_now_ms() - t_r0;
                    }
                    ctx->rt.routes_checked++;
                }

                if (!ctx->capture_routes) {
                    char *fin_s = NULL;
                    if (wv_bidi_eval_str(&ws, &bp, &next_id, bctx, k_wv_dom_snapshot_expr,
                                         false, 3000, &fin_s, &ctx->rt) && fin_s) {
                        wv_dom_snap_t sn;
                        if (wv_parse_dom_snapshot(fin_s, zvp->width, zvp->height, &sn) && sn.has_igni) {
                            ctx->rt.frame_count        = sn.frame_count;
                            ctx->rt.gpu_busy_deferrals = sn.gpu_busy_deferrals;
                        }
                        wv_dom_snap_free(&sn);
                    }
                    free(fin_s);
                }
            }
        }
    }

    if (!gate_done) wv_root_gate_finish_root(ctx->root_gate, false);

    ig_ws_close(&ws);
    ig_browser_stop(&bp);

    int denom = ctx->rt.frame_count + ctx->rt.gpu_busy_deferrals;
    ctx->rt.deferral_ratio = denom > 0 ? (double)ctx->rt.gpu_busy_deferrals / (double)denom : 0.0;
    return NULL;
}

/* ==================== Orchestrator ==================== */

static void wv_lane_pthread_fail(wv_runtime_res_t *rt, const char *browser,
                                 const char *renderer, char *err_out, size_t err_cap,
                                 wv_root_gate_t *gate) {
    char msg[96];
    snprintf(rt->browser, sizeof(rt->browser), "%s", browser);
    snprintf(rt->renderer, sizeof(rt->renderer), "%s", renderer);
    rt->available = false;
    rt->skipped   = false;
    rt->ok        = false;
    snprintf(msg, sizeof(msg), "pthread_create failed for %s lane", browser);
    if (err_out && err_cap > 0u) snprintf(err_out, err_cap, "%s", msg);
    wv_rt_push_err(rt, "pthread", msg);
    wv_root_gate_finish_root(gate, false);
}

static bool wv_run_parity(const wv_config_t *cfg, wv_report_t *rep) {
    memset(rep, 0, sizeof(*rep));
    /* Default browser slots to skipped/ok so early fatal exits never emit bogus WASM_RUNTIME_FAIL entries */
    rep->chr_gl2.skipped    = true; rep->chr_gl2.ok    = true;
    rep->chr_webgpu.skipped = true; rep->chr_webgpu.ok = true;
    rep->zen.skipped        = true; rep->zen.ok        = true;
    double t0 = cdp_now_ms();
    ig_cdp_install_sig_handlers();

    /* Verify site_dir contains index.html */
    char idx_path[600];
    snprintf(idx_path, sizeof(idx_path), "%s/index.html", cfg->site_dir);
    if (access(idx_path, R_OK) != 0) {
        snprintf(rep->fatal_error, sizeof(rep->fatal_error),
                 "site_dir '%.180s' missing index.html", cfg->site_dir);
        rep->ok            = false;
        rep->checks_total  = 1;
        rep->checks_passed = 0;
        rep->elapsed_ms    = cdp_now_ms() - t0;
        return false;
    }

    ig_http_srv_t srv;
    if (!ig_http_srv_start(&srv, cfg->site_dir)) {
        snprintf(rep->fatal_error, sizeof(rep->fatal_error),
                 "failed to start loopback HTTP server on '%.180s'", cfg->site_dir);
        rep->ok            = false;
        rep->checks_total  = 1;
        rep->checks_passed = 0;
        rep->elapsed_ms    = cdp_now_ms() - t0;
        return false;
    }

    bool run_chr = (cfg->browser_mode == WV_BROWSER_AUTO ||
                    cfg->browser_mode == WV_BROWSER_CHROMIUM ||
                    cfg->browser_mode == WV_BROWSER_ALL);
    bool run_zen = (cfg->browser_mode == WV_BROWSER_AUTO ||
                    cfg->browser_mode == WV_BROWSER_ZEN ||
                    cfg->browser_mode == WV_BROWSER_ALL);

    wv_native_ref_t nat;
    memset(&nat, 0, sizeof(nat));
    nat.cfg = cfg;
    for (int i = 0; i < cfg->nvps; i++) wv_nodes_init(&nat.trees[i]);
    for (int r = 0; r < cfg->nroutes; r++) wv_nodes_init(&nat.route_trees[r]);

    wv_root_gate_t root_gate;
    int gate_participants = (cfg->nroutes > 0) ? ((run_chr ? 2 : 0) + (run_zen ? 1 : 0)) : 0;
    wv_root_gate_init(&root_gate, gate_participants, &srv);

    wv_chr_gl2_ctx_t  chr_gl2;  memset(&chr_gl2,  0, sizeof(chr_gl2));
    wv_chr_wgpu_ctx_t chr_wgpu; memset(&chr_wgpu, 0, sizeof(chr_wgpu));
    wv_zen_ctx_t      zen_ctx;  memset(&zen_ctx,  0, sizeof(zen_ctx));

    chr_gl2.cfg  = cfg; chr_gl2.http_port  = srv.port; chr_gl2.http_srv  = &srv; chr_gl2.root_gate  = &root_gate;
    chr_wgpu.cfg = cfg; chr_wgpu.http_port = srv.port; chr_wgpu.root_gate = &root_gate;
    zen_ctx.cfg  = cfg; zen_ctx.http_port  = srv.port; zen_ctx.http_srv  = &srv; zen_ctx.root_gate  = &root_gate;
    zen_ctx.capture_routes = (!run_chr && cfg->nroutes > 0);

    pthread_t th_nat, th_gl2, th_wgpu, th_zen;
    bool has_nat = false, has_gl2 = false, has_wgpu = false, has_zen = false;

    if (pthread_create(&th_nat, NULL, wv_native_ref_thread, &nat) == 0) has_nat = true;
    else wv_native_ref_thread(&nat);

    if (run_chr) {
        if (pthread_create(&th_gl2, NULL, wv_chromium_webgl2_thread, &chr_gl2) == 0) has_gl2 = true;
        else if (root_gate.active) wv_lane_pthread_fail(&chr_gl2.rt, "chromium-webgl2", "WebGL2", chr_gl2.error, sizeof(chr_gl2.error), &root_gate);
        else wv_chromium_webgl2_thread(&chr_gl2);

        if (pthread_create(&th_wgpu, NULL, wv_chromium_webgpu_thread, &chr_wgpu) == 0) has_wgpu = true;
        else if (root_gate.active) wv_lane_pthread_fail(&chr_wgpu.rt, "chromium-webgpu", "WebGPU", NULL, 0u, &root_gate);
        else wv_chromium_webgpu_thread(&chr_wgpu);
    } else {
        chr_gl2.rt.skipped = true; chr_gl2.rt.ok = true;
        chr_wgpu.rt.skipped = true; chr_wgpu.rt.ok = true;
    }

    if (run_zen) {
        if (pthread_create(&th_zen, NULL, wv_zen_bidi_thread, &zen_ctx) == 0) has_zen = true;
        else if (root_gate.active) wv_lane_pthread_fail(&zen_ctx.rt, "zen", "WebGL2", NULL, 0u, &root_gate);
        else wv_zen_bidi_thread(&zen_ctx);
    } else {
        zen_ctx.rt.skipped = true; zen_ctx.rt.ok = true;
    }

    if (has_nat)  (void)pthread_join(th_nat,  NULL);
    if (has_gl2)  (void)pthread_join(th_gl2,  NULL);
    if (has_wgpu) (void)pthread_join(th_wgpu, NULL);
    if (has_zen)  (void)pthread_join(th_zen,  NULL);

    /* Sample authoritative loopback HTTP server logs BEFORE stopping & destroying log_mu */
    rep->total_http_errors = ig_http_srv_error_count(&srv);
    if (rep->total_http_errors > 0) {
        (void)ig_http_srv_first_error(&srv, 0, rep->first_http_error, sizeof(rep->first_http_error));
    }
    rep->nchunks_loaded    = ig_http_srv_copy_unique_chunks(&srv, rep->chunks_loaded, WV_MAX_CHUNKS);
    rep->root_eager_chunks = root_gate.root_chunk_hits;

    wv_root_gate_destroy(&root_gate);
    ig_http_srv_stop(&srv);
    ig_cdp_cleanup_registered();

    /* Evaluate Geometry Lockstep, Zoom-Out DPR Guard & Visual Pixel Parity */
    rep->ngeom = 0;
    rep->geom_ok = true;
    rep->zoom_ok = true;
    rep->visual_ok = true;

    if (run_chr) {
        if (!chr_gl2.launch_ok) {
            rep->geom_ok   = false;
            rep->zoom_ok   = !cfg->check_zoom_out;
            rep->visual_ok = false;
            snprintf(rep->fatal_error, sizeof(rep->fatal_error), "%s", chr_gl2.error);
        } else {
            for (int i = 0; i < chr_gl2.ntabs; i++) {
                wv_cdp_tab_t *t = &chr_gl2.tabs[i];
                if (t->vp_idx >= 0) {
                    wv_geom_res_t *gr = &rep->geom[rep->ngeom++];
                    if (t->failed || !t->has_snap) {
                        snprintf(gr->viewport, sizeof(gr->viewport), "%s", t->name);
                        gr->width  = t->width;
                        gr->height = t->height;
                        gr->dpr    = t->dpr;
                        gr->ok     = false;
                        snprintf(gr->error, sizeof(gr->error), "%s",
                                 t->error[0] ? t->error : "browser snapshot missing");
                    } else if (!nat.tree_ok[t->vp_idx]) {
                        snprintf(gr->viewport, sizeof(gr->viewport), "%s", t->name);
                        gr->width  = t->width;
                        gr->height = t->height;
                        gr->dpr    = t->dpr;
                        gr->ok     = false;
                        snprintf(gr->error, sizeof(gr->error), "native --dump-tree failed");
                    } else {
                        wv_compare_geometry(&nat.trees[t->vp_idx], &t->snap, &cfg->vps[t->vp_idx],
                                            cfg->max_rect_delta, gr);
                    }
                    if (!gr->ok) rep->geom_ok = false;

                    if (t->capture_png) {
                        rep->visual.enabled = true;
                        snprintf(rep->visual.viewport, sizeof(rep->visual.viewport), "%s", t->name);
                        rep->visual.native_w  = nat.native_w;
                        rep->visual.native_h  = nat.native_h;
                        rep->visual.browser_w = t->png_w;
                        rep->visual.browser_h = t->png_h;

                        if (!nat.png_ok || !nat.native_rgba) {
                            rep->visual.ok = false;
                            snprintf(rep->visual.error, sizeof(rep->visual.error), "native --render-png failed");
                        } else if (!t->has_png || !t->png_rgba) {
                            rep->visual.ok = false;
                            snprintf(rep->visual.error, sizeof(rep->visual.error), "browser Page.captureScreenshot decode failed");
                        } else if (nat.native_w != t->png_w || nat.native_h != t->png_h) {
                            rep->visual.ok = false;
                            snprintf(rep->visual.error, sizeof(rep->visual.error),
                                     "PNG dimension mismatch: native %ux%u vs browser %ux%u",
                                     (unsigned)nat.native_w, (unsigned)nat.native_h,
                                     (unsigned)t->png_w, (unsigned)t->png_h);
                        } else {
                            double rrect[4] = { 0, 0, (double)t->width, (double)t->height };
                            (void)wv_pick_content_region(&nat.trees[t->vp_idx], t->width, t->height,
                                                         rrect, rep->visual.region_label,
                                                         sizeof(rep->visual.region_label));
                            memcpy(rep->visual.region_rect, rrect, sizeof(rrect));

                            double scale_x = (double)nat.native_w / (double)t->width;
                            double scale_y = (double)nat.native_h / (double)t->height;
                            rep->visual.full_mae = wv_compute_region_mae(
                                nat.native_rgba, nat.native_w, nat.native_h,
                                t->png_rgba, t->png_w, t->png_h,
                                0.0, 0.0, (double)nat.native_w, (double)nat.native_h);
                            rep->visual.region_mae = wv_compute_region_mae(
                                nat.native_rgba, nat.native_w, nat.native_h,
                                t->png_rgba, t->png_w, t->png_h,
                                rrect[0] * scale_x, rrect[1] * scale_y,
                                (rrect[0] + rrect[2]) * scale_x, (rrect[1] + rrect[3]) * scale_y);
                            rep->visual.ok = (rep->visual.full_mae <= cfg->max_full_mae) &&
                                             (rep->visual.region_mae <= cfg->max_region_mae);
                            if (!rep->visual.ok) {
                                snprintf(rep->visual.error, sizeof(rep->visual.error),
                                         "full_mae=%.3f (<=%.1f), region_mae=%.3f (<=%.1f) [%s]",
                                         rep->visual.full_mae, cfg->max_full_mae,
                                         rep->visual.region_mae, cfg->max_region_mae,
                                         rep->visual.region_label);
                            }
                        }
                        if (!rep->visual.ok) rep->visual_ok = false;
                    }
                } else {
                    /* Zoom-Out DPR Guard tab */
                    rep->zoom.enabled     = true;
                    rep->zoom.logical_w   = WV_ZOOM_W;
                    rep->zoom.logical_h   = WV_ZOOM_H;
                    rep->zoom.dpr         = WV_ZOOM_DPR;
                    rep->zoom.max_w       = (int)ceil((double)WV_ZOOM_W * WV_ZOOM_DPR) + WV_ZOOM_TOL_PX;
                    rep->zoom.max_h       = (int)ceil((double)WV_ZOOM_H * WV_ZOOM_DPR) + WV_ZOOM_TOL_PX;
                    if (t->has_snap) {
                        rep->zoom.browser_dpr = t->snap.dpr;
                        rep->zoom.canvas_w    = t->snap.canvas_w;
                        rep->zoom.canvas_h    = t->snap.canvas_h;
                        rep->zoom.ok = (t->snap.canvas_w > 0 && t->snap.canvas_h > 0 &&
                                        t->snap.canvas_w <= rep->zoom.max_w &&
                                        t->snap.canvas_h <= rep->zoom.max_h);
                        if (!rep->zoom.ok) {
                            snprintf(rep->zoom.error, sizeof(rep->zoom.error),
                                     "canvas %dx%d exceeds DPR-clamped limit %dx%d",
                                     t->snap.canvas_w, t->snap.canvas_h,
                                     rep->zoom.max_w, rep->zoom.max_h);
                        }
                    } else {
                        rep->zoom.ok = false;
                        snprintf(rep->zoom.error, sizeof(rep->zoom.error), "%s",
                                 t->error[0] ? t->error : "zoom-out snapshot missing");
                    }
                    rep->zoom_ok = rep->zoom.ok;
                }
            }
        }
    }

    /* Evaluate Zen/Firefox geometry & runtime */
    if (run_zen && zen_ctx.rt.available) {
        const wv_vp_t *zvp = &cfg->vps[cfg->zen_vp_idx];
        zen_ctx.rt.has_geom = true;
        if (zen_ctx.has_snap && nat.tree_ok[cfg->zen_vp_idx]) {
            wv_compare_geometry(&nat.trees[cfg->zen_vp_idx], &zen_ctx.snap, zvp,
                                cfg->max_rect_delta, &zen_ctx.rt.geom);
        } else {
            zen_ctx.rt.geom.ok = false;
            snprintf(zen_ctx.rt.geom.viewport, sizeof(zen_ctx.rt.geom.viewport), "%s", zvp->name);
            snprintf(zen_ctx.rt.geom.error, sizeof(zen_ctx.rt.geom.error), "Zen snapshot or native tree missing");
        }
        zen_ctx.rt.ok = (zen_ctx.rt.error_count == 0) &&
                        (zen_ctx.rt.warning_count == 0) &&
                        (zen_ctx.rt.frame_count > 0) &&
                        (zen_ctx.rt.deferral_ratio < WV_MAX_DEFERRAL_PCT) &&
                        zen_ctx.rt.geom.ok &&
                        zen_ctx.routes_settled_ok;
        if (!run_chr) {
            rep->geom[rep->ngeom++] = zen_ctx.rt.geom;
            rep->geom_ok = zen_ctx.rt.geom.ok;
        }
    }

    /* Evaluate Multi-Route Lazy-Chunk Verification (--routes) */
    rep->nroutes   = 0;
    rep->routes_ok = true;
    if (cfg->nroutes > 0 && !rep->fatal_error[0]) {
        rep->nroutes = cfg->nroutes;
        int rvp_idx = wv_route_vp_idx(cfg);
        const wv_vp_t *rvp = &cfg->vps[rvp_idx];
        const wv_route_res_t *src_meta  = run_chr ? chr_gl2.route_meta     : zen_ctx.route_meta;
        const wv_dom_snap_t  *src_snaps = run_chr ? chr_gl2.route_snaps    : zen_ctx.route_snaps;
        const bool           *src_has   = run_chr ? chr_gl2.route_has_snap : zen_ctx.route_has_snap;

        if (rep->root_eager_chunks > 0 || rep->total_http_errors > 0) {
            rep->routes_ok = false;
        }

        for (int r = 0; r < cfg->nroutes; r++) {
            wv_route_res_t *rr = &rep->routes[r];
            *rr = src_meta[r];
            if (!rr->route[0]) snprintf(rr->route, sizeof(rr->route), "%s", cfg->routes[r]);

            bool use_base_root = wv_route_is_root(cfg->routes[r]) && !cfg->settled_hash[0];
            const wv_node_list_t *ntree = use_base_root ? &nat.trees[rvp_idx] : &nat.route_trees[r];
            bool ntree_ok = use_base_root ? nat.tree_ok[rvp_idx] : nat.route_tree_ok[r];

            if (!rr->settled) {
                rr->ok = false;
                if (!rr->error[0]) snprintf(rr->error, sizeof(rr->error), "route did not settle");
            } else if (!src_has[r]) {
                rr->ok = false;
                if (!rr->error[0]) snprintf(rr->error, sizeof(rr->error), "browser route snapshot missing");
            } else if (!ntree_ok) {
                rr->ok = false;
                snprintf(rr->error, sizeof(rr->error), "native --route --dump-tree failed");
            } else {
                const wv_dom_snap_t *sn = &src_snaps[r];
                rr->canvas_w   = sn->canvas_w;
                rr->canvas_h   = sn->canvas_h;
                rr->a11y_count = sn->a11y_count;

                wv_geom_res_t gr;
                wv_compare_geometry(ntree, sn, rvp, cfg->max_rect_delta, &gr);
                rr->matched_nodes     = gr.matched_nodes;
                rr->missing_required  = gr.missing_required;
                rr->geom_max_delta_px = gr.max_rect_delta;
                snprintf(rr->worst_node, sizeof(rr->worst_node), "%s", gr.worst_node);

                bool canvas_ok = (sn->canvas_w > 0 && sn->canvas_h > 0);
                rr->ok = gr.ok && canvas_ok &&
                         (rr->console_errors == 0) &&
                         (rr->warnings == 0) &&
                         (rr->http_errors == 0);
                if (!rr->ok && !rr->error[0]) {
                    if (rr->console_errors > 0) {
                        snprintf(rr->error, sizeof(rr->error), "%d console/runtime error(s)", rr->console_errors);
                    } else if (rr->warnings > 0) {
                        snprintf(rr->error, sizeof(rr->error), "%d runtime warning(s)", rr->warnings);
                    } else if (rr->http_errors > 0) {
                        snprintf(rr->error, sizeof(rr->error), "%d HTTP 4xx/5xx error(s)", rr->http_errors);
                    } else if (!canvas_ok) {
                        snprintf(rr->error, sizeof(rr->error), "empty canvas (%dx%d)", sn->canvas_w, sn->canvas_h);
                    } else if (gr.error[0]) {
                        snprintf(rr->error, sizeof(rr->error), "%s", gr.error);
                    }
                }
            }
            if (!rr->ok) rep->routes_ok = false;
        }
    }

    rep->chr_gl2    = chr_gl2.rt;
    rep->chr_webgpu = chr_wgpu.rt;
    rep->zen        = zen_ctx.rt;
    rep->runtime_ok = rep->chr_gl2.ok && rep->chr_webgpu.ok && rep->zen.ok;
    rep->ok         = rep->geom_ok && rep->zoom_ok && rep->visual_ok && rep->runtime_ok &&
                      rep->routes_ok && !rep->fatal_error[0];
    rep->elapsed_ms = cdp_now_ms() - t0;

    /* Count discrete checks for unified passed/total summary */
    int tot = 0, pas = 0;
    for (int i = 0; i < rep->ngeom; i++) { tot++; if (rep->geom[i].ok) pas++; }
    if (rep->zoom.enabled)   { tot++; if (rep->zoom.ok) pas++; }
    if (rep->visual.enabled) { tot++; if (rep->visual.ok) pas++; }
    if (run_chr)             { tot++; if (rep->chr_gl2.ok) pas++; }
    if (run_chr && !rep->chr_webgpu.skipped) { tot++; if (rep->chr_webgpu.ok) pas++; }
    if (run_zen && !rep->zen.skipped)        { tot++; if (rep->zen.ok) pas++; }
    if (cfg->nroutes > 0) {
        tot++;
        if (rep->root_eager_chunks == 0 && rep->total_http_errors == 0) pas++;
        for (int r = 0; r < rep->nroutes; r++) {
            tot++;
            if (rep->routes[r].ok) pas++;
        }
    }
    if (tot == 0) { tot = 1; if (rep->ok) pas = 1; }
    rep->checks_total  = tot;
    rep->checks_passed = pas;

    /* Free allocated buffers */
    for (int i = 0; i < cfg->nvps; i++) wv_nodes_free(&nat.trees[i]);
    for (int r = 0; r < cfg->nroutes; r++) {
        wv_nodes_free(&nat.route_trees[r]);
        wv_dom_snap_free(&chr_gl2.route_snaps[r]);
        wv_dom_snap_free(&zen_ctx.route_snaps[r]);
    }
    free(nat.native_rgba);
    for (int i = 0; i < chr_gl2.ntabs; i++) {
        wv_dom_snap_free(&chr_gl2.tabs[i].snap);
        free(chr_gl2.tabs[i].png_rgba);
    }
    wv_dom_snap_free(&zen_ctx.snap);

    return rep->ok;
}

#endif /* IG_WASM_VERIFY_H */
