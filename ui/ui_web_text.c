#include <string.h>
#include "ui_internal.h"

#define ADDRESS_MARKER "{address}"
#define EXACT_MARK '`'

enum join { NEW_PARAGRAPH, NEW_WORD, KEPT_WITH_SPACE, GLUED };

struct piece {
  const char *text;
  size_t length;
  int is_chip;
  enum join join;
};

struct flow {
  lv_obj_t *box;
  char *text;
  struct flow *next;
};

static struct flow *flows;

static struct flow *find_flow(lv_obj_t *box);
static void forget_flow(lv_event_t *event);
static void build_flow(struct flow *flow);
static void build_label(struct flow *flow);
static void build_pieces(lv_obj_t *box, const struct piece *pieces, int count);
static int split_pieces(const char *text, struct piece *pieces);
static size_t read_piece(const char *cursor, struct piece *piece);
static void keep_endings_together(struct piece *pieces, int count);
static void keep_ending_together(struct piece *pieces, int first, int end);
static int unit_start(const struct piece *pieces, int first, int end);
static lv_obj_t *build_row(lv_obj_t *box);
static lv_obj_t *build_piece(lv_obj_t *row, const struct piece *piece);
static void share_baseline(lv_obj_t *row, lv_obj_t *chip);
static int baseline_of(const lv_font_t *font);
static int space_width(lv_obj_t *box);

lv_obj_t *ui_web_text_create(lv_obj_t *parent, const lv_font_t *font, uint32_t colour, int width) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(box, width, LV_SIZE_CONTENT);
  lv_obj_set_style_text_font(box, font, 0);
  lv_obj_set_style_text_color(box, lv_color_hex(colour), 0);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_column(box, lv_font_get_glyph_width(font, ' ', 0), 0);
  struct flow *flow = lv_malloc_zeroed(sizeof *flow);
  LV_ASSERT_MALLOC(flow);
  flow->box = box;
  flow->next = flows;
  flows = flow;
  lv_obj_add_event_cb(box, forget_flow, LV_EVENT_DELETE, NULL);
  return box;
}

void ui_web_text_set(lv_obj_t *box, const char *text) {
  struct flow *flow = find_flow(box);
  if (!flow || (flow->text && !strcmp(flow->text, text))) return;
  lv_free(flow->text);
  flow->text = lv_strdup(text);
  LV_ASSERT_MALLOC(flow->text);
  build_flow(flow);
}

void ui_web_text_refresh(void) {
  for (struct flow *flow = flows; flow; flow = flow->next) {
    if (flow->text && strstr(flow->text, ADDRESS_MARKER)) build_flow(flow);
  }
}

static struct flow *find_flow(lv_obj_t *box) {
  for (struct flow *flow = flows; flow; flow = flow->next) if (flow->box == box) return flow;
  return NULL;
}

static void forget_flow(lv_event_t *event) {
  for (struct flow **link = &flows; *link; link = &(*link)->next) {
    if ((*link)->box != lv_event_get_target(event)) continue;
    struct flow *gone = *link;
    *link = gone->next;
    lv_free(gone->text);
    lv_free(gone);
    return;
  }
}

static void build_flow(struct flow *flow) {
  lv_obj_clean(flow->box);
  const int has_box = strchr(flow->text, EXACT_MARK) || strstr(flow->text, ADDRESS_MARKER);
  if (!has_box) {
    build_label(flow);
    return;
  }
  struct piece *pieces = lv_malloc((strlen(flow->text) + 1) * sizeof *pieces);
  LV_ASSERT_MALLOC(pieces);
  const int count = split_pieces(flow->text, pieces);
  keep_endings_together(pieces, count);
  build_pieces(flow->box, pieces, count);
  lv_free(pieces);
}

static void build_label(struct flow *flow) {
  if (!flow->text[0]) return;
  lv_obj_t *label = lv_label_create(flow->box);
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(label, lv_obj_get_style_width(flow->box, 0));
  ui_set_wrapped_text(label, flow->text);
}

static void build_pieces(lv_obj_t *box, const struct piece *pieces, int count) {
  const int centred = lv_obj_get_style_text_align(box, 0) == LV_TEXT_ALIGN_CENTER;
  lv_obj_set_flex_align(box, centred ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
    LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
  lv_obj_t *row = NULL;
  for (int i = 0; i < count; i++) {
    const enum join join = pieces[i].join;
    if (join == NEW_PARAGRAPH || join == NEW_WORD) row = build_row(box);
    if (join == NEW_PARAGRAPH) lv_obj_add_flag(row, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    lv_obj_t *part = build_piece(row, &pieces[i]);
    if (join == KEPT_WITH_SPACE) lv_obj_set_style_margin_left(part, space_width(box), 0);
  }
}

static int split_pieces(const char *text, struct piece *pieces) {
  int count = 0;
  enum join join = NEW_PARAGRAPH;
  for (const char *cursor = text; *cursor;) {
    if (*cursor == '\n') {
      join = NEW_PARAGRAPH;
      cursor++;
      continue;
    }
    if (*cursor == ' ') {
      if (join == GLUED) join = NEW_WORD;
      cursor++;
      continue;
    }
    const size_t taken = read_piece(cursor, &pieces[count]);
    const int dropped_address = !pieces[count].length;
    cursor += taken;
    if (dropped_address) {
      if (join == NEW_WORD) join = GLUED;
      continue;
    }
    pieces[count++].join = join;
    join = GLUED;
  }
  return count;
}

static size_t read_piece(const char *cursor, struct piece *piece) {
  const size_t marker_length = strlen(ADDRESS_MARKER);
  if (!strncmp(cursor, ADDRESS_MARKER, marker_length)) {
    const char *address = ui_web_app_address();
    *piece = (struct piece){.text = address, .length = strlen(address), .is_chip = 1};
    return marker_length;
  }
  const char *closing = *cursor == EXACT_MARK ? strchr(cursor + 1, EXACT_MARK) : NULL;
  if (closing) {
    *piece = (struct piece){.text = cursor + 1, .length = (size_t)(closing - cursor - 1),
      .is_chip = 1};
    return piece->length + 2;
  }
  size_t length = 1 + strcspn(cursor + 1, " \n`");
  const char *marker = strstr(cursor, ADDRESS_MARKER);
  if (marker && (size_t)(marker - cursor) < length) length = (size_t)(marker - cursor);
  *piece = (struct piece){.text = cursor, .length = length};
  return length;
}

static void keep_endings_together(struct piece *pieces, int count) {
  int first = 0;
  for (int i = 1; i <= count; i++) {
    if (i < count && pieces[i].join != NEW_PARAGRAPH) continue;
    keep_ending_together(pieces, first, i);
    first = i;
  }
}

static void keep_ending_together(struct piece *pieces, int first, int end) {
  const int last = unit_start(pieces, first, end);
  if (last <= first) return;
  pieces[last].join = KEPT_WITH_SPACE;
  const int before = pieces[last].is_chip ? unit_start(pieces, first, last) : first;
  if (before > first) pieces[before].join = KEPT_WITH_SPACE;
}

static int unit_start(const struct piece *pieces, int first, int end) {
  int start = end - 1;
  while (start > first && pieces[start].join != NEW_WORD) start--;
  return start;
}

static lv_obj_t *build_row(lv_obj_t *box) {
  lv_obj_t *row = lv_obj_create(box);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_size(row, LV_SIZE_CONTENT,
    lv_font_get_line_height(lv_obj_get_style_text_font(box, 0)));
  lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  return row;
}

static lv_obj_t *build_piece(lv_obj_t *row, const struct piece *piece) {
  char *text = lv_strndup(piece->text, piece->length);
  LV_ASSERT_MALLOC(text);
  lv_obj_t *part = piece->is_chip ? ui_inline_chip(row, text) : lv_label_create(row);
  if (piece->is_chip) share_baseline(row, part);
  else lv_label_set_text(part, text);
  lv_free(text);
  return part;
}

static void share_baseline(lv_obj_t *row, lv_obj_t *chip) {
  const lv_font_t *sentence = lv_obj_get_style_text_font(row, 0);
  const lv_font_t *boxed = lv_obj_get_style_text_font(lv_obj_get_child(chip, 0), 0);
  const int chip_height = lv_obj_get_style_height(chip, 0);
  const int text_top = (chip_height - lv_font_get_line_height(boxed)) / 2;
  lv_obj_set_style_margin_top(chip, baseline_of(sentence) - baseline_of(boxed) - text_top, 0);
}

static int baseline_of(const lv_font_t *font) {
  return lv_font_get_line_height(font) - font->base_line;
}

static int space_width(lv_obj_t *box) {
  return lv_font_get_glyph_width(lv_obj_get_style_text_font(box, 0), ' ', 0);
}
