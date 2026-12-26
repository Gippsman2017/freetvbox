#ifndef FREETVBOX_WEB_RECORDINGS_API_H
#define FREETVBOX_WEB_RECORDINGS_API_H

#include "api.h"
#include "api_answer.h"

void recordings_api_configure(const struct api_config *config);
int recordings_api_list(struct api_answer *answer, int deleted);
int recordings_api_protect(struct api_answer *answer, const char *uuid, const char *body_text);
int recordings_api_move_to_deleted(struct api_answer *answer, const char *uuid);
int recordings_api_delete_now(struct api_answer *answer, const char *uuid);
int recordings_api_restore(struct api_answer *answer, const char *uuid);

#endif
