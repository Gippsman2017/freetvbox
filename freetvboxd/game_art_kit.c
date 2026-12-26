#include "game_art_pack_files.h"
#include "kit_manifest.h"

_Static_assert(GAME_ART_PACK_FILE_COUNT <= KIT_FILE_LIMIT, "the game art pack has too many files");

const struct kit_spec game_art_kit_spec = {
  "freetvbox-game-art", GAME_ART_PACK_TAG, "game-art.json", "game-art.sig",
  game_art_pack_names, GAME_ART_PACK_FILE_COUNT, GAME_ART_PACK_FILE_BYTES_LIMIT, 1,
};
