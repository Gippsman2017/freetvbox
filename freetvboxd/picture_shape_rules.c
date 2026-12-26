#include "picture_shape_rules.h"

#define STATUS_STARTED 0
#define STATUS_WIDTH 1
#define STATUS_HEIGHT 2
#define STATUS_ASPECT 7
#define STREAM_VALID 0
#define STREAM_ASPECT 7
#define STREAM_SAMPLE_ASPECT 8
#define RATIO_SCALE 10000
#define RATIO_4X3 13333
#define RATIO_16X9 17778
#define NEAR_4X3 533
#define NEAR_16X9 50
#define NO_BARS_16X9 450
#define SD_WIDTH 720
#define SD_LINES 576
#define SD_LINES_60HZ 480

static enum picture_source source_of_ratio(uint64_t across, uint64_t down);
static int64_t ratio_of(uint64_t across, uint64_t down);
static int sd_broadcast_size(const struct picture_facts *facts);
static int within(int64_t ratio, int64_t wanted, int64_t distance);

struct picture_facts picture_facts_read(const uint32_t *decoder_status) {
  return (struct picture_facts){
    (decoder_status[STATUS_STARTED] & 0xff) != 0,
    decoder_status[STATUS_WIDTH],
    decoder_status[STATUS_HEIGHT],
    decoder_status[STATUS_ASPECT],
    0,
    0,
    0,
    0,
  };
}

int picture_facts_need_sample(const struct picture_facts *facts) {
  return facts->started && facts->aspect == NEXUS_ASPECT_SAMPLE;
}

void picture_facts_add_sample(struct picture_facts *facts, const uint32_t *stream_information) {
  if (!picture_facts_need_sample(facts)) return;
  if (!(stream_information[STREAM_VALID] & 0xff)) return;
  if (stream_information[STREAM_ASPECT] != NEXUS_ASPECT_SAMPLE) return;
  facts->sample_x = stream_information[STREAM_SAMPLE_ASPECT] & 0xffff;
  facts->sample_y = stream_information[STREAM_SAMPLE_ASPECT] >> 16;
}

void picture_facts_of_file(struct picture_facts *facts) {
  facts->from_file = 1;
  if (!facts->started || !facts->width || !facts->height) return;
  if (picture_facts_have_shape(facts) || sd_broadcast_size(facts)) return;
  facts->aspect = NEXUS_ASPECT_SQUARE;
  facts->sample_x = 1;
  facts->sample_y = 1;
  facts->shape_from_size = 1;
}

int picture_facts_have_shape(const struct picture_facts *facts) {
  if (facts->aspect == NEXUS_ASPECT_SAMPLE) return facts->sample_x && facts->sample_y;
  return facts->aspect != NEXUS_ASPECT_UNKNOWN;
}

enum picture_source picture_source_of(const struct picture_facts *facts) {
  if (!facts->started || !facts->width || !facts->height) return PICTURE_SOURCE_UNKNOWN;
  if (facts->aspect == NEXUS_ASPECT_4X3) return PICTURE_SOURCE_FOUR_THREE;
  if (facts->aspect == NEXUS_ASPECT_16X9) return PICTURE_SOURCE_WIDE;
  const int square = facts->aspect == NEXUS_ASPECT_SQUARE;
  if (!square && facts->aspect != NEXUS_ASPECT_SAMPLE) return PICTURE_SOURCE_OTHER;
  if (!picture_facts_have_shape(facts)) return PICTURE_SOURCE_OTHER;
  const uint64_t across = (uint64_t)facts->width * (square ? 1 : facts->sample_x);
  const uint64_t down = (uint64_t)facts->height * (square ? 1 : facts->sample_y);
  const enum picture_source source = source_of_ratio(across, down);
  const int needs_bars = !within(ratio_of(across, down), RATIO_16X9, NO_BARS_16X9);
  return source == PICTURE_SOURCE_OTHER && facts->from_file && needs_bars
    ? PICTURE_SOURCE_WHOLE
    : source;
}

enum picture_source picture_source_kept(enum picture_source last, enum picture_source seen) {
  return seen == PICTURE_SOURCE_UNKNOWN ? last : seen;
}

struct picture_shape picture_shape_for(enum ui_four_three choice, enum picture_source source) {
  if (source == PICTURE_SOURCE_OTHER) {
    return (struct picture_shape){NEXUS_CONTENT_FULL, NEXUS_AFD_OFF};
  }
  if (source == PICTURE_SOURCE_WHOLE) {
    return (struct picture_shape){NEXUS_CONTENT_BOX, NEXUS_AFD_OFF};
  }
  const uint32_t afd = source == PICTURE_SOURCE_FOUR_THREE ? NEXUS_AFD_STREAM : NEXUS_AFD_OFF;
  if (choice == UI_FOUR_THREE_FILL) return (struct picture_shape){NEXUS_CONTENT_ZOOM, afd};
  if (choice == UI_FOUR_THREE_STRETCH) return (struct picture_shape){NEXUS_CONTENT_FULL, afd};
  return (struct picture_shape){NEXUS_CONTENT_BOX, afd};
}

struct pip_rect picture_tile_rect(struct pip_rect slot, enum ui_four_three choice,
  enum picture_source source) {
  const int whole_slot = source != PICTURE_SOURCE_FOUR_THREE || choice == UI_FOUR_THREE_STRETCH;
  return whole_slot ? slot : picture_bars_rect(slot);
}

struct pip_rect picture_bars_rect(struct pip_rect slot) {
  const int width = (slot.height * 4 / 3) & ~1;
  if (width >= slot.width) return slot;
  const int bar = ((slot.width - width) / 2) & ~1;
  return (struct pip_rect){slot.x + bar, slot.y, slot.width - 2 * bar, slot.height};
}

int picture_fill_source_row(int row, int height) {
  return height / 8 + row * 3 / 4;
}

const char *picture_source_name(enum picture_source source) {
  if (source == PICTURE_SOURCE_WIDE) return "16:9";
  if (source == PICTURE_SOURCE_FOUR_THREE) return "4:3";
  if (source == PICTURE_SOURCE_WHOLE) return "whole";
  return source == PICTURE_SOURCE_OTHER ? "other" : "unknown";
}

static enum picture_source source_of_ratio(uint64_t across, uint64_t down) {
  const int64_t ratio = ratio_of(across, down);
  if (within(ratio, RATIO_4X3, NEAR_4X3)) return PICTURE_SOURCE_FOUR_THREE;
  return within(ratio, RATIO_16X9, NEAR_16X9) ? PICTURE_SOURCE_WIDE : PICTURE_SOURCE_OTHER;
}

static int64_t ratio_of(uint64_t across, uint64_t down) {
  return (int64_t)((across * RATIO_SCALE + down / 2) / down);
}

static int sd_broadcast_size(const struct picture_facts *facts) {
  const int sd_lines = facts->height == SD_LINES || facts->height == SD_LINES_60HZ;
  return sd_lines && facts->width <= SD_WIDTH &&
    source_of_ratio(facts->width, facts->height) == PICTURE_SOURCE_OTHER;
}

static int within(int64_t ratio, int64_t wanted, int64_t distance) {
  return ratio >= wanted - distance && ratio <= wanted + distance;
}
