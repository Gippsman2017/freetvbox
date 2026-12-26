#include "racer_traffic.h"

#include <math.h>
#include <string.h>

#define NEW_CAR_LEAP 20.0f

struct followed_car {
  int kind;
  float ahead;
  int paint;
};

static struct followed_car followed[RACER_ITEMS];
static int cars_seen[RACER_ORANGE_CAR + 1];
static struct racer_hit hit;

static struct racer_hit find_hit(const struct racer_game *game);
static int car_is_hit(const struct racer_game *game, const struct racer_item *item);
static int hazard_is_hit(const struct racer_game *game, const struct racer_hazard *hazard);

void racer_traffic_reset(void) {
  memset(followed, 0, sizeof followed);
  hit = (struct racer_hit){RACER_HIT_NONE, 0};
}

void racer_traffic_follow(const struct racer_game *game, int paints) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    const struct racer_item *item = &game->items[i];
    struct followed_car *car = &followed[i];
    if (!racer_is_car(item)) {
      car->kind = RACER_EMPTY;
      continue;
    }
    if (car->kind != item->kind || item->ahead > car->ahead + NEW_CAR_LEAP) {
      car->paint = cars_seen[item->kind]++ % (paints > 0 ? paints : 1);
    }
    car->kind = item->kind;
    car->ahead = item->ahead;
  }
}

int racer_traffic_paint(int slot) {
  return followed[slot].paint;
}

void racer_traffic_note(const struct racer_game *game, unsigned events) {
  if (events & RACER_CRASH) hit = find_hit(game);
  if (events & RACER_BACK) hit = (struct racer_hit){RACER_HIT_NONE, 0};
}

struct racer_hit racer_traffic_hit(void) {
  return hit;
}

static struct racer_hit find_hit(const struct racer_game *game) {
  for (int i = 0; i < RACER_ITEMS; i++) {
    if (car_is_hit(game, &game->items[i])) return (struct racer_hit){RACER_HIT_CAR, i};
  }
  for (int i = 0; i < RACER_HAZARDS; i++) {
    if (hazard_is_hit(game, &game->hazards[i])) return (struct racer_hit){RACER_HIT_HAZARD, i};
  }
  return (struct racer_hit){RACER_HIT_NONE, 0};
}

static int car_is_hit(const struct racer_game *game, const struct racer_item *item) {
  return racer_is_car(item) && item->ahead <= RACER_HIT_AHEAD &&
    item->ahead >= -RACER_HIT_BEHIND && fabsf(item->x - game->x) < RACER_HIT_WIDTH;
}

static int hazard_is_hit(const struct racer_game *game, const struct racer_hazard *hazard) {
  return racer_blocks(hazard) && hazard->ahead <= RACER_HIT_AHEAD &&
    hazard->ahead + hazard->length >= -RACER_HIT_BEHIND &&
    fabsf(racer_lane_x(hazard->lane) - game->x) < RACER_HIT_WIDTH;
}
