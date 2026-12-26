#include "board_text.h"

#include <stdlib.h>
#include <string.h>
#include "fonts.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "stb/stb_truetype_htcw.h"
#pragma GCC diagnostic pop

#define TEXT_LIMIT 64

struct text_metrics {
  float scale;
  int line_height;
  int base_line;
  int kerning;
};

struct text_glyph {
  int index;
  int advance;
};

static const stbtt_fontinfo *font_ready(enum board_font face);
static struct text_metrics measure_font(const stbtt_fontinfo *font, int pixel_size);
static int lay_out(const stbtt_fontinfo *font, const char *text,
  const struct text_metrics *metrics, struct text_glyph *glyphs);
static int glyph_advance(const stbtt_fontinfo *font, const struct text_metrics *metrics, int glyph,
  int next);
static int next_code_point(const char **text);
static void draw_glyph(const stbtt_fontinfo *font, struct sprite_image *image,
  const struct text_metrics *metrics, int glyph, int pen, uint32_t colour);

static const unsigned char *const font_files[BOARD_FONTS] = {figtree_semibold, figtree_medium};
static stbtt_fontinfo fonts[BOARD_FONTS];
static int font_states[BOARD_FONTS];

int board_text_make(struct sprite_image *image, const char *text, int pixel_size,
  uint32_t colour) {
  return board_text_make_in(image, text, BOARD_FONT_SEMIBOLD, pixel_size, colour);
}

int board_text_make_in(struct sprite_image *image, const char *text, enum board_font face,
  int pixel_size, uint32_t colour) {
  return board_text_make_spaced(image, text, face, pixel_size, colour, 0);
}

int board_text_make_spaced(struct sprite_image *image, const char *text, enum board_font face,
  int pixel_size, uint32_t colour, int spacing) {
  sprite_image_free(image);
  const stbtt_fontinfo *font = font_ready(face);
  if (!font || pixel_size <= 0) return 1;
  const struct text_metrics metrics = measure_font(font, pixel_size);
  struct text_glyph glyphs[TEXT_LIMIT];
  const int count = lay_out(font, text, &metrics, glyphs);
  for (int i = 0; i + 1 < count; i++) glyphs[i].advance += spacing;
  int width = 0;
  for (int i = 0; i < count; i++) width += glyphs[i].advance;
  if (sprite_image_make(image, width, metrics.line_height)) return 1;
  memset(image->pixels, 0, (size_t)width * (size_t)metrics.line_height * sizeof image->pixels[0]);
  int pen = 0;
  for (int i = 0; i < count; i++) {
    draw_glyph(font, image, &metrics, glyphs[i].index, pen, colour);
    pen += glyphs[i].advance;
  }
  return sprite_image_prepare(image);
}

int board_text_ink(enum board_font face, int pixel_size, int code_point, struct board_ink *ink) {
  const stbtt_fontinfo *font = font_ready(face);
  if (!font || pixel_size <= 0) return 1;
  const struct text_metrics metrics = measure_font(font, pixel_size);
  const int glyph = stbtt_FindGlyphIndex(font, code_point);
  int x1 = 0;
  int y1 = 0;
  int x2 = 0;
  int y2 = 0;
  stbtt_GetGlyphBitmapBox(font, glyph, metrics.scale, metrics.scale, &x1, &y1, &x2, &y2);
  const int box_width = x2 - x1 + 1;
  const int box_height = y2 - y1 + 1;
  const int baseline = metrics.line_height - metrics.base_line;
  const int advance = glyph_advance(font, &metrics, glyph, 0);
  *ink = (struct board_ink){baseline + y2 - box_height / 2, (advance - 2 * x1 - box_width) / 2};
  return 0;
}

float board_text_digit_middle(enum board_font face, int pixel_size) {
  const stbtt_fontinfo *font = font_ready(face);
  if (!font || pixel_size <= 0) return 0;
  const struct text_metrics metrics = measure_font(font, pixel_size);
  int x1 = 0;
  int y1 = 0;
  int x2 = 0;
  int y2 = 0;
  stbtt_GetGlyphBitmapBox(font, stbtt_FindGlyphIndex(font, '1'), metrics.scale, metrics.scale,
    &x1, &y1, &x2, &y2);
  const int first_row = metrics.line_height - metrics.base_line + y1 - 1;
  return (float)first_row + (float)(y2 - y1) / 2;
}

static const stbtt_fontinfo *font_ready(enum board_font face) {
  if (face < 0 || face >= BOARD_FONTS) return NULL;
  if (!font_states[face]) {
    const int offset = stbtt_GetFontOffsetForIndex(font_files[face], 0);
    font_states[face] = offset >= 0 && stbtt_InitFont(&fonts[face], font_files[face], offset) ?
      1 : -1;
  }
  return font_states[face] > 0 ? &fonts[face] : NULL;
}

static struct text_metrics measure_font(const stbtt_fontinfo *font, int pixel_size) {
  const float scale = stbtt_ScaleForMappingEmToPixels(font, (float)pixel_size);
  int ascent = 0;
  int descent = 0;
  int line_gap = 0;
  stbtt_GetFontVMetrics(font, &ascent, &descent, &line_gap);
  return (struct text_metrics){scale, (int)(scale * (float)(ascent - descent + line_gap)),
    (int)(scale * (float)(line_gap - descent)), stbtt_KernTableCheck(font) != 0};
}

static int lay_out(const stbtt_fontinfo *font, const char *text,
  const struct text_metrics *metrics, struct text_glyph *glyphs) {
  int count = 0;
  while (*text && count < TEXT_LIMIT) {
    glyphs[count++].index = stbtt_FindGlyphIndex(font, next_code_point(&text));
  }
  for (int i = 0; i < count; i++) {
    const int next = i + 1 < count ? glyphs[i + 1].index : 0;
    glyphs[i].advance = glyph_advance(font, metrics, glyphs[i].index, next);
  }
  return count;
}

static int glyph_advance(const stbtt_fontinfo *font, const struct text_metrics *metrics, int glyph,
  int next) {
  int advance = 0;
  int bearing = 0;
  stbtt_GetGlyphHMetrics(font, glyph, &advance, &bearing);
  const int kern = metrics->kerning && next ? stbtt_GetGlyphKernAdvance(font, glyph, next) : 0;
  return (int)(uint16_t)(metrics->scale * (float)(advance + kern) + 0.5f);
}

static int next_code_point(const char **text) {
  const unsigned char *at = (const unsigned char *)*text;
  const int trailing = at[0] >= 0xf0 ? 3 : at[0] >= 0xe0 ? 2 : at[0] >= 0xc0 ? 1 : 0;
  int code = trailing ? at[0] & (0x3f >> trailing) : at[0];
  int used = 1;
  for (; used <= trailing && (at[used] & 0xc0) == 0x80; used++) {
    code = code << 6 | (at[used] & 0x3f);
  }
  *text += used;
  return code;
}

static void draw_glyph(const stbtt_fontinfo *font, struct sprite_image *image,
  const struct text_metrics *metrics, int glyph, int pen, uint32_t colour) {
  int x1 = 0;
  int y1 = 0;
  int x2 = 0;
  int y2 = 0;
  stbtt_GetGlyphBitmapBox(font, glyph, metrics->scale, metrics->scale, &x1, &y1, &x2, &y2);
  const int box_width = x2 - x1 + 1;
  const int box_height = y2 - y1 + 1;
  unsigned char *coverage = calloc((size_t)box_width * (size_t)box_height, 1);
  if (!coverage) return;
  stbtt_MakeGlyphBitmap(font, coverage, box_width, box_height, box_width, metrics->scale,
    metrics->scale, glyph);
  const int left = pen + x1;
  const int top = metrics->line_height - metrics->base_line - box_height + y2;
  for (int y = 0; y < box_height; y++) {
    if (top + y < 0 || top + y >= image->height) continue;
    uint32_t *row = image->pixels + (size_t)(top + y) * (size_t)image->width;
    for (int x = 0; x < box_width; x++) {
      if (left + x < 0 || left + x >= image->width) continue;
      const uint32_t cover = coverage[(size_t)y * (size_t)box_width + (size_t)x];
      if (cover > row[left + x] >> 24) row[left + x] = cover << 24 | (colour & 0xffffffU);
    }
  }
  free(coverage);
}
