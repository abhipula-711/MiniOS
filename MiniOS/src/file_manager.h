/* file_manager.h - file operations confined to MiniOS/storage/. */
#ifndef FILE_MANAGER_H
#define FILE_MANAGER_H

void file_menu(void);
int fm_valid_filename(const char *name);
int fm_count_files(void);

#endif
