#ifndef FREETVBOX_MEDIA_LINES_H
#define FREETVBOX_MEDIA_LINES_H

#include <stdint.h>
#include <libavformat/avformat.h>

void media_lines_note(int file, const char *word, int64_t ms);
void media_lines_title(int file, const char *title);
void media_lines_kind(int file, int video);
void media_lines_refusal(int file, const char *word);
void media_lines_cue(int file, const AVStream *stream, const AVPacket *packet, int64_t origin);
int media_lines_write_all(AVFormatContext *input, int file);

#endif
