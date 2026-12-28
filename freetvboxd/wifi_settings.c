#include <ctype.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cjson/cJSON.h"
#include "disk_flush.h"
#include "network.h"
#include "wifi_settings.h"

#define SCAN_WAIT_SECONDS 5
#define SCAN_OUTPUT_LIMIT (96 * 1024)
#define CONF_FILE "/tmp/sda1/freetvbox/wifi.conf"
#define CONF_TEMP_FILE "/tmp/sda1/freetvbox/wifi.conf.new"
#define PREVIOUS_FILE "/tmp/sda1/freetvbox/wifi.conf.previous"
#define PREVIOUS_TEMP_FILE "/tmp/sda1/freetvbox/wifi.conf.previous.new"
#define CONF_LIMIT 256
#define REJOIN_FILE "/tmp/freetvbox-wifi-rejoin"
#define SSID_MAX 32
#define PSK_MIN 8
#define PSK_MAX 63
#define PSK_HEX 64
#define FIRST_5GHZ_CHANNEL 32

struct scan_block {
  struct wifi_network network;
  int open;
  int saw_capability;
  int saw_security;
};

static struct wifi_scan latest;
static pthread_mutex_t scan_lock = PTHREAD_MUTEX_INITIALIZER;
static char scan_output[SCAN_OUTPUT_LIMIT];

static int saved_setting(const char *label, char *out, size_t size);
static void *scan_thread(void *argument);
static void publish(const struct wifi_network *networks, int count);
static int read_command(const char *command, char *out, size_t size);
static void read_block_line(struct scan_block *block, const char *line);
static int finish_block(struct scan_block *block, struct wifi_network *networks, int count,
  int limit);
static int find_network(const struct wifi_network *networks, int count, const char *ssid);
static int stronger_first(const void *left, const void *right);
static int number_after(const char *line, const char *label, int *value);
static int valid_ssid(const char *ssid);
static int valid_psk(const char *psk);
static int has_line_break(const char *text);
static int write_conf(const char *ssid, const char *psk);
static int keep_previous(void);
static int read_private(const char *path, char *out, size_t size);
static int write_private(const char *path, const char *temporary, const char *text, size_t size);
static int write_all(int fd, const char *text, size_t size);
static int touch(const char *path);

int wifi_scan_start(void) {
  pthread_mutex_lock(&scan_lock);
  const int busy = latest.scanning;
  latest.scanning = 1;
  pthread_mutex_unlock(&scan_lock);
  if (busy) return 1;
  pthread_t thread;
  if (pthread_create(&thread, NULL, scan_thread, NULL)) {
    pthread_mutex_lock(&scan_lock);
    latest.scanning = 0;
    pthread_mutex_unlock(&scan_lock);
    return 2;
  }
  pthread_detach(thread);
  return 0;
}

void wifi_scan_copy(struct wifi_scan *scan) {
  pthread_mutex_lock(&scan_lock);
  *scan = latest;
  pthread_mutex_unlock(&scan_lock);
}

unsigned wifi_scan_generation(void) {
  pthread_mutex_lock(&scan_lock);
  const unsigned current = latest.generation;
  pthread_mutex_unlock(&scan_lock);
  return current;
}

int wifi_scan_parse(const char *text, struct wifi_network *networks, int limit) {
  struct scan_block block;
  memset(&block, 0, sizeof block);
  int in_block = 0;
  int count = 0;
  const char *cursor = text;
  while (*cursor) {
    const size_t length = strcspn(cursor, "\n");
    char line[512];
    const size_t kept = length < sizeof line - 1 ? length : sizeof line - 1;
    memcpy(line, cursor, kept);
    line[kept] = 0;
    cursor += length + (cursor[length] == '\n');
    if (!strncmp(line, "SSID: ", 6)) {
      if (in_block) count = finish_block(&block, networks, count, limit);
      memset(&block, 0, sizeof block);
      network_wl_ssid(line, block.network.ssid, sizeof block.network.ssid);
      in_block = 1;
      continue;
    }
    if (in_block) read_block_line(&block, line);
  }
  if (in_block) count = finish_block(&block, networks, count, limit);
  qsort(networks, (size_t)count, sizeof networks[0], stronger_first);
  return count;
}

int wifi_saved_ssid(char *out, size_t size) {
  return saved_setting("ssid=", out, size);
}

int wifi_saved_secured(void) {
  char security[16];
  saved_setting("security=", security, sizeof security);
  return strcmp(security, "open") != 0;
}

static int saved_setting(const char *label, char *out, size_t size) {
  const size_t label_length = strlen(label);
  out[0] = 0;
  FILE *file = fopen(CONF_FILE, "r");
  if (!file) return 1;
  char line[128];
  int found = 0;
  while (!found && fgets(line, sizeof line, file)) {
    if (strncmp(line, label, label_length)) continue;
    line[strcspn(line, "\r\n")] = 0;
    snprintf(out, size, "%s", line + label_length);
    found = 1;
  }
  fclose(file);
  return found ? 0 : 1;
}

enum wifi_connect_result wifi_connect(const char *ssid, const char *psk) {
  if (!valid_ssid(ssid)) return WIFI_CONNECT_BAD_SSID;
  if (!valid_psk(psk)) return WIFI_CONNECT_BAD_PASSWORD;
  if (keep_previous() || write_conf(ssid, psk)) return WIFI_CONNECT_WRITE_FAILED;
  if (touch(REJOIN_FILE)) return WIFI_CONNECT_WRITE_FAILED;
  printf("FREETVBOXD WIFI SAVED NETWORK\n");
  return WIFI_CONNECT_OK;
}

int wifi_connect_confirm(void) {
  const int failed = unlink(PREVIOUS_FILE) && access(PREVIOUS_FILE, F_OK) == 0;
  disk_flush(PREVIOUS_FILE);
  printf("FREETVBOXD WIFI NETWORK CONFIRMED\n");
  return failed;
}

int wifi_connect_revert(void) {
  char text[CONF_LIMIT];
  const int length = read_private(PREVIOUS_FILE, text, sizeof text);
  int failed = length < 0;
  if (!failed && length == 0) failed = unlink(CONF_FILE) && access(CONF_FILE, F_OK) == 0;
  if (!failed && length > 0) failed = rename(PREVIOUS_FILE, CONF_FILE);
  memset(text, 0, sizeof text);
  if (!failed) unlink(PREVIOUS_FILE);
  disk_flush(CONF_FILE);
  if (!failed) failed = touch(REJOIN_FILE);
  printf("FREETVBOXD WIFI NETWORK RESTORED FAILED=%d\n", failed);
  return failed;
}

char *wifi_scan_json(void) {
  struct wifi_scan scan;
  wifi_scan_copy(&scan);
  cJSON *root = cJSON_CreateObject();
  cJSON_AddBoolToObject(root, "scanning", scan.scanning);
  cJSON_AddNumberToObject(root, "generation", scan.generation);
  cJSON *list = cJSON_AddArrayToObject(root, "networks");
  for (int i = 0; i < scan.count; i++) {
    const struct wifi_network *network = &scan.networks[i];
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "ssid", network->ssid);
    cJSON_AddNumberToObject(item, "rssi_dbm", network->rssi_dbm);
    cJSON_AddNumberToObject(item, "bars", network->bars);
    cJSON_AddStringToObject(item, "band", network->band);
    cJSON_AddBoolToObject(item, "secured", network->secured);
    cJSON_AddItemToArray(list, item);
  }
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  return text;
}

static void *scan_thread(void *argument) {
  (void)argument;
  static struct wifi_network found[WIFI_SCAN_LIMIT];
  int count = 0;
  const int ready = access("/sys/class/net/wlan0", F_OK) == 0 && access(NETWORK_WL, X_OK) == 0;
  if (ready && !read_command(NETWORK_WL " -i wlan0 scan 2>/dev/null", scan_output,
    sizeof scan_output)) {
    sleep(SCAN_WAIT_SECONDS);
    if (!read_command(NETWORK_WL " -i wlan0 scanresults 2>/dev/null", scan_output,
      sizeof scan_output)) {
      count = wifi_scan_parse(scan_output, found, WIFI_SCAN_LIMIT);
    }
  }
  publish(found, count);
  printf("FREETVBOXD WIFI SCAN NETWORKS=%d\n", count);
  return NULL;
}

static void publish(const struct wifi_network *networks, int count) {
  pthread_mutex_lock(&scan_lock);
  memcpy(latest.networks, networks, sizeof latest.networks[0] * (size_t)count);
  latest.count = count;
  latest.scanning = 0;
  latest.generation++;
  pthread_mutex_unlock(&scan_lock);
}

static int read_command(const char *command, char *out, size_t size) {
  FILE *pipe = popen(command, "r");
  if (!pipe) return 1;
  size_t used = 0;
  size_t got;
  while ((got = fread(out + used, 1, size - 1 - used, pipe)) > 0) used += got;
  out[used] = 0;
  return pclose(pipe) != 0;
}

static void read_block_line(struct scan_block *block, const char *line) {
  number_after(line, "RSSI: ", &block->network.rssi_dbm);
  int channel = 0;
  if (number_after(line, "Channel: ", &channel)) {
    block->network.band = channel >= FIRST_5GHZ_CHANNEL ? "5GHz" : "2.4GHz";
  }
  if (strstr(line, "Capability:")) {
    block->saw_capability = 1;
    block->open = strstr(line, "WEP") == NULL;
  }
  if (strstr(line, "WPA") || strstr(line, "RSN") || strstr(line, "AKM")) block->saw_security = 1;
}

static int finish_block(struct scan_block *block, struct wifi_network *networks, int count,
  int limit) {
  struct wifi_network *network = &block->network;
  if (!network->ssid[0]) return count;
  network->secured = !(block->saw_capability && block->open && !block->saw_security);
  network->bars = network_bars(network->rssi_dbm);
  if (!network->band) network->band = "2.4GHz";
  const int existing = find_network(networks, count, network->ssid);
  if (existing >= 0) {
    struct wifi_network *kept = &networks[existing];
    const int secured = kept->secured || network->secured;
    if (network->rssi_dbm > kept->rssi_dbm) *kept = *network;
    kept->secured = secured;
    return count;
  }
  if (count >= limit) return count;
  networks[count] = *network;
  return count + 1;
}

static int find_network(const struct wifi_network *networks, int count, const char *ssid) {
  for (int i = 0; i < count; i++) {
    if (!strcmp(networks[i].ssid, ssid)) return i;
  }
  return -1;
}

static int stronger_first(const void *left, const void *right) {
  const struct wifi_network *a = left;
  const struct wifi_network *b = right;
  return b->rssi_dbm - a->rssi_dbm;
}

static int number_after(const char *line, const char *label, int *value) {
  const char *at = strstr(line, label);
  if (!at) return 0;
  at += strlen(label);
  if (!isdigit((unsigned char)*at) && *at != '-') return 0;
  *value = atoi(at);
  return 1;
}

static int valid_ssid(const char *ssid) {
  const size_t length = ssid ? strlen(ssid) : 0;
  return length > 0 && length <= SSID_MAX && !has_line_break(ssid);
}

static int valid_psk(const char *psk) {
  const size_t length = psk ? strlen(psk) : 0;
  if (!psk || has_line_break(psk)) return 0;
  if (length >= PSK_MIN && length <= PSK_MAX) return 1;
  if (length != PSK_HEX) return 0;
  for (size_t i = 0; i < length; i++) {
    if (!isxdigit((unsigned char)psk[i])) return 0;
  }
  return 1;
}

static int has_line_break(const char *text) {
  return strpbrk(text, "\r\n") != NULL;
}

static int write_conf(const char *ssid, const char *psk) {
  char text[160];
  const int length = snprintf(text, sizeof text, "ssid=%s\npsk=%s\n", ssid, psk);
  const int failed = write_private(CONF_FILE, CONF_TEMP_FILE, text, (size_t)length);
  memset(text, 0, sizeof text);
  return failed;
}

static int keep_previous(void) {
  if (access(PREVIOUS_FILE, F_OK) == 0) return 0;
  char text[CONF_LIMIT];
  const int length = read_private(CONF_FILE, text, sizeof text);
  const int failed = write_private(PREVIOUS_FILE, PREVIOUS_TEMP_FILE, text,
    length > 0 ? (size_t)length : 0);
  memset(text, 0, sizeof text);
  return failed;
}

static int read_private(const char *path, char *out, size_t size) {
  out[0] = 0;
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return 0;
  size_t used = 0;
  ssize_t got = 0;
  while (used < size - 1 && (got = read(fd, out + used, size - 1 - used)) > 0) {
    used += (size_t)got;
  }
  out[used] = 0;
  close(fd);
  return got < 0 ? -1 : (int)used;
}

static int write_private(const char *path, const char *temporary, const char *text, size_t size) {
  unlink(temporary);
  const mode_t previous_mask = umask(077);
  const int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0600);
  umask(previous_mask);
  if (fd < 0) return 1;
  const int failed = fchmod(fd, 0600) || write_all(fd, text, size) || fsync(fd);
  if (close(fd) || failed || rename(temporary, path)) {
    unlink(temporary);
    return 1;
  }
  disk_flush(path);
  return 0;
}

static int write_all(int fd, const char *text, size_t size) {
  while (size > 0) {
    const ssize_t written = write(fd, text, size);
    if (written <= 0) return 1;
    text += written;
    size -= (size_t)written;
  }
  return 0;
}

static int touch(const char *path) {
  const int fd = open(path, O_WRONLY | O_CREAT, 0600);
  if (fd < 0) return 1;
  return close(fd) != 0;
}
