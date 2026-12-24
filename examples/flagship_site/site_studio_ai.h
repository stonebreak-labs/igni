#ifndef IGNI_FLAGSHIP_SITE_STUDIO_AI_H
#define IGNI_FLAGSHIP_SITE_STUDIO_AI_H

#include "site_state.h"
#include "site_studio_demos.h"
#include <igni/workbench/ig_workbench.h>
#include <stdlib.h>

/* ==================== Agentic UI Studio — Unified Token Streamer & Harness State ==================== */

#define STUDIO_MAX_TURNS           16u
#define STUDIO_MAX_TOOL_STEPS      12u
#define STUDIO_PROMPT_CHIPS         4u
#define STUDIO_WEBGPU_MODEL_COUNT   3u

typedef enum {
    STUDIO_AI_OP_SERVER      = 1u,
    STUDIO_AI_OP_WEBGPU_LOAD = 2u,
    STUDIO_AI_OP_WEBGPU_GEN  = 3u,
    STUDIO_AI_OP_CANCEL      = 4u, /* payload "reset" also clears JS multi-turn history */
    STUDIO_AI_OP_TOOL_RESULT = 5u  /* payload: "<call_id>\x1f<result_json>" */
} studio_ai_op_t;

typedef enum {
    STUDIO_AI_EV_STATUS       = 1u,
    STUDIO_AI_EV_WEBGPU_READY = 2u,
    STUDIO_AI_EV_CODE         = 3u,
    STUDIO_AI_EV_ERROR        = 4u,
    STUDIO_AI_EV_DELTA        = 5u,
    STUDIO_AI_EV_TOOL_CALL    = 6u  /* payload: "<call_id>\x1f<name>\x1f<args_json>" */
} studio_ai_ev_t;

typedef enum {
    STUDIO_ROLE_USER  = 0,
    STUDIO_ROLE_AGENT = 1
} studio_turn_role_t;

typedef enum {
    STUDIO_STEP_ACTIVE = 0,
    STUDIO_STEP_DONE   = 1,
    STUDIO_STEP_WARN   = 2,
    STUDIO_STEP_ERROR  = 3
} studio_step_status_t;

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

static const char *const k_studio_prompt_chip_labels[STUDIO_PROMPT_CHIPS] = {
    "Thermal Meter",
    "Pricing Grid",
    "Audio Mixer",
    "Deploy Checklist",
};

static const char *const k_studio_prompt_chip_texts[STUDIO_PROMPT_CHIPS] = {
    "Build a CPU thermal meter card with a temperature slider, warning badge above 80C, progress bar, and Reset button.",
    "Create a responsive 3-card pricing tier grid (Starter, Pro, Team) with feature badges and a plan selection signal.",
    "Make a 3-channel audio mixer card (Master, Music, Voice sliders) with a Mute All toggle and formatted dB readout.",
    "Build a compact deploy checklist card with 3 checkboxes, a live completion progress bar, and a Ship Release button.",
};

static const char *const k_studio_webgpu_models[STUDIO_WEBGPU_MODEL_COUNT] = {
    "Qwen2.5-Coder-0.5B-Instruct-q4f16_1-MLC",
    "SmolLM2-360M-Instruct-q4f16_1-MLC",
    "Qwen2.5-Coder-1.5B-Instruct-q4f16_1-MLC",
};

static const char *const k_studio_webgpu_labels[STUDIO_WEBGPU_MODEL_COUNT] = {
    "Qwen 0.5B (Fast)",
    "SmolLM2 360M",
    "Qwen 1.5B",
};

static const char *const k_studio_webgpu_short[STUDIO_WEBGPU_MODEL_COUNT] = {
    "Qwen 0.5B",
    "SmolLM2",
    "Qwen 1.5B",
};

typedef struct {
    ig_sig_t    status_sig;    /* i32: studio_step_status_t */
    ig_sig_t    label_sig;     /* str: concise 1-line tool action */
    ig_sig_t    metric_sig;    /* str: optional right-side metric */
    ig_sig_t    code_open_sig; /* bool: expand/collapse inline code block */
    ig_sig_t    code_live_sig; /* bool: true while C11 code is actively streaming */
    ig_sig_t    code_text_sig; /* str: reactive live-streamed C11 source */
    bool        has_code;
    char        code_title[48];
    const char *code_static;
    char       *code_owned;
} studio_tool_step_t;

typedef struct {
    studio_turn_role_t role;
    ig_sig_t           text_sig;
    studio_tool_step_t steps[STUDIO_MAX_TOOL_STEPS];
    uint32_t           step_count;
} studio_turn_t;

typedef enum {
    STUDIO_STREAM_PROSE = 0,
    STUDIO_STREAM_CODE  = 1
} studio_stream_phase_t;

typedef struct {
    bool                  streaming;
    bool                  is_live_sse;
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
    ig_node_t             code_scroll;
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
    ig_node_t        stage_root;
    bool             prev_ab_enabled;
    uint32_t         reload_gen;
    uint32_t         pin_ids[4];
    uint32_t         pin_id_count;

    /* Monotonic race guards across rapid session switches & async compiles */
    uint32_t         session_gen;
    uint32_t         compile_gen;
    uint32_t         ai_req_gen;
    uint32_t         ai_active_gen;
    uint32_t         timer_session_gen;

    /* Layout & Responsive 2-Pane / Mobile 2-Tab State */
    ig_sig_t         compact_sig;          /* bool: true when < LG */
    ig_sig_t         mobile_tab_sig;       /* i32: 0 = Agent, 1 = Workbench */
    ig_sig_t         mobile_wb_label_sig;  /* str: "Workbench", "Workbench · 2 pins", ... */
    ig_sig_t         split_ratio_sig;      /* f32: default 0.34f */
    ig_node_t        studio_root;
    ig_node_t        mobile_bar;
    ig_node_t        split_pane_a;
    ig_node_t        split_handle;
    ig_node_t        split_pane_b;
    ig_node_t        chat_scroll;
    bool             chat_pinned_bottom;
    bool             wb_stage_updated;

    /* Thread, Walkthrough & Streamer State */
    ig_sig_t         session_sig;          /* i32: 0..3 */
    ig_sig_t         is_guided_sig;        /* bool: session < 3 */
    ig_sig_t         rate_sig;             /* i32: studio_rate_preset_t (default 10 tok/s) */
    ig_sig_t         stream_active_sig;    /* bool: drives ig_on_frame -> 0% idle CPU */
    ig_sig_t         telemetry_visible_sig;/* bool: true during/after streaming */
    ig_sig_t         telemetry_sig;        /* str: e.g. "10,120 tok/s · 0.4 ms" */
    ig_sig_t         telemetry_tone_sig;   /* i32: ig_tone_t */
    ig_timer_t       step_timer;
    ig_frame_sub_t   frame_sub;
    uint32_t         guided_step;
    bool             guided_auto;
    bool             guided_wait_compile;
    bool             compile_in_flight;
    bool             build_audit_ran;
    bool             syncing_select;

    /* Chat Turns + Inline Tool-Step Timelines */
    studio_turn_t    turns[STUDIO_MAX_TURNS];
    uint32_t         turn_count;
    ig_sig_t         turns_rev_sig;        /* i32: mounts newly appended turns / steps */
    studio_streamer_t streamer;

    /* Current Compiled C11 Source (for Reload & AI context; zero permanent editor!) */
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
    uint32_t         auto_repair_attempts;

    /* Unified Contextual Action Bar / Bidirectional Workbench Context Pill */
    studio_ctx_kind_t ctx_kind;
    ig_sig_t         ctx_visible_sig;      /* bool */
    ig_sig_t         ctx_label_sig;        /* str: status pill (used in Local AI mode) */
    ig_sig_t         ctx_btn_label_sig;    /* str: crisp action CTA */
    ig_sig_t         ctx_tone_sig;         /* i32 */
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

    /* Local AI Composer & Clean Model Picker Popover */
    ig_doc_t         prompt_doc;
    ig_doc_t         endpoint_doc;
    ig_doc_t         model_doc;
    ig_sig_t         model_pop_open;       /* bool */
    ig_node_t        model_pop_anchor;
    ig_sig_t         model_btn_label;      /* str */
    ig_sig_t         ai_backend_sig;       /* i32: 0 = Local Server, 1 = WebGPU */
    ig_sig_t         ai_webgpu_model_sig;  /* i32: 0..1 */
    ig_sig_t         ai_status_sig;        /* str: full-width wrapping status text */
    ig_sig_t         ai_status_tone;       /* i32 */
    ig_sig_t         ai_progress_sig;      /* f32 */
    ig_sig_t         ai_show_progress;     /* bool: drives IG_SHOW (0px when hidden!) */
    ig_sig_t         ai_busy_sig;          /* bool */
    ig_sig_t         ai_send_label_sig;    /* str: "Send" / "Stop" */
    ig_sig_t         ai_webgpu_ready_sig;  /* bool */
    bool             ai_busy;
    bool             ai_webgpu_ready;
    bool             ai_webgpu_loading;

    /* Multi-Turn OpenAI Tool-Calling Loop State */
    bool             pending_tool_active;
    bool             pending_tool_is_patch;
    uint32_t         pending_tool_ai_gen;
    char             pending_tool_call_id[96];
    bool             ai_turn_used_tools;
    bool             ai_need_prose_sep;
    uint32_t         ai_status_step_idx;
} studio_wb_t;

static inline studio_wb_t *studio_wb_get(const site_app_t *app) {
    return app ? (studio_wb_t *)app->studio_wb : NULL;
}

static inline double studio_rate_target_tok_s(int32_t preset) {
    switch (preset) {
        case STUDIO_RATE_10:  return 10.0;
        case STUDIO_RATE_100: return 100.0;
        case STUDIO_RATE_1K:  return 1000.0;
        default:              return 10.0;
    }
}

static inline void studio_format_tok_rate(double tok_s, double frame_ms, bool is_sse,
                                          char *out, size_t cap) {
    (void)frame_ms; (void)is_sse;
    if (!out || cap == 0u) return;
    if (tok_s < 0.0) tok_s = 0.0;
    uint32_t t = (uint32_t)(tok_s + 0.5);
    if (t >= 1000u) {
        snprintf(out, cap, "%u,%03u tok/s", (unsigned)(t / 1000u), (unsigned)(t % 1000u));
    } else {
        snprintf(out, cap, "%u tok/s", (unsigned)t);
    }
}

static inline void studio_turn_free_owned(studio_turn_t *t) {
    if (!t) return;
    for (uint32_t s = 0u; s < STUDIO_MAX_TOOL_STEPS; s++) {
        free(t->steps[s].code_owned);
        t->steps[s].code_owned  = NULL;
        t->steps[s].code_static = NULL;
        t->steps[s].has_code    = false;
    }
    t->step_count = 0u;
}

static inline void studio_turns_clear(studio_wb_t *st) {
    if (!st) return;
    for (uint32_t i = 0u; i < st->turn_count; i++) {
        studio_turn_free_owned(&st->turns[i]);
    }
    st->turn_count = 0u;
    if (st->ctx && !ig_sig_is_null(st->turns_rev_sig)) {
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
}

static inline uint32_t studio_turn_append(studio_wb_t *st, studio_turn_role_t role,
                                          const char *initial_text) {
    if (!st || !st->ctx) return 0u;
    if (st->turn_count >= STUDIO_MAX_TURNS) {
        studio_turn_t recycled = st->turns[0];
        studio_turn_free_owned(&recycled);
        memmove(&st->turns[0], &st->turns[1], (STUDIO_MAX_TURNS - 1u) * sizeof(st->turns[0]));
        st->turn_count = STUDIO_MAX_TURNS - 1u;
        st->turns[st->turn_count] = recycled;
        if (st->streamer.turn_idx > 0u) st->streamer.turn_idx--;
        if (st->compile_turn_idx  > 0u) st->compile_turn_idx--;
    }
    uint32_t idx = st->turn_count++;
    studio_turn_t *t = &st->turns[idx];
    studio_turn_free_owned(t);
    t->role = role;
    if (ig_sig_is_null(t->text_sig)) {
        t->text_sig = ig_sig_str(st->ctx, "");
    }
    IG_BATCH(st->ctx) {
        ig_sig_set_str(st->ctx, t->text_sig, initial_text ? initial_text : "");
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
    return idx;
}

static inline uint32_t studio_turn_add_step(studio_wb_t *st, uint32_t turn_idx,
                                            studio_step_status_t status,
                                            const char *label,
                                            const char *metric,
                                            const char *code_title,
                                            const char *code_static,
                                            const char *code_copy) {
    if (!st || !st->ctx || turn_idx >= st->turn_count) return STUDIO_MAX_TOOL_STEPS;
    studio_turn_t *t = &st->turns[turn_idx];
    if (t->step_count >= STUDIO_MAX_TOOL_STEPS) return t->step_count - 1u;
    uint32_t sidx = t->step_count++;
    studio_tool_step_t *sp = &t->steps[sidx];
    free(sp->code_owned);
    sp->code_owned  = NULL;
    sp->code_static = NULL;
    sp->has_code    = false;

    if (ig_sig_is_null(sp->status_sig))    sp->status_sig    = ig_sig_i32(st->ctx, (int32_t)status);
    if (ig_sig_is_null(sp->label_sig))     sp->label_sig     = ig_sig_str(st->ctx, "");
    if (ig_sig_is_null(sp->metric_sig))    sp->metric_sig    = ig_sig_str(st->ctx, "");
    if (ig_sig_is_null(sp->code_open_sig)) sp->code_open_sig = ig_sig_bool(st->ctx, false);
    if (ig_sig_is_null(sp->code_live_sig)) sp->code_live_sig = ig_sig_bool(st->ctx, false);
    if (ig_sig_is_null(sp->code_text_sig)) sp->code_text_sig = ig_sig_str(st->ctx, "");

    snprintf(sp->code_title, sizeof(sp->code_title), "%s",
             (code_title && code_title[0]) ? code_title : "studio.c");
    if (code_static && code_static[0]) {
        sp->has_code    = true;
        sp->code_static = code_static;
    } else if (code_copy && code_copy[0]) {
        size_t clen = strlen(code_copy);
        sp->code_owned = (char *)malloc(clen + 1u);
        if (sp->code_owned) {
            memcpy(sp->code_owned, code_copy, clen + 1u);
            sp->has_code = true;
        }
    }

    IG_BATCH(st->ctx) {
        ig_sig_set_i32(st->ctx, sp->status_sig, (int32_t)status);
        ig_sig_set_str(st->ctx, sp->label_sig, label ? label : "");
        ig_sig_set_str(st->ctx, sp->metric_sig, metric ? metric : (sp->has_code ? "Code" : ""));
        ig_sig_set_bool(st->ctx, sp->code_open_sig, false);
        ig_sig_set_bool(st->ctx, sp->code_live_sig, false);
        ig_sig_set_str(st->ctx, sp->code_text_sig, "");
        ig_sig_set_i32(st->ctx, st->turns_rev_sig, ig_sig_get_i32(st->ctx, st->turns_rev_sig) + 1);
    }
    return sidx;
}

static inline void studio_turn_update_step(studio_wb_t *st, uint32_t turn_idx, uint32_t step_idx,
                                           studio_step_status_t status,
                                           const char *label, const char *metric) {
    if (!st || !st->ctx || turn_idx >= st->turn_count) return;
    studio_turn_t *t = &st->turns[turn_idx];
    if (step_idx >= t->step_count) return;
    studio_tool_step_t *sp = &t->steps[step_idx];
    IG_BATCH(st->ctx) {
        ig_sig_set_i32(st->ctx, sp->status_sig, (int32_t)status);
        if (label)  ig_sig_set_str(st->ctx, sp->label_sig, label);
        if (metric) ig_sig_set_str(st->ctx, sp->metric_sig, metric);
    }
}

static inline const char *studio_step_code_str(const studio_tool_step_t *sp) {
    if (!sp || !sp->has_code) return NULL;
    return sp->code_owned ? sp->code_owned : sp->code_static;
}

static inline void studio_collapse_open_code_steps(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    IG_BATCH(st->ctx) {
        for (uint32_t i = 0u; i < st->turn_count; i++) {
            studio_turn_t *t = &st->turns[i];
            for (uint32_t s = 0u; s < t->step_count; s++) {
                studio_tool_step_t *sp = &t->steps[s];
                if (sp->has_code) {
                    if (!ig_sig_is_null(sp->code_open_sig)) ig_sig_set_bool(st->ctx, sp->code_open_sig, false);
                    if (!ig_sig_is_null(sp->code_live_sig)) ig_sig_set_bool(st->ctx, sp->code_live_sig, false);
                }
            }
        }
    }
}

static inline const char *studio_active_code_label(const char *tool_label) {
    if (!tool_label) return "Writing studio.c...";
    if (strncmp(tool_label, "Patch", 5u) == 0) return "Patching studio.c...";
    if (strncmp(tool_label, "Bake", 4u) == 0)  return "Baking studio.c...";
    return "Writing studio.c...";
}

static inline const char *studio_action_active_label(studio_step_action_t action) {
    switch (action) {
        case STUDIO_ACT_COMPILE_AND_AUDIT_XS:   return "Compiling & narrowing to XS...";
        case STUDIO_ACT_COMPILE_FIX_AT_XS:      return "Patching & re-auditing at XS...";
        case STUDIO_ACT_RESTORE_FULL_BP:        return "Restoring Full breakpoint...";
        case STUDIO_ACT_COMPILE_AB_OPEN_REVIEW: return "Opening Workbench A/B Review...";
        case STUDIO_ACT_AB_SELECT_A:            return "Switching to Option A...";
        case STUDIO_ACT_AB_SELECT_B:            return "Switching to Option B...";
        case STUDIO_ACT_COMPILE_AND_DROP_PINS:  return "Anchoring 2 review pins...";
        case STUDIO_ACT_COMPILE_PINS_FIX_XS:    return "Compiling & resolving pins...";
        case STUDIO_ACT_COMPILE_CUSTOM_CLEAN:   return "Compiling clean C11...";
        case STUDIO_ACT_COMPILE_AUTOFIX_FULL:   return "Re-auditing & checking XS...";
        case STUDIO_ACT_NONE:
        default:                                return "Compiling studio.c...";
    }
}

/* ==================== Mobile Tab & Unified Contextual Action Sync ==================== */

static inline void studio_sync_context_and_mobile(studio_wb_t *st) {
    if (!st || !st->ctx) return;

    /* 1. Mobile Workbench tab status badge */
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

    /* 2. ONE clear contextual action bar above footer/composer (zero competing controls!) */
    int32_t sid = ig_sig_get_i32(st->ctx, st->session_sig);
    bool is_demo = (sid >= 0 && sid < (int32_t)STUDIO_GUIDED_COUNT);
    bool demo_busy = is_demo && (st->streamer.streaming || st->guided_auto || st->compile_in_flight || !ig_timer_is_null(st->step_timer));

    studio_ctx_kind_t kind = STUDIO_CTX_NONE;
    char pill[96] = "";
    char btn_lbl[64] = "";
    ig_tone_t tone = IG_TONE_ACCENT;

    if (st->compile_in_flight || demo_busy || (is_demo && st->turn_count == 0u)) {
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
        if (st->wb_ab_picked >= 0) {
            snprintf(pill, sizeof(pill), "Picked %s", oname);
            tone = IG_TONE_SUCCESS;
        } else {
            snprintf(pill, sizeof(pill), "Comparing %s", oname);
            tone = IG_TONE_ACCENT;
        }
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

static inline void studio_sync_model_btn_label(studio_wb_t *st) {
    if (!st || !st->ctx) return;
    int32_t backend = ig_sig_get_i32(st->ctx, st->ai_backend_sig);
    char lbl[72];
    if (backend == 1) {
        int32_t wm = ig_sig_get_i32(st->ctx, st->ai_webgpu_model_sig);
        if (wm < 0 || wm >= (int32_t)STUDIO_WEBGPU_MODEL_COUNT) wm = 0;
        snprintf(lbl, sizeof(lbl), "WebGPU \xC2\xB7 %s", k_studio_webgpu_short[wm]);
    } else {
        ig_str_buf_t mb;
        ig_str_buf_init(&mb, ig_alloc_default());
        const char *ms = "qwen2.5";
        if (ig_doc_is_alive(st->ctx, st->model_doc) && ig_doc_get_text(st->ctx, st->model_doc, &mb)) {
            const char *s = ig_str_buf_cstr(&mb);
            if (s && s[0]) ms = s;
        }
        char short_m[14];
        size_t mi = 0u;
        while (ms[mi] && ms[mi] != ':' && ms[mi] != '-' && mi + 1u < sizeof(short_m)) {
            short_m[mi] = ms[mi];
            mi++;
        }
        short_m[mi] = '\0';
        snprintf(lbl, sizeof(lbl), "Model: %s", short_m[0] ? short_m : "local");
        ig_str_buf_free(&mb);
    }
    ig_sig_set_str(st->ctx, st->model_btn_label, lbl);
}

/* ==================== Local AI Chat Response Tool-Action Parser ==================== */

typedef struct {
    bool       has_code;
    bool       set_bp;
    ig_wb_bp_t bp;
    bool       open_ab;
    bool       resolve_pins;
    bool       set_theme;
    bool       theme_dark;
} studio_parsed_actions_t;

static inline void studio_parse_ai_response(const char *raw, ig_str_buf_t *out_prose,
                                            ig_str_buf_t *out_code, studio_parsed_actions_t *act) {
    memset(act, 0, sizeof(*act));
    if (!raw) return;

    const char *fence_start = strstr(raw, "```");
    const char *code_begin  = NULL;
    const char *code_end    = NULL;
    if (fence_start) {
        const char *nl = strchr(fence_start + 3, '\n');
        if (nl) {
            code_begin = nl + 1;
            code_end   = strstr(code_begin, "```");
        }
    }

    if (code_begin && (!code_end || code_end > code_begin)) {
        const char *end_ptr = code_end ? code_end : (code_begin + strlen(code_begin));
        size_t clen = (size_t)(end_ptr - code_begin);
        while (clen > 0u && (code_begin[clen - 1u] == '\n' || code_begin[clen - 1u] == '\r')) clen--;
        if (clen > 0u) {
            const char *inc = strstr(code_begin, "#include");
            if (!inc || (size_t)(inc - code_begin) >= clen) {
                ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
            }
            ig_str_buf_append(out_code, code_begin, clen);
            act->has_code = (strstr(ig_str_buf_cstr(out_code), "on_mount") != NULL);
        }
        size_t pre = (size_t)(fence_start - raw);
        while (pre > 0u && (raw[pre - 1u] == '\n' || raw[pre - 1u] == ' ')) pre--;
        if (pre > 0u) ig_str_buf_append(out_prose, raw, pre);
        if (code_end) {
            const char *after = code_end + 3;
            while (*after == '\n' || *after == '\r' || *after == ' ') after++;
            if (*after) {
                if (out_prose->len > 0u) ig_str_buf_append_cstr(out_prose, "\n\n");
                ig_str_buf_append_cstr(out_prose, after);
            }
        }
    } else if (strstr(raw, "void on_mount")) {
        if (!strstr(raw, "#include")) ig_str_buf_append_cstr(out_code, "#include <igni/short.h>\n\n");
        ig_str_buf_append_cstr(out_code, raw);
        act->has_code = true;
        ig_str_buf_append_cstr(out_prose, "Generated pure C11 UI code and compiled it live into the Workbench stage.");
    } else {
        ig_str_buf_append_cstr(out_prose, raw);
    }

    if (site_str_icontains(raw, "set_breakpoint=xs") || site_str_icontains(raw, "\"breakpoint\":\"xs\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_XS;
    } else if (site_str_icontains(raw, "set_breakpoint=sm") || site_str_icontains(raw, "\"breakpoint\":\"sm\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_SM;
    } else if (site_str_icontains(raw, "set_breakpoint=md") || site_str_icontains(raw, "\"breakpoint\":\"md\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_MD;
    } else if (site_str_icontains(raw, "set_breakpoint=lg") || site_str_icontains(raw, "\"breakpoint\":\"lg\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_LG;
    } else if (site_str_icontains(raw, "set_breakpoint=full") || site_str_icontains(raw, "\"breakpoint\":\"full\"")) {
        act->set_bp = true; act->bp = IG_WB_BP_FULL;
    }
    if (site_str_icontains(raw, "open_ab_review"))  act->open_ab      = true;
    if (site_str_icontains(raw, "resolve_pins"))    act->resolve_pins = true;
    if (site_str_icontains(raw, "switch_theme=light")) {
        act->set_theme = true; act->theme_dark = false;
    } else if (site_str_icontains(raw, "switch_theme=dark")) {
        act->set_theme = true; act->theme_dark = true;
    }
}

/* ==================== Pure ISO C11 JSON Helpers for Multi-Turn Tool Calls ==================== */

static inline void studio_json_append_escaped(ig_str_buf_t *out, const char *s) {
    if (!out) return;
    ig_str_buf_append_cstr(out, "\"");
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if (c == '"')       ig_str_buf_append_cstr(out, "\\\"");
            else if (c == '\\') ig_str_buf_append_cstr(out, "\\\\");
            else if (c == '\b') ig_str_buf_append_cstr(out, "\\b");
            else if (c == '\f') ig_str_buf_append_cstr(out, "\\f");
            else if (c == '\n') ig_str_buf_append_cstr(out, "\\n");
            else if (c == '\r') ig_str_buf_append_cstr(out, "\\r");
            else if (c == '\t') ig_str_buf_append_cstr(out, "\\t");
            else if (c < 0x20u) {
                char esc[8];
                snprintf(esc, sizeof(esc), "\\u%04x", (unsigned)c);
                ig_str_buf_append_cstr(out, esc);
            } else {
                char ch = (char)c;
                ig_str_buf_append(out, &ch, 1u);
            }
        }
    }
    ig_str_buf_append_cstr(out, "\"");
}

static inline const char *studio_json_skip_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}

static inline const char *studio_json_skip_string(const char *p) {
    if (!p || *p != '"') return p;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p += 2;
        else p++;
    }
    return (*p == '"') ? (p + 1) : p;
}

static inline const char *studio_json_skip_value(const char *p, int depth) {
    if (!p || depth > 16) return p;
    p = studio_json_skip_ws(p);
    if (*p == '"') return studio_json_skip_string(p);
    if (*p == '{' || *p == '[') {
        char close_c = (*p == '{') ? '}' : ']';
        p++;
        while (*p && *p != close_c) {
            p = studio_json_skip_ws(p);
            if (*p == close_c) break;
            if (*p == '"') p = studio_json_skip_string(p);
            else if (*p == '{' || *p == '[') p = studio_json_skip_value(p, depth + 1);
            else p++;
        }
        return (*p == close_c) ? (p + 1) : p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') p++;
    return p;
}

/* Find top-level key inside a JSON object, returning pointer to its value */
static inline const char *studio_json_find_key(const char *json, const char *key) {
    if (!json || !key || !key[0]) return NULL;
    const char *p = studio_json_skip_ws(json);
    if (*p != '{') return NULL;
    p++;
    size_t klen = strlen(key);
    while (*p) {
        p = studio_json_skip_ws(p);
        if (*p == '}' || !*p) return NULL;
        if (*p == ',') { p++; continue; }
        if (*p != '"') return NULL;
        const char *kstart = p + 1;
        const char *kend   = studio_json_skip_string(p);
        size_t actual_len  = (kend > kstart) ? (size_t)(kend - kstart - 1) : 0u;
        bool match         = (actual_len == klen && strncmp(kstart, key, klen) == 0);
        p = studio_json_skip_ws(kend);
        if (*p != ':') return NULL;
        p = studio_json_skip_ws(p + 1);
        if (match) return p;
        p = studio_json_skip_value(p, 0);
    }
    return NULL;
}

static inline int studio_hex_val(char c) {
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return 10 + (int)(c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (int)(c - 'A');
    return -1;
}

static inline bool studio_json_get_string(const char *json, const char *key, ig_str_buf_t *out) {
    if (!out) return false;
    ig_str_buf_set_cstr(out, "");
    const char *p = studio_json_find_key(json, key);
    if (!p || *p != '"') return false;
    p++;
    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            if (!*p) break;
            char ch = *p++;
            if (ch == '"')       ig_str_buf_append(out, "\"", 1u);
            else if (ch == '\\') ig_str_buf_append(out, "\\", 1u);
            else if (ch == '/')  ig_str_buf_append(out, "/", 1u);
            else if (ch == 'b')  ig_str_buf_append(out, "\b", 1u);
            else if (ch == 'f')  ig_str_buf_append(out, "\f", 1u);
            else if (ch == 'n')  ig_str_buf_append(out, "\n", 1u);
            else if (ch == 'r')  ig_str_buf_append(out, "\r", 1u);
            else if (ch == 't')  ig_str_buf_append(out, "\t", 1u);
            else if (ch == 'u' && p[0] && p[1] && p[2] && p[3]) {
                int h0 = studio_hex_val(p[0]), h1 = studio_hex_val(p[1]);
                int h2 = studio_hex_val(p[2]), h3 = studio_hex_val(p[3]);
                if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                    uint32_t cp = (uint32_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                    p += 4;
                    char u8[4];
                    size_t n = 0u;
                    if (cp < 0x80u) {
                        u8[n++] = (char)cp;
                    } else if (cp < 0x800u) {
                        u8[n++] = (char)(0xC0u | (cp >> 6));
                        u8[n++] = (char)(0x80u | (cp & 0x3Fu));
                    } else {
                        u8[n++] = (char)(0xE0u | (cp >> 12));
                        u8[n++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                        u8[n++] = (char)(0x80u | (cp & 0x3Fu));
                    }
                    ig_str_buf_append(out, u8, n);
                }
            } else {
                ig_str_buf_append(out, &ch, 1u);
            }
        } else {
            ig_str_buf_append(out, p, 1u);
            p++;
        }
    }
    return true;
}

static inline bool studio_json_get_int(const char *json, const char *key, int32_t *out) {
    if (!out) return false;
    const char *p = studio_json_find_key(json, key);
    if (!p) return false;
    if (*p == '"') p++;
    bool neg = false;
    if (*p == '-') { neg = true; p++; }
    if (*p < '0' || *p > '9') return false;
    int64_t val = 0;
    while (*p >= '0' && *p <= '9') {
        val = val * 10 + (int64_t)(*p - '0');
        if (val > 100000000LL) break;
        p++;
    }
    *out = (int32_t)(neg ? -val : val);
    return true;
}

#endif /* IGNI_FLAGSHIP_SITE_STUDIO_AI_H */
