#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "network.h"
#include "tvh.h"
#include "tvh_digest.h"
#include "tvheadend_logins.h"

#define PATH_LIMIT 512
#define ADMIN_PASSWORD_LENGTH 24
#define APP_PASSWORD_LENGTH 16
#define TVHEADEND_PORT 9981
#define WAKE_SECONDS 5
#define RETEND_SECONDS 60
#define RETRY_SECONDS 10
#define RESTART_GAP_SECONDS 600
#define RESTART_WAIT_LIMIT_SECONDS (3 * 60 * 60)
#define ACCESS_PROBE "/api/access/entry/grid?limit=1"
#define TVHEADEND_RESTART "killall -TERM tvheadend"
#define UPDATE_TRIAL "/root/freetvbox/update/trial"
#define ADMIN_NEW_FILE "tvheadend-admin.new"
#define HTTP_REFUSED 401
#define HTTP_FORBIDDEN 403

static char directory[PATH_LIMIT];
static pthread_mutex_t work_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static enum tvheadend_app_action pending;
static struct tvheadend_app_view shown;
static char lan_applied[LOGINS_PREFIX_TEXT];
static int tended_once;
static time_t last_tended;
static time_t last_attempt;
static time_t last_restart;
static time_t restart_wanted_since;
static int (*idle_check)(void);

static void *keep_tending(void *unused);
static enum tvheadend_app_action next_action(void);
static int tend_due(const char *lan);
static int tend_now(void);
static int ensure_admin_password(char *out, size_t size);
static int admin_confirmed(const char *password);
static int admin_is_new(void);
static int recover_lost_access(void);
static int restore_loopback(void);
static cJSON *admin_get(void *password, const char *path);
static int admin_post(void *password, const char *path, const char *form);
static int run_action(enum tvheadend_app_action action);
static int give_new_app_password(void);
static void show(enum tvheadend_app_state state, const char *password);
static void show_health(enum logins_app_health health, const char *password);
static unsigned read_lan(char *prefixes, size_t size, char *address, size_t address_size);
static int lan_interface(const struct ifaddrs *entry);
static void add_prefix(char *prefixes, size_t size, const char *prefix);
static int read_secret(const char *name, char *out, size_t size);
static int write_secret(const char *name, const char *secret);
static void remove_secret(const char *name);
static void file_path(const char *name, char *out, size_t size);
static int new_password(size_t length, char *out, size_t size);
static cJSON *port_get(void *context, const char *path);
static int port_post(void *context, const char *path, const char *form);

static const struct logins_port loopback = {port_get, port_post, NULL};

void tvheadend_logins_start(const char *data_directory, int (*tuners_idle)(void)) {
  snprintf(directory, sizeof directory, "%s", data_directory);
  idle_check = tuners_idle;
  char password[LOGINS_PASSWORD_LIMIT];
  show(read_secret(TVHEADEND_APP_FILE, password, sizeof password)
    ? TVHEADEND_APP_ON
    : TVHEADEND_APP_OFF, password);
  pthread_t thread;
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  if (pthread_create(&thread, &attributes, keep_tending, NULL)) {
    printf("FREETVBOXD TVHEADEND_LOGINS FAILED to start\n");
  }
  pthread_attr_destroy(&attributes);
}

void tvheadend_logins_view(struct tvheadend_app_view *view) {
  pthread_mutex_lock(&state_lock);
  *view = shown;
  pthread_mutex_unlock(&state_lock);
}

void tvheadend_logins_request(enum tvheadend_app_action action) {
  pthread_mutex_lock(&state_lock);
  pending = action;
  shown.state = TVHEADEND_APP_WORKING;
  shown.generation++;
  pthread_cond_signal(&wake);
  pthread_mutex_unlock(&state_lock);
}

int tvheadend_logins_apply(enum tvheadend_app_action action) {
  return run_action(action);
}

char *tvheadend_logins_json(void) {
  struct tvheadend_app_view view;
  tvheadend_logins_view(&view);
  cJSON *json = cJSON_CreateObject();
  cJSON_AddStringToObject(json, "state", tvheadend_app_state_name(view.state));
  cJSON_AddStringToObject(json, "address", view.address);
  const int has_login = view.state == TVHEADEND_APP_ON || view.state == TVHEADEND_APP_CHANGED;
  if (has_login) {
    cJSON_AddStringToObject(json, "username", view.username);
    cJSON_AddStringToObject(json, "password", view.password);
  }
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  return text;
}

const char *tvheadend_app_state_name(enum tvheadend_app_state state) {
  static const char *const names[] = {"off", "working", "on", "changed", "failed"};
  return names[state];
}

int tvheadend_logins_lan_contains(unsigned address) {
  char lan[LOGINS_PREFIX_TEXT];
  char shown[TVHEADEND_ADDRESS_LIMIT];
  read_lan(lan, sizeof lan, shown, sizeof shown);
  return logins_prefixes_contain(lan, address);
}

static void *keep_tending(void *unused) {
  (void)unused;
  for (;;) {
    const enum tvheadend_app_action action = next_action();
    if (action != TVHEADEND_APP_NO_ACTION) {
      run_action(action);
      continue;
    }
    char lan[LOGINS_PREFIX_TEXT];
    char address[TVHEADEND_ADDRESS_LIMIT];
    read_lan(lan, sizeof lan, address, sizeof address);
    if (tend_due(lan)) {
      pthread_mutex_lock(&work_lock);
      tend_now();
      pthread_mutex_unlock(&work_lock);
    }
  }
  return NULL;
}

static enum tvheadend_app_action next_action(void) {
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += WAKE_SECONDS;
  pthread_mutex_lock(&state_lock);
  while (pending == TVHEADEND_APP_NO_ACTION) {
    if (pthread_cond_timedwait(&wake, &state_lock, &until) == ETIMEDOUT) break;
  }
  const enum tvheadend_app_action action = pending;
  pending = TVHEADEND_APP_NO_ACTION;
  pthread_mutex_unlock(&state_lock);
  return action;
}

static int tend_due(const char *lan) {
  const time_t now = time(NULL);
  if (!tended_once) return now - last_attempt >= RETRY_SECONDS;
  if (strcmp(lan, lan_applied)) return 1;
  return now - last_tended >= RETEND_SECONDS;
}

static int tend_now(void) {
  last_attempt = time(NULL);
  const int status = tvh_status(ACCESS_PROBE);
  if (status < 0) return -1;
  const int refused = status == HTTP_REFUSED || status == HTTP_FORBIDDEN;
  if (refused && recover_lost_access()) return -1;
  char admin[LOGINS_PASSWORD_LIMIT];
  if (ensure_admin_password(admin, sizeof admin)) return -1;
  char app[LOGINS_PASSWORD_LIMIT] = "";
  read_secret(TVHEADEND_APP_FILE, app, sizeof app);
  char lan[LOGINS_PREFIX_TEXT];
  char address[TVHEADEND_ADDRESS_LIMIT];
  read_lan(lan, sizeof lan, address, sizeof address);
  const struct logins_wanted wanted = {admin, app, lan, admin_is_new()};
  enum logins_app_health health;
  int failed = logins_tend(&loopback, &wanted, &health);
  const int confirmed = failed ? -1 : admin_confirmed(admin);
  memset(admin, 0, sizeof admin);
  if (!failed && !confirmed) {
    write_secret(ADMIN_NEW_FILE, "1");
    printf("FREETVBOXD TVHEADEND_LOGINS ADMIN_UNCONFIRMED\n");
    failed = -1;
  }
  if (failed) {
    printf("FREETVBOXD TVHEADEND_LOGINS TEND FAILED\n");
    return -1;
  }
  if (!tended_once || strcmp(lan, lan_applied)) {
    printf("FREETVBOXD TVHEADEND_LOGINS LAN=%s\n", lan[0] ? lan : "none");
  }
  snprintf(lan_applied, sizeof lan_applied, "%s", lan);
  if (confirmed > 0) remove_secret(ADMIN_NEW_FILE);
  tended_once = 1;
  last_tended = time(NULL);
  show_health(health, app);
  return 0;
}

static int ensure_admin_password(char *out, size_t size) {
  if (read_secret(TVHEADEND_ADMIN_FILE, out, size)) return 0;
  cJSON *grid = tvh_get_json(LOGINS_PASSWORD_GRID);
  if (!grid) return -1;
  const int adopted = logins_adopt_admin(grid, out, size);
  cJSON_Delete(grid);
  if (!adopted && new_password(ADMIN_PASSWORD_LENGTH, out, size)) return -1;
  if (!adopted && write_secret(ADMIN_NEW_FILE, "1")) return -1;
  if (write_secret(TVHEADEND_ADMIN_FILE, out)) return -1;
  printf("FREETVBOXD TVHEADEND_LOGINS ADMIN=%s\n", adopted ? "adopted" : "created");
  return 0;
}

static int admin_confirmed(const char *password) {
  char lan[LOGINS_PREFIX_TEXT];
  char shown[TVHEADEND_ADDRESS_LIMIT];
  const unsigned host = read_lan(lan, sizeof lan, shown, sizeof shown);
  if (!host) {
    printf("FREETVBOXD TVHEADEND_LOGINS ADMIN_CHECK_SKIPPED no LAN address\n");
    return -1;
  }
  const int status = tvh_digest_call(host, TVHEADEND_PORT, "GET", ACCESS_PROBE, NULL,
    LOGINS_ADMIN_USERNAME, password, NULL);
  if (status != 200) printf("FREETVBOXD TVHEADEND_LOGINS ADMIN_CHECK status=%d\n", status);
  return status == 200;
}

static int admin_is_new(void) {
  char marker[8];
  return read_secret(ADMIN_NEW_FILE, marker, sizeof marker);
}

static int recover_lost_access(void) {
  if (!restore_loopback()) return 0;
  const time_t now = time(NULL);
  if (last_restart && now - last_restart < RESTART_GAP_SECONDS) return -1;
  if (!access(UPDATE_TRIAL, F_OK)) return -1;
  if (!restart_wanted_since) restart_wanted_since = now;
  const int idle = !idle_check || idle_check();
  if (!logins_restart_due(idle, restart_wanted_since, now, RESTART_WAIT_LIMIT_SECONDS)) {
    printf("FREETVBOXD TVHEADEND_LOGINS RESTART_WAITING tuners busy for %lds\n",
      (long)(now - restart_wanted_since));
    return -1;
  }
  restart_wanted_since = 0;
  last_restart = now;
  const int status = system(TVHEADEND_RESTART);
  printf("FREETVBOXD TVHEADEND_LOGINS NO_LOOPBACK_ACCESS RESTART status=%d\n", status);
  return -1;
}

static int restore_loopback(void) {
  char admin[LOGINS_PASSWORD_LIMIT];
  if (!read_secret(TVHEADEND_ADMIN_FILE, admin, sizeof admin)) return -1;
  const struct logins_port as_admin = {admin_get, admin_post, admin};
  const int restored = !logins_restore_loopback(&as_admin) && tvh_status(ACCESS_PROBE) == 200;
  memset(admin, 0, sizeof admin);
  printf("FREETVBOXD TVHEADEND_LOGINS LOOPBACK_RESTORE %s\n", restored ? "DONE" : "FAILED");
  return restored ? 0 : -1;
}

static cJSON *admin_get(void *password, const char *path) {
  char *body = NULL;
  const int status = tvh_digest_call(INADDR_LOOPBACK, TVHEADEND_PORT, "GET", path, NULL,
    LOGINS_ADMIN_USERNAME, password, &body);
  cJSON *json = status == 200 && body ? cJSON_Parse(body) : NULL;
  free(body);
  return json;
}

static int admin_post(void *password, const char *path, const char *form) {
  return tvh_digest_call(INADDR_LOOPBACK, TVHEADEND_PORT, "POST", path, form,
    LOGINS_ADMIN_USERNAME, password, NULL) == 200 ? 0 : -1;
}

static int run_action(enum tvheadend_app_action action) {
  pthread_mutex_lock(&work_lock);
  int failed = 0;
  char password[LOGINS_PASSWORD_LIMIT] = "";
  const int has_login = read_secret(TVHEADEND_APP_FILE, password, sizeof password);
  if (action == TVHEADEND_APP_TURN_OFF) {
    remove_secret(TVHEADEND_APP_FILE);
    failed = logins_remove_app(&loopback);
    show(TVHEADEND_APP_OFF, "");
  } else if (action == TVHEADEND_APP_RESET || (action == TVHEADEND_APP_TURN_ON && !has_login)) {
    failed = give_new_app_password();
  }
  if (!failed) failed = tend_now();
  if (failed && action != TVHEADEND_APP_TURN_OFF) {
    read_secret(TVHEADEND_APP_FILE, password, sizeof password);
    show(TVHEADEND_APP_FAILED, password);
  }
  printf("FREETVBOXD TVHEADEND_LOGINS APP_ACTION=%d%s\n", action, failed ? " FAILED" : "");
  pthread_mutex_unlock(&work_lock);
  return failed ? -1 : 0;
}

static int give_new_app_password(void) {
  char password[LOGINS_PASSWORD_LIMIT];
  if (new_password(APP_PASSWORD_LENGTH, password, sizeof password)) return -1;
  const int failed = write_secret(TVHEADEND_APP_FILE, password) ||
    logins_replace_app_password(&loopback, password);
  memset(password, 0, sizeof password);
  return failed ? -1 : 0;
}

static void show(enum tvheadend_app_state state, const char *password) {
  char lan[LOGINS_PREFIX_TEXT];
  char address[TVHEADEND_ADDRESS_LIMIT];
  read_lan(lan, sizeof lan, address, sizeof address);
  pthread_mutex_lock(&state_lock);
  const int changed = shown.state != state || strcmp(shown.password, password) ||
    strcmp(shown.address, address);
  shown.state = state;
  snprintf(shown.password, sizeof shown.password, "%s", password);
  snprintf(shown.username, sizeof shown.username, "%s", LOGINS_APP_USERNAME);
  snprintf(shown.address, sizeof shown.address, "%s", address);
  if (changed) shown.generation++;
  pthread_mutex_unlock(&state_lock);
}

static void show_health(enum logins_app_health health, const char *password) {
  if (health == LOGINS_APP_NONE) show(TVHEADEND_APP_OFF, "");
  else show(health == LOGINS_APP_WORKS ? TVHEADEND_APP_ON : TVHEADEND_APP_CHANGED, password);
}

static unsigned read_lan(char *prefixes, size_t size, char *address, size_t address_size) {
  prefixes[0] = 0;
  address[0] = 0;
  unsigned first_host = 0;
  struct ifaddrs *list = NULL;
  if (getifaddrs(&list)) return 0;
  for (const struct ifaddrs *entry = list; entry; entry = entry->ifa_next) {
    if (!lan_interface(entry)) continue;
    const unsigned host = ntohl(((const struct sockaddr_in *)entry->ifa_addr)->sin_addr.s_addr);
    const unsigned mask = ntohl(((const struct sockaddr_in *)entry->ifa_netmask)->sin_addr.s_addr);
    if ((host >> 16) == ((169u << 8) | 254u)) continue;
    char prefix[32];
    if (logins_lan_prefix(host, mask, prefix, sizeof prefix)) continue;
    add_prefix(prefixes, size, prefix);
    if (!first_host) first_host = host;
    if (!address[0]) {
      snprintf(address, address_size, "http://%u.%u.%u.%u:%d", host >> 24, (host >> 16) & 255,
        (host >> 8) & 255, host & 255, TVHEADEND_PORT);
    }
  }
  freeifaddrs(list);
  struct ui_network network;
  network_copy(&network);
  if (network.address[0]) {
    snprintf(address, address_size, "http://%s:%d", network.address, TVHEADEND_PORT);
  }
  return first_host;
}

static int lan_interface(const struct ifaddrs *entry) {
  if (!entry->ifa_addr || !entry->ifa_netmask) return 0;
  if (entry->ifa_addr->sa_family != AF_INET) return 0;
  if (!(entry->ifa_flags & IFF_UP) || (entry->ifa_flags & IFF_LOOPBACK)) return 0;
  return strncmp(entry->ifa_name, "tailscale", 9) && strncmp(entry->ifa_name, "tun", 3);
}

static void add_prefix(char *prefixes, size_t size, const char *prefix) {
  char padded[LOGINS_PREFIX_TEXT + 2];
  snprintf(padded, sizeof padded, ",%s,", prefixes);
  char needle[40];
  snprintf(needle, sizeof needle, ",%s,", prefix);
  if (strstr(padded, needle)) return;
  const size_t used = strlen(prefixes);
  snprintf(prefixes + used, size - used, "%s%s", used ? "," : "", prefix);
}

static int read_secret(const char *name, char *out, size_t size) {
  char path[PATH_LIMIT];
  file_path(name, path, sizeof path);
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  out[strcspn(out, "\r\n")] = 0;
  return out[0] != 0;
}

static int write_secret(const char *name, const char *secret) {
  char path[PATH_LIMIT];
  char temporary[PATH_LIMIT + 8];
  file_path(name, path, sizeof path);
  snprintf(temporary, sizeof temporary, "%s.new", path);
  const int fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return -1;
  const size_t length = strlen(secret);
  const int failed = write(fd, secret, length) != (ssize_t)length || write(fd, "\n", 1) != 1 ||
    fchmod(fd, 0600) || fsync(fd);
  close(fd);
  if (failed || rename(temporary, path)) {
    unlink(temporary);
    return -1;
  }
  return 0;
}

static void remove_secret(const char *name) {
  char path[PATH_LIMIT];
  file_path(name, path, sizeof path);
  unlink(path);
}

static void file_path(const char *name, char *out, size_t size) {
  snprintf(out, size, "%s/%s", directory, name);
}

static int new_password(size_t length, char *out, size_t size) {
  unsigned char bytes[LOGINS_PASSWORD_LIMIT];
  if (length >= sizeof bytes || length >= size) return -1;
  const int fd = open("/dev/urandom", O_RDONLY);
  if (fd < 0) return -1;
  const int failed = read(fd, bytes, length) != (ssize_t)length;
  close(fd);
  if (failed) return -1;
  logins_password_from_bytes(bytes, length, out, size);
  memset(bytes, 0, sizeof bytes);
  return 0;
}

static cJSON *port_get(void *context, const char *path) {
  (void)context;
  return tvh_get_json(path);
}

static int port_post(void *context, const char *path, const char *form) {
  (void)context;
  return tvh_post_form(path, form);
}
