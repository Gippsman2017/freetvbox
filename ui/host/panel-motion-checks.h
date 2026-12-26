#include "ui_banner_motion.h"

#define MOTION_FRAME_MS 20
#define MOTION_FRAMES 60
#define MOTION_CORNER ui_px(17)
#define MOTION_CORNER_LIMIT 26

static FILE *motion_film;
static int motion_film_frames;
static uint32_t still_corners[4][MOTION_CORNER_LIMIT * MOTION_CORNER_LIMIT];
static uint64_t motion_frame_pixels;

static void count_motion_frame(lv_event_t *event) {
  rendered_pixels = 0;
  count_rendered(event);
  if (rendered_pixels > motion_frame_pixels) motion_frame_pixels = rendered_pixels;
}

static void read_corner(const lv_area_t *panel, int corner, uint32_t *out) {
  const int left = corner % 2 ? panel->x2 - MOTION_CORNER + 1 : panel->x1;
  const int top = corner / 2 ? panel->y2 - MOTION_CORNER + 1 : panel->y1;
  for (int y = 0; y < MOTION_CORNER; y++) {
    for (int x = 0; x < MOTION_CORNER; x++) {
      out[y * MOTION_CORNER_LIMIT + x] = box_layer[(top + y) * WIDTH + left + x];
    }
  }
}

static void keep_still_corners(void) {
  struct ui_banner_parts parts;
  ui_banner_parts(&parts);
  memset(still_corners, 0, sizeof still_corners);
  for (int i = 0; i < 4; i++) read_corner(&parts.panel, i, still_corners[i]);
}

static int same_corners(const lv_area_t *panel) {
  static uint32_t seen[MOTION_CORNER_LIMIT * MOTION_CORNER_LIMIT];
  for (int i = 0; i < 4; i++) {
    memset(seen, 0, sizeof seen);
    read_corner(panel, i, seen);
    if (!memcmp(seen, still_corners[i], sizeof seen)) continue;
    for (int at = 0; at < MOTION_CORNER_LIMIT * MOTION_CORNER_LIMIT; at++) {
      if (seen[at] == still_corners[i][at]) continue;
      printf("Corner %d differs at %d,%d: %08x, still %08x\n", i, at % MOTION_CORNER_LIMIT,
        at / MOTION_CORNER_LIMIT, seen[at], still_corners[i][at]);
      break;
    }
    return 0;
  }
  return 1;
}

static void film_frame(void) {
  if (!motion_film) return;
  fwrite(composed_frame(), 4, (size_t)(WIDTH * HEIGHT), motion_film);
  motion_film_frames++;
}

static void next_motion_frame(lv_display_t *display) {
  lv_obj_update_layout(lv_screen_active());
  motion_frame_pixels = 0;
  fake_ms += MOTION_FRAME_MS;
  lv_timer_handler();
  lv_refr_now(display);
  film_frame();
}

static int early_hint(const struct ui_banner_pose *before) {
  const struct ui_banner_pose *now = ui_banner_motion_now();
  const struct ui_banner_pose *goal = ui_banner_motion_goal();
  if (now->height == goal->height && now->details == goal->details) return 0;
  for (int i = 0; i < UI_BANNER_HINTS; i++) if (now->hint_opa[i] > before->hint_opa[i]) return 1;
  return now->bar_opa > before->bar_opa;
}

static int hint_jumped(const struct ui_banner_pose *before) {
  const struct ui_banner_pose *now = ui_banner_motion_now();
  if (now->details != before->details) return 0;
  for (int i = 0; i < UI_BANNER_HINTS; i++) {
    const int step = abs(now->hint_place[i] - before->hint_place[i]);
    if (before->hint_opa[i] && now->hint_opa[i] && step > ui_px(12)) return 1;
  }
  return 0;
}

static int same_places(const struct ui_banner_pose *before) {
  const struct ui_banner_pose *now = ui_banner_motion_now();
  return now->height == before->height && now->details == before->details &&
    !memcmp(now->hint_place, before->hint_place, sizeof now->hint_place);
}

static void expect_motion(int passed, const char *name, const char *what) {
  char message[160];
  snprintf(message, sizeof message, "panel motion: %s, %s", name, what);
  expect(passed, message);
}

static void watch_motion(lv_display_t *display, const char *name, int text_stays) {
  struct ui_banner_parts first;
  struct ui_banner_parts last;
  struct ui_banner_parts now;
  int turned = 0;
  int warped = 0;
  int lifted = 0;
  int early = 0;
  int jumped = 0;
  int slid = 0;
  int moves = 0;
  int named = 0;
  uint64_t most_moving = 0;
  uint64_t most_fading = 0;
  ui_banner_parts(&first);
  last = first;
  for (int i = 0; i < MOTION_FRAMES; i++) {
    const struct ui_banner_pose before = *ui_banner_motion_now();
    next_motion_frame(display);
    if (!ui_banner_parts(&now)) break;
    named += scene_is_panel(ui_animation_scene());
    const int goal = ui_banner_motion_goal()->height;
    const int step = lv_area_get_height(&now.panel) - lv_area_get_height(&last.panel);
    moves += step != 0;
    turned += step * (goal - lv_area_get_height(&last.panel)) < 0;
    lifted += now.panel.y2 != first.panel.y2;
    warped += !same_corners(&now.panel);
    early += early_hint(&before);
    jumped += hint_jumped(&before);
    slid += now.name.y1 != first.name.y1 || (now.bar_shown && now.bar.y1 != first.bar.y1);
    uint64_t *most = same_places(&before) ? &most_fading : &most_moving;
    if (i && motion_frame_pixels > *most) *most = motion_frame_pixels;
    last = now;
  }
  printf("Panel motion, %s: %d to %d high in %d frames, most redrawn %llu pixels in a "
    "move and %llu in a fade\n", name,
    (int)lv_area_get_height(&first.panel), (int)lv_area_get_height(&last.panel), moves,
    (unsigned long long)most_moving,
    (unsigned long long)most_fading);
  expect_motion(named && !ui_animation_scene(), name,
    "it is the \"panel\" frame scene until it rests");
  expect_motion(!turned, name, "the height only moves toward its goal");
  expect_motion(!lifted, name, "the lower edge stays");
  expect_motion(!warped, name, "the corners keep their shape");
  expect_motion(!early, name, "nothing fades in before the height is reached");
  expect_motion(!jumped, name, "no hint jumps");
  expect_motion(!text_stays || !slid, name, "the text and the bar stay on the lower edge");
  expect_motion(last.panel.y1 == last.panel.y2 + 1 - ui_banner_motion_goal()->height, name,
    "the panel reaches its height");
}

static void caption_film(const char *text) {
  if (motion_film) printf("CAPTION %d %s\n", motion_film_frames, text);
}

static void rest_on_film(lv_display_t *display, int ms) {
  for (int spent = 0; motion_film && spent < ms; spent += MOTION_FRAME_MS) next_motion_frame(display);
}

static void set_motion_mark(int recording) {
  const struct ui_guide_mark mark = {9102, UI_GUIDE_RECORDING, 0};
  ui_set_guide_marks(&mark, recording);
  ui_handle_key(UI_KEY_OK);
}

static void set_motion_shift(int shifted, int paused) {
  ui_player_set_timeshift(&(struct ui_timeshift){.ready = 1, .shifted = shifted,
    .paused = paused, .speed = 1, .behind_seconds = shifted ? 754 : 0,
    .buffered_seconds = shifted ? 1800 : 0});
}

static void start_motion_channel(lv_display_t *display) {
  static const struct ui_channel channels[] = {
    {2, "ABC TV", "Now: ABC News at Seven", "", "", UI_DEFINITION_SD, AIRING(12, 30)},
    {10, "10 HD", "Now: Big Wave Season", "", "", UI_DEFINITION_HD,
      AIRING_TIMES(32, 60), 0, UI_RATING_PG, 0, 0, 0, 0},
  };
  static const struct ui_audio_choices none = {1, 0, 0, {"English"}, 1};
  live_info_build_guide();
  show_clock(SAMPLE_NOW, 0);
  ui_set_channel_filter(UI_CHANNEL_FILTER_ALL);
  ui_set_channels(channels, 2);
  ui_set_guide(&live_record_guide);
  ui_set_guide_marks(NULL, 0);
  ui_player_set_audio_choices(&none);
  ui_watch_channel(10);
  ui_player_update(UI_PLAYER_PLAYING, "");
  const int height = ui_banner_motion_now()->height;
  expect(height == ui_banner_motion_goal()->height, "panel motion: the first frame has its height");
  next_motion_frame(display);
  keep_still_corners();
}

static void walk_hint_motion(lv_display_t *display) {
  static const struct ui_audio_choices with_subtitles = {1, 0, 1, {"English"}, 1};
  caption_film("Live TV that records, with 3 hints");
  set_motion_mark(1);
  watch_motion(display, "a recording begins", 1);
  rest_on_film(display, 800);
  caption_film("Subtitles arrives late as the fourth hint");
  ui_player_set_audio_choices(&with_subtitles);
  watch_motion(display, "late subtitles", 1);
  rest_on_film(display, 800);
  caption_film("The recording stops");
  set_motion_mark(0);
  watch_motion(display, "a recording stops", 1);
  rest_on_film(display, 600);
}

static void walk_bar_motion(lv_display_t *display) {
  caption_film("Live pause brings the bar");
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  set_motion_shift(1, 1);
  watch_motion(display, "live pause", 1);
  rest_on_film(display, 800);
  set_motion_shift(1, 0);
  ui_handle_key(UI_KEY_OK);
  watch_motion(display, "behind live", 1);
  caption_film("Behind live, a recording begins: bar and 4 hints");
  set_motion_mark(1);
  watch_motion(display, "a fourth hint above the bar", 1);
  rest_on_film(display, 1000);
  caption_film("The recording stops: the panel shrinks");
  set_motion_mark(0);
  watch_motion(display, "a fourth hint leaves", 1);
  rest_on_film(display, 600);
}

static int is_live_dot(int x, int y) {
  return (composed_frame()[y * WIDTH + x] & 0xffffff) == COLOUR_PRIMARY;
}

static void check_live_dot(void) {
  struct ui_banner_parts parts;
  expect(ui_banner_parts(&parts), "live dot: the panel shows");
  const int y = (parts.detail.y1 + parts.detail.y2) / 2;
  int left = parts.panel.x1;
  while (left < parts.detail.x1 && !is_live_dot(left, y)) left++;
  int right = left;
  while (right < parts.detail.x1 && is_live_dot(right, y)) right++;
  const int gap = parts.detail.x1 - right;
  printf("Live dot: %d to %d, name from %d, text %d after it\n", left, right, parts.name.x1, gap);
  expect(right > left && abs(left - parts.name.x1) <= 1, "live dot: it starts under the name");
  expect(gap == LIVE_DOT_GAP, "live dot: the text has its approved distance");
}

static void walk_turned_motion(lv_display_t *display) {
  set_motion_mark(1);
  for (int i = 0; i < 5; i++) next_motion_frame(display);
  set_motion_mark(0);
  watch_motion(display, "a change in the middle", 1);
  set_motion_shift(0, 0);
  watch_motion(display, "live again", 1);
  check_live_dot();
  if (getenv("FREETVBOX_LIVE_DOT")) capture_after(display, getenv("FREETVBOX_LIVE_DOT"), "live-dot", 0);
  set_motion_mark(0);
  watch_motion(display, "the programme again", 1);
}

static void walk_details_motion(lv_display_t *display) {
  caption_film("The details open");
  ui_set_guide(&live_record_guide);
  ui_handle_key(UI_KEY_INFO);
  live_info_deliver(0);
  if (!ui_live_details_showing()) ui_handle_key(UI_KEY_INFO);
  watch_motion(display, "details open", 0);
  expect(ui_live_details_showing(), "panel motion: the details are open");
  rest_on_film(display, 1200);
  caption_film("The details close");
  ui_handle_key(UI_KEY_BACK);
  watch_motion(display, "details close", 0);
  rest_on_film(display, 600);
  ui_handle_key(UI_KEY_INFO);
  watch_motion(display, "details open again", 0);
  ui_handle_key(UI_KEY_PLAY_PAUSE);
  set_motion_shift(1, 1);
  watch_motion(display, "a pause with the details open", 0);
  set_motion_shift(0, 0);
  watch_motion(display, "live after the pause", 1);
}

static void film_recording(lv_display_t *display) {
  if (!motion_film) return;
  ui_handle_key(UI_KEY_STOP);
  load_samples();
  rest_on_film(display, 600);
  caption_film("A recording opens with its bar");
  open_panel_resumed();
  rest_on_film(display, 700);
  ui_player_update(UI_PLAYER_PLAYING, "");
  rest_on_film(display, 800);
  for (int i = 1; i < 4; i++) {
    ui_player_set_progress(2621 + i, 6900);
    rest_on_film(display, 1000);
  }
}

static int check_panel_motion(lv_display_t *display) {
  const int before = failures;
  const char *film = getenv("FREETVBOX_PANEL_FILM");
  motion_film = film ? fopen(film, "wb") : NULL;
  lv_display_add_event_cb(display, count_motion_frame, LV_EVENT_RENDER_START, NULL);
  start_motion_channel(display);
  walk_hint_motion(display);
  walk_bar_motion(display);
  if (!motion_film) walk_turned_motion(display);
  else {
    set_motion_shift(0, 0);
    ui_handle_key(UI_KEY_OK);
    rest_on_film(display, 1000);
  }
  walk_details_motion(display);
  film_recording(display);
  lv_display_remove_event_cb_with_user_data(display, count_motion_frame, NULL);
  if (motion_film) fclose(motion_film);
  motion_film = NULL;
  ui_handle_key(UI_KEY_STOP);
  return failures > before;
}
