#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "disk.h"
#include "logger.h"
#include "terminal_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXREQ 50
#define VIS_W 60

enum { D_FCFS = 1, D_SCAN, D_CSCAN, D_LOOK };
enum { DIR_LEFT = 1, DIR_RIGHT = 2 };
static const char *D_NAMES[] = {"", "FCFS", "SCAN (Elevator)", "C-SCAN", "LOOK"};

static int cmp_int(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

/* Build the seek sequence (seq[0] is the starting head position) and return
 * its length.
 *
 * SCAN / C-SCAN / LOOK are written once for "moving towards higher cylinders".
 * A left-moving sweep is handled by mirroring every cylinder (x -> last - x),
 * running the right-moving algorithm and mirroring the result back.
 *
 *  - SCAN  : go to the last cylinder, then reverse and service the rest.
 *  - C-SCAN: go to the last cylinder, jump to cylinder 0 (the return seek IS
 *            counted as head movement) and continue in the same direction.
 *  - LOOK  : like SCAN but turns around at the last request, not the disk end.
 */
static int build_sequence(int algo, const int *req, int n, int head, int dir, int cyls, int *seq) {
    int len = 0, last = cyls - 1;
    if (algo == D_FCFS) {
        seq[len++] = head;
        for (int i = 0; i < n; i++) seq[len++] = req[i];
        return len;
    }
    int r[MAXREQ], h = head;
    for (int i = 0; i < n; i++) r[i] = (dir == DIR_LEFT) ? last - req[i] : req[i];
    if (dir == DIR_LEFT) h = last - head;
    qsort(r, (size_t)n, sizeof r[0], cmp_int);
    int split = 0; /* r[0..split-1] are behind the head, r[split..] are ahead */
    while (split < n && r[split] < h) split++;

    seq[len++] = h;
    for (int i = split; i < n; i++) seq[len++] = r[i];
    switch (algo) {
        case D_SCAN:
            if (seq[len - 1] != last) seq[len++] = last;
            for (int i = split - 1; i >= 0; i--) seq[len++] = r[i];
            break;
        case D_CSCAN:
            if (seq[len - 1] != last) seq[len++] = last;
            if (split > 0) {
                if (r[0] != 0) seq[len++] = 0;
                for (int i = 0; i < split; i++) seq[len++] = r[i];
            }
            break;
        case D_LOOK:
            for (int i = split - 1; i >= 0; i--) seq[len++] = r[i];
            break;
        default: break;
    }
    if (dir == DIR_LEFT)
        for (int i = 0; i < len; i++) seq[i] = last - seq[i];
    return len;
}

static int total_movement(const int *seq, int len) {
    int t = 0;
    for (int i = 1; i < len; i++) t += abs(seq[i] - seq[i - 1]);
    return t;
}

static int col_of(int cyl, int cyls) {
    int last = cyls - 1;
    return last > 0 ? (int)((long)cyl * (VIS_W - 1) / last) : 0;
}

static void visualize(const int *seq, int len, int cyls) {
    char tmp[16];
    int dig = snprintf(tmp, sizeof tmp, "%d", cyls - 1);
    printf("\n%sHead movement (H = start, * = head position, - = travel)%s\n", C_BOLD, C_RESET);
    /* ruler: the first plot cell starts at column 13 (width of the row prefix) */
    printf("%*s%s0%*s%d%s\n", 13, "", C_DIM, VIS_W - dig - 1, "", cyls - 1, C_RESET);
    for (int i = 0; i < len; i++) {
        char row[VIS_W + 1];
        memset(row, ' ', VIS_W);
        row[VIS_W] = '\0';
        int c = col_of(seq[i], cyls);
        if (i > 0) {
            int p = col_of(seq[i - 1], cyls);
            int lo = p < c ? p : c, hi = p < c ? c : p;
            for (int k = lo; k <= hi; k++) row[k] = '-';
        }
        row[c] = (i == 0) ? 'H' : '*';
        printf(" %3d. %5d |%s|", i, seq[i], row);
        if (i > 0) printf(" %+d", seq[i] - seq[i - 1]);
        printf("\n");
    }
}

typedef struct { int cyls, n, head, dir; int req[MAXREQ]; } DiskInput;

static void read_input(DiskInput *in, int need_dir) {
    in->cyls = ui_read_int("Total cylinders (range 0..N-1, N = 2-100000): ", 2, 100000);
    in->n = ui_read_int("Number of disk requests (1-50): ", 1, MAXREQ);
    char prompt[96];
    snprintf(prompt, sizeof prompt, "Request queue (%d cylinders, 0-%d, space separated): ", in->n, in->cyls - 1);
    ui_read_ints(prompt, in->req, in->n, 0, in->cyls - 1);
    snprintf(prompt, sizeof prompt, "Initial head position (0-%d): ", in->cyls - 1);
    in->head = ui_read_int(prompt, 0, in->cyls - 1);
    in->dir = DIR_RIGHT;
    if (need_dir) {
        printf("  1. Towards cylinder 0 (left)    2. Towards higher cylinders (right)\n");
        in->dir = ui_read_int("Initial head direction: ", 1, 2);
    }
}

static void print_queue(const DiskInput *in) {
    printf("Disk: cylinders 0-%d   Head: %d   Requests:", in->cyls - 1, in->head);
    for (int i = 0; i < in->n; i++) printf(" %d", in->req[i]);
    printf("\n");
}

static void run_single(int algo) {
    DiskInput in;
    ui_clear();
    ui_header(D_NAMES[algo]);
    printf("\n");
    read_input(&in, algo != D_FCFS);
    int seq[MAXREQ + 8];
    int len = build_sequence(algo, in.req, in.n, in.head, in.dir, in.cyls, seq);
    int total = total_movement(seq, len);
    printf("\n");
    print_queue(&in);
    if (algo != D_FCFS) printf("Initial direction: %s\n", in.dir == DIR_LEFT ? "left (towards 0)" : "right (towards higher)");
    printf("\n%sSeek sequence:%s ", C_BOLD, C_RESET);
    for (int i = 0; i < len; i++) printf("%d%s", seq[i], i + 1 < len ? " -> " : "\n");
    printf("%sTotal head movement  :%s %s%d cylinders%s\n", C_BOLD, C_RESET, C_GREEN, total, C_RESET);
    printf("%sAverage head movement:%s %.2f cylinders per request\n", C_BOLD, C_RESET, (double)total / in.n);
    if (algo == D_CSCAN) ui_info("C-SCAN counts the return jump from the end back to cylinder 0 as head movement.");
    if (algo == D_SCAN) ui_info("SCAN always travels to the physical end of the disk before reversing.");
    visualize(seq, len, in.cyls);
    log_event("DISK", "%s executed: requests=%d head=%d total movement=%d", D_NAMES[algo], in.n, in.head, total);
}

static void run_compare(void) {
    DiskInput in;
    ui_clear();
    ui_header("COMPARE ALL ALGORITHMS");
    printf("\n");
    read_input(&in, 1);
    printf("\n");
    print_queue(&in);
    printf("\n%s %-18s %-14s %-10s%s\n", C_BOLD, "ALGORITHM", "TOTAL MOVEMENT", "AVERAGE", C_RESET);
    ui_line('-', 46);
    int best = 0, best_total = 0;
    for (int a = D_FCFS; a <= D_LOOK; a++) {
        int seq[MAXREQ + 8];
        int len = build_sequence(a, in.req, in.n, in.head, in.dir, in.cyls, seq);
        int t = total_movement(seq, len);
        printf(" %-18s %-14d %-10.2f\n", D_NAMES[a], t, (double)t / in.n);
        if (!best || t < best_total) { best = a; best_total = t; }
    }
    ui_line('-', 46);
    ui_success("Lowest head movement: %s (%d cylinders).", D_NAMES[best], best_total);
    log_event("DISK", "Comparison executed: requests=%d head=%d best=%s", in.n, in.head, D_NAMES[best]);
}

void disk_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("DISK MANAGEMENT");
        ui_menu_item(1, "FCFS");
        ui_menu_item(2, "SCAN");
        ui_menu_item(3, "C-SCAN");
        ui_menu_item(4, "LOOK");
        ui_menu_item(5, "Compare all algorithms");
        ui_menu_item(6, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 6);
        if (c == 6) return;
        if (c == 5) run_compare();
        else run_single(c);
        ui_pause();
    }
}
