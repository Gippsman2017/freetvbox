#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "usb_mounts.h"

#define MOUNTS_FILE "/proc/mounts"
#define DEVICES_FOLDER "/sys/class/block"
#define DATA_MOUNT "/tmp/sda1"
#define DEVICE_PREFIX "/dev/sd"
#define DEVICE_FOLDER_LENGTH 5
#define LINE_LIMIT 1024

struct mount_line {
  char device[USB_MOUNT_DEVICE_LIMIT];
  char path[USB_MOUNT_PATH_LIMIT];
};

static int next_disk_mount(FILE *mounts, struct mount_line *line);
static int parse_line(const char *text, struct mount_line *line);
static void find_data_disk(const struct usb_mount_sources *sources, char *out, size_t size);
static size_t disk_name_length(const char *device);
static int on_disk(const char *device, const char *disk);
static int device_present(const char *devices_folder, const char *device);
static int already_listed(const struct usb_mount *mounts, int count, const char *device);
static int real_folder(const char *path);
static int usb_block_device(const char *name, const char *data_disk);
static int has_partitions(const char *devices_folder, const char *disk);

struct usb_mount_sources usb_mounts_of_box(void) {
  return (struct usb_mount_sources){MOUNTS_FILE, DEVICES_FOLDER, DATA_MOUNT};
}

int usb_mounts_read(const struct usb_mount_sources *sources, struct usb_mount *out, int limit) {
  char data_disk[USB_MOUNT_DEVICE_LIMIT];
  find_data_disk(sources, data_disk, sizeof data_disk);
  if (!data_disk[0]) return 0;
  FILE *mounts = fopen(sources->mounts_file, "r");
  if (!mounts) return 0;
  int count = 0;
  struct mount_line line;
  while (count < limit && next_disk_mount(mounts, &line)) {
    if (on_disk(line.device, data_disk) || already_listed(out, count, line.device)) continue;
    if (!device_present(sources->devices_folder, line.device)) continue;
    snprintf(out[count].device, sizeof out[count].device, "%s", line.device);
    snprintf(out[count].path, sizeof out[count].path, "%s", line.path);
    count++;
  }
  fclose(mounts);
  return count;
}

int usb_mounts_unmounted(const struct usb_mount_sources *sources,
  char devices[][USB_MOUNT_DEVICE_LIMIT], int limit) {
  char data_disk[USB_MOUNT_DEVICE_LIMIT];
  find_data_disk(sources, data_disk, sizeof data_disk);
  if (!data_disk[0]) return 0;
  struct usb_mount mounts[USB_MOUNT_LIMIT];
  const int mounted = usb_mounts_read(sources, mounts, USB_MOUNT_LIMIT);
  DIR *folder = opendir(sources->devices_folder);
  if (!folder) return 0;
  int count = 0;
  const struct dirent *entry;
  while (count < limit && (entry = readdir(folder))) {
    const char *name = entry->d_name;
    if (!usb_block_device(name, data_disk) || already_listed(mounts, mounted, name)) continue;
    const int whole_disk = disk_name_length(name) == strlen(name);
    if (whole_disk && has_partitions(sources->devices_folder, name)) continue;
    snprintf(devices[count++], USB_MOUNT_DEVICE_LIMIT, "%s", name);
  }
  closedir(folder);
  return count;
}

int usb_mounts_folders(const struct usb_mount_sources *sources, const char *name,
  char folders[][USB_MOUNT_PATH_LIMIT], int limit) {
  struct usb_mount mounts[USB_MOUNT_LIMIT];
  const int mounted = usb_mounts_read(sources, mounts, USB_MOUNT_LIMIT);
  int count = 0;
  for (int i = 0; i < mounted && count < limit; i++) {
    char path[USB_MOUNT_PATH_LIMIT];
    const int length = snprintf(path, sizeof path, "%s/%s", mounts[i].path, name);
    if (length >= (int)sizeof path || !real_folder(path)) continue;
    memcpy(folders[count++], path, sizeof path);
  }
  return count;
}

static int next_disk_mount(FILE *mounts, struct mount_line *line) {
  char text[LINE_LIMIT];
  while (fgets(text, sizeof text, mounts)) {
    if (!parse_line(text, line)) return 1;
  }
  return 0;
}

static int parse_line(const char *text, struct mount_line *line) {
  char device[USB_MOUNT_DEVICE_LIMIT];
  if (sscanf(text, "%31s %255s", device, line->path) != 2) return 1;
  if (strncmp(device, DEVICE_PREFIX, strlen(DEVICE_PREFIX)) || strchr(line->path, '\\')) return 1;
  snprintf(line->device, sizeof line->device, "%s", device + DEVICE_FOLDER_LENGTH);
  return 0;
}

static void find_data_disk(const struct usb_mount_sources *sources, char *out, size_t size) {
  out[0] = 0;
  FILE *mounts = fopen(sources->mounts_file, "r");
  if (!mounts) return;
  struct mount_line line;
  while (next_disk_mount(mounts, &line)) {
    if (strcmp(line.path, sources->data_mount)) continue;
    snprintf(out, size, "%.*s", (int)disk_name_length(line.device), line.device);
    break;
  }
  fclose(mounts);
}

static size_t disk_name_length(const char *device) {
  size_t length = strlen(device);
  while (length && isdigit((unsigned char)device[length - 1])) length--;
  return length;
}

static int on_disk(const char *device, const char *disk) {
  return disk_name_length(device) == strlen(disk) && !strncmp(device, disk, strlen(disk));
}

static int device_present(const char *devices_folder, const char *device) {
  char path[USB_MOUNT_PATH_LIMIT + USB_MOUNT_DEVICE_LIMIT];
  snprintf(path, sizeof path, "%s/%s", devices_folder, device);
  return access(path, F_OK) == 0;
}

static int already_listed(const struct usb_mount *mounts, int count, const char *device) {
  for (int i = 0; i < count; i++) if (!strcmp(mounts[i].device, device)) return 1;
  return 0;
}

static int real_folder(const char *path) {
  const int folder = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (folder < 0) return 0;
  close(folder);
  return 1;
}

static int usb_block_device(const char *name, const char *data_disk) {
  return !strncmp(name, "sd", 2) && strlen(name) < USB_MOUNT_DEVICE_LIMIT &&
    !on_disk(name, data_disk);
}

static int has_partitions(const char *devices_folder, const char *disk) {
  for (char number = '1'; number <= '9'; number++) {
    char partition[USB_MOUNT_DEVICE_LIMIT + 1];
    snprintf(partition, sizeof partition, "%s%c", disk, number);
    if (device_present(devices_folder, partition)) return 1;
  }
  return 0;
}
