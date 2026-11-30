/* logger.h - timestamped activity log written to logs/system.log. */
#ifndef LOGGER_H
#define LOGGER_H

#if defined(__GNUC__) || defined(__clang__)
#define LOG_PRINTF(a, b) __attribute__((format(printf, a, b)))
#else
#define LOG_PRINTF(a, b)
#endif

void logger_init(void);
void logger_close(void);
void log_event(const char *category, const char *fmt, ...) LOG_PRINTF(2, 3);
long logger_session_entries(void);
void logs_menu(void);

#endif
