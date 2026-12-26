#ifndef FREETVBOX_CHIP_WATCHDOG_RULES_H
#define FREETVBOX_CHIP_WATCHDOG_RULES_H

#include <stddef.h>
#include <stdint.h>

#define CHIP_WATCHDOG_TICKS_PER_SECOND 27000000U
#define CHIP_WATCHDOG_LONGEST_SECONDS 159
#define CHIP_WATCHDOG_RESET_LIMIT 3
#define CHIP_WATCHDOG_PET_INTERVAL_MS 1000
#define CHIP_WATCHDOG_STEADY_MS (600 * 1000)
#define CHIP_WATCHDOG_ON_BY_DEFAULT 0

int chip_reset_list_froze(const char *list, size_t size);
void chip_reset_list_text(const char *list, size_t size, char *out, size_t out_size);
uint32_t chip_watchdog_ticks(int seconds);
int chip_watchdog_should_arm(int switched_on, int resets_in_a_row);
int chip_watchdog_switch_wanted(int on_by_default, int switch_present, int opted_out);
int chip_watchdog_resets_after_boot(int froze, int resets_before);
int chip_watchdog_pet_due(int armed, int64_t now_ms, int64_t last_pet_ms);
int chip_watchdog_ran_steady(int64_t now_ms, int64_t armed_ms);

#endif
