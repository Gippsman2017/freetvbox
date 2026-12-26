#include <string.h>
#include "teletext.h"

#define PACKET_SIZE 188
#define PES_HEADER 9
#define STREAM_PRIVATE_1 0xbd
#define DATA_IDENTIFIER_FIRST 0x10
#define DATA_IDENTIFIER_LAST 0x1f
#define DATA_UNIT_TELETEXT 0x02
#define DATA_UNIT_SUBTITLE 0x03
#define DATA_UNIT_LENGTH 44
#define UNIT_ADDRESS 2
#define UNIT_DATA 4
#define HEADER_UNITS 0
#define HEADER_TENS 1
#define HEADER_ERASE_BYTE 3
#define HEADER_MODE_BYTE 7
#define ERASE_BIT 0x8
#define SERIAL_BIT 0x1
#define LAST_ROW 24
#define START_BOX 0x0b
#define END_BOX 0x0a
#define UNKNOWN_PAGE 0xff
#define SPACE ' '

struct english_character {
  unsigned char code;
  const char *text;
};

static const struct english_character english_characters[] = {
  {0x23, "\xc2\xa3"}, {0x5b, "\xe2\x86\x90"}, {0x5c, "\xc2\xbd"}, {0x5d, "\xe2\x86\x92"},
  {0x5e, "\xe2\x86\x91"}, {0x5f, "#"}, {0x60, "\xe2\x80\x94"}, {0x7b, "\xc2\xbc"}, {0x7c, "|"},
  {0x7d, "\xc2\xbe"}, {0x7e, "\xc3\xb7"},
};

static void start_pes(struct teletext_decoder *decoder);
static void append_pes(struct teletext_decoder *decoder, const unsigned char *data, size_t size);
static void finish_pes(struct teletext_decoder *decoder);
static void read_pes_pts(struct teletext_decoder *decoder);
static void take_unit(struct teletext_decoder *decoder, const unsigned char *unit);
static void take_header(struct teletext_decoder *decoder, unsigned magazine,
  const unsigned char *data);
static void take_row(struct teletext_decoder *decoder, unsigned magazine, unsigned row,
  const unsigned char *data);
static void emit_page(struct teletext_decoder *decoder);
static void clear_rows(struct teletext_decoder *decoder);
static void decode_row(const unsigned char *data, int english, char *out, size_t size);
static size_t append_character(char *out, size_t used, size_t size, unsigned char code,
  int english);
static void collapse_spaces(char *text);
static unsigned char reverse_bits(unsigned char byte);
static int odd_parity(unsigned char byte);
static unsigned payload_offset(const unsigned char *packet);
static unsigned our_magazine(const struct teletext_decoder *decoder);

void teletext_init(struct teletext_decoder *decoder, uint16_t pid, uint16_t page,
  teletext_cue_fn on_cue, void *context) {
  memset(decoder, 0, sizeof *decoder);
  decoder->pid = pid;
  decoder->page = page;
  decoder->on_cue = on_cue;
  decoder->context = context;
  decoder->english = 1;
}

void teletext_take_packet(struct teletext_decoder *decoder, const unsigned char *packet) {
  const uint16_t pid = (uint16_t)(((packet[1] & 0x1f) << 8) | packet[2]);
  if (packet[0] != 0x47 || pid != decoder->pid) return;
  const unsigned at = payload_offset(packet);
  if (!at) return;
  if (packet[1] & 0x40) {
    if (decoder->pes_open) finish_pes(decoder);
    start_pes(decoder);
  }
  if (!decoder->pes_open) return;
  append_pes(decoder, packet + at, PACKET_SIZE - at);
  if (decoder->pes_wanted && decoder->pes_used >= decoder->pes_wanted) finish_pes(decoder);
}

int teletext_unhamming(unsigned char byte) {
  static signed char table[256];
  static int built;
  if (!built) {
    memset(table, -1, sizeof table);
    for (int value = 0; value < 16; value++) {
      const int d1 = value & 1, d2 = (value >> 1) & 1, d3 = (value >> 2) & 1, d4 = (value >> 3) & 1;
      const int p1 = 1 ^ d1 ^ d3 ^ d4;
      const int p2 = 1 ^ d1 ^ d2 ^ d4;
      const int p3 = 1 ^ d1 ^ d2 ^ d3;
      const int p4 = 1 ^ p1 ^ d1 ^ p2 ^ d2 ^ p3 ^ d3 ^ d4;
      const unsigned char code = (unsigned char)(p1 | d1 << 1 | p2 << 2 | d2 << 3 | p3 << 4 |
        d3 << 5 | p4 << 6 | d4 << 7);
      table[code] = (signed char)value;
      for (int bit = 0; bit < 8; bit++) table[code ^ (1 << bit)] = (signed char)value;
    }
    built = 1;
  }
  return table[byte];
}

static void start_pes(struct teletext_decoder *decoder) {
  decoder->pes_open = 1;
  decoder->pes_used = 0;
  decoder->pes_wanted = 0;
}

static void append_pes(struct teletext_decoder *decoder, const unsigned char *data, size_t size) {
  if (decoder->pes_used + size > TELETEXT_PES_LIMIT) {
    decoder->pes_open = 0;
    return;
  }
  memcpy(decoder->pes + decoder->pes_used, data, size);
  decoder->pes_used += size;
  if (decoder->pes_wanted || decoder->pes_used < 6) return;
  const size_t length = ((size_t)decoder->pes[4] << 8) | decoder->pes[5];
  decoder->pes_wanted = length ? 6 + length : 0;
}

static void finish_pes(struct teletext_decoder *decoder) {
  decoder->pes_open = 0;
  const unsigned char *pes = decoder->pes;
  const size_t used = decoder->pes_wanted && decoder->pes_wanted < decoder->pes_used
    ? decoder->pes_wanted
    : decoder->pes_used;
  if (used < PES_HEADER || pes[0] || pes[1] || pes[2] != 1 || pes[3] != STREAM_PRIVATE_1) return;
  read_pes_pts(decoder);
  decoder->pes_count++;
  size_t at = PES_HEADER + pes[8];
  if (at >= used || pes[at] < DATA_IDENTIFIER_FIRST || pes[at] > DATA_IDENTIFIER_LAST) return;
  at++;
  while (at + 2 <= used) {
    const unsigned id = pes[at];
    const size_t length = pes[at + 1];
    if (at + 2 + length > used) return;
    const int carries_text = id == DATA_UNIT_TELETEXT || id == DATA_UNIT_SUBTITLE;
    if (carries_text && length == DATA_UNIT_LENGTH) take_unit(decoder, pes + at + 2);
    at += 2 + length;
  }
}

static void read_pes_pts(struct teletext_decoder *decoder) {
  const unsigned char *pes = decoder->pes;
  decoder->pes_pts_known = 0;
  if (!(pes[7] & 0x80) || pes[8] < 5) return;
  const unsigned char *field = pes + PES_HEADER;
  const uint64_t full = ((uint64_t)(field[0] & 0x0e) << 29) | ((uint64_t)field[1] << 22) |
    ((uint64_t)(field[2] & 0xfe) << 14) | ((uint64_t)field[3] << 7) | (field[4] >> 1);
  decoder->pes_pts = (uint32_t)(full >> 1);
  decoder->pes_pts_known = 1;
  decoder->last_pts = decoder->pes_pts;
  decoder->last_pts_known = 1;
}

static void take_unit(struct teletext_decoder *decoder, const unsigned char *unit) {
  unsigned char bytes[DATA_UNIT_LENGTH];
  for (int i = 0; i < DATA_UNIT_LENGTH; i++) bytes[i] = reverse_bits(unit[i]);
  const int low = teletext_unhamming(bytes[UNIT_ADDRESS]);
  const int high = teletext_unhamming(bytes[UNIT_ADDRESS + 1]);
  if (low < 0 || high < 0) return;
  const unsigned magazine = (unsigned)low & 7;
  const unsigned row = ((unsigned)low >> 3) | ((unsigned)high << 1);
  const unsigned char *data = bytes + UNIT_DATA;
  if (row == 0) take_header(decoder, magazine, data);
  else if (row <= LAST_ROW) take_row(decoder, magazine, row, data);
}

static void take_header(struct teletext_decoder *decoder, unsigned magazine,
  const unsigned char *data) {
  const int units = teletext_unhamming(data[HEADER_UNITS]);
  const int tens = teletext_unhamming(data[HEADER_TENS]);
  const unsigned page = units < 0 || tens < 0 ? UNKNOWN_PAGE : (unsigned)(tens << 4 | units);
  const int same_magazine = magazine == our_magazine(decoder);
  if (decoder->receiving && (decoder->serial || same_magazine)) {
    emit_page(decoder);
    decoder->receiving = 0;
  }
  if (!same_magazine || page != (decoder->page & 0xff)) return;
  const int erase = teletext_unhamming(data[HEADER_ERASE_BYTE]);
  const int mode = teletext_unhamming(data[HEADER_MODE_BYTE]);
  decoder->receiving = 1;
  decoder->page_count++;
  decoder->serial = mode >= 0 && (mode & SERIAL_BIT);
  decoder->english = mode < 0 || ((mode >> 1) & 7) == 0;
  decoder->page_pts = decoder->pes_pts_known ? decoder->pes_pts : decoder->last_pts;
  if (erase >= 0 && (erase & ERASE_BIT)) clear_rows(decoder);
}

static void take_row(struct teletext_decoder *decoder, unsigned magazine, unsigned row,
  const unsigned char *data) {
  if (!decoder->receiving || magazine != our_magazine(decoder)) return;
  decoder->row_count++;
  decode_row(data, decoder->english, decoder->rows[row], sizeof decoder->rows[row]);
}

static void emit_page(struct teletext_decoder *decoder) {
  char text[TELETEXT_CUE_TEXT];
  size_t used = 0;
  text[0] = 0;
  for (int row = 1; row <= LAST_ROW; row++) {
    const char *line = decoder->rows[row];
    const size_t length = strlen(line);
    if (!length || used + length + 2 > sizeof text) continue;
    if (used) text[used++] = '\n';
    memcpy(text + used, line, length + 1);
    used += length;
  }
  if (decoder->on_cue) decoder->on_cue(decoder->context, decoder->page_pts, text);
}

static void clear_rows(struct teletext_decoder *decoder) {
  for (int row = 0; row < TELETEXT_ROWS; row++) decoder->rows[row][0] = 0;
}

static void decode_row(const unsigned char *data, int english, char *out, size_t size) {
  int start = 0;
  int end = TELETEXT_COLUMNS;
  for (int i = 0; i < TELETEXT_COLUMNS; i++) {
    if ((data[i] & 0x7f) != START_BOX || !odd_parity(data[i])) continue;
    start = i + 1;
    break;
  }
  for (int i = start; start && i < TELETEXT_COLUMNS; i++) {
    if ((data[i] & 0x7f) != END_BOX || !odd_parity(data[i])) continue;
    end = i;
    break;
  }
  size_t used = 0;
  out[0] = 0;
  for (int i = start; i < end; i++) {
    const unsigned char code = odd_parity(data[i]) ? data[i] & 0x7f : SPACE;
    used = append_character(out, used, size, code, english);
  }
  collapse_spaces(out);
}

static size_t append_character(char *out, size_t used, size_t size, unsigned char code,
  int english) {
  const char *text = NULL;
  char plain[2] = {(char)(code < 0x20 || code == 0x7f ? SPACE : code), 0};
  for (size_t i = 0; english && i < sizeof english_characters / sizeof english_characters[0]; i++) {
    if (english_characters[i].code == code) text = english_characters[i].text;
  }
  if (!text) text = plain;
  const size_t length = strlen(text);
  if (used + length + 1 > size) return used;
  memcpy(out + used, text, length + 1);
  return used + length;
}

static void collapse_spaces(char *text) {
  char *write = text;
  int pending_space = 0;
  for (const char *read = text; *read; read++) {
    if (*read == SPACE) {
      pending_space = write != text;
      continue;
    }
    if (pending_space) *write++ = SPACE;
    pending_space = 0;
    *write++ = *read;
  }
  *write = 0;
}

static unsigned char reverse_bits(unsigned char byte) {
  byte = (unsigned char)((byte & 0xf0) >> 4 | (byte & 0x0f) << 4);
  byte = (unsigned char)((byte & 0xcc) >> 2 | (byte & 0x33) << 2);
  return (unsigned char)((byte & 0xaa) >> 1 | (byte & 0x55) << 1);
}

static int odd_parity(unsigned char byte) {
  return __builtin_parity(byte);
}

static unsigned payload_offset(const unsigned char *packet) {
  if (!(packet[3] & 0x10)) return 0;
  const unsigned at = (packet[3] & 0x20) ? 5u + packet[4] : 4u;
  return at < PACKET_SIZE ? at : 0;
}

static unsigned our_magazine(const struct teletext_decoder *decoder) {
  return (decoder->page >> 8) & 7;
}
