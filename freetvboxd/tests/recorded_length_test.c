#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "recorded_length.h"

#define PACKET_SIZE 188
#define PCR_PID 0x200

static int failures;

static void check(int condition, const char *what) {
  if (condition) return;
  printf("FAIL %s\n", what);
  failures++;
}

static void write_packet(unsigned char *packet, int pid, int with_pcr, uint64_t ticks) {
  memset(packet, 0xff, PACKET_SIZE);
  packet[0] = 0x47;
  packet[1] = (unsigned char)((pid >> 8) & 0x1f);
  packet[2] = (unsigned char)(pid & 0xff);
  packet[3] = with_pcr ? 0x30 : 0x10;
  if (!with_pcr) return;
  packet[4] = 183;
  packet[5] = 0x10;
  packet[6] = (unsigned char)(ticks >> 25);
  packet[7] = (unsigned char)(ticks >> 17);
  packet[8] = (unsigned char)(ticks >> 9);
  packet[9] = (unsigned char)(ticks >> 1);
  packet[10] = (unsigned char)((ticks & 1) << 7);
}

static size_t make_stream(unsigned char *out, int packets, uint64_t start_seconds, int seconds,
  size_t junk_prefix) {
  memset(out, 0, junk_prefix);
  for (int i = 0; i < packets; i++) {
    const uint64_t at = start_seconds + (uint64_t)seconds * (uint64_t)i / (uint64_t)(packets - 1);
    const uint64_t ticks = (at * 90000ULL) % (1ULL << 33);
    write_packet(out + junk_prefix + (size_t)i * PACKET_SIZE, PCR_PID, 1, ticks);
  }
  return junk_prefix + (size_t)packets * PACKET_SIZE;
}

static void test_span_of_stream(void) {
  static unsigned char head[200 * PACKET_SIZE + 50];
  static unsigned char tail[200 * PACKET_SIZE + 50];
  const size_t head_size = make_stream(head, 200, 1000, 10, 50);
  const size_t tail_size = make_stream(tail, 200, 1000 + 530, 20, 17);
  check(recorded_length_from_ts(head, head_size, tail, tail_size) == 550, "span 550 seconds");
}

static void test_pcr_wrap(void) {
  static unsigned char head[10 * PACKET_SIZE];
  static unsigned char tail[10 * PACKET_SIZE];
  const uint64_t wrap_seconds = (1ULL << 33) / 90000ULL;
  const size_t head_size = make_stream(head, 10, wrap_seconds - 5, 4, 0);
  const size_t tail_size = make_stream(tail, 10, wrap_seconds + 295, 4, 0);
  check(recorded_length_from_ts(head, head_size, tail, tail_size) == 304, "span across wrap");
}

static void test_no_pcr(void) {
  unsigned char junk[4 * PACKET_SIZE];
  memset(junk, 1, sizeof junk);
  check(recorded_length_from_ts(junk, sizeof junk, junk, sizeof junk) == 0, "no pcr gives zero");
  check(recorded_length_from_ts(junk, 0, junk, 0) == 0, "empty gives zero");
}

static void test_choice(void) {
  check(recorded_length_choose(4492, 577) == 577, "stopped early uses real length");
  check(recorded_length_choose(4492, 4490) == 4490, "full recording uses real length");
  check(recorded_length_choose(4492, 4500) == 4492, "never longer than planned");
  check(recorded_length_choose(4492, 0) == 4492, "missing probe uses planned");
  check(recorded_length_choose(0, 300) == 300, "missing plan uses real length");
}

static void test_file(void) {
  char path[] = "/tmp/recorded_length_XXXXXX";
  const int fd = mkstemp(path);
  check(fd >= 0, "temp file");
  static unsigned char body[400 * PACKET_SIZE];
  const size_t size = make_stream(body, 400, 5000, 300, 0);
  check(write(fd, body, size) == (ssize_t)size, "write file");
  close(fd);
  check(recorded_length_of_file(path, 4492) == 300, "file stopped early");
  check(recorded_length_of_file(path, 200) == 200, "file longer than plan");
  uint64_t bytes = 0;
  uint64_t ticks = 0;
  check(!recorded_clock_before(path, UINT64_MAX, &bytes, &ticks) && bytes == size &&
    ticks == 5300 * 90000ULL, "the clock at the end of the file");
  check(!recorded_clock_before(path, size / 2, &bytes, &ticks) && bytes == size &&
    ticks == 5149 * 90000ULL, "the clock before a place in the file");
  unlink(path);
  check(recorded_length_of_file("/nonexistent/none.ts", 4492) == 4492, "missing file");
}

static void write_stream_file(const char *path, int seconds, int packets) {
  static unsigned char body[800 * PACKET_SIZE];
  const size_t size = make_stream(body, packets, 5000, seconds, 0);
  FILE *file = fopen(path, "w");
  check(file != NULL, "open stream file");
  if (!file) return;
  check(fwrite(body, 1, size, file) == size, "write stream file");
  fclose(file);
}

static int store_has_line_for(const char *store, const char *path, int seconds) {
  char line[512];
  char wanted[512];
  snprintf(wanted, sizeof wanted, " %d %s\n", seconds, path);
  FILE *file = fopen(store, "r");
  if (!file) return 0;
  int found = 0;
  while (!found && fgets(line, sizeof line, file)) found = strstr(line, wanted) != NULL;
  fclose(file);
  return found;
}

static void append_line(const char *path, const char *line) {
  FILE *file = fopen(path, "a");
  check(file != NULL, "open store to append");
  if (!file) return;
  fputs(line, file);
  fclose(file);
}

static void test_store_survives_restart(void) {
  char directory[] = "/tmp/recorded_store_XXXXXX";
  check(mkdtemp(directory) != NULL, "temp directory");
  char store[128];
  char recording[128];
  snprintf(store, sizeof store, "%s/recorded-lengths.txt", directory);
  snprintf(recording, sizeof recording, "%s/show.ts", directory);
  recorded_length_use_store(store);
  write_stream_file(recording, 300, 400);
  check(recorded_length_of_file(recording, 4492) == 300, "store first probe");
  check(store_has_line_for(store, recording, 300), "store keeps the probed length");
  write_stream_file(recording, 100, 400);
  recorded_length_use_store(store);
  check(recorded_length_of_file(recording, 4492) == 300, "restart reads length from store");
  recorded_length_use_store(NULL);
  check(recorded_length_of_file(recording, 4492) == 100, "no store probes the file again");
  recorded_length_use_store(store);
  write_stream_file(recording, 200, 500);
  check(recorded_length_of_file(recording, 4492) == 200, "new file size probes again");
  check(store_has_line_for(store, recording, 200), "store keeps the new length");
  unlink(recording);
  unlink(store);
  rmdir(directory);
  recorded_length_use_store(NULL);
}

static void test_store_shared_between_processes(void) {
  char directory[] = "/tmp/recorded_store_XXXXXX";
  check(mkdtemp(directory) != NULL, "temp directory");
  char store[128];
  char recording[128];
  snprintf(store, sizeof store, "%s/recorded-lengths.txt", directory);
  snprintf(recording, sizeof recording, "%s/other.ts", directory);
  recorded_length_use_store(store);
  write_stream_file(recording, 300, 400);
  char line[256];
  snprintf(line, sizeof line, "%d 42 %s\n", 400 * PACKET_SIZE, recording);
  append_line(store, line);
  check(recorded_length_of_file(recording, 4492) == 42, "length another process stored");
  unlink(recording);
  unlink(store);
  rmdir(directory);
  recorded_length_use_store(NULL);
}

static void test_store_ignores_damage(void) {
  char directory[] = "/tmp/recorded_store_XXXXXX";
  check(mkdtemp(directory) != NULL, "temp directory");
  char store[128];
  char recording[128];
  snprintf(store, sizeof store, "%s/recorded-lengths.txt", directory);
  snprintf(recording, sizeof recording, "%s/damaged.ts", directory);
  write_stream_file(recording, 300, 400);
  char cut_line[256];
  snprintf(cut_line, sizeof cut_line, "%d 7 %s", 400 * PACKET_SIZE, recording);
  append_line(store, "garbage\n12 x /a.ts\n-5 -5 /b.ts\n12 9 relative.ts\n");
  append_line(store, cut_line);
  recorded_length_use_store(store);
  check(recorded_length_of_file(recording, 4492) == 300, "damaged store probes the file");
  check(store_has_line_for(store, recording, 300), "damaged store rewritten");
  unlink(recording);
  unlink(store);
  rmdir(directory);
  recorded_length_use_store(NULL);
}

int main(void) {
  test_span_of_stream();
  test_pcr_wrap();
  test_no_pcr();
  test_choice();
  test_file();
  test_store_survives_restart();
  test_store_shared_between_processes();
  test_store_ignores_damage();
  if (failures) return 1;
  puts("recorded_length_test OK");
  return 0;
}
