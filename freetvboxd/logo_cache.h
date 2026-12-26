#ifndef FREETVBOX_LOGO_CACHE_H
#define FREETVBOX_LOGO_CACHE_H

#include <stddef.h>
#include "freeview.h"

void logo_cache_path(const char *directory, const char *kind, const char *url, char *out,
  size_t size);
int logo_cache_remove_unlisted(const char *directory, const struct freeview_channel *channels,
  int count);

#endif
