#ifndef FREETVBOX_WELCOME_VIDEO_H
#define FREETVBOX_WELCOME_VIDEO_H

#include <stddef.h>

#define WELCOME_VIDEO_TAG "welcome-video-2"
#define WELCOME_VIDEO_CHROOT_DIRECTORY "/var/lib/freetvbox-welcome"
#define WELCOME_VIDEO_CHROOT_PATH WELCOME_VIDEO_CHROOT_DIRECTORY "/welcome.ts"
#define WELCOME_VIDEO_FLAG "/tmp/sda1/freetvbox/welcome-play-once"

enum welcome_video_state {
  WELCOME_VIDEO_CHECKING,
  WELCOME_VIDEO_MISSING,
  WELCOME_VIDEO_READY,
};

void welcome_video_start(void);
enum welcome_video_state welcome_video_state(void);
const char *welcome_video_state_name(enum welcome_video_state state);
int welcome_video_first_start_pending(void);
int welcome_video_take_first_start(void);
void welcome_video_status_json(int page_showing, char *out, size_t size);

#endif
