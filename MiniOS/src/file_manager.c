#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "file_manager.h"
#include "logger.h"
#include "system_info.h"
#include "terminal_ui.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_FILES 512
#define MAX_NAME 64
#define PATH_BUF (PATH_MAX + 128)

typedef struct { char name[256]; long size; time_t mtime; } FEntry;
static FEntry g_entries[MAX_FILES];

/* A valid name is 1-64 chars of [A-Za-z0-9._-], does not start with '.', and
 * never contains "..". Since '/' and '\' are rejected, a name can only ever
 * refer to a file directly inside storage/ (no path traversal). */
int fm_valid_filename(const char *name) {
    size_t len = strlen(name);
    if (len == 0 || len > MAX_NAME) return 0;
    if (name[0] == '.') return 0;
    if (strstr(name, "..") != NULL) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(isalnum(c) || c == '.' || c == '_' || c == '-')) return 0;
    }
    return 1;
}

static int is_regular(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static int exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

/* Prompt for a file name, validate it and build its full path in storage/. */
static int ask_filename(const char *prompt, char *name, size_t nsize, char *path, size_t psize) {
    ui_read_line(prompt, name, nsize);
    if (name[0] == '\0') { ui_error("File name cannot be empty."); return 0; }
    if (!fm_valid_filename(name)) {
        ui_error("Invalid file name '%s'. Use 1-%d characters: letters, digits, '.', '_' or '-'. "
                 "No '/', no '..', and it cannot start with '.'.", name, MAX_NAME);
        return 0;
    }
    int w = snprintf(path, psize, "%s/%s", sys_storage_dir(), name);
    if (w < 0 || (size_t)w >= psize) { ui_error("Path is too long."); return 0; }
    return 1;
}

static int read_text_into(FILE *f) {
    printf("Enter text. Finish with a single '.' on a line by itself.\n");
    char line[1024];
    int count = 0;
    for (;;) {
        ui_read_raw("> ", line, sizeof line);
        if (strcmp(line, ".") == 0) break;
        fprintf(f, "%s\n", line);
        count++;
    }
    return count;
}

static void create_file(void) {
    char name[128], path[PATH_BUF];
    if (!ask_filename("New file name: ", name, sizeof name, path, sizeof path)) return;
    if (exists(path)) { ui_error("'%s' already exists.", name); return; }
    FILE *f = fopen(path, "w");
    if (!f) { ui_error("Cannot create '%s'.", name); return; }
    ui_success("File '%s' created.", name);
    log_event("FILE", "Created file %s", name);
    if (ui_confirm("Add initial content now? (y/n): ")) {
        int lines = read_text_into(f);
        ui_success("%d line(s) written.", lines);
        log_event("FILE", "Wrote %d line(s) to new file %s", lines, name);
    }
    fclose(f);
}

static void read_file(void) {
    char name[128], path[PATH_BUF];
    if (!ask_filename("File to read: ", name, sizeof name, path, sizeof path)) return;
    if (!is_regular(path)) { ui_error("File '%s' does not exist.", name); return; }
    FILE *f = fopen(path, "r");
    if (!f) { ui_error("Cannot open '%s' for reading.", name); return; }
    printf("%s--- %s ---%s\n", C_BOLD, name, C_RESET);
    char line[512];
    int lineno = 0, at_start = 1, any = 0;
    while (fgets(line, sizeof line, f)) {
        if (at_start) printf("%s%4d |%s ", C_DIM, ++lineno, C_RESET);
        fputs(line, stdout);
        at_start = strchr(line, '\n') != NULL;
        any = 1;
    }
    if (!any) printf("(file is empty)\n");
    else if (!at_start) printf("\n");
    printf("%s--- end of file ---%s\n", C_BOLD, C_RESET);
    fclose(f);
    log_event("FILE", "Read file %s", name);
}

static void write_or_append(int append) {
    char name[128], path[PATH_BUF];
    if (!ask_filename(append ? "File to append to: " : "File to overwrite: ", name, sizeof name, path,
                      sizeof path))
        return;
    if (!is_regular(path)) { ui_error("File '%s' does not exist. Create it first.", name); return; }
    if (!append) ui_warn("Existing content of '%s' will be replaced.", name);
    FILE *f = fopen(path, append ? "a" : "w");
    if (!f) { ui_error("Cannot open '%s' for writing.", name); return; }
    int lines = read_text_into(f);
    fclose(f);
    ui_success("%d line(s) %s '%s'.", lines, append ? "appended to" : "written to", name);
    log_event("FILE", "%s %d line(s) to %s", append ? "Appended" : "Wrote", lines, name);
}

static void delete_file(void) {
    char name[128], path[PATH_BUF];
    if (!ask_filename("File to delete: ", name, sizeof name, path, sizeof path)) return;
    if (!is_regular(path)) { ui_error("File '%s' does not exist.", name); return; }
    if (!ui_confirm("Delete this file permanently? (y/n): ")) { ui_info("Deletion cancelled."); return; }
    if (remove(path) != 0) { ui_error("Could not delete '%s'.", name); return; }
    ui_success("File '%s' deleted.", name);
    log_event("FILE", "Deleted file %s", name);
}

static void rename_file(void) {
    char oldn[128], oldp[PATH_BUF], newn[128], newp[PATH_BUF];
    if (!ask_filename("Current file name: ", oldn, sizeof oldn, oldp, sizeof oldp)) return;
    if (!is_regular(oldp)) { ui_error("File '%s' does not exist.", oldn); return; }
    if (!ask_filename("New file name: ", newn, sizeof newn, newp, sizeof newp)) return;
    if (exists(newp)) { ui_error("'%s' already exists; refusing to overwrite.", newn); return; }
    if (rename(oldp, newp) != 0) { ui_error("Rename failed."); return; }
    ui_success("Renamed '%s' to '%s'.", oldn, newn);
    log_event("FILE", "Renamed file %s -> %s", oldn, newn);
}

static int cmp_entry(const void *a, const void *b) {
    return strcmp(((const FEntry *)a)->name, ((const FEntry *)b)->name);
}

/* Fill g_entries with regular, non-hidden files from storage/. */
static int scan_storage(void) {
    DIR *d = opendir(sys_storage_dir());
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < MAX_FILES) {
        if (e->d_name[0] == '.') continue;
        char path[PATH_BUF];
        int w = snprintf(path, sizeof path, "%s/%s", sys_storage_dir(), e->d_name);
        if (w < 0 || (size_t)w >= sizeof path) continue;
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        snprintf(g_entries[n].name, sizeof g_entries[n].name, "%s", e->d_name);
        g_entries[n].size = (long)st.st_size;
        g_entries[n].mtime = st.st_mtime;
        n++;
    }
    closedir(d);
    qsort(g_entries, (size_t)n, sizeof g_entries[0], cmp_entry);
    return n;
}

int fm_count_files(void) { return scan_storage(); }

static void print_entries(int n, const char *filter) {
    printf("%s %-40s %10s  %s%s\n", C_BOLD, "NAME", "SIZE(B)", "MODIFIED", C_RESET);
    ui_line('-', 72);
    int shown = 0;
    long total = 0;
    for (int i = 0; i < n; i++) {
        if (filter && !ui_str_icontains(g_entries[i].name, filter)) continue;
        char tb[32];
        strftime(tb, sizeof tb, "%Y-%m-%d %H:%M", localtime(&g_entries[i].mtime));
        printf(" %-40s %10ld  %s\n", g_entries[i].name, g_entries[i].size, tb);
        total += g_entries[i].size;
        shown++;
    }
    ui_line('-', 72);
    printf("%d file(s), %ld bytes\n", shown, total);
}

static void list_files(void) {
    int n = scan_storage();
    printf("Directory: %s\n", sys_storage_dir());
    if (n == 0) { ui_warn("The storage directory is empty."); return; }
    print_entries(n, NULL);
    log_event("FILE", "Listed files (%d)", n);
}

static void search_file(void) {
    char q[128];
    ui_read_line("Search text (part of a file name): ", q, sizeof q);
    if (q[0] == '\0') { ui_error("Search text cannot be empty."); return; }
    int n = scan_storage(), matches = 0;
    for (int i = 0; i < n; i++) if (ui_str_icontains(g_entries[i].name, q)) matches++;
    if (matches == 0) ui_warn("No file name contains '%s'.", q);
    else print_entries(n, q);
    log_event("FILE", "Searched files for '%s' (%d match(es))", q, matches);
}

void file_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("FILE MANAGEMENT");
        printf("%sSandbox: %s%s\n\n", C_DIM, sys_storage_dir(), C_RESET);
        ui_menu_item(1, "Create File");
        ui_menu_item(2, "Read File");
        ui_menu_item(3, "Write File (overwrite)");
        ui_menu_item(4, "Append File");
        ui_menu_item(5, "Delete File");
        ui_menu_item(6, "Rename File");
        ui_menu_item(7, "List Files");
        ui_menu_item(8, "Search File");
        ui_menu_item(9, "Back to Main Menu");
        printf("\n");
        int c = ui_read_int("Enter your choice: ", 1, 9);
        if (c == 9) return;
        printf("\n");
        switch (c) {
            case 1: create_file(); break;
            case 2: read_file(); break;
            case 3: write_or_append(0); break;
            case 4: write_or_append(1); break;
            case 5: delete_file(); break;
            case 6: rename_file(); break;
            case 7: list_files(); break;
            case 8: search_file(); break;
            default: break;
        }
        ui_pause();
    }
}
