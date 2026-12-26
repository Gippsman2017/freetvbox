#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include "playback_tempo.h"

#define SETTOP_STC_CHANNEL 0xfc
#define SETTOP_AUDIO_DECODER 0x104
#define SETTOP_PASSTHROUGH_DECODER 0x108

_Static_assert(sizeof(struct playback_sound) == 12, "the vendor audio trick state is 12 bytes");

extern char gSettopParams[];
int NEXUS_StcChannel_SetRate(void *channel, unsigned increment, unsigned prescale);
int NEXUS_AudioDecoder_SetTrickState(void *decoder, const struct playback_sound *state);
void NEXUS_AudioDecoder_GetTrickState(void *decoder, struct playback_sound *state);

static volatile int tempo_now = PLAYBACK_TEMPO_NORMAL;

static void *settop_handle(int offset);

#if PLAYBACK_TEMPO_SWITCHED_ON
int NEXUS_StcChannel_SetRate(void *channel, unsigned increment, unsigned prescale) {
  static int (*real_set)(void *, unsigned, unsigned);
  if (!real_set) {
    *(void **)&real_set = dlsym(RTLD_NEXT, "NEXUS_StcChannel_SetRate");
    if (!real_set) return -1;
  }
  const int main_clock = channel == settop_handle(SETTOP_STC_CHANNEL);
  const struct playback_clock asked = {increment, prescale};
  const struct playback_clock used = main_clock ? playback_tempo_clock(tempo_now, asked) : asked;
  return real_set(channel, used.increment, used.prescale);
}

int NEXUS_AudioDecoder_SetTrickState(void *decoder, const struct playback_sound *state) {
  static int (*real_set)(void *, const struct playback_sound *);
  if (!real_set) {
    *(void **)&real_set = dlsym(RTLD_NEXT, "NEXUS_AudioDecoder_SetTrickState");
    if (!real_set) return -1;
  }
  if (decoder == settop_handle(SETTOP_PASSTHROUGH_DECODER)) {
    const struct playback_sound normal = playback_tempo_sound(PLAYBACK_TEMPO_NORMAL, state);
    return real_set(decoder, &normal);
  }
  if (decoder != settop_handle(SETTOP_AUDIO_DECODER)) return real_set(decoder, state);
  const struct playback_sound used = playback_tempo_sound(tempo_now, state);
  struct playback_sound now = {0};
  NEXUS_AudioDecoder_GetTrickState(decoder, &now);
  if (!playback_tempo_restarts_sound(&now, &used)) return real_set(decoder, &used);
  struct playback_sound stopped = now;
  stopped.stopped = 1;
  const int stop_rc = real_set(decoder, &stopped);
  const int start_rc = real_set(decoder, &used);
  printf("FREETVBOXD TEMPO SOUND FROM=%u TO=%u STOP_RC=%d START_RC=%d\n", now.rate, used.rate,
    stop_rc, start_rc);
  return start_rc;
}
#endif

int playback_tempo(void) {
  return tempo_now;
}

void playback_tempo_use(int percent) {
  if (playback_tempo_known(percent)) tempo_now = percent;
}

unsigned playback_tempo_sound_rate(void) {
  void *decoder = settop_handle(SETTOP_AUDIO_DECODER);
  if (!decoder) return 0;
  struct playback_sound sound = {0};
  NEXUS_AudioDecoder_GetTrickState(decoder, &sound);
  return sound.rate;
}

static void *settop_handle(int offset) {
  void *handle;
  memcpy(&handle, gSettopParams + offset, sizeof handle);
  return handle;
}
