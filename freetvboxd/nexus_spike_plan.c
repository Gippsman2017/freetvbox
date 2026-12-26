#include <math.h>
#include "nexus_spike_plan.h"

#define TONE_AMPLITUDE 6000.0
#define FADE_FRAMES (SPIKE_TONE_RATE / 100)
#define CHECKER_SIZE 16
#define BORDER 2
#define BAR_WIDTH 8

static double fade_gain(int frame, int frames);

const char *spike_over_tv_refusal(const struct spike_state *state) {
  if (state->standing_by) return "standing_by";
  if (!state->player_busy) return "no_tv_or_recording_playing";
  return 0;
}

const char *spike_refusal(const struct spike_state *state) {
  if (state->recordings_now > 0) return "recording_in_progress";
  if (state->player_busy) return "tv_or_recording_playing";
  if (state->standing_by) return "standing_by";
  if (state->layer_hidden) return "graphics_layer_hidden";
  return 0;
}

void spike_fill_tone(int16_t *samples, int frames) {
  const double step = 2.0 * M_PI * SPIKE_TONE_HZ / SPIKE_TONE_RATE;
  for (int frame = 0; frame < frames; frame++) {
    const double value = sin(step * frame) * TONE_AMPLITUDE * fade_gain(frame, frames);
    const int16_t sample = (int16_t)lround(value);
    samples[frame * SPIKE_TONE_CHANNELS] = sample;
    samples[frame * SPIKE_TONE_CHANNELS + 1] = sample;
  }
}

struct spike_rect spike_scaled_rect(int screen_width, int screen_height) {
  const int across = screen_width / SPIKE_SOURCE_WIDTH;
  const int down = screen_height / SPIKE_SOURCE_HEIGHT;
  const int factor = across < down ? across : down;
  if (factor < 1) return (struct spike_rect){0, 0, 0, 0, 0};
  const int width = SPIKE_SOURCE_WIDTH * factor;
  const int height = SPIKE_SOURCE_HEIGHT * factor;
  const int left = (screen_width - width) / 2;
  const int top = (screen_height - height) / 2;
  return (struct spike_rect){left, top, width, height, factor};
}

uint32_t spike_pattern_pixel(int x, int y, int frame) {
  const int edge = x < BORDER || y < BORDER || x >= SPIKE_SOURCE_WIDTH - BORDER ||
    y >= SPIKE_SOURCE_HEIGHT - BORDER;
  if (edge) return 0xffffffffU;
  const int bar_x = (frame * 4) % SPIKE_SOURCE_WIDTH;
  if (x >= bar_x && x < bar_x + BAR_WIDTH) return 0xfff5c542U;
  if (x == y) return 0xffff5a5fU;
  const int light = ((x / CHECKER_SIZE) + (y / CHECKER_SIZE)) % 2;
  return light ? 0xff5ce1c6U : 0xff141c24U;
}

static double fade_gain(int frame, int frames) {
  if (frame < FADE_FRAMES) return (double)frame / FADE_FRAMES;
  if (frames - frame < FADE_FRAMES) return (double)(frames - frame) / FADE_FRAMES;
  return 1.0;
}
