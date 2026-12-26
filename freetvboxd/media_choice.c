#include <string.h>
#include <strings.h>
#include "media_choice.h"
#include "ts_tracks.h"

#define ENGLISH "eng"

enum fit { FITS_BEST, FITS_LESS, FITS_LEAST, FITS_NEVER };

struct track_list {
  const struct media_track *tracks;
  int count;
  int wants_marked;
  int default_first;
  enum fit (*fit)(const struct media_track *track, int wants_marked);
};

static int choose(const struct track_list *list, const char *last_language);
static int best_in_language(const struct track_list *list, const char *language);
static int better(const struct track_list *list, int candidate, int current);
static int default_track(const struct track_list *list);
static int leading_track(const struct track_list *list);
static int extra(const struct media_track *track);
static enum fit fit_of(const struct track_list *list, int index);
static enum fit fit_of_sound(const struct media_track *track, int wants_marked);
static enum fit fit_of_subtitles(const struct media_track *track, int wants_marked);
static int titled(const struct media_track *track, const char *word);
static int english(const char *language);

int media_choice_sound(const struct media_facts *facts, const char *last_language,
  int wants_description) {
  const struct track_list list = {facts->audio, facts->audio_count, wants_description != 0,
    1, fit_of_sound};
  return choose(&list, last_language);
}

int media_choice_subtitles(const struct media_facts *facts, const char *last_language,
  int wants_hearing_impaired) {
  const struct track_list list = {facts->subtitles, facts->subtitle_count,
    wants_hearing_impaired != 0, 0, fit_of_subtitles};
  return choose(&list, last_language);
}

int media_choice_described(const struct media_track *track) {
  return track->described || titled(track, "audio description");
}

int media_choice_forced(const struct media_track *track) {
  return track->forced || titled(track, "forced") || titled(track, "signs");
}

int media_choice_hearing_impaired(const struct media_track *track) {
  return track->hearing_impaired || titled(track, "SDH") || titled(track, "hearing impaired");
}

int media_choice_commentary(const struct media_track *track) {
  return track->commentary || titled(track, "commentary");
}

const char *media_choice_language(const struct media_track *track) {
  if (english(track->language)) return ENGLISH;
  if (track->language[0] && strcasecmp(track->language, "und")) return track->language;
  return titled(track, "English") ? ENGLISH : "";
}

int media_choice_same_language(const char *one, const char *other) {
  if (!strcasecmp(one, other) || (english(one) && english(other))) return 1;
  const char *name = ts_tracks_language_name(one);
  const char *other_name = ts_tracks_language_name(other);
  return name && other_name && !strcmp(name, other_name);
}

static int choose(const struct track_list *list, const char *last_language) {
  int found = last_language[0] ? best_in_language(list, last_language) : -1;
  const int marked = found < 0 && list->default_first ? default_track(list) : -1;
  if (marked >= 0) found = best_in_language(list, media_choice_language(&list->tracks[marked]));
  if (found < 0) found = best_in_language(list, ENGLISH);
  if (found >= 0) return found;
  const int lead = leading_track(list);
  if (lead < 0) return -1;
  found = best_in_language(list, media_choice_language(&list->tracks[lead]));
  return found < 0 ? lead : found;
}

static int best_in_language(const struct track_list *list, const char *language) {
  int best = -1;
  for (int i = 0; i < list->count; i++) {
    const struct media_track *track = &list->tracks[i];
    if (fit_of(list, i) == FITS_NEVER || extra(track)) continue;
    if (!media_choice_same_language(media_choice_language(track), language)) continue;
    if (best < 0 || better(list, i, best)) best = i;
  }
  return best;
}

static int better(const struct track_list *list, int candidate, int current) {
  const enum fit next = fit_of(list, candidate);
  const enum fit best = fit_of(list, current);
  if (next != best) return next < best;
  return list->tracks[candidate].first_choice && !list->tracks[current].first_choice;
}

static int default_track(const struct track_list *list) {
  int found = -1;
  for (int i = 0; i < list->count; i++) {
    const struct media_track *track = &list->tracks[i];
    if (!track->first_choice || extra(track) || fit_of(list, i) == FITS_NEVER) continue;
    if (media_choice_same_language(media_choice_language(track), ENGLISH)) return i;
    if (found < 0) found = i;
  }
  return found;
}

static int extra(const struct media_track *track) {
  return media_choice_commentary(track) || titled(track, "isolated");
}

static int leading_track(const struct track_list *list) {
  int lead = -1;
  int lead_place = 0;
  for (int i = 0; i < list->count; i++) {
    const struct media_track *track = &list->tracks[i];
    if (fit_of(list, i) == FITS_NEVER) continue;
    const int place = 2 * extra(track) + !track->first_choice;
    if (lead >= 0 && place >= lead_place) continue;
    lead = i;
    lead_place = place;
  }
  return lead;
}

static enum fit fit_of(const struct track_list *list, int index) {
  return list->fit(&list->tracks[index], list->wants_marked);
}

static enum fit fit_of_sound(const struct media_track *track, int wants_marked) {
  if (!track->plays) return FITS_NEVER;
  return media_choice_described(track) == wants_marked ? FITS_BEST : FITS_LESS;
}

static enum fit fit_of_subtitles(const struct media_track *track, int wants_marked) {
  if (media_choice_forced(track)) return FITS_LEAST;
  return media_choice_hearing_impaired(track) == wants_marked ? FITS_BEST : FITS_LESS;
}

static int titled(const struct media_track *track, const char *word) {
  const size_t length = strlen(word);
  for (const char *at = track->title; *at; at++) {
    if (!strncasecmp(at, word, length)) return 1;
  }
  return 0;
}

static int english(const char *language) {
  return !strcasecmp(language, ENGLISH) || !strcasecmp(language, "en") ||
    !strncasecmp(language, "en-", 3);
}
