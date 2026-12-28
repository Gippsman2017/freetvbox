#define END_ROUNDS 2

static void end_reached(void) {
  ui_player_update(UI_PLAYER_IDLE, "");
  ui_recording_ended();
}

static void watch_from_recordings(int index) {
  if (ui_watching()) press(UI_KEY_STOP, 1);
  ui_watch_recording_from_web(index);
  ui_player_update(UI_PLAYER_PLAYING, "");
  run_for(3000);
  stop_count = 0;
  started_recording = -1;
}

static void check_end_with_no_next_episode(void) {
  const int muriel = up_next_index("Muriel's Wedding", "");
  const int length = sample_recordings[muriel].duration_seconds;
  for (int round = 0; round < END_ROUNDS; round++) {
    watch_from_recordings(muriel);
    ui_player_set_progress(length - 1, length);
    expect(ui_watching(), "end: the recording plays to its last picture");
    end_reached();
    expect(!ui_watching() && ui_recordings_page_showing(), "end: the Recordings list shows");
    expect(stop_count == 1, "end: the player is stopped once");
    end_reached();
    expect(stop_count == 1, "end: a second end changes nothing");
  }
}

static void check_end_goes_where_stop_goes(void) {
  const int muriel = up_next_index("Muriel's Wedding", "");
  ui_show_home();
  press(UI_KEY_MENU, 1);
  ui_watch_recording(muriel, UI_RECORDING_PLAY);
  press(UI_KEY_STOP, 1);
  const int after_stop = ui_recordings_page_showing();
  ui_show_home();
  press(UI_KEY_MENU, 1);
  ui_watch_recording(muriel, UI_RECORDING_PLAY);
  end_reached();
  expect(!ui_watching() && ui_recordings_page_showing() == after_stop,
    "end: the same page as after Stop");
}

static void check_end_under_the_card(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  const int ep7 = up_next_index("Gogglebox Australia", "Episode 7 of Season 23");
  for (int round = 0; round < END_ROUNDS; round++) {
    up_next_watch(ep6);
    run_for(3000);
    end_reached();
    expect(ui_up_next_counting() && ui_watching(), "end: the card counts on after the end");
    run_for(8000);
    expect(started_recording == ep7 && ui_watching(), "end: the next episode plays");
    up_next_watch(ep6);
    end_reached();
    press(UI_KEY_BACK, 1);
    expect(!ui_up_next_showing() && !ui_watching(), "end: Back after the end leaves");
    up_next_watch(ep6);
    press(UI_KEY_BACK, 1);
    expect(ui_watching(), "end: Back before the end plays the last seconds");
    end_reached();
    expect(!ui_watching(), "end: and then the end leaves");
    run_for(12000);
    expect(started_recording == -1, "end: nothing plays after that");
  }
}

static void check_end_before_the_card(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  const int ep7 = up_next_index("Gogglebox Australia", "Episode 7 of Season 23");
  const int length = sample_recordings[ep6].duration_seconds;
  for (int round = 0; round < END_ROUNDS; round++) {
    watch_from_recordings(ep6);
    ui_player_set_progress(length - 5, length);
    expect(!ui_up_next_showing(), "end: no card five seconds before the length");
    end_reached();
    expect(ui_up_next_counting() && ui_watching(), "end: an end after a skip offers the next one");
    run_for(11000);
    expect(started_recording == ep7, "end: and plays it");
    watch_from_recordings(ep6);
    ui_player_set_progress(length / 2, length);
    end_reached();
    expect(!ui_up_next_showing() && !ui_watching(), "end: a stop in the middle offers nothing");
    expect(started_recording == -1, "end: and plays nothing");
  }
}

static void check_end_under_a_card_that_waits(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  const int ep7 = up_next_index("Gogglebox Australia", "Episode 7 of Season 23");
  ui_set_play_next_episode(0);
  for (int round = 0; round < END_ROUNDS; round++) {
    up_next_watch(ep6);
    run_for(UP_NEXT_WAIT_SECONDS * 1000 + 5000);
    expect(ui_up_next_showing(), "end: the card waits while the picture is still there");
    end_reached();
    run_for(UP_NEXT_WAIT_SECONDS * 1000 - 5000);
    expect(ui_up_next_showing() && ui_watching(), "end: the card waits for a minute");
    run_for(6000);
    expect(!ui_up_next_showing() && !ui_watching(), "end: then the menu shows");
    expect(started_recording == -1, "end: and nothing plays");
    up_next_watch(ep6);
    end_reached();
    press(UI_KEY_OK, 1);
    expect(started_recording == ep7 && ui_watching(), "end: OK in that minute plays the next one");
    end_reached();
    expect(!ui_watching(), "end: an end far from the last seconds leaves too");
  }
  ui_set_play_next_episode(1);
}

static void check_end_when_the_next_episode_goes(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  up_next_watch(ep6);
  end_reached();
  for (int i = 0; i < sample_recording_count; i++) {
    if (!strcmp(sample_recordings[i].title, "Gogglebox Australia")) sample_recordings[i].watched = 1;
  }
  ui_set_recordings(sample_recordings, sample_recording_count);
  expect(!ui_up_next_showing() && !ui_watching(), "end: no card left, so the menu shows");
  load_sample_recordings();
}

static void check_end_then_pause_from_elsewhere(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  for (int round = 0; round < END_ROUNDS; round++) {
    ui_set_play_next_episode(round);
    up_next_watch(ep6);
    end_reached();
    expect(ui_up_next_showing(), "end: the card shows after the end");
    expect(ui_playback(UI_PLAYBACK_PAUSE) && !ui_watching() && !ui_up_next_showing(),
      "end: Pause by voice after the end leaves");
    up_next_watch(ep6);
    end_reached();
    ui_set_paused(1);
    expect(!ui_watching() && !ui_up_next_showing(), "end: Pause from the web app leaves too");
    run_for(12000);
    expect(started_recording == -1, "end: and nothing plays");
    up_next_watch(ep6);
    ui_set_paused(1);
    expect(ui_watching() && !ui_up_next_showing(), "end: Pause before the end stays");
    press(UI_KEY_STOP, 1);
  }
  ui_set_play_next_episode(1);
}

static void check_end_with_an_old_list(void) {
  const int ep6 = up_next_index("Gogglebox Australia", "Episode 6 of Season 23");
  sample_recordings[ep6].recording_now = 1;
  ui_set_recordings(sample_recordings, sample_recording_count);
  for (int round = 0; round < END_ROUNDS; round++) {
    up_next_watch(ep6);
    expect(!ui_up_next_showing(), "end: no card while the recorder works");
    end_reached();
    expect(ui_up_next_counting() && ui_watching(),
      "end: the card shows at the real end, also when the list is old");
    press(UI_KEY_STOP, 1);
  }
  load_sample_recordings();
}

static void check_end_of_other_things(void) {
  ui_show_home();
  watch_from_live_list(0);
  stop_count = 0;
  ui_recording_ended();
  expect(ui_watching() && !stop_count, "end: live TV plays on");
  press(UI_KEY_STOP, 1);
  watch_from_recordings(up_next_index("Muriel's Wedding", ""));
  ui_player_update(UI_PLAYER_PAUSED, "");
  press(UI_KEY_BLUE, 1);
  expect(ui_help_showing(), "end: help is open");
  end_reached();
  expect(!ui_watching() && !ui_help_showing(), "end: help closes with the recording");
  watch_from_recordings(up_next_index("Muriel's Wedding", ""));
  expect(ui_watching() && !ui_recording_over(), "end: the next Play starts with no old end");
  press(UI_KEY_STOP, 1);
  ui_show_home();
}

static void check_recording_end(void) {
  check_end_with_no_next_episode();
  check_end_goes_where_stop_goes();
  check_end_under_the_card();
  check_end_before_the_card();
  check_end_under_a_card_that_waits();
  check_end_when_the_next_episode_goes();
  check_end_then_pause_from_elsewhere();
  check_end_with_an_old_list();
  check_end_of_other_things();
}
