#define _GNU_SOURCE
#include <string.h>
#include "chip_watchdog_rules.h"

int chip_reset_list_froze(const char *list, size_t size) {
  for (size_t at = 0; at < size;) {
    const char *entry = list + at;
    const size_t length = strnlen(entry, size - at);
    if (memmem(entry, length, "watchdog", 8)) return 1;
    at += length + 1;
  }
  return 0;
}

void chip_reset_list_text(const char *list, size_t size, char *out, size_t out_size) {
  if (!out_size) return;
  size_t used = 0;
  for (size_t at = 0; at < size && used + 1 < out_size; at++) {
    const char c = list[at];
    if (!c && at + 1 == size) break;
    out[used++] = c ? c : ',';
  }
  out[used] = 0;
}

uint32_t chip_watchdog_ticks(int seconds) {
  if (seconds < 1) seconds = 1;
  if (seconds > CHIP_WATCHDOG_LONGEST_SECONDS) seconds = CHIP_WATCHDOG_LONGEST_SECONDS;
  return (uint32_t)seconds * CHIP_WATCHDOG_TICKS_PER_SECOND;
}

int chip_watchdog_should_arm(int switched_on, int resets_in_a_row) {
  return switched_on && resets_in_a_row < CHIP_WATCHDOG_RESET_LIMIT;
}

int chip_watchdog_switch_wanted(int on_by_default, int switch_present, int opted_out) {
  return on_by_default && !switch_present && !opted_out;
}

int chip_watchdog_resets_after_boot(int froze, int resets_before) {
  if (!froze) return 0;
  return resets_before < 0 ? 1 : resets_before + 1;
}

int chip_watchdog_pet_due(int armed, int64_t now_ms, int64_t last_pet_ms) {
  return !armed || now_ms - last_pet_ms >= CHIP_WATCHDOG_PET_INTERVAL_MS;
}

int chip_watchdog_ran_steady(int64_t now_ms, int64_t armed_ms) {
  return now_ms - armed_ms >= CHIP_WATCHDOG_STEADY_MS;
}
