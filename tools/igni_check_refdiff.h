/*
 * tools/igni_check_refdiff.h — Pure-C11 Side-by-Side Visual Reference Diff (`igni check --ref`)
 *
 * Pure ISO C11 in-RAM PNG diffing & 3-column [Reference | Current | Diff Heatmap]
 * visual contact-sheet compositor backed by tools/ig_minipng.h and shared contact-sheet
 * drawing primitives in tools/igni_cmds.h (zero Python, zero ImageMagick, zero duplication).
 */
#ifndef IGNI_CHECK_REFDIFF_H
#define IGNI_CHECK_REFDIFF_H

#include "igni_cmds.h"
#include "ig_minipng.h"

static double rd_sqrt(double v) {
    if (v <= 0.0) return 0.0;
    double g = v > 1.0 ? v : 1.0;
    for (int i = 0; i < 16; i++) g = 0.5 * (g + v / g);
    return g;
}

#define REFDIFF_MAX_PAIRS 32
#define REFDIFF_MAX_DIM   16384u

typedef struct {
    char     name[128];
    char     ref_path[384];
    char     cur_path[384];
    bool     ok;
    bool     dim_mismatch;
    double   mae;
    double   rmse;
    double   changed_px_pct;
    double   block_shift_pct;
    int      max_delta;
    uint32_t ref_w, ref_h;
    uint32_t cur_w, cur_h;
} refdiff_pair_t;

typedef struct {
    bool           enabled;
    bool           ok;
    double         max_diff_mae;
    double         worst_mae;
    double         worst_rmse;
    double         worst_changed_pct;
    double         worst_block_shift_pct;
    int            pair_count;
    refdiff_pair_t pairs[REFDIFF_MAX_PAIRS];
    char           sheet_path[512];
    char           error[256];
} refdiff_report_t;

typedef struct {
    uint8_t *ref_px, *cur_px, *heat_px;
    uint32_t rw, rh, cw, ch, hw, hh;
} refdiff_row_img_t;

static int rd_cmp_cstr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void rd_fill_heatmap_pixel(uint8_t *dst, const uint8_t *cur, int max_c) {
    if (max_c <= 4) {
        uint32_t luma = ((uint32_t)cur[0] * 77u + (uint32_t)cur[1] * 150u + (uint32_t)cur[2] * 29u) >> 8;
        uint8_t v = (uint8_t)(luma / 3u);
        dst[0] = v; dst[1] = v; dst[2] = v; dst[3] = 255u;
    } else if (max_c <= 24) {
        float t = (float)(max_c - 4) / 20.0f;
        dst[0] = (uint8_t)(168.0f + t * 77.0f);
        dst[1] = (uint8_t)(128.0f + t * 51.0f);
        dst[2] = (uint8_t)(76.0f  - t * 14.0f);
        dst[3] = 255u;
    } else {
        float t = (float)(max_c - 24) / 80.0f;
        if (t > 1.0f) t = 1.0f;
        dst[0] = 255u;
        dst[1] = (uint8_t)(72.0f  - t * 40.0f);
        dst[2] = (uint8_t)(144.0f - t * 48.0f);
        dst[3] = 255u;
    }
}

static bool rd_compute_pair(const char *name, const char *ref_path, const char *cur_path,
                            double max_diff_mae, bool want_imgs,
                            refdiff_pair_t *out, refdiff_row_img_t *imgs) {
    memset(out, 0, sizeof(*out));
    memset(imgs, 0, sizeof(*imgs));
    snprintf(out->name, sizeof(out->name), "%.127s", name ? name : "route");
    snprintf(out->ref_path, sizeof(out->ref_path), "%.383s", ref_path ? ref_path : "");
    snprintf(out->cur_path, sizeof(out->cur_path), "%.383s", cur_path ? cur_path : "");

    uint8_t *rp = NULL, *cp = NULL;
    uint32_t rw = 0u, rh = 0u, cw = 0u, ch = 0u;
    if (!ig_minipng_read_rgba(ref_path, &rw, &rh, &rp) || !rp ||
        rw == 0u || rh == 0u || rw > REFDIFF_MAX_DIM || rh > REFDIFF_MAX_DIM) {
        free(rp);
        return false;
    }
    if (!ig_minipng_read_rgba(cur_path, &cw, &ch, &cp) || !cp ||
        cw == 0u || ch == 0u || cw > REFDIFF_MAX_DIM || ch > REFDIFF_MAX_DIM) {
        free(rp); free(cp);
        return false;
    }
    out->ref_w = rw; out->ref_h = rh;
    out->cur_w = cw; out->cur_h = ch;

    uint32_t hw = 0u, hh = 0u;
    uint8_t *hp = NULL;

    if (rw != cw || rh != ch) {
        /* Never allocate max(rw,cw)*max(rh,ch) on mismatch — use a tiny 32x32 indicator tile */
        out->dim_mismatch    = true;
        out->mae             = 255.0;
        out->rmse            = 255.0;
        out->changed_px_pct  = 100.0;
        out->block_shift_pct = 100.0;
        out->max_delta       = 255;
        out->ok              = false;
        if (want_imgs) {
            hw = 32u;
            hh = 32u;
            hp = (uint8_t *)malloc((size_t)hw * (size_t)hh * 4u);
            if (hp) {
                for (uint32_t i = 0u; i < hw * hh; i++) {
                    hp[i * 4u + 0u] = 255u; hp[i * 4u + 1u] = 36u;
                    hp[i * 4u + 2u] = 96u;  hp[i * 4u + 3u] = 255u;
                }
            }
        }
    } else {
        hw = rw;
        hh = rh;
        hp = want_imgs ? (uint8_t *)malloc((size_t)hw * (size_t)hh * 4u) : NULL;

        uint64_t total_px = (uint64_t)rw * (uint64_t)rh;
        uint64_t sum_abs = 0u, sum_sq = 0u, changed = 0u;
        int max_d = 0;

        uint32_t bx_n = (rw + 15u) / 16u;
        uint32_t by_n = (rh + 15u) / 16u;
        uint32_t total_blks = bx_n * by_n;
        uint32_t *blk_sum = (uint32_t *)calloc((size_t)total_blks, sizeof(uint32_t));
        uint16_t *blk_cnt = (uint16_t *)calloc((size_t)total_blks, sizeof(uint16_t));

        for (uint32_t y = 0u; y < rh; y++) {
            uint32_t by = y >> 4;
            for (uint32_t x = 0u; x < rw; x++) {
                size_t o = ((size_t)y * (size_t)rw + (size_t)x) * 4u;
                int dr = abs((int)rp[o + 0] - (int)cp[o + 0]);
                int dg = abs((int)rp[o + 1] - (int)cp[o + 1]);
                int db = abs((int)rp[o + 2] - (int)cp[o + 2]);
                int mc = dr > dg ? dr : dg;
                if (db > mc) mc = db;
                if (mc > max_d) max_d = mc;
                if (mc > 4) changed++;
                sum_abs += (uint64_t)(dr + dg + db);
                sum_sq  += (uint64_t)(dr * dr + dg * dg + db * db);
                if (blk_sum && blk_cnt) {
                    uint32_t bi = by * bx_n + (x >> 4);
                    blk_sum[bi] += (uint32_t)(dr + dg + db);
                    blk_cnt[bi]++;
                }
                if (hp) rd_fill_heatmap_pixel(hp + o, cp + o, mc);
            }
        }

        uint32_t shifted = 0u;
        if (blk_sum && blk_cnt) {
            for (uint32_t bi = 0u; bi < total_blks; bi++) {
                if (blk_cnt[bi] > 0u && ((double)blk_sum[bi] / (3.0 * (double)blk_cnt[bi])) > 6.0) {
                    shifted++;
                }
            }
        }
        free(blk_sum);
        free(blk_cnt);

        out->mae             = (double)sum_abs / (3.0 * (double)total_px);
        out->rmse            = rd_sqrt((double)sum_sq / (3.0 * (double)total_px));
        out->changed_px_pct  = (double)changed * 100.0 / (double)total_px;
        out->block_shift_pct = total_blks > 0u ? ((double)shifted * 100.0 / (double)total_blks) : 0.0;
        out->max_delta       = max_d;
        out->ok              = (out->mae <= max_diff_mae);
    }

    if (want_imgs) {
        imgs->ref_px = rp; imgs->rw = rw; imgs->rh = rh;
        imgs->cur_px = cp; imgs->cw = cw; imgs->ch = ch;
        imgs->heat_px = hp; imgs->hw = hw; imgs->hh = hh;
    } else {
        free(rp); free(cp); free(hp);
    }
    return true;
}

static bool rd_compose_sheet(const char *sheet_path, const refdiff_report_t *rep,
                             const refdiff_row_img_t *imgs) {
    if (!sheet_path || !sheet_path[0] || rep->pair_count <= 0) return false;
    const uint32_t tile_w   = 420u;
    const uint32_t pad      = 14u;
    const uint32_t gap      = 10u;
    const uint32_t banner_h = 38u;
    const uint32_t colhdr_h = 26u;
    const uint32_t rowhdr_h = 26u;

    uint32_t row_th[REFDIFF_MAX_PAIRS];
    uint32_t total_rows_h = 0u;
    for (int i = 0; i < rep->pair_count; i++) {
        uint32_t bw = imgs[i].cw > 0u ? imgs[i].cw : (imgs[i].rw > 0u ? imgs[i].rw : 1280u);
        uint32_t bh = imgs[i].ch > 0u ? imgs[i].ch : (imgs[i].rh > 0u ? imgs[i].rh : 760u);
        uint32_t th = (uint32_t)(((uint64_t)bh * tile_w + bw / 2u) / bw);
        if (th < 120u) th = 120u;
        if (th > 480u) th = 480u;
        row_th[i] = th;
        total_rows_h += rowhdr_h + th + 4u + (i > 0 ? gap : 0u);
    }

    const uint32_t col_w = tile_w + 2u;
    const uint32_t out_w = pad * 2u + col_w * 3u + gap * 2u;
    const uint32_t out_h = banner_h + colhdr_h + pad * 2u + total_rows_h;
    if (out_w == 0u || out_h == 0u || out_w > REFDIFF_MAX_DIM || out_h > REFDIFF_MAX_DIM) {
        return false;
    }

    uint8_t *cv = (uint8_t *)malloc((size_t)out_w * (size_t)out_h * 4u);
    if (!cv) return false;

    ig_cs_fill_rect(cv, out_w, out_h, 0, 0, (int)out_w, (int)out_h, 13, 17, 23);
    ig_cs_fill_rect(cv, out_w, out_h, 0, 0, (int)out_w, (int)banner_h - 1, 22, 27, 34);
    ig_cs_fill_rect(cv, out_w, out_h, 0, (int)banner_h - 1, (int)out_w, 1, 48, 54, 61);
    ig_cs_draw_dot(cv, out_w, out_h, 22, (int)banner_h / 2, 6,
                   rep->ok ? 63 : 248, rep->ok ? 185 : 81, rep->ok ? 80 : 73);
    char banner[160];
    snprintf(banner, sizeof(banner),
             "IGNI REF DIFF | %d PAIR%s | MAX MAE %.2f (LIMIT %.2f)",
             rep->pair_count, rep->pair_count == 1 ? "" : "S",
             rep->worst_mae, rep->max_diff_mae);
    ig_cs_draw_text(cv, out_w, out_h, 38, 12, 2, (int)out_w - 120, banner, 230, 237, 243);
    ig_cs_draw_text(cv, out_w, out_h, (int)out_w - 64, 12, 2, 56,
                    rep->ok ? "PASS" : "FAIL",
                    rep->ok ? 63 : 248, rep->ok ? 185 : 81, rep->ok ? 80 : 73);

    static const char *const k_cols[3] = { "REFERENCE", "CURRENT", "DIFF HEATMAP" };
    for (int c = 0; c < 3; c++) {
        int cx = (int)(pad + (uint32_t)c * (col_w + gap));
        ig_cs_fill_rect(cv, out_w, out_h, cx, (int)banner_h + 6, (int)col_w, (int)colhdr_h - 4, 28, 34, 43);
        ig_cs_draw_text(cv, out_w, out_h, cx + 10, (int)banner_h + 10, 2, (int)col_w - 20,
                        k_cols[c], 200, 212, 224);
    }

    int cur_y = (int)(banner_h + colhdr_h + pad);
    for (int i = 0; i < rep->pair_count; i++) {
        const refdiff_pair_t *pr = &rep->pairs[i];
        uint32_t th = row_th[i];
        int row_w = (int)(out_w - pad * 2u);
        ig_cs_fill_rect(cv, out_w, out_h, (int)pad, cur_y, row_w, (int)rowhdr_h, 22, 27, 34);
        ig_cs_draw_dot(cv, out_w, out_h, (int)pad + 12, cur_y + (int)rowhdr_h / 2, 5,
                       pr->ok ? 63 : 248, pr->ok ? 185 : 81, pr->ok ? 80 : 73);
        char cap[180];
        if (pr->dim_mismatch) {
            snprintf(cap, sizeof(cap), "%.32s | SIZE MISMATCH Reference %ux%u != Current %ux%u",
                     pr->name, pr->ref_w, pr->ref_h, pr->cur_w, pr->cur_h);
        } else {
            snprintf(cap, sizeof(cap), "%.44s | MAE %.2f  RMSE %.2f  CHG %.2f%%  SHIFT %.1f%%",
                     pr->name, pr->mae, pr->rmse, pr->changed_px_pct, pr->block_shift_pct);
        }
        ig_cs_draw_text(cv, out_w, out_h, (int)pad + 24, cur_y + 6, 2, row_w - 90, cap, 230, 237, 243);
        ig_cs_draw_text(cv, out_w, out_h, (int)pad + row_w - 58, cur_y + 6, 2, 54,
                        pr->ok ? "PASS" : "FAIL",
                        pr->ok ? 63 : 248, pr->ok ? 185 : 81, pr->ok ? 80 : 73);

        int ty = cur_y + (int)rowhdr_h + 2;
        const uint8_t *srcs[3] = { imgs[i].ref_px, imgs[i].cur_px, imgs[i].heat_px };
        uint32_t sws[3] = { imgs[i].rw, imgs[i].cw, imgs[i].hw };
        uint32_t shs[3] = { imgs[i].rh, imgs[i].ch, imgs[i].hh };
        for (int c = 0; c < 3; c++) {
            int cx = (int)(pad + (uint32_t)c * (col_w + gap));
            ig_cs_fill_rect(cv, out_w, out_h, cx, ty, (int)col_w, (int)th + 2,
                            pr->ok ? 48 : 248, pr->ok ? 54 : 81, pr->ok ? 61 : 73);
            if (srcs[c] && sws[c] > 0u && shs[c] > 0u) {
                ig_cs_blit_downscale(cv, out_w, out_h, cx + 1, ty + 1, tile_w, th, srcs[c], sws[c], shs[c]);
            }
        }
        cur_y += (int)(rowhdr_h + th + 4u + gap);
    }

    bool wrote = ig_minipng_write_rgba(sheet_path, cv, out_w, out_h);
    free(cv);
    return wrote;
}

static bool rd_find_primary_cur_png(const char *cur_dir, const char *primary_slug,
                                    char *out, size_t cap) {
    if (primary_slug && primary_slug[0]) {
        snprintf(out, cap, "%.380s/%.80s_dark.png", cur_dir, primary_slug);
        if (access(out, R_OK) == 0) return true;
    }
    snprintf(out, cap, "%.380s/default_dark.png", cur_dir);
    if (access(out, R_OK) == 0) return true;
    DIR *dp = opendir(cur_dir);
    if (!dp) return false;
    struct dirent *de;
    char best[160] = "";
    while ((de = readdir(dp)) != NULL) {
        if (chk_ends_with(de->d_name, "_dark.png")) {
            if (!best[0] || strcmp(de->d_name, best) < 0) {
                snprintf(best, sizeof(best), "%.159s", de->d_name);
            }
        }
    }
    closedir(dp);
    if (!best[0]) return false;
    snprintf(out, cap, "%.350s/%.159s", cur_dir, best);
    return true;
}

static void refdiff_run(const char *ref_path, const char *cur_dir, const char *primary_slug,
                        double max_diff_mae, const char *sheet_path, refdiff_report_t *rep) {
    memset(rep, 0, sizeof(*rep));
    rep->enabled      = true;
    rep->max_diff_mae = max_diff_mae;
    rep->ok           = false;

    struct stat st;
    if (!ref_path || !ref_path[0] || stat(ref_path, &st) != 0) {
        snprintf(rep->error, sizeof(rep->error), "cannot access --ref path '%.180s'", ref_path ? ref_path : "");
        return;
    }

    bool want_sheet = (sheet_path && sheet_path[0] != '\0');
    refdiff_row_img_t *imgs = (refdiff_row_img_t *)calloc(REFDIFF_MAX_PAIRS, sizeof(refdiff_row_img_t));
    if (!imgs) {
        snprintf(rep->error, sizeof(rep->error), "out of memory");
        return;
    }

    bool has_err = false;
    if (S_ISREG(st.st_mode)) {
        char cur_png[512] = "";
        if (!rd_find_primary_cur_png(cur_dir, primary_slug, cur_png, sizeof(cur_png))) {
            snprintf(rep->error, sizeof(rep->error), "no current route capture PNG found in '%.180s'", cur_dir);
            has_err = true;
        } else {
            const char *base = strrchr(ref_path, '/');
            base = base ? (base + 1) : ref_path;
            if (rd_compute_pair(base, ref_path, cur_png, max_diff_mae, want_sheet,
                                &rep->pairs[0], &imgs[0])) {
                rep->pair_count = 1;
            } else {
                snprintf(rep->error, sizeof(rep->error),
                         "failed to decode reference or current PNG '%.120s'", base);
                has_err = true;
            }
        }
    } else if (S_ISDIR(st.st_mode)) {
        DIR *dp = opendir(ref_path);
        if (!dp) {
            snprintf(rep->error, sizeof(rep->error), "cannot open --ref directory '%.180s'", ref_path);
            has_err = true;
        } else {
            chk_strvec_t names = { NULL, 0u, 0u };
            struct dirent *de;
            while ((de = readdir(dp)) != NULL) {
                const char *nm = de->d_name;
                if (nm[0] == '.' || !chk_ends_with(nm, ".png")) continue;
                if (strcmp(nm, "contact_sheet.png") == 0 || strcmp(nm, "ref_diff_sheet.png") == 0) continue;
                (void)chk_sv_push(&names, nm);
            }
            closedir(dp);
            if (names.count > 1u) {
                qsort(names.items, names.count, sizeof(char *), rd_cmp_cstr);
            }
            for (size_t ni = 0u; ni < names.count && rep->pair_count < REFDIFF_MAX_PAIRS; ni++) {
                const char *nm = names.items[ni];
                char rp[512], cp[512];
                snprintf(rp, sizeof(rp), "%.350s/%.140s", ref_path, nm);
                snprintf(cp, sizeof(cp), "%.350s/%.140s", cur_dir, nm);
                if (access(cp, R_OK) != 0) {
                    /* Single-route apps emit default_{dark,light}.png; match home_{dark,light}.png cleanly */
                    if (strncmp(nm, "home_", 5u) == 0) {
                        snprintf(cp, sizeof(cp), "%.350s/default_%.130s", cur_dir, nm + 5u);
                    } else if (strncmp(nm, "default_", 8u) == 0) {
                        snprintf(cp, sizeof(cp), "%.350s/home_%.130s", cur_dir, nm + 8u);
                    }
                }
                if (access(cp, R_OK) != 0) {
                    if (!rep->error[0]) {
                        snprintf(rep->error, sizeof(rep->error),
                                 "missing current capture for reference '%.120s'", nm);
                    }
                    has_err = true;
                    continue;
                }
                int idx = rep->pair_count;
                if (rd_compute_pair(nm, rp, cp, max_diff_mae, want_sheet, &rep->pairs[idx], &imgs[idx])) {
                    rep->pair_count++;
                } else {
                    if (!rep->error[0]) {
                        snprintf(rep->error, sizeof(rep->error),
                                 "failed to decode reference or current PNG '%.120s'", nm);
                    }
                    has_err = true;
                }
            }
            chk_sv_free(&names);
            if (rep->pair_count == 0 && !rep->error[0]) {
                snprintf(rep->error, sizeof(rep->error), "no matching PNG files found in --ref directory");
                has_err = true;
            }
        }
    }

    bool all_pairs_ok = (rep->pair_count > 0);
    for (int i = 0; i < rep->pair_count; i++) {
        if (!rep->pairs[i].ok) all_pairs_ok = false;
        if (rep->pairs[i].mae > rep->worst_mae) rep->worst_mae = rep->pairs[i].mae;
        if (rep->pairs[i].rmse > rep->worst_rmse) rep->worst_rmse = rep->pairs[i].rmse;
        if (rep->pairs[i].changed_px_pct > rep->worst_changed_pct) {
            rep->worst_changed_pct = rep->pairs[i].changed_px_pct;
        }
        if (rep->pairs[i].block_shift_pct > rep->worst_block_shift_pct) {
            rep->worst_block_shift_pct = rep->pairs[i].block_shift_pct;
        }
    }
    rep->ok = (!has_err && !rep->error[0] && all_pairs_ok);
    if (rep->pair_count > 0 && want_sheet && rd_compose_sheet(sheet_path, rep, imgs)) {
        snprintf(rep->sheet_path, sizeof(rep->sheet_path), "%.511s", sheet_path);
    }

    for (int i = 0; i < rep->pair_count; i++) {
        free(imgs[i].ref_px);
        free(imgs[i].cur_px);
        free(imgs[i].heat_px);
    }
    free(imgs);
}

static void refdiff_emit_json(const refdiff_report_t *rep) {
    printf(",\"ref_diff\":{\"ok\":%s,\"pair_count\":%d,\"max_diff_mae\":%.3f,"
           "\"mae\":%.4f,\"rmse\":%.4f,\"changed_px_pct\":%.4f,\"block_shift_pct\":%.4f,\"sheet\":",
           rep->ok ? "true" : "false", rep->pair_count, rep->max_diff_mae,
           rep->worst_mae, rep->worst_rmse, rep->worst_changed_pct, rep->worst_block_shift_pct);
    if (rep->sheet_path[0]) chk_json_str(rep->sheet_path);
    else                    fputs("null", stdout);
    if (rep->error[0]) {
        printf(",\"error\":");
        chk_json_str(rep->error);
    }
    printf(",\"pairs\":[");
    for (int i = 0; i < rep->pair_count; i++) {
        const refdiff_pair_t *p = &rep->pairs[i];
        if (i > 0) putchar(',');
        printf("{\"name\":"); chk_json_str(p->name);
        printf(",\"ok\":%s,\"mae\":%.4f,\"rmse\":%.4f,\"changed_px_pct\":%.4f,"
               "\"block_shift_pct\":%.4f,\"max_delta\":%d,\"dim_mismatch\":%s,"
               "\"ref_w\":%u,\"ref_h\":%u,\"cur_w\":%u,\"cur_h\":%u}",
               p->ok ? "true" : "false", p->mae, p->rmse, p->changed_px_pct,
               p->block_shift_pct, p->max_delta, p->dim_mismatch ? "true" : "false",
               p->ref_w, p->ref_h, p->cur_w, p->cur_h);
    }
    printf("]}");
}

#endif /* IGNI_CHECK_REFDIFF_H */
