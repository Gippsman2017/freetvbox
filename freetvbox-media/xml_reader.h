#ifndef FREETVBOX_MEDIA_XML_READER_H
#define FREETVBOX_MEDIA_XML_READER_H

#include <stddef.h>

#define XML_NAME_LIMIT 48

enum xml_event {
  XML_FINISHED,
  XML_OPEN,
  XML_CLOSE,
  XML_TEXT,
};

struct xml_reader {
  const char *at;
  const char *end;
  int close_next;
  char name[XML_NAME_LIMIT];
  const char *attributes;
  size_t attributes_size;
  const char *text;
  size_t text_size;
  int text_is_plain;
};

void xml_start(struct xml_reader *reader, const char *text, size_t size);
enum xml_event xml_next(struct xml_reader *reader);
int xml_attribute(const struct xml_reader *reader, const char *name, char *out, size_t size);
size_t xml_copy_text(const struct xml_reader *reader, char *out, size_t size);

#endif
