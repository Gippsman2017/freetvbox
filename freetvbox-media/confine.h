#ifndef FREETVBOX_MEDIA_CONFINE_H
#define FREETVBOX_MEDIA_CONFINE_H

#define CONFINE_READER_ID 7411
#define CONFINE_FETCHER_ID 7412
#define CONFINE_EXFAT_ID 7413
#define CONFINE_NICE 5

struct confine_limits {
  int memory_mb;
  int open_files;
};

int confine_to(const char *root, int id);
int confine_lock(const struct confine_limits *limits);
void confine_close_from(int first);

#endif
