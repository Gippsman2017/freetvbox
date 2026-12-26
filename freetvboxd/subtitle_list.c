#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "subtitle_list.h"

#define FIRST_ROOM 256
#define TWIN_LIMIT 3
#define OVERLAP_LIMIT 64

static int lines_before(const struct subtitle_list *list, uint32_t at);
static void show_with_twins(const struct subtitle_list *list, int last, uint32_t at, char *out,
  size_t size);

void subtitle_list_clear(struct subtitle_list *list) {
  for (int i = 0; i < list->count; i++) free(list->lines[i].text);
  free(list->lines);
  *list = (struct subtitle_list){0};
}

int subtitle_list_add(struct subtitle_list *list, uint32_t start, uint32_t end, const char *text) {
  if (list->count == SUBTITLE_LIST_LIMIT) return -1;
  if (list->count == list->room) {
    const int room = list->room ? list->room * 2 : FIRST_ROOM;
    struct subtitle_line *grown = realloc(list->lines, (size_t)room * sizeof *grown);
    if (!grown) return -1;
    list->lines = grown;
    list->room = room;
  }
  char *kept = strdup(text);
  if (!kept) return -1;
  const int place = lines_before(list, start);
  memmove(&list->lines[place + 1], &list->lines[place],
    (size_t)(list->count - place) * sizeof list->lines[0]);
  list->lines[place] = (struct subtitle_line){start, end, kept};
  list->count++;
  return 0;
}

int subtitle_list_text_at(const struct subtitle_list *list, uint32_t at, char *out, size_t size) {
  out[0] = 0;
  const int last = lines_before(list, at) - 1;
  for (int i = last; i >= 0 && i > last - OVERLAP_LIMIT; i--) {
    if ((int32_t)(list->lines[i].end - at) <= 0) continue;
    show_with_twins(list, i, at, out, size);
    return out[0] != 0;
  }
  return 0;
}

static void show_with_twins(const struct subtitle_list *list, int last, uint32_t at, char *out,
  size_t size) {
  const uint32_t start = list->lines[last].start;
  int first = last;
  while (first > 0 && last - first < TWIN_LIMIT && list->lines[first - 1].start == start) first--;
  for (int i = first; i <= last; i++) {
    const struct subtitle_line *line = &list->lines[i];
    const size_t used = strlen(out);
    const size_t wanted = strlen(line->text) + (used > 0);
    if ((int32_t)(line->end - at) <= 0 || (used && used + wanted >= size)) continue;
    snprintf(out + used, size - used, "%s%s", used ? "\n" : "", line->text);
  }
}

static int lines_before(const struct subtitle_list *list, uint32_t at) {
  int low = 0;
  int high = list->count;
  while (low < high) {
    const int middle = low + (high - low) / 2;
    if ((int32_t)(at - list->lines[middle].start) >= 0) low = middle + 1;
    else high = middle;
  }
  return low;
}
