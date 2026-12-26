#include "ui_snake_gems.h"

#include <math.h>
#include <string.h>
#include "ui_snake_look.h"

const uint32_t snake_gem_colours[SNAKE_GEM_COLOURS] = {0xf5c542, 0xe8414f, 0xa66cf0, 0xff8ec6,
  0x45c75a, 0xf4f4f2};
const char *const snake_gem_names[SNAKE_GEM_COLOURS] = {"gold", "ruby", "amethyst", "rose",
  "emerald", "diamond"};

#define SCATTER_FEWEST 4
#define SCATTER_EXTRA 3
#define SCATTER_WOBBLE 0.35f
#define SCATTER_SLOWEST 0.7f
#define SCATTER_FASTEST 1.4f
#define SCATTER_SMALLEST 0.55f
#define SCATTER_LARGEST 0.95f
#define SCATTER_SPIN_LEAST 0.8f
#define SCATTER_SPIN_MOST 2.6f
#define SCATTER_LIFE_SHORTEST 300.0f
#define SCATTER_LIFE_LONGEST 560.0f
#define FULL_TURN 6.2831853f

static int same_cell(struct snake_cell a, struct snake_cell b);
static int pick_gem(struct snake_gems *gems, const int *used, int avoid);
static int gem_rank(const int *used, int gem, int avoid);
static float between(uint32_t *random, float low, float high);

void snake_gems_start(struct snake_gems *gems, const struct snake_game *game) {
  memset(gems, 0, sizeof *gems);
  gems->food_gem = -1;
  snake_gems_follow(gems, game, 1);
}

void snake_gems_follow(struct snake_gems *gems, const struct snake_game *game, int food_eaten) {
  int used[SNAKE_GEM_COLOURS] = {0};
  int pellet_gems[SNAKE_BONUS_MOST];
  for (int i = 0; i < game->bonus_count; i++) {
    pellet_gems[i] = snake_gems_pellet(gems, game->bonus[i]);
    if (pellet_gems[i] >= 0) used[pellet_gems[i]]++;
  }
  const int food_moved = food_eaten || gems->food_gem < 0 || !same_cell(gems->food, game->food) ||
    gems->food_kind != game->food_kind;
  if (food_moved) gems->food_gem = pick_gem(gems, used, gems->food_gem);
  used[gems->food_gem]++;
  gems->food = game->food;
  gems->food_kind = game->food_kind;
  for (int i = 0; i < game->bonus_count; i++) {
    if (pellet_gems[i] < 0) used[pellet_gems[i] = pick_gem(gems, used, -1)]++;
    gems->pellets[i] = game->bonus[i];
    gems->pellet_gems[i] = pellet_gems[i];
  }
  gems->pellet_count = game->bonus_count;
}

int snake_gems_pellet(const struct snake_gems *gems, struct snake_cell cell) {
  for (int i = 0; i < gems->pellet_count; i++) {
    if (same_cell(gems->pellets[i], cell)) return gems->pellet_gems[i];
  }
  return -1;
}

void snake_gem_burst_start(struct snake_gem_burst *burst) {
  memset(burst, 0, sizeof *burst);
  burst->random = SNAKE_BURST_SEED ^ SNAKE_GEM_SALT;
}

void snake_gem_burst_launch(struct snake_gem_burst *burst, struct snake_gem_launch launch) {
  const int half = launch.width / 2;
  for (int shard = 0; shard < SNAKE_GEM_SHARDS; shard++) {
    struct snake_gem_piece *piece = &burst->pieces[burst->next_piece];
    burst->next_piece = (burst->next_piece + 1) % SNAKE_GEM_PIECES;
    const int column = shard % 2;
    const int row = shard / 2;
    const float corner = atan2f(row ? 1.0f : -1.0f, column ? 1.0f : -1.0f);
    const float heading = corner + between(&burst->random, -SNAKE_PIECE_TURN, SNAKE_PIECE_TURN);
    const float speed = SNAKE_PIECE_SPEED * launch.px *
      between(&burst->random, SNAKE_PIECE_SLOWEST, SNAKE_PIECE_FASTEST);
    const float spread = between(&burst->random, 1.0f - SNAKE_PIECE_SIZE_SPREAD,
      1.0f + SNAKE_PIECE_SIZE_SPREAD);
    *piece = (struct snake_gem_piece){(float)(launch.x + column * half),
      (float)(launch.y + row * half), cosf(heading) * speed, sinf(heading) * speed,
      (int)lroundf((float)(half - launch.inset) * spread), 0, 1, launch.gem, shard, 0.0f,
      SNAKE_PIECE_LIFE_MS};
  }
}

void snake_gem_burst_scatter(struct snake_gem_burst *burst, struct snake_gem_launch launch,
  uint32_t seed) {
  uint32_t random = seed ? seed : 1;
  const int count = SCATTER_FEWEST + (int)between(&random, 0.0f, SCATTER_EXTRA + 0.999f);
  const float start = between(&random, 0.0f, FULL_TURN);
  const float centre_x = (float)launch.x + (float)launch.width / 2;
  const float centre_y = (float)launch.y + (float)launch.width / 2;
  const float base = (float)(launch.width / 2 - launch.inset);
  for (int i = 0; i < count; i++) {
    struct snake_gem_piece *piece = &burst->pieces[burst->next_piece];
    burst->next_piece = (burst->next_piece + 1) % SNAKE_GEM_PIECES;
    const float heading = start + FULL_TURN * (float)i / (float)count +
      between(&random, -SCATTER_WOBBLE, SCATTER_WOBBLE);
    const float speed = SNAKE_PIECE_SPEED * launch.px *
      between(&random, SCATTER_SLOWEST, SCATTER_FASTEST);
    const int size = (int)lroundf(base * between(&random, SCATTER_SMALLEST, SCATTER_LARGEST));
    const float spin = between(&random, SCATTER_SPIN_LEAST, SCATTER_SPIN_MOST) *
      (between(&random, 0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
    const int life_ms = (int)lroundf(between(&random, SCATTER_LIFE_SHORTEST,
      SCATTER_LIFE_LONGEST));
    *piece = (struct snake_gem_piece){centre_x - (float)size / 2, centre_y - (float)size / 2,
      cosf(heading) * speed, sinf(heading) * speed, size, 0, 1, launch.gem,
      (i + (int)(seed % SNAKE_GEM_SHARDS)) % SNAKE_GEM_SHARDS, spin, life_ms};
  }
}

void snake_gem_burst_age(struct snake_gem_burst *burst, int elapsed_ms) {
  for (int i = 0; i < SNAKE_GEM_PIECES; i++) {
    struct snake_gem_piece *piece = &burst->pieces[i];
    if (!piece->live) continue;
    piece->age_ms += elapsed_ms;
    if (piece->age_ms >= piece->life_ms) piece->live = 0;
  }
}

struct snake_gem_pose snake_gem_piece_pose(const struct snake_gem_piece *piece) {
  const float t = piece->age_ms >= piece->life_ms
    ? 1.0f : (float)piece->age_ms / (float)piece->life_ms;
  const float travelled = (float)piece->life_ms / 1000.0f * (t - t * t / 2);
  const int size = (int)lroundf((float)piece->size * (1.0f - SNAKE_PIECE_SHRINK * t));
  const int inset = (piece->size - size) / 2;
  return (struct snake_gem_pose){(int)lroundf(piece->x + piece->across * travelled) + inset,
    (int)lroundf(piece->y + piece->down * travelled) + inset, size,
    snake_effect_shown(piece->age_ms, piece->life_ms),
    piece->spin * (float)piece->age_ms / 1000.0f};
}

float snake_effect_shown(int age_ms, int life_ms) {
  const int left_ms = life_ms - age_ms;
  if (left_ms <= 0) return 0.0f;
  return left_ms >= SNAKE_EFFECT_FADE_MS ? 1.0f : (float)left_ms / SNAKE_EFFECT_FADE_MS;
}

static int same_cell(struct snake_cell a, struct snake_cell b) {
  return a.x == b.x && a.y == b.y;
}

static int pick_gem(struct snake_gems *gems, const int *used, int avoid) {
  int best = -1;
  for (int step = 0; step < SNAKE_GEM_COLOURS; step++) {
    const int gem = (gems->next + step) % SNAKE_GEM_COLOURS;
    if (best < 0 || gem_rank(used, gem, avoid) < gem_rank(used, best, avoid)) best = gem;
  }
  gems->next = (best + 1) % SNAKE_GEM_COLOURS;
  return best;
}

static int gem_rank(const int *used, int gem, int avoid) {
  return used[gem] * 2 + (gem == avoid);
}

static float between(uint32_t *random, float low, float high) {
  *random ^= *random << 13;
  *random ^= *random >> 17;
  *random ^= *random << 5;
  return low + (high - low) * (float)(*random >> 8) / (float)(1u << 24);
}
