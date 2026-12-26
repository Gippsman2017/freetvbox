#include <string.h>
#include "ui_title_text.h"

static int continuation(unsigned char byte);
static int sequence_length(unsigned char lead);
static uint32_t lead_bits(unsigned char lead, int length);
static int overlong(uint32_t point, int length);
static int unsafe_in_network_name(uint32_t point);
static void drop_leading_marks(char *text);
static void trim_spaces(char *text);

int ui_utf8_sequence(const char *text, uint32_t *point) {
  const unsigned char *bytes = (const unsigned char *)text;
  const int length = sequence_length(bytes[0]);
  if (!length) return 0;
  uint32_t value = lead_bits(bytes[0], length);
  for (int i = 1; i < length; i++) {
    if (!continuation(bytes[i])) return 0;
    value = value << 6 | (bytes[i] & 0x3f);
  }
  if (overlong(value, length) || value > 0x10ffff) return 0;
  if (value >= 0xd800 && value <= 0xdfff) return 0;
  *point = value;
  return length;
}

int ui_utf8_printable(uint32_t point) {
  if (point < 0x20 || point == 0x7f) return 0;
  if (point >= 0x80 && point < 0xa0) return 0;
  return point != 0x2028 && point != 0x2029 && point != 0xfeff;
}

int ui_utf8_characters(const char *text) {
  int count = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at; at++) {
    if (!continuation(*at)) count++;
  }
  return count;
}

int ui_title_text_clean(const char *text, char *out, size_t size, int most_characters) {
  size_t used = 0;
  int characters = 0;
  const char *at = text ? text : "";
  while (*at && characters < most_characters) {
    uint32_t point;
    const int length = ui_utf8_sequence(at, &point);
    if (!length) {
      at++;
      continue;
    }
    if (ui_utf8_printable(point)) {
      if (used + (size_t)length >= size) break;
      memcpy(out + used, at, (size_t)length);
      used += (size_t)length;
      characters++;
    }
    at += length;
  }
  out[used] = '\0';
  trim_spaces(out);
  return ui_utf8_characters(out);
}

void ui_title_network_name(const char *title, char *out, size_t size) {
  char clean[UI_TITLE_TEXT_BYTES];
  ui_title_text_clean(title, clean, sizeof clean, UI_TITLE_TEXT_BYTES);
  size_t used = 0;
  for (const char *at = clean; *at;) {
    uint32_t point = 0;
    const int length = ui_utf8_sequence(at, &point);
    if (!unsafe_in_network_name(point) && used + (size_t)length < size) {
      memcpy(out + used, at, (size_t)length);
      used += (size_t)length;
    }
    at += length;
  }
  out[used] = '\0';
  drop_leading_marks(out);
  trim_spaces(out);
  if (out[0]) return;
  strncpy(out, UI_TITLE_FALLBACK_NAME, size - 1);
  out[size - 1] = '\0';
}

static int continuation(unsigned char byte) {
  return (byte & 0xc0) == 0x80;
}

static int sequence_length(unsigned char lead) {
  if (lead < 0x80) return 1;
  if (lead >= 0xc2 && lead <= 0xdf) return 2;
  if (lead >= 0xe0 && lead <= 0xef) return 3;
  if (lead >= 0xf0 && lead <= 0xf4) return 4;
  return 0;
}

static uint32_t lead_bits(unsigned char lead, int length) {
  static const unsigned char masks[] = {0, 0x7f, 0x1f, 0x0f, 0x07};
  return lead & masks[length];
}

static int overlong(uint32_t point, int length) {
  static const uint32_t smallest[] = {0, 0, 0x80, 0x800, 0x10000};
  return point < smallest[length];
}

static int unsafe_in_network_name(uint32_t point) {
  return point == '"' || point == '&' || point == '<' || point == '>' || point == '\\' ||
    point == '`';
}

static void drop_leading_marks(char *text) {
  size_t start = 0;
  while (text[start] == '=' || text[start] == '#' || text[start] == ' ') start++;
  memmove(text, text + start, strlen(text + start) + 1);
}

static void trim_spaces(char *text) {
  size_t start = 0;
  while (text[start] == ' ') start++;
  memmove(text, text + start, strlen(text + start) + 1);
  size_t end = strlen(text);
  while (end > 0 && text[end - 1] == ' ') text[--end] = '\0';
}
