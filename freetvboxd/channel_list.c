#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "channel_list.h"
#include "durable_file.h"

static int write_list(const char *path, const char *text);
static char *list_text(const struct ui_channel *channels, int count);
static int file_holds(const char *path, const char *text);
static void write_line(FILE *file, const struct ui_channel *channel);

int channel_list_save(const char *path, const struct ui_channel *channels, int count) {
  if (count <= 0) return 0;
  char *text = list_text(channels, count);
  if (!text) return 1;
  const int failed = !file_holds(path, text) && write_list(path, text);
  free(text);
  return failed;
}

static int write_list(const char *path, const char *text) {
  char temporary[DURABLE_FILE_TEMPORARY_LIMIT];
  FILE *file = durable_file_open(path, temporary, sizeof temporary);
  if (!file) return 1;
  fputs(text, file);
  return durable_file_commit(file, temporary, path) != 0;
}

static char *list_text(const struct ui_channel *channels, int count) {
  char *text = NULL;
  size_t size = 0;
  FILE *memory = open_memstream(&text, &size);
  if (!memory) return NULL;
  for (int i = 0; i < count; i++) {
    if (channels[i].uuid[0] && channels[i].name[0]) write_line(memory, &channels[i]);
  }
  if (!fclose(memory)) return text;
  free(text);
  return NULL;
}

static int file_holds(const char *path, const char *text) {
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  int same = 1;
  for (const char *at = text; same && *at; at++) same = fgetc(file) == (unsigned char)*at;
  same = same && fgetc(file) == EOF;
  fclose(file);
  return same;
}

static void write_line(FILE *file, const struct ui_channel *channel) {
  fprintf(file, "%s\t%d\t", channel->uuid, channel->number);
  for (const char *at = channel->name; *at; at++) {
    fputc((unsigned char)*at < ' ' ? ' ' : *at, file);
  }
  fputc('\n', file);
}
