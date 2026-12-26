#include <stdatomic.h>
#include "private_page.h"

static atomic_int page_showing;
static _Atomic int64_t hidden_until_ms;
static atomic_int page_in_layer;
static atomic_int game_covers_layer;

void private_page_note(int showing, int64_t now_ms) {
  if (showing) atomic_store(&hidden_until_ms, now_ms + PRIVATE_PAGE_FADES_MS);
  atomic_store(&page_showing, showing);
}

void private_page_note_game(int game_on_screen, int game_waits) {
  atomic_store(&game_covers_layer, game_on_screen);
  if (atomic_load(&page_showing)) atomic_store(&page_in_layer, 1);
  else if (!game_waits) atomic_store(&page_in_layer, 0);
}

int private_page_in_layer(void) {
  return atomic_load(&page_in_layer);
}

int private_page_hides(int64_t now_ms) {
  if (atomic_load(&page_showing) || now_ms < atomic_load(&hidden_until_ms)) return 1;
  return private_page_in_layer() && atomic_load(&game_covers_layer);
}
