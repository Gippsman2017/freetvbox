#include "../game_cores.h"

const struct game_core *game_core_for(const char *system) {
  (void)system;
  return 0;
}

void game_cores_construct(int argc, char **argv, char **environment) {
  (void)argc;
  (void)argv;
  (void)environment;
}
