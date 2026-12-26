#ifndef FREETVBOX_PROCESS_HEALTH_H
#define FREETVBOX_PROCESS_HEALTH_H

#include <stddef.h>

#define PROCESS_HEALTH_FIRST_MS 60000u
#define PROCESS_HEALTH_INTERVAL_MS 600000u

struct process_health {
  long rss_kb;
  long hwm_kb;
  int threads;
  int fds;
};

int process_health_parse_status(const char *text, struct process_health *health);
int process_health_count_fds(const char *directory);
int process_health_read(struct process_health *health);
int process_health_format(const struct process_health *health, unsigned long lv_mem_used,
  char *out, size_t size);

#endif
