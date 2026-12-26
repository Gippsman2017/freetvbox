#ifndef FREETVBOX_SOUND_GROUPS_H
#define FREETVBOX_SOUND_GROUPS_H

#include <libavcodec/packet.h>

#define SOUND_GROUP_FRAMES 6

typedef int (*sound_groups_packet)(void *context, AVPacket *packet);

struct sound_groups {
  AVPacket *waiting;
  AVRational time_base;
  int sample_rate;
  int frames;
};

int sound_groups_open(struct sound_groups *groups, int sample_rate, AVRational time_base);
int sound_groups_take(struct sound_groups *groups, const AVPacket *packet,
  sound_groups_packet deliver, void *context);
int sound_groups_finish(struct sound_groups *groups, sound_groups_packet deliver, void *context);
void sound_groups_close(struct sound_groups *groups);

#endif
