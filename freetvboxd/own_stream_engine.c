#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include "media_helper.h"
#include "own_stream_engine.h"

#define PICTURE_MAGIC "FTVP"
#define PIXEL_BYTES 4
#define HOST_TEXT 64

struct picture_header {
  char magic[4];
  uint32_t width;
  uint32_t height;
};

static void (*read_home)(char *out, size_t size);

static struct media_helper_input input_of(const char *address, char home[HOST_TEXT]);

void own_stream_engine_use_home(void (*read)(char *out, size_t size)) {
  read_home = read;
}

int own_stream_engine_ready(void) {
  return media_helper_ready();
}

int own_stream_engine_probe(const char *address, char *facts, size_t size) {
  char home[HOST_TEXT];
  const struct media_helper_input input = input_of(address, home);
  return media_helper_probe(&input, facts, size);
}

int own_stream_engine_text(const char *address, char *out, size_t size) {
  char home[HOST_TEXT];
  const struct media_helper_input input = input_of(address, home);
  size_t used = 0;
  if (media_helper_text(&input, out, size - 1, &used) || !used) return -1;
  out[used] = 0;
  return strlen(out) == used ? 0 : -1;
}

pid_t own_stream_engine_play(const char *address, int sound_only, int output, int lines) {
  char home[HOST_TEXT];
  const struct media_helper_play play = {
    .input = input_of(address, home), .output = output, .lines = lines,
    .audio = MEDIA_HELPER_CHOOSE_AUDIO, .subtitle = MEDIA_HELPER_NO_SUBTITLES,
    .sound_only = sound_only,
  };
  return media_helper_play(&play);
}

int own_stream_engine_picture(int file, int width, int height, struct picture *out) {
  memset(out, 0, sizeof *out);
  const size_t room = sizeof(struct picture_header) +
    (size_t)width * (size_t)height * PIXEL_BYTES;
  unsigned char *bytes = malloc(room);
  if (!bytes) return -1;
  const struct media_helper_input input = {.file = file, .public_only = 1};
  size_t used = 0;
  struct picture_header header = {0};
  const int failed = media_helper_picture(&input, width, height, bytes, room, &used);
  if (!failed && used >= sizeof header) memcpy(&header, bytes, sizeof header);
  const int whole = !memcmp(header.magic, PICTURE_MAGIC, sizeof header.magic) && header.width &&
    header.height && header.width <= (uint32_t)width && header.height <= (uint32_t)height &&
    used == sizeof header + (size_t)header.width * header.height * PIXEL_BYTES;
  if (!whole) {
    free(bytes);
    return -1;
  }
  memmove(bytes, bytes + sizeof header, used - sizeof header);
  *out = (struct picture){(int)header.width, (int)header.height, (uint32_t *)(void *)bytes};
  return 0;
}

void own_stream_engine_stop(pid_t child) {
  media_helper_stop(child);
}

void own_stream_engine_watch(pid_t child) {
  siginfo_t ended;
  while (waitid(P_PID, (id_t)child, &ended, WEXITED | WNOWAIT) && errno == EINTR) continue;
}

int own_stream_engine_wait(pid_t child) {
  return media_helper_wait(child);
}

static struct media_helper_input input_of(const char *address, char home[HOST_TEXT]) {
  home[0] = 0;
  if (read_home) read_home(home, HOST_TEXT);
  return (struct media_helper_input){.file = -1, .address = address, .public_only = 1,
    .refused_host = home};
}
