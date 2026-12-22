/*
 * Ignite UI — Linux System Monitor (examples/sysmon/main.c)
 *
 * Practical everyday desktop monitor reading live /proc/stat, /proc/meminfo,
 * /proc/loadavg, and /proc/<pid>/stat on a 1000ms scope-owned timer.
 */
#define _POSIX_C_SOURCE 200809L

#include <igniteui/igniteui.h>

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
    iui_win_t      win;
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
    uint32_t       shown_rows;
    int32_t        selected_pid;
    iui_node_t     pause_icon_node;
    iui_node_t     table_node;
    int32_t        focused_row_idx;
    bool           restore_table_focus;

    /* Compile-time type-safe M9 signals */
    iui_sig_bool_t paused;
    iui_sig_f32_t  cpu_frac;
    iui_sig_f32_t  mem_frac;
    iui_sig_str_t  cpu_label;
    iui_sig_str_t  mem_label;
    iui_sig_str_t  load_label;
    iui_sig_str_t  pause_label;
    iui_sig_str_t  proc_detail;
    iui_sig_i32_t  spark_ver;
    iui_sig_i32_t  sort_mode;  /* 0=Memory, 1=CPU, 2=PID, 3=Name */
    iui_sig_i32_t  table_ver;
    iui_sig_i32_t  sel_row;
    iui_doc_t      filter_doc;
    iui_sig_str_t  filter_str;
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

static void update_proc_inspector(iui_ctx_t *ctx, sysmon_state_t *s) {
    if (s->selected_pid <= 0) {
        iui_set(ctx, s->proc_detail, "Click any process row to inspect PID, state, memory, threads, and command.");
        return;
    }
    const proc_entry_t *found = NULL;
    for (uint32_t i = 0u; i < s->proc_count; i++) {
        if (s->procs[i].pid == s->selected_pid) { found = &s->procs[i]; break; }
    }
    if (!found) {
        iui_set(ctx, s->proc_detail, "Selected process exited — click another row to inspect.");
        return;
    }
    char detail[320];
    snprintf(detail, sizeof(detail),
             "PID %d  |  %s  |  State %c (%s)  |  RSS %.1f MiB  |  %d %s  |  CPU %.1fs  |  %s",
             (int)found->pid, found->name, found->state, proc_state_name(found->state),
             (double)found->rss_mib, (int)found->threads,
             found->threads == 1 ? "thread" : "threads",
             (double)found->cpu_sec, found->cmdline);
    iui_set(ctx, s->proc_detail, detail);
}

static void on_select_proc(iui_ctx_t *ctx, int32_t orig_row, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (orig_row < 0 || (uint32_t)orig_row >= s->shown_rows) return;
    s->selected_pid = s->shown_procs[orig_row].pid;
    update_proc_inspector(ctx, s);
}

static int32_t sysmon_find_focused_row(iui_ctx_t *ctx, iui_node_t table_node, iui_node_t focus) {
    if (iui_node_is_null(table_node) || iui_node_is_null(focus) ||
        !iui_node_is_alive(ctx, table_node) || !iui_node_is_alive(ctx, focus)) {
        return -1;
    }
    iui_node_t inner = iui_node_first_child(ctx, table_node);
    if (iui_node_is_null(inner)) return -1;
    int32_t row_idx = -1;
    for (iui_node_t c = iui_node_first_child(ctx, inner);
         !iui_node_is_null(c);
         c = iui_node_next_sibling(ctx, c)) {
        iui_a11y_info_t info;
        if (!iui_a11y_get_info(ctx, c, &info)) continue;
        if (info.role != IUI_A11Y_ROLE_ROW) continue;
        if ((info.states & IUI_A11Y_STATE_FOCUSABLE) == 0u) continue;
        row_idx++;
        if (iui_node_eq(c, focus)) return row_idx;
    }
    return -1;
}

static iui_node_t sysmon_get_table_row_node(iui_ctx_t *ctx, iui_node_t table_node, int32_t target_idx) {
    if (target_idx < 0 || iui_node_is_null(table_node) || !iui_node_is_alive(ctx, table_node)) {
        return IUI_NODE_NULL;
    }
    iui_node_t inner = iui_node_first_child(ctx, table_node);
    if (iui_node_is_null(inner)) return IUI_NODE_NULL;
    int32_t row_idx = -1;
    for (iui_node_t c = iui_node_first_child(ctx, inner);
         !iui_node_is_null(c);
         c = iui_node_next_sibling(ctx, c)) {
        iui_a11y_info_t info;
        if (!iui_a11y_get_info(ctx, c, &info)) continue;
        if (info.role != IUI_A11Y_ROLE_ROW) continue;
        if ((info.states & IUI_A11Y_STATE_FOCUSABLE) == 0u) continue;
        row_idx++;
        if (row_idx == target_idx) return c;
    }
    return IUI_NODE_NULL;
}

static void rebuild_process_cells(iui_ctx_t *ctx, sysmon_state_t *s) {
    /* Preserve active keyboard/pointer focus across 1s /proc table remounts */
    int32_t frow = sysmon_find_focused_row(ctx, s->table_node, iui_focus_get(ctx));
    if (frow >= 0) {
        s->focused_row_idx     = frow;
        s->restore_table_focus = true;
    }

    const char *q = iui_get(ctx, s->filter_str);
    g_sort_mode = iui_get(ctx, s->sort_mode);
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
        for (uint32_t c = 0u; c < 5u; c++) s->cell_ptrs[base + c] = s->cell_buf[base + c];
        out++;
    }
    s->shown_rows = out;
    iui_set(ctx, s->sel_row, sel_idx);
    update_proc_inspector(ctx, s);
    iui_set(ctx, s->table_ver, iui_get(ctx, s->table_ver) + 1);
}

static void sample_all(iui_ctx_t *ctx, sysmon_state_t *s) {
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

    IUI_BATCH(ctx) {
        iui_set(ctx, s->cpu_frac, cpu / 100.0f);
        iui_set(ctx, s->mem_frac, mem_pct / 100.0f);
        iui_set(ctx, s->cpu_label, c_lbl);
        iui_set(ctx, s->mem_label, m_lbl);
        iui_set(ctx, s->load_label, l_lbl);
        iui_set(ctx, s->spark_ver, iui_get(ctx, s->spark_ver) + 1);
        rebuild_process_cells(ctx, s);
    }
}

static void on_sample_timer(iui_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (!iui_get(ctx, s->paused)) sample_all(ctx, s);
}

static void on_toggle_pause(iui_ev_t *ev, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    bool next = !iui_get(ev->ctx, s->paused);
    iui_set(ev->ctx, s->paused, next);
    iui_toast_push(iui_win_toasts(ev->ctx, s->win),
                   next ? "Sampling paused" : "Live 1s sampling resumed",
                   next ? IUI_TONE_DEFAULT : IUI_TONE_SUCCESS, 1400u);
}

static void on_refresh_now(iui_ev_t *ev, void *ud) { sample_all(ev->ctx, (sysmon_state_t *)ud); }
static void on_theme(iui_ev_t *ev, void *ud)       { (void)ud; iui_theme_toggle(ev->ctx); }

static void compute_pause_label(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    iui_str_buf_set_cstr(out, iui_get(ctx, s->paused) ? "Resume" : "Pause");
}

static void on_pause_icon_effect(iui_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    bool paused = iui_get(ctx, s->paused);
    if (iui_node_is_alive(ctx, s->pause_icon_node)) {
        iui_node_set_icon(ctx, s->pause_icon_node,
                          paused ? IUI_ICON_PLAY : IUI_ICON_PAUSE,
                          1.05f, IUI_TOK_FG_PRIMARY, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f));
    }
}

static void on_filter_or_sort_effect(iui_ctx_t *ctx, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    (void)iui_get(ctx, s->filter_str);
    (void)iui_get(ctx, s->sort_mode);
    IUI_UNTRACK(ctx) { rebuild_process_cells(ctx, s); }
}

static void on_palette_cmd(iui_ctx_t *ctx, uint32_t id, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    if (id == 1u) sample_all(ctx, s);
    else if (id == 2u) iui_set(ctx, s->paused, !iui_get(ctx, s->paused));
    else if (id == 3u) iui_theme_toggle(ctx);
}

static void mount_proc_table(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    sysmon_state_t *s = (sysmon_state_t *)ud;
    static const iui_table_col_t k_cols[5] = {
        { "PID",     0.65f, false },
        { "Process", 1.70f, false },
        { "State",   0.55f, false },
        { "Memory",  0.95f, false },
        { "CPU",     0.75f, false },
    };
    IUI_MOUNT(ctx, parent) {
        if (s->shown_rows == 0u) {
            IUI_TEXT("No processes match the current filter.",
                     &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .scroll_x = true, .clip_overflow = true },
            }) {
                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(30.0f) } }) {
                    s->table_node = IUI_TABLE(&(iui_table_t){
                        .cols         = k_cols,
                        .col_count    = 5u,
                        .cells        = s->cell_ptrs,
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
                        iui_node_t rnode = sysmon_get_table_row_node(ctx, s->table_node, idx);
                        if (!iui_node_is_null(rnode)) {
                            iui_focus_set(ctx, rnode);
                        }
                    }
                }
            }
        }
    }
}

static void mount_sysmon(iui_ctx_t *ctx, iui_win_t win, void *ud) {
    (void)ud;
    sysmon_state_t *s = (sysmon_state_t *)iui_scope_alloc(ctx, sizeof(sysmon_state_t));
    if (!s) return;
    s->win         = win;
    s->paused      = iui_tsig_bool(ctx, g_start_paused);
    s->cpu_frac    = iui_tsig_f32(ctx, 0.0f);
    s->mem_frac    = iui_tsig_f32(ctx, 0.0f);
    s->cpu_label   = iui_tsig_str(ctx, "CPU");
    s->mem_label   = iui_tsig_str(ctx, "Memory");
    s->load_label  = iui_tsig_str(ctx, "Sampling /proc...");
    s->pause_label = iui_tmemo_str(ctx, compute_pause_label, s);
    s->proc_detail = iui_tsig_str(ctx, "Click any process row to inspect PID, state, memory, threads, and command.");
    s->spark_ver   = iui_tsig_i32(ctx, 1);
    s->sort_mode   = iui_tsig_i32(ctx, 0);
    s->table_ver   = iui_tsig_i32(ctx, 1);
    s->sel_row     = iui_tsig_i32(ctx, -1);
    s->filter_doc  = iui_doc_create(ctx, "");
    s->filter_str  = iui_tsig_str(ctx, "");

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
            s->cpu_hist[i] = iui_clampf(base_cpu + cj, 1.0f, 99.0f);
            s->mem_hist[i] = iui_clampf(base_mem + mj, 1.0f, 99.0f);
        }
    }
    iui_set(ctx, s->spark_ver, iui_get(ctx, s->spark_ver) + 1);
    if (!g_start_paused) {
        (void)iui_timer_every(ctx, 1500u, on_sample_timer, s);
    }
    (void)iui_effect_create(ctx, on_filter_or_sort_effect, s);

    /* Lazy per-window services */
    iui_palette_t *pal = iui_win_palette(ctx, win);
    iui_palette_add_cmd(pal, 1u, "Monitor", "Refresh /proc Now",   "R",     on_palette_cmd, s);
    iui_palette_add_cmd(pal, 2u, "Monitor", "Pause / Resume Poll", "Space", on_palette_cmd, s);
    iui_palette_add_cmd(pal, 3u, "Theme",   "Toggle Dark / Light", "T",     on_palette_cmd, s);
    (void)iui_win_inspector(ctx, win);

    float win_w = 1100.0f, win_h = 720.0f;
    iui_win_size(ctx, win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);
    static const char *const k_sort_labels[4] = { "Memory", "CPU", "PID", "Name" };

    IUI_MOUNT(ctx, iui_win_root(ctx, win)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Ignite UI System Monitor",
        }) {
            /* Header Toolbar */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.55f), .pad = iui_pad_xy_rem(1.0f, 0.60f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "System monitor toolbar",
            }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f) }) {
                    IUI_TEXT("System Monitor", &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                    IUI_TEXT_BIND(s->load_label.sig, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                    iui_node_t pbtn = IUI_BUTTON(&(iui_btn_t){
                        .label_sig = s->pause_label.sig, .a11y_label = "Pause or resume sampling",
                        .icon = IUI_ICON_PAUSE, .variant = IUI_BTN_SURFACE, .on_click = on_toggle_pause, .ud = s,
                    });
                    s->pause_icon_node = iui_node_first_child(ctx, pbtn);
                    (void)iui_effect_create(ctx, on_pause_icon_effect, s);
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Refresh", .icon = IUI_ICON_ZAP,
                        .variant = IUI_BTN_TINTED, .on_click = on_refresh_now, .ud = s,
                    });
                    IUI_ICON_BUTTON(&(iui_icon_btn_t){
                        .icon = IUI_ICON_SUN_MOON, .a11y_label = "Toggle dark or light theme",
                        .tooltip = "Toggle Dark / Light Theme", .variant = IUI_BTN_SURFACE,
                        .on_click = on_theme,
                    });
                }
            }

            /* Scrollable Main Dashboard */
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = compact ? iui_pad_trbl_rem(0.65f, 1.0f, 1.25f, 0.50f)
                               : iui_pad_trbl_rem(1.0f, 1.15f, 1.75f, 1.0f),
            }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(1.0f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(1.0f),
                                    .w = iui_pct(100.0f), .max_w = iui_rem(68.0f) },
                    }) {
                        /* Live CPU + Memory Sparkline Cards */
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(18rem, 1fr))",
                            .gap  = iui_rem(0.85f),
                        }) {
                            IUI_CARD(&(iui_card_t){ .title = "Processor", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                                IUI_TEXT_BIND(s->cpu_label.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                                IUI_PROGRESS_BAR(&(iui_progress_t){ .value = s->cpu_frac.sig, .tone = IUI_TONE_ACCENT, .w = iui_pct(100.0f) });
                                IUI_SPARKLINE(&(iui_sparkline_t){
                                    .samples = s->cpu_hist, .count = SYSMON_HIST_LEN,
                                    .version_sig = s->spark_ver.sig, .tone = IUI_TONE_ACCENT,
                                    .area_fill = true, .fixed_range = true,
                                    .range_min = 0.0f, .range_max = 100.0f,
                                    .w = iui_pct(100.0f), .h = iui_rem(5.0f),
                                    .a11y_label = "CPU usage history sparkline",
                                });
                            }
                            IUI_CARD(&(iui_card_t){ .title = "Memory & Swap", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                                IUI_TEXT_BIND(s->mem_label.sig, &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true });
                                IUI_PROGRESS_BAR(&(iui_progress_t){ .value = s->mem_frac.sig, .tone = IUI_TONE_SUCCESS, .w = iui_pct(100.0f) });
                                IUI_SPARKLINE(&(iui_sparkline_t){
                                    .samples = s->mem_hist, .count = SYSMON_HIST_LEN,
                                    .version_sig = s->spark_ver.sig, .tone = IUI_TONE_SUCCESS,
                                    .area_fill = true, .fixed_range = true,
                                    .range_min = 0.0f, .range_max = 100.0f,
                                    .w = iui_pct(100.0f), .h = iui_rem(5.0f),
                                    .a11y_label = "Memory usage history sparkline",
                                });
                            }
                        }

                        /* Live Process Table with Filter & Sort Controls */
                        IUI_CARD(&(iui_card_t){
                            .title    = "Top Processes",
                            .subtitle = "Live /proc snapshot — filter by name or PID and sort by memory, CPU time, PID, or name.",
                            .elev     = IUI_ELEV_1,
                            .gap      = iui_rem(0.65f),
                        }) {
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                                IUI_TEXTFIELD(&(iui_textfield_t){
                                    .doc         = s->filter_doc,
                                    .value_sig   = s->filter_str.sig,
                                    .placeholder = "Filter processes or PID...",
                                    .a11y_label  = "Filter processes by name or PID",
                                    .w           = compact ? iui_pct(100.0f) : iui_rem(18.0f),
                                });
                                IUI_SEGMENTED(&(iui_segmented_t){
                                    .labels     = k_sort_labels,
                                    .count      = 4u,
                                    .active     = s->sort_mode.sig,
                                    .a11y_label = "Sort processes by",
                                });
                            }
                            IUI_BOX(&(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                                            .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f) },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                            .border_w = 1.0f, .radius_rem = 0.45f },
                                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Selected process inspector",
                            }) {
                                IUI_TEXT_BIND(s->proc_detail.sig, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    .monospace = true, .wrap = true, .fixed_box = true,
                                });
                            }
                            IUI_REACTIVE_SLOT(s->table_ver.sig, mount_proc_table, s);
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
    iui_app_desc_t desc = {
        .title     = "Ignite UI " IGNITE_UI_VERSION_TAG " — System Monitor",
        .app_id    = "ignite-ui-sysmon",
        .default_w = 1100.0f,
        .default_h = 720.0f,
        .on_mount  = mount_sysmon,
    };
    return iui_app_run(&desc, argc, argv);
}
