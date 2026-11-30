#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "process.h"
#include "logger.h"
#include "terminal_ui.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Process g_procs[MAX_PROCESSES];
static int g_count = 0;
static int g_next_pid = 1;

static const char *STATE_NAMES[] = {"NEW", "READY", "RUNNING", "WAITING", "TERMINATED"};

const char *process_state_name(ProcState s) {
    int i = (int)s;
    return (i >= 0 && i <= (int)PS_TERMINATED) ? STATE_NAMES[i] : "UNKNOWN";
}

int process_count(void) { return g_count; }
const Process *process_at(int idx) { return (idx >= 0 && idx < g_count) ? &g_procs[idx] : NULL; }
int process_total_created(void) { return g_count; }

int process_active(void) {
    int n = 0;
    for (int i = 0; i < g_count; i++) if (g_procs[i].state != PS_TERMINATED) n++;
    return n;
}
int process_terminated(void) { return g_count - process_active(); }

static int find_by_pid(int pid) {
    for (int i = 0; i < g_count; i++) if (g_procs[i].pid == pid) return i;
    return -1;
}

/* PIDs come from a monotonically increasing counter; the loop guards against
 * any duplicate so every PID in the table is unique. */
static int next_unique_pid(void) {
    while (find_by_pid(g_next_pid) >= 0) g_next_pid++;
    return g_next_pid++;
}

static const char *state_color(ProcState s) {
    switch (s) {
        case PS_RUNNING: return C_GREEN;
        case PS_READY: return C_CYAN;
        case PS_WAITING: return C_YELLOW;
        case PS_TERMINATED: return C_RED;
        default: return C_WHITE;
    }
}

static void print_table_header(void) {
    printf("%s %-5s %-16s %-8s %-6s %-9s %-11s %s%s\n", C_BOLD, "PID", "NAME", "ARRIVAL",
           "BURST", "PRIORITY", "STATE", "CREATED", C_RESET);
    ui_line('-', 72);
}

static void print_row(const Process *p) {
    char tbuf[16];
    struct tm *tm = localtime(&p->created);
    strftime(tbuf, sizeof tbuf, "%H:%M:%S", tm);
    printf(" %-5d %-16s %-8d %-6d %-9d %s%-11s%s %s\n", p->pid, p->name, p->arrival, p->burst,
           p->priority, state_color(p->state), process_state_name(p->state), C_RESET, tbuf);
}

static void create_process(void) {
    if (g_count >= MAX_PROCESSES) {
        ui_error("Process table is full (%d processes).", MAX_PROCESSES);
        return;
    }
    Process p;
    memset(&p, 0, sizeof p);
    ui_read_name("Process name (max 15 chars): ", p.name, sizeof p.name);
    p.arrival = ui_read_int("Arrival time (0-10000): ", 0, 10000);
    p.burst = ui_read_int("Burst time (1-10000): ", 1, 10000);
    p.priority = ui_read_int("Priority (0-100, lower = higher priority): ", 0, 100);
    p.pid = next_unique_pid();
    p.state = PS_NEW;
    p.created = time(NULL);
    g_procs[g_count++] = p;
    /* Admission: a freshly created process enters the ready queue. */
    g_procs[g_count - 1].state = PS_READY;
    ui_success("Process created: PID %d (%s)  state NEW -> READY", p.pid, p.name);
    log_event("PROCESS", "Created PID=%d name=%s arrival=%d burst=%d priority=%d", p.pid, p.name,
              p.arrival, p.burst, p.priority);
}

static void display_all(void) {
    if (g_count == 0) {
        ui_warn("No processes have been created yet.");
        return;
    }
    print_table_header();
    for (int i = 0; i < g_count; i++) print_row(&g_procs[i]);
    ui_line('-', 72);
    printf("Total: %d   Active: %d   Terminated: %d\n", g_count, process_active(), process_terminated());
}

static void search_process(void) {
    char q[64];
    ui_read_line("Search by PID or name: ", q, sizeof q);
    if (q[0] == '\0') {
        ui_error("Search term cannot be empty.");
        return;
    }
    char *end;
    long as_pid = strtol(q, &end, 10);
    int numeric = (*end == '\0');
    int found = 0;
    for (int i = 0; i < g_count; i++) {
        int match = ui_str_icontains(g_procs[i].name, q) || (numeric && g_procs[i].pid == as_pid);
        if (!match) continue;
        if (!found) print_table_header();
        print_row(&g_procs[i]);
        found++;
    }
    if (!found) ui_warn("No process matches '%s'.", q);
    else ui_success("%d process(es) found.", found);
}

static void terminate_process(void) {
    int pid = ui_read_int("PID to terminate: ", 1, INT_MAX);
    int i = find_by_pid(pid);
    if (i < 0) {
        ui_error("No process with PID %d.", pid);
        return;
    }
    if (g_procs[i].state == PS_TERMINATED) {
        ui_warn("PID %d (%s) is already terminated.", pid, g_procs[i].name);
        return;
    }
    const char *old = process_state_name(g_procs[i].state);
    g_procs[i].state = PS_TERMINATED;
    ui_success("Process PID %d (%s) terminated (was %s).", pid, g_procs[i].name, old);
    log_event("PROCESS", "Terminated PID=%d name=%s (previous state %s)", pid, g_procs[i].name, old);
}

static void statistics(void) {
    if (g_count == 0) {
        ui_warn("No process statistics yet - create a process first.");
        return;
    }
    int counts[5] = {0};
    long burst_sum = 0, prio_sum = 0, active_burst = 0;
    for (int i = 0; i < g_count; i++) {
        counts[(int)g_procs[i].state]++;
        burst_sum += g_procs[i].burst;
        prio_sum += g_procs[i].priority;
        if (g_procs[i].state != PS_TERMINATED) active_burst += g_procs[i].burst;
    }
    printf("%sProcess statistics%s\n", C_BOLD, C_RESET);
    printf("  Total created       : %d\n", g_count);
    printf("  Active              : %d\n", process_active());
    printf("  Terminated          : %d\n", process_terminated());
    for (int s = 0; s <= (int)PS_TERMINATED; s++)
        printf("    %-11s       : %d\n", process_state_name((ProcState)s), counts[s]);
    printf("  Average burst time  : %.2f\n", (double)burst_sum / g_count);
    printf("  Average priority    : %.2f\n", (double)prio_sum / g_count);
    printf("  Pending CPU burst   : %ld (active processes)\n", active_burst);
}

/* Extra: lets the user exercise the RUNNING / WAITING states. One CPU only. */
static void change_state(void) {
    int pid = ui_read_int("PID: ", 1, INT_MAX);
    int i = find_by_pid(pid);
    if (i < 0) { ui_error("No process with PID %d.", pid); return; }
    if (g_procs[i].state == PS_TERMINATED) {
        ui_error("PID %d is terminated and cannot change state.", pid);
        return;
    }
    printf("  1. READY    2. RUNNING    3. WAITING\n");
    int c = ui_read_int("New state: ", 1, 3);
    ProcState ns = (c == 1) ? PS_READY : (c == 2) ? PS_RUNNING : PS_WAITING;
    if (ns == PS_RUNNING) {
        for (int k = 0; k < g_count; k++) {
            if (k != i && g_procs[k].state == PS_RUNNING) {
                g_procs[k].state = PS_READY;
                ui_info("Single CPU: PID %d moved RUNNING -> READY.", g_procs[k].pid);
            }
        }
    }
    const char *old = process_state_name(g_procs[i].state);
    g_procs[i].state = ns;
    ui_success("PID %d: %s -> %s", pid, old, process_state_name(ns));
    log_event("PROCESS", "State change PID=%d %s -> %s", pid, old, process_state_name(ns));
}

void process_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("PROCESS MANAGEMENT");
        ui_menu_item(1, "Create Process");
        ui_menu_item(2, "Display All Processes");
        ui_menu_item(3, "Search Process");
        ui_menu_item(4, "Terminate Process");
        ui_menu_item(5, "Process Statistics");
        ui_menu_item(6, "Back to Main Menu");
        ui_menu_item(7, "Change Process State (extra)");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 7);
        printf("\n");
        switch (c) {
            case 1: create_process(); break;
            case 2: display_all(); break;
            case 3: search_process(); break;
            case 4: terminate_process(); break;
            case 5: statistics(); break;
            case 7: change_state(); break;
            default: return;
        }
        ui_pause();
    }
}
