#ifndef FREETVBOX_TEXT_FIELD_H
#define FREETVBOX_TEXT_FIELD_H

#include <stddef.h>
#include "ui.h"

#define TEXT_FIELD_BODY_LIMIT 1024

enum text_field_answer {
  TEXT_FIELD_TAKEN,
  TEXT_FIELD_CLOSED,
  TEXT_FIELD_STALE,
  TEXT_FIELD_BAD,
};

void text_field_publish(const struct ui_text_field *field);
int text_field_describe(char *out, size_t size);
enum text_field_answer text_field_offer(const char *body);
int text_field_take(struct ui_text_fill *fill);
void text_field_clean(const char *text, int max_length, char *out, size_t size);
const char *text_field_kind_name(enum ui_text_kind kind);

#endif
