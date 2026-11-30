#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "resource.h"
#include "logger.h"
#include "terminal_ui.h"

#include <stdio.h>
#include <string.h>

#define MAXP 10
#define MAXR 10

static int g_n = 0, g_m = 0, g_loaded = 0;
static int g_avail[MAXR];
static int g_alloc[MAXP][MAXR], g_max[MAXP][MAXR], g_need[MAXP][MAXR];

/* Need = Maximum - Allocation */
static void calc_need(void) {
    for (int i = 0; i < g_n; i++)
        for (int j = 0; j < g_m; j++) g_need[i][j] = g_max[i][j] - g_alloc[i][j];
}

static void print_vec(const int *v, int m) {
    printf("[");
    for (int j = 0; j < m; j++) printf(" %d", v[j]);
    printf(" ]");
}

static void show_state(void) {
    printf("%s %-5s %-*s %-*s %-*s%s\n", C_BOLD, "PROC", 3 * g_m + 6, "ALLOCATION", 3 * g_m + 6, "MAXIMUM",
           3 * g_m + 6, "NEED", C_RESET);
    ui_line('-', 6 + 3 * (3 * g_m + 7));
    for (int i = 0; i < g_n; i++) {
        printf(" P%-4d ", i);
        int w = 3 * g_m + 6;
        char buf[3][64];
        const int *rows[3] = {g_alloc[i], g_max[i], g_need[i]};
        for (int k = 0; k < 3; k++) {
            int off = 0;
            off += snprintf(buf[k] + off, sizeof buf[k] - (size_t)off, "[");
            for (int j = 0; j < g_m; j++) off += snprintf(buf[k] + off, sizeof buf[k] - (size_t)off, " %d", rows[k][j]);
            snprintf(buf[k] + off, sizeof buf[k] - (size_t)off, " ]");
            printf("%-*s ", w, buf[k]);
        }
        printf("\n");
    }
    printf("\nAvailable: ");
    print_vec(g_avail, g_m);
    printf("\n");
}

/* Safety algorithm: repeatedly find an unfinished process whose Need fits in
 * Work; assume it runs to completion and releases its Allocation. If every
 * process can finish this way the state is SAFE and the order found is a safe
 * sequence. seq must hold at least MAXP entries. */
static int is_safe(int verbose, int *seq) {
    int work[MAXR], finish[MAXP] = {0}, count = 0;
    memcpy(work, g_avail, sizeof work);
    if (verbose) { printf("Work = Available = "); print_vec(work, g_m); printf("\n"); }
    while (count < g_n) {
        int found = 0;
        for (int i = 0; i < g_n; i++) {
            if (finish[i]) continue;
            int ok = 1;
            for (int j = 0; j < g_m; j++) if (g_need[i][j] > work[j]) { ok = 0; break; }
            if (!ok) continue;
            if (verbose) {
                printf("  P%d can finish: Need ", i); print_vec(g_need[i], g_m);
                printf(" <= Work "); print_vec(work, g_m);
            }
            for (int j = 0; j < g_m; j++) work[j] += g_alloc[i][j];
            if (verbose) { printf("  -> Work becomes "); print_vec(work, g_m); printf("\n"); }
            finish[i] = 1;
            seq[count++] = i;
            found = 1;
        }
        if (!found) break;
    }
    if (count == g_n) return 1;
    if (verbose) {
        printf("  No remaining process can be satisfied with Work "); print_vec(work, g_m); printf("\n");
        for (int i = 0; i < g_n; i++)
            if (!finish[i]) { printf("  Blocked: P%d needs ", i); print_vec(g_need[i], g_m); printf("\n"); }
    }
    return 0;
}

static void analyze(void) {
    int seq[MAXP];
    printf("\n");
    show_state();
    printf("\n%sSafety check%s\n", C_BOLD, C_RESET);
    if (is_safe(1, seq)) {
        printf("\n%s[SAFE STATE]%s Safe sequence: ", C_GREEN, C_RESET);
        for (int i = 0; i < g_n; i++) printf("P%d%s", seq[i], i + 1 < g_n ? " -> " : "\n");
        ui_info("Every process can finish in this order, so deadlock can be avoided.");
        log_event("RESOURCE", "Banker's algorithm: SAFE state (n=%d, m=%d)", g_n, g_m);
    } else {
        printf("\n%s[UNSAFE STATE]%s No safe sequence exists.\n", C_RED, C_RESET);
        ui_warn("The system could deadlock: some processes may wait forever for resources held by each other.");
        log_event("RESOURCE", "Banker's algorithm: UNSAFE state (n=%d, m=%d)", g_n, g_m);
    }
}

static void enter_data(void) {
    g_n = ui_read_int("Number of processes (1-10): ", 1, MAXP);
    g_m = ui_read_int("Number of resource types (1-10): ", 1, MAXR);
    char prompt[96];
    snprintf(prompt, sizeof prompt, "Available resources (%d values): ", g_m);
    ui_read_ints(prompt, g_avail, g_m, 0, 10000);
    for (int i = 0; i < g_n; i++) {
        snprintf(prompt, sizeof prompt, "Allocation for P%d (%d values): ", i, g_m);
        ui_read_ints(prompt, g_alloc[i], g_m, 0, 10000);
    }
    for (int i = 0; i < g_n; i++) {
        for (;;) {
            snprintf(prompt, sizeof prompt, "Maximum for P%d (%d values): ", i, g_m);
            ui_read_ints(prompt, g_max[i], g_m, 0, 10000);
            int ok = 1;
            for (int j = 0; j < g_m; j++) if (g_max[i][j] < g_alloc[i][j]) ok = 0;
            if (ok) break;
            ui_error("Maximum cannot be smaller than the current Allocation (Need would be negative).");
        }
    }
    g_loaded = 1;
    calc_need();
    analyze();
}

static void load_sample(int safe) {
    memset(g_alloc, 0, sizeof g_alloc);
    memset(g_max, 0, sizeof g_max);
    if (safe) { /* classic textbook example: 5 processes, 3 resource types */
        static const int al[5][3] = {{0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};
        static const int mx[5][3] = {{7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}};
        g_n = 5; g_m = 3;
        g_avail[0] = 3; g_avail[1] = 3; g_avail[2] = 2;
        for (int i = 0; i < 5; i++) for (int j = 0; j < 3; j++) { g_alloc[i][j] = al[i][j]; g_max[i][j] = mx[i][j]; }
    } else { /* nothing is available and everybody still needs more */
        static const int al[3][2] = {{1, 0}, {0, 1}, {1, 1}};
        static const int mx[3][2] = {{3, 3}, {2, 3}, {3, 2}};
        g_n = 3; g_m = 2;
        g_avail[0] = 0; g_avail[1] = 0;
        for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) { g_alloc[i][j] = al[i][j]; g_max[i][j] = mx[i][j]; }
    }
    g_loaded = 1;
    calc_need();
    ui_success("Loaded the sample %s example.", safe ? "SAFE" : "UNSAFE");
    analyze();
}

/* Resource-request algorithm: grant only if the request is within Need and
 * Available AND the resulting state is still safe. */
static void request_resources(void) {
    char prompt[96];
    snprintf(prompt, sizeof prompt, "Requesting process (0-%d): ", g_n - 1);
    int p = ui_read_int(prompt, 0, g_n - 1);
    int req[MAXR];
    snprintf(prompt, sizeof prompt, "Request vector for P%d (%d values): ", p, g_m);
    ui_read_ints(prompt, req, g_m, 0, 10000);
    for (int j = 0; j < g_m; j++) {
        if (req[j] > g_need[p][j]) {
            ui_error("Denied: P%d exceeds its declared maximum claim (resource %d).", p, j);
            log_event("RESOURCE", "Request by P%d denied (exceeds maximum claim)", p);
            return;
        }
    }
    for (int j = 0; j < g_m; j++) {
        if (req[j] > g_avail[j]) {
            ui_warn("P%d must WAIT: resource %d is not available in the requested amount.", p, j);
            log_event("RESOURCE", "Request by P%d must wait (not available)", p);
            return;
        }
    }
    for (int j = 0; j < g_m; j++) { g_avail[j] -= req[j]; g_alloc[p][j] += req[j]; g_need[p][j] -= req[j]; }
    int seq[MAXP];
    if (is_safe(0, seq)) {
        ui_success("Request GRANTED: the resulting state is safe.");
        printf("Safe sequence: ");
        for (int i = 0; i < g_n; i++) printf("P%d%s", seq[i], i + 1 < g_n ? " -> " : "\n");
        log_event("RESOURCE", "Request by P%d granted (state remains safe)", p);
    } else {
        for (int j = 0; j < g_m; j++) { g_avail[j] += req[j]; g_alloc[p][j] -= req[j]; g_need[p][j] += req[j]; }
        ui_error("Request DENIED: granting it would leave the system in an UNSAFE state.");
        log_event("RESOURCE", "Request by P%d denied (would be unsafe)", p);
    }
}

static void explain(void) {
    printf("%sSafe and unsafe states%s\n", C_BOLD, C_RESET);
    printf("  Need = Maximum - Allocation (what a process may still ask for).\n\n");
    printf("  SAFE   : there is at least one order (a safe sequence) in which every\n"
           "           process can obtain its remaining Need, finish and release its\n"
           "           resources. Deadlock cannot occur if the system follows it.\n");
    printf("  UNSAFE : no such order exists. Deadlock is not certain, but it is possible\n"
           "           and the OS can no longer guarantee that all processes finish.\n\n");
    printf("  Banker's algorithm only grants a request when the state that results is\n"
           "  still safe; otherwise the requesting process must wait.\n");
}

void resource_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("RESOURCE MANAGEMENT (BANKER'S ALGORITHM)");
        ui_menu_item(1, "Enter data and check safe state");
        ui_menu_item(2, "Load sample SAFE example");
        ui_menu_item(3, "Load sample UNSAFE example");
        ui_menu_item(4, "Re-run safety check on current data");
        ui_menu_item(5, "Request resources for a process");
        ui_menu_item(6, "Show current state (Allocation / Max / Need)");
        ui_menu_item(7, "Explain safe vs unsafe states");
        ui_menu_item(8, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 8);
        if (c == 8) return;
        printf("\n");
        if (c >= 4 && c <= 6 && !g_loaded) {
            ui_error("No data loaded yet. Use option 1, 2 or 3 first.");
        } else {
            switch (c) {
                case 1: enter_data(); break;
                case 2: load_sample(1); break;
                case 3: load_sample(0); break;
                case 4: analyze(); break;
                case 5: request_resources(); break;
                case 6: show_state(); break;
                case 7: explain(); break;
                default: break;
            }
        }
        ui_pause();
    }
}
