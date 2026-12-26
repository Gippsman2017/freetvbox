#define _GNU_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "media_choice.h"
#include "media_subtitles.h"
#include "ts_tracks.h"

#define LONGEST_LABEL 36
#define LAST_LATIN_LEAD_BYTE 0xc9
#define FILE_LABEL "SRT file"

static void add_row(const struct media_session_view *view, int id, struct ui_subtitle_tracks *out);
static void tell_apart(const struct media_facts *facts, struct ui_subtitle_tracks *rows);
static int same_label(const struct ui_subtitle_tracks *rows, int until, int row);
static void name_track(const struct media_track *track, char *out, size_t size);
static int named_by_title(const struct media_track *track);
static void name_language(const struct media_track *track, char *out, size_t size);
static int shows_well(const char *text);

void media_subtitles_describe(const struct media_session_view *view,
  struct ui_subtitle_tracks *out) {
  memset(out, 0, sizeof *out);
  if (view->first_subtitle < 0) return;
  add_row(view, view->first_subtitle, out);
  if (view->facts.subtitle_file && view->first_subtitle != MEDIA_SUBTITLE_FILE) {
    add_row(view, MEDIA_SUBTITLE_FILE, out);
  }
  for (int i = 0; i < view->facts.subtitle_count; i++) {
    if (i != view->first_subtitle) add_row(view, i, out);
  }
  tell_apart(&view->facts, out);
}

static void add_row(const struct media_session_view *view, int id, struct ui_subtitle_tracks *out) {
  if (out->count == UI_SUBTITLE_TRACK_LIMIT) return;
  char *label = out->labels[out->count];
  if (id == MEDIA_SUBTITLE_FILE) snprintf(label, UI_TEXT, FILE_LABEL);
  else name_track(&view->facts.subtitles[id], label, UI_TEXT);
  if (id == view->subtitle) out->current = out->count;
  out->ids[out->count++] = id;
}

static void tell_apart(const struct media_facts *facts, struct ui_subtitle_tracks *rows) {
  struct ui_subtitle_tracks titled = {.count = rows->count};
  for (int i = 0; i < rows->count; i++) {
    snprintf(titled.labels[i], UI_TEXT, "%s", rows->labels[i]);
    if (rows->ids[i] == MEDIA_SUBTITLE_FILE || !same_label(rows, rows->count, i)) continue;
    const char *title = facts->subtitles[rows->ids[i]].title;
    if (!title[0] || !shows_well(title)) continue;
    const int names_language = strcasestr(title, rows->labels[i]) != NULL;
    const size_t added = names_language ? 0 : strlen(rows->labels[i]) + 3;
    if (strlen(title) + added > LONGEST_LABEL) continue;
    if (names_language) snprintf(titled.labels[i], UI_TEXT, "%s", title);
    else snprintf(titled.labels[i], UI_TEXT, "%.30s (%.30s)", rows->labels[i], title);
  }
  for (int i = 0; i < rows->count; i++) {
    const int before = same_label(&titled, i, i);
    if (before) snprintf(rows->labels[i], UI_TEXT, "%.50s %d", titled.labels[i], before + 1);
    else snprintf(rows->labels[i], UI_TEXT, "%s", titled.labels[i]);
  }
}

static int same_label(const struct ui_subtitle_tracks *rows, int until, int row) {
  int same = 0;
  for (int i = 0; i < until; i++) {
    same += i != row && !strcmp(rows->labels[i], rows->labels[row]);
  }
  return same;
}

static void name_track(const struct media_track *track, char *out, size_t size) {
  char language[LONGEST_LABEL + 1];
  name_language(track, language, sizeof language);
  const char *kind = named_by_title(track) ? ""
    : media_choice_commentary(track) ? " (Commentary)"
    : media_choice_forced(track) ? " (Forced)"
    : media_choice_hearing_impaired(track) ? " (SDH)" : "";
  snprintf(out, size, "%s%s", language, kind);
}

static int named_by_title(const struct media_track *track) {
  return !media_choice_language(track)[0] && track->title[0] &&
    strlen(track->title) <= LONGEST_LABEL && shows_well(track->title);
}

static void name_language(const struct media_track *track, char *out, size_t size) {
  const char *language = media_choice_language(track);
  const char *name = ts_tracks_language_name(language);
  snprintf(out, size, "%s", name ? name : language[0] ? language : named_by_title(track)
    ? track->title : "Subtitles");
  if (name || !language[0]) return;
  for (char *at = out; *at; at++) *at = (char)toupper((unsigned char)*at);
}

static int shows_well(const char *text) {
  for (const char *at = text; *at; at++) {
    const unsigned char byte = (unsigned char)*at;
    if (byte < ' ' || byte > LAST_LATIN_LEAD_BYTE) return 0;
  }
  return 1;
}
