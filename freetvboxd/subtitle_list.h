#ifndef FREETVBOX_SUBTITLE_LIST_H
#define FREETVBOX_SUBTITLE_LIST_H

#include <stddef.h>
#include <stdint.h>

#define SUBTITLE_LIST_LIMIT 20000

struct subtitle_line {
  uint32_t start;
  uint32_t end;
  char *text;
};

struct subtitle_list {
  struct subtitle_line *lines;
  int count;
  int room;
};

void subtitle_list_clear(struct subtitle_list *list);
int subtitle_list_add(struct subtitle_list *list, uint32_t start, uint32_t end, const char *text);
int subtitle_list_text_at(const struct subtitle_list *list, uint32_t at, char *out, size_t size);

#endif
