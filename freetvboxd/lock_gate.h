#ifndef FREETVBOX_LOCK_GATE_H
#define FREETVBOX_LOCK_GATE_H

#include <stdint.h>

#define LOCK_GATE_BARRED_MS 10000
#define LOCK_GATE_NETWORK_LIMIT 1
#define LOCK_GATE_LONGEST_WAIT_MS 12000

struct lock_gate {
  int64_t barred_until;
};

int lock_gate_admits(const struct lock_gate *gate, int64_t now, int from_box,
  int network_checks_running);
int lock_gate_take_back(struct lock_gate *gate, int64_t now, int checks_running);
int lock_gate_stopped(const struct lock_gate *gate, int64_t now);
int64_t lock_gate_deadline(int64_t started, int64_t now, int64_t claim_wait_ms);

#endif
