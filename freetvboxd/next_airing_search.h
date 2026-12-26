#ifndef FREETVBOX_NEXT_AIRING_SEARCH_H
#define FREETVBOX_NEXT_AIRING_SEARCH_H

#include <stddef.h>
#include <stdint.h>

void next_airing_search(const char *recording_uuid);
int next_airing_search_take(char *recording_uuid, size_t size, int64_t *start);
int next_airing_search_record(const char *recording_uuid);

#endif
