#ifndef FREETVBOX_WIFI_BOOT_H
#define FREETVBOX_WIFI_BOOT_H

struct wifi_boot_paths {
  const char *enabled;
  const char *attempt;
  const char *interface;
  const char *started_this_boot;
  const char *retried;
};

enum wifi_boot_step {
  WIFI_BOOT_OFF,
  WIFI_BOOT_LOAD,
  WIFI_BOOT_ALREADY_LOADED,
  WIFI_BOOT_STARTED_EARLIER_THIS_BOOT,
  WIFI_BOOT_SKIP_AFTER_UNFINISHED_LOAD,
};

enum wifi_boot_step wifi_boot_begin(const struct wifi_boot_paths *paths);
enum wifi_boot_step wifi_boot_retry(const struct wifi_boot_paths *paths);
void wifi_boot_finish(const struct wifi_boot_paths *paths);
const char *wifi_boot_step_name(enum wifi_boot_step step);

#endif
