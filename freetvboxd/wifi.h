#ifndef FREETVBOX_WIFI_H
#define FREETVBOX_WIFI_H

#include <stddef.h>

struct wifi_hooks {
  void (*hold_first_tunes)(void);
  int (*hold_tunes_while_unused)(void);
  void (*let_tunes_go)(void);
};

void wifi_start(const struct wifi_hooks *hooks);
void wifi_describe_json(char *out, size_t size);

#endif
