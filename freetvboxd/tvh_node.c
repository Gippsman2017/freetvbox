#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tvh.h"
#include "tvh_node.h"

#define FORM_LIMIT 65536

static void percent_encode(const char *text, char *out, size_t size);

int tvh_post_node(const char *path, const char *field, const cJSON *node) {
  char *json = cJSON_PrintUnformatted(node);
  if (!json) return 1;
  char *form = malloc(FORM_LIMIT);
  if (!form) {
    free(json);
    return 1;
  }
  const int written = snprintf(form, FORM_LIMIT, "%s=", field);
  percent_encode(json, form + written, FORM_LIMIT - (size_t)written);
  free(json);
  const int failed = tvh_post_form(path, form);
  free(form);
  return failed;
}

static void percent_encode(const char *text, char *out, size_t size) {
  static const char hex[] = "0123456789ABCDEF";
  size_t used = 0;
  for (const unsigned char *at = (const unsigned char *)text; *at && used + 4 < size; at++) {
    const int plain = (*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') ||
      (*at >= '0' && *at <= '9') || *at == '-' || *at == '_' || *at == '.';
    if (plain) {
      out[used++] = (char)*at;
      continue;
    }
    out[used++] = '%';
    out[used++] = hex[*at >> 4];
    out[used++] = hex[*at & 15];
  }
  out[used] = 0;
}
