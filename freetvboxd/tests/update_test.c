#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ed25519.h"
#include "sha256.h"
#include "update_manifest.h"
#include "update_window.h"
#include "update_fixtures.h"
#include "kit_manifest.h"

#define NOW 1765400000
#define RFC_SIGNATURE \
  "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
#define NODE_PUBLIC_KEY "3c50772edf3207dab41db1adedef27fad26efa078394380d95224de4babf141f"
#define NODE_MESSAGE "{\"product\":\"freetvbox\",\"version\":\"9.9.9\"}\n"
#define NODE_SIGNATURE \
  "58c5e5dcf18db582592597cbb0888155b552d9d8156050f3e51638f292ee2b636a044aff9c8f1b51b3fdb7f1290b0f842b6c96c5790a85899fbaa38e05f34407"
#define NODE_LONG_SIGNATURE \
  "0364f043d9ed5fd8f1ae09f6358661dddc818c7141a3e805968fc7acab5a5601a84a3eb619c1aa46a88c3aa18a1cdd028225d058acdd1bf06b2cead2db5b1703"
#define NODE_LONG_BYTES 5000

static int failures;

static void expect(int condition, const char *test, const char *what);
static void test_sha256_vectors(void);
static void test_ed25519_rfc_vector(void);
static void test_ed25519_node_signatures(void);
static void test_manifest_accepts_signed_release(void);
static void test_manifest_accepts_every_file_of_a_release(void);
static void test_manifest_rejects_tampering(void);
static void test_manifest_rejects_bad_content(void);
static void test_versions(void);
static void test_window_waits_for_recordings(void);
static void test_window_needs_standby_or_overnight(void);
static void test_window_reads_upcoming(void);
static void test_prompt_after_three_days(void);
static void test_revert_needs_previous_and_no_install(void);
static void test_voice_kit_accepts_signed_kit(void);
static void test_voice_kit_rejects_bad_kits(void);
static void test_tailnet_kit_accepts_its_own_kit_only(void);
static void test_manifest_names_the_game_art(void);
static void test_next_art_kit_takes_its_own_file_list(void);
static void test_tailnet_kit_accepts_its_own_kit_only(void) {
  const char *test = "tailnet kit accepts its own kit only";
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  struct kit kit;
  expect(kit_read(&tailnet_kit_spec, fixture_tailnet_kit_valid, strlen(fixture_tailnet_kit_valid),
    fixture_tailnet_kit_valid_signature, key, &kit) == KIT_OK, test, "reads");
  expect(kit.file_count == 2 && !strcmp(kit.files[0].name, "freetvbox-tailnet"), test,
    "program first");
  expect(kit_read(&tailnet_kit_spec, fixture_kit_valid, strlen(fixture_kit_valid),
    fixture_kit_valid_signature, key, &kit) == KIT_BAD_FORMAT, test, "speech kit refused");
  expect(kit_read(&voice_kit_spec, fixture_tailnet_kit_valid, strlen(fixture_tailnet_kit_valid),
    fixture_tailnet_kit_valid_signature, key, &kit) == KIT_BAD_FORMAT, test,
    "speech kit reader refuses it");
}

static enum kit_result read_kit(const char *descriptor, const char *signature,
  struct kit *out);
static void test_prompt_after_three_days(void) {
  const char *test = "prompt after three days ready";
  const int64_t ready = NOW - UPDATE_PROMPT_AFTER_SECONDS;
  expect(update_window_prompt_due(ready, 0, NOW), test, "three days");
  expect(!update_window_prompt_due(ready + 1, 0, NOW), test, "just under three days");
  expect(!update_window_prompt_due(0, 0, NOW), test, "not ready");
  expect(!update_window_prompt_due(ready, NOW + 1, NOW), test, "snoozed");
  expect(update_window_prompt_due(ready, NOW, NOW), test, "snooze over");
}

static void test_revert_needs_previous_and_no_install(void) {
  const char *test = "revert needs a previous version and no install";
  expect(update_window_revert(1, 0) == UPDATE_REVERT_STARTED, test, "starts");
  expect(update_window_revert(0, 0) == UPDATE_REVERT_NO_PREVIOUS, test, "no previous");
  expect(update_window_revert(1, 1) == UPDATE_REVERT_INSTALLING, test, "installing");
  expect(update_window_revert(0, 1) == UPDATE_REVERT_NO_PREVIOUS, test, "neither");
}

static enum update_manifest_result read_fixture(const char *manifest, const char *signature,
  struct update_manifest *out);
static int verify_hex(const char *signature_hex, const void *message, size_t size,
  const char *key_hex);
static struct update_window_input idle_input(void);
static char *sha256_of(const char *text, size_t size);

int main(void) {
  test_sha256_vectors();
  test_ed25519_rfc_vector();
  test_ed25519_node_signatures();
  test_manifest_accepts_signed_release();
  test_manifest_accepts_every_file_of_a_release();
  test_manifest_rejects_tampering();
  test_manifest_rejects_bad_content();
  test_versions();
  test_window_waits_for_recordings();
  test_window_needs_standby_or_overnight();
  test_window_reads_upcoming();
  test_prompt_after_three_days();
  test_revert_needs_previous_and_no_install();
  test_voice_kit_accepts_signed_kit();
  test_voice_kit_rejects_bad_kits();
  test_tailnet_kit_accepts_its_own_kit_only();
  test_manifest_names_the_game_art();
  test_next_art_kit_takes_its_own_file_list();
  printf(failures ? "UPDATE TEST FAILED (%d)\n" : "UPDATE TEST PASSED\n", failures);
  return failures != 0;
}

static void test_sha256_vectors(void) {
  const char *test = "sha256 vectors";
  expect(!strcmp(sha256_of("", 0),
    "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), test, "empty");
  expect(!strcmp(sha256_of("abc", 3),
    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), test, "abc");
  const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  expect(!strcmp(sha256_of(two_blocks, strlen(two_blocks)),
    "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"), test, "two blocks");
  char *million = malloc(1000000);
  memset(million, 'a', 1000000);
  expect(!strcmp(sha256_of(million, 1000000),
    "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"), test, "million a");
  free(million);
}

static void test_ed25519_rfc_vector(void) {
  const char *test = "ed25519 RFC 8032 test 1";
  expect(verify_hex(RFC_SIGNATURE, "", 0, fixture_public_key) == 0, test, "verifies");
  expect(verify_hex(RFC_SIGNATURE, "x", 1, fixture_public_key) != 0, test, "other message fails");
}

static void test_ed25519_node_signatures(void) {
  const char *test = "ed25519 Node signatures";
  expect(verify_hex(NODE_SIGNATURE, NODE_MESSAGE, strlen(NODE_MESSAGE), NODE_PUBLIC_KEY) == 0,
    test, "short message verifies");
  char *long_message = malloc(NODE_LONG_BYTES);
  memset(long_message, 7, NODE_LONG_BYTES);
  expect(verify_hex(NODE_LONG_SIGNATURE, long_message, NODE_LONG_BYTES, NODE_PUBLIC_KEY) == 0,
    test, "long message verifies");
  long_message[NODE_LONG_BYTES - 1] = 8;
  expect(verify_hex(NODE_LONG_SIGNATURE, long_message, NODE_LONG_BYTES, NODE_PUBLIC_KEY) != 0,
    test, "changed long message fails");
  free(long_message);
  expect(verify_hex(NODE_SIGNATURE, NODE_MESSAGE, strlen(NODE_MESSAGE), fixture_public_key) != 0,
    test, "other key fails");
}

static void test_manifest_accepts_signed_release(void) {
  const char *test = "manifest accepts a signed release";
  struct update_manifest manifest;
  expect(read_fixture(fixture_valid, fixture_valid_signature, &manifest) == UPDATE_MANIFEST_OK,
    test, "accepted");
  expect(!strcmp(manifest.version, "9.9.9"), test, "version");
  expect(!strcmp(manifest.tag, "v9.9.9"), test, "tag");
  expect(manifest.file_count == 2, test, "two files");
  expect(!strcmp(manifest.files[0].name, "freetvboxd"), test, "freetvboxd first");
  expect(!strcmp(manifest.files[1].name, "watchdog.sh"), test, "watchdog.sh second");
  expect(!strcmp(manifest.files[0].sha256,
    sha256_of(fixture_freetvboxd, strlen(fixture_freetvboxd))), test, "sha256 matches file");
  expect(manifest.files[0].bytes == (long)strlen(fixture_freetvboxd), test, "size matches file");
}

static void test_manifest_accepts_every_file_of_a_release(void) {
  const char *test = "manifest accepts every file of a release";
  struct update_manifest manifest;
  expect(read_fixture(fixture_full_set, fixture_full_set_signature, &manifest) ==
    UPDATE_MANIFEST_OK, test, "accepted");
  expect(manifest.file_count == 9, test, "nine files");
  expect(update_file_known("freetvbox-recorder"), test, "the recorder program is known");
}

static void test_manifest_rejects_tampering(void) {
  const char *test = "manifest rejects tampering";
  struct update_manifest manifest;
  char *changed = strdup(fixture_valid);
  changed[strlen(changed) - 3] = ' ';
  expect(read_fixture(changed, fixture_valid_signature, &manifest) == UPDATE_MANIFEST_BAD_SIGNATURE,
    test, "changed byte");
  free(changed);
  char *version = strdup(fixture_valid);
  *strstr(version, "9.9.9") = '8';
  expect(read_fixture(version, fixture_valid_signature, &manifest) == UPDATE_MANIFEST_BAD_SIGNATURE,
    test, "changed version");
  free(version);
  char signature[129];
  snprintf(signature, sizeof signature, "%s", fixture_valid_signature);
  signature[10] = signature[10] == '0' ? '1' : '0';
  expect(read_fixture(fixture_valid, signature, &manifest) == UPDATE_MANIFEST_BAD_SIGNATURE,
    test, "changed signature");
  expect(read_fixture(fixture_valid, "abcd", &manifest) == UPDATE_MANIFEST_BAD_SIGNATURE,
    test, "short signature");
  expect(read_fixture(fixture_valid, fixture_wrong_tag_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_SIGNATURE, test, "signature of another manifest");
  expect(manifest.version[0] == 0, test, "rejected manifest is cleared");
}

static void test_manifest_rejects_bad_content(void) {
  const char *test = "manifest rejects signed but bad content";
  struct update_manifest manifest;
  expect(read_fixture(fixture_unknown_file, fixture_unknown_file_signature, &manifest) ==
    UPDATE_MANIFEST_UNKNOWN_FILE, test, "unknown file name");
  expect(read_fixture(fixture_path_name, fixture_path_name_signature, &manifest) ==
    UPDATE_MANIFEST_UNKNOWN_FILE, test, "path in file name");
  expect(read_fixture(fixture_boot_file, fixture_boot_file_signature, &manifest) ==
    UPDATE_MANIFEST_UNKNOWN_FILE, test, "boot.sh changes only through the installer");
  expect(read_fixture(fixture_updater_file, fixture_updater_file_signature, &manifest) ==
    UPDATE_MANIFEST_UNKNOWN_FILE, test, "update.sh changes only through the installer");
  expect(read_fixture(fixture_games_runner, fixture_games_runner_signature, &manifest) ==
    UPDATE_MANIFEST_OK, test, "the games runner is in the update set");
  expect(read_fixture(fixture_wrong_tag, fixture_wrong_tag_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_FORMAT, test, "tag does not match version");
  expect(read_fixture(fixture_wrong_product, fixture_wrong_product_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_FORMAT, test, "other product");
  expect(read_fixture(fixture_short_version, fixture_short_version_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_FORMAT, test, "two-part version");
  expect(read_fixture(fixture_no_freetvboxd, fixture_no_freetvboxd_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_FORMAT, test, "no freetvboxd");
  expect(read_fixture(fixture_too_big, fixture_too_big_signature, &manifest) ==
    UPDATE_MANIFEST_TOO_LARGE, test, "file over the size limit");
}

static void test_manifest_names_the_game_art(void) {
  const char *test = "manifest names the game art pack";
  struct update_manifest manifest;
  expect(read_fixture(fixture_with_game_art, fixture_with_game_art_signature, &manifest) ==
    UPDATE_MANIFEST_OK && !strcmp(manifest.game_art, "game-art-0a1b2c3d"), test, "reads the tag");
  expect(read_fixture(fixture_valid, fixture_valid_signature, &manifest) == UPDATE_MANIFEST_OK &&
    !manifest.game_art[0], test, "an older release names no pack");
  expect(read_fixture(fixture_bad_game_art, fixture_bad_game_art_signature, &manifest) ==
    UPDATE_MANIFEST_BAD_FORMAT, test, "a malformed tag is rejected");
}

static void test_next_art_kit_takes_its_own_file_list(void) {
  const char *test = "next game art kit";
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  const struct kit_spec spec = {"freetvbox-game-art", "game-art-0a1b2c3d", "game-art.json",
    "game-art.sig", NULL, 0, 2L * 1024 * 1024, 1};
  struct kit kit;
  expect(kit_read(&spec, fixture_next_art_valid, strlen(fixture_next_art_valid),
    fixture_next_art_valid_signature, key, &kit) == KIT_OK && kit.file_count == 1 &&
    !strcmp(kit.files[0].name, "covers-new-plate.jpg"), test, "takes a file the build does not know");
  expect(kit_read(&spec, fixture_next_art_path_name, strlen(fixture_next_art_path_name),
    fixture_next_art_path_name_signature, key, &kit) == KIT_UNKNOWN_FILE, test, "path rejected");
  expect(kit_read(&spec, fixture_next_art_tag_name, strlen(fixture_next_art_tag_name),
    fixture_next_art_tag_name_signature, key, &kit) == KIT_UNKNOWN_FILE, test,
    "kit.tag rejected");
}

static void test_versions(void) {
  const char *test = "versions";
  expect(update_version_compare("0.27.0", "0.26.9") > 0, test, "minor beats patch");
  expect(update_version_compare("0.26.10", "0.26.9") > 0, test, "numeric, not text");
  expect(update_version_compare("1.0.0", "0.99.99") > 0, test, "major");
  expect(update_version_compare("1.0.0", "0.59.2") > 0, test, "1.0.0 replaces 0.59.2");
  expect(update_version_compare("1.0.0", "0.59.0") > 0, test, "1.0.0 replaces 0.59.0");
  expect(update_version_compare("1.0.0", "0.59.4") > 0, test, "1.0.0 replaces 0.59.4");
  expect(update_version_compare("0.59.2", "1.0.0") < 0, test, "0.59.2 is older than 1.0.0");
  expect(update_version_compare("0.26.0", "0.26.0") == 0, test, "equal");
  expect(update_version_compare("0.25.5", "0.26.0") < 0, test, "older");
  expect(update_version_compare("bad", "0.26.0") == 0, test, "invalid is never newer");
  expect(update_version_newer("1.0.14", "1.0.13"), test, "newer release");
  expect(!update_version_newer("1.0.13", "1.0.13"), test, "same release");
  expect(!update_version_newer("1.0.12", "1.0.13"), test, "never a downgrade");
  expect(update_version_newer("1.0.14", "1.0.13-custom"), test, "own suffix counts as older");
  expect(update_version_newer("1.0.14", "custom 1.0.13"), test, "own name counts as older");
  expect(update_version_newer("1.0.14", ""), test, "no version counts as older");
  expect(!update_version_newer("1.0.14-rc1", "1.0.13"), test, "invalid release refused");
  expect(!update_version_newer("bad", "custom"), test, "invalid release refused for an own build");
  expect(!update_version_newer("", "custom"), test, "no failed version is not newer");
  expect(!update_version_valid("0.26"), test, "two parts");
  expect(!update_version_valid("0.26.0-rc1"), test, "suffix");
  expect(!update_version_valid("0.26.0 "), test, "trailing space");
  expect(!update_version_valid("v0.26.0"), test, "leading v");
  expect(update_version_valid("10.0.123"), test, "valid");
}

static void test_window_waits_for_recordings(void) {
  const char *test = "window waits for recordings";
  struct update_window_input input = idle_input();
  expect(update_window_decide(&input) == UPDATE_GO, test, "idle at 3am");
  input.recording_now = 1;
  expect(update_window_decide(&input) == UPDATE_WAIT_RECORDING, test, "recording now");
  input.forced = 1;
  expect(update_window_decide(&input) == UPDATE_WAIT_RECORDING, test, "install now still waits");
  input = idle_input();
  input.next_start = NOW + UPDATE_DUE_MARGIN_SECONDS - 1;
  expect(update_window_decide(&input) == UPDATE_WAIT_DUE, test, "due inside the margin");
  input.next_start = NOW + UPDATE_DUE_MARGIN_SECONDS;
  expect(update_window_decide(&input) == UPDATE_GO, test, "due at the margin");
  input = idle_input();
  input.tvheadend_answered = 0;
  expect(update_window_decide(&input) == UPDATE_WAIT_TVHEADEND, test, "TVHeadend silent");
  input = idle_input();
  input.clock_synced = 0;
  expect(update_window_decide(&input) == UPDATE_WAIT_CLOCK, test, "clock not synced");
}

static void test_window_needs_standby_or_overnight(void) {
  const char *test = "window needs standby or overnight";
  struct update_window_input input = idle_input();
  input.local_hour = 20;
  expect(update_window_decide(&input) == UPDATE_WAIT_IN_USE, test, "evening, TV on");
  input.standby_seconds = UPDATE_STANDBY_SECONDS - 1;
  expect(update_window_decide(&input) == UPDATE_WAIT_IN_USE, test, "standby too short");
  input.standby_seconds = UPDATE_STANDBY_SECONDS;
  expect(update_window_decide(&input) == UPDATE_GO, test, "standby long enough");
  input = idle_input();
  input.local_hour = 2;
  expect(update_window_decide(&input) == UPDATE_WAIT_IN_USE, test, "2am");
  input.local_hour = 4;
  expect(update_window_decide(&input) == UPDATE_GO, test, "4am");
  input.local_hour = 5;
  expect(update_window_decide(&input) == UPDATE_WAIT_IN_USE, test, "5am");
  input.forced = 1;
  expect(update_window_decide(&input) == UPDATE_GO, test, "install now skips the window");
  input.reset_waiting = 1;
  expect(update_window_decide(&input) != UPDATE_GO, test, "a waiting reset holds the install");
}

static void test_window_reads_upcoming(void) {
  const char *test = "window reads grid_upcoming";
  char json[600];
  snprintf(json, sizeof json,
    "{\"entries\":["
    "{\"sched_status\":\"scheduled\",\"start\":%d,\"stop\":%d},"
    "{\"sched_status\":\"scheduled\",\"start\":%d,\"start_real\":%d,\"stop\":%d},"
    "{\"sched_status\":\"scheduled\",\"start\":%d,\"stop\":%d}"
    "]}",
    NOW + 7200, NOW + 9000, NOW + 3600, NOW + 3000, NOW + 5400, NOW - 7200, NOW - 3600);
  cJSON *grid = cJSON_Parse(json);
  struct update_recordings recordings;
  update_window_read_upcoming(grid, NOW, &recordings);
  cJSON_Delete(grid);
  expect(!recordings.recording_now, test, "nothing recording");
  expect(recordings.next_start == NOW + 3000, test, "padded start of the soonest");
  grid = cJSON_Parse("{\"entries\":[{\"sched_status\":\"recording\",\"start\":1,\"stop\":2}]}");
  update_window_read_upcoming(grid, NOW, &recordings);
  cJSON_Delete(grid);
  expect(recordings.recording_now, test, "recording");
  update_window_read_upcoming(NULL, NOW, &recordings);
  expect(!recordings.recording_now && !recordings.next_start, test, "no grid");
}

static enum update_manifest_result read_fixture(const char *manifest, const char *signature,
  struct update_manifest *out) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  return update_manifest_read(manifest, strlen(manifest), signature, key, out);
}

static int verify_hex(const char *signature_hex, const void *message, size_t size,
  const char *key_hex) {
  uint8_t signature[ED25519_SIGNATURE_BYTES];
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  if (update_parse_hex(signature_hex, signature, sizeof signature)) return -2;
  if (update_parse_hex(key_hex, key, sizeof key)) return -2;
  return ed25519_verify(signature, message, size, key);
}

static struct update_window_input idle_input(void) {
  struct update_window_input input = {0};
  input.clock_synced = 1;
  input.tvheadend_answered = 1;
  input.now = NOW;
  input.standby_seconds = -1;
  input.local_hour = 3;
  return input;
}

static char *sha256_of(const char *text, size_t size) {
  static char hex[2 * SHA256_BYTES + 1];
  struct sha256 hash;
  uint8_t digest[SHA256_BYTES];
  sha256_start(&hash);
  sha256_add(&hash, text, size);
  sha256_finish(&hash, digest);
  sha256_hex(digest, hex);
  return hex;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void test_voice_kit_accepts_signed_kit(void) {
  const char *test = "voice kit accepts signed kit";
  struct kit kit;
  expect(read_kit(fixture_kit_valid, fixture_kit_valid_signature, &kit) == KIT_OK, test,
    "reads");
  expect(kit.file_count == voice_kit_spec.file_count, test, "every file listed");
  expect(!strcmp(kit.files[0].name, "freetvbox-voice"), test, "program first");
  expect(!strcmp(kit.files[0].sha256, sha256_of("freetvbox-voice test\n", 21)), test,
    "hash matches");
  expect(kit_bytes(&kit) > 0, test, "size adds up");
}

static void test_voice_kit_rejects_bad_kits(void) {
  const char *test = "voice kit rejects bad kits";
  struct kit kit;
  expect(read_kit(fixture_kit_valid, fixture_valid_signature, &kit) == KIT_BAD_SIGNATURE,
    test, "update signature on kit");
  expect(read_kit(fixture_valid, fixture_valid_signature, &kit) == KIT_BAD_FORMAT, test,
    "update manifest is not a kit");
  expect(read_kit(fixture_kit_wrong_tag, fixture_kit_wrong_tag_signature, &kit) ==
    KIT_BAD_FORMAT, test, "other kit tag");
  expect(read_kit(fixture_kit_wrong_product, fixture_kit_wrong_product_signature, &kit) ==
    KIT_BAD_FORMAT, test, "other product");
  expect(read_kit(fixture_kit_unknown_file, fixture_kit_unknown_file_signature, &kit) ==
    KIT_UNKNOWN_FILE, test, "unknown file");
  expect(read_kit(fixture_kit_path_name, fixture_kit_path_name_signature, &kit) ==
    KIT_UNKNOWN_FILE, test, "path in name");
  expect(read_kit(fixture_kit_missing_file, fixture_kit_missing_file_signature, &kit) ==
    KIT_BAD_FORMAT, test, "missing file");
  expect(read_kit(fixture_kit_too_big, fixture_kit_too_big_signature, &kit) ==
    KIT_TOO_LARGE, test, "file too big");
  expect(kit.file_count == 0, test, "rejected kit is cleared");
}

static enum kit_result read_kit(const char *descriptor, const char *signature,
  struct kit *out) {
  uint8_t key[ED25519_PUBLIC_KEY_BYTES];
  update_parse_hex(fixture_public_key, key, sizeof key);
  return kit_read(&voice_kit_spec, descriptor, strlen(descriptor), signature, key, out);
}
