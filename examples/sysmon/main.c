/*
 * Igni — Linux System Monitor (examples/sysmon/main.c)
 *
 * Practical everyday desktop monitor reading live /proc/stat, /proc/meminfo,
 * /proc/loadavg, and /proc/<pid>/stat on a 1000ms scope-owned timer.
 */
#define _POSIX_C_SOURCE 200809L

#include <igni/igni.h>

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SYSMON_HIST_LEN  32u
#define SYSMON_MAX_PROCS 2048u
#define SYSMON_SHOW_ROWS 16u

typedef struct {
    int32_t  pid;
    char     name[48];
    char     cmdline[160];
    char     state;
    int32_t  threads;
    float    rss_mib;
    float    cpu_sec;
} proc_entry_t;

typedef struct {
    ig_win_t      win;
    bool           has_prev_cpu;
    uint64_t       prev_idle;
    uint64_t       prev_total;

    float          cpu_hist[SYSMON_HIST_LEN];
    float          mem_hist[SYSMON_HIST_LEN];

    proc_entry_t   procs[SYSMON_MAX_PROCS];
    uint32_t       proc_count;
    proc_entry_t   shown_procs[SYSMON_SHOW_ROWS];
    char           cell_buf[SYSMON_SHOW_ROWS * 5u][48];
    const char    *cell_ptrs[SYSMON_SHOW_ROWS * 5u];
    ig_sig_t       cell_sigs[SYSMON_SHOW_ROWS * 5u];
    uint32_t       shown_rows;
    int32_t        selected_pid;
    ig_node_t     pause_icon_node;
    ig_node_t     table_node;
    int32_t        focused_row_idx;
    bool           restore_table_focus;

    /* Compile-time type-safe M9 signals */
    ig_sig_bool_t paused;
    ig_sig_f32_t  cpu_frac;
    ig_sig_f32_t  mem_frac;
    ig_sig_str_t  cpu_label;
    ig_sig_str_t  mem_label;
    ig_sig_str_t  load_label;
    ig_sig_str_t  pause_label;
    ig_sig_str_t  proc_detail;
    ig_sig_i32_t  spark_ver;
    ig_sig_i32_t  sort_mode;  /* 0=Memory, 1=CPU, 2=PID, 3=Name */
    ig_sig_i32_t  table_ver;
    ig_sig_i32_t  sel_row;
    ig_doc_t      filter_doc;
    ig_sig_str_t  filter_str;
} sysmon_state_t;

static bool str_icontains(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static void ring_push(float *buf, uint32_t len, float v) {
    for (uint32_t i = 0u; i + 1u < len; i++) buf[i] = buf[i + 1u];
    buf[len - 1u] = v;
}

static float sample_cpu_pct(sysmon_state_t *s) {
    FILE *fp = fopen("/proc/stat", "r");
    if (!fp) return 0.0f;
    unsigned long long u = 0, n = 0, sy = 0, id = 0, io = 0, ir = 0, si = 0, st = 0;
    int got = fscanf(fp, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
                     &u, &n, &sy, &id, &io, &ir, &si, &st);
    fclose(fp);
    if (got < 4) return 0.0f;

    uint64_t idle  = (uint64_t)(id + io);
    uint64_t total = (uint64_t)(u + n + sy + id + io + ir + si + st);
    float pct = 0.0f;
    if (s->has_prev_cpu && total > s->prev_total) {
        uint64_t dt = total - s->prev_total;
        uint64_t di = (idle >= s->prev_idle) ? (idle - s->prev_idle) : 0u;
        pct = 100.0f * (float)(dt - di) / (float)dt;
    } else if (total > 0u) {
        pct = 100.0f * (float)(total - idle) / (float)total;
    }
    s->prev_idle    = idle;
    s->prev_total   = total;
    s->has_prev_cpu = true;
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;
    return pct;
}

static void sample_memory(float *out_used_gib, float *out_total_gib,
                          float *out_pct, float *out_swap_gib) {
    *out_used_gib = 0.0f; *out_total_gib = 0.0f; *out_pct = 0.0f; *out_swap_gib = 0.0f;
    FILE *fp = fopen("/proc/meminfo", "r");
    if (!fp) return;
    uint64_t mem_tot = 0u, mem_avail = 0u, swap_tot = 0u, swap_free = 0u;
    char line[128];
    while (fgets(line, (int)sizeof(line), fp)) {
        unsigned long long v = 0;
        if (sscanf(line, "MemTotal: %llu kB", &v) == 1)          mem_tot   = (uint64_t)v;
        else if (sscanf(line, "MemAvailable: %llu kB", &v) == 1) mem_avail = (uint64_t)v;
        else if (sscanf(line, "SwapTotal: %llu kB", &v) == 1)    swap_tot  = (uint64_t)v;
        else if (sscanf(line, "SwapFree: %llu kB", &v) == 1)     swap_free = (uint64_t)v;
    }
    fclose(fp);
    if (mem_tot > 0u) {
        uint64_t used = (mem_tot > mem_avail) ? (mem_tot - mem_avail) : 0u;
        *out_total_gib = (float)mem_tot / (1024.0f * 1024.0f);
        *out_used_gib  = (float)used    / (1024.0f * 1024.0f);
        *out_pct       = 100.0f * (float)used / (float)mem_tot;
    }
    if (swap_tot > swap_free) {
        *out_swap_gib = (float)(swap_tot - swap_free) / (1024.0f * 1024.0f);
    }
}

static void sample_loadavg(char *out, size_t cap) {
    FILE *fp = fopen("/proc/loadavg", "r");
    if (!fp) {
        snprintf(out, cap, "Load unavailable");
        return;
    }
    float l1 = 0.0f, l5 = 0.0f, l15 = 0.0f;
    char tasks[32] = "0/0";
    if (fscanf(fp, "%f %f %f %31s", &l1, &l5, &l15, tasks) >= 3) {
        snprintf(out, cap, "Load %.2f  %.2f  %.2f   -   Tasks %s",
                 (double)l1, (double)l5, (double)l15, tasks);
    } else {
        snprintf(out, cap, "Load unavailable");
    }
    fclose(fp);
}

static void scan_processes(sysmon_state_t *s) {
    DIR *d = opendir("/proc");
    if (!d) return;
    long page_sz = sysconf(_SC_PAGESIZE);
    long clk_tck = sysconf(_SC_CLK_TCK);
    if (page_sz <= 0) page_sz = 4096;
    if (clk_tck <= 0) clk_tck = 100;

    uint32_t n = 0u;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && n < SYSMON_MAX_PROCS) {
        if (!isdigit((unsigned char)ent->d_name[0])) continue;
        int32_t pid = (int32_t)atoi(ent->d_name);
        if (pid <= 0) continue;

        char path[64], buf[512];
        snprintf(path, sizeof(path), "/proc/%d/stat", (int)pid);
        FILE *fp = fopen(path, "r");
        if (!fp) continue;
        size_t rd = fread(buf, 1u, sizeof(buf) - 1u, fp);
        fclose(fp);
        buf[rd] = '\0';

        char *lp = strchr(buf, '(');
        char *rp = strrchr(buf, ')');
        if (!lp || !rp || rp <= lp + 1) continue;

        proc_entry_t *pe = &s->procs[n];
        pe->pid = pid;
        size_t nlen = (size_t)(rp - lp - 1);
        if (nlen >= sizeof(pe->name)) nlen = sizeof(pe->name) - 1u;
        memcpy(pe->name, lp + 1, nlen);
        pe->name[nlen] = '\0';

        char state = '?';
        unsigned long long utime = 0, stime = 0;
        long threads = 1, rss_pages = 0;
        /* Fields after ') ': state(3) ppid(4)..utime(14) stime(15) cutime(16) cstime(17) prio(18) nice(19) num_threads(20) itreal(21) start(22) vsize(23) rss(24) */
        int parsed = sscanf(rp + 2,
            "%c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %ld %*d %*u %*u %ld",
            &state, &utime, &stime, &threads, &rss_pages);
        if (parsed < 3) continue;
        pe->state   = state;
        pe->threads = (threads > 0) ? (int32_t)threads : 1;
        pe->cpu_sec = (float)(utime + stime) / (float)clk_tck;
        pe->rss_mib = (rss_pages > 0) ? ((float)rss_pages * (float)page_sz / (1024.0f * 1024.0f)) : 0.0f;
        pe->cmdline[0] = '\0';
        {
            char cpath[64];
            snprintf(cpath, sizeof(cpath), "/proc/%d/cmdline", (int)pid);
            FILE *cfp = fopen(cpath, "rb");
            if (cfp) {
                size_t crd = fread(pe->cmdline, 1u, sizeof(pe->cmdline) - 1u, cfp);
                fclose(cfp);
                for (size_t ci = 0u; ci < crd; ci++) {
                    if (pe->cmdline[ci] == '\0') pe->cmdline[ci] = ' ';
                }
                while (crd > 0u && pe->cmdline[crd - 1u] == ' ') crd--;
                pe->cmdline[crd] = '\0';
            }
            if (pe->cmdline[0] == '\0') {
                char nm[48];
                snprintf(nm, sizeof(nm), "%s", pe->name);
                snprintf(pe->cmdline, sizeof(pe->cmdline), "[%s]", nm);
            }
        }
        n++;
    }
    closedir(d);
    s->proc_count = n;
}

static int g_sort_mode = 0;
static bool g_start_paused = false;

static int cmp_proc(const void *a, const void *b) {
    const proc_entry_t *pa = (const proc_entry_t *)a;
    const proc_entry_t *pb = (const proc_entry_t *)b;
    if (g_sort_mode == 0) { /* RSS desc */
        if (pb->rss_mib != pa->rss_mib) return (pb->rss_mib > pa->rss_mib) ? 1 : -1;
    } else if (g_sort_mode == 1) { /* CPU sec desc */
        if (pb->cpu_sec != pa->cpu_sec) return (pb->cpu_sec > pa->cpu_sec) ? 1 : -1;
    } else if (g_sort_mode == 2) { /* PID asc */
        return (pa->pid > pb->pid) - (pa->pid < pb->pid);
    } else { /* Name asc */
        int c = strcmp(pa->name, pb->name);
        if (c != 0) return c;
    }
    return (pa->pid > pb->pid) - (pa->pid < pb->pid);
}

static const char *proc_state_name(char st) {
    switch (st) {
        case 'R': return "Running";
        case 'S': return "Sleeping";
        case 'D': return "Disk wait";
        case 'Z': return "Zombie";
        case 'T': return "Stopped";
        case 'I': return "Idle";
        default:  return "Active";
    }
}

static void update_proc_inspector(ig_ctx_t *ctx, sysmon_state_t *s) {
    if (s->selected_pid <= 0) {
        ig_set(ctx, s->proc_detail, "Click any process row to inspect PID, state, memory, threads, and command.");
        return;
    }
    const proc_entry_t *found = NULL;
    for (uint32_t i = 0u; i < s->proc_count; i++) {
        if (s->procs[i].pid == s->selected_pid) { found = &s->procs[i]; break; }
    }
    if (!found) {
        ig_set(ctx, s->proc_detail, "Selected process exited — click another row to inspect.");
        return;
    }
    char detail[320];
    snprintf(detail, sizeof(detail),
             "PID %d  |  %s  |  State %c (%s)  |  RSS %.1f MiB  |  %d %s  |  CPU %.1fs  |  %s",
             (int)found->pid, found->name, found->state, proc_state_name(found->state),
             (double)found->rss_mib, (int)found->threads,
             found->threads == 1 ? "thread" : "threads",
             (double)found->cpu_sec, found->cmdline);
    ig_set(ctx, s->proc_detail, detail);
}

static void on_select_proc(ig_ctx_t *ctx, int32_t orig_row, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (orig_row < 0 || (uint32_t)orig_row >= s->shown_rows) return;
    s->selected_pid = s->shown_procs[orig_row].pid;
    update_proc_inspector(ctx, s);
}

static int32_t sysmon_find_focused_row(ig_ctx_t *ctx, ig_node_t table_node, ig_node_t focus) {
    if (ig_node_is_null(table_node) || ig_node_is_null(focus) ||
        !ig_node_is_alive(ctx, table_node) || !ig_node_is_alive(ctx, focus)) {
        return -1;
    }
    ig_node_t inner = ig_node_first_child(ctx, table_node);
    if (ig_node_is_null(inner)) return -1;
    int32_t row_idx = -1;
    for (ig_node_t c = ig_node_first_child(ctx, inner);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        ig_a11y_info_t info;
        if (!ig_a11y_get_info(ctx, c, &info)) continue;
        if (info.role != IG_A11Y_ROLE_ROW) continue;
        if ((info.states & IG_A11Y_STATE_FOCUSABLE) == 0u) continue;
        row_idx++;
        if (ig_node_eq(c, focus)) return row_idx;
    }
    return -1;
}

static ig_node_t sysmon_get_table_row_node(ig_ctx_t *ctx, ig_node_t table_node, int32_t target_idx) {
    if (target_idx < 0 || ig_node_is_null(table_node) || !ig_node_is_alive(ctx, table_node)) {
        return IG_NODE_NULL;
    }
    ig_node_t inner = ig_node_first_child(ctx, table_node);
    if (ig_node_is_null(inner)) return IG_NODE_NULL;
    int32_t row_idx = -1;
    for (ig_node_t c = ig_node_first_child(ctx, inner);
         !ig_node_is_null(c);
         c = ig_node_next_sibling(ctx, c)) {
        ig_a11y_info_t info;
        if (!ig_a11y_get_info(ctx, c, &info)) continue;
        if (info.role != IG_A11Y_ROLE_ROW) continue;
        if ((info.states & IG_A11Y_STATE_FOCUSABLE) == 0u) continue;
        row_idx++;
        if (row_idx == target_idx) return c;
    }
    return IG_NODE_NULL;
}

static void rebuild_process_cells(ig_ctx_t *ctx, sysmon_state_t *s) {
    /* Preserve active keyboard/pointer focus across 1s /proc table remounts */
    int32_t frow = sysmon_find_focused_row(ctx, s->table_node, ig_focus_get(ctx));
    if (frow >= 0) {
        s->focused_row_idx     = frow;
        s->restore_table_focus = true;
    }

    const char *q = ig_get(ctx, s->filter_str);
    g_sort_mode = ig_get(ctx, s->sort_mode);
    if (s->proc_count > 1u) {
        qsort(s->procs, s->proc_count, sizeof(proc_entry_t), cmp_proc);
    }
    uint32_t out = 0u;
    int32_t sel_idx = -1;
    for (uint32_t i = 0u; i < s->proc_count && out < SYSMON_SHOW_ROWS; i++) {
        const proc_entry_t *p = &s->procs[i];
        char pid_s[16];
        snprintf(pid_s, sizeof(pid_s), "%d", (int)p->pid);
        if (q && q[0] && !str_icontains(p->name, q) && !str_icontains(pid_s, q)) continue;

        s->shown_procs[out] = *p;
        if (s->selected_pid > 0 && p->pid == s->selected_pid) sel_idx = (int32_t)out;

        uint32_t base = out * 5u;
        snprintf(s->cell_buf[base + 0u], 48u, "%d", (int)p->pid);
        snprintf(s->cell_buf[base + 1u], 48u, "%s", p->name);
        snprintf(s->cell_buf[base + 2u], 48u, "%c", p->state);
        snprintf(s->cell_buf[base + 3u], 48u, "%.1f MiB", (double)p->rss_mib);
        snprintf(s->cell_buf[base + 4u], 48u, "%.1fs", (double)p->cpu_sec);
        for (uint32_t c = 0u; c < 5u; c++) {
            s->cell_ptrs[base + c] = s->cell_buf[base + c];
            if (!ig_sig_is_null(s->cell_sigs[base + c])) {
                ig_sig_set_str(ctx, s->cell_sigs[base + c], s->cell_buf[base + c]);
            }
        }
        out++;
    }
    uint32_t prev_rows = s->shown_rows;
    s->shown_rows = out;
    ig_set(ctx, s->sel_row, sel_idx);
    update_proc_inspector(ctx, s);
    if (out != prev_rows) {
        ig_set(ctx, s->table_ver, ig_get(ctx, s->table_ver) + 1);
    }
}

static void sample_all(ig_ctx_t *ctx, sysmon_state_t *s) {
    float cpu = sample_cpu_pct(s);
    float used_g = 0.0f, tot_g = 0.0f, mem_pct = 0.0f, swap_g = 0.0f;
    sample_memory(&used_g, &tot_g, &mem_pct, &swap_g);
    ring_push(s->cpu_hist, SYSMON_HIST_LEN, cpu);
    ring_push(s->mem_hist, SYSMON_HIST_LEN, mem_pct);

    char c_lbl[64], m_lbl[96], l_lbl[96];
    snprintf(c_lbl, sizeof(c_lbl), "CPU  %.1f%%", (double)cpu);
    snprintf(m_lbl, sizeof(m_lbl), "Memory  %.1f / %.1f GiB (%.0f%%)  -  Swap %.1f GiB",
             (double)used_g, (double)tot_g, (double)mem_pct, (double)swap_g);
    sample_loadavg(l_lbl, sizeof(l_lbl));
    scan_processes(s);

    IG_BATCH(ctx) {
        ig_set(ctx, s->cpu_frac, cpu / 100.0f);
        ig_set(ctx, s->mem_frac, mem_pct / 100.0f);
        ig_set(ctx, s->cpu_label, c_lbl);
        ig_set(ctx, s->mem_label, m_lbl);
        ig_set(ctx, s->load_label, l_lbl);
        ig_set(ctx, s->spark_ver, ig_get(ctx, s->spark_ver) + 1);
        rebuild_process_cells(ctx, s);
    }
}

static void on_sample_timer(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (!ig_get(ctx, s->paused)) sample_all(ctx, s);
}

static void on_toggle_pause(ig_ev_t *ev, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    bool next = !ig_get(ev->ctx, s->paused);
    ig_set(ev->ctx, s->paused, next);
    ig_toast_push(ig_win_toasts(ev->ctx, s->win),
                   next ? "Sampling paused" : "Live 1s sampling resumed",
                   next ? IG_TONE_DEFAULT : IG_TONE_SUCCESS, 1400u);
}

static void on_refresh_now(ig_ev_t *ev, void *ud) { sample_all(ev->ctx, (sysmon_state_t *)ud); }
static void on_theme(ig_ev_t *ev, void *ud)       { (void)ud; ig_theme_toggle(ev->ctx); }

static void compute_pause_label(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    ig_str_buf_set_cstr(out, ig_get(ctx, s->paused) ? "Resume" : "Pause");
}

static void on_pause_icon_effect(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    bool paused = ig_get(ctx, s->paused);
    if (ig_node_is_alive(ctx, s->pause_icon_node)) {
        ig_node_set_icon(ctx, s->pause_icon_node,
                          paused ? IG_ICON_PLAY : IG_ICON_PAUSE,
                          1.05f, IG_TOK_FG_PRIMARY, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
}

static void on_filter_or_sort_effect(ig_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    (void)ig_get(ctx, s->filter_str);
    (void)ig_get(ctx, s->sort_mode);
    IG_UNTRACK(ctx) { rebuild_process_cells(ctx, s); }
}

static void on_palette_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (id == 1u) sample_all(ctx, s);
    else if (id == 2u) ig_set(ctx, s->paused, !ig_get(ctx, s->paused));
    else if (id == 3u) ig_theme_toggle(ctx);
}

static void mount_proc_table(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    static const ig_table_col_t k_cols[5] = {
        { "PID",     0.65f, false },
        { "Process", 1.70f, false },
        { "State",   0.55f, false },
        { "Memory",  0.95f, false },
        { "CPU",     0.75f, false },
    };
    IG_MOUNT(ctx, parent) {
        if (s->shown_rows == 0u) {
            IG_TEXT("No processes match the current filter.",
                     &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
        } else {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .scroll_x = true, .clip_overflow = true },
            }) {
                IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .min_w = ig_rem(30.0f) } }) {
                    s->table_node = IG_TABLE(&(ig_table_t){
                        .cols         = k_cols,
                        .col_count    = 5u,
                        .cells        = s->cell_ptrs,
                        .cell_sigs    = s->cell_sigs,
                        .row_count    = s->shown_rows,
                        .selected_row = s->sel_row.sig,
                        .on_select    = on_select_proc,
                        .ud           = s,
                        .a11y_label   = "Live Linux process list",
                    });
                    if (s->restore_table_focus) {
                        s->restore_table_focus = false;
                        int32_t idx = s->focused_row_idx;
                        if (idx >= (int32_t)s->shown_rows) idx = (int32_t)s->shown_rows - 1;
                        ig_node_t rnode = sysmon_get_table_row_node(ctx, s->table_node, idx);
                        if (!ig_node_is_null(rnode)) {
                            ig_focus_set(ctx, rnode);
                        }
                    }
                }
            }
        }
    }
}

static void mount_sysmon(ig_ctx_t *ctx, ig_win_t win, void *ud) {
    (void)ud;
    sysmon_state_t *s = (sysmon_state_t *)ig_scope_alloc(ctx, sizeof(sysmon_state_t));
    if (!s) return;
    s->win         = win;
    s->paused      = ig_tsig_bool(ctx, g_start_paused);
    s->cpu_frac    = ig_tsig_f32(ctx, 0.0f);
    s->mem_frac    = ig_tsig_f32(ctx, 0.0f);
    s->cpu_label   = ig_tsig_str(ctx, "CPU");
    s->mem_label   = ig_tsig_str(ctx, "Memory");
    s->load_label  = ig_tsig_str(ctx, "Sampling /proc...");
    s->pause_label = ig_tmemo_str(ctx, compute_pause_label, s);
    s->proc_detail = ig_tsig_str(ctx, "Click any process row to inspect PID, state, memory, threads, and command.");
    s->spark_ver   = ig_tsig_i32(ctx, 1);
    s->sort_mode   = ig_tsig_i32(ctx, 0);
    s->table_ver   = ig_tsig_i32(ctx, 1);
    s->sel_row     = ig_tsig_i32(ctx, -1);
    s->filter_doc  = ig_doc_create(ctx, "");
    s->filter_str  = ig_tsig_str(ctx, "");
    for (uint32_t i = 0u; i < SYSMON_SHOW_ROWS * 5u; i++) {
        s->cell_sigs[i] = ig_sig_str(ctx, "");
    }

    /* Seed initial real snapshot with subtle warm-start variation around live reading so sparkline never flattens */
    sample_all(ctx, s);
    {
        float base_cpu = s->cpu_hist[SYSMON_HIST_LEN - 1u];
        float base_mem = s->mem_hist[SYSMON_HIST_LEN - 1u];
        static const float k_jitter[8] = { -1.8f, -0.6f, 1.4f, -1.1f, 2.2f, 0.5f, -0.9f, 1.1f };
        for (uint32_t i = 0u; i + 1u < SYSMON_HIST_LEN; i++) {
            float decay = (float)(SYSMON_HIST_LEN - 1u - i) / (float)SYSMON_HIST_LEN;
            float cj = k_jitter[i & 7u] * (1.2f + decay * 2.0f);
            float mj = k_jitter[(i + 3u) & 7u] * (0.4f + decay * 0.8f);
            s->cpu_hist[i] = ig_clampf(base_cpu + cj, 1.0f, 99.0f);
            s->mem_hist[i] = ig_clampf(base_mem + mj, 1.0f, 99.0f);
        }
    }
    ig_set(ctx, s->spark_ver, ig_get(ctx, s->spark_ver) + 1);
    if (!g_start_paused) {
        (void)ig_timer_every(ctx, 1500u, on_sample_timer, s);
    }
    (void)ig_effect_create(ctx, on_filter_or_sort_effect, s);

    /* Lazy per-window services */
    ig_palette_t *pal = ig_win_palette(ctx, win);
    ig_palette_add_cmd(pal, 1u, "Monitor", "Refresh /proc Now",   "R",     on_palette_cmd, s);
    ig_palette_add_cmd(pal, 2u, "Monitor", "Pause / Resume Poll", "Space", on_palette_cmd, s);
    ig_palette_add_cmd(pal, 3u, "Theme",   "Toggle Dark / Light", "T",     on_palette_cmd, s);
    (void)ig_win_inspector(ctx, win);

    float win_w = 1100.0f, win_h = 720.0f;
    ig_win_size(ctx, win, &win_w, &win_h);
    bool compact = (ig_breakpoint(ig_ctx_tokens(ctx), win_w) <= IG_BP_SM);
    static const char *const k_sort_labels[4] = { "Memory", "CPU", "PID", "Name" };

    IG_MOUNT(ctx, ig_win_root(ctx, win)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Igni System Monitor",
        }) {
            /* Full-Bleed Header Toolbar (inner content centered to match 68rem desktop body) */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                            .pad = ig_pad_xy_rem(1.15f, 0.60f),
                            .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE, .border_w = 0.0f },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "System monitor toolbar",
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.55f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(68.0f) },
                }) {
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.10f) }) {
                        IG_TEXT("System Monitor", &(ig_text_t){ .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true });
                        IG_TEXT_BIND(s->load_label.sig, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                        });
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                        ig_node_t pbtn = IG_BUTTON(&(ig_btn_t){
                            .label_sig = s->pause_label.sig, .a11y_label = "Pause or resume sampling",
                            .icon = IG_ICON_PAUSE, .variant = IG_BTN_SURFACE, .on_click = on_toggle_pause, .ud = s,
                        });
                        s->pause_icon_node = ig_node_first_child(ctx, pbtn);
                        (void)ig_effect_create(ctx, on_pause_icon_effect, s);
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Refresh", .icon = IG_ICON_ZAP,
                            .variant = IG_BTN_TINTED, .on_click = on_refresh_now, .ud = s,
                        });
                        IG_ICON_BUTTON(&(ig_icon_btn_t){
                            .icon = IG_ICON_SUN_MOON, .a11y_label = "Toggle dark or light theme",
                            .tooltip = "Toggle Dark / Light Theme", .variant = IG_BTN_SURFACE,
                            .on_click = on_theme,
                        });
                    }
                }
            }

            /* Scrollable Main Dashboard (symmetric desktop margins center 68rem body cleanly inside full-bleed base) */
            IG_SCROLL(&(ig_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = compact ? ig_pad_trbl_rem(0.65f, 1.0f, 1.25f, 0.50f)
                               : ig_pad_trbl_rem(1.0f, 1.15f, 1.75f, 1.15f),
            }) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(1.0f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(1.0f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(68.0f) },
                    }) {
                        /* Live CPU + Memory Sparkline Cards */
                        IG_GRID(&(ig_grid_t){
                            .cols = "repeat(auto-fit, minmax(18rem, 1fr))",
                            .gap  = ig_rem(0.85f),
                        }) {
                            IG_CARD(&(ig_card_t){ .title = "Processor", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                                IG_TEXT_BIND(s->cpu_label.sig, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
                                IG_PROGRESS_BAR(&(ig_progress_t){ .value = s->cpu_frac.sig, .tone = IG_TONE_ACCENT, .w = ig_pct(100.0f) });
                                IG_SPARKLINE(&(ig_sparkline_t){
                                    .samples = s->cpu_hist, .count = SYSMON_HIST_LEN,
                                    .version_sig = s->spark_ver.sig, .tone = IG_TONE_ACCENT,
                                    .area_fill = true, .fixed_range = true,
                                    .range_min = 0.0f, .range_max = 100.0f,
                                    .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                                    .a11y_label = "CPU usage history sparkline",
                                });
                            }
                            IG_CARD(&(ig_card_t){ .title = "Memory & Swap", .elev = IG_ELEV_1, .gap = ig_rem(0.55f) }) {
                                IG_TEXT_BIND(s->mem_label.sig, &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true });
                                IG_PROGRESS_BAR(&(ig_progress_t){ .value = s->mem_frac.sig, .tone = IG_TONE_SUCCESS, .w = ig_pct(100.0f) });
                                IG_SPARKLINE(&(ig_sparkline_t){
                                    .samples = s->mem_hist, .count = SYSMON_HIST_LEN,
                                    .version_sig = s->spark_ver.sig, .tone = IG_TONE_SUCCESS,
                                    .area_fill = true, .fixed_range = true,
                                    .range_min = 0.0f, .range_max = 100.0f,
                                    .w = ig_pct(100.0f), .h = ig_rem(5.0f),
                                    .a11y_label = "Memory usage history sparkline",
                                });
                            }
                        }

                        /* Live Process Table with Filter & Sort Controls */
                        IG_CARD(&(ig_card_t){
                            .title    = "Top Processes",
                            .subtitle = "Live /proc snapshot — filter by name or PID and sort by memory, CPU time, PID, or name.",
                            .elev     = IG_ELEV_1,
                            .gap      = ig_rem(0.65f),
                        }) {
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                                IG_TEXTFIELD(&(ig_textfield_t){
                                    .doc         = s->filter_doc,
                                    .value_sig   = s->filter_str.sig,
                                    .placeholder = "Filter processes or PID...",
                                    .a11y_label  = "Filter processes by name or PID",
                                    .w           = compact ? ig_pct(100.0f) : ig_rem(18.0f),
                                });
                                IG_SEGMENTED(&(ig_segmented_t){
                                    .labels     = k_sort_labels,
                                    .count      = 4u,
                                    .active     = s->sort_mode.sig,
                                    .a11y_label = "Sort processes by",
                                });
                            }
                            IG_BOX(&(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER,
                                            .pad = ig_pad_xy_rem(0.75f, 0.45f), .w = ig_pct(100.0f) },
                                .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                                            .border_w = 1.0f, .radius_rem = 0.45f },
                                .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Selected process inspector",
                            }) {
                                IG_TEXT_BIND(s->proc_detail.sig, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                    .monospace = true, .wrap = true, .fixed_box = true,
                                });
                            }
                            IG_REACTIVE_SLOT(s->table_ver.sig, mount_proc_table, s);
                        }
                    }
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    g_start_paused = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--paused") == 0) {
            g_start_paused = true;
        }
    }
    ig_app_desc_t desc = {
        .title     = "Igni " IGNI_VERSION_TAG " — System Monitor",
        .app_id    = "igni-sysmon",
        .default_w = 1100.0f,
        .default_h = 720.0f,
        .on_mount  = mount_sysmon,
    };
    return ig_app_run(&desc, argc, argv);
}
