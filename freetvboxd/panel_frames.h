#ifndef FREETVBOX_PANEL_FRAMES_H
#define FREETVBOX_PANEL_FRAMES_H

#include <stddef.h>
#include <stdint.h>

#define PANEL_LAST_FRAME_MS 100

struct panel_frame {
  int moving;
  int ui_height;
  uint32_t now_ms;
  uint32_t refresh;
  uint32_t late_blits;
  uint32_t stale_buffers;
};

struct panel_frames {
  uint32_t count;
  uint32_t held;
  uint32_t longest_gap_ms;
  uint32_t started_ms;
  struct panel_frame last;
};

int panel_frames_add(struct panel_frames *run, const struct panel_frame *frame, char *line,
  size_t size);

#endif
