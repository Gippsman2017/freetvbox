#ifndef FREETVBOX_MEDIA_HOME_H
#define FREETVBOX_MEDIA_HOME_H

#include "media_places.h"

#define MEDIA_HOME_ID "dlna-"
#define MEDIA_HOME_LIMIT 12

void media_home_use(const char *path);
void media_home_leave_out(const char *host);
void media_home_search(void);
int media_home_searching(void);
int media_home_places(struct media_place *out, int limit);
int media_home_present(const char *id);
int media_home_forget(const char *id);
enum media_answer media_home_list(const char *id, const char *object, enum media_order order,
  struct media_listing *listing);
enum media_answer media_home_find(const char *id, const char *object,
  struct media_source *source);
int media_home_take_servers(const char *text);
enum media_answer media_home_read_listing(const char *text, struct media_listing *listing);

#endif
