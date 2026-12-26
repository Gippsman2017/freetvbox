#include <string.h>
#include "ui_snake_rules.h"
#include "ui_game_difficulty.h"

#define BURST_LEAST_PIECES 2
#define POP_MOST_MS 64
#define POP_SPAN_MS 400
#define BURST_FRAME_SLACK_MS 40
#define START_STEP_MS 200
#define EASY_START_STEP_MS 300
#define HARD_START_STEP_MS 170
#define FASTEST_STEP_MS 100
#define EASY_FASTEST_STEP_MS 200
#define HARD_FASTEST_STEP_MS 90
#define EASY_LIVES 5
#define EASY_BUMPERS 5
#define ORANGE_SPEED_UP_MS 20
#define ORANGE_EVERY 5
#define YELLOW_GROWTH 1
#define ORANGE_GROWTH 3
#define FIRST_RIVAL_FOODS 11
#define SECOND_RIVAL_FOODS 24
#define EASY_FIRST_RIVAL_FOODS 21
#define EASY_SECOND_RIVAL_FOODS 41
#define HARD_FIRST_RIVAL_FOODS 8
#define HARD_SECOND_RIVAL_FOODS 18
#define RIVAL_ENTRY_ALERT_STEPS 10
#define RIVAL_MOOD_LEAST_STEPS 3
#define RIVAL_GREED_REACH 6
#define RIVAL_SURE_OF_NECK 3
#define RIVAL_TRUSTED_TAIL 3
#define RIVAL_COIL_LENGTH 5
#define CUT_IN_CELLS 2
#define RIVAL_RANDOM_MIX 2654435761u
#define DIRECTIONS 4
#define FENCE_SECOND_LEVEL 16
#define FENCE_REGULAR_LEVEL 22
#define FENCE_EVERY 10
#define FENCE_LONG_LEVEL 102
#define FENCE_FIRST_GEMS 2
#define FENCE_SECOND_GEMS 3
#define FENCE_REGULAR_GEMS 4
#define FENCE_GEM_RUN_GEMS 6
#define FENCE_LONG_GEMS 8

enum ring_rule { RING_ANY, RING_NEVER, RING_ONLY };

struct reach {
  int room;
  int distance;
};

struct spawn {
  struct snake_cell head;
  enum snake_direction heading;
  int distance;
  int run;
};

int snake_level(const struct snake_game *game) {
  return game->foods_eaten + 1;
}

void snake_jump_to_level(struct snake_game *game, int level) {
  game->foods_eaten = level - 1;
  game->fence = (struct snake_fence){0};
  game->next_bonus = SNAKE_BONUS_LIFE_LEVEL;
  while (game->next_bonus <= level) game->next_bonus *= 2;
}

static enum snake_direction last_heading(const struct snake_game *game);
static int opposite(enum snake_direction one, enum snake_direction other);
static enum snake_direction reverse(enum snake_direction direction);
static enum snake_event lose_life(struct snake_game *game);
static void award_lives(struct snake_game *game);
static int fastest_step_ms(void);
static int respawn(struct snake_game *game);
static int find_spawn(const struct snake_game *game, int avoid_old_body, int ahead,
  struct spawn *best);
static int better_spawn(struct spawn spawn, struct spawn best);
static int spawn_blocked(const struct snake_game *game, struct snake_cell cell, int avoid_old_body);
static int body_fits(const struct snake_game *game, struct spawn spawn, int avoid_old_body);
static int free_run(const struct snake_game *game, struct spawn spawn, int avoid_old_body);
static int distance_from_centre(struct snake_cell cell);
static void lay_body(struct snake_game *game, struct spawn spawn);
static struct snake_cell next_cell(struct snake_cell cell, enum snake_direction direction);
static int inside(struct snake_cell cell);
static int same(struct snake_cell one, struct snake_cell other);
static int hits_body(const struct snake_game *game, struct snake_cell cell, int tail_moves);
static int filled(const struct snake_game *game);
static void place_food(struct snake_game *game);
static int taken(const struct snake_game *game, struct snake_cell cell);
static void move_rivals(struct snake_game *game);
static void warn_rival(struct snake_game *game, int index);
static void count_down_rival(struct snake_game *game, int index);
static void enter_rival(struct snake_game *game, int index);
static int pick_entry(const struct snake_game *game, struct snake_cell *entry);
static enum snake_direction inward(struct snake_cell cell);
static int distance_from_head(const struct snake_game *game, struct snake_cell cell);
static void step_rival(struct snake_game *game, int index);
static int choose_rival_move(struct snake_game *game, int index, const uint8_t *blocked);
static int cut_in(const struct snake_game *game, const struct snake_rival *rival);
static void follow_mood(struct snake_game *game, struct snake_rival *rival);
static enum snake_rival_mood pick_mood(const struct snake_game *game,
  const struct snake_rival *rival);
static void calm_rival(struct snake_rival *rival);
static int mood_way(const struct snake_game *game, int index, const uint8_t *blocked);
static int greedy_way(const struct snake_game *game, int index, const uint8_t *blocked);
static int careful_way(const struct snake_game *game, int index, const uint8_t *blocked);
static int way_open(const struct snake_game *game, struct snake_cell from, int way,
  const uint8_t *blocked);
static int meets_bumper(const struct snake_game *game, struct snake_cell from, int way);
static enum snake_direction side_towards(struct snake_cell from, struct snake_cell to,
  enum snake_direction heading);
static int gap_across(int from, int to, int cells);
static void mark_blocked(const struct snake_game *game, int index, uint8_t *blocked);
static struct reach explore(const struct snake_game *game, const uint8_t *blocked,
  struct snake_cell start);
static void grow_rival(struct snake_rival *rival);
static void break_rival(struct snake_game *game, int index);
static int bonus_index(const struct snake_game *game, struct snake_cell cell);
static int take_bonus(struct snake_game *game, struct snake_cell cell);
static int rival_cells(const struct snake_game *game);
static int cell_index(struct snake_cell cell);
static struct snake_cell cell_at(int index);
static uint32_t next_random(struct snake_game *game);
static int rival_slips(struct snake_game *game, float easy, float normal, float hard);
static int rival_chance(struct snake_game *game, float easy, float normal, float hard);
static uint32_t rival_roll(struct snake_game *game);
static int bump(struct snake_game *game);
static void side_pair(enum snake_direction heading, enum snake_direction *sides);
static int bump_side(const struct snake_game *game, const enum snake_direction *sides);
static int side_free(const struct snake_game *game, enum snake_direction side);
static int free_side_run(const struct snake_game *game, enum snake_direction side);
static int is_side(enum snake_direction direction, enum snake_direction heading);
static void hold_time(int *timer, int *elapsed_ms);
static void follow_bumper(struct snake_game *game, struct snake_cell head);
static void place_bumper(struct snake_game *game);
static int bumper_room(const struct snake_game *game, struct snake_cell cell);
static int step_to(const struct snake_game *game, struct snake_cell from,
  enum snake_direction direction, struct snake_cell *to);
static void follow_fence_gem(struct snake_game *game);
static void start_fence(struct snake_game *game, struct snake_fence_run run);
static void end_fence(struct snake_game *game);
static void pass_fence_step(struct snake_game *game);
static int fence_tick_spacing(const struct snake_fence *fence);
static enum ring_rule food_ring_rule(const struct snake_game *game);
static int food_cells(const struct snake_game *game, enum ring_rule rule);
static int food_fits(const struct snake_game *game, struct snake_cell cell, enum ring_rule rule);
static int on_ring(struct snake_cell cell);
static int beside_sides(struct snake_cell cell, unsigned sides);

struct snake_burst_plan snake_burst_plan(int length) {
  const int gaps = length > 1 ? length - 1 : 1;
  struct snake_burst_plan plan;
  plan.pop_ms = POP_SPAN_MS / gaps < POP_MOST_MS ? POP_SPAN_MS / gaps : POP_MOST_MS;
  if (plan.pop_ms < 1) plan.pop_ms = 1;
  plan.pieces = SNAKE_BURST_POOL * plan.pop_ms / SNAKE_PIECE_LIFE_MS;
  if (plan.pieces < BURST_LEAST_PIECES) plan.pieces = BURST_LEAST_PIECES;
  if (plan.pieces > SNAKE_BURST_MOST_PIECES) plan.pieces = SNAKE_BURST_MOST_PIECES;
  const int window_ms = SNAKE_PIECE_LIFE_MS + BURST_FRAME_SLACK_MS;
  plan.stride = 1;
  while (plan.pieces * (window_ms / (plan.pop_ms * plan.stride) + 1) > SNAKE_BURST_POOL) plan.stride++;
  plan.span_ms = (length > 1 ? length - 1 : 0) * plan.pop_ms + SNAKE_PIECE_LIFE_MS;
  return plan;
}

int snake_burst_bursts(const struct snake_burst_plan *plan, int segment) {
  return segment % plan->stride == 0;
}

void snake_start(struct snake_game *game, uint32_t seed) {
  memset(game, 0, sizeof *game);
  game->random = seed ? seed : 1;
  game->rival_random = (game->random * RIVAL_RANDOM_MIX) | 1u;
  game->length = SNAKE_START_LENGTH;
  game->heading = SNAKE_RIGHT;
  game->step_ms = (int)game_difficulty_pick(EASY_START_STEP_MS, START_STEP_MS, HARD_START_STEP_MS);
  game->wait_ms = SNAKE_START_WAIT_MS;
  game->lives = snake_start_lives();
  game->next_bonus = SNAKE_BONUS_LIFE_LEVEL;
  game->longest = SNAKE_START_LENGTH;
  game->bumpers = snake_start_bumpers();
  const int8_t row = SNAKE_ROWS / 2;
  const int8_t column = SNAKE_COLUMNS / 3;
  for (int i = 0; i < SNAKE_START_LENGTH; i++) {
    game->body[i] = (struct snake_cell){(int8_t)(column - i), row};
  }
  place_food(game);
}

int snake_turn(struct snake_game *game, enum snake_direction direction) {
  if (game->over) return 0;
  game->last_press = direction;
  game->pressed = 1;
  if (game->bump_ms && is_side(direction, game->bumped_heading) && side_free(game, direction)) {
    const int changed = game->heading != direction;
    game->heading = direction;
    game->turn_count = 0;
    return changed;
  }
  if (game->turn_count >= SNAKE_TURN_QUEUE) return 0;
  const enum snake_direction latest = last_heading(game);
  if (direction == latest || opposite(direction, latest)) return 0;
  game->turns[game->turn_count++] = direction;
  return 1;
}

void snake_pass_time(struct snake_game *game, int elapsed_ms) {
  int left = elapsed_ms;
  hold_time(&game->bump_ms, &left);
  const int bumped_ms = elapsed_ms - left;
  hold_time(&game->wait_ms, &left);
  game->pending_ms += left;
  game->rival_pending_ms += left + bumped_ms;
}

int snake_bumper_at(const struct snake_game *game, struct snake_cell cell) {
  return game->bumper_steps > 0 && same(game->bumper, cell);
}

int snake_bumper_lit(const struct snake_game *game) {
  return game->bumper_steps > 0 && game->bumper_steps <= SNAKE_BUMPER_BLINK_STEPS &&
    game->bumper_steps % 2 == 0;
}

int snake_step_due(struct snake_game *game) {
  if (game->over || game->bump_ms > 0 || game->pending_ms < game->step_ms) return 0;
  game->pending_ms -= game->step_ms;
  return 1;
}

int snake_rival_step_ms(const struct snake_game *game) {
  return game->step_ms * SNAKE_RIVAL_PACE_TOP / SNAKE_RIVAL_PACE_BOTTOM;
}

int snake_rival_step_due(struct snake_game *game) {
  const int step_ms = snake_rival_step_ms(game);
  if (game->over || step_ms <= 0 || game->rival_pending_ms < step_ms) return 0;
  game->rival_pending_ms -= step_ms;
  return 1;
}

void snake_rival_step(struct snake_game *game) {
  game->extras = 0;
  if (!game->over) move_rivals(game);
}

int snake_bump_ahead(const struct snake_game *game, enum snake_direction *toward) {
  if (game->over || game->bumpers <= 0 || game->bump_ms > 0) return 0;
  struct snake_game next = *game;
  if (next.turn_count) {
    next.heading = next.turns[0];
    next.turns[0] = next.turns[1];
    next.turn_count--;
  }
  if (!(snake_side_of(next_cell(next.body[0], next.heading)) & snake_fence_solid(game))) return 0;
  enum snake_direction sides[2];
  side_pair(next.heading, sides);
  if (bump_side(&next, sides) < 0) return 0;
  *toward = next.heading;
  return 1;
}

enum snake_event snake_step(struct snake_game *game) {
  game->extras = 0;
  if (game->over) return SNAKE_CRASHED;
  if (game->turn_count) {
    game->heading = game->turns[0];
    game->turns[0] = game->turns[1];
    game->turn_count--;
  }
  const struct snake_cell ahead = next_cell(game->body[0], game->heading);
  const unsigned side = snake_side_of(ahead);
  const int fenced = (side & snake_fence_solid(game)) != 0;
  if (fenced && bump(game)) return SNAKE_MOVED;
  if (fenced) {
    game->extras |= SNAKE_ZAPPED;
    return lose_life(game);
  }
  const struct snake_cell head = snake_wrapped(ahead);
  if (side) game->extras |= SNAKE_CROSSED;
  const int tail_moves = game->growth == 0;
  if (hits_body(game, head, tail_moves) || snake_rival_at(game, head)) return lose_life(game);
  if (game->growth > 0) {
    game->length++;
    game->growth--;
    if (game->length > game->longest) game->longest = game->length;
  }
  memmove(&game->body[1], &game->body[0], sizeof game->body[0] * (size_t)(game->length - 1));
  game->body[0] = head;
  pass_fence_step(game);
  follow_bumper(game, head);
  if (take_bonus(game, head)) {
    game->growth++;
    game->extras |= SNAKE_BONUS_EATEN;
  }
  if (!same(head, game->food)) return SNAKE_MOVED;
  const int orange = game->food_kind == SNAKE_FOOD_ORANGE;
  game->growth += orange ? ORANGE_GROWTH : YELLOW_GROWTH;
  if (orange && game->step_ms - ORANGE_SPEED_UP_MS >= fastest_step_ms()) {
    game->step_ms -= ORANGE_SPEED_UP_MS;
  }
  game->foods_eaten++;
  award_lives(game);
  follow_fence_gem(game);
  if (filled(game)) {
    game->over = 1;
    return SNAKE_FILLED;
  }
  place_food(game);
  if (game->foods_eaten % SNAKE_BUMPER_EVERY == 0) place_bumper(game);
  return SNAKE_ATE;
}

int snake_occupied(const struct snake_game *game, struct snake_cell cell) {
  return hits_body(game, cell, 0);
}

int snake_rivals_due(int foods_eaten) {
  const int first = (int)game_difficulty_pick(EASY_FIRST_RIVAL_FOODS, FIRST_RIVAL_FOODS,
    HARD_FIRST_RIVAL_FOODS);
  const int second = (int)game_difficulty_pick(EASY_SECOND_RIVAL_FOODS, SECOND_RIVAL_FOODS,
    HARD_SECOND_RIVAL_FOODS);
  if (foods_eaten >= second) return 2;
  return foods_eaten >= first ? 1 : 0;
}

int snake_start_lives(void) {
  return game_difficulty_easy() ? EASY_LIVES : SNAKE_START_LIVES;
}

int snake_start_bumpers(void) {
  return game_difficulty_easy() ? EASY_BUMPERS : SNAKE_START_BUMPERS;
}

int snake_rival_at(const struct snake_game *game, struct snake_cell cell) {
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game->rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE) continue;
    for (int i = 0; i < rival->length; i++) {
      if (same(rival->body[i], cell)) return 1;
    }
  }
  return 0;
}

int snake_bonus_at(const struct snake_game *game, struct snake_cell cell) {
  return bonus_index(game, cell) >= 0;
}

static enum snake_direction last_heading(const struct snake_game *game) {
  return game->turn_count ? game->turns[game->turn_count - 1] : game->heading;
}

static int opposite(enum snake_direction one, enum snake_direction other) {
  const int vertical = (one == SNAKE_UP || one == SNAKE_DOWN) &&
    (other == SNAKE_UP || other == SNAKE_DOWN);
  const int horizontal = (one == SNAKE_LEFT || one == SNAKE_RIGHT) &&
    (other == SNAKE_LEFT || other == SNAKE_RIGHT);
  return one != other && (vertical || horizontal);
}

static enum snake_direction reverse(enum snake_direction direction) {
  if (direction == SNAKE_UP) return SNAKE_DOWN;
  if (direction == SNAKE_DOWN) return SNAKE_UP;
  return direction == SNAKE_LEFT ? SNAKE_RIGHT : SNAKE_LEFT;
}

static enum snake_event lose_life(struct snake_game *game) {
  game->bump_ms = 0;
  game->fence.grace = 0;
  game->fence.clean = 0;
  if (!game_difficulty_free_play()) game->lives--;
  if (game->lives > 0 && respawn(game)) return SNAKE_LIFE_LOST;
  game->over = 1;
  return SNAKE_CRASHED;
}

static void award_lives(struct snake_game *game) {
  while (snake_level(game) >= game->next_bonus) {
    game->next_bonus *= 2;
    if (game->lives >= SNAKE_MOST_LIVES || game_difficulty_free_play()) continue;
    game->lives++;
    game->extras |= SNAKE_LIFE_GAINED;
  }
}

static int respawn(struct snake_game *game) {
  struct spawn spawn;
  const int found = find_spawn(game, 1, SNAKE_CLEAR_AHEAD, &spawn) ||
    find_spawn(game, 0, SNAKE_CLEAR_AHEAD, &spawn) || find_spawn(game, 0, 1, &spawn);
  if (found) lay_body(game, spawn);
  return found;
}

static int find_spawn(const struct snake_game *game, int avoid_old_body, int ahead,
  struct spawn *best) {
  int found = 0;
  for (int index = 0; index < SNAKE_CELLS; index++) {
    for (int direction = 0; direction < DIRECTIONS; direction++) {
      struct spawn spawn = {cell_at(index), (enum snake_direction)direction, 0, 0};
      if (!body_fits(game, spawn, avoid_old_body)) continue;
      spawn.distance = distance_from_centre(spawn.head);
      spawn.run = free_run(game, spawn, avoid_old_body);
      if (spawn.run < ahead || (found && !better_spawn(spawn, *best))) continue;
      *best = spawn;
      found = 1;
    }
  }
  return found;
}

static int better_spawn(struct spawn spawn, struct spawn best) {
  if (spawn.distance != best.distance) return spawn.distance < best.distance;
  return spawn.run > best.run;
}

static int spawn_blocked(const struct snake_game *game, struct snake_cell cell, int avoid_old_body) {
  if (!inside(cell) || same(cell, game->food)) return 1;
  if (snake_rival_at(game, cell) || snake_bonus_at(game, cell)) return 1;
  if (snake_bumper_at(game, cell)) return 1;
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game->rivals[r];
    if (rival->state == SNAKE_RIVAL_WARNING && same(rival->entry, cell)) return 1;
  }
  return avoid_old_body && hits_body(game, cell, 0);
}

static int body_fits(const struct snake_game *game, struct spawn spawn, int avoid_old_body) {
  struct snake_cell cell = spawn.head;
  for (int i = 0; i < SNAKE_START_LENGTH; i++) {
    if (spawn_blocked(game, cell, avoid_old_body)) return 0;
    cell = next_cell(cell, reverse(spawn.heading));
  }
  return 1;
}

static int free_run(const struct snake_game *game, struct spawn spawn, int avoid_old_body) {
  int run = 0;
  struct snake_cell cell = next_cell(spawn.head, spawn.heading);
  while (!spawn_blocked(game, cell, avoid_old_body)) {
    run++;
    cell = next_cell(cell, spawn.heading);
  }
  return run;
}

static int distance_from_centre(struct snake_cell cell) {
  const int across = 2 * cell.x - (SNAKE_COLUMNS - 1);
  const int down = 2 * cell.y - (SNAKE_ROWS - 1);
  return (across < 0 ? -across : across) + (down < 0 ? -down : down);
}

static void lay_body(struct snake_game *game, struct spawn spawn) {
  struct snake_cell cell = spawn.head;
  for (int i = 0; i < SNAKE_START_LENGTH; i++) {
    game->body[i] = cell;
    cell = next_cell(cell, reverse(spawn.heading));
  }
  game->length = SNAKE_START_LENGTH;
  game->growth = 0;
  game->heading = spawn.heading;
  game->turn_count = 0;
  game->pending_ms = 0;
  game->wait_ms = SNAKE_RESPAWN_MS + SNAKE_START_WAIT_MS;
}

static struct snake_cell next_cell(struct snake_cell cell, enum snake_direction direction) {
  if (direction == SNAKE_UP) cell.y--;
  if (direction == SNAKE_DOWN) cell.y++;
  if (direction == SNAKE_LEFT) cell.x--;
  if (direction == SNAKE_RIGHT) cell.x++;
  return cell;
}

static int inside(struct snake_cell cell) {
  return cell.x >= 0 && cell.x < SNAKE_COLUMNS && cell.y >= 0 && cell.y < SNAKE_ROWS;
}

static int same(struct snake_cell one, struct snake_cell other) {
  return one.x == other.x && one.y == other.y;
}

static int hits_body(const struct snake_game *game, struct snake_cell cell, int tail_moves) {
  const int checked = tail_moves ? game->length - 1 : game->length;
  for (int i = 0; i < checked; i++) {
    if (same(game->body[i], cell)) return 1;
  }
  return 0;
}

static int filled(const struct snake_game *game) {
  const int used = game->length + game->growth + rival_cells(game) + game->bonus_count;
  return used >= SNAKE_CELLS;
}

static void place_food(struct snake_game *game) {
  enum ring_rule rule = food_ring_rule(game);
  int free_cells = food_cells(game, rule);
  if (!free_cells && rule != RING_ANY) {
    rule = RING_ANY;
    free_cells = food_cells(game, rule);
  }
  if (!free_cells) return;
  int pick = (int)(next_random(game) % (uint32_t)free_cells);
  for (int index = 0; index < SNAKE_CELLS; index++) {
    const struct snake_cell cell = cell_at(index);
    if (!food_fits(game, cell, rule)) continue;
    if (pick-- == 0) {
      game->food = cell;
      break;
    }
  }
  const int orange_turn = (game->foods_eaten + 1) % ORANGE_EVERY == 0;
  game->food_kind = orange_turn ? SNAKE_FOOD_ORANGE : SNAKE_FOOD_YELLOW;
}

static int taken(const struct snake_game *game, struct snake_cell cell) {
  return hits_body(game, cell, 0) || snake_rival_at(game, cell) || snake_bonus_at(game, cell) ||
    snake_bumper_at(game, cell);
}

static void move_rivals(struct snake_game *game) {
  const int due = snake_rivals_due(game->foods_eaten);
  for (int i = 0; i < SNAKE_RIVALS; i++) {
    const enum snake_rival_state state = game->rivals[i].state;
    if (state == SNAKE_RIVAL_ABSENT && i < due) warn_rival(game, i);
    if (state == SNAKE_RIVAL_WARNING || state == SNAKE_RIVAL_RESTING) count_down_rival(game, i);
    if (state == SNAKE_RIVAL_ACTIVE) step_rival(game, i);
  }
}

static void warn_rival(struct snake_game *game, int index) {
  struct snake_rival *rival = &game->rivals[index];
  if (!pick_entry(game, &rival->entry)) return;
  rival->state = SNAKE_RIVAL_WARNING;
  rival->wait_ms = SNAKE_RIVAL_WARNING_MS;
  game->extras |= SNAKE_RIVAL_WARNED;
}

static void count_down_rival(struct snake_game *game, int index) {
  struct snake_rival *rival = &game->rivals[index];
  rival->wait_ms -= snake_rival_step_ms(game);
  if (rival->wait_ms > 0) return;
  rival->wait_ms = 0;
  if (rival->state == SNAKE_RIVAL_WARNING) enter_rival(game, index);
  else warn_rival(game, index);
}

static void enter_rival(struct snake_game *game, int index) {
  struct snake_rival *rival = &game->rivals[index];
  const int blocked = taken(game, rival->entry) || same(rival->entry, game->food);
  if (blocked && !pick_entry(game, &rival->entry)) return;
  rival->body[0] = rival->entry;
  rival->length = 1;
  rival->growth = SNAKE_RIVAL_START_LENGTH - 1;
  rival->heading = inward(rival->entry);
  rival->state = SNAKE_RIVAL_ACTIVE;
  rival->mood = SNAKE_RIVAL_CAREFUL;
  rival->alert_steps = RIVAL_ENTRY_ALERT_STEPS;
  game->extras |= SNAKE_RIVAL_ENTERED;
}

static int pick_entry(const struct snake_game *game, struct snake_cell *entry) {
  int farthest = -1;
  for (int index = 0; index < SNAKE_CELLS; index++) {
    const struct snake_cell cell = cell_at(index);
    const int border = cell.x == 0 || cell.y == 0 || cell.x == SNAKE_COLUMNS - 1 ||
      cell.y == SNAKE_ROWS - 1;
    if (!border || taken(game, cell) || same(cell, game->food)) continue;
    const struct snake_cell ahead = next_cell(cell, inward(cell));
    if (taken(game, ahead)) continue;
    const int distance = distance_from_head(game, cell);
    if (distance <= farthest) continue;
    farthest = distance;
    *entry = cell;
  }
  return farthest >= 0;
}

static enum snake_direction inward(struct snake_cell cell) {
  if (cell.x == 0) return SNAKE_RIGHT;
  if (cell.x == SNAKE_COLUMNS - 1) return SNAKE_LEFT;
  return cell.y == 0 ? SNAKE_DOWN : SNAKE_UP;
}

static int distance_from_head(const struct snake_game *game, struct snake_cell cell) {
  const int across = cell.x - game->body[0].x;
  const int down = cell.y - game->body[0].y;
  return (across < 0 ? -across : across) + (down < 0 ? -down : down);
}

static void step_rival(struct snake_game *game, int index) {
  struct snake_rival *rival = &game->rivals[index];
  uint8_t blocked[SNAKE_CELLS];
  mark_blocked(game, index, blocked);
  const int way = choose_rival_move(game, index, blocked);
  if (way >= 0) rival->heading = (enum snake_direction)way;
  if (!way_open(game, rival->body[0], way, blocked)) {
    break_rival(game, index);
    return;
  }
  struct snake_cell head;
  step_to(game, rival->body[0], rival->heading, &head);
  if (rival->growth > 0) {
    rival->length++;
    rival->growth--;
  }
  memmove(&rival->body[1], &rival->body[0], sizeof rival->body[0] * (size_t)(rival->length - 1));
  rival->body[0] = head;
  if (take_bonus(game, head)) grow_rival(rival);
  if (!same(head, game->food)) return;
  grow_rival(rival);
  game->extras |= SNAKE_RIVAL_ATE;
  place_food(game);
}

static int choose_rival_move(struct snake_game *game, int index, const uint8_t *blocked) {
  struct snake_rival *rival = &game->rivals[index];
  const int entering = rival->length < SNAKE_RIVAL_START_LENGTH;
  if (entering && way_open(game, rival->body[0], (int)rival->heading, blocked)) {
    return (int)rival->heading;
  }
  if (!rival->alert_steps && cut_in(game, rival) && rival_slips(game, 0.6f, 0.2f, 0.08f)) {
    return (int)rival->heading;
  }
  follow_mood(game, rival);
  if (rival->mood == SNAKE_RIVAL_CAREFUL) return careful_way(game, index, blocked);
  const int way = mood_way(game, index, blocked);
  if (way_open(game, rival->body[0], way, blocked)) {
    rival->turning = reverse(rival->heading);
    return way;
  }
  if (way >= 0 && !meets_bumper(game, rival->body[0], way) &&
    rival_chance(game, 0.8f, 0.35f, 0.3f)) return way;
  calm_rival(rival);
  return careful_way(game, index, blocked);
}

static int cut_in(const struct snake_game *game, const struct snake_rival *rival) {
  struct snake_cell ahead;
  if (!step_to(game, rival->body[0], rival->heading, &ahead)) return 0;
  for (int i = 0; i < CUT_IN_CELLS && i < game->length; i++) {
    if (same(game->body[i], ahead)) return 1;
  }
  return 0;
}

static void follow_mood(struct snake_game *game, struct snake_rival *rival) {
  if (rival->mood != SNAKE_RIVAL_CAREFUL) {
    if (rival->mood_steps-- <= 0) calm_rival(rival);
    return;
  }
  if (rival->alert_steps > 0) {
    rival->alert_steps--;
    return;
  }
  if (!rival_slips(game, 1.0f / 10, 1.0f / 24, 1.0f / 80)) return;
  rival->mood = pick_mood(game, rival);
  const uint32_t spread = (uint32_t)game_difficulty_pick(12, 11, 4);
  rival->mood_steps = RIVAL_MOOD_LEAST_STEPS + (int)(rival_roll(game) % spread);
  rival->turning = side_towards(rival->body[0], game->food, rival->heading);
}

static enum snake_rival_mood pick_mood(const struct snake_game *game,
  const struct snake_rival *rival) {
  const struct snake_cell head = rival->body[0];
  const int across = gap_across(head.x, game->food.x, SNAKE_COLUMNS);
  const int down = gap_across(head.y, game->food.y, SNAKE_ROWS);
  const struct snake_cell ahead = next_cell((struct snake_cell){0, 0}, rival->heading);
  if (ahead.x * across + ahead.y * down < 0 && rival->length >= RIVAL_COIL_LENGTH) {
    return SNAKE_RIVAL_DOUBLING_BACK;
  }
  const int away = (across < 0 ? -across : across) + (down < 0 ? -down : down);
  return away <= RIVAL_GREED_REACH ? SNAKE_RIVAL_GREEDY : SNAKE_RIVAL_DREAMING;
}

static void calm_rival(struct snake_rival *rival) {
  rival->mood = SNAKE_RIVAL_CAREFUL;
  rival->mood_steps = 0;
  rival->alert_steps = (int)game_difficulty_pick(4, 8, 12);
}

static int mood_way(const struct snake_game *game, int index, const uint8_t *blocked) {
  const struct snake_rival *rival = &game->rivals[index];
  if (rival->mood == SNAKE_RIVAL_GREEDY) return greedy_way(game, index, blocked);
  if (rival->mood == SNAKE_RIVAL_DREAMING) return (int)rival->heading;
  return (int)rival->turning;
}

static int greedy_way(const struct snake_game *game, int index, const uint8_t *blocked) {
  const struct snake_rival *rival = &game->rivals[index];
  uint8_t hoped[SNAKE_CELLS];
  memcpy(hoped, blocked, sizeof hoped);
  for (int i = RIVAL_SURE_OF_NECK; i < rival->length; i++) hoped[cell_index(rival->body[i])] = 0;
  for (int i = 1; i <= RIVAL_TRUSTED_TAIL && i < game->length; i++) {
    hoped[cell_index(game->body[game->length - i])] = 0;
  }
  int nearest = -1;
  int nearest_distance = SNAKE_CELLS;
  for (int way = 0; way < DIRECTIONS; way++) {
    if (rival->length > 1 && opposite((enum snake_direction)way, rival->heading)) continue;
    if (!way_open(game, rival->body[0], way, hoped)) continue;
    struct snake_cell cell;
    step_to(game, rival->body[0], (enum snake_direction)way, &cell);
    const int distance = explore(game, hoped, cell).distance;
    if (distance >= nearest_distance) continue;
    nearest = way;
    nearest_distance = distance;
  }
  return nearest;
}

static int careful_way(const struct snake_game *game, int index, const uint8_t *blocked) {
  const struct snake_rival *rival = &game->rivals[index];
  const int needed = rival->length + rival->growth;
  int nearest = -1;
  int nearest_distance = SNAKE_CELLS;
  int widest = -1;
  int widest_room = 0;
  for (int way = 0; way < DIRECTIONS; way++) {
    if (rival->length > 1 && opposite((enum snake_direction)way, rival->heading)) continue;
    if (!way_open(game, rival->body[0], way, blocked)) continue;
    struct snake_cell cell;
    step_to(game, rival->body[0], (enum snake_direction)way, &cell);
    const struct reach reach = explore(game, blocked, cell);
    if (reach.room > widest_room) {
      widest = way;
      widest_room = reach.room;
    }
    if (reach.room < needed) continue;
    const int straight = reach.distance == nearest_distance && way == (int)rival->heading;
    if (nearest >= 0 && reach.distance >= nearest_distance && !straight) continue;
    nearest = way;
    nearest_distance = reach.distance;
  }
  return nearest >= 0 ? nearest : widest;
}

static int way_open(const struct snake_game *game, struct snake_cell from, int way,
  const uint8_t *blocked) {
  struct snake_cell cell;
  return way >= 0 && step_to(game, from, (enum snake_direction)way, &cell) &&
    !blocked[cell_index(cell)];
}

static int meets_bumper(const struct snake_game *game, struct snake_cell from, int way) {
  struct snake_cell cell;
  return step_to(game, from, (enum snake_direction)way, &cell) && snake_bumper_at(game, cell);
}

static enum snake_direction side_towards(struct snake_cell from, struct snake_cell to,
  enum snake_direction heading) {
  if (heading == SNAKE_UP || heading == SNAKE_DOWN) {
    return gap_across(from.x, to.x, SNAKE_COLUMNS) < 0 ? SNAKE_LEFT : SNAKE_RIGHT;
  }
  return gap_across(from.y, to.y, SNAKE_ROWS) < 0 ? SNAKE_UP : SNAKE_DOWN;
}

static int gap_across(int from, int to, int cells) {
  const int gap = to - from;
  if (gap > cells / 2) return gap - cells;
  return gap < -cells / 2 ? gap + cells : gap;
}

static void mark_blocked(const struct snake_game *game, int index, uint8_t *blocked) {
  memset(blocked, 0, SNAKE_CELLS);
  for (int i = 0; i < game->length; i++) blocked[cell_index(game->body[i])] = 1;
  if (game->bumper_steps > 0) blocked[cell_index(game->bumper)] = 1;
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game->rivals[r];
    if (rival->state != SNAKE_RIVAL_ACTIVE) continue;
    const int tail_moves = r == index && rival->growth == 0;
    const int solid = tail_moves ? rival->length - 1 : rival->length;
    for (int i = 0; i < solid; i++) blocked[cell_index(rival->body[i])] = 1;
  }
}

static struct reach explore(const struct snake_game *game, const uint8_t *blocked,
  struct snake_cell start) {
  uint8_t seen[SNAKE_CELLS];
  int16_t queue[SNAKE_CELLS];
  int16_t steps[SNAKE_CELLS];
  memset(seen, 0, sizeof seen);
  struct reach reach = {0, SNAKE_CELLS};
  int head = 0;
  int tail = 0;
  queue[tail] = (int16_t)cell_index(start);
  steps[tail++] = 0;
  seen[cell_index(start)] = 1;
  while (head < tail) {
    const int at = queue[head];
    const int16_t step = steps[head++];
    const struct snake_cell cell = cell_at(at);
    reach.room++;
    if (same(cell, game->food) && step < reach.distance) reach.distance = step;
    for (int direction = 0; direction < DIRECTIONS; direction++) {
      struct snake_cell next;
      if (!step_to(game, cell, (enum snake_direction)direction, &next)) continue;
      const int spot = cell_index(next);
      if (seen[spot] || blocked[spot]) continue;
      seen[spot] = 1;
      queue[tail] = (int16_t)spot;
      steps[tail++] = (int16_t)(step + 1);
    }
  }
  return reach;
}

static void grow_rival(struct snake_rival *rival) {
  if (rival->length + rival->growth < SNAKE_RIVAL_LONGEST) rival->growth++;
}

static void break_rival(struct snake_game *game, int index) {
  struct snake_rival *rival = &game->rivals[index];
  for (int i = 0; i < rival->length; i++) {
    const struct snake_cell cell = rival->body[i];
    const int free_spot = !same(cell, game->food) && bonus_index(game, cell) < 0;
    if (free_spot && game->bonus_count < SNAKE_BONUS_MOST) game->bonus[game->bonus_count++] = cell;
  }
  rival->length = 0;
  rival->growth = 0;
  rival->state = SNAKE_RIVAL_RESTING;
  rival->wait_ms = SNAKE_RIVAL_RETURN_MS - SNAKE_RIVAL_WARNING_MS;
  game->extras |= SNAKE_RIVAL_BROKE;
}

static int bonus_index(const struct snake_game *game, struct snake_cell cell) {
  for (int i = 0; i < game->bonus_count; i++) {
    if (same(game->bonus[i], cell)) return i;
  }
  return -1;
}

static int take_bonus(struct snake_game *game, struct snake_cell cell) {
  const int index = bonus_index(game, cell);
  if (index < 0) return 0;
  game->bonus_count--;
  memmove(&game->bonus[index], &game->bonus[index + 1],
    sizeof game->bonus[0] * (size_t)(game->bonus_count - index));
  return 1;
}

static int rival_cells(const struct snake_game *game) {
  int cells = 0;
  for (int r = 0; r < SNAKE_RIVALS; r++) {
    const struct snake_rival *rival = &game->rivals[r];
    if (rival->state == SNAKE_RIVAL_ACTIVE) cells += rival->length + rival->growth;
  }
  return cells;
}

static int cell_index(struct snake_cell cell) {
  return cell.y * SNAKE_COLUMNS + cell.x;
}

static struct snake_cell cell_at(int index) {
  return (struct snake_cell){(int8_t)(index % SNAKE_COLUMNS), (int8_t)(index / SNAKE_COLUMNS)};
}

static uint32_t next_random(struct snake_game *game) {
  uint32_t value = game->random;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  game->random = value;
  return value;
}

static int bump(struct snake_game *game) {
  if (game->bumpers <= 0) return 0;
  const enum snake_direction heading = game->heading;
  enum snake_direction sides[2];
  side_pair(heading, sides);
  const int side = bump_side(game, sides);
  if (side < 0) return 0;
  game->bumpers--;
  game->fence.clean = 0;
  game->bumped_heading = heading;
  game->heading = sides[side];
  game->turn_count = 0;
  game->bump_ms = SNAKE_BUMP_MS;
  game->pending_ms = game->step_ms;
  game->extras |= SNAKE_BUMPED;
  return 1;
}

static int bump_side(const struct snake_game *game, const enum snake_direction *sides) {
  const int runs[2] = {free_side_run(game, sides[0]), free_side_run(game, sides[1])};
  if (!runs[0] && !runs[1]) return -1;
  for (int i = 0; i < 2; i++) {
    if (runs[i] && game->turn_count && game->turns[0] == sides[i]) return i;
  }
  if (!runs[0] || !runs[1]) return runs[0] ? 0 : 1;
  if (runs[0] != runs[1]) return runs[0] > runs[1] ? 0 : 1;
  for (int i = 0; i < 2; i++) {
    if (game->pressed && game->last_press == sides[i]) return i;
  }
  const int nearer = distance_from_centre(next_cell(game->body[0], sides[1])) <
    distance_from_centre(next_cell(game->body[0], sides[0]));
  return nearer ? 1 : 0;
}

static int side_free(const struct snake_game *game, enum snake_direction side) {
  struct snake_cell cell;
  return step_to(game, game->body[0], side, &cell) &&
    !hits_body(game, cell, game->growth == 0) && !snake_rival_at(game, cell);
}

static int free_side_run(const struct snake_game *game, enum snake_direction side) {
  if (!side_free(game, side)) return 0;
  int run = 1;
  struct snake_cell cell;
  step_to(game, game->body[0], side, &cell);
  while (run < SNAKE_CLEAR_AHEAD) {
    if (!step_to(game, cell, side, &cell)) break;
    if (hits_body(game, cell, 0) || snake_rival_at(game, cell)) break;
    run++;
  }
  return run;
}

static int is_side(enum snake_direction direction, enum snake_direction heading) {
  return direction != heading && !opposite(direction, heading);
}

static void hold_time(int *timer, int *elapsed_ms) {
  const int held = *elapsed_ms < *timer ? *elapsed_ms : *timer;
  *timer -= held;
  *elapsed_ms -= held;
}

static void follow_bumper(struct snake_game *game, struct snake_cell head) {
  if (game->bumper_steps <= 0) return;
  if (!same(game->bumper, head)) {
    game->bumper_steps--;
    return;
  }
  game->bumper_steps = 0;
  if (game->bumpers < SNAKE_MOST_BUMPERS) game->bumpers++;
  game->extras |= SNAKE_BUMPER_TAKEN;
}

static void place_bumper(struct snake_game *game) {
  if (game->bumpers >= SNAKE_MOST_BUMPERS || game->bumper_steps > 0) return;
  int free_cells = 0;
  for (int index = 0; index < SNAKE_CELLS; index++) free_cells += bumper_room(game, cell_at(index));
  if (!free_cells) return;
  int pick = (int)(next_random(game) % (uint32_t)free_cells);
  for (int index = 0; index < SNAKE_CELLS; index++) {
    const struct snake_cell cell = cell_at(index);
    if (!bumper_room(game, cell) || pick-- > 0) continue;
    game->bumper = cell;
    game->bumper_steps = SNAKE_BUMPER_STEPS;
    return;
  }
}

static int bumper_room(const struct snake_game *game, struct snake_cell cell) {
  return !taken(game, cell) && !same(cell, game->food) &&
    distance_from_head(game, cell) >= SNAKE_BUMPER_ROOM;
}

static void side_pair(enum snake_direction heading, enum snake_direction *sides) {
  const int vertical = heading == SNAKE_UP || heading == SNAKE_DOWN;
  sides[0] = vertical ? SNAKE_RIGHT : SNAKE_DOWN;
  sides[1] = vertical ? SNAKE_LEFT : SNAKE_UP;
}

struct snake_fence_run snake_fence_run(int level) {
  if (level == SNAKE_FENCE_FIRST_LEVEL) {
    return (struct snake_fence_run){SNAKE_SIDES_ACROSS, FENCE_FIRST_GEMS, 0};
  }
  if (level == FENCE_SECOND_LEVEL) {
    return (struct snake_fence_run){SNAKE_SIDES_UPRIGHT, FENCE_SECOND_GEMS, 0};
  }
  if (level < FENCE_REGULAR_LEVEL || level % FENCE_EVERY != FENCE_REGULAR_LEVEL % FENCE_EVERY) {
    return (struct snake_fence_run){0, 0, 0};
  }
  if (level < SNAKE_FENCE_GEM_LEVEL) {
    return (struct snake_fence_run){SNAKE_SIDES_ALL, FENCE_REGULAR_GEMS, 0};
  }
  const int gems = level < FENCE_LONG_LEVEL ? FENCE_GEM_RUN_GEMS : FENCE_LONG_GEMS;
  return (struct snake_fence_run){SNAKE_SIDES_ALL, gems, 1};
}

unsigned snake_fence_solid(const struct snake_game *game) {
  const struct snake_fence *fence = &game->fence;
  return fence->warning_steps || fence->grace ? 0 : fence->sides;
}

enum snake_fence_look snake_fence_look(const struct snake_game *game, unsigned side) {
  if (!(game->fence.sides & side)) return SNAKE_FENCE_OPEN;
  return game->fence.warning_steps ? SNAKE_FENCE_WARNING : SNAKE_FENCE_LIVE;
}

int snake_fence_met(const struct snake_game *game) {
  return game->fence.sides || game->fence.finished || snake_level(game) > SNAKE_FENCE_FIRST_LEVEL;
}

int snake_turn_crosses(const struct snake_game *game) {
  struct snake_cell head = game->body[0];
  const int steps = game->turn_count ? game->turn_count : 1;
  for (int i = 0; i < steps; i++) {
    const enum snake_direction way = game->turn_count ? game->turns[i] : game->heading;
    const struct snake_cell ahead = next_cell(head, way);
    if (i < steps - 1) {
      head = snake_wrapped(ahead);
      continue;
    }
    const unsigned side = snake_side_of(ahead);
    return side && !(side & snake_fence_solid(game));
  }
  return 0;
}

unsigned snake_side_of(struct snake_cell cell) {
  if (cell.x < 0) return SNAKE_SIDE_LEFT;
  if (cell.x >= SNAKE_COLUMNS) return SNAKE_SIDE_RIGHT;
  if (cell.y < 0) return SNAKE_SIDE_TOP;
  return cell.y >= SNAKE_ROWS ? SNAKE_SIDE_BOTTOM : 0;
}

struct snake_cell snake_wrapped(struct snake_cell cell) {
  return (struct snake_cell){(int8_t)((cell.x + SNAKE_COLUMNS) % SNAKE_COLUMNS),
    (int8_t)((cell.y + SNAKE_ROWS) % SNAKE_ROWS)};
}

static int step_to(const struct snake_game *game, struct snake_cell from,
  enum snake_direction direction, struct snake_cell *to) {
  const struct snake_cell ahead = next_cell(from, direction);
  if (snake_side_of(ahead) & snake_fence_solid(game)) return 0;
  *to = snake_wrapped(ahead);
  return 1;
}

static void follow_fence_gem(struct snake_game *game) {
  struct snake_fence *fence = &game->fence;
  if (!fence->sides) {
    start_fence(game, snake_fence_run(snake_level(game)));
    return;
  }
  if (fence->warning_steps) return;
  fence->gems_left--;
  if (fence->gems_left <= 0) end_fence(game);
}

static void start_fence(struct snake_game *game, struct snake_fence_run run) {
  if (!run.sides) return;
  const int length = (SNAKE_FENCE_WARNING_MS + game->step_ms - 1) / game->step_ms;
  game->fence = (struct snake_fence){run.sides, length, length, 0, run.gems, run.gems,
    run.fence_gems, 1, game->fence.finished};
  game->extras |= SNAKE_FENCE_WARNED | SNAKE_FENCE_TICKED;
}

static void end_fence(struct snake_game *game) {
  struct snake_fence *fence = &game->fence;
  if (fence->clean && game->bumpers < SNAKE_MOST_BUMPERS) {
    game->bumpers++;
    game->extras |= SNAKE_BUMPER_TAKEN;
  }
  *fence = (struct snake_fence){.finished = fence->finished + 1};
  game->extras |= SNAKE_FENCE_OFF;
}

static void pass_fence_step(struct snake_game *game) {
  struct snake_fence *fence = &game->fence;
  fence->grace = 0;
  if (!fence->warning_steps) return;
  fence->warning_steps--;
  if (!fence->warning_steps) {
    fence->grace = 1;
    game->extras |= SNAKE_FENCE_ON;
    return;
  }
  const int passed = fence->warning_length - fence->warning_steps;
  if (passed % fence_tick_spacing(fence) == 0) game->extras |= SNAKE_FENCE_TICKED;
}

static int fence_tick_spacing(const struct snake_fence *fence) {
  return (fence->warning_length + SNAKE_FENCE_TICKS - 1) / SNAKE_FENCE_TICKS;
}

static enum ring_rule food_ring_rule(const struct snake_game *game) {
  const struct snake_fence *fence = &game->fence;
  if (!fence->sides) return RING_ANY;
  if (fence->warning_steps) return RING_NEVER;
  const int eaten = fence->gems - fence->gems_left;
  return fence->fence_gems && eaten % 2 == 1 ? RING_ONLY : RING_ANY;
}

static int food_cells(const struct snake_game *game, enum ring_rule rule) {
  int cells = 0;
  for (int index = 0; index < SNAKE_CELLS; index++) cells += food_fits(game, cell_at(index), rule);
  return cells;
}

static int food_fits(const struct snake_game *game, struct snake_cell cell, enum ring_rule rule) {
  if (taken(game, cell)) return 0;
  if (rule == RING_NEVER) return !on_ring(cell);
  return rule == RING_ONLY ? beside_sides(cell, game->fence.sides) : 1;
}

static int on_ring(struct snake_cell cell) {
  return beside_sides(cell, SNAKE_SIDES_ALL);
}

static int beside_sides(struct snake_cell cell, unsigned sides) {
  return ((sides & SNAKE_SIDE_LEFT) && cell.x == 0) ||
    ((sides & SNAKE_SIDE_RIGHT) && cell.x == SNAKE_COLUMNS - 1) ||
    ((sides & SNAKE_SIDE_TOP) && cell.y == 0) ||
    ((sides & SNAKE_SIDE_BOTTOM) && cell.y == SNAKE_ROWS - 1);
}

static int fastest_step_ms(void) {
  return (int)game_difficulty_pick(EASY_FASTEST_STEP_MS, FASTEST_STEP_MS, HARD_FASTEST_STEP_MS);
}

static int rival_slips(struct snake_game *game, float easy, float normal, float hard) {
  const int slipped = rival_chance(game, easy, normal, hard);
  if (slipped) game->rival_slips++;
  return slipped;
}

static int rival_chance(struct snake_game *game, float easy, float normal, float hard) {
  const float chance = game_difficulty_pick(easy, normal, hard);
  return (float)(rival_roll(game) % 10000u) < chance * 10000.0f;
}

static uint32_t rival_roll(struct snake_game *game) {
  uint32_t value = game->rival_random;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  game->rival_random = value;
  return value;
}
