#ifndef FREETVBOX_MEDIA_INPUT_H
#define FREETVBOX_MEDIA_INPUT_H

#include <libavformat/avformat.h>

int media_input_open_file(int file, AVFormatContext **out);
int media_input_open_address(int channel, const char *address, AVFormatContext **out);
AVIOContext *media_input_io_file(int file);
AVIOContext *media_input_io_address(int channel, const char *address);
void media_input_io_close(AVIOContext *io);
int media_input_take_title(char *out, size_t size);
void media_input_station(char *out, size_t size);
void media_input_captions(const char *host, char *out, size_t size);
void media_input_plays(void);
void media_input_close(AVFormatContext **input);

#endif
