#ifndef FREETVBOX_MEDIA_HELPER_H
#define FREETVBOX_MEDIA_HELPER_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define MEDIA_HELPER_NAME "freetvbox-media"
#define MEDIA_HELPER_LEAD_MS 2000
#define MEDIA_HELPER_CHOOSE_AUDIO (-1)
#define MEDIA_HELPER_NO_SUBTITLES (-1)
#define MEDIA_HELPER_FACTS_BYTES 32768

extern const char media_helper_sha256[];

struct media_helper_input {
  int file;
  const char *address;
  const char *host;
  int public_only;
  const char *refused_host;
};

struct media_helper_play {
  struct media_helper_input input;
  int output;
  int lines;
  int64_t from_ms;
  int64_t after_ms;
  int64_t at_byte;
  int audio;
  int subtitle;
  int sound_only;
};

void media_helper_prepare(const char *data_directory, const char *next_directory);
int media_helper_place_from(const char *directory);
int media_helper_ready(void);
int media_helper_probe(const struct media_helper_input *input, char *facts, size_t size);
int media_helper_servers(char *out, size_t size);
int media_helper_browse(const char *control, const char *host, const char *object, int one_item,
  char *out, size_t size);
int media_helper_picture(const struct media_helper_input *input, int width, int height, void *out,
  size_t size, size_t *used);
int media_helper_text(const struct media_helper_input *input, void *out, size_t size,
  size_t *used);
int media_helper_subtitles(const struct media_helper_input *input, void *out, size_t size,
  size_t *used);
pid_t media_helper_exfat(const char *device, const char *folder);
pid_t media_helper_play(const struct media_helper_play *play);
pid_t media_helper_lines(int input, int output);
void media_helper_stop(pid_t child);
int media_helper_wait(pid_t child);

#endif
