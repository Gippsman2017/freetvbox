#ifndef FREETVBOX_FAVOURITES_H
#define FREETVBOX_FAVOURITES_H

#include "ui.h"

#define FAVOURITES_LIMIT 200

void favourites_load(const char *path);
int favourites_apply(struct ui_channel *channels, int count);
int favourites_set(const struct ui_channel *channel, int favourite);
int favourites_order(const int *numbers, int count);
void favourites_forget_streams(int (*gone)(const char *id));
int favourites_replace(const struct ui_channel *chosen, int count);
int favourites_sort_by_number(void);
int favourites_keep_filter(int filter_on, int shown);

#endif
