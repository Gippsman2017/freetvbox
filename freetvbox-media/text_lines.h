#ifndef FREETVBOX_MEDIA_TEXT_LINES_H
#define FREETVBOX_MEDIA_TEXT_LINES_H

#include <stddef.h>

#define TEXT_LINE_LIMIT 512
#define TEXT_TITLE_LIMIT 201

void text_plain_subtitle(const char *in, size_t in_size, int skip_fields, char *out, size_t size);
void text_drop_cut_letter(char *text, size_t size);
void text_utf8(const char *in, char *out, size_t size);
void text_stream_title(const char *packet, char *out, size_t size);
void text_station_name(const char *headers, char *out, size_t size);
void text_caption_address(const char *headers, char *out, size_t size);
int text_is_srt(const char *type);
int text_is_web_page(const char *text);
void text_json(const char *in, char *out, size_t size);

#endif
