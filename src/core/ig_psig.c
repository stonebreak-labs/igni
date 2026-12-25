/*
 * src/core/ig_psig.c — 1-Line Persistent Preference Signals (Pure ISO C11)
 *
 * Bidirectional typed signals backed by ig_prefs_t (XDG_CONFIG_HOME on native,
 * localStorage on WebAssembly). Zero OS headers in core; zero redundant disk
 * flushes on initial mount or unchanged writes; dead-code-stripped to 0 B
 * when unused (excluded from wasm_core_base.c and archived in libigni_wasm_os.a).
 */
#include "ig_internal.h"
#include "ig_os.h"

#include <math.h>
#include <string.h>

typedef struct {
    ig_alloc_t       alloc;
    ig_prefs_t      *prefs;
    ig_prefs_watch_t watch;
    char            *key;
    ig_sig_t         sig;
    ig_val_kind_t    kind;
    bool             mounted;
} ig_psig_bind_t;

static void psig_cleanup(void *ud) {
    ig_psig_bind_t *b = (ig_psig_bind_t *)ud;
    if (!b) return;
    if (b->prefs) {
        ig_prefs_watch_remove(b->prefs, &b->watch);
        b->prefs = NULL;
    }
    ig_alloc_t a = b->alloc;
    ig_mem_free(&a, b->key);
    ig_mem_free(&a, b);
}

static void psig_effect(ig_ctx_t *ctx, void *ud) {
    ig_psig_bind_t *b = (ig_psig_bind_t *)ud;
    if (!ctx || !b || !b->prefs || !b->key) return;

    switch (b->kind) {
        case IG_VAL_BOOL: {
            bool v = ig_sig_get_bool(ctx, b->sig);
            if (!b->mounted) {
                b->mounted = true;
                return;
            }
            if (ig_prefs_has(b->prefs, b->key) && ig_prefs_get_bool(b->prefs, b->key, !v) == v) {
                return;
            }
            if (ig_prefs_set_bool(b->prefs, b->key, v)) {
                (void)ig_prefs_flush(b->prefs);
            }
            break;
        }
        case IG_VAL_I32: {
            int32_t v = ig_sig_get_i32(ctx, b->sig);
            if (!b->mounted) {
                b->mounted = true;
                return;
            }
            if (ig_prefs_has(b->prefs, b->key) && ig_prefs_get_i32(b->prefs, b->key, v ^ 1) == v) {
                return;
            }
            if (ig_prefs_set_i32(b->prefs, b->key, v)) {
                (void)ig_prefs_flush(b->prefs);
            }
            break;
        }
        case IG_VAL_F32: {
            float v = ig_sig_get_f32(ctx, b->sig);
            if (!b->mounted) {
                b->mounted = true;
                return;
            }
            if (ig_prefs_has(b->prefs, b->key)) {
                float p0 = ig_prefs_get_f32(b->prefs, b->key, 0.0f);
                float p1 = ig_prefs_get_f32(b->prefs, b->key, 1.0f);
                if (p0 == p1 && fabsf(p0 - v) <= 1e-6f) return;
            }
            if (ig_prefs_set_f32(b->prefs, b->key, v)) {
                (void)ig_prefs_flush(b->prefs);
            }
            break;
        }
        case IG_VAL_STR: {
            const char *v = ig_sig_get_str(ctx, b->sig);
            if (!b->mounted) {
                b->mounted = true;
                return;
            }
            const char *nv = v ? v : "";
            if (ig_prefs_has(b->prefs, b->key)) {
                const char *cur = ig_prefs_get_str(b->prefs, b->key, NULL);
                if (cur && strcmp(cur, nv) == 0) return;
            }
            if (ig_prefs_set_str(b->prefs, b->key, nv)) {
                (void)ig_prefs_flush(b->prefs);
            }
            break;
        }
        default:
            break;
    }
}

static void psig_attach(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key,
                        ig_sig_t sig, ig_val_kind_t kind) {
    if (!ctx || !prefs || !key || !key[0] || ig_sig_is_null(sig)) return;
    ig_psig_bind_t *b = (ig_psig_bind_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_psig_bind_t));
    if (!b) return;
    b->alloc = ctx->alloc;
    b->prefs = prefs;
    b->key   = ig_strdup_alloc(&ctx->alloc, key);
    b->sig   = sig;
    b->kind  = kind;
    if (!b->key) {
        ig_mem_free(&ctx->alloc, b);
        return;
    }
    ig_prefs_watch_add(prefs, &b->watch, &b->prefs);
    ig_on_cleanup(ctx, psig_cleanup, b);
    ig_effect_create(ctx, psig_effect, b);
}

ig_sig_bool_t ig_psig_bool(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, bool default_val) {
    bool init = (prefs && key && ig_prefs_has(prefs, key))
              ? ig_prefs_get_bool(prefs, key, default_val)
              : default_val;
    ig_sig_bool_t s = ig_tsig_bool(ctx, init);
    psig_attach(ctx, prefs, key, s.sig, IG_VAL_BOOL);
    return s;
}

ig_sig_i32_t ig_psig_i32(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, int32_t default_val) {
    int32_t init = (prefs && key && ig_prefs_has(prefs, key))
                 ? ig_prefs_get_i32(prefs, key, default_val)
                 : default_val;
    ig_sig_i32_t s = ig_tsig_i32(ctx, init);
    psig_attach(ctx, prefs, key, s.sig, IG_VAL_I32);
    return s;
}

ig_sig_f32_t ig_psig_f32(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, float default_val) {
    float init = (prefs && key && ig_prefs_has(prefs, key))
               ? ig_prefs_get_f32(prefs, key, default_val)
               : default_val;
    ig_sig_f32_t s = ig_tsig_f32(ctx, init);
    psig_attach(ctx, prefs, key, s.sig, IG_VAL_F32);
    return s;
}

ig_sig_str_t ig_psig_str(ig_ctx_t *ctx, ig_prefs_t *prefs, const char *key, const char *default_val) {
    const char *init = (prefs && key && ig_prefs_has(prefs, key))
                     ? ig_prefs_get_str(prefs, key, default_val ? default_val : "")
                     : (default_val ? default_val : "");
    ig_sig_str_t s = ig_tsig_str(ctx, init);
    psig_attach(ctx, prefs, key, s.sig, IG_VAL_STR);
    return s;
}
