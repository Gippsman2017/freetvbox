#ifndef FREETVBOX_WEB_SATIP_SETUP_H
#define FREETVBOX_WEB_SATIP_SETUP_H

#include "upstream.h"

void satip_setup_start(const struct upstream *tvheadend, const char *tvheadend_restart,
  const char *setup_markers);

#endif
