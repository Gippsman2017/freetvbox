#ifndef FREETVBOX_PICTURE_SHAPE_H
#define FREETVBOX_PICTURE_SHAPE_H

#include <stddef.h>
#include <stdint.h>
#include "picture_shape_rules.h"

enum picture_shown { PICTURE_SHOWN_WHOLE, PICTURE_SHOWN_BARS, PICTURE_SHOWN_FILL };

void picture_shape_follow(const struct picture_facts *facts);
void picture_shape_rest(void);
enum picture_shown picture_shape_shown(void);
void picture_shape_hold_window(void);
void picture_shape_let_window_go(void);
void picture_shape_describe_json(char *out, size_t size);

#endif
