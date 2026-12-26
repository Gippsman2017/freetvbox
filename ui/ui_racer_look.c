#include <math.h>
#include <stddef.h>
#include "ui_racer_look.h"

const struct racer_hill racer_hills[RACER_HILL_COUNT] = {
  {0, 160, 60, 0}, {140, 120, 95, 1}, {240, 200, 45, 0}, {430, 150, 75, 1}, {560, 110, 40, 2},
  {660, 220, 70, 0}, {870, 130, 105, 1}, {990, 180, 55, 0}, {1160, 120, 85, 2}, {1270, 200, 60, 1},
};
const float racer_stars[RACER_STAR_COUNT][2] = {
  {120, 40}, {260, 110}, {470, 30}, {610, 90}, {780, 50}, {930, 120}, {1150, 60},
};
const struct racer_shard racer_shards[RACER_SHARD_COUNT] = {
  {-190, -120, 34, 0x5ce1c6}, {170, -150, 28, 0xf28c28},
  {-90, -210, 22, 0xf5c542}, {240, -60, 24, 0x5ce1c6},
  {-260, -40, 20, 0xf28c28}, {60, -240, 18, 0x5ce1c6},
};
const struct racer_land_look racer_land_looks[RACER_LANDS] = {
  {0x0f151b, 0x121920, 0x1c2630, 0x26323e, 0x224b71, 0xc9a75a, 0xd8dee4, 0xd8dee4},
  {0x5e4a30, 0x6a5436, 0xa8572a, 0xc06a32, 0xd98a3a, 0x7d6340, 0x3f8f4a, 0x4fa65a},
  {0x112a1b, 0x15321f, 0x1f4a2c, 0x285c36, 0x2f6d3f, 0x15321f, 0x5a3a22, 0x2f7a3e},
  {0x1e2630, 0x232c37, 0x3b4756, 0x465466, 0x55657a, 0x1e2630, 0x3b4756, 0x4b596b},
  {0xaeb8c2, 0xbcc5ce, 0xd6dde4, 0xe6ebf0, 0xc3d0dc, 0xaeb8c2, 0x2f6a4a, 0xf2f5f7},
};
const uint32_t racer_skies[RACER_LIGHTS] = {0x141c24, 0x3a2140, 0x05080c, 0x103a3c};
const uint32_t racer_tints[RACER_LIGHTS] = {0x141c24, 0x2a1530, 0x04060a, 0x0d3436};
const uint8_t racer_tint_shares[RACER_LIGHTS] = {0, 90, 170, 80};
const char *const racer_land_names[RACER_LANDS] = {"Coast", "Desert", "Forest", "City", "Snow"};

static int gear_index(int gear);

static const struct racer_flame_shape ignite_shapes[RACER_FLAME_IGNITE_FRAMES] = {
  {0.25f, 0.7f}, {0.5f, 1.0f}, {0.9f, 1.15f},
};
static const struct racer_flame_shape burn_shapes[RACER_FLAME_BURN_FRAMES] = {
  {1.0f, 1.0f}, {0.88f, 1.05f}, {1.08f, 0.95f}, {0.94f, 1.0f},
};
static const struct racer_flame_shape cut_shapes[RACER_FLAME_CUT_FRAMES] = {
  {0.6f, 0.9f}, {0.4f, 0.75f}, {0.25f, 0.6f},
};

const struct racer_flame_shape *racer_flame_shape(struct racer_flame flame) {
  if (flame.phase == RACER_FLAME_IGNITE) return &ignite_shapes[flame.frame];
  if (flame.phase == RACER_FLAME_BURN) return &burn_shapes[flame.frame];
  if (flame.phase == RACER_FLAME_CUT) return &cut_shapes[flame.frame];
  return NULL;
}

struct racer_plain_shadow racer_plain_shadow_at(float width, float lift, float drift) {
  const float wide = width * (1.04f - 0.4f * lift);
  const float tall = width * (0.13f - 0.04f * lift);
  return (struct racer_plain_shadow){drift * width * (0.025f + 0.035f * lift) - wide / 2,
    -width * 0.07f, wide, tall};
}

float racer_plain_prop_width(int land) {
  static const float widths[RACER_LANDS] = {0.14f, 0.3f, 0.5f, 0.62f, 0.5f};
  return widths[land];
}

float racer_shard_lift(float mock_height) {
  return fmaxf(0.0f, fminf(1.0f, mock_height / RACER_SHARD_HIGHEST));
}

float racer_shadow_drift(float sky_shift, float period) {
  const float body = RACER_BODY_X - RACER_MOCK_WIDTH / 2 + sky_shift;
  return -sinf(6.2831853f * body / period);
}

const struct racer_gate_spot *racer_gate_spot(int gear) {
  static const struct racer_gate_spot spots[RACER_GEARS] = {{0.258f, 0.412f}, {0.258f, 0.598f},
    {0.497f, 0.412f}, {0.497f, 0.598f}, {0.738f, 0.412f}};
  return &spots[gear_index(gear)];
}

const struct racer_gate_spot *racer_gate_number(int gear) {
  static const struct racer_gate_spot numbers[RACER_GEARS] = {{0.258f, 0.199f}, {0.258f, 0.8f},
    {0.497f, 0.199f}, {0.497f, 0.8f}, {0.738f, 0.199f}};
  return &numbers[gear_index(gear)];
}

const float *racer_gate_slot(int slot) {
  static const float slots[RACER_SLOTS][4] = {{0.196f, 0.311f, 0.125f, 0.391f},
    {0.434f, 0.311f, 0.125f, 0.391f}, {0.675f, 0.311f, 0.125f, 0.258f},
    {0.21f, 0.45f, 0.59f, 0.119f}};
  return slots[slot];
}

static int gear_index(int gear) {
  return (gear < 1 ? 1 : gear > RACER_GEARS ? RACER_GEARS : gear) - 1;
}

float racer_cap_left(void) {
  return RACER_GATE_X + RACER_GATE_WIDTH + RACER_GATE_GAP;
}

float racer_rate_left(void) {
  return racer_cap_left() + RACER_GEAR_CURRENT + RACER_RATE_GAP;
}

const char *racer_rate_text(int gear) {
  return gear == RACER_GEARS ? "\xc3\x97" "2" : gear == RACER_GEARS - 1 ? "\xc3\x97" "1.5" : NULL;
}

int racer_shield_frame(int clock_ms) {
  return clock_ms / RACER_SHIELD_STEP_MS % RACER_SHIELD_FRAMES;
}
