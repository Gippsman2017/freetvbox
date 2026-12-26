#ifndef FREETVBOX_TIMESHIFT_READERS_H
#define FREETVBOX_TIMESHIFT_READERS_H

int timeshift_readers_add(int client);
void timeshift_readers_remove(int client);
void timeshift_readers_cut(void);

#endif
