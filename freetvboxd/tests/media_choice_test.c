#include <stdio.h>
#include <string.h>
#include "media_choice.h"

#define COUNT(list) (int)(sizeof(list) / sizeof(list)[0])
#define SOUND(...) {.plays = 1, __VA_ARGS__}

static int failures;
static int wants_hearing_impaired;

static void expect_track(int found, int wanted, const char *name) {
  if (found == wanted) return;
  printf("FAIL %s: wanted track %d, got %d\n", name, wanted, found);
  failures++;
}

static int subtitles_of(const struct media_track *tracks, int count, const char *last) {
  static struct media_facts facts;
  memset(&facts, 0, sizeof facts);
  memcpy(facts.subtitles, tracks, (size_t)count * sizeof *tracks);
  facts.subtitle_count = count;
  return media_choice_subtitles(&facts, last, wants_hearing_impaired);
}

static int sound_of(const struct media_track *tracks, int count, const char *last, int described) {
  static struct media_facts facts;
  memset(&facts, 0, sizeof facts);
  memcpy(facts.audio, tracks, (size_t)count * sizeof *tracks);
  facts.audio_count = count;
  return media_choice_sound(&facts, last, described);
}

static void test_language_order(void) {
  static const struct media_track sintel[] = {
    {.language = "ger"}, {.language = "eng"}, {.language = "spa"}, {.language = "fre"},
    {.language = "ita"}, {.language = "dut"}, {.language = "pol"}, {.language = "por"},
    {.language = "rus"}, {.language = "vie"},
  };
  expect_track(subtitles_of(sintel, COUNT(sintel), ""), 1, "English comes before the first track");
  expect_track(subtitles_of(sintel, COUNT(sintel), "por"), 7, "the last language comes first");
  expect_track(subtitles_of(sintel, COUNT(sintel), "fra"), 3, "both codes of a language match");
  expect_track(subtitles_of(sintel, COUNT(sintel), "jpn"), 1, "a language that the film lacks");
  static const struct media_track marked[] = {
    {.language = "ger", .first_choice = 1}, {.language = "en-AU"},
  };
  expect_track(subtitles_of(marked, COUNT(marked), ""), 1, "English comes before the default");
  static const struct media_track foreign[] = {
    {.language = "ger"}, {.language = "spa", .first_choice = 1},
  };
  expect_track(subtitles_of(foreign, COUNT(foreign), ""), 1, "the default comes before the first");
  expect_track(subtitles_of(foreign, 1, ""), 0, "the first track");
  expect_track(subtitles_of(foreign, 0, ""), -1, "no track");
}

static void test_partial_subtitles(void) {
  static const struct media_track marked[] = {
    {.language = "eng", .forced = 1, .first_choice = 1},
    {.language = "eng", .hearing_impaired = 1}, {.language = "eng"},
  };
  expect_track(subtitles_of(marked, COUNT(marked), ""), 2, "the normal English track");
  expect_track(subtitles_of(marked, 2, ""), 1, "SDH comes before forced");
  wants_hearing_impaired = 1;
  expect_track(subtitles_of(marked, COUNT(marked), ""), 1, "SDH when the person chose it last");
  wants_hearing_impaired = 0;
  expect_track(subtitles_of(marked, 1, ""), 0, "a forced track alone");
  static const struct media_track titled[] = {
    {.language = "eng", .title = "English (Forced)"}, {.language = "eng", .title = "English SDH"},
    {.language = "eng", .title = "Director's Commentary"}, {.language = "eng", .title = "English"},
  };
  expect_track(subtitles_of(titled, COUNT(titled), ""), 3, "the titles mark the tracks too");
  static const struct media_track foreign[] = {
    {.language = "spa", .forced = 1, .first_choice = 1}, {.language = "ger"}, {.language = "spa"},
  };
  expect_track(subtitles_of(foreign, COUNT(foreign), ""), 2, "the normal track of the default");
}

static void test_tracks_without_language(void) {
  static const struct media_track tracks[] = {
    {.title = "Deutsch"}, {.language = "und", .title = "English"},
  };
  expect_track(subtitles_of(tracks, COUNT(tracks), ""), 1, "a title that names English");
  static const struct media_track plain[] = {{.forced = 1}, {.codec = "subrip"}};
  expect_track(subtitles_of(plain, COUNT(plain), ""), 1, "a normal track with no language");
}

static void test_sound(void) {
  static const struct media_track dubbed[] = {
    SOUND(.language = "eng"), SOUND(.language = "fre", .first_choice = 1),
    SOUND(.language = "ger"), SOUND(.language = "fre", .described = 1),
  };
  expect_track(sound_of(dubbed, COUNT(dubbed), "", 0), 1, "the default sound before a dub");
  expect_track(sound_of(dubbed, COUNT(dubbed), "en", 0), 0, "the last language of the sound");
  expect_track(sound_of(dubbed, COUNT(dubbed), "deu", 0), 2, "the last language, another code");
  expect_track(sound_of(dubbed, COUNT(dubbed), "", 1), 3, "the description of the default sound");
  static const struct media_track all_marked[] = {
    SOUND(.language = "fre", .first_choice = 1), SOUND(.language = "eng", .first_choice = 1),
  };
  expect_track(sound_of(all_marked, COUNT(all_marked), "", 0), 1, "English of two defaults");
  static const struct media_track unmarked[] = {SOUND(.language = "ger"), SOUND(.language = "eng")};
  expect_track(sound_of(unmarked, COUNT(unmarked), "", 0), 1, "English with no default");
  expect_track(sound_of(unmarked, 1, "", 0), 0, "the first with no default and no English");
  static const struct media_track twice[] = {
    SOUND(.language = "eng"), SOUND(.language = "eng", .first_choice = 1),
  };
  expect_track(sound_of(twice, COUNT(twice), "", 0), 1, "the default of two English tracks");
  static const struct media_track refused[] = {
    {.language = "fre", .first_choice = 1}, SOUND(.language = "ger"), SOUND(.language = "eng"),
  };
  expect_track(sound_of(refused, COUNT(refused), "", 0), 2, "a default that cannot play");
  expect_track(sound_of(refused, 1, "", 0), -1, "no track plays");
}

static void test_extra_sound(void) {
  static const struct media_track extras[] = {
    SOUND(.language = "eng", .title = "Isolated Score", .first_choice = 1),
    SOUND(.language = "eng", .title = "Commentary by the director", .first_choice = 1),
    SOUND(.language = "eng", .commentary = 1), SOUND(.language = "swe"),
  };
  expect_track(sound_of(extras, COUNT(extras), "", 0), 3, "a score or a commentary never wins");
  expect_track(sound_of(extras, COUNT(extras), "eng", 0), 3, "also after a choice of English");
}

static void test_double_codes(void) {
  static const char *const pairs[][2] = {
    {"alb", "sqi"}, {"arm", "hye"}, {"baq", "eus"}, {"bur", "mya"}, {"chi", "zho"},
    {"cze", "ces"}, {"dut", "nld"}, {"fre", "fra"}, {"geo", "kat"}, {"ger", "deu"},
    {"gre", "ell"}, {"ice", "isl"}, {"mac", "mkd"}, {"mao", "mri"}, {"may", "msa"},
    {"per", "fas"}, {"rum", "ron"}, {"slo", "slk"}, {"tib", "bod"}, {"wel", "cym"},
  };
  for (int i = 0; i < COUNT(pairs); i++) {
    expect_track(media_choice_same_language(pairs[i][0], pairs[i][1]), 1, pairs[i][0]);
  }
  expect_track(media_choice_same_language("slo", "slv"), 0, "Slovak and Slovenian");
}

int main(void) {
  test_language_order();
  test_partial_subtitles();
  test_tracks_without_language();
  test_sound();
  test_extra_sound();
  test_double_codes();
  if (failures) return 1;
  printf("media choice tests passed\n");
  return 0;
}
