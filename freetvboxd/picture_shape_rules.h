#ifndef FREETVBOX_PICTURE_SHAPE_RULES_H
#define FREETVBOX_PICTURE_SHAPE_RULES_H

#include <stdint.h>
#include "pip_rules.h"
#include "ui.h"

#define NEXUS_CONTENT_ZOOM 0
#define NEXUS_CONTENT_BOX 1
#define NEXUS_CONTENT_FULL 3
#define NEXUS_AFD_OFF 0
#define NEXUS_AFD_STREAM 1
#define NEXUS_ASPECT_UNKNOWN 0
#define NEXUS_ASPECT_SQUARE 1
#define NEXUS_ASPECT_4X3 2
#define NEXUS_ASPECT_16X9 3
#define NEXUS_ASPECT_SAMPLE 6

enum picture_source {
  PICTURE_SOURCE_UNKNOWN,
  PICTURE_SOURCE_WIDE,
  PICTURE_SOURCE_FOUR_THREE,
  PICTURE_SOURCE_OTHER,
  PICTURE_SOURCE_WHOLE,
};

struct picture_facts {
  int started;
  unsigned width;
  unsigned height;
  unsigned aspect;
  unsigned sample_x;
  unsigned sample_y;
  int from_file;
  int shape_from_size;
};

struct picture_shape {
  uint32_t content_mode;
  uint32_t afd_mode;
};

struct picture_facts picture_facts_read(const uint32_t *decoder_status);
int picture_facts_need_sample(const struct picture_facts *facts);
void picture_facts_add_sample(struct picture_facts *facts, const uint32_t *stream_information);
void picture_facts_of_file(struct picture_facts *facts);
int picture_facts_have_shape(const struct picture_facts *facts);
enum picture_source picture_source_of(const struct picture_facts *facts);
enum picture_source picture_source_kept(enum picture_source last, enum picture_source seen);
struct picture_shape picture_shape_for(enum ui_four_three choice, enum picture_source source);
struct pip_rect picture_tile_rect(struct pip_rect slot, enum ui_four_three choice,
  enum picture_source source);
struct pip_rect picture_bars_rect(struct pip_rect slot);
int picture_fill_source_row(int row, int height);
const char *picture_source_name(enum picture_source source);

#endif
