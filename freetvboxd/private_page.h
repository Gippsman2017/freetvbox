#ifndef FREETVBOX_PRIVATE_PAGE_H
#define FREETVBOX_PRIVATE_PAGE_H

#include <stdint.h>

#define PRIVATE_PAGE_FADES_MS 500

void private_page_note(int showing, int64_t now_ms);
void private_page_note_game(int game_on_screen, int game_waits);
int private_page_in_layer(void);
int private_page_hides(int64_t now_ms);

#endif
