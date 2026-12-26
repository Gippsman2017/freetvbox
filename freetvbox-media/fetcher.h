#ifndef FREETVBOX_MEDIA_FETCHER_H
#define FREETVBOX_MEDIA_FETCHER_H

#include <stdint.h>
#include <sys/types.h>
#include "address_rules.h"

#define FETCH_ADDRESS_LIMIT 4096
#define FETCH_READ_LIMIT 65536
#define FETCH_SOURCES 8
#define FETCH_QUESTION_LIMIT 8192
#define FETCH_PUBLIC_WAIT_MS 10000
#define FETCH_PLAYING_WAIT_MS 25000

enum fetch_action {
  FETCH_OPEN = 1,
  FETCH_READ,
  FETCH_CLOSE,
  FETCH_OPEN_SAME_HOST,
  FETCH_ASK,
  FETCH_SEARCH,
  FETCH_TITLE,
  FETCH_STATION,
  FETCH_READ_PLAYING,
};

enum fetch_refusal {
  FETCH_REFUSAL_NONE,
  FETCH_REFUSAL_NO_RESPONSE,
  FETCH_REFUSAL_WEB_PAGE,
  FETCH_REFUSAL_ADDRESS,
  FETCH_REFUSAL_NO_RANDOM,
};

struct fetch_request {
  uint32_t action;
  uint32_t source;
  int64_t offset;
  uint32_t size;
};

struct fetch_reply {
  int32_t result;
  uint32_t refusal;
  int64_t length;
  uint32_t titles;
};

struct fetcher_settings {
  const char *root;
  struct address_limits limits;
  int public_wait_ms;
  int playing_wait_ms;
};

pid_t fetcher_start(const struct fetcher_settings *settings, int *channel);
struct address_limits fetcher_address_limits(void);

#endif
