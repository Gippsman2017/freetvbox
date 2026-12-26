#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "web_address.h"

#define PLAIN "http://"
#define SECURE "https://"
#define DELETE_LETTER 0x7f

int web_address_usable(char *address) {
  const int plain = !strncasecmp(address, PLAIN, strlen(PLAIN));
  const int secure = !strncasecmp(address, SECURE, strlen(SECURE));
  if (!plain && !secure) return 0;
  for (const unsigned char *at = (const unsigned char *)address; *at; at++) {
    if (*at < ' ' || *at == DELETE_LETTER) return 0;
  }
  for (char *at = address; *at != ':'; at++) *at = (char)tolower((unsigned char)*at);
  return 1;
}

int web_address_host(const char *address, char *out, size_t size) {
  if (strncasecmp(address, PLAIN, strlen(PLAIN))) return -1;
  const char *host = address + strlen(PLAIN);
  const size_t whole = strcspn(host, "/?#");
  const size_t length = strcspn(host, ":/?#");
  if (!length || length >= size || memchr(host, '@', whole) || host[0] == '[') return -1;
  memcpy(out, host, length);
  out[length] = 0;
  return 0;
}

int web_address_join(const char *base, const char *next, char *out, size_t size) {
  int used = 0;
  if (strstr(next, "://")) used = snprintf(out, size, "%s", next);
  else {
    if (strncasecmp(base, PLAIN, strlen(PLAIN))) return -1;
    const char *path = base + strlen(PLAIN) + strcspn(base + strlen(PLAIN), "/?#");
    if (*next != '/') {
      const char *slash = strrchr(path, '/');
      if (slash) path = slash;
    }
    used = snprintf(out, size, "%.*s%s%s", (int)(path - base), base, *next == '/' ? "" : "/", next);
  }
  return used > 0 && (size_t)used < size ? 0 : -1;
}
