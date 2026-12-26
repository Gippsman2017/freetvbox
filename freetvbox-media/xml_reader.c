#include <stdlib.h>
#include <string.h>
#include "xml_reader.h"

#define PLAIN_OPEN "<![CDATA["
#define PLAIN_CLOSE "]]>"
#define LONGEST_CODE 12

static enum xml_event take_tag(struct xml_reader *reader);
static const char *find(const char *at, const char *end, const char *wanted);
static const char *tag_end(const char *at, const char *end);
static void copy_name(struct xml_reader *reader, const char *at, const char *end);
static int is_space(char letter);
static size_t unescape(const char *in, size_t in_size, char *out, size_t size);
static size_t put_code(const char *in, size_t in_size, char *out, size_t *used, size_t size);
static size_t put_letter(unsigned long code, char *out, size_t size);

void xml_start(struct xml_reader *reader, const char *text, size_t size) {
  memset(reader, 0, sizeof *reader);
  reader->at = text;
  reader->end = text + size;
}

enum xml_event xml_next(struct xml_reader *reader) {
  if (reader->close_next) {
    reader->close_next = 0;
    return XML_CLOSE;
  }
  while (reader->at < reader->end) {
    const size_t left = (size_t)(reader->end - reader->at);
    if (*reader->at != '<') {
      const char *next = memchr(reader->at, '<', left);
      reader->text = reader->at;
      reader->text_size = next ? (size_t)(next - reader->at) : left;
      reader->text_is_plain = 0;
      reader->at += reader->text_size;
      return XML_TEXT;
    }
    if (left > strlen(PLAIN_OPEN) && !memcmp(reader->at, PLAIN_OPEN, strlen(PLAIN_OPEN))) {
      reader->text = reader->at + strlen(PLAIN_OPEN);
      const char *close = find(reader->text, reader->end, PLAIN_CLOSE);
      if (!close) return XML_FINISHED;
      reader->text_size = (size_t)(close - reader->text);
      reader->text_is_plain = 1;
      reader->at = close + strlen(PLAIN_CLOSE);
      return XML_TEXT;
    }
    if (left > 4 && !memcmp(reader->at, "<!--", 4)) {
      const char *close = find(reader->at + 4, reader->end, "-->");
      if (!close) return XML_FINISHED;
      reader->at = close + 3;
      continue;
    }
    const enum xml_event event = take_tag(reader);
    if (event != XML_TEXT) return event;
  }
  return XML_FINISHED;
}

int xml_attribute(const struct xml_reader *reader, const char *name, char *out, size_t size) {
  const char *at = reader->attributes;
  const char *end = at + reader->attributes_size;
  while (at < end) {
    while (at < end && is_space(*at)) at++;
    const char *key = at;
    while (at < end && *at != '=' && !is_space(*at)) at++;
    const size_t key_size = (size_t)(at - key);
    while (at < end && (*at == '=' || is_space(*at))) at++;
    if (at >= end || (*at != '"' && *at != '\'')) return -1;
    const char *value = at + 1;
    const char *close = memchr(value, *at, (size_t)(end - value));
    if (!close) return -1;
    if (key_size == strlen(name) && !memcmp(key, name, key_size)) {
      unescape(value, (size_t)(close - value), out, size);
      return 0;
    }
    at = close + 1;
  }
  return -1;
}

size_t xml_copy_text(const struct xml_reader *reader, char *out, size_t size) {
  if (!reader->text_is_plain) return unescape(reader->text, reader->text_size, out, size);
  const size_t used = reader->text_size < size ? reader->text_size : size - 1;
  memcpy(out, reader->text, used);
  out[used] = 0;
  return used;
}

static enum xml_event take_tag(struct xml_reader *reader) {
  const char *start = reader->at + 1;
  const char *close = tag_end(start, reader->end);
  if (!close) {
    reader->at = reader->end;
    return XML_FINISHED;
  }
  reader->at = close + 1;
  if (start == close || *start == '?' || *start == '!') return XML_TEXT;
  if (*start == '/') {
    copy_name(reader, start + 1, close);
    return XML_CLOSE;
  }
  const int empty = close[-1] == '/';
  copy_name(reader, start, close - empty);
  const char *attributes = start;
  while (attributes < close && !is_space(*attributes)) attributes++;
  reader->attributes = attributes;
  reader->attributes_size = close - empty > attributes ? (size_t)(close - empty - attributes) : 0;
  reader->close_next = empty;
  return XML_OPEN;
}

static const char *find(const char *at, const char *end, const char *wanted) {
  const size_t size = strlen(wanted);
  for (; (size_t)(end - at) >= size; at++) if (!memcmp(at, wanted, size)) return at;
  return NULL;
}

static const char *tag_end(const char *at, const char *end) {
  char quote = 0;
  for (; at < end; at++) {
    if (quote) {
      if (*at == quote) quote = 0;
    } else if (*at == '"' || *at == '\'') quote = *at;
    else if (*at == '>') return at;
  }
  return NULL;
}

static void copy_name(struct xml_reader *reader, const char *at, const char *end) {
  size_t used = 0;
  for (; at < end && !is_space(*at) && *at != '/'; at++) {
    if (*at == ':') used = 0;
    else if (used + 1 < sizeof reader->name) reader->name[used++] = *at;
  }
  reader->name[used] = 0;
}

static int is_space(char letter) {
  return letter == ' ' || letter == '\t' || letter == '\n' || letter == '\r';
}

static size_t unescape(const char *in, size_t in_size, char *out, size_t size) {
  size_t used = 0;
  for (size_t at = 0; at < in_size && used + 1 < size;) {
    if (in[at] == '&') {
      const size_t taken = put_code(in + at, in_size - at, out, &used, size);
      if (taken) {
        at += taken;
        continue;
      }
    }
    out[used++] = in[at++];
  }
  if (size) out[used] = 0;
  return used;
}

static size_t put_code(const char *in, size_t in_size, char *out, size_t *used, size_t size) {
  static const struct {
    const char *name;
    char letter;
  } names[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    const size_t length = strlen(names[i].name);
    if (in_size < length || memcmp(in, names[i].name, length)) continue;
    out[(*used)++] = names[i].letter;
    return length;
  }
  if (in_size < 4 || in[1] != '#') return 0;
  char digits[LONGEST_CODE + 1] = "";
  size_t length = 0;
  while (length < LONGEST_CODE && length + 2 < in_size && in[length + 2] != ';') {
    digits[length] = in[length + 2];
    length++;
  }
  if (length + 2 >= in_size || in[length + 2] != ';') return 0;
  const int hex = digits[0] == 'x' || digits[0] == 'X';
  const unsigned long code = strtoul(digits + hex, NULL, hex ? 16 : 10);
  *used += put_letter(code, out + *used, size - *used - 1);
  return length + 3;
}

static size_t put_letter(unsigned long code, char *out, size_t size) {
  if (!code || code > 0x10ffff || (code >= 0xd800 && code < 0xe000)) return 0;
  const size_t bytes = code < 0x80 ? 1 : code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
  static const unsigned char first[] = {0, 0, 0xc0, 0xe0, 0xf0};
  if (bytes > size) return 0;
  for (size_t i = bytes - 1; i > 0; i--, code >>= 6) out[i] = (char)(0x80 | (code & 0x3f));
  out[0] = (char)(first[bytes] | code);
  return bytes;
}
