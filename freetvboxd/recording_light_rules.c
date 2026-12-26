#include "recording_light_rules.h"

static const char *const names[RECORDING_LIGHT_COUNT] = {"off", "net-on", "net-off", "ir"};

static int lit(const struct recording_light_view *view);
static void add_step(struct recording_light_step *steps, int *count, enum recording_light light,
  int on);

int recording_light_steps(const struct recording_light_view *shown,
  const struct recording_light_view *wanted, struct recording_light_step *steps) {
  int count = 0;
  const int light_changed = shown->light != wanted->light;
  const int lit_now = lit(wanted);
  if (light_changed && lit(shown)) add_step(steps, &count, shown->light, 0);
  if (wanted->light == RECORDING_LIGHT_OFF) return count;
  if (light_changed) {
    if (lit_now) add_step(steps, &count, wanted->light, 1);
    return count;
  }
  const int standby_changed = shown->standing_by != wanted->standing_by;
  if (lit_now != lit(shown) || (lit_now && standby_changed)) {
    add_step(steps, &count, wanted->light, lit_now);
  }
  return count;
}

const char *recording_light_name(enum recording_light light) {
  return light >= 0 && light < RECORDING_LIGHT_COUNT ? names[light] : "unknown";
}

static int lit(const struct recording_light_view *view) {
  return view->light != RECORDING_LIGHT_OFF && view->recording;
}

static void add_step(struct recording_light_step *steps, int *count, enum recording_light light,
  int on) {
  steps[*count] = (struct recording_light_step){light, on};
  (*count)++;
}
