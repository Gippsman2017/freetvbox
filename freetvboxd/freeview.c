#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cjson/cJSON.h"
#include "freeview.h"

#define LOGO_TAG "channel-logo-dark-bg"
#define IMAGE_HOST_PREFIX "://img-store-prod.switch.tv/"
#define KEY_TEXT UI_LONG_TEXT
#define WORD_LIMIT 24
#define WORD_TEXT 32
#define MIN_SHARED_WORDS 2
#define MIN_SHARED_PERCENT 60
#define FIRST_YEAR 1900
#define LAST_YEAR 2100
#define MAX_SEASON 9999
#define MAX_EPISODE 99999
#define DAY_SECONDS 86400

struct word_set {
  int count;
  char words[WORD_LIMIT][WORD_TEXT];
};

static void read_listing(const cJSON *item, struct freeview_listing *out);
static const cJSON *episode_of(const cJSON *listing);
static const cJSON *first_show_of(const cJSON *listing);
static void first_image_of(const cJSON *entity, char *out, size_t size);
static int has_tag(const cJSON *image, const char *tag);
static void read_categories(const cJSON *entity, struct freeview_listing *out);
static int positive_number_of(const cJSON *value, int limit);
static int positive_text_number(const char *text, int limit);
static void https_image_url(const char *url, char *out, size_t size);
static int is_png(const char *url);
static void clear_shared_episode_images(struct freeview_listing *listings, int count);
static int shared_by_other_titles(const struct freeview_listing *listings, int count, int index);
static int is_year_season(int season, int64_t start);
static int year_of(int64_t moment);
static void civil_of_days(int64_t days, int *year, int *month, int *day);
static int64_t days_of_civil(int year, int month, int day);
static int read_digits(const char *text, int count, int *out);
static void collapse_to_words(const char *title, char *out, size_t size);
static void drop_bracketed_years(char *text);
static void drop_trailing_year(char *text);
static void drop_leading_the(char *text);
static void compact(const char *text, char *out, size_t size);
static int starts_with_word(const char *text, const char *prefix);
static void words_of(const char *key, struct word_set *out);
static int is_stop_word(const char *word);
static int has_word(const struct word_set *set, const char *word);
static const char *string_of(const cJSON *object, const char *name);

int freeview_parse_channels(const char *json, struct freeview_channel *out, int limit) {
  cJSON *root = cJSON_Parse(json);
  const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
  int count = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, data) {
    if (count >= limit) break;
    const cJSON *lcn = cJSON_GetObjectItemCaseSensitive(item, "lcn");
    const char *triplet = string_of(item, "dvb_triplet");
    if (!cJSON_IsNumber(lcn) || lcn->valueint <= 0 || !triplet) continue;
    struct freeview_channel *channel = &out[count++];
    memset(channel, 0, sizeof *channel);
    channel->lcn = lcn->valueint;
    snprintf(channel->triplet, sizeof channel->triplet, "%s", triplet);
    const cJSON *related = cJSON_GetObjectItemCaseSensitive(item, "related");
    const cJSON *image;
    cJSON_ArrayForEach(image, cJSON_GetObjectItemCaseSensitive(related, "images")) {
      if (!has_tag(image, LOGO_TAG)) continue;
      https_image_url(string_of(image, "url"), channel->logo_url, sizeof channel->logo_url);
      break;
    }
  }
  cJSON_Delete(root);
  return count;
}

const struct freeview_channel *freeview_channel_numbered(const struct freeview_channel *channels,
  int count, int lcn) {
  for (int i = 0; i < count; i++) if (channels[i].lcn == lcn) return &channels[i];
  return NULL;
}

int freeview_parse_listings(const char *json, struct freeview_listing *out, int limit) {
  cJSON *root = cJSON_Parse(json);
  const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
  int count = 0;
  const cJSON *item;
  cJSON_ArrayForEach(item, data) {
    if (count >= limit) break;
    int64_t start = 0;
    const char *title = string_of(item, "title");
    if (!title || !title[0] || freeview_parse_time(string_of(item, "start"), &start)) continue;
    struct freeview_listing *listing = &out[count++];
    memset(listing, 0, sizeof *listing);
    listing->start = start;
    snprintf(listing->title, sizeof listing->title, "%s", title);
    read_listing(item, listing);
  }
  cJSON_Delete(root);
  clear_shared_episode_images(out, count);
  return count;
}

const struct freeview_listing *freeview_match(const struct freeview_listing *listings, int count,
  int64_t start, const char *title) {
  const struct freeview_listing *best = NULL;
  int64_t best_offset = FREEVIEW_MATCH_SECONDS + 1;
  for (int i = 0; i < count; i++) {
    const int64_t offset = llabs(listings[i].start - start);
    if (offset >= best_offset) continue;
    if (!freeview_titles_agree(listings[i].title, title)) continue;
    best = &listings[i];
    best_offset = offset;
  }
  return best;
}

const char *freeview_picture_url(const struct freeview_listing *listing) {
  if (listing->episode_image[0]) return listing->episode_image;
  return listing->show_image[0] ? listing->show_image : NULL;
}

void freeview_episode_text(const struct freeview_listing *listing, char *out, size_t size) {
  out[0] = 0;
  if (listing->news) return;
  const int season = is_year_season(listing->season, listing->start) ? 0 : listing->season;
  if (listing->episode && season) {
    snprintf(out, size, "Episode %d of Season %d", listing->episode, season);
  } else if (listing->episode) {
    snprintf(out, size, "Episode %d", listing->episode);
  } else if (season) {
    snprintf(out, size, "Season %d", season);
  }
}

int freeview_parse_time(const char *text, int64_t *out) {
  if (!text || strlen(text) < 19) return 1;
  int year, month, day, hour, minute, second;
  const int malformed = read_digits(text, 4, &year) || text[4] != '-' ||
    read_digits(text + 5, 2, &month) || text[7] != '-' || read_digits(text + 8, 2, &day) ||
    text[10] != 'T' || read_digits(text + 11, 2, &hour) || text[13] != ':' ||
    read_digits(text + 14, 2, &minute) || text[16] != ':' || read_digits(text + 17, 2, &second);
  if (malformed || month < 1 || month > 12 || day < 1 || day > 31) return 1;
  const char *zone = text + 19;
  while (*zone == '.' || isdigit((unsigned char)*zone)) zone++;
  int offset_seconds = 0;
  if (*zone == '+' || *zone == '-') {
    int zone_hours, zone_minutes;
    if (read_digits(zone + 1, 2, &zone_hours) || zone[3] != ':' ||
      read_digits(zone + 4, 2, &zone_minutes)) return 1;
    offset_seconds = (zone_hours * 60 + zone_minutes) * 60 * (*zone == '-' ? -1 : 1);
  } else if (*zone != 'Z') {
    return 1;
  }
  *out = days_of_civil(year, month, day) * DAY_SECONDS + hour * 3600 + minute * 60 + second -
    offset_seconds;
  return 0;
}

void freeview_format_time(int64_t moment, char *out, size_t size) {
  const int64_t days = moment >= 0 ? moment / DAY_SECONDS : (moment - DAY_SECONDS + 1) / DAY_SECONDS;
  const int64_t seconds = moment - days * DAY_SECONDS;
  int year, month, day;
  civil_of_days(days, &year, &month, &day);
  snprintf(out, size, "%04d-%02d-%02dT%02d:%02d:%02dZ", year, month, day,
    (int)(seconds / 3600), (int)(seconds / 60 % 60), (int)(seconds % 60));
}

void freeview_title_key(const char *title, char *out, size_t size) {
  char text[KEY_TEXT * 2];
  size_t used = 0;
  for (const char *at = title; *at && used + 6 < sizeof text; at++) {
    if (*at == '&') {
      memcpy(text + used, " and ", 5);
      used += 5;
      continue;
    }
    text[used++] = (char)tolower((unsigned char)*at);
  }
  text[used] = 0;
  drop_bracketed_years(text);
  collapse_to_words(text, out, size);
  drop_trailing_year(out);
  drop_leading_the(out);
}

int freeview_titles_agree(const char *first, const char *second) {
  char first_key[KEY_TEXT];
  char second_key[KEY_TEXT];
  freeview_title_key(first, first_key, sizeof first_key);
  freeview_title_key(second, second_key, sizeof second_key);
  if (!first_key[0] || !second_key[0]) return 0;
  char first_compact[KEY_TEXT];
  char second_compact[KEY_TEXT];
  compact(first_key, first_compact, sizeof first_compact);
  compact(second_key, second_compact, sizeof second_compact);
  if (!strcmp(first_compact, second_compact)) return 1;
  if (starts_with_word(first_key, second_key) || starts_with_word(second_key, first_key)) return 1;
  struct word_set first_words;
  struct word_set second_words;
  words_of(first_key, &first_words);
  words_of(second_key, &second_words);
  const struct word_set *shorter = first_words.count <= second_words.count
    ? &first_words : &second_words;
  const struct word_set *longer = shorter == &first_words ? &second_words : &first_words;
  if (!shorter->count) return 0;
  int shared = 0;
  for (int i = 0; i < shorter->count; i++) shared += has_word(longer, shorter->words[i]);
  return shared >= MIN_SHARED_WORDS && shared * 100 >= MIN_SHARED_PERCENT * shorter->count;
}

int freeview_safe_url(const char *url) {
  if (strncmp(url, FREEVIEW_IMAGE_PREFIX, strlen(FREEVIEW_IMAGE_PREFIX))) return 0;
  for (const char *at = url; *at; at++) {
    const int allowed = isalnum((unsigned char)*at) || strchr(":/._-~%", *at);
    if (!allowed) return 0;
  }
  return 1;
}

static void read_listing(const cJSON *item, struct freeview_listing *out) {
  const cJSON *episode = episode_of(item);
  const cJSON *show = first_show_of(item);
  first_image_of(episode, out->episode_image, sizeof out->episode_image);
  first_image_of(show, out->show_image, sizeof out->show_image);
  read_categories(episode ? episode : show, out);
  out->episode = positive_number_of(cJSON_GetObjectItemCaseSensitive(episode, "episode_number"),
    MAX_EPISODE);
}

static const cJSON *episode_of(const cJSON *listing) {
  const cJSON *related = cJSON_GetObjectItemCaseSensitive(listing, "related");
  const cJSON *episodes = cJSON_GetObjectItemCaseSensitive(related, "episodes");
  const char *wanted = string_of(listing, "episode_id");
  const cJSON *episode;
  cJSON_ArrayForEach(episode, episodes) {
    const char *id = string_of(episode, "id");
    if (wanted && id && !strcmp(id, wanted)) return episode;
  }
  return cJSON_GetArrayItem(episodes, 0);
}

static const cJSON *first_show_of(const cJSON *listing) {
  const cJSON *related = cJSON_GetObjectItemCaseSensitive(listing, "related");
  return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(related, "shows"), 0);
}

static void first_image_of(const cJSON *entity, char *out, size_t size) {
  out[0] = 0;
  const cJSON *related = cJSON_GetObjectItemCaseSensitive(entity, "related");
  const cJSON *image;
  cJSON_ArrayForEach(image, cJSON_GetObjectItemCaseSensitive(related, "images")) {
    https_image_url(string_of(image, "url"), out, size);
    if (out[0] && !is_png(out)) return;
    out[0] = 0;
  }
}

static int has_tag(const cJSON *image, const char *tag) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(image, "tags")) {
    if (cJSON_IsString(item) && !strcmp(item->valuestring, tag)) return 1;
  }
  return 0;
}

static void read_categories(const cJSON *entity, struct freeview_listing *out) {
  const cJSON *item;
  cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(entity, "categories")) {
    if (!cJSON_IsString(item)) continue;
    const char *category = item->valuestring;
    if (!strncmp(category, "season_number/", 14) && !out->season) {
      out->season = positive_text_number(category + 14, MAX_SEASON);
    }
    if (!strncmp(category, "genres/", 7) && strstr(category, "News")) out->news = 1;
  }
}

static int positive_number_of(const cJSON *value, int limit) {
  if (cJSON_IsNumber(value)) {
    const int number = value->valueint;
    return number > 0 && number <= limit && value->valuedouble == number ? number : 0;
  }
  return cJSON_IsString(value) ? positive_text_number(value->valuestring, limit) : 0;
}

static int positive_text_number(const char *text, int limit) {
  if (!text[0] || strlen(text) > 6) return 0;
  for (const char *at = text; *at; at++) if (!isdigit((unsigned char)*at)) return 0;
  const int number = atoi(text);
  return number > 0 && number <= limit ? number : 0;
}

static void https_image_url(const char *url, char *out, size_t size) {
  out[0] = 0;
  if (!url) return;
  const char *host = strstr(url, IMAGE_HOST_PREFIX);
  const int known_scheme = host == url + 4 ? !strncmp(url, "http", 4) :
    host == url + 5 && !strncmp(url, "https", 5);
  if (!host || !known_scheme) return;
  const int written = snprintf(out, size, "https%s", host);
  if (written < 0 || (size_t)written >= size || !freeview_safe_url(out)) out[0] = 0;
}

static int is_png(const char *url) {
  const size_t length = strlen(url);
  return length > 4 && !strcasecmp(url + length - 4, ".png");
}

static void clear_shared_episode_images(struct freeview_listing *listings, int count) {
  static char shared[FREEVIEW_LISTING_LIMIT];
  const int limit = count < FREEVIEW_LISTING_LIMIT ? count : FREEVIEW_LISTING_LIMIT;
  for (int i = 0; i < limit; i++) shared[i] = (char)shared_by_other_titles(listings, limit, i);
  for (int i = 0; i < limit; i++) if (shared[i]) listings[i].episode_image[0] = 0;
}

static int shared_by_other_titles(const struct freeview_listing *listings, int count, int index) {
  const char *url = listings[index].episode_image;
  if (!url[0]) return 0;
  char key[KEY_TEXT];
  freeview_title_key(listings[index].title, key, sizeof key);
  for (int i = 0; i < count; i++) {
    if (i == index || strcmp(listings[i].episode_image, url)) continue;
    char other[KEY_TEXT];
    freeview_title_key(listings[i].title, other, sizeof other);
    if (strcmp(key, other)) return 1;
  }
  return 0;
}

static int is_year_season(int season, int64_t start) {
  if (season >= FIRST_YEAR && season <= LAST_YEAR) return 1;
  return season > 0 && abs(season - year_of(start) % 100) <= 1;
}

static int year_of(int64_t moment) {
  int year, month, day;
  civil_of_days(moment / DAY_SECONDS, &year, &month, &day);
  return year;
}

static void civil_of_days(int64_t days, int *year, int *month, int *day) {
  const int64_t shifted = days + 719468;
  const int64_t era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
  const int64_t day_of_era = shifted - era * 146097;
  const int64_t year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 -
    day_of_era / 146096) / 365;
  const int64_t day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 -
    year_of_era / 100);
  const int64_t month_index = (5 * day_of_year + 2) / 153;
  *day = (int)(day_of_year - (153 * month_index + 2) / 5 + 1);
  *month = (int)(month_index < 10 ? month_index + 3 : month_index - 9);
  *year = (int)(year_of_era + era * 400 + (*month <= 2));
}

static int64_t days_of_civil(int year, int month, int day) {
  const int64_t shifted_year = year - (month <= 2);
  const int64_t era = (shifted_year >= 0 ? shifted_year : shifted_year - 399) / 400;
  const int64_t year_of_era = shifted_year - era * 400;
  const int64_t day_of_year = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
  const int64_t day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

static int read_digits(const char *text, int count, int *out) {
  int value = 0;
  for (int i = 0; i < count; i++) {
    if (!isdigit((unsigned char)text[i])) return 1;
    value = value * 10 + text[i] - '0';
  }
  *out = value;
  return 0;
}

static void collapse_to_words(const char *title, char *out, size_t size) {
  size_t used = 0;
  int gap = 0;
  for (const char *at = title; *at && used + 2 < size; at++) {
    const unsigned char letter = (unsigned char)*at;
    const int word_letter = isalnum(letter) || letter >= 0x80;
    if (!word_letter) {
      gap = used > 0;
      continue;
    }
    if (gap) out[used++] = ' ';
    gap = 0;
    out[used++] = (char)letter;
  }
  out[used] = 0;
}

static void drop_bracketed_years(char *text) {
  for (char *at = strchr(text, '('); at; at = strchr(at + 1, '(')) {
    const int year = isdigit((unsigned char)at[1]) && isdigit((unsigned char)at[2]) &&
      isdigit((unsigned char)at[3]) && isdigit((unsigned char)at[4]) && at[5] == ')';
    if (year) memset(at, ' ', 6);
  }
}

static void drop_trailing_year(char *text) {
  const size_t length = strlen(text);
  if (length < 6 || text[length - 5] != ' ') return;
  for (size_t i = length - 4; i < length; i++) if (!isdigit((unsigned char)text[i])) return;
  text[length - 5] = 0;
}

static void drop_leading_the(char *text) {
  if (strncmp(text, "the ", 4)) return;
  memmove(text, text + 4, strlen(text + 4) + 1);
}

static void compact(const char *text, char *out, size_t size) {
  size_t used = 0;
  for (const char *at = text; *at && used + 1 < size; at++) if (*at != ' ') out[used++] = *at;
  out[used] = 0;
}

static int starts_with_word(const char *text, const char *prefix) {
  const size_t length = strlen(prefix);
  return !strncmp(text, prefix, length) && text[length] == ' ';
}

static void words_of(const char *key, struct word_set *out) {
  out->count = 0;
  const char *at = key;
  while (*at && out->count < WORD_LIMIT) {
    const size_t length = strcspn(at, " ");
    char word[WORD_TEXT];
    snprintf(word, sizeof word, "%.*s", (int)length, at);
    if (length && !is_stop_word(word) && !has_word(out, word)) {
      snprintf(out->words[out->count++], WORD_TEXT, "%s", word);
    }
    at += length;
    while (*at == ' ') at++;
  }
}

static int is_stop_word(const char *word) {
  static const char *const stop_words[] = {"the", "a", "an", "of", "and", "at", "in", "on", "to",
    "with"};
  for (size_t i = 0; i < sizeof stop_words / sizeof stop_words[0]; i++) {
    if (!strcmp(word, stop_words[i])) return 1;
  }
  return 0;
}

static int has_word(const struct word_set *set, const char *word) {
  for (int i = 0; i < set->count; i++) if (!strcmp(set->words[i], word)) return 1;
  return 0;
}

static const char *string_of(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
  return cJSON_IsString(item) ? item->valuestring : NULL;
}
