#ifndef FREETVBOX_TEST_PRCTL_H
#define FREETVBOX_TEST_PRCTL_H

#define PR_SET_PDEATHSIG 1

static inline int prctl(int option, int value) {
  return option == PR_SET_PDEATHSIG && value >= 0 ? 0 : -1;
}

#endif
