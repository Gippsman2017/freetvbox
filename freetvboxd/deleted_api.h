#ifndef FREETVBOX_DELETED_API_H
#define FREETVBOX_DELETED_API_H

#define DELETED_API_PREFIX "/recordings/"
#define DELETED_API_UUID 33

enum deleted_api_action {
  DELETED_API_NONE,
  DELETED_API_LIST,
  DELETED_API_MOVE,
  DELETED_API_RESTORE,
  DELETED_API_DELETE_NOW,
};

enum deleted_api_action deleted_api_action_of(const char *method, const char *path,
  char uuid[DELETED_API_UUID]);
int deleted_api_run(enum deleted_api_action action, const char *uuid, int keep_deleted, char **json);

#endif
