#include <stdio.h>
#include <string.h>
#include <time.h>
#include "ui_clash_internal.h"
#include "ui_guide_internal.h"

#define CARD_WIDTH ui_px(720)
#define CARD_PAD ui_px(28)
#define INNER_WIDTH (CARD_WIDTH - 2 * CARD_PAD)
#define CHOICE_HEIGHT ui_px(52)
#define CHOICE_PAD ui_px(18)
#define END_WIDTH ui_px(120)
#define CHOICE_LIMIT UI_CLASH_NETWORKS
#define PROMPT_CHOICES 3

enum prompt_choice {
  PROMPT_RECORD_AND_SKIP,
  PROMPT_CHOOSE,
  PROMPT_DONT_RECORD,
};

struct clash_card {
  lv_obj_t *backdrop;
  lv_obj_t *title;
  lv_obj_t *detail;
  lv_obj_t *note;
  lv_obj_t *rows[CHOICE_LIMIT];
  lv_obj_t *labels[CHOICE_LIMIT];
  lv_obj_t *ends[CHOICE_LIMIT];
  int count;
  int selected;
};

static struct clash_card sheet;
static struct clash_card prompt;
static struct ui_clash sheet_clash;
static struct ui_clash_prompt prompt_details;
static ui_schedule_fn schedule_handler;
static int64_t clock_now;
static int clock_24_hour;
static uint32_t prompt_shown_at;

static void build_card(struct clash_card *card);
static lv_obj_t *wrapped_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour);
static void build_choice(struct clash_card *card, lv_obj_t *parent, int index);
static int card_open(const struct clash_card *card);
static int sheet_handle_key(enum ui_key key);
static int prompt_handle_key(enum ui_key key);
static void fill_sheet(void);
static void fill_prompt(void);
static void set_choice(struct clash_card *card, int index, const char *label, const char *end,
  uint32_t end_colour);
static void style_choices(struct clash_card *card);
static void describe_when(const struct ui_clash *clash, char *out, size_t size);
static void skip_network(int index);
static void choose_prompt(enum prompt_choice choice);
static void request(enum ui_schedule_action action, const char *uuid);
static void present(struct clash_card *card);
static void show(lv_obj_t *object, int visible);

void ui_clash_set_handler(ui_schedule_fn handler) {
  schedule_handler = handler;
}

void ui_clash_set_clock(int64_t now, int use_24_hour) {
  clock_now = now;
  clock_24_hour = use_24_hour;
}

void ui_clash_sheet_open(const struct ui_clash *clash) {
  if (!sheet.backdrop) build_card(&sheet);
  sheet_clash = *clash;
  sheet.selected = 0;
  fill_sheet();
  present(&sheet);
}

void ui_show_clash_prompt(const struct ui_clash_prompt *details) {
  if (!prompt.backdrop) build_card(&prompt);
  ui_game_interrupt();
  prompt_details = *details;
  prompt.selected = 0;
  fill_prompt();
  present(&prompt);
  prompt_shown_at = lv_tick_get();
}

int ui_clash_open(void) {
  return card_open(&sheet) || card_open(&prompt);
}

int ui_clash_prompt_holds_keys(void) {
  return card_open(&prompt) && ui_key_guard_running(prompt_shown_at);
}

int ui_clash_handle_key(enum ui_key key) {
  if (card_open(&sheet)) return sheet_handle_key(key);
  if (card_open(&prompt)) return prompt_handle_key(key);
  return 0;
}

void ui_clash_hide(void) {
  if (sheet.backdrop) show(sheet.backdrop, 0);
  if (prompt.backdrop) show(prompt.backdrop, 0);
}

void ui_clash_skipped_names(const struct ui_clash *clash, char *out, size_t size) {
  out[0] = 0;
  for (int i = 0; i < clash->network_count; i++) {
    if (!clash->networks[i].skipped) continue;
    const size_t used = strlen(out);
    snprintf(out + used, size - used, "%s%s", used ? " and " : "", clash->networks[i].name);
  }
}

static void build_card(struct clash_card *card) {
  card->backdrop = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(card->backdrop);
  lv_obj_set_size(card->backdrop, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_set_style_bg_color(card->backdrop, lv_color_hex(COLOUR_BG), 0);
  lv_obj_set_style_bg_opa(card->backdrop, LV_OPA_80, 0);
  lv_obj_remove_flag(card->backdrop, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_t *box = ui_card(card->backdrop, CARD_WIDTH, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(box, CARD_PAD, 0);
  lv_obj_set_style_bg_color(box, lv_color_hex(COLOUR_SURFACE_2), 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(box, ui_px(6), 0);
  lv_obj_center(box);
  card->title = wrapped_text(box, ui_fonts.section, COLOUR_TEXT_1);
  card->detail = wrapped_text(box, ui_fonts.meta, COLOUR_TEXT_2);
  card->note = wrapped_text(box, ui_fonts.meta, COLOUR_TEXT_2);
  lv_obj_set_style_margin_bottom(card->note, ui_px(10), 0);
  for (int i = 0; i < CHOICE_LIMIT; i++) build_choice(card, box, i);
  show(card->backdrop, 0);
}

static lv_obj_t *wrapped_text(lv_obj_t *parent, const lv_font_t *font, uint32_t colour) {
  lv_obj_t *label = ui_text(parent, font, colour, "");
  lv_obj_set_width(label, INNER_WIDTH);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  return label;
}

static void build_choice(struct clash_card *card, lv_obj_t *parent, int index) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_set_size(row, INNER_WIDTH, CHOICE_HEIGHT);
  lv_obj_set_style_radius(row, ROW_RADIUS, 0);
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(row, CHOICE_PAD, 0);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  card->labels[index] = ui_text(row, ui_fonts.body, COLOUR_TEXT_1, "");
  lv_label_set_long_mode(card->labels[index], LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_height(card->labels[index], lv_font_get_line_height(ui_fonts.body));
  lv_obj_align(card->labels[index], LV_ALIGN_LEFT_MID, 0, 0);
  card->ends[index] = ui_text(row, ui_fonts.meta, COLOUR_TEXT_3, "");
  lv_obj_set_width(card->ends[index], END_WIDTH);
  lv_obj_set_style_text_align(card->ends[index], LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align(card->ends[index], LV_ALIGN_RIGHT_MID, 0, 0);
  card->rows[index] = row;
}

static int card_open(const struct clash_card *card) {
  return card->backdrop && !lv_obj_has_flag(card->backdrop, LV_OBJ_FLAG_HIDDEN);
}

static int sheet_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_LEFT || key == UI_KEY_EXIT) show(sheet.backdrop, 0);
  if (key == UI_KEY_UP) sheet.selected = ui_step_row(sheet.selected, sheet.count, -1);
  if (key == UI_KEY_DOWN) sheet.selected = ui_step_row(sheet.selected, sheet.count, 1);
  if (key == UI_KEY_OK) skip_network(sheet.selected);
  fill_sheet();
  return 1;
}

static int prompt_handle_key(enum ui_key key) {
  if (key == UI_KEY_BACK || key == UI_KEY_EXIT) {
    show(prompt.backdrop, 0);
    return 1;
  }
  if (key == UI_KEY_UP) prompt.selected = ui_step_row(prompt.selected, prompt.count, -1);
  if (key == UI_KEY_DOWN) prompt.selected = ui_step_row(prompt.selected, prompt.count, 1);
  style_choices(&prompt);
  if (key == UI_KEY_OK) choose_prompt((enum prompt_choice)prompt.selected);
  return 1;
}

static void fill_sheet(void) {
  char when[UI_LONG_TEXT];
  char text[UI_LONG_TEXT * 2];
  describe_when(&sheet_clash, when, sizeof when);
  lv_label_set_text(sheet.title, "Recording clash");
  snprintf(text, sizeof text, "%s · %d networks, %d tuners", when, sheet_clash.network_count,
    sheet_clash.tuners);
  ui_set_wrapped_text(sheet.detail, text);
  ui_set_wrapped_text(sheet.note,
    "Channels on one network share a tuner. Choose the network to skip.");
  sheet.count = sheet_clash.network_count;
  for (int i = 0; i < sheet.count; i++) {
    const struct ui_clash_network *network = &sheet_clash.networks[i];
    snprintf(text, sizeof text, "%s · %s", network->name, network->shows);
    set_choice(&sheet, i, text, network->skipped ? "Skipped" : "Records",
      network->skipped ? COLOUR_WARNING : COLOUR_TEXT_3);
  }
  style_choices(&sheet);
}

static void fill_prompt(void) {
  char when[UI_LONG_TEXT];
  char text[UI_LONG_TEXT * 3];
  const struct ui_clash *clash = &prompt_details.clash;
  describe_when(clash, when, sizeof when);
  lv_label_set_text(prompt.title, "Recording clash");
  snprintf(text, sizeof text, "%s · %s · %s", prompt_details.title, when, prompt_details.channel);
  ui_set_wrapped_text(prompt.detail, text);
  snprintf(text, sizeof text,
    "This recording makes %d networks at once, and the box has %d tuners. Channels on one "
    "network share a tuner.", clash->network_count, clash->tuners);
  ui_set_wrapped_text(prompt.note, text);
  snprintf(text, sizeof text, "Record and skip %s", prompt_details.skip_name);
  set_choice(&prompt, PROMPT_RECORD_AND_SKIP, text, "", COLOUR_TEXT_3);
  set_choice(&prompt, PROMPT_CHOOSE, "Choose what to skip", "", COLOUR_TEXT_3);
  set_choice(&prompt, PROMPT_DONT_RECORD, "Don't record", "", COLOUR_TEXT_3);
  prompt.count = PROMPT_CHOICES;
  style_choices(&prompt);
}

static void set_choice(struct clash_card *card, int index, const char *label, const char *end,
  uint32_t end_colour) {
  lv_label_set_text(card->labels[index], label);
  lv_obj_set_width(card->labels[index],
    INNER_WIDTH - 2 * CHOICE_PAD - (end[0] ? END_WIDTH + ui_px(12) : 0));
  lv_label_set_text(card->ends[index], end);
  lv_obj_set_style_text_color(card->ends[index], lv_color_hex(end_colour), 0);
}

static void style_choices(struct clash_card *card) {
  for (int i = 0; i < CHOICE_LIMIT; i++) {
    show(card->rows[i], i < card->count);
    const int focused = i == card->selected;
    lv_obj_set_style_bg_color(card->rows[i],
      lv_color_hex(focused ? COLOUR_PRIMARY : COLOUR_SURFACE_2), 0);
    lv_obj_set_style_text_color(card->labels[i],
      lv_color_hex(focused ? COLOUR_ON_PRIMARY : COLOUR_TEXT_1), 0);
    if (focused) lv_obj_set_style_text_color(card->ends[i], lv_color_hex(COLOUR_ON_PRIMARY), 0);
  }
}

static void describe_when(const struct ui_clash *clash, char *out, size_t size) {
  char day[UI_TEXT];
  char span[UI_TEXT];
  ui_guide_format_day(clash->start, clock_now ? clock_now : (int64_t)time(NULL), 1, day,
    sizeof day);
  ui_guide_format_span(clash->start, clash->stop, clock_24_hour, span, sizeof span);
  snprintf(out, size, "%s · %s", day, span);
}

static void skip_network(int index) {
  if (index < 0 || index >= sheet_clash.network_count) return;
  for (int i = 0; i < sheet_clash.network_count; i++) {
    sheet_clash.networks[i].skipped = i == index;
  }
  request(UI_SCHEDULE_SKIP_NETWORK, sheet_clash.networks[index].uuid);
}

static void choose_prompt(enum prompt_choice choice) {
  show(prompt.backdrop, 0);
  if (choice == PROMPT_RECORD_AND_SKIP) request(UI_SCHEDULE_SKIP_NETWORK, prompt_details.skip_uuid);
  if (choice == PROMPT_CHOOSE) ui_clash_sheet_open(&prompt_details.clash);
  if (choice != PROMPT_DONT_RECORD) return;
  if (prompt_details.series[0]) request(UI_SCHEDULE_CANCEL_SERIES, prompt_details.series);
  else request(UI_SCHEDULE_CANCEL, prompt_details.uuid);
}

static void request(enum ui_schedule_action action, const char *uuid) {
  if (schedule_handler && uuid[0]) schedule_handler(action, uuid);
}

static void present(struct clash_card *card) {
  show(card->backdrop, 1);
  lv_obj_move_foreground(card->backdrop);
}

static void show(lv_obj_t *object, int visible) {
  if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
