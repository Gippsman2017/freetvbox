#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "temperature_history.h"

#define HISTORY_MAGIC 0x504d4554U
#define HISTORY_VERSION 1U
#define SECONDS_PER_HOUR 3600
#define SECONDS_PER_DAY 86400
#define TREND_MINIMUM_EARLIER_SECONDS (3 * SECONDS_PER_DAY)
#define TREND_WORTH_SHOWING 3

struct history_header {
  uint32_t magic;
  uint32_t version;
  uint32_t capacity;
  uint32_t next;
  uint32_t count;
};

static int read_header(int fd, struct history_header *header);
static int header_valid(const struct history_header *header);
static int write_exact_at(int fd, const void *data, size_t size, off_t offset);
static int read_exact_at(int fd, void *data, size_t size, off_t offset);
static off_t sample_offset(uint32_t index);
static void widen(struct ui_temperature_range *range, int celsius);
static void add_to_hour(int *hourly, int celsius);
static int week_change(const struct temperature_sample *samples, int count, int64_t now);

int temperature_history_add(const char *path, struct temperature_sample sample) {
  const int fd = open(path, O_RDWR | O_CREAT, 0644);
  if (fd < 0) return 1;
  struct history_header header;
  if (read_header(fd, &header)) {
    header = (struct history_header){HISTORY_MAGIC, HISTORY_VERSION,
      TEMPERATURE_HISTORY_CAPACITY, 0, 0};
  }
  sample.unused = 0;
  int problem = write_exact_at(fd, &sample, sizeof sample, sample_offset(header.next));
  header.next = (header.next + 1) % header.capacity;
  if (header.count < header.capacity) header.count++;
  problem = problem || write_exact_at(fd, &header, sizeof header, 0);
  close(fd);
  return problem;
}

int temperature_history_read(const char *path, struct temperature_sample *samples, int limit) {
  const int fd = open(path, O_RDONLY);
  if (fd < 0) return 0;
  struct history_header header;
  if (read_header(fd, &header)) {
    close(fd);
    return 0;
  }
  const uint32_t first = (header.next + header.capacity - header.count) % header.capacity;
  int read_count = 0;
  for (uint32_t i = 0; i < header.count && read_count < limit; i++) {
    const uint32_t index = (first + i) % header.capacity;
    if (read_exact_at(fd, &samples[read_count], sizeof samples[0], sample_offset(index))) break;
    read_count++;
  }
  close(fd);
  return read_count;
}

void temperature_history_summarise(const struct temperature_sample *samples, int count,
  int64_t now, int64_t today_start, struct ui_temperature_history *history) {
  memset(history, 0, sizeof *history);
  const int64_t day_start = now - UI_TEMPERATURE_HOURS * SECONDS_PER_HOUR;
  const int64_t week_start = now - TEMPERATURE_HISTORY_DAYS * SECONDS_PER_DAY;
  for (int i = 0; i < count; i++) {
    const struct temperature_sample *sample = &samples[i];
    const int64_t time = sample->time;
    if (time < week_start || time > now || sample->celsius <= 0) continue;
    const int disk = sample->source == TEMPERATURE_DISK;
    if (time >= today_start) widen(disk ? &history->disk_today : &history->box_today, sample->celsius);
    if (time < day_start) continue;
    const int hour = (int)((time - day_start) / SECONDS_PER_HOUR);
    const int slot = hour < UI_TEMPERATURE_HOURS ? hour : UI_TEMPERATURE_HOURS - 1;
    add_to_hour(disk ? &history->disk_hourly[slot] : &history->box_hourly[slot], sample->celsius);
  }
  for (int i = 0; i < UI_TEMPERATURE_HOURS; i++) {
    if (history->disk_hourly[i] || history->box_hourly[i]) history->hours_with_data++;
  }
  history->disk_week_change = week_change(samples, count, now);
}

static int week_change(const struct temperature_sample *samples, int count, int64_t now) {
  const int64_t day_start = now - SECONDS_PER_DAY;
  const int64_t week_start = now - TEMPERATURE_HISTORY_DAYS * SECONDS_PER_DAY;
  double recent_sum = 0, earlier_sum = 0;
  int recent_count = 0, earlier_count = 0;
  int64_t earliest = now;
  for (int i = 0; i < count; i++) {
    const struct temperature_sample *sample = &samples[i];
    const int64_t time = sample->time;
    if (sample->source != TEMPERATURE_DISK || sample->celsius <= 0) continue;
    if (time < week_start || time > now) continue;
    if (time >= day_start) {
      recent_sum += sample->celsius;
      recent_count++;
      continue;
    }
    earlier_sum += sample->celsius;
    earlier_count++;
    if (time < earliest) earliest = time;
  }
  if (!recent_count || !earlier_count || day_start - earliest < TREND_MINIMUM_EARLIER_SECONDS) return 0;
  const double change = recent_sum / recent_count - earlier_sum / earlier_count;
  const int rounded = (int)(change < 0 ? change - 0.5 : change + 0.5);
  return rounded >= TREND_WORTH_SHOWING || rounded <= -TREND_WORTH_SHOWING ? rounded : 0;
}

static int read_header(int fd, struct history_header *header) {
  if (read_exact_at(fd, header, sizeof *header, 0)) return 1;
  return !header_valid(header);
}

static int header_valid(const struct history_header *header) {
  return header->magic == HISTORY_MAGIC && header->version == HISTORY_VERSION &&
    header->capacity == TEMPERATURE_HISTORY_CAPACITY && header->next < header->capacity &&
    header->count <= header->capacity;
}

static int write_exact_at(int fd, const void *data, size_t size, off_t offset) {
  return pwrite(fd, data, size, offset) != (ssize_t)size;
}

static int read_exact_at(int fd, void *data, size_t size, off_t offset) {
  return pread(fd, data, size, offset) != (ssize_t)size;
}

static off_t sample_offset(uint32_t index) {
  return (off_t)sizeof(struct history_header) + (off_t)index * (off_t)sizeof(struct temperature_sample);
}

static void widen(struct ui_temperature_range *range, int celsius) {
  if (!range->high || celsius > range->high) range->high = celsius;
  if (!range->low || celsius < range->low) range->low = celsius;
}

static void add_to_hour(int *hourly, int celsius) {
  if (celsius > *hourly) *hourly = celsius;
}
