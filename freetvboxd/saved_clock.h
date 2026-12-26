#ifndef FREETVBOX_SAVED_CLOCK_H
#define FREETVBOX_SAVED_CLOCK_H

int saved_clock_set(void);
int saved_clock_synced(void);
int saved_clock_confirmed(void);
void saved_clock_trust_restored(int trusted);
int saved_clock_showable(void);
void saved_clock_keep(void);

#endif
