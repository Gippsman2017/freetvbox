#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "monotonic.h"
#include "recorder_question.h"

#define LOOK_US 250000
#define MS_PER_SECOND 1000

static pthread_mutex_t question_lock = PTHREAD_MUTEX_INITIALIZER;
static char asked[RECORDER_QUESTION_TEXT];
static int look_wanted;

static int take_look(void);
static int take_question(char *uuid, size_t size);

void recorder_question_ask(const char *uuid) {
  pthread_mutex_lock(&question_lock);
  snprintf(asked, sizeof asked, "%s", uuid);
  pthread_mutex_unlock(&question_lock);
}

void recorder_question_look_now(void) {
  pthread_mutex_lock(&question_lock);
  look_wanted = 1;
  pthread_mutex_unlock(&question_lock);
}

int recorder_question_wait(int seconds, recorder_answer_fn still_records) {
  const int64_t began_ms = monotonic_ms();
  char uuid[RECORDER_QUESTION_TEXT];
  while (monotonic_ms() - began_ms < (int64_t)seconds * MS_PER_SECOND) {
    if (take_look()) return 1;
    if (take_question(uuid, sizeof uuid) && !still_records(uuid)) return 1;
    usleep(LOOK_US);
  }
  return 0;
}

static int take_look(void) {
  pthread_mutex_lock(&question_lock);
  const int wanted = look_wanted;
  look_wanted = 0;
  pthread_mutex_unlock(&question_lock);
  return wanted;
}

static int take_question(char *uuid, size_t size) {
  pthread_mutex_lock(&question_lock);
  snprintf(uuid, size, "%s", asked);
  asked[0] = '\0';
  pthread_mutex_unlock(&question_lock);
  return uuid[0] != '\0';
}
