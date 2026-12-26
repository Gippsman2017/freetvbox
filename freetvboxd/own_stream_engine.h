#ifndef FREETVBOX_OWN_STREAM_ENGINE_H
#define FREETVBOX_OWN_STREAM_ENGINE_H

#include <stddef.h>
#include <sys/types.h>
#include "picture.h"

void own_stream_engine_use_home(void (*read)(char *out, size_t size));
int own_stream_engine_ready(void);
int own_stream_engine_probe(const char *address, char *facts, size_t size);
int own_stream_engine_text(const char *address, char *out, size_t size);
pid_t own_stream_engine_play(const char *address, int sound_only, int output, int lines);
int own_stream_engine_picture(int file, int width, int height, struct picture *out);
void own_stream_engine_stop(pid_t child);
void own_stream_engine_watch(pid_t child);
int own_stream_engine_wait(pid_t child);

#endif
