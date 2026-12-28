/*
 * tools/gen_site_copy_blob.h — Build-time DEFLATE packer for Flagship Site static prose,
 * C11 snippets, and pointer tables (`examples/flagship_site/site_copy_data.h`).
 *
 * Included by `tools/gen_site_data_blob.c`.
 *   - On WASM (`#ifdef __wasm__`): includes `site_copy_data.h` directly so `-fdata-sections`
 *     + `--gc-sections` keeps each lazy route chunk strictly isolated (`0 B` cross-chunk leak).
 *   - On Native (`#ifndef __wasm__`): packs all 767 strings into one suffix-deduplicated,
 *     4-way byte-shuffled RFC 1951 DEFLATE stream inflated lazily once into `.bss`.
 */
#ifndef IGNI_GEN_SITE_COPY_BLOB_H
#define IGNI_GEN_SITE_COPY_BLOB_H

#include "../examples/flagship_site/site_copy_data.h"

enum {
    SC_IDX_HOME_PLAY        = 0,
    SC_CNT_HOME_PLAY        = HOME_PLAY_PRESET_COUNT,

    SC_IDX_PEER_META        = SC_IDX_HOME_PLAY + SC_CNT_HOME_PLAY,
    SC_CNT_PEER_META        = SITE_PEER_COUNT * 3u,

    SC_IDX_PEER_ROWS        = SC_IDX_PEER_META + SC_CNT_PEER_META,
    SC_CNT_PEER_ROWS        = SITE_PEER_COUNT * 21u,

    SC_IDX_MAN_REFS         = SC_IDX_PEER_ROWS + SC_CNT_PEER_ROWS,
    SC_CNT_MAN_REFS         = MANIFESTO_REF_COUNT * 5u,

    SC_IDX_MAN_IGNI_ROWS    = SC_IDX_MAN_REFS + SC_CNT_MAN_REFS,
    SC_CNT_MAN_IGNI_ROWS    = MANIFESTO_IGNI_ROW_COUNT * 3u,

    SC_IDX_MAN_SHIPPED      = SC_IDX_MAN_IGNI_ROWS + SC_CNT_MAN_IGNI_ROWS,
    SC_CNT_MAN_SHIPPED      = 5u,

    SC_IDX_MAN_NEXT         = SC_IDX_MAN_SHIPPED + SC_CNT_MAN_SHIPPED,
    SC_CNT_MAN_NEXT         = 4u,

    SC_IDX_MAN_SC_TITLES    = SC_IDX_MAN_NEXT + SC_CNT_MAN_NEXT,
    SC_CNT_MAN_SC_TITLES    = 4u,

    SC_IDX_MAN_SC_BODIES    = SC_IDX_MAN_SC_TITLES + SC_CNT_MAN_SC_TITLES,
    SC_CNT_MAN_SC_BODIES    = 4u,

    SC_IDX_MAN_C11_XP       = SC_IDX_MAN_SC_BODIES + SC_CNT_MAN_SC_BODIES,
    SC_CNT_MAN_C11_XP       = 3u * 2u,

    SC_IDX_MAN_PROSE        = SC_IDX_MAN_C11_XP + SC_CNT_MAN_C11_XP,
    SC_CNT_MAN_PROSE        = 18u,

    SC_IDX_AI_CHIPS         = SC_IDX_MAN_PROSE + SC_CNT_MAN_PROSE,
    SC_CNT_AI_CHIPS         = 3u,

    SC_IDX_AI_SNIPPETS      = SC_IDX_AI_CHIPS + SC_CNT_AI_CHIPS,
    SC_CNT_AI_SNIPPETS      = 3u,

    SC_IDX_AI_TITLES        = SC_IDX_AI_SNIPPETS + SC_CNT_AI_SNIPPETS,
    SC_CNT_AI_TITLES        = 3u,

    SC_IDX_AI_STEP0         = SC_IDX_AI_TITLES + SC_CNT_AI_TITLES,
    SC_CNT_AI_STEP0         = 3u * 5u,

    SC_IDX_AI_STEP1         = SC_IDX_AI_STEP0 + SC_CNT_AI_STEP0,
    SC_CNT_AI_STEP1         = 4u,

    SC_IDX_AI_THREAD_PROPS  = SC_IDX_AI_STEP1 + SC_CNT_AI_STEP1,
    SC_CNT_AI_THREAD_PROPS  = 9u * 4u,

    SC_IDX_AI_STEP_PROPS    = SC_IDX_AI_THREAD_PROPS + SC_CNT_AI_THREAD_PROPS,
    SC_CNT_AI_STEP_PROPS    = 8u * 4u,

    SC_IDX_AI_COMP_PROPS    = SC_IDX_AI_STEP_PROPS + SC_CNT_AI_STEP_PROPS,
    SC_CNT_AI_COMP_PROPS    = 9u * 4u,

    SC_IDX_AI_AGENT_PROPS   = SC_IDX_AI_COMP_PROPS + SC_CNT_AI_COMP_PROPS,
    SC_CNT_AI_AGENT_PROPS   = 9u * 4u,

    SC_IDX_AI_REF_CODES     = SC_IDX_AI_AGENT_PROPS + SC_CNT_AI_AGENT_PROPS,
    SC_CNT_AI_REF_CODES     = 4u,

    SC_IDX_BENCH_MR         = SC_IDX_AI_REF_CODES + SC_CNT_AI_REF_CODES,
    SC_CNT_BENCH_MR         = 12u * 3u,

    SC_IDX_BENCH_TR         = SC_IDX_BENCH_MR + SC_CNT_BENCH_MR,
    SC_CNT_BENCH_TR         = 6u * 4u,

    SC_IDX_BENCH_CR         = SC_IDX_BENCH_TR + SC_CNT_BENCH_TR,
    SC_CNT_BENCH_CR         = 7u * 4u,

    SC_IDX_BENCH_COPY       = SC_IDX_BENCH_CR + SC_CNT_BENCH_CR,
    SC_CNT_BENCH_COPY       = 15u,

    SC_IDX_HOME_CLI_CMD     = SC_IDX_BENCH_COPY + SC_CNT_BENCH_COPY,
    SC_CNT_HOME_CLI_CMD     = IG_BENCH_TOOL_COUNT,

    SC_IDX_HOME_CLI_DESC    = SC_IDX_HOME_CLI_CMD + SC_CNT_HOME_CLI_CMD,
    SC_CNT_HOME_CLI_DESC    = IG_BENCH_TOOL_COUNT,

    SC_IDX_HOME_CLI_LOOPS   = SC_IDX_HOME_CLI_DESC + SC_CNT_HOME_CLI_DESC,
    SC_CNT_HOME_CLI_LOOPS   = 3u * 2u,

    SC_IDX_HOME_COPY        = SC_IDX_HOME_CLI_LOOPS + SC_CNT_HOME_CLI_LOOPS,
    SC_CNT_HOME_COPY        = 36u,

    SC_IDX_DOCS_CMDS        = SC_IDX_HOME_COPY + SC_CNT_HOME_COPY,
    SC_CNT_DOCS_CMDS        = 4u,

    SC_IDX_DOCS_DESCS       = SC_IDX_DOCS_CMDS + SC_CNT_DOCS_CMDS,
    SC_CNT_DOCS_DESCS       = 4u,

    SC_IDX_DOCS_BR          = SC_IDX_DOCS_DESCS + SC_CNT_DOCS_DESCS,
    SC_CNT_DOCS_BR          = 16u,

    SC_IDX_DOCS_SRCS        = SC_IDX_DOCS_BR + SC_CNT_DOCS_BR,
    SC_CNT_DOCS_SRCS        = 2u,

    SC_IDX_ICON_NAMES       = SC_IDX_DOCS_SRCS + SC_CNT_DOCS_SRCS,
    SC_CNT_ICON_NAMES       = 65u,

    SC_IDX_SWAMP_LYRICS     = SC_IDX_ICON_NAMES + SC_CNT_ICON_NAMES,
    SC_CNT_SWAMP_LYRICS     = 5u * 5u,

    SC_IDX_CW_COPY          = SC_IDX_SWAMP_LYRICS + SC_CNT_SWAMP_LYRICS,
    SC_CNT_CW_COPY          = 52u,

    SC_TOTAL_STRS           = SC_IDX_CW_COPY + SC_CNT_CW_COPY
};

static void sc_bind_props_(strpool_t *sp, uint32_t *dst, const site_comp_prop_t *p, uint32_t n) {
    for (uint32_t i = 0u; i < n; i++) {
        ig_sp_bind(sp, &dst[i * 4u + 0u], p[i].name,    IG_SP_DOM_IDENT);
        ig_sp_bind(sp, &dst[i * 4u + 1u], p[i].type,    IG_SP_DOM_IDENT);
        ig_sp_bind(sp, &dst[i * 4u + 2u], p[i].def_val, IG_SP_DOM_IDENT);
        ig_sp_bind(sp, &dst[i * 4u + 3u], p[i].desc,    IG_SP_DOM_PROSE);
    }
}

static void sc_bind_all_copy_(strpool_t *sp_ptr, uint32_t *offs) {
    for (uint32_t i = 0u; i < HOME_PLAY_PRESET_COUNT; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_PLAY + i], k_sc_home_play_src[i], IG_SP_DOM_CODE);
    }
    for (uint32_t i = 0u; i < SITE_PEER_COUNT; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_PEER_META + i * 3u + 0u], k_sc_peer_meta[i].pill,       IG_SP_DOM_META);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_PEER_META + i * 3u + 1u], k_sc_peer_meta[i].header,     IG_SP_DOM_META);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_PEER_META + i * 3u + 2u], k_sc_peer_meta[i].a11y_label, IG_SP_DOM_PROSE);
        for (uint32_t j = 0u; j < 21u; j++) {
            ig_sp_bind(sp_ptr, &offs[SC_IDX_PEER_ROWS + i * 21u + j], k_sc_peer_rows[i][j], IG_SP_DOM_PROSE);
        }
    }
    for (uint32_t i = 0u; i < MANIFESTO_REF_COUNT; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_REFS + i * 5u + 0u], k_sc_manifesto_refs[i].sym,       IG_SP_DOM_META);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_REFS + i * 5u + 1u], k_sc_manifesto_refs[i].short_lbl, IG_SP_DOM_META);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_REFS + i * 5u + 2u], k_sc_manifesto_refs[i].title,     IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_REFS + i * 5u + 3u], k_sc_manifesto_refs[i].note,      IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_REFS + i * 5u + 4u], k_sc_manifesto_refs[i].url,       IG_SP_DOM_META);
    }
    for (uint32_t i = 0u; i < MANIFESTO_IGNI_ROW_COUNT; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_IGNI_ROWS + i * 3u + 0u], k_sc_man_igni_rows[i].cmd,    IG_SP_DOM_CODE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_IGNI_ROWS + i * 3u + 1u], k_sc_man_igni_rows[i].desc,   IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_IGNI_ROWS + i * 3u + 2u], k_sc_man_igni_rows[i].timing, IG_SP_DOM_META);
    }
    for (uint32_t i = 0u; i < 5u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_SHIPPED + i], k_sc_man_shipped[i], IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_NEXT + i],      k_sc_man_next[i],      IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_SC_TITLES + i], k_sc_man_sc_titles[i], IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_SC_BODIES + i], k_sc_man_sc_bodies[i], IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 3u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_C11_XP + i * 2u + 0u], k_sc_man_c11_xp[i].title, IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_C11_XP + i * 2u + 1u], k_sc_man_c11_xp[i].body,  IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 18u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_MAN_PROSE + i], k_sc_man_prose[i],
                   (i == 17u) ? IG_SP_DOM_CODE : IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 3u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_CHIPS + i],    k_sc_ai_chips[i],    IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_SNIPPETS + i], k_sc_ai_snippets[i], IG_SP_DOM_CODE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_TITLES + i],   k_sc_ai_titles[i],   IG_SP_DOM_META);
        for (uint32_t j = 0u; j < 5u; j++) {
            ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_STEP0 + i * 5u + j], k_sc_ai_step0_chunks[i][j], IG_SP_DOM_CODE);
        }
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_STEP1 + i],     k_sc_ai_step1_chunks[i], IG_SP_DOM_CODE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_AI_REF_CODES + i], k_sc_ai_ref_codes[i],    IG_SP_DOM_CODE);
    }
    sc_bind_props_(sp_ptr, &offs[SC_IDX_AI_THREAD_PROPS], k_sc_ai_thread_props,   9u);
    sc_bind_props_(sp_ptr, &offs[SC_IDX_AI_STEP_PROPS],   k_sc_ai_step_props,     8u);
    sc_bind_props_(sp_ptr, &offs[SC_IDX_AI_COMP_PROPS],   k_sc_ai_composer_props, 9u);
    sc_bind_props_(sp_ptr, &offs[SC_IDX_AI_AGENT_PROPS],  k_sc_ai_agent_props,    9u);

    for (uint32_t i = 0u; i < 36u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_BENCH_MR + i], k_sc_bench_mr[i], IG_SP_DOM_PROSE);
    for (uint32_t i = 0u; i < 24u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_BENCH_TR + i], k_sc_bench_tr[i], IG_SP_DOM_PROSE);
    for (uint32_t i = 0u; i < 28u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_BENCH_CR + i], k_sc_bench_cr[i], IG_SP_DOM_PROSE);
    for (uint32_t i = 0u; i < 15u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_BENCH_COPY + i], k_sc_bench_copy[i], IG_SP_DOM_PROSE);

    for (uint32_t i = 0u; i < IG_BENCH_TOOL_COUNT; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_CLI_CMD + i],  k_sc_home_cli_cmd[i],  IG_SP_DOM_CODE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_CLI_DESC + i], k_sc_home_cli_desc[i], IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 3u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_CLI_LOOPS + i * 2u + 0u], k_sc_home_cli_loops[i].title, IG_SP_DOM_PROSE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_CLI_LOOPS + i * 2u + 1u], k_sc_home_cli_loops[i].body,  IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 36u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_HOME_COPY + i], k_sc_home_copy[i],
                   (i == 4u) ? IG_SP_DOM_CODE : IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_DOCS_CMDS + i],  k_sc_docs_cmds[i],  IG_SP_DOM_CODE);
        ig_sp_bind(sp_ptr, &offs[SC_IDX_DOCS_DESCS + i], k_sc_docs_descs[i], IG_SP_DOM_PROSE);
    }
    for (uint32_t i = 0u; i < 16u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_DOCS_BR + i],   k_sc_docs_br[i],   IG_SP_DOM_PROSE);
    for (uint32_t i = 0u; i < 2u;  i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_DOCS_SRCS + i], k_sc_docs_srcs[i], IG_SP_DOM_CODE);
    for (uint32_t i = 0u; i < 65u; i++) ig_sp_bind(sp_ptr, &offs[SC_IDX_ICON_NAMES + i], k_sc_icon_names[i], IG_SP_DOM_IDENT);
    for (uint32_t i = 0u; i < 5u; i++) {
        for (uint32_t j = 0u; j < 5u; j++) {
            ig_sp_bind(sp_ptr, &offs[SC_IDX_SWAMP_LYRICS + i * 5u + j], k_sc_swamp_lyrics[i][j], IG_SP_DOM_PROSE);
        }
    }
    for (uint32_t i = 0u; i < SC_CNT_CW_COPY; i++) {
        ig_sp_bind(sp_ptr, &offs[SC_IDX_CW_COPY + i], k_sc_cw_copy[i],
                   (i == 9u || i == 12u) ? IG_SP_DOM_CODE : IG_SP_DOM_PROSE);
    }
}

static bool emit_site_copy_blob(const char *out_dir) {
    char path[512], tmp[528];
    snprintf(path, sizeof(path), "%s/site_copy_blob_z.h", out_dir);
    FILE *fp = blob_open_tmp(path, tmp, sizeof(tmp));
    if (!fp) return false;
    fputs(
        "/* AUTO-GENERATED by bin/gen_site_data_blob — DO NOT EDIT BY HAND. */\n"
        "#ifndef IGNI_SITE_COPY_BLOB_Z_H\n"
        "#define IGNI_SITE_COPY_BLOB_Z_H\n\n"
        "#ifdef __wasm__\n"
        "#include \"../../examples/flagship_site/site_copy_data.h\"\n"
        "#define site_copy_ensure_() ((void)0)\n"
        "#define SC_GET_ARR(name)    (k_sc_##name)\n"
        "#else\n"
        "#include \"site_native_master_blob_z.h\"\n"
        "#endif /* !__wasm__ */\n\n"
        "#endif /* IGNI_SITE_COPY_BLOB_Z_H */\n", fp);
    return blob_commit_if_changed(fp, tmp, path);
}

#endif /* IGNI_GEN_SITE_COPY_BLOB_H */
