#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "logger.h"
#include "system_info.h"
#include "terminal_ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static FILE *g_fp = NULL;
static long g_entries = 0;

void logger_init(void) {
    if (g_fp) return;
    g_fp = fopen(sys_log_path(), "a");
    if (!g_fp) fprintf(stderr, "Warning: cannot open log file %s\n", sys_log_path());
}

void logger_close(void) {
    if (g_fp) { fclose(g_fp); g_fp = NULL; }
}

long logger_session_entries(void) { return g_entries; }

/* Each entry: [YYYY-MM-DD HH:MM:SS] [CATEGORY] message */
void log_event(const char *category, const char *fmt, ...) {
    if (!g_fp) return;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char ts[32];
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", tm);
    fprintf(g_fp, "[%s] [%-10s] ", ts, category);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_fp, fmt, ap);
    va_end(ap);
    fputc('\n', g_fp);
    fflush(g_fp);
    g_entries++;
}

/* Print the last last_n lines of the log (0 = all lines). */
static void view_log(int last_n) {
    FILE *f = fopen(sys_log_path(), "r");
    if (!f) { ui_warn("No log file found yet."); return; }
    char line[1024];
    long total = 0;
    while (fgets(line, sizeof line, f)) total++;
    rewind(f);
    long skip = (last_n > 0 && total > last_n) ? total - last_n : 0;
    long i = 0;
    printf("%sLog file: %s%s\n", C_DIM, sys_log_path(), C_RESET);
    ui_line('-', UI_WIDTH);
    while (fgets(line, sizeof line, f)) {
        if (i++ >= skip) fputs(line, stdout);
    }
    ui_line('-', UI_WIDTH);
    printf("Showing %ld of %ld entries.\n", total - skip, total);
    fclose(f);
}

void logs_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("ACTIVITY LOGS");
        ui_menu_item(1, "View last 20 entries");
        ui_menu_item(2, "View all entries");
        ui_menu_item(3, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 3);
        if (c == 3) return;
        printf("\n");
        view_log(c == 1 ? 20 : 0);
        ui_pause();
    }
}
