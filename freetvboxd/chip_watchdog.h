#ifndef FREETVBOX_CHIP_WATCHDOG_H
#define FREETVBOX_CHIP_WATCHDOG_H

void chip_watchdog_note_nexus_opened(void);
void chip_watchdog_note_boot(void);
void chip_watchdog_pet(void);
void chip_watchdog_stop(const char *reason);
void chip_watchdog_resume(void);
int chip_watchdog_restarted_after_freezing(void);
void chip_watchdog_describe_json(char *out, unsigned long size);

#endif
