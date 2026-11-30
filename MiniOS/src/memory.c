#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "memory.h"
#include "logger.h"
#include "terminal_ui.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_BLOCKS 20
#define MAX_MEM_KB 1000000

typedef struct {
    int size;      /* partition size in KB */
    int allocated; /* 0 = free, 1 = in use */
    int alloc_id;  /* unique allocation id while in use */
    int req;       /* KB requested by the owner */
    char owner[16];
} MemBlock;

enum { FIRST_FIT, BEST_FIT, WORST_FIT };
static const char *ALGO_NAMES[] = {"First Fit", "Best Fit", "Worst Fit"};

static MemBlock g_blocks[MAX_BLOCKS];
static int g_nblocks = 0, g_total = 0, g_next_id = 1;

/* Choose a free partition able to hold req KB.
 *  First Fit: first free partition that is large enough.
 *  Best Fit : smallest free partition that is large enough.
 *  Worst Fit: largest free partition (leaves the biggest leftover).
 * Returns the block index or -1 if no partition fits. */
static int pick_block(const MemBlock *b, int n, int req, int algo) {
    int best = -1;
    for (int i = 0; i < n; i++) {
        if (b[i].allocated || b[i].size < req) continue;
        if (algo == FIRST_FIT) return i;
        if (best < 0 || (algo == BEST_FIT && b[i].size < b[best].size) ||
            (algo == WORST_FIT && b[i].size > b[best].size))
            best = i;
    }
    return best;
}

static void compute(const MemBlock *b, int n, int total, MemStats *s) {
    memset(s, 0, sizeof *s);
    s->configured = total > 0;
    s->total = total;
    s->blocks = n;
    int part = 0;
    for (int i = 0; i < n; i++) {
        part += b[i].size;
        if (b[i].allocated) { s->allocated++; s->used += b[i].size; }
        else s->free_blocks += b[i].size;
    }
    s->unpartitioned = total - part;
    s->utilization = total > 0 ? 100.0 * s->used / total : 0.0;
}

void mem_get_stats(MemStats *out) { compute(g_blocks, g_nblocks, g_total, out); }

static void print_table(const MemBlock *b, int n) {
    printf("%s %-6s %-10s %-10s %-8s %-16s %-9s %-9s%s\n", C_BOLD, "BLOCK", "SIZE(KB)", "STATUS",
           "ALLOC-ID", "PROCESS", "REQ(KB)", "FRAG(KB)", C_RESET);
    ui_line('-', 78);
    for (int i = 0; i < n; i++) {
        if (b[i].allocated)
            printf(" %-6d %-10d %s%-10s%s %-8d %-16s %-9d %-9d\n", i + 1, b[i].size, C_RED, "ALLOCATED",
                   C_RESET, b[i].alloc_id, b[i].owner, b[i].req, b[i].size - b[i].req);
        else
            printf(" %-6d %-10d %s%-10s%s %-8s %-16s %-9s %-9s\n", i + 1, b[i].size, C_GREEN, "FREE",
                   C_RESET, "-", "-", "-", "-");
    }
    ui_line('-', 78);
}

static void print_stats_block(const MemBlock *b, int n, int total) {
    MemStats s;
    compute(b, n, total, &s);
    int largest_free = 0, frag = 0;
    for (int i = 0; i < n; i++) {
        if (!b[i].allocated && b[i].size > largest_free) largest_free = b[i].size;
        if (b[i].allocated) frag += b[i].size - b[i].req;
    }
    printf("%sMemory statistics%s\n", C_BOLD, C_RESET);
    printf("  Total memory           : %d KB\n", s.total);
    printf("  Unpartitioned          : %d KB\n", s.unpartitioned);
    printf("  Used (allocated blocks): %d KB   (%d of %d blocks)\n", s.used, s.allocated, s.blocks);
    printf("  Free (free blocks)     : %d KB   (largest free block: %d KB)\n", s.free_blocks, largest_free);
    printf("  Internal fragmentation : %d KB\n", frag);
    printf("  Utilization            : %.1f%%  [", s.utilization);
    int bars = (int)(s.utilization / 5.0 + 0.5);
    for (int i = 0; i < 20; i++) putchar(i < bars ? '#' : '.');
    printf("]\n");
}

static int need_config(void) {
    if (g_total <= 0) {
        ui_error("Memory is not configured yet. Choose 'Configure memory' or 'Load sample layout' first.");
        return 1;
    }
    return 0;
}

static void reset_blocks(void) {
    memset(g_blocks, 0, sizeof g_blocks);
    g_next_id = 1;
}

static void configure(void) {
    MemStats s;
    mem_get_stats(&s);
    if (s.allocated > 0) ui_warn("Reconfiguring discards the %d current allocation(s).", s.allocated);
    int total = ui_read_int("Total memory size in KB (1-1000000): ", 1, MAX_MEM_KB);
    int nb = ui_read_int("Number of memory blocks (1-20): ", 1, total < MAX_BLOCKS ? total : MAX_BLOCKS);
    MemBlock tmp[MAX_BLOCKS];
    memset(tmp, 0, sizeof tmp);
    int used = 0;
    for (int i = 0; i < nb; i++) {
        int max = total - used - (nb - i - 1); /* leave at least 1 KB for each remaining block */
        char prompt[96];
        snprintf(prompt, sizeof prompt, "Size of block %d in KB (1-%d): ", i + 1, max);
        tmp[i].size = ui_read_int(prompt, 1, max);
        used += tmp[i].size;
    }
    reset_blocks();
    memcpy(g_blocks, tmp, sizeof tmp);
    g_nblocks = nb;
    g_total = total;
    ui_success("Memory configured: %d KB total, %d block(s), %d KB unpartitioned.", total, nb, total - used);
    log_event("MEMORY", "Configured total=%dKB blocks=%d", total, nb);
}

static void load_sample(void) {
    static const int sizes[] = {100, 500, 200, 300, 600};
    reset_blocks();
    g_nblocks = 5;
    g_total = 1700;
    for (int i = 0; i < 5; i++) g_blocks[i].size = sizes[i];
    ui_success("Sample layout loaded: blocks of 100, 500, 200, 300, 600 KB (total 1700 KB).");
    log_event("MEMORY", "Loaded sample layout total=1700KB blocks=5");
}

static void allocate(void) {
    if (need_config()) return;
    char name[16];
    ui_read_name("Process name (max 15 chars): ", name, sizeof name);
    int req = ui_read_int("Memory required in KB: ", 1, MAX_MEM_KB);
    printf("  1. First Fit   2. Best Fit   3. Worst Fit\n");
    int algo = ui_read_int("Algorithm: ", 1, 3) - 1;
    int idx = pick_block(g_blocks, g_nblocks, req, algo);
    if (idx < 0) {
        MemStats s;
        mem_get_stats(&s);
        ui_error("Insufficient memory: no free block can hold %d KB (%s).", req, ALGO_NAMES[algo]);
        if (s.free_blocks >= req)
            ui_info("%d KB is free in total, but split across blocks that are each too small (external fragmentation).",
                    s.free_blocks);
        log_event("MEMORY", "Allocation FAILED process=%s request=%dKB algo=%s", name, req, ALGO_NAMES[algo]);
        return;
    }
    MemBlock *b = &g_blocks[idx];
    b->allocated = 1;
    b->alloc_id = g_next_id++;
    b->req = req;
    snprintf(b->owner, sizeof b->owner, "%s", name);
    ui_success("'%s' (%d KB) -> Block %d (%d KB) using %s. Allocation ID %d, internal fragmentation %d KB.",
               name, req, idx + 1, b->size, ALGO_NAMES[algo], b->alloc_id, b->size - req);
    log_event("MEMORY", "Allocated process=%s request=%dKB block=%d(%dKB) algo=%s id=%d", name, req, idx + 1,
              b->size, ALGO_NAMES[algo], b->alloc_id);
}

static void deallocate(void) {
    if (need_config()) return;
    MemStats s;
    mem_get_stats(&s);
    if (s.allocated == 0) { ui_warn("Nothing is allocated, so there is nothing to free."); return; }
    print_table(g_blocks, g_nblocks);
    int id = ui_read_int("Allocation ID to free: ", 1, INT_MAX);
    for (int i = 0; i < g_nblocks; i++) {
        if (g_blocks[i].allocated && g_blocks[i].alloc_id == id) {
            ui_success("Freed Block %d (%d KB) held by '%s'.", i + 1, g_blocks[i].size, g_blocks[i].owner);
            log_event("MEMORY", "Deallocated process=%s block=%d(%dKB) id=%d", g_blocks[i].owner, i + 1,
                      g_blocks[i].size, id);
            g_blocks[i].allocated = 0;
            g_blocks[i].alloc_id = 0;
            g_blocks[i].req = 0;
            g_blocks[i].owner[0] = '\0';
            return;
        }
    }
    ui_error("No active allocation with ID %d.", id);
}

/* Run all three algorithms on the same requests, starting from empty blocks. */
static void compare(void) {
    if (need_config()) return;
    int n = ui_read_int("Number of process requests (1-20): ", 1, 20);
    int req[20];
    for (int i = 0; i < n; i++) {
        char prompt[64];
        snprintf(prompt, sizeof prompt, "Memory needed by P%d in KB: ", i + 1);
        req[i] = ui_read_int(prompt, 1, MAX_MEM_KB);
    }
    for (int algo = 0; algo < 3; algo++) {
        MemBlock tmp[MAX_BLOCKS];
        memset(tmp, 0, sizeof tmp);
        for (int i = 0; i < g_nblocks; i++) tmp[i].size = g_blocks[i].size;
        printf("\n%s=== %s ===%s\n", C_BOLD, ALGO_NAMES[algo], C_RESET);
        printf("%s %-8s %-9s %-14s %-9s%s\n", C_BOLD, "PROCESS", "REQ(KB)", "BLOCK(KB)", "FRAG(KB)", C_RESET);
        int ok = 0;
        for (int i = 0; i < n; i++) {
            int idx = pick_block(tmp, g_nblocks, req[i], algo);
            if (idx < 0) {
                printf(" P%-7d %-9d %s%-14s%s %-9s\n", i + 1, req[i], C_RED, "NOT ALLOCATED", C_RESET, "-");
                continue;
            }
            tmp[idx].allocated = 1;
            tmp[idx].req = req[i];
            printf(" P%-7d %-9d Block %d (%d)%*s %-9d\n", i + 1, req[i], idx + 1, tmp[idx].size, 3, "",
                   tmp[idx].size - req[i]);
            ok++;
        }
        print_stats_block(tmp, g_nblocks, g_total);
        printf("  Allocated %d of %d requests\n", ok, n);
        log_event("MEMORY", "Comparison %s: allocated %d of %d requests", ALGO_NAMES[algo], ok, n);
    }
}

void memory_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("MEMORY MANAGEMENT");
        ui_menu_item(1, "Configure memory (total + block sizes)");
        ui_menu_item(2, "Load sample layout");
        ui_menu_item(3, "Allocate memory to a process");
        ui_menu_item(4, "Deallocate memory");
        ui_menu_item(5, "Display memory allocation table");
        ui_menu_item(6, "Memory statistics (used/free/utilization)");
        ui_menu_item(7, "Compare First/Best/Worst Fit on a request list");
        ui_menu_item(8, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 8);
        if (c == 8) return;
        printf("\n");
        switch (c) {
            case 1: configure(); break;
            case 2: load_sample(); break;
            case 3: allocate(); break;
            case 4: deallocate(); break;
            case 5: if (!need_config()) print_table(g_blocks, g_nblocks); break;
            case 6: if (!need_config()) print_stats_block(g_blocks, g_nblocks, g_total); break;
            case 7: compare(); break;
            default: break;
        }
        ui_pause();
    }
}
