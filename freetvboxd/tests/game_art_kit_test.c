#include <stdio.h>
#include <string.h>
#include "game_art_kit_fixture.h"
#include "game_art_pack_files.h"
#include "kit_manifest.h"

static int failures;

static void test_release_descriptor_reads(void);
static void test_other_kits_are_refused(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_release_descriptor_reads();
  test_other_kits_are_refused();
  if (failures) {
    printf("game_art_kit_test: %d failures\n", failures);
    return 1;
  }
  printf("game_art_kit_test: ok\n");
  return 0;
}

static void test_release_descriptor_reads(void) {
  const char *test = "release descriptor reads";
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  struct kit kit;
  const size_t size = strlen(fixture_game_art_kit);
  expect(size <= KIT_DESCRIPTOR_BYTES_LIMIT, test, "the descriptor fits the limit");
  expect(kit_read(&game_art_kit_spec, fixture_game_art_kit, size, fixture_game_art_kit_signature,
    key, &kit) == KIT_OK, test, "reads with the compiled tag and names");
  expect(kit.file_count == GAME_ART_PACK_FILE_COUNT, test, "every pack file listed");
  int sizes_match = 1;
  for (int i = 0; i < kit.file_count; i++) {
    const int index = game_art_pack_index(kit.files[i].name);
    sizes_match = sizes_match && index >= 0 &&
      kit.files[i].bytes == game_art_pack_files[index].bytes &&
      !strcmp(kit.files[i].sha256, game_art_pack_files[index].sha256);
  }
  expect(sizes_match, test, "sizes and SHA-256 match the compiled table");
}

static void test_other_kits_are_refused(void) {
  const char *test = "other kits are refused";
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  struct kit kit;
  expect(kit_read(&voice_kit_spec, fixture_game_art_kit, strlen(fixture_game_art_kit),
    fixture_game_art_kit_signature, key, &kit) == KIT_BAD_FORMAT, test,
    "the speech kit reader refuses the art pack");
  expect(game_art_kit_spec.data_only, test, "the art pack is a data kit");
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}
