/* terminal_ui.h - ANSI terminal helpers and validated input routines. */
#ifndef TERMINAL_UI_H
#define TERMINAL_UI_H

#include <stddef.h>

#if defined(__GNUC__) || defined(__clang__)
#define UI_PRINTF(a, b) __attribute__((format(printf, a, b)))
#else
#define UI_PRINTF(a, b)
#endif

#define UI_WIDTH 62

/* ANSI colour strings (empty when output is not a terminal). */
extern const char *C_RESET, *C_RED, *C_GREEN, *C_YELLOW, *C_BLUE;
extern const char *C_MAGENTA, *C_CYAN, *C_WHITE, *C_BOLD, *C_DIM;

void ui_init(void);
int ui_is_interactive(void);
void ui_clear(void);
void ui_sleep_ms(int ms);
void ui_line(char ch, int width);
void ui_header(const char *title);
void ui_banner(void);
void ui_menu_item(int num, const char *text);
void ui_success(const char *fmt, ...) UI_PRINTF(1, 2);
void ui_error(const char *fmt, ...) UI_PRINTF(1, 2);
void ui_warn(const char *fmt, ...) UI_PRINTF(1, 2);
void ui_info(const char *fmt, ...) UI_PRINTF(1, 2);
void ui_status_ok(const char *module);
void ui_loading(const char *msg, int total_ms);
void ui_pause(void);

/* Input: all of these re-prompt until the input is valid. */
void ui_read_line(const char *prompt, char *buf, size_t size);  /* trimmed */
void ui_read_raw(const char *prompt, char *buf, size_t size);   /* untrimmed */
int ui_read_int(const char *prompt, int min, int max);
void ui_read_ints(const char *prompt, int *out, int count, int min, int max);
int ui_confirm(const char *prompt);
void ui_read_name(const char *prompt, char *buf, size_t size);

int ui_str_icontains(const char *hay, const char *needle);

#endif
