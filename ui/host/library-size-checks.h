#define LARGE_LIBRARY 900
#define LARGE_LIBRARY_LIMIT_MS 60

static struct ui_recording large_library[LARGE_LIBRARY];

static void fill_large_library(void) {
  for (int i = 0; i < LARGE_LIBRARY; i++) {
    struct ui_recording *made = &large_library[i];
    *made = (struct ui_recording){.start_time = SAMPLE_NOW - 86400LL * (i + 1),
      .duration_seconds = 1800, .size_bytes = 1000000000};
    snprintf(made->title, sizeof made->title, i == LARGE_LIBRARY - 1 ? "Oldest of all"
      : "Harbour Patrol %d", i % 60);
    snprintf(made->uuid, sizeof made->uuid, "large-%d", i);
    snprintf(made->path, sizeof made->path, "/recordings/large-%d.ts", i);
  }
}

static double set_library_ms(const struct ui_recording *recordings, int count, int is_deleted) {
  struct timespec began;
  struct timespec ended;
  clock_gettime(CLOCK_MONOTONIC, &began);
  if (is_deleted) ui_set_deleted_recordings(recordings, count);
  else ui_set_recordings(recordings, count);
  clock_gettime(CLOCK_MONOTONIC, &ended);
  return (double)(ended.tv_sec - began.tv_sec) * 1e3 +
    (double)(ended.tv_nsec - began.tv_nsec) / 1e6;
}

static void check_library_size(lv_display_t *display, const char *directory) {
  load_samples();
  fill_large_library();
  ui_open_place(UI_PLACE_RECORDINGS);
  run_for(500);
  const double took_ms = set_library_ms(large_library, LARGE_LIBRARY, 0);
  run_for(500);
  capture(display, directory, "library-900");
  printf("library size: %d recordings in %.1f ms\n", LARGE_LIBRARY, took_ms);
  expect(took_ms < LARGE_LIBRARY_LIMIT_MS, "library size: 900 recordings are listed quickly");
  expect(ui_recordings_find("large-0") && ui_recordings_find("large-899"),
    "library size: the newest and the oldest of 900 recordings are both listed");
  ui_handle_key(UI_KEY_UP);
  run_for(500);
  capture(display, directory, "library-900-end");
  load_samples();
  rest_on_live_list();
}
