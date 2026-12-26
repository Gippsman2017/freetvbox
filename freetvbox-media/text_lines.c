#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "text_lines.h"

#define TITLE_START "StreamTitle='"
#define TITLE_END "';"
#define STATION_HEADER "icy-name:"
#define CAPTION_HEADER "CaptionInfo.sec:"
#define NOTE_BYTES 4096
#define BYTE_ORDER_MARK "\xef\xbb\xbf"

static const char *header_text(const char *headers, const char *header);
static size_t character_bytes(const unsigned char *at);
static size_t put_latin(unsigned char letter, char *out);
static void clean_note(const char *in, size_t in_size, char *out, size_t size);
static int blank(const unsigned char *at, size_t bytes);
static const uint16_t windows_letters[32] = {
  0x20ac, 0, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152,
  0, 0x17d, 0, 0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161,
  0x203a, 0x153, 0, 0x17e, 0x178,
};

void text_plain_subtitle(const char *in, size_t in_size, int skip_fields, char *out,
  size_t size) {
  char kept[TEXT_LINE_LIMIT];
  size_t used = 0;
  char closing = 0;
  for (size_t at = 0; at < in_size && in[at] && used + 1 < sizeof kept; at++) {
    const char letter = in[at];
    if (skip_fields) {
      skip_fields -= letter == ',';
      continue;
    }
    if (closing) {
      if (letter == closing) closing = 0;
      continue;
    }
    const char next = at + 1 < in_size ? in[at + 1] : 0;
    if (letter == '<' && next && strchr("/abcdefghijklmnopqrstuvwxyzBIUF", next)) closing = '>';
    else if (letter == '{' && next == '\\') closing = '}';
    else if (letter == '\\' && (next == 'N' || next == 'n' || next == 'h')) {
      kept[used++] = next == 'h' ? ' ' : '\n';
      at++;
    } else if (letter != '\r') kept[used++] = letter;
  }
  kept[used] = 0;
  text_drop_cut_letter(kept, sizeof kept);
  used = strlen(kept);
  while (used && (kept[used - 1] == '\n' || kept[used - 1] == ' ')) used--;
  kept[used] = 0;
  text_utf8(kept, out, size);
}

void text_drop_cut_letter(char *text, size_t size) {
  const size_t length = strlen(text);
  if (length + 1 < size) return;
  size_t start = length;
  while (start && length - start < 4 && (text[start - 1] & 0xc0) == 0x80) start--;
  if (!start || (unsigned char)text[start - 1] < 0xc0) return;
  if (!character_bytes((const unsigned char *)text + start - 1)) text[start - 1] = 0;
}

void text_utf8(const char *in, char *out, size_t size) {
  int whole = 1;
  const unsigned char *at = (const unsigned char *)in;
  while (whole && *at) {
    const size_t bytes = character_bytes(at);
    whole = bytes != 0;
    at += bytes;
  }
  size_t used = 0;
  for (at = (const unsigned char *)in; *at;) {
    const size_t bytes = whole ? character_bytes(at) : 1;
    if (used + (whole ? bytes : 3) >= size) break;
    if (whole) {
      memcpy(out + used, at, bytes);
      used += bytes;
    } else used += put_latin(*at, out + used);
    at += bytes;
  }
  if (size) out[used] = 0;
}

void text_stream_title(const char *packet, char *out, size_t size) {
  const char *start = strstr(packet, TITLE_START);
  if (!start) {
    out[0] = 0;
    return;
  }
  start += strlen(TITLE_START);
  const char *end = strstr(start, TITLE_END);
  if (!end) end = strrchr(start, '\'');
  clean_note(start, end ? (size_t)(end - start) : strlen(start), out, size);
}

void text_station_name(const char *headers, char *out, size_t size) {
  const char *name = header_text(headers, STATION_HEADER);
  out[0] = 0;
  if (name) clean_note(name, strcspn(name, "\n"), out, size);
}

void text_caption_address(const char *headers, char *out, size_t size) {
  const char *address = header_text(headers, CAPTION_HEADER);
  out[0] = 0;
  if (!address) return;
  address += strspn(address, " \t");
  const size_t length = strcspn(address, " \t\r\n");
  if (length >= size) return;
  memcpy(out, address, length);
  out[length] = 0;
}

int text_is_srt(const char *type) {
  static const char *const words[] = {"srt", "subrip"};
  const size_t length = strcspn(type, ":;");
  for (size_t at = 0; at < length; at++) {
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
      const size_t size = strlen(words[i]);
      if (at + size <= length && !strncasecmp(type + at, words[i], size)) return 1;
    }
  }
  return 0;
}

int text_is_web_page(const char *text) {
  if (!strncmp(text, BYTE_ORDER_MARK, strlen(BYTE_ORDER_MARK))) text += strlen(BYTE_ORDER_MARK);
  text += strspn(text, " \t\r\n");
  return !strncasecmp(text, "<!doctype html", 14) || !strncasecmp(text, "<html", 5);
}

void text_json(const char *in, char *out, size_t size) {
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)in; *at && used + 7 < size; at++) {
    if (*at == '"' || *at == '\\') {
      out[used++] = '\\';
      out[used++] = (char)*at;
    } else if (*at < 0x20) used += (size_t)snprintf(out + used, size - used, "\\u%04x", *at);
    else out[used++] = (char)*at;
  }
  if (size) out[used] = 0;
  while (used && (out[used - 1] & 0xc0) == 0x80) used--;
  if (used && !character_bytes((const unsigned char *)out + used - 1)) out[used - 1] = 0;
}

static const char *header_text(const char *headers, const char *header) {
  for (const char *line = headers; *line; line += strcspn(line, "\n"), line += *line == '\n') {
    if (!strncasecmp(line, header, strlen(header))) return line + strlen(header);
  }
  return NULL;
}

static void clean_note(const char *in, size_t in_size, char *out, size_t size) {
  static char kept[NOTE_BYTES];
  static char whole[NOTE_BYTES * 3];
  if (in_size >= sizeof kept) in_size = sizeof kept - 1;
  memcpy(kept, in, in_size);
  kept[in_size] = 0;
  text_drop_cut_letter(kept, sizeof kept);
  text_utf8(kept, whole, sizeof whole);
  size_t used = 0;
  int space_waits = 0;
  for (const unsigned char *at = (const unsigned char *)whole; *at;) {
    const size_t bytes = character_bytes(at);
    if (blank(at, bytes)) space_waits = used > 0;
    else {
      if (used + (size_t)space_waits + bytes >= size) break;
      if (space_waits) out[used++] = ' ';
      space_waits = 0;
      memcpy(out + used, at, bytes);
      used += bytes;
    }
    at += bytes;
  }
  out[used] = 0;
}

static int blank(const unsigned char *at, size_t bytes) {
  if (bytes == 1) return at[0] <= ' ' || at[0] == 0x7f;
  if (bytes == 2) return at[0] == 0xc2 && at[1] < 0xa0;
  if (bytes != 3 || at[0] != 0xe2) return 0;
  const int breaks_or_turns = at[1] == 0x80 && at[2] >= 0xa8 && at[2] <= 0xae;
  const int isolates = at[1] == 0x81 && at[2] >= 0xa6 && at[2] <= 0xa9;
  return breaks_or_turns || isolates;
}

static size_t character_bytes(const unsigned char *at) {
  if (at[0] < 0x80) return 1;
  const size_t bytes = at[0] >= 0xc2 && at[0] < 0xe0 ? 2
    : at[0] >= 0xe0 && at[0] < 0xf0 ? 3
    : at[0] >= 0xf0 && at[0] < 0xf5 ? 4 : 0;
  for (size_t i = 1; i < bytes; i++) if ((at[i] & 0xc0) != 0x80) return 0;
  if (at[0] == 0xe0 && at[1] < 0xa0) return 0;
  if (at[0] == 0xed && at[1] > 0x9f) return 0;
  if (at[0] == 0xf0 && at[1] < 0x90) return 0;
  if (at[0] == 0xf4 && at[1] > 0x8f) return 0;
  return bytes;
}

static size_t put_latin(unsigned char letter, char *out) {
  unsigned code = letter;
  if (letter >= 0x80 && letter < 0xa0) code = windows_letters[letter - 0x80];
  if (!code) code = '?';
  if (code < 0x80) {
    out[0] = (char)code;
    return 1;
  }
  if (code < 0x800) {
    out[0] = (char)(0xc0 | code >> 6);
    out[1] = (char)(0x80 | (code & 0x3f));
    return 2;
  }
  out[0] = (char)(0xe0 | code >> 12);
  out[1] = (char)(0x80 | (code >> 6 & 0x3f));
  out[2] = (char)(0x80 | (code & 0x3f));
  return 3;
}
