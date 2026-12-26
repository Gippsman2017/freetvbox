#include <stdio.h>
#include <stdlib.h>
#include "guide_packets.h"
#include "present_programmes.h"

#define SEVEN 1312
#define CRICKET 36271
#define BETWEEN_TESTS_MS (10 * PRESENT_PROGRAMMES_FRESH_MS)
#define FIXTURE_ROOM (400 * GUIDE_PACKET)
#define FIXTURE "freetvboxd/tests/fixtures/seven-guide.ts"

struct on_air {
  uint16_t service_id;
  uint16_t event_id;
};

static struct present_programmes_reader reader;
static uint8_t counter;
static int64_t start_ms;
static int failures;

static void run(void (*test)(void));
static void test_the_real_guide_of_seven(void);
static void test_a_running_programme(void);
static void test_what_does_not_count(void);
static void test_a_section_over_many_packets(void);
static void test_lost_and_repeated_packets(void);
static void test_two_sections_in_one_packet(void);
static void test_a_pointer_above_zero(void);
static void test_an_adaptation_field(void);
static void test_the_longest_section(void);
static void test_a_reading_goes_stale(void);
static void test_a_short_change_of_programme(void);
static void test_two_channels_and_two_networks(void);
static void test_the_oldest_reading_goes_first(void);
static void test_noise(void);
static struct guide_section running(uint16_t service_id, uint16_t event_id);
static void broadcast(struct guide_section section, int64_t now_ms);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  run(test_the_real_guide_of_seven);
  run(test_a_running_programme);
  run(test_what_does_not_count);
  run(test_a_section_over_many_packets);
  run(test_lost_and_repeated_packets);
  run(test_two_sections_in_one_packet);
  run(test_a_pointer_above_zero);
  run(test_an_adaptation_field);
  run(test_the_longest_section);
  run(test_a_reading_goes_stale);
  run(test_a_short_change_of_programme);
  run(test_two_channels_and_two_networks);
  run(test_the_oldest_reading_goes_first);
  run(test_noise);
  if (failures) return 1;
  printf("present_programmes_test: ok\n");
  return 0;
}

static void run(void (*test)(void)) {
  start_ms += BETWEEN_TESTS_MS;
  test();
}

static void test_the_real_guide_of_seven(void) {
  static const struct on_air expected[] = {
    {1312, 53916}, {1313, 53916}, {1314, 24095}, {1316, 53916}, {1317, 21918}, {1318, 19018},
    {1319, 19758}, {1320, 50626},
  };
  static const size_t chunks[] = {1, 100, 187, 188, 189, 4096, FIXTURE_ROOM};
  static uint8_t data[FIXTURE_ROOM];
  FILE *file = fopen(FIXTURE, "rb");
  const size_t size = file ? fread(data, 1, sizeof data, file) : 0;
  if (file) fclose(file);
  expect(size == sizeof data, __func__, "the capture");
  for (size_t c = 0; c < sizeof chunks / sizeof chunks[0]; c++) {
    start_ms += BETWEEN_TESTS_MS;
    present_programmes_start(&reader);
    for (size_t at = 0; at < size; at += chunks[c]) {
      const size_t left = size - at;
      present_programmes_feed(&reader, data + at, left < chunks[c] ? left : chunks[c], start_ms);
    }
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; i++) {
      expect(present_programmes_running(expected[i].service_id, expected[i].event_id, start_ms),
        __func__, "the present programme of each channel, for each size of a read");
    }
    expect(!present_programmes_running(1312, 28896, start_ms), __func__, "not the following one");
  }
}

static void test_a_running_programme(void) {
  expect(!present_programmes_running(SEVEN, CRICKET, start_ms), __func__,
    "nothing after a restart");
  broadcast(running(SEVEN, CRICKET), start_ms);
  expect(present_programmes_running(SEVEN, CRICKET, start_ms), __func__, "running");
  expect(!present_programmes_running(SEVEN, CRICKET + 1, start_ms), __func__, "another programme");
  expect(!present_programmes_running(SEVEN + 1, CRICKET, start_ms), __func__, "another channel");
}

static void test_what_does_not_count(void) {
  struct guide_section section = running(SEVEN, 1);
  for (int status = 0; status < 8; status++) {
    section.status = status;
    if (status != 4) broadcast(section, start_ms);
  }
  expect(!present_programmes_running(SEVEN, 1, start_ms), __func__, "any status but running");
  section = running(SEVEN, 1);
  section.number = 1;
  broadcast(section, start_ms);
  expect(!present_programmes_running(SEVEN, 1, start_ms), __func__, "the following programme");
  section = running(SEVEN, 1);
  section.table = 0x4f;
  broadcast(section, start_ms);
  section.table = 0x50;
  broadcast(section, start_ms);
  expect(!present_programmes_running(SEVEN, 1, start_ms), __func__, "other tables");
  section = running(SEVEN, 1);
  section.not_yet = 1;
  broadcast(section, start_ms);
  expect(!present_programmes_running(SEVEN, 1, start_ms), __func__, "a table that is not in force");
  section = running(SEVEN, 1);
  section.bad_crc = 1;
  broadcast(section, start_ms);
  expect(!present_programmes_running(SEVEN, 1, start_ms), __func__, "a damaged section");
}

static void test_a_section_over_many_packets(void) {
  struct guide_section section = running(SEVEN, 2);
  for (size_t text = 100; text < 800; text++) {
    start_ms++;
    section.event_id = (uint16_t)(2000 + text);
    section.text_size = text;
    broadcast(section, start_ms);
    expect(present_programmes_running(SEVEN, section.event_id, start_ms), __func__, "any length");
  }
}

static void test_lost_and_repeated_packets(void) {
  uint8_t section[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  struct guide_section wanted = running(SEVEN, 3);
  wanted.text_size = 500;
  size_t size = build_guide_section(wanted, section);
  build_guide_packets(section, size, &counter, packets);
  present_programmes_feed(&reader, packets, GUIDE_PACKET, start_ms);
  present_programmes_feed(&reader, packets + 2 * GUIDE_PACKET, GUIDE_PACKET, start_ms);
  expect(!present_programmes_running(SEVEN, 3, start_ms), __func__, "a lost packet");
  size = build_guide_packets(section, size, &counter, packets);
  for (size_t at = 0; at < size; at += GUIDE_PACKET) {
    present_programmes_feed(&reader, packets + at, GUIDE_PACKET, start_ms);
    present_programmes_feed(&reader, packets + at, GUIDE_PACKET, start_ms);
  }
  expect(present_programmes_running(SEVEN, 3, start_ms), __func__, "each packet twice");
  wanted.event_id = 4;
  size = build_guide_packets(section, build_guide_section(wanted, section), &counter, packets);
  packets[GUIDE_PACKET + 1] |= 0x80;
  present_programmes_feed(&reader, packets, size, start_ms);
  expect(!present_programmes_running(SEVEN, 4, start_ms), __func__, "a packet marked as damaged");
  wanted.event_id = 5;
  broadcast(wanted, start_ms);
  expect(present_programmes_running(SEVEN, 5, start_ms), __func__, "the next good section");
}

static void test_two_sections_in_one_packet(void) {
  uint8_t sections[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  const size_t first = build_guide_section(running(SEVEN, 6), sections);
  const size_t both = first + build_guide_section(running(SEVEN + 1, 7), sections + first);
  present_programmes_feed(&reader, packets,
    build_guide_packets(sections, both, &counter, packets), start_ms);
  expect(present_programmes_running(SEVEN, 6, start_ms), __func__, "the first");
  expect(present_programmes_running(SEVEN + 1, 7, start_ms), __func__, "the second");
}

static void test_a_pointer_above_zero(void) {
  uint8_t first[GUIDE_SECTION_ROOM];
  uint8_t second[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  const size_t second_size = build_guide_section(running(SEVEN, 21), second);
  for (size_t tail = 1; tail + second_size < GUIDE_PAYLOAD; tail++) {
    start_ms += BETWEEN_TESTS_MS;
    struct guide_section wanted = running(SEVEN, 20);
    wanted.text_size = GUIDE_PAYLOAD - 1 + tail - 30;
    const size_t size = build_guide_section(wanted, first);
    build_guide_packets(first, size, &counter, packets);
    uint8_t *last = packets + GUIDE_PACKET;
    last[1] |= 0x40;
    last[4] = (uint8_t)tail;
    memcpy(last + 5, first + size - tail, tail);
    memcpy(last + 5 + tail, second, second_size);
    present_programmes_feed(&reader, packets, 2 * GUIDE_PACKET, start_ms);
    expect(present_programmes_running(SEVEN, 20, start_ms), __func__, "the section that ends");
    expect(present_programmes_running(SEVEN, 21, start_ms), __func__, "the section that begins");
  }
}

static void test_an_adaptation_field(void) {
  uint8_t section[GUIDE_SECTION_ROOM];
  uint8_t plain[GUIDE_PACKETS_ROOM];
  uint8_t packet[GUIDE_PACKET];
  const size_t size = build_guide_section(running(SEVEN, 22), section);
  for (size_t field = 0; field + size < GUIDE_PAYLOAD - 1; field++) {
    start_ms += BETWEEN_TESTS_MS;
    build_guide_packets(section, size, &counter, plain);
    memset(packet, 0xff, sizeof packet);
    memcpy(packet, plain, 4);
    packet[3] |= 0x20;
    packet[4] = (uint8_t)field;
    memcpy(packet + 5 + field, plain + 4, GUIDE_PAYLOAD - 1 - field);
    present_programmes_feed(&reader, packet, sizeof packet, start_ms);
    expect(present_programmes_running(SEVEN, 22, start_ms), __func__, "a field of any length");
  }
  start_ms += BETWEEN_TESTS_MS;
  build_guide_packets(section, size, &counter, packet);
  packet[3] |= 0x20;
  packet[4] = 0xff;
  present_programmes_feed(&reader, packet, sizeof packet, start_ms);
  expect(!present_programmes_running(SEVEN, 22, start_ms), __func__, "a field past the packet");
}

static void test_the_longest_section(void) {
  struct guide_section longest = running(SEVEN, 23);
  longest.text_size = PRESENT_PROGRAMMES_SECTION - 30;
  broadcast(longest, start_ms);
  expect(present_programmes_running(SEVEN, 23, start_ms), __func__, "4096 bytes");
  struct guide_section too_long = running(SEVEN, 24);
  for (too_long.text_size = longest.text_size + 1; too_long.text_size <= longest.text_size + 2;
    too_long.text_size++) {
    broadcast(too_long, start_ms);
    expect(!present_programmes_running(SEVEN, 24, start_ms), __func__, "more than 4096 bytes");
  }
  broadcast(running(SEVEN, 25), start_ms);
  expect(present_programmes_running(SEVEN, 25, start_ms), __func__, "the next section");
}

static void test_a_reading_goes_stale(void) {
  broadcast(running(SEVEN, 8), start_ms);
  const int64_t last = start_ms + PRESENT_PROGRAMMES_FRESH_MS;
  expect(present_programmes_running(SEVEN, 8, last), __func__, "still fresh");
  expect(!present_programmes_running(SEVEN, 8, last + 1), __func__, "too old");
}

static void test_a_short_change_of_programme(void) {
  broadcast(running(SEVEN, 9), start_ms);
  broadcast(running(SEVEN, 10), start_ms + 1000);
  expect(present_programmes_running(SEVEN, 9, start_ms + 20000), __func__,
    "a wrong programme for a few seconds");
}

static void test_two_channels_and_two_networks(void) {
  broadcast(running(SEVEN, 11), start_ms);
  broadcast(running(SEVEN + 1, 12), start_ms);
  static struct present_programmes_reader other;
  uint8_t section[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  uint8_t other_counter = 5;
  const size_t size = build_guide_section(running(SEVEN, 13), section);
  present_programmes_feed(&other, packets,
    build_guide_packets(section, size, &other_counter, packets), start_ms);
  expect(present_programmes_running(SEVEN, 11, start_ms), __func__, "the first channel");
  expect(present_programmes_running(SEVEN + 1, 12, start_ms), __func__, "the second channel");
  expect(present_programmes_running(SEVEN, 13, start_ms), __func__,
    "the same channel number on another network");
}

static void test_the_oldest_reading_goes_first(void) {
  const int64_t later = start_ms + 1000;
  broadcast(running(SEVEN, 14), later);
  for (int i = 0; i < 255; i++) broadcast(running(7, (uint16_t)i), later + 1);
  expect(present_programmes_running(SEVEN, 14, later), __func__, "a full table keeps it");
  broadcast(running(7, 999), later + 2);
  expect(present_programmes_running(7, 999, later + 2), __func__, "a new one fits");
  expect(!present_programmes_running(SEVEN, 14, later + 2), __func__, "the oldest is gone");
}

static void test_noise(void) {
  static uint8_t noise[1 << 20];
  srand(1);
  for (size_t i = 0; i < sizeof noise; i++) noise[i] = (uint8_t)rand();
  for (size_t i = 0; i + GUIDE_PACKET <= sizeof noise; i += GUIDE_PACKET) {
    noise[i] = 0x47;
    noise[i + 1] &= 0x60;
    noise[i + 2] = 0x12;
  }
  for (size_t at = 0; at < sizeof noise; at += 997) {
    const size_t left = sizeof noise - at;
    present_programmes_feed(&reader, noise + at, left < 997 ? left : 997, start_ms);
  }
  present_programmes_start(&reader);
  broadcast(running(SEVEN, 15), start_ms + 5000);
  expect(present_programmes_running(SEVEN, 15, start_ms + 5000), __func__, "a new start");
}

static struct guide_section running(uint16_t service_id, uint16_t event_id) {
  return (struct guide_section){
    .table = 0x4e, .service_id = service_id, .event_id = event_id, .status = 4,
  };
}

static void broadcast(struct guide_section wanted, int64_t now_ms) {
  uint8_t section[GUIDE_SECTION_ROOM];
  uint8_t packets[GUIDE_PACKETS_ROOM];
  const size_t size = build_guide_section(wanted, section);
  present_programmes_feed(&reader, packets, build_guide_packets(section, size, &counter, packets),
    now_ms);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  fprintf(stderr, "FAIL %s: %s\n", test, what);
  failures++;
}
