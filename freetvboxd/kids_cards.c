#include <stdlib.h>
#include "game_art.h"
#include "jpeg_decode.h"
#include "kids_cards.h"
#include "kids_pictures.h"
#include "picture.h"

static int load_game(int game, struct picture *out);
static int load_programme(const char *title, struct picture *out);

int kids_card_load(const struct ui_kids_picture_request *request) {
  struct picture source = {0};
  const int failed = request->game >= 0 ? load_game(request->game, &source)
    : load_programme(request->title, &source);
  if (!failed) picture_cover(&source, request->pixels, request->width, request->height);
  picture_free(&source);
  return failed;
}

static int load_game(int game, struct picture *out) {
  if (game >= GAME_ART_GAMES) return 1;
  const struct game_art_blob *card = &game_art_kids_cards[game];
  return jpeg_decode(card->bytes, card->size, &out->pixels, &out->width, &out->height);
}

static int load_programme(const char *title, struct picture *out) {
  if (!kids_picture_saved(title)) return 1;
  *out = (struct picture){KIDS_PICTURE_WIDTH, KIDS_PICTURE_HEIGHT,
    malloc(KIDS_PICTURE_PIXELS * sizeof *out->pixels)};
  return !out->pixels || kids_picture_load(title, out->pixels);
}
