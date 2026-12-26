#ifndef FREETVBOX_RECORDING_PICTURES_READER_H
#define FREETVBOX_RECORDING_PICTURES_READER_H

#include <stdint.h>

#define RECORDING_PICTURE_WIDTH_LIMIT 480
#define RECORDING_PICTURE_HEIGHT_LIMIT 270
#define RECORDING_PICTURE_NOT_SHOWN (-1)

enum recording_picture_state {
  RECORDING_PICTURE_NONE,
  RECORDING_PICTURE_OUTSIDE,
  RECORDING_PICTURE_WAITING,
  RECORDING_PICTURE_LOADING,
  RECORDING_PICTURE_READY,
};

struct recording_picture_request {
  int64_t time_ms;
  int width;
  int height;
};

struct recording_pictures_source {
  int (*coming)(void);
  void (*damaged)(const char *recording);
};

int recording_pictures_reader_start(const struct recording_pictures_source *source);
void recording_pictures_reader_open(const char *recording, const char *recording_file,
  const char *pictures_file, int64_t start_ms);
void recording_pictures_reader_close(void);
enum recording_picture_state recording_pictures_read(
  const struct recording_picture_request *request, uint32_t *pixels, int64_t *shown_ms);
void recording_pictures_prepare(const struct recording_picture_request *request);

#endif
