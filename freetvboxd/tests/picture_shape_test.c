#include <stdio.h>
#include "picture_shape_rules.h"

#define FRAME_RATE_25 3

static int failures;

static void test_sources(void);
static void test_decoder_words(void);
static void test_sample_ratios(void);
static void test_files(void);
static void test_modes(void);
static struct picture_facts facts_of(const uint32_t *status, unsigned valid, unsigned aspect,
  unsigned sample_x, unsigned sample_y);
static void test_tiles(void);
static void test_fill_rows(void);
static enum picture_source source_of(unsigned width, unsigned height, unsigned aspect,
  unsigned sample_x, unsigned sample_y);
static void expect_shape(struct picture_shape shape, uint32_t content, uint32_t afd,
  const char *what);
static void expect_rect(struct pip_rect rect, struct pip_rect wanted, const char *what);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_sources();
  test_decoder_words();
  test_sample_ratios();
  test_files();
  test_modes();
  test_tiles();
  test_fill_rows();
  if (failures) return 1;
  printf("picture_shape_test: ok\n");
  return 0;
}

static void test_sources(void) {
  const char *test = "source";
  expect(source_of(720, 576, NEXUS_ASPECT_4X3, 0, 0) == PICTURE_SOURCE_FOUR_THREE, test,
    "MPEG-2 flagged 4:3");
  expect(source_of(720, 576, NEXUS_ASPECT_16X9, 0, 0) == PICTURE_SOURCE_WIDE, test,
    "MPEG-2 flagged 16:9");
  expect(source_of(1920, 1080, NEXUS_ASPECT_SQUARE, 0, 0) == PICTURE_SOURCE_WIDE, test,
    "HD with square pixels");
  expect(source_of(1440, 1080, NEXUS_ASPECT_SAMPLE, 4, 3) == PICTURE_SOURCE_WIDE, test,
    "HD sent as 1440 wide");
  expect(source_of(720, 576, NEXUS_ASPECT_SAMPLE, 16, 15) == PICTURE_SOURCE_FOUR_THREE, test,
    "H.264 at 16:15");
  expect(source_of(720, 576, NEXUS_ASPECT_SAMPLE, 12, 11) == PICTURE_SOURCE_FOUR_THREE, test,
    "H.264 at 12:11");
  expect(source_of(720, 576, NEXUS_ASPECT_SAMPLE, 16, 11) == PICTURE_SOURCE_OTHER, test,
    "a near 16:9 picture gets no thin bars");
  expect(source_of(768, 576, NEXUS_ASPECT_SQUARE, 0, 0) == PICTURE_SOURCE_FOUR_THREE, test,
    "4:3 with square pixels");
  expect(source_of(720, 576, 0, 0, 0) == PICTURE_SOURCE_OTHER, test,
    "a picture with no flag is not guessed");
  expect(source_of(720, 576, NEXUS_ASPECT_SAMPLE, 0, 0) == PICTURE_SOURCE_OTHER, test,
    "an empty pixel shape is not guessed");
  const struct picture_facts stopped = {.width = 720, .height = 576,
    .aspect = NEXUS_ASPECT_4X3};
  expect(picture_source_of(&stopped) == PICTURE_SOURCE_UNKNOWN, test, "a stopped decoder");
  expect(picture_source_kept(PICTURE_SOURCE_FOUR_THREE, PICTURE_SOURCE_UNKNOWN) ==
    PICTURE_SOURCE_FOUR_THREE, test, "a gap keeps the last source");
}

static void test_decoder_words(void) {
  const char *test = "decoder words";
  const uint32_t h264[9] = {1, 720, 576, 720, 576, 720, 576, NEXUS_ASPECT_SAMPLE, FRAME_RATE_25};
  const uint32_t mpeg2[9] = {1, 720, 576, 720, 576, 720, 576, NEXUS_ASPECT_4X3, FRAME_RATE_25};
  const uint32_t stopped[9] = {0, 720, 576, 720, 576, 720, 576, NEXUS_ASPECT_SAMPLE, FRAME_RATE_25};
  const struct picture_facts bare = picture_facts_read(h264);
  expect(bare.started && bare.width == 720 && bare.height == 576 && !bare.sample_x &&
    !bare.sample_y, test, "the frame rate is not a pixel shape");
  expect(picture_facts_need_sample(&bare), test, "code 6 needs the stream information");
  expect(picture_source_of(&bare) == PICTURE_SOURCE_OTHER, test, "code 6 alone is not guessed");
  const struct picture_facts clip = facts_of(h264, 1, NEXUS_ASPECT_SAMPLE, 16, 15);
  expect(clip.sample_x == 16 && clip.sample_y == 15, test, "the two halves of the pixel shape");
  expect(picture_source_of(&clip) == PICTURE_SOURCE_FOUR_THREE, test, "the 4:3 H.264 clip");
  const struct picture_facts empty = facts_of(h264, 0, NEXUS_ASPECT_SAMPLE, 16, 15);
  expect(picture_source_of(&empty) == PICTURE_SOURCE_OTHER, test, "information not yet valid");
  const struct picture_facts mixed = facts_of(h264, 1, NEXUS_ASPECT_16X9, 16, 15);
  expect(picture_source_of(&mixed) == PICTURE_SOURCE_OTHER, test,
    "information about another picture");
  const struct picture_facts flagged = facts_of(mpeg2, 1, NEXUS_ASPECT_SAMPLE, 64, 45);
  expect(!picture_facts_need_sample(&flagged) && !flagged.sample_x && !flagged.sample_y, test,
    "MPEG-2 does not use the stream information");
  expect(picture_source_of(&flagged) == PICTURE_SOURCE_FOUR_THREE, test, "MPEG-2 stays 4:3");
  const struct picture_facts idle = facts_of(stopped, 1, NEXUS_ASPECT_SAMPLE, 16, 15);
  expect(!picture_facts_need_sample(&idle) && picture_source_of(&idle) == PICTURE_SOURCE_UNKNOWN,
    test, "a stopped decoder needs nothing");
}

static void test_sample_ratios(void) {
  static const struct {
    unsigned width, height, sample_x, sample_y;
    enum picture_source source;
    const char *what;
  } rows[] = {
    {1920, 1080, 1, 1, PICTURE_SOURCE_WIDE, "HD H.264 with square pixels"},
    {1440, 1080, 4, 3, PICTURE_SOURCE_WIDE, "HD H.264 sent as 1440 wide"},
    {720, 576, 64, 45, PICTURE_SOURCE_WIDE, "SD H.264 at 64:45"},
    {704, 576, 16, 11, PICTURE_SOURCE_WIDE, "704 wide at 16:11"},
    {720, 576, 16, 11, PICTURE_SOURCE_OTHER, "720 wide at 16:11"},
    {720, 576, 16, 15, PICTURE_SOURCE_FOUR_THREE, "720 wide at 16:15"},
    {720, 576, 12, 11, PICTURE_SOURCE_FOUR_THREE, "720 wide at 12:11"},
    {704, 576, 12, 11, PICTURE_SOURCE_FOUR_THREE, "704 wide at 12:11"},
    {720, 480, 10, 11, PICTURE_SOURCE_FOUR_THREE, "720 by 480 at 10:11"},
    {1440, 1080, 1, 1, PICTURE_SOURCE_FOUR_THREE, "1440 by 1080 with square pixels"},
    {720, 576, 0, 0, PICTURE_SOURCE_OTHER, "0:0"},
    {720, 576, 0, 15, PICTURE_SOURCE_OTHER, "0:15"},
    {720, 576, 16, 0, PICTURE_SOURCE_OTHER, "16:0"},
    {720, 576, 3, 0, PICTURE_SOURCE_OTHER, "3:0"},
    {720, 576, 65535, 1, PICTURE_SOURCE_OTHER, "65535:1"},
    {720, 576, 1, 65535, PICTURE_SOURCE_OTHER, "1:65535"},
    {1920, 1080, 65535, 65535, PICTURE_SOURCE_WIDE, "65535:65535 is square"},
  };
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    const uint32_t status[9] = {1, rows[i].width, rows[i].height, [7] = NEXUS_ASPECT_SAMPLE,
      [8] = FRAME_RATE_25};
    const struct picture_facts facts = facts_of(status, 1, NEXUS_ASPECT_SAMPLE, rows[i].sample_x,
      rows[i].sample_y);
    expect(picture_source_of(&facts) == rows[i].source, "sample ratio", rows[i].what);
  }
}

static void test_files(void) {
  static const struct {
    unsigned width, height, aspect, sample_x, sample_y;
    enum picture_source source;
    int from_size;
    const char *what;
  } rows[] = {
    {960, 720, 0, 0, 0, PICTURE_SOURCE_FOUR_THREE, 1, "a 960x720 stream with no shape"},
    {640, 480, 0, 0, 0, PICTURE_SOURCE_FOUR_THREE, 1, "640x480 with no shape"},
    {768, 576, 0, 0, 0, PICTURE_SOURCE_FOUR_THREE, 1, "768x576 with no shape"},
    {1440, 1080, 0, 0, 0, PICTURE_SOURCE_FOUR_THREE, 1, "1440x1080 with no shape"},
    {1280, 720, 0, 0, 0, PICTURE_SOURCE_WIDE, 1, "1280x720 with no shape"},
    {1920, 1080, 0, 0, 0, PICTURE_SOURCE_WIDE, 1, "1920x1080 with no shape"},
    {640, 360, 0, 0, 0, PICTURE_SOURCE_WIDE, 1, "640x360 with no shape"},
    {960, 720, 6, 0, 0, PICTURE_SOURCE_FOUR_THREE, 1, "an empty ratio is no shape"},
    {960, 720, 6, 0, 1, PICTURE_SOURCE_FOUR_THREE, 1, "half a ratio is no shape"},
    {720, 576, 0, 0, 0, PICTURE_SOURCE_OTHER, 0, "720x576 with no shape is not guessed"},
    {704, 576, 0, 0, 0, PICTURE_SOURCE_OTHER, 0, "704x576 with no shape is not guessed"},
    {720, 480, 0, 0, 0, PICTURE_SOURCE_OTHER, 0, "720x480 with no shape is not guessed"},
    {544, 576, 0, 0, 0, PICTURE_SOURCE_OTHER, 0, "544x576 with no shape is not guessed"},
    {1440, 1080, 6, 4, 3, PICTURE_SOURCE_WIDE, 0, "a given shape wins over the size"},
    {720, 576, 6, 16, 15, PICTURE_SOURCE_FOUR_THREE, 0, "SD with a given shape"},
    {720, 576, 6, 64, 45, PICTURE_SOURCE_WIDE, 0, "wide SD with a given shape"},
    {960, 720, 3, 0, 0, PICTURE_SOURCE_WIDE, 0, "a 16:9 flag wins over the size"},
    {1920, 800, 6, 1, 1, PICTURE_SOURCE_WHOLE, 0, "a 2.4 film keeps its shape"},
    {1920, 800, 0, 0, 0, PICTURE_SOURCE_WHOLE, 1, "also with no shape"},
    {608, 1080, 1, 0, 0, PICTURE_SOURCE_WHOLE, 0, "a tall phone video keeps its shape"},
    {1920, 1040, 1, 0, 0, PICTURE_SOURCE_WHOLE, 0, "a 1.85 film keeps its shape"},
    {848, 480, 0, 0, 0, PICTURE_SOURCE_OTHER, 1, "848x480 gets no thin bars"},
    {1920, 1088, 1, 0, 0, PICTURE_SOURCE_OTHER, 0, "1920x1088 gets no thin bars"},
    {720, 576, 6, 16, 11, PICTURE_SOURCE_OTHER, 0, "720 wide at 16:11 gets no thin bars"},
    {0, 0, 0, 0, 0, PICTURE_SOURCE_UNKNOWN, 0, "no picture yet"},
  };
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
    struct picture_facts facts = {.started = 1, .width = rows[i].width,
      .height = rows[i].height, .aspect = rows[i].aspect, .sample_x = rows[i].sample_x,
      .sample_y = rows[i].sample_y};
    picture_facts_of_file(&facts);
    expect(picture_source_of(&facts) == rows[i].source, "files", rows[i].what);
    expect(facts.shape_from_size == rows[i].from_size, "files, where from", rows[i].what);
  }
  expect(source_of(960, 720, 0, 0, 0) == PICTURE_SOURCE_OTHER &&
    source_of(1440, 1080, 0, 0, 0) == PICTURE_SOURCE_OTHER &&
    source_of(1920, 800, 6, 1, 1) == PICTURE_SOURCE_OTHER, "files",
    "a broadcast stays as it was");
}

static void test_modes(void) {
  expect_shape(picture_shape_for(UI_FOUR_THREE_BARS, PICTURE_SOURCE_FOUR_THREE), NEXUS_CONTENT_BOX,
    NEXUS_AFD_STREAM, "bars");
  expect_shape(picture_shape_for(UI_FOUR_THREE_FILL, PICTURE_SOURCE_FOUR_THREE), NEXUS_CONTENT_ZOOM,
    NEXUS_AFD_STREAM, "fill");
  expect_shape(picture_shape_for(UI_FOUR_THREE_STRETCH, PICTURE_SOURCE_FOUR_THREE),
    NEXUS_CONTENT_FULL, NEXUS_AFD_STREAM, "stretch");
  expect_shape(picture_shape_for(UI_FOUR_THREE_BARS, PICTURE_SOURCE_WIDE), NEXUS_CONTENT_BOX,
    NEXUS_AFD_OFF, "a widescreen picture ignores its AFD");
  expect_shape(picture_shape_for(UI_FOUR_THREE_FILL, PICTURE_SOURCE_OTHER), NEXUS_CONTENT_FULL,
    NEXUS_AFD_OFF, "an unusual picture fills the screen");
  for (int choice = 0; choice < UI_FOUR_THREE_COUNT; choice++) {
    expect_shape(picture_shape_for((enum ui_four_three)choice, PICTURE_SOURCE_WHOLE),
      NEXUS_CONTENT_BOX, NEXUS_AFD_OFF, "a film shows whole at every 4:3 choice");
  }
}

static void test_tiles(void) {
  const struct pip_rect big = {0, 0, 1920, 1080};
  const struct pip_rect window = {1254, 90, 576, 324};
  expect_rect(picture_tile_rect(big, UI_FOUR_THREE_BARS, PICTURE_SOURCE_FOUR_THREE),
    (struct pip_rect){240, 0, 1440, 1080}, "bars on the big picture");
  expect_rect(picture_tile_rect(window, UI_FOUR_THREE_BARS, PICTURE_SOURCE_FOUR_THREE),
    (struct pip_rect){1326, 90, 432, 324}, "bars in the window");
  expect_rect(picture_tile_rect(window, UI_FOUR_THREE_FILL, PICTURE_SOURCE_FOUR_THREE),
    (struct pip_rect){1326, 90, 432, 324}, "Fill keeps the shape in picture in picture");
  expect_rect(picture_tile_rect(window, UI_FOUR_THREE_STRETCH, PICTURE_SOURCE_FOUR_THREE), window,
    "Stretch uses the whole window");
  expect_rect(picture_tile_rect(big, UI_FOUR_THREE_BARS, PICTURE_SOURCE_WIDE), big,
    "a widescreen picture uses the whole screen");
  expect_rect(picture_tile_rect(big, UI_FOUR_THREE_BARS, PICTURE_SOURCE_UNKNOWN), big,
    "an unread picture uses the whole screen");
  expect_rect(picture_bars_rect((struct pip_rect){0, 0, 640, 480}),
    (struct pip_rect){0, 0, 640, 480}, "a 4:3 slot needs no bars");
}

static void test_fill_rows(void) {
  const char *test = "fill rows";
  expect(picture_fill_source_row(0, 720) == 90, test, "the top eighth is cut");
  expect(picture_fill_source_row(719, 720) == 629, test, "the bottom eighth is cut");
  expect(picture_fill_source_row(360, 720) == 360, test, "the middle stays");
  for (int row = 0; row < 360; row++) {
    expect(picture_fill_source_row(row, 720) >= row, test, "the top half reads downwards");
    expect(picture_fill_source_row(719 - row, 720) <= 719 - row, test,
      "the bottom half reads upwards");
  }
}

static struct picture_facts facts_of(const uint32_t *status, unsigned valid, unsigned aspect,
  unsigned sample_x, unsigned sample_y) {
  const uint32_t stream[18] = {[0] = valid, [7] = aspect, [8] = sample_y << 16 | sample_x,
    [9] = FRAME_RATE_25};
  struct picture_facts facts = picture_facts_read(status);
  picture_facts_add_sample(&facts, stream);
  return facts;
}

static enum picture_source source_of(unsigned width, unsigned height, unsigned aspect,
  unsigned sample_x, unsigned sample_y) {
  const struct picture_facts facts = {.started = 1, .width = width, .height = height,
    .aspect = aspect, .sample_x = sample_x, .sample_y = sample_y};
  return picture_source_of(&facts);
}

static void expect_shape(struct picture_shape shape, uint32_t content, uint32_t afd,
  const char *what) {
  expect(shape.content_mode == content && shape.afd_mode == afd, "modes", what);
}

static void expect_rect(struct pip_rect rect, struct pip_rect wanted, const char *what) {
  const int same = rect.x == wanted.x && rect.y == wanted.y && rect.width == wanted.width &&
    rect.height == wanted.height;
  expect(same, "tiles", what);
  if (!same) fprintf(stderr, "  got %d,%d %dx%d\n", rect.x, rect.y, rect.width, rect.height);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "picture_shape_test %s: %s\n", test, what);
}
