#ifndef FREETVBOX_RECORD_BY_TIME_API_H
#define FREETVBOX_RECORD_BY_TIME_API_H

struct record_by_time_answer {
  int status;
  const char *problem;
  char *json;
};

struct record_by_time_answer record_by_time_options(void);
struct record_by_time_answer record_by_time_check(const char *body);
struct record_by_time_answer record_by_time_create(const char *body);

#endif
