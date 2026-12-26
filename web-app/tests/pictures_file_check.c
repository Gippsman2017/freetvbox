#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "recording_pictures_file.h"

static struct pictures_slot slots[PICTURES_SLOT_LIMIT];

int main(int argc, char **argv) {
  struct pictures_header header;
  const int fd = argc > 1 ? open(argv[1], O_RDONLY) : -1;
  if (fd < 0 || pictures_file_read_header(fd, &header) ||
    pictures_file_read_slots(fd, &header, slots)) return printf("UNREADABLE\n") < 0 ? 2 : 1;
  static uint8_t bytes[PICTURES_PICTURE_LIMIT];
  int bad = 0;
  int widest_gap_ms = 0;
  int last_ms = 0;
  for (uint32_t i = 0; i < header.slots; i++) {
    if (slots[i].state != PICTURES_SLOT_READY) continue;
    bad += pictures_file_read_picture(fd, &slots[i], bytes);
    if (slots[i].time_ms - last_ms > widest_gap_ms) widest_gap_ms = slots[i].time_ms - last_ms;
    last_ms = slots[i].time_ms;
    if (argc < 3) continue;
    char path[256];
    snprintf(path, sizeof path, "%s-%04u-%d.jpg", argv[2], i, slots[i].time_ms);
    FILE *file = fopen(path, "w");
    if (!file) return 2;
    fwrite(bytes, 1, slots[i].length, file);
    fclose(file);
  }
  printf("READY=%d SLOTS=%u COMPLETE=%u BAD=%d WIDEST_GAP_MS=%d LAST_MS=%d BYTES=%u\n",
    pictures_file_ready_count(slots, (int)header.slots), header.slots, header.complete, bad,
    widest_gap_ms, last_ms, pictures_file_end(&header, slots));
  return bad != 0;
}
