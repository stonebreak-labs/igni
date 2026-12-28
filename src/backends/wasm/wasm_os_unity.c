/*
 * Igni v0.5.0 — Opt-In WASM OS / Temporal / Persistent-Signal Unity Archive Member
 *
 * Kept separate from wasm_opt_unity.c inside libigni_wasm_os.a because
 * ig_wasm_os.c exports __attribute__((export_name(...))) JS callback roots;
 * isolating it guarantees minimal apps (site/igni_hello.wasm) never extract
 * or export OS/notification/prefs symbols when unused.
 */

#include "ig_wasm_os.c"
#include "../../core/ig_psig.c"
