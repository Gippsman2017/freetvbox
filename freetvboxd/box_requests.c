#include <errno.h>
#include <pthread.h>
#include <time.h>
#include "box_requests.h"

static pthread_mutex_t queue_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t finished = PTHREAD_COND_INITIALIZER;
static struct box_request *queue[BOX_REQUEST_LIMIT];
static int queued;

int box_requests_waiting(void) {
  pthread_mutex_lock(&queue_lock);
  const int count = queued;
  pthread_mutex_unlock(&queue_lock);
  return count;
}

static struct timespec deadline_after(int wait_ms);
static int wait_until(const struct box_request *request, const struct timespec *deadline);
static void wait_forever(const struct box_request *request);
static void withdraw(const struct box_request *request);

enum box_request_outcome box_requests_run(struct box_request *request, int wait_ms) {
  pthread_mutex_lock(&queue_lock);
  if (queued == BOX_REQUEST_LIMIT) {
    pthread_mutex_unlock(&queue_lock);
    return BOX_REQUEST_FULL;
  }
  request->stage = BOX_REQUEST_QUEUED;
  queue[queued++] = request;
  const struct timespec deadline = deadline_after(wait_ms);
  const int timed_out = wait_until(request, &deadline);
  if (timed_out && request->stage == BOX_REQUEST_QUEUED) {
    withdraw(request);
    pthread_mutex_unlock(&queue_lock);
    return BOX_REQUEST_TIMED_OUT;
  }
  wait_forever(request);
  pthread_mutex_unlock(&queue_lock);
  return BOX_REQUEST_DONE;
}

struct box_request *box_requests_take(void) {
  pthread_mutex_lock(&queue_lock);
  struct box_request *first = queued ? queue[0] : NULL;
  if (first) {
    first->stage = BOX_REQUEST_TAKEN;
    withdraw(first);
  }
  pthread_mutex_unlock(&queue_lock);
  return first;
}

void box_requests_finish(struct box_request *request, int result) {
  pthread_mutex_lock(&queue_lock);
  request->result = result;
  request->stage = BOX_REQUEST_FINISHED;
  pthread_cond_broadcast(&finished);
  pthread_mutex_unlock(&queue_lock);
}

static struct timespec deadline_after(int wait_ms) {
  struct timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_sec += wait_ms / 1000;
  deadline.tv_nsec += (long)(wait_ms % 1000) * 1000000L;
  if (deadline.tv_nsec >= 1000000000L) {
    deadline.tv_sec++;
    deadline.tv_nsec -= 1000000000L;
  }
  return deadline;
}

static int wait_until(const struct box_request *request, const struct timespec *deadline) {
  int waited = 0;
  while (request->stage != BOX_REQUEST_FINISHED && waited != ETIMEDOUT) {
    waited = pthread_cond_timedwait(&finished, &queue_lock, deadline);
  }
  return request->stage != BOX_REQUEST_FINISHED;
}

static void wait_forever(const struct box_request *request) {
  while (request->stage != BOX_REQUEST_FINISHED) pthread_cond_wait(&finished, &queue_lock);
}

static void withdraw(const struct box_request *request) {
  int kept = 0;
  for (int i = 0; i < queued; i++) {
    if (queue[i] != request) queue[kept++] = queue[i];
  }
  queued = kept;
}
