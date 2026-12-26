#ifndef FREETVBOX_CAPTIONS_H
#define FREETVBOX_CAPTIONS_H

#include <stddef.h>
#include <stdint.h>

void captions_watch_live(int tuner, uint16_t pid, uint16_t page, int fed_by_timeshift);
void captions_watch_recording(const char *path, uint16_t pid, uint16_t page);
void captions_watch_media(void);
void captions_take_cue(uint32_t start_pts, uint32_t end_pts, const char *text);
void captions_forget_cues(void);
void captions_start_file(void);
void captions_take_file_line(uint32_t start_pts, uint32_t end_pts, const char *text);
void captions_stop(void);
void captions_take_live_packet(const unsigned char *packet);
void captions_read_live_tuner(int tuner, const volatile int *stopping);
void captions_set_wanted(int wanted);
int captions_text_at(uint32_t pts, char *out, size_t size);
void captions_log_stats(uint32_t video_pts);

#endif
