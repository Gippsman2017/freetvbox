#include <stdio.h>
#include <string.h>
#include "welcome_video_rules.h"

static int failures;

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s: %s\n", test, what);
}

static void test_end(void) {
  const char *test = "welcome video end";
  expect(!welcome_video_finished(0, 10000, 0), test, "no picture yet");
  expect(!welcome_video_finished(1, 40, 0), test, "picture moving");
  expect(!welcome_video_finished(1, 2000, 0), test, "a short hold");
  expect(welcome_video_finished(1, 2500, 0), test, "picture stopped");
  expect(!welcome_video_finished(1, 9000, 1), test, "paused");
}

static void test_tag(void) {
  const char *test = "welcome video tag";
  const char *sha = "0e98d6d22bf1afb46912e82a3e081dfc39ca6a7cc2915e75997b99ce12b71684";
  char line[160];
  char digest[65] = "";
  long bytes = 0;
  snprintf(line, sizeof line, "welcome-video-2 %s 6963520\n", sha);
  expect(welcome_video_tag_matches(line, "welcome-video-2", digest, &bytes), test, "reads");
  expect(!strcmp(digest, sha) && bytes == 6963520, test, "hash and size");
  expect(!welcome_video_tag_matches(line, "welcome-video-1", digest, &bytes), test, "other cut");
  expect(!welcome_video_tag_matches("welcome-video-2 abc 10\n", "welcome-video-2", digest, &bytes),
    test, "short hash");
  expect(!welcome_video_tag_matches("", "welcome-video-2", digest, &bytes), test, "empty");
}

struct box {
  struct welcome_turn turn;
  struct welcome_facts facts;
  int flag_on_disk;
  int plays;
  int messages;
};

static struct box box_after_install(void) {
  return (struct box){.turn = {.waits = 1}, .flag_on_disk = 1,
    .facts = {.video = WELCOME_VIDEO_READY, .has_room = 1}};
}

static void restart(struct box *box) {
  box->turn = (struct welcome_turn){.waits = box->flag_on_disk};
  box->facts = (struct welcome_facts){.video = WELCOME_VIDEO_CHECKING, .has_room = 1};
}

static enum welcome_step answer(struct box *box, enum ui_welcome_answer given) {
  const enum welcome_step step = welcome_turn_step(&box->turn, &box->facts, given);
  if (step != WELCOME_STEP_NONE) box->flag_on_disk = 0;
  box->plays += step == WELCOME_STEP_PLAY;
  box->messages += step == WELCOME_STEP_CANNOT_PLAY;
  return step;
}

static enum ui_welcome_page page(const struct box *box) {
  return welcome_turn_page(&box->turn, &box->facts);
}

static int waits_on_page(struct box *box) {
  for (int hour = 0; hour < 100; hour++) answer(box, UI_WELCOME_ANSWER_NONE);
  return page(box) == UI_WELCOME_PAGE_VIDEO && box->flag_on_disk && !box->plays;
}

static void test_ok_and_back(void) {
  const char *test = "welcome page answers";
  struct box box = box_after_install();
  expect(waits_on_page(&box), test, "waits for hours");
  expect(answer(&box, UI_WELCOME_ANSWER_START) == WELCOME_STEP_PLAY && !box.flag_on_disk, test,
    "OK removes the flag and plays");
  expect(page(&box) == UI_WELCOME_PAGE_NONE, test, "the page goes");
  answer(&box, UI_WELCOME_ANSWER_START);
  answer(&box, UI_WELCOME_ANSWER_SKIP);
  expect(box.plays == 1, test, "a second OK plays nothing");
  restart(&box);
  box.facts.video = WELCOME_VIDEO_READY;
  expect(page(&box) == UI_WELCOME_PAGE_NONE && box.plays == 1, test,
    "a crash in the video does not bring the page back");
  box = box_after_install();
  expect(answer(&box, UI_WELCOME_ANSWER_SKIP) == WELCOME_STEP_LEAVE && !box.plays &&
    !box.flag_on_disk, test, "Back leaves without the video");
  answer(&box, UI_WELCOME_ANSWER_SKIP);
  expect(!box.plays && page(&box) == UI_WELCOME_PAGE_NONE, test, "a second Back does nothing");
}

static void set_cover(struct box *box, int cover, int on) {
  if (cover == 0) box->facts.installing = on;
  if (cover == 1) box->facts.learning_remote = on;
  if (cover == 2) box->facts.kids_menu = on;
  if (cover == 3) box->facts.has_room = !on;
}

static void test_covers(void) {
  const char *test = "welcome page waits behind";
  static const char *const names[] = {"the install", "the remote set-up", "the kids menu",
    "something that plays"};
  struct box box = box_after_install();
  for (int turn = 0; turn < 2; turn++) {
    for (int cover = 0; cover < 4; cover++) {
      set_cover(&box, cover, 1);
      expect(page(&box) == UI_WELCOME_PAGE_NONE, test, names[cover]);
      answer(&box, UI_WELCOME_ANSWER_START);
      answer(&box, UI_WELCOME_ANSWER_SKIP);
      expect(box.flag_on_disk && !box.plays, test, "keys there do not answer the page");
      set_cover(&box, cover, 0);
      expect(waits_on_page(&box), test, "the page comes back");
    }
  }
}

static void test_standby_and_restarts(void) {
  const char *test = "welcome page over standby and restarts";
  struct box box = box_after_install();
  for (int turn = 0; turn < 2; turn++) {
    box.facts.standing_by = 1;
    answer(&box, UI_WELCOME_ANSWER_START);
    expect(box.flag_on_disk && !box.plays, test, "no key answers in standby");
    box.facts.standing_by = 0;
    expect(waits_on_page(&box), test, "waits after waking");
    restart(&box);
    expect(waits_on_page(&box), test, "waits after a restart while the file is checked");
    restart(&box);
    box.facts.video = WELCOME_VIDEO_READY;
    box.facts.standing_by = 1;
    answer(&box, UI_WELCOME_ANSWER_NONE);
    box.facts.standing_by = 0;
    expect(waits_on_page(&box), test, "waits after an update in standby");
  }
  answer(&box, UI_WELCOME_ANSWER_START);
  expect(box.plays == 1, test, "OK plays at the end");
}

static void test_early_ok(void) {
  const char *test = "welcome page OK during the file check";
  struct box box = box_after_install();
  restart(&box);
  answer(&box, UI_WELCOME_ANSWER_START);
  answer(&box, UI_WELCOME_ANSWER_START);
  expect(!box.plays && box.flag_on_disk && page(&box) == UI_WELCOME_PAGE_VIDEO, test,
    "stays until the check ends");
  box.facts.video = WELCOME_VIDEO_READY;
  answer(&box, UI_WELCOME_ANSWER_NONE);
  expect(box.plays == 1 && !box.flag_on_disk, test, "then plays once");
  box = box_after_install();
  restart(&box);
  answer(&box, UI_WELCOME_ANSWER_START);
  box.facts.standing_by = 1;
  answer(&box, UI_WELCOME_ANSWER_NONE);
  box.facts.standing_by = 0;
  box.facts.video = WELCOME_VIDEO_READY;
  expect(waits_on_page(&box), test, "standby forgets the OK");
  box = box_after_install();
  restart(&box);
  answer(&box, UI_WELCOME_ANSWER_START);
  box.facts.video = WELCOME_VIDEO_MISSING;
  answer(&box, UI_WELCOME_ANSWER_NONE);
  expect(!box.plays && box.messages == 1 && !box.flag_on_disk, test,
    "a damaged file gives a message");
  box = box_after_install();
  restart(&box);
  answer(&box, UI_WELCOME_ANSWER_START);
  expect(answer(&box, UI_WELCOME_ANSWER_SKIP) == WELCOME_STEP_LEAVE && !box.plays, test,
    "Back after OK leaves");
}

static void test_no_video(void) {
  const char *test = "welcome page without the video";
  for (int given = UI_WELCOME_ANSWER_START; given <= UI_WELCOME_ANSWER_SKIP; given++) {
    struct box box = box_after_install();
    box.facts.video = WELCOME_VIDEO_MISSING;
    for (int hour = 0; hour < 100; hour++) answer(&box, UI_WELCOME_ANSWER_NONE);
    expect(page(&box) == UI_WELCOME_PAGE_NO_VIDEO && box.flag_on_disk, test, "waits");
    restart(&box);
    box.facts.video = WELCOME_VIDEO_MISSING;
    expect(page(&box) == UI_WELCOME_PAGE_NO_VIDEO, test, "waits after a restart");
    expect(answer(&box, given) == WELCOME_STEP_LEAVE && !box.plays && !box.messages, test,
      "OK and Back open the menu");
    restart(&box);
    expect(page(&box) == UI_WELCOME_PAGE_NONE, test, "gone after a restart");
  }
}

static void test_mixed_orders(void) {
  const char *test = "welcome page in mixed orders";
  for (unsigned seed = 1; seed <= 2000; seed++) {
    unsigned next = seed;
    struct box box = box_after_install();
    int answered = 0;
    for (int event = 0; event < 40; event++) {
      next = next * 1103515245u + 12345u;
      const unsigned pick = (next >> 16) % 9;
      const int shown = page(&box) != UI_WELCOME_PAGE_NONE && !box.facts.standing_by;
      const int flag_before = box.flag_on_disk;
      if (pick < 4) set_cover(&box, (int)pick, (int)(next >> 28) & 1);
      if (pick == 4) box.facts.standing_by = !box.facts.standing_by;
      if (pick == 5) restart(&box);
      if (pick == 6) box.facts.video = WELCOME_VIDEO_READY;
      if (pick == 7) answered |= shown;
      if (pick == 8) answered |= shown;
      answer(&box, pick == 7 ? UI_WELCOME_ANSWER_START
        : pick == 8 ? UI_WELCOME_ANSWER_SKIP : UI_WELCOME_ANSWER_NONE);
      expect(box.flag_on_disk || !flag_before || answered, test, "only a key ends the wait");
      expect(box.plays <= 1 && (!box.plays || answered), test, "plays once at most, after OK");
      expect(box.flag_on_disk || page(&box) == UI_WELCOME_PAGE_NONE, test, "no page after a key");
    }
  }
}

int main(void) {
  test_end();
  test_tag();
  test_ok_and_back();
  test_covers();
  test_standby_and_restarts();
  test_early_ok();
  test_no_video();
  test_mixed_orders();
  printf("%s\n", failures ? "WELCOME VIDEO TEST FAILED" : "WELCOME VIDEO TEST PASSED");
  return failures ? 1 : 0;
}
