#ifndef FREETVBOX_DISK_NOTICE_H
#define FREETVBOX_DISK_NOTICE_H

#include "ui.h"

struct disk_notice_seen {
  enum ui_disk_concern concern;
  long worn_sectors;
};

void disk_notice_load(const char *path);
enum ui_disk_concern disk_notice_due(const struct ui_sensors *sensors);
void disk_notice_seen(const struct ui_sensors *sensors);
struct disk_notice_seen disk_notice_last_seen(void);
void disk_notice_describe(const struct ui_sensors *sensors, struct ui_notice *notice);

#endif
