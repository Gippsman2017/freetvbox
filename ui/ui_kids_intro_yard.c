#include <math.h>
#include "ui_kids_intro_scene.h"

#define SKIP_FLOOR 500.0f
#define SKIP_BEGINS 0.4f
#define SKIP_SPEED 1.9f
#define SKIP_RUSH 0.85f
#define SKIP_TURNS 5
#define SKIP_TRIPS 1.95283f
#define SKIP_BONKS (SKIP_TRIPS + 0.15f)
#define SKIP_BURSTS (SKIP_BONKS + 0.05f)
#define SKIP_BEADS 25
#define BEAD_SIZE 17.0f

#define TUG_FLOOR 500.0f
#define TUG_ROPE_Y (TUG_FLOOR - 58)
#define TUG_MARK_X 760.0f
#define TUG_BRACES 1.56f
#define TUG_YANKS 1.92f
#define TUG_THICK 16.0f
#define TUG_TEAM 3
#define TUG_HEAVES 4

#define SWING_FLOOR 540.0f
#define SWING_PIN_Y 300.0f
#define SWING_ROPE 172.0f
#define SWING_SHOVES 1.76f
#define SWING_OFF 2.2f
#define SWING_TURNS 5
#define SWING_PUSHES 3
#define SWING_DUCKS 4

#define KITE_FLOOR 590.0f
#define KITE_LIFTS 1.0f
#define KITE_SNAPS 2.02f
#define KITE_BODY_WIDTH 112.0f
#define KITE_BODY_HEIGHT 92.0f
#define KITE_TAILS 5
#define JUST_BEFORE 0.001f

enum tug_id { ID_SPOT = ID_EXTRA, ID_ROPE, ID_LEFT_TAIL, ID_RIGHT_TAIL, ID_FLAG };
enum swing_id { ID_LEG = ID_EXTRA, ID_SWING_ROPE = ID_LEG + 2, ID_SEAT };
enum kite_id { ID_GROUND = ID_EXTRA, ID_STRING, ID_TAIL };

struct swing_seat {
  struct scene_point end;
  float degrees;
};

struct chained {
  float x;
  float bottom;
  float degrees;
};

static const struct scene_move tug_heaves[TUG_HEAVES] = {
  {0.48f, -62}, {0.78f, 84}, {1.08f, -96}, {1.36f, -156},
};
static const struct scene_move tug_efforts[TUG_HEAVES] = {
  {0.46f, 1}, {0.76f, -1}, {1.06f, 1}, {1.62f, 0.35f},
};
static const float tug_places[TUG_TEAM] = {290, 418, 546};
static const struct scene_move swing_turns[SWING_TURNS] = {
  {0.46f, -36}, {0.78f, 50}, {1.1f, -64}, {1.42f, 80}, {1.7f, -92},
};
static const struct scene_move swing_pushes[SWING_PUSHES] = {
  {0.46f, 24}, {1.1f, 34}, {SWING_SHOVES, 74},
};
static const struct scene_move swing_ducks[SWING_DUCKS] = {
  {0.78f, 0.34f}, {1.42f, 0.5f}, {1.93f, 0.56f}, {2.12f, 0.3f},
};
static const float kite_grabs[2] = {1.24f, 1.52f};

static float rope_turns(float t);
static struct ui_kids_shape rope_turner(int chip, float t);
static struct ui_kids_shape rope_jumper(int chip, float t);
static struct ui_kids_shape rope_crash(int chip, float t);
static struct scene_point rope_hand(int chip, float t);
static void add_rope(float t, struct ui_kids_frame *frame);
static float tug_pull(float t);
static float tug_effort(float t);
static float tug_shake(float t);
static struct ui_kids_shape tug_puller(int chip, float t);
static struct ui_kids_shape tug_white(float t);
static void tug_holds(float t, struct ui_kids_frame *frame);
static void tug_flies(float t, struct ui_kids_frame *frame);
static struct ui_kids_shape tug_spot(float share);
static struct ui_kids_shape tug_flag(struct scene_point centre, float degrees);
static float swing_angle(float t);
static struct swing_seat swing_seat_at(float t);
static struct ui_kids_shape swing_rider(float t, float size);
static struct ui_kids_shape swing_pusher(float t);
static struct ui_kids_shape swing_watcher(float t, float ducked);
static float swing_ducked(float t);
static void add_swing_frame(float t, struct ui_kids_frame *frame);
static void swing_plays(float t, struct ui_kids_frame *frame);
static void swing_lands(float t, struct ui_kids_frame *frame);
static struct scene_point kite_sky(float t);
static float kite_rise(float t);
static float kite_run(float t);
static struct chained kite_chain(float t, int link);
static struct ui_kids_shape kite_flier(float t);
static struct ui_kids_shape kite_blue(float t);
static struct ui_kids_shape kite_joiner(int chip, float t);
static struct ui_kids_shape kite_tail(float t, float side, int piece);
static struct ui_kids_shape kite_ground(float share);
static struct ui_kids_shape kite_string(const struct ui_kids_shape *flier,
  const struct ui_kids_shape *body, float share);
static void kite_flies(float t, struct ui_kids_frame *frame);
static void kite_falls(float t, struct ui_kids_frame *frame);
static float slow_start(float share);

void scene_skipping_rope(float t, struct ui_kids_frame *frame) {
  const int tripped = t >= SKIP_TRIPS;
  const int rope_behind = tripped || sinf(rope_turns(t) * 2 * SCENE_PI) > 0;
  static const int order[UI_KIDS_INTRO_CHIPS] = {BLUE_CHIP, WHITE_CHIP, ORANGE_CHIP, YELLOW_CHIP};
  if (rope_behind) add_rope(t, frame);
  for (int i = 0; i < UI_KIDS_INTRO_CHIPS; i++) {
    const int chip = order[i];
    const int turns_rope = chip == BLUE_CHIP || chip == WHITE_CHIP;
    if (tripped) scene_add_box(frame, rope_crash(chip, t));
    else scene_add_box(frame, turns_rope ? rope_turner(chip, t) : rope_jumper(chip, t));
  }
  if (!rope_behind) add_rope(t, frame);
}

static float rope_turns(float t) {
  const float since = t - SKIP_BEGINS;
  return since < 0 ? 0 : SKIP_SPEED * since + SKIP_RUSH * since * since;
}

static struct ui_kids_shape rope_turner(int chip, float t) {
  const int white = chip == WHITE_CHIP;
  const float wild = scene_span(t, SKIP_BEGINS, SKIP_TRIPS, scene_linear);
  const float swing = cosf((rope_turns(t) - 0.08f) * 2 * SCENE_PI) *
    scene_span(t, SKIP_BEGINS, SKIP_BEGINS + 0.2f, scene_linear);
  const float lifted = white ? 62 * wild * fmaxf(0, -swing) : 0;
  return scene_standing(chip, (struct scene_point){white ? 1010 : 270, SKIP_FLOOR - lifted}, 98,
    130, (white ? 0.8f : 1) * scene_pop(t, 0.03f + (float)chip * 0.02f), 0.13f * swing,
    (white ? 1 : -1) * (5 + 7 * wild));
}

static struct ui_kids_shape rope_jumper(int chip, float t) {
  const float later = (float)(chip - 1);
  const float phase = rope_turns(t - later * 0.012f);
  const float nearest = floorf(phase + 0.5f);
  const int begun = t > SKIP_BEGINS;
  const int jumps = nearest > 0 && nearest < SKIP_TURNS && begun;
  const float up = jumps ? scene_arc(scene_clamp((phase - nearest + 0.3f) / 0.6f)) : 0;
  const float bend = scene_arc(scene_clamp((fabsf(phase - nearest) - 0.26f) / 0.14f));
  const float crouch = begun ? (0.07f + 0.15f * bend) * fmaxf(0, 1 - up * 4) : 0;
  return scene_standing(chip, (struct scene_point){scene_row[chip], SKIP_FLOOR - 78 * up}, 104,
    112, scene_pop(t, 0.1f + later * 0.06f), crouch - 0.08f * up, 0);
}

static struct ui_kids_shape rope_crash(int chip, float t) {
  static const float seconds[UI_KIDS_INTRO_CHIPS] = {0.26f, 0.32f, 0.36f, 0.28f};
  static const float lifts[UI_KIDS_INTRO_CHIPS] = {80, 190, 220, 100};
  static const float spins[UI_KIDS_INTRO_CHIPS] = {0, -360, 360, 0};
  const int outer = chip == BLUE_CHIP || chip == WHITE_CHIP;
  const float side = chip < 2 ? -1 : 1;
  const float share = scene_span(t, SKIP_TRIPS, SKIP_BONKS, scene_ease_in);
  const float squeeze = scene_span(t, SKIP_BONKS - 0.02f, SKIP_BURSTS, scene_ease_out);
  struct ui_kids_shape pose = outer ? rope_turner(chip, SKIP_TRIPS)
    : rope_jumper(chip, SKIP_TRIPS);
  if (outer) {
    pose.x = scene_mix(pose.x, SCENE_CENTRE_X + side * 142, share);
    pose.y -= 26 * scene_arc(share);
    pose.degrees = scene_mix(pose.degrees, -side * 24, share);
    pose.width *= 1 - 0.16f * squeeze;
  } else {
    pose.x = scene_mix(pose.x, SCENE_CENTRE_X + side * (57 - 14 * squeeze), share);
    pose.y -= pose.height * 0.15f * squeeze;
    pose.degrees = side * 12 * scene_arc(share);
    pose.width *= 1 - 0.26f * squeeze;
    pose.height *= 1 + 0.3f * squeeze;
  }
  pose.corner = CHIP_CORNER;
  if (t < SKIP_BURSTS) return pose;
  return scene_on_the_way_home(chip, t, &pose, &(struct scene_way){SKIP_BURSTS,
    SKIP_BURSTS + seconds[chip], lifts[chip], spins[chip]});
}

static struct scene_point rope_hand(int chip, float t) {
  const float inwards = chip == WHITE_CHIP ? -48 : 58;
  if (t >= SKIP_TRIPS) {
    const struct ui_kids_shape crash = rope_crash(chip, t);
    return (struct scene_point){crash.x + inwards, crash.y + 20};
  }
  const struct ui_kids_shape turner = rope_turner(chip, t);
  return (struct scene_point){turner.x + inwards,
    turner.y + 8 + 12 * cosf(rope_turns(t) * 2 * SCENE_PI)};
}

static void add_rope(float t, struct ui_kids_frame *frame) {
  const float reach = scene_span(t, 0.26f, SKIP_BEGINS, scene_ease_out);
  if (reach <= 0.02f || t >= SKIP_BONKS) return;
  const struct scene_point left = rope_hand(BLUE_CHIP, t);
  const struct scene_point right = rope_hand(WHITE_CHIP, t);
  const float turn = cosf(rope_turns(fminf(t, SKIP_TRIPS)) * 2 * SCENE_PI);
  const float slack = 60 * scene_span(t, SKIP_TRIPS, SKIP_BONKS, scene_linear);
  const float depth = turn * (turn > 0 ? 78 : 215) - slack;
  for (int i = 0; i < SKIP_BEADS; i++) {
    const float even = (float)i / (SKIP_BEADS - 1);
    const float along = even < 0.5f ? even * reach : 1 - (1 - even) * reach;
    const float bend = powf(fmaxf(0, sinf(SCENE_PI * along)), 0.8f);
    scene_add_box(frame, (struct ui_kids_shape){.id = ID_EXTRA + i,
      .x = scene_mix(left.x, right.x, along), .y = scene_mix(left.y, right.y, along) + bend * depth,
      .width = BEAD_SIZE, .height = BEAD_SIZE, .corner = BEAD_SIZE / 2,
      .colour = scene_colours[WHITE_CHIP]});
  }
}

void scene_tug_of_war(float t, struct ui_kids_frame *frame) {
  if (t < TUG_YANKS) tug_holds(t, frame);
  else tug_flies(t, frame);
}

static float tug_pull(float t) {
  return scene_track(t, tug_heaves, TUG_HEAVES, 3.4f, 0.5f) +
    22 * scene_span(t, TUG_BRACES, TUG_YANKS - 0.05f, scene_ease_both);
}

static float tug_effort(float t) {
  return scene_track(t, tug_efforts, TUG_HEAVES, 3.6f, 0.5f);
}

static float tug_shake(float t) {
  if (t >= TUG_YANKS) return 0;
  return 3.2f * sinf(t * 88) * scene_span(t, TUG_BRACES, TUG_YANKS - 0.1f, scene_linear);
}

static struct ui_kids_shape tug_puller(int chip, float t) {
  const float behind = (float)(TUG_TEAM - 1 - chip);
  const float ready = scene_span(t, 0.3f, 0.45f, scene_linear);
  const struct scene_point foot = {tug_places[chip] + tug_pull(t - behind * 0.02f) + tug_shake(t),
    TUG_FLOOR};
  return scene_standing(chip, foot, 90, 126, scene_pop(t, 0.03f + (float)chip * 0.05f),
    0.05f * tug_effort(t), -13 * ready - 13 * tug_effort(t - behind * 0.03f));
}

static struct ui_kids_shape tug_white(float t) {
  const float ready = scene_span(t, 0.3f, 0.45f, scene_linear);
  const float braced = scene_span(t, TUG_BRACES, TUG_BRACES + 0.15f, scene_ease_both);
  const float pulls = scene_span(t, TUG_BRACES, TUG_BRACES + 0.15f, scene_linear);
  const float lean = 24 * ready - 10 * tug_effort(t) * (1 - pulls) + 7 * braced;
  const float dug_in = 0.1f * ready * (1 - braced) +
    0.26f * scene_span(t, TUG_BRACES, TUG_BRACES + 0.2f, scene_ease_both);
  return scene_standing(WHITE_CHIP, (struct scene_point){955 + tug_pull(t) - tug_shake(t),
    TUG_FLOOR}, 92, 122, 0.8f * scene_pop(t, 0.16f), dug_in, lean);
}

static void tug_holds(float t, struct ui_kids_frame *frame) {
  const float held = scene_span(t, 0.3f, 0.44f, scene_ease_out);
  const struct ui_kids_shape white = tug_white(t);
  const struct ui_kids_shape blue = tug_puller(BLUE_CHIP, t);
  const uint32_t colour = scene_colours[WHITE_CHIP];
  scene_add_box(frame, tug_spot(held));
  if (held > 0.02f) {
    scene_add_box(frame, scene_line(ID_ROPE, (struct scene_point){white.x, TUG_ROPE_Y},
      (struct scene_point){blue.x, TUG_ROPE_Y}, TUG_THICK, colour, held));
    scene_add_box(frame, scene_line(ID_LEFT_TAIL, (struct scene_point){blue.x - 20, TUG_ROPE_Y},
      (struct scene_point){blue.x - 96, TUG_FLOOR - 8}, TUG_THICK, colour, held));
    scene_add_box(frame, scene_line(ID_RIGHT_TAIL, (struct scene_point){white.x + 20, TUG_ROPE_Y},
      (struct scene_point){white.x + 92, TUG_FLOOR - 8}, TUG_THICK, colour, held));
  }
  if (held > 0.9f) {
    scene_add_box(frame, tug_flag((struct scene_point){TUG_MARK_X + tug_pull(t), TUG_ROPE_Y + 20},
      -11 * tug_effort(t)));
  }
  for (int chip = 0; chip < TUG_TEAM; chip++) scene_add_box(frame, tug_puller(chip, t));
  scene_add_box(frame, white);
}

static void tug_flies(float t, struct ui_kids_frame *frame) {
  static const float seconds[TUG_TEAM] = {0.52f, 0.45f, 0.38f};
  static const float lifts[TUG_TEAM] = {250, 210, 165};
  const float whip = 1 - scene_span(t, TUG_YANKS, TUG_YANKS + 0.16f, scene_ease_in);
  const float home_at = TUG_YANKS + 0.2f;
  const uint32_t colour = scene_colours[WHITE_CHIP];
  struct ui_kids_shape white = tug_white(TUG_YANKS - JUST_BEFORE);
  if (t < home_at) {
    white.x = scene_mix(white.x, scene_row[WHITE_CHIP],
      scene_span(t, TUG_YANKS, TUG_YANKS + 0.1f, scene_ease_out));
    white.degrees = scene_mix(white.degrees, 34,
      scene_span(t, TUG_YANKS, TUG_YANKS + 0.06f, scene_ease_out));
  } else {
    white.x = scene_row[WHITE_CHIP];
    white.degrees = 34;
    white = scene_on_the_way_home(WHITE_CHIP, t, &white,
      &(struct scene_way){home_at, TUG_YANKS + 0.44f, 70, 0});
  }
  if (whip > 0.02f) {
    const float far = tug_puller(BLUE_CHIP, TUG_YANKS - JUST_BEFORE).x - 74;
    const float thrown = scene_arc(1 - whip);
    scene_add_box(frame, tug_spot(whip));
    scene_add_box(frame, scene_line(ID_RIGHT_TAIL, (struct scene_point){white.x + 20, TUG_ROPE_Y},
      (struct scene_point){white.x + 92, TUG_FLOOR - 8}, TUG_THICK, colour, whip));
    scene_add_box(frame, scene_line(ID_ROPE, (struct scene_point){white.x, TUG_ROPE_Y},
      (struct scene_point){far, TUG_ROPE_Y - 90 * thrown}, TUG_THICK, colour, whip));
    scene_add_box(frame, tug_flag((struct scene_point){
      scene_mix(white.x, TUG_MARK_X + tug_pull(TUG_YANKS), whip),
      TUG_ROPE_Y + 20 - 60 * thrown}, -80 * (1 - whip)));
  }
  for (int chip = 0; chip < TUG_TEAM; chip++) {
    const struct ui_kids_shape from = tug_puller(chip, TUG_YANKS - JUST_BEFORE);
    const float leaves = TUG_YANKS + (float)(TUG_TEAM - 1 - chip) * 0.025f;
    scene_add_box(frame, scene_on_the_way_home(chip, t, &from,
      &(struct scene_way){leaves, TUG_YANKS + seconds[chip], lifts[chip], 360}));
  }
  scene_add_box(frame, white);
}

static struct ui_kids_shape tug_spot(float share) {
  return (struct ui_kids_shape){.id = ID_SPOT, .x = TUG_MARK_X, .y = TUG_FLOOR + 24, .width = 16,
    .height = 48 * share, .corner = 8, .colour = scene_colours[BLUE_CHIP]};
}

static struct ui_kids_shape tug_flag(struct scene_point centre, float degrees) {
  return (struct ui_kids_shape){.id = ID_FLAG, .x = centre.x, .y = centre.y, .width = 38,
    .height = 52, .corner = 6, .degrees = degrees, .colour = scene_colours[ORANGE_CHIP]};
}

void scene_swing(float t, struct ui_kids_frame *frame) {
  add_swing_frame(t, frame);
  if (t < SWING_OFF) swing_plays(t, frame);
  else swing_lands(t, frame);
}

static float swing_angle(float t) {
  if (t >= SWING_SHOVES) {
    return -92 + 510 * powf(scene_span(t, SWING_SHOVES, SWING_OFF, scene_linear), 1.25f);
  }
  if (t <= swing_turns[0].at) return swing_turns[0].to;
  for (int i = 1; i < SWING_TURNS; i++) {
    const struct scene_move *from = &swing_turns[i - 1];
    const struct scene_move *to = &swing_turns[i];
    if (t >= to->at) continue;
    const float share = (t - from->at) / (to->at - from->at);
    return scene_mix(from->to, to->to, 0.5f - 0.5f * cosf(SCENE_PI * share));
  }
  return swing_turns[SWING_TURNS - 1].to;
}

static struct swing_seat swing_seat_at(float t) {
  const float angle = swing_angle(t);
  return (struct swing_seat){{SCENE_CENTRE_X + SWING_ROPE * scene_sine(angle),
    SWING_PIN_Y + SWING_ROPE * scene_cosine(angle)}, -angle};
}

static struct ui_kids_shape swing_rider(float t, float size) {
  const struct swing_seat seat = swing_seat_at(t);
  return (struct ui_kids_shape){.id = ID_CHIP + WHITE_CHIP,
    .x = seat.end.x + scene_sine(seat.degrees) * 38,
    .y = seat.end.y - scene_cosine(seat.degrees) * 38, .width = CHIP_WIDTH * size,
    .height = CHIP_HEIGHT * size, .corner = 9, .degrees = seat.degrees,
    .colour = scene_colours[WHITE_CHIP]};
}

static struct ui_kids_shape swing_pusher(float t) {
  float lunge = 0;
  for (int i = 0; i < SWING_PUSHES; i++) {
    const float since = t - swing_pushes[i].at;
    lunge += swing_pushes[i].to * (scene_arc(scene_clamp((since + 0.06f) / 0.24f)) -
      0.45f * scene_arc(scene_clamp((since + 0.24f) / 0.18f)));
  }
  const float leap = 110 * scene_arc(scene_clamp((t - SWING_SHOVES + 0.1f) / 0.3f));
  const float crouch = 0.16f *
    scene_span(t, SWING_SHOVES - 0.2f, SWING_SHOVES - 0.1f, scene_linear) *
    (1 - scene_span(t, SWING_SHOVES - 0.1f, SWING_SHOVES - 0.04f, scene_linear));
  return scene_standing(BLUE_CHIP, (struct scene_point){scene_row[BLUE_CHIP] + lunge - 10,
    SWING_FLOOR - leap}, 98, 130, scene_pop(t, 0.12f), crouch, lunge * 0.2f);
}

static struct ui_kids_shape swing_watcher(float t, float ducked) {
  return scene_standing(YELLOW_CHIP, (struct scene_point){896, SWING_FLOOR}, 98, 130,
    scene_pop(t, 0.2f), fminf(0.42f, ducked), 0);
}

static float swing_ducked(float t) {
  float sum = 0;
  for (int i = 0; i < SWING_DUCKS; i++) {
    const float at = swing_ducks[i].at;
    sum += swing_ducks[i].to * scene_span(t, at - 0.14f, at - 0.04f, scene_ease_out) *
      (1 - scene_spring(t - at - 0.06f, 3.4f, 0.5f));
  }
  return sum;
}

static void add_swing_frame(float t, struct ui_kids_frame *frame) {
  const struct scene_point pin = {SCENE_CENTRE_X, SWING_PIN_Y};
  const float built = scene_span(t, 0.16f, 0.34f, scene_ease_settle) *
    (1 - scene_span(t, SWING_OFF, SWING_OFF + 0.14f, scene_ease_in));
  for (int i = 0; i < 2 && built > 0.02f; i++) {
    const struct scene_point foot = {pin.x + (i ? 118 : -118), SWING_FLOOR - 7};
    scene_add_box(frame, scene_line(ID_LEG + i, pin, foot, 14, scene_colours[ORANGE_CHIP], built));
  }
}

static void swing_plays(float t, struct ui_kids_frame *frame) {
  const struct scene_point pin = {SCENE_CENTRE_X, SWING_PIN_Y};
  const float born = scene_pop(t, 0.03f);
  const float small = scene_span(t, 0.14f, 0.3f, scene_ease_both);
  const float built = scene_span(t, 0.16f, 0.34f, scene_ease_settle);
  const struct swing_seat seat = swing_seat_at(t);
  scene_add_box(frame, (struct ui_kids_shape){.id = ID_CHIP + ORANGE_CHIP, .x = pin.x, .y = pin.y,
    .width = scene_mix(CHIP_WIDTH, 62, small) * born,
    .height = scene_mix(CHIP_HEIGHT, 40, small) * born, .corner = CHIP_CORNER,
    .colour = scene_colours[ORANGE_CHIP]});
  scene_add_box(frame, swing_pusher(t));
  scene_add_box(frame, swing_watcher(t, swing_ducked(t)));
  if (built > 0.3f) {
    scene_add_box(frame, scene_line(ID_SWING_ROPE, pin, seat.end, 9, scene_colours[WHITE_CHIP],
      built));
    scene_add_box(frame, (struct ui_kids_shape){.id = ID_SEAT, .x = seat.end.x, .y = seat.end.y,
      .width = 112 * built, .height = 14, .corner = 7, .degrees = seat.degrees,
      .colour = scene_colours[ORANGE_CHIP]});
  }
  scene_add_box(frame, swing_rider(t, 0.7f * scene_pop(t, 0.26f)));
}

static void swing_lands(float t, struct ui_kids_frame *frame) {
  const float before = SWING_OFF - JUST_BEFORE;
  const struct ui_kids_shape cap = {.x = SCENE_CENTRE_X, .y = SWING_PIN_Y, .width = 62,
    .height = 40};
  const struct ui_kids_shape pusher = swing_pusher(before);
  const struct ui_kids_shape watcher = swing_watcher(before, swing_ducked(t));
  struct ui_kids_shape rider = swing_rider(before, 0.7f);
  rider.degrees += 360;
  scene_add_box(frame, scene_on_the_way_home(ORANGE_CHIP, t, &cap,
    &(struct scene_way){SWING_OFF, SWING_OFF + 0.26f, 20, 0}));
  scene_add_box(frame, scene_on_the_way_home(BLUE_CHIP, t, &pusher,
    &(struct scene_way){SWING_OFF, SWING_OFF + 0.24f, 40, 0}));
  scene_add_box(frame, scene_on_the_way_home(YELLOW_CHIP, t, &watcher,
    &(struct scene_way){SWING_OFF + 0.02f, SWING_OFF + 0.3f, 50, 0}));
  scene_add_box(frame, scene_on_the_way_home(WHITE_CHIP, t, &rider,
    &(struct scene_way){SWING_OFF, SWING_OFF + 0.32f, 230, -360}));
}

void scene_kite(float t, struct ui_kids_frame *frame) {
  if (t < KITE_SNAPS) kite_flies(t, frame);
  else kite_falls(t, frame);
}

static struct scene_point kite_sky(float t) {
  const struct scene_move tugs[4] = {{kite_grabs[0], 26}, {kite_grabs[0] + 0.2f, 0},
    {kite_grabs[1], 30}, {kite_grabs[1] + 0.2f, -14}};
  const float up = scene_span(t, 0.28f, 0.98f, scene_ease_both);
  return (struct scene_point){
    scene_mix(385, 790, scene_span(t, 0.28f, 1.05f, scene_ease_in)) + 26 * sinf(t * 7.5f),
    scene_mix(465, 112, up) + 16 * sinf(t * 11) * up + scene_track(t, tugs, 4, 4, 0.4f)};
}

static float kite_rise(float t) {
  const struct scene_move dips[5] = {{kite_grabs[0] + 0.02f, -26}, {kite_grabs[0] + 0.14f, 58},
    {kite_grabs[1] + 0.02f, 34}, {kite_grabs[1] + 0.14f, 74}, {kite_grabs[1] + 0.3f, 112}};
  return scene_span(t, KITE_LIFTS - 0.02f, 1.24f, scene_ease_both) * 150 +
    scene_track(t, dips, 5, 3.6f, 0.45f);
}

static float kite_run(float t) {
  return scene_span(t, 0.28f, KITE_LIFTS, slow_start);
}

static struct chained kite_chain(float t, int link) {
  const float n = (float)link;
  const int up = t >= KITE_LIFTS;
  const float sway = up ? scene_span(t, KITE_LIFTS, KITE_LIFTS + 0.3f, scene_linear) * (n + 1) *
    15 * sinf((t - n * 0.07f) * 9.5f) : 0;
  return (struct chained){
    scene_mix(200, 610, kite_run(t)) + 50 * scene_span(t, KITE_LIFTS, 1.4f, scene_ease_both) + sway,
    KITE_FLOOR - kite_rise(t) + n * (KITE_BODY_HEIGHT + 7),
    up ? 9 * sinf((t - n * 0.05f) * 24) : 0};
}

static struct ui_kids_shape kite_flier(float t) {
  const struct scene_point sky = kite_sky(t);
  const float size = 104 * scene_pop(t, 0.14f);
  return (struct ui_kids_shape){.id = ID_CHIP + WHITE_CHIP, .x = sky.x, .y = sky.y, .width = size,
    .height = size, .corner = 9, .degrees = 45 + 9 * sinf(t * 8),
    .colour = scene_colours[WHITE_CHIP]};
}

static struct ui_kids_shape kite_blue(float t) {
  const struct chained body = kite_chain(t, 0);
  const int running = t < KITE_LIFTS;
  const float born = scene_pop(t, 0.03f);
  const float step = running ? 34 * fabsf(sinf(SCENE_PI * (t - 0.28f) / 0.12f)) *
    scene_span(t, 0.28f, 0.34f, scene_linear) : 0;
  const float stretch = 0.16f * scene_arc(scene_clamp((t - KITE_LIFTS + 0.06f) / 0.2f));
  return (struct ui_kids_shape){.id = ID_CHIP + BLUE_CHIP, .x = body.x,
    .y = body.bottom - step - KITE_BODY_HEIGHT / 2, .width = KITE_BODY_WIDTH * born,
    .height = KITE_BODY_HEIGHT * born * (1 + stretch), .corner = CHIP_CORNER,
    .degrees = running ? 9 * kite_run(t) : body.degrees, .colour = scene_colours[BLUE_CHIP]};
}

static struct ui_kids_shape kite_joiner(int chip, float t) {
  const float grab = kite_grabs[chip - 1];
  const int from_left = chip == ORANGE_CHIP;
  struct ui_kids_shape joiner = {.id = ID_CHIP + chip, .width = KITE_BODY_WIDTH,
    .height = KITE_BODY_HEIGHT, .corner = CHIP_CORNER, .colour = scene_colours[chip]};
  if (t < grab - 0.42f) return (struct ui_kids_shape){.id = ID_CHIP + chip};
  if (t >= grab) {
    const struct chained link = kite_chain(t, chip);
    joiner.x = link.x;
    joiner.y = link.bottom - KITE_BODY_HEIGHT / 2;
    joiner.height *= 1 + scene_ringing(t - grab, 0.16f, 4, 0.25f);
    joiner.degrees = link.degrees;
    return joiner;
  }
  const struct chained caught = kite_chain(grab, chip);
  const float ground = KITE_FLOOR - KITE_BODY_HEIGHT / 2;
  const float runs = scene_span(t, grab - 0.42f, grab - 0.14f, scene_linear);
  const float leaps = scene_span(t, grab - 0.14f, grab, scene_linear);
  const float start = from_left ? -80 : UI_KIDS_INTRO_WIDTH + 80;
  const float jumps_at = scene_mix(start, caught.x, 0.72f);
  joiner.degrees = (from_left ? 10 : -10) * (1 - leaps);
  if (leaps > 0) {
    joiner.x = scene_mix(jumps_at, caught.x, leaps);
    joiner.y = scene_mix(ground - 30, caught.bottom - KITE_BODY_HEIGHT / 2, leaps) -
      40 * scene_arc(leaps);
    return joiner;
  }
  joiner.x = scene_mix(start, jumps_at, runs);
  joiner.y = ground - 30 * fabsf(sinf(runs * SCENE_PI * 2.5f));
  return joiner;
}

static struct ui_kids_shape kite_tail(float t, float side, int piece) {
  const float n = (float)piece;
  const struct scene_point sky = kite_sky(t - n * 0.02f);
  return (struct ui_kids_shape){.id = ID_TAIL + piece, .x = sky.x + side * (44 + n * 31),
    .y = sky.y + 74 + n * (16 + 8 * (1 - fabsf(side))) + 12 * sinf(t * 19 - n * 1.1f), .width = 28,
    .height = 16, .corner = 5, .degrees = piece % 2 ? 35 : -35,
    .colour = scene_colours[piece % 3]};
}

static struct ui_kids_shape kite_ground(float share) {
  return (struct ui_kids_shape){.id = ID_GROUND, .x = SCENE_CENTRE_X, .y = KITE_FLOOR + 9,
    .width = 1000 * share, .height = 8, .corner = 4, .colour = scene_colours[BLUE_CHIP]};
}

static struct ui_kids_shape kite_string(const struct ui_kids_shape *flier,
  const struct ui_kids_shape *body, float share) {
  return scene_line(ID_STRING, (struct scene_point){flier->x, flier->y},
    (struct scene_point){body->x + 20, body->y - 30}, 6, scene_colours[WHITE_CHIP], share);
}

static void kite_flies(float t, struct ui_kids_frame *frame) {
  const struct ui_kids_shape flier = kite_flier(t);
  const struct ui_kids_shape body = kite_blue(t);
  const float tied = scene_span(t, 0.22f, 0.32f, scene_linear);
  const float side = scene_mix(-1, 1,
    scene_span(t, KITE_LIFTS - 0.06f, KITE_LIFTS + 0.4f, scene_ease_both));
  scene_add_box(frame, kite_ground(scene_span(t, 0.06f, 0.3f, scene_ease_settle)));
  if (tied > 0) {
    scene_add_box(frame, kite_string(&flier, &body, tied));
    for (int i = 0; i < KITE_TAILS; i++) scene_add_box(frame, kite_tail(t, side, i));
  }
  scene_add_box(frame, flier);
  scene_add_box(frame, body);
  scene_add_box(frame, kite_joiner(ORANGE_CHIP, t));
  scene_add_box(frame, kite_joiner(YELLOW_CHIP, t));
}

static void kite_falls(float t, struct ui_kids_frame *frame) {
  const float before = KITE_SNAPS - JUST_BEFORE;
  const float loose = 1 - scene_span(t, KITE_SNAPS, KITE_SNAPS + 0.16f, scene_ease_in);
  const struct ui_kids_shape hook = kite_blue(before);
  const struct ui_kids_shape top = kite_flier(KITE_SNAPS);
  const struct ui_kids_shape flier = scene_on_the_way_home(WHITE_CHIP, t, &top,
    &(struct scene_way){KITE_SNAPS, KITE_SNAPS + 0.46f, 60, 0});
  scene_add_box(frame, kite_ground(loose));
  if (loose > 0.05f) {
    scene_add_box(frame, kite_string(&flier, &hook, loose));
    for (int i = 0; i < KITE_TAILS; i++) {
      struct ui_kids_shape tail = kite_tail(t, 1, i);
      tail.x = scene_mix(flier.x, tail.x, loose);
      tail.y = scene_mix(flier.y, tail.y, loose);
      scene_add_box(frame, tail);
    }
  }
  scene_add_box(frame, flier);
  for (int chip = 0; chip < WHITE_CHIP; chip++) {
    const struct ui_kids_shape from = chip ? kite_joiner(chip, before) : hook;
    scene_add_box(frame, scene_on_the_way_home(chip, t, &from,
      &(struct scene_way){KITE_SNAPS, KITE_SNAPS + 0.3f + (float)chip * 0.04f, 45, 0}));
  }
}

static float slow_start(float share) {
  return share * (0.6f + 0.4f * share);
}
