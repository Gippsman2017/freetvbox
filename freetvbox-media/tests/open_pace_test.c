#include <stdio.h>
#include "open_pace.h"

static int failures;

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL open pace: %s\n", what);
  failures++;
}

int main(void) {
  int64_t due = 0;
  int waited = 0;
  for (int i = 0; i < OPEN_PACE_AT_ONCE; i++) waited += open_pace_wait_ms(&due, 5000);
  expect(!waited, "the first opens do not wait");
  int64_t now = 5000;
  int opens = 0;
  int longest = 0;
  while (now < 15000) {
    const int wait = open_pace_wait_ms(&due, now);
    if (wait > longest) longest = wait;
    now += wait + 1;
    opens++;
  }
  expect(opens >= 95 && opens <= 105, "then about 10 a second");
  expect(longest <= OPEN_PACE_GAP_MS, "one open waits at most the gap");
  now += 60000;
  for (int i = waited = 0; i < OPEN_PACE_AT_ONCE; i++) waited += open_pace_wait_ms(&due, now);
  expect(!waited, "a quiet minute gives the first opens back");
  if (!failures) printf("open pace test: ok\n");
  return failures ? 1 : 0;
}
