#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
#include "box_requests.h"

static int failures;

static void test_order(void);
static void test_full(void);
static void test_timed_out_request_leaves_queue(void);
static void test_taken_request_waits_for_finish(void);
static void *run_one(void *argument);
static void *run_with_short_wait(void *argument);
static void wait_until_queued(int count);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  test_order();
  test_full();
  test_timed_out_request_leaves_queue();
  test_taken_request_waits_for_finish();
  if (failures) {
    fprintf(stderr, "box_requests_test: %d failure%s\n", failures, failures == 1 ? "" : "s");
    return 1;
  }
  printf("box_requests_test: ok\n");
  return 0;
}

static void test_order(void) {
  const char *test = "order";
  struct box_request first = {BOX_REQUEST_POWER, NULL, NULL, 0, BOX_REQUEST_QUEUED};
  struct box_request second = {BOX_REQUEST_SETTINGS, NULL, NULL, 0, BOX_REQUEST_QUEUED};
  pthread_t one;
  pthread_t two;
  pthread_create(&one, NULL, run_one, &first);
  wait_until_queued(1);
  pthread_create(&two, NULL, run_one, &second);
  wait_until_queued(2);
  struct box_request *taken = box_requests_take();
  expect(taken == &first, test, "the first request comes out first");
  box_requests_finish(taken, 7);
  taken = box_requests_take();
  expect(taken == &second, test, "the second request comes out next");
  box_requests_finish(taken, 9);
  pthread_join(one, NULL);
  pthread_join(two, NULL);
  expect(first.result == 7 && second.result == 9, test, "each waiter gets its own result");
  expect(box_requests_take() == NULL, test, "the queue is empty");
}

static void test_full(void) {
  const char *test = "full";
  struct box_request requests[BOX_REQUEST_LIMIT];
  pthread_t threads[BOX_REQUEST_LIMIT];
  for (int i = 0; i < BOX_REQUEST_LIMIT; i++) {
    requests[i] = (struct box_request){BOX_REQUEST_POWER, NULL, NULL, 0, BOX_REQUEST_QUEUED};
    pthread_create(&threads[i], NULL, run_one, &requests[i]);
    wait_until_queued(i + 1);
  }
  struct box_request extra = {BOX_REQUEST_POWER, NULL, NULL, 0, BOX_REQUEST_QUEUED};
  expect(box_requests_run(&extra, 10) == BOX_REQUEST_FULL, test, "a full queue refuses at once");
  for (int i = 0; i < BOX_REQUEST_LIMIT; i++) box_requests_finish(box_requests_take(), i);
  for (int i = 0; i < BOX_REQUEST_LIMIT; i++) pthread_join(threads[i], NULL);
  expect(box_requests_take() == NULL, test, "the queue is empty after the waiters finish");
}

static void test_timed_out_request_leaves_queue(void) {
  const char *test = "timed out";
  struct box_request request = {BOX_REQUEST_POWER, NULL, NULL, 0, BOX_REQUEST_QUEUED};
  expect(box_requests_run(&request, 20) == BOX_REQUEST_TIMED_OUT, test,
    "an untaken request times out");
  expect(box_requests_take() == NULL, test, "the timed-out request left the queue");
}

static void test_taken_request_waits_for_finish(void) {
  const char *test = "taken";
  struct box_request request = {BOX_REQUEST_POWER, NULL, NULL, 0, BOX_REQUEST_QUEUED};
  pthread_t thread;
  pthread_create(&thread, NULL, run_with_short_wait, &request);
  wait_until_queued(1);
  struct box_request *taken = box_requests_take();
  usleep(600000);
  expect(request.stage == BOX_REQUEST_TAKEN, test, "a taken request outlives the wait");
  box_requests_finish(taken, 3);
  void *outcome;
  pthread_join(thread, &outcome);
  expect((long)outcome == BOX_REQUEST_DONE, test, "the waiter sees the request done");
  expect(request.result == 3, test, "the waiter sees the result");
}

static void *run_one(void *argument) {
  return (void *)(long)box_requests_run(argument, 5000);
}

static void *run_with_short_wait(void *argument) {
  return (void *)(long)box_requests_run(argument, 300);
}

static void wait_until_queued(int count) {
  for (int tries = 0; tries < 2000 && box_requests_waiting() < count; tries++) usleep(1000);
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  failures++;
  fprintf(stderr, "box_requests_test %s: %s\n", test, what);
}
