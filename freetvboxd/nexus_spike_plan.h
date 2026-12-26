#ifndef FREETVBOX_NEXUS_SPIKE_PLAN_H
#define FREETVBOX_NEXUS_SPIKE_PLAN_H

#include <stddef.h>
#include <stdint.h>

#define SPIKE_TONE_RATE 48000
#define SPIKE_TONE_HZ 440
#define SPIKE_TONE_CHANNELS 2
#define SPIKE_TONE_BITS 16
#define SPIKE_TONE_FRAMES SPIKE_TONE_RATE
#define SPIKE_SOURCE_WIDTH 256
#define SPIKE_SOURCE_HEIGHT 240

struct spike_state {
  int recordings_now;
  int player_busy;
  int standing_by;
  int layer_hidden;
};

struct spike_rect {
  int x;
  int y;
  int width;
  int height;
  int factor;
};

const char *spike_refusal(const struct spike_state *state);
const char *spike_over_tv_refusal(const struct spike_state *state);
void spike_fill_tone(int16_t *samples, int frames);
struct spike_rect spike_scaled_rect(int screen_width, int screen_height);
uint32_t spike_pattern_pixel(int x, int y, int frame);

#endif
