#include "ui_game_difficulty.h"

static enum game_difficulty chosen = GAME_DIFFICULTY_NORMAL;

enum game_difficulty game_difficulty(void) {
  return chosen;
}

void game_difficulty_set(int difficulty) {
  const int known = difficulty >= 0 && difficulty < GAME_DIFFICULTY_COUNT;
  chosen = known ? (enum game_difficulty)difficulty : GAME_DIFFICULTY_NORMAL;
}

int game_difficulty_easy(void) {
  return chosen == GAME_DIFFICULTY_EASY || chosen == GAME_DIFFICULTY_FREE_PLAY;
}

int game_difficulty_hard(void) {
  return chosen == GAME_DIFFICULTY_HARD;
}

int game_difficulty_free_play(void) {
  return chosen == GAME_DIFFICULTY_FREE_PLAY;
}

float game_difficulty_pick(float easy, float normal, float hard) {
  if (game_difficulty_easy()) return easy;
  return chosen == GAME_DIFFICULTY_HARD ? hard : normal;
}
