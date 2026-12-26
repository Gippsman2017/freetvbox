#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tvheadend_logins_rules.h"

#define LAN_HOME "192.168.1.0/24"
#define LAN_MOVED "10.0.0.0/24"
#define ADMIN_PASSWORD "box-admin-secret"

struct fake_tvheadend {
  cJSON *access;
  cJSON *passwords;
  int posts;
  int next_uuid;
  int plain_passwords;
};

static int failures;

static void test_fresh_first_run(void);
static void test_password_changed_in_tvheadend(void);
static void test_every_access_entry_deleted(void);
static void test_box_moves_subnet(void);
static void test_reinstall_changes_nothing(void);
static void test_upgrade_adopts_computer_password(void);
static void test_app_login_lifecycle(void);
static void test_app_login_off_while_in_use(void);
static void test_app_login_waits_for_network(void);
static void test_unreadable_passwords_cause_no_churn(void);
static void test_new_password_replaces_unreadable_entry(void);
static void test_loopback_entry_restored(void);
static void test_other_admins_lose_admin(void);
static void test_upgrade_with_unreadable_grid(void);
static void test_only_private_prefixes(void);
static void test_app_login_made_admin_is_reset(void);
static void test_app_login_api_rights_healed(void);
static void test_app_login_gets_failed_recordings(void);
static void test_helpers(void);
static void test_login_routes(void);
static struct fake_tvheadend fake_new(void);
static void fake_free(struct fake_tvheadend *fake);
static struct logins_port port_of(struct fake_tvheadend *fake);
static cJSON *fake_get(void *context, const char *path);
static int fake_post(void *context, const char *path, const char *form);
static cJSON *add_entry(struct fake_tvheadend *fake, cJSON *list, cJSON *conf);
static void set_password(struct fake_tvheadend *fake, cJSON *entry, const char *password);
static cJSON *find_uuid(cJSON *list, const char *uuid);
static void remove_uuid(cJSON *list, const char *uuid);
static cJSON *add_access(struct fake_tvheadend *fake, const char *username, const char *prefix,
  int admin, const char *comment);
static cJSON *add_password(struct fake_tvheadend *fake, const char *username,
  const char *password, const char *comment);
static cJSON *find_login(cJSON *list, const char *username, const char *comment);
static int count_login(cJSON *list, const char *username, const char *comment);
static const char *password_text(const cJSON *entry);
static const char *text_of(const cJSON *object, const char *name);
static void form_value(const char *form, const char *field, char *out, size_t size);
static void base64_encode(const char *text, char *out, size_t size);
static void tend(struct fake_tvheadend *fake, const char *app_password, const char *lan,
  enum logins_app_health *health);
static void expect(int condition, const char *test, const char *what);
static void expect_text(const char *got, const char *wanted, const char *test, const char *what);

int main(void) {
  test_fresh_first_run();
  test_password_changed_in_tvheadend();
  test_every_access_entry_deleted();
  test_box_moves_subnet();
  test_reinstall_changes_nothing();
  test_upgrade_adopts_computer_password();
  test_app_login_lifecycle();
  test_app_login_off_while_in_use();
  test_app_login_waits_for_network();
  test_unreadable_passwords_cause_no_churn();
  test_new_password_replaces_unreadable_entry();
  test_loopback_entry_restored();
  test_other_admins_lose_admin();
  test_upgrade_with_unreadable_grid();
  test_only_private_prefixes();
  test_app_login_made_admin_is_reset();
  test_app_login_api_rights_healed();
  test_app_login_gets_failed_recordings();
  test_helpers();
  test_login_routes();
  if (failures) return 1;
  printf("tvheadend_logins_test: all passed\n");
  return 0;
}

static void test_fresh_first_run(void) {
  const char *test = "fresh first run";
  struct fake_tvheadend fake = fake_new();
  cJSON *open = add_access(&fake, "*", "0.0.0.0/0,::/0", 1, "Default access entry");
  enum logins_app_health health;
  tend(&fake, NULL, LAN_HOME, &health);
  const cJSON *admin = find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT);
  expect(admin != NULL, test, "admin access entry made");
  expect(logins_same_prefixes(text_of(admin, "prefix"),
    LAN_HOME ",169.254.0.0/16,127.0.0.0/8"), test, "admin allowed on LAN, link-local, loopback");
  expect_text(password_text(find_login(fake.passwords, LOGINS_ADMIN_USERNAME,
    LOGINS_ADMIN_COMMENT)), ADMIN_PASSWORD, test, "admin password stored in TVHeadend");
  expect_text(text_of(open, "prefix"), LOGINS_LOOPBACK_PREFIX, test,
    "open entry limited to loopback");
  expect(health == LOGINS_APP_NONE, test, "no app login");
  fake_free(&fake);
}

static void test_password_changed_in_tvheadend(void) {
  const char *test = "password changed in TVHeadend";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  add_access(&fake, LOGINS_ADMIN_USERNAME, LAN_HOME ",169.254.0.0/16,127.0.0.0/8", 1,
    LOGINS_ADMIN_COMMENT);
  add_password(&fake, LOGINS_ADMIN_USERNAME, "typed-by-someone", LOGINS_ADMIN_COMMENT);
  enum logins_app_health health;
  tend(&fake, NULL, LAN_HOME, &health);
  expect(count_login(fake.passwords, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT) == 1, test,
    "one admin password left");
  expect_text(password_text(find_login(fake.passwords, LOGINS_ADMIN_USERNAME,
    LOGINS_ADMIN_COMMENT)), ADMIN_PASSWORD, test, "box password put back");
  fake_free(&fake);
}

static void test_every_access_entry_deleted(void) {
  const char *test = "every access entry deleted";
  struct fake_tvheadend fake = fake_new();
  add_password(&fake, LOGINS_ADMIN_USERNAME, ADMIN_PASSWORD, LOGINS_ADMIN_COMMENT);
  cJSON *open = add_access(&fake, "*", "", 1, "Default access entry");
  enum logins_app_health health;
  tend(&fake, NULL, LAN_HOME, &health);
  expect(find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT) != NULL, test,
    "admin access entry made again");
  expect_text(text_of(open, "prefix"), LOGINS_LOOPBACK_PREFIX, test,
    "the --firstrun entry is closed on the first tend");
  expect(count_login(fake.passwords, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT) == 1, test,
    "old admin password kept");
  fake_free(&fake);
}

static void test_box_moves_subnet(void) {
  const char *test = "box moves to another subnet";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  cJSON *live = add_access(&fake, "*", LAN_HOME ",169.254.0.0/16", 0, LOGINS_LIVE_COMMENT);
  enum logins_app_health health;
  tend(&fake, "app-secret", LAN_HOME, &health);
  logins_replace_app_password(&(struct logins_port){fake_get, fake_post, &fake}, "app-secret");
  tend(&fake, "app-secret", LAN_MOVED, &health);
  const cJSON *admin = find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT);
  expect(logins_same_prefixes(text_of(admin, "prefix"),
    LAN_MOVED ",169.254.0.0/16,127.0.0.0/8"), test, "admin follows the new subnet");
  expect(logins_same_prefixes(text_of(live, "prefix"), LAN_MOVED ",169.254.0.0/16"), test,
    "live channels entry follows the new subnet");
  expect_text(text_of(find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), "prefix"),
    LAN_MOVED, test, "app login follows the new subnet, LAN only");
  expect(health == LOGINS_APP_WORKS, test, "app login still works");
  fake_free(&fake);
}

static void test_reinstall_changes_nothing(void) {
  const char *test = "reinstall over an existing install";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", "0.0.0.0/0", 1, "Default access entry");
  enum logins_app_health health;
  tend(&fake, NULL, LAN_HOME, &health);
  const int posts = fake.posts;
  tend(&fake, NULL, LAN_HOME, &health);
  expect(fake.posts == posts, test, "a second tend posts nothing");
  fake_free(&fake);
}

static void test_upgrade_adopts_computer_password(void) {
  const char *test = "upgrade from 0.63";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  add_access(&fake, LOGINS_ADMIN_USERNAME, "192.168.50.0/24,169.254.0.0/16,127.0.0.0/8", 1,
    LOGINS_ADMIN_COMMENT);
  add_password(&fake, LOGINS_ADMIN_USERNAME, "from-box-json", LOGINS_ADMIN_COMMENT);
  cJSON *grid = fake_get(&fake, LOGINS_PASSWORD_GRID);
  char adopted[LOGINS_PASSWORD_LIMIT];
  expect(logins_adopt_admin(grid, adopted, sizeof adopted), test, "password found");
  cJSON_Delete(grid);
  expect_text(adopted, "from-box-json", test, "the computer's password is adopted");
  struct logins_port port = port_of(&fake);
  const struct logins_wanted wanted = {adopted, NULL, LAN_HOME, 0};
  enum logins_app_health health;
  logins_tend(&port, &wanted, &health);
  expect_text(password_text(find_login(fake.passwords, LOGINS_ADMIN_USERNAME,
    LOGINS_ADMIN_COMMENT)), "from-box-json", test, "the user keeps the same password");
  fake_free(&fake);
}

static void test_app_login_lifecycle(void) {
  const char *test = "app login";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  add_access(&fake, "freetvarr", LAN_HOME, 1, "made by hand");
  add_password(&fake, "freetvarr", "hand-made", "made by hand");
  struct logins_port port = port_of(&fake);
  expect(!logins_replace_app_password(&port, "first"), test, "login made");
  enum logins_app_health health;
  tend(&fake, "first", LAN_HOME, &health);
  const cJSON *access = find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT);
  expect(access && cJSON_IsFalse(cJSON_GetObjectItem(access, "admin")), test, "not an admin");
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(access, "dvr")) == 5, test,
    "recording rights with failed recordings");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(access, "webui")), test, "API access");
  expect(health == LOGINS_APP_WORKS, test, "works");
  set_password(&fake, find_login(fake.passwords, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT),
    "changed");
  tend(&fake, "first", LAN_HOME, &health);
  expect(health == LOGINS_APP_CHANGED, test, "change in TVHeadend noticed");
  expect_text(password_text(find_login(fake.passwords, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT)),
    "changed", test, "app password not put back by itself");
  logins_replace_app_password(&port, "second");
  tend(&fake, "second", LAN_HOME, &health);
  expect(health == LOGINS_APP_WORKS, test, "reset works again");
  expect(count_login(fake.passwords, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT) == 1, test,
    "reset leaves one password");
  expect(!logins_remove_app(&port), test, "remove");
  expect(!find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT) &&
    !find_login(fake.passwords, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), test, "login gone");
  expect(find_login(fake.passwords, "freetvarr", "made by hand") != NULL, test,
    "hand-made login untouched");
  fake_free(&fake);
}

static void test_app_login_off_while_in_use(void) {
  const char *test = "toggle off while Freetvarr is connected";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  struct logins_port port = port_of(&fake);
  logins_replace_app_password(&port, "in-use");
  enum logins_app_health health;
  tend(&fake, "in-use", LAN_HOME, &health);
  tend(&fake, NULL, LAN_HOME, &health);
  expect(!find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), test,
    "access entry removed by the next tend");
  expect(!find_login(fake.passwords, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), test,
    "password removed by the next tend");
  expect(health == LOGINS_APP_NONE, test, "shown as off");
  fake_free(&fake);
}

static void test_app_login_waits_for_network(void) {
  const char *test = "app login without a network";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  enum logins_app_health health;
  tend(&fake, "no-network", "", &health);
  expect(!find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), test,
    "no access entry with an empty prefix, which TVHeadend reads as everywhere");
  const cJSON *admin = find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT);
  expect(logins_same_prefixes(text_of(admin, "prefix"), "169.254.0.0/16,127.0.0.0/8"), test,
    "admin keeps link-local and loopback");
  fake_free(&fake);
}

static void test_unreadable_passwords_cause_no_churn(void) {
  const char *test = "unreadable passwords";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  add_access(&fake, LOGINS_ADMIN_USERNAME, LAN_HOME ",169.254.0.0/16,127.0.0.0/8", 1,
    LOGINS_ADMIN_COMMENT);
  cJSON *hidden = add_password(&fake, LOGINS_ADMIN_USERNAME, ADMIN_PASSWORD, LOGINS_ADMIN_COMMENT);
  cJSON_DeleteItemFromObject(hidden, "password2");
  cJSON_AddStringToObject(hidden, "password", "********");
  enum logins_app_health health;
  const int posts = fake.posts;
  tend(&fake, NULL, LAN_HOME, &health);
  expect(fake.posts == posts, test, "no reset when TVHeadend hides the password");
  fake_free(&fake);
}

static void test_new_password_replaces_unreadable_entry(void) {
  const char *test = "adoption fails on an unreadable entry";
  struct fake_tvheadend fake = fake_new();
  fake.plain_passwords = 0;
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  cJSON *hidden = add_password(&fake, LOGINS_ADMIN_USERNAME, "lost", LOGINS_ADMIN_COMMENT);
  cJSON_DeleteItemFromObject(hidden, "password2");
  cJSON *grid = fake_get(&fake, LOGINS_PASSWORD_GRID);
  char adopted[LOGINS_PASSWORD_LIMIT];
  expect(!logins_adopt_admin(grid, adopted, sizeof adopted), test, "nothing to adopt");
  cJSON_Delete(grid);
  struct logins_port port = port_of(&fake);
  const struct logins_wanted wanted = {ADMIN_PASSWORD, NULL, LAN_HOME, 1};
  enum logins_app_health health;
  logins_tend(&port, &wanted, &health);
  expect(count_login(fake.passwords, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT) == 1, test,
    "one admin password left");
  expect_text(password_text(find_login(fake.passwords, LOGINS_ADMIN_USERNAME,
    LOGINS_ADMIN_COMMENT)), ADMIN_PASSWORD, test, "the new password replaces the unreadable one");
  fake_free(&fake);
}

static void test_loopback_entry_restored(void) {
  const char *test = "loopback entry deleted";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, LOGINS_ADMIN_USERNAME, LAN_HOME ",169.254.0.0/16,127.0.0.0/8", 1,
    LOGINS_ADMIN_COMMENT);
  struct logins_port port = port_of(&fake);
  expect(!logins_restore_loopback(&port), test, "restored");
  const cJSON *loopback = find_login(fake.access, "*", LOGINS_LOOPBACK_COMMENT);
  expect(loopback != NULL, test, "a loopback entry is made");
  expect_text(text_of(loopback, "prefix"), LOGINS_LOOPBACK_PREFIX, test, "loopback only");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(loopback, "admin")), test, "with admin rights");
  const int posts = fake.posts;
  expect(!logins_restore_loopback(&port), test, "second call");
  expect(fake.posts == posts, test, "nothing made when the entry is there");
  fake_free(&fake);
}

static void test_other_admins_lose_admin(void) {
  const char *test = "other admins";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  cJSON *hand_made = add_access(&fake, "freetvarr", LAN_HOME, 1, "made by hand");
  enum logins_app_health health;
  tend(&fake, NULL, LAN_HOME, &health);
  expect(cJSON_IsFalse(cJSON_GetObjectItem(hand_made, "admin")), test, "admin rights removed");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(hand_made, "enabled")), test, "the login stays");
  const cJSON *ours = find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT);
  expect(cJSON_IsTrue(cJSON_GetObjectItem(ours, "admin")), test, "the box admin stays admin");
  fake_free(&fake);
}

static void test_upgrade_with_unreadable_grid(void) {
  const char *test = "0.63 upgrade with an unreadable password grid";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  add_access(&fake, LOGINS_ADMIN_USERNAME, "192.168.50.0/24,169.254.0.0/16,127.0.0.0/8", 1,
    LOGINS_ADMIN_COMMENT);
  cJSON *old_admin = add_password(&fake, LOGINS_ADMIN_USERNAME, "from-box-json",
    LOGINS_ADMIN_COMMENT);
  cJSON *freetvarr = add_password(&fake, "freetvarr", "freetvarr-secret", "");
  cJSON *kodi = add_password(&fake, "kodi", "kodi-secret", "");
  add_access(&fake, "freetvarr", "192.168.50.0/24", 1, "");
  cJSON *kodi_access = add_access(&fake, "kodi", "192.168.50.0/24", 0, "");
  for (cJSON *entry = fake.passwords->child; entry; entry = entry->next) {
    cJSON_DeleteItemFromObject(entry, "password2");
  }
  cJSON *grid = fake_get(&fake, LOGINS_PASSWORD_GRID);
  char adopted[LOGINS_PASSWORD_LIMIT];
  expect(!logins_adopt_admin(grid, adopted, sizeof adopted), test, "nothing readable to adopt");
  cJSON_Delete(grid);
  (void)old_admin;
  struct logins_port port = port_of(&fake);
  const struct logins_wanted wanted = {ADMIN_PASSWORD, NULL, "192.168.50.0/24", 1};
  enum logins_app_health health;
  logins_tend(&port, &wanted, &health);
  expect_text(password_text(find_login(fake.passwords, LOGINS_ADMIN_USERNAME,
    LOGINS_ADMIN_COMMENT)), ADMIN_PASSWORD, test, "the box admin gets the new password");
  expect(find_uuid(fake.passwords, text_of(freetvarr, "uuid")) != NULL, test,
    "the Freetvarr password stays");
  expect(find_uuid(fake.passwords, text_of(kodi, "uuid")) != NULL, test, "the Kodi password stays");
  expect(cJSON_IsTrue(cJSON_GetObjectItem(kodi_access, "enabled")), test, "Kodi still allowed");
  fake_free(&fake);
}

static void test_only_private_prefixes(void) {
  const char *test = "private prefixes";
  char text[LOGINS_PREFIX_TEXT];
  logins_safe_prefixes("0.0.0.0/0,8.8.8.0/24,10.0.0.0/8,192.168.1.0/24,172.16.5.0/24,"
    "100.64.0.0/10,172.32.0.0/16,192.168.0.0/16", text, sizeof text);
  expect_text(text, "172.16.5.0/24,192.168.0.0/16,192.168.1.0/24", test, "only private /16+");
  expect(!logins_lan_prefix(0x0A010203u, 0xFF000000u, text, sizeof text), test, "10/8 network");
  expect_text(text, "10.1.0.0/16", test, "a /8 network narrows to the box's /16");
  expect(logins_lan_prefix(0x08080808u, 0xFFFFFF00u, text, sizeof text), test, "public refused");
  expect(logins_lan_prefix(0x64650203u, 0xFFC00000u, text, sizeof text), test,
    "tailnet range refused");
  expect(logins_prefixes_contain("192.168.1.0/24,10.1.0.0/16", 0xC0A80137u), test,
    "a home address is inside");
  expect(!logins_prefixes_contain("192.168.1.0/24", 0xC0A80237u), test,
    "another subnet is outside");
  expect(!logins_prefixes_contain("", 0xC0A80137u), test, "no LAN, nothing inside");
  expect(!logins_restart_due(0, 100, 200, 3600), test, "a busy box waits to restart");
  expect(logins_restart_due(1, 100, 200, 3600), test, "an idle box restarts");
  expect(logins_restart_due(0, 100, 3700, 3600), test, "the wait has a limit");
  expect(logins_loopback_prefix("127.0.0.1/32"), test, "127.0.0.1/32 is loopback");
  expect(logins_loopback_prefix("127.0.0.0/8"), test, "127.0.0.0/8 is loopback");
  expect(logins_loopback_prefix("127.0.0.1"), test, "a bare loopback address");
  expect(!logins_loopback_prefix("127.0.0.0/1"), test, "/1 from 127 opens half the internet");
  expect(!logins_loopback_prefix("127.evil/8"), test, "junk is not loopback");
  expect(!logins_loopback_prefix("1270.0.0.0/8"), test, "a look-alike is not loopback");
  expect(!logins_loopback_prefix("127.0.0.0/8,0.0.0.0/0"), test, "a list is not one prefix");
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  enum logins_app_health health;
  tend(&fake, "app", "0.0.0.0/0", &health);
  const cJSON *admin = find_login(fake.access, LOGINS_ADMIN_USERNAME, LOGINS_ADMIN_COMMENT);
  expect(logins_same_prefixes(text_of(admin, "prefix"), "169.254.0.0/16,127.0.0.0/8"), test,
    "an open prefix never reaches TVHeadend");
  expect(!find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT), test,
    "no app entry without a private LAN");
  fake_free(&fake);
}

static void test_app_login_made_admin_is_reset(void) {
  const char *test = "app login made admin in TVHeadend";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  cJSON *app = add_access(&fake, LOGINS_APP_USERNAME, LAN_HOME, 1, LOGINS_APP_COMMENT);
  enum logins_app_health health;
  tend(&fake, "app", LAN_HOME, &health);
  expect(cJSON_IsFalse(cJSON_GetObjectItem(app, "admin")), test, "admin removed again");
  fake_free(&fake);
}

static void test_app_login_api_rights_healed(void) {
  const char *test = "app login API rights changed in TVHeadend";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  enum logins_app_health health;
  tend(&fake, "app", LAN_HOME, &health);
  cJSON *app = find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT);
  expect(cJSON_IsTrue(cJSON_GetObjectItem(app, "webui")), test, "made with the web interface");
  const cJSON *change = cJSON_GetArrayItem(cJSON_GetObjectItem(app, "change"), 0);
  expect_text(cJSON_IsString(change) ? change->valuestring : "", "change_rights", test,
    "made with change_rights");
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(app, "profile")) == 0, test,
    "made with no streaming profile limit");
  const int posts = fake.posts;
  tend(&fake, "app", LAN_HOME, &health);
  expect(fake.posts == posts, test, "a healthy login posts nothing");
  const char *limited[] = {"0123456789abcdef0123456789abcdef"};
  const char *other_change[] = {"change_profiles"};
  cJSON_ReplaceItemInObject(app, "webui", cJSON_CreateFalse());
  cJSON_ReplaceItemInObject(app, "change", cJSON_CreateStringArray(other_change, 1));
  cJSON_ReplaceItemInObject(app, "profile", cJSON_CreateStringArray(limited, 1));
  tend(&fake, "app", LAN_HOME, &health);
  app = find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT);
  expect(cJSON_IsTrue(cJSON_GetObjectItem(app, "webui")), test, "web interface put back");
  change = cJSON_GetArrayItem(cJSON_GetObjectItem(app, "change"), 0);
  expect_text(cJSON_IsString(change) ? change->valuestring : "", "change_rights", test,
    "change_rights put back");
  expect(cJSON_GetArraySize(cJSON_GetObjectItem(app, "profile")) == 0, test,
    "streaming profile limit removed, so profile=pass works");
  cJSON_DeleteItemFromObject(app, "webui");
  cJSON_DeleteItemFromObject(app, "change");
  cJSON_DeleteItemFromObject(app, "profile");
  const int quiet_posts = fake.posts;
  tend(&fake, "app", LAN_HOME, &health);
  expect(fake.posts == quiet_posts, test, "fields missing from the grid cause no churn");
  fake_free(&fake);
}

static void test_app_login_gets_failed_recordings(void) {
  const char *test = "app login from 0.64 gets failed recordings";
  struct fake_tvheadend fake = fake_new();
  add_access(&fake, "*", LOGINS_LOOPBACK_PREFIX, 1, LOGINS_LOOPBACK_COMMENT);
  enum logins_app_health health;
  tend(&fake, "app", LAN_HOME, &health);
  cJSON *app = find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT);
  const char *old_recording[] = {"basic", "htsp", "all", "all_rw"};
  cJSON_ReplaceItemInObject(app, "dvr", cJSON_CreateStringArray(old_recording, 4));
  const int before = fake.posts;
  tend(&fake, "app", LAN_HOME, &health);
  expect(fake.posts == before + 1, test, "the old entry is rewritten once");
  app = find_login(fake.access, LOGINS_APP_USERNAME, LOGINS_APP_COMMENT);
  const cJSON *recording = cJSON_GetObjectItem(app, "dvr");
  const cJSON *last = cJSON_GetArrayItem(recording, 4);
  expect(cJSON_GetArraySize(recording) == 5 && cJSON_IsString(last) &&
    !strcmp(last->valuestring, "failed"), test, "failed recordings added");
  expect(cJSON_IsFalse(cJSON_GetObjectItem(app, "admin")), test, "still not an admin");
  const int after = fake.posts;
  tend(&fake, "app", LAN_HOME, &health);
  expect(fake.posts == after, test, "a second pass posts nothing");
  fake_free(&fake);
}

static void test_login_routes(void) {
  const char *test = "login routes";
  const char *login = "/tvheadend-login HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
  const char *reset = "/tvheadend-login/reset HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
  expect(logins_route_of("GET", login) == LOGINS_ROUTE_READ, test, "GET reads the login");
  expect(logins_route_of("POST", login) == LOGINS_ROUTE_TURN_ON, test, "POST turns it on");
  expect(logins_route_of("DELETE", login) == LOGINS_ROUTE_TURN_OFF, test, "DELETE turns it off");
  expect(logins_route_of("POST", reset) == LOGINS_ROUTE_RESET, test, "POST reset");
  expect(logins_route_of("GET", reset) == LOGINS_ROUTE_NONE, test, "GET reset is unknown");
  expect(logins_route_of("PUT", login) == LOGINS_ROUTE_NONE, test, "PUT is unknown");
  expect(logins_route_of("GET", "/tvheadend-logins HTTP/1.0\r\n") == LOGINS_ROUTE_NONE, test,
    "a longer path is unknown");
  expect(logins_route_of("GET", "/tvheadend") == LOGINS_ROUTE_NONE, test,
    "a shorter path is unknown");
}

static void test_helpers(void) {
  const char *test = "helpers";
  char text[64];
  logins_network_prefix(0xC0A80137u, 0xFFFFFF00u, text, sizeof text);
  expect_text(text, "192.168.1.0/24", test, "network prefix");
  logins_network_prefix(0x0A010203u, 0xFF000000u, text, sizeof text);
  expect_text(text, "10.0.0.0/8", test, "short prefix");
  expect(logins_same_prefixes("a/1,b/2", "b/2; a/1"), test, "prefix order and separators");
  expect(!logins_same_prefixes("a/1", "a/1,b/2"), test, "prefix count");
  const unsigned char bytes[] = {0, 1, 30, 31, 255};
  logins_password_from_bytes(bytes, sizeof bytes, text, sizeof text);
  expect(strlen(text) == 5 && strspn(text, LOGINS_PASSWORD_ALPHABET) == 5, test,
    "password uses the readable alphabet");
  cJSON *plain = cJSON_CreateObject();
  cJSON_AddStringToObject(plain, "password", "shown");
  expect(logins_password_of(plain, text, sizeof text), test, "plain password read");
  expect_text(text, "shown", test, "plain password text");
  cJSON_Delete(plain);
}

static void tend(struct fake_tvheadend *fake, const char *app_password, const char *lan,
  enum logins_app_health *health) {
  struct logins_port port = port_of(fake);
  const struct logins_wanted wanted = {ADMIN_PASSWORD, app_password, lan, 0};
  if (logins_tend(&port, &wanted, health)) expect(0, "tend", "logins_tend failed");
}

static struct fake_tvheadend fake_new(void) {
  return (struct fake_tvheadend){cJSON_CreateArray(), cJSON_CreateArray(), 0, 1, 0};
}

static void fake_free(struct fake_tvheadend *fake) {
  cJSON_Delete(fake->access);
  cJSON_Delete(fake->passwords);
}

static struct logins_port port_of(struct fake_tvheadend *fake) {
  return (struct logins_port){fake_get, fake_post, fake};
}

static cJSON *fake_get(void *context, const char *path) {
  struct fake_tvheadend *fake = context;
  cJSON *grid = cJSON_CreateObject();
  const int access = !strcmp(path, LOGINS_ACCESS_GRID);
  cJSON_AddItemToObject(grid, "entries",
    cJSON_Duplicate(access ? fake->access : fake->passwords, 1));
  return grid;
}

static int fake_post(void *context, const char *path, const char *form) {
  struct fake_tvheadend *fake = context;
  fake->posts++;
  char value[4096];
  if (!strcmp(path, "/api/idnode/delete")) {
    form_value(form, "uuid", value, sizeof value);
    remove_uuid(fake->access, value);
    remove_uuid(fake->passwords, value);
    return 0;
  }
  const int save = !strcmp(path, "/api/idnode/save");
  form_value(form, save ? "node" : "conf", value, sizeof value);
  cJSON *conf = cJSON_Parse(value);
  if (!conf) return 1;
  if (!strcmp(path, "/api/access/entry/create")) add_entry(fake, fake->access, conf);
  else if (!strcmp(path, "/api/passwd/entry/create")) {
    cJSON *entry = add_entry(fake, fake->passwords, cJSON_Duplicate(conf, 1));
    set_password(fake, entry, text_of(conf, "password"));
    cJSON_Delete(conf);
  } else if (save) {
    const char *uuid = text_of(conf, "uuid");
    cJSON *entry = find_uuid(fake->access, uuid);
    if (!entry) entry = find_uuid(fake->passwords, uuid);
    for (cJSON *field = conf->child; entry && field; field = field->next) {
      cJSON_DeleteItemFromObject(entry, field->string);
      cJSON_AddItemToObject(entry, field->string, cJSON_Duplicate(field, 1));
    }
    cJSON_Delete(conf);
    return entry ? 0 : 1;
  } else {
    cJSON_Delete(conf);
    return 1;
  }
  return 0;
}

static cJSON *add_entry(struct fake_tvheadend *fake, cJSON *list, cJSON *conf) {
  char uuid[33];
  snprintf(uuid, sizeof uuid, "%032d", fake->next_uuid++);
  cJSON_DeleteItemFromObject(conf, "uuid");
  cJSON_AddStringToObject(conf, "uuid", uuid);
  cJSON_AddItemToArray(list, conf);
  return conf;
}

static void set_password(struct fake_tvheadend *fake, cJSON *entry, const char *password) {
  char hidden[256];
  char encoded[400];
  snprintf(hidden, sizeof hidden, "TVHeadend-Hide-%s", password);
  base64_encode(hidden, encoded, sizeof encoded);
  cJSON_DeleteItemFromObject(entry, "password");
  cJSON_DeleteItemFromObject(entry, "password2");
  cJSON_AddStringToObject(entry, "password2", encoded);
  if (fake->plain_passwords) cJSON_AddStringToObject(entry, "password", password);
}

static cJSON *find_uuid(cJSON *list, const char *uuid) {
  cJSON *entry;
  cJSON_ArrayForEach(entry, list) if (!strcmp(text_of(entry, "uuid"), uuid)) return entry;
  return NULL;
}

static void remove_uuid(cJSON *list, const char *uuid) {
  int index = 0;
  cJSON *entry;
  cJSON_ArrayForEach(entry, list) {
    if (!strcmp(text_of(entry, "uuid"), uuid)) {
      cJSON_DeleteItemFromArray(list, index);
      return;
    }
    index++;
  }
}

static cJSON *add_access(struct fake_tvheadend *fake, const char *username, const char *prefix,
  int admin, const char *comment) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "username", username);
  cJSON_AddStringToObject(conf, "prefix", prefix);
  cJSON_AddBoolToObject(conf, "admin", admin);
  cJSON_AddStringToObject(conf, "comment", comment);
  return add_entry(fake, fake->access, conf);
}

static cJSON *add_password(struct fake_tvheadend *fake, const char *username,
  const char *password, const char *comment) {
  cJSON *conf = cJSON_CreateObject();
  cJSON_AddBoolToObject(conf, "enabled", 1);
  cJSON_AddStringToObject(conf, "username", username);
  cJSON_AddStringToObject(conf, "comment", comment);
  cJSON *entry = add_entry(fake, fake->passwords, conf);
  set_password(fake, entry, password);
  return entry;
}

static cJSON *find_login(cJSON *list, const char *username, const char *comment) {
  cJSON *entry;
  cJSON_ArrayForEach(entry, list) {
    if (!strcmp(text_of(entry, "username"), username) &&
      !strcmp(text_of(entry, "comment"), comment)) return entry;
  }
  return NULL;
}

static int count_login(cJSON *list, const char *username, const char *comment) {
  int count = 0;
  cJSON *entry;
  cJSON_ArrayForEach(entry, list) {
    count += !strcmp(text_of(entry, "username"), username) &&
      !strcmp(text_of(entry, "comment"), comment);
  }
  return count;
}

static const char *password_text(const cJSON *entry) {
  static char text[LOGINS_PASSWORD_LIMIT];
  if (!entry || !logins_password_of(entry, text, sizeof text)) return "";
  return text;
}

static const char *text_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsString(item) ? item->valuestring : "";
}

static void form_value(const char *form, const char *field, char *out, size_t size) {
  out[0] = 0;
  const size_t length = strlen(field);
  if (strncmp(form, field, length) || form[length] != '=') return;
  size_t used = 0;
  for (const char *c = form + length + 1; *c && used + 1 < size; c++) {
    if (*c == '%' && c[1] && c[2]) {
      char hex[3] = {c[1], c[2], 0};
      out[used++] = (char)strtol(hex, NULL, 16);
      c += 2;
    } else out[used++] = *c == '+' ? ' ' : *c;
  }
  out[used] = 0;
}

static void base64_encode(const char *text, char *out, size_t size) {
  static const char letters[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const size_t length = strlen(text);
  size_t used = 0;
  for (size_t i = 0; i < length && used + 5 < size; i += 3) {
    const unsigned a = (unsigned char)text[i];
    const unsigned b = i + 1 < length ? (unsigned char)text[i + 1] : 0;
    const unsigned c = i + 2 < length ? (unsigned char)text[i + 2] : 0;
    const unsigned triple = (a << 16) | (b << 8) | c;
    out[used++] = letters[(triple >> 18) & 63];
    out[used++] = letters[(triple >> 12) & 63];
    out[used++] = i + 1 < length ? letters[(triple >> 6) & 63] : '=';
    out[used++] = i + 2 < length ? letters[triple & 63] : '=';
  }
  out[used] = 0;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}

static void expect_text(const char *got, const char *wanted, const char *test, const char *what) {
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: %s (got \"%s\", wanted \"%s\")\n", test, what, got, wanted);
  failures++;
}
