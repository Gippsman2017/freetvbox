#ifndef FREETVBOX_TVH_NODE_H
#define FREETVBOX_TVH_NODE_H

#include "cjson/cJSON.h"

int tvh_post_node(const char *path, const char *field, const cJSON *node);

#endif
