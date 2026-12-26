#ifndef FREETVBOX_HEADPHONES_CAPTURE_H
#define FREETVBOX_HEADPHONES_CAPTURE_H

#include <stddef.h>

void headphones_capture_probe(int seconds, int playing, char *out, size_t size);
void headphones_capture_live(int seconds, int wide_shift, int playing, char *out, size_t size);
void headphones_capture_stop(void);
void headphones_capture_status(char *out, size_t size);

#endif
