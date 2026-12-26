#ifndef FREETVBOX_COMPUTER_PAIRING_H
#define FREETVBOX_COMPUTER_PAIRING_H

#include "developer_access.h"
#include "pin_gate.h"

#ifndef COMPUTER_PAIRING_SECONDS
#define COMPUTER_PAIRING_SECONDS 120
#endif
#ifndef COMPUTER_PAIRING_WINDOW_SECONDS
#define COMPUTER_PAIRING_WINDOW_SECONDS 300
#endif
#ifndef COMPUTER_PAIRING_CONFIRM_SECONDS
#define COMPUTER_PAIRING_CONFIRM_SECONDS 60
#endif
#ifndef COMPUTER_PAIRING_LOCKOUTS
#define COMPUTER_PAIRING_LOCKOUTS {300, 1800, 7200, 86400}
#endif
#ifndef COMPUTER_PAIRING_DECAY_SECONDS
#define COMPUTER_PAIRING_DECAY_SECONDS 86400
#endif
#ifndef COMPUTER_PAIRING_CLOCK_FLOOR
#define COMPUTER_PAIRING_CLOCK_FLOOR 1765000000L
#endif
#define COMPUTER_PAIRING_WRONG_LIMIT 3
#define COMPUTER_PAIRING_NAME_LIMIT 24
#define COMPUTER_PAIRING_WHO_LIMIT 80

enum computer_pairing_answer {
  COMPUTER_PAIRING_SHOWN,
  COMPUTER_PAIRING_TOO_SOON,
  COMPUTER_PAIRING_LOCKED,
  COMPUTER_PAIRING_NO_CODE,
  COMPUTER_PAIRING_WRONG_CODE,
  COMPUTER_PAIRING_ADDED,
  COMPUTER_PAIRING_ALREADY_ADDED,
  COMPUTER_PAIRING_BAD_KEY,
  COMPUTER_PAIRING_FAILED,
  COMPUTER_PAIRING_STANDBY,
  COMPUTER_PAIRING_DECLINED,
};

struct computer_pairing_hooks {
  void (*show)(const char *pin, const char *who);
  void (*confirm)(const char *who);
  void (*hide)(void);
  enum developer_add_result (*add_key)(const char *key, const char *name, const char *address);
  int (*standing_by)(void);
  int (*lan_contains)(unsigned address);
  const char *state_path;
  long clock_floor;
  long (*monotonic_seconds)(void);
  long (*wall_seconds)(void);
};

void computer_pairing_configure(const struct computer_pairing_hooks *hooks);
enum computer_pairing_answer computer_pairing_start(const char *name, const char *address,
  int *retry_after_seconds);
enum computer_pairing_answer computer_pairing_finish(const char *pin, const char *key,
  const char *name, const char *address, int *retry_after_seconds);
void computer_pairing_confirmed(int accepted);
int computer_pairing_headers_ok(const char *request_text);
void computer_pairing_describe(const char *name, const char *address, char *out, size_t size);
int computer_pairing_allowed_peer(unsigned address, int from_this_box);

#endif
