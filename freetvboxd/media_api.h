#ifndef FREETVBOX_MEDIA_API_H
#define FREETVBOX_MEDIA_API_H

#include "cjson/cJSON.h"
#include "media_session.h"

#define MEDIA_API_PREFIX "/media/"
#define MEDIA_LIST_PAGE 200

struct media_target {
  char place[MEDIA_PLACE_ID];
  char path[MEDIA_PATH_LIMIT];
};

int media_target_read(const cJSON *request, struct media_target *target);
void media_path_encode(const char *path, char *out, size_t size);
int media_path_decode(const char *text, char *out, size_t size);
char *media_places_json(void);
char *media_list_json(const cJSON *request, int *status);
char *media_facts_json(const struct media_facts *facts, int64_t bytes);
char *media_now_json(void);
char *media_answer_json(enum media_answer answer, int *status);
int media_control(const cJSON *request);

#endif
