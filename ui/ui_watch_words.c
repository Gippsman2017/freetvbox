#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui_guide_internal.h"
#include "watch_words.h"

#define CHOICES 2
#define VISIBLE_ROWS RECORDINGS_ROWS
#define ROW_SLOTS (VISIBLE_ROWS + UI_ROW_POOL_SPARE)
#define ROW_HEIGHT RECORDINGS_ROW_HEIGHT
#define ROW_WIDTH (CONTENT_WIDTH - ui_px(8))
#define ROW_PAD ui_px(20)
#define TEXT_X ui_px(24)
#define LINE_WIDTH (CONTENT_WIDTH - ui_px(60) - TEXT_X)
#define END_WIDTH (LINE_WIDTH * 3 / 10)
#define DETAIL_WIDTH (LINE_WIDTH - END_WIDTH - ui_px(24))
#define HEADING_Y ui_px(14)
#define COUNT_WIDTH ui_px(340)
#define HEADING_WIDTH (CONTENT_WIDTH - COUNT_WIDTH - ui_px(16))
#define COUNT_Y ui_top_on_baseline(ui_fonts.meta, ui_fonts.section, HEADING_Y)
#define SHEET_WIDTH ui_px(720)
#define SHEET_PAD ui_px(24)
#define SHEET_LINE (SHEET_WIDTH - 2 * SHEET_PAD)
#define SHEET_ROW_HEIGHT ui_px(52)
#define SHEET_ROW_PAD ui_px(18)
#define VALUE_WIDTH ui_px(200)
#define LABEL_WIDTH (SHEET_LINE - 2 * SHEET_ROW_PAD - VALUE_WIDTH - ui_px(12))
#define MATCH_LIMIT 200
#define SCAN_LIMIT 24000
#define NONE_COMING "Not in the Guide yet"

struct match {
  const struct ui_guide_event *event;
  const struct ui_guide_channel *channel;
  int in_title;
};

struct shown_match {
  char title[UI_LONG_TEXT];
  char channel[UI_TEXT];
  int64_t start;
  int64_t stop;
  int in_title;
};

struct row_widgets {
  lv_obj_t *box;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *end;
};

enum step { STEP_CLOSED, STEP_CHOICE, STEP_MATCHES };

static enum step step;
static char words[WATCH_WORDS_LIMIT + 1];
static int descriptions;
static int counts[CHOICES];
static struct shown_match matches[CHOICES][MATCH_LIMIT];
static int64_t opened_at;
static int selected;
static int top;
static lv_obj_t *tint;
static lv_obj_t *sheet_title;
static lv_obj_t *choice_rows[CHOICES];
static lv_obj_t *choice_labels[CHOICES];
static lv_obj_t *choice_values[CHOICES];
static lv_obj_t *page;
static lv_obj_t *heading;
static lv_obj_t *count_label;
static lv_obj_t *empty_label;
static lv_obj_t *hint_bar;
static struct row_widgets rows[ROW_SLOTS];
static struct ui_row_pool row_pool;

static void build_sheet(lv_obj_t *screen);
static void build_choice(lv_obj_t *card, int index);
static void build_page(lv_obj_t *view);
static void build_rows(void);
static lv_obj_t *single_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width);
static void find_matches(void);
static int scan_guide(const struct ui_guide *guide, struct match *found, int limit);
static int drop_simulcasts(const struct ui_guide *guide, struct match *found, int count);
static int already_kept(const struct ui_guide *guide, const struct match *found, int count,
  const struct ui_guide_event *event);
static void keep_matches(const struct ui_guide *guide, const struct match *found, int count);
static void keep_match(int choice, const struct ui_guide *guide, const struct match *found);
static int compare_matches(const void *a, const void *b);
static const char *text_of(const struct ui_guide *guide, uint32_t offset);
static enum ui_watch_words_answer handle_choice_key(enum ui_key key);
static enum ui_watch_words_answer handle_matches_key(enum ui_key key);
static int shown_count(void);
static void render(void);
static void render_sheet(void);
static void render_page(void);
static void render_row(struct row_widgets *row, int at);
static void coming_up_text(int count, char *out, size_t size);
static void show(lv_obj_t *object, int visible);

void ui_watch_words_create(lv_obj_t *view) {
  build_page(view);
  build_sheet(lv_obj_get_screen(view));
}

int ui_watch_words_open(const char *typed) {
  const struct ui_guide *guide = ui_guide_source();
  if (!guide || !guide->live || !guide->event_count) return 0;
  watch_words_tidy(typed, words, sizeof words);
  opened_at = ui_guide_now();
  descriptions = 0;
  find_matches();
  step = STEP_CHOICE;
  render();
  return 1;
}

void ui_watch_words_close(void) {
  if (step == STEP_CLOSED) return;
  step = STEP_CLOSED;
  render();
}

int ui_watch_words_showing(void) {
  return step != STEP_CLOSED;
}

int ui_watch_words_listing(void) {
  return step == STEP_MATCHES;
}

const char *ui_watch_words_text(void) {
  return words;
}

int ui_watch_words_descriptions(void) {
  return descriptions;
}

enum ui_watch_words_answer ui_watch_words_handle_key(enum ui_key key) {
  const enum ui_watch_words_answer answer = step == STEP_CHOICE ? handle_choice_key(key)
    : handle_matches_key(key);
  render();
  return answer;
}

static void build_sheet(lv_obj_t *screen) {
  tint = ui_modal_tint(screen);
  lv_obj_t *card = ui_card(tint, SHEET_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(card, SHEET_PAD, 0);
  lv_obj_set_style_bg_color(card, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(card, ui_px(6), 0);
  lv_obj_center(card);
  sheet_title = single_line(card, ui_fonts.section, COLOUR_TEXT_1, SHEET_LINE);
  lv_obj_t *detail = single_line(card, ui_fonts.meta, COLOUR_TEXT_2, SHEET_LINE);
  lv_label_set_text(detail, "Coming up in the next 7 days");
  lv_obj_set_style_margin_bottom(detail, ui_px(10), 0);
  for (int i = 0; i < CHOICES; i++) build_choice(card, i);
}

static void build_choice(lv_obj_t *card, int index) {
  lv_obj_t *row = lv_obj_create(card);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, SHEET_LINE, SHEET_ROW_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, SHEET_ROW_PAD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  choice_rows[index] = row;
  choice_labels[index] = single_line(row, ui_fonts.body, COLOUR_TEXT_1, LABEL_WIDTH);
  lv_obj_align(choice_labels[index], LV_ALIGN_LEFT_MID, 0, 0);
  choice_values[index] = single_line(row, ui_fonts.body, COLOUR_TEXT_1, VALUE_WIDTH);
  lv_obj_set_style_text_align(choice_values[index], LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(choice_values[index], LV_ALIGN_RIGHT_MID, 0, 0);
}

static void build_page(lv_obj_t *view) {
  page = lv_obj_create(view);
  lv_obj_remove_style_all(page);
  lv_obj_set_size(page, CONTENT_WIDTH, RECORDINGS_PANEL_HEIGHT);
  lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
  heading = single_line(page, ui_fonts.section, COLOUR_TEXT_1, HEADING_WIDTH);
  lv_obj_align(heading, LV_ALIGN_TOP_LEFT, ROW_INSET, HEADING_Y);
  count_label = single_line(page, ui_fonts.meta, COLOUR_TEXT_3, COUNT_WIDTH);
  lv_obj_set_style_text_align(count_label, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(count_label, LV_ALIGN_TOP_RIGHT, -ROW_INSET, COUNT_Y);
  build_rows();
  empty_label = ui_text(page, ui_fonts.body, COLOUR_TEXT_3, NONE_COMING);
  lv_obj_align(empty_label, LV_ALIGN_TOP_LEFT, ui_px(12), RECORDINGS_LIST_Y + ui_px(12));
  hint_bar = ui_hint_bar(page, CONTENT_WIDTH - ui_px(16), RECORDINGS_FOOTER_Y);
  lv_obj_add_flag(page, LV_OBJ_FLAG_HIDDEN);
}

static void build_rows(void) {
  ui_row_pool_create(&row_pool, page, VISIBLE_ROWS, ROW_HEIGHT, RECORDINGS_ROW_GAP);
  ui_row_pool_place(&row_pool, 0, RECORDINGS_LIST_Y, CONTENT_WIDTH, VISIBLE_ROWS);
  for (int i = 0; i < ROW_SLOTS; i++) {
    struct row_widgets *row = &rows[i];
    row->box = lv_obj_create(row_pool.holder);
    lv_obj_remove_style_all(row->box);
    lv_obj_set_size(row->box, ROW_WIDTH, ROW_HEIGHT);
    lv_obj_set_pos(row->box, ROW_INSET, ui_row_pool_slot_y(&row_pool, i));
    lv_obj_set_style_radius(row->box, ROW_RADIUS, 0);
    lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(row->box, ROW_PAD, 0);
    lv_obj_remove_flag(row->box, LV_OBJ_FLAG_SCROLLABLE);
    row->title = single_line(row->box, ui_fonts.section, COLOUR_TEXT_1, LINE_WIDTH);
    lv_obj_align(row->title, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NAME_TOP);
    row->detail = single_line(row->box, ui_fonts.meta, COLOUR_TEXT_2, DETAIL_WIDTH);
    lv_obj_align(row->detail, LV_ALIGN_TOP_LEFT, TEXT_X, RECORDINGS_NOW_TOP);
    row->end = single_line(row->box, ui_fonts.meta, COLOUR_TEXT_3, END_WIDTH);
    lv_obj_set_style_text_align(row->end, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(row->end, LV_ALIGN_TOP_LEFT, TEXT_X + LINE_WIDTH - END_WIDTH, RECORDINGS_NOW_TOP);
  }
}

static lv_obj_t *single_line(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_size(label, width, lv_font_get_line_height(font));
  return label;
}

static void find_matches(void) {
  const struct ui_guide *guide = ui_guide_source();
  memset(counts, 0, sizeof counts);
  if (!guide) return;
  struct match *found = malloc(sizeof *found * SCAN_LIMIT);
  if (!found) return;
  const int scanned = scan_guide(guide, found, SCAN_LIMIT);
  qsort(found, (size_t)scanned, sizeof found[0], compare_matches);
  keep_matches(guide, found, drop_simulcasts(guide, found, scanned));
  free(found);
}

static int scan_guide(const struct ui_guide *guide, struct match *found, int limit) {
  const int channels = ui_recording_rules_defaults()->channels;
  int count = 0;
  for (int i = 0; i < guide->channel_count; i++) {
    const struct ui_guide_channel *channel = &guide->channels[i];
    if (!ui_channel_number_recordable(channel->number, channels)) continue;
    for (int j = 0; j < channel->event_count && count < limit; j++) {
      const struct ui_guide_event *event = &guide->events[channel->first_event + j];
      const struct watch_words_showing showing = {"", event->start, event->stop};
      if (!watch_words_coming_up(&showing, opened_at)) continue;
      const int in_title = watch_words_match(words, text_of(guide, event->title));
      if (!in_title && !watch_words_match(words, text_of(guide, event->subtitle)) &&
        !watch_words_match(words, text_of(guide, event->description))) continue;
      found[count++] = (struct match){event, channel, in_title};
    }
  }
  return count;
}

static int drop_simulcasts(const struct ui_guide *guide, struct match *found, int count) {
  int kept = 0;
  for (int i = 0; i < count; i++) {
    if (!already_kept(guide, found, kept, found[i].event)) found[kept++] = found[i];
  }
  return kept;
}

static int already_kept(const struct ui_guide *guide, const struct match *found, int count,
  const struct ui_guide_event *event) {
  const struct watch_words_showing showing = {text_of(guide, event->title), event->start,
    event->stop};
  for (int i = count - 1; i >= 0; i--) {
    const struct ui_guide_event *other = found[i].event;
    const struct watch_words_showing known = {text_of(guide, other->title), other->start,
      other->stop};
    if (showing.start - known.start > WATCH_WORDS_SIMULCAST_SECONDS) return 0;
    if (watch_words_same_showing(&known, &showing)) return 1;
  }
  return 0;
}

static void keep_matches(const struct ui_guide *guide, const struct match *found, int count) {
  for (int i = 0; i < count; i++) {
    if (found[i].in_title) keep_match(0, guide, &found[i]);
    keep_match(1, guide, &found[i]);
  }
}

static void keep_match(int choice, const struct ui_guide *guide, const struct match *found) {
  const int at = counts[choice]++;
  if (at >= MATCH_LIMIT) return;
  struct shown_match *kept = &matches[choice][at];
  snprintf(kept->title, sizeof kept->title, "%s", text_of(guide, found->event->title));
  snprintf(kept->channel, sizeof kept->channel, "%s", found->channel->name);
  kept->start = found->event->start;
  kept->stop = found->event->stop;
  kept->in_title = found->in_title;
}

static int compare_matches(const void *a, const void *b) {
  const struct match *left = a;
  const struct match *right = b;
  if (left->event->start != right->event->start) {
    return left->event->start < right->event->start ? -1 : 1;
  }
  return left->channel->number - right->channel->number;
}

static const char *text_of(const struct ui_guide *guide, uint32_t offset) {
  return offset && offset < guide->text_size ? guide->text + offset : "";
}

static enum ui_watch_words_answer handle_choice_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) step = STEP_CLOSED;
  if (key == UI_KEY_UP) descriptions = ui_step_row(descriptions, CHOICES, -1);
  if (key == UI_KEY_DOWN) descriptions = ui_step_row(descriptions, CHOICES, 1);
  if (key == UI_KEY_OK) {
    step = STEP_MATCHES;
    selected = 0;
    top = 0;
  }
  return UI_WATCH_WORDS_PENDING;
}

static enum ui_watch_words_answer handle_matches_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT) step = STEP_CLOSED;
  if (key == UI_KEY_UP) selected = ui_step_row(selected, shown_count(), -1);
  if (key == UI_KEY_DOWN) selected = ui_step_row(selected, shown_count(), 1);
  if (ui_page_step(key)) {
    const struct ui_page_spot spot = ui_page_turn((struct ui_page_spot){selected, top},
      shown_count(), VISIBLE_ROWS, ui_page_step(key));
    selected = spot.row;
    top = spot.top;
  }
  if (key == UI_KEY_UP || key == UI_KEY_DOWN || ui_page_step(key)) ui_row_pool_glide(&row_pool);
  if (key != UI_KEY_OK) return UI_WATCH_WORDS_PENDING;
  if (watch_words_over_limit(counts[descriptions])) {
    ui_show_refusal(WATCH_WORDS_OVER_LIMIT_TEXT);
    return UI_WATCH_WORDS_PENDING;
  }
  step = STEP_CLOSED;
  return UI_WATCH_WORDS_ADD;
}

static int shown_count(void) {
  return counts[descriptions] < MATCH_LIMIT ? counts[descriptions] : MATCH_LIMIT;
}

static void render(void) {
  show(tint, step == STEP_CHOICE);
  show(page, step == STEP_MATCHES);
  if (step == STEP_CHOICE) render_sheet();
  if (step == STEP_MATCHES) render_page();
}

static void render_sheet(void) {
  char text[UI_LONG_TEXT + 48];
  snprintf(text, sizeof text, "Add “%s” to the " UI_WATCHLIST_NAME, words);
  lv_label_set_text(sheet_title, text);
  for (int i = 0; i < CHOICES; i++) {
    const int chosen = i == descriptions;
    const uint32_t colour = chosen ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1;
    snprintf(text, sizeof text, "%s with the %s %s", i ? "Titles or descriptions" : "Titles",
      strchr(words, ' ') ? "words" : "word", words);
    lv_label_set_text(choice_labels[i], text);
    coming_up_text(counts[i], text, sizeof text);
    lv_label_set_text(choice_values[i], text);
    lv_obj_set_style_text_color(choice_labels[i], lv_color_hex(colour), 0);
    lv_obj_set_style_text_color(choice_values[i], lv_color_hex(colour), 0);
    lv_obj_set_style_bg_color(choice_rows[i],
      lv_color_hex(chosen ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
  }
  lv_obj_move_foreground(tint);
}

static void render_page(void) {
  char text[UI_LONG_TEXT + 48];
  char count[UI_TEXT];
  const int shown = shown_count();
  if (selected < top) top = selected;
  if (selected >= top + VISIBLE_ROWS) top = selected - VISIBLE_ROWS + 1;
  snprintf(text, sizeof text, "Coming up with “%s”", words);
  lv_label_set_text(heading, text);
  coming_up_text(counts[descriptions], count, sizeof count);
  snprintf(text, sizeof text, "%s%s%s", descriptions ? "Titles and descriptions" : "Titles",
    shown ? " · " : "", shown ? count : "");
  lv_label_set_text(count_label, text);
  show(empty_label, !shown);
  ui_row_pool_show_list(&row_pool, top, shown);
  for (int i = 0; i < ROW_SLOTS; i++) {
    const int at = ui_row_pool_index(&row_pool, i);
    const int filled = at >= 0 && at < shown;
    show(rows[i].box, filled);
    if (filled) render_row(&rows[i], at);
  }
  lv_obj_clean(hint_bar);
  ui_key_hint(hint_bar, "OK", "Add to the " UI_WATCHLIST_NAME);
  ui_key_hint(hint_bar, "Back", UI_WATCHLIST_NAME);
  ui_page_hint(hint_bar, shown, VISIBLE_ROWS);
  lv_obj_move_foreground(page);
}

static void render_row(struct row_widgets *row, int at) {
  const struct shown_match *match = &matches[descriptions][at];
  char day[UI_LONG_TEXT];
  char span[UI_TEXT];
  char detail[UI_LONG_TEXT * 2];
  ui_guide_format_day(match->start, opened_at, 1, day, sizeof day);
  ui_guide_format_span(match->start, match->stop, ui_guide_clock_24_hour(), span, sizeof span);
  snprintf(detail, sizeof detail, "%s · %s%s", day, span,
    match->in_title ? "" : " · word in the description");
  lv_label_set_text(row->title, match->title);
  lv_label_set_text(row->detail, detail);
  lv_label_set_text(row->end, match->channel);
  ui_style_row(row->box, at == selected);
}

static void coming_up_text(int count, char *out, size_t size) {
  if (count) snprintf(out, size, "%d coming up", count);
  else snprintf(out, size, NONE_COMING);
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
