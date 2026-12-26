#ifndef FREETVBOX_BOX_REQUESTS_H
#define FREETVBOX_BOX_REQUESTS_H

#define BOX_REQUEST_LIMIT 8
#define BOX_REQUEST_WAIT_MS 5000

enum box_request_kind {
  BOX_REQUEST_POWER,
  BOX_REQUEST_SETTINGS,
  BOX_REQUEST_RESTART,
  BOX_REQUEST_SLEEP_TIMER,
  BOX_REQUEST_REMINDERS,
  BOX_REQUEST_FAVOURITES,
  BOX_REQUEST_WATCH,
  BOX_REQUEST_PARENTAL,
  BOX_REQUEST_KIDS,
  BOX_REQUEST_AGENT,
};

enum box_request_outcome {
  BOX_REQUEST_DONE,
  BOX_REQUEST_FULL,
  BOX_REQUEST_TIMED_OUT,
};

enum box_request_stage {
  BOX_REQUEST_QUEUED,
  BOX_REQUEST_TAKEN,
  BOX_REQUEST_FINISHED,
};

struct box_request {
  enum box_request_kind kind;
  const void *input;
  void *output;
  int result;
  enum box_request_stage stage;
};

enum box_request_outcome box_requests_run(struct box_request *request, int wait_ms);
struct box_request *box_requests_take(void);
void box_requests_finish(struct box_request *request, int result);
int box_requests_waiting(void);

#endif
