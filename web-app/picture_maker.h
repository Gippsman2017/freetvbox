#ifndef FREETVBOX_WEB_PICTURE_MAKER_H
#define FREETVBOX_WEB_PICTURE_MAKER_H

#define PICTURE_MAKER_FLAG "--make-pictures"

int picture_maker_main(const char *recording, const char *output, int duration_seconds,
  int from_seconds);

#endif
