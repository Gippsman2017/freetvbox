#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ui_tennis_rules.h"
#include "ui_game_difficulty.h"

#define SERVE_SPEED 380.0f
#define SPEED_GAIN 1.06f
#define TOP_SPEED 820.0f
#define TWO_BALL_TOP_SPEED 620.0f
#define MANY_BALL_TOP_SPEED 560.0f
#define FASTER_FROM_MATCH 5
#define MATCH_SPEED_GAIN 1.05f
#define GLIDE_SECONDS 0.03f
#define GLIDE_LEAST_SPEED 150.0f
#define COMPUTER_EASY_SPEED 190.0f
#define COMPUTER_HARD_SPEED 330.0f
#define COMPUTER_PADDLE_GAIN 6.0f
#define COMPUTER_EASY_REACTION_MS 220
#define COMPUTER_SKILL_POINTS 30
#define COMPUTER_SKILL_POINTS_PER_MATCH 10
#define STEEPEST_SLOPE 0.75f
#define MOVE_NOISE 0.01f
#define SERVE_SLOPE 0.35f
#define STEP_MS 4
#define EASY_SPEED_SHARE 0.75f
#define HARD_SPEED_SHARE 1.15f
#define EASY_SPEED_GAIN 1.03f
#define HARD_SPEED_GAIN 1.07f
#define EASY_PADDLE_REACH 16.0f
#define EASY_SKILL_MOST 0.5f
#define HARD_SKILL_FIRST 0.5f
#define EASY_BALLS_MAX 2
#define EASY_SERVE_OFFSET 20.0f
#define EASY_SERVE_STEEPEST 0.6f
#define FIRST_RANDOM 2463534242u
#define MISREAD_FIRST 16.0f
#define MISREAD_SPREAD 40.0f

struct tennis_flight {
  float start;
  float direction;
  float first;
  float reach;
  float peak;
  float bounce_peak;
};

static void begin_match(struct tennis_game *game);
static void serve(struct tennis_game *game, int index, enum tennis_side towards, int wait_ms);
static void aim_serve_at_player(const struct tennis_game *game, struct tennis_ball *ball);
static float speed_share(void);
static void read_ball(struct tennis_game *game, struct tennis_ball *ball);
static uint32_t next_random(struct tennis_game *game);
static int clear_serve_wait(const struct tennis_game *game, int index);
static int find_clashing_serve(const struct tennis_game *game, int index, int wait_ms, int *clash);
static enum tennis_event advance_step(struct tennis_game *game, float seconds);
static enum tennis_event advance_ball(struct tennis_game *game, int index, float seconds);
static enum tennis_event travel_away(struct tennis_game *game, int index, float seconds);
static void move_paddles(struct tennis_game *game, float seconds);
static void move_player(struct tennis_game *game, float seconds);
static void move_computer(struct tennis_game *game, float seconds);
static void curve_ball(struct tennis_ball *ball, float seconds);
static int shape_player_hit(struct tennis_game *game, struct tennis_ball *ball);
static int smash(struct tennis_game *game, struct tennis_ball *ball);
static int nearest_incoming(const struct tennis_game *game);
static float clamp_travel(float top);
static float blend(float from, float to, float share);
static float approach(float now, float target, float most);
static float glide(float now, float target, float seconds);
static int meets_paddle(const struct tennis_ball *ball, float paddle_y, float reach);
static float player_reach(void);
static void bounce_off(struct tennis_game *game, struct tennis_ball *ball, float paddle_y,
  float direction);
static enum tennis_event score(struct tennis_game *game, int index, enum tennis_side scorer);
static void follow_flight(const struct tennis_ball *ball, float *height, int *bounces);
static struct tennis_flight plan_flight(const struct tennis_ball *ball);
static float first_bounce_x(const struct tennis_ball *ball, float direction);
static float lob_height(float peak, float length, float travelled);
static float hop_span(const struct tennis_flight *flight);
static float hop_height(float rise, float span, float travelled);

void tennis_start(struct tennis_game *game) {
  memset(game, 0, sizeof *game);
  game->match = 1;
  game->random = FIRST_RANDOM;
  game->player_target = tennis_travel() / 2;
  game->player_y = game->player_target;
  game->player_still_ms = TENNIS_SLICE_MOVE_MS;
  game->swing_ms = TENNIS_SWING_REST_MS;
  begin_match(game);
}

void tennis_next_match(struct tennis_game *game) {
  game->match++;
  begin_match(game);
}

int tennis_match_lost(const struct tennis_game *game) {
  return game->over && game->winner == TENNIS_COMPUTER;
}

void tennis_step(struct tennis_game *game, int direction) {
  game->player_target = clamp_travel(game->player_target + (float)direction * TENNIS_STEP);
}

void tennis_run(struct tennis_game *game, int run_ms) {
  const float distance = TENNIS_RUN_SPEED * (float)run_ms / 1000.0f;
  game->player_target = clamp_travel(game->player_target + distance);
}

int tennis_swing(struct tennis_game *game) {
  if (tennis_swing_resting(game) || !tennis_smashes_left(game)) return 0;
  game->swing_ms = 0;
  return 1;
}

int tennis_swing_resting(const struct tennis_game *game) {
  return game->swing_ms < TENNIS_SWING_REST_MS;
}

int tennis_smashes_left(const struct tennis_game *game) {
  const int left = TENNIS_SMASHES_PER_POINT - game->smashes_used;
  return left > 0 ? left : 0;
}

enum tennis_event tennis_advance(struct tennis_game *game, int elapsed_ms) {
  enum tennis_event loudest = TENNIS_NOTHING;
  for (int spent = 0; spent < elapsed_ms && !game->over; spent += STEP_MS) {
    const int step = elapsed_ms - spent < STEP_MS ? elapsed_ms - spent : STEP_MS;
    const enum tennis_event event = advance_step(game, (float)step / 1000.0f);
    if (event > loudest) loudest = event;
  }
  return loudest;
}

float tennis_travel(void) {
  return TENNIS_HEIGHT - TENNIS_PADDLE_HEIGHT;
}

int tennis_match_balls(int match) {
  const int most = game_difficulty_easy() ? EASY_BALLS_MAX : TENNIS_BALLS_MAX;
  if (match < 1) return 1;
  return match < most ? match : most;
}

float tennis_speed_scale(int match) {
  if (match < FASTER_FROM_MATCH) return 1.0f;
  const float scale = powf(MATCH_SPEED_GAIN, (float)(match - FASTER_FROM_MATCH + 1));
  return fminf(scale, TENNIS_FASTEST_SPEED / MANY_BALL_TOP_SPEED);
}

float tennis_top_speed(const struct tennis_game *game) {
  const float base = game->ball_count <= 1 ? TOP_SPEED
    : game->ball_count == 2 ? TWO_BALL_TOP_SPEED : MANY_BALL_TOP_SPEED;
  return fminf(base * speed_share() * tennis_speed_scale(game->match), TENNIS_FASTEST_SPEED);
}

int tennis_ball_in_play(const struct tennis_ball *ball) {
  return ball->away_ms <= 0 && ball->serve_wait_ms <= 0;
}

float tennis_computer_skill(const struct tennis_game *game) {
  const int match_points = (game->match - 1) * COMPUTER_SKILL_POINTS_PER_MATCH;
  const int points = game->points_played > match_points ? game->points_played : match_points;
  const float learned = (float)points / COMPUTER_SKILL_POINTS;
  if (game_difficulty_easy()) return fminf(learned, EASY_SKILL_MOST);
  if (game_difficulty_hard()) return fminf(HARD_SKILL_FIRST + learned, 1.0f);
  return fminf(learned, 1.0f);
}

float tennis_computer_speed(const struct tennis_game *game) {
  return blend(COMPUTER_EASY_SPEED, COMPUTER_HARD_SPEED, tennis_computer_skill(game));
}

int tennis_computer_reaction_ms(const struct tennis_game *game) {
  return (int)lroundf(blend(COMPUTER_EASY_REACTION_MS, 0, tennis_computer_skill(game)));
}

float tennis_slice_curvature(void) {
  const float court = TENNIS_WIDTH - 2 * (TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH) -
    TENNIS_BALL_SIZE;
  return TENNIS_SLICE_SLOPE_GAIN / court;
}

float tennis_ball_height(const struct tennis_ball *ball) {
  float height;
  int bounces;
  follow_flight(ball, &height, &bounces);
  return height;
}

int tennis_ball_bounces(const struct tennis_ball *ball) {
  float height;
  int bounces;
  follow_flight(ball, &height, &bounces);
  return bounces;
}

int tennis_ball_size_step(float height) {
  const float share = fminf(fmaxf(height / TENNIS_ARC_PEAK, 0.0f), 1.0f);
  return (int)lroundf(share * (TENNIS_BALL_SIZE_STEPS - 1));
}

float tennis_ball_size_scale(int step) {
  return 1.0f + (TENNIS_ARC_TOP_SCALE - 1.0f) * (float)step / (TENNIS_BALL_SIZE_STEPS - 1);
}

static void begin_match(struct tennis_game *game) {
  game->ball_count = tennis_match_balls(game->match);
  game->scores[TENNIS_PLAYER] = 0;
  game->scores[TENNIS_COMPUTER] = 0;
  game->over = 0;
  game->smashes_used = 0;
  game->since_serve_ms = TENNIS_SERVE_GAP_MS;
  game->computer_y = (TENNIS_HEIGHT - TENNIS_PADDLE_HEIGHT) / 2;
  for (int i = 0; i < TENNIS_BALLS_MAX; i++) {
    const int to_player = i % 2 || game_difficulty_easy();
    const enum tennis_side towards = to_player ? TENNIS_PLAYER : TENNIS_COMPUTER;
    serve(game, i, towards, TENNIS_SERVE_WAIT_MS + i * TENNIS_SERVE_GAP_MS);
  }
}

static void serve(struct tennis_game *game, int index, enum tennis_side towards, int wait_ms) {
  struct tennis_ball *ball = &game->balls[index];
  ball->x = (TENNIS_WIDTH - TENNIS_BALL_SIZE) / 2;
  ball->y = (TENNIS_HEIGHT - TENNIS_BALL_SIZE) / 2;
  const float direction = towards == TENNIS_PLAYER ? -1.0f : 1.0f;
  const int turn = game->scores[0] + game->scores[1] + index;
  const float slope = turn % 2 ? SERVE_SLOPE : -SERVE_SLOPE;
  const float speed = SERVE_SPEED * speed_share() * tennis_speed_scale(game->match);
  ball->speed_x = direction * speed;
  ball->speed_y = slope * speed;
  ball->away_ms = 0;
  ball->serve_wait_ms = wait_ms;
  ball->rally = 0;
  ball->flat_speed = speed * sqrtf(1.0f + slope * slope);
  ball->power = 0;
  ball->curve_direction = 0;
  ball->flight_ms = 0;
  ball->misread = 0;
  if (towards == TENNIS_COMPUTER) read_ball(game, ball);
}

static int clear_serve_wait(const struct tennis_game *game, int index) {
  int wait_ms = TENNIS_SERVE_WAIT_MS;
  int clash = 0;
  for (int tries = 0; tries <= TENNIS_BALLS_MAX; tries++) {
    if (!find_clashing_serve(game, index, wait_ms, &clash)) return wait_ms;
    wait_ms = clash + TENNIS_SERVE_GAP_MS;
  }
  return wait_ms;
}

static int find_clashing_serve(const struct tennis_game *game, int index, int wait_ms, int *clash) {
  *clash = -game->since_serve_ms;
  if (wait_ms + game->since_serve_ms < TENNIS_SERVE_GAP_MS) return 1;
  for (int i = 0; i < game->ball_count; i++) {
    const struct tennis_ball *other = &game->balls[i];
    const int waiting = other->away_ms <= 0 && other->serve_wait_ms > 0;
    if (i == index || !waiting) continue;
    *clash = other->serve_wait_ms;
    if (abs(other->serve_wait_ms - wait_ms) < TENNIS_SERVE_GAP_MS) return 1;
  }
  return 0;
}

static enum tennis_event advance_step(struct tennis_game *game, float seconds) {
  move_paddles(game, seconds);
  game->since_serve_ms += (int)lroundf(seconds * 1000.0f);
  enum tennis_event loudest = TENNIS_NOTHING;
  for (int i = 0; i < game->ball_count && !game->over; i++) {
    const enum tennis_event event = advance_ball(game, i, seconds);
    if (event > loudest) loudest = event;
  }
  return loudest;
}

static enum tennis_event advance_ball(struct tennis_game *game, int index, float seconds) {
  struct tennis_ball *ball = &game->balls[index];
  if (ball->away_ms > 0) return travel_away(game, index, seconds);
  if (ball->serve_wait_ms > 0) {
    ball->serve_wait_ms -= (int)lroundf(seconds * 1000.0f);
    if (ball->serve_wait_ms > 0) return TENNIS_NOTHING;
    game->since_serve_ms = 0;
    if (game_difficulty_easy()) aim_serve_at_player(game, ball);
    return TENNIS_NOTHING;
  }
  ball->flight_ms += (int)lroundf(seconds * 1000.0f);
  curve_ball(ball, seconds);
  ball->x += ball->speed_x * seconds;
  ball->y += ball->speed_y * seconds;
  enum tennis_event event = TENNIS_NOTHING;
  if (ball->y < 0 || ball->y > TENNIS_HEIGHT - TENNIS_BALL_SIZE) {
    ball->y = ball->y < 0 ? -ball->y : 2 * (TENNIS_HEIGHT - TENNIS_BALL_SIZE) - ball->y;
    ball->speed_y = -ball->speed_y;
    ball->curve_direction = -ball->curve_direction;
    event = TENNIS_WALL;
  }
  const float player_face = TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH;
  const float computer_face = TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH;
  if (ball->speed_x < 0 && ball->x <= player_face && ball->x > TENNIS_PADDLE_INSET &&
    meets_paddle(ball, game->player_y, player_reach())) {
    ball->x = player_face;
    bounce_off(game, ball, game->player_y, 1.0f);
    game->last_hit = TENNIS_PLAYER;
    return shape_player_hit(game, ball) ? TENNIS_SMASH : TENNIS_HIT;
  }
  if (ball->speed_x > 0 && ball->x + TENNIS_BALL_SIZE >= computer_face &&
    ball->x + TENNIS_BALL_SIZE < TENNIS_WIDTH - TENNIS_PADDLE_INSET &&
    meets_paddle(ball, game->computer_y, 0.0f)) {
    ball->x = computer_face - TENNIS_BALL_SIZE;
    bounce_off(game, ball, game->computer_y, -1.0f);
    game->last_hit = TENNIS_COMPUTER;
    return TENNIS_HIT;
  }
  if (ball->x + TENNIS_BALL_SIZE < 0) return score(game, index, TENNIS_COMPUTER);
  if (ball->x > TENNIS_WIDTH) return score(game, index, TENNIS_PLAYER);
  return event;
}

static enum tennis_event travel_away(struct tennis_game *game, int index, float seconds) {
  struct tennis_ball *ball = &game->balls[index];
  ball->x += ball->speed_x * seconds;
  ball->y += ball->speed_y * seconds;
  ball->away_ms -= (int)lroundf(seconds * 1000.0f);
  if (ball->away_ms > 0) return TENNIS_NOTHING;
  ball->away_ms = 0;
  serve(game, index, ball->serving_to, clear_serve_wait(game, index));
  return TENNIS_SERVE;
}

static void move_paddles(struct tennis_game *game, float seconds) {
  move_player(game, seconds);
  move_computer(game, seconds);
}

static void move_computer(struct tennis_game *game, float seconds) {
  const int target = nearest_incoming(game);
  const struct tennis_ball *ball = &game->balls[target < 0 ? 0 : target];
  const float ball_centre = ball->y + TENNIS_BALL_SIZE / 2;
  const float wanted = target >= 0 ? ball_centre + ball->misread - TENNIS_PADDLE_HEIGHT / 2
    : (TENNIS_HEIGHT - TENNIS_PADDLE_HEIGHT) / 2;
  const float bounded = wanted < 0 ? 0 : wanted > TENNIS_HEIGHT - TENNIS_PADDLE_HEIGHT
    ? TENNIS_HEIGHT - TENNIS_PADDLE_HEIGHT : wanted;
  if (target >= 0 && ball->flight_ms < tennis_computer_reaction_ms(game)) return;
  const float speed = tennis_computer_speed(game) + COMPUTER_PADDLE_GAIN * (float)ball->rally;
  const float most = speed * tennis_speed_scale(game->match) * seconds;
  game->computer_y = approach(game->computer_y, bounded, most);
}

static void move_player(struct tennis_game *game, float seconds) {
  const float from = game->player_y;
  game->player_y = glide(game->player_y, game->player_target, seconds);
  const int ms = (int)lroundf(seconds * 1000.0f);
  if (game->swing_ms < TENNIS_SWING_REST_MS) game->swing_ms += ms;
  if (fabsf(game->player_y - from) <= MOVE_NOISE) {
    if (game->player_still_ms < TENNIS_SLICE_MOVE_MS) game->player_still_ms += ms;
    return;
  }
  game->player_still_ms = 0;
  game->player_move_direction = game->player_y > from ? 1 : -1;
}

static void curve_ball(struct tennis_ball *ball, float seconds) {
  if (!ball->curve_direction) return;
  const float pull = tennis_slice_curvature() * ball->speed_x * ball->speed_x;
  ball->speed_y += (float)ball->curve_direction * pull * seconds;
}

static int shape_player_hit(struct tennis_game *game, struct tennis_ball *ball) {
  if (game->player_still_ms < TENNIS_SLICE_MOVE_MS) {
    ball->curve_direction = game->player_move_direction;
  }
  if (game->swing_ms > TENNIS_SWING_WINDOW_MS || !tennis_smashes_left(game)) return 0;
  return smash(game, ball);
}

static int smash(struct tennis_game *game, struct tennis_ball *ball) {
  const float scale = ball->flat_speed * TENNIS_POWER_GAIN / hypotf(ball->speed_x, ball->speed_y);
  ball->speed_x *= scale;
  ball->speed_y *= scale;
  ball->power = 1;
  game->smashes_used++;
  return 1;
}

static int nearest_incoming(const struct tennis_game *game) {
  const float computer_face = TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH;
  int nearest = -1;
  int passed = -1;
  float soonest = 0;
  for (int i = 0; i < game->ball_count; i++) {
    const struct tennis_ball *ball = &game->balls[i];
    if (!tennis_ball_in_play(ball) || ball->speed_x <= 0) continue;
    const float seconds = (computer_face - ball->x - TENNIS_BALL_SIZE) / ball->speed_x;
    if (seconds < 0 && passed < 0) passed = i;
    if (seconds < 0 || (nearest >= 0 && seconds >= soonest)) continue;
    nearest = i;
    soonest = seconds;
  }
  return nearest >= 0 ? nearest : passed;
}

static float clamp_travel(float top) {
  return top < 0 ? 0 : top > tennis_travel() ? tennis_travel() : top;
}

static float blend(float from, float to, float share) {
  return from + (to - from) * share;
}

static float approach(float now, float target, float most) {
  if (target > now + most) return now + most;
  if (target < now - most) return now - most;
  return target;
}

static float glide(float now, float target, float seconds) {
  const float eased = fabsf(target - now) * (1.0f - expf(-seconds / GLIDE_SECONDS));
  return approach(now, target, fmaxf(eased, GLIDE_LEAST_SPEED * seconds));
}

static float player_reach(void) {
  return game_difficulty_easy() ? EASY_PADDLE_REACH : 0.0f;
}

static int meets_paddle(const struct tennis_ball *ball, float paddle_y, float reach) {
  return ball->y + TENNIS_BALL_SIZE >= paddle_y - reach &&
    ball->y <= paddle_y + TENNIS_PADDLE_HEIGHT + reach;
}

static void bounce_off(struct tennis_game *game, struct tennis_ball *ball, float paddle_y,
  float direction) {
  const int shaped = ball->power || ball->curve_direction;
  const float before = shaped ? ball->flat_speed : hypotf(ball->speed_x, ball->speed_y);
  const float gain = game_difficulty_pick(EASY_SPEED_GAIN, SPEED_GAIN, HARD_SPEED_GAIN);
  const float speed = fminf(before * gain, tennis_top_speed(game));
  ball->flat_speed = speed;
  ball->power = 0;
  ball->curve_direction = 0;
  ball->flight_ms = 0;
  const float ball_centre = ball->y + TENNIS_BALL_SIZE / 2;
  const float offset = ball_centre - (paddle_y + TENNIS_PADDLE_HEIGHT / 2);
  const float slope = STEEPEST_SLOPE * offset / (TENNIS_PADDLE_HEIGHT / 2 + TENNIS_BALL_SIZE / 2);
  const float across = speed / sqrtf(1.0f + slope * slope);
  ball->speed_x = direction * across;
  ball->speed_y = slope * across;
  ball->rally++;
  if (direction > 0) read_ball(game, ball);
}

static enum tennis_event score(struct tennis_game *game, int index, enum tennis_side scorer) {
  game->scores[scorer]++;
  game->points_played++;
  game->smashes_used = 0;
  game->last_point = scorer;
  if (scorer == TENNIS_PLAYER) game->run_points++;
  if (!game_difficulty_free_play() && game->scores[scorer] >= TENNIS_WINNING_SCORE) {
    game->over = 1;
    game->winner = scorer;
    return TENNIS_WON;
  }
  struct tennis_ball *ball = &game->balls[index];
  const int to_player = scorer == TENNIS_COMPUTER || game_difficulty_easy();
  ball->serving_to = to_player ? TENNIS_PLAYER : TENNIS_COMPUTER;
  ball->away_ms = TENNIS_AWAY_MS;
  return TENNIS_POINT;
}

static void follow_flight(const struct tennis_ball *ball, float *height, int *bounces) {
  const struct tennis_flight flight = plan_flight(ball);
  const float centre = ball->x + TENNIS_BALL_SIZE / 2;
  const float travelled = fmaxf(flight.direction * (centre - flight.start), 0.0f);
  *bounces = 0;
  if (travelled < flight.first) {
    *height = lob_height(flight.peak, flight.first, travelled);
    return;
  }
  float from = flight.first;
  float rise = flight.bounce_peak;
  float span = hop_span(&flight);
  *bounces = 1;
  while (travelled >= from + span) {
    from += span;
    rise *= TENNIS_ARC_BOUNCE_KEEP;
    span *= sqrtf(TENNIS_ARC_BOUNCE_KEEP);
    if (rise < 1.0f) {
      *height = 0;
      return;
    }
    (*bounces)++;
  }
  *height = hop_height(rise, span, travelled - from);
}

static struct tennis_flight plan_flight(const struct tennis_ball *ball) {
  const float direction = ball->speed_x < 0 ? -1.0f : 1.0f;
  const float half = TENNIS_BALL_SIZE / 2;
  const float player_contact = TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH + half;
  const float computer_contact = TENNIS_WIDTH - TENNIS_PADDLE_INSET - TENNIS_PADDLE_WIDTH - half;
  const int serve = ball->rally == 0;
  const float start = serve ? TENNIS_WIDTH / 2 : direction > 0 ? player_contact : computer_contact;
  const float contact = direction > 0 ? computer_contact : player_contact;
  const float peak = serve ? TENNIS_ARC_SERVE_PEAK : ball->power ? TENNIS_ARC_POWER_PEAK
    : TENNIS_ARC_PEAK;
  return (struct tennis_flight){
    .start = start,
    .direction = direction,
    .first = fabsf(first_bounce_x(ball, direction) - start),
    .reach = fabsf(contact - start),
    .peak = peak,
    .bounce_peak = ball->power ? TENNIS_ARC_POWER_BOUNCE_PEAK : TENNIS_ARC_BOUNCE_PEAK,
  };
}

static float first_bounce_x(const struct tennis_ball *ball, float direction) {
  const float net = TENNIS_WIDTH / 2;
  const float baseline = direction > 0 ? TENNIS_WIDTH - TENNIS_COURT_EDGE : TENNIS_COURT_EDGE;
  const float depth = ball->rally == 0 ? TENNIS_ARC_SERVE_DEPTH
    : ball->power ? TENNIS_ARC_POWER_DEPTH : TENNIS_ARC_DEPTH;
  return net + (baseline - net) * depth;
}

static float lob_height(float peak, float length, float travelled) {
  const float rise_share = sqrtf((peak - TENNIS_ARC_REACH_HEIGHT) / peak);
  const float top_at = length * rise_share / (1.0f + rise_share);
  const float fall = length - top_at;
  const float from_top = travelled - top_at;
  return fmaxf(peak - peak * from_top * from_top / (fall * fall), 0.0f);
}

static float hop_span(const struct tennis_flight *flight) {
  const float past_top = (1.0f + sqrtf(1.0f - TENNIS_ARC_REACH_HEIGHT / flight->bounce_peak)) / 2;
  return (flight->reach - flight->first) / past_top;
}

static float hop_height(float rise, float span, float travelled) {
  const float share = travelled / span;
  return fmaxf(4.0f * rise * share * (1.0f - share), 0.0f);
}

static void aim_serve_at_player(const struct tennis_game *game, struct tennis_ball *ball) {
  if (ball->speed_x >= 0) return;
  const int turn = game->scores[0] + game->scores[1] + (int)(ball - game->balls);
  const float offset = turn % 2 ? EASY_SERVE_OFFSET : -EASY_SERVE_OFFSET;
  const float paddle_middle = game->player_target + TENNIS_PADDLE_HEIGHT / 2;
  const float target = paddle_middle - TENNIS_BALL_SIZE / 2 + offset;
  const float across = ball->x - (TENNIS_PADDLE_INSET + TENNIS_PADDLE_WIDTH);
  const float slope = fmaxf(fminf((target - ball->y) / across, EASY_SERVE_STEEPEST),
    -EASY_SERVE_STEEPEST);
  const float speed = ball->flat_speed;
  const float speed_x = speed / sqrtf(1.0f + slope * slope);
  ball->speed_x = -speed_x;
  ball->speed_y = slope * speed_x;
}

static float speed_share(void) {
  return game_difficulty_pick(EASY_SPEED_SHARE, 1.0f, HARD_SPEED_SHARE);
}

static void read_ball(struct tennis_game *game, struct tennis_ball *ball) {
  const float noise = game_difficulty_pick(24.0f, 12.0f, 5.0f);
  const float chance = game_difficulty_pick(0.22f, 0.08f, 0.03f);
  const uint32_t roll = next_random(game);
  const float share = (float)(roll % 1000u) / 1000.0f;
  const float side = roll & 0x10000u ? 1.0f : -1.0f;
  const int misread = (float)((roll >> 17) % 1000u) < chance * 1000.0f;
  if (!misread) {
    ball->misread = (share * 2.0f - 1.0f) * noise;
    return;
  }
  const float past_edge = TENNIS_PADDLE_HEIGHT / 2 + MISREAD_FIRST + share * MISREAD_SPREAD;
  ball->misread = side * past_edge;
  game->misreads++;
}

static uint32_t next_random(struct tennis_game *game) {
  uint32_t value = game->random ? game->random : FIRST_RANDOM;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  game->random = value;
  return value;
}
