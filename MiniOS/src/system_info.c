#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "system_info.h"
#include "file_manager.h"
#include "logger.h"
#include "memory.h"
#include "process.h"
#include "terminal_ui.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static char g_root[PATH_MAX];
static char g_storage[PATH_MAX + 32];
static char g_logdir[PATH_MAX + 32];
static char g_logpath[PATH_MAX + 64];
static time_t g_start;

int sys_ensure_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) return S_ISDIR(st.st_mode) ? 0 : -1;
    return mkdir(path, 0755);
}

/* The project root is the parent of the directory holding the executable
 * (MiniOS/build/minios -> MiniOS). Falls back to the current directory. */
void sys_init(const char *argv0) {
    g_start = time(NULL);
    g_root[0] = '\0';
    const char *env = getenv("MINIOS_HOME");
    char tmp[PATH_MAX];
    if (env && *env) {
        snprintf(g_root, sizeof g_root, "%s", env);
    } else if (argv0 && strchr(argv0, '/') && realpath(argv0, tmp)) {
        char *slash = strrchr(tmp, '/');
        if (slash && slash != tmp) {
            *slash = '\0';
            size_t l = strlen(tmp);
            if (l >= 6 && strcmp(tmp + l - 6, "/build") == 0) {
                tmp[l - 6] = '\0';
                snprintf(g_root, sizeof g_root, "%s", tmp);
            }
        }
    }
    if (g_root[0] == '\0' && !getcwd(g_root, sizeof g_root)) snprintf(g_root, sizeof g_root, ".");
    snprintf(g_storage, sizeof g_storage, "%s/storage", g_root);
    snprintf(g_logdir, sizeof g_logdir, "%s/logs", g_root);
    snprintf(g_logpath, sizeof g_logpath, "%s/system.log", g_logdir);
    sys_ensure_dir(g_storage);
    sys_ensure_dir(g_logdir);
}

const char *sys_root(void) { return g_root; }
const char *sys_storage_dir(void) { return g_storage; }
const char *sys_log_path(void) { return g_logpath; }

long sys_uptime_seconds(void) { return (long)difftime(time(NULL), g_start); }

void sys_format_uptime(char *buf, size_t size) {
    long s = sys_uptime_seconds();
    snprintf(buf, size, "%ldh %02ldm %02lds", s / 3600, (s % 3600) / 60, s % 60);
}

const char *sys_platform_name(void) {
#if defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#else
    return "Unknown";
#endif
}

const char *sys_arch_name(void) {
#if defined(__aarch64__) || defined(__arm64__)
    return "ARM64";
#elif defined(__x86_64__)
    return "x86_64";
#else
    return "Unknown";
#endif
}

void sys_show_info(void) {
    char up[32];
    sys_format_uptime(up, sizeof up);
    ui_clear();
    ui_header("SYSTEM INFORMATION");

    printf("%s-- MiniOS simulator --%s\n", C_BOLD, C_RESET);
    printf("  OS name            : MiniOS (simulated)\n");
    printf("  Version            : %s\n", MINIOS_VERSION);
    printf("  Built for          : %s / %s\n", sys_platform_name(), sys_arch_name());
    printf("  Application uptime : %s\n", up);
    printf("  Project root       : %s\n", sys_root());
    printf("  Storage directory  : %s\n", sys_storage_dir());
    printf("  Files in storage   : %d\n", fm_count_files());
    printf("  Log file           : %s\n", sys_log_path());

    struct utsname u;
    printf("\n%s-- Host system (REAL values reported by the host via uname) --%s\n", C_BOLD, C_RESET);
    if (uname(&u) == 0) {
        printf("  Host OS            : %s %s\n", u.sysname, u.release);
        printf("  Host architecture  : %s\n", u.machine);
    } else {
        printf("  Host information unavailable.\n");
    }

    printf("\n%s-- Simulated statistics (MiniOS internal, NOT host values) --%s\n", C_BOLD, C_RESET);
    printf("  Total processes    : %d\n", process_total_created());
    printf("  Active processes   : %d\n", process_active());
    printf("  Terminated         : %d\n", process_terminated());
    MemStats ms;
    mem_get_stats(&ms);
    if (ms.configured) {
        printf("  Simulated memory   : %d KB total, %d KB used, %d KB free (partitions)\n",
               ms.total, ms.used, ms.free_blocks);
        printf("  Memory utilization : %.1f%%\n", ms.utilization);
        printf("  Allocations        : %d of %d blocks in use\n", ms.allocated, ms.blocks);
    } else {
        printf("  Simulated memory   : not configured yet (use Memory Management)\n");
    }
    printf("  Log entries (run)  : %ld\n", logger_session_entries());
}

void sys_show_status(void) {
    char up[32];
    sys_format_uptime(up, sizeof up);
    MemStats ms;
    mem_get_stats(&ms);
    printf("%sMiniOS status%s\n", C_BOLD, C_RESET);
    printf("  State      : %sRUNNING%s\n", C_GREEN, C_RESET);
    printf("  Uptime     : %s\n", up);
    printf("  Processes  : %d active / %d total\n", process_active(), process_total_created());
    if (ms.configured) printf("  Memory     : %.1f%% utilized (%d/%d KB)\n", ms.utilization, ms.used, ms.total);
    else printf("  Memory     : not configured\n");
    printf("  Files      : %d in storage\n", fm_count_files());
}

void sys_shutdown(const char *reason) {
    static int in_progress = 0;
    if (in_progress) exit(0);
    in_progress = 1;
    log_event("SYSTEM", "MiniOS shutdown (%s)", reason);
    printf("\n");
    ui_loading("Stopping modules", 500);
    ui_loading("Flushing activity log", 300);
    logger_close();
    printf("%sMiniOS has shut down. Goodbye!%s\n", C_GREEN, C_RESET);
    exit(0);
}
