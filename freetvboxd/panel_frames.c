#include <stdio.h>
#include "panel_frames.h"

static void start_run(struct panel_frames *run, const struct panel_frame *frame);
static void add_frame(struct panel_frames *run, const struct panel_frame *frame);
static int end_run(struct panel_frames *run, char *line, size_t size);

int panel_frames_add(struct panel_frames *run, const struct panel_frame *frame, char *line,
  size_t size) {
  if (!run->count) {
    if (frame->moving) start_run(run, frame);
    return 0;
  }
  const int belongs = frame->moving || frame->now_ms - run->last.now_ms <= PANEL_LAST_FRAME_MS;
  if (belongs) add_frame(run, frame);
  return frame->moving ? 0 : end_run(run, line, size);
}

static void start_run(struct panel_frames *run, const struct panel_frame *frame) {
  *run = (struct panel_frames){.count = 1, .started_ms = frame->now_ms, .last = *frame};
}

static void add_frame(struct panel_frames *run, const struct panel_frame *frame) {
  const uint32_t gap_ms = frame->now_ms - run->last.now_ms;
  const uint32_t refreshes = frame->refresh - run->last.refresh;
  if (gap_ms > run->longest_gap_ms) run->longest_gap_ms = gap_ms;
  if (refreshes > 1) run->held += refreshes - 1;
  run->count++;
  run->last = *frame;
}

static int end_run(struct panel_frames *run, char *line, size_t size) {
  const uint32_t steps = run->count - 1;
  const uint32_t spent_ms = run->last.now_ms - run->started_ms;
  run->count = 0;
  if (!steps || !spent_ms) return 0;
  snprintf(line, size, "FREETVBOXD UI PANEL FRAMES=%u FPS=%u MS=%u LONGEST_GAP_MS=%u HELD=%u "
    "LATE_BLITS=%u STALE_BUFFERS=%u UI_HEIGHT=%d", steps + 1, (steps * 1000 + spent_ms / 2) / spent_ms,
    spent_ms, run->longest_gap_ms, run->held, run->last.late_blits, run->last.stale_buffers,
    run->last.ui_height);
  return 1;
}
