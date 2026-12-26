#ifndef FREETVBOX_SETTINGS_LOCK_H
#define FREETVBOX_SETTINGS_LOCK_H

#include <stdint.h>

#define SETTINGS_LOCK_DIGITS 4
#define SETTINGS_LOCK_SALT_BYTES 16
#define SETTINGS_LOCK_HASH_HEX 64
#define SETTINGS_LOCK_PIN_ID_HEX 16
#define SETTINGS_LOCK_ROUNDS 4096
#define SETTINGS_LOCK_FREE_TRIES 5
#define SETTINGS_LOCK_FIRST_WAIT_SECONDS 60
#define SETTINGS_LOCK_LONGEST_WAIT_SECONDS 900

enum settings_lock_answer {
  SETTINGS_LOCK_RIGHT,
  SETTINGS_LOCK_WRONG,
  SETTINGS_LOCK_WAIT,
  SETTINGS_LOCK_OFF,
};

struct settings_lock_state {
  int on;
  int failures;
  int wait_seconds;
  char pin_id[SETTINGS_LOCK_PIN_ID_HEX + 1];
};

long settings_lock_clock(void);
int settings_lock_valid_pin(const char *pin);
int settings_lock_wait_after(int failures);
void settings_lock_hash(const uint8_t salt[SETTINGS_LOCK_SALT_BYTES], const char *pin,
  char out[SETTINGS_LOCK_HASH_HEX + 1]);
void settings_lock_load(const char *path, long now);
void settings_lock_state(long now, struct settings_lock_state *out);
unsigned settings_lock_generation(void);
int settings_lock_set(const char *pin);
int settings_lock_clear(void);
enum settings_lock_answer settings_lock_check(const char *pin, long now, int *wait_seconds);

#endif
