#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "own_stream_rules.h"
#include "ui_kids_rules.h"

#define FRIDAY 5
#define SATURDAY 6
#define FIRST_WEEKDAYS (19 * 60 + 30)
#define FIRST_WEEKENDS (20 * 60 + 30)
#define FIRST_MORNING (6 * 60)
#define NOTHING_LEFT -1

struct leave_sequence {
  enum ui_key keys[UI_KIDS_SEQUENCE_LIMIT];
  int count;
};

static const struct leave_sequence leave_sequences[UI_KIDS_SEQUENCE_COUNT] = {
  [UI_KIDS_MENU_THREE_TIMES] = {{UI_KEY_MENU, UI_KEY_MENU, UI_KEY_MENU}, 3},
  [UI_KIDS_MENU_TEXT] = {{UI_KEY_MENU, UI_KEY_TEXT, UI_KEY_MENU, UI_KEY_TEXT}, 4},
  [UI_KIDS_MENU_TEXT_INFO] = {{UI_KEY_MENU, UI_KEY_TEXT, UI_KEY_INFO, UI_KEY_MENU, UI_KEY_TEXT,
    UI_KEY_INFO}, 6},
  [UI_KIDS_ARROWS] = {{UI_KEY_UP, UI_KEY_UP, UI_KEY_DOWN, UI_KEY_DOWN, UI_KEY_LEFT, UI_KEY_RIGHT,
    UI_KEY_LEFT, UI_KEY_RIGHT}, 8},
};

const char *const ui_kids_built_in_games[UI_KIDS_BUILT_IN_GAMES] = {
  "snake", "tennis", "bricks", "runner", "golf", "racer",
};

static int watched_before(const struct ui_recording *a, const struct ui_recording *b);
static int comes_before(const struct ui_recording *a, const struct ui_recording *b);
static int time_within(int minute, int earliest, int latest);
static const char *word_in(const char *text, const char *word);
static int find_channel(const struct ui_kids_rules *rules, const char *uuid);
static int find_series(const struct ui_kids_rules *rules, const char *title);
static int find_game(const struct ui_kids_rules *rules, const char *game);
static void remove_entry(void *entries, int *count, int at, size_t size);
static int bedtime_now(const struct ui_kids_bedtime *bedtime, int64_t clock);
static int bedtime_of_day(const struct ui_kids_bedtime *bedtime, int weekday);
static int64_t next_bedtime(const struct ui_kids_bedtime *bedtime, int64_t clock);
static int64_t next_morning(const struct ui_kids_bedtime *bedtime, int64_t clock);
static int64_t local_moment(struct tm day, int minute);
static int finishing(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  const struct ui_kids_moment *moment);
static struct ui_kids_state open_state(const struct ui_kids_moment *moment, int64_t seconds_left);
static struct ui_kids_state closed_state(struct ui_kids_session *session,
  const struct ui_kids_rules *rules, const struct ui_kids_moment *moment,
  enum ui_kids_phase phase);
static enum ui_rating_limit limit_of(const struct ui_kids_rules *rules,
  const struct ui_parental *parental);
static int opens_pin(struct ui_kids_presses *presses, enum ui_kids_where where, enum ui_key key,
  int64_t now_ms);
static int finishes(struct ui_kids_progress *progress, enum ui_kids_sequence wanted,
  enum ui_key key, int64_t now_ms);
static enum ui_kids_key pin_key(enum ui_key key);
static enum ui_kids_key sheet_key(enum ui_key key);
static enum ui_kids_key play_key(enum ui_kids_where where, enum ui_key key);
static int leaves_open_menu(enum ui_key key);
static int allowed_in_menu(enum ui_key key);
static int allowed_while_watching(enum ui_key key, int live);
static int allowed_in_game(enum ui_key key);
static int leads_to_menu(enum ui_key key, enum ui_kids_where where);
static int is_digit(enum ui_key key);
static int is_arrow_or_ok(enum ui_key key);
static int is_channel_step(enum ui_key key);

void ui_kids_start_choices(struct ui_kids_rules *rules, const struct ui_channel *channels,
  int channel_count, const struct ui_pin_hours *hours) {
  memset(rules, 0, sizeof *rules);
  rules->opens = UI_KIDS_FIRST_OPENS;
  rules->stop = UI_KIDS_FIRST_STOP;
  rules->leave = UI_KIDS_FIRST_LEAVE;
  rules->limit_from = UI_KIDS_FIRST_LIMIT_FROM;
  rules->phone = UI_KIDS_FIRST_PHONE;
  rules->sharing = UI_KIDS_FIRST_SHARING;
  rules->buttons = UI_KIDS_FIRST_BUTTONS;
  rules->limit = UI_LIMIT_G;
  rules->bedtime = (struct ui_kids_bedtime){0, FIRST_WEEKDAYS, FIRST_WEEKENDS, FIRST_MORNING};
  if (hours) ui_kids_copy_hours(&rules->bedtime, hours);
  ui_kids_find_channels(rules, channels, channel_count);
  ui_kids_find_games(rules);
}

int ui_kids_childrens_channel(const struct ui_channel *channel) {
  if (channel->radio || channel->blocked || channel->hidden) return 0;
  return word_in(channel->name, "Kids") || word_in(channel->name, "Nickelodeon") ||
    word_in(channel->name, "Nick Jr");
}

void ui_kids_find_channels(struct ui_kids_rules *found, const struct ui_channel *channels,
  int count) {
  found->channel_count = 0;
  for (int i = 0; i < count; i++) {
    if (ui_kids_childrens_channel(&channels[i])) ui_kids_choose_channel(found, channels[i].uuid, 1);
  }
  found->own_channels = 0;
}

void ui_kids_find_series(struct ui_kids_rules *found, const struct ui_kids_rules *channels,
  const struct ui_recording *recordings, int count) {
  found->series_count = 0;
  for (int i = 0; i < count; i++) {
    const struct ui_recording *recording = &recordings[i];
    const enum ui_rating rating = ui_rating_checked(recording->rating);
    const int childrens = recording->childrens ||
      ui_kids_channel_chosen(channels, recording->channel_uuid);
    if (!childrens || recording->blocked || rating == UI_RATING_NONE) continue;
    if (rating <= UI_RATING_G) ui_kids_choose_series(found, recording->title, 1);
  }
  found->own_series = 0;
}

void ui_kids_find_games(struct ui_kids_rules *found) {
  found->game_count = 0;
  for (int i = 0; i < UI_KIDS_BUILT_IN_GAMES; i++) {
    ui_kids_choose_game(found, ui_kids_built_in_games[i], 1);
  }
  found->own_games = 0;
}

void ui_kids_use_found(struct ui_kids_rules *rules, const struct ui_kids_rules *found) {
  if (!rules->own_channels) {
    rules->channel_count = found->channel_count;
    memcpy(rules->channels, found->channels, sizeof rules->channels);
  }
  if (!rules->own_series) {
    rules->series_count = found->series_count;
    memcpy(rules->series, found->series, sizeof rules->series);
  }
  if (!rules->own_games) {
    rules->game_count = found->game_count;
    memcpy(rules->games, found->games, sizeof rules->games);
  }
}

void ui_kids_settle(struct ui_kids_rules *rules) {
  if (rules->locked) {
    rules->own_channels = rules->own_series = rules->own_games = 1;
    return;
  }
  rules->bedtime.on = 0;
  if (rules->opens == UI_KIDS_AT_POWER_ON) rules->opens = UI_KIDS_FROM_MENU;
}

void ui_kids_keep_open_rules(struct ui_kids_rules *rules) {
  rules->locked = 0;
  rules->bedtime.on = 0;
  rules->phone = UI_KIDS_PHONE_LIMITS;
  rules->sharing = UI_KIDS_SHARING_LEFT;
}

int ui_kids_bedtime_valid(const struct ui_kids_bedtime *bedtime) {
  return time_within(bedtime->weekdays, UI_KIDS_BEDTIME_EARLIEST, UI_KIDS_BEDTIME_LATEST) &&
    time_within(bedtime->weekends, UI_KIDS_BEDTIME_EARLIEST, UI_KIDS_BEDTIME_LATEST) &&
    time_within(bedtime->morning, UI_KIDS_MORNING_EARLIEST, UI_KIDS_MORNING_LATEST);
}

int ui_kids_choose_channel(struct ui_kids_rules *rules, const char *uuid, int chosen) {
  const int at = find_channel(rules, uuid);
  if (at >= 0 && !chosen) {
    rules->own_channels = 1;
    remove_entry(rules->channels, &rules->channel_count, at, sizeof rules->channels[0]);
  }
  if (at >= 0 || !chosen) return 0;
  if (!uuid[0] || own_stream_is_id(uuid)) return 1;
  if (rules->channel_count == UI_KIDS_CHANNEL_LIMIT) return 1;
  snprintf(rules->channels[rules->channel_count++], sizeof rules->channels[0], "%s", uuid);
  rules->own_channels = 1;
  return 0;
}

int ui_kids_choose_series(struct ui_kids_rules *rules, const char *title, int chosen) {
  const int at = find_series(rules, title);
  if (at >= 0 && !chosen) {
    rules->own_series = 1;
    remove_entry(rules->series, &rules->series_count, at, sizeof rules->series[0]);
  }
  if (at >= 0 || !chosen) return 0;
  if (!title[0] || rules->series_count == UI_KIDS_SERIES_LIMIT) return 1;
  snprintf(rules->series[rules->series_count++], sizeof rules->series[0], "%s", title);
  rules->own_series = 1;
  return 0;
}

int ui_kids_choose_game(struct ui_kids_rules *rules, const char *game, int chosen) {
  const int at = find_game(rules, game);
  if (at >= 0 && !chosen) {
    rules->own_games = 1;
    remove_entry(rules->games, &rules->game_count, at, sizeof rules->games[0]);
  }
  if (at >= 0 || !chosen) return 0;
  if (!game[0] || rules->game_count == UI_KIDS_GAME_LIMIT) return 1;
  snprintf(rules->games[rules->game_count++], sizeof rules->games[0], "%s", game);
  rules->own_games = 1;
  return 0;
}

int ui_kids_channel_chosen(const struct ui_kids_rules *rules, const char *uuid) {
  return !own_stream_is_id(uuid) && find_channel(rules, uuid) >= 0;
}

int ui_kids_series_chosen(const struct ui_kids_rules *rules, const char *title) {
  return find_series(rules, title) >= 0;
}

int ui_kids_game_chosen(const struct ui_kids_rules *rules, const char *game) {
  return find_game(rules, game) >= 0;
}

void ui_kids_session_start(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  int was_open) {
  memset(session, 0, sizeof *session);
  if (!rules->locked) return;
  session->open = rules->opens == UI_KIDS_AT_POWER_ON ||
    (rules->opens == UI_KIDS_FROM_MENU && was_open);
}

void ui_kids_session_standby(struct ui_kids_session *session, const struct ui_kids_rules *rules) {
  if (!rules->locked) ui_kids_session_leave(session);
  else if (rules->opens == UI_KIDS_AT_POWER_ON && !session->open) ui_kids_session_open(session);
}

void ui_kids_session_open(struct ui_kids_session *session) {
  memset(session, 0, sizeof *session);
  session->open = 1;
}

void ui_kids_session_leave(struct ui_kids_session *session) {
  memset(session, 0, sizeof *session);
}

int ui_kids_session_add_time(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  const struct ui_kids_moment *moment, int minutes) {
  if (minutes != 15 && minutes != 30 && minutes != 60) return 1;
  if (!session->open || !rules->locked || !rules->bedtime.on) return 1;
  int64_t from = moment->monotonic;
  if (moment->clock_known && !bedtime_now(&rules->bedtime, moment->clock)) {
    from += next_bedtime(&rules->bedtime, moment->clock) - moment->clock;
  }
  if (session->extra_until > from) from = session->extra_until;
  session->extra_until = from + (int64_t)minutes * 60;
  session->finish_until = 0;
  return 0;
}

void ui_kids_session_note_key(struct ui_kids_session *session, int64_t monotonic) {
  if (session->closed_since) session->closed_since = monotonic;
}

struct ui_kids_state ui_kids_step(struct ui_kids_session *session,
  const struct ui_kids_rules *rules, int enabled, const struct ui_kids_moment *moment) {
  struct ui_kids_state state = {.phase = UI_KIDS_FULL_MENU, .seconds_left = NOTHING_LEFT};
  const int closes = enabled && session->open && rules->locked && rules->bedtime.on;
  const int extra = session->extra_until > moment->monotonic;
  if (!enabled || !session->open) session->finish_until = 0;
  else if (!closes) state = open_state(moment, NOTHING_LEFT);
  else if (extra) state = open_state(moment, session->extra_until - moment->monotonic);
  else if (!moment->clock_known) state = closed_state(session, rules, moment, UI_KIDS_NO_CLOCK);
  else if (!bedtime_now(&rules->bedtime, moment->clock)) {
    session->finish_until = 0;
    state = open_state(moment, next_bedtime(&rules->bedtime, moment->clock) - moment->clock);
  }
  else if (finishing(session, rules, moment)) {
    state = open_state(moment, session->finish_until - moment->monotonic);
    state.finishing = 1;
  }
  else state = closed_state(session, rules, moment, UI_KIDS_BEDTIME);
  if (!extra) session->extra_until = 0;
  if (state.phase != UI_KIDS_BEDTIME) session->closed_since = 0;
  session->phase = state.phase;
  state.locked = rules->locked;
  return state;
}

int ui_kids_controls(enum ui_kids_phase phase) {
  return phase != UI_KIDS_FULL_MENU;
}

int ui_kids_standby_due(const struct ui_kids_session *session, int64_t monotonic) {
  return session->closed_since && monotonic - session->closed_since >= UI_KIDS_STANDBY_SECONDS;
}

int ui_kids_leave_needs_pin(const struct ui_kids_rules *rules, const struct ui_pin_hours *hours,
  int minute_of_day) {
  if (!rules->locked) return 0;
  if (rules->leave == UI_KIDS_LEAVE_WITH_PIN) return 1;
  return ui_pin_needed_at(hours, minute_of_day);
}

enum ui_kids_refusal ui_kids_channel_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *uuid, struct ui_watch_subject subject) {
  if (!ui_kids_channel_chosen(rules, uuid)) return UI_KIDS_NOT_CHOSEN;
  if (subject.blocked) return UI_KIDS_BLOCKED;
  if (subject.radio) return UI_KIDS_ALLOWED;
  if (subject.rating == UI_RATING_NONE) {
    return parental->unrated_needs_pin ? UI_KIDS_UNRATED : UI_KIDS_ALLOWED;
  }
  return subject.rating > ui_rating_limit_highest(limit_of(rules, parental))
    ? UI_KIDS_ABOVE_LIMIT : UI_KIDS_ALLOWED;
}

enum ui_kids_refusal ui_kids_live_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *uuid, struct ui_watch_subject subject,
  int programme_known) {
  const enum ui_kids_refusal refusal = ui_kids_channel_refusal(rules, parental, uuid, subject);
  const int unknown = !subject.radio && !programme_known;
  return refusal == UI_KIDS_ALLOWED && unknown ? UI_KIDS_UNRATED : refusal;
}

int ui_kids_programme_rating(const struct ui_guide_event *events, int count, int64_t now,
  enum ui_rating *rating) {
  const struct ui_guide_event *before = NULL;
  const struct ui_guide_event *after = NULL;
  *rating = UI_RATING_NONE;
  for (int i = 0; i < count; i++) {
    const struct ui_guide_event *event = &events[i];
    if (event->start <= now && event->stop > now) {
      *rating = ui_rating_checked(event->rating);
      return 1;
    }
    if (event->stop <= now && (!before || event->stop > before->stop)) before = event;
    if (event->start > now && (!after || event->start < after->start)) after = event;
  }
  if (!before || !after || after->start - before->stop > UI_KIDS_GUIDE_GAP_SECONDS) return 0;
  const enum ui_rating ended = ui_rating_checked(before->rating);
  const enum ui_rating next = ui_rating_checked(after->rating);
  *rating = ended > next ? ended : next;
  return 1;
}

enum ui_kids_refusal ui_kids_recording_refusal(const struct ui_kids_rules *rules,
  const struct ui_parental *parental, const char *title, struct ui_watch_subject subject) {
  if (!ui_kids_series_chosen(rules, title)) return UI_KIDS_NOT_CHOSEN;
  if (subject.blocked) return UI_KIDS_BLOCKED;
  if (subject.radio) return UI_KIDS_ALLOWED;
  if (subject.rating == UI_RATING_NONE) {
    return !rules->locked && parental->unrated_needs_pin ? UI_KIDS_UNRATED : UI_KIDS_ALLOWED;
  }
  return subject.rating > ui_rating_limit_highest(limit_of(rules, parental))
    ? UI_KIDS_ABOVE_LIMIT : UI_KIDS_ALLOWED;
}

enum ui_kids_refusal ui_kids_game_refusal(const struct ui_kids_rules *rules, const char *game) {
  return ui_kids_game_chosen(rules, game) ? UI_KIDS_ALLOWED : UI_KIDS_NOT_CHOSEN;
}

enum ui_kids_refusal ui_kids_phone_refusal(const struct ui_kids_rules *rules,
  enum ui_kids_phase phase, int chosen) {
  if (rules->phone == UI_KIDS_PHONE_LIMITS || phase == UI_KIDS_FULL_MENU) return UI_KIDS_ALLOWED;
  if (phase != UI_KIDS_OPEN) return UI_KIDS_CLOSED;
  return chosen ? UI_KIDS_ALLOWED : UI_KIDS_NOT_CHOSEN;
}

void ui_kids_door_sleep(struct ui_kids_door *door) {
  *door = (struct ui_kids_door){.asleep = 1, .owed = UI_KIDS_NO_ENTRANCE};
}

void ui_kids_door_wake(struct ui_kids_door *door) {
  *door = (struct ui_kids_door){.asleep = 0, .owed = UI_KIDS_SHORT_INTRO};
}

enum ui_kids_entrance ui_kids_door_step(struct ui_kids_door *door, enum ui_kids_phase before,
  enum ui_kids_phase now) {
  if (before == UI_KIDS_FULL_MENU && now != UI_KIDS_FULL_MENU) door->owed = UI_KIDS_WHOLE_INTRO;
  if (now == UI_KIDS_FULL_MENU || now == UI_KIDS_BEDTIME) door->owed = UI_KIDS_NO_ENTRANCE;
  if (now != UI_KIDS_OPEN || door->asleep) return UI_KIDS_NO_ENTRANCE;
  const enum ui_kids_entrance due = door->owed;
  door->owed = UI_KIDS_NO_ENTRANCE;
  return due;
}

void ui_kids_presses_forget(struct ui_kids_presses *presses) {
  presses->chosen.count = 0;
  presses->arrows.count = 0;
}

enum ui_kids_key ui_kids_key_action(struct ui_kids_presses *presses, enum ui_kids_phase phase,
  enum ui_kids_where where, enum ui_key key, int64_t now_ms) {
  if (where == UI_KIDS_AT_PIN) {
    ui_kids_presses_forget(presses);
    return pin_key(key);
  }
  if (where == UI_KIDS_AT_SHEET) {
    ui_kids_presses_forget(presses);
    return sheet_key(key);
  }
  if (opens_pin(presses, where, key, now_ms)) return UI_KIDS_KEY_ASKS_PIN;
  if (phase != UI_KIDS_OPEN) return UI_KIDS_KEY_IGNORED;
  return play_key(where, key);
}

void ui_kids_exit_note(struct ui_kids_exit *leaving, enum ui_kids_where where, uint32_t now_ms) {
  if (where != UI_KIDS_IN_MENU) {
    leaving->away = 1;
    return;
  }
  if (!leaving->away) return;
  leaving->away = 0;
  leaving->returned = 1;
  leaving->returned_ms = now_ms;
}

void ui_kids_exit_returned(struct ui_kids_exit *leaving, enum ui_key key, uint32_t now_ms) {
  *leaving = (struct ui_kids_exit){.returned = 1, .returned_ms = now_ms, .key = key,
    .key_ms = now_ms, .repeated = leaving->repeated};
}

enum ui_kids_key ui_kids_open_key_action(struct ui_kids_exit *leaving, enum ui_kids_where where,
  enum ui_key key, uint32_t now_ms) {
  ui_kids_exit_note(leaving, where, now_ms);
  if (leaving->returned && now_ms - leaving->returned_ms >= UI_KIDS_RETURN_MS) {
    leaving->returned = 0;
  }
  const int same_key = key == leaving->key && now_ms - leaving->key_ms < UI_KIDS_HELD_GAP_MS;
  const int held = leaving->repeated || same_key;
  leaving->key = key;
  leaving->key_ms = now_ms;
  if (where == UI_KIDS_AT_PIN) return pin_key(key);
  if (where == UI_KIDS_AT_SHEET) return sheet_key(key);
  if (where != UI_KIDS_IN_MENU || !leaves_open_menu(key)) return play_key(where, key);
  return held || leaving->returned ? UI_KIDS_KEY_IGNORED : UI_KIDS_KEY_LEAVES;
}

int ui_kids_pick_episode(const struct ui_recording *recordings, int count, const char *title,
  ui_kids_episode_fn allowed) {
  int started = -1;
  int unwatched = -1;
  int longest_ago = -1;
  for (int i = 0; i < count; i++) {
    const struct ui_recording *episode = &recordings[i];
    const int whole = !episode->recording_now && episode->duration_seconds > 0;
    if (!whole || strcasecmp(episode->title, title) || !allowed(episode)) continue;
    if (episode->watched) {
      if (longest_ago < 0 || watched_before(episode, &recordings[longest_ago])) longest_ago = i;
      continue;
    }
    const int newer = started < 0 || episode->played_at > recordings[started].played_at;
    if (episode->position_seconds > 0 && newer) started = i;
    if (unwatched < 0 || comes_before(episode, &recordings[unwatched])) unwatched = i;
  }
  if (started >= 0) return started;
  return unwatched >= 0 ? unwatched : longest_ago;
}

static int watched_before(const struct ui_recording *a, const struct ui_recording *b) {
  if (a->played_at != b->played_at) return a->played_at < b->played_at;
  return comes_before(a, b);
}

static int comes_before(const struct ui_recording *a, const struct ui_recording *b) {
  const int numbered = a->season > 0 && a->episode > 0 && b->season > 0 && b->episode > 0;
  if (numbered && a->season != b->season) return a->season < b->season;
  if (numbered && a->episode != b->episode) return a->episode < b->episode;
  return a->start_time < b->start_time;
}

void ui_kids_copy_hours(struct ui_kids_bedtime *bedtime, const struct ui_pin_hours *hours) {
  if (!hours->limited) return;
  if (time_within(hours->until, UI_KIDS_BEDTIME_EARLIEST, UI_KIDS_BEDTIME_LATEST)) {
    bedtime->weekdays = hours->until;
    bedtime->weekends = hours->until;
  }
  if (time_within(hours->from, UI_KIDS_MORNING_EARLIEST, UI_KIDS_MORNING_LATEST)) {
    bedtime->morning = hours->from;
  }
}

static int time_within(int minute, int earliest, int latest) {
  return minute >= earliest && minute <= latest && minute % UI_KIDS_TIME_STEP == 0;
}

static const char *word_in(const char *text, const char *word) {
  const size_t length = strlen(word);
  for (const char *at = text; *at; at++) {
    const int starts = at == text || !isalnum((unsigned char)at[-1]);
    if (starts && !strncasecmp(at, word, length) && !isalnum((unsigned char)at[length])) return at;
  }
  return NULL;
}

static int find_channel(const struct ui_kids_rules *rules, const char *uuid) {
  for (int i = 0; uuid && uuid[0] && i < rules->channel_count; i++) {
    if (!strcmp(rules->channels[i], uuid)) return i;
  }
  return -1;
}

static int find_series(const struct ui_kids_rules *rules, const char *title) {
  for (int i = 0; title && title[0] && i < rules->series_count; i++) {
    if (!strcasecmp(rules->series[i], title)) return i;
  }
  return -1;
}

static int find_game(const struct ui_kids_rules *rules, const char *game) {
  for (int i = 0; game && game[0] && i < rules->game_count; i++) {
    if (!strcmp(rules->games[i], game)) return i;
  }
  return -1;
}

static void remove_entry(void *entries, int *count, int at, size_t size) {
  char *bytes = entries;
  memmove(bytes + (size_t)at * size, bytes + (size_t)(at + 1) * size,
    (size_t)(*count - at - 1) * size);
  (*count)--;
}

static int bedtime_now(const struct ui_kids_bedtime *bedtime, int64_t clock) {
  const time_t at = (time_t)clock;
  struct tm local;
  if (!localtime_r(&at, &local)) return 1;
  const int minute = local.tm_hour * 60 + local.tm_min;
  return minute < bedtime->morning || minute >= bedtime_of_day(bedtime, local.tm_wday);
}

static int bedtime_of_day(const struct ui_kids_bedtime *bedtime, int weekday) {
  return weekday == FRIDAY || weekday == SATURDAY ? bedtime->weekends : bedtime->weekdays;
}

static int64_t next_bedtime(const struct ui_kids_bedtime *bedtime, int64_t clock) {
  const time_t at = (time_t)clock;
  struct tm local;
  if (!localtime_r(&at, &local)) return clock;
  return local_moment(local, bedtime_of_day(bedtime, local.tm_wday));
}

static int64_t next_morning(const struct ui_kids_bedtime *bedtime, int64_t clock) {
  const time_t at = (time_t)clock;
  struct tm local;
  if (!localtime_r(&at, &local)) return 0;
  if (local.tm_hour * 60 + local.tm_min >= bedtime->morning) local.tm_mday++;
  return local_moment(local, bedtime->morning);
}

static int64_t local_moment(struct tm day, int minute) {
  day.tm_hour = minute / 60;
  day.tm_min = minute % 60;
  day.tm_sec = 0;
  day.tm_isdst = -1;
  return (int64_t)mktime(&day);
}

static int finishing(struct ui_kids_session *session, const struct ui_kids_rules *rules,
  const struct ui_kids_moment *moment) {
  const int left = moment->playing_seconds_left;
  if (rules->stop != UI_KIDS_FINISH_PROGRAMME || left <= 0) return 0;
  if (!session->finish_until && session->phase == UI_KIDS_OPEN) {
    session->finish_until = moment->monotonic +
      (left < UI_KIDS_FINISH_SECONDS ? left : UI_KIDS_FINISH_SECONDS);
  }
  return session->finish_until > moment->monotonic;
}

static struct ui_kids_state open_state(const struct ui_kids_moment *moment, int64_t seconds_left) {
  struct ui_kids_state state = {.phase = UI_KIDS_OPEN, .seconds_left = (int)seconds_left};
  if (seconds_left < 0) return state;
  state.stops_at = moment->clock_known ? moment->clock + seconds_left : 0;
  state.sunset = seconds_left <= UI_KIDS_SUNSET_SECONDS;
  if (seconds_left <= UI_KIDS_FIRST_WARNING_SECONDS) state.warning = UI_KIDS_FIRST_WARNING;
  if (seconds_left <= UI_KIDS_LAST_WARNING_SECONDS) state.warning = UI_KIDS_LAST_WARNING;
  return state;
}

static struct ui_kids_state closed_state(struct ui_kids_session *session,
  const struct ui_kids_rules *rules, const struct ui_kids_moment *moment,
  enum ui_kids_phase phase) {
  session->finish_until = 0;
  if (phase == UI_KIDS_BEDTIME && !session->closed_since) {
    session->closed_since = moment->monotonic;
  }
  return (struct ui_kids_state){
    .phase = phase, .seconds_left = NOTHING_LEFT,
    .opens_at = moment->clock_known ? next_morning(&rules->bedtime, moment->clock) : 0,
  };
}

static enum ui_rating_limit limit_of(const struct ui_kids_rules *rules,
  const struct ui_parental *parental) {
  const enum ui_rating_limit shared = ui_rating_limit_checked((int)parental->limit);
  const enum ui_rating_limit own = rules->limit_from == UI_KIDS_LIMIT_OWN
    ? ui_rating_limit_checked((int)rules->limit) : UI_LIMIT_NONE;
  if (own == UI_LIMIT_NONE) return shared;
  return shared == UI_LIMIT_NONE || own < shared ? own : shared;
}

static int opens_pin(struct ui_kids_presses *presses, enum ui_kids_where where, enum ui_key key,
  int64_t now_ms) {
  if (presses->repeated) return 0;
  if (where != UI_KIDS_IN_MENU) ui_kids_presses_forget(presses);
  if (where != UI_KIDS_IN_MENU && key != UI_KEY_MENU) return 0;
  const int chosen = finishes(&presses->chosen, presses->wanted, key, now_ms);
  const int arrows = finishes(&presses->arrows, UI_KIDS_ARROWS, key, now_ms);
  if (!chosen && !arrows) return 0;
  ui_kids_presses_forget(presses);
  return 1;
}

static int finishes(struct ui_kids_progress *progress, enum ui_kids_sequence wanted,
  enum ui_key key, int64_t now_ms) {
  const struct leave_sequence *sequence = &leave_sequences[wanted];
  if (now_ms - progress->at_ms > UI_KIDS_SEQUENCE_MS) progress->count = 0;
  if (key != sequence->keys[progress->count]) progress->count = 0;
  if (key != sequence->keys[progress->count]) return 0;
  progress->at_ms = now_ms;
  return ++progress->count == sequence->count;
}

static enum ui_kids_key pin_key(enum ui_key key) {
  if (is_digit(key) || is_arrow_or_ok(key)) return UI_KIDS_KEY_ALLOWED;
  if (key == UI_KEY_BACK || key == UI_KEY_CLEAR || key == UI_KEY_RED ||
    key == UI_KEY_NUMBER_MODE) return UI_KIDS_KEY_ALLOWED;
  return key == UI_KEY_EXIT || key == UI_KEY_MENU || key == UI_KEY_STOP
    ? UI_KIDS_KEY_TO_KIDS_MENU : UI_KIDS_KEY_IGNORED;
}

static enum ui_kids_key sheet_key(enum ui_key key) {
  if (is_arrow_or_ok(key) || key == UI_KEY_BACK || key == UI_KEY_TEXT) return UI_KIDS_KEY_ALLOWED;
  return key == UI_KEY_MENU || leads_to_menu(key, UI_KIDS_IN_LIVE_TV)
    ? UI_KIDS_KEY_TO_KIDS_MENU : UI_KIDS_KEY_IGNORED;
}

static enum ui_kids_key play_key(enum ui_kids_where where, enum ui_key key) {
  if (leads_to_menu(key, where)) return UI_KIDS_KEY_TO_KIDS_MENU;
  const int allowed = where == UI_KIDS_IN_MENU ? allowed_in_menu(key)
    : where == UI_KIDS_IN_GAME ? allowed_in_game(key)
    : allowed_while_watching(key, where == UI_KIDS_IN_LIVE_TV);
  return allowed ? UI_KIDS_KEY_ALLOWED : UI_KIDS_KEY_IGNORED;
}

static int leaves_open_menu(enum ui_key key) {
  return key == UI_KEY_BACK || key == UI_KEY_EXIT || key == UI_KEY_MENU;
}

static int allowed_in_menu(enum ui_key key) {
  return is_arrow_or_ok(key) || is_channel_step(key);
}

static int allowed_while_watching(enum ui_key key, int live) {
  if (live && (is_digit(key) || is_channel_step(key))) return 1;
  return key == UI_KEY_OK || key == UI_KEY_LEFT || key == UI_KEY_RIGHT || key == UI_KEY_TEXT ||
    key == UI_KEY_PLAY_PAUSE || key == UI_KEY_REWIND || key == UI_KEY_FAST_FORWARD;
}

static int allowed_in_game(enum ui_key key) {
  return is_arrow_or_ok(key) || is_digit(key) || is_channel_step(key) || key == UI_KEY_BACK ||
    key == UI_KEY_EXIT || key == UI_KEY_PLAY_PAUSE || key == UI_KEY_YELLOW ||
    key == UI_KEY_RED || key == UI_KEY_GREEN || key == UI_KEY_TEXT || key == UI_KEY_REWIND ||
    key == UI_KEY_FAST_FORWARD;
}

static int leads_to_menu(enum ui_key key, enum ui_kids_where where) {
  if (key == UI_KEY_GUIDE || key == UI_KEY_NETFLIX || key == UI_KEY_APPS ||
    (key >= UI_KEY_EXTRA_1 && key <= UI_KEY_EXTRA_8)) return 1;
  if (where == UI_KIDS_IN_MENU) return 0;
  if (key == UI_KEY_MENU || key == UI_KEY_STOP) return 1;
  return where != UI_KIDS_IN_GAME && (key == UI_KEY_BACK || key == UI_KEY_EXIT);
}

static int is_digit(enum ui_key key) {
  return key >= UI_KEY_DIGIT_0 && key <= UI_KEY_DIGIT_9;
}

static int is_arrow_or_ok(enum ui_key key) {
  return key == UI_KEY_UP || key == UI_KEY_DOWN || key == UI_KEY_LEFT || key == UI_KEY_RIGHT ||
    key == UI_KEY_OK;
}

static int is_channel_step(enum ui_key key) {
  return key == UI_KEY_CHANNEL_UP || key == UI_KEY_CHANNEL_DOWN;
}
