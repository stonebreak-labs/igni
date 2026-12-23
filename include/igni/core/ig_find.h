#ifndef IGNI_FIND_H
#define IGNI_FIND_H

#include "ig_types.h"
#include "ig_scene.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== Core-First Find-in-Page Service (Ctrl+F / Cmd+F) ====================
 * Opt-in, lazy per-window service living in its own translation unit (`src/core/ig_find.c`).
 * Apps that never call `ig_win_find()` dead-code-strip this entire subsystem to 0 bytes,
 * with zero per-node overhead in the hot SoA layout/style slabs.
 */

typedef struct ig_find ig_find_t;

/* Compact flat match record stored inside ig_find_t (0 B per-node SoA overhead) */
typedef struct {
    ig_node_t node;       /* IG_NODE_TEXT, ig_doc_t editor box, or external source host node */
    uint32_t  start_byte; /* UTF-8 byte offset within node text / doc / virtual item */
    uint32_t  end_byte;   /* exclusive UTF-8 byte offset */
    uint32_t  line_idx;   /* 0-based logical line index (or virtual item index for external sources) */
    uint32_t  source_id;  /* 0 = built-in scene-graph match; >0 = registered external source */
} ig_find_match_t;

/* Callback invoked by custom/virtualized search sources (e.g. IG_VLIST) to emit each match */
typedef void (*ig_find_emit_fn)(ig_find_t *find, ig_node_t host_node,
                                uint32_t start_byte, uint32_t end_byte,
                                uint32_t item_or_line_idx, void *emit_ud);

/* Pluggable external search source (lets virtualized lists/grids join native Ctrl+F navigation) */
typedef struct {
    void (*search)(ig_ctx_t *ctx, const char *query, uint32_t query_len,
                   bool case_sensitive, ig_find_emit_fn emit, void *emit_ud, void *ud);
    void (*reveal)(ig_ctx_t *ctx, const ig_find_match_t *match, void *ud);
    void  *ud;
} ig_find_source_t;

/* Opt-in lazy per-window Find bar (auto-created on first call, auto-disposed with window) */
ig_find_t *ig_win_find(ig_ctx_t *ctx, ig_win_t win);
ig_find_t *ig_win_find_peek(const ig_ctx_t *ctx, ig_win_t win);

/* Lifecycle & visibility */
void        ig_find_open(ig_find_t *find);
void        ig_find_close(ig_find_t *find);
bool        ig_find_is_open(const ig_find_t *find);

/* Query & search options */
void        ig_find_set_query(ig_find_t *find, const char *query);
const char *ig_find_query(const ig_find_t *find);
void        ig_find_set_case_sensitive(ig_find_t *find, bool case_sensitive);
bool        ig_find_case_sensitive(const ig_find_t *find);

/* Match navigation & inspection */
void        ig_find_next(ig_find_t *find);
void        ig_find_prev(ig_find_t *find);
void        ig_find_reindex(ig_find_t *find);
uint32_t    ig_find_match_count(const ig_find_t *find);
int32_t     ig_find_active_index(const ig_find_t *find); /* -1 when 0 matches, else 0..count-1 */
bool        ig_find_get_match(const ig_find_t *find, uint32_t index, ig_find_match_t *out_match);

/* Optional virtualized search source registration (returns non-zero source_id on success) */
uint32_t    ig_find_register_source(ig_find_t *find, const ig_find_source_t *source);
void        ig_find_unregister_source(ig_find_t *find, uint32_t source_id);

#ifdef __cplusplus
}
#endif

#endif /* IGNI_FIND_H */
