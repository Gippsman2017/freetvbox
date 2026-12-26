#ifndef FREETVBOX_SPEED_TEST_H
#define FREETVBOX_SPEED_TEST_H

#include <stddef.h>
#include "ui.h"

int speed_test_start(void);
void speed_test_copy(struct ui_speed *speed);
void speed_test_describe_json(char *out, size_t size);

#endif
