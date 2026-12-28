#ifndef FREETVBOX_WIFI_SETTINGS_H
#define FREETVBOX_WIFI_SETTINGS_H

#include <stddef.h>

#define WIFI_SCAN_LIMIT 32
#define WIFI_SSID_SIZE 33

enum wifi_connect_result {
  WIFI_CONNECT_OK,
  WIFI_CONNECT_BAD_SSID,
  WIFI_CONNECT_BAD_PASSWORD,
  WIFI_CONNECT_WRITE_FAILED,
};

struct wifi_network {
  char ssid[WIFI_SSID_SIZE];
  int rssi_dbm;
  int bars;
  const char *band;
  int secured;
};

struct wifi_scan {
  struct wifi_network networks[WIFI_SCAN_LIMIT];
  int count;
  int scanning;
  unsigned generation;
};

int wifi_scan_start(void);
void wifi_scan_copy(struct wifi_scan *scan);
unsigned wifi_scan_generation(void);
int wifi_scan_parse(const char *text, struct wifi_network *networks, int limit);
int wifi_saved_ssid(char *out, size_t size);
int wifi_saved_secured(void);
enum wifi_connect_result wifi_connect(const char *ssid, const char *psk);
int wifi_connect_confirm(void);
int wifi_connect_revert(void);
char *wifi_scan_json(void);

#endif
