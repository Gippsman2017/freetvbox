#include "game_place.h"

void game_place_note(struct game_shared *shared, int failed) {
  if (!failed) shared->saved_serial = shared->handled_serial;
  shared->place = failed ? GAME_PLACE_LOST : GAME_PLACE_SAVED;
  __sync_synchronize();
  shared->place_serial = shared->handled_serial;
}

enum game_place game_place_now(const struct game_shared *shared) {
  if (shared->place_serial != shared->command_serial) return GAME_PLACE_UNKNOWN;
  __sync_synchronize();
  return (enum game_place)shared->place;
}

enum game_place game_place_after_close(const struct game_shared *shared, int was_paused) {
  const uint32_t close_serial = shared->command_serial;
  const int saved_at_close = shared->saved_serial == close_serial;
  const int saved_at_pause = was_paused && shared->saved_serial == close_serial - 1;
  if (saved_at_close || saved_at_pause) return GAME_PLACE_SAVED;
  const int never_ran = shared->state == GAME_STATE_STARTING || shared->state == GAME_STATE_FAILED;
  return never_ran ? GAME_PLACE_UNKNOWN : GAME_PLACE_LOST;
}
