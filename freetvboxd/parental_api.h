#ifndef FREETVBOX_PARENTAL_API_H
#define FREETVBOX_PARENTAL_API_H

#include <stddef.h>
#include "parental.h"
#include "settings_lock.h"

struct parental_patch {
  int has_pin;
  char pin[SETTINGS_LOCK_DIGITS + 1];
  int has_limit;
  enum ui_rating_limit limit;
  int has_unrated;
  int unrated_needs_pin;
  int has_channel;
  char channel_uuid[UI_CHANNEL_UUID_SIZE];
  int channel_blocked;
  int has_hours;
  int has_limited;
  int has_from;
  int has_until;
  struct ui_pin_hours hours;
  int has_unlock;
  int unlock_minutes;
};

struct parental_state {
  int lock_on;
  int wait_seconds;
  enum ui_rating_limit limit;
  int unrated_needs_pin;
  int blocked_count;
  char blocked[PARENTAL_BLOCKED_LIMIT][UI_CHANNEL_UUID_SIZE];
  struct ui_pin_hours hours;
  int unlock_minutes;
};

struct settings_lock_request {
  int has_pin;
  char pin[SETTINGS_LOCK_DIGITS + 1];
  int has_old_pin;
  char old_pin[SETTINGS_LOCK_DIGITS + 1];
};

enum settings_lock_gate {
  SETTINGS_LOCK_GATE_OPEN,
  SETTINGS_LOCK_GATE_NEEDS_OLD_PIN,
  SETTINGS_LOCK_GATE_CHECK_OLD_PIN,
};

enum parental_gate {
  PARENTAL_GATE_OPEN,
  PARENTAL_GATE_CHECK_PIN,
  PARENTAL_GATE_NEEDS_LOCK,
};

int parental_patch_read(const char *body, struct parental_patch *patch, char *problem,
  size_t size);
int parental_patch_protects(const struct parental_patch *patch);
enum parental_gate parental_patch_gate(const struct parental_patch *patch, int lock_on);
struct ui_pin_hours parental_patch_hours(const struct parental_patch *patch,
  struct ui_pin_hours current);
void parental_patch_wipe(struct parental_patch *patch);
char *parental_api_json(const struct parental_state *state);
char *parental_api_pin_error(const char *message, int wait_seconds);
int settings_lock_request_read(const char *body, int needs_new_pin,
  struct settings_lock_request *request, char *problem, size_t size);
enum settings_lock_gate settings_lock_request_gate(const struct settings_lock_request *request,
  int lock_on);
void settings_lock_request_wipe(struct settings_lock_request *request);

#endif
