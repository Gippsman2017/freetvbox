#ifndef FREETVBOX_MEDIA_KEY_SEARCH_H
#define FREETVBOX_MEDIA_KEY_SEARCH_H

#include <stdint.h>
#include <libavformat/avformat.h>

struct key_search {
  AVFormatContext *input;
  int active;
  int64_t place_us;
  int64_t start_us;
  int64_t step_us;
  int64_t from_us;
  int64_t searched_us;
  int64_t ends_at_us;
  int64_t reads_until;
};

int key_search_keeps_byte(const AVFormatContext *input);
int key_search_none_after(const AVFormatContext *input, int stream, int64_t us);
int key_search_go_to_byte(AVFormatContext *input, int64_t byte);
void key_search_go(AVFormatContext *input, int64_t place_us);
void key_search_begin(struct key_search *search, AVFormatContext *input, int64_t start_us,
  int64_t place_us);
int key_search_refuses(struct key_search *search, int key_before_place, int64_t decode_us);
int key_search_ends(struct key_search *search);
void key_search_back(struct key_search *search);

#endif
