#ifndef FREETVBOX_APART_H
#define FREETVBOX_APART_H

#include <sys/types.h>

void wait_apart(pid_t child);
void close_apart(int file);

#endif
