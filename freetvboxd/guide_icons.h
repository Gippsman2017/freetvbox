#ifndef FREETVBOX_GUIDE_ICONS_H
#define FREETVBOX_GUIDE_ICONS_H

#include "tvh.h"

void guide_icons_update(const struct tvh_guide_channel *channels, int count);
void guide_icons_load_list(void);
void guide_icons_apply(void);

#endif
