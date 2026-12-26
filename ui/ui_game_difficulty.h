#ifndef FREETVBOX_UI_GAME_DIFFICULTY_H
#define FREETVBOX_UI_GAME_DIFFICULTY_H

enum game_difficulty {
  GAME_DIFFICULTY_EASY, GAME_DIFFICULTY_NORMAL, GAME_DIFFICULTY_HARD, GAME_DIFFICULTY_FREE_PLAY,
  GAME_DIFFICULTY_COUNT
};

enum game_difficulty game_difficulty(void);
void game_difficulty_set(int difficulty);
int game_difficulty_easy(void);
int game_difficulty_hard(void);
int game_difficulty_free_play(void);
float game_difficulty_pick(float easy, float normal, float hard);

#endif
