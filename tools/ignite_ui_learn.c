/*
 * bin/ignite-ui-learn — Pure-C11 Failure-to-Guardrail Ledger & Proposal CLI
 *
 * Ingests --json failures from ignite-ui-lint, ignite-ui-verify, and
 * ignite-ui-audit into a deduplicated JSONL ledger, then proposes concrete
 * SKILL.md guardrails and regression tests.
 *
 * Usage:
 *   ignite-ui-learn ingest <json-file|-> [--ledger <path>] [--json]
 *   ignite-ui-learn propose [--ledger <path>] [--json]
 */
#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_EVENTS 1024
#define MAX_GROUPS 128

typedef struct {
    char source[32];  /* lint | verify | audit */
    char rule[64];
    char pattern[256];
    char fix[256];
    int  occurrences;
} learn_rec_t;

static void json_str(const char *s, FILE *fp) {
    fputc('"', fp);
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            if (*p == '"' || *p == '\\') { fputc('\\', fp); fputc((int)*p, fp); }
            else if (*p == '\n')         fputs("\\n", fp);
            else if (*p == '\r')         fputs("\\r", fp);
            else if (*p == '\t')         fputs("\\t", fp);
            else if (*p < 0x20u)         fprintf(fp, "\\u%04x", (unsigned)*p);
            else                         fputc((int)*p, fp);
        }
    }
    fputc('"', fp);
}

static char *read_all_stream(FILE *fp, size_t *out_len) {
    size_t cap = 4096u, len = 0u;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    for (;;) {
        if (len + 2048u > cap) {
            cap *= 2u;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        size_t r = fread(buf + len, 1u, 2048u, fp);
        len += r;
        if (r < 2048u) break;
    }
    buf[len] = '\0';
    if (out_len) *out_len = len;
    return buf;
}

static bool extract_field_in_obj(const char *obj, const char *end, const char *key,
                                 char *out, size_t cap) {
    out[0] = '\0';
    char pat[80];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = obj;
    while (p < end) {
        const char *hit = strstr(p, pat);
        if (!hit || hit >= end) return false;
        const char *q = hit + strlen(pat);
        while (q < end && isspace((unsigned char)*q)) q++;
        if (q < end && *q == ':') {
            q++;
            while (q < end && isspace((unsigned char)*q)) q++;
            if (q < end && *q == '"') {
                q++;
                size_t pos = 0u;
                while (q < end && *q && *q != '"') {
                    if (*q == '\\' && q + 1 < end) {
                        q++;
                        char ch = *q;
                        if (ch == 'n') ch = ' ';
                        else if (ch == 't') ch = ' ';
                        if (pos + 1u < cap) out[pos++] = ch;
                    } else {
                        if (pos + 1u < cap) out[pos++] = *q;
                    }
                    q++;
                }
                out[pos] = '\0';
                return true;
            }
        }
        p = hit + 1;
    }
    return false;
}

static int parse_input_failures(const char *txt, learn_rec_t *out, int max_out) {
    int n = 0;
    const char *p = txt;

    /* 1. Scan lint findings: {"file":...,"rule":...,"message":...,"fix":...} */
    const char *arr = strstr(txt, "\"findings\"");
    if (arr) {
        p = arr;
        while (n < max_out && (p = strchr(p, '{')) != NULL) {
            const char *end = strchr(p, '}');
            if (!end) break;
            char rule[64], msg[256], fix[256];
            if (extract_field_in_obj(p, end, "rule", rule, sizeof(rule)) && rule[0]) {
                extract_field_in_obj(p, end, "message", msg, sizeof(msg));
                extract_field_in_obj(p, end, "fix", fix, sizeof(fix));
                snprintf(out[n].source, sizeof(out[n].source), "lint");
                snprintf(out[n].rule, sizeof(out[n].rule), "%s", rule);
                snprintf(out[n].pattern, sizeof(out[n].pattern), "%s", msg[0] ? msg : rule);
                snprintf(out[n].fix, sizeof(out[n].fix), "%s", fix);
                out[n].occurrences = 1;
                n++;
            }
            p = end + 1;
        }
    }

    /* 2. Scan runtime audit issues: {"code":...,"detail":...} */
    const char *iss = strstr(txt, "\"issues\"");
    if (iss) {
        p = iss;
        while (n < max_out && (p = strchr(p, '{')) != NULL) {
            const char *end = strchr(p, '}');
            if (!end) break;
            char code[64], detail[256];
            if (extract_field_in_obj(p, end, "code", code, sizeof(code)) && code[0]) {
                extract_field_in_obj(p, end, "detail", detail, sizeof(detail));
                snprintf(out[n].source, sizeof(out[n].source), "audit");
                snprintf(out[n].rule, sizeof(out[n].rule), "%s", code);
                snprintf(out[n].pattern, sizeof(out[n].pattern), "%s", detail[0] ? detail : code);
                snprintf(out[n].fix, sizeof(out[n].fix),
                         "Fix runtime %s violation and re-run ignite-ui-audit + ignite-ui-verify.", code);
                out[n].occurrences = 1;
                n++;
            }
            p = end + 1;
        }
    }

    /* 3. Scan verify failures: {"id":...,"error":...} or ignite-ui-audit routes with ok:false */
    const char *fails = strstr(txt, "\"failures\"");
    if (fails) {
        p = fails;
        while (n < max_out && (p = strchr(p, '{')) != NULL) {
            const char *end = strchr(p, '}');
            if (!end) break;
            char id[128], rule[64], msg[256];
            if (extract_field_in_obj(p, end, "id", id, sizeof(id)) && id[0]) {
                if (!extract_field_in_obj(p, end, "rule", rule, sizeof(rule)) || !rule[0]) {
                    snprintf(rule, sizeof(rule), "VERIFY_MATRIX_FAIL");
                }
                extract_field_in_obj(p, end, "message", msg, sizeof(msg));
                snprintf(out[n].source, sizeof(out[n].source), "verify");
                snprintf(out[n].rule, sizeof(out[n].rule), "%s", rule);
                snprintf(out[n].pattern, sizeof(out[n].pattern), "%s", msg[0] ? msg : id);
                snprintf(out[n].fix, sizeof(out[n].fix),
                         "Reproduce failed matrix case '%s' with --audit-json and fix root layout/WCAG cause.", id);
                out[n].occurrences = 1;
                n++;
            }
            p = end + 1;
        }
    }

    const char *routes = strstr(txt, "\"routes\"");
    if (routes) {
        p = routes;
        while (n < max_out && (p = strchr(p, '{')) != NULL) {
            const char *end = strchr(p, '}');
            if (!end) break;
            char rname[128];
            if (extract_field_in_obj(p, end, "route", rname, sizeof(rname))) {
                bool r_fail = false;
                const char *okf = strstr(p, "\"ok\":false");
                if (okf && okf < end) r_fail = true;
                if (r_fail) {
                    const char *rt_f = strstr(p, "\"roundtrip_ok\":false");
                    const char *fl_f = strstr(p, "\"flicker_ok\":false");
                    const char *rule = (rt_f && rt_f < end) ? "THEME_ROUNDTRIP_DRIFT"
                                     : (fl_f && fl_f < end) ? "STEADY_CURSOR_FLICKER"
                                     : "AUDIT_ROUTE_FAIL";
                    snprintf(out[n].source, sizeof(out[n].source), "audit");
                    snprintf(out[n].rule, sizeof(out[n].rule), "%s", rule);
                    snprintf(out[n].pattern, sizeof(out[n].pattern), "route %s failed %s", rname, rule);
                    snprintf(out[n].fix, sizeof(out[n].fix),
                             "Inspect route '%s' with ignite-ui-ctl and enforce atomic theme/zero-flicker invariants.",
                             rname);
                    out[n].occurrences = 1;
                    n++;
                }
            }
            p = end + 1;
        }
    }

    return n;
}

static int load_ledger(const char *path, learn_rec_t *recs, int max_recs) {
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    char line[2048];
    int n = 0;
    while (n < max_recs && fgets(line, (int)sizeof(line), fp)) {
        const char *end = line + strlen(line);
        learn_rec_t r;
        memset(&r, 0, sizeof(r));
        if (!extract_field_in_obj(line, end, "rule", r.rule, sizeof(r.rule)) || !r.rule[0]) continue;
        extract_field_in_obj(line, end, "source", r.source, sizeof(r.source));
        extract_field_in_obj(line, end, "pattern", r.pattern, sizeof(r.pattern));
        extract_field_in_obj(line, end, "fix", r.fix, sizeof(r.fix));
        r.occurrences = 1;
        recs[n++] = r;
    }
    fclose(fp);
    return n;
}

static bool record_exists(const learn_rec_t *recs, int n, const learn_rec_t *cand) {
    for (int i = 0; i < n; i++) {
        if (strcmp(recs[i].rule, cand->rule) == 0 &&
            strcmp(recs[i].pattern, cand->pattern) == 0) {
            return true;
        }
    }
    return false;
}

static void suggest_skill_and_test(const char *rule,
                                   const char **out_skill,
                                   const char **out_guardrail,
                                   const char **out_test) {
    if (strcmp(rule, "RAW_FIXED_PX") == 0 || strcmp(rule, "RAW_PIXEL_BP") == 0) {
        *out_skill     = "skills/ignite-ui-craft/SKILL.md";
        *out_guardrail = "Express all layout dimensions in iui_rem()/iui_pct()/iui_grow() and breakpoints via iui_breakpoint() — never raw pixels > 6px.";
        *out_test      = "Add ignite-ui-verify matrix check at 310x620 @ 20px font + ignite-ui-lint --json gate.";
    } else if (strcmp(rule, "ICON_BTN_NO_A11Y") == 0 || strcmp(rule, "A11Y_LABEL_EMPTY") == 0) {
        *out_skill     = "skills/ignite-ui-components/SKILL.md";
        *out_guardrail = "Every IUI_ICON_BUTTON and interactive control MUST specify a non-empty .a11y_label.";
        *out_test      = "Add ignite-ui-lint ICON_BTN_NO_A11Y + headless --audit-json regression check.";
    } else if (strcmp(rule, "RAW_COLOR_LIT") == 0 || strcmp(rule, "DIM_FG_MUTED") == 0 ||
               strcmp(rule, "CONTRAST_LOW") == 0 || strcmp(rule, "THEME_ROUNDTRIP_DRIFT") == 0) {
        *out_skill     = "skills/ignite-ui-craft/SKILL.md";
        *out_guardrail = "Use semantic IUI_TOK_* tokens and iui_tone_t only; never hardcode colors or fg_muted on readable text.";
        *out_test      = "Add ignite-ui-ctl roundtrip-theme (<= 0.0001%) and dark/light --audit-json assertions.";
    } else if (strcmp(rule, "STEADY_CURSOR_FLICKER") == 0) {
        *out_skill     = "skills/ignite-ui-testing/SKILL.md";
        *out_guardrail = "Assert 0 steady-cursor consecutive-frame hash changes via ignite-ui-ctl check-flicker.";
        *out_test      = "Add ignite-ui-ctl check-flicker 5 to interactive journey suite.";
    } else if (strcmp(rule, "OVERFLOW_X") == 0 || strcmp(rule, "CHILD_OVERFLOW_X") == 0 ||
               strcmp(rule, "CHILD_OVERFLOW_Y") == 0 || strcmp(rule, "TEXT_OVERFLOW") == 0 ||
               strcmp(rule, "SIBLING_OVERLAP") == 0) {
        *out_skill     = "skills/ignite-ui-craft/SKILL.md";
        *out_guardrail = "Enable .wrap = true on primary text/rows, .overflow = IUI_TEXT_ELLIPSIS on single-line cells, and .auto_gutter = true on scroll containers.";
        *out_test      = "Add 310x620 @ 20px viewport case to ignite-ui-verify matrix.";
    } else {
        *out_skill     = "skills/ignite-ui-testing/SKILL.md";
        *out_guardrail = "Enforce failing rule mechanically via ignite-ui-lint / ignite-ui-audit before handoff.";
        *out_test      = "Add focused regression test reproducing the captured JSON failure.";
    }
}

static int cmd_ingest(const char *input_path, const char *ledger_path, bool json) {
    FILE *in = (strcmp(input_path, "-") == 0) ? stdin : fopen(input_path, "rb");
    if (!in) {
        fprintf(stderr, "ignite-ui-learn: unable to open '%s'\n", input_path);
        return 1;
    }
    size_t len = 0u;
    char *txt = read_all_stream(in, &len);
    if (in != stdin) fclose(in);
    if (!txt) return 1;

    static learn_rec_t existing[MAX_EVENTS];
    int ex_n = load_ledger(ledger_path, existing, MAX_EVENTS);

    static learn_rec_t parsed[MAX_EVENTS];
    int parsed_n = parse_input_failures(txt, parsed, MAX_EVENTS);
    free(txt);

    int added = 0;
    int deduped = 0;
    FILE *out = fopen(ledger_path, "a");
    if (!out) {
        fprintf(stderr, "ignite-ui-learn: unable to append ledger '%s'\n", ledger_path);
        return 1;
    }

    long ts = (long)time(NULL);
    for (int i = 0; i < parsed_n; i++) {
        if (record_exists(existing, ex_n, &parsed[i])) {
            deduped++;
            continue;
        }
        if (ex_n < MAX_EVENTS) existing[ex_n++] = parsed[i];
        fprintf(out, "{\"ts\":%ld,\"source\":", ts);
        json_str(parsed[i].source, out);
        fputs(",\"rule\":", out);
        json_str(parsed[i].rule, out);
        fputs(",\"pattern\":", out);
        json_str(parsed[i].pattern, out);
        fputs(",\"fix\":", out);
        json_str(parsed[i].fix, out);
        fputs("}\n", out);
        added++;
    }
    fclose(out);

    if (json) {
        printf("{\"ok\":true,\"ledger\":"); json_str(ledger_path, stdout);
        printf(",\"parsed\":%d,\"added\":%d,\"deduped\":%d,\"total_ledger\":%d}\n",
               parsed_n, added, deduped, ex_n);
    } else {
        printf("ignite-ui-learn ingest: parsed=%d added=%d deduped=%d ledger=%s (total=%d)\n",
               parsed_n, added, deduped, ledger_path, ex_n);
    }
    return 0;
}

static int cmd_propose(const char *ledger_path, bool json) {
    static learn_rec_t recs[MAX_EVENTS];
    int n = load_ledger(ledger_path, recs, MAX_EVENTS);

    static learn_rec_t groups[MAX_GROUPS];
    int gcount = 0;
    for (int i = 0; i < n; i++) {
        int found = -1;
        for (int g = 0; g < gcount; g++) {
            if (strcmp(groups[g].rule, recs[i].rule) == 0) { found = g; break; }
        }
        if (found >= 0) {
            groups[found].occurrences++;
        } else if (gcount < MAX_GROUPS) {
            groups[gcount] = recs[i];
            groups[gcount].occurrences = 1;
            gcount++;
        }
    }

    if (json) {
        printf("{\"ok\":true,\"ledger\":"); json_str(ledger_path, stdout);
        printf(",\"entries\":%d,\"proposals\":[", n);
        for (int g = 0; g < gcount; g++) {
            const char *skill = "", *guard = "", *test = "";
            suggest_skill_and_test(groups[g].rule, &skill, &guard, &test);
            if (g > 0) putchar(',');
            printf("{\"rule\":"); json_str(groups[g].rule, stdout);
            printf(",\"source\":"); json_str(groups[g].source, stdout);
            printf(",\"count\":%d,\"target_skill\":", groups[g].occurrences);
            json_str(skill, stdout);
            printf(",\"guardrail\":"); json_str(guard, stdout);
            printf(",\"regression_test\":"); json_str(test, stdout);
            printf(",\"sample_pattern\":"); json_str(groups[g].pattern, stdout);
            putchar('}');
        }
        printf("]}\n");
        return 0;
    }

    printf("Ignite UI Self-Learning Proposals (ledger=%s, %d entries, %d unique rules):\n",
           ledger_path, n, gcount);
    for (int g = 0; g < gcount; g++) {
        const char *skill = "", *guard = "", *test = "";
        suggest_skill_and_test(groups[g].rule, &skill, &guard, &test);
        printf("\n[%d] Rule: %s (%s, seen %dx)\n", g + 1, groups[g].rule, groups[g].source, groups[g].occurrences);
        printf("    Target Skill:    %s\n", skill);
        printf("    Guardrail Diff:  + %s\n", guard);
        printf("    Regression Test: %s\n", test);
    }
    return 0;
}

int main(int argc, char **argv) {
    const char *cmd         = NULL;
    const char *input_path  = NULL;
    const char *ledger_path = ".ignite-learn.jsonl";
    bool        json        = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ledger") == 0 && i + 1 < argc) {
            ledger_path = argv[++i];
        } else if (strcmp(argv[i], "--json") == 0) {
            json = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage:\n"
                   "  ignite-ui-learn ingest <json-file|-> [--ledger <path>] [--json]\n"
                   "  ignite-ui-learn propose [--ledger <path>] [--json]\n");
            return 0;
        } else if (!cmd) {
            cmd = argv[i];
        } else if (!input_path) {
            input_path = argv[i];
        }
    }

    if (!cmd) {
        fprintf(stderr, "ignite-ui-learn: expected 'ingest' or 'propose'\n");
        return 2;
    }
    if (strcmp(cmd, "ingest") == 0) {
        if (!input_path) {
            fprintf(stderr, "ignite-ui-learn ingest: missing <json-file|->\n");
            return 2;
        }
        return cmd_ingest(input_path, ledger_path, json);
    }
    if (strcmp(cmd, "propose") == 0) {
        return cmd_propose(ledger_path, json);
    }
    fprintf(stderr, "ignite-ui-learn: unknown command '%s'\n", cmd);
    return 2;
}
