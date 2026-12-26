#ifndef FREETVBOX_PRESENT_PROGRAMMES_H
#define FREETVBOX_PRESENT_PROGRAMMES_H

#include <stddef.h>
#include <stdint.h>

#define PRESENT_PROGRAMMES_PACKET 188
#define PRESENT_PROGRAMMES_SECTION 4096
#define PRESENT_PROGRAMMES_FRESH_MS 30000

struct present_programmes_reader {
  uint8_t packet[PRESENT_PROGRAMMES_PACKET];
  size_t packet_size;
  uint8_t section[PRESENT_PROGRAMMES_SECTION];
  size_t section_size;
  int in_section;
  int counter_known;
  uint8_t counter;
};

void present_programmes_start(struct present_programmes_reader *reader);
void present_programmes_feed(struct present_programmes_reader *reader, const void *data,
  size_t size, int64_t now_ms);
int present_programmes_running(uint16_t service_id, uint16_t event_id, int64_t now_ms);

#endif
