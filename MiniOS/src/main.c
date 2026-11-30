#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "disk.h"
#include "file_manager.h"
#include "logger.h"
#include "memory.h"
#include "process.h"
#include "resource.h"
#include "scheduling.h"
#include "system_info.h"
#include "terminal_ui.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void show_version(void) {
    printf("MiniOS %s - Operating System Simulator (%s / %s)\n", MINIOS_VERSION, sys_platform_name(),
           sys_arch_name());
}

static void show_help(void) {
    printf("%sMain menu numbers%s\n", C_BOLD, C_RESET);
    printf("   1 process   2 scheduling   3 memory   4 files   5 disk\n");
    printf("   6 resource  7 info         8 logs     9 help    10 shutdown\n\n");
    printf("%sCommand interpreter (type at the menu prompt or inside the shell)%s\n", C_BOLD, C_RESET);
    printf("  %-11s %s\n", "help", "show this help");
    printf("  %-11s %s\n", "clear", "clear the screen");
    printf("  %-11s %s\n", "status", "quick system status");
    printf("  %-11s %s\n", "process", "open Process Management");
    printf("  %-11s %s\n", "memory", "open Memory Management");
    printf("  %-11s %s\n", "files", "open File Management");
    printf("  %-11s %s\n", "logs", "open Activity Logs");
    printf("  %-11s %s\n", "version", "show the MiniOS version");
    printf("  %-11s %s\n", "exit", "shut MiniOS down");
    printf("%sExtra commands%s: scheduling, disk, resource, info, shell, menu\n", C_DIM, C_RESET);
}

/* Execute one command line. Returns 1 if the caller should return to the
 * main menu, 0 otherwise. Unknown input prints an error. */
static int run_command(const char *line);

static void shell_loop(void) {
    ui_info("MiniOS shell. Type 'help' for commands, 'menu' to return to the menu, 'exit' to shut down.");
    for (;;) {
        char line[128];
        printf("%sminios>%s ", C_GREEN, C_RESET);
        ui_read_line("", line, sizeof line);
        if (line[0] == '\0') continue;
        if (run_command(line)) return;
    }
}

static int run_command(const char *line) {
    char cmd[64];
    size_t i = 0;
    while (line[i] && !isspace((unsigned char)line[i]) && i < sizeof cmd - 1) {
        cmd[i] = (char)tolower((unsigned char)line[i]);
        i++;
    }
    cmd[i] = '\0';

    if (!strcmp(cmd, "help")) show_help();
    else if (!strcmp(cmd, "clear")) ui_clear();
    else if (!strcmp(cmd, "status")) sys_show_status();
    else if (!strcmp(cmd, "process")) process_menu();
    else if (!strcmp(cmd, "memory")) memory_menu();
    else if (!strcmp(cmd, "files")) file_menu();
    else if (!strcmp(cmd, "logs")) logs_menu();
    else if (!strcmp(cmd, "version")) show_version();
    else if (!strcmp(cmd, "exit")) sys_shutdown("exit command");
    else if (!strcmp(cmd, "scheduling")) scheduling_menu();
    else if (!strcmp(cmd, "disk")) disk_menu();
    else if (!strcmp(cmd, "resource")) resource_menu();
    else if (!strcmp(cmd, "info")) { sys_show_info(); }
    else if (!strcmp(cmd, "shell")) shell_loop();
    else if (!strcmp(cmd, "menu")) return 1;
    else ui_error("Unknown command '%s'. Type 'help' for the list of commands.", cmd);
    return 0;
}

static void startup_screen(void) {
    ui_clear();
    ui_banner();
    printf("Initializing system modules...\n\n");
    ui_status_ok("Process Manager");
    ui_status_ok("CPU Scheduler");
    ui_status_ok("Memory Manager");
    ui_status_ok("File Manager");
    ui_status_ok("Disk Manager");
    ui_status_ok("Resource Manager");
    printf("\n%sSYSTEM INITIALIZATION COMPLETE%s\n", C_GREEN, C_RESET);
    ui_pause();
}

static void main_menu(void) {
    for (;;) {
        ui_clear();
        ui_header("MiniOS");
        ui_menu_item(1, "Process Management");
        ui_menu_item(2, "CPU Scheduling");
        ui_menu_item(3, "Memory Management");
        ui_menu_item(4, "File Management");
        ui_menu_item(5, "Disk Management");
        ui_menu_item(6, "Resource Management");
        ui_menu_item(7, "System Information");
        ui_menu_item(8, "Activity Logs");
        ui_menu_item(9, "Help / Commands");
        ui_menu_item(10, "Shutdown");
        printf("\n%sTip: you can also type a command such as 'status' or 'help'.%s\n", C_DIM, C_RESET);

        char line[128];
        ui_read_line("Enter your choice: ", line, sizeof line);
        if (line[0] == '\0') { ui_error("Input cannot be empty."); ui_pause(); continue; }

        char *end;
        long choice = strtol(line, &end, 10);
        if (*end == '\0') { /* purely numeric: menu selection */
            switch (choice) {
                case 1: process_menu(); break;
                case 2: scheduling_menu(); break;
                case 3: memory_menu(); break;
                case 4: file_menu(); break;
                case 5: disk_menu(); break;
                case 6: resource_menu(); break;
                case 7: sys_show_info(); ui_pause(); break;
                case 8: logs_menu(); break;
                case 9:
                    ui_clear();
                    ui_header("HELP / COMMANDS");
                    show_help();
                    printf("\n");
                    if (ui_confirm("Open the MiniOS command shell now? (y/n): ")) shell_loop();
                    break;
                case 10: sys_shutdown("user request"); break;
                default: ui_error("Invalid choice. Enter a number from 1 to 10."); ui_pause(); break;
            }
        } else {
            printf("\n");
            int back = run_command(line);
            if (!back && strcmp(line, "clear") != 0) ui_pause();
        }
    }
}

int main(int argc, char **argv) {
    (void)argc;
    ui_init();
    sys_init(argv[0]);
    logger_init();
    log_event("SYSTEM", "MiniOS %s startup (%s/%s)", MINIOS_VERSION, sys_platform_name(), sys_arch_name());
    startup_screen();
    main_menu();
    return 0;
}
