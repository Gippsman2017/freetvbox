#include <stdio.h>
#include <string.h>
#include "media_subtitles.h"

static int failures;
static struct media_session_view view;
static struct ui_subtitle_tracks rows;

static void film(const struct media_track *tracks, int count, int first, int file) {
  memset(&view, 0, sizeof view);
  memcpy(view.facts.subtitles, tracks, (size_t)count * sizeof *tracks);
  view.facts.subtitle_count = count;
  view.facts.subtitle_file = file;
  view.subtitle = first;
  view.first_subtitle = first;
}

static void expect_rows(const char *wanted, const char *name) {
  media_subtitles_describe(&view, &rows);
  char got[4096] = "";
  for (int i = 0; i < rows.count; i++) {
    const size_t used = strlen(got);
    snprintf(got + used, sizeof got - used, "%s%s%s:%d", i ? ", " : "",
      i == rows.current ? "*" : "", rows.labels[i], rows.ids[i]);
  }
  if (!strcmp(got, wanted)) return;
  printf("FAIL %s: wanted [%s], got [%s]\n", name, wanted, got);
  failures++;
}

static void test_order(void) {
  static const struct media_track sintel[] = {
    {.language = "ger"}, {.language = "eng"}, {.language = "spa"}, {.language = "fre"},
    {.language = "ita"}, {.language = "dut"}, {.language = "pol"}, {.language = "por"},
    {.language = "rus"}, {.language = "vie"},
  };
  film(sintel, 10, 1, 0);
  expect_rows("*English:1, German:0, Spanish:2, French:3, Italian:4, Dutch:5, Polish:6, "
    "Portuguese:7, Russian:8, Vietnamese:9", "the first choice, then the order of the file");
  view.subtitle = 3;
  expect_rows("English:1, German:0, Spanish:2, *French:3, Italian:4, Dutch:5, Polish:6, "
    "Portuguese:7, Russian:8, Vietnamese:9", "a choice moves the dot and no row");
  film(sintel, 2, MEDIA_SUBTITLE_FILE, 1);
  expect_rows("*SRT file:100, German:0, English:1", "an SRT file");
  film(sintel, 2, 0, 1);
  expect_rows("*German:0, SRT file:100, English:1", "a track in front of the SRT file");
  film(sintel, 0, -1, 0);
  expect_rows("", "no subtitles");
}

static void test_names(void) {
  static const struct media_track english[] = {
    {.language = "eng"}, {.language = "eng", .title = "SDH"}, {.language = "eng", .forced = 1},
    {.language = "eng", .title = "Director's Commentary"}, {.language = "eng"},
  };
  film(english, 5, 0, 0);
  expect_rows("*English:0, English (SDH):1, English (Forced):2, English (Commentary):3, "
    "English 2:4", "tracks of one language");
  static const struct media_track titled[] = {
    {.language = "por", .title = "Brazil"}, {.language = "por", .title = "European Portuguese"},
    {.language = "chi", .title = "\xe7\xae\x80\xe4\xbd\x93"}, {.language = "chi"},
    {.language = "spa", .title = "A title that is much too long for one row of the list"},
    {.language = "ger", .title = "Deutsch"}, {.language = "tlh"}, {.title = "Klartext"},
    {.codec = "subrip"}, {.title = "Commentary by the crew"},
  };
  film(titled, 10, 0, 0);
  expect_rows("*Portuguese (Brazil):0, European Portuguese:1, Chinese:2, Chinese 2:3, Spanish:4, "
    "German:5, TLH:6, Klartext:7, Subtitles:8, Commentary by the crew:9", "titles and codes");
}

static void test_many(void) {
  static struct media_track many[MEDIA_SUBTITLE_LIMIT];
  for (int i = 0; i < MEDIA_SUBTITLE_LIMIT; i++) snprintf(many[i].language, 8, "eng");
  film(many, MEDIA_SUBTITLE_LIMIT, MEDIA_SUBTITLE_FILE, 1);
  media_subtitles_describe(&view, &rows);
  if (rows.count == UI_SUBTITLE_TRACK_LIMIT && !strcmp(rows.labels[32], "English 32")) return;
  printf("FAIL every track has a row: %d rows\n", rows.count);
  failures++;
}

int main(void) {
  test_order();
  test_names();
  test_many();
  if (failures) return 1;
  printf("media subtitles tests passed\n");
  return 0;
}
