#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cue_store.h"
#include "teletext.h"
#include "ts_tracks.h"

#define FIXTURES "freetvboxd/tests/fixtures/"
#define SECONDS(value) ((uint32_t)((value) * CUE_CLOCK_HZ))

static int failures;
static struct cue_store store;

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}

static void expect_text(const char *actual, const char *wanted, const char *what) {
  if (!strcmp(actual, wanted)) return;
  failures++;
  printf("FAIL %s\n  wanted [%s]\n  actual [%s]\n", what, wanted, actual);
}

static void store_cue(void *context, uint32_t pts, const char *text) {
  (void)context;
  cue_store_add(&store, pts, text);
}

static unsigned char *read_fixture(const char *name, size_t *size) {
  char path[256];
  snprintf(path, sizeof path, FIXTURES "%s", name);
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  static unsigned char buffer[256 * 1024];
  *size = fread(buffer, 1, sizeof buffer, file);
  fclose(file);
  return buffer;
}

static void decode_fixture(const char *name, uint16_t pid) {
  cue_store_clear(&store);
  size_t size = 0;
  const unsigned char *data = read_fixture(name, &size);
  expect(data && size, name);
  if (!data) return;
  static struct teletext_decoder decoder;
  teletext_init(&decoder, pid, TS_SUBTITLE_PAGE, store_cue, NULL);
  for (size_t at = 0; at + TS_PACKET_SIZE <= size; at += TS_PACKET_SIZE) {
    teletext_take_packet(&decoder, data + at);
  }
}

static const char *cue_text(unsigned index) {
  return index < store.count ? store.cues[index].text : "(missing)";
}

static uint32_t cue_pts(unsigned index) {
  return index < store.count ? store.cues[index].pts : 0;
}

static unsigned char encode_hamming(int value) {
  const int d1 = value & 1, d2 = (value >> 1) & 1, d3 = (value >> 2) & 1, d4 = (value >> 3) & 1;
  const int p1 = 1 ^ d1 ^ d3 ^ d4;
  const int p2 = 1 ^ d1 ^ d2 ^ d4;
  const int p3 = 1 ^ d1 ^ d2 ^ d3;
  const int p4 = 1 ^ p1 ^ d1 ^ p2 ^ d2 ^ p3 ^ d3 ^ d4;
  return (unsigned char)(p1 | d1 << 1 | p2 << 2 | d2 << 3 | p3 << 4 | d3 << 5 | p4 << 6 | d4 << 7);
}

static void test_hamming(void) {
  for (int value = 0; value < 16; value++) {
    const unsigned char code = encode_hamming(value);
    expect(teletext_unhamming(code) == value, "hamming decodes a clean byte");
    for (int bit = 0; bit < 8; bit++) {
      expect(teletext_unhamming((unsigned char)(code ^ (1 << bit))) == value,
        "hamming corrects one flipped bit");
    }
    expect(teletext_unhamming((unsigned char)(code ^ 0x03)) == -1,
      "hamming rejects two flipped bits");
  }
}

static void test_abc_rows_update_in_place(void) {
  decode_fixture("abc-teletext.ts", 576);
  expect(store.count >= 5, "ABC gives at least five cues");
  expect_text(cue_text(0), "Did you ever paddle upriver", "ABC first cue merges the old rows");
  expect_text(cue_text(1), "early on a foggy morning,\npast the old ferry", "ABC second cue");
  expect_text(cue_text(2), "to look for the platypus?\nMost weeks.", "ABC third cue");
  expect(cue_pts(1) == 906803996u, "ABC cue time comes from the page header PES");
  expect(store.cues[3].confirmed > store.cues[3].pts, "ABC repeats extend a cue");
}

static void test_ten_erased_pages(void) {
  decode_fixture("ten-teletext.ts", 576);
  expect_text(cue_text(0), "", "10 starts with an empty page");
  expect_text(cue_text(1), "VOICE-OVER: At Dunes,\nour striped beach hats", "10 first caption");
  expect_text(cue_text(2), "keep the sun off your nose.", "10 one-row caption");
  expect_text(cue_text(4), "is only $9.50 each.", "10 caption with a dollar sign");
}

static void test_nine_import(void) {
  decode_fixture("nine-teletext.ts", 577);
  expect_text(cue_text(0), "VOICEOVER: Our crunchiest biscuit\ntin is on sale.",
    "Nine import double-height rows");
  expect_text(cue_text(3), "from $4.50 for a tin.", "Nine import caption");
}

static void test_cue_lookup(void) {
  cue_store_clear(&store);
  cue_store_add(&store, SECONDS(100), "First");
  cue_store_add(&store, SECONDS(100.2), "First, corrected");
  cue_store_add(&store, SECONDS(103), "Second");
  cue_store_add(&store, SECONDS(105), "Second");
  cue_store_add(&store, SECONDS(106), "");
  char text[TELETEXT_CUE_TEXT];
  expect(!cue_store_text_at(&store, SECONDS(99), text, sizeof text), "nothing before the first");
  cue_store_text_at(&store, SECONDS(101), text, sizeof text);
  expect_text(text, "First, corrected", "a quick correction replaces the cue");
  cue_store_text_at(&store, SECONDS(105.5), text, sizeof text);
  expect_text(text, "Second", "a repeat keeps the cue");
  expect(!cue_store_text_at(&store, SECONDS(107), text, sizeof text), "an empty page clears");
  cue_store_clear(&store);
  cue_store_add(&store, SECONDS(200), "Long ago");
  expect(!cue_store_text_at(&store, SECONDS(211), text, sizeof text), "a stale cue hides");
  cue_store_clear(&store);
  cue_store_add(&store, 0xffffff00u, "Before the wrap");
  cue_store_add(&store, SECONDS(1), "After the wrap");
  cue_store_text_at(&store, SECONDS(2), text, sizeof text);
  expect_text(text, "After the wrap", "lookup survives a clock wrap");
}

static void test_tracks(void) {
  size_t size = 0;
  struct ts_tracks tracks;
  const unsigned char *abc = read_fixture("abc-tables.ts", &size);
  expect(abc && !ts_tracks_read_pmt(abc, size, &tracks), "ABC tables parse");
  expect(tracks.audio_count == 2, "ABC has two audio tracks");
  expect(tracks.audio[0].pid == 650 && !tracks.audio[0].description, "ABC main track first");
  expect(tracks.audio[1].pid == 750 && tracks.audio[1].description, "ABC description second");
  expect(tracks.teletext_pid == 576 && tracks.subtitle_page == 0x801, "ABC subtitles on 801");
  expect(ts_tracks_preferred(&tracks, 1) == 1, "preference picks description");
  expect(ts_tracks_preferred(&tracks, 0) == 0, "no preference picks main");
  char label[64];
  ts_tracks_label(&tracks, 0, label, sizeof label);
  expect_text(label, "English", "main label");
  ts_tracks_label(&tracks, 1, label, sizeof label);
  expect_text(label, "English, audio description", "description label");
  const unsigned char *nine = read_fixture("nine-tables.ts", &size);
  expect(nine && !ts_tracks_read_pmt(nine, size, &tracks), "Nine tables parse");
  expect(tracks.audio_count == 1 && !strcmp(tracks.audio[0].codec, "AC3"), "Nine has AC3 only");
  expect(tracks.teletext_pid == 577, "Nine teletext PID");
  expect(ts_tracks_page_from_decimal(801) == 0x801, "page 801 from decimal");
  expect(ts_tracks_page_from_decimal(888) == 0x888, "page 888 from decimal");
}

int main(void) {
  test_hamming();
  test_abc_rows_update_in_place();
  test_ten_erased_pages();
  test_nine_import();
  test_cue_lookup();
  test_tracks();
  if (failures) {
    printf("subtitles_test: %d failures\n", failures);
    return 1;
  }
  printf("subtitles_test: ok\n");
  return 0;
}
