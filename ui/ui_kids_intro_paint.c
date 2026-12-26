#include <math.h>
#include <string.h>
#include "ui_kids_intro_paint.h"

#define PI_F 3.14159265f
#define SOLID 0xff000000U
#define LEVEL 0.000001f
#define SOFT 0.5f
#define DISC_INSET 2.0f

struct reach {
  float from;
  float to;
};

struct slanted {
  float level;
  float lean;
  float half_width;
  float half_height;
  float corner;
};

static uint32_t *row_of(const struct ui_kids_canvas *canvas, int y);
static struct reach within(float slope, float offset, float limit);
static struct reach shared_reach(struct reach a, struct reach b);
static struct reach solid_reach(const struct slanted *box, float down);
static float coverage(const struct slanted *box, float across, float down);
static void paint_edge(uint32_t *row, int from, int to, const struct slanted *box, float centre_x,
  float down, uint32_t colour);
static uint32_t blended(uint32_t below, uint32_t above, uint32_t share);
static uint32_t sample(const struct ui_kids_photo *photo, float x, float y);
static int limited(int value, int from, int to);

struct ui_kids_area ui_kids_area_of(const struct ui_kids_box *box) {
  const float turn = box->degrees * PI_F / 180;
  const float level = fabsf(cosf(turn));
  const float lean = box->degrees == 0 ? 0 : fabsf(sinf(turn));
  const float half_width = (box->width * level + box->height * lean) / 2 + SOFT;
  const float half_height = (box->width * lean + box->height * level) / 2 + SOFT;
  return (struct ui_kids_area){(int)floorf(box->x - half_width), (int)floorf(box->y - half_height),
    (int)ceilf(box->x + half_width), (int)ceilf(box->y + half_height)};
}

struct ui_kids_area ui_kids_area_shared(struct ui_kids_area a, struct ui_kids_area b) {
  return (struct ui_kids_area){a.left > b.left ? a.left : b.left, a.top > b.top ? a.top : b.top,
    a.right < b.right ? a.right : b.right, a.bottom < b.bottom ? a.bottom : b.bottom};
}

int ui_kids_area_empty(struct ui_kids_area area) {
  return area.right <= area.left || area.bottom <= area.top;
}

void ui_kids_paint_ground(const struct ui_kids_canvas *canvas, uint32_t colour) {
  const struct ui_kids_area *clip = &canvas->clip;
  for (int y = clip->top; y < clip->bottom; y++) {
    uint32_t *row = row_of(canvas, y);
    for (int x = clip->left; x < clip->right; x++) row[x] = SOLID | colour;
  }
}

void ui_kids_paint_box(const struct ui_kids_canvas *canvas, const struct ui_kids_box *box) {
  const struct ui_kids_area area = ui_kids_area_shared(ui_kids_area_of(box), canvas->clip);
  if (ui_kids_area_empty(area)) return;
  const float turn = box->degrees * PI_F / 180;
  const float roundest = fminf(box->width, box->height) / 2;
  const struct slanted slanted = {
    .level = box->degrees == 0 ? 1 : cosf(turn), .lean = box->degrees == 0 ? 0 : sinf(turn),
    .half_width = box->width / 2, .half_height = box->height / 2,
    .corner = fmaxf(fminf(box->corner, roundest), SOFT),
  };
  const uint32_t colour = SOLID | box->colour;
  for (int y = area.top; y < area.bottom; y++) {
    uint32_t *row = row_of(canvas, y);
    const float down = (float)y + SOFT - box->y;
    const struct reach solid = solid_reach(&slanted, down);
    const int none = solid.from > solid.to;
    const int from = none ? area.right
      : limited((int)ceilf(solid.from + box->x - SOFT), area.left, area.right);
    const int to = none ? area.right
      : limited((int)floorf(solid.to + box->x - SOFT) + 1, from, area.right);
    paint_edge(row, area.left, from, &slanted, box->x, down, colour);
    for (int x = from; x < to; x++) row[x] = colour;
    paint_edge(row, to, area.right, &slanted, box->x, down, colour);
  }
}

void ui_kids_paint_mask(const struct ui_kids_canvas *canvas, const struct ui_kids_mask *mask,
  int left, int top, uint32_t colour) {
  const struct ui_kids_area whole = {left, top, left + mask->width, top + mask->height};
  const struct ui_kids_area area = ui_kids_area_shared(whole, canvas->clip);
  for (int y = area.top; y < area.bottom; y++) {
    const uint8_t *shades = mask->shades + (y - top) * mask->row_bytes - left;
    uint32_t *row = row_of(canvas, y);
    for (int x = area.left; x < area.right; x++) {
      const uint32_t shade = shades[x];
      if (!shade) continue;
      row[x] = shade == 255 ? SOLID | colour : blended(row[x], colour, shade);
    }
  }
}

void ui_kids_paint_piece(const struct ui_kids_canvas *canvas, const struct ui_kids_photo *photo,
  struct ui_kids_area piece, int shift, int corner) {
  const struct ui_kids_area whole = {0, 0, photo->width, photo->height};
  const struct ui_kids_area kept = ui_kids_area_shared(piece, whole);
  const struct ui_kids_area moved = {kept.left, kept.top + shift, kept.right, kept.bottom};
  const struct ui_kids_area area = ui_kids_area_shared(moved, canvas->clip);
  if (ui_kids_area_empty(area)) return;
  const struct slanted round = {.level = 1, .half_width = (float)(piece.right - piece.left) / 2,
    .half_height = (float)(piece.bottom - piece.top) / 2, .corner = (float)corner};
  const float centre_x = (float)(piece.left + piece.right) / 2;
  const float centre_y = (float)(piece.top + piece.bottom) / 2;
  for (int y = area.top; y < area.bottom; y++) {
    const uint32_t *source = photo->pixels + (y - shift) * photo->width;
    uint32_t *row = row_of(canvas, y);
    const int in_corners = corner && (y < piece.top + corner || y >= piece.bottom - corner);
    const int from = in_corners ? limited(piece.left + corner, area.left, area.right) : area.left;
    const int to = in_corners ? limited(piece.right - corner, from, area.right) : area.right;
    const float down = (float)y + SOFT - centre_y;
    memcpy(row + from, source + from, (size_t)(to - from) * sizeof *row);
    for (int x = area.left; x < area.right; x++) {
      if (x == from) x = to;
      if (x >= area.right) break;
      const float share = coverage(&round, (float)x + SOFT - centre_x, down);
      if (share > 0) row[x] = blended(row[x], source[x], (uint32_t)(share * 255 + SOFT));
    }
  }
}

void ui_kids_paint_zoomed(const struct ui_kids_canvas *canvas, const struct ui_kids_photo *photo,
  const struct ui_kids_box *disc, float scale) {
  const float reach = fminf(disc->width / 2 - DISC_INSET, disc->width * scale / 2 - 1);
  if (reach <= 0) return;
  const struct ui_kids_box round = {disc->x, disc->y, reach * 2, reach * 2, reach, 0, 0};
  const struct ui_kids_area area = ui_kids_area_shared(ui_kids_area_of(&round), canvas->clip);
  const struct slanted edge = {.level = 1, .half_width = reach, .half_height = reach,
    .corner = reach};
  for (int y = area.top; y < area.bottom; y++) {
    uint32_t *row = row_of(canvas, y);
    const float down = (float)y + SOFT - disc->y;
    for (int x = area.left; x < area.right; x++) {
      const float across = (float)x + SOFT - disc->x;
      const float share = coverage(&edge, across, down);
      if (share <= 0) continue;
      const uint32_t colour = sample(photo, disc->x + across / scale, disc->y + down / scale);
      row[x] = blended(row[x], colour, (uint32_t)(share * 255 + SOFT));
    }
  }
}

static uint32_t *row_of(const struct ui_kids_canvas *canvas, int y) {
  return canvas->pixels + (y - canvas->top) * canvas->row_pixels - canvas->left;
}

static struct reach within(float slope, float offset, float limit) {
  if (limit < 0) return (struct reach){1, 0};
  if (fabsf(slope) < LEVEL) {
    return fabsf(offset) <= limit ? (struct reach){-1e6f, 1e6f} : (struct reach){1, 0};
  }
  const float a = (-limit - offset) / slope;
  const float b = (limit - offset) / slope;
  return a < b ? (struct reach){a, b} : (struct reach){b, a};
}

static struct reach shared_reach(struct reach a, struct reach b) {
  return (struct reach){fmaxf(a.from, b.from), fminf(a.to, b.to)};
}

static struct reach solid_reach(const struct slanted *box, float down) {
  const float across = down * box->lean;
  const float along = down * box->level;
  const struct reach wide = shared_reach(within(box->level, across, box->half_width - SOFT),
    within(-box->lean, along, box->half_height - box->corner));
  const struct reach tall = shared_reach(within(box->level, across, box->half_width - box->corner),
    within(-box->lean, along, box->half_height - SOFT));
  return wide.to - wide.from >= tall.to - tall.from ? wide : tall;
}

static float coverage(const struct slanted *box, float across, float down) {
  const float x = fabsf(across * box->level + down * box->lean) - box->half_width + box->corner;
  const float y = fabsf(down * box->level - across * box->lean) - box->half_height + box->corner;
  const float outside = x > 0 && y > 0 ? sqrtf(x * x + y * y) : fmaxf(x, y);
  const float share = SOFT + box->corner - outside;
  return share < 0 ? 0 : share > 1 ? 1 : share;
}

static void paint_edge(uint32_t *row, int from, int to, const struct slanted *box, float centre_x,
  float down, uint32_t colour) {
  for (int x = from; x < to; x++) {
    const float share = coverage(box, (float)x + SOFT - centre_x, down);
    if (share > 0) row[x] = blended(row[x], colour, (uint32_t)(share * 255 + SOFT));
  }
}

static uint32_t blended(uint32_t below, uint32_t above, uint32_t share) {
  const uint32_t part = share + (share >> 7);
  const uint32_t sides = (below & 0xff00ffU) * (256 - part) + (above & 0xff00ffU) * part;
  const uint32_t middle = (below & 0xff00U) * (256 - part) + (above & 0xff00U) * part;
  return SOLID | (sides >> 8 & 0xff00ffU) | (middle >> 8 & 0xff00U);
}

static uint32_t sample(const struct ui_kids_photo *photo, float x, float y) {
  const float left = floorf(x - SOFT);
  const float top = floorf(y - SOFT);
  const uint32_t across = (uint32_t)((x - SOFT - left) * 255);
  const uint32_t down = (uint32_t)((y - SOFT - top) * 255);
  const int x0 = limited((int)left, 0, photo->width - 1);
  const int x1 = limited((int)left + 1, 0, photo->width - 1);
  const uint32_t *upper = photo->pixels + limited((int)top, 0, photo->height - 1) * photo->width;
  const uint32_t *lower = photo->pixels +
    limited((int)top + 1, 0, photo->height - 1) * photo->width;
  return blended(blended(upper[x0], upper[x1], across), blended(lower[x0], lower[x1], across),
    down);
}

static int limited(int value, int from, int to) {
  return value < from ? from : value > to ? to : value;
}
