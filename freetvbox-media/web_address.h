#ifndef FREETVBOX_MEDIA_WEB_ADDRESS_H
#define FREETVBOX_MEDIA_WEB_ADDRESS_H

#include <stddef.h>

int web_address_usable(char *address);
int web_address_host(const char *address, char *out, size_t size);
int web_address_join(const char *base, const char *next, char *out, size_t size);

#endif
