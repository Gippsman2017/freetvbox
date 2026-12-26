#ifndef FREETVBOX_DISK_FLUSH_H
#define FREETVBOX_DISK_FLUSH_H

int disk_flush(const char *written_path);
int disk_flush_open(int file);
int disk_flush_all_before_restart(void);

#endif
