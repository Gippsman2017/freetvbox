#ifndef FREETVBOX_MEDIA_FILES_H
#define FREETVBOX_MEDIA_FILES_H

#include <stddef.h>
#include <stdint.h>

#define MEDIA_PATH_LIMIT 2048
#define MEDIA_NAME_LIMIT 768
#define MEDIA_SHOWN_NAME_LIMIT (MEDIA_NAME_LIMIT * 3)
#define MEDIA_LIST_LIMIT 5000
#define MEDIA_GAMES_FOLDER "Games"

enum media_kind {
  MEDIA_FOLDER,
  MEDIA_VIDEO,
  MEDIA_MUSIC,
  MEDIA_PHOTO,
  MEDIA_OTHER,
};

enum media_order {
  MEDIA_BY_NAME,
  MEDIA_BY_NEWEST,
  MEDIA_BY_SIZE,
};

enum media_answer {
  MEDIA_OK,
  MEDIA_NOT_FOUND,
  MEDIA_GONE,
  MEDIA_UNREADABLE,
  MEDIA_NO_MEMORY,
  MEDIA_LOCKED,
};

struct media_entry {
  char *name;
  char *title;
  char *artist;
  char *album;
  int children;
  int seconds;
  enum media_kind kind;
  int64_t bytes;
  int64_t modified;
};

struct media_listing {
  struct media_entry *entries;
  int count;
  int more;
  int has_games;
  int names_are_paths;
};

enum media_kind media_kind_of(const char *name);
enum media_answer media_files_list(const char *mount, const char *folder, enum media_order order,
  struct media_listing *listing);
void media_listing_sort(struct media_listing *listing, enum media_order order);
void media_listing_free(struct media_listing *listing);
enum media_answer media_files_open(const char *mount, const char *path, int *file,
  int64_t *bytes);
int media_name_compare(const char *one, const char *other);
void media_shown_name(const char *name, char *out, size_t size);
int media_path_allowed(const char *path);

#endif
