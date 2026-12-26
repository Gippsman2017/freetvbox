#include <stdio.h>
#include "standby_entry.h"

static int failures;

static void expect(int condition, const char *what);

int main(void) {
  struct standby_entry entry = {0};
  expect(!standby_entry_due(&entry, 1, 50000), "no standby without Power");
  entry = (struct standby_entry){.waits = 1, .since_ms = 1000};
  expect(!standby_entry_due(&entry, 0, 1000), "standby waits for a player that works");
  expect(standby_entry_due(&entry, 1, 1400), "and comes when the player has stopped");
  expect(!standby_entry_due(&entry, 1, 1500), "once");
  entry = (struct standby_entry){.waits = 1, .since_ms = 1000};
  expect(!standby_entry_due(&entry, 0, 1000 + STANDBY_PLAYER_LIMIT_MS - 1), "not before the limit");
  expect(standby_entry_due(&entry, 0, 1000 + STANDBY_PLAYER_LIMIT_MS),
    "a player that never stops does not keep the screen on");
  expect(standby_entry_end(&entry), "a wake ends a standby that began");
  expect(!standby_entry_end(&entry), "once");
  entry = (struct standby_entry){.waits = 1, .since_ms = 1000};
  expect(!standby_entry_end(&entry), "a wake before the entry has nothing to end");
  expect(!standby_entry_due(&entry, 1, 2000), "and the entry does not come later");
  if (failures) return 1;
  printf("standby entry: all passed\n");
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
