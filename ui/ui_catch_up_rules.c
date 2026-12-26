#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "ui_catch_up_rules.h"

#define TITLE_BYTES 48

struct catch_up {
  const char *name;
  const char *search;
  const char *home;
};

struct channel_start {
  const char *text;
  const struct catch_up *service;
};

static const struct catch_up iview = {
  "ABC iview", "https://iview.abc.net.au/search?q=", "https://iview.abc.net.au/",
};
static const struct catch_up on_demand = {
  "SBS On Demand", "https://www.sbs.com.au/ondemand/search?query=",
  "https://www.sbs.com.au/ondemand/",
};
static const struct catch_up seven_plus = {"7plus", NULL, "https://7plus.com.au/"};
static const struct catch_up nine_now = {"9Now", NULL, "https://www.9now.com.au/"};
static const struct catch_up ten = {
  "10", "https://10.com.au/search?query=", "https://10.com.au/",
};

static const struct channel_start starts[] = {
  {"ABC", &iview}, {"SBS", &on_demand}, {"NITV", &on_demand},
  {"7", &seven_plus}, {"Channel 7", &seven_plus}, {"Seven", &seven_plus},
  {"9", &nine_now}, {"Channel 9", &nine_now}, {"Nine", &nine_now}, {"WIN", &nine_now},
  {"10", &ten}, {"Channel 10", &ten}, {"Nickelodeon", &ten},
};

static const struct catch_up *service_of(const char *channel_name);
static int starts_with_name(const char *channel_name, const char *start);
static size_t title_length(const char *title);
static void encode(const char *text, size_t length, char *out, size_t size);

const char *ui_catch_up_name(const char *channel_name) {
  const struct catch_up *service = service_of(channel_name);
  return service ? service->name : NULL;
}

int ui_catch_up_address(const char *channel_name, const char *title, char *out, size_t size) {
  out[0] = 0;
  const struct catch_up *service = service_of(channel_name);
  if (!service) return 0;
  const size_t length = title_length(title);
  if (!service->search || !length) {
    snprintf(out, size, "%s", service->home);
    return 1;
  }
  const size_t used = (size_t)snprintf(out, size, "%s", service->search);
  if (used < size) encode(title, length, out + used, size - used);
  return 1;
}

static const struct catch_up *service_of(const char *channel_name) {
  for (size_t i = 0; i < sizeof starts / sizeof starts[0]; i++) {
    if (starts_with_name(channel_name, starts[i].text)) return starts[i].service;
  }
  return NULL;
}

static int starts_with_name(const char *channel_name, const char *start) {
  const size_t length = strlen(start);
  if (strncasecmp(channel_name, start, length)) return 0;
  const unsigned char next = (unsigned char)channel_name[length];
  if (isdigit((unsigned char)start[length - 1])) return !isdigit(next);
  return !islower(next) || !strcasecmp(start, "ABC") || !strcasecmp(start, "SBS");
}

static size_t title_length(const char *title) {
  size_t length = strlen(title);
  if (length > TITLE_BYTES) {
    length = TITLE_BYTES;
    while (length && title[length] != ' ') length--;
    if (!length) {
      length = TITLE_BYTES;
      while (length && ((unsigned char)title[length] & 0xc0) == 0x80) length--;
    }
  }
  while (length && title[length - 1] == ' ') length--;
  return length;
}

static void encode(const char *text, size_t length, char *out, size_t size) {
  static const char digits[] = "0123456789ABCDEF";
  size_t used = 0;
  for (size_t i = 0; i < length && used + 4 <= size; i++) {
    const unsigned char byte = (unsigned char)text[i];
    if (isalnum(byte) || strchr("-._~", byte)) {
      out[used++] = (char)byte;
      continue;
    }
    out[used++] = '%';
    out[used++] = digits[byte >> 4];
    out[used++] = digits[byte & 15];
  }
  out[used] = 0;
}
