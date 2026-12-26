#include <arpa/inet.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "mcp_text.h"

#define BASE64_START "=?base64?"
#define BASE64_END "?="
#define TAILNET_SUFFIX ".ts.net"
#define UNREADABLE_MARK "\xef\xbf\xbd"
#define CUT_MARK "…"

struct scan {
  const unsigned char *at;
  const unsigned char *end;
  uint64_t objects;
  int depth;
};

static const char base64_letters[] =
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int read_value(struct scan *scan, int *closed);
static int open_group(struct scan *scan, int *closed);
static int close_groups(struct scan *scan, int *finished);
static int read_key(struct scan *scan);
static int read_scalar(struct scan *scan);
static int read_string(struct scan *scan);
static int read_escape(struct scan *scan);
static int read_code_unit(struct scan *scan, unsigned *unit);
static int read_number(struct scan *scan);
static int read_digits(struct scan *scan);
static int read_word(struct scan *scan, const char *word);
static int next_is(const struct scan *scan, int letter);
static void skip_space(struct scan *scan);
static size_t character_size(const unsigned char *text, size_t left);
static int invisible(const unsigned char *text, size_t size);
static int base64_decode(const char *text, size_t length, char *out, size_t size);
static size_t host_name_length(const char *host);
static const char *port_of(const char *host, const char *fallback);

int mcp_json_is_strict(const char *text, size_t size) {
  const unsigned char *start = (const unsigned char *)text;
  struct scan scan = {start, start + size, 0, 0};
  for (;;) {
    int closed = 0;
    int finished = 0;
    skip_space(&scan);
    if (!read_value(&scan, &closed)) return 0;
    if (!closed) continue;
    if (!close_groups(&scan, &finished)) return 0;
    if (finished) return scan.at == scan.end;
  }
}

size_t mcp_text_length(const char *text) {
  size_t count = 0;
  for (; *text; text++) count += ((unsigned char)*text & 0xc0) != 0x80;
  return count;
}

void mcp_text_clean(const char *text, int characters, enum mcp_text_lines lines, char *out,
  size_t size) {
  const unsigned char *at = (const unsigned char *)text;
  size_t left = strlen(text);
  size_t used = 0;
  int count = 0;
  while (left && used + 4 + sizeof CUT_MARK <= size && count < characters) {
    const size_t valid = character_size(at, left);
    const int space = *at < 0x20 || *at == 0x7f || (*at == ' ' && lines == MCP_TEXT_ONE_LINE);
    if (*at == '\n' && lines == MCP_TEXT_LINES) out[used++] = '\n';
    else if (space) {
      if (used && out[used - 1] != ' ' && out[used - 1] != '\n') out[used++] = ' ';
    }
    else if (!valid) used += (size_t)snprintf(out + used, size - used, UNREADABLE_MARK);
    else if (!invisible(at, valid)) {
      memcpy(out + used, at, valid);
      used += valid;
    }
    at += valid ? valid : 1;
    left -= valid ? valid : 1;
    count++;
  }
  while (used && (out[used - 1] == ' ' || out[used - 1] == '\n')) used--;
  out[used] = 0;
  if (left) snprintf(out + used, size - used, CUT_MARK);
}

int mcp_header_decode(const char *value, char *out, size_t size) {
  const size_t start = strlen(BASE64_START);
  const size_t end = strlen(BASE64_END);
  const size_t length = strlen(value);
  const int encoded = length >= start + end && !strncmp(value, BASE64_START, start) &&
    !strcmp(value + length - end, BASE64_END);
  if (encoded) return base64_decode(value + start, length - start - end, out, size);
  if (length >= size) return 0;
  memcpy(out, value, length + 1);
  return 1;
}

char *mcp_base64(const uint8_t *data, size_t size) {
  char *text = malloc((size + 2) / 3 * 4 + 1);
  if (!text) return NULL;
  char *out = text;
  for (size_t i = 0; i < size; i += 3) {
    const size_t have = size - i < 3 ? size - i : 3;
    const uint32_t bits = (uint32_t)data[i] << 16 | (have > 1 ? (uint32_t)data[i + 1] << 8 : 0) |
      (have > 2 ? data[i + 2] : 0);
    *out++ = base64_letters[bits >> 18];
    *out++ = base64_letters[bits >> 12 & 63];
    *out++ = have > 1 ? base64_letters[bits >> 6 & 63] : '=';
    *out++ = have > 2 ? base64_letters[bits & 63] : '=';
  }
  *out = 0;
  return text;
}

int mcp_host_is_address(const char *host) {
  char name[64];
  const size_t length = host_name_length(host);
  if (!length || length >= sizeof name) return 0;
  memcpy(name, host, length);
  name[length] = 0;
  struct in_addr four;
  struct in6_addr six;
  if (name[0] != '[') return inet_pton(AF_INET, name, &four) == 1;
  name[length - 1] = 0;
  return inet_pton(AF_INET6, name + 1, &six) == 1;
}

int mcp_host_is_named(const char *host, const char *name) {
  static const char *const suffixes[] = {"", ".local", ".lan", ".home", ".home.arpa", ".internal",
    ".localdomain"};
  const size_t length = host_name_length(host);
  const size_t name_length = strlen(name);
  if (!name_length || length < name_length || strncasecmp(host, name, name_length)) return 0;
  for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
    const size_t suffix = strlen(suffixes[i]);
    if (length != name_length + suffix) continue;
    if (!strncasecmp(host + name_length, suffixes[i], suffix)) return 1;
  }
  return 0;
}

int mcp_host_is_in_tailnet(const char *host, const char *name) {
  const size_t length = host_name_length(host);
  const size_t name_length = strlen(name);
  const size_t suffix = strlen(TAILNET_SUFFIX);
  if (!name_length || length <= name_length + 1 + suffix) return 0;
  if (strncasecmp(host, name, name_length) || host[name_length] != '.') return 0;
  if (strncasecmp(host + length - suffix, TAILNET_SUFFIX, suffix)) return 0;
  return !memchr(host + name_length + 1, '.', length - suffix - name_length - 1);
}

int mcp_origin_is_host(const char *origin, const char *host) {
  const int secure = !strncasecmp(origin, "https://", 8);
  if (!secure && strncasecmp(origin, "http://", 7)) return 0;
  const char *from = origin + (secure ? 8 : 7);
  const char *usual_port = secure ? "443" : "80";
  const size_t length = host_name_length(host);
  return length && host_name_length(from) == length && !strncasecmp(from, host, length) &&
    !strcmp(port_of(from, usual_port), port_of(host, usual_port));
}

static int read_value(struct scan *scan, int *closed) {
  if (next_is(scan, '{') || next_is(scan, '[')) return open_group(scan, closed);
  *closed = 1;
  return read_scalar(scan);
}

static int open_group(struct scan *scan, int *closed) {
  if (scan->depth == MCP_JSON_DEPTH_LIMIT) return 0;
  const int object = *scan->at++ == '{';
  skip_space(scan);
  if (next_is(scan, object ? '}' : ']')) {
    scan->at++;
    *closed = 1;
    return 1;
  }
  scan->objects = scan->objects << 1 | (uint64_t)object;
  scan->depth++;
  return object ? read_key(scan) : 1;
}

static int close_groups(struct scan *scan, int *finished) {
  for (;;) {
    skip_space(scan);
    if (!scan->depth) {
      *finished = 1;
      return 1;
    }
    const int object = (int)(scan->objects & 1);
    if (next_is(scan, ',')) {
      scan->at++;
      skip_space(scan);
      return object ? read_key(scan) : 1;
    }
    if (!next_is(scan, object ? '}' : ']')) return 0;
    scan->at++;
    scan->objects >>= 1;
    scan->depth--;
  }
}

static int read_key(struct scan *scan) {
  if (!next_is(scan, '"') || !read_string(scan)) return 0;
  skip_space(scan);
  if (!next_is(scan, ':')) return 0;
  scan->at++;
  return 1;
}

static int read_scalar(struct scan *scan) {
  if (next_is(scan, '"')) return read_string(scan);
  if (next_is(scan, 't')) return read_word(scan, "true");
  if (next_is(scan, 'f')) return read_word(scan, "false");
  if (next_is(scan, 'n')) return read_word(scan, "null");
  return read_number(scan);
}

static int read_string(struct scan *scan) {
  scan->at++;
  while (scan->at < scan->end) {
    if (*scan->at == '"') {
      scan->at++;
      return 1;
    }
    if (*scan->at < 0x20) return 0;
    if (*scan->at == '\\') {
      if (!read_escape(scan)) return 0;
      continue;
    }
    const size_t size = character_size(scan->at, (size_t)(scan->end - scan->at));
    if (!size) return 0;
    scan->at += size;
  }
  return 0;
}

static int read_escape(struct scan *scan) {
  scan->at++;
  if (scan->at == scan->end) return 0;
  const int letter = *scan->at;
  if (letter != 'u') {
    scan->at++;
    return letter && strchr("\"\\/bfnrt", letter) != NULL;
  }
  unsigned first = 0;
  if (!read_code_unit(scan, &first) || !first) return 0;
  if (first < 0xd800 || first > 0xdfff) return 1;
  unsigned second = 0;
  if (first > 0xdbff || !next_is(scan, '\\')) return 0;
  scan->at++;
  return next_is(scan, 'u') && read_code_unit(scan, &second) && second >= 0xdc00 &&
    second <= 0xdfff;
}

static int read_code_unit(struct scan *scan, unsigned *unit) {
  scan->at++;
  for (int i = 0; i < 4; i++) {
    if (scan->at == scan->end || !isxdigit(*scan->at)) return 0;
    const int letter = tolower(*scan->at++);
    *unit = *unit * 16 + (unsigned)(isdigit(letter) ? letter - '0' : letter - 'a' + 10);
  }
  return 1;
}

static int read_number(struct scan *scan) {
  if (next_is(scan, '-')) scan->at++;
  if (next_is(scan, '0')) scan->at++;
  else if (!read_digits(scan)) return 0;
  if (next_is(scan, '.')) {
    scan->at++;
    if (!read_digits(scan)) return 0;
  }
  if (!next_is(scan, 'e') && !next_is(scan, 'E')) return 1;
  scan->at++;
  if (next_is(scan, '+') || next_is(scan, '-')) scan->at++;
  return read_digits(scan);
}

static int read_digits(struct scan *scan) {
  const unsigned char *start = scan->at;
  while (scan->at < scan->end && *scan->at >= '0' && *scan->at <= '9') scan->at++;
  return scan->at > start;
}

static int read_word(struct scan *scan, const char *word) {
  const size_t length = strlen(word);
  if ((size_t)(scan->end - scan->at) < length || memcmp(scan->at, word, length)) return 0;
  scan->at += length;
  return 1;
}

static int next_is(const struct scan *scan, int letter) {
  return scan->at < scan->end && *scan->at == letter;
}

static void skip_space(struct scan *scan) {
  while (scan->at < scan->end && *scan->at && strchr(" \t\r\n", *scan->at)) scan->at++;
}

static size_t character_size(const unsigned char *text, size_t left) {
  const unsigned char first = text[0];
  if (first < 0x80) return 1;
  const size_t size = first >= 0xc2 && first <= 0xdf ? 2 : (first & 0xf0) == 0xe0 ? 3
    : first >= 0xf0 && first <= 0xf4 ? 4 : 0;
  if (!size || left < size) return 0;
  for (size_t i = 1; i < size; i++) if ((text[i] & 0xc0) != 0x80) return 0;
  if (first == 0xe0 && text[1] < 0xa0) return 0;
  if (first == 0xed && text[1] > 0x9f) return 0;
  if (first == 0xf0 && text[1] < 0x90) return 0;
  return first == 0xf4 && text[1] > 0x8f ? 0 : size;
}

static int invisible(const unsigned char *text, size_t size) {
  if (size == 2) return text[0] == 0xc2 && text[1] < 0xa0;
  if (size == 4) return text[0] == 0xf3 && text[1] == 0xa0;
  if (size != 3) return 0;
  const unsigned code = (unsigned)(text[0] & 0x0f) << 12 | (unsigned)(text[1] & 0x3f) << 6 |
    (unsigned)(text[2] & 0x3f);
  return code == 0x200b || code == 0x200e || code == 0x200f || code == 0xfeff ||
    (code >= 0x2028 && code <= 0x202e) || (code >= 0x2060 && code <= 0x206f);
}

static int base64_decode(const char *text, size_t length, char *out, size_t size) {
  size_t used = 0;
  if (length % 4) return 0;
  for (size_t i = 0; i < length; i += 4) {
    const char *group = text + i;
    const int last = i + 4 == length;
    const int padding = !last || group[3] != '=' ? 0 : group[2] == '=' ? 2 : 1;
    uint32_t bits = 0;
    for (int at = 0; at < 4; at++) {
      const char *found = at >= 4 - padding ? base64_letters : strchr(base64_letters, group[at]);
      if (!found || !*found) return 0;
      bits = bits << 6 | (uint32_t)(found - base64_letters);
    }
    for (int at = 0; at < 3 - padding; at++) {
      const char byte = (char)(bits >> (16 - at * 8) & 0xff);
      if (!byte || used + 1 >= size) return 0;
      out[used++] = byte;
    }
  }
  out[used] = 0;
  return 1;
}

static size_t host_name_length(const char *host) {
  const char *bracket = host[0] == '[' ? strchr(host, ']') : NULL;
  const size_t length = host[0] == '[' ? (bracket ? (size_t)(bracket - host) + 1 : 0)
    : strcspn(host, ":");
  const char *after = host + length;
  if (!*after) return length;
  const size_t digits = *after == ':' ? strspn(after + 1, "0123456789") : 0;
  return digits && digits <= 5 && !after[1 + digits] ? length : 0;
}

static const char *port_of(const char *host, const char *fallback) {
  const char *after = host + host_name_length(host);
  return *after == ':' ? after + 1 : fallback;
}
