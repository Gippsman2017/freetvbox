#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "pairing.h"
#include "settings_unlocks.h"

struct unlock {
  char token[PAIRING_TOKEN_HEX + 1];
  char visit[SETTINGS_UNLOCK_VISIT];
  char pin_id[SETTINGS_UNLOCK_PIN_ID];
  long ends_at;
};

static pthread_mutex_t unlocks_lock = PTHREAD_MUTEX_INITIALIZER;
static struct unlock unlocks[SETTINGS_UNLOCK_DEVICES];

static struct unlock *unlock_of(const char *token, const char *visit);
static struct unlock *first_to_end(void);

void settings_unlocks_add(const char *token, const char *visit, const char *pin_id, long now) {
  if (strlen(visit) >= SETTINGS_UNLOCK_VISIT) return;
  pthread_mutex_lock(&unlocks_lock);
  struct unlock *unlock = unlock_of(token, visit);
  if (!unlock) unlock = first_to_end();
  snprintf(unlock->token, sizeof unlock->token, "%s", token);
  snprintf(unlock->visit, sizeof unlock->visit, "%s", visit);
  snprintf(unlock->pin_id, sizeof unlock->pin_id, "%s", pin_id);
  unlock->ends_at = now + SETTINGS_UNLOCK_SECONDS;
  pthread_mutex_unlock(&unlocks_lock);
}

int settings_unlocks_held(const char *token, const char *visit, const char *pin_id, long now) {
  pthread_mutex_lock(&unlocks_lock);
  struct unlock *unlock = unlock_of(token, visit);
  const int held = unlock && now < unlock->ends_at && !strcmp(unlock->pin_id, pin_id);
  if (unlock && !held) memset(unlock, 0, sizeof *unlock);
  pthread_mutex_unlock(&unlocks_lock);
  return held;
}

void settings_unlocks_extend(const char *token, const char *visit, long now) {
  pthread_mutex_lock(&unlocks_lock);
  struct unlock *unlock = unlock_of(token, visit);
  if (unlock) unlock->ends_at = now + SETTINGS_UNLOCK_SECONDS;
  pthread_mutex_unlock(&unlocks_lock);
}

void settings_unlocks_drop(const char *token, const char *visit) {
  pthread_mutex_lock(&unlocks_lock);
  struct unlock *unlock = unlock_of(token, visit);
  if (unlock) memset(unlock, 0, sizeof *unlock);
  pthread_mutex_unlock(&unlocks_lock);
}

void settings_unlocks_drop_device(const char *token) {
  pthread_mutex_lock(&unlocks_lock);
  for (int i = 0; i < SETTINGS_UNLOCK_DEVICES; i++) {
    if (!strcmp(unlocks[i].token, token)) memset(&unlocks[i], 0, sizeof unlocks[i]);
  }
  pthread_mutex_unlock(&unlocks_lock);
}

static struct unlock *unlock_of(const char *token, const char *visit) {
  for (int i = 0; i < SETTINGS_UNLOCK_DEVICES; i++) {
    if (!token[0] || strcmp(unlocks[i].token, token)) continue;
    if (!strcmp(unlocks[i].visit, visit)) return &unlocks[i];
  }
  return NULL;
}

static struct unlock *first_to_end(void) {
  struct unlock *first = &unlocks[0];
  for (int i = 1; i < SETTINGS_UNLOCK_DEVICES; i++) {
    if (unlocks[i].ends_at < first->ends_at) first = &unlocks[i];
  }
  return first;
}
