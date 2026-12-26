#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "ui_kids_art.h"
#include "ui_kids_shelves.h"

#define CARD_WIDTH 297
#define CARD_HEIGHT 167
#define CARD_CORNER 16
#define CARD_PITCH 319
#define SHELF_PITCH 182
#define FIRST_SHELF_Y 110
#define FIRST_CARD_X 168
#define STRIP_X 150
#define STRIP_ROOM 10
#define RING_WIDTH 7
#define MARK_X 60
#define MARK_SIZE 72
#define MARK_ICON 40
#define BADGE_INSET 10
#define BADGE_WIDTH 89
#define BADGE_HEIGHT 60
#define BADGE_CORNER 12
#define BADGE_LOGO 88
#define LOCK_SIZE 66
#define PLAIN_ICON 53
#define PLAIN_GAP 7
#define PLAIN_PAD 20
#define NAME_LINES 2
#define LOCKED_NAME_LINES 3
#define NAME_SIZES 4
#define WHOLE_COLUMNS 3
#define ONE_COPY_FROM 5
#define CARD_LIMIT UI_KIDS_GAME_LIMIT
#define PICTURE_SLOTS 18
#define SLIDE_MS 220
#define KEY_TEXT 300
#define COLOUR_LOCKED 0x1c2630
#define PLAIN_COLOURS 6

enum picture_kind { PICTURE_NONE, PICTURE_PROGRAMME, PICTURE_GAME };

struct card {
  int number;
  int channel;
  int game;
  int locked;
  enum ui_kids_refusal refusal;
  int waiting;
  int plain_text;
  enum picture_kind picture;
  char id[UI_GAME_PATH_TEXT];
  char name[UI_LONG_TEXT];
  char title[UI_LONG_TEXT];
};

struct card_row {
  struct card cards[CARD_LIMIT];
  int count;
};

struct picture {
  char key[KEY_TEXT];
  uint32_t *pixels;
  lv_image_dsc_t image;
  unsigned used;
  int missing;
};

struct view {
  lv_obj_t *root;
  lv_obj_t *marks[UI_KIDS_SHELVES];
  lv_obj_t *strips[UI_KIDS_SHELVES];
  lv_obj_t *tracks[UI_KIDS_SHELVES];
  lv_obj_t *empty;
};

static const uint32_t plain_colours[PLAIN_COLOURS] = {
  0x7a4fc4, 0x2b6fb3, 0xb4532a, 0x2d7d5a, 0xa83f6f, 0x4a5fb8,
};
static const uint32_t mark_colours[UI_KIDS_SHELVES] = {
  COLOUR_BRAND_BLUE, COLOUR_BRAND_ORANGE, COLOUR_BRAND_YELLOW,
};
static const enum ui_kids_icon mark_icons[UI_KIDS_SHELVES] = {
  UI_KIDS_ICON_TV, UI_KIDS_ICON_RECORDING, UI_KIDS_ICON_GAME,
};

static const enum ui_kids_font name_fonts[NAME_SIZES] = {
  UI_KIDS_FONT_CARD, UI_KIDS_FONT_CARD_30, UI_KIDS_FONT_CARD_27, UI_KIDS_FONT_CARD_24,
};
static struct card_row rows[UI_KIDS_SHELVES];
static struct card_row gathered[UI_KIDS_SHELVES];
static struct view view;
static unsigned version;
static struct picture pictures[PICTURE_SLOTS];
static unsigned picture_clock;
static int drawn;
static char put_last[UI_KIDS_CHANNEL_LIMIT][UI_CHANNEL_UUID_SIZE];
static int put_last_count;
static int shelf;
static int columns[UI_KIDS_SHELVES];
static int scrolled[UI_KIDS_SHELVES];
static int offsets[UI_KIDS_SHELVES];
static int pictured[UI_KIDS_SHELVES];

static void build_view(lv_obj_t *root);
static void gather(void);
static void gather_channels(struct card_row *row);
static int goes_last(const struct card *card);
static void move_locked_last(struct card_row *row);
static int channel_with(const char *uuid);
static void gather_series(struct card_row *row);
static void gather_games(struct card_row *row);
static struct card *next_card(struct card_row *row);
static void replace_row(int which);
static void keep_focus(void);
static int nearest_row_with_cards(void);
static void note_turned_rows(void);
static int nearest_row_that_plays(void);
static void keep_place(int which);
static int endless(int which);
static int wrapped(int value, int size);
static int place_of(int which, int column);
static int copies(int which);
static void show_view(int focused);
static void fill_track(int which);
static void build_card(lv_obj_t *track, const struct card *card,
  int which);
static void add_picture(lv_obj_t *object, const struct picture *picture);
static void add_badge(lv_obj_t *object, int number);
static void add_locked(lv_obj_t *object, const struct card *card);
static void add_plain(lv_obj_t *object, const struct card *card,
  int which);
static void add_name(lv_obj_t *object, uint32_t colour, const char *text,
  int width, int lines);
static lv_obj_t *add_logo(lv_obj_t *parent, const lv_image_dsc_t *logo, int width);
static uint32_t plain_colour(const char *text);
static void show_focus(int focused);
static void slide_tracks(int animated);
static void slide(void *track, int32_t x);
static void put_track(int which, int x);
static int first_shelf_y(void);
static int in_reach(int which, int column);
static void picture_key(const struct card *card, char *out, size_t size);
static struct picture *find_picture(const struct card *card);
static struct picture *spare_picture(void);
static int load_picture(const struct card *card);
static const struct card *next_wanted_picture(void);
static void move_column(int step, int held);
static void move_shelf(int step);
static int playable_in(int which);
static void focus_column(int which, int column);
static void play_focused(void);
static int start_card(const struct card *card);
static const struct card *focused_card(void);

void ui_kids_shelves_create(lv_obj_t *layer) {
  build_view(layer);
}

void ui_kids_shelves_arrange(void) {
  put_last_count = 0;
  gather();
  const struct card_row *row = &gathered[UI_KIDS_SHELF_TV];
  for (int i = 0; i < row->count && put_last_count < UI_KIDS_CHANNEL_LIMIT; i++) {
    if (!row->cards[i].locked) continue;
    snprintf(put_last[put_last_count++], sizeof put_last[0], "%s", row->cards[i].id);
  }
}

void ui_kids_shelves_refresh(void) {
  gather();
  int changed = !drawn;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    const size_t size = (size_t)gathered[i].count * sizeof gathered[i].cards[0];
    if (drawn && rows[i].count == gathered[i].count && !memcmp(rows[i].cards, gathered[i].cards, size)) {
      continue;
    }
    replace_row(i);
    fill_track(i);
    changed = 1;
  }
  drawn = 1;
  if (!changed) return;
  version++;
  keep_focus();
  slide_tracks(0);
  show_view(1);
}

static void replace_row(int which) {
  char id[UI_GAME_PATH_TEXT] = "";
  const int place = rows[which].count ? place_of(which, columns[which]) : 0;
  if (columns[which] < rows[which].count) {
    snprintf(id, sizeof id, "%s", rows[which].cards[columns[which]].id);
  }
  memcpy(&rows[which], &gathered[which], sizeof rows[which]);
  const int last = rows[which].count ? rows[which].count - 1 : 0;
  if (columns[which] > last) columns[which] = last;
  for (int column = 0; column < rows[which].count; column++) {
    if (!strcmp(rows[which].cards[column].id, id)) columns[which] = column;
  }
  scrolled[which] = columns[which] - place;
}

void ui_kids_shelves_redraw(void) {
  drawn = 0;
}

void ui_kids_shelves_retry_pictures(void) {
  for (int i = 0; i < PICTURE_SLOTS; i++) if (pictures[i].missing) pictures[i].key[0] = 0;
}

void ui_kids_shelves_load_pictures(void) {
  const struct card *card = next_wanted_picture();
  if (!card) return;
  const int replaced = load_picture(card);
  version++;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    const int holds_card = card >= rows[i].cards && card < rows[i].cards + CARD_LIMIT;
    if (!holds_card && !replaced) continue;
    fill_track(i);
  }
  show_focus(1);
}

int ui_kids_shelves_empty(void) {
  int cards = 0;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) cards += rows[i].count;
  return drawn && !cards;
}

unsigned ui_kids_shelves_version(void) {
  return version;
}

void ui_kids_shelves_rest(void) {
  slide_tracks(0);
}

void ui_kids_shelves_ring(int shown) {
  show_focus(shown);
}

int ui_kids_shelves_pictures_waiting(void) {
  return next_wanted_picture() != NULL;
}

int ui_kids_shelves_cards_drawn(enum ui_kids_shelf which) {
  return (int)lv_obj_get_child_count(view.tracks[which]);
}

int ui_kids_shelves_card_x(enum ui_kids_shelf which, int column) {
  lv_obj_t *track = view.tracks[which];
  if (column < 0 || column >= (int)lv_obj_get_child_count(track)) return 0;
  return lv_obj_get_style_x(track, 0) + lv_obj_get_style_x(lv_obj_get_child(track, column), 0);
}

void ui_kids_shelves_handle_key(enum ui_key key, int held) {
  const int before_shelf = shelf;
  const int before_column = columns[shelf];
  if (key == UI_KEY_LEFT) move_column(-1, held);
  if (key == UI_KEY_RIGHT) move_column(1, held);
  if (key == UI_KEY_UP || key == UI_KEY_CHANNEL_UP) move_shelf(-1);
  if (key == UI_KEY_DOWN || key == UI_KEY_CHANNEL_DOWN) move_shelf(1);
  if (key == UI_KEY_OK) {
    play_focused();
    return;
  }
  if (shelf == before_shelf && columns[shelf] == before_column) return;
  note_turned_rows();
  ui_play_menu_sound("focus");
  slide_tracks(1);
  show_focus(1);
}

void ui_kids_shelves_focus_first(void) {
  memset(columns, 0, sizeof columns);
  memset(scrolled, 0, sizeof scrolled);
  shelf = 0;
  for (int i = UI_KIDS_SHELVES - 1; i >= 0; i--) if (playable_in(i) >= 0) shelf = i;
  focus_column(shelf, playable_in(shelf));
}

void ui_kids_shelves_focus_playable(void) {
  const struct card *card = focused_card();
  if (card && !card->locked) return;
  const int row = nearest_row_that_plays();
  if (row < 0) return;
  const int kept = columns[row] < rows[row].count && !rows[row].cards[columns[row]].locked;
  focus_column(row, kept ? columns[row] : playable_in(row));
}

int ui_kids_shelves_count(enum ui_kids_shelf which) {
  return rows[which].count;
}

const char *ui_kids_shelves_focused(void) {
  const struct card *card = focused_card();
  return card ? card->id : "";
}

void ui_kids_shelves_describe(struct ui_kids_ending *ending) {
  const float unit = (float)SCREEN_WIDTH / UI_DESIGN_WIDTH;
  int y = first_shelf_y();
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    const int card_top = ui_px(y - STRIP_ROOM) + ui_px(STRIP_ROOM);
    const int mark_top = ui_px(y + (CARD_HEIGHT - MARK_SIZE) / 2);
    ending->shelves[i] = (struct ui_kids_ending_shelf){.cards = rows[i].count,
      .card_y = ((float)card_top + (float)ui_px(CARD_HEIGHT) / 2) / unit,
      .mark_y = ((float)mark_top + (float)ui_px(MARK_SIZE) / 2) / unit};
    if (rows[i].count) y += SHELF_PITCH;
  }
  ending->mark_x = ((float)ui_px(MARK_X) + (float)ui_px(MARK_SIZE) / 2) / unit;
  ending->mark_size = (float)ui_px(MARK_SIZE) / unit;
  ending->first_card_x = (float)(ui_px(STRIP_X) + ui_px(FIRST_CARD_X - STRIP_X)) / unit;
  ending->card_pitch = (float)ui_px(CARD_PITCH) / unit;
  ending->card_width = (float)ui_px(CARD_WIDTH) / unit;
  ending->card_height = (float)ui_px(CARD_HEIGHT) / unit;
  ending->card_corner = (float)ui_px(CARD_CORNER) / unit;
  ending->ring_width = (float)ui_px(RING_WIDTH) / unit;
  ending->ring_shelf = focused_card() ? shelf : -1;
  ending->ring_x = ending->first_card_x +
    (float)(place_of(shelf, columns[shelf]) * ui_px(CARD_PITCH)) / unit;
}

static void build_view(lv_obj_t *root) {
  view.root = root;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    lv_obj_t *mark = lv_obj_create(root);
    lv_obj_remove_style_all(mark);
    lv_obj_set_size(mark, ui_px(MARK_SIZE), ui_px(MARK_SIZE));
    lv_obj_set_style_radius(mark, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(mark, lv_color_hex(mark_colours[i]), 0);
    lv_obj_center(ui_kids_icon_create(mark, mark_icons[i], ui_px(MARK_ICON), COLOUR_BG));
    view.marks[i] = mark;
    lv_obj_t *strip = lv_obj_create(root);
    lv_obj_remove_style_all(strip);
    lv_obj_set_size(strip, ui_px(UI_DESIGN_WIDTH - STRIP_X),
      ui_px(CARD_HEIGHT + 2 * STRIP_ROOM));
    lv_obj_remove_flag(strip, LV_OBJ_FLAG_SCROLLABLE);
    view.strips[i] = strip;
    lv_obj_t *track = lv_obj_create(strip);
    lv_obj_remove_style_all(track);
    lv_obj_remove_flag(track, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(track, ui_px(CARD_LIMIT * CARD_PITCH), ui_px(CARD_HEIGHT + 2 * STRIP_ROOM));
    view.tracks[i] = track;
  }
}

static void gather(void) {
  memset(gathered, 0, sizeof gathered);
  gather_channels(&gathered[UI_KIDS_SHELF_TV]);
  move_locked_last(&gathered[UI_KIDS_SHELF_TV]);
  gather_series(&gathered[UI_KIDS_SHELF_RECORDINGS]);
  gather_games(&gathered[UI_KIDS_SHELF_GAMES]);
}

static void gather_channels(struct card_row *row) {
  const struct ui_kids_rules *rules = ui_kids_rules();
  for (int chosen = 0; chosen < rules->channel_count; chosen++) {
    const char *uuid = rules->channels[chosen];
    const int i = channel_with(uuid);
    if (i < 0 || ui_channel_blocked_at(i)) continue;
    struct card *card = next_card(row);
    if (!card) return;
    card->channel = 1;
    card->number = ui_channel_number_at(i);
    card->refusal = ui_kids_refusal_at(i);
    card->locked = card->refusal != UI_KIDS_ALLOWED;
    card->waiting = !ui_channel_programme_known_at(i) && !ui_channel_radio_at(i);
    snprintf(card->id, sizeof card->id, "%s", uuid);
    snprintf(card->name, sizeof card->name, "%s", ui_channel_label(i));
    snprintf(card->title, sizeof card->title, "%s", ui_channel_now_title_at(i));
    if (!card->locked && card->title[0]) card->picture = PICTURE_PROGRAMME;
  }
}

static void move_locked_last(struct card_row *row) {
  static struct card_row arranged;
  memset(&arranged, 0, sizeof arranged);
  for (int last = 0; last < 2; last++) {
    for (int i = 0; i < row->count; i++) {
      if (goes_last(&row->cards[i]) == last) arranged.cards[arranged.count++] = row->cards[i];
    }
  }
  *row = arranged;
}

static int goes_last(const struct card *card) {
  for (int i = 0; i < put_last_count; i++) if (!strcmp(put_last[i], card->id)) return 1;
  return 0;
}

static int channel_with(const char *uuid) {
  for (int i = 0; i < ui_channel_total(); i++) if (!strcmp(ui_channel_uuid_at(i), uuid)) return i;
  return -1;
}

static void gather_series(struct card_row *row) {
  const struct ui_kids_rules *rules = ui_kids_rules();
  for (int i = 0; i < rules->series_count; i++) {
    if (ui_kids_episode_of(rules->series[i]) < 0) continue;
    struct card *card = next_card(row);
    if (!card) return;
    snprintf(card->id, sizeof card->id, "%s", rules->series[i]);
    snprintf(card->name, sizeof card->name, "%s", rules->series[i]);
    snprintf(card->title, sizeof card->title, "%s", rules->series[i]);
    card->picture = PICTURE_PROGRAMME;
  }
}

static void gather_games(struct card_row *row) {
  const struct ui_kids_rules *rules = ui_kids_rules();
  for (int i = 0; i < rules->game_count; i++) {
    const int built_in = ui_kids_built_in_game(rules->games[i]);
    const char *name = built_in >= 0 ? ui_games_built_in_name(built_in)
      : ui_games_file_name(rules->games[i]);
    if (!name) continue;
    struct card *card = next_card(row);
    if (!card) return;
    card->game = built_in;
    snprintf(card->id, sizeof card->id, "%s", rules->games[i]);
    snprintf(card->name, sizeof card->name, "%s", name);
    if (built_in >= 0) card->picture = PICTURE_GAME;
  }
}

static struct card *next_card(struct card_row *row) {
  return row->count < CARD_LIMIT ? &row->cards[row->count++] : NULL;
}

static void keep_focus(void) {
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    const int last = rows[i].count ? rows[i].count - 1 : 0;
    if (columns[i] > last) columns[i] = last;
    if (endless(i)) {
      keep_place(i);
      continue;
    }
    scrolled[i] = 0;
  }
  if (!rows[shelf].count) shelf = nearest_row_with_cards();
}

static void note_turned_rows(void) {
  if (!memcmp(pictured, scrolled, sizeof pictured)) return;
  memcpy(pictured, scrolled, sizeof pictured);
  version++;
}

static int nearest_row_that_plays(void) {
  for (int away = 0; away < UI_KIDS_SHELVES; away++) {
    if (shelf - away >= 0 && playable_in(shelf - away) >= 0) return shelf - away;
    if (shelf + away < UI_KIDS_SHELVES && playable_in(shelf + away) >= 0) return shelf + away;
  }
  return -1;
}

static int nearest_row_with_cards(void) {
  for (int away = 1; away < UI_KIDS_SHELVES; away++) {
    if (shelf - away >= 0 && rows[shelf - away].count) return shelf - away;
    if (shelf + away < UI_KIDS_SHELVES && rows[shelf + away].count) return shelf + away;
  }
  return shelf;
}

static void keep_place(int which) {
  const int last = WHOLE_COLUMNS - 1;
  const int place = place_of(which, columns[which]);
  if (place > last) scrolled[which] += place - last;
}

static int endless(int which) {
  return rows[which].count > WHOLE_COLUMNS;
}

static int copies(int which) {
  return endless(which) && rows[which].count < ONE_COPY_FROM ? 2 : 1;
}

static int wrapped(int value, int size) {
  const int rest = value % size;
  return rest < 0 ? rest + size : rest;
}

static int place_of(int which, int column) {
  const int place = column - scrolled[which];
  return endless(which) ? wrapped(place, rows[which].count) : place;
}

static void show_view(int focused) {
  int y = first_shelf_y();
  int shown = 0;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    lv_obj_t *const parts[2] = {view.marks[i], view.strips[i]};
    for (int part = 0; part < 2; part++) {
      if (rows[i].count) lv_obj_remove_flag(parts[part], LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(parts[part], LV_OBJ_FLAG_HIDDEN);
    }
    if (!rows[i].count) continue;
    lv_obj_set_pos(view.marks[i], ui_px(MARK_X),
      ui_px(y + (CARD_HEIGHT - MARK_SIZE) / 2));
    lv_obj_set_pos(view.strips[i], ui_px(STRIP_X), ui_px(y - STRIP_ROOM));
    y += SHELF_PITCH;
    shown++;
  }
  if (!shown && !view.empty) {
    view.empty = ui_empty_text_create(view.root);
    ui_empty_text_set(view.empty, UI_KIDS_NOTHING_CHOSEN, UI_KIDS_WHERE_TO_CHOOSE);
    lv_obj_set_pos(view.empty, SCREEN_PAD - ui_px(8), CONTENT_Y);
  }
  if (view.empty && shown) lv_obj_add_flag(view.empty, LV_OBJ_FLAG_HIDDEN);
  if (view.empty && !shown) lv_obj_remove_flag(view.empty, LV_OBJ_FLAG_HIDDEN);
  show_focus(focused);
}

static int first_shelf_y(void) {
  int shown = 0;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) shown += rows[i].count > 0;
  return FIRST_SHELF_Y + (UI_KIDS_SHELVES - shown) * SHELF_PITCH / 2;
}

static void fill_track(int which) {
  lv_obj_clean(view.tracks[which]);
  const int drawn = rows[which].count * copies(which);
  for (int i = 0; i < drawn; i++) {
    build_card(view.tracks[which], &rows[which].cards[i % rows[which].count], which);
  }
  put_track(which, -offsets[which]);
}

static void build_card(lv_obj_t *track, const struct card *card,
  int which) {
  lv_obj_t *object = lv_obj_create(track);
  lv_obj_remove_style_all(object);
  lv_obj_set_size(object, ui_px(CARD_WIDTH), ui_px(CARD_HEIGHT));
  lv_obj_set_pos(object, ui_px(FIRST_CARD_X - STRIP_X) +
    (int)lv_obj_get_index(object) * ui_px(CARD_PITCH), ui_px(STRIP_ROOM));
  lv_obj_set_style_radius(object, ui_px(CARD_CORNER), 0);
  lv_obj_set_style_outline_color(object, lv_color_hex(COLOUR_PRIMARY), 0);
  lv_obj_set_style_bg_color(object, lv_color_hex(COLOUR_LOCKED), 0);
  lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
  lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
  if (card->locked) {
    add_locked(object, card);
    return;
  }
  const struct picture *picture = find_picture(card);
  if (picture && picture->pixels) {
    lv_obj_set_style_bg_opa(object, LV_OPA_TRANSP, 0);
    add_picture(object, picture);
    if (card->channel) add_badge(object, card->number);
    return;
  }
  add_plain(object, card, which);
}

static void add_picture(lv_obj_t *object,
  const struct picture *picture) {
  lv_obj_t *image = lv_image_create(object);
  lv_image_set_src(image, &picture->image);
}

static void add_badge(lv_obj_t *object, int number) {
  const lv_image_dsc_t *logo = ui_logos_shown() ? ui_logo_of(number, UI_LOGO_ROW) : NULL;
  if (!logo) return;
  lv_obj_t *badge = lv_obj_create(object);
  lv_obj_remove_style_all(badge);
  lv_obj_set_size(badge, ui_px(BADGE_WIDTH), ui_px(BADGE_HEIGHT));
  lv_obj_set_pos(badge, ui_px(BADGE_INSET), ui_px(BADGE_INSET));
  lv_obj_set_style_radius(badge, ui_px(BADGE_CORNER), 0);
  lv_obj_set_style_bg_color(badge, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(badge, LV_OPA_90, 0);
  lv_obj_center(add_logo(badge, logo, ui_px(BADGE_LOGO)));
}

static lv_obj_t *add_logo(lv_obj_t *parent, const lv_image_dsc_t *logo, int width) {
  lv_obj_t *image = lv_image_create(parent);
  lv_image_set_src(image, logo);
  const int natural = (int)logo->header.w;
  const int height = (int)logo->header.h * width / natural;
  lv_obj_set_size(image, width, height);
  lv_image_set_inner_align(image, LV_IMAGE_ALIGN_STRETCH);
  return image;
}

static void add_locked(lv_obj_t *object, const struct card *card) {
  const lv_image_dsc_t *logo = ui_logos_shown() ? ui_logo_of(card->number, UI_LOGO_ROW) : NULL;
  lv_obj_set_flex_flow(object, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(object, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(object, ui_px(CARD_WIDTH * 8 / 100), 0);
  if (logo) add_logo(object, logo, ui_px(CARD_WIDTH * 3 / 10));
  else {
    add_name(object, COLOUR_TEXT_1, card->name, ui_px(CARD_WIDTH / 2), LOCKED_NAME_LINES);
  }
  if (card->waiting) return;
  lv_obj_t *lock = ui_glyph_create(object, ui_px(LOCK_SIZE));
  ui_glyph_set(lock, UI_GLYPH_LOCK, 0);
}

static void add_plain(lv_obj_t *object, const struct card *card,
  int which) {
  lv_obj_set_style_bg_color(object, lv_color_hex(plain_colour(card->name)), 0);
  lv_obj_set_flex_flow(object, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(object, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(object, ui_px(PLAIN_GAP), 0);
  ui_kids_icon_create(object, mark_icons[which], ui_px(PLAIN_ICON), 0xffffff);
  char numbered[UI_LONG_TEXT + 16];
  if (card->channel) snprintf(numbered, sizeof numbered, "%d %s", card->number, card->name);
  else snprintf(numbered, sizeof numbered, "%s", card->name);
  add_name(object, 0xffffff, numbered, ui_px(CARD_WIDTH - 2 * PLAIN_PAD), NAME_LINES);
}

static void add_name(lv_obj_t *object, uint32_t colour, const char *text,
  int width, int lines) {
  lv_obj_t *name = ui_text(object, ui_kids_font(name_fonts[0]), colour, "");
  lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
  char fitted[UI_LONG_TEXT + 24];
  for (int i = 0; i < NAME_SIZES; i++) {
    const lv_font_t *font = ui_kids_font(name_fonts[i]);
    const int whole_words = ui_longest_word(font, text) <= width;
    const int smallest = i == NAME_SIZES - 1;
    lv_obj_set_style_text_font(name, font, 0);
    ui_text_fit(fitted, sizeof fitted, name, text, width, whole_words || !smallest ? lines : 1);
    if (whole_words && !strcmp(fitted, text)) break;
  }
  ui_set_balanced_text(name, fitted, width);
}

static uint32_t plain_colour(const char *text) {
  unsigned sum = 0;
  for (; *text; text++) sum = sum * 31 + (unsigned char)*text;
  return plain_colours[sum % PLAIN_COLOURS];
}

static void show_focus(int focused) {
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    const int count = (int)lv_obj_get_child_count(view.tracks[i]);
    for (int column = 0; column < count; column++) {
      const int place = endless(i) ? wrapped(column - scrolled[i], count) : column;
      const int lit = focused && i == shelf && column % rows[i].count == columns[i] &&
        place < WHOLE_COLUMNS;
      lv_obj_set_style_outline_width(lv_obj_get_child(view.tracks[i], column),
        lit ? ui_px(RING_WIDTH) : 0, 0);
    }
  }
}

static void slide_tracks(int animated) {
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    lv_obj_t *track = view.tracks[i];
    const int from = -offsets[i];
    const int to = -scrolled[i] * ui_px(CARD_PITCH);
    lv_anim_delete(track, slide);
    if (!animated || from == to) {
      put_track(i, to);
      continue;
    }
    lv_anim_t motion;
    lv_anim_init(&motion);
    lv_anim_set_var(&motion, track);
    lv_anim_set_exec_cb(&motion, slide);
    lv_anim_set_values(&motion, from, to);
    lv_anim_set_duration(&motion, SLIDE_MS);
    lv_anim_set_path_cb(&motion, lv_anim_path_ease_out);
    lv_anim_start(&motion);
  }
}

static void slide(void *track, int32_t x) {
  for (int i = 0; i < UI_KIDS_SHELVES; i++) if (view.tracks[i] == track) put_track(i, x);
}

static void put_track(int which, int x) {
  lv_obj_t *track = view.tracks[which];
  const int turns = endless(which);
  const int pitch = ui_px(CARD_PITCH);
  const int count = (int)lv_obj_get_child_count(track);
  const int loop = count * pitch;
  offsets[which] = -x;
  lv_obj_set_x(track, turns ? 0 : x);
  for (int column = 0; column < count; column++) {
    const int plain = column * pitch;
    const int shown = turns ? wrapped(plain + x + pitch, loop) - pitch : plain;
    lv_obj_set_x(lv_obj_get_child(track, column), ui_px(FIRST_CARD_X - STRIP_X) + shown);
  }
}

static int in_reach(int which, int column) {
  const int place = endless(which)
    ? wrapped(column - scrolled[which] + 1, rows[which].count) - 1 : column - scrolled[which];
  return place >= -1 && place <= WHOLE_COLUMNS + 1;
}

static const struct card *next_wanted_picture(void) {
  const struct card *missing = NULL;
  for (int i = 0; i < UI_KIDS_SHELVES; i++) {
    for (int column = 0; column < rows[i].count; column++) {
      const struct card *card = &rows[i].cards[column];
      if (card->picture == PICTURE_NONE || !in_reach(i, column)) continue;
      struct picture *held = find_picture(card);
      if (held) held->used = ++picture_clock;
      else if (!missing) missing = card;
    }
  }
  return missing;
}

static void picture_key(const struct card *card, char *out, size_t size) {
  if (card->picture == PICTURE_GAME) snprintf(out, size, "game:%d", card->game);
  else snprintf(out, size, "programme:%s", card->title);
}

static struct picture *find_picture(const struct card *card) {
  if (card->picture == PICTURE_NONE) return NULL;
  char key[KEY_TEXT];
  picture_key(card, key, sizeof key);
  for (int i = 0; i < PICTURE_SLOTS; i++) {
    if (pictures[i].key[0] && !strcmp(pictures[i].key, key)) return &pictures[i];
  }
  return NULL;
}

static struct picture *spare_picture(void) {
  struct picture *oldest = &pictures[0];
  for (int i = 1; i < PICTURE_SLOTS; i++) {
    if (pictures[i].used < oldest->used) oldest = &pictures[i];
  }
  if (oldest->pixels) lv_image_cache_drop(&oldest->image);
  return oldest;
}

static int load_picture(const struct card *card) {
  const int width = ui_px(CARD_WIDTH);
  const int height = ui_px(CARD_HEIGHT);
  struct picture *slot = spare_picture();
  uint32_t *pixels = slot->pixels
    ? slot->pixels : malloc((size_t)width * (size_t)height * sizeof *pixels);
  const int replaced = slot->key[0] != 0;
  memset(slot, 0, sizeof *slot);
  picture_key(card, slot->key, sizeof slot->key);
  slot->used = ++picture_clock;
  if (!pixels) return replaced;
  const struct ui_kids_picture_request request = {
    .game = card->picture == PICTURE_GAME ? card->game : -1, .title = card->title,
    .pixels = pixels, .width = width, .height = height,
  };
  if (ui_kids_load_picture(&request)) {
    free(pixels);
    slot->missing = 1;
  } else {
    ui_kids_round_corners(pixels, width, height, ui_px(CARD_CORNER));
    slot->pixels = pixels;
    ui_describe_argb(&slot->image, pixels, width, height);
  }
  return replaced;
}

static void move_column(int step, int held) {
  const int count = rows[shelf].count;
  const int next = columns[shelf] + step;
  const int past_end = next < 0 || next >= count;
  if (past_end && (held || count < 2)) return;
  const int place = place_of(shelf, columns[shelf]) + step;
  if (endless(shelf) && (place < 0 || place >= WHOLE_COLUMNS)) scrolled[shelf] += step;
  columns[shelf] = past_end ? wrapped(next, count) : next;
  keep_focus();
}

static void move_shelf(int step) {
  int next = shelf + step;
  while (next >= 0 && next < UI_KIDS_SHELVES && !rows[next].count) next += step;
  if (next < 0 || next >= UI_KIDS_SHELVES) return;
  const int place = place_of(shelf, columns[shelf]);
  shelf = next;
  columns[shelf] = scrolled[shelf] + place;
  if (endless(shelf)) columns[shelf] = wrapped(columns[shelf], rows[shelf].count);
  keep_focus();
}

static void play_focused(void) {
  const struct card *card = focused_card();
  const int plays = card && !card->locked;
  ui_play_menu_sound(plays ? "select" : "error");
  if (!card) return;
  if (!plays) ui_kids_say_why(card->refusal, card->waiting);
  else if (!start_card(card)) ui_kids_say_not_started();
}

static int start_card(const struct card *card) {
  char id[UI_GAME_PATH_TEXT];
  snprintf(id, sizeof id, "%s", card->id);
  if (shelf == UI_KIDS_SHELF_TV) return ui_watch_channel(card->number);
  if (shelf == UI_KIDS_SHELF_RECORDINGS) {
    ui_kids_play_series(id);
    return ui_watching_recording();
  }
  if (card->game >= 0) ui_games_play_built_in(card->game);
  else ui_games_play_path(id);
  return ui_game_playing();
}

static int playable_in(int which) {
  for (int i = 0; i < rows[which].count; i++) if (!rows[which].cards[i].locked) return i;
  return -1;
}

static void focus_column(int which, int column) {
  shelf = which;
  columns[which] = column > 0 ? column : 0;
  keep_focus();
  note_turned_rows();
  slide_tracks(0);
  show_focus(1);
}

static const struct card *focused_card(void) {
  return columns[shelf] < rows[shelf].count ? &rows[shelf].cards[columns[shelf]] : NULL;
}
