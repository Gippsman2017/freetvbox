#ifndef FREETVBOX_MEDIA_HOME_SERVERS_H
#define FREETVBOX_MEDIA_HOME_SERVERS_H

#include <stdio.h>

int home_servers_write(int channel, FILE *out);
int home_server_browse(int channel, const char *control, const char *object, int one_item,
  FILE *out);

#endif
