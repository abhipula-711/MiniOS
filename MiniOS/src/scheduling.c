#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "scheduling.h"
#include "logger.h"
#include "process.h"
#include "terminal_ui.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SCHED 50

enum { ALGO_FCFS = 1, ALGO_SJF, ALGO_RR, ALGO_PRIORITY };
static const char *ALGO_NAMES[] = {"", "First Come First Serve (FCFS)",
                                   "Shortest Job First (SJF, non-preemptive)", "Round Robin (RR)",
                                   "Priority Scheduling (non-preemptive)"};
static const char *ALGO_SHORT[] = {"", "FCFS", "SJF", "RR", "PRIORITY"};

typedef struct {
    int pid, at, bt, pr; /* inputs */
    int ct, tat, wt;     /* results */
    int rem, done;       /* working state */
} SP;

typedef struct { int pid, start, end; } Seg; /* pid -1 = CPU idle */
typedef struct { Seg *seg; int n, cap; } Gantt;

static int gantt_init(Gantt *g, int cap) {
    g->seg = malloc((size_t)cap * sizeof(Seg));
    g->n = 0;
    g->cap = cap;
    return g->seg != NULL;
}

/* Append a segment, merging with the previous one if it is the same process
 * running back to back. */
static void gantt_add(Gantt *g, int pid, int start, int end) {
    if (end <= start) return;
    if (g->n > 0) {
        Seg *l = &g->seg[g->n - 1];
        if (l->pid == pid && l->end == start) { l->end = end; return; }
    }
    if (g->n >= g->cap) return;
    g->seg[g->n].pid = pid;
    g->seg[g->n].start = start;
    g->seg[g->n].end = end;
    g->n++;
}

/* Is process a a better pick than b for the given non-preemptive algorithm?
 * Ties keep the earlier candidate (input order), giving deterministic output. */
static int better(const SP *a, const SP *b, int algo) {
    switch (algo) {
        case ALGO_FCFS: return a->at < b->at;
        case ALGO_SJF: return a->bt < b->bt || (a->bt == b->bt && a->at < b->at);
        case ALGO_PRIORITY: return a->pr < b->pr || (a->pr == b->pr && a->at < b->at);
        default: return 0;
    }
}

/* FCFS / SJF / Priority: whenever the CPU is free, choose among the processes
 * that have already arrived. If none have, the CPU idles until the next
 * arrival (an IDLE segment is recorded in the Gantt chart). */
static void run_nonpreemptive(SP *p, int n, Gantt *g, int algo) {
    int time = 0, completed = 0;
    while (completed < n) {
        int pick = -1;
        for (int i = 0; i < n; i++) {
            if (p[i].done || p[i].at > time) continue;
            if (pick < 0 || better(&p[i], &p[pick], algo)) pick = i;
        }
        if (pick < 0) {
            int next = INT_MAX;
            for (int i = 0; i < n; i++) if (!p[i].done && p[i].at < next) next = p[i].at;
            gantt_add(g, -1, time, next);
            time = next;
            continue;
        }
        int start = time;
        time += p[pick].bt;
        p[pick].ct = time;
        p[pick].done = 1;
        gantt_add(g, p[pick].pid, start, time);
        completed++;
    }
}

static void rr_enqueue(int *queue, int *head, int *cnt, int cap, int v) {
    queue[(*head + *cnt) % cap] = v;
    (*cnt)++;
}

/* Round Robin: ready queue in FIFO order. Processes that arrive while a slice
 * is running are queued BEFORE the pre-empted process is re-queued. */
static void run_rr(SP *p, int n, int quantum, Gantt *g) {
    int order[MAX_SCHED], queue[MAX_SCHED + 1];
    const int cap = MAX_SCHED + 1;
    for (int i = 0; i < n; i++) order[i] = i;
    for (int i = 1; i < n; i++) { /* stable insertion sort by arrival time */
        int key = order[i], j = i - 1;
        while (j >= 0 && p[order[j]].at > p[key].at) { order[j + 1] = order[j]; j--; }
        order[j + 1] = key;
    }
    int head = 0, cnt = 0, next = 0, time = 0, completed = 0;
    while (completed < n) {
        while (next < n && p[order[next]].at <= time) rr_enqueue(queue, &head, &cnt, cap, order[next++]);
        if (cnt == 0) { /* idle until next arrival */
            int t = p[order[next]].at;
            gantt_add(g, -1, time, t);
            time = t;
            continue;
        }
        int i = queue[head];
        head = (head + 1) % cap;
        cnt--;
        int run = p[i].rem < quantum ? p[i].rem : quantum;
        gantt_add(g, p[i].pid, time, time + run);
        time += run;
        p[i].rem -= run;
        while (next < n && p[order[next]].at <= time) rr_enqueue(queue, &head, &cnt, cap, order[next++]);
        if (p[i].rem > 0) rr_enqueue(queue, &head, &cnt, cap, i);
        else { p[i].ct = time; p[i].done = 1; completed++; }
    }
}

static void print_gantt(const Gantt *g) {
    const int PER_ROW = 10;
    printf("\n%sGantt chart%s\n", C_BOLD, C_RESET);
    for (int s = 0; s < g->n; s += PER_ROW) {
        int e = (s + PER_ROW < g->n) ? s + PER_ROW : g->n;
        for (int i = s; i < e; i++) printf("+------");
        printf("+\n");
        for (int i = s; i < e; i++) {
            char lab[16];
            if (g->seg[i].pid < 0) snprintf(lab, sizeof lab, "IDLE");
            else snprintf(lab, sizeof lab, "P%d", g->seg[i].pid);
            int w = (int)strlen(lab), left = 0, right = 0;
            if (w < 6) { left = (6 - w) / 2; right = 6 - w - left; }
            printf("|%*s%s%s%s%*s", left, "", g->seg[i].pid < 0 ? C_DIM : C_GREEN, lab, C_RESET, right, "");
        }
        printf("|\n");
        for (int i = s; i < e; i++) printf("+------");
        printf("+\n");
        for (int i = s; i < e; i++) printf("%-7d", g->seg[i].start);
        printf("%d\n", g->seg[e - 1].end);
    }
}

static void print_results(SP *p, int n, const Gantt *g, int *out_finish, double *out_wt, double *out_tat) {
    double sum_tat = 0, sum_wt = 0;
    int finish = 0;
    long busy = 0;
    printf("\n%s %-5s %-6s %-6s %-6s %-6s %-6s %-6s%s\n", C_BOLD, "PID", "AT", "BT", "PRI", "CT",
           "TAT", "WT", C_RESET);
    ui_line('-', 50);
    for (int i = 0; i < n; i++) {
        p[i].tat = p[i].ct - p[i].at; /* TAT = CT - AT */
        p[i].wt = p[i].tat - p[i].bt; /* WT  = TAT - BT */
        sum_tat += p[i].tat;
        sum_wt += p[i].wt;
        busy += p[i].bt;
        if (p[i].ct > finish) finish = p[i].ct;
        printf(" P%-4d %-6d %-6d %-6d %-6d %-6d %-6d\n", p[i].pid, p[i].at, p[i].bt, p[i].pr,
               p[i].ct, p[i].tat, p[i].wt);
    }
    ui_line('-', 50);
    printf("Average Turnaround Time : %s%.2f%s\n", C_GREEN, sum_tat / n, C_RESET);
    printf("Average Waiting Time    : %s%.2f%s\n", C_GREEN, sum_wt / n, C_RESET);
    printf("Total time              : %d   CPU utilization: %.1f%%\n", finish,
           finish > 0 ? 100.0 * (double)busy / finish : 0.0);
    print_gantt(g);
    *out_finish = finish;
    *out_wt = sum_wt / n;
    *out_tat = sum_tat / n;
}

static int load_from_table(SP *p) {
    int n = 0;
    for (int i = 0; i < process_count(); i++) {
        const Process *q = process_at(i);
        if (q->state == PS_TERMINATED) continue;
        if (n >= MAX_SCHED) { ui_warn("Only the first %d active processes are used.", MAX_SCHED); break; }
        memset(&p[n], 0, sizeof p[n]);
        p[n].pid = q->pid; p[n].at = q->arrival; p[n].bt = q->burst; p[n].pr = q->priority;
        n++;
    }
    return n;
}

static int collect_processes(SP *p, int need_priority) {
    if (process_active() > 0) {
        printf("%d active process(es) found in the process table.\n", process_active());
        if (ui_confirm("Use them for this simulation? (y/n): ")) return load_from_table(p);
    }
    int n = ui_read_int("Number of processes (1-50): ", 1, MAX_SCHED);
    for (int i = 0; i < n; i++) {
        memset(&p[i], 0, sizeof p[i]);
        p[i].pid = i + 1;
        char prompt[64];
        printf("%sProcess P%d%s\n", C_BOLD, p[i].pid, C_RESET);
        p[i].at = ui_read_int("  Arrival time (0-10000): ", 0, 10000);
        p[i].bt = ui_read_int("  Burst time (1-10000): ", 1, 10000);
        if (need_priority) {
            snprintf(prompt, sizeof prompt, "  Priority (0-100, lower = higher): ");
            p[i].pr = ui_read_int(prompt, 0, 100);
        }
    }
    return n;
}

static void run_algorithm(int algo) {
    SP procs[MAX_SCHED];
    ui_clear();
    ui_header(ALGO_SHORT[algo]);
    printf("%s\n\n", ALGO_NAMES[algo]);
    if (algo == ALGO_PRIORITY) ui_info("Convention: a LOWER priority number means HIGHER priority.");
    int n = collect_processes(procs, algo == ALGO_PRIORITY);
    if (n <= 0) { ui_error("No processes to schedule."); return; }
    int quantum = 0;
    if (algo == ALGO_RR) quantum = ui_read_int("Time quantum (1-1000): ", 1, 1000);

    long total_bt = 0;
    for (int i = 0; i < n; i++) { procs[i].rem = procs[i].bt; procs[i].done = 0; total_bt += procs[i].bt; }
    Gantt g;
    if (!gantt_init(&g, (int)(total_bt + 2L * n + 2))) { ui_error("Out of memory."); return; }

    if (algo == ALGO_RR) run_rr(procs, n, quantum, &g);
    else run_nonpreemptive(procs, n, &g, algo);

    int finish; double awt, atat;
    print_results(procs, n, &g, &finish, &awt, &atat);
    log_event("SCHEDULING", "%s executed: processes=%d%s avgTAT=%.2f avgWT=%.2f", ALGO_SHORT[algo], n,
              algo == ALGO_RR ? " (quantum given)" : "", atat, awt);
    free(g.seg);
}

void scheduling_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("CPU SCHEDULING");
        ui_menu_item(1, "First Come First Serve (FCFS)");
        ui_menu_item(2, "Shortest Job First (SJF, non-preemptive)");
        ui_menu_item(3, "Round Robin (RR)");
        ui_menu_item(4, "Priority Scheduling (non-preemptive)");
        ui_menu_item(5, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 5);
        if (c == 5) return;
        run_algorithm(c);
        ui_pause();
    }
}
