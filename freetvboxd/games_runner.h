#ifndef FREETVBOX_GAMES_RUNNER_H
#define FREETVBOX_GAMES_RUNNER_H

#include <stddef.h>
#include <stdint.h>

#define GAMES_RUNNER_NAME "freetvbox-games"
#define GAMES_RUNNER_PREVIOUS_NAME GAMES_RUNNER_NAME ".previous"
#define GAMES_RUNNER_CHOSEN 0
#define GAMES_RUNNER_MISMATCH 1
#define GAMES_RUNNER_MISSING -1

extern const char games_runner_sha256[];

int games_runner_place(const char *data_directory, const char *next_directory,
  const char *own_sha256);
int games_runner_choose(const char *data_directory, const char *own_sha256, char *out,
  size_t size);
int paired_program_place(const char *name, const char *data_directory, const char *next_directory,
  const char *own_sha256);
int paired_program_choose(const char *name, const char *data_directory, const char *own_sha256,
  char *out, size_t size);
int games_runner_matches(const char *path, const char *sha256);
int games_runner_copy(const char *from, const char *to);

#endif
