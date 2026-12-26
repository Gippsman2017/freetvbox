#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "search_everywhere.h"
#include "spoken_guess.h"
#include "title_search.h"

#define KEY_LIMIT VOICE_INTENT_TEXT
#define FUZZY_DROPPED_BELOW SEARCH_WORDS
#define FUZZY_DROPPED_FROM 95
#define SETTINGS_PATH "Settings"
#define KIDS_WORD_START "kid"
#define NOT_GUESSED -1
#define TABLE_SPARE 2
#define HASH_START 2166136261u
#define HASH_STEP 16777619u

struct found {
  struct search_hit hit;
  int64_t start;
  char key[KEY_LIMIT];
};

struct built_in_game {
  const char *name;
  enum ui_place place;
};

struct collection {
  struct found *found;
  int count;
};

struct remembered {
  const char *text;
  short found;
  short guessed;
};

struct scoring {
  const char *query;
  int guessing;
  struct spoken_heard heard;
  struct remembered *table;
  unsigned mask;
};

static const struct built_in_game built_in_games[] = {
  {"Snake", UI_PLACE_SNAKE}, {"Tennis", UI_PLACE_TENNIS}, {"Bricks", UI_PLACE_BRICKS},
  {"Runner", UI_PLACE_RUNNER},
  {"Mini golf", UI_PLACE_GOLF}, {"Racer", UI_PLACE_RACER},
};
static const enum search_group group_order[SEARCH_GROUPS] = {
  SEARCH_GROUP_MENU, SEARCH_GROUP_LIVE, SEARCH_GROUP_GUIDE, SEARCH_GROUP_RECORDINGS,
  SEARCH_GROUP_SCHEDULED, SEARCH_GROUP_GAMES, SEARCH_GROUP_SETTINGS,
};
static const int group_caps[SEARCH_GROUPS] = {
  [SEARCH_GROUP_MENU] = 1, [SEARCH_GROUP_LIVE] = 4, [SEARCH_GROUP_GUIDE] = 6,
  [SEARCH_GROUP_RECORDINGS] = 4, [SEARCH_GROUP_SCHEDULED] = 3, [SEARCH_GROUP_GAMES] = 4, [SEARCH_GROUP_SETTINGS] = 3,
};

static int typed_score(const char *query, const char *text);
static int spoken_score(const char *query, const char *text);
static int start_scoring(const char *query, const struct search_sources *sources,
  struct scoring *scoring);
static int score_text(struct scoring *scoring, const char *text);
static struct remembered *remembered_for(struct scoring *scoring, const char *text);
static unsigned text_hash(const char *text);
static int guess(const struct spoken_heard *heard, const char *text);
static int place_phrase_count(void);
static void collect(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring);
static int best_score(const struct collection *from);
static int acts_directly(enum search_item item);
static void add_channels(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring);
static void add_programmes(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring);
static void add_recordings(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring);
static void add_scheduled(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring);
static void add_games(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring);
static void add_settings(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring);
static void add_kids(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring);
static int names_kids(const char *query);
static int place_score(enum ui_place place, const char *title, struct scoring *scoring);
static int is_settings_page(const struct search_sources *sources, enum ui_place place);
static struct found *add(struct collection *into, enum search_group group, enum search_item item,
  int index, int score);
static struct found *found_key(struct collection *from, enum search_group first,
  enum search_group last, const char *key);
static void drop_fuzzy_beside_exact(struct collection *from);
static int copy_in_group_order(struct collection *from, struct search_hit *hits, int limit);
static void rank_groups(const struct collection *from, enum search_group *ranked);
static int best_in_group(const struct collection *from, enum search_group group);
static int by_score(const void *left, const void *right);
static int compact_length(const char *text);

int search_score(const char *query, const char *text) {
  if (!query || !text) return 0;
  const int typed = typed_score(query, text);
  const int spoken = spoken_score(query, text);
  return typed > spoken ? typed : spoken;
}

int search_everywhere(const char *query, const struct search_sources *sources,
  struct search_hit *hits, int limit) {
  struct scoring scoring;
  const int room = start_scoring(query, sources, &scoring);
  struct collection collection = {calloc((size_t)room + 1, sizeof (struct found)), 0};
  if (!collection.found || !scoring.table) {
    free(collection.found);
    free(scoring.table);
    return 0;
  }
  collect(sources, &collection, &scoring);
  if (sources->spoken && best_score(&collection) < SEARCH_WORDS) {
    collection.count = 0;
    scoring.guessing = 1;
    collect(sources, &collection, &scoring);
  }
  drop_fuzzy_beside_exact(&collection);
  const int kept = copy_in_group_order(&collection, hits, limit);
  free(collection.found);
  free(scoring.table);
  return kept;
}

int search_clear_winner(const struct search_hit *hits, int count) {
  int winner = -1;
  for (int i = 0; i < count; i++) {
    if (winner < 0 || hits[i].score > hits[winner].score) winner = i;
  }
  if (winner < 0 || hits[winner].score < SEARCH_WORDS || !acts_directly(hits[winner].item)) {
    return -1;
  }
  for (int i = 0; i < count; i++) {
    if (i != winner && hits[i].score > hits[winner].score - SEARCH_WINNER_LEAD) return -1;
  }
  return winner;
}

static int typed_score(const char *query, const char *text) {
  const int score = title_search_score(query, text);
  if (score == TITLE_SEARCH_STARTS) return SEARCH_STARTS;
  if (score == TITLE_SEARCH_PHRASE) return SEARCH_PHRASE;
  return score == TITLE_SEARCH_WORDS ? SEARCH_WORDS : 0;
}

static int spoken_score(const char *query, const char *text) {
  char wanted[KEY_LIMIT];
  char key[KEY_LIMIT];
  voice_intent_title_key(query, wanted, sizeof wanted);
  voice_intent_title_key(text, key, sizeof key);
  if (!wanted[0] || !key[0]) return 0;
  if (!strcmp(wanted, key)) return SEARCH_EXACT;
  if (compact_length(wanted) < SEARCH_FUZZY_SHORTEST) return 0;
  const int score = voice_intent_score(wanted, key);
  return score >= VOICE_SCORE_SEARCH ? score : 0;
}

static int start_scoring(const char *query, const struct search_sources *sources,
  struct scoring *scoring) {
  const struct voice_catalogue *catalogue = sources->catalogue;
  const int room = catalogue->channel_count + catalogue->programme_count +
    catalogue->recording_count + sources->scheduled_count + sources->game_count +
    (int)(sizeof built_in_games / sizeof *built_in_games) + UI_PLACE_COUNT;
  const unsigned texts = (unsigned)(room + place_phrase_count()) * TABLE_SPARE;
  unsigned slots = 1;
  while (slots < texts) slots <<= 1;
  scoring->query = query;
  scoring->guessing = 0;
  scoring->table = calloc(slots, sizeof *scoring->table);
  scoring->mask = slots - 1;
  if (sources->spoken) spoken_guess_prepare(query ? query : "", &scoring->heard);
  return room;
}

static int score_text(struct scoring *scoring, const char *text) {
  if (!text) return 0;
  struct remembered *entry = remembered_for(scoring, text);
  if (!scoring->guessing) return entry->found;
  if (entry->found >= SEARCH_WORDS) return entry->found;
  if (entry->guessed == NOT_GUESSED) entry->guessed = (short)guess(&scoring->heard, text);
  return entry->guessed;
}

static struct remembered *remembered_for(struct scoring *scoring, const char *text) {
  unsigned at = text_hash(text) & scoring->mask;
  while (scoring->table[at].text && strcmp(scoring->table[at].text, text)) {
    at = (at + 1) & scoring->mask;
  }
  struct remembered *entry = &scoring->table[at];
  if (entry->text) return entry;
  *entry = (struct remembered){text, (short)search_score(scoring->query, text), NOT_GUESSED};
  return entry;
}

static unsigned text_hash(const char *text) {
  unsigned hash = HASH_START;
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    hash = (hash ^ *at) * HASH_STEP;
  }
  return hash;
}

static int guess(const struct spoken_heard *heard, const char *text) {
  const int matched = spoken_guess_match(heard, text);
  if (!matched) return 0;
  const int guessed = matched - SEARCH_GUESS_DISCOUNT;
  return guessed < SEARCH_GUESS_MOST ? guessed : SEARCH_GUESS_MOST;
}

static int place_phrase_count(void) {
  enum ui_place place;
  int count = 0;
  while (voice_intent_place_phrase(count, &place)) count++;
  return count;
}

static void collect(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring) {
  const struct voice_catalogue *catalogue = sources->catalogue;
  if (!sources->games_only) {
    add_channels(catalogue, into, scoring);
    add_programmes(catalogue, into, scoring);
    add_recordings(catalogue, into, scoring);
    add_scheduled(sources, into, scoring);
  }
  add_games(sources, into, scoring);
  if (sources->games_only || !sources->place_titles) return;
  add_kids(sources, into, scoring);
  add_settings(sources, into, scoring);
}

static int best_score(const struct collection *from) {
  int best = 0;
  for (int i = 0; i < from->count; i++) {
    if (from->found[i].hit.score > best) best = from->found[i].hit.score;
  }
  return best;
}

static int acts_directly(enum search_item item) {
  return item == SEARCH_GAME_FILE || item == SEARCH_BUILT_IN_GAME || item == SEARCH_SETTING ||
    item == SEARCH_MENU;
}

static void add_channels(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring) {
  for (int i = 0; i < catalogue->channel_count; i++) {
    const int score = score_text(scoring, catalogue->channels[i].name);
    if (score) add(into, SEARCH_GROUP_LIVE, SEARCH_CHANNEL, i, score);
  }
}

static void add_programmes(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring) {
  for (int i = 0; i < catalogue->programme_count; i++) {
    const struct voice_programme *programme = &catalogue->programmes[i];
    if (programme->stop <= catalogue->now) continue;
    const int score = score_text(scoring, programme->title);
    if (!score) continue;
    char key[KEY_LIMIT];
    voice_intent_title_key(programme->title, key, sizeof key);
    struct found *known = found_key(into, SEARCH_GROUP_LIVE, SEARCH_GROUP_GUIDE, key);
    const int on_now = programme->start <= catalogue->now;
    if (known && programme->start < known->start) {
      known->hit.index = i;
      known->hit.group = on_now ? SEARCH_GROUP_LIVE : SEARCH_GROUP_GUIDE;
      known->start = programme->start;
    }
    if (known) continue;
    struct found *entry = add(into, on_now ? SEARCH_GROUP_LIVE : SEARCH_GROUP_GUIDE,
      SEARCH_PROGRAMME, i, score);
    entry->start = programme->start;
    snprintf(entry->key, sizeof entry->key, "%s", key);
  }
}

static void add_recordings(const struct voice_catalogue *catalogue, struct collection *into,
  struct scoring *scoring) {
  for (int i = 0; i < catalogue->recording_count; i++) {
    const int score = score_text(scoring, catalogue->recordings[i]);
    if (!score) continue;
    char key[KEY_LIMIT];
    voice_intent_title_key(catalogue->recordings[i], key, sizeof key);
    struct found *known = found_key(into, SEARCH_GROUP_RECORDINGS, SEARCH_GROUP_RECORDINGS, key);
    if (known) {
      known->hit.count++;
      known->hit.item = SEARCH_RECORDING_FOLDER;
      continue;
    }
    struct found *entry = add(into, SEARCH_GROUP_RECORDINGS, SEARCH_RECORDING, i, score);
    snprintf(entry->key, sizeof entry->key, "%s", key);
  }
}

static void add_scheduled(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring) {
  for (int i = 0; i < sources->scheduled_count; i++) {
    const int score = score_text(scoring, sources->scheduled[i].title);
    if (!score) continue;
    add(into, SEARCH_GROUP_SCHEDULED, SEARCH_SCHEDULED, i, score)->start =
      sources->scheduled[i].start;
  }
}

static void add_games(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring) {
  for (int i = 0; i < sources->game_count; i++) {
    const int score = score_text(scoring, sources->games[i]);
    if (score) add(into, SEARCH_GROUP_GAMES, SEARCH_GAME_FILE, i, score);
  }
  for (size_t i = 0; i < sizeof built_in_games / sizeof *built_in_games; i++) {
    const int score = score_text(scoring, built_in_games[i].name);
    if (score) add(into, SEARCH_GROUP_GAMES, SEARCH_BUILT_IN_GAME, built_in_games[i].place, score);
  }
}

static void add_settings(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring) {
  if (!sources->place_paths) return;
  for (int place = UI_PLACE_NONE + 1; place < UI_PLACE_COUNT; place++) {
    if (!is_settings_page(sources, (enum ui_place)place)) continue;
    const int score = place_score((enum ui_place)place, sources->place_titles[place], scoring);
    if (score) add(into, SEARCH_GROUP_SETTINGS, SEARCH_SETTING, place, score);
  }
}

static void add_kids(const struct search_sources *sources, struct collection *into,
  struct scoring *scoring) {
  const char *title = sources->place_titles[UI_PLACE_KIDS];
  if (!title || !names_kids(scoring->query)) return;
  const int score = place_score(UI_PLACE_KIDS, title, scoring);
  if (score) add(into, SEARCH_GROUP_MENU, SEARCH_MENU, UI_PLACE_KIDS, score);
}

static int names_kids(const char *query) {
  int in_word = 0;
  for (const char *at = query ? query : ""; *at; at++) {
    if (!in_word && !strncasecmp(at, KIDS_WORD_START, strlen(KIDS_WORD_START))) return 1;
    in_word = isalnum((unsigned char)*at) != 0;
  }
  return 0;
}

static int place_score(enum ui_place place, const char *title, struct scoring *scoring) {
  int best = score_text(scoring, title);
  enum ui_place phrase_place;
  const char *phrase;
  for (int i = 0; (phrase = voice_intent_place_phrase(i, &phrase_place)); i++) {
    if (phrase_place != place) continue;
    const int score = score_text(scoring, phrase);
    if (score > best) best = score;
  }
  return best;
}

static int is_settings_page(const struct search_sources *sources, enum ui_place place) {
  const char *title = sources->place_titles[place];
  const char *path = sources->place_paths[place];
  if (!title || !title[0] || !path) return 0;
  if (place == UI_PLACE_SETTINGS) return 1;
  return !strncmp(path, SETTINGS_PATH, strlen(SETTINGS_PATH));
}

static struct found *add(struct collection *into, enum search_group group, enum search_item item,
  int index, int score) {
  struct found *entry = &into->found[into->count++];
  entry->hit = (struct search_hit){group, item, index, score, 1};
  return entry;
}

static struct found *found_key(struct collection *from, enum search_group first,
  enum search_group last, const char *key) {
  for (int i = 0; i < from->count; i++) {
    const struct found *entry = &from->found[i];
    if (entry->hit.group < first || entry->hit.group > last || !entry->key[0]) continue;
    if (!strcmp(entry->key, key)) return &from->found[i];
  }
  return NULL;
}

static void drop_fuzzy_beside_exact(struct collection *from) {
  if (best_score(from) < FUZZY_DROPPED_FROM) return;
  int kept = 0;
  for (int i = 0; i < from->count; i++) {
    if (from->found[i].hit.score >= FUZZY_DROPPED_BELOW) from->found[kept++] = from->found[i];
  }
  from->count = kept;
}

static int copy_in_group_order(struct collection *from, struct search_hit *hits, int limit) {
  qsort(from->found, (size_t)from->count, sizeof *from->found, by_score);
  enum search_group ranked[SEARCH_GROUPS];
  rank_groups(from, ranked);
  int used = 0;
  for (int g = 0; g < SEARCH_GROUPS; g++) {
    int in_group = 0;
    for (int i = 0; i < from->count && used < limit && in_group < group_caps[ranked[g]]; i++) {
      if (from->found[i].hit.group != ranked[g]) continue;
      hits[used++] = from->found[i].hit;
      in_group++;
    }
  }
  return used;
}

static void rank_groups(const struct collection *from, enum search_group *ranked) {
  for (int i = 0; i < SEARCH_GROUPS; i++) ranked[i] = group_order[i];
  for (int i = 1; i < SEARCH_GROUPS; i++) {
    const enum search_group moving = ranked[i];
    const int moving_best = best_in_group(from, moving);
    int j = i - 1;
    while (j >= 0 && best_in_group(from, ranked[j]) < moving_best) {
      ranked[j + 1] = ranked[j];
      j--;
    }
    ranked[j + 1] = moving;
  }
}

static int best_in_group(const struct collection *from, enum search_group group) {
  int best = 0;
  for (int i = 0; i < from->count; i++) {
    if (from->found[i].hit.group == group && from->found[i].hit.score > best) {
      best = from->found[i].hit.score;
    }
  }
  return best;
}

static int by_score(const void *left, const void *right) {
  const struct found *a = left;
  const struct found *b = right;
  if (a->hit.score != b->hit.score) return b->hit.score - a->hit.score;
  if (a->start != b->start) return a->start < b->start ? -1 : 1;
  if (a->hit.item != b->hit.item) return (int)a->hit.item - (int)b->hit.item;
  return a->hit.index - b->hit.index;
}

static int compact_length(const char *text) {
  int length = 0;
  for (const char *at = text; *at; at++) length += *at != ' ';
  return length;
}
