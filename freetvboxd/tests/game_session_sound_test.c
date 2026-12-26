#include <stdio.h>
#include "game_session.h"
#include "games_runner.h"
#include "sound_output.h"

const char games_runner_sha256[] = "";
static int paused_now;

void sound_output_attach_game(struct sound_ring *ring) {
  (void)ring;
}

void sound_output_detach_game(void) {}

void sound_output_pause_game(int paused) {
  paused_now = paused;
}

int main(void) {
  int failures = 0;
  for (int turn = 0; turn < 2; turn++) {
    game_session_pause(1);
    failures += !paused_now;
    game_session_next_stage();
    failures += paused_now;
    game_session_pause(1);
    game_session_restart();
    failures += paused_now;
    game_session_pause(1);
    game_session_pause(0);
    failures += paused_now;
  }
  if (failures) printf("FAIL game_session_sound_test: the sound does not follow the game\n");
  else printf("game_session_sound_test: ok\n");
  return failures != 0;
}
