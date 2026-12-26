#ifndef FREETVBOX_RECORDER_QUESTION_H
#define FREETVBOX_RECORDER_QUESTION_H

#define RECORDER_QUESTION_TEXT 64

typedef int (*recorder_answer_fn)(const char *uuid);

void recorder_question_ask(const char *uuid);
void recorder_question_look_now(void);
int recorder_question_wait(int seconds, recorder_answer_fn still_records);

#endif
