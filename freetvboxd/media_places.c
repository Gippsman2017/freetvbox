#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "media_home.h"
#include "media_places.h"

#define DEVICE_FILES "/dev"
#define USB_ID "usb-"
#define SECTOR_BYTES 512
#define SMALL_PARTITION_BYTES (260LL * 1024 * 1024)
#define PATH_TEXT 384

static int find_mount(const struct media_place_sources *sources, const char *id,
  struct usb_mount *found);
static void describe(const struct media_place_sources *sources, const char *device,
  struct media_place *place);
static int beside_a_larger_part(const struct media_place_sources *sources, const char *device);
static size_t disk_length(const char *device);
static void read_text(const char *path, char *out, size_t size);
static void read_format(const struct media_place_sources *sources, const char *device, char *out,
  size_t size);

struct media_place_sources media_places_of_box(void) {
  return (struct media_place_sources){usb_mounts_of_box(), DEVICE_FILES};
}

int media_places_read(const struct media_place_sources *sources, struct media_place *out,
  int limit) {
  struct usb_mount mounts[USB_MOUNT_LIMIT];
  const int mounted = usb_mounts_read(&sources->usb, mounts, USB_MOUNT_LIMIT);
  int count = 0;
  for (int i = 0; i < mounted && count < limit; i++) {
    if (beside_a_larger_part(sources, mounts[i].device)) continue;
    describe(sources, mounts[i].device, &out[count]);
    out[count++].readable = 1;
  }
  char unmounted[USB_MOUNT_LIMIT][USB_MOUNT_DEVICE_LIMIT];
  const int waiting = usb_mounts_unmounted(&sources->usb, unmounted, USB_MOUNT_LIMIT);
  for (int i = 0; i < waiting && count < limit; i++) {
    if (beside_a_larger_part(sources, unmounted[i])) continue;
    describe(sources, unmounted[i], &out[count]);
    read_format(sources, unmounted[i], out[count].format, sizeof out[count].format);
    if (out[count].bytes > 0) count++;
  }
  return count + media_home_places(out + count, limit - count);
}

enum media_answer media_place_list(const struct media_place_sources *sources, const char *id,
  const char *folder, enum media_order order, struct media_listing *listing) {
  struct usb_mount mount;
  memset(listing, 0, sizeof *listing);
  if (media_place_is_home(id)) return media_home_list(id, folder, order, listing);
  if (find_mount(sources, id, &mount)) return MEDIA_GONE;
  return media_files_list(mount.path, folder, order, listing);
}

enum media_answer media_place_open(const struct media_place_sources *sources, const char *id,
  const char *path, struct media_source *source) {
  memset(source, 0, sizeof *source);
  source->file = -1;
  if (media_place_is_home(id)) return media_home_find(id, path, source);
  struct usb_mount mount;
  if (find_mount(sources, id, &mount)) return MEDIA_GONE;
  const char *slash = strrchr(path, '/');
  snprintf(source->name, sizeof source->name, "%s", slash ? slash + 1 : path);
  return media_files_open(mount.path, path, &source->file, &source->bytes);
}

void media_source_close(struct media_source *source) {
  if (source->file >= 0) close(source->file);
  source->file = -1;
}

int media_place_is_home(const char *id) {
  return !strncmp(id, MEDIA_HOME_ID, strlen(MEDIA_HOME_ID));
}

int media_place_present(const struct media_place_sources *sources, const char *id) {
  if (media_place_is_home(id)) return media_home_present(id);
  struct usb_mount mount;
  return !find_mount(sources, id, &mount);
}

int media_place_is_exfat(const struct media_place_sources *sources, const char *device) {
  char format[MEDIA_FORMAT_TEXT] = "";
  read_format(sources, device, format, sizeof format);
  return !strcmp(format, "exfat");
}

static int find_mount(const struct media_place_sources *sources, const char *id,
  struct usb_mount *found) {
  if (strncmp(id, USB_ID, strlen(USB_ID))) return -1;
  struct usb_mount mounts[USB_MOUNT_LIMIT];
  const int count = usb_mounts_read(&sources->usb, mounts, USB_MOUNT_LIMIT);
  for (int i = 0; i < count; i++) {
    if (strcmp(mounts[i].device, id + strlen(USB_ID))) continue;
    *found = mounts[i];
    return 0;
  }
  return -1;
}

static void describe(const struct media_place_sources *sources, const char *device,
  struct media_place *place) {
  memset(place, 0, sizeof *place);
  snprintf(place->id, sizeof place->id, USB_ID "%s", device);
  place->kind = MEDIA_PLACE_USB;
  char path[PATH_TEXT];
  char sectors[32];
  snprintf(path, sizeof path, "%s/%s/size", sources->usb.devices_folder, device);
  read_text(path, sectors, sizeof sectors);
  place->bytes = atoll(sectors) * SECTOR_BYTES;
  snprintf(path, sizeof path, "%s/%.*s/device/vendor", sources->usb.devices_folder,
    (int)disk_length(device), device);
  read_text(path, place->maker, sizeof place->maker);
}

static int beside_a_larger_part(const struct media_place_sources *sources, const char *device) {
  const size_t disk = disk_length(device);
  if (disk == strlen(device)) return 0;
  struct media_place own;
  describe(sources, device, &own);
  if (own.bytes > SMALL_PARTITION_BYTES) return 0;
  for (int number = 1; number <= 9; number++) {
    char other[USB_MOUNT_DEVICE_LIMIT + 4];
    snprintf(other, sizeof other, "%.*s%d", (int)disk, device, number);
    struct media_place place;
    describe(sources, other, &place);
    if (strcmp(other, device) && place.bytes > SMALL_PARTITION_BYTES) return 1;
  }
  return 0;
}

static size_t disk_length(const char *device) {
  size_t length = strlen(device);
  while (length && isdigit((unsigned char)device[length - 1])) length--;
  return length;
}

static void read_text(const char *path, char *out, size_t size) {
  out[0] = 0;
  FILE *file = fopen(path, "r");
  if (!file) return;
  if (!fgets(out, (int)size, file)) out[0] = 0;
  fclose(file);
  size_t length = strlen(out);
  while (length && isspace((unsigned char)out[length - 1])) out[--length] = 0;
}

static void read_format(const struct media_place_sources *sources, const char *device, char *out,
  size_t size) {
  char path[PATH_TEXT];
  unsigned char sector[SECTOR_BYTES] = {0};
  snprintf(path, sizeof path, "%s/%s", sources->device_files, device);
  const int file = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (file < 0) return;
  const ssize_t got = read(file, sector, sizeof sector);
  close(file);
  if (got != (ssize_t)sizeof sector) return;
  if (!memcmp(sector + 3, "EXFAT   ", 8)) snprintf(out, size, "exfat");
  else if (!memcmp(sector + 3, "NTFS    ", 8)) snprintf(out, size, "ntfs");
}
