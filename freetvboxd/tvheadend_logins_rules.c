#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tvheadend_logins_rules.h"

#define PREFIX_LIMIT 32
#define FORM_LIMIT 4096
#define HIDDEN_PASSWORD_MARK "TVHeadend-Hide-"
#define PREFIX_SEPARATORS ",; \t"

struct login_kind {
  const char *username;
  const char *comment;
  int admin;
};

struct prefix_list {
  char text[LOGINS_PREFIX_TEXT];
  char *items[PREFIX_LIMIT];
  int count;
};

static const struct login_kind admin_login = {LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT, 1};
static const struct login_kind app_login = {LOGINS_APP_USERNAME, LOGINS_APP_COMMENT, 0};
static const char *const full_streaming[] = {"basic", "advanced", "htsp"};
static const char *const full_recording[] = {"basic", "htsp", "all", "all_rw", "failed"};
static const char *const change_rights[] = {"change_rights"};

static int ensure_access(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *prefixes);
static int access_ok(const cJSON *entry, const struct login_kind *kind, const char *prefixes);
static int api_rights_ok(const cJSON *entry);
static int lists_text(const cJSON *list, const char *text);
static int demote_other_admins(const struct logins_port *port, const cJSON *entries);
static int is_named_admin(const cJSON *entry);
static cJSON *access_conf(const struct login_kind *kind, const char *prefixes, const char *uuid);
static int ensure_password(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *password, int trust_unreadable);
static int create_password(const struct logins_port *port, const struct login_kind *kind,
  const char *password);
static int password_matches(const cJSON *entries, const struct login_kind *kind,
  const char *password);
static int password_fits(const cJSON *entry, const char *password, int trust_unreadable);
static int close_open_admins(const struct logins_port *port, const cJSON *entries);
static int refresh_live_entry(const struct logins_port *port, const cJSON *entries,
  const char *home_prefixes);
static int remove_matching(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *kept_uuid);
static int remove_entry(const struct logins_port *port, const char *uuid);
static int save_node(const struct logins_port *port, cJSON *node);
static int post_json(const struct logins_port *port, const char *path, const char *field,
  cJSON *value);
static int is_kind(const cJSON *entry, const struct login_kind *kind);
static int is_open_admin(const cJSON *entry);
static int loopback_only(const char *prefixes);
static int loopback_prefix(const char *prefix);
static void join_prefixes(char *out, size_t size, const char *lan, const char *extra_one,
  const char *extra_two);
static void split_prefixes(const char *text, struct prefix_list *list);
static int compare_text(const void *a, const void *b);
static int decode_base64(const char *text, char *out, size_t size);
static int base64_value(char c);
static void percent_encode(const char *text, char *out, size_t size);
static int has_loopback_admin(const cJSON *entries);
static cJSON *loopback_conf(void);
static const cJSON *entries_of(const cJSON *grid);
static const char *text_of(const cJSON *object, const char *name);
static int request_path_is(const char *request_path, const char *route);

int logins_tend(const struct logins_port *port, const struct logins_wanted *wanted,
  enum logins_app_health *app) {
  *app = LOGINS_APP_NONE;
  cJSON *access = port->get(port->context, LOGINS_ACCESS_GRID);
  cJSON *passwords = access ? port->get(port->context, LOGINS_PASSWORD_GRID) : NULL;
  if (!access || !passwords) {
    cJSON_Delete(access);
    cJSON_Delete(passwords);
    return -1;
  }
  char lan[LOGINS_PREFIX_TEXT];
  logins_safe_prefixes(wanted->lan_prefixes, lan, sizeof lan);
  char admin_prefixes[LOGINS_PREFIX_TEXT];
  char home_prefixes[LOGINS_PREFIX_TEXT];
  join_prefixes(admin_prefixes, sizeof admin_prefixes, lan, LOGINS_LINK_LOCAL_PREFIX,
    LOGINS_LOOPBACK_PREFIX);
  join_prefixes(home_prefixes, sizeof home_prefixes, lan, LOGINS_LINK_LOCAL_PREFIX, NULL);
  const cJSON *access_entries = entries_of(access);
  const cJSON *password_entries = entries_of(passwords);
  int failed = ensure_access(port, access_entries, &admin_login, admin_prefixes);
  failed |= ensure_password(port, password_entries, &admin_login, wanted->admin_password,
    !wanted->admin_is_new);
  if (!failed) failed |= close_open_admins(port, access_entries);
  if (!failed) failed |= demote_other_admins(port, access_entries);
  failed |= refresh_live_entry(port, access_entries, home_prefixes);
  if (wanted->app_password && wanted->app_password[0]) {
    if (lan[0]) failed |= ensure_access(port, access_entries, &app_login, lan);
    *app = password_matches(password_entries, &app_login, wanted->app_password)
      ? LOGINS_APP_WORKS
      : LOGINS_APP_CHANGED;
  } else {
    failed |= remove_matching(port, access_entries, &app_login, NULL);
    failed |= remove_matching(port, password_entries, &app_login, NULL);
  }
  cJSON_Delete(access);
  cJSON_Delete(passwords);
  return failed ? -1 : 0;
}

int logins_replace_app_password(const struct logins_port *port, const char *password) {
  cJSON *passwords = port->get(port->context, LOGINS_PASSWORD_GRID);
  if (!passwords) return -1;
  cJSON *old = cJSON_Duplicate(entries_of(passwords), 1);
  cJSON_Delete(passwords);
  int failed = create_password(port, &app_login, password);
  if (!failed) failed = remove_matching(port, old, &app_login, NULL);
  cJSON_Delete(old);
  return failed;
}

int logins_remove_app(const struct logins_port *port) {
  cJSON *access = port->get(port->context, LOGINS_ACCESS_GRID);
  cJSON *passwords = access ? port->get(port->context, LOGINS_PASSWORD_GRID) : NULL;
  const int failed = !access || !passwords ||
    remove_matching(port, entries_of(access), &app_login, NULL) |
    remove_matching(port, entries_of(passwords), &app_login, NULL);
  cJSON_Delete(access);
  cJSON_Delete(passwords);
  return failed ? -1 : 0;
}

int logins_restore_loopback(const struct logins_port *admin_port) {
  cJSON *access = admin_port->get(admin_port->context, LOGINS_ACCESS_GRID);
  if (!access) return -1;
  const int present = has_loopback_admin(entries_of(access));
  cJSON_Delete(access);
  if (present) return 0;
  return post_json(admin_port, "/api/access/entry/create", "conf", loopback_conf());
}

int logins_adopt_admin(const cJSON *password_grid, char *out, size_t size) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries_of(password_grid)) {
    if (is_kind(entry, &admin_login) && logins_password_of(entry, out, size)) return 1;
  }
  return 0;
}

int logins_password_of(const cJSON *entry, char *out, size_t size) {
  const char *plain = text_of(entry, "password");
  if (plain[0] && strspn(plain, "*") != strlen(plain)) {
    snprintf(out, size, "%s", plain);
    return strlen(plain) < size;
  }
  char decoded[LOGINS_PASSWORD_LIMIT + sizeof HIDDEN_PASSWORD_MARK];
  const size_t mark = strlen(HIDDEN_PASSWORD_MARK);
  if (decode_base64(text_of(entry, "password2"), decoded, sizeof decoded)) return 0;
  if (strncmp(decoded, HIDDEN_PASSWORD_MARK, mark) || !decoded[mark]) return 0;
  snprintf(out, size, "%s", decoded + mark);
  return strlen(decoded + mark) < size;
}

int logins_same_prefixes(const char *a, const char *b) {
  struct prefix_list first;
  struct prefix_list second;
  split_prefixes(a, &first);
  split_prefixes(b, &second);
  if (first.count != second.count) return 0;
  for (int i = 0; i < first.count; i++) {
    if (strcmp(first.items[i], second.items[i])) return 0;
  }
  return 1;
}

int logins_lan_prefix(unsigned address, unsigned netmask, char *out, size_t size) {
  const int private_range = (address >> 24) == 10 || (address >> 20) == 0xAC1 ||
    (address >> 16) == 0xC0A8;
  if (!private_range) return -1;
  return logins_network_prefix(address, netmask | 0xFFFF0000u, out, size);
}

void logins_safe_prefixes(const char *text, char *out, size_t size) {
  struct prefix_list list;
  split_prefixes(text, &list);
  size_t used = 0;
  out[0] = 0;
  for (int i = 0; i < list.count; i++) {
    unsigned a, b, c, d;
    int bits;
    char extra;
    if (sscanf(list.items[i], "%u.%u.%u.%u/%d%c", &a, &b, &c, &d, &bits, &extra) != 5) continue;
    if (a > 255 || b > 255 || c > 255 || d > 255 || bits < 16 || bits > 32) continue;
    const unsigned address = (a << 24) | (b << 16) | (c << 8) | d;
    const unsigned mask = 0xFFFFFFFFu << (32 - bits);
    char prefix[32];
    if (logins_lan_prefix(address, mask, prefix, sizeof prefix)) continue;
    used += (size_t)snprintf(out + used, size - used, "%s%s", used ? "," : "", prefix);
    if (used >= size) {
      out[0] = 0;
      return;
    }
  }
}

int logins_prefixes_contain(const char *prefixes, unsigned address) {
  struct prefix_list list;
  split_prefixes(prefixes, &list);
  for (int i = 0; i < list.count; i++) {
    unsigned a, b, c, d;
    int bits;
    if (sscanf(list.items[i], "%u.%u.%u.%u/%d", &a, &b, &c, &d, &bits) != 5) continue;
    if (bits < 1 || bits > 32) continue;
    const unsigned network = (a << 24) | (b << 16) | (c << 8) | d;
    const unsigned mask = 0xFFFFFFFFu << (32 - bits);
    if ((address & mask) == (network & mask)) return 1;
  }
  return 0;
}

int logins_network_prefix(unsigned address, unsigned netmask, char *out, size_t size) {
  const unsigned network = address & netmask;
  int bits = 0;
  for (unsigned mask = netmask; mask & 0x80000000u; mask <<= 1) bits++;
  const int written = snprintf(out, size, "%u.%u.%u.%u/%d", network >> 24, (network >> 16) & 255,
    (network >> 8) & 255, network & 255, bits);
  return written > 0 && (size_t)written < size ? 0 : -1;
}

void logins_password_from_bytes(const unsigned char *bytes, size_t count, char *out,
  size_t size) {
  const size_t letters = strlen(LOGINS_PASSWORD_ALPHABET);
  size_t used = 0;
  for (; used < count && used + 1 < size; used++) {
    out[used] = LOGINS_PASSWORD_ALPHABET[bytes[used] % letters];
  }
  if (size) out[used] = 0;
}

enum logins_route logins_route_of(const char *method, const char *request_path) {
  if (request_path_is(request_path, LOGINS_ROUTE_PATH "/reset")) {
    return strcmp(method, "POST") ? LOGINS_ROUTE_NONE : LOGINS_ROUTE_RESET;
  }
  if (!request_path_is(request_path, LOGINS_ROUTE_PATH)) return LOGINS_ROUTE_NONE;
  if (!strcmp(method, "GET")) return LOGINS_ROUTE_READ;
  if (!strcmp(method, "POST")) return LOGINS_ROUTE_TURN_ON;
  return strcmp(method, "DELETE") ? LOGINS_ROUTE_NONE : LOGINS_ROUTE_TURN_OFF;
}

static int ensure_access(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *prefixes) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_kind(entry, kind)) continue;
    if (access_ok(entry, kind, prefixes)) return 0;
    return save_node(port, access_conf(kind, prefixes, text_of(entry, "uuid")));
  }
  return post_json(port, "/api/access/entry/create", "conf", access_conf(kind, prefixes, NULL));
}

static int access_ok(const cJSON *entry, const struct login_kind *kind, const char *prefixes) {
  return !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled")) &&
    cJSON_IsTrue(cJSON_GetObjectItem(entry, "admin")) == kind->admin &&
    logins_same_prefixes(text_of(entry, "prefix"), prefixes) && api_rights_ok(entry);
}

static int api_rights_ok(const cJSON *entry) {
  const cJSON *change = cJSON_GetObjectItem(entry, "change");
  const cJSON *profile = cJSON_GetObjectItem(entry, "profile");
  if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "webui"))) return 0;
  const cJSON *recording = cJSON_GetObjectItem(entry, "dvr");
  if (cJSON_IsArray(change) && !lists_text(change, "change_rights")) return 0;
  if (cJSON_IsArray(recording) && !lists_text(recording, "failed")) return 0;
  return !cJSON_IsArray(profile) || cJSON_GetArraySize(profile) == 0;
}

static int lists_text(const cJSON *list, const char *text) {
  const cJSON *item;
  cJSON_ArrayForEach(item, list) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, text)) return 1;
  }
  return 0;
}

static int demote_other_admins(const struct logins_port *port, const cJSON *entries) {
  int failed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_named_admin(entry) || is_kind(entry, &admin_login)) continue;
    printf("FREETVBOXD TVHEADEND_LOGINS ADMIN_RIGHTS_REMOVED USER=%s\n",
      text_of(entry, "username"));
    cJSON *node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "uuid", text_of(entry, "uuid"));
    cJSON_AddBoolToObject(node, "admin", 0);
    failed |= save_node(port, node);
  }
  return failed;
}

static int is_named_admin(const cJSON *entry) {
  return strcmp(text_of(entry, "username"), "*") &&
    cJSON_IsTrue(cJSON_GetObjectItem(entry, "admin"));
}

static cJSON *access_conf(const struct login_kind *kind, const char *prefixes, const char *uuid) {
  cJSON *conf = cJSON_CreateObject();
  if (uuid) cJSON_AddStringToObject(conf, "uuid", uuid);
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "username", kind->username);
  cJSON_AddStringToObject(conf, "prefix", prefixes);
  cJSON_AddBoolToObject(conf, "admin", kind->admin);
  cJSON_AddBoolToObject(conf, "webui", 1);
  cJSON_AddItemToObject(conf, "streaming", cJSON_CreateStringArray(full_streaming, 3));
  cJSON_AddItemToObject(conf, "dvr", cJSON_CreateStringArray(full_recording, 5));
  cJSON_AddItemToObject(conf, "change", cJSON_CreateStringArray(change_rights, 1));
  cJSON_AddItemToObject(conf, "profile", cJSON_CreateArray());
  cJSON_AddStringToObject(conf, "comment", kind->comment);
  return conf;
}

static int ensure_password(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *password, int trust_unreadable) {
  const char *kept = NULL;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (is_kind(entry, kind) && password_fits(entry, password, trust_unreadable)) {
      kept = text_of(entry, "uuid");
      break;
    }
  }
  if (!kept && create_password(port, kind, password)) return -1;
  return remove_matching(port, entries, kind, kept ? kept : "");
}

static int create_password(const struct logins_port *port, const struct login_kind *kind,
  const char *password) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "username", kind->username);
  cJSON_AddStringToObject(conf, "password", password);
  cJSON_AddStringToObject(conf, "comment", kind->comment);
  return post_json(port, "/api/passwd/entry/create", "conf", conf);
}

static int password_matches(const cJSON *entries, const struct login_kind *kind,
  const char *password) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (is_kind(entry, kind) && password_fits(entry, password, 1)) return 1;
  }
  return 0;
}

static int password_fits(const cJSON *entry, const char *password, int trust_unreadable) {
  char stored[LOGINS_PASSWORD_LIMIT];
  if (cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"))) return 0;
  if (!logins_password_of(entry, stored, sizeof stored)) return trust_unreadable;
  return !strcmp(stored, password);
}

static int close_open_admins(const struct logins_port *port, const cJSON *entries) {
  int failed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_open_admin(entry) || loopback_only(text_of(entry, "prefix"))) continue;
    cJSON *node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "uuid", text_of(entry, "uuid"));
    cJSON_AddStringToObject(node, "prefix", LOGINS_LOOPBACK_PREFIX);
    cJSON_AddStringToObject(node, "comment", LOGINS_LOOPBACK_COMMENT);
    failed |= save_node(port, node);
  }
  return failed;
}

static int refresh_live_entry(const struct logins_port *port, const cJSON *entries,
  const char *home_prefixes) {
  int failed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (strcmp(text_of(entry, "comment"), LOGINS_LIVE_COMMENT)) continue;
    if (logins_same_prefixes(text_of(entry, "prefix"), home_prefixes)) continue;
    cJSON *node = cJSON_CreateObject();
    cJSON_AddStringToObject(node, "uuid", text_of(entry, "uuid"));
    cJSON_AddStringToObject(node, "prefix", home_prefixes);
    failed |= save_node(port, node);
  }
  return failed;
}

static int remove_matching(const struct logins_port *port, const cJSON *entries,
  const struct login_kind *kind, const char *kept_uuid) {
  int failed = 0;
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (!is_kind(entry, kind)) continue;
    if (kept_uuid && !strcmp(text_of(entry, "uuid"), kept_uuid)) continue;
    failed |= remove_entry(port, text_of(entry, "uuid"));
  }
  return failed;
}

static int remove_entry(const struct logins_port *port, const char *uuid) {
  char encoded[256];
  percent_encode(uuid, encoded, sizeof encoded);
  char form[300];
  snprintf(form, sizeof form, "uuid=%s", encoded);
  return port->post(port->context, "/api/idnode/delete", form) ? -1 : 0;
}

static int save_node(const struct logins_port *port, cJSON *node) {
  return post_json(port, "/api/idnode/save", "node", node);
}

static int post_json(const struct logins_port *port, const char *path, const char *field,
  cJSON *value) {
  char *json = cJSON_PrintUnformatted(value);
  cJSON_Delete(value);
  if (!json) return -1;
  char *form = malloc(FORM_LIMIT);
  if (!form) {
    free(json);
    return -1;
  }
  const int prefix = snprintf(form, FORM_LIMIT, "%s=", field);
  percent_encode(json, form + prefix, FORM_LIMIT - (size_t)prefix);
  memset(json, 0, strlen(json));
  free(json);
  const int failed = port->post(port->context, path, form);
  memset(form, 0, FORM_LIMIT);
  free(form);
  return failed ? -1 : 0;
}

static int has_loopback_admin(const cJSON *entries) {
  const cJSON *entry;
  cJSON_ArrayForEach(entry, entries) {
    if (is_open_admin(entry) && loopback_only(text_of(entry, "prefix"))) return 1;
  }
  return 0;
}

static cJSON *loopback_conf(void) {
  const struct login_kind everyone = {"*", LOGINS_LOOPBACK_COMMENT, 1};
  return access_conf(&everyone, LOGINS_LOOPBACK_PREFIX, NULL);
}

static int is_kind(const cJSON *entry, const struct login_kind *kind) {
  return !strcmp(text_of(entry, "username"), kind->username) &&
    !strcmp(text_of(entry, "comment"), kind->comment);
}

static int is_open_admin(const cJSON *entry) {
  return !strcmp(text_of(entry, "username"), "*") &&
    cJSON_IsTrue(cJSON_GetObjectItem(entry, "admin")) &&
    !cJSON_IsFalse(cJSON_GetObjectItem(entry, "enabled"));
}

static int loopback_only(const char *prefixes) {
  struct prefix_list list;
  split_prefixes(prefixes, &list);
  for (int i = 0; i < list.count; i++) {
    if (!loopback_prefix(list.items[i])) return 0;
  }
  return list.count > 0;
}

int logins_restart_due(int idle, long waiting_since, long now, long limit) {
  return idle || now - waiting_since >= limit;
}

int logins_loopback_prefix(const char *prefix) {
  return loopback_prefix(prefix);
}

static int loopback_prefix(const char *prefix) {
  if (!strcmp(prefix, "::1/128")) return 1;
  unsigned a, b, c, d;
  int bits;
  char extra;
  const int fields = sscanf(prefix, "%u.%u.%u.%u/%d%c", &a, &b, &c, &d, &bits, &extra);
  if (fields == 4) bits = 32;
  else if (fields != 5) return 0;
  return a == 127 && b <= 255 && c <= 255 && d <= 255 && bits >= 8 && bits <= 32;
}

static void join_prefixes(char *out, size_t size, const char *lan, const char *extra_one,
  const char *extra_two) {
  snprintf(out, size, "%s%s%s%s%s", lan, lan[0] ? "," : "", extra_one,
    extra_two ? "," : "", extra_two ? extra_two : "");
}

static void split_prefixes(const char *text, struct prefix_list *list) {
  snprintf(list->text, sizeof list->text, "%s", text ? text : "");
  list->count = 0;
  char *saved = NULL;
  for (char *item = strtok_r(list->text, PREFIX_SEPARATORS, &saved);
    item && list->count < PREFIX_LIMIT; item = strtok_r(NULL, PREFIX_SEPARATORS, &saved)) {
    list->items[list->count++] = item;
  }
  qsort(list->items, (size_t)list->count, sizeof list->items[0], compare_text);
}

static int compare_text(const void *a, const void *b) {
  return strcmp(*(char *const *)a, *(char *const *)b);
}

static int decode_base64(const char *text, char *out, size_t size) {
  size_t used = 0;
  unsigned bits = 0;
  int count = 0;
  for (const char *c = text; *c && *c != '='; c++) {
    const int value = base64_value(*c);
    if (value < 0) return -1;
    bits = (bits << 6) | (unsigned)value;
    count += 6;
    if (count < 8) continue;
    count -= 8;
    if (used + 1 >= size) return -1;
    out[used++] = (char)((bits >> count) & 255);
  }
  out[used] = 0;
  return used ? 0 : -1;
}

static int base64_value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  return c == '/' ? 63 : -1;
}

static void percent_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *c = (const unsigned char *)text; *c && used + 4 < size; c++) {
    const int plain = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ||
      (*c >= '0' && *c <= '9') || strchr("-._~", *c);
    if (plain) {
      out[used++] = (char)*c;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*c >> 4];
    out[used++] = hex[*c & 15];
  }
  out[used] = 0;
}

static const cJSON *entries_of(const cJSON *grid) {
  const cJSON *entries = cJSON_GetObjectItem(grid, "entries");
  return cJSON_IsArray(entries) ? entries : grid;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static int request_path_is(const char *request_path, const char *route) {
  const size_t length = strlen(route);
  if (strncmp(request_path, route, length)) return 0;
  return request_path[length] == ' ' || request_path[length] == '\0';
}
