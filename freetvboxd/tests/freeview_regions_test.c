#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "freeview_regions.h"
#include "region_lists.h"
#include "stamped_file.h"

#define FIXTURES "freetvboxd/tests/fixtures/freeview"
#define TUNER_FIXTURES "freetvboxd/tests/fixtures/apps-tuners"
#define BOX_LIMIT 200
#define JSON_LIMIT (256 * 1024)

struct box {
  int count;
  struct freeview_box_channel channels[BOX_LIMIT];
};

static int failures;
static struct box answered_box;
static int tvheadend_silent;
static int service_offline;
static int service_empty;
static int downloads;
static char downloaded[512];

static void expect(int condition, const char *test, const char *what);
static void expect_text(const char *actual, const char *wanted, const char *test);
static void expect_regions(const struct box *box, const char *wanted, const char *test);
static void test_table(void);
static void test_real_sydney_box(void);
static void test_each_region(void);
static void test_poor_reception(void);
static void test_two_regions(void);
static void test_unknown_regions(void);
static void test_gippsland_logos(void);
static void test_number_fallback(void);
static void test_box_grids(void);
static void test_lists_kept(void);
static void test_scan_after_move(void);
static void test_offline(void);
static void test_region_withdrawn(void);
static struct box box_of_region(const char *region);
static struct box box_of_file(const char *name);
static void add_region(struct box *box, const char *region);
static void add_channel(struct box *box, int number, int onid, int tsid, int sid);
static void keep_muxes(struct box *box, const char *const *triplet_starts);
static int read_region(const char *region, struct freeview_channel *out);
static const char *logo_of(const struct box *box, int number, const char *region);
static char *read_text(const char *folder, const char *name, size_t *size);
static cJSON *read_json(const char *folder, const char *name);
static cJSON *answer_grid(const char *path);
static char *offer_list(const char *region, size_t *size);
static void start_lists(const char *directory);
static void reset_service(const struct box *box);
static char *make_directory(char *out, size_t size);
static void remove_directory(const char *directory);
static void write_file(const char *directory, const char *name, time_t stamp, const char *text);
static int file_exists(const char *directory, const char *name);
static void age_list(const char *directory, const char *region);

int main(void) {
  test_table();
  test_real_sydney_box();
  test_each_region();
  test_poor_reception();
  test_two_regions();
  test_unknown_regions();
  test_gippsland_logos();
  test_number_fallback();
  test_box_grids();
  test_lists_kept();
  test_scan_after_move();
  test_offline();
  test_region_withdrawn();
  if (failures) {
    printf("%d Freeview region test failure(s)\n", failures);
    return 1;
  }
  printf("Freeview region tests passed\n");
  return 0;
}

static void test_table(void) {
  expect(freeview_region_count == 44 && freeview_region_count <= FREEVIEW_REGION_LIMIT, "table",
    "holds every region that the service offers");
  int repeated = 0;
  for (int i = 1; i < freeview_region_service_count; i++) {
    repeated += !memcmp(&freeview_region_services[i - 1].ids, &freeview_region_services[i].ids,
      sizeof(struct freeview_ids));
  }
  expect(!repeated, "table", "holds each service once");
}

static void test_real_sydney_box(void) {
  const struct box box = box_of_file("sydney-box.txt");
  expect(box.count == 59, "real Sydney box", "reads the channels");
  expect_regions(&box, "region_nsw_sydney", "real Sydney box");
  expect_text(logo_of(&box, 9, "nsw_sydney"), "9.png", "real Sydney box, nine");
  expect_text(logo_of(&box, 72, "nsw_sydney"), "7TwoHD.png", "real Sydney box, 7two");
  expect_text(logo_of(&box, 201, "nsw_sydney"), "", "real Sydney box, radio");
}

static void test_each_region(void) {
  static const char *const names[] = {"nsw_sydney", "vic_gippsland", "vic_ballarat",
    "vic_melbourne", "wa_perth", "wa_bunbury", "qld_gold_coast", "qld_brisbane"};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    const struct box box = box_of_region(names[i]);
    char wanted[64];
    snprintf(wanted, sizeof wanted, "region_%s", names[i]);
    expect_regions(&box, wanted, names[i]);
  }
  const struct box geelong = box_of_region("vic_geelong");
  expect_regions(&geelong, "region_vic_melbourne", "Geelong takes the longer of two equal lists");
}

static void test_poor_reception(void) {
  static const char *const abc_and_seven[] = {"1010:0233", "3283:099D", NULL};
  struct box box = box_of_region("vic_gippsland");
  keep_muxes(&box, abc_and_seven);
  expect(box.count == 13, "poor reception", "keeps two of the five frequencies");
  expect_regions(&box, "region_vic_gippsland", "poor reception");
}

static void test_two_regions(void) {
  struct box box = box_of_region("vic_gippsland");
  add_region(&box, "vic_melbourne");
  expect_regions(&box, "region_vic_melbourne region_vic_gippsland", "two regions");
  struct box moved = box_of_region("nsw_sydney");
  add_region(&moved, "wa_perth");
  add_region(&moved, "vic_gippsland");
  add_region(&moved, "qld_brisbane");
  struct freeview_choice choice;
  freeview_choose_regions(moved.channels, moved.count, &choice);
  expect(choice.count == FREEVIEW_CHOICE_LIMIT, "two regions", "stops at three lists");
}

static void test_unknown_regions(void) {
  struct box neighbour = {0};
  add_channel(&neighbour, 2, 0x1010, 0x0299, 0x0001);
  add_channel(&neighbour, 8, 0x3274, 0x3299, 0x0781);
  add_channel(&neighbour, 6, 0x3283, 0x0999, 0x0952);
  struct freeview_choice choice;
  freeview_choose_regions(neighbour.channels, neighbour.count, &choice);
  expect(choice.count == 1 && !strncmp(choice.regions[0], "region_vic_", 11), "unknown region",
    "takes a list with the same broadcasters");
  struct box stranger = {0};
  add_channel(&stranger, 1, 0x233a, 0x1000, 0x1000);
  add_channel(&stranger, 7, 0, 0, 0);
  expect_regions(&stranger, "region_nsw_sydney", "no broadcaster in common");
  expect_text(logo_of(&stranger, 7, "nsw_sydney"), "7.png", "no broadcaster in common");
  const struct box empty = {0};
  expect_regions(&empty, "region_nsw_sydney", "no channels");
}

static void test_gippsland_logos(void) {
  const struct box box = box_of_region("vic_gippsland");
  expect_text(logo_of(&box, 6, "vic_gippsland"), "7.png", "Gippsland seven");
  expect_text(logo_of(&box, 8, "vic_gippsland"), "9.png", "Gippsland nine");
  expect_text(logo_of(&box, 5, "vic_gippsland"), "10.png", "Gippsland ten");
  int without = 0;
  for (int i = 0; i < box.count; i++) {
    without += !logo_of(&box, box.channels[i].number, "vic_gippsland")[0];
  }
  expect(!without, "Gippsland", "has a logo for every channel");
}

static void test_number_fallback(void) {
  static struct freeview_channel list[FREEVIEW_CHANNEL_LIMIT];
  const int count = read_region("nsw_sydney", list);
  struct box box = {0};
  add_channel(&box, 72, 0x1013, 0x0502, 0x0599);
  add_channel(&box, 7, 0x1013, 0x0502, 0x0598);
  add_channel(&box, 350, 0x1013, 0x0502, 0x0520);
  const struct freeview_channel *found = freeview_listed_channel(list, count, box.channels,
    box.count, &box.channels[0]);
  expect(found && found->lcn == 72, "number", "matches a new service by its number");
  expect(!freeview_listed_channel(list, count, box.channels, box.count, &box.channels[1]),
    "number", "leaves a list entry to the channel with its broadcast ids");
  found = freeview_listed_channel(list, count, box.channels, box.count, &box.channels[2]);
  expect(found && found->lcn == 7, "number", "matches broadcast ids at another number");
  char text[FREEVIEW_TRIPLET_TEXT];
  freeview_format_ids(&box.channels[2].ids, text, sizeof text);
  expect_text(text, "1013:0502:0520", "ids as text");
}

static void test_box_grids(void) {
  cJSON *muxes = read_json(TUNER_FIXTURES, "mux-grid.json");
  cJSON *services = read_json(TUNER_FIXTURES, "service-grid.json");
  cJSON *channels = read_json(TUNER_FIXTURES, "channel-grid.json");
  struct box box = {0};
  box.count = freeview_read_box(muxes, services, channels, box.channels, BOX_LIMIT);
  const struct freeview_box_channel *abc = freeview_box_numbered(box.channels, box.count, 2, 0);
  expect(abc && abc->ids.onid == 0x1010 && abc->ids.tsid == 0x0221 && abc->ids.sid == 0x0221,
    "grids", "joins channels, services and frequencies");
  expect(box.count > 1 && box.channels[0].number <= box.channels[1].number, "grids",
    "sorts by number");
  expect(freeview_read_box(NULL, services, channels, box.channels, BOX_LIMIT) == -1, "grids",
    "reports a missing answer");
  cJSON_Delete(muxes);
  cJSON_Delete(services);
  cJSON_Delete(channels);
}

static void test_lists_kept(void) {
  char directory[64];
  if (!make_directory(directory, sizeof directory)) return;
  const struct box gippsland = box_of_region("vic_gippsland");
  reset_service(&gippsland);
  write_file(directory, "channels.cache", time(NULL), "{\"data\":[]}");
  start_lists(directory);
  expect(region_lists_load() && !downloads, "kept", "asks for nothing before the box is known");
  expect(region_lists_read_box() == REGION_BOX_CHANGED, "kept", "notes a new box");
  expect(!region_lists_load(), "kept", "loads the list");
  expect_text(downloaded, "region_vic_gippsland ", "kept, one download");
  expect(!file_exists(directory, "channels.cache"), "kept", "deletes the old Sydney list");
  for (int i = 0; i < 20; i++) region_lists_load();
  expect(region_lists_read_box() == REGION_BOX_SAME, "kept", "sees the same box");
  region_lists_load();
  tvheadend_silent = 1;
  start_lists(directory);
  expect(!region_lists_load(), "kept", "loads after a restart without TVHeadend");
  expect(region_lists_read_box() == REGION_BOX_NO_ANSWER, "kept", "reports no answer");
  const struct freeview_box_channel *seven = region_lists_numbered(6, 0);
  const struct freeview_channel *listed = seven ? region_lists_listed(seven) : NULL;
  expect(listed && strstr(listed->logo_url, "/7.png"), "kept", "matches after a restart");
  expect(downloads == 1, "kept", "downloads the list once");
  age_list(directory, "region_vic_gippsland");
  start_lists(directory);
  region_lists_load();
  expect(downloads == 2, "kept", "downloads the list again after a week");
  remove_directory(directory);
}

static void test_scan_after_move(void) {
  char directory[64];
  if (!make_directory(directory, sizeof directory)) return;
  struct box box = box_of_region("nsw_sydney");
  reset_service(&box);
  start_lists(directory);
  region_lists_read_box();
  region_lists_load();
  add_region(&box, "wa_perth");
  answered_box = box;
  expect(region_lists_read_box() == REGION_BOX_CHANGED && !region_lists_load(), "scan",
    "loads again after a scan");
  expect_text(downloaded, "region_nsw_sydney region_wa_perth ", "scan");
  const struct freeview_box_channel *old_seven = region_lists_numbered(7, 0);
  const struct freeview_box_channel *new_seven = region_lists_numbered(7, 1);
  expect(old_seven && old_seven->ids.tsid == 0x0502 && new_seven &&
    new_seven->ids.tsid == 0x0506 && !region_lists_numbered(7, 2), "scan",
    "offers each channel with the same number in turn");
  expect(new_seven && region_lists_listed(new_seven), "scan", "finds the new channel in a list");
  answered_box = box_of_region("wa_perth");
  region_lists_read_box();
  region_lists_load();
  expect(!file_exists(directory, "channels-region_nsw_sydney.cache"), "scan",
    "deletes a list that no channel needs");
  add_channel(&answered_box, 6, 0x3283, 0x099D, 0x0998);
  add_channel(&answered_box, 6, 0x3283, 0x099D, 0x0952);
  region_lists_read_box();
  region_lists_load();
  const struct freeview_box_channel *unlisted = region_lists_numbered(6, 0);
  const struct freeview_box_channel *listed = region_lists_numbered(6, 1);
  expect(unlisted && !region_lists_listed(unlisted) && listed && region_lists_listed(listed),
    "scan", "passes over a dead channel with the same number");
  remove_directory(directory);
}

static void test_offline(void) {
  char directory[64];
  if (!make_directory(directory, sizeof directory)) return;
  const struct box box = box_of_region("wa_perth");
  reset_service(&box);
  service_offline = 1;
  start_lists(directory);
  region_lists_read_box();
  expect(region_lists_load() && region_lists_incomplete(), "offline", "reports no list");
  service_offline = 0;
  expect(!region_lists_load() && !region_lists_incomplete(), "offline", "loads once online");
  age_list(directory, "region_wa_perth");
  service_offline = 1;
  start_lists(directory);
  expect(!region_lists_load() && region_lists_incomplete(), "offline", "uses an old list");
  remove_directory(directory);
}

static void test_region_withdrawn(void) {
  char directory[64];
  if (!make_directory(directory, sizeof directory)) return;
  const struct box box = box_of_region("wa_perth");
  reset_service(&box);
  service_empty = 1;
  start_lists(directory);
  region_lists_read_box();
  for (int i = 0; i < 5; i++) region_lists_load();
  expect(downloads == 1, "withdrawn", "asks once a week for a list that is gone");
  service_empty = 0;
  age_list(directory, "region_wa_perth");
  start_lists(directory);
  expect(!region_lists_load(), "withdrawn", "loads the list when it is back");
  service_empty = 1;
  age_list(directory, "region_wa_perth");
  start_lists(directory);
  expect(!region_lists_load() && !region_lists_incomplete(), "withdrawn", "keeps the last list");
  remove_directory(directory);
}

static struct box box_of_region(const char *region) {
  struct box box = {0};
  add_region(&box, region);
  return box;
}

static struct box box_of_file(const char *name) {
  struct box box = {0};
  char *text = read_text(FIXTURES, name, NULL);
  int number, onid, tsid, sid, used;
  for (const char *at = text; at && sscanf(at, "%d %d:%d:%d%n", &number, &onid, &tsid, &sid,
    &used) == 4; at += used) {
    add_channel(&box, number, onid, tsid, sid);
  }
  free(text);
  return box;
}

static void add_region(struct box *box, const char *region) {
  static struct freeview_channel list[FREEVIEW_CHANNEL_LIMIT];
  const int count = read_region(region, list);
  expect(count > 0, region, "has a fixture");
  for (int i = 0; i < count; i++) {
    unsigned onid = 0, tsid = 0, sid = 0;
    sscanf(list[i].triplet, "%x:%x:%x", &onid, &tsid, &sid);
    add_channel(box, list[i].lcn, (int)onid, (int)tsid, (int)sid);
  }
}

static void add_channel(struct box *box, int number, int onid, int tsid, int sid) {
  if (box->count == BOX_LIMIT) return;
  box->channels[box->count++] = (struct freeview_box_channel){.number = number,
    .ids = {(uint16_t)onid, (uint16_t)tsid, (uint16_t)sid}};
}

static void keep_muxes(struct box *box, const char *const *triplet_starts) {
  int kept = 0;
  for (int i = 0; i < box->count; i++) {
    char text[FREEVIEW_TRIPLET_TEXT];
    freeview_format_ids(&box->channels[i].ids, text, sizeof text);
    for (int s = 0; triplet_starts[s]; s++) {
      if (strncmp(text, triplet_starts[s], strlen(triplet_starts[s]))) continue;
      box->channels[kept++] = box->channels[i];
      break;
    }
  }
  box->count = kept;
}

static int read_region(const char *region, struct freeview_channel *out) {
  char name[64];
  snprintf(name, sizeof name, "region_%s.json", region);
  char *json = read_text(FIXTURES, name, NULL);
  const int count = json ? freeview_parse_channels(json, out, FREEVIEW_CHANNEL_LIMIT) : 0;
  free(json);
  return count;
}

static const char *logo_of(const struct box *box, int number, const char *region) {
  static struct freeview_channel list[FREEVIEW_CHANNEL_LIMIT];
  const int count = read_region(region, list);
  const struct freeview_box_channel *own = freeview_box_numbered(box->channels, box->count, number,
    0);
  const struct freeview_channel *found = own
    ? freeview_listed_channel(list, count, box->channels, box->count, own) : NULL;
  const char *name = found ? strrchr(found->logo_url, '/') : NULL;
  return name ? name + 1 : "";
}

static char *read_text(const char *folder, const char *name, size_t *size) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  size_t read = 0;
  char *text = (char *)stamped_file_read_all(path, JSON_LIMIT, &read);
  if (size) *size = read;
  return text;
}

static cJSON *read_json(const char *folder, const char *name) {
  char *text = read_text(folder, name, NULL);
  cJSON *json = cJSON_Parse(text);
  free(text);
  return json;
}

static cJSON *answer_grid(const char *path) {
  if (tvheadend_silent) return NULL;
  cJSON *grid = cJSON_CreateObject();
  cJSON *entries = cJSON_AddArrayToObject(grid, "entries");
  for (int i = 0; i < answered_box.count; i++) {
    const struct freeview_box_channel *channel = &answered_box.channels[i];
    char uuid[16];
    snprintf(uuid, sizeof uuid, "id-%d", i);
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddStringToObject(entry, "uuid", uuid);
    if (strstr(path, "/channel/")) {
      cJSON_AddNumberToObject(entry, "number", channel->number);
      cJSON_AddItemToArray(cJSON_AddArrayToObject(entry, "services"), cJSON_CreateString(uuid));
    }
    cJSON_AddStringToObject(entry, "multiplex_uuid", uuid);
    cJSON_AddNumberToObject(entry, "onid", channel->ids.onid);
    cJSON_AddNumberToObject(entry, "tsid", channel->ids.tsid);
    cJSON_AddNumberToObject(entry, "sid", channel->ids.sid);
    cJSON_AddItemToArray(entries, entry);
  }
  return grid;
}

static char *offer_list(const char *region, size_t *size) {
  downloads++;
  const size_t used = strlen(downloaded);
  snprintf(downloaded + used, sizeof downloaded - used, "%s ", region);
  if (service_offline) return NULL;
  *size = 0;
  if (service_empty) return calloc(1, 1);
  char name[64];
  snprintf(name, sizeof name, "%s.json", region);
  return read_text(FIXTURES, name, size);
}

static void start_lists(const char *directory) {
  static const struct region_lists_hooks hooks = {answer_grid, offer_list};
  region_lists_use(directory, &hooks);
}

static void reset_service(const struct box *box) {
  answered_box = *box;
  tvheadend_silent = 0;
  service_offline = 0;
  service_empty = 0;
  downloads = 0;
  downloaded[0] = 0;
}

static char *make_directory(char *out, size_t size) {
  snprintf(out, size, "/tmp/freetvbox-regions-XXXXXX");
  char *made = mkdtemp(out);
  expect(made != NULL, "directory", "is made");
  return made;
}

static void remove_directory(const char *directory) {
  DIR *handle = opendir(directory);
  if (!handle) return;
  struct dirent *entry;
  while ((entry = readdir(handle))) {
    if (entry->d_name[0] == '.') continue;
    char path[512];
    snprintf(path, sizeof path, "%s/%s", directory, entry->d_name);
    unlink(path);
  }
  closedir(handle);
  rmdir(directory);
}

static void write_file(const char *directory, const char *name, time_t stamp, const char *text) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", directory, name);
  expect(!stamped_file_write(path, stamp, text, strlen(text)), name, "is written");
}

static int file_exists(const char *directory, const char *name) {
  char path[256];
  snprintf(path, sizeof path, "%s/%s", directory, name);
  return !access(path, F_OK);
}

static void age_list(const char *directory, const char *region) {
  char path[256];
  snprintf(path, sizeof path, "%s/channels-%s.cache", directory, region);
  stamped_file_set_stamp(path, time(NULL) - REGION_LISTS_KEEP_SECONDS - 60);
}

static void expect_regions(const struct box *box, const char *wanted, const char *test) {
  struct freeview_choice choice;
  freeview_choose_regions(box->channels, box->count, &choice);
  char actual[256] = "";
  for (int i = 0; i < choice.count; i++) {
    const size_t used = strlen(actual);
    snprintf(actual + used, sizeof actual - used, "%s%s", i ? " " : "", choice.regions[i]);
  }
  expect_text(actual, wanted, test);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL %s: %s\n", test, what);
  failures++;
}

static void expect_text(const char *actual, const char *wanted, const char *test) {
  if (!strcmp(actual, wanted)) return;
  printf("FAIL %s: got \"%s\", wanted \"%s\"\n", test, actual, wanted);
  failures++;
}
