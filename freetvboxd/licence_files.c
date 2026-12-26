#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "licence_files.h"

#define PATH_TEXT 512
#define LICENCE_DIRECTORY "/tmp/sda1/freetvbox/licences"

static void *install_in_background(void *argument);
static int install_file(const char *directory, const struct licence_file *file);
static int same_contents(const char *path, const char *data, size_t size);
static int write_new(const char *path, const char *data, size_t size);

int licence_files_install(const char *directory, const struct licence_file *files, size_t count) {
  if (mkdir(directory, 0755) && access(directory, W_OK)) return LICENCE_FILES_FAILED;
  int written = 0;
  for (size_t i = 0; i < count; i++) {
    const int result = install_file(directory, &files[i]);
    if (result < 0) return LICENCE_FILES_FAILED;
    written += result;
  }
  return written;
}

void licence_files_start(void) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, install_in_background, NULL) == 0) pthread_detach(thread);
}

static void *install_in_background(void *argument) {
  (void)argument;
  const int result = licence_files_install(LICENCE_DIRECTORY, licence_files, licence_file_count);
  printf("FREETVBOXD LICENCE_FILES RESULT=%d\n", result);
  return NULL;
}

static int install_file(const char *directory, const struct licence_file *file) {
  char path[PATH_TEXT];
  snprintf(path, sizeof path, "%s/%s", directory, file->name);
  if (same_contents(path, file->data, file->size)) return 0;
  return write_new(path, file->data, file->size) ? LICENCE_FILES_FAILED : 1;
}

static int same_contents(const char *path, const char *data, size_t size) {
  FILE *file = fopen(path, "rb");
  if (!file) return 0;
  char *existing = malloc(size + 1);
  const size_t read = existing ? fread(existing, 1, size + 1, file) : 0;
  fclose(file);
  const int same = existing && read == size && !memcmp(existing, data, size);
  free(existing);
  return same;
}

static int write_new(const char *path, const char *data, size_t size) {
  char staged[PATH_TEXT];
  snprintf(staged, sizeof staged, "%s.new", path);
  const int file = open(staged, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (file < 0) return -1;
  size_t written = 0;
  while (written < size) {
    const ssize_t step = write(file, data + written, size - written);
    if (step <= 0) break;
    written += (size_t)step;
  }
  const int complete = written == size && fsync(file) == 0;
  close(file);
  if (!complete || rename(staged, path)) {
    unlink(staged);
    return -1;
  }
  return 0;
}
