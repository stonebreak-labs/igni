/*
 * Igni v0.4.0 — Opt-In Native Linux Release OS Plumbing Bundle
 * Archived into build/release-<cc>/libigni_rel_os.a so stripped `make release` binaries
 * that never call ig_os_* / ig_prefs_* / ig_win_* chrome APIs dead-code-strip both
 * ig_os.c and ig_linux_os.c to 0 bytes while apps that call any OS API pull both in
 * automatically with zero consumer-side changes.
 */

#include "ig_linux_os.c"
#include "../../core/ig_os.c"
#include "../../core/ig_psig.c"
