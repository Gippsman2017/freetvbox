static FILE *open_film(const char *directory, const char *name) {
  char command[1024];
  snprintf(command, sizeof command, "ffmpeg -v error -y -f rawvideo -pix_fmt bgra -s %dx%d -r 50 "
    "-i - -vf scale=out_color_matrix=bt709:out_range=tv,format=yuv420p -c:v libx264 -preset slow "
    "-crf 14 -profile:v high -colorspace bt709 -color_primaries bt709 -color_trc bt709 "
    "-color_range tv -movflags +faststart -an %s/%s.mp4", WIDTH, HEIGHT, directory, name);
  return popen(command, "w");
}

static void film_for(lv_display_t *display, FILE *film, int length_ms) {
  for (int elapsed = 0; film && elapsed < length_ms; elapsed += 20) {
    kids_intro_frame(display);
    fwrite(box_layer, 1, SCREEN_BYTES, film);
  }
}

static void film_pin(lv_display_t *display, FILE *film, const char *pin) {
  for (; *pin; pin++) {
    ui_handle_key((enum ui_key)(UI_KEY_DIGIT_0 + *pin - '0'));
    film_for(display, film, 350);
  }
}

static void record_pin_wait(lv_display_t *display, const char *directory) {
  const struct ui_settings_lock_handlers handlers = {
    host_lock_check, host_lock_wait, host_lock_set, host_lock_clear,
  };
  ui_set_settings_lock_handlers(&handlers);
  host_lock_set("1234");
  ui_set_settings_lock(1);
  unlock_from_live_tv();
  FILE *film = open_film(directory, "pin-wait-tv");
  film_for(display, film, 900);
  film_pin(display, film, "9999");
  film_for(display, film, UI_PIN_CHECK_MS + 1400);
  film_pin(display, film, "1234");
  film_for(display, film, UI_PIN_CHECK_MS + 1400);
  expect(film && !pclose(film) && !ui_pin_showing(), "PIN wait: the film is made");
}
