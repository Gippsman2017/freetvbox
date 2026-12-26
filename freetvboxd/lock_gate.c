#include "lock_gate.h"

int lock_gate_admits(const struct lock_gate *gate, int64_t now, int from_box,
  int network_checks_running) {
  if (lock_gate_stopped(gate, now)) return 0;
  return from_box || network_checks_running < LOCK_GATE_NETWORK_LIMIT;
}

int lock_gate_take_back(struct lock_gate *gate, int64_t now, int checks_running) {
  if (checks_running <= 0) return 0;
  gate->barred_until = now + LOCK_GATE_BARRED_MS;
  return 1;
}

int lock_gate_stopped(const struct lock_gate *gate, int64_t now) {
  return now < gate->barred_until;
}

int64_t lock_gate_deadline(int64_t started, int64_t now, int64_t claim_wait_ms) {
  const int64_t latest = started + LOCK_GATE_LONGEST_WAIT_MS;
  const int64_t wanted = now + claim_wait_ms;
  return wanted < latest ? wanted : latest;
}
