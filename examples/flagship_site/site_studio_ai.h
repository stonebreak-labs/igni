#ifndef IGNI_FLAGSHIP_SITE_STUDIO_AI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_AI_H

#include "site_state.h"
#include "site_studio_demos.h"
#include <igni/workbench/ig_workbench.h>
#include <stdlib.h>

/* ==================== Agentic UI Studio — Pure-C11 Guided Demo State ==================== */

#define STUDIO_STEP_NONE            0xFFFFFFFFu

typedef enum {
    STUDIO_RATE_10  = 0,
    STUDIO_RATE_100 = 1,
    STUDIO_RATE_1K  = 2
} studio_rate_preset_t;

typedef enum {
    STUDIO_CTX_NONE    = 0,
    STUDIO_CTX_PINS    = 1,
    STUDIO_CTX_AB_BAKE = 2,
    STUDIO_CTX_AUTOFIX = 3
} studio_ctx_kind_t;

static const char *const k_studio_rate_labels[3] = {
    "10/s", "100/s", "1k/s"
};

typedef enum {
    STUDIO_STREAM_PROSE = 0,
    STUDIO_STREAM_CODE  = 1
} studio_stream_phase_t;

typedef struct {
    bool                  streaming;
    studio_stream_phase_t phase;
    uint32_t              turn_idx;
    uint32_t              code_step_idx;
    uint32_t              session_gen;
    ig_str_buf_t          script_buf;
    size_t                script_pos;
    ig_str_buf_t          buf;
    const char           *code_src;
    size_t                code_len;
    size_t                code_pos;
    ig_str_buf_t          code_buf;
    char                  code_title[48];
    char                  code_active_lbl[64];
    char                  code_final_lbl[64];
    char                  status_active_lbl[64];
    bool                  has_code_phase;
    double                t0_ms;
    double                last_ms;
    double                token_accum;
    double                tokens_emitted;
    double                last_frame_ms;
    double                measured_tok_s;
    studio_step_action_t  pending_action;
} studio_streamer_t;

typedef struct studio_wb {
    site_app_t      *app;
    ig_ctx_t        *ctx;
    ig_wb_t         *real_wb;
    ig_agent_t      *agent;
    ig_node_t        stage_root;
    bool             prev_ab_enabled;
    uint32_t         reload_gen;
    uint32_t         pin_ids[4];
    uint32_t         pin_id_count;

    /* Monotonic race guards across rapid session switches & async compiles */
    uint32_t         session_gen;
    uint32_t         compile_gen;
    uint32_t         timer_session_gen;

    /* Layout & Responsive 2-Pane / Mobile 2-Tab State */
    ig_sig_t         compact_sig;
    ig_sig_t         mobile_tab_sig;
    ig_sig_t         mobile_wb_label_sig;
    ig_sig_t         split_ratio_sig;
    ig_node_t        studio_root;
    ig_node_t        mobile_bar;
    ig_node_t        split_pane_a;
    ig_node_t        split_handle;
    ig_node_t        split_pane_b;
    ig_node_t        chat_scroll;
    bool             wb_stage_updated;

    /* Guided Walkthrough & Frame-Paced Streamer State */
    ig_sig_t         session_sig;
    ig_sig_t         rate_sig;             /* default STUDIO_RATE_100 (100/s) */
    ig_sig_t         stream_active_sig;
    ig_sig_t         telemetry_visible_sig;
    ig_sig_t         telemetry_sig;
    ig_sig_t         telemetry_tone_sig;
    ig_timer_t       step_timer;
    ig_frame_sub_t   frame_sub;
    uint32_t         guided_step;
    bool             guided_auto;
    bool             guided_wait_compile;
    bool             compile_in_flight;
    bool             build_audit_ran;
    bool             syncing_select;
    studio_streamer_t streamer;

    /* Current Compiled C11 Source */
    ig_str_buf_t     current_src;
    bool             compile_pending_audit_xs;
    bool             compile_pending_fix_xs;
    bool             compile_pending_restore_full;
    bool             compile_pending_ab_open;
    bool             compile_pending_drop_pins;
    bool             compile_pending_pins_fix;
    bool             pending_restore_full_bp;
    uint32_t         compile_turn_idx;
    uint32_t         compile_step_idx;

    /* Unified Contextual Action Bar / Bidirectional Workbench Context Pill */
    studio_ctx_kind_t ctx_kind;
    ig_sig_t         ctx_visible_sig;
    ig_sig_t         ctx_label_sig;
    ig_sig_t         ctx_btn_label_sig;
    ig_sig_t         ctx_tone_sig;
    uint32_t         wb_open_pins;
    uint32_t         wb_total_pins;
    int32_t          wb_ab_selected;
    int32_t          wb_ab_picked;
    bool             wb_ab_baked;
    bool             last_compile_ok;
    double           last_compile_ms;
    uint32_t         last_audit_issues;
    char             last_compile_err[1024];
    char             last_audit_err[1024];
} studio_wb_t;

static inline studio_wb_t *studio_wb_get(const site_app_t *app) {
    return app ? (studio_wb_t *)app->studio_wb : NULL;
}

static inline uint32_t studio_active_turn_idx(const studio_wb_t *st) {
    if (!st || !st->agent) return STUDIO_STEP_NONE;
    uint32_t n = ig_agent_turn_count(st->agent);
    return (n > 0u) ? (n - 1u) : STUDIO_STEP_NONE;
}

static inline double studio_rate_target_tok_s(int32_t preset) {
    switch (preset) {
        case STUDIO_RATE_10:  return 10.0;
        case STUDIO_RATE_100: return 100.0;
        case STUDIO_RATE_1K:  return 1000.0;
        default:              return 100.0;
    }
}

static inline void studio_format_tok_rate(double tok_s, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    if (tok_s < 0.0) tok_s = 0.0;
    uint32_t t = (uint32_t)(tok_s + 0.5);
    if (t >= 1000u) snprintf(out, cap, "%u,%03u tok/s", (unsigned)(t / 1000u), (unsigned)(t % 1000u));
    else            snprintf(out, cap, "%u tok/s", (unsigned)t);
}

static inline const char *studio_active_code_label(const char *tool_label) {
    if (!tool_label) return "Writing studio.c...";
    if (strncmp(tool_label, "Patch", 5u) == 0) return "Patching studio.c...";
    if (strncmp(tool_label, "Bake", 4u) == 0)  return "Baking studio.c...";
    return "Writing studio.c...";
}

static inline const char *studio_action_active_label(studio_step_action_t action) {
    switch (action) {
        case STUDIO_ACT_COMPILE_AND_AUDIT_XS:   return "igni build --mod && igni ctl audit...";
        case STUDIO_ACT_COMPILE_FIX_AT_XS:      return "igni check --stress-text...";
        case STUDIO_ACT_RESTORE_FULL_BP:        return "igni ctl resize 1280 720...";
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW: return "igni workbench --live && igni ctl ab...";
        case STUDIO_ACT_AB_SELECT_A:            return "igni ctl ab-select 0 1...";
        case STUDIO_ACT_AB_SELECT_B:            return "igni ctl ab-select 0 2...";
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:  return "igni ctl comments --open...";
        case STUDIO_ACT_COMPILE_PINS_FIX_XS:    return "igni check && igni ctl comment-resolve...";
        case STUDIO_ACT_COMPILE_CUSTOM_CLEAN:   return "igni build --mod && igni ctl reload...";
        case STUDIO_ACT_COMPILE_AUTOFIX_FULL:   return "igni check --stress-text...";
        case STUDIO_ACT_NONE:
        default:                                return "igni build --mod...";
    }
}

/* ==================== Shared CLI Step Output Helpers ==================== */

static void studio_first_diag_line(const char *diag, char *out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    const char *p = diag ? diag : "";
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (!*p) { snprintf(out, cap, "C11 compilation failed"); return; }
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    while (len > 0u && (p[len - 1u] == '\r' || p[len - 1u] == ' ' || p[len - 1u] == '\t')) len--;
    if (len >= cap) len = cap - 1u;
    memcpy(out, p, len);
    out[len] = '\0';
}

static void studio_trim_trailing_nl(ig_str_buf_t *b) {
    while (b && b->len > 0u &&
           (b->data[b->len - 1u] == '\n' || b->data[b->len - 1u] == '\r')) {
        b->data[--b->len] = '\0';
    }
}

static void studio_replace_step_code(ig_ctx_t *ctx, ig_agent_t *agent,
                                     uint32_t tidx, uint32_t sidx,
                                     ig_agent_step_state_t state,
                                     const char *label, const char *metric,
                                     const char *code_title, const char *code_text) {
    if (!ctx || !agent || tidx == STUDIO_STEP_NONE) return;
    IG_BATCH(ctx) {
        if (sidx != STUDIO_STEP_NONE) (void)ig_agent_pop_step(ctx, agent, tidx, sidx);
        (void)ig_agent_add_step(ctx, agent, tidx, state, label, metric, code_title, code_text);
    }
}

static void studio_add_audit_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t tidx,
                                  uint32_t issues, const char *json) {
    if (!ctx || !agent || tidx == STUDIO_STEP_NONE) return;
    char lbl[72];
    if (issues > 0u) {
        snprintf(lbl, sizeof(lbl), "igni ctl audit -> %u WCAG %s",
                 (unsigned)issues, issues == 1u ? "issue" : "issues");
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_WARN, lbl, "WCAG 2.2", "json", json);
    } else {
        (void)ig_agent_add_step(ctx, agent, tidx, IG_AGENT_STEP_DONE, "igni ctl audit -> 0 issues",
                                "clean", "json", json);
    }
}

static void studio_append_audit_issues_json(ig_str_buf_t *out, const ig_wb_audit_summary_t *aud) {
    if (!out) return;
    ig_str_buf_append_cstr(out, ",\"issues\":[");
    if (aud) {
        uint32_t n = aud->issue_count;
        if (n > IG_WB_AUDIT_MAX_ISSUES) n = IG_WB_AUDIT_MAX_ISSUES;
        for (uint32_t i = 0u; i < n; i++) {
            if (i > 0u) ig_str_buf_append_cstr(out, ",");
            (void)ig_agent_json_append_escaped(out, aud->issues[i]);
        }
    }
    ig_str_buf_append_cstr(out, "]");
}

static void studio_format_audit_json(const ig_wb_audit_summary_t *aud,
                                     const char *bp_slug, ig_str_buf_t *out) {
    if (!out) return;
    uint32_t tot = aud ? aud->total_issues : 0u;
    char head[192];
    snprintf(head, sizeof(head),
             "{\"ok\":%s,\"breakpoint\":\"%s\",\"audit_issues\":%u,\"overflow\":%u,\"contrast\":%u,\"a11y\":%u,\"nodes_checked\":%u,\"first_issue\":",
             tot == 0u ? "true" : "false", (bp_slug && bp_slug[0]) ? bp_slug : "full",
             (unsigned)tot, (unsigned)(aud ? aud->overflow_issues : 0u),
             (unsigned)(aud ? aud->contrast_issues : 0u), (unsigned)(aud ? aud->a11y_issues : 0u),
             (unsigned)(aud ? aud->nodes_checked : 0u));
    ig_str_buf_set_cstr(out, head);
    (void)ig_agent_json_append_escaped(out, (aud && aud->first_issue[0]) ? aud->first_issue : "");
    studio_append_audit_issues_json(out, aud);
    ig_str_buf_append_cstr(out, "}");
}

static void studio_bp_cli_cmd(ig_wb_bp_t bp, const char **out_cmd,
                              const char **out_slug, const char **out_dim,
                              uint32_t *out_w, uint32_t *out_h) {
    static const char *const k_cmds[5]  = {
        "igni ctl resize 1280 720", "igni ctl resize 310 620",
        "igni ctl resize 450 540",  "igni ctl resize 760 620", "igni ctl resize 1040 700",
    };
    static const char *const k_slugs[5] = { "full", "xs", "sm", "md", "lg" };
    static const char *const k_dims[5]  = { "Full", "310px", "450px", "760px", "1040px" };
    static const uint16_t k_ws[5]       = { 1280u, 310u, 450u, 760u, 1040u };
    static const uint16_t k_hs[5]       = { 720u,  620u, 540u, 620u, 700u };
    uint32_t i = (bp >= IG_WB_BP_FULL && bp <= IG_WB_BP_LG) ? (uint32_t)bp : 0u;
    if (out_cmd)  *out_cmd  = k_cmds[i];
    if (out_slug) *out_slug = k_slugs[i];
    if (out_dim)  *out_dim  = k_dims[i];
    if (out_w)    *out_w    = k_ws[i];
    if (out_h)    *out_h    = k_hs[i];
}

static void studio_wb_json(ig_wb_t *wb, bool is_ab, bool only_open, ig_str_buf_t *out) {
    bool ok = wb && (is_ab ? ig_wb_ab_to_json(wb, only_open, out)
                           : ig_wb_comments_to_json(wb, only_open, out));
    if (!ok) ig_str_buf_set_cstr(out, is_ab ? "{\"ok\":true,\"items\":[]}" : "{\"ok\":true,\"comments\":[]}");
    else     studio_trim_trailing_nl(out);
}

static void studio_add_resize_step(ig_ctx_t *ctx, ig_agent_t *agent, uint32_t tidx,
                                   uint32_t replace_sidx, ig_wb_bp_t bp, const char *metric) {
    const char *cmd = NULL, *slug = NULL, *dim = NULL;
    uint32_t w = 1280u, h = 720u;
    studio_bp_cli_cmd(bp, &cmd, &slug, &dim, &w, &h);
    char rj[96];
    snprintf(rj, sizeof(rj), "{\"ok\":true,\"breakpoint\":\"%s\",\"width\":%u,\"height\":%u}",
             slug, (unsigned)w, (unsigned)h);
    studio_replace_step_code(ctx, agent, tidx, replace_sidx, IG_AGENT_STEP_DONE,
                             cmd, metric ? metric : dim, "json", rj);
}

/* ==================== Mobile Tab & Unified Contextual Action Sync ==================== */

static inline void studio_sync_context_and_mobile(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    char m_lbl[48];
    if (st->wb_open_pins > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 %u %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 A/B");
    } else if (st->wb_stage_updated) {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench \xC2\xB7 Updated");
    } else {
        snprintf(m_lbl, sizeof(m_lbl), "Workbench");
    }

    bool demo_busy = st->streamer.streaming || st->guided_auto ||
                     st->compile_in_flight || !ig_timer_is_null(st->step_timer);
    uint32_t turn_n = st->agent ? ig_agent_turn_count(st->agent) : 0u;

    studio_ctx_kind_t kind = STUDIO_CTX_NONE;
    char pill[96] = "", btn_lbl[64] = "";
    ig_tone_t tone = IG_TONE_ACCENT;

    if (st->compile_in_flight || demo_busy || turn_n == 0u) {
        kind = STUDIO_CTX_NONE;
    } else if (st->wb_open_pins > 0u) {
        kind = STUDIO_CTX_PINS;
        snprintf(pill, sizeof(pill), "%u open %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
        snprintf(btn_lbl, sizeof(btn_lbl), "Fix %u open %s",
                 (unsigned)st->wb_open_pins, st->wb_open_pins == 1u ? "pin" : "pins");
        tone = IG_TONE_WARNING;
    } else if (st->real_wb && ig_ab_count(st->ctx) > 0u && !st->wb_ab_baked) {
        kind = STUDIO_CTX_AB_BAKE;
        int32_t opt = (st->wb_ab_picked >= 0) ? st->wb_ab_picked : st->wb_ab_selected;
        const char *oname = (opt == 1) ? "Option A" : (opt == 2 ? "Option B" : "Original");
        snprintf(pill, sizeof(pill), "%s %s", st->wb_ab_picked >= 0 ? "Picked" : "Comparing", oname);
        tone = st->wb_ab_picked >= 0 ? IG_TONE_SUCCESS : IG_TONE_ACCENT;
        snprintf(btn_lbl, sizeof(btn_lbl), "Bake %s into C11", oname);
    } else if (!st->last_compile_ok || st->last_audit_issues > 0u) {
        kind = STUDIO_CTX_AUTOFIX;
        if (!st->last_compile_ok) {
            snprintf(pill, sizeof(pill), "Build error");
            snprintf(btn_lbl, sizeof(btn_lbl), "Fix build error");
            tone = IG_TONE_DANGER;
        } else {
            snprintf(pill, sizeof(pill), "%u WCAG %s",
                     (unsigned)st->last_audit_issues,
                     st->last_audit_issues == 1u ? "issue" : "issues");
            snprintf(btn_lbl, sizeof(btn_lbl), "Auto-fix WCAG issues");
            tone = IG_TONE_WARNING;
        }
    }

    st->ctx_kind = kind;
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, st->mobile_wb_label_sig, m_lbl);
        ig_sig_set_bool(st->ctx, st->ctx_visible_sig, kind != STUDIO_CTX_NONE);
        ig_sig_set_str(st->ctx, st->ctx_label_sig, pill);
        ig_sig_set_str(st->ctx, st->ctx_btn_label_sig, btn_lbl);
        ig_sig_set_i32(st->ctx, st->ctx_tone_sig, (int32_t)tone);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_AI_H */
