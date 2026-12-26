#include <string.h>
#include <libavutil/time.h>
#include "key_search.h"

#define FIRST_STEP_US 1000000
#define UNSETTLED_US 500000
#define SEARCH_US 4000000
#define SEARCH_BYTES (128LL * 1024 * 1024)

static int seeks_to_any_picture(const AVFormatContext *input);
static int is_transport_stream(const AVFormatContext *input);
static int is_matroska(const AVFormatContext *input);
static void pass_picture(struct key_search *search, int64_t decode_us);
static int at_start(const struct key_search *search);
static int64_t pass_begins(const struct key_search *search);
static int spent(const struct key_search *search);
static void give_up(struct key_search *search);

int key_search_keeps_byte(const AVFormatContext *input) {
  return input->pb && input->pb->seekable && is_transport_stream(input);
}

int key_search_none_after(const AVFormatContext *input, int stream, int64_t us) {
  if (!is_matroska(input)) return 0;
  AVStream *looked_in = input->streams[stream];
  const int64_t place = av_rescale_q(us, AV_TIME_BASE_Q, looked_in->time_base);
  return avformat_index_get_entries_count(looked_in) > 0 &&
    !avformat_index_get_entry_from_timestamp(looked_in, place, 0);
}

int key_search_go_to_byte(AVFormatContext *input, int64_t byte) {
  return avformat_seek_file(input, -1, byte, byte, byte, AVSEEK_FLAG_BYTE) < 0;
}

void key_search_go(AVFormatContext *input, int64_t place_us) {
  if (avformat_seek_file(input, -1, INT64_MIN, place_us, place_us, 0) < 0) {
    av_seek_frame(input, -1, place_us, AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY);
  }
}

void key_search_begin(struct key_search *search, AVFormatContext *input, int64_t start_us,
  int64_t place_us) {
  *search = (struct key_search){.input = input, .active = seeks_to_any_picture(input),
    .place_us = place_us, .start_us = start_us, .from_us = AV_NOPTS_VALUE,
    .searched_us = place_us + 1, .ends_at_us = av_gettime_relative() + SEARCH_US};
  if (!search->active) return;
  search->reads_until = input->pb->bytes_read + SEARCH_BYTES;
  key_search_back(search);
}

int key_search_refuses(struct key_search *search, int key_before_place, int64_t decode_us) {
  if (!search->active) return 0;
  if (decode_us < pass_begins(search) + UNSETTLED_US && !at_start(search)) return 1;
  if (key_before_place) return 0;
  pass_picture(search, decode_us);
  return 1;
}

int key_search_ends(struct key_search *search) {
  if (!search->active || !spent(search)) return 0;
  give_up(search);
  return 1;
}

void key_search_back(struct key_search *search) {
  if (at_start(search) || spent(search)) {
    give_up(search);
    return;
  }
  if (search->from_us != AV_NOPTS_VALUE && search->from_us < search->searched_us) {
    search->searched_us = search->from_us;
  }
  search->from_us = AV_NOPTS_VALUE;
  search->step_us = search->step_us * 2 + FIRST_STEP_US;
  if (!at_start(search)) key_search_go(search->input, pass_begins(search));
  else if (key_search_go_to_byte(search->input, 0)) give_up(search);
}

static int seeks_to_any_picture(const AVFormatContext *input) {
  return input->pb && input->pb->seekable &&
    (is_transport_stream(input) || !strcmp(input->iformat->name, "mpeg"));
}

static int is_transport_stream(const AVFormatContext *input) {
  return !strcmp(input->iformat->name, "mpegts");
}

static int is_matroska(const AVFormatContext *input) {
  return !strncmp(input->iformat->name, "matroska", strlen("matroska"));
}

static void pass_picture(struct key_search *search, int64_t decode_us) {
  if (decode_us == AV_NOPTS_VALUE) return;
  if (search->from_us == AV_NOPTS_VALUE) search->from_us = decode_us;
  if (decode_us >= search->searched_us) key_search_back(search);
}

static int at_start(const struct key_search *search) {
  return search->step_us && pass_begins(search) <= search->start_us;
}

static int64_t pass_begins(const struct key_search *search) {
  return search->place_us - search->step_us - UNSETTLED_US;
}

static int spent(const struct key_search *search) {
  return av_gettime_relative() >= search->ends_at_us ||
    search->input->pb->bytes_read >= search->reads_until;
}

static void give_up(struct key_search *search) {
  search->active = 0;
  key_search_go(search->input, search->place_us);
}
