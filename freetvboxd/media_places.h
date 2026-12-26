#ifndef FREETVBOX_MEDIA_PLACES_H
#define FREETVBOX_MEDIA_PLACES_H

#include "media_files.h"
#include "usb_mounts.h"

#define MEDIA_PLACE_ID 48
#define MEDIA_PLACE_LIMIT 16
#define MEDIA_MAKER_TEXT 24
#define MEDIA_PLACE_NAME 128
#define MEDIA_ADDRESS_LIMIT 1024
#define MEDIA_HOST_LIMIT 64
#define MEDIA_FORMAT_TEXT 12

enum media_place_kind {
  MEDIA_PLACE_USB,
  MEDIA_PLACE_HOME,
};

struct media_place {
  char id[MEDIA_PLACE_ID];
  enum media_place_kind kind;
  char maker[MEDIA_MAKER_TEXT];
  char name[MEDIA_PLACE_NAME];
  char format[MEDIA_FORMAT_TEXT];
  int64_t bytes;
  int readable;
  int opened_before;
};

struct media_source {
  int file;
  char address[MEDIA_ADDRESS_LIMIT];
  char host[MEDIA_HOST_LIMIT];
  char name[MEDIA_NAME_LIMIT];
  char subtitles[MEDIA_ADDRESS_LIMIT];
  int64_t bytes;
};

struct media_place_sources {
  struct usb_mount_sources usb;
  const char *device_files;
};

struct media_place_sources media_places_of_box(void);
int media_places_read(const struct media_place_sources *sources, struct media_place *out,
  int limit);
enum media_answer media_place_list(const struct media_place_sources *sources, const char *id,
  const char *folder, enum media_order order, struct media_listing *listing);
enum media_answer media_place_open(const struct media_place_sources *sources, const char *id,
  const char *path, struct media_source *source);
void media_source_close(struct media_source *source);
int media_place_is_home(const char *id);
int media_place_is_exfat(const struct media_place_sources *sources, const char *device);
int media_place_present(const struct media_place_sources *sources, const char *id);

#endif
