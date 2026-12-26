#ifndef FREETVBOX_OPEN_FILES_H
#define FREETVBOX_OPEN_FILES_H

int open_files_any(const char *proc_root, const char *path);
int open_files_written(const char *proc_root, const char *path);

#endif
