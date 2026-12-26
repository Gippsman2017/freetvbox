#ifndef FREETVBOX_UI_CATCH_UP_RULES_H
#define FREETVBOX_UI_CATCH_UP_RULES_H

#include <stddef.h>

#define UI_CATCH_UP_ADDRESS_LIMIT 224

const char *ui_catch_up_name(const char *channel_name);
int ui_catch_up_address(const char *channel_name, const char *title, char *out, size_t size);

#endif
