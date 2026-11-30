/* system_info.h - paths, uptime, host information and shutdown. */
#ifndef SYSTEM_INFO_H
#define SYSTEM_INFO_H

#include <stddef.h>

#define MINIOS_VERSION "1.0"

void sys_init(const char *argv0);
const char *sys_root(void);
const char *sys_storage_dir(void);
const char *sys_log_path(void);
int sys_ensure_dir(const char *path);
long sys_uptime_seconds(void);
void sys_format_uptime(char *buf, size_t size);
const char *sys_platform_name(void);
const char *sys_arch_name(void);
void sys_show_info(void);
void sys_show_status(void);
void sys_shutdown(const char *reason);

#endif
