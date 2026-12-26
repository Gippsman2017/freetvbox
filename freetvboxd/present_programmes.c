#include <pthread.h>
#include <string.h>
#include "present_programmes.h"

#define SYNC 0x47
#define GUIDE_PID 0x12
#define PRESENT_FOLLOWING_TABLE 0x4e
#define PRESENT_SECTION 0
#define STATUS_RUNNING 4
#define SECTION_HEADER 3
#define FIRST_EVENT_AT 14
#define EVENT_HEADER 12
#define CRC_SIZE 4
#define STUFFING 0xff
#define PROGRAMME_LIMIT 256

struct running_programme {
  int64_t seen_ms;
  uint16_t service_id;
  uint16_t event_id;
  int used;
};

static struct running_programme programmes[PROGRAMME_LIMIT];
static pthread_mutex_t programmes_lock = PTHREAD_MUTEX_INITIALIZER;

static void read_packet(struct present_programmes_reader *reader, const uint8_t *packet,
  int64_t now_ms);
static int follows_the_last_packet(struct present_programmes_reader *reader, uint8_t counter);
static void drop_section(struct present_programmes_reader *reader);
static void read_payload(struct present_programmes_reader *reader, const uint8_t *payload,
  size_t size, int64_t now_ms);
static void collect(struct present_programmes_reader *reader, const uint8_t *data, size_t size,
  int64_t now_ms);
static size_t wanted_size(const struct present_programmes_reader *reader);
static size_t section_length(const uint8_t *section);
static void read_section(const uint8_t *section, size_t size, int64_t now_ms);
static int names_running_programme(const uint8_t *section, size_t size);
static void note_running(uint16_t service_id, uint16_t event_id, int64_t now_ms);
static struct running_programme *find_programme(uint16_t service_id, uint16_t event_id);
static struct running_programme *oldest_programme(void);
static uint16_t read_u16(const uint8_t *bytes);
static uint32_t mpeg_crc32(const uint8_t *data, size_t size);

void present_programmes_start(struct present_programmes_reader *reader) {
  memset(reader, 0, sizeof *reader);
}

void present_programmes_feed(struct present_programmes_reader *reader, const void *data,
  size_t size, int64_t now_ms) {
  const uint8_t *bytes = data;
  size_t at = 0;
  while (at < size) {
    if (!reader->packet_size && bytes[at] != SYNC) {
      at++;
      continue;
    }
    const size_t left = size - at;
    if (!reader->packet_size && left >= PRESENT_PROGRAMMES_PACKET) {
      read_packet(reader, bytes + at, now_ms);
      at += PRESENT_PROGRAMMES_PACKET;
      continue;
    }
    const size_t missing = PRESENT_PROGRAMMES_PACKET - reader->packet_size;
    const size_t step = missing < left ? missing : left;
    memcpy(reader->packet + reader->packet_size, bytes + at, step);
    reader->packet_size += step;
    at += step;
    if (reader->packet_size < PRESENT_PROGRAMMES_PACKET) return;
    reader->packet_size = 0;
    read_packet(reader, reader->packet, now_ms);
  }
}

int present_programmes_running(uint16_t service_id, uint16_t event_id, int64_t now_ms) {
  pthread_mutex_lock(&programmes_lock);
  const struct running_programme *programme = find_programme(service_id, event_id);
  const int running = programme && now_ms - programme->seen_ms <= PRESENT_PROGRAMMES_FRESH_MS;
  pthread_mutex_unlock(&programmes_lock);
  return running;
}

static void read_packet(struct present_programmes_reader *reader, const uint8_t *packet,
  int64_t now_ms) {
  if ((read_u16(packet + 1) & 0x1fff) != GUIDE_PID) return;
  const int damaged = packet[1] & 0x80;
  if (damaged) {
    drop_section(reader);
    return;
  }
  const int has_payload = packet[3] & 0x10;
  if (!has_payload) return;
  const uint8_t counter = packet[3] & 0x0f;
  const int repeated = reader->counter_known && counter == reader->counter;
  if (repeated) return;
  if (!follows_the_last_packet(reader, counter)) drop_section(reader);
  const size_t payload_at = 4 + ((packet[3] & 0x20) ? 1u + packet[4] : 0u);
  if (payload_at >= PRESENT_PROGRAMMES_PACKET) return;
  const uint8_t *payload = packet + payload_at;
  const size_t size = PRESENT_PROGRAMMES_PACKET - payload_at;
  const int starts_section = packet[1] & 0x40;
  if (!starts_section) {
    read_payload(reader, payload, size, now_ms);
    return;
  }
  const size_t start_at = 1u + payload[0];
  if (start_at > size) {
    drop_section(reader);
    return;
  }
  read_payload(reader, payload + 1, start_at - 1, now_ms);
  drop_section(reader);
  reader->in_section = 1;
  read_payload(reader, payload + start_at, size - start_at, now_ms);
}

static int follows_the_last_packet(struct present_programmes_reader *reader, uint8_t counter) {
  const int follows = reader->counter_known && counter == ((reader->counter + 1) & 0x0f);
  reader->counter = counter;
  reader->counter_known = 1;
  return follows;
}

static void drop_section(struct present_programmes_reader *reader) {
  reader->in_section = 0;
  reader->section_size = 0;
}

static void read_payload(struct present_programmes_reader *reader, const uint8_t *payload,
  size_t size, int64_t now_ms) {
  if (!reader->in_section) return;
  collect(reader, payload, size, now_ms);
  if (!reader->section_size) reader->in_section = 0;
}

static void collect(struct present_programmes_reader *reader, const uint8_t *data, size_t size,
  int64_t now_ms) {
  size_t at = 0;
  while (at < size) {
    if (!reader->section_size && data[at] == STUFFING) return;
    const size_t missing = wanted_size(reader) - reader->section_size;
    const size_t step = missing < size - at ? missing : size - at;
    memcpy(reader->section + reader->section_size, data + at, step);
    reader->section_size += step;
    at += step;
    if (reader->section_size < SECTION_HEADER) return;
    const size_t whole = wanted_size(reader);
    if (whole > sizeof reader->section) {
      drop_section(reader);
      return;
    }
    if (reader->section_size < whole) continue;
    read_section(reader->section, whole, now_ms);
    reader->section_size = 0;
  }
}

static size_t wanted_size(const struct present_programmes_reader *reader) {
  return reader->section_size < SECTION_HEADER ? SECTION_HEADER : section_length(reader->section);
}

static size_t section_length(const uint8_t *section) {
  return SECTION_HEADER + (read_u16(section + 1) & 0x0fffu);
}

static void read_section(const uint8_t *section, size_t size, int64_t now_ms) {
  if (!names_running_programme(section, size) || mpeg_crc32(section, size)) return;
  note_running(read_u16(section + 3), read_u16(section + FIRST_EVENT_AT), now_ms);
}

static int names_running_programme(const uint8_t *section, size_t size) {
  if (section[0] != PRESENT_FOLLOWING_TABLE) return 0;
  if (size < FIRST_EVENT_AT + EVENT_HEADER + CRC_SIZE) return 0;
  const int in_force = section[5] & 1;
  const int status = section[FIRST_EVENT_AT + 10] >> 5;
  return in_force && section[6] == PRESENT_SECTION && status == STATUS_RUNNING;
}

static void note_running(uint16_t service_id, uint16_t event_id, int64_t now_ms) {
  pthread_mutex_lock(&programmes_lock);
  struct running_programme *programme = find_programme(service_id, event_id);
  if (!programme) programme = oldest_programme();
  *programme = (struct running_programme){
    .seen_ms = now_ms, .service_id = service_id, .event_id = event_id, .used = 1,
  };
  pthread_mutex_unlock(&programmes_lock);
}

static struct running_programme *find_programme(uint16_t service_id, uint16_t event_id) {
  for (int i = 0; i < PROGRAMME_LIMIT; i++) {
    struct running_programme *programme = &programmes[i];
    if (!programme->used) return NULL;
    if (programme->service_id == service_id && programme->event_id == event_id) return programme;
  }
  return NULL;
}

static struct running_programme *oldest_programme(void) {
  struct running_programme *oldest = &programmes[0];
  for (int i = 0; i < PROGRAMME_LIMIT; i++) {
    if (!programmes[i].used) return &programmes[i];
    if (programmes[i].seen_ms < oldest->seen_ms) oldest = &programmes[i];
  }
  return oldest;
}

static uint16_t read_u16(const uint8_t *bytes) {
  return (uint16_t)(bytes[0] << 8 | bytes[1]);
}

static uint32_t mpeg_crc32(const uint8_t *data, size_t size) {
  uint32_t crc = 0xffffffffU;
  for (size_t i = 0; i < size; i++) {
    crc ^= (uint32_t)data[i] << 24;
    for (int bit = 0; bit < 8; bit++) crc = crc & 0x80000000U ? (crc << 1) ^ 0x04c11db7U : crc << 1;
  }
  return crc;
}
