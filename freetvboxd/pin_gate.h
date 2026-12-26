#ifndef FREETVBOX_PIN_GATE_H
#define FREETVBOX_PIN_GATE_H

#define PIN_GATE_DIGITS 6
#define PIN_GATE_ATTEMPTS 5

struct pin_gate {
  char pin[PIN_GATE_DIGITS + 1];
  long expires_at;
  long failures[PIN_GATE_ATTEMPTS];
  unsigned failure_next;
  int window_seconds;
  const int *lockouts;
  int lockout_count;
  int lockout_level;
  long locked_until;
  int wrong_limit;
  int code_wrongs;
  int failure_total;
  long last_failure_at;
  int decay_seconds;
};

enum pin_gate_answer {
  PIN_GATE_MATCH,
  PIN_GATE_LOCKED,
  PIN_GATE_NO_PIN,
  PIN_GATE_WRONG,
};

int pin_gate_issue(struct pin_gate *gate, long now, int life_seconds,
  char pin[PIN_GATE_DIGITS + 1]);
enum pin_gate_answer pin_gate_check(struct pin_gate *gate, long now, const char *pin,
  int *retry_after_seconds);
int pin_gate_wait_seconds(const struct pin_gate *gate, long now);
int pin_gate_active(const struct pin_gate *gate, long now);
void pin_gate_clear(struct pin_gate *gate);
void pin_gate_settle(struct pin_gate *gate, long now);
long pin_gate_now(void);

#endif
