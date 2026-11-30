#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include "terminal_ui.h"
#include "system_info.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

const char *C_RESET = "", *C_RED = "", *C_GREEN = "", *C_YELLOW = "", *C_BLUE = "";
const char *C_MAGENTA = "", *C_CYAN = "", *C_WHITE = "", *C_BOLD = "", *C_DIM = "";

static int g_tty_out = 0, g_tty_in = 0, g_fast = 0;

void ui_init(void) {
    g_tty_out = isatty(STDOUT_FILENO);
    g_tty_in = isatty(STDIN_FILENO);
    /* No delays when output is piped or MINIOS_FAST is set (used by tests). */
    g_fast = (getenv("MINIOS_FAST") != NULL) || !g_tty_out;
    int color = (g_tty_out && getenv("NO_COLOR") == NULL) || getenv("MINIOS_COLOR") != NULL;
    if (color) {
        C_RESET = "\033[0m";   C_RED = "\033[31m";     C_GREEN = "\033[32m";
        C_YELLOW = "\033[33m"; C_BLUE = "\033[34m";    C_MAGENTA = "\033[35m";
        C_CYAN = "\033[36m";   C_WHITE = "\033[97m";   C_BOLD = "\033[1m";
        C_DIM = "\033[2m";
    }
}

int ui_is_interactive(void) { return g_tty_in; }

void ui_clear(void) {
    if (g_tty_out) {
        printf("\033[H\033[2J\033[3J");
        fflush(stdout);
    } else {
        printf("\n");
    }
}

void ui_sleep_ms(int ms) {
    if (g_fast || ms <= 0) return;
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

void ui_line(char ch, int width) {
    for (int i = 0; i < width; i++) putchar(ch);
    putchar('\n');
}

static void print_centered(const char *s, int width) {
    int len = (int)strlen(s);
    int pad = (width - len) / 2;
    if (pad < 0) pad = 0;
    printf("%*s%s\n", pad, "", s);
}

void ui_header(const char *title) {
    printf("%s", C_CYAN);
    ui_line('=', UI_WIDTH);
    printf("%s%s", C_BOLD, C_WHITE);
    print_centered(title, UI_WIDTH);
    printf("%s%s", C_RESET, C_CYAN);
    ui_line('=', UI_WIDTH);
    printf("%s", C_RESET);
}

void ui_banner(void) {
    static const char *logo[] = {
        " __  __ _       _  ___  ____  ",
        "|  \\/  (_)_ __ (_)/ _ \\/ ___| ",
        "| |\\/| | | '_ \\| | | | \\___ \\ ",
        "| |  | | | | | | | |_| |___) |",
        "|_|  |_|_|_| |_|_|\\___/|____/ "};
    printf("%s", C_CYAN);
    ui_line('=', UI_WIDTH);
    printf("%s", C_RESET);
    print_centered("WELCOME TO", UI_WIDTH);
    printf("%s%s", C_BOLD, C_GREEN);
    for (size_t i = 0; i < sizeof logo / sizeof logo[0]; i++) printf("%*s%s\n", 16, "", logo[i]);
    printf("%s", C_RESET);
    print_centered("OPERATING SYSTEM SIMULATOR", UI_WIDTH);
    printf("%s", C_CYAN);
    ui_line('=', UI_WIDTH);
    printf("%s\n", C_RESET);
    printf("Version      : %s\n", MINIOS_VERSION);
    printf("Architecture : %s\n", sys_arch_name());
    printf("Platform     : %s\n", sys_platform_name());
    printf("Status       : %sSYSTEM READY%s\n\n", C_GREEN, C_RESET);
}

void ui_menu_item(int num, const char *text) {
    printf("  %s%2d.%s %s\n", C_YELLOW, num, C_RESET, text);
}

static void vmsg(const char *color, const char *tag, const char *fmt, va_list ap)
    __attribute__((format(printf, 3, 0)));
static void vmsg(const char *color, const char *tag, const char *fmt, va_list ap) {
    printf("%s%s%s ", color, tag, C_RESET);
    vprintf(fmt, ap);
    printf("\n");
}

void ui_success(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vmsg(C_GREEN, "[ OK ]", fmt, ap); va_end(ap);
}
void ui_error(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vmsg(C_RED, "[ERROR]", fmt, ap); va_end(ap);
}
void ui_warn(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vmsg(C_YELLOW, "[WARN]", fmt, ap); va_end(ap);
}
void ui_info(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vmsg(C_BLUE, "[INFO]", fmt, ap); va_end(ap);
}

void ui_status_ok(const char *module) {
    printf("%s[OK]%s %s\n", C_GREEN, C_RESET, module);
    fflush(stdout);
    ui_sleep_ms(120);
}

void ui_loading(const char *msg, int total_ms) {
    const int W = 20;
    if (!g_tty_out) {
        printf("%s ... done\n", msg);
        return;
    }
    for (int i = 0; i <= W; i++) {
        printf("\r%-34s [%s", msg, C_GREEN);
        for (int k = 0; k < i; k++) putchar('#');
        printf("%s", C_DIM);
        for (int k = i; k < W; k++) putchar('.');
        printf("%s] %3d%%", C_RESET, i * 100 / W);
        fflush(stdout);
        ui_sleep_ms(total_ms / W);
    }
    printf("\n");
}

void ui_pause(void) {
    if (!g_tty_in) return; /* scripted input: nothing to wait for */
    char tmp[16];
    printf("\n%sPress ENTER to continue...%s", C_DIM, C_RESET);
    fflush(stdout);
    if (!fgets(tmp, sizeof tmp, stdin)) sys_shutdown("end of input");
    if (strchr(tmp, '\n') == NULL) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF) {}
    }
}

static void read_impl(const char *prompt, char *buf, size_t size, int trim) {
    printf("%s%s%s", C_CYAN, prompt, C_RESET);
    fflush(stdout);
    if (!fgets(buf, (int)size, stdin)) {
        buf[0] = '\0';
        sys_shutdown("end of input");
        return;
    }
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[--len] = '\0';
        if (len > 0 && buf[len - 1] == '\r') buf[--len] = '\0';
    } else if (len == size - 1) {
        int c; /* line longer than the buffer: discard the rest */
        while ((c = getchar()) != '\n' && c != EOF) {}
    }
    if (trim) {
        size_t start = 0;
        while (buf[start] && isspace((unsigned char)buf[start])) start++;
        if (start) memmove(buf, buf + start, strlen(buf + start) + 1);
        len = strlen(buf);
        while (len > 0 && isspace((unsigned char)buf[len - 1])) buf[--len] = '\0';
    }
    if (!g_tty_in) printf("%s\n", buf); /* echo scripted input for readable logs */
}

void ui_read_line(const char *prompt, char *buf, size_t size) { read_impl(prompt, buf, size, 1); }
void ui_read_raw(const char *prompt, char *buf, size_t size) { read_impl(prompt, buf, size, 0); }

int ui_read_int(const char *prompt, int min, int max) {
    char buf[64];
    for (;;) {
        ui_read_line(prompt, buf, sizeof buf);
        if (buf[0] == '\0') { ui_error("Input cannot be empty."); continue; }
        char *end;
        errno = 0;
        long v = strtol(buf, &end, 10);
        if (*end != '\0' || errno == ERANGE) { ui_error("'%s' is not a valid integer.", buf); continue; }
        if (v < min || v > max) { ui_error("Value must be between %d and %d.", min, max); continue; }
        return (int)v;
    }
}

void ui_read_ints(const char *prompt, int *out, int count, int min, int max) {
    char line[256];
    for (;;) {
        ui_read_line(prompt, line, sizeof line);
        if (line[0] == '\0') { ui_error("Input cannot be empty."); continue; }
        char *p = line;
        int got = 0, bad = 0;
        while (*p && got < count) {
            char *end;
            errno = 0;
            long v = strtol(p, &end, 10);
            if (end == p || errno == ERANGE || v < min || v > max) { bad = 1; break; }
            out[got++] = (int)v;
            p = end;
        }
        if (!bad) {
            while (*p && isspace((unsigned char)*p)) p++;
            if (got < count || *p) bad = 1;
        }
        if (bad) ui_error("Enter exactly %d integers between %d and %d, separated by spaces.", count, min, max);
        else return;
    }
}

int ui_confirm(const char *prompt) {
    char buf[32];
    for (;;) {
        ui_read_line(prompt, buf, sizeof buf);
        for (char *p = buf; *p; p++) *p = (char)tolower((unsigned char)*p);
        if (strcmp(buf, "y") == 0 || strcmp(buf, "yes") == 0) return 1;
        if (strcmp(buf, "n") == 0 || strcmp(buf, "no") == 0) return 0;
        ui_error("Please answer y or n.");
    }
}

void ui_read_name(const char *prompt, char *buf, size_t size) {
    char tmp[256];
    for (;;) {
        ui_read_line(prompt, tmp, sizeof tmp);
        if (tmp[0] == '\0') { ui_error("Name cannot be empty."); continue; }
        if (strlen(tmp) >= size) { ui_error("Name too long (max %zu characters).", size - 1); continue; }
        int ok = 1;
        for (const char *p = tmp; *p; p++)
            if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == '.')) ok = 0;
        if (!ok) { ui_error("Use only letters, digits, '_', '-' and '.'."); continue; }
        memcpy(buf, tmp, strlen(tmp) + 1);
        return;
    }
}

int ui_str_icontains(const char *hay, const char *needle) {
    size_t nl = strlen(needle), hl = strlen(hay);
    if (nl == 0) return 1;
    if (nl > hl) return 0;
    for (size_t i = 0; i + nl <= hl; i++) {
        size_t k = 0;
        while (k < nl && tolower((unsigned char)hay[i + k]) == tolower((unsigned char)needle[k])) k++;
        if (k == nl) return 1;
    }
    return 0;
}
