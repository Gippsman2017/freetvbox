#include <stdio.h>
#include "private_page.h"

static int failures;

static void test_page_left_under_a_game(void);
static void test_page_over_a_game_that_it_paused(void);
static void expect(int condition, const char *what);

int main(void) {
  expect(!private_page_hides(0), "a picture is sent at the start");
  private_page_note(1, 1000);
  expect(private_page_hides(1000), "no picture while a PIN or pairing page shows");
  expect(private_page_hides(900000), "also when the page stays open");
  private_page_note(1, 900000);
  private_page_note(0, 900020);
  expect(private_page_hides(900020), "no picture until the page has left the layer");
  expect(private_page_hides(900499), "for half a second");
  expect(!private_page_hides(900500), "then pictures are sent again");
  test_page_left_under_a_game();
  test_page_over_a_game_that_it_paused();
  if (failures) return 1;
  printf("private_page_test: all passed\n");
  return 0;
}

static void test_page_left_under_a_game(void) {
  private_page_note(1, 1000000);
  private_page_note_game(1, 1);
  private_page_note(0, 1000020);
  private_page_note_game(1, 1);
  expect(private_page_hides(1900000), "no picture while the page is left under a paused game");
  private_page_note_game(1, 0);
  expect(!private_page_hides(1900020), "a picture again after the next frame of the game");
  private_page_note(1, 2000000);
  private_page_note_game(1, 1);
  private_page_note(0, 2000020);
  private_page_note_game(0, 0);
  expect(!private_page_hides(2900000), "a picture again after the game leaves the screen");
}

static void test_page_over_a_game_that_it_paused(void) {
  private_page_note(0, 3000000);
  private_page_note_game(1, 0);
  expect(!private_page_hides(3000000), "a picture of a game that plays");
  for (int turn = 0; turn < 2; turn++) {
    const int64_t opened = 3100000 + turn * 1000000;
    private_page_note(1, opened);
    private_page_note_game(0, 0);
    expect(private_page_hides(opened + 60000), "no picture while the page shows over a paused game");
    private_page_note(1, opened + 60000);
    private_page_note(0, opened + 60000);
    private_page_note_game(0, 0);
    expect(private_page_hides(opened + 60400), "nor straight after the page closes");
    expect(!private_page_hides(opened + 61000), "then a picture of the pause menu");
    private_page_note_game(1, 0);
    expect(!private_page_hides(opened + 62000), "and of the game that goes on");
  }
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("private_page_test FAIL: %s\n", what);
}
