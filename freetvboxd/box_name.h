#ifndef FREETVBOX_BOX_NAME_H
#define FREETVBOX_BOX_NAME_H

#include <stddef.h>

void box_name_use_file(const char *path);
void box_name_title(char *out, size_t size);
void box_name_network(char *out, size_t size);
int box_name_publish(void);

#endif
