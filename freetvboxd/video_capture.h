#ifndef FREETVBOX_VIDEO_CAPTURE_H
#define FREETVBOX_VIDEO_CAPTURE_H

#include <stdint.h>

struct video_capture {
  const uint8_t *pixels;
  unsigned pitch;
  int x;
  int y;
  int width;
  int height;
};

struct video_capture_source {
  void *decoder;
  int x;
  int y;
  int width;
  int height;
};

int video_capture_take(void *template_surface, int screen_width, int screen_height,
  struct video_capture *capture);
void video_capture_release(void);
void video_capture_hold(void);
void video_capture_let_go(void);
void video_capture_use_sources(const struct video_capture_source *sources, int count);

#endif
