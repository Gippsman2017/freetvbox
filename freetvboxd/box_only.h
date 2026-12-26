#ifndef FREETVBOX_BOX_ONLY_H
#define FREETVBOX_BOX_ONLY_H

#include <netinet/in.h>

int box_only_path(const char *path);
int box_only_client(int client);
int box_only_peer(const struct sockaddr_in *peer, const struct sockaddr_in *own);

#endif
