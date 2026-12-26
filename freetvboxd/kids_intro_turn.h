#ifndef FREETVBOX_KIDS_INTRO_TURN_H
#define FREETVBOX_KIDS_INTRO_TURN_H

#include <stdint.h>

#define KIDS_INTRO_LIMIT 64

struct kids_intro_turns {
  uint64_t played;
  int last;
};

int kids_intro_pick(struct kids_intro_turns *turns, int count, uint32_t chance);
void kids_intro_turn_load(const char *path);
int kids_intro_turn_next(void);

#endif
