#include <stdio.h>
#include <string.h>
#include "subtitle_list.h"

#define TICKS 45
#define LEAD_MS 2000
#define STEP_MS 4000
#define LONG_FILE 2500

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

static uint32_t at_ms(int ms) {
  return (uint32_t)(ms + LEAD_MS) * TICKS;
}

static int shows(const struct subtitle_list *list, int ms, const char *wanted) {
  char text[64];
  const int found = subtitle_list_text_at(list, at_ms(ms), text, sizeof text);
  return found == (wanted[0] != 0) && !strcmp(text, wanted);
}

int main(void) {
  struct subtitle_list list = {0};
  expect(shows(&list, 0, ""), "no lines");
  for (int i = 0; i < LONG_FILE; i++) {
    char text[32];
    snprintf(text, sizeof text, "line %d", i);
    subtitle_list_add(&list, at_ms(i * STEP_MS), at_ms(i * STEP_MS + 2500), text);
  }
  int shown = 0;
  int quiet = 0;
  for (int i = 0; i < LONG_FILE; i++) {
    char text[32];
    snprintf(text, sizeof text, "line %d", i);
    shown += shows(&list, i * STEP_MS, text) && shows(&list, i * STEP_MS + 2499, text);
    quiet += shows(&list, i * STEP_MS + 2500, "") && shows(&list, i * STEP_MS + 3999, "");
  }
  expect(shown == LONG_FILE && quiet == LONG_FILE, "every line of a long file shows in its time");
  subtitle_list_clear(&list);
  expect(!list.count && shows(&list, 100, ""), "clear");
  subtitle_list_add(&list, at_ms(5000), at_ms(6000), "second");
  subtitle_list_add(&list, at_ms(1000), at_ms(9000), "first");
  expect(shows(&list, 500, "") && shows(&list, 2000, "first") && shows(&list, 5500, "second") &&
    shows(&list, 7000, "first") && shows(&list, 9000, ""), "lines out of order and over each other");
  subtitle_list_clear(&list);
  subtitle_list_add(&list, at_ms(1000), at_ms(3000), "- Hello");
  subtitle_list_add(&list, at_ms(1000), at_ms(4000), "- Goodbye");
  expect(shows(&list, 2000, "- Hello\n- Goodbye") && shows(&list, 3500, "- Goodbye"),
    "two lines with one start show together");
  subtitle_list_clear(&list);
  subtitle_list_add(&list, at_ms(0), at_ms(100000), "long");
  for (int i = 1; i <= 40; i++) subtitle_list_add(&list, at_ms(i * 1000), at_ms(i * 1000 + 500), "x");
  expect(shows(&list, 40200, "x") && shows(&list, 40700, "long"),
    "a long line comes back after 40 later ones");
  subtitle_list_clear(&list);
  int kept = 0;
  while (!subtitle_list_add(&list, at_ms(kept), at_ms(kept + 1), "x")) kept++;
  expect(kept == SUBTITLE_LIST_LIMIT, "the limit");
  subtitle_list_clear(&list);
  if (!failures) printf("subtitle list tests passed\n");
  return failures != 0;
}
