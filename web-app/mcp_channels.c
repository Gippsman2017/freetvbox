#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../freetvboxd/voice_intent.h"
#include "mcp_guide.h"

#define CHANNEL_LIMIT 256
#define CHOICE_LIMIT 10
#define PLAIN_NAME_SIZE 128
#define NUMBER_DIGITS 5
#define SPOKEN_START "channel "
#define WORD_BREAKS " \t"

struct heard_list {
  struct voice_channel channels[CHANNEL_LIMIT];
  const cJSON *sources[CHANNEL_LIMIT];
  int count;
};

static pthread_mutex_t voice_lock = PTHREAD_MUTEX_INITIALIZER;

static const char *quality_in(const char *wanted, char *plain, size_t size);
static const cJSON *spoken_in_quality(const struct mcp_call *call, const cJSON *channels,
  const char *plain, const char *quality);
static int has_quality(const cJSON *channel, const char *quality);
static const cJSON *meant_by(const struct mcp_call *call, const cJSON *channels,
  const char *plain);
static int refuse_other_quality(struct mcp_call *call, const cJSON *channel);
static int number_taken_twice(struct mcp_call *call, const cJSON *channels, const cJSON *found);
static const cJSON *numbered(const cJSON *channels, const char *wanted);
static const cJSON *spoken(const struct mcp_call *call, const cJSON *channels,
  const char *wanted);
static const cJSON *spoken_in(const cJSON *channels, const char *wanted, const char *filter);
static int listed_on_tv(const cJSON *channel, const char *filter);
static const cJSON *main_channel(const struct heard_list *list, int network);
static int names_network(const char *name, int network);
static cJSON *same_number(const cJSON *channels, int number);
static int refuse_unclear(struct mcp_call *call, cJSON *matches);
static cJSON *matching(const cJSON *channels, const char *wanted, int whole, int hidden);
static void plain_name(const char *name, char *out);

int mcp_find_channel(struct mcp_call *call, const cJSON *channels, const char *wanted,
  const cJSON **found) {
  *found = mcp_is_uuid(wanted) ? mcp_channel_of(channels, wanted) : numbered(channels, wanted);
  if (*found) return mcp_is_uuid(wanted) ? 0 : number_taken_twice(call, channels, *found);
  static const struct {
    int whole;
    int hidden;
  } tries[] = {{1, 0}, {0, 0}, {1, 1}, {0, 1}};
  char plain[PLAIN_NAME_SIZE];
  const char *quality = quality_in(wanted, plain, sizeof plain);
  for (size_t i = 0; i < sizeof tries / sizeof tries[0]; i++) {
    const int after_whole_names = i == 1;
    if (after_whole_names) {
      *found = quality ? spoken_in_quality(call, channels, plain, quality)
        : spoken(call, channels, wanted);
    }
    if (*found) return number_taken_twice(call, channels, *found);
    cJSON *matches = matching(channels, wanted, tries[i].whole, tries[i].hidden);
    const int count = cJSON_GetArraySize(matches);
    if (count > 1) return refuse_unclear(call, matches);
    if (count) {
      *found = mcp_channel_of(channels,
        mcp_string_of(cJSON_GetArrayItem(matches, 0), "channel"));
    }
    cJSON_Delete(matches);
    if (*found) return 0;
  }
  const cJSON *other = quality ? meant_by(call, channels, plain) : NULL;
  return other ? refuse_other_quality(call, other) : mcp_refuse(call, "no_channel");
}

static const char *quality_in(const char *wanted, char *plain, size_t size) {
  const char *quality = NULL;
  size_t used = 0;
  plain[0] = 0;
  for (const char *at = wanted; *at;) {
    at += strspn(at, WORD_BREAKS);
    const size_t length = strcspn(at, WORD_BREAKS);
    size_t kept = length;
    if (length >= 2 && (length == 2 || isdigit((unsigned char)at[length - 3]))) {
      const char *end = at + length - 2;
      const char *found = !strncasecmp(end, "hd", 2) ? "hd" : !strncasecmp(end, "sd", 2) ? "sd"
        : NULL;
      if (found) quality = found;
      if (found) kept -= 2;
    }
    if (kept && used < size) {
      used += (size_t)snprintf(plain + used, size - used, "%s%.*s", used ? " " : "", (int)kept, at);
    }
    at += length;
  }
  return plain[0] ? quality : NULL;
}

static const cJSON *spoken_in_quality(const struct mcp_call *call, const cJSON *channels,
  const char *plain, const char *quality) {
  const cJSON *found = spoken_in(channels, plain, quality);
  if (has_quality(found, quality)) return found;
  const cJSON *other = meant_by(call, channels, plain);
  return has_quality(other, quality) ? other : NULL;
}

static int has_quality(const cJSON *channel, const char *quality) {
  return channel && !strcmp(mcp_string_of(channel, "definition"), quality);
}

static const cJSON *meant_by(const struct mcp_call *call, const cJSON *channels,
  const char *plain) {
  const cJSON *found = numbered(channels, plain);
  return found ? found : spoken(call, channels, plain);
}

static int refuse_other_quality(struct mcp_call *call, const cJSON *channel) {
  cJSON *choices = cJSON_CreateArray();
  cJSON_AddItemToArray(choices, mcp_channel_choice(channel));
  return refuse_unclear(call, choices);
}

static int number_taken_twice(struct mcp_call *call, const cJSON *channels, const cJSON *found) {
  cJSON *matches = same_number(channels, mcp_whole_of(found, "number"));
  if (cJSON_GetArraySize(matches) > 1) return refuse_unclear(call, matches);
  cJSON_Delete(matches);
  return 0;
}

static cJSON *same_number(const cJSON *channels, int number) {
  cJSON *matches = cJSON_CreateArray();
  const cJSON *channel;
  cJSON_ArrayForEach(channel, channels) {
    if (mcp_true_of(channel, "hidden") || mcp_whole_of(channel, "number") != number) continue;
    cJSON_AddItemToArray(matches, mcp_channel_choice(channel));
  }
  return matches;
}

static int refuse_unclear(struct mcp_call *call, cJSON *matches) {
  const int more = cJSON_GetArraySize(matches) > CHOICE_LIMIT;
  while (cJSON_GetArraySize(matches) > CHOICE_LIMIT) {
    cJSON_DeleteItemFromArray(matches, CHOICE_LIMIT);
  }
  return mcp_refuse_choices(call, "channel_unclear", matches, more);
}

static const cJSON *numbered(const cJSON *channels, const char *wanted) {
  const size_t digits = strspn(wanted, "0123456789");
  if (!digits || digits > NUMBER_DIGITS || wanted[digits]) return NULL;
  const cJSON *found = NULL;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, channels) {
    if (mcp_whole_of(channel, "number") != atoi(wanted)) continue;
    if (!mcp_true_of(channel, "hidden")) return channel;
    if (!found) found = channel;
  }
  return found;
}

static const cJSON *spoken(const struct mcp_call *call, const cJSON *channels,
  const char *wanted) {
  cJSON *settings = mcp_peek_box(call, "/settings");
  const char *filter = mcp_string_of(settings, "channel_filter");
  const cJSON *found = spoken_in(channels, wanted, filter);
  if (!found) found = spoken_in(channels, wanted, "all");
  cJSON_Delete(settings);
  return found;
}

static const cJSON *spoken_in(const cJSON *channels, const char *wanted, const char *filter) {
  struct heard_list *list = calloc(1, sizeof *list);
  if (!list) return NULL;
  const cJSON *channel;
  cJSON_ArrayForEach(channel, channels) {
    if (list->count == CHANNEL_LIMIT || !listed_on_tv(channel, filter)) continue;
    list->sources[list->count] = channel;
    list->channels[list->count++] = (struct voice_channel){mcp_whole_of(channel, "number"),
      mcp_string_of(channel, "name")};
  }
  char heard[VOICE_INTENT_TEXT];
  char normal[VOICE_INTENT_TEXT];
  voice_intent_normalise(wanted, normal, sizeof normal);
  const int starts = !strncmp(normal, SPOKEN_START, strlen(SPOKEN_START));
  snprintf(heard, sizeof heard, "%s%.120s", starts ? "" : SPOKEN_START, wanted);
  const struct voice_catalogue catalogue = {.channels = list->channels,
    .channel_count = list->count, .now = 1};
  struct voice_intent intent;
  pthread_mutex_lock(&voice_lock);
  voice_intent_match(heard, &catalogue, &intent);
  pthread_mutex_unlock(&voice_lock);
  const cJSON *found = NULL;
  for (int i = 0; intent.kind == VOICE_INTENT_TUNE && !found && i < list->count; i++) {
    if (list->channels[i].number == intent.channel_number) found = list->sources[i];
  }
  if (!found && intent.channel_number > 0) found = main_channel(list, intent.channel_number);
  free(list);
  return found;
}

static int listed_on_tv(const cJSON *channel, const char *filter) {
  const char *definition = mcp_string_of(channel, "definition");
  if (mcp_true_of(channel, "hidden")) return 0;
  if (mcp_true_of(channel, "radio") || !strcmp(definition, "unknown")) return 1;
  return (strcmp(filter, "hd") && strcmp(filter, "sd")) || !strcmp(filter, definition);
}

static const cJSON *main_channel(const struct heard_list *list, int network) {
  int lowest = -1;
  for (int i = 0; i < list->count; i++) {
    if (!names_network(list->channels[i].name, network)) continue;
    if (lowest < 0 || list->channels[i].number < list->channels[lowest].number) lowest = i;
  }
  return lowest < 0 ? NULL : list->sources[lowest];
}

static int names_network(const char *name, int network) {
  char *after = NULL;
  if (!isdigit((unsigned char)name[0]) || strtol(name, &after, 10) != network) return 0;
  if (!strncmp(after, "HD", 2)) after += 2;
  return !*after || *after == ' ';
}

static cJSON *matching(const cJSON *channels, const char *wanted, int whole, int hidden) {
  char name[PLAIN_NAME_SIZE];
  char plain[PLAIN_NAME_SIZE];
  plain_name(wanted, plain);
  cJSON *matches = cJSON_CreateArray();
  const cJSON *channel;
  if (plain[0]) cJSON_ArrayForEach(channel, channels) {
    if (mcp_true_of(channel, "hidden") != hidden) continue;
    plain_name(mcp_string_of(channel, "name"), name);
    const int same = whole ? !strcmp(name, plain) : !strncmp(name, plain, strlen(plain));
    if (same) cJSON_AddItemToArray(matches, mcp_channel_choice(channel));
  }
  return matches;
}

static void plain_name(const char *name, char *out) {
  size_t used = 0;
  for (; *name && used + 1 < PLAIN_NAME_SIZE; name++) {
    if (!isspace((unsigned char)*name)) out[used++] = (char)tolower((unsigned char)*name);
  }
  out[used] = 0;
}
