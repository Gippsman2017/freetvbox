#ifndef FREETVBOX_GUIDE_PACKETS_H
#define FREETVBOX_GUIDE_PACKETS_H

#include <stdint.h>
#include <string.h>

#define GUIDE_PACKET 188
#define GUIDE_PAYLOAD 184
#define GUIDE_SECTION_ROOM 4200
#define GUIDE_PACKETS_ROOM (24 * GUIDE_PACKET)

struct guide_section {
  uint8_t table;
  uint16_t service_id;
  uint8_t version;
  int not_yet;
  uint8_t number;
  uint16_t event_id;
  int status;
  size_t text_size;
  int bad_crc;
};

__attribute__((unused)) static size_t build_guide_section(struct guide_section wanted,
  uint8_t *out) {
  const size_t size = 14 + 12 + wanted.text_size + 4;
  const size_t length = size - 3;
  memset(out, 0, size);
  out[0] = wanted.table;
  out[1] = (uint8_t)(0xf0 | length >> 8);
  out[2] = (uint8_t)length;
  out[3] = (uint8_t)(wanted.service_id >> 8);
  out[4] = (uint8_t)wanted.service_id;
  out[5] = (uint8_t)(0xc0 | wanted.version << 1 | !wanted.not_yet);
  out[6] = wanted.number;
  out[7] = 1;
  out[14] = (uint8_t)(wanted.event_id >> 8);
  out[15] = (uint8_t)wanted.event_id;
  out[24] = (uint8_t)(wanted.status << 5 | wanted.text_size >> 8);
  out[25] = (uint8_t)wanted.text_size;
  memset(out + 26, 'x', wanted.text_size);
  uint32_t crc = 0xffffffffU;
  for (size_t i = 0; i < size - 4; i++) {
    crc ^= (uint32_t)out[i] << 24;
    for (int bit = 0; bit < 8; bit++) crc = crc & 0x80000000U ? (crc << 1) ^ 0x04c11db7U : crc << 1;
  }
  for (int i = 0; i < 4; i++) out[size - 4 + i] = (uint8_t)(crc >> (24 - 8 * i));
  out[size - 1] ^= (uint8_t)wanted.bad_crc;
  return size;
}

__attribute__((unused)) static size_t build_guide_packets(const uint8_t *section, size_t size,
  uint8_t *counter, uint8_t *out) {
  size_t used = 0;
  for (size_t at = 0; at < size;) {
    uint8_t *packet = out + used;
    const int first = !at;
    const size_t room = GUIDE_PAYLOAD - (size_t)first;
    const size_t step = size - at < room ? size - at : room;
    memset(packet, 0xff, GUIDE_PACKET);
    packet[0] = 0x47;
    packet[1] = first ? 0x40 : 0;
    packet[2] = 0x12;
    packet[3] = (uint8_t)(0x10 | (*counter)++ % 16);
    if (first) packet[4] = 0;
    memcpy(packet + 4 + first, section + at, step);
    at += step;
    used += GUIDE_PACKET;
  }
  return used;
}

#endif
