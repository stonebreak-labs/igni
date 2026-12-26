#ifndef IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_SIM_H
#define IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_SIM_H
/* ==================== Full-Bleed Sticky Scroll Runway & `node_modules` Black Hole ==================== */

#define SITE_BH_ROW_COUNT    7
#define SITE_BH_STAGE_COUNT  4
#define SITE_BH_DEBRIS_COUNT 8
#define SITE_BH_PI           3.14159265359f

typedef enum {
    SITE_BH_IDLE = 0,
    SITE_BH_SPRING,
    SITE_BH_JOURNEY,
    SITE_BH_GOTO_STAGE
} site_bh_anim_t;

typedef struct {
    site_app_t      *app;
    ig_shader_t      shader;
    ig_sig_f32_t     progress;
    ig_sig_i32_t     stage_idx;
    ig_sig_bool_t    anim_active;
    ig_sig_str_t     play_lbl;

    site_bh_anim_t   anim_mode;
    bool             is_playing;
    float            u_target;
    float            u_display;
    float            t_target;
    float            t_display;
    float            approach_target;
    float            approach_display;
    float            swirl_target;
    float            swirl_time;
    float            journey_t;
    bool             journey_done;
    float            goto_from_sy;
    float            goto_to_sy;
    float            goto_t;
    float            goto_dur;
    float            track_w;
    float            dock_prog_w;
    float            last_pin_y;
    float            last_view_mb;
    float            last_bar_tw;
    float            last_rail_w;
    float            last_drs_w;
    float            last_stage_h_px;
    float            last_rem_px;
    int32_t          last_beat;
    int32_t          last_styled_beat;
    int32_t          last_pct;
    int32_t          last_theme_gen;
    char             last_ruler_str[4][24];
    bool             last_debris_vis[SITE_BH_DEBRIS_COUNT];
    bool             last_refuge_vis;
    bool             last_epi_vis;
    bool             syncing_scroll;
    bool             compact;
    bool             is_tight;

    ig_node_t        scroll_box;
    ig_node_t        runway_box;
    ig_node_t        stage_box;
    ig_node_t        stage_inner;
    ig_node_t        content_col;
    ig_node_t        rows_col;
    ig_node_t        canvas_node;

    /* Real UI elements driven by gravitational transforms (0 layout passes!) */
    ig_node_t        hdr_eyebrow;
    ig_node_t        hdr_title;
    ig_node_t        hdr_sub;
    ig_node_t        hdr_stat_pill;
    ig_node_t        hdr_stat_txt;

    ig_node_t        ruler_vec;
    ig_node_t        ruler_lbls[4];

    ig_node_t        divider_nat;
    ig_node_t        divider_elec;
    ig_node_t        row_nodes[SITE_BH_ROW_COUNT];
    ig_node_t        row_bar_vecs[SITE_BH_ROW_COUNT];
    ig_node_t        row_hi_vecs[SITE_BH_ROW_COUNT];

    /* Real Stonebreak `node_modules` package chips torn into the singularity */
    ig_node_t        debris_nodes[SITE_BH_DEBRIS_COUNT];

    /* Unharmed Igni refuge + deadpan epilogue + floating control dock + luminous timeline track */
    ig_node_t        refuge_pill;
    ig_node_t        epilogue_card;
    ig_node_t        dock_box;
    ig_node_t        dock_prog_rail;
    ig_node_t        dock_prog_fill;
    ig_node_t        pct_txt;
    ig_node_t        stage_btns[SITE_BH_STAGE_COUNT];
    ig_node_t        stage_btn_lbls[SITE_BH_STAGE_COUNT];
} site_bh_rt_t;

typedef struct {
    site_bh_rt_t *rt;
    int32_t       idx;
} site_bh_stage_ud_t;

static const float k_bh_stage_u[SITE_BH_STAGE_COUNT] = { 0.02f, 0.36f, 0.58f, 0.85f };

static const char *const k_bh_stage_lbls[SITE_BH_STAGE_COUNT] = {
    "Igni", "Native", "Electron", "node_modules"
};

static const char *const k_bh_stage_a11y[SITE_BH_STAGE_COUNT] = {
    "Jump to Beat 1: Igni footprints in focus",
    "Jump to Beat 2: Native toolkits GPUI and Qt 6",
    "Jump to Beat 3: Electron gravity well",
    "Jump to Beat 4: node_modules black hole singularity"
};

static const double k_bh_fp_bytes[SITE_BH_ROW_COUNT] = {
    (double)IG_BENCH_HELLO_WASM_RAW_BYTES,
    (double)IG_BENCH_HELLO_LINUX_BYTES,
    (double)IG_BENCH_SITE_WASM_RAW_BYTES,
    (double)IG_BENCH_SITE_LINUX_BYTES,
    (double)(20u * 1024u * 1024u),
    (double)(25u * 1024u * 1024u),
    (double)(150u * 1024u * 1024u),
};

static const char *const k_bh_fp_names[SITE_BH_ROW_COUNT] = {
    "Hello App \xC2\xB7 WASM",
    "Hello App \xC2\xB7 Linux",
    "Showcase Shell \xC2\xB7 WASM",
    "Showcase App \xC2\xB7 Linux",
    "GPUI \xC2\xB7 Rust",
    "Qt 6 \xC2\xB7 C++ / QML",
    "Electron \xC2\xB7 Chromium",
};

static const char *const k_bh_fp_badges[SITE_BH_ROW_COUNT] = {
    "tree-shaken \xC2\xB7 " IG_BENCH_HELLO_WASM_BR_STR " br",
    "tree-shaken \xC2\xB7 Wayland+Vulkan",
    IG_BENCH_SITE_WASM_BR_STR " br + " IG_BENCH_SITE_CHUNK_MIN_BR_STR "-" IG_BENCH_SITE_CHUNK_MAX_BR_STR " chunks",
    "single native binary",
    "Rust + Blade",
    "",
    "",
};

static const char *const k_bh_fp_sizes[SITE_BH_ROW_COUNT] = {
    IG_BENCH_HELLO_WASM_RAW_STR,
    IG_BENCH_HELLO_LINUX_STR,
    IG_BENCH_SITE_WASM_RAW_STR,
    IG_BENCH_SITE_LINUX_MB_STR,
    "~20 MB",
    "25+ MB",
    "150+ MB",
};

static const char *const k_bh_debris_lbls[SITE_BH_DEBRIS_COUNT] = {
    "node_modules/",
    "500+ MB",
    "1,428 pkgs",
    "webpack",
    "is-odd",
    "chromium.bin",
    "v8_snapshot.blob",
    "babel-core",
};

static float site_bh_smooth(float e0, float e1, float x) {
    if (e1 <= e0) return (x >= e1) ? 1.0f : 0.0f;
    float u = (x - e0) / (e1 - e0);
    if (u <= 0.0f) return 0.0f;
    if (u >= 1.0f) return 1.0f;
    return u * u * (3.0f - 2.0f * u);
}

static float site_bh_ease(float u) {
    if (u <= 0.0f) return 0.0f;
    if (u >= 1.0f) return 1.0f;
    return (u < 0.5f) ? (4.0f * u * u * u)
                      : (1.0f - powf(-2.0f * u + 2.0f, 3.0f) * 0.5f);
}

static int32_t site_bh_beat_for_t(float t) {
    if (t < 0.30f) return 0;
    if (t < 0.58f) return 1;
    if (t < 0.78f) return 2;
    return 3;
}

static float site_bh_u_to_t(float u) {
    if (u <= 0.0f)  return 0.0f;
    if (u >= 0.78f) return 1.0f;
    float s  = u / 0.78f;
    float sm = s * s * (3.0f - 2.0f * s);
    return 0.78f * s + 0.22f * sm;
}

static float site_bh_view_mb(float t) {
    float s0 = site_bh_smooth(0.00f, 0.22f, t);
    float s1 = site_bh_smooth(0.18f, 0.46f, t);
    float s2 = site_bh_smooth(0.50f, 0.72f, t);
    float s3 = site_bh_smooth(0.76f, 0.96f, t);
    /* Exact ln(1.50), ln(2.20), ln(30.0), ln(160.0), ln(320.0) — zero logf dependency for wasm32 */
    float lm = 0.40546511f;
    lm += (0.78845736f - lm) * s0;
    lm += (3.40119738f - lm) * s1;
    lm += (5.07517382f - lm) * s2;
    lm += (5.76832100f - lm) * s3;
    return expf(lm);
}

static void site_bh_fmt_tick(float mb, char *out, size_t cap) {
    if (mb < 0.005f) {
        snprintf(out, cap, "0");
    } else if (mb < 0.995f) {
        uint32_t kb = (uint32_t)(mb * 1000.0f + 0.5f);
        snprintf(out, cap, "%u KB", (unsigned)kb);
    } else if (mb < 9.95f) {
        float rd = floorf(mb + 0.5f);
        if (fabsf(mb - rd) < 0.06f) snprintf(out, cap, "%.0f MB", (double)rd);
        else                        snprintf(out, cap, "%.1f MB", (double)mb);
    } else {
        snprintf(out, cap, "%.0f MB", (double)mb);
    }
}

static void site_bh_pick_ticks(float view_mb, float *t1, float *t2) {
    if (view_mb <= 2.0f)       { *t1 = 0.5f;  *t2 = 1.0f;   }
    else if (view_mb <= 6.0f)  { *t1 = 2.0f;  *t2 = 4.0f;   }
    else if (view_mb <= 16.0f) { *t1 = 5.0f;  *t2 = 10.0f;  }
    else if (view_mb <= 38.0f) { *t1 = 10.0f; *t2 = 20.0f;  }
    else if (view_mb <= 85.0f) { *t1 = 25.0f; *t2 = 50.0f;  }
    else if (view_mb <= 190.0f){ *t1 = 50.0f; *t2 = 100.0f; }
    else                       { *t1 = 100.0f;*t2 = 200.0f; }
}

static void site_bh_fill_text_box(ig_ctx_t *ctx, ig_node_t n) {
    if (!ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.width = ig_pct(100.0f);
    ig_node_set_layout(ctx, n, &li);
}

static ig_node_t site_bh_add_vec_layer(ig_ctx_t *ctx, ig_node_t parent) {
    ig_layout_in_t vli = ig_layout_in_default();
    vli.pos     = IG_POS_ABSOLUTE;
    vli.inset_x = ig_px(0.0f);
    vli.inset_y = ig_px(0.0f);
    vli.width   = ig_pct(100.0f);
    vli.height  = ig_pct(100.0f);
    ig_node_t vec = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_set_layout(ctx, vec, &vli);
    ig_node_set_pointer_events(ctx, vec, IG_PE_NONE);
    ig_node_append(ctx, parent, vec);
    return vec;
}

static ig_node_t site_bh_mount_ruler_lbl(ig_ctx_t *ctx, float w_pct,
                                         ig_align_t align_x, ig_text_align_t ta,
                                         const char *txt) {
    IG_VIEW(ctx) {
    ig_node_t out = IG_NODE_NULL;
    IG_BOX(&(ig_box_t){ .dir = IG_DIR_ROW, .align_x = align_x, .w = ig_pct(w_pct) }) {
        out = IG_TEXT(txt, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_FG_TERTIARY,
            .monospace = true, .fixed_box = true, .non_selectable = true,
            .overflow = IG_TEXT_ELLIPSIS, .align = ta,
        });
        site_bh_fill_text_box(ctx, out);
    }
    return out;
    }
    return IG_NODE_NULL;
}

static bool site_bh_runway_metrics(ig_ctx_t *ctx, site_bh_rt_t *rt,
                                   float *out_top_y, float *out_travel, float *out_scroll_y) {
    if (!ctx || !rt) return false;
    if (!ig_node_is_alive(ctx, rt->scroll_box) ||
        !ig_node_is_alive(ctx, rt->runway_box) ||
        !ig_node_is_alive(ctx, rt->stage_box)) return false;

    const ig_layout_out_t *slo  = ig_node_get_rect_out(ctx, rt->scroll_box);
    const ig_layout_out_t *rlo  = ig_node_get_rect_out(ctx, rt->runway_box);
    const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
    if (!slo || !rlo || !stlo || rlo->rect.h < 60.0f || stlo->rect.h < 60.0f) return false;

    float runway_top_y = (rlo->rect.y - slo->rect.y) + slo->scroll_y;
    float travel       = rlo->rect.h - stlo->rect.h;
    if (travel < 1.0f) travel = 1.0f;

    if (out_top_y)    *out_top_y    = runway_top_y;
    if (out_travel)   *out_travel   = travel;
    if (out_scroll_y) *out_scroll_y = slo->scroll_y;
    return true;
}

static void site_bh_apply_gravity(ig_ctx_t *ctx, ig_node_t node,
                                  float bh_x, float bh_y, float min_dim,
                                  float sag_k, float pull_u,
                                  float max_pull, float swirl_sign,
                                  float extra_spin, float base_op,
                                  bool fade_into_horizon, bool reduced) {
    if (!ig_node_is_alive(ctx, node)) return;

    if (reduced) {
        ig_node_set_transform(ctx, node, ig_affine_identity());
        float op = fade_into_horizon ? (base_op * (1.0f - site_bh_smooth(0.25f, 0.75f, pull_u))) : base_op;
        op = ig_clampf(op, 0.0f, 1.0f);
        ig_node_set_opacity(ctx, node, op);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
        return;
    }

    if (sag_k <= 0.001f && pull_u <= 0.001f) {
        ig_node_set_transform(ctx, node, ig_affine_identity());
        float op = ig_clampf(base_op, 0.0f, 1.0f);
        ig_node_set_opacity(ctx, node, op);
        ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
        return;
    }

    ig_rect_t r = ig_node_rect(ctx, node);
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    if (r.w < 1.0f && r.h < 1.0f) return;

    float vx = bh_x - cx;
    float vy = bh_y - cy;
    float dist = sqrtf(vx * vx + vy * vy);
    if (dist < 1.0f) dist = 1.0f;
    float nx = vx / dist;
    float ny = vy / dist;
    float tx_d = -ny * swirl_sign;
    float ty_d =  nx * swirl_sign;

    float aim = atan2f(vy, vx);
    if (aim >  SITE_BH_PI * 0.5f) aim -= SITE_BH_PI;
    if (aim < -SITE_BH_PI * 0.5f) aim += SITE_BH_PI;

    float sag_drift = sag_k * fminf(dist * 0.052f, 16.0f);
    float sag_rot   = aim * (0.13f * sag_k);

    float u  = ig_clampf(pull_u, 0.0f, 1.0f);
    float pf = u * u * (3.0f - 2.0f * u);
    float radial_mv = dist * pf * max_pull;
    float spiral_mv = sinf(pf * SITE_BH_PI) * dist * 0.24f;

    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = nx * (sag_drift + radial_mv) + tx_d * spiral_mv;
    tf.ty = ny * (sag_drift + radial_mv) + ty_d * spiral_mv;
    tf.rot_rad = sag_rot * (1.0f - pf * 0.5f) + aim * (0.85f * pf) + extra_spin * pf;

    float is_wide = (r.w > min_dim * 0.55f) ? 1.0f : 0.0f;
    float stretch_amt    = (is_wide > 0.5f) ? 0.10f : 0.62f;
    float horizon_shrink = 1.0f - (is_wide > 0.5f ? 0.72f : 0.50f) * pf * pf;
    tf.sx = (1.0f + stretch_amt * pf) * horizon_shrink;
    tf.sy = (1.0f - 0.42f * pf) * horizon_shrink;
    if (tf.sx < 0.08f) tf.sx = 0.08f;
    if (tf.sy < 0.08f) tf.sy = 0.08f;
    tf.ox = 0.5f;
    tf.oy = 0.5f;

    ig_node_set_transform(ctx, node, tf);

    float cur_x = cx + tf.tx;
    float cur_y = cy + tf.ty;
    float cur_r = sqrtf((cur_x - bh_x) * (cur_x - bh_x) + (cur_y - bh_y) * (cur_y - bh_y));
    float inner_r = fmaxf(min_dim * 0.16f, 64.0f);
    float outer_r = fmaxf(min_dim * 0.27f, 110.0f);
    float core_fade = 1.0f - (1.0f - site_bh_smooth(inner_r, outer_r, cur_r)) * site_bh_smooth(0.05f, 0.25f, u);

    float op = base_op;
    if (fade_into_horizon) {
        op *= (1.0f - site_bh_smooth(0.55f, 0.92f, u)) * core_fade;
    } else if (is_wide > 0.5f) {
        op *= (1.0f - site_bh_smooth(0.50f, 0.88f, u)) * core_fade;
    } else {
        op *= (1.0f - 0.20f * pf) * core_fade;
    }
    op = ig_clampf(op, 0.0f, 1.0f);
    ig_node_set_opacity(ctx, node, op);
    ig_a11y_set_states(ctx, node, IG_A11Y_STATE_HIDDEN, op < 0.05f);
}

static void site_bh_sync_dock_and_beat(ig_ctx_t *ctx, site_bh_rt_t *rt,
                                       const ig_theme_t *th, const ig_tokens_t *tok,
                                       float t, float u_disp, float app_disp, float exit_ease,
                                       bool narrow, bool reduced, bool theme_changed) {
    if (ig_node_is_alive(ctx, rt->dock_box)) {
        float dock_op = 1.0f - 0.24f * exit_ease;
        ig_node_set_opacity(ctx, rt->dock_box, dock_op);
        if (!reduced) {
            ig_affine2d_t dtf = ig_affine_identity();
            dtf.ty = (1.0f - site_bh_smooth(0.0f, 1.0f, app_disp)) * 5.0f + exit_ease * 4.0f;
            ig_node_set_transform(ctx, rt->dock_box, dtf);
        } else {
            ig_node_set_transform(ctx, rt->dock_box, ig_affine_identity());
        }
    }

    {
        float pw = (rt->dock_prog_w >= 80.0f) ? rt->dock_prog_w : (narrow ? 220.0f : 380.0f);
        const float ph = 5.0f;
        const ig_rgba_t pnone = { 0.0f, 0.0f, 0.0f, 0.0f };
        ig_rgba_t fill_col = ig_rgba_mix(tok->accent, tok->warning_fg, site_bh_smooth(0.55f, 0.85f, t));

        if (ig_node_is_alive(ctx, rt->dock_prog_rail) &&
            (theme_changed || fabsf(pw - rt->last_rail_w) > 0.5f)) {
            rt->last_rail_w = pw;
            ig_rgba_t rail_col = ig_rgba_a(tok->surface_base, th->is_dark ? 0.85f : 0.65f);
            ig_path_t rp;
            ig_path_init(&rp, ig_alloc_default());
            ig_path_rounded_rect(&rp, 0.0f, 1.0f, pw, 3.0f, 1.5f);
            ig_node_set_vector(ctx, rt->dock_prog_rail, rp.cmds, rp.count, rail_col, pnone, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->dock_prog_rail, pw, ph);
            ig_path_free(&rp);
        }
        if (ig_node_is_alive(ctx, rt->dock_prog_fill)) {
            ig_path_t fp;
            ig_path_init(&fp, ig_alloc_default());
            float fw = fmaxf(4.0f, u_disp * pw);
            if (fw > pw) fw = pw;
            ig_path_rounded_rect(&fp, 0.0f, 1.0f, fw, 3.0f, 1.5f);
            float nx = ig_clampf(u_disp * pw, 2.5f, pw - 2.5f);
            ig_path_rounded_rect(&fp, nx - 2.5f, 0.0f, 5.0f, 5.0f, 2.5f);
            for (int32_t ti = 0; ti < SITE_BH_STAGE_COUNT; ti++) {
                float tx = k_bh_stage_u[ti] * pw;
                if (tx > fw + 3.0f) {
                    ig_path_rounded_rect(&fp, tx - 0.75f, 0.5f, 1.5f, 4.0f, 0.75f);
                }
            }
            ig_node_set_vector(ctx, rt->dock_prog_fill, fp.cmds, fp.count, fill_col, pnone, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->dock_prog_fill, pw, ph);
            ig_path_free(&fp);
        }
    }

    int32_t pct_int = (int32_t)(u_disp * 100.0f + 0.5f);
    if (pct_int != rt->last_pct && ig_node_is_alive(ctx, rt->pct_txt)) {
        rt->last_pct = pct_int;
        char pbuf[16];
        snprintf(pbuf, sizeof(pbuf), "%3d%%", (int)pct_int);
        ig_node_set_text_paint_only(ctx, rt->pct_txt, pbuf);
    }

    int32_t beat = site_bh_beat_for_t(t);
    if (beat != rt->last_styled_beat || theme_changed) {
        rt->last_styled_beat = beat;
        ig_rgba_t on_acc = ig_wcag_on_color(tok->accent);
        for (int32_t i = 0; i < SITE_BH_STAGE_COUNT; i++) {
            bool sel = (i == beat);
            if (ig_node_is_alive(ctx, rt->stage_btns[i])) {
                ig_style_t bst = *ig_node_get_style(ctx, rt->stage_btns[i]);
                bst.bg_kind    = sel ? IG_BG_SOLID : IG_BG_NONE;
                bst.bg_tok     = sel ? IG_TOK_ACCENT : IG_TOK_NONE;
                bst.border_w   = 0.0f;
                bst.border_tok = IG_TOK_NONE;
                ig_node_set_style(ctx, rt->stage_btns[i], &bst);
                ig_a11y_set_states(ctx, rt->stage_btns[i], IG_A11Y_STATE_SELECTED, sel);
            }
            if (ig_node_is_alive(ctx, rt->stage_btn_lbls[i])) {
                if (sel) ig_node_set_fg_color(ctx, rt->stage_btn_lbls[i], on_acc);
                else     ig_node_set_fg_tok(ctx, rt->stage_btn_lbls[i], IG_TOK_FG_SECONDARY);
            }
        }
    }

    if (beat != rt->last_beat) {
        rt->last_beat = beat;
        const double hello_b     = (double)IG_BENCH_HELLO_WASM_RAW_BYTES;
        const uint32_t qt_mult   = (uint32_t)((25.0 * 1024.0 * 1024.0) / hello_b + 0.5);
        const uint32_t elec_mult = (uint32_t)((150.0 * 1024.0 * 1024.0) / hello_b + 0.5);
        char sbuf[96];
        if (beat == 0) {
            snprintf(sbuf, sizeof(sbuf), "0 \xE2\x80\x93 1.5 MB  \xC2\xB7  Igni in full");
        } else if (beat == 1) {
            snprintf(sbuf, sizeof(sbuf), "%u\xC3\x97 smaller than Qt 6", (unsigned)qt_mult);
        } else if (beat == 2) {
            snprintf(sbuf, sizeof(sbuf), "%u\xC3\x97 smaller than Electron", (unsigned)elec_mult);
        } else {
            snprintf(sbuf, sizeof(sbuf), "500+ MB  \xC2\xB7  CRITICAL MASS");
        }
        if (ig_node_is_alive(ctx, rt->hdr_stat_txt)) {
            ig_node_set_fg_tok(ctx, rt->hdr_stat_txt, (beat >= 2) ? IG_TOK_WARNING_FG : IG_TOK_ACCENT_FG);
            ig_node_set_text(ctx, rt->hdr_stat_txt, sbuf);
        }
    }
}

static void site_bh_sync_ruler_and_bars(ig_ctx_t *ctx, site_bh_rt_t *rt,
                                        const ig_theme_t *th, const ig_tokens_t *tok,
                                        float view_mb, float tw, float t1, float t2,
                                        float f1, float f2, bool narrow, bool theme_changed) {
    rt->last_view_mb = view_mb;
    rt->last_bar_tw  = tw;

    char tbufs[4][24];
    snprintf(tbufs[0], sizeof(tbufs[0]), "0");
    site_bh_fmt_tick(narrow ? (view_mb * 0.5f) : t1, tbufs[1], sizeof(tbufs[1]));
    site_bh_fmt_tick(t2,      tbufs[2], sizeof(tbufs[2]));
    site_bh_fmt_tick(view_mb, tbufs[3], sizeof(tbufs[3]));
    for (int ri = 0; ri < 4; ri++) {
        if (ig_node_is_alive(ctx, rt->ruler_lbls[ri]) &&
            (theme_changed || strcmp(rt->last_ruler_str[ri], tbufs[ri]) != 0)) {
            memcpy(rt->last_ruler_str[ri], tbufs[ri], sizeof(rt->last_ruler_str[ri]));
            rt->last_ruler_str[ri][sizeof(rt->last_ruler_str[ri]) - 1u] = '\0';
            ig_node_set_text_paint_only(ctx, rt->ruler_lbls[ri], tbufs[ri]);
        }
    }

    const ig_rgba_t none = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (ig_node_is_alive(ctx, rt->ruler_vec)) {
        ig_path_t rp;
        ig_path_init(&rp, ig_alloc_default());
        ig_path_move_to(&rp, 0.5f, 8.5f);
        ig_path_line_to(&rp, tw - 0.5f, 8.5f);
        ig_path_move_to(&rp, 0.75f, 1.5f);     ig_path_line_to(&rp, 0.75f, 8.5f);
        ig_path_move_to(&rp, tw - 0.75f, 1.5f); ig_path_line_to(&rp, tw - 0.75f, 8.5f);
        if (narrow) {
            float xm = tw * 0.5f;
            ig_path_move_to(&rp, xm, 1.5f); ig_path_line_to(&rp, xm, 8.5f);
        } else {
            float x1 = f1 * (tw - 1.5f) + 0.75f;
            float x2 = f2 * (tw - 1.5f) + 0.75f;
            ig_path_move_to(&rp, x1, 1.5f); ig_path_line_to(&rp, x1, 8.5f);
            ig_path_move_to(&rp, x2, 1.5f); ig_path_line_to(&rp, x2, 8.5f);
        }
        ig_node_set_vector(ctx, rt->ruler_vec, rp.cmds, rp.count,
                           none, ig_rgba_a(tok->fg_tertiary, th->is_dark ? 0.42f : 0.48f), 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->ruler_vec, tw, 9.5f);
        ig_path_free(&rp);
    }

    const float bar_h = 12.0f;
    const ig_rgba_t peer_col = ig_rgba_mix(tok->fg_secondary, tok->surface_elevated, th->is_dark ? 0.34f : 0.22f);
    const ig_rgba_t elec_col = ig_rgba_mix(tok->fg_primary, tok->surface_base, th->is_dark ? 0.28f : 0.16f);

    for (int i = 0; i < SITE_BH_ROW_COUNT; i++) {
        float app_mb = (float)(k_bh_fp_bytes[i] / (1024.0 * 1024.0));
        float ratio  = app_mb / view_mb;
        bool  over   = (ratio > 1.005f);

        ig_rgba_t bcol;
        if (i == 0 || i == 2)      bcol = tok->accent;
        else if (i == 1 || i == 3) bcol = tok->warning_fg;
        else if (i == 6)           bcol = elec_col;
        else                       bcol = peer_col;

        if (ig_node_is_alive(ctx, rt->row_bar_vecs[i])) {
            ig_path_t bp;
            ig_path_init(&bp, ig_alloc_default());
            float draw_w = over ? tw : (ratio * tw);
            if (draw_w < 2.5f) draw_w = 2.5f;
            if (draw_w > tw)   draw_w = tw;
            float r = fminf(3.5f, draw_w * 0.48f);
            ig_path_rounded_rect(&bp, 0.0f, 0.0f, draw_w, bar_h, r);
            ig_node_set_vector(ctx, rt->row_bar_vecs[i], bp.cmds, bp.count, bcol, none, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->row_bar_vecs[i], tw, bar_h);
            ig_path_free(&bp);
        }

        if (ig_node_is_alive(ctx, rt->row_hi_vecs[i])) {
            ig_path_t hp;
            ig_path_init(&hp, ig_alloc_default());
            float raw_px = ratio * tw;
            if (!over && raw_px < 5.5f && i < 4) {
                float sw = fmaxf(raw_px, 2.5f);
                ig_path_rounded_rect(&hp, 0.0f, 0.0f, sw + 5.5f, bar_h, 2.2f);
                ig_node_set_vector(ctx, rt->row_hi_vecs[i], hp.cmds, hp.count,
                                   ig_rgba_a(bcol, th->is_dark ? 0.34f : 0.24f), none, 0.0f);
            } else {
                ig_node_set_vector(ctx, rt->row_hi_vecs[i], NULL, 0u, none, none, 0.0f);
            }
            ig_node_set_vector_viewbox(ctx, rt->row_hi_vecs[i], tw, bar_h);
            ig_path_free(&hp);
        }
    }
}

static void site_bh_sync_gravity_and_debris(ig_ctx_t *ctx, site_bh_rt_t *rt, float t,
                                            float bh_x, float bh_y, float gx, float gy,
                                            float min_dim, float sag_k, float nat_vis, float elec_vis,
                                            float tw, float f1, float f2, bool narrow, bool reduced) {
    site_bh_apply_gravity(ctx, rt->hdr_eyebrow,   gx, gy, min_dim, sag_k * 0.35f, site_bh_smooth(0.82f, 1.00f, t), 0.42f,  1.0f,  0.22f, 1.0f, true, reduced);
    site_bh_apply_gravity(ctx, rt->hdr_title,     gx, gy, min_dim, sag_k * 0.45f, site_bh_smooth(0.80f, 1.00f, t), 0.46f,  1.0f,  0.18f, 1.0f, true, reduced);
    site_bh_apply_gravity(ctx, rt->hdr_sub,       gx, gy, min_dim, sag_k * 0.65f, site_bh_smooth(0.78f, 0.99f, t), 0.62f,  1.0f,  0.28f, 1.0f, true, reduced);
    site_bh_apply_gravity(ctx, rt->hdr_stat_pill, gx, gy, min_dim, sag_k * 0.75f, site_bh_smooth(0.77f, 0.96f, t), 0.68f, -1.0f, -0.34f, 1.0f, true, reduced);

    site_bh_apply_gravity(ctx, rt->ruler_vec, gx, gy, min_dim, sag_k * 0.10f, site_bh_smooth(0.79f, 0.96f, t), 0.72f, 1.0f, 0.15f, 1.0f, true, reduced);
    for (int ri = 0; ri < 4; ri++) {
        if (!ig_node_is_alive(ctx, rt->ruler_lbls[ri])) continue;
        float r_u = site_bh_smooth(0.77f + 0.02f * (float)ri, 0.99f, t);
        float sgn = (ri < 2) ? 1.0f : -1.0f;
        if (reduced || (sag_k <= 0.001f && r_u <= 0.001f)) {
            ig_affine2d_t rtf = ig_affine_identity();
            if (!narrow && ri == 1) rtf.tx = (f1 - (1.0f / 3.0f)) * tw;
            if (!narrow && ri == 2) rtf.tx = (f2 - (2.0f / 3.0f)) * tw;
            ig_node_set_transform(ctx, rt->ruler_lbls[ri], rtf);
            float rop = reduced ? (1.0f - site_bh_smooth(0.80f, 0.92f, t)) : 1.0f;
            ig_node_set_opacity(ctx, rt->ruler_lbls[ri], rop);
            ig_a11y_set_states(ctx, rt->ruler_lbls[ri], IG_A11Y_STATE_HIDDEN, rop < 0.05f);
        } else {
            site_bh_apply_gravity(ctx, rt->ruler_lbls[ri], gx, gy, min_dim, sag_k * 0.30f, r_u,
                                  0.52f + 0.05f * (float)ri, sgn, sgn * 0.25f, 1.0f, true, reduced);
        }
    }

    site_bh_apply_gravity(ctx, rt->divider_nat,  gx, gy, min_dim, sag_k * 0.45f, site_bh_smooth(0.78f, 0.92f, t), 0.80f,  1.0f,  0.12f, nat_vis,  true, reduced);
    site_bh_apply_gravity(ctx, rt->divider_elec, gx, gy, min_dim, sag_k * 0.60f, site_bh_smooth(0.76f, 0.89f, t), 0.88f, -1.0f, -0.18f, elec_vis, true, reduced);

    float igni_handoff = 1.0f - site_bh_smooth(0.80f, 0.91f, t);
    for (int i = 0; i < 4; i++) {
        if (!ig_node_is_alive(ctx, rt->row_nodes[i])) continue;
        ig_node_set_transform(ctx, rt->row_nodes[i], ig_affine_identity());
        ig_node_set_opacity(ctx, rt->row_nodes[i], igni_handoff);
        ig_a11y_set_states(ctx, rt->row_nodes[i], IG_A11Y_STATE_HIDDEN, igni_handoff < 0.05f);
    }

    site_bh_apply_gravity(ctx, rt->row_nodes[4], gx, gy, min_dim, sag_k * 0.55f, site_bh_smooth(0.78f, 0.97f, t), 0.64f,  1.0f,  0.22f, nat_vis,  true, reduced);
    site_bh_apply_gravity(ctx, rt->row_nodes[5], gx, gy, min_dim, sag_k * 0.72f, site_bh_smooth(0.76f, 0.95f, t), 0.72f,  1.0f,  0.30f, nat_vis,  true, reduced);
    site_bh_apply_gravity(ctx, rt->row_nodes[6], gx, gy, min_dim, sag_k * 0.22f, site_bh_smooth(0.75f, 0.92f, t), 0.90f, -1.0f, -0.35f, elec_vis, true, reduced);

    for (int di = 0; di < SITE_BH_DEBRIS_COUNT; di++) {
        if (!ig_node_is_alive(ctx, rt->debris_nodes[di])) continue;
        bool allowed = (!narrow || di < 5);
        float spawn_u = allowed ? site_bh_smooth(0.75f + 0.015f * (float)di, 0.85f + 0.012f * (float)di, t) : 0.0f;
        bool vis = (spawn_u > 0.002f);
        if (vis != rt->last_debris_vis[di]) {
            rt->last_debris_vis[di] = vis;
            ig_node_set_display(ctx, rt->debris_nodes[di], vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        if (!vis) {
            ig_node_set_opacity(ctx, rt->debris_nodes[di], 0.0f);
            ig_node_set_transform(ctx, rt->debris_nodes[di], ig_affine_identity());
            continue;
        }
        float pull_d = site_bh_smooth(0.76f, 1.02f, t) * (0.34f + 0.045f * (float)di);
        float sgn    = (di % 2 == 0) ? 1.0f : -1.0f;
        float max_p  = (narrow ? 0.26f : 0.36f) + 0.04f * (float)di;
        float spin   = sgn * (0.18f + 0.06f * (float)di);
        site_bh_apply_gravity(ctx, rt->debris_nodes[di], bh_x, bh_y, min_dim,
                              0.0f, ig_clampf(pull_d, 0.0f, 0.78f),
                              max_p, sgn, spin, spawn_u * 0.94f, false, reduced);
        ig_a11y_set_states(ctx, rt->debris_nodes[di], IG_A11Y_STATE_HIDDEN, true);
    }

    float refuge_op = site_bh_smooth(0.80f, 0.91f, t);
    bool refuge_vis = (refuge_op > 0.002f);
    if (ig_node_is_alive(ctx, rt->refuge_pill)) {
        if (refuge_vis != rt->last_refuge_vis) {
            rt->last_refuge_vis = refuge_vis;
            ig_node_set_display(ctx, rt->refuge_pill, refuge_vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_node_set_opacity(ctx, rt->refuge_pill, refuge_op);
    }
    float epi_op = site_bh_smooth(0.84f, 0.95f, t);
    bool epi_vis = (epi_op > 0.002f);
    if (ig_node_is_alive(ctx, rt->epilogue_card)) {
        if (epi_vis != rt->last_epi_vis) {
            rt->last_epi_vis = epi_vis;
            ig_node_set_display(ctx, rt->epilogue_card, epi_vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ig_node_set_opacity(ctx, rt->epilogue_card, epi_op);
    }
}

static void site_bh_sync_visuals(ig_ctx_t *ctx, site_bh_rt_t *rt, float t) {
    if (!ctx || !rt) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    t = ig_clampf(t, 0.0f, 1.0f);
    const bool reduced = ig_theme_reduced_motion(ctx);

    ig_rect_t st_rect = { 0.0f, 0.0f, 1280.0f, 700.0f };
    if (ig_node_is_alive(ctx, rt->stage_box)) {
        const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
        if (stlo && stlo->rect.w > 40.0f && stlo->rect.h > 40.0f) {
            st_rect = stlo->rect;
        }
    }
    const float W = st_rect.w;
    const float H = st_rect.h;
    const float min_dim = (W < H) ? W : H;
    const bool  narrow  = (ig_breakpoint(tok, W) <= IG_BP_SM);
    const float tw = (rt->track_w >= 100.0f) ? rt->track_w : fmaxf(W - 48.0f, 160.0f);
    const float view_mb = site_bh_view_mb(t);

    const float bh_uv_x   = narrow ? 0.50f : 0.57f;
    const float bh_uv_y   = narrow ? 0.44f : 0.48f;
    const float elec_uv_x = narrow ? 0.50f : 0.55f;
    const float elec_uv_y = narrow ? 0.66f : 0.69f;
    const float bh_x      = st_rect.x + bh_uv_x * W;
    const float bh_y      = st_rect.y + bh_uv_y * H;
    const float elec_x    = st_rect.x + elec_uv_x * W;
    const float elec_y    = st_rect.y + elec_uv_y * H;

    const float nat_vis  = site_bh_smooth(0.24f, 0.36f, t);
    const float elec_vis = site_bh_smooth(0.54f, 0.65f, t);
    const float sag_k    = site_bh_smooth(0.58f, 0.76f, t) * (1.0f - site_bh_smooth(0.78f, 0.88f, t));

    float u_disp     = ig_clampf(rt->u_display, 0.0f, 1.0f);
    float app_disp   = ig_clampf(rt->approach_display, 0.0f, 1.0f);
    float grid_alpha = 0.18f + 0.82f * site_bh_smooth(0.0f, 1.0f, app_disp);
    float exit_ease  = site_bh_smooth(0.94f, 1.00f, u_disp);
    float exit_dim   = 1.0f - 0.28f * exit_ease;

    if (ig_node_is_alive(ctx, rt->canvas_node)) {
        float params[SITE_BH_PARAM_FLOATS];
        site_scale_blackhole_pack_params(ctx, t, rt->swirl_time,
                                         bh_uv_x, bh_uv_y, elec_uv_x, elec_uv_y,
                                         grid_alpha, exit_dim, params);
        ig_shader_canvas_set_params(ctx, rt->canvas_node, params, SITE_BH_PARAM_FLOATS);
    }

    if (ig_node_is_alive(ctx, rt->content_col)) {
        if (!reduced && u_disp < 0.005f) {
            ig_affine2d_t ctf = ig_affine_identity();
            ctf.ty = (1.0f - site_bh_smooth(0.0f, 1.0f, app_disp)) * 16.0f;
            ig_node_set_transform(ctx, rt->content_col, ctf);
        } else {
            ig_node_set_transform(ctx, rt->content_col, ig_affine_identity());
        }
    }

    int32_t theme_gen = ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool theme_changed = (theme_gen != rt->last_theme_gen);
    if (theme_changed) {
        rt->last_theme_gen = theme_gen;
        ig_rgba_t glass_bg = ig_rgba_a(tok->surface_card, th->is_dark ? 0.88f : 0.94f);
        if (ig_node_is_alive(ctx, rt->dock_box))      ig_node_set_bg_color(ctx, rt->dock_box, glass_bg);
        if (ig_node_is_alive(ctx, rt->hdr_stat_pill)) ig_node_set_bg_color(ctx, rt->hdr_stat_pill, glass_bg);
        if (ig_node_is_alive(ctx, rt->refuge_pill))   ig_node_set_bg_color(ctx, rt->refuge_pill, glass_bg);
        if (ig_node_is_alive(ctx, rt->epilogue_card)) ig_node_set_bg_color(ctx, rt->epilogue_card, glass_bg);
    }
    site_bh_sync_dock_and_beat(ctx, rt, th, tok, t, u_disp, app_disp, exit_ease,
                               narrow, reduced, theme_changed);

    float t1 = 0.5f, t2 = 1.0f;
    site_bh_pick_ticks(view_mb, &t1, &t2);
    float f1 = t1 / view_mb;
    float f2 = t2 / view_mb;

    bool bars_need_update = (t < 0.96f) &&
                            (theme_changed ||
                             fabsf(view_mb - rt->last_view_mb) > view_mb * 0.002f ||
                             fabsf(tw - rt->last_bar_tw) > 0.5f);
    if (bars_need_update) {
        site_bh_sync_ruler_and_bars(ctx, rt, th, tok, view_mb, tw, t1, t2, f1, f2, narrow, theme_changed);
    }

    float gx = elec_x + (bh_x - elec_x) * site_bh_smooth(0.75f, 0.88f, t);
    float gy = elec_y + (bh_y - elec_y) * site_bh_smooth(0.75f, 0.88f, t);

    site_bh_sync_gravity_and_debris(ctx, rt, t, bh_x, bh_y, gx, gy, min_dim,
                                    sag_k, nat_vis, elec_vis, tw, f1, f2, narrow, reduced);
}

static void site_bh_apply_sticky_pin(ig_ctx_t *ctx, site_bh_rt_t *rt, bool from_user_scroll) {
    float top_y = 0.0f, travel = 1.0f, scroll_y = 0.0f;
    if (!site_bh_runway_metrics(ctx, rt, &top_y, &travel, &scroll_y)) return;

    float stage_h = 640.0f;
    if (ig_node_is_alive(ctx, rt->stage_box)) {
        const ig_layout_out_t *stlo = ig_node_get_rect_out(ctx, rt->stage_box);
        if (stlo && stlo->rect.h > 200.0f) stage_h = stlo->rect.h;
    }

    float pin_y   = ig_clampf(scroll_y - top_y, 0.0f, travel);
    float u_raw   = ig_clampf(pin_y / travel, 0.0f, 1.0f);
    float app_d   = stage_h * 0.42f;
    float app_raw = ig_clampf((scroll_y - (top_y - app_d)) / app_d, 0.0f, 1.0f);

    if (ig_node_is_alive(ctx, rt->stage_box) && fabsf(pin_y - rt->last_pin_y) > 0.25f) {
        rt->last_pin_y = pin_y;
        float rem_px = ig_ctx_tokens(ctx)->rem_px;
        if (rem_px < 1.0f) rem_px = 14.0f;
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->stage_box);
        li.inset_y = ig_rem(pin_y / rem_px);
        ig_node_set_layout(ctx, rt->stage_box, &li);
    }

    if (from_user_scroll) {
        float t_tgt = site_bh_u_to_t(u_raw);
        float s_tgt = SITE_BH_INIT_SWIRL_SEC + u_raw * 8.2f;
        rt->u_target        = u_raw;
        rt->t_target        = t_tgt;
        rt->approach_target = app_raw;
        rt->swirl_target    = s_tgt;

        if (rt->is_playing) {
            rt->is_playing = false;
            ig_set(ctx, rt->play_lbl, rt->journey_done ? "Replay" : "Play");
        }

        if (ig_theme_reduced_motion(ctx)) {
            rt->anim_mode        = SITE_BH_IDLE;
            rt->u_display        = u_raw;
            rt->t_display        = t_tgt;
            rt->approach_display = app_raw;
            rt->swirl_time       = s_tgt;
            int32_t beat         = site_bh_beat_for_t(t_tgt);
            IG_BATCH(ctx) {
                ig_set(ctx, rt->anim_active, false);
                ig_set(ctx, rt->progress, t_tgt);
                if (ig_get(ctx, rt->stage_idx) != beat) ig_set(ctx, rt->stage_idx, beat);
            }
            site_bh_sync_visuals(ctx, rt, t_tgt);
            return;
        }

        bool need_spring = (fabsf(rt->t_target - rt->t_display) > 0.0004f) ||
                           (fabsf(rt->u_target - rt->u_display) > 0.0004f) ||
                           (fabsf(rt->approach_target - rt->approach_display) > 0.0004f) ||
                           (fabsf(rt->swirl_target - rt->swirl_time) > 0.002f);
        if (need_spring) {
            rt->anim_mode = SITE_BH_SPRING;
            ig_set(ctx, rt->anim_active, true);
        } else {
            rt->anim_mode = SITE_BH_IDLE;
            ig_set(ctx, rt->anim_active, false);
        }
    }
}

static void site_bh_sync_effect(ig_ctx_t *ctx, void *ud) {
    site_bh_rt_t *rt = (site_bh_rt_t *)ud;
    if (!rt) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    site_bh_sync_visuals(ctx, rt, rt->t_display);
}

#endif /* IGNI_FLAGSHIP_SITE_WIDGET_BLACKHOLE_SIM_H */
